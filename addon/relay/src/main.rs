//! Zilloscope relay: an E1.31 proxy between the senders (cast service, pixel-cast, xLights, agents) and the displays.
//!
//! - receives E1.31 on UDP 5568 (unicast, and multicast if asked); each display has its own range of universes
//!   (config.rs), and packets of no display's range are ignored;
//! - arbitrates, per display, between the sources as the display does (arbiter.rs: priority, CID, termination,
//!   timeout), so that only one stream goes on to each;
//! - forwards the shown source's packets, unicast, to the display's targets (the device; its simulator), renumbered
//!   from the device's own universe, their termination packets included, and at most one packet per second and
//!   universe of each source kept out: the display then knows, as the relay does, the source that takes over at a
//!   handoff, and stays in its stream mode across it; spread over each frame's time rather than in the burst a
//!   sender makes of a frame (a display on Wi-Fi drops packets of a burst: 73 at once for 192 x 64), at most
//!   `max_fps` frames of all the display's universes a second, the excess dropped;
//! - assembles each display's frames and serves them over WebSocket (/ws/<display>, /ws for the first) to the Home
//!   Assistant cards (`relay:` option), which cannot receive UDP: a JSON hello `{"t":"relay","name","width",
//!   "height","active"}` at connection and at each start or end of a stream, then each frame as raw RGB (width x height x 3
//!   bytes), at most `max_fps` per second; a card that says `{"t":"frames","tagged":true}` gets each frame after a byte
//!   that tells what it is (0 the stream, 1 the paint mode's drawing, 2 a message of the live feature), the others
//!   the frames alone;
//! - while a card shows a display's paint mode, fetches the drawing from the device's web channel and serves it to
//!   that card the same way (paint.rs; the card asks with `{"t":"watch","paint":true}`);
//! - while a card shows a live effect (`{"t":"watch","live":true}`), passes the device's live feature on to it, over
//!   the same connection to the device (live.rs, paint.rs);
//! - keeps images for the displays' web pages, for the displays with the `gallery` option (gallery.rs);
//! - GET /status: what it receives and serves, per display.
//!
//! Bounded for a network it does not choose: 64 sources remembered per display (forgotten after 60 s of silence),
//! new ones logged once a second at most; 16 cards per display, pinged every 15 s and dropped after 45 s of silence;
//! the HTTP server's limits (http.rs); targets resolved after the ports are open, again every 5 s while one has no
//! address.
//!
//! Settings: /data/options.json (Home Assistant add-on; ZS_OPTIONS_FILE for another), then ZS_RELAY_* environment
//! variables (config.rs).

mod arbiter;
mod config;
mod gallery;
mod icons;
mod live;
mod paint;
mod protocol;

// Shared with the cast (addon/common): E1.31 packets, the HTTP server with its limits, the log
use zilloscope_common::options::Hosts;
use zilloscope_common::{e131, http, logging, shutdown_signal};

use std::collections::BTreeMap;
use std::net::{IpAddr, Ipv4Addr, SocketAddr};
use std::path::Path;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use axum::Router;
use axum::body::Bytes;
use axum::extract::DefaultBodyLimit;
use axum::extract::ws::{Message, WebSocket, WebSocketUpgrade};
use axum::extract::{ConnectInfo, Path as UrlPath, State};
use axum::http::{HeaderMap, header};
use axum::response::IntoResponse;
use axum::routing::{any, get};
use serde_json::json;
use socket2::{Domain, Protocol, Socket, Type};
use tokio::net::UdpSocket;
use tokio::sync::watch;
use tokio::time::MissedTickBehavior;

use arbiter::{Arbiter, Decision};
use config::{Config, Display, split_target};
use logging::log;

struct Target {
    host: String,
    port: u16,
    address: Option<SocketAddr>,
    /// The last resolution failed with this error (logged once, until it resolves again).
    failing: Option<String>,
    /// Packets that could not be sent to it (an unreachable host, a network down), in all.
    send_failures: u64,
    /// The sends fail since this many packets: logged at the first, and when one goes through again.
    send_failing: u64,
}

/// A card's page host and the relay's, resolved to compare them: within this time.
const PAGE_RESOLVE_TIMEOUT: Duration = Duration::from_secs(2);
/// Pages of other machines whose refused cards are logged (once each).
const MAX_PAGES_LOGGED: usize = 16;
/// Packets refused by allowed_sources: logged at most this often.
const REFUSED_LOG_EVERY: Duration = Duration::from_secs(60);
/// A source kept out is forwarded at most this often per universe.
const KEPT_OUT_FORWARD_MS: u32 = 1000;
/// Pacing of the packets to a display's targets: a frame's packets spread over this share of a frame's time
/// (max_fps), one packet at a time, a few at once when the timer is late; at most this many frames waiting.
const PACE_SHARE: f64 = 0.8;
const PACE_SLACK: Duration = Duration::from_millis(2);
const PACE_FRAMES: usize = 4;
/// Sources remembered per display (the oldest heard is forgotten), and forgotten after this silence.
const MAX_SOURCES: usize = 64;
const SOURCE_FORGOTTEN: Duration = Duration::from_secs(60);
/// A new source is logged at most this often (the others counted in the next line).
const NEW_SOURCE_LOG_EVERY: Duration = Duration::from_secs(1);
/// Cards per display at once; their pings, the silence that drops one, the time a frame may take to go out.
const MAX_CARDS: usize = 16;
const CARD_PING: Duration = Duration::from_secs(15);
const CARD_SILENCE: Duration = Duration::from_secs(45);
const CARD_SEND_TIMEOUT: Duration = Duration::from_secs(10);
/// The live feature's messages a card may be behind by (~25 s of values); further behind, it gets the cache again.
const LIVE_QUEUE: usize = 256;
/// A card's messages are `{"t":"watch",…}`: a few bytes.
const CARD_MESSAGE_MAX: usize = 4096;
/// A name resolution gives up after this long; targets are resolved again every RESOLVE_EVERY, every RESOLVE_RETRY
/// while one has no address.
const RESOLVE_TIMEOUT: Duration = Duration::from_secs(5);
const RESOLVE_RETRY: Duration = Duration::from_secs(5);
const RESOLVE_EVERY: Duration = Duration::from_secs(60);

struct Source {
    cid: [u8; e131::CID_SIZE],
    address: IpAddr,
    /// As the packets carry it: copied only when it changes
    name: Vec<u8>,
    priority: u8,
    last_at: Instant,
}

#[derive(Default)]
struct Stats {
    packets: u64,   // shown
    forwarded: u64, // datagrams sent to the targets
    overflow: u64,  // datagrams not sent: more than the pacing lets through (a sender above max_fps)
    kept_out: u64,  // E1.31 of our universes that the arbitration did not show
    frames: u64,
}

#[derive(Default)]
struct Rate {
    packets: u64,
    frames: u64,
    pps: u64,
    fps: u64,
}

struct Inner {
    frame: Vec<u8>,
    dirty: bool,
    stats: Stats,
    rate: Rate,
    arbiter: Arbiter,
    sources: BTreeMap<[u8; e131::CID_SIZE], Source>, // by CID
    /// Per universe, when a packet of a source kept out was last forwarded.
    kept_out_forwarded: Vec<Option<u32>>,
    /// When a new source was last logged, and the new ones not logged since.
    new_source_logged: Option<Instant>,
    new_sources_untold: u32,
    shown_cid: Option<[u8; e131::CID_SIZE]>, // last source logged as taking over
    targets: Vec<Target>,
}

