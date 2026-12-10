//! The icons a display keeps, for the cards (the tiles mode's sources storage and sd, decision 28: the card's mirror
//! asks the relay, which reads them on the display). The display keeps them in its web channel's storage feature
//! (components/zilloscope_web/storage_feature.h, storage_icons.h): the relay asks it over its HTTP fallback
//! (POST /zilloscope/message: a message, answered by framed messages, a length u16 little endian each), LIST then
//! GET of the newest icon of that name on that volume, as web/common/kept-icons.ts does for the page and the
//! simulator. No WebSocket place of the display is taken.
//!
//! HTTP, on the cards' port, for any page (read only, the cards' origin is Home Assistant's: CORS for every origin):
//!   GET /icon/<display>?url=storage:<name>   the file (a GIF or a PNG), its id as the ETag; 304 when If-None-Match is
//!   GET /icon?url=sd:<name>                  that id; the first display without a name (as /ws). 404: no such icon
//!                                            (or no such display), 502: the display does not answer.

use std::sync::Arc;
use std::time::Duration;

use axum::extract::{Path as UrlPath, RawQuery, State};
use axum::http::{HeaderMap, HeaderValue, Method, StatusCode, header};
use axum::response::{IntoResponse, Response};
use serde_json::Value;
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use tokio::time::timeout;

use crate::Shared;
use crate::gallery::parameter;
use crate::protocol::{ERROR, HEADER, STORAGE_GET, STORAGE_IMAGE, STORAGE_ITEMS, STORAGE_LIST, VERSION};

/// The longest answer read: an icon's file (storage_feature.h kMaxIconFile, 60 000 bytes) and its framing.
const MAX_ANSWER: usize = 70 * 1024;
const WAIT: Duration = Duration::from_secs(8);

/// An icon of the first display.
pub async fn first(
    State(shared): State<Arc<Shared>>,
    method: Method,
    headers: HeaderMap,
    RawQuery(query): RawQuery,
) -> Response {
    serve(&shared, None, &method, &headers, query.as_deref()).await
}

/// An icon of the display named.
pub async fn named(
    State(shared): State<Arc<Shared>>,
    UrlPath(display): UrlPath<String>,
    method: Method,
    headers: HeaderMap,
    RawQuery(query): RawQuery,
) -> Response {
    serve(&shared, Some(&display), &method, &headers, query.as_deref()).await
}

async fn serve(
    shared: &Shared,
    display: Option<&str>,
    method: &Method,
    headers: &HeaderMap,
    query: Option<&str>,
) -> Response {
    if method == Method::OPTIONS {
        return cors(StatusCode::NO_CONTENT.into_response());
    }
    if method != Method::GET {
        return answer(StatusCode::METHOD_NOT_ALLOWED, "GET only");
    }
    let url = query.and_then(|q| parameter(q, "url")).unwrap_or_default();
    let Some((volume, name)) = place(&url) else {
        return answer(StatusCode::BAD_REQUEST, "url: storage:<name> or sd:<name>");
    };
    let Some(lane) = shared.lane(display) else { return answer(StatusCode::NOT_FOUND, "no such display") };
    let Some((host, port)) = lane.display.web_address() else {
        return answer(StatusCode::NOT_FOUND, "no web address (the display's web option, or a target)");
    };
    let held = headers.get(header::IF_NONE_MATCH).and_then(|v| v.to_str().ok()).unwrap_or_default();
    match timeout(WAIT, fetch(&host, port, volume, &name, held)).await {
        Err(_) => answer(StatusCode::BAD_GATEWAY, &format!("{host}: no answer")),
        Ok(Err(Problem::Missing(text))) => answer(StatusCode::NOT_FOUND, &text),
        Ok(Err(Problem::Display(text))) => answer(StatusCode::BAD_GATEWAY, &format!("{host}: {text}")),
        Ok(Ok(Fetched::Unchanged)) => cors(StatusCode::NOT_MODIFIED.into_response()),
        Ok(Ok(Fetched::File { id, bytes })) => {
            let kind = if bytes.starts_with(b"\x89PNG") { "image/png" } else { "image/gif" };
            let mut response = (StatusCode::OK, bytes).into_response();
            let out = response.headers_mut();
            out.insert(header::CONTENT_TYPE, HeaderValue::from_static(kind));
            out.insert(header::CACHE_CONTROL, HeaderValue::from_static("no-store"));
            if let Ok(etag) = HeaderValue::from_str(&id) {
                out.insert(header::ETAG, etag);
            }
            cors(response)
        }
    }
}

