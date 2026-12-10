//! The add-on's gallery (PLAN-WEB, study E1): the images of a display kept in the add-on, for every browser of its
//! web page, when the display's `gallery` option is on. Stored as PNG in `<dir>/<display>/` (`/data/gallery` in the
//! add-on, kept by Home Assistant's backups; ZS_GALLERY_DIR for another), with an index.json of their names.
//!
//! HTTP, on the cards' port, for the display's web page (another origin: CORS headers, and the preflight):
//!   GET    /gallery/<display>              {"width","height","images":[{"id","name","saved"}]} (newest first;
//!                                           saved: milliseconds since the epoch, not the display's seconds)
//!   POST   /gallery/<display>?name=<name>  a PNG of the display's size (512 KB at most) -> 201 {"id"}
//!   GET    /gallery/<display>/<id>         the PNG
//!   DELETE /gallery/<display>/<id>
//! 404 for a display without the option.
//!
//! Only the display's own page may use it from a browser: the CORS headers (and Chrome's private network access)
//! go to an origin whose host is the display's (its `web` or target host, or a target's address; the loopback for
//! tests), and a POST or DELETE from another origin is refused (403). A client without an Origin (not a browser) is
//! served. 500 images and 50 MB per display at most.
//!
//! The index is never lost: a missing one is an empty gallery, an unreadable one is set aside
//! (`index.json.unreadable-<ms>`) and rebuilt from the PNG files, PNG files missing from it are listed again, and a
//! PNG whose index could not be written is removed.

use std::path::PathBuf;
use std::sync::Arc;
use std::time::{SystemTime, UNIX_EPOCH};

use axum::body::Bytes;
use axum::extract::{Path as UrlPath, RawQuery, State};
use axum::http::{HeaderMap, HeaderValue, Method, StatusCode, header};
use axum::response::{IntoResponse, Response};
use serde_json::{Value, json};
use tokio::sync::Mutex;

use crate::logging::log;
use crate::{Lane, Shared};

pub const MAX_PNG: usize = 512 * 1024;
const MAX_IMAGES: usize = 500;
const MAX_BYTES: u64 = 50 * 1024 * 1024;
/// The longest name, in UTF-8 bytes: the device's storage (storage_feature.h kMaxName) and the page's (stores.ts
/// MAX_NAME), so that an image keeps its name from one store to another. A longer one is cut between two characters.
const MAX_NAME: usize = 64;
const PNG_SIGNATURE: &[u8] = b"\x89PNG\r\n\x1a\n";

/// One lock for every gallery: their index files are read, changed and written whole.
static LOCK: Mutex<()> = Mutex::const_new(());

/// The tests' folder, instead of the environment's (set once, before the first request).
#[cfg(test)]
pub static TEST_ROOT: std::sync::OnceLock<PathBuf> = std::sync::OnceLock::new();

pub fn root() -> PathBuf {
    #[cfg(test)]
    if let Some(folder) = TEST_ROOT.get() {
        return folder.clone();
    }
    std::env::var("ZS_GALLERY_DIR").map(PathBuf::from).unwrap_or_else(|_| PathBuf::from("/data/gallery"))
}

/// The request's origin, as the browser sent it: None for a client that is not a browser page.
fn origin(headers: &HeaderMap) -> Option<&str> {
    headers.get(header::ORIGIN).and_then(|value| value.to_str().ok())
}

/// The host of an origin ("http://zillominee.local:8080" -> "zillominee.local"), lowercase, without brackets.
pub fn origin_host(origin: &str) -> Option<String> {
    let rest = origin.strip_prefix("http://").or_else(|| origin.strip_prefix("https://"))?;
    let host = match rest.strip_prefix('[') {
        Some(inner) => inner.split(']').next()?,
        None => rest.rsplit_once(':').map_or(rest, |(host, _)| host),
    };
    Some(host.to_ascii_lowercase())
}

/// The hosts whose pages may use the display's gallery: its web and target hosts, the targets' addresses, the
/// loopback.
pub fn page_hosts(lane: &Lane) -> Vec<String> {
    let display = &lane.display;
    let mut hosts: Vec<String> = ["localhost", "127.0.0.1", "::1"].map(String::from).to_vec();
    hosts.extend(display.web_address().map(|(host, _)| host));
    hosts.extend(display.targets.iter().map(|target| crate::config::split_target(target).0));
    hosts.extend(lane.inner.lock().unwrap().targets.iter().filter_map(|t| t.address).map(|a| a.ip().to_string()));
    hosts.iter().map(|host| host.trim_matches(['[', ']']).to_ascii_lowercase()).collect()
}