/// One display: its arbitration, its frame and its cards.
struct Lane {
    display: Display,
    last_universe: u16,
    inner: Mutex<Inner>,
    frames: watch::Sender<Bytes>,
    active: watch::Sender<bool>,
    cards: AtomicUsize,
    /// Cards showing the paint mode (paint.rs connects to the device while there are some), its drawing and whether
    /// the relay has it.
    paint_watchers: watch::Sender<usize>,
    paint_frames: watch::Sender<Bytes>,
    paint_live: watch::Sender<bool>,
    /// Why the relay has no drawing, or "" (said to the watching cards).
    paint_problem: watch::Sender<String>,
    /// Cards showing a live effect (paint.rs subscribes to the device's live feature while there are some), the
    /// feature's messages as they come, and what a card arriving needs (live.rs).
    live_watchers: watch::Sender<usize>,
    live_messages: tokio::sync::broadcast::Sender<Bytes>,
    live_cache: Mutex<live::LiveCache>,
}

impl Lane {
    fn new(display: Display) -> Self {
        let lights = (display.width * display.height) as usize;
        let universes = e131::universe_count(lights);
        let targets = display
            .targets
            .iter()
            .map(|t| {
                let (host, port) = split_target(t);
                Target { host, port, address: None, failing: None, send_failures: 0, send_failing: 0 }
            })
            .collect();
        Self {
            last_universe: display.last_universe(),
            inner: Mutex::new(Inner {
                frame: vec![0; lights * 3],
                dirty: false,
                stats: Stats::default(),
                rate: Rate::default(),
                arbiter: Arbiter::new(display.universe, universes),
                sources: BTreeMap::new(),
                kept_out_forwarded: vec![None; universes],
                new_source_logged: None,
                new_sources_untold: 0,
                shown_cid: None,
                targets,
            }),
            frames: watch::channel(Bytes::new()).0,
            active: watch::channel(false).0,
            cards: AtomicUsize::new(0),
            paint_watchers: watch::channel(0).0,
            paint_frames: watch::channel(Bytes::new()).0,
            paint_live: watch::channel(false).0,
            paint_problem: watch::channel(String::new()).0,
            live_watchers: watch::channel(0).0,
            live_messages: tokio::sync::broadcast::channel(LIVE_QUEUE).0,
            live_cache: Mutex::new(live::LiveCache::default()),
            display,
        }
    }

    fn universes(&self) -> usize {
        usize::from(self.last_universe - self.display.universe) + 1
    }

    fn hello(&self, active: bool) -> String {
        json!({"t": "relay", "name": self.display.name, "width": self.display.width, "height": self.display.height,
            "active": active})
        .to_string()
    }
}

struct Shared {
    config: Config,
    start: Instant,
    lanes: Vec<Lane>,
    /// Not E1.31 data, or of no display's universes.
    ignored: std::sync::atomic::AtomicU64,
    /// From a machine allowed_sources does not list; and when that was last logged.
    refused: std::sync::atomic::AtomicU64,
    refused_logged: Mutex<Option<Instant>>,
    /// The pages whose cards were refused, logged once each.
    pages_refused: Mutex<Vec<String>>,
}

impl Shared {
    fn new(config: Config) -> Self {
        Self {
            start: Instant::now(),
            lanes: config.displays.iter().cloned().map(Lane::new).collect(),
            ignored: Default::default(),
            refused: Default::default(),
            refused_logged: Mutex::new(None),
            pages_refused: Mutex::new(Vec::new()),
            config,
        }
    }

    /// Milliseconds since the start, wrapping around (the arbiter's clock).
    fn now_ms(&self) -> u32 {
        self.start.elapsed().as_millis() as u32
    }

    /// A source is shown: it has neither terminated nor been silent for 2.5 s.
    fn active(&self, inner: &Inner) -> bool {
        inner.arbiter.live(self.now_ms())
    }

    fn lane(&self, name: Option<&str>) -> Option<&Lane> {
        match name {
            None => self.lanes.first(),
            Some(name) => self.lanes.iter().find(|lane| lane.display.slug() == config::slug(name)),
        }
    }
}

#[tokio::main(flavor = "current_thread")]
async fn main() {
    // ZS_OPTIONS_FILE: another options file, to try a configuration outside Home Assistant.
    let options_file = std::env::var("ZS_OPTIONS_FILE").unwrap_or_else(|_| "/data/options.json".into());
    let config = match Config::load(Path::new(&options_file), |name| std::env::var(name).ok()) {
        Ok(config) => config,
        Err(error) => {
            log(&format!("settings: {error}"));
            std::process::exit(2);
        }
    };
    let shared = Arc::new(Shared::new(config));

    let udp = match bind_udp(&shared) {
        Ok(udp) => udp,
        Err(error) => {
            log(&format!("udp: cannot listen on {}: {error}", shared.config.listen_port));
            std::process::exit(1);
        }
    };
    let out = UdpSocket::bind((Ipv4Addr::UNSPECIFIED, 0)).await.expect("udp: no socket to forward");
    let listener = match tokio::net::TcpListener::bind((Ipv4Addr::UNSPECIFIED, shared.config.ws_port)).await {
        Ok(listener) => listener,
        Err(error) => {
            log(&format!("http: cannot listen on {}: {error}", shared.config.ws_port));
            std::process::exit(1);
        }
    };
    let names: Vec<String> = shared.lanes.iter().map(|lane| format!("/ws/{}", lane.display.slug())).collect();
    let version = zilloscope_common::VERSION;
    log(&format!(
        "version {version}: WebSocket ws://0.0.0.0:{} {} (/ws: the first), status /status",
        shared.config.ws_port,
        names.join(" ")
    ));

    let out = Arc::new(out);
    let mut pacers = Vec::new();
    for index in 0..shared.lanes.len() {
        let (sender, packets) = tokio::sync::mpsc::channel(PACE_FRAMES * shared.lanes[index].universes());
        pacers.push(sender);
        tokio::spawn(pace(shared.clone(), index, packets, out.clone()));
    }
    tokio::spawn(receive(shared.clone(), udp, pacers));
    for index in 0..shared.lanes.len() {
        tokio::spawn(serve_frames(shared.clone(), index));
        tokio::spawn(paint::run(shared.clone(), index));
    }
    tokio::spawn(measure_rates(shared.clone()));
    // After the ports are open: a display that does not answer (.local, switched off) delays nothing
    tokio::spawn(keep_resolving(shared.clone()));

    let (sources, hosts) = (shared.config.allowed_sources.clone(), shared.config.host_names.clone());
    tokio::select! {
        _ = http::serve(listener, app(shared), sources, hosts) => log("http: the server stopped"),
        _ = shutdown_signal() => log("stopping"),
    }
}

/// The HTTP routes: the cards' WebSocket, the status, the galleries.
fn app(shared: Arc<Shared>) -> Router {
    Router::new()
        .route("/status", get(status))
        .route("/ws", get(websocket))
        .route("/ws/{display}", get(display_websocket))
        .route("/gallery/{display}", any(gallery::images).layer(DefaultBodyLimit::max(gallery::MAX_PNG + 1024)))
        .route("/gallery/{display}/{id}", any(gallery::image))
        .route("/icon", any(icons::first))
        .route("/icon/{display}", any(icons::named))
        .fallback(|| async { "Zilloscope relay: E1.31 proxy. WebSocket /ws/<display> (frames), GET /status.\n" })
        .with_state(shared)
}

/* ---- targets: resolved in the background, not for every packet */

/// Resolves every target at once, each within RESOLVE_TIMEOUT; true when all have an address.
async fn resolve_targets(shared: &Shared) -> bool {
    let all = shared.lanes.iter().map(resolve_lane);
    futures_util::future::join_all(all).await.into_iter().all(|resolved| resolved)
}

