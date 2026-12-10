/* Zilloscope simulator page: mirrors the simulated device with its own copy of the firmware (no frame travels:
   only the display state), shows it as LEDs behind the honeycomb grid and the smoked acrylic, and drives the device
   through the same services as Home Assistant. */
import { Mirror } from '../../common/mirror.js';
import { NO_CLOCK_SHIFT, type Description, type PageMessage, type ServerMessage, type Status } from '../shared/messages.js';
import { LedDisplay } from '../../common/display.js';
import { LiveCache, liveFromText } from '../../common/live-cache.js';
import { MirrorView } from '../../common/mirror-view.js';
import { StreamTimeline } from '../../common/stream-timeline.js';
import { buildPanel } from './panel.js';
import { PendingEvents } from './pending.js';

const canvas = document.getElementById('display') as HTMLCanvasElement;
const statusLine = document.getElementById('status') as HTMLElement;
const panelRoot = document.getElementById('panel') as HTMLElement;

let display: LedDisplay | undefined;
let socket: WebSocket;
let panel: ReturnType<typeof buildPanel> | undefined;
let mirror: Mirror | undefined;
/* What the device publishes while a new mirror loads (pending.ts) */
const published = new PendingEvents();
let sync = '';  // result of the last comparison with the device's frame
let offlineTest = false;  // Tests card: the mirror shows its offline screen, not compared with the device
let hideRelay = false;    // Tests card: the relayed stream frames hidden (the mirror's stream_remote screen)
let compared = 0, differed = 0;
/* Stream mode: frames relayed by the server (the mirror cannot compute an outside stream). Shown as soon as they
   come, and until the mirror, which draws the device's past, has passed the stream's end (stream-timeline.ts). */
let relayFrame: Uint8Array | undefined;
let relayAt = 0;
const streams = new StreamTimeline();
/* A live effect that saves its state: the live feature's messages the mirror follows it from, kept for a mirror that
   loads again (the server sends the last snapshot and the values since when the page connects) */
const live = new LiveCache();
const RELAY_FRESH_MS = 300;   // frames coming: the device streams now
const RELAY_KEPT_MS = 2000;   // the last frame, while the mirror still draws the stream's steps
const relayActive = () => {
  if (hideRelay) return false;
  const age = performance.now() - relayAt;
  return age < RELAY_FRESH_MS || (age < RELAY_KEPT_MS && !!mirror && streams.liveAt(mirror.renderedStep));
};
const differing: number[] = [];  // steps where the mirror differed (debugging: window.zsDiffering)
(window as unknown as { zsDiffering: number[] }).zsDiffering = differing;
/* How far in the past the mirror shows the device (?delay=ms): a state must arrive before its step is drawn */
const presentationDelayMs = Number(new URLSearchParams(location.search).get('delay') ?? 250);
/* The device's frame hashes waiting for the mirror to render their step */
const pending = new Map<number, number>();
/* The mirror renders on the page's own clock, the same as the server's (one PC): step for step. Frames as they are
   (no brightness), the relayed stream's instead while it lasts. */
const view = new MirrorView(canvas, {
  brightness: false,
  override: () => {
    if (!relayActive()) return undefined;
    const frame = relayFrame;
    relayFrame = undefined;
    return frame ?? 'hold';
  },
  rendered: () => checkPending(),
});

function checkPending(): void {
  for (const [step, hash] of pending) {
    const same = mirror?.matches(step, hash);
    if (same === undefined && pending.size < 32) continue;
    pending.delete(step);
    if (same === undefined) continue;
    compared++;
    if (!same) {
      differed++;
      differing.push(step);
    }
    sync = differed ? `mirror ≠ device (${differed}/${compared})` : `mirror = device (${compared} frames)`;
    if (mirror) sync += `, delay ${mirror.delay} ms`;
  }
}

function send(message: PageMessage): void {
  if (socket?.readyState === WebSocket.OPEN) socket.send(JSON.stringify(message));
}

function showStatus(status: Status): void {
  statusLine.textContent =
    `${status.state.toUpperCase()} · mode ${status.mode || '-'} · effect ${status.effect} · ` +
    `${status.power_w.toFixed(1)} W est.` + (status.queue ? ` · ${status.queue} queued` : '') +
    ` · HA ${status.api_clients ? 'connected' : 'offline'}${status.api_encrypted ? ' (encrypted)' : ''}`;
  const followed = status.mirrorable !== false || status.live_followable === true;  // a live effect: from its snapshot
  if (status.mode !== 'stream' && followed && !relayActive() && !offlineTest)
    pending.set(status.step >>> 0, status.frame_hash >>> 0);
  // The display's own web page (zilloscope_web), served by the simulator on its own port
  const webpage = document.getElementById('webpage') as HTMLAnchorElement | null;
  if (webpage && status.web_port && webpage.hidden) {
    webpage.href = `http://${location.hostname}:${status.web_port}/`;
    webpage.hidden = false;
  }
  checkPending();
  if (status.mode === 'stream') statusLine.textContent += ` · E1.31 ${status.e131_pps} packets/s`;
  if (offlineTest) statusLine.textContent += ' · offline test (mirror)';
  if (sync) statusLine.textContent += ` · ${sync}`;
  panel?.update(status);
}

