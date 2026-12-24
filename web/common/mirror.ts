/* Mirror of a zilloscope display in the browser: the device's own logic (sim/mirror, WebAssembly, with the display's
   configuration compiled in) fed with its published display state. Shared by the simulator page and the Home
   Assistant card, which load the display's module from /zilloscope/<project>.js (simulator) or
   /local/zilloscope/<project>.js (Home Assistant). */

import type { LedSettings } from './display.js';
import { displayFields, Field, utcOffset, wallTime } from './display-state.js';
import { argumentLines, clockShiftAt, NO_CLOCK_SHIFT, type ClockShift } from '../simulator/shared/messages.js';
import { HEADER, LiveType } from './protocol.js';
import { serveIcons, type IconModule } from './remote-icons.js';

type ModuleFactory = () => Promise<unknown>;

/* The version of the calls this code makes to a mirror module (sim/mirror/mirror.cpp, zsm_abi): raised with them. A
   module older than zsm_abi is of version 1. The card puts it in the module's address too: a card of another version
   reads its own module, not the browser's copy of another one. */
export const MIRROR_ABI = 4;  // 2: zsm_tick_budget; 3: zsm_live, zsm_live_effect; 4: zsm_set_time's offset

/* The display named by a "2;" display state: the module to load and the configuration it must be built from */
export interface DisplayHeader {
  project: string;
  width: number;
  height: number;
  fingerprint: string;
}

/* A Home Assistant value a mode reads: the mirror's input `key` follows `entity` (its state, or `attribute`) */
export interface InputSource {
  key: string;
  entity: string;
  attribute: string;
}

/* Delay bounds when following the clock of the device (see Mirror.setState) */
const MARGIN_MS = 80;
const MAX_LAG_MS = 3000;  // later than this: a state sent again (reconnection), not one that just changed...
const MAX_CLOCK_LAG_MS = 10000;  // ...unless the next ones are as late: this viewer's clock is ahead, followed so far
const LAG_SAMPLES = 12;
/* A live effect's values (Mirror.live) must arrive before their step is drawn: the delay is kept above the smallest
   lag of the last LAG_SAMPLES messages (the smallest: a relay's kept values, seconds old, come in a burst at first),
   plus the steps a message gathers (4, 132 ms) and some jitter of the network */
const LIVE_MARGIN_MS = 250;
/* Catching up after a pause (a hidden tab, a card off screen): the steps run in one frame, adjusted to take about
   CATCH_UP_MS, the rest at the next frames (the page stays responsive; only the last step is shown) */
const CATCH_UP_MS = 8;
const MIN_BUDGET = 30;
const MAX_BUDGET = 1820;  // the controller's kMaxCatchUpSteps

interface MirrorModule {
  HEAPU8: Uint8Array;
  ccall(name: string, ret: string | null, types: string[], args: unknown[]): unknown;
}

export class Mirror {
  readonly width: number;
  readonly height: number;
  private readonly stepMs: number;
  private lastStep = -1;
  private lastFrame: Uint8Array | null = null;
  private state = '';
  private text = '';
  private offline = false;
  private offlineSince = '';
  /* Frame hashes of the last steps, to compare with the device */
  private readonly hashes = new Map<number, number>();
  /* How late the last display states arrived, in ms of this viewer's clock after the step they apply to */
  private readonly lags: number[] = [];
  private statesSeen = 0;
  /* States in a row later than MAX_LAG_MS, and the lag of the last one followed */
  private late = 0;
  private ahead = 0;
  /* How late the live feature's values arrived (Mirror.live), in ms after their step */
  private readonly liveLags: number[] = [];
  private delayMs: number;
  /* Time shown shifted (a simulator's test bench), as the simulated device shifts it */
  private clock: ClockShift = NO_CLOCK_SHIFT;
  /* The device's offset from UTC (the time it shows), from step `at` on; `before` until then (a change of summer
     time arrives ahead of its step); undefined: a device older than the field, this browser's zone instead */
  private zone: { at: number; minutes?: number; before?: number } = { at: 0 };
  /* Steps run by one frame while catching up */
  private budget = 120;
  /* How the icons the display downloads are fetched (remote-icons.ts): fetch, or through a server (the simulator
     page's, CORS); and what each fetch gave, for the page */
  iconFetcher: typeof fetch = (input, init) => fetch(input, init);
  /* A picture (a cover) fetched at its address on Home Assistant's origin when it has one: a card's */
  preferLocalPictures = false;