/// storage:<name> is on the "flash" volume, sd:<name> on "sd"; an icon's name only ([a-z0-9_]).
fn place(url: &str) -> Option<(&'static str, String)> {
    let (volume, name) =
        if let Some(name) = url.strip_prefix("storage:") { ("flash", name) } else { ("sd", url.strip_prefix("sd:")?) };
    let valid = !name.is_empty()
        && name.len() <= 64
        && name.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'_');
    valid.then(|| (volume, name.to_string()))
}

fn cors(mut response: Response) -> Response {
    let headers = response.headers_mut();
    headers.insert(header::ACCESS_CONTROL_ALLOW_ORIGIN, HeaderValue::from_static("*"));
    headers.insert(header::ACCESS_CONTROL_ALLOW_METHODS, HeaderValue::from_static("GET, OPTIONS"));
    headers.insert(header::ACCESS_CONTROL_ALLOW_HEADERS, HeaderValue::from_static("If-None-Match"));
    headers.insert(header::ACCESS_CONTROL_EXPOSE_HEADERS, HeaderValue::from_static("ETag"));
    // Chrome's private network access: a page of the local network asking another local address
    headers.insert("access-control-allow-private-network", HeaderValue::from_static("true"));
    response
}

fn answer(status: StatusCode, text: &str) -> Response {
    cors((status, format!("{text}\n")).into_response())
}

#[derive(Debug, PartialEq)]
enum Fetched {
    Unchanged,
    File { id: String, bytes: Vec<u8> },
}

#[derive(Debug, PartialEq)]
enum Problem {
    /// No such icon on the display
    Missing(String),
    /// The display does not answer as it should
    Display(String),
}

async fn fetch(host: &str, port: u16, volume: &str, name: &str, held: &str) -> Result<Fetched, Problem> {
    let items = ask(host, port, STORAGE_LIST, &[], STORAGE_ITEMS).await?;
    let id = newest(&items, volume, name)?;
    if id == held {
        return Ok(Fetched::Unchanged);
    }
    let mut get = text(&id);
    get.extend(text(volume));
    let image = ask(host, port, STORAGE_GET, &get, STORAGE_IMAGE).await?;
    let skip = 1 + *image.first().ok_or_else(|| Problem::Display("an empty IMAGE".into()))? as usize;
    let bytes = image.get(skip..).ok_or_else(|| Problem::Display("a short IMAGE".into()))?.to_vec();
    Ok(Fetched::File { id, bytes })
}

/// The id of the newest icon of that name on that volume in ITEMS (storage_feature.h): {"images":[{"id","name",
/// "saved","volume","icon":true,"length"}]}
fn newest(items: &[u8], volume: &str, name: &str) -> Result<String, Problem> {
    let parsed: Value = serde_json::from_slice(items).map_err(|_| Problem::Display("ITEMS is not JSON".into()))?;
    let mut best: Option<(u64, &str)> = None;
    for image in parsed["images"].as_array().into_iter().flatten() {
        if image["icon"] != Value::Bool(true)
            || image["name"].as_str() != Some(name)
            || image["volume"].as_str().unwrap_or("flash") != volume
        {
            continue;
        }
        let (Some(id), Some(saved)) = (image["id"].as_str(), image["saved"].as_u64()) else { continue };
        if best.is_none_or(|(s, i)| saved > s || (saved == s && id > i)) {
            best = Some((saved, id));
        }
    }
    best.map(|(_, id)| id.to_string()).ok_or_else(|| Problem::Missing(format!("no icon {name} on {volume}")))
}