async fn resolve_lane(lane: &Lane) -> bool {
    let wanted: Vec<(String, u16)> =
        lane.inner.lock().unwrap().targets.iter().map(|t| (t.host.clone(), t.port)).collect();
    let lookups = wanted.iter().map(|(host, port)| async move {
        match tokio::time::timeout(RESOLVE_TIMEOUT, tokio::net::lookup_host((host.as_str(), *port))).await {
            Ok(Ok(addresses)) => addresses.into_iter().find(SocketAddr::is_ipv4).ok_or("no IPv4 address".to_string()),
            Ok(Err(error)) => Err(error.to_string()),
            Err(_) => Err(format!("no answer within {} s", RESOLVE_TIMEOUT.as_secs())),
        }
    });
    let found = futures_util::future::join_all(lookups).await;
    let mut inner = lane.inner.lock().unwrap();
    let mut resolved = true;
    for (target, found) in inner.targets.iter_mut().zip(found) {
        match found {
            Ok(address) => {
                if target.address != Some(address) || target.failing.is_some() {
                    log(&format!("target {}:{} -> {}", target.host, target.port, address.ip()));
                }
                target.address = Some(address);
                target.failing = None;
            }
            Err(error) => {
                // Logged when it starts failing, not at every try (the error may change from one try to the next:
                // no answer, then no address); the last address found is kept
                if target.failing.is_none() {
                    log(&format!("target {}: {error} (tried again every {} s)", target.host, RESOLVE_RETRY.as_secs()));
                }
                target.failing = Some(error);
                resolved = resolved && target.address.is_some();
            }
        }
    }
    resolved
}

async fn keep_resolving(shared: Arc<Shared>) {
    loop {
        let resolved = resolve_targets(&shared).await;
        tokio::time::sleep(if resolved { RESOLVE_EVERY } else { RESOLVE_RETRY }).await;
    }
}

/* ---- E1.31 in and out */

fn bind_udp(shared: &Shared) -> std::io::Result<UdpSocket> {
    let config = &shared.config;
    let socket = Socket::new(Domain::IPV4, Type::DGRAM, Some(Protocol::UDP))?;
    socket.set_reuse_address(true)?;
    socket.bind(&SocketAddr::from((Ipv4Addr::UNSPECIFIED, config.listen_port)).into())?;
    socket.set_nonblocking(true)?;
    let udp = UdpSocket::from_std(socket.into())?;
    let (mut joined, mut wanted, mut refused) = (0, 0, None);
    if config.multicast {
        for lane in &shared.lanes {
            for u in lane.display.universe..=lane.last_universe {
                let group = Ipv4Addr::new(239, 255, (u >> 8) as u8, (u & 255) as u8);
                wanted += 1;
                match udp.join_multicast_v4(group, Ipv4Addr::UNSPECIFIED) {
                    Ok(()) => joined += 1,
                    Err(error) => refused = refused.or(Some(error)), // unicast still works
                }
            }
        }
    }
    log(&format!(
        "E1.31 on UDP {}{}",
        config.listen_port,
        if config.multicast { format!(", multicast groups joined: {joined} of {wanted}") } else { String::new() },
    ));
    if let Some(error) = refused {
        // Linux allows 20 groups per socket by default (net.ipv4.igmp_max_memberships); without a multicast route,
        // none: the universes left out receive nothing from a multicast sender
        log(&format!(
            "warning: {} multicast group(s) not joined ({error}): their universes get only unicast \
             (net.ipv4.igmp_max_memberships, or a multicast route)",
            wanted - joined
        ));
    }
    for lane in &shared.lanes {
        let display = &lane.display;
        let targets: Vec<String> =
            lane.inner.lock().unwrap().targets.iter().map(|t| format!("{}:{}", t.host, t.port)).collect();
        log(&format!(
            "{}: universes {}-{} ({}x{}), forwarding to {}{}",
            display.name,
            display.universe,
            lane.last_universe,
            display.width,
            display.height,
            if targets.is_empty() { "nobody".to_string() } else { targets.join(", ") },
            if display.device_universe != display.universe {
                format!(" from universe {}", display.device_universe)
            } else {
                String::new()
            }
        ));
    }
    Ok(udp)
}

/// A packet for a display's targets, queued for its pacer.
struct Outgoing {
    packet: Vec<u8>,
    destinations: Vec<(usize, SocketAddr)>, // target index, address
}

async fn receive(shared: Arc<Shared>, udp: UdpSocket, pacers: Vec<tokio::sync::mpsc::Sender<Outgoing>>) {
    let mut buffer = [0u8; 1500];
    let mut renumbered = Vec::with_capacity(1500);
    let mut destinations: Vec<(usize, SocketAddr)> = Vec::new(); // target index, address
    loop {
        let (length, remote) = match udp.recv_from(&mut buffer).await {
            Ok(received) => received,
            Err(error) => {
                log(&format!("udp: {error}"));
                continue;
            }
        };
        let Some((index, outgoing)) =
            handle_packet(&shared, &buffer[..length], remote, Instant::now(), &mut renumbered, &mut destinations)
        else {
            continue;
        };
        if destinations.is_empty() {
            continue;
        }
        let queued = pacers[index].try_send(Outgoing { packet: outgoing.to_vec(), destinations: destinations.clone() });
        if queued.is_err() {
            shared.lanes[index].inner.lock().unwrap().stats.overflow += 1;
        }
    }
}

/// The time between two packets to a display: a frame of all its universes in PACE_SHARE of a frame's time.
fn pace_interval(max_fps: u32, universes: usize) -> Duration {
    Duration::from_secs_f64(PACE_SHARE / (f64::from(max_fps) * universes.max(1) as f64))
}

/// Sends a display's packets, in order, one every pace_interval: a frame's burst is spread over the frame's time.
/// A timer late by up to PACE_SLACK is caught up (a few packets at once); a longer silence starts afresh.
async fn pace(
    shared: Arc<Shared>,
    index: usize,
    mut packets: tokio::sync::mpsc::Receiver<Outgoing>,
    out: Arc<UdpSocket>,
) {
    let lane = &shared.lanes[index];
    let interval = pace_interval(shared.config.max_fps, lane.universes());
    let mut next = tokio::time::Instant::now();
    while let Some(Outgoing { packet, destinations }) = packets.recv().await {
        let now = tokio::time::Instant::now();
        if now > next + PACE_SLACK {
            next = now;
        } else if next > now {
            tokio::time::sleep_until(next).await;
        }
        next += interval;
        for &(target, destination) in &destinations {
            let sent = out.send_to(&packet, destination).await;
            let mut inner = lane.inner.lock().unwrap();
            if sent.is_ok() {
                inner.stats.forwarded += 1;
            }
            if let Some(target) = inner.targets.get_mut(target)
                && let Some(line) = send_outcome(target, sent.err())
            {
                log(&format!("{}: {line}", lane.display.name));
            }
        }
    }
}