fn allowed(lane: &Lane, origin: &str) -> bool {
    origin_host(origin).is_some_and(|host| page_hosts(lane).contains(&host))
}

/// The CORS headers, for the display's own page only.
fn cors(mut response: Response, origin: Option<&str>) -> Response {
    let Some(origin) = origin.and_then(|o| HeaderValue::from_str(o).ok()) else { return response };
    let headers = response.headers_mut();
    headers.insert(header::ACCESS_CONTROL_ALLOW_ORIGIN, origin);
    headers.insert(header::VARY, HeaderValue::from_static("Origin"));
    headers.insert(header::ACCESS_CONTROL_ALLOW_METHODS, HeaderValue::from_static("GET, POST, DELETE, OPTIONS"));
    headers.insert(header::ACCESS_CONTROL_ALLOW_HEADERS, HeaderValue::from_static("Content-Type"));
    // Chrome's private network access: a page of the local network asking another local address
    headers.insert("access-control-allow-private-network", HeaderValue::from_static("true"));
    response
}

fn error(status: StatusCode, text: &str, origin: Option<&str>) -> Response {
    cors((status, format!("{text}\n")).into_response(), origin)
}

/// What a request from `headers` may do: Ok with its origin when the CORS headers go to it (None: no CORS
/// headers), Err for a page of another site that would change the gallery (a POST or DELETE, or their preflight).
fn page_origin<'a>(lane: &Lane, headers: &'a HeaderMap, method: &Method) -> Result<Option<&'a str>, ()> {
    match origin(headers) {
        None => Ok(None),
        Some(origin) if allowed(lane, origin) => Ok(Some(origin)),
        Some(_) if *method == Method::GET => Ok(None), // served, but the browser keeps it from the page
        Some(origin) => {
            log(&format!("{}: gallery: {method} from the page of {origin} refused", lane.display.name));
            Err(())
        }
    }
}

fn refused() -> Response {
    (StatusCode::FORBIDDEN, "only the display's own page may change its gallery\n").into_response()
}

fn lane<'a>(shared: &'a Shared, name: &str) -> Option<&'a Lane> {
    shared.lane(Some(name)).filter(|lane| lane.display.gallery)
}

fn folder(lane: &Lane) -> PathBuf {
    root().join(lane.display.slug())
}

/// The index of a gallery: empty when there is none yet. An unreadable one is set aside and rebuilt from the PNG
/// files; PNG files it does not list are listed again (a save cut short). Err for a folder that cannot be read.
async fn index(folder: &std::path::Path) -> Result<Vec<Value>, String> {
    let path = folder.join("index.json");
    let mut list: Vec<Value> = match tokio::fs::read(&path).await {
        Err(error) if error.kind() == std::io::ErrorKind::NotFound => Vec::new(),
        Err(error) => return Err(format!("index.json: {error}")),
        Ok(bytes) => match serde_json::from_slice::<Vec<Value>>(&bytes) {
            Ok(list) => list,
            Err(error) => {
                let saved = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_millis()).unwrap_or(0);
                let aside = folder.join(format!("index.json.unreadable-{saved}"));
                tokio::fs::rename(&path, &aside).await.map_err(|e| format!("index.json: {e}"))?;
                log(&format!("gallery {}: index.json unreadable ({error}): set aside, rebuilt", folder.display()));
                Vec::new()
            }
        },
    };
    let found = orphans(folder, &list).await?;
    if !found.is_empty() {
        log(&format!("gallery {}: {} image(s) listed again", folder.display(), found.len()));
        list.extend(found);
        list.sort_by_key(|image| std::cmp::Reverse(image["saved"].as_u64().unwrap_or(0)));
        write_index(folder, &list).await.map_err(|e| format!("index.json: {e}"))?;
    }
    Ok(list)
}