  /* The icons of `url` asked again (an icon the display keeps, sent anew: the display reloads it at once); a module
     built before this call does nothing */
  reloadIcon(url: string): void {
    if (typeof (this.m as unknown as Record<string, unknown>)._zsm_icon_reload === 'function')
      this.m.ccall('zsm_icon_reload', null, ['string'], [url]);
  }
  onIcon?: (name: string, outcome: string) => void;

  /* delayMs: the mirror shows the device's past by this much, so that a state change always arrives before the
     step it applies to is drawn (page on the same PC: 250 ms; Home Assistant card: 500 ms, the state going through HA) */
  private constructor(private readonly m: MirrorModule, private readonly baseDelayMs: number) {
    this.delayMs = baseDelayMs;
    this.width = m.ccall('zsm_width', 'number', [], []) as number;
    this.height = m.ccall('zsm_height', 'number', [], []) as number;
    this.stepMs = m.ccall('zsm_step_ms', 'number', [], []) as number;
  }

  /* The display's mirror module (an Emscripten ES module, <project>_web.mjs) at `url` */
  static async load(url: string, delayMs = 250): Promise<Mirror> {
    const factory = (await import(/* @vite-ignore */ url)).default as ModuleFactory;
    return Mirror.create(factory, delayMs);
  }

  static async create(factory: ModuleFactory, delayMs = 250): Promise<Mirror> {
    const m = (await factory()) as MirrorModule;
    const abi = typeof (m as unknown as Record<string, unknown>)._zsm_abi === 'function'
      ? m.ccall('zsm_abi', 'number', [], []) as number : 1;
    if (abi !== MIRROR_ABI)
      throw new Error(`a mirror module of version ${abi}, this code calls version ${MIRROR_ABI}: copy the modules built ` +
        `with it`);
    if ((m.ccall('zsm_init', 'number', [], []) as number) !== 1)
      throw new Error('mirror: the compiled configuration is refused');
    return new Mirror(m, delayMs);
  }

  /* The display and the fingerprint of the configuration compiled in (tools/gen_config.py) */
  get project(): string {
    return this.m.ccall('zsm_project', 'string', [], []) as string;
  }

  get fingerprint(): string {
    return this.m.ccall('zsm_fingerprint', 'string', [], []) as string;
  }

  /* Project, size and fingerprint of a "2;" display state; undefined for an older or malformed one */
  static header(state: string | undefined): DisplayHeader | undefined {
    const f = displayFields(state);
    if (!f) return undefined;
    return { project: f[Field.PROJECT], width: Number(f[Field.WIDTH]), height: Number(f[Field.HEIGHT]),
             fingerprint: f[Field.FINGERPRINT] };
  }

  /* The device's display_state and display_notification; unchanged values are ignored.
     A new display state also tells how late it arrived: the step it applies to (`at`) against this viewer's clock.
     The mirror keeps its delay above the latest lags, so that a state always arrives before its step is drawn,
     whatever the gap between the device's clock and this one (seconds on a PC whose WSL clock drifts). */
  setState(state: string, text = this.text, receivedAt = Date.now()): void {
    if (state === this.state && text === this.text) return;
    const changed = state !== this.state;
    this.state = state;
    this.text = text;
    if (!state) return;
    this.m.ccall('zsm_mirror', 'number', ['string', 'string'], [state, text]);
    const fields = displayFields(state);
    const minutes = fields && utcOffset(fields);
    if (fields && minutes !== this.zone.minutes)
      this.zone = { at: Number(fields[Field.AT]) >>> 0, minutes, before: this.zone.minutes };
    // The first state is a snapshot: it applies from its last change, maybe long ago, and tells nothing of the lag.
    if (changed && this.statesSeen++ > 0) this.followClock(state, receivedAt);
  }

