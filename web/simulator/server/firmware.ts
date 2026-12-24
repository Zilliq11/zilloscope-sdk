/* The display's logic compiled to WebAssembly (tools/build_wasm.py, project.ts), as the server sees it. */
import { statSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

import { clockShiftAt, labText, NO_CLOCK_SHIFT, type ClockShift, type Description, type Sensed } from '../shared/messages.js';
import { firmwareCrypto } from './crypto.js';
import { parseEvents } from './events.js';
import { SIM_MODULE } from './project.js';
import {
  deliverIcon, fetchIcon, parseIconRequests, relativeToHomeAssistant, type IconRequest,
} from '../../common/remote-icons.js';
import type { StorageAsk } from '../../common/kept-icons.js';
import { Client, HEADER, Type, VERSION } from '../../common/protocol.js';

export { ROOT } from './project.js';

interface WasmModule {
  HEAPU8: Uint8Array;
  _malloc(size: number): number;
  _free(pointer: number): void;
  ccall(name: string, returnType: 'number' | 'string' | null, types: string[], values: unknown[]): unknown;
}

/* A message of the web channel: to a client, or to every client but `except` (to = -1) */
export interface WebMessage {
  to: number;
  except: number;
  data: Uint8Array;
}

export class Firmware {
  private constructor(private readonly wasm: WasmModule) {}

  /* settings: identity, entity names and kept states (sim.cpp, zs_config); the display's configuration itself is
     compiled in */
  static async load(settings: Record<string, string>): Promise<Firmware> {
    // A new URL only when the module was built again: Node keeps every module it imported, so one URL per restart
    // grew the server at each; the factory reads the .wasm again at each call anyway.
    const version = Math.trunc(statSync(SIM_MODULE).mtimeMs);
    const factory = (await import(`${pathToFileURL(SIM_MODULE).href}?v=${version}`)).default as
      (options: object) => Promise<WasmModule>;
    const firmware = new Firmware(await factory({ zsCrypto: firmwareCrypto() }));
    for (const [key, value] of Object.entries(settings)) {
      if ((firmware.wasm.ccall('zs_config', 'number', ['string', 'string'], [key, value]) as number) !== 1)
        throw new Error(`the simulated device does not know the setting ${key}=${value}: `
          + 'server and module of different versions?');
    }
    if ((firmware.wasm.ccall('zs_init', 'number', [], []) as number) !== 1)
      throw new Error('the compiled configuration is refused: a type registered in Python is missing in C++');
    return firmware;
  }

  /* The PC's local time at `date`, with its offset from UTC (published to the mirrors) */
  setTime(date: Date): void {
    this.wasm.ccall('zs_set_time', null, Array(8).fill('number'), [
      date.getFullYear(), date.getMonth() + 1, date.getDate(), date.getDay(),
      date.getHours(), date.getMinutes(), date.getSeconds(), -date.getTimezoneOffset(),
    ]);
  }

  /* The time shown during the step of epochMs: the step's start, as on the device and the mirrors (types.h,
     step_start_ms), shifted by the test bench's time (clock). What the server, the mirror test and the illustrations
     give before each step. */
  showTime(epochMs: number, clock: ClockShift = NO_CLOCK_SHIFT): void {
    const start = this.stepStart(epochMs);
    this.setTime(new Date(start + clockShiftAt(clock, start)));
  }

  /* FNV-1a of the frame (sim.cpp, zs_frame_hash), as zsm_frame_hash() of the mirror */
  frameHash(): number {
    return (this.wasm.ccall('zs_frame_hash', 'number', [], []) as number) >>> 0;
  }

  /* One frame: dtMs of monotonic time (API), epochMs = the clock that numbers the display steps */
  step(dtMs: number, epochMs = Date.now()): void {
    this.wasm.ccall('zs_tick', null, ['number', 'number'], [epochMs, dtMs]);
  }

  /* The icons it asks for (remote_icons.h), and its modes' pictures: fetched and handed back; `seen` gets each request
     (the page's mirror may then fetch the same addresses through this server). An address relative to Home Assistant
     is put after `homeAssistant()`; while it is unknown, the module keeps the request (Controller::
     network_icon_requests, as on the device). `fetcher`: fetch, or one that reads files (record.ts). Returns when
     they are all handed back; `served` gets each outcome ("ok", else why not). */
  async serveIcons(seen: (request: IconRequest) => void, log: (line: string) => void,
    homeAssistant: () => string | undefined = () => undefined, fetcher: typeof fetch = fetch,
    served?: (request: IconRequest, outcome: string) => void): Promise<void> {
    const base = homeAssistant() ?? '';
    const requests = parseIconRequests(this.wasm.ccall('zs_icon_requests', 'string', ['string'], [base]) as string);
    await Promise.all(requests.map(async (request) => {
      const url = relativeToHomeAssistant(request.url) ? base + request.url : request.url;
      seen(request);
      const outcome = deliverIcon(this.wasm, 'zs', request, await fetchIcon(url, request.etag, fetcher));
      served?.(request, outcome);
      log(`icon: ${request.name} #${request.generation} ${url}: ${outcome}`);
      const resized = outcome === 'ok'
        ? this.wasm.ccall('zs_icon_resized', 'string', ['string'], [request.name]) as string : '';
      if (resized) log(`warning: icon ${request.name}: ${resized}, draw it at that size for sharp pixels (${url})`);
    }));
  }

  stepIndex(): number {
    return (this.wasm.ccall('zs_step_index', 'number', [], []) as number) >>> 0;
  }

  get stepMs(): number {
    return this.wasm.ccall('zs_step_ms', 'number', [], []) as number;
  }

  /* Start of the step of epochMs: the time to show during it (types.h, step_start_ms) */
  stepStart(epochMs: number): number {
    const stepMs = this.wasm.ccall('zs_step_ms', 'number', [], []) as number;
    return epochMs - (epochMs % stepMs);
  }

  /* What mirrors need: the encoded display state and the notification text */
  display(): { state: string; text: string } {
    return {
      state: this.wasm.ccall('zs_display_state', 'string', [], []) as string,
      text: this.wasm.ccall('zs_notification_text', 'string', [], []) as string,
    };
  }

  frame(): Uint8Array {
    const pointer = this.wasm.ccall('zs_frame', 'number', [], []) as number;
    const size = this.width * this.height * 3;
    return this.wasm.HEAPU8.slice(pointer, pointer + size);
  }

  get width(): number {
    return this.wasm.ccall('zs_width', 'number', [], []) as number;
  }

  get height(): number {
    return this.wasm.ccall('zs_height', 'number', [], []) as number;
  }

  input(key: string, value: string): void {
    this.wasm.ccall('zs_input', null, ['string', 'string'], [key, value]);
  }

  /* A capability the simulator brings (components/zilloscope/capabilities.h): present or not; false for a name the
     core does not know. The controller takes it at the next step, and only if the YAML enables it. */
  capability(name: string, present: boolean): boolean {
    return this.wasm.ccall('zs_capability', 'number', ['string', 'number'], [name, present ? 1 : 0]) === 1;
  }

  /* An extension's entity set from the page, as Home Assistant sets it (extension.h); false for one the YAML does not
     declare */
  extensionControl(extension: string, key: string, value: string): boolean {
    return this.wasm.ccall('zs_extension_control', 'number', ['string', 'string', 'string'],
                           [extension, key, value]) === 1;
  }

  /* A setup assistant's call (sim.cpp, zs_setup): op begin and reset (a: the extension), command (a: the control's
     key, b: its value), next, cancel; false if the controller refused it */
  setup(op: string, a = '', b = ''): boolean {
    return this.wasm.ccall('zs_setup', 'number', ['string', 'string', 'string'], [op, a, b]) === 1;
  }

  /* The values the capabilities sense, taken at the next step */
  sensed(values: Sensed): void {
    const [x, y, z] = values.acceleration;
    this.wasm.ccall('zs_sensed', null, ['number', 'number', 'number', 'number', 'number', 'number', 'number'],
                    [values.lux, values.presence ? 1 : 0, x, y, z, values.sound_level, values.taps]);
  }

  /* As Home Assistant would set them: 0..100 % of max_brightness, and the display power */
  brightness(percent: number): void {
    this.wasm.ccall('zs_brightness', null, ['number'], [percent]);
  }

  setDisplayOn(on: boolean): void {
    this.wasm.ccall('zs_display', null, ['number'], [on ? 1 : 0]);
  }

  /* A simulated OTA, as the ESPHome binding's listener: start (nothing published until it ends), progress 0..1,
     end, and back to the mode after a failure */
  otaStart(): void {
    this.wasm.ccall('zs_ota_start', null, [], []);
  }

  otaProgress(fraction: number): void {
    this.wasm.ccall('zs_ota_progress', null, ['number'], [fraction]);
  }

  otaEnd(success: boolean): void {
    this.wasm.ccall('zs_ota_end', null, ['number'], [success ? 1 : 0]);
  }

  otaResume(): void {
    this.wasm.ccall('zs_ota_resume', null, [], []);
  }

  /* Test bench (sim/lab.h): false if refused (unknown slot or type) */
  lab(definition: import('../shared/messages.js').LabDefinition): boolean {
    const text = labText(definition.params);
    return (this.wasm.ccall('zs_lab', 'number', ['string', 'string', 'string', 'string'],
      [definition.kind, definition.name, definition.type, text]) as number) === 1;
  }

  /* The arguments as "name=value" lines; a value's backslashes and line breaks escaped (sim.cpp, zs_service), so a
     notification's text arrives whole, as on the device */
  service(name: string, args: Record<string, string>): boolean {
    const escape = (value: string) => value.replace(/\\/g, '\\\\').replace(/\n/g, '\\n').replace(/\r/g, '\\r');
    const text = Object.entries(args).map(([k, v]) => `${k}=${escape(v)}`).join('\n');
    return (this.wasm.ccall('zs_service', 'number', ['string', 'string'], [name, text]) as number) === 1;
  }

  events(): Array<[string, string]> {
    return parseEvents(this.wasm.ccall('zs_events', 'string', [], []) as string);
  }

  /* ---- ESPHome native API */
  /* One UDP payload of the E1.31 port; true if it was shown (stream mode, arbitration: controller.h) */
  e131(packet: Uint8Array): boolean {
    const pointer = this.wasm.ccall('zs_api_buffer', 'number', ['number'], [packet.length]) as number;
    this.wasm.HEAPU8.set(packet, pointer);
    return (this.wasm.ccall('zs_e131', 'number', ['number', 'number'], [pointer, packet.length]) as number) === 1;
  }

  /* Packets shown, and the sequence counters of their sources (e131_arbiter.h, E131Counts) */
  e131Counts(): { packets: number; missing: number; late: number } {
    return {
      packets: (this.wasm.ccall('zs_e131_packets', 'number', [], []) as number) >>> 0,
      missing: (this.wasm.ccall('zs_e131_missing', 'number', [], []) as number) >>> 0,
      late: (this.wasm.ccall('zs_e131_late', 'number', [], []) as number) >>> 0,
    };
  }

  e131Universes(): { first: number; count: number } {
    return {
      first: this.wasm.ccall('zs_e131_first', 'number', [], []) as number,
      count: this.wasm.ccall('zs_e131_count', 'number', [], []) as number,
    };
  }

  /* ---- web channel (zilloscope_web/protocol.h): a client's message, and what the channel sends back: to a client,
     or to every client but `except` (to -1) */
  web(client: number, data: Uint8Array): WebMessage[] {
    const pointer = this.wasm.ccall('zs_api_buffer', 'number', ['number'], [data.length]) as number;
    this.wasm.HEAPU8.set(data, pointer);
    this.wasm.ccall('zs_web', null, ['number', 'number'], [client, data.length]);
    return this.webPending();
  }

  /* A request of its storage feature over its HTTP fallback, as the add-on's relay makes it to the device (the icons
     it keeps: common/kept-icons.ts) */
  storageAsk(): StorageAsk {
    return async (type, payload, answer) => {
      const message = new Uint8Array(HEADER + payload.length);
      message.set([VERSION, type, 1]);
      message.set(payload, HEADER);
      for (const reply of this.web(Client.HTTP, message)) {
        if (reply.to !== Client.HTTP) continue;
        if (reply.data[1] === answer) return reply.data.slice(HEADER);
        if (reply.data[1] === Type.ERROR) throw new Error(`the display refused (error ${reply.data[HEADER]})`);
      }
      throw new Error('the display did not answer');
    };
  }

  /* A client has left: the features forget it (an upload in progress), as on the device */
  webClosed(client: number): WebMessage[] {
    this.wasm.ccall('zs_web_closed', null, ['number'], [client]);
    return this.webPending();
  }

  /* What the channel sent by itself (the home feature's states, at each step) */
  webPending(): WebMessage[] {
    const length = this.wasm.ccall('zs_web_output_length', 'number', [], []) as number;
    const out: WebMessage[] = [];
    if (length === 0) return out;
    const base = this.wasm.ccall('zs_web_output', 'number', [], []) as number;
    const bytes = this.wasm.HEAPU8.slice(base, base + length);
    this.wasm.ccall('zs_web_sent', null, [], []);
    const view = new DataView(bytes.buffer);
    for (let at = 0; at < bytes.length;) {
      const to = view.getInt32(at, true), except = view.getInt32(at + 4, true), size = view.getUint32(at + 8, true);
      out.push({ to, except, data: bytes.slice(at + 12, at + 12 + size) });
      at += 12 + size;
    }
    return out;
  }

  /* The live feature's messages to the server's own client (sim/port/sim.cpp, kPageClient): for the page and the
     cards linked to the simulator */
  livePending(): Uint8Array[] {
    const length = this.wasm.ccall('zs_live_output_length', 'number', [], []) as number;
    const out: Uint8Array[] = [];
    if (length === 0) return out;
    const base = this.wasm.ccall('zs_live_output', 'number', [], []) as number;
    const bytes = this.wasm.HEAPU8.slice(base, base + length);
    this.wasm.ccall('zs_live_sent', null, [], []);
    const view = new DataView(bytes.buffer);
    for (let at = 0; at < bytes.length;) {
      const size = view.getUint32(at, true);
      out.push(bytes.slice(at + 4, at + 4 + size));
      at += 4 + size;
    }
    return out;
  }

  get webProtocol(): number {
    return this.wasm.ccall('zs_web_protocol', 'number', [], []) as number;
  }

  /* The /zilloscope/info document, written by the channel as on the device (protocol.h, web_info_json) */
  webInfo(name: string, wsPort: number, gallery: string): string {
    return this.wasm.ccall('zs_web_info', 'string', ['string', 'number', 'string'], [name, wsPort, gallery]) as string;
  }

  apiOpen(): number {
    return this.wasm.ccall('zs_api_open', 'number', [], []) as number;
  }

  apiReceive(id: number, data: Uint8Array): void {
    const pointer = this.wasm.ccall('zs_api_buffer', 'number', ['number'], [data.length]) as number;
    this.wasm.HEAPU8.set(data, pointer);
    this.wasm.ccall('zs_api_receive', null, ['number', 'number'], [id, data.length]);
  }

  apiTakeOutput(id: number): Uint8Array {
    const length = this.wasm.ccall('zs_api_output_length', 'number', ['number'], [id]) as number;
    if (length === 0) return new Uint8Array(0);
    const pointer = this.wasm.ccall('zs_api_output', 'number', ['number'], [id]) as number;
    const bytes = this.wasm.HEAPU8.slice(pointer, pointer + length);
    this.wasm.ccall('zs_api_sent', null, ['number', 'number'], [id, length]);
    return bytes;
  }

  apiFinished(id: number): boolean {
    return (this.wasm.ccall('zs_api_finished', 'number', ['number'], [id]) as number) === 1;
  }

  /* The client's name, from its hello ("Home Assistant 2026.12.1"), '' before it */
  apiClientName(id: number): string {
    return this.wasm.ccall('zs_api_client_name', 'string', ['number'], [id]) as string;
  }

  apiClosed(id: number): void {
    this.wasm.ccall('zs_api_closed', null, ['number'], [id]);
  }

  apiClients(): number {
    return this.wasm.ccall('zs_api_clients', 'number', [], []) as number;
  }

  apiTxt(): Record<string, string> {
    const text = this.wasm.ccall('zs_api_txt', 'string', [], []) as string;
    return Object.fromEntries(text.split('\n').filter(Boolean).map((l) => [l.slice(0, l.indexOf('=')), l.slice(l.indexOf('=') + 1)]));
  }

  /* Current time according to Home Assistant, null until it answered */
  haTime(): Date | null {
    const epoch = this.wasm.ccall('zs_ha_epoch', 'number', [], []) as number;
    return epoch ? new Date(epoch * 1000) : null;
  }

  /* Encryption key set ("set:<base64>") or cleared ("clear:") by Home Assistant since the last call, else "" */
  apiTakeKey(): string {
    return this.wasm.ccall('zs_api_take_key', 'string', [], []) as string;
  }

  logs(): string[] {
    return (this.wasm.ccall('zs_log', 'string', [], []) as string).split('\n').filter(Boolean);
  }

  describe(): Description {
    return JSON.parse(this.wasm.ccall('zs_describe', 'string', [], []) as string) as Description;
  }

  status(): Omit<import('../shared/messages.js').Status, 'fps'> {
    return JSON.parse(this.wasm.ccall('zs_status', 'string', [], []) as string);
  }
}