/// The PNG files of `folder` that `list` does not hold, as index entries (named "image", saved when written).
async fn orphans(folder: &std::path::Path, list: &[Value]) -> Result<Vec<Value>, String> {
    let mut entries = match tokio::fs::read_dir(folder).await {
        Err(error) if error.kind() == std::io::ErrorKind::NotFound => return Ok(Vec::new()),
        Err(error) => return Err(format!("{}: {error}", folder.display())),
        Ok(entries) => entries,
    };
    let mut found = Vec::new();
    while let Ok(Some(entry)) = entries.next_entry().await {
        let name = entry.file_name().to_string_lossy().to_string();
        let Some(id) = name.strip_suffix(".png").filter(|id| valid_id(id)) else { continue };
        if list.iter().any(|image| image["id"] == id) {
            continue;
        }
        let modified = entry.metadata().await.ok().and_then(|m| m.modified().ok());
        let saved = modified.and_then(|m| m.duration_since(UNIX_EPOCH).ok()).map_or(0, |d| d.as_millis() as u64);
        found.push(json!({"id": id, "name": "image", "saved": saved}));
    }
    Ok(found)
}

/// The bytes of the gallery's PNG files.
async fn used(folder: &std::path::Path) -> u64 {
    let mut total = 0;
    if let Ok(mut entries) = tokio::fs::read_dir(folder).await {
        while let Ok(Some(entry)) = entries.next_entry().await {
            if entry.file_name().to_string_lossy().ends_with(".png") {
                total += entry.metadata().await.map_or(0, |m| m.len());
            }
        }
    }
    total
}

/// The size a PNG says in its IHDR chunk, right after the signature.
fn png_size(png: &[u8]) -> Option<(u32, u32)> {
    if png.len() < 24 || !png.starts_with(PNG_SIGNATURE) || &png[12..16] != b"IHDR" {
        return None;
    }
    let number = |at: usize| u32::from_be_bytes([png[at], png[at + 1], png[at + 2], png[at + 3]]);
    Some((number(16), number(20)))
}

async fn write_index(folder: &std::path::Path, images: &[Value]) -> std::io::Result<()> {
    let temporary = folder.join("index.json.new");
    tokio::fs::write(&temporary, serde_json::to_vec(images)?).await?;
    tokio::fs::rename(&temporary, folder.join("index.json")).await
}

fn valid_id(id: &str) -> bool {
    !id.is_empty() && id.len() <= 32 && id.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit())
}

/// GET, POST and OPTIONS of /gallery/<display>
pub async fn images(
    method: Method,
    UrlPath(display): UrlPath<String>,
    RawQuery(query): RawQuery,
    State(shared): State<Arc<Shared>>,
    headers: HeaderMap,
    body: Bytes,
) -> Response {
    let Some(lane) = lane(&shared, &display) else {
        return error(StatusCode::NOT_FOUND, "no gallery for this display", None);
    };
    let origin = match page_origin(lane, &headers, &method) {
        Ok(origin) => origin,
        Err(()) => return refused(),
    };
    if method == Method::OPTIONS {
        return cors(StatusCode::NO_CONTENT.into_response(), origin);
    }
    let folder = folder(lane);
    let _lock = LOCK.lock().await;
    let mut list = match index(&folder).await {
        Ok(list) => list,
        Err(e) => return error(StatusCode::INTERNAL_SERVER_ERROR, &format!("the gallery cannot be read: {e}"), origin),
    };
    match method {
        Method::GET => cors(
            axum::Json(json!({
                "width": lane.display.width, "height": lane.display.height, "images": list,
            }))
            .into_response(),
            origin,
        ),
        Method::POST => {
            let png = headers.get(header::CONTENT_TYPE).is_some_and(|t| t.as_bytes().starts_with(b"image/png"));
            if !png || !body.starts_with(PNG_SIGNATURE) {
                return error(
                    StatusCode::UNSUPPORTED_MEDIA_TYPE,
                    "a PNG (Content-Type: image/png) is expected",
                    origin,
                );
            }
            if body.len() > MAX_PNG {
                return error(StatusCode::PAYLOAD_TOO_LARGE, "512 KB at most", origin);
            }
            let (width, height) = (lane.display.width, lane.display.height);
            if png_size(&body) != Some((width, height)) {
                return error(
                    StatusCode::UNPROCESSABLE_ENTITY,
                    &format!("a picture of {width} x {height} is expected"),
                    origin,
                );
            }
            if list.len() >= MAX_IMAGES {
                return error(StatusCode::INSUFFICIENT_STORAGE, "500 images at most: delete some", origin);
            }
            if used(&folder).await + body.len() as u64 > MAX_BYTES {
                return error(StatusCode::INSUFFICIENT_STORAGE, "50 MB at most: delete some images", origin);
            }
            let name = query.as_deref().and_then(|q| parameter(q, "name")).unwrap_or_default();
            let name = image_name(&name);
            let saved = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_millis() as u64).unwrap_or(0);
            let mut id = format!("{saved:x}");
            while list.iter().any(|image| image["id"] == id.as_str()) {
                id.push('0');
            }
            let file = folder.join(format!("{id}.png"));
            let written = async {
                tokio::fs::create_dir_all(&folder).await?;
                tokio::fs::write(&file, &body).await?;
                list.insert(
                    0,
                    json!({"id": id, "name": if name.is_empty() { "image".to_string() } else { name }, "saved": saved}),
                );
                write_index(&folder, &list).await
            };
            match written.await {
                Ok(()) => {
                    log(&format!("{}: gallery: image {id} saved ({} bytes)", lane.display.name, body.len()));
                    cors((StatusCode::CREATED, axum::Json(json!({"id": id}))).into_response(), origin)
                }
                Err(e) => {
                    let _ = tokio::fs::remove_file(&file).await; // not listed: not kept either
                    error(StatusCode::INTERNAL_SERVER_ERROR, &format!("not saved: {e}"), origin)
                }
            }
        }
        _ => error(StatusCode::METHOD_NOT_ALLOWED, "GET, POST", origin),
    }
}