function connect(): void {
  socket = new WebSocket(`${location.protocol === 'https:' ? 'wss' : 'ws'}://${location.host}/ws`);
  socket.binaryType = 'arraybuffer';
  socket.onmessage = (event) => {
    if (event.data instanceof ArrayBuffer) {
      relayFrame = new Uint8Array(event.data);
      relayAt = performance.now();
      return;
    }
    const message = JSON.parse(event.data as string) as ServerMessage;
    if (message.t === 'describe') {
      const description: Description = message.description;
      display = new LedDisplay(canvas, description.width, description.height, description.led);
      const clock = message.clock ?? NO_CLOCK_SHIFT;
      panel = buildPanel(panelRoot, description, message.inputs, send, display, {
        setOffline: (on) => {
          offlineTest = on;
          pending.clear();
          mirror?.setOffline(on);
        },
        setHideRelay: (on) => {
          hideRelay = on;
        },
      });
      panel.setClock(clock);
      document.title = `${description.project} simulator`;
      (document.getElementById('project') as HTMLElement).textContent = description.project.toUpperCase();
      const generation = published.begin();
      streams.clear();
      live.clear();
      streams.push(message.display.state);
      void Mirror.load(`/zilloscope/${description.project}.js?v=${description.fingerprint}`, presentationDelayMs).then((m) => {
        if (!published.isCurrent(generation)) return;  // a newer description came meanwhile: its own load follows
        if (m.fingerprint !== description.fingerprint) sync = `mirror built from another YAML or code (${m.fingerprint})`;
        mirror = m;
        // Its icons through the server (it fetched them for the simulated device): an icons' server may refuse this
        // page's origin (CORS), not the server's
        m.iconFetcher = (input, init) =>
          fetch(`/zilloscope/icon?url=${encodeURIComponent(String(input))}`, init);
        m.onIcon = (name, outcome) => { if (outcome !== 'ok') console.warn(`icon ${name}: ${outcome}`); };
        view.show(m, {}, display);
        (window as unknown as { zsMirror: Mirror }).zsMirror = m;  // for debugging from the console
        for (const [key, value] of Object.entries(message.inputs)) m.input(key, value);
        for (const d of message.lab) m.lab(d.kind, d.name, d.type, d.params);
        m.setClock(clock);
        published.applyTo(m, generation, message.display);  // with what the device published since
        for (const bytes of live.messages()) m.live(bytes);
        m.setOffline(offlineTest);
      });
    } else if (message.t === 'event') {
      if (message.key === 'display') {
        mirror?.setState(message.value);
        streams.push(message.value);
        published.display(message.value);
      } else if (message.key === 'notification') {
        mirror?.setText(message.value);
        published.notification(message.value);
      } else if (message.key.startsWith('input.')) {
        mirror?.input(message.key.slice(6), message.value);
        published.input(message.key.slice(6), message.value);
        panel?.setInput(message.key.slice(6), message.value);
      } else if (message.key === 'sound') {
        tone(message.value);
      }
    } else if (message.t === 'clock') {
      mirror?.setClock(message.clock);
      published.setClock(message.clock);
      panel?.setClock(message.clock);
    } else if (message.t === 'lab') {
      const d = message.definition;
      mirror?.lab(d.kind, d.name, d.type, d.params);
      published.lab(d);
      pending.clear();
      compared = differed = 0;  // the comparison starts again with the new definition
      sync = '';
    } else if (message.t === 'live') {
      const bytes = liveFromText(message.data);
      live.add(bytes);
      mirror?.live(bytes, Date.now());
    } else if (message.t === 'status') {
      showStatus(message.status);
    } else if (message.t === 'log') {
      panel?.log(message.line);
    }
  };
  socket.onclose = () => {
    statusLine.textContent = 'disconnected, retrying…';
    setTimeout(connect, 1000);
  };
}

connect();
view.start();

// The speaker capability's sound for a notification type (the device plays its own file): a short tone, higher for an
// alert. The browser plays it once the page has been clicked.
const TONES: Record<string, number> = { info: 660, warning: 520, alert: 880, text: 440 };
let audio: AudioContext | undefined;
// A notification's sound: "type", or "type@40" at the chimes' volume of the speaker's setup assistant (percent; the
// tone without it is the one at 50 %)
function tone(sound: string): void {
  const [type, volume] = sound.split('@');
  const level = volume === undefined ? 0.15 : 0.3 * Math.min(100, Math.max(0, Number(volume))) / 100;
  try {
    audio ??= new AudioContext();
    const oscillator = audio.createOscillator();
    const gain = audio.createGain();
    oscillator.frequency.value = TONES[type] ?? 600;
    gain.gain.setValueAtTime(Math.max(level, 0.0011), audio.currentTime);
    gain.gain.exponentialRampToValueAtTime(0.001, audio.currentTime + 0.4);
    oscillator.connect(gain).connect(audio.destination);
    oscillator.start();
    oscillator.stop(audio.currentTime + 0.4);
  } catch {
    // no audio in this browser: the server's log still says it
  }
}