  private followClock(state: string, receivedAt: number): void {
    const at = Number(displayFields(state)?.[Field.AT]);
    if (!Number.isFinite(at)) return;
    const here = Math.floor(receivedAt / this.stepMs) >>> 0;
    const lag = ((here - at) | 0) * this.stepMs;  // signed: the step counters wrap at 2^32
    // One late state is one sent again; several in a row, this viewer's clock ahead of the device's (a tablet
    // without NTP): followed, up to MAX_CLOCK_LAG_MS, or the mirror would draw the device's future.
    if (lag > MAX_LAG_MS) {
      this.late++;
      if (this.late < 2 || lag > MAX_CLOCK_LAG_MS) return;
      this.ahead = lag;
    } else {
      this.late = this.ahead = 0;
    }
    this.lags.push(lag);
    if (this.lags.length > LAG_SAMPLES) this.lags.shift();
    this.adjustDelay();
  }

  private adjustDelay(): void {
    const states = this.lags.length ? Math.max(...this.lags) + MARGIN_MS : 0;
    const live = this.liveLags.length ? Math.min(...this.liveLags) + LIVE_MARGIN_MS : 0;
    const wanted = Math.max(this.baseDelayMs, states, live);
    // Up at once (a state arrived too late); down only by a clear margin (each change jumps the animation).
    if (wanted > this.delayMs || wanted < this.delayMs - 4 * MARGIN_MS) this.delayMs = wanted;
  }

  /* The current delay: how far in the past the mirror shows the device */
  get delay(): number {
    return this.delayMs;
  }

  /* By how much this viewer's clock is ahead of the device's, in ms, when the states keep arriving later than
     MAX_LAG_MS (followed up to MAX_CLOCK_LAG_MS); 0 otherwise */
  get clockAhead(): number {
    return this.ahead;
  }

  /* The Home Assistant values the display's modes read (its YAML), to subscribe to and pass to input() */
  inputs(): InputSource[] {
    const text = this.m.ccall('zsm_inputs', 'string', [], []) as string;
    return text.split('\n').filter(Boolean).map((line) => {
      const [key, entity, attribute] = line.split('\t');
      return { key, entity, attribute: attribute ?? '' };
    });
  }

  /* The project's default LED look (<project>.simulator.json, "led") */
  get led(): LedSettings {
    try {
      return JSON.parse(this.m.ccall('zsm_led', 'string', [], []) as string) as LedSettings;
    } catch {
      return {};
    }
  }

  setText(text: string): void {
    this.setState(this.state, text);
  }

  /* The device publishes nothing (its display state is unavailable): the offline screen instead of the display,
     `since` as its last line ("SINCE 14:32"). The mirror keeps running underneath. */
  setOffline(on: boolean, since = ''): void {
    if (on === this.offline && since === this.offlineSince) return;
    this.offline = on;
    this.offlineSince = since;
    this.m.ccall('zsm_offline', null, ['number', 'string'], [on ? 1 : 0, since]);
  }

  /* Test bench of the simulator page (sim/lab.h): a definition the device applied. kind: effect, screen (by slot)
     or mode; false if refused. */
  lab(kind: string, name: string, type: string, params: Record<string, string>): boolean {
    const text = argumentLines(params);
    return (this.m.ccall('zsm_lab', 'number', ['string', 'string', 'string', 'string'], [kind, name, type, text]) as number) === 1;
  }

  input(key: string, value: string): void {
    this.m.ccall('zsm_input', null, ['string', 'string'], [key, value]);
  }