/// GET, DELETE and OPTIONS of /gallery/<display>/<id>
pub async fn image(
    method: Method,
    UrlPath((display, id)): UrlPath<(String, String)>,
    State(shared): State<Arc<Shared>>,
    headers: HeaderMap,
) -> Response {
    let Some(lane) = lane(&shared, &display) else {
        return error(StatusCode::NOT_FOUND, "no gallery for this display", None);
    };
    let origin = match page_origin(lane, &headers, &method) {
        Ok(origin) => origin,
        Err(()) => return refused(),
    };
    if method == Method::OPTIONS {
        return cors(StatusCode::NO_CONTENT.into_response(), origin);
    }
    let id = id.trim_end_matches(".png");
    if !valid_id(id) {
        return error(StatusCode::NOT_FOUND, "no such image", origin);
    }
    let folder = folder(lane);
    match method {
        Method::GET => match tokio::fs::read(folder.join(format!("{id}.png"))).await {
            Ok(png) => cors(
                ([(header::CONTENT_TYPE, "image/png"), (header::CACHE_CONTROL, "max-age=31536000, immutable")], png)
                    .into_response(),
                origin,
            ),
            Err(_) => error(StatusCode::NOT_FOUND, "no such image", origin),
        },
        Method::DELETE => {
            let _lock = LOCK.lock().await;
            let mut list = match index(&folder).await {
                Ok(list) => list,
                Err(e) => {
                    return error(
                        StatusCode::INTERNAL_SERVER_ERROR,
                        &format!("the gallery cannot be read: {e}"),
                        origin,
                    );
                }
            };
            let before = list.len();
            list.retain(|image| image["id"] != id);
            if list.len() == before {
                return error(StatusCode::NOT_FOUND, "no such image", origin);
            }
            match write_index(&folder, &list).await {
                Ok(()) => {
                    // Removed once it is no longer listed: a failed write keeps both
                    let _ = tokio::fs::remove_file(folder.join(format!("{id}.png"))).await;
                    log(&format!("{}: gallery: image {id} deleted", lane.display.name));
                    cors(StatusCode::NO_CONTENT.into_response(), origin)
                }
                Err(e) => error(StatusCode::INTERNAL_SERVER_ERROR, &format!("not deleted: {e}"), origin),
            }
        }
        _ => error(StatusCode::METHOD_NOT_ALLOWED, "GET, DELETE", origin),
    }
}

/// A name cut to MAX_NAME bytes, between two characters.
fn image_name(name: &str) -> String {
    let name = name.trim();
    let mut end = 0;
    for (at, character) in name.char_indices() {
        if at + character.len_utf8() > MAX_NAME {
            break;
        }
        end = at + character.len_utf8();
    }
    name[..end].trim_end().to_string()
}

