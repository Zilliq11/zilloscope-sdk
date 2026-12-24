//! Media to frames with ffmpeg in a child process: ffprobe tells what the media is, ffmpeg
//! decodes it, scales and frames it (`fit`), resamples it to the frame rate and writes raw RGB on its standard output,
//! read frame by frame (width x height x 3 bytes).
//!
//! The pace is kept here, not by ffmpeg's -re: since ffmpeg 6.1, -re sends the first 0.5 s at once
//! (-readrate_initial_burst), a burst of frames and a jump on the display. ffmpeg waits on the full pipe; each frame is
//! released at its time, and a late source (network) goes on from where it is instead of catching up in a burst.

use std::process::Stdio;
use std::sync::{Arc, Mutex};
use std::time::Duration;

use serde_json::Value;
use tokio::io::{AsyncBufReadExt, AsyncReadExt, BufReader};
use tokio::process::{Child, ChildStdout, Command};

/// How a picture of another shape fills the display (option `fit`: fit, fill, stretch).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Fit {
    /// All of it, with black bars.
    Contain,
    /// The whole display, cropped.
    Fill,
    /// Distorted to the display's shape.
    Stretch,
}

impl Fit {
    pub fn parse(text: &str) -> Option<Self> {
        match text {
            "fit" => Some(Self::Contain),
            "fill" => Some(Self::Fill),
            "stretch" => Some(Self::Stretch),
            _ => None,
        }
    }