/// A packet received from `remote` at `now`: sorted (refused, ignored, a display's), its source remembered, the
/// arbiter's decision taken and the frame changed. Some((display index, packet to send on)) when it goes on to the
/// display's targets, `destinations` (target index, address); the packet renumbered in `renumbered` when the
/// device's universes are not the display's input ones.
fn handle_packet<'a>(
    shared: &Shared,
    packet: &'a [u8],
    remote: SocketAddr,
    now: Instant,
    renumbered: &'a mut Vec<u8>,
    destinations: &mut Vec<(usize, SocketAddr)>,
) -> Option<(usize, &'a [u8])> {
    destinations.clear();
    if !shared.config.allowed_sources.permits(remote.ip()) {
        let refused = shared.refused.fetch_add(1, Ordering::Relaxed) + 1;
        let mut logged = shared.refused_logged.lock().unwrap();
        if logged.is_none_or(|at| at.elapsed() >= REFUSED_LOG_EVERY) {
            *logged = Some(Instant::now());
            log(&format!("udp: packets from {} refused (allowed_sources); {refused} in all", remote.ip()));
        }
        return None;
    }
    let Some((index, data)) =
        e131::parse(packet).and_then(|d| shared.config.display_of(d.universe).map(|index| (index, d)))
    else {
        shared.ignored.fetch_add(1, Ordering::Relaxed);
        return None;
    };
    let display = &shared.lanes[index].display;
    {
        let now_ms = shared.now_ms();
        let mut guard = shared.lanes[index].inner.lock().unwrap();
        let inner = &mut *guard;
        if !inner.sources.contains_key(&data.cid) {
            if inner.sources.len() >= MAX_SOURCES {
                let oldest = inner.sources.iter().min_by_key(|(_, s)| s.last_at).map(|(cid, _)| *cid);
                inner.sources.remove(&oldest.expect("a source"));
            }
            if inner.new_source_logged.is_none_or(|at| now - at >= NEW_SOURCE_LOG_EVERY) {
                let name = data.name();
                let shown = if name.is_empty() { "no name" } else { &name };
                let untold = std::mem::take(&mut inner.new_sources_untold);
                log(&format!(
                    "{}: stream from {} ({shown}, priority {}, CID {}){}",
                    display.name,
                    remote.ip(),
                    data.priority,
                    hex(&data.cid),
                    if untold > 0 { format!("; {untold} other new source(s) not logged") } else { String::new() }
                ));
                inner.new_source_logged = Some(now);
            } else {
                inner.new_sources_untold += 1;
            }
            let source = Source { cid: data.cid, address: remote.ip(), name: Vec::new(), priority: 0, last_at: now };
            inner.sources.insert(data.cid, source);
        }
        let source = inner.sources.get_mut(&data.cid).expect("just inserted");
        source.address = remote.ip();
        if source.name != data.source {
            source.name.clear();
            source.name.extend_from_slice(data.source);
        }
        source.priority = data.priority;
        source.last_at = now;
        match inner.arbiter.decide(&data, now_ms) {
            Decision::Ignore => {
                inner.stats.kept_out += 1;
                return None;
            }
            Decision::KeptOut => {
                // At most one per second and universe, whatever the sources (each could have its own CID)
                inner.stats.kept_out += 1;
                let last = &mut inner.kept_out_forwarded[(data.universe - display.universe) as usize];
                if last.is_some_and(|at| now_ms.wrapping_sub(at) < KEPT_OUT_FORWARD_MS) {
                    return None;
                }
                *last = Some(now_ms);
            }
            Decision::Ended => {}
            decision => {
                let take_over = decision == Decision::TakeOver;
                e131::apply(&data, display.universe, &mut inner.frame, take_over);
                inner.stats.packets += 1;
                inner.dirty = true;
                if take_over && inner.shown_cid != Some(data.cid) {
                    inner.shown_cid = Some(data.cid);
                    log(&format!(
                        "{}: source {} (priority {}) is shown",
                        display.name,
                        source_label(&data.name()),
                        data.priority
                    ));
                }
            }
        }
        destinations.extend(inner.targets.iter().enumerate().filter_map(|(i, t)| t.address.map(|a| (i, a))));
    }
    // Renumbered from the device's own universe when it differs from the display's input range.
    if display.device_universe == display.universe {
        Some((index, packet))
    } else {
        let universe = data.universe - display.universe + display.device_universe;
        renumbered.clear();
        renumbered.extend_from_slice(packet);
        e131::set_universe(renumbered, universe);
        Some((index, &renumbered[..]))
    }
}

/// Counts a send to `target`; the line to log when its sends start failing, or go through again.
fn send_outcome(target: &mut Target, error: Option<std::io::Error>) -> Option<String> {
    let name = format!("{}:{}", target.host, target.port);
    match error {
        Some(error) => {
            target.send_failures += 1;
            target.send_failing += 1;
            (target.send_failing == 1).then(|| format!("cannot send to {name}: {error}"))
        }
        None if target.send_failing > 0 => {
            let failed = std::mem::take(&mut target.send_failing);
            Some(format!("{name} reached again, after {failed} packet(s) not sent"))
        }
        None => None,
    }
}

fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

fn source_label(name: &str) -> &str {
    if name.is_empty() { "without a name" } else { name }
}

/* ---- frames to the cards */

async fn serve_frames(shared: Arc<Shared>, index: usize) {
    let lane = &shared.lanes[index];
    let mut every = tokio::time::interval(Duration::from_secs_f64(1.0 / shared.config.max_fps as f64));
    every.set_missed_tick_behavior(MissedTickBehavior::Skip);
    let mut was_active = false;
    loop {
        every.tick().await;
        let mut inner = lane.inner.lock().unwrap();
        inner.arbiter.expire(shared.now_ms()); // each frame: a source gone without its end packet stays gone
        let active = shared.active(&inner);
        if active != was_active {
            was_active = active;
            log(&format!("{}: stream {}", lane.display.name, if active { "started" } else { "stopped" }));
            lane.active.send_replace(active);
        }
        // Copied only for a card that listens: the frame stays to send (dirty) until one comes
        if !inner.dirty || lane.frames.receiver_count() == 0 {
            continue;
        }
        inner.dirty = false;
        inner.stats.frames += 1;
        lane.frames.send_replace(Bytes::copy_from_slice(&inner.frame));
    }
}

/// /ws: the first display's frames (cards of a single display relay).
async fn websocket(
    upgrade: WebSocketUpgrade,
    State(shared): State<Arc<Shared>>,
    ConnectInfo(remote): ConnectInfo<SocketAddr>,
    headers: HeaderMap,
) -> axum::response::Response {
    accept_card(upgrade, shared, 0, remote, &headers).await
}

/// /ws/<display>: that display's frames.
async fn display_websocket(
    upgrade: WebSocketUpgrade,
    UrlPath(name): UrlPath<String>,
    State(shared): State<Arc<Shared>>,
    ConnectInfo(remote): ConnectInfo<SocketAddr>,
    headers: HeaderMap,
) -> axum::response::Response {
    let Some(index) =
        shared.lane(Some(&name)).map(|lane| shared.lanes.iter().position(|l| std::ptr::eq(l, lane)).unwrap())
    else {
        return (axum::http::StatusCode::NOT_FOUND, format!("no display named {name}\n")).into_response();
    };
    accept_card(upgrade, shared, index, remote, &headers).await
}

/// A card's WebSocket: MAX_CARDS per display, small messages.
async fn accept_card(
    upgrade: WebSocketUpgrade,
    shared: Arc<Shared>,
    index: usize,
    remote: SocketAddr,
    headers: &HeaderMap,
) -> axum::response::Response {
    if let Some(origin) = refused_page(&shared.lanes[index], &shared.config.host_names, headers).await {
        let mut logged = shared.pages_refused.lock().unwrap();
        if !logged.contains(&origin) && logged.len() < MAX_PAGES_LOGGED {
            log(&format!(
                "{}: a card of the page {origin} refused (another machine's page)",
                shared.lanes[index].display.name
            ));
            logged.push(origin);
        }
        return (axum::http::StatusCode::FORBIDDEN, "a page of another machine\n").into_response();
    }
    if shared.lanes[index].cards.load(Ordering::SeqCst) >= MAX_CARDS {
        let message = format!("{MAX_CARDS} cards already watch this display\n");
        return (axum::http::StatusCode::SERVICE_UNAVAILABLE, message).into_response();
    }
    upgrade
        .max_message_size(CARD_MESSAGE_MAX)
        .max_frame_size(CARD_MESSAGE_MAX)
        .on_upgrade(move |socket| card(socket, shared, index, remote))
        .into_response()
}

/// The origin of a page that may not watch the display's frames, None when it may. A client without an Origin (not
/// a browser) may; so may the display's own page (gallery::page_hosts), and a page of this machine: one whose host
/// is the one the request came to, or a name of this machine (http::serve has checked the request's) that resolves
/// to one of its addresses (Home Assistant opened by another of its names, or by its address). A page of another
/// site, opened in a browser of the network, may not follow what the display shows; its name is never resolved.
async fn refused_page(lane: &Lane, hosts: &Hosts, headers: &HeaderMap) -> Option<String> {
    let origin = headers.get(header::ORIGIN).and_then(|value| value.to_str().ok())?;
    let host = gallery::origin_host(origin);
    let asked = headers
        .get(header::HOST)
        .and_then(|value| value.to_str().ok())
        .and_then(|h| gallery::origin_host(&format!("http://{h}")));
    let allowed = match (host, asked) {
        (Some(host), _) if gallery::page_hosts(lane).contains(&host) => true,
        (Some(host), Some(asked)) => host == asked || (hosts.knows(&host) && same_machine(&host, &asked).await),
        _ => false,
    };
    (!allowed).then(|| origin.to_string())
}