  /* Modes and effects known to the firmware */
  list(kind: 'modes' | 'effects'): string[] {
    const text = this.m.ccall('zsm_list', 'string', ['string'], [kind]) as string;
    return text ? text.split(',') : [];
  }

  /* The type of a mode ("paint", "effects"...), "" for an unknown one; a module older than the export: the name, as
     the projects name their modes after their type */
  modeType(name: string): string {
    if (!name) return '';
    if (typeof (this.m as unknown as Record<string, unknown>)._zsm_mode_type !== 'function') return name;
    return this.m.ccall('zsm_mode_type', 'string', ['string'], [name]) as string;
  }

  get brightness(): number {
    return this.m.ccall('zsm_brightness', 'number', [], []) as number;
  }

  /* The device's offset from UTC, in minutes, as its last display state gave it (undefined: not given) */
  get utcOffset(): number | undefined {
    return this.zone.minutes;
  }

  /* The simulated device shows another time (test bench, ServerMessage clock): the same shift, from the same step */
  setClock(clock: ClockShift): void {
    this.clock = clock;
  }

  /* A message of the display's live feature (a snapshot's part, or values: components/zilloscope_web/live_feature.h),
     passed on by the add-on's relay or the simulator: what the mirror follows a live effect from. True if taken.
     receivedAt: when it came (Date.now()), for a message received now, not given again from a cache: the delay then
     follows how late the values come (a device whose clock lags this viewer's, the network). */
  live(message: Uint8Array, receivedAt?: number): boolean {
    const taken = (this.m.ccall('zsm_live', 'number', ['array', 'number'], [message, message.length]) as number) === 1;
    // Received now (not given again from a cache): how late its last step came
    if (taken && receivedAt !== undefined && message[1] === LiveType.SENSED && message.length >= HEADER + 5) {
      const count = message[HEADER];
      const first = new DataView(message.buffer, message.byteOffset + HEADER + 1, 4).getUint32(0, true);
      const here = Math.floor(receivedAt / this.stepMs) >>> 0;
      const lag = ((here - ((first + count - 1) >>> 0)) | 0) * this.stepMs;
      if (lag <= MAX_CLOCK_LAG_MS) {
        this.liveLags.push(lag);
        if (this.liveLags.length > LAG_SAMPLES) this.liveLags.shift();
        this.adjustDelay();
      }
    }
    return taken;
  }

  /* A live effect is drawn (one that draws what the display senses): a card then asks the relay for the messages it is
     followed from (live) */
  get liveEffect(): boolean {
    return (this.m.ccall('zsm_live_effect', 'number', [], []) as number) === 1;
  }

  /* False while the device shows a mode whose pixels the mirror does not receive (the paint mode, drawn from the
     device's web page): the frame is then black, to be covered by a placeholder */
  get frameKnown(): boolean {
    return (this.m.ccall('zsm_frame_known', 'number', [], []) as number) === 1;
  }

  /* The last step rendered (-1 before the first) and its frame, valid until the next render: what the other views of
     a shared mirror draw (MirrorPool), the first view of a step having rendered it */
  get renderedStep(): number {
    return this.lastStep;
  }

  get frame(): Uint8Array | null {
    return this.lastFrame;
  }