fn text(value: &str) -> Vec<u8> {
    let bytes = &value.as_bytes()[..value.len().min(255)];
    let mut out = vec![bytes.len() as u8];
    out.extend_from_slice(bytes);
    out
}

/// One message to the display's HTTP fallback: the payload of its answer of type `wanted`.
async fn ask(host: &str, port: u16, kind: u8, payload: &[u8], wanted: u8) -> Result<Vec<u8>, Problem> {
    let mut message = vec![VERSION, kind, 1];
    message.extend_from_slice(payload);
    let body = post(host, port, &message).await.map_err(Problem::Display)?;
    for reply in frames(&body) {
        match reply {
            [VERSION, kind, _, rest @ ..] if *kind == wanted => return Ok(rest.to_vec()),
            [VERSION, ERROR, _, ..] => return Err(Problem::Missing("the display refused".into())),
            _ => {}
        }
    }
    Err(Problem::Display("no answer in its reply".into()))
}

/// The messages of an HTTP fallback's body: a length u16 little endian, then the message, each.
fn frames(body: &[u8]) -> Vec<&[u8]> {
    let mut out = Vec::new();
    let mut at = 0;
    while at + 2 <= body.len() {
        let length = u16::from_le_bytes([body[at], body[at + 1]]) as usize;
        let Some(message) = body.get(at + 2..at + 2 + length) else { break };
        if message.len() >= HEADER {
            out.push(message);
        }
        at += 2 + length;
    }
    out
}