/// Whether two host names (or addresses) share an address, each resolved within PAGE_RESOLVE_TIMEOUT.
async fn same_machine(one: &str, other: &str) -> bool {
    async fn addresses(host: &str) -> Vec<IpAddr> {
        let found = tokio::time::timeout(PAGE_RESOLVE_TIMEOUT, tokio::net::lookup_host((host, 0))).await;
        found.ok().and_then(Result::ok).map(|all| all.map(|a| a.ip()).collect()).unwrap_or_default()
    }
    let (one, other) = tokio::join!(addresses(one), addresses(other));
    one.iter().any(|address| other.contains(address))
}

/// Sends to a card within CARD_SEND_TIMEOUT: false when it failed or took too long (the card is dropped).
async fn send(socket: &mut WebSocket, message: Message) -> bool {
    matches!(tokio::time::timeout(CARD_SEND_TIMEOUT, socket.send(message)).await, Ok(Ok(())))
}

/// One card: the latest frame only, so that a slow card gets fewer frames instead of a growing queue. A card that
/// shows the paint mode says so (`{"t":"watch","paint":true}`, false when it no longer does): it then gets the
/// drawing (paint.rs), after `{"t":"paint","live":true}`. Pinged every CARD_PING: a card that has said nothing (nor
/// answered a ping) for CARD_SILENCE is gone (a tablet off the Wi-Fi does not close its connection), and so is one
/// that takes more than CARD_SEND_TIMEOUT to take a message.
async fn card(mut socket: WebSocket, shared: Arc<Shared>, index: usize, remote: SocketAddr) {
    let lane = &shared.lanes[index];
    let connected = lane.cards.fetch_add(1, Ordering::SeqCst) + 1;
    log(&format!("{}: card connected from {} ({connected} connected)", lane.display.name, remote.ip()));
    let mut frames = lane.frames.subscribe();
    let mut active = lane.active.subscribe();
    let mut paint_frames = lane.paint_frames.subscribe();
    let mut paint_live = lane.paint_live.subscribe();
    let mut paint_problem = lane.paint_problem.subscribe();
    let mut live_messages = lane.live_messages.subscribe();
    let mut watching = false;
    let mut watching_live = false; // only for a card that reads the byte before each frame (tagged)
    let mut tagged = false; // the card reads the byte that says what a frame is
    let mut told_live = false; // the last paint state sent: the drawing only after live, as the card expects
    let mut ping = tokio::time::interval(CARD_PING);
    ping.tick().await;
    let mut heard = Instant::now();
    let mut why = "left";
    frames.mark_unchanged();
    let hello = lane.hello(*active.borrow_and_update());
    if send(&mut socket, Message::Text(hello.into())).await {
        loop {
            tokio::select! {
                changed = frames.changed() => {
                    if changed.is_err() { break; }
                    let frame = frames.borrow_and_update().clone();
                    if !send(&mut socket, binary(STREAM_FRAME, &frame, tagged)).await { why = "too slow"; break; }
                }
                changed = active.changed() => {
                    if changed.is_err() { break; }
                    let hello = lane.hello(*active.borrow_and_update());
                    if !send(&mut socket, Message::Text(hello.into())).await { why = "too slow"; break; }
                }
                changed = paint_live.changed(), if watching => {
                    if changed.is_err() { break; }
                    let live = *paint_live.borrow_and_update();
                    if live == told_live { continue; }
                    told_live = live;
                    let hello = paint_hello(live, &paint_problem.borrow_and_update());
                    if !send(&mut socket, Message::Text(hello.into())).await { why = "too slow"; break; }
                }
                changed = paint_problem.changed(), if watching => {
                    if changed.is_err() { break; }
                    let hello = paint_hello(told_live, &paint_problem.borrow_and_update());
                    if !send(&mut socket, Message::Text(hello.into())).await { why = "too slow"; break; }
                }
                changed = paint_frames.changed(), if watching => {
                    if changed.is_err() { break; }
                    let frame = paint_frames.borrow_and_update().clone();
                    if frame.is_empty() || !*lane.paint_live.borrow() { continue; }
                    if !told_live {
                        told_live = true;
                        if !send(&mut socket, Message::Text(paint_hello(true, "").into())).await { why = "too slow"; break; }
                    }
                    if !send(&mut socket, binary(PAINT_FRAME, &frame, tagged)).await { why = "too slow"; break; }
                }
                received = live_messages.recv(), if watching_live => {
                    let messages = match received {
                        Ok(message) => vec![message],
                        // Too far behind: what a card arriving gets, then on from there
                        Err(tokio::sync::broadcast::error::RecvError::Lagged(_)) => lane.live_cache.lock().unwrap().messages(),
                        Err(tokio::sync::broadcast::error::RecvError::Closed) => break,
                    };
                    let mut sent = true;
                    for message in &messages {
                        sent = sent && send(&mut socket, binary(LIVE_MESSAGE, message, true)).await;
                    }
                    if !sent { why = "too slow"; break; }
                }
                _ = ping.tick() => {
                    if heard.elapsed() >= CARD_SILENCE { why = "silent"; break; }
                    if !send(&mut socket, Message::Ping(Bytes::new())).await { why = "too slow"; break; }
                }
                message = socket.recv() => {
                    heard = Instant::now();
                    match message {
                        None | Some(Err(_)) | Some(Ok(Message::Close(_))) => break,
                        Some(Ok(Message::Text(text))) => {
                            if frames_request(&text) { tagged = true; continue; }
                            let Some(request) = watch_request(&text) else { continue };
                            if let Some(wanted) = request.live.filter(|&wanted| wanted != watching_live && tagged) {
                                watching_live = wanted;
                                lane.live_watchers.send_modify(|count| if wanted { *count += 1 } else { *count -= 1 });
                                if wanted {
                                    // From now on, and at once what the relay keeps (a message in both: the mirror
                                    // takes it once)
                                    live_messages = lane.live_messages.subscribe();
                                    let kept = lane.live_cache.lock().unwrap().messages();
                                    let mut sent = true;
                                    for message in &kept {
                                        sent = sent && send(&mut socket, binary(LIVE_MESSAGE, message, true)).await;
                                    }
                                    if !sent { why = "too slow"; break; }
                                }
                            }
                            let Some(wanted) = request.paint else { continue };
                            if wanted == watching { continue; }
                            watching = wanted;
                            lane.paint_watchers.send_modify(|count| if wanted { *count += 1 } else { *count -= 1 });
                            if wanted {
                                // What the relay already has, at once
                                let live = *paint_live.borrow_and_update();
                                let frame = paint_frames.borrow_and_update().clone();
                                told_live = live;
                                let hello = paint_hello(live, &paint_problem.borrow_and_update());
                                if !send(&mut socket, Message::Text(hello.into())).await { why = "too slow"; break; }
                                if live && !frame.is_empty() && !send(&mut socket, binary(PAINT_FRAME, &frame, tagged)).await {
                                    why = "too slow";
                                    break;
                                }
                            }
                        }
                        Some(Ok(_)) => {} // pong, binary
                    }
                }
            }
        }
    }
    if watching {
        lane.paint_watchers.send_modify(|count| *count -= 1);
    }
    if watching_live {
        lane.live_watchers.send_modify(|count| *count -= 1);
    }
    let connected = lane.cards.fetch_sub(1, Ordering::SeqCst) - 1;
    log(&format!("{}: card {why} ({connected} connected)", lane.display.name));
}

/// What a card watches, each said or not: `{"t":"watch","paint":<bool>,"live":<bool>}`.
#[derive(Debug, PartialEq)]
struct WatchRequest {
    paint: Option<bool>,
    live: Option<bool>,
}

/// A card's `{"t":"watch",…}`, if it says something.
fn watch_request(text: &str) -> Option<WatchRequest> {
    let message: serde_json::Value = serde_json::from_str(text).ok()?;
    let request = WatchRequest { paint: message["paint"].as_bool(), live: message["live"].as_bool() };
    (message["t"] == "watch" && (request.paint.is_some() || request.live.is_some())).then_some(request)
}