  /* Renders the step of `now` minus the delay; returns the frame if the step changed, else null. The step is the
     device's (types.h, step_of_epoch_ms: 32 bits): an unchanged one costs no call to the module (60 or 120 frames a
     second for 30 steps). Far behind (after a pause), a frame runs a part of the steps and returns null: the next
     frames go on, and the step reached is drawn. */
  render(now = Date.now()): Uint8Array | null {
    const epochMs = now - this.delayMs;
    const target = Math.floor(epochMs / this.stepMs) >>> 0;
    if (target === this.lastStep) return null;
    // The time at the start of the step, as the device shows it for the same step (types.h, step_start_ms)
    const start = epochMs - (epochMs % this.stepMs);
    const zone = ((target - this.zone.at) | 0) >= 0 ? this.zone.minutes : this.zone.before;  // steps wrap at 2^32
    const shifted = start + clockShiftAt(this.clock, start);
    const t = wallTime(shifted, zone);
    // The offset with it (this browser's when the device's is unknown, as wallTime): the time back in UTC.
    const offset = zone ?? -new Date(shifted).getTimezoneOffset();
    this.m.ccall('zsm_set_time', null, Array(8).fill('number'), [
      t.year, t.month, t.day, t.weekday, t.hour, t.minute, t.second, offset,
    ]);
    const started = performance.now();
    const step = (this.m.ccall('zsm_tick_budget', 'number', ['number', 'number'], [epochMs, this.budget]) as number) >>> 0;
    if (step !== target) {
      const spent = performance.now() - started;
      this.budget = Math.round(Math.min(MAX_BUDGET, Math.max(MIN_BUDGET, this.budget * CATCH_UP_MS / Math.max(spent, 0.5))));
      return null;
    }
    if (step === this.lastStep) return null;
    this.lastStep = step;
    // The icons it asks for (at its start, a mode entered, a reloading input changed): fetched, then decoded by it.
    // Optional calls (a module built before them has none): the version of the calls stays the same.
    if (typeof (this.m as unknown as Record<string, unknown>)._zsm_icon_requests === 'function')
      void serveIcons(this.m as unknown as IconModule, 'zsm', this.iconFetcher,
        (request, outcome) => this.onIcon?.(request.name, outcome), undefined, this.preferLocalPictures);
    // A frame the mirror cannot know (paint mode) is not compared with the device's
    if (this.frameKnown) this.hashes.set(step, (this.m.ccall('zsm_frame_hash', 'number', [], []) as number) >>> 0);
    if (this.hashes.size > 256) this.hashes.delete(this.hashes.keys().next().value as number);
    const pointer = this.m.ccall('zsm_frame', 'number', [], []) as number;
    this.lastFrame = this.m.HEAPU8.subarray(pointer, pointer + this.width * this.height * 3);
    return this.lastFrame;
  }

  /* The hash of the last step rendered (zsm_frame_hash), undefined when its frame cannot be known (paint mode) */
  get frameHash(): number | undefined {
    return this.hashes.get(this.lastStep);
  }

  /* true / false when this step was rendered here too, undefined otherwise */
  matches(step: number, hash: number): boolean | undefined {
    const own = this.hashes.get(step >>> 0);
    return own === undefined ? undefined : own === hash >>> 0;
  }
}

/* Mirrors shared by the views that show the same device through the same module with the same delay (Home Assistant
   cards on one or several dashboards): the mirror is deterministic, so fed the same display states and inputs it draws
   the same frames, and one instance (2 MB of WebAssembly memory, its steps run once) serves them all. A view that
   changes its mirror (a simulator's test bench: definitions, a shifted clock) keeps one of its own. */
export class MirrorPool {
  private readonly entries = new Map<string, { mirror: Promise<Mirror>; users: number }>();

  /* The mirror of `key`, loaded by `load` if no view holds it; each acquire is released once */
  acquire(key: string, load: () => Promise<Mirror>): Promise<Mirror> {
    let entry = this.entries.get(key);
    if (!entry) {
      const mirror = load();
      entry = { mirror, users: 0 };
      this.entries.set(key, entry);
      const own = entry;
      // A module that fails is not kept: the next try loads it again
      mirror.catch(() => { if (this.entries.get(key) === own) this.entries.delete(key); });
    }
    entry.users++;
    return entry.mirror;
  }

  release(key: string): void {
    const entry = this.entries.get(key);
    if (entry && --entry.users <= 0) this.entries.delete(key);
  }

  /* Views holding the mirror of `key` (tests) */
  users(key: string): number {
    return this.entries.get(key)?.users ?? 0;
  }
}