/// A parameter of a query string, percent-decoded ('+' is a space).
pub(crate) fn parameter(query: &str, wanted: &str) -> Option<String> {
    query.split('&').find_map(|pair| {
        let (key, value) = pair.split_once('=').unwrap_or((pair, ""));
        (key == wanted).then(|| decode(value))
    })
}

fn decode(text: &str) -> String {
    let bytes = text.as_bytes();
    let mut out = Vec::with_capacity(bytes.len());
    let mut i = 0;
    while i < bytes.len() {
        match bytes[i] {
            b'+' => out.push(b' '),
            b'%' if i + 2 < bytes.len() => {
                let hex = std::str::from_utf8(&bytes[i + 1..i + 3]).ok().and_then(|h| u8::from_str_radix(h, 16).ok());
                match hex {
                    Some(byte) => {
                        out.push(byte);
                        i += 2;
                    }
                    None => out.push(b'%'),
                }
            }
            byte => out.push(byte),
        }
        i += 1;
    }
    String::from_utf8_lossy(&out).into_owned()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn query_names() {
        assert_eq!(parameter("name=Caf%C3%A9+du+soir&x=1", "name").as_deref(), Some("Café du soir"));
        assert_eq!(parameter("x=1", "name"), None);
        assert_eq!(decode("100%"), "100%");
        assert_eq!(decode("%zz"), "%zz");
    }

    #[test]
    fn origins_and_png_sizes() {
        assert_eq!(origin_host("http://Zillominee.local").as_deref(), Some("zillominee.local"));
        assert_eq!(origin_host("http://192.0.2.7:8781").as_deref(), Some("192.0.2.7"));
        assert_eq!(origin_host("http://[::1]:5173").as_deref(), Some("::1"));
        assert_eq!(origin_host("null"), None);
        let mut png = PNG_SIGNATURE.to_vec();
        png.extend([0, 0, 0, 13]);
        png.extend(b"IHDR");
        png.extend(35u32.to_be_bytes());
        png.extend(25u32.to_be_bytes());
        assert_eq!(png_size(&png), Some((35, 25)));
        assert_eq!(png_size(&png[..20]), None);
        assert_eq!(png_size(b"\x89PNG\r\n\x1a\nnot a png at all...."), None);
    }

    #[tokio::test]
    async fn an_unreadable_index_is_rebuilt_from_the_files() {
        let folder = std::env::temp_dir().join(format!("zilloscope-gallery-{}", std::process::id()));
        std::fs::create_dir_all(&folder).unwrap();
        assert!(index(&folder).await.unwrap().is_empty(), "no index yet: an empty gallery");
        for id in ["19d2a0c4f10", "19d2a0c4f20"] {
            std::fs::write(folder.join(format!("{id}.png")), b"png").unwrap();
        }
        std::fs::write(folder.join("index.json"), "not json").unwrap();
        let list = index(&folder).await.unwrap();
        assert_eq!(list.len(), 2, "rebuilt from the files");
        let aside = std::fs::read_dir(&folder)
            .unwrap()
            .filter_map(Result::ok)
            .any(|e| e.file_name().to_string_lossy().starts_with("index.json.unreadable-"));
        assert!(aside, "the unreadable index is kept aside");
        // A file the index does not list (a save cut short) is listed again
        std::fs::write(folder.join("19d2a0c4f30.png"), b"png").unwrap();
        assert_eq!(index(&folder).await.unwrap().len(), 3);
        let written: Vec<Value> = serde_json::from_slice(&std::fs::read(folder.join("index.json")).unwrap()).unwrap();
        assert_eq!(written.len(), 3);
        std::fs::remove_dir_all(&folder).unwrap();
    }

    #[test]
    fn names_are_cut_between_characters() {
        assert_eq!(image_name("  night sky "), "night sky");
        let long = "Photo de la cuisine prise depuis le balcon un soir d'été, à la fraîche";
        let cut = image_name(long);
        assert!(cut.len() <= MAX_NAME && long.starts_with(&cut), "{cut}");
        assert_eq!(image_name(&"é".repeat(40)).len(), 64);
        assert_eq!(image_name(&"€".repeat(30)).len(), 63, "a character of 3 bytes is not cut");
    }

    #[test]
    fn ids() {
        assert!(valid_id("19d2a0c4f10"));
        assert!(!valid_id("../index"));
        assert!(!valid_id(""));
    }
}