/// POST /zilloscope/message: its body (ESP-IDF's server keeps the connection open: read up to Content-Length).
async fn post(host: &str, port: u16, message: &[u8]) -> Result<Vec<u8>, String> {
    let mut stream = tokio::net::TcpStream::connect((host, port)).await.map_err(|e| e.to_string())?;
    let head = format!(
        "POST /zilloscope/message HTTP/1.0\r\nHost: {host}\r\nContent-Type: application/octet-stream\r\n\
         Content-Length: {}\r\nConnection: close\r\n\r\n",
        message.len()
    );
    stream.write_all(&[head.as_bytes(), message].concat()).await.map_err(|e| e.to_string())?;
    let mut bytes = Vec::new();
    let mut buffer = [0u8; 4096];
    let mut body_at: Option<(usize, Option<usize>)> = None;
    loop {
        let read = stream.read(&mut buffer).await.map_err(|e| e.to_string())?;
        if read == 0 {
            break;
        }
        bytes.extend_from_slice(&buffer[..read]);
        if bytes.len() > MAX_ANSWER {
            return Err(format!("an answer over {} KB", MAX_ANSWER / 1024));
        }
        if body_at.is_none()
            && let Some(end) = bytes.windows(4).position(|w| w == b"\r\n\r\n")
        {
            let headers = String::from_utf8_lossy(&bytes[..end]).to_ascii_lowercase();
            if !headers.starts_with("http/1.1 200") && !headers.starts_with("http/1.0 200") {
                return Err(headers.lines().next().unwrap_or_default().to_string());
            }
            let length =
                headers.lines().find_map(|l| l.strip_prefix("content-length:")).and_then(|v| v.trim().parse().ok());
            body_at = Some((end + 4, length));
        }
        if let Some((at, Some(length))) = body_at
            && bytes.len() >= at + length
        {
            break;
        }
    }
    let (at, _) = body_at.ok_or("no HTTP answer")?;
    Ok(bytes.split_off(at))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn places() {
        assert_eq!(place("storage:my_logo"), Some(("flash", "my_logo".to_string())));
        assert_eq!(place("sd:star_2"), Some(("sd", "star_2".to_string())));
        assert_eq!(place("sd:"), None);
        assert_eq!(place("storage:My Logo"), None);
        assert_eq!(place("https://x.org/a.gif"), None);
    }

    #[test]
    fn the_newest_icon_of_its_name_and_volume() {
        let items = br#"{"images":[{"id":"7d2","name":"my_logo","saved":2002,"volume":"sd","icon":true,"length":9},
            {"id":"7d1","name":"my_logo","saved":2001,"volume":"flash","icon":true,"length":9},
            {"id":"7d0","name":"my_logo","saved":2000,"volume":"flash","icon":true,"length":9},
            {"id":"7d3","name":"my_logo","saved":2003,"volume":"flash"}],"used":0,"total":0,"volumes":[]}"#;
        assert_eq!(newest(items, "flash", "my_logo"), Ok("7d1".to_string()));
        assert_eq!(newest(items, "sd", "my_logo"), Ok("7d2".to_string()));
        assert_eq!(newest(items, "flash", "other"), Err(Problem::Missing("no icon other on flash".into())));
        assert!(matches!(newest(b"nope", "flash", "x"), Err(Problem::Display(_))));
    }

    #[test]
    fn framed_answers() {
        let body = [3, 0, VERSION, 33, 1, 5, 0, VERSION, 38, 1, 0xaa, 0xbb, 9];
        assert_eq!(frames(&body), vec![&[VERSION, 33, 1][..], &[VERSION, 38, 1, 0xaa, 0xbb][..]]);
    }

    /// A display's HTTP fallback, answering LIST and GET as storage_feature.h does
    async fn display(items: &'static str, file: &'static [u8]) -> u16 {
        let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
        let port = listener.local_addr().unwrap().port();
        tokio::spawn(async move {
            loop {
                let (mut stream, _) = listener.accept().await.unwrap();
                // the request whole: its headers, then its Content-Length's bytes
                let mut request = Vec::new();
                let mut buffer = [0u8; 4096];
                let message = loop {
                    let read = stream.read(&mut buffer).await.unwrap();
                    request.extend_from_slice(&buffer[..read]);
                    if let Some(end) = request.windows(4).position(|w| w == b"\r\n\r\n") {
                        let head = String::from_utf8_lossy(&request[..end]).to_ascii_lowercase();
                        let length: usize = head
                            .lines()
                            .find_map(|l| l.strip_prefix("content-length:"))
                            .unwrap()
                            .trim()
                            .parse()
                            .unwrap();
                        if request.len() >= end + 4 + length {
                            break request[end + 4..end + 4 + length].to_vec();
                        }
                    }
                };
                let reply: Vec<u8> = match message[1] {
                    STORAGE_LIST => [&[VERSION, STORAGE_ITEMS, message[2]][..], items.as_bytes()].concat(),
                    _ => [&[VERSION, STORAGE_IMAGE, message[2], 3][..], b"7d1", file].concat(),
                };
                let mut body = (reply.len() as u16).to_le_bytes().to_vec();
                body.extend(reply);
                let head = format!("HTTP/1.1 200 OK\r\nContent-Length: {}\r\n\r\n", body.len());
                stream.write_all(head.as_bytes()).await.unwrap();
                stream.write_all(&body).await.unwrap();
                // kept open, as ESP-IDF's server does
                tokio::time::sleep(Duration::from_millis(200)).await;
            }
        });
        port
    }

    #[tokio::test]
    async fn an_icon_read_on_the_display() {
        let items =
            r#"{"images":[{"id":"7d1","name":"my_logo","saved":2001,"volume":"flash","icon":true,"length":4}]}"#;
        let port = display(items, b"GIF8").await;
        assert_eq!(
            fetch("127.0.0.1", port, "flash", "my_logo", "").await,
            Ok(Fetched::File { id: "7d1".into(), bytes: b"GIF8".to_vec() })
        );
        assert_eq!(fetch("127.0.0.1", port, "flash", "my_logo", "7d1").await, Ok(Fetched::Unchanged));
        assert!(matches!(fetch("127.0.0.1", port, "sd", "my_logo", "").await, Err(Problem::Missing(_))));
    }
}
