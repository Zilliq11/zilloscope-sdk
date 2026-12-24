//! The playing side of the renderer: one media at a time, from commands (play, pause, resume, seek, stop) to frames
//! on the E1.31 sender. It runs as its own task; its status is published on a watch channel, with the number of the
//! last command applied, so that the one who sent a command can wait until it is applied.
//!
//! A media is shown until its end (video), until stopped (picture, looping GIF), or for the length of its sound (a
//! cover, from the file or from the metadata of a sound without a picture). Pausing stops ffmpeg and holds the last
//! frame (sent again about once a second, so receivers keep the stream); resuming starts ffmpeg again where it was
//! for a video of known length, from the start otherwise (a live stream goes on live). Between two media the display
//! keeps the last frame; the end of the stream (Stream_Terminated) is sent when nothing is played any more.

use std::future::Future;
use std::pin::Pin;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Mutex};
use std::time::Duration;

use tokio::sync::{mpsc, watch};
use tokio::task::JoinHandle;
use tokio::time::{Instant, MissedTickBehavior};

use crate::logging::log;
use crate::player::{self, Kind, Media, NOTHING_TO_SHOW, Output, Playback};
use crate::sender::{Sender, Stats};

#[derive(Debug, Clone, PartialEq)]
pub enum Command {
    /// Play `url` from `start` seconds; `art`: the picture to show for a sound without one.
    Play {
        url: String,
        art: Option<String>,
        start: f64,
    },
    Pause,
    Resume,
    /// To this many seconds, for a video of known length.
    Seek(f64),
    Stop,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Phase {
    Idle,
    /// Probing the media.
    Loading,
    Playing,
    Paused,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Status {
    /// The number of the last command applied.
    pub seq: u64,
    pub phase: Phase,
    /// What is shown, once known (playing or paused).
    pub kind: Option<Kind>,
    pub duration: Option<f64>,
    pub seekable: bool,
    /// Why the last media stopped, when it failed.
    pub error: Option<String>,
}

impl Status {
    /// Pausing means something: not for a picture.
    pub fn pausable(&self) -> bool {
        matches!(self.kind, Some(Kind::Video | Kind::Animated | Kind::Cover))
    }
}

/// Position in the media: `base` seconds, plus the time since `since` while it runs by the clock.
#[derive(Default, Clone, Copy)]
struct Clock {
    base: f64,
    since: Option<Instant>,
}

impl Clock {
    fn now(&self) -> f64 {
        self.base + self.since.map_or(0.0, |since| since.elapsed().as_secs_f64())
    }
}

/// The engine as seen from outside: commands in, status out.
pub struct Handle {
    commands: mpsc::UnboundedSender<(u64, Command)>,
    status: watch::Receiver<Status>,
    clock: Arc<Mutex<Clock>>,
    next: AtomicU64,
}

impl Handle {
    /// Sends `command`; its number, for `applied`.
    pub fn send(&self, command: Command) -> u64 {
        let seq = self.next.fetch_add(1, Ordering::Relaxed) + 1;
        let _ = self.commands.send((seq, command));
        seq
    }

    /// Sends `command` and waits until it is applied (at most a second: the engine does nothing long in between).
    pub async fn apply(&self, command: Command) {
        let seq = self.send(command);
        let mut status = self.status.clone();
        let _ = tokio::time::timeout(Duration::from_secs(1), status.wait_for(|s| s.seq >= seq)).await;
    }

    pub fn status(&self) -> Status {
        self.status.borrow().clone()
    }

    pub fn watch(&self) -> watch::Receiver<Status> {
        self.status.clone()
    }

    /// Seconds into the media shown.
    pub fn position(&self) -> f64 {
        self.clock.lock().unwrap().now()
    }
}

/// Starts the engine; it ends, and sends the end of the stream, when the handle is dropped. The task gives the
/// sender's counts.
pub fn start(sender: Sender, output: Output) -> (Handle, JoinHandle<Stats>) {
    let (commands, receiver) = mpsc::unbounded_channel();
    let first = Status { seq: 0, phase: Phase::Idle, kind: None, duration: None, seekable: false, error: None };
    let (status, watcher) = watch::channel(first);
    let clock = Arc::new(Mutex::new(Clock::default()));
    let engine = Engine {
        sender,
        output,
        status,
        clock: clock.clone(),
        media: None,
        probing: None,
        start_at: 0.0,
        playback: None,
        hold_end: None,
    };
    let task = tokio::spawn(engine.run(receiver));
    (Handle { commands, status: watcher, clock, next: AtomicU64::new(0) }, task)
}

type Probing = Pin<Box<dyn Future<Output = Result<Media, String>> + Send>>;

struct Engine {
    sender: Sender,
    output: Output,
    status: watch::Sender<Status>,
    clock: Arc<Mutex<Clock>>,
    /// What ffmpeg shows (for a sound with a cover in its metadata: that cover, for the sound's length).
    media: Option<Media>,
    probing: Option<Probing>,
    start_at: f64,
    playback: Option<Playback>,
    /// When a cover has been shown for the length of its sound.
    hold_end: Option<Instant>,
}

/// What to show for `url`: its pictures, or the `art` of a sound without any.
async fn what_to_show(url: String, art: Option<String>) -> Result<Media, String> {
    let media = player::probe(&url).await?;
    if media.kind != Kind::Audio {
        return Ok(media);
    }
    let Some(art) = art else { return Err(format!("{url}: {NOTHING_TO_SHOW}")) };
    let picture = player::probe(&art).await.map_err(|error| format!("cover {error}"))?;
    Ok(Media { url: picture.url, kind: Kind::Cover, duration: media.duration })
}

async fn next_frame(playback: &mut Option<Playback>) -> Result<bool, String> {
    match playback {
        Some(playback) => playback.next_frame().await,
        None => std::future::pending().await,
    }
}

async fn probed(probing: &mut Option<Probing>) -> Result<Media, String> {
    match probing {
        Some(probing) => probing.await,
        None => std::future::pending().await,
    }
}

async fn until(at: Option<Instant>) {
    match at {
        Some(at) => tokio::time::sleep_until(at).await,
        None => std::future::pending().await,
    }
}

pub fn frame_clock(fps: u32) -> tokio::time::Interval {
    let mut every = tokio::time::interval(Duration::from_secs_f64(1.0 / fps.max(1) as f64));
    every.set_missed_tick_behavior(MissedTickBehavior::Skip);
    every
}

impl Engine {
    async fn run(mut self, mut commands: mpsc::UnboundedReceiver<(u64, Command)>) -> Stats {
        let mut every = frame_clock(self.output.fps);
        loop {
            let holding = self.playback.is_none();
            tokio::select! {
                command = commands.recv() => {
                    let Some((seq, command)) = command else { break };
                    self.apply(command).await;
                    self.status.send_modify(|s| s.seq = seq);
                }
                media = probed(&mut self.probing) => {
                    self.probing = None;
                    self.loaded(media).await;
                }
                next = next_frame(&mut self.playback) => self.frame_read(next).await,
                _ = until(self.hold_end) => {
                    log("end of the sound");
                    self.finish(None).await;
                }
                _ = every.tick(), if holding => self.sender.tick().await,
            }
        }
        self.finish(None).await;
        self.sender.stats
    }

    fn phase(&self) -> Phase {
        self.status.borrow().phase
    }

    fn set_clock(&self, base: f64, running: bool) {
        *self.clock.lock().unwrap() = Clock { base, since: running.then(Instant::now) };
    }

    async fn apply(&mut self, command: Command) {
        let status = self.status.borrow().clone();
        match command {
            Command::Play { url, art, start } => {
                // The display keeps what it shows until the first frame of the new media.
                self.playback = None;
                self.hold_end = None;
                self.media = None;
                self.start_at = start;
                self.probing = Some(Box::pin(what_to_show(url, art)));
                self.set_clock(0.0, false);
                self.status.send_modify(|s| {
                    *s =
                        Status { phase: Phase::Loading, kind: None, duration: None, seekable: false, error: None, ..*s }
                });
            }
            Command::Pause if status.phase == Phase::Playing && status.pausable() => {
                let position = self.clock.lock().unwrap().now();
                self.playback = None;
                self.hold_end = None;
                self.set_clock(position, false);
                self.status.send_modify(|s| s.phase = Phase::Paused);
            }
            Command::Resume if status.phase == Phase::Paused => {
                let position = self.clock.lock().unwrap().now();
                self.resume(position).await;
            }
            Command::Seek(to) if status.seekable && matches!(status.phase, Phase::Playing | Phase::Paused) => {
                let to = to.clamp(0.0, status.duration.unwrap_or(f64::MAX));
                if status.phase == Phase::Playing {
                    self.resume(to).await;
                } else {
                    self.set_clock(to, false);
                }
            }
            Command::Stop if status.phase != Phase::Idle => self.finish(None).await,
            _ => {} // nothing to do in this phase
        }
    }

    /// Plays the media shown from `at` seconds (a video of known length), or from its start.
    async fn resume(&mut self, at: f64) {
        let Some(media) = self.media.clone() else { return };
        if media.kind == Kind::Cover {
            // Its frame is still shown: only the time goes on.
            let left = media.duration.map(|d| (d - at).max(0.0));
            self.hold_end = left.map(|left| Instant::now() + Duration::from_secs_f64(left));
            self.set_clock(at, true);
        } else {
            match Playback::start(&media, &self.output, at) {
                Ok(playback) => self.playback = Some(playback),
                Err(error) => return self.finish(Some(error)).await,
            }
            self.set_clock(if media.seekable() { at } else { 0.0 }, false);
        }
        self.status.send_modify(|s| s.phase = Phase::Playing);
    }

    async fn loaded(&mut self, media: Result<Media, String>) {
        let media = match media {
            Ok(media) => media,
            Err(error) => return self.finish(Some(error)).await,
        };
        let length = media.duration.map_or("no known length".to_string(), |d| format!("{d:.1} s"));
        log(&format!("playing {} ({:?}, {length})", media.url, media.kind));
        let start = self.start_at;
        match Playback::start(&media, &self.output, start) {
            Ok(playback) => self.playback = Some(playback),
            Err(error) => return self.finish(Some(error)).await,
        }
        if media.kind == Kind::Cover {
            // Shown for the length of the sound, from the start position.
            let left = media.duration.map(|d| (d - start).max(0.0));
            self.hold_end = left.map(|left| Instant::now() + Duration::from_secs_f64(left));
            self.set_clock(start, true);
        } else {
            self.set_clock(if media.seekable() { start } else { 0.0 }, false);
        }
        self.status.send_modify(|s| {
            s.phase = Phase::Playing;
            s.kind = Some(media.kind);
            s.duration = media.duration;
            s.seekable = media.seekable();
        });
        self.media = Some(media);
    }

    async fn frame_read(&mut self, next: Result<bool, String>) {
        match next {
            Ok(true) => {
                let Some(playback) = &self.playback else { return };
                self.sender.frame(playback.frame()).await;
                if matches!(self.media.as_ref().map(|m| m.kind), Some(Kind::Video | Kind::Animated)) {
                    let position = playback.position();
                    self.set_clock(position, false);
                }
            }
            Ok(false) => {
                self.playback = None;
                match self.media.as_ref().map(|m| m.kind) {
                    Some(Kind::Still | Kind::Cover) => {} // held
                    _ => {
                        log("end of the media");
                        self.finish(None).await;
                    }
                }
            }
            Err(error) => self.finish(Some(error)).await,
        }
    }

    /// Nothing played any more: the end of the stream, if one was sent.
    async fn finish(&mut self, error: Option<String>) {
        self.playback = None;
        self.probing = None;
        self.hold_end = None;
        self.media = None;
        self.sender.terminate().await;
        self.set_clock(0.0, false);
        if let Some(error) = &error {
            log(error);
        }
        if self.phase() != Phase::Idle || error.is_some() {
            self.status.send_modify(|s| {
                *s = Status { phase: Phase::Idle, kind: None, duration: None, seekable: false, error, ..*s }
            });
        }
    }
}

/// With the real ffmpeg, on media made for the test; skipped when ffmpeg is not installed.
#[cfg(test)]
mod tests {
    use super::*;
    use crate::e131::Source;
    use crate::player::Fit;
    use std::net::{SocketAddr, UdpSocket};

    fn ffmpeg_present() -> bool {
        std::process::Command::new("ffmpeg").arg("-version").output().is_ok_and(|o| o.status.success())
    }

    fn make(dir: &std::path::Path, name: &str, args: &str) -> String {
        let path = dir.join(name);
        let status = std::process::Command::new("ffmpeg")
            .args(["-v", "error", "-y"])
            .args(args.split(' '))
            .arg(&path)
            .status()
            .unwrap();
        assert!(status.success(), "ffmpeg {args}");
        path.to_string_lossy().into_owned()
    }

    async fn engine() -> (Handle, JoinHandle<Stats>, Arc<Mutex<(usize, usize)>>) {
        let (target, counts) = count();
        let source = Source { cid: [9; 16], name: "test".into(), priority: 150 };
        let sender = Sender::new(target, source, 1, 192 * 64, 30).await.unwrap();
        let output = Output { width: 192, height: 64, fps: 30, fit: Fit::Contain };
        let (handle, task) = start(sender, output);
        (handle, task, counts)
    }

    /// Counts the packets arriving on a socket of its own as they come: (all, Stream_Terminated). On a thread of its
    /// own, with a large buffer: the end of a stream is 3 × 73 packets sent at once, while the test's runtime has one
    /// thread, the engine's; counted there, they overflowed the buffer on a loaded machine. The thread stops with the
    /// test.
    fn count() -> (SocketAddr, Arc<Mutex<(usize, usize)>>) {
        let socket = UdpSocket::bind(("127.0.0.1", 0)).unwrap();
        let _ = socket2::SockRef::from(&socket).set_recv_buffer_size(4 << 20); // capped by the system: best effort
        socket.set_read_timeout(Some(Duration::from_millis(200))).unwrap();
        let target = socket.local_addr().unwrap();
        let counts = Arc::new(Mutex::new((0, 0)));
        let counting = counts.clone();
        std::thread::spawn(move || {
            let mut buffer = [0u8; 700];
            while Arc::strong_count(&counting) > 1 {
                if let Ok(length) = socket.recv(&mut buffer) {
                    let mut c = counting.lock().unwrap();
                    c.0 += 1;
                    c.1 += usize::from(length > 112 && buffer[112] & 0x40 != 0);
                }
            }
        });
        (target, counts)
    }

    /// The counts since the last call, once nothing has come for 100 ms (more than a frame period).
    async fn received(counts: &Mutex<(usize, usize)>) -> (usize, usize) {
        let mut last = *counts.lock().unwrap();
        loop {
            tokio::time::sleep(Duration::from_millis(100)).await;
            let now = *counts.lock().unwrap();
            if now == last {
                *counts.lock().unwrap() = (0, 0);
                return now;
            }
            last = now;
        }
    }

    async fn phase(handle: &Handle, phase: Phase) -> Status {
        let mut watch = handle.watch();
        let status = tokio::time::timeout(Duration::from_secs(10), watch.wait_for(|s| s.phase == phase)).await;
        status.expect("phase reached").unwrap().clone()
    }

    #[tokio::test]
    async fn play_pause_seek_resume_and_the_end() {
        if !ffmpeg_present() {
            return;
        }
        let dir = std::env::temp_dir().join(format!("zilloscope-cast-engine-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let url = make(&dir, "v.mp4", "-f lavfi -i testsrc2=s=320x240:r=25:d=2 -pix_fmt yuv420p");
        let (handle, task, socket) = engine().await;

        let asked = std::time::Instant::now();
        handle.apply(Command::Play { url: url.clone(), art: None, start: 0.0 }).await;
        assert_eq!(handle.status().phase, Phase::Loading);
        let playing = phase(&handle, Phase::Playing).await;
        assert_eq!((playing.kind, playing.duration, playing.seekable), (Some(Kind::Video), Some(2.0), true));
        // A video's position is that of its last frame read, as fast as ffmpeg goes: slower on a loaded machine,
        // so the test waits for it rather than for a fixed time.
        let reached = tokio::time::timeout(Duration::from_secs(5), async {
            while handle.position() < 0.3 {
                tokio::time::sleep(Duration::from_millis(10)).await;
            }
        });
        reached.await.expect("the video plays");
        handle.apply(Command::Pause).await;
        let paused_at = handle.position();
        let most = asked.elapsed().as_secs_f64();
        assert!((0.3..=most).contains(&paused_at), "paused at {paused_at}, asked {most} s ago: not ahead of the time");
        assert_eq!(handle.status().phase, Phase::Paused);
        received(&socket).await;
        tokio::time::sleep(Duration::from_millis(1100)).await;
        assert_eq!(received(&socket).await, (73, 0), "the paused frame, once a second");
        assert_eq!(handle.position(), paused_at, "time stands still");

        handle.apply(Command::Seek(1.5)).await;
        assert_eq!((handle.status().phase, handle.position()), (Phase::Paused, 1.5));
        handle.apply(Command::Resume).await;
        let ended = phase(&handle, Phase::Idle).await;
        assert_eq!(ended.error, None);
        let (_, ends) = received(&socket).await;
        assert_eq!(ends, 3 * 73, "the end of the stream");

        handle.apply(Command::Play { url: dir.join("none.mp4").to_string_lossy().into(), art: None, start: 0.0 }).await;
        let failed = phase(&handle, Phase::Idle).await;
        assert!(failed.error.is_some());
        drop(handle);
        let stats = task.await.unwrap();
        assert!(stats.frames > 15 && stats.errors == 0, "{stats:?}");
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[tokio::test]
    async fn a_sound_shows_the_cover_of_its_metadata_for_its_length() {
        if !ffmpeg_present() {
            return;
        }
        let dir = std::env::temp_dir().join(format!("zilloscope-cast-engine-art-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let sound = make(&dir, "s.mp3", "-f lavfi -i sine=d=1");
        let art = make(&dir, "a.png", "-f lavfi -i color=c=blue:s=64x64 -frames:v 1");
        let (handle, task, socket) = engine().await;
        handle.apply(Command::Play { url: sound.clone(), art: None, start: 0.0 }).await;
        assert!(phase(&handle, Phase::Idle).await.error.unwrap().contains("nothing to show"));

        let started = std::time::Instant::now();
        handle.apply(Command::Play { url: sound, art: Some(art), start: 0.0 }).await;
        let shown = phase(&handle, Phase::Playing).await;
        assert_eq!(shown.kind, Some(Kind::Cover));
        assert!(phase(&handle, Phase::Idle).await.error.is_none());
        let took = started.elapsed().as_secs_f64();
        // At least its second; a loaded machine takes longer to start ffmpeg.
        assert!((0.9..10.0).contains(&took), "shown {took} s");
        let (all, ends) = received(&socket).await;
        assert!(ends == 3 * 73 && all >= 6 * 73, "{all} packets, {ends} ends");
        drop(handle);
        task.await.unwrap();
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
