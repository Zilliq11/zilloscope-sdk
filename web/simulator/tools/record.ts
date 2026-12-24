/* Records the display (the same WebAssembly as the simulator, project.ts) into raw RGB frames, for make_gif.py. Runs
   in virtual time, at a fixed date: exact, repeatable and faster than real time. Used alone or by illustrate.ts.

   Usage: npx tsx simulator/tools/record.ts WHAT OUTPUT.bin [fps]   (ZS_PROJECT=<project> if several are built)
   WHAT: boot (splash and wait as configured, then the default mode), tour (the start, then every mode and an
   alert), ota, stream, alert, mode:<name>, effect:<name> (of the YAML), or a recording as JSON (Recording below),
   e.g. '{"effect_type":"matrix","options":{"style":"glyphs"}}'; an effect that senses motion (marbles) with `motion`,
   one that listens (vu_meter) with `sound`; other values of Home Assistant, covers included, with `inputs`.
   OUTPUT.bin: width, height and fps (3 x uint32 LE), then the frames; OUTPUT.bin.json: the project's LED look. */
import { writeFileSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { fileURLToPath, pathToFileURL } from 'node:url';

import { resolveLook, type LedLook } from '../../common/display.js';
import { Mirror } from '../../common/mirror.js';
import { e131Packet, LIGHTS_PER_UNIVERSE, makePattern } from '../server/e131-packets.js';
import { Firmware } from '../server/firmware.js';
import { OTA_MS, OTA_REBOOT_MS, SimulatedOta } from '../server/ota.js';
import { deviceSettings, projectConfig, simulatorSettings, startInputs, WEB_MODULE } from '../server/project.js';
import { NO_SENSED } from '../shared/messages.js';

/* What to record: one of the first group, with its type and options where it has some */
export interface Recording {
  scenario?: 'boot' | 'tour' | 'ota' | 'stream';
  mode?: string;         // a mode of the YAML
  effect?: string;       // an effect of the YAML, by its name
  effect_type?: string;  // an effect type, with `options` (the test bench's effect "lab")
  /* A screen slot alone: splash, waiting, ota, stream_waiting, stream_remote, offline or notification; `type` and
     `options` replace the configured screen */
  screen?: string;
  view?: string;         // a mode of the YAML, shown with its view `type` (default: the configured one) and `options`
  notify?: { type: number; content: string };  // over the default mode, or the notification screen given above
  lead?: number;         // notify: seconds of the default mode recorded before the notification
  type?: string;
  options?: Record<string, string>;
  seconds?: number;      // length of the recording (default: 6 s, the whole scenario for boot and tour)
  /* The motion capability present, and the display moved through the recording (an effect, mode or view): its
     attitude at these times (s from the start of the recording), linear between them, in the angles of the
     simulator page's sliders: roll, turned clockwise as the viewer sees it (degrees, right side down); lean, back from
     upright (90: lying face up; beyond: past it, towards upside down); a tap on the frame where `tap` is true. */
  motion?: Attitude[];
  /* The mic capability present, and a sound heard through the recording: its level at these times, linear between
     them. Without a setup, a quiet room is at -60 dBFS, a loud noise at -20 (components/zilloscope_mic). */
  sound?: SoundLevel[];
  /* Values of Home Assistant in place of the simulator.json's, by input ("media.i0.title"). A picture (a player's
     cover, "media.i0.picture") is a file of record()'s `pictures` folder, its path starting with "/": the recording
     downloads nothing. */
  inputs?: Record<string, string>;
}

/* The files of `inputs`, by their path in the pictures' folder */
export function picturePaths(inputs: Record<string, string> = {}): string[] {
  return Object.entries(inputs).filter(([key, value]) => key.endsWith('.picture') && value).map(([, value]) => value);
}

export interface Attitude {
  at: number;
  roll?: number;
  lean?: number;
  tap?: boolean;
}

export interface SoundLevel {
  at: number;     // s from the start of the recording
  level: number;  // dBFS
}

export interface Frames {
  width: number;
  height: number;
  fps: number;
  frames: Uint8Array[];
  look: LedLook;
}

const STEP_MS = 10;
const BOOT_LIMIT_MS = 20000;  // splash and wait end on their own: a longer start is an error
const STREAM_FPS = 30;
const CLOCK = new Date(2026, 10, 25, 12, 30, 0);  // fixed, for repeatable images
const LAB_EFFECT = 'lab';     // as the test bench (common/lab.ts)
const SETTLE_MS = 100;        // after a change of mode or effect: the previous screen's last step is not recorded

/* The value at t seconds of these points (time, value), in the order of time: linear between two of them, the first
   one's before it, the last one's after it; 0 without any */
function linear(points: [number, number][], t: number): number {
  if (!points.length) return 0;
  const next = points.findIndex(([at]) => at > t);
  if (next <= 0) return points[next === 0 ? 0 : points.length - 1][1];
  const [a, from] = points[next - 1], [b, to] = points[next];
  return from + (to - from) * (t - a) / (b - a);
}

/* The attitude at t seconds of a motion's keyframes, as the accelerometer reading of the page's sliders (panel.ts):
   (0, 1, 0) upright */
function acceleration(motion: Attitude[], t: number): [number, number, number] {
  const at = (key: 'roll' | 'lean') =>
    linear(motion.filter((m) => m[key] !== undefined).map((m) => [m.at, m[key]!]), t);
  const r = at('roll') * Math.PI / 180, l = at('lean') * Math.PI / 180;
  return [-Math.sin(r) * Math.cos(l), Math.cos(r) * Math.cos(l), Math.sin(l)];
}

class Recorder {
  readonly frames: Uint8Array[] = [];
  private now = 0;
  private nextFrame = 0;
  private readonly frameMs: number;
  private stream?: { pattern: (frame: number) => Uint8Array; frame: number; next: number; sequence: number };
  mirror?: Mirror;  // drawn by the mirror (offline, stream_remote: screens only a mirror shows)
  sensing?: (record: boolean) => void;  // the values sensed, before each step (Recording.motion, sound)
  private mirrorLast?: Uint8Array;
  timeKnown = true;

  constructor(readonly fw: Firmware, fps: number) {
    this.frameMs = 1000 / fps;
  }

  get epoch(): number {
    return CLOCK.getTime() + this.now;
  }

  /* Runs ms of virtual time; recorded, a frame every 1/fps */
  run(ms: number, record = false, each?: (elapsed: number) => void): void {
    const end = this.now + ms;
    const start = this.now;
    while (this.now < end) {
      each?.(this.now - start);
      this.sensing?.(record);
      // The time shown is that of the step's start, as on the device, the server and the mirrors
      if (this.timeKnown) this.fw.showTime(this.epoch);
      this.fw.step(STEP_MS, this.epoch);
      this.feedStream();
      this.now += STEP_MS;
      const mirrorFrame = this.mirrorFrame();
      if (record && this.now >= this.nextFrame) {
        this.frames.push(this.mirror ? mirrorFrame ?? this.fw.frame() : this.fw.frame());
        this.nextFrame += this.frameMs;
      } else if (!record) {
        this.nextFrame = this.now;
      }
    }
  }

  /* Until the start leaves these states (default: the splash and the wait, then the default mode shows), at most ms */
  boot(record = false, states = ['splash', 'waiting'], ms = BOOT_LIMIT_MS): void {
    let elapsed = 0;
    while (states.includes(this.fw.status().state) && elapsed < ms) {
      this.run(50, record);
      elapsed += 50;
    }
    if (ms === BOOT_LIMIT_MS && states.includes(this.fw.status().state))
      throw new Error(`the start does not end (${states.join(', ')})`);
  }

  service(name: string, args: Record<string, string> = {}): void {
    if (!this.fw.service(name, args)) throw new Error(`the device refused the service ${name} ${JSON.stringify(args)}`);
  }

  lab(kind: 'effect' | 'screen' | 'mode', name: string, type: string, params: Record<string, string>): void {
    if (!this.fw.lab({ kind, name, type, params }))
      throw new Error(`the device refused ${kind} ${name}: type ${type} ${JSON.stringify(params)}`);
    this.mirror?.lab(kind, name, type, params);
  }

  /* E1.31 frames of a test pattern, as an outside sender at 30 fps */
  startStream(patternName = 'plasma'): void {
    const pattern = makePattern(patternName, this.fw.width, this.fw.height);
    if (!pattern) throw new Error(`unknown pattern ${patternName}`);
    this.stream = { pattern, frame: 0, next: this.now, sequence: 0 };
  }

  private feedStream(): void {
    const s = this.stream;
    if (!s || this.now < s.next) return;
    s.next += 1000 / STREAM_FPS;
    const pixels = s.pattern(s.frame++);
    const { first, count } = this.fw.e131Universes();
    const header = { cid: Buffer.from('zs-doc-recorder\0'), sourceName: 'documentation', priority: 100 };
    for (let u = 0; u < count; u++) {
      const data = pixels.subarray(u * LIGHTS_PER_UNIVERSE * 3, Math.min(pixels.length, (u + 1) * LIGHTS_PER_UNIVERSE * 3));
      this.fw.e131(e131Packet(header, first + u, s.sequence, 0, data));
    }
    s.sequence = (s.sequence + 1) & 0xff;
  }

  private mirrorFrame(): Uint8Array | undefined {
    if (!this.mirror) return undefined;
    const display = this.fw.display();
    this.mirror.setState(display.state, display.text, this.epoch);
    const frame = this.mirror.render(this.epoch + this.mirror.delay);
    if (frame) this.mirrorLast = frame.slice();
    return this.mirrorLast;
  }
}

/* Whole sequences, the start included */
function scenario(r: Recorder, name: NonNullable<Recording['scenario']>, seconds: number | undefined): void {
  const config = projectConfig();
  const alert = () => {
    r.service('notify', { type: '2', content: '21°C' });
    r.run(3500, true);
  };
  switch (name) {
    case 'boot':
      r.boot(true);
      r.run((seconds ?? 2) * 1000, true);
      return;
    case 'tour':
      r.boot(true);
      for (const mode of config.modes) {
        r.service('mode', { name: mode });
        r.run(4000, true);
      }
      alert();
      return;
    case 'ota': {
      r.boot();
      r.run(1000, true);
      // As the simulator runs it (server/ota.ts): the progress, then OK shown until the reboot
      const ota = new SimulatedOta(r.fw, 'success', 0);
      r.run(OTA_MS + OTA_REBOOT_MS, true, (elapsed) => ota.tick(elapsed, r.fw));
      return;
    }
    case 'stream':
      r.boot();
      r.service('start_stream');
      r.run(2000, true);
      r.startStream();
      r.run((seconds ?? 4) * 1000, true);
      return;
  }
}

function configuredScreen(slot: string): { type: string; params: Record<string, string> } {
  const screen = projectConfig().catalog?.configured.screens.find((s) => s.slot === slot);
  if (!screen) throw new Error(`no screen in the slot ${slot}`);
  return screen;
}

/* Hands the display the pictures it asks for, read in the folder `pictures`; an error when one is not shown */
async function givePictures(fw: Firmware, pictures: string): Promise<void> {
  const readPicture = (async (url: string) => new Response(await readFile(fileURLToPath(url)))) as typeof fetch;
  const failed: string[] = [];
  await fw.serveIcons(() => undefined, () => undefined, () => pathToFileURL(pictures).href, readPicture,
    (request, outcome) => { if (outcome !== 'ok') failed.push(`${request.url}: ${outcome}`); });
  if (failed.length) throw new Error(`pictures of ${pictures}: ${failed.join(', ')}`);
}

/* `pictures`: the folder of the pictures named by `what.inputs` */
export async function record(what: Recording, fps = 20, pictures = process.cwd()): Promise<Frames> {
  const config = projectConfig();
  const settings = simulatorSettings();
  const fw = await Firmware.load(deviceSettings(config, settings));
  const known = fw.describe().inputs;
  for (const key of Object.keys(what.inputs ?? {}))
    if (!known.includes(key)) throw new Error(`the display has no input ${key}: ${known.join(', ')}`);
  const inputs = { ...startInputs(known, settings), ...what.inputs };
  for (const [key, value] of Object.entries(inputs)) fw.input(key, value);
  const r = new Recorder(fw, fps);
  const ms = (what.seconds ?? 6) * 1000;
  const options = what.options ?? {};
  if (what.motion || what.sound) {
    for (const [name, wanted] of [['motion', what.motion], ['mic', what.sound]] as const)
      if (wanted && !fw.capability(name, true)) throw new Error(`the display has no ${name} capability`);
    const motion = [...what.motion ?? []].sort((a, b) => a.at - b.at);
    const sound = [...what.sound ?? []].sort((a, b) => a.at - b.at).map((s): [number, number] => [s.at, s.level]);
    let taps = 0, recorded = 0;
    const sense = (t: number): void => fw.sensed({
      ...NO_SENSED, taps,
      ...what.motion && { acceleration: acceleration(motion, t) }, ...what.sound && { sound_level: linear(sound, t) },
    });
    sense(0);
    r.sensing = (record) => {
      if (!record) return;
      const t = recorded / 1000;
      taps += motion.filter((m) => m.tap && m.at >= t && m.at < t + STEP_MS / 1000).length;
      sense(t);
      recorded += STEP_MS;
    };
  }

  if (what.screen === 'offline' || what.screen === 'stream_remote') {
    r.mirror = await Mirror.load(pathToFileURL(WEB_MODULE).href);
    for (const [key, value] of Object.entries(inputs)) r.mirror.input(key, value);
  }
  if (what.screen && (what.type || what.options)) {
    r.lab('screen', what.screen, what.type ?? configuredScreen(what.screen).type, options);
  }

  if (what.scenario) {
    scenario(r, what.scenario, what.seconds);
  } else if (what.mode) {
    r.boot();
    r.service('mode', { name: what.mode });
    r.run(SETTLE_MS);
    r.run(ms, true);
  } else if (what.effect || what.effect_type) {
    if (what.effect_type) r.lab('effect', LAB_EFFECT, what.effect_type, options);
    r.boot();
    r.service('start_effect', { name: what.effect ?? LAB_EFFECT });
    r.run(SETTLE_MS);
    r.run(ms, true);
  } else if (what.view) {
    const mode = config.catalog?.configured.modes.find((m) => m.name === what.view);
    if (!mode?.view) throw new Error(`the mode ${what.view} has no view`);
    // A mode keeps its own options; the view's come with `view` = its type (common/lab.ts).
    r.lab('mode', mode.name, mode.type, { ...mode.params, ...options, view: what.type ?? mode.view.type });
    r.boot();
    r.service('mode', { name: mode.name });
    r.run(SETTLE_MS);
    if (picturePaths(what.inputs).length) {
      await givePictures(fw, pictures);
      r.run(SETTLE_MS);
    }
    r.run(ms, true);
  } else if (what.notify || what.screen === 'notification') {
    const notify = what.notify ?? { type: 0, content: '21°C' };
    r.boot();
    r.run(500);
    if (what.lead) r.run(what.lead * 1000, true);
    r.service('notify', { type: String(notify.type), content: notify.content });
    r.run(SETTLE_MS);
    r.run(ms, true);
  } else if (what.screen) {
    switch (what.screen) {
      case 'splash':
        r.boot(true, ['splash'], ms);  // from the first step, as the device starts
        break;
      case 'waiting':
        r.timeKnown = false;  // no time from Home Assistant yet: the wait lasts
        r.boot(false, ['splash']);
        r.run(ms, true);
        break;
      case 'ota':
        r.boot();
        r.fw.otaStart();
        r.run(SETTLE_MS);
        r.run(ms, true, (elapsed) => r.fw.otaProgress(Math.min(1, elapsed / ms)));
        break;
      case 'stream_waiting':
        r.boot();
        r.service('start_stream');
        r.run(SETTLE_MS);
        r.run(ms, true);
        break;
      case 'stream_remote':
        r.boot();
        r.service('start_stream');
        r.startStream();
        r.run(1000);
        r.run(ms, true);
        break;
      case 'offline':
        r.boot();
        r.run(1000);
        r.mirror!.setOffline(true, 'SINCE 12:24');
        r.run(ms, true);
        break;
      default:
        throw new Error(`unknown slot ${what.screen}`);
    }
  } else {
    throw new Error(`nothing to record in ${JSON.stringify(what)}`);
  }
  if (!r.frames.length) throw new Error(`no frame recorded for ${JSON.stringify(what)}`);
  return { width: fw.width, height: fw.height, fps, frames: r.frames, look: resolveLook(settings.led ?? config.led) };
}

export function writeFrames(output: string, recording: Frames): void {
  const header = Buffer.alloc(12);
  header.writeUInt32LE(recording.width, 0);
  header.writeUInt32LE(recording.height, 4);
  header.writeUInt32LE(recording.fps, 8);
  writeFileSync(output, Buffer.concat([header, ...recording.frames.map((f) => Buffer.from(f))]));
  writeFileSync(`${output}.json`, `${JSON.stringify({ look: recording.look })}\n`);
}

/* The command line's WHAT */
function parse(text: string): Recording {
  if (text.startsWith('{')) return JSON.parse(text) as Recording;
  if (text.startsWith('mode:')) return { mode: text.slice(5), seconds: 4 };
  if (text.startsWith('effect:')) return { effect: text.slice(7) };
  if (text === 'alert') return { notify: { type: 2, content: '21°C' }, seconds: 3.5 };
  if (['boot', 'tour', 'ota', 'stream'].includes(text)) return { scenario: text as Recording['scenario'] };
  throw new Error(`unknown recording ${text}: boot, tour, ota, stream, alert, mode:<name>, effect:<name> or JSON`);
}

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const [what = 'tour', output = 'frames.bin', fps = '20'] = process.argv.slice(2);
  const recording = await record(parse(what), Number(fps));
  writeFrames(output, recording);
  console.log(`${output}: ${recording.frames.length} frames ${recording.width}x${recording.height} at ${fps} fps`);
}