    fn filter(self, width: u32, height: u32) -> String {
        match self {
            Self::Contain => format!(
                "scale={width}:{height}:force_original_aspect_ratio=decrease:flags=area,\
                 pad={width}:{height}:(ow-iw)/2:(oh-ih)/2:color=black"
            ),
            Self::Fill => {
                format!("scale={width}:{height}:force_original_aspect_ratio=increase:flags=area,crop={width}:{height}")
            }
            Self::Stretch => format!("scale={width}:{height}:flags=area"),
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    /// Moving pictures, played once in real time (file, HTTP, HLS).
    Video,
    /// An animated GIF, looping.
    Animated,
    /// One picture (PNG, JPEG, a GIF of one frame), held until stopped.
    Still,
    /// The cover of an audio file, held for the length of the audio (there is no sound to play).
    Cover,
    /// Sound only: nothing ffmpeg can show; a renderer shows the cover its metadata gives, if any.
    Audio,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Media {
    pub url: String,
    pub kind: Kind,
    /// Seconds, when known (not for a live stream or a picture).
    pub duration: Option<f64>,
}

impl Media {
    /// Seeking makes sense: a video of known length.
    pub fn seekable(&self) -> bool {
        self.kind == Kind::Video && self.duration.is_some()
    }
}

/// The output frames.
#[derive(Clone, Copy, Debug)]
pub struct Output {
    pub width: u32,
    pub height: u32,
    pub fps: u32,
    pub fit: Fit,
}

impl Output {
    pub fn frame_size(&self) -> usize {
        (self.width * self.height * 3) as usize
    }
}

/// Why a sound without a picture is not played.
pub const NOTHING_TO_SHOW: &str = "nothing to show (no picture in this media)";
const PROBE_TIMEOUT: Duration = Duration::from_secs(15);
/// A frame later than this is not caught up.
const LATE: Duration = Duration::from_millis(250);
/// Network reads that stall for this long fail (microseconds, ffmpeg's -rw_timeout).
const NETWORK_TIMEOUT_US: &str = "10000000";

fn is_network(url: &str) -> bool {
    url.contains("://") && !url.starts_with("file:")
}

/// An http or https URL: what the renderer takes from the network (renderer::network_media).
pub fn is_web(url: &str) -> bool {
    let lower = url.get(..8).unwrap_or(url).to_ascii_lowercase();
    lower.starts_with("http://") || lower.starts_with("https://")
}

/// The protocols ffmpeg may open for a web URL, and for what it refers to (the segments of an HLS playlist): never a
/// file, nor ftp, udp, concat or subfile.
const WEB_PROTOCOLS: &str = "http,https,tcp,tls,crypto";

/// The largest picture decoded (4096 x 4096): a bigger one is refused by the decoder before it allocates it (a PNG
/// of 30 000 x 30 000 would take gigabytes, on a small Home Assistant machine).
const MAX_PIXELS: &str = "16777216";

/// ffmpeg's and ffprobe's options before the input: the largest picture, a timeout for network reads, the protocols
/// for a web URL.
fn input_options(url: &str) -> Vec<String> {
    let mut options = vec!["-max_pixels".to_string(), MAX_PIXELS.to_string()];
    if is_web(url) {
        options.extend(["-protocol_whitelist".into(), WEB_PROTOCOLS.into()]);
    }
    if is_network(url) {
        options.extend(["-rw_timeout".into(), NETWORK_TIMEOUT_US.into()]);
    }
    options
}

/// ffprobe and ffmpeg decode what the network gives them: never as root. The add-on runs the cast under a user of its
/// own (run.sh), whose ffmpeg runs as it, confined by the add-on's AppArmor profile; a cast run as root elsewhere
/// starts them as the user nobody.
fn unprivileged(command: &mut Command) -> &mut Command {
    use std::os::unix::fs::MetadataExt;
    const NOBODY: u32 = 65534;
    if std::fs::metadata("/proc/self").is_ok_and(|me| me.uid() == 0) {
        command.uid(NOBODY).gid(NOBODY);
    }
    command
}

/// What `url` is, by ffprobe.
pub async fn probe(url: &str) -> Result<Media, String> {
    let mut command = Command::new("ffprobe");
    command.args(["-v", "error", "-print_format", "json", "-show_format", "-show_streams"]);
    command.args(input_options(url));
    unprivileged(&mut command).arg(url).stdin(Stdio::null()).kill_on_drop(true);
    let output = match tokio::time::timeout(PROBE_TIMEOUT, command.output()).await {
        Err(_) => return Err(format!("{url}: no answer within {} s", PROBE_TIMEOUT.as_secs())),
        Ok(Err(error)) if error.kind() == std::io::ErrorKind::NotFound => return Err("ffprobe is not installed".into()),
        Ok(Err(error)) => return Err(format!("ffprobe: {error}")),
        Ok(Ok(output)) => output,
    };
    if !output.status.success() {
        let message = String::from_utf8_lossy(&output.stderr);
        let why = last_line(&message).unwrap_or("not a media ffprobe can read");
        // ffprobe often names the URL itself.
        return Err(if why.starts_with(url) { why.to_string() } else { format!("{url}: {why}") });
    }
    let report: Value = serde_json::from_slice(&output.stdout).map_err(|error| format!("ffprobe output: {error}"))?;
    classify(url, &report)
}

/// The kind of media from ffprobe's report (`-show_format -show_streams`).
pub fn classify(url: &str, report: &Value) -> Result<Media, String> {
    let format = report["format"]["format_name"].as_str().unwrap_or("");
    let duration = report["format"]["duration"].as_str().and_then(|d| d.parse::<f64>().ok()).filter(|d| *d > 0.0);
    let streams = report["streams"].as_array().map(Vec::as_slice).unwrap_or(&[]);
    let video = streams.iter().find(|s| s["codec_type"] == "video");
    let Some(video) = video else {
        if streams.iter().any(|s| s["codec_type"] == "audio") {
            return Ok(Media { url: url.to_string(), kind: Kind::Audio, duration });
        }
        return Err(format!("{url}: {NOTHING_TO_SHOW}"));
    };
    let kind = if video["disposition"]["attached_pic"] == 1 {
        Kind::Cover
    } else if format == "image2" || format.ends_with("_pipe") {
        Kind::Still
    } else if format == "gif" {
        let frames = video["nb_frames"].as_str().and_then(|n| n.parse::<u64>().ok());
        if frames == Some(1) { Kind::Still } else { Kind::Animated }
    } else {
        Kind::Video
    };
    let duration = match kind {
        Kind::Video | Kind::Cover | Kind::Audio => duration,
        Kind::Animated | Kind::Still => None,
    };
    Ok(Media { url: url.to_string(), kind, duration })
}

/// ffmpeg's arguments to play `media` from `start` seconds.
pub fn ffmpeg_args(media: &Media, output: &Output, start: f64) -> Vec<String> {
    let mut args: Vec<String> = ["-hide_banner", "-loglevel", "error", "-nostdin"].map(String::from).to_vec();
    args.extend(input_options(&media.url));
    let one_frame = matches!(media.kind, Kind::Still | Kind::Cover);
    if media.kind == Kind::Animated {
        args.extend(["-stream_loop".into(), "-1".into()]);
    }
    if media.seekable() && start > 0.0 {
        args.extend(["-ss".into(), format!("{start:.3}")]);
    }
    args.extend(["-i".into(), media.url.clone(), "-map".into(), "0:v:0".into()]);
    let fit = output.fit.filter(output.width, output.height);
    if one_frame {
        args.extend(["-vf".into(), fit, "-frames:v".into(), "1".into()]);
    } else {
        // The frames dropped first, then the others scaled: a camera at 60 frames a second is scaled 30 times
        args.extend(["-vf".into(), format!("fps={},{fit}", output.fps)]);
    }
    args.extend(["-an", "-sn", "-dn", "-f", "rawvideo", "-pix_fmt", "rgb24", "pipe:1"].map(String::from));
    args
}

/// A running ffmpeg: frames until the end of the media.
pub struct Playback {
    child: Child,
    stdout: ChildStdout,
    errors: Arc<Mutex<String>>,
    /// The frame being read, then the last frame read.
    buffer: Vec<u8>,
    /// Bytes of the frame being read so far.
    filled: usize,
    /// When the frame read in full is released.
    due: Option<tokio::time::Instant>,
    fps: u32,
    start: f64,
    frames: u64,
    /// When frame 0 is due; moved forward when the source falls behind.
    clock: Option<tokio::time::Instant>,
}

impl Playback {
    pub fn start(media: &Media, output: &Output, start: f64) -> Result<Self, String> {
        if media.kind == Kind::Audio {
            return Err(format!("{}: {NOTHING_TO_SHOW}", media.url));
        }
        let mut child = unprivileged(&mut Command::new("ffmpeg"))
            .args(ffmpeg_args(media, output, start))
            .stdin(Stdio::null())
            .stdout(Stdio::piped())
            .stderr(Stdio::piped())
            .kill_on_drop(true)
            .spawn()
            .map_err(|error| match error.kind() {
                std::io::ErrorKind::NotFound => "ffmpeg is not installed".to_string(),
                _ => format!("ffmpeg: {error}"),
            })?;
        let stdout = child.stdout.take().expect("piped");
        let stderr = child.stderr.take().expect("piped");
        let errors = Arc::new(Mutex::new(String::new()));
        let keep = errors.clone();
        tokio::spawn(async move {
            let mut lines = BufReader::new(stderr).lines();
            while let Ok(Some(line)) = lines.next_line().await {
                if !line.trim().is_empty() {
                    *keep.lock().unwrap() = line; // the last message says why it failed
                }
            }
        });
        let start = if media.seekable() { start } else { 0.0 };
        Ok(Self {
            child,
            stdout,
            errors,
            buffer: vec![0; output.frame_size()],
            filled: 0,
            due: None,
            fps: output.fps,
            start,
            frames: 0,
            clock: None,
        })
    }

    /// Waits for the next frame and its time, then `frame()` gives it; Ok(false) at the end of the media. Cancel safe:
    /// a frame read in part is kept for the next call (a command can come while a frame is on its way).
    pub async fn next_frame(&mut self) -> Result<bool, String> {
        if self.due.is_none() {
            while self.filled < self.buffer.len() {
                match self.stdout.read(&mut self.buffer[self.filled..]).await {
                    Ok(0) => return self.ended().await,
                    Ok(n) => self.filled += n,
                    Err(error) => return Err(format!("ffmpeg output: {error}")),
                }
            }
            let now = tokio::time::Instant::now();
            let offset = Duration::from_secs_f64(self.frames as f64 / self.fps as f64);
            let clock = *self.clock.get_or_insert(now);
            let mut due = clock + offset;
            if now > due + LATE {
                self.clock = Some(now - offset); // behind: go on from here, no burst
                due = now;
            }
            self.due = Some(due);
        }
        tokio::time::sleep_until(self.due.unwrap()).await;
        self.due = None;
        self.filled = 0;
        self.frames += 1;
        Ok(true)
    }

    /// The last frame `next_frame` gave.
    pub fn frame(&self) -> &[u8] {
        &self.buffer
    }

    async fn ended(&mut self) -> Result<bool, String> {
        let status = self.child.wait().await.map_err(|error| format!("ffmpeg: {error}"))?;
        if status.success() {
            return Ok(false);
        }
        tokio::time::sleep(Duration::from_millis(50)).await; // the last error line
        let message = self.errors.lock().unwrap().clone();
        Err(if message.is_empty() { format!("ffmpeg failed ({status})") } else { format!("ffmpeg: {message}") })
    }

    /// Seconds into the media of the last frame read.
    pub fn position(&self) -> f64 {
        self.start + self.frames.saturating_sub(1) as f64 / self.fps as f64
    }
}

fn last_line(text: &str) -> Option<&str> {
    text.lines().map(str::trim).rfind(|l| !l.is_empty())
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    fn report(format: &str, duration: Option<&str>, streams: Value) -> Value {
        json!({"format": {"format_name": format, "duration": duration}, "streams": streams})
    }

    #[test]
    fn kinds_from_ffprobe() {
        let video = json!([{"codec_type": "video", "nb_frames": "100", "disposition": {"attached_pic": 0}}]);
        let m = classify("v.mp4", &report("mov,mp4,m4a,3gp,3g2,mj2", Some("4.000000"), video.clone())).unwrap();
        assert_eq!((m.kind, m.duration, m.seekable()), (Kind::Video, Some(4.0), true));
        let live = classify("live.m3u8", &report("hls", None, video)).unwrap();
        assert_eq!((live.kind, live.seekable()), (Kind::Video, false));
        let png = json!([{"codec_type": "video", "disposition": {"attached_pic": 0}}]);
        assert_eq!(classify("a.png", &report("png_pipe", None, png.clone())).unwrap().kind, Kind::Still);
        let jpg = classify("a.jpg", &report("image2", Some("0.040000"), png)).unwrap();
        assert_eq!((jpg.kind, jpg.duration), (Kind::Still, None));
        let gif =
            |frames: &str| json!([{"codec_type": "video", "nb_frames": frames, "disposition": {"attached_pic": 0}}]);
        assert_eq!(classify("a.gif", &report("gif", Some("6.05"), gif("121"))).unwrap().kind, Kind::Animated);
        assert_eq!(classify("b.gif", &report("gif", Some("0.04"), gif("1"))).unwrap().kind, Kind::Still);
        let cover = json!([{"codec_type": "audio"}, {"codec_type": "video", "disposition": {"attached_pic": 1}}]);
        let c = classify("c.mp3", &report("mp3", Some("3.03"), cover)).unwrap();
        assert_eq!((c.kind, c.duration, c.seekable()), (Kind::Cover, Some(3.03), false));
        let audio = classify("d.mp3", &report("mp3", Some("3.03"), json!([{"codec_type": "audio"}]))).unwrap();
        assert_eq!((audio.kind, audio.duration), (Kind::Audio, Some(3.03)));
        assert!(classify("e.bin", &report("data", None, json!([{"codec_type": "data"}]))).is_err());
    }

    #[test]
    fn ffmpeg_arguments() {
        let out = Output { width: 192, height: 64, fps: 30, fit: Fit::Fill };
        let video = Media { url: "http://cam/stream.m3u8".into(), kind: Kind::Video, duration: Some(60.0) };
        let args = ffmpeg_args(&video, &out, 12.5).join(" ");
        let input =
            "-max_pixels 16777216 -protocol_whitelist http,https,tcp,tls,crypto -rw_timeout 10000000 -ss 12.500 -i";
        assert!(args.contains(&format!("{input} http://cam/stream.m3u8 -map 0:v:0")), "{args}");
        assert!(args.contains("-vf fps=30,") && args.contains("crop=192:64 -an"), "{args}");
        assert!(args.ends_with("-f rawvideo -pix_fmt rgb24 pipe:1"));
        let gif = Media { url: "/a.gif".into(), kind: Kind::Animated, duration: None };
        let args = ffmpeg_args(&gif, &out, 3.0).join(" ");
        assert!(
            args.contains("-nostdin -max_pixels 16777216 -stream_loop -1 -i /a.gif") && !args.contains("-ss"),
            "{args}"
        );
        assert!(!args.contains("-protocol_whitelist"), "a file of the PC (the play command): {args}");
        assert!(is_web("HTTPS://ha/x") && !is_web("file:///data/options.json") && !is_web("ftp://x") && !is_web("ht"));
        let still = Media { url: "/a.png".into(), kind: Kind::Still, duration: None };
        let args = ffmpeg_args(&still, &Output { fit: Fit::Contain, ..out }, 0.0).join(" ");
        assert!(!args.contains("-re ") && args.contains("color=black -frames:v 1"), "{args}");
    }
}

/// With the real ffmpeg, on media made for the test; skipped when ffmpeg is not installed.
#[cfg(test)]
mod ffmpeg_tests {
    use super::*;
    use std::path::{Path, PathBuf};

    fn ffmpeg_present() -> bool {
        std::process::Command::new("ffmpeg").arg("-version").output().is_ok_and(|o| o.status.success())
    }

    fn make(dir: &Path, name: &str, args: &str) -> String {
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

    fn dir(test: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("zilloscope-cast-{test}-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        dir
    }

    const OUT: Output = Output { width: 192, height: 64, fps: 30, fit: Fit::Contain };

    async fn frames(media: &Media, output: &Output, start: f64, at_most: usize) -> (Vec<Vec<u8>>, bool, f64) {
        let mut playback = Playback::start(media, output, start).unwrap();
        let mut out = Vec::new();
        let mut ended = false;
        while out.len() < at_most {
            if !playback.next_frame().await.unwrap() {
                ended = true;
                break;
            }
            out.push(playback.frame().to_vec());
        }
        (out, ended, playback.position())
    }

    fn pixel(frame: &[u8], x: usize, y: usize) -> [u8; 3] {
        let i = (y * 192 + x) * 3;
        [frame[i], frame[i + 1], frame[i + 2]]
    }

    #[tokio::test]
    async fn a_video_plays_in_real_time_from_its_start_position() {
        if !ffmpeg_present() {
            return;
        }
        let d = dir("video");
        let url = make(&d, "v.mp4", "-f lavfi -i testsrc2=s=320x240:r=25:d=1 -pix_fmt yuv420p");
        let media = probe(&url).await.unwrap();
        assert_eq!((media.kind, media.duration), (Kind::Video, Some(1.0)));
        let started = std::time::Instant::now();
        let (all, ended, position) = frames(&media, &OUT, 0.0, 1000).await;
        assert!(ended && (29..=31).contains(&all.len()), "{} frames", all.len());
        assert!(all.iter().all(|f| f.len() == 192 * 64 * 3));
        let took = started.elapsed().as_secs_f64();
        // Never faster than real time; how much slower is the machine's load, ffmpeg's start included.
        assert!((0.9..10.0).contains(&took), "real time: {took} s");
        assert!((position - 29.0 / 30.0).abs() < 0.07, "position {position}");
        let (rest, _, position) = frames(&media, &OUT, 0.5, 1000).await;
        assert!((14..=16).contains(&rest.len()), "{} frames from 0.5 s", rest.len());
        assert!(position > 0.9, "position {position}");
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[tokio::test]
    async fn pictures_are_fitted_or_filled() {
        if !ffmpeg_present() {
            return;
        }
        let d = dir("picture");
        let url = make(&d, "p.png", "-f lavfi -i color=c=white:s=640x480 -frames:v 1");
        let media = probe(&url).await.unwrap();
        assert_eq!(media.kind, Kind::Still);
        let (fitted, ended, _) = frames(&media, &OUT, 0.0, 10).await;
        assert!(ended && fitted.len() == 1, "one frame, then the end");
        // 4:3 in 3:1: 85 x 64 in the middle, black bars on the sides. ffmpeg's scaling rounds a little differently on
        // each processor (its SIMD code: white is 255 on x86-64, 253 on ARM): near enough is what counts here.
        let near = |got: [u8; 3], want: [u8; 3]| got.iter().zip(want).all(|(g, w)| g.abs_diff(w) <= 4);
        assert!(near(pixel(&fitted[0], 2, 32), [0, 0, 0]), "{:?}", pixel(&fitted[0], 2, 32));
        assert!(near(pixel(&fitted[0], 96, 32), [255, 255, 255]), "{:?}", pixel(&fitted[0], 96, 32));
        let (filled, _, _) = frames(&media, &Output { fit: Fit::Fill, ..OUT }, 0.0, 10).await;
        assert!(near(pixel(&filled[0], 2, 32), [255, 255, 255]), "{:?}", pixel(&filled[0], 2, 32));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[tokio::test]
    async fn an_animated_gif_loops() {
        if !ffmpeg_present() {
            return;
        }
        let d = dir("gif");
        let url = make(&d, "a.gif", "-f lavfi -i testsrc2=s=96x32:r=10:d=0.3");
        let media = probe(&url).await.unwrap();
        assert_eq!(media.kind, Kind::Animated);
        let (all, ended, _) = frames(&media, &OUT, 0.0, 25).await;
        assert!(!ended && all.len() == 25, "0.3 s of GIF, still going after 0.8 s");
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[tokio::test]
    async fn an_audio_cover_and_the_errors() {
        if !ffmpeg_present() {
            return;
        }
        let d = dir("cover");
        let jpg = make(&d, "c.jpg", "-f lavfi -i color=c=red:s=300x300 -frames:v 1");
        let mp3 = make(
            &d,
            "c.mp3",
            &format!("-f lavfi -i sine=d=2 -i {jpg} -map 0 -map 1 -c:v mjpeg -disposition:v attached_pic"),
        );
        let media = probe(&mp3).await.unwrap();
        assert_eq!(media.kind, Kind::Cover);
        assert!((media.duration.unwrap() - 2.0).abs() < 0.1);
        let (cover, ended, _) = frames(&media, &OUT, 0.0, 10).await;
        assert!(ended && cover.len() == 1);
        assert_eq!(pixel(&cover[0], 96, 32)[0..2], [254, 0]); // red, give or take the JPEG
        let bare = make(&d, "b.mp3", "-f lavfi -i sine=d=1");
        let bare = probe(&bare).await.unwrap();
        assert_eq!(bare.kind, Kind::Audio);
        assert!(Playback::start(&bare, &OUT, 0.0).err().unwrap().contains("nothing to show"));
        assert!(probe(&d.join("none.mp4").to_string_lossy()).await.is_err());
        std::fs::write(d.join("junk.mp4"), b"not a video").unwrap();
        assert!(probe(&d.join("junk.mp4").to_string_lossy()).await.is_err());
        std::fs::remove_dir_all(&d).unwrap();
    }
}