/// `{"t":"frames","tagged":true}` from a card: it reads the byte before each frame.
fn frames_request(text: &str) -> bool {
    serde_json::from_str::<serde_json::Value>(text).is_ok_and(|m| m["t"] == "frames" && m["tagged"] == true)
}

/// The first byte of a frame to a card that reads it: what the frame is.
const STREAM_FRAME: u8 = 0;
const PAINT_FRAME: u8 = 1;
/// Not a frame: a message of the device's live feature, as it came (live.rs).
const LIVE_MESSAGE: u8 = 2;

/// A frame to a card: after the byte that says what it is if the card reads it, alone otherwise.
fn binary(kind: u8, frame: &Bytes, tagged: bool) -> Message {
    if !tagged {
        return Message::Binary(frame.clone());
    }
    let mut data = Vec::with_capacity(frame.len() + 1);
    data.push(kind);
    data.extend_from_slice(frame);
    Message::Binary(data.into())
}

fn paint_hello(live: bool, problem: &str) -> String {
    if problem.is_empty() {
        json!({"t": "paint", "live": live}).to_string()
    } else {
        json!({"t": "paint", "live": live, "problem": problem}).to_string()
    }
}

/* ---- status */

async fn measure_rates(shared: Arc<Shared>) {
    let mut every = tokio::time::interval(Duration::from_secs(1));
    let mut at = Instant::now();
    loop {
        every.tick().await;
        let seconds = at.elapsed().as_secs_f64().max(0.001);
        at = Instant::now();
        for lane in &shared.lanes {
            let mut inner = lane.inner.lock().unwrap();
            inner.sources.retain(|_, source| source.last_at.elapsed() < SOURCE_FORGOTTEN);
            let (packets, frames) = (inner.stats.packets, inner.stats.frames);
            inner.rate.pps = ((packets - inner.rate.packets) as f64 / seconds).round() as u64;
            inner.rate.fps = ((frames - inner.rate.frames) as f64 / seconds).round() as u64;
            inner.rate.packets = packets;
            inner.rate.frames = frames;
        }
    }
}

async fn status(State(shared): State<Arc<Shared>>) -> impl IntoResponse {
    let displays: Vec<_> = shared.lanes.iter().map(|lane| lane_status(&shared, lane)).collect();
    // One display: its fields at the top level too, as the older single display relay served them.
    let mut body = match &displays[..] {
        [only] => only.clone(),
        _ => json!({}),
    };
    body["displays"] = json!(displays);
    body["ignored"] = json!(shared.ignored.load(Ordering::Relaxed));
    body["refused"] = json!(shared.refused.load(Ordering::Relaxed));
    (
        // No CORS header: a page of another site cannot read the sources' CIDs (enough to cut their stream)
        [(header::CONTENT_TYPE, "application/json")],
        serde_json::to_string_pretty(&body).unwrap_or_default(),
    )
}

