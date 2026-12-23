//! The HTTP server of the add-on's programs (the relay, and the cast's renderers): axum's
//! router behind the limits that axum::serve does not set. It builds hyper without a timer, so that a client that
//! sends half of its headers holds its connection for ever, and it accepts every connection. Here:
//! - a request's headers must come within HEADER_TIMEOUT;
//! - MAX_CONNECTIONS at once: beyond, the next ones wait in the listen queue;
//! - each request carries ConnectInfo<SocketAddr>, as with into_make_service_with_connect_info;
//! - HTTP/1.1 with upgrades (the cards' WebSocket);
//! - from a machine `allowed_sources` does not list (but this one), only reading: GET, HEAD and OPTIONS (403 for
//!   the others);
//! - only for a name of this machine (options::Hosts, its Host header): 421 for another (DNS rebinding).

use std::net::{IpAddr, SocketAddr};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use axum::Router;
use axum::extract::State;
use axum::extract::{ConnectInfo, Request};
use axum::http::header;
use axum::http::{Method, StatusCode};
use axum::middleware::{Next, from_fn, from_fn_with_state};
use axum::response::{IntoResponse, Response};
use hyper_util::rt::{TokioIo, TokioTimer};
use hyper_util::service::TowerToHyperService;
use tokio::net::TcpListener;
use tokio::sync::Semaphore;

use crate::logging::log;
use crate::options::{Hosts, Sources};

pub const HEADER_TIMEOUT: Duration = Duration::from_secs(10);
pub const MAX_CONNECTIONS: usize = 64;

/// Serves `app` on `listener`, for ever (a failed accept is retried); requests that change something only from
/// `sources`; requests only for the names of `hosts`.
pub async fn serve(listener: TcpListener, app: Router, sources: Sources, hosts: Hosts) {
    let app = app.layer(from_fn_with_state(Arc::new(HostGuard { hosts, logged: Mutex::new(None) }), known_host));
    // The machine itself too (Home Assistant calls the cast at the machine's address)
    serve_within(listener, app, move |remote, local| remote == local || sources.permits(remote), HEADER_TIMEOUT).await
}

struct HostGuard {
    hosts: Hosts,
    logged: Mutex<Option<Instant>>, // the last refusal logged: one a minute at most
}

/// A request for a name that is not this machine's (a browser always sends Host): 421. Without Host, not a browser.
async fn known_host(State(guard): State<Arc<HostGuard>>, request: Request, next: Next) -> Response {
    let host = request.headers().get(header::HOST).map(|value| value.to_str().unwrap_or("?"));
    match host {
        Some(host) if !guard.hosts.knows(host) => {
            let mut logged = guard.logged.lock().unwrap();
            if logged.is_none_or(|at| at.elapsed() >= Duration::from_secs(60)) {
                *logged = Some(Instant::now());
                log(&format!("http: a request for {host} refused: not a name of this machine (add it to host_names)"));
            }
            (StatusCode::MISDIRECTED_REQUEST, "not a name of this machine (host_names)\n").into_response()
        }
        _ => next.run(request).await,
    }
}

/// A request from a machine outside allowed_sources: read only.
async fn read_only(request: Request, next: Next) -> Response {
    if matches!(*request.method(), Method::GET | Method::HEAD | Method::OPTIONS) {
        return next.run(request).await;
    }
    let from = request.extensions().get::<ConnectInfo<SocketAddr>>().map(|info| info.0.ip().to_string());
    log(&format!(
        "http: {} {} from {} refused (allowed_sources)",
        request.method(),
        request.uri().path(),
        from.unwrap_or_default()
    ));
    (StatusCode::FORBIDDEN, "not from this address (allowed_sources)\n").into_response()
}