fn lane_status(shared: &Shared, lane: &Lane) -> serde_json::Value {
    let inner = lane.inner.lock().unwrap();
    let display = &lane.display;
    json!({
        "name": display.name,
        "ws": format!("/ws/{}", display.slug()),
        "active": shared.active(&inner),
        "width": display.width,
        "height": display.height,
        "universes": [display.universe, lane.last_universe],
        "device_universe": display.device_universe,
        "gallery": display.gallery,
        "paint": json!({"watchers": *lane.paint_watchers.borrow(), "live": *lane.paint_live.borrow(),
            "problem": *lane.paint_problem.borrow(),
            "web": display.web_address().map(|(host, port)| format!("{host}:{port}"))}),
        "live": json!({"watchers": *lane.live_watchers.borrow(), "kept": lane.live_cache.lock().unwrap().len()}),
        "packets_per_second": inner.rate.pps,
        "frames_per_second": inner.rate.fps,
        "packets": inner.stats.packets,
        "forwarded": inner.stats.forwarded,
        "overflow": inner.stats.overflow,
        "kept_out": inner.stats.kept_out,
        "sources": inner.sources.iter().map(|(cid, s)| json!({
            "cid": hex(cid),
            "address": s.address.to_string(),
            "name": String::from_utf8_lossy(&s.name),
            "priority": s.priority,
            "shown": inner.arbiter.shows(&s.cid, shared.now_ms()),
            "seconds_ago": s.last_at.elapsed().as_secs_f64().round() as u64,
        })).collect::<Vec<_>>(),
        "targets": inner.targets.iter().map(|t| json!({
            "target": format!("{}:{}", t.host, t.port),
            "address": t.address.map(|a| a.ip().to_string()),
            "send_failures": t.send_failures,
        })).collect::<Vec<_>>(),
        "cards": lane.cards.load(Ordering::SeqCst),
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn frames_tagged_for_the_cards_that_ask() {
        assert!(frames_request(r#"{"t":"frames","tagged":true}"#));
        assert!(!frames_request(r#"{"t":"frames","tagged":false}"#));
        assert!(!frames_request(r#"{"t":"watch","paint":true}"#));
        assert!(!frames_request("not json"));
        let frame = Bytes::from_static(&[7, 8, 9]);
        assert_eq!(binary(PAINT_FRAME, &frame, true), Message::Binary(Bytes::from_static(&[1, 7, 8, 9])));
        assert_eq!(binary(STREAM_FRAME, &frame, true), Message::Binary(Bytes::from_static(&[0, 7, 8, 9])));
        assert_eq!(
            binary(PAINT_FRAME, &frame, false),
            Message::Binary(frame.clone()),
            "an older card: the frame alone"
        );
    }

    #[test]
    fn pace_spreads_a_frame_over_most_of_its_time() {
        // Megazillo: 73 universes at 30 fps, a packet every 365 us, the frame sent in 26.7 ms of its 33.3
        let interval = pace_interval(30, 73);
        assert_eq!(interval.as_micros(), 365);
        assert!((interval * 73).as_secs_f64() < 1.0 / 30.0);
        assert_eq!(pace_interval(30, 0), pace_interval(30, 1));
    }

    #[tokio::test]
    async fn cards_of_other_machines_pages_refused() {
        let display = Display { name: "Zillo".into(), targets: vec!["zillominee.local".into()], ..Display::default() };
        let lane = Lane::new(display);
        let headers = |origin: Option<&str>, host: &str| {
            let mut headers = HeaderMap::new();
            headers.insert(header::HOST, host.parse().unwrap());
            if let Some(origin) = origin {
                headers.insert(header::ORIGIN, origin.parse().unwrap());
            }
            headers
        };
        let refused = |origin, host| {
            let headers = headers(origin, host);
            let lane = &lane;
            async move { refused_page(lane, &Hosts::default(), &headers).await }
        };
        assert_eq!(refused(None, "ha.local:8771").await, None, "not a browser");
        assert_eq!(refused(Some("http://ha.local:8123"), "ha.local:8771").await, None, "Home Assistant's page");
        assert_eq!(refused(Some("http://127.0.0.1:8123"), "localhost:8771").await, None, "another name of the machine");
        assert_eq!(refused(Some("http://zillominee.local"), "ha.local:8771").await, None, "the display's page");
        assert_eq!(refused(Some("http://[::1]:8123"), "[::1]:8771").await, None);
        let foreign = refused(Some("https://evil.example"), "127.0.0.1:8771").await;
        assert_eq!(foreign.as_deref(), Some("https://evil.example"));
        assert!(refused(Some("null"), "ha.local:8771").await.is_some(), "a page without an origin of its own");
        // A name that is not this machine's is never resolved (it could have been made to point here)
        assert!(refused(Some("http://localtest.me:8123"), "127.0.0.1:8771").await.is_some(), "not resolved");
    }

    #[test]
    fn send_failures_logged_when_they_start_and_end() {
        let mut target = Target {
            host: "dev.local".into(),
            port: 5568,
            address: None,
            failing: None,
            send_failures: 0,
            send_failing: 0,
        };
        let unreachable = || Some(std::io::Error::from(std::io::ErrorKind::HostUnreachable));
        assert_eq!(send_outcome(&mut target, None), None);
        let first = send_outcome(&mut target, unreachable()).expect("the first failure is logged");
        assert!(first.starts_with("cannot send to dev.local:5568: "), "{first}");
        assert_eq!(send_outcome(&mut target, unreachable()), None, "not the next ones");
        assert_eq!(
            send_outcome(&mut target, None).as_deref(),
            Some("dev.local:5568 reached again, after 2 packet(s) not sent")
        );
        assert_eq!(send_outcome(&mut target, None), None);
        assert_eq!((target.send_failures, target.send_failing), (2, 0));
    }

    #[test]
    fn paint_state_with_its_problem() {
        assert_eq!(paint_hello(true, ""), r#"{"live":true,"t":"paint"}"#);
        let told: serde_json::Value = serde_json::from_str(&paint_hello(false, "protocol version 1")).unwrap();
        assert_eq!(told, json!({"t": "paint", "live": false, "problem": "protocol version 1"}));
        assert_eq!(watch_request(r#"{"t":"watch","paint":true}"#).and_then(|w| w.paint), Some(true));
        assert_eq!(watch_request(r#"{"t":"watch"}"#), None, "nothing said");
    }

    /* ---- the packet loop and the HTTP routes, with a display of the Zillominee's size */

    use std::net::SocketAddrV4;

    use futures_util::{SinkExt, StreamExt};
    use tokio::io::{AsyncReadExt, AsyncWriteExt};
    use tokio_tungstenite::tungstenite;
    use tokio_tungstenite::tungstenite::client::IntoClientRequest;

    const TARGET: SocketAddr = SocketAddr::V4(SocketAddrV4::new(Ipv4Addr::new(127, 0, 0, 1), 6568));

    /// The relay of one display, "Mini" (35 x 25, universes 101 to 106 in, 1 to 6 out, with a gallery), its target
    /// resolved; `options`: more shared options.
    fn relay(options: &str) -> Arc<Shared> {
        static FILES: AtomicUsize = AtomicUsize::new(0); // one file per call: the tests run at once
        let number = FILES.fetch_add(1, Ordering::SeqCst);
        let file = std::env::temp_dir().join(format!("zilloscope-relay-test-{}-{number}", std::process::id()));
        std::fs::write(
            &file,
            format!(
                r#"{{"displays": [{{"name": "Mini", "target": "127.0.0.1:6568", "width": 35,
            "height": 25, "universe": 101, "device_universe": 1, "gallery": true}}] {options}}}"#
            ),
        )
        .unwrap();
        let shared = Arc::new(Shared::new(Config::load(&file, |_| None).unwrap()));
        shared.lanes[0].inner.lock().unwrap().targets[0].address = Some(TARGET);
        shared
    }

    fn packet(universe: u16, cid: u8, priority: u8, options: u8) -> Vec<u8> {
        let mut p = Vec::new();
        e131::write_packet(&mut p, &[cid; e131::CID_SIZE], "test", priority, universe, 0, options, &[200; 510]);
        p
    }

    /// handle_packet's answer: the universe of the packet sent on, and its destinations; None when not sent on.
    fn handle(shared: &Shared, packet: &[u8], from: &str) -> Option<(u16, Vec<(usize, SocketAddr)>)> {
        let (mut renumbered, mut destinations) = (Vec::new(), Vec::new());
        let remote = SocketAddr::new(from.parse().unwrap(), 5568);
        let sent = handle_packet(shared, packet, remote, Instant::now(), &mut renumbered, &mut destinations);
        sent.map(|(index, out)| {
            assert_eq!(index, 0);
            (e131::parse(out).unwrap().universe, destinations)
        })
    }

    #[test]
    fn packets_sorted_renumbered_and_sent_on() {
        let shared = relay("");
        // A display's packet: shown, and sent on from the device's own universe
        assert_eq!(handle(&shared, &packet(102, 1, 100, 0), "192.168.1.5"), Some((2, vec![(0, TARGET)])));
        {
            let inner = shared.lanes[0].inner.lock().unwrap();
            assert!(inner.dirty && inner.stats.packets == 1);
            assert_eq!(inner.frame[170 * 3], 200, "universe 102 carries lights 170 to 339");
            assert_eq!(inner.sources[&[1; e131::CID_SIZE]].name, b"test");
        }
        // Another display's universe, or not E1.31: ignored
        assert_eq!(handle(&shared, &packet(107, 1, 100, 0), "192.168.1.5"), None);
        assert_eq!(handle(&shared, b"not E1.31", "192.168.1.5"), None);
        assert_eq!(shared.ignored.load(Ordering::Relaxed), 2);
        // A lower priority, kept out: sent on at most once a second per universe (the device keeps its own view)
        assert_eq!(handle(&shared, &packet(102, 2, 50, 0), "192.168.1.6").map(|(u, _)| u), Some(2));
        assert_eq!(handle(&shared, &packet(102, 2, 50, 0), "192.168.1.6"), None);
        assert_eq!(shared.lanes[0].inner.lock().unwrap().stats.kept_out, 2);
        // The shown source ends: its end goes on to the device
        let end = packet(102, 1, 100, e131::OPTION_STREAM_TERMINATED);
        assert_eq!(handle(&shared, &end, "192.168.1.5").map(|(u, _)| u), Some(2));
    }

    #[test]
    fn packets_of_unlisted_machines_refused() {
        let shared = relay(r#", "allowed_sources": "10.0.0.0/8""#);
        assert_eq!(handle(&shared, &packet(101, 1, 100, 0), "192.168.1.5"), None);
        assert_eq!(shared.refused.load(Ordering::Relaxed), 1);
        assert!(handle(&shared, &packet(101, 1, 100, 0), "10.1.2.3").is_some());
        assert!(handle(&shared, &packet(101, 3, 100, 0), "127.0.0.1").is_some(), "the cast, on the loopback");
    }

    /// The relay's HTTP server on a free port.
    async fn serve(shared: Arc<Shared>) -> SocketAddr {
        let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
        let address = listener.local_addr().unwrap();
        tokio::spawn(http::serve(listener, app(shared), Default::default(), Default::default()));
        address
    }

    /// One HTTP/1.1 request; the whole answer.
    async fn request(address: SocketAddr, head: &str, body: &[u8]) -> String {
        let mut stream = tokio::net::TcpStream::connect(address).await.unwrap();
        let head = format!("{head}\r\nHost: 127.0.0.1\r\nContent-Length: {}\r\nConnection: close\r\n\r\n", body.len());
        stream.write_all(head.as_bytes()).await.unwrap();
        stream.write_all(body).await.unwrap();
        let mut answer = Vec::new();
        let _ = tokio::time::timeout(Duration::from_secs(5), stream.read_to_end(&mut answer)).await;
        String::from_utf8_lossy(&answer).into_owned()
    }

    #[tokio::test]
    async fn status_without_cors() {
        let address = serve(relay("")).await;
        let answer = request(address, "GET /status HTTP/1.1\r\nOrigin: https://evil.example", b"").await;
        assert!(answer.starts_with("HTTP/1.1 200"), "{answer}");
        assert!(!answer.to_ascii_lowercase().contains("access-control-allow-origin"), "{answer}");
        assert!(answer.contains("\"refused\": 0") && answer.contains("\"send_failures\": 0"), "{answer}");
    }

    #[tokio::test]
    async fn a_card_gets_its_hello_then_the_frames() {
        let shared = relay("");
        let address = serve(shared.clone()).await;
        tokio::spawn(serve_frames(shared.clone(), 0));
        let (mut card, _) = tokio_tungstenite::connect_async(format!("ws://{address}/ws/mini")).await.unwrap();
        let hello = card.next().await.unwrap().unwrap().into_text().unwrap();
        assert!(hello.contains(r#""name":"Mini""#) && hello.contains(r#""width":35"#), "{hello}");
        while shared.lanes[0].frames.receiver_count() == 0 {
            tokio::time::sleep(Duration::from_millis(10)).await;
        }
        assert!(handle(&shared, &packet(101, 1, 100, 0), "192.168.1.5").is_some());
        let frame = loop {
            match tokio::time::timeout(Duration::from_secs(5), card.next()).await.expect("a frame").unwrap().unwrap() {
                tungstenite::Message::Binary(frame) => break frame,
                tungstenite::Message::Text(text) => assert!(text.contains(r#""active":true"#), "{text}"),
                other => panic!("{other:?}"),
            }
        };
        assert_eq!((frame.len(), frame[0], frame[170 * 3]), (35 * 25 * 3, 200, 0));
        card.send(tungstenite::Message::Close(None)).await.unwrap();
        // A page of another site: refused before the WebSocket opens
        let mut foreign = format!("ws://{address}/ws/mini").into_client_request().unwrap();
        foreign.headers_mut().insert("Origin", "https://evil.example".parse().unwrap());
        match tokio_tungstenite::connect_async(foreign).await {
            Err(tungstenite::Error::Http(answer)) => assert_eq!(answer.status(), 403),
            other => panic!("{:?}", other.map(|_| ())),
        }
        let unknown = tokio_tungstenite::connect_async(format!("ws://{address}/ws/nothing")).await;
        assert!(matches!(unknown, Err(tungstenite::Error::Http(answer)) if answer.status() == 404));
    }

    /// A line of tests/relay-card/vectors.txt, shared with the card's and the page's tests: its kind and message.
    fn card_vector(name: &str) -> (String, String) {
        let text = include_str!("../../../tests/relay-card/vectors.txt");
        let line = text
            .lines()
            .find(|line| !line.starts_with('#') && line.split_whitespace().next() == Some(name))
            .unwrap_or_else(|| panic!("no {name} in tests/relay-card/vectors.txt"));
        let rest = line[name.len()..].trim_start();
        let (kind, message) = rest.split_once(char::is_whitespace).unwrap();
        (kind.to_string(), message.trim().to_string())
    }

    fn card_json(name: &str) -> serde_json::Value {
        let (kind, message) = card_vector(name);
        assert_eq!(kind, "text", "{name}");
        serde_json::from_str(&message).unwrap()
    }

    fn card_bytes(name: &str) -> Vec<u8> {
        let (kind, message) = card_vector(name);
        assert_eq!(kind, "binary", "{name}");
        let hex: String = message.split_whitespace().collect();
        (0..hex.len()).step_by(2).map(|i| u8::from_str_radix(&hex[i..i + 2], 16).unwrap()).collect()
    }

    /// The same keys, values of the same kind (an array: each item like the other's first).
    fn same_shape(value: &serde_json::Value, model: &serde_json::Value) -> bool {
        use serde_json::Value;
        match (value, model) {
            (Value::Object(a), Value::Object(b)) => {
                a.len() == b.len() && a.iter().all(|(key, v)| b.get(key).is_some_and(|m| same_shape(v, m)))
            }
            (Value::Array(a), Value::Array(b)) => b.first().is_none_or(|m| a.iter().all(|v| same_shape(v, m))),
            (Value::Number(_), Value::Number(_))
            | (Value::String(_), Value::String(_))
            | (Value::Bool(_), Value::Bool(_)) => true,
            _ => false,
        }
    }

    /// What the relay and the cards say to each other, as tests/relay-card/vectors.txt has it.
    #[test]
    fn card_messages() {
        let parsed = |text: String| serde_json::from_str::<serde_json::Value>(&text).unwrap();
        let shared = relay("");
        assert_eq!(parsed(shared.lanes[0].hello(false)), card_json("relay_hello"));
        assert_eq!(parsed(paint_hello(true, "")), card_json("paint_live"));
        assert_eq!(parsed(paint_hello(false, "protocol version 1")), card_json("paint_problem"));
        assert!(frames_request(&card_vector("frames_tagged").1));
        let watch = |paint, live| Some(WatchRequest { paint, live });
        assert_eq!(watch_request(&card_vector("watch_paint").1), watch(Some(true), None));
        assert_eq!(watch_request(&card_vector("watch_stop").1), watch(Some(false), None));
        assert_eq!(watch_request(&card_vector("watch_live").1), watch(None, Some(true)));
        assert_eq!(watch_request(&card_vector("watch_live_stop").1), watch(None, Some(false)));
        let frame = |kind, pixels: &'static [u8]| match binary(kind, &Bytes::from_static(pixels), true) {
            Message::Binary(data) => data.to_vec(),
            other => panic!("{other:?}"),
        };
        assert_eq!(frame(STREAM_FRAME, &[255, 0, 0, 0, 255, 0]), card_bytes("stream_frame"));
        assert_eq!(frame(PAINT_FRAME, &[0, 0, 255, 0, 0, 0]), card_bytes("paint_frame"));
        assert_eq!(frame(LIVE_MESSAGE, &[2, 42, 0, 1, 1, 0, 0, 0, 0]), card_bytes("live_message"));
        let mut differs = card_json("gallery_list");
        differs["images"][0]["saved"] = serde_json::json!("now");
        assert!(!same_shape(&differs, &card_json("gallery_list")), "a value of another kind");
    }

    #[tokio::test]
    async fn gallery_routes() {
        let folder = std::env::temp_dir().join(format!("zilloscope-relay-gallery-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&folder);
        gallery::TEST_ROOT.set(folder.clone()).unwrap();
        let address = serve(relay("")).await;
        let mut png = b"\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR".to_vec();
        png.extend(35u32.to_be_bytes());
        png.extend(25u32.to_be_bytes());
        png.extend([0; 8]);
        let post =
            "POST /gallery/mini?name=Caf%C3%A9 HTTP/1.1\r\nContent-Type: image/png\r\nOrigin: http://127.0.0.1:8080";
        let saved = request(address, post, &png).await;
        assert!(saved.starts_with("HTTP/1.1 201"), "{saved}");
        assert!(saved.contains("access-control-allow-origin: http://127.0.0.1:8080"), "the display's page: {saved}");
        let id = saved.split(r#""id":""#).nth(1).unwrap().split('"').next().unwrap().to_string();
        let listed = request(address, "GET /gallery/mini HTTP/1.1", b"").await;
        assert!(listed.contains(&id) && listed.contains("Café") && listed.contains(r#""width":35"#), "{listed}");
        let body: serde_json::Value = serde_json::from_str(listed.split_once("\r\n\r\n").unwrap().1).unwrap();
        assert!(same_shape(&body, &card_json("gallery_list")), "the list the page reads: {body}");
        let image = request(address, &format!("GET /gallery/mini/{id} HTTP/1.1"), b"").await;
        assert!(image.starts_with("HTTP/1.1 200") && image.contains("image/png"), "{image}");
        // Another site's page may not change it; a picture of another size is refused; too big too
        let foreign = post.replace("http://127.0.0.1:8080", "https://evil.example");
        assert!(request(address, &foreign, &png).await.starts_with("HTTP/1.1 403"));
        let mut small = png.clone();
        small[19] = 34;
        assert!(request(address, post, &small).await.starts_with("HTTP/1.1 422"));
        let big = [png.clone(), vec![0; gallery::MAX_PNG]].concat();
        assert!(request(address, post, &big).await.starts_with("HTTP/1.1 413"));
        let deleted = request(address, &format!("DELETE /gallery/mini/{id} HTTP/1.1"), b"").await;
        assert!(deleted.starts_with("HTTP/1.1 2"), "{deleted}");
        assert!(!request(address, "GET /gallery/mini HTTP/1.1", b"").await.contains(&id));
        assert!(request(address, "GET /gallery/nothing HTTP/1.1", b"").await.starts_with("HTTP/1.1 404"));
        let _ = std::fs::remove_dir_all(&folder);
    }
}