/// `permitted(remote, local)`: whether a connection from `remote`, accepted at `local`, may change things.
async fn serve_within(
    listener: TcpListener,
    app: Router,
    permitted: impl Fn(IpAddr, IpAddr) -> bool,
    header_timeout: Duration,
) {
    let permits = Arc::new(Semaphore::new(MAX_CONNECTIONS));
    loop {
        let permit = permits.clone().acquire_owned().await.expect("the semaphore is never closed");
        let (stream, remote) = match listener.accept().await {
            Ok(accepted) => accepted,
            Err(_) => {
                // Out of descriptors, or a connection reset before it was accepted: try again shortly.
                tokio::time::sleep(Duration::from_millis(100)).await;
                continue;
            }
        };
        let local = stream.local_addr().map_or(remote.ip(), |local| local.ip());
        let app = if permitted(remote.ip(), local) { app.clone() } else { app.clone().layer(from_fn(read_only)) };
        let service = TowerToHyperService::new(app.layer(axum::Extension(ConnectInfo::<SocketAddr>(remote))));
        tokio::spawn(async move {
            let _permit = permit;
            let mut builder = hyper::server::conn::http1::Builder::new();
            builder.timer(TokioTimer::new()).header_read_timeout(header_timeout);
            let _ = builder.serve_connection(TokioIo::new(stream), service).with_upgrades().await;
        });
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use axum::routing::get;
    use tokio::io::{AsyncReadExt, AsyncWriteExt};
    use tokio::net::TcpStream;

    const SHORT: Duration = Duration::from_millis(1500);

    async fn server() -> SocketAddr {
        serve_permitting(true).await
    }

    /// The test server; `permitted`: whether its clients are among allowed_sources.
    async fn serve_permitting(permitted: bool) -> SocketAddr {
        let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
        let address = listener.local_addr().unwrap();
        let app = Router::new().route(
            "/who",
            get(|ConnectInfo(remote): ConnectInfo<SocketAddr>| async move { remote.ip().to_string() })
                .post(|| async { "changed" }),
        );
        tokio::spawn(serve_within(listener, app, move |_, _| permitted, SHORT));
        address
    }

    async fn ask(address: SocketAddr, method: &str) -> String {
        let mut stream = TcpStream::connect(address).await.unwrap();
        let request = format!("{method} /who HTTP/1.1\r\nHost: x\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        stream.write_all(request.as_bytes()).await.unwrap();
        read_all(&mut stream).await
    }

    #[tokio::test]
    async fn outside_allowed_sources_only_reading() {
        let outside = serve_permitting(false).await;
        assert!(ask(outside, "GET").await.starts_with("HTTP/1.1 200"));
        let refused = ask(outside, "POST").await;
        assert!(refused.starts_with("HTTP/1.1 403") && refused.contains("allowed_sources"), "{refused}");
        assert!(ask(server().await, "POST").await.ends_with("changed"));
    }

    async fn read_all(stream: &mut TcpStream) -> String {
        let mut answer = Vec::new();
        let _ = tokio::time::timeout(Duration::from_secs(2), stream.read_to_end(&mut answer)).await;
        String::from_utf8_lossy(&answer).to_string()
    }

    /// Only the names of this machine: a site whose name was made to point here (DNS rebinding) is refused.
    #[tokio::test]
    async fn only_for_a_name_of_this_machine() {
        let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
        let address = listener.local_addr().unwrap();
        let app = Router::new().route("/who", get(|| async { "here" }));
        let hosts = Hosts::parse(&serde_json::json!(["ha.lan"])).unwrap();
        tokio::spawn(serve(listener, app, Sources::default(), hosts));
        let asked = |host: &'static str| async move {
            let mut stream = TcpStream::connect(address).await.unwrap();
            let head = if host.is_empty() { String::new() } else { format!("Host: {host}\r\n") };
            let request = format!("GET /who HTTP/1.1\r\n{head}Connection: close\r\n\r\n");
            stream.write_all(request.as_bytes()).await.unwrap();
            read_all(&mut stream).await
        };
        assert!(asked("rebind.example:8771").await.starts_with("HTTP/1.1 421"));
        for known in ["127.0.0.1:8771", "homeassistant.local:8771", "ha.lan:8771"] {
            assert!(asked(known).await.ends_with("here"), "{known}");
        }
    }

    #[tokio::test]
    async fn answers_with_the_client_address() {
        let address = server().await;
        let mut stream = TcpStream::connect(address).await.unwrap();
        stream.write_all(b"GET /who HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n").await.unwrap();
        let answer = read_all(&mut stream).await;
        assert!(answer.starts_with("HTTP/1.1 200") && answer.ends_with("127.0.0.1"), "{answer}");
    }

    #[tokio::test]
    async fn half_sent_headers_are_dropped() {
        let address = server().await;
        let mut stream = TcpStream::connect(address).await.unwrap();
        stream.write_all(b"GET /who HTTP/1.1\r\nHost: x\r\n").await.unwrap();
        // Closed by the server after SHORT (0 bytes, or a 408 answer then the end), not held
        let answer = tokio::time::timeout(SHORT * 5, read_all(&mut stream)).await;
        assert!(answer.is_ok_and(|text| !text.contains("200")), "the connection is still held");
    }

    #[tokio::test]
    async fn connections_beyond_the_limit_wait() {
        let address = server().await;
        let mut held = Vec::new();
        for _ in 0..MAX_CONNECTIONS {
            held.push(TcpStream::connect(address).await.unwrap()); // connected, sends nothing yet
        }
        tokio::time::sleep(Duration::from_millis(100)).await;
        let mut late = TcpStream::connect(address).await.unwrap(); // in the listen queue
        late.write_all(b"GET /who HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n").await.unwrap();
        let mut buffer = [0u8; 64];
        let early = tokio::time::timeout(Duration::from_millis(100), late.read(&mut buffer)).await;
        assert!(early.is_err(), "served while {MAX_CONNECTIONS} connections are held");
        // The held ones are dropped after SHORT (no headers): the late one is served then
        let answer = read_all(&mut late).await;
        assert!(answer.starts_with("HTTP/1.1 200"), "{answer}");
    }
}
