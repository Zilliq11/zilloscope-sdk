/* Messages between the simulator server and the page. Frames travel as binary WebSocket messages
   (width x height x 3 bytes, RGB888); everything else is JSON text. */

import type { LedSettings } from '../../common/display.js';

export interface ServiceArgInfo {
  name: string;
  type: 'bool' | 'int' | 'float' | 'string';
}

export interface ServiceInfo {
  name: string;
  args: ServiceArgInfo[];
}

/* Test bench: the types compiled into the display's simulator, with their options (components/zilloscope/
   registry.py, catalog), and what the YAML configured. Option values travel as text, as params.h reads them. */
export interface OptionInfo {
  name: string;
  kind: 'bool' | 'int' | 'float' | 'choice' | 'color' | 'text';
  min?: number;
  max?: number;
  choices?: string[];
  default?: string;
  hint?: string;
}

export interface TypeInfo {
  options: OptionInfo[];
  slots?: string[];  // screens: the slots it can fill (empty: any)
}

export interface Catalog {
  effects: Record<string, TypeInfo>;
  screens: Record<string, TypeInfo>;
  notifications: Record<string, TypeInfo>;
  views: Record<string, Record<string, TypeInfo>>;  // by mode type
  configured: {
    screens: { slot: string; type: string; params: Record<string, string> }[];
    modes: { name: string; type: string; params: Record<string, string>;
             view: { type: string; options: Record<string, string> } | null }[];
    effects: { name: string; type: string; params: Record<string, string> }[];
  };
}

/* A definition changed by the test bench (sim/lab.h): an effect (replaced or added), a screen by its slot, a mode
   (its type and options, the view's included as params.h gets them) */
export interface LabDefinition {
  kind: 'effect' | 'screen' | 'mode';
  name: string;
  type: string;
  params: Record<string, string>;
}

/* Time shown by the simulated device (test bench): its clock shifted by offset_ms from the step that starts at from_ms
   (a step boundary set 1.5 s ahead, so that the mirrors, which draw the past, switch at the same step), by
   previous_ms before it. 0: the real time. Only the time shown moves: the steps keep the PC's clock. */
export interface ClockShift {
  offset_ms: number;
  from_ms: number;
  previous_ms: number;
}

export const NO_CLOCK_SHIFT: ClockShift = { offset_ms: 0, from_ms: 0, previous_ms: 0 };

/* The shift for the step that starts at stepStartMs */
export function clockShiftAt(clock: ClockShift, stepStartMs: number): number {
  return stepStartMs >= clock.from_ms ? clock.offset_ms : clock.previous_ms;
}

/* Test patterns of the built-in E1.31 sources (server/e131-packets.ts) and of tools/stream.ts */
export const PATTERNS = ['grid', 'plasma', 'gradient', 'chase', 'universes', 'solid'] as const;

export interface Description {
  services: ServiceInfo[];
  modes: string[];
  effects: string[];
  width: number;
  height: number;
  /* The display (projects/<project>) and the fingerprint of its compiled configuration (tools/gen_config.py) */
  project: string;
  fingerprint: string;
  /* Keys of the Home Assistant values the modes read ("<mode>.<field>", mode.h InputSpec) */
  inputs: string[];
  /* LED look of the page (<project>.simulator.json "led": a preset and overrides, common/display.ts) */
  led?: LedSettings;
  /* Test bench (config.json, catalog) */
  catalog?: Catalog;
  /* The capabilities the YAML enables (components/zilloscope/capabilities.h), that the page can make present */
  capabilities: string[];
  /* The extensions' entities the YAML declares (components/zilloscope/extension.h): the page shows their values and
     sets the declared settings and the other writable ones */
  extension_entities: ExtensionEntity[];
}

/* An extension's entity, as Home Assistant sees it (registry.py, Entity): platform one of registry.ENTITY_PLATFORMS;
   setting: a declared setting, its value kept by the display (settings_store.h) */
export interface ExtensionEntity {
  extension: string;
  key: string;
  platform: string;
  name: string;
  unit: string;
  setting: boolean;
  min: number;
  max: number;
  step: number;
  options: string[];
}

export interface Status {
  state: string;
  mode: string;
  effect: string;
  /* What the panels get (0..255, 0 when off): the page and the cards only tell lit from dark */
  brightness: number;
  /* Home Assistant's setting (0..100 % of max_brightness) and the display power */
  brightness_percent: number;
  display_on: boolean;
  power_w: number;
  queue: number;
  fps: number;
  /* ESPHome native API: clients that said Hello, and whether Home Assistant set an encryption key */
  api_clients: number;
  api_encrypted: boolean;
  /* The device's step and the hash of its frame at that step: the page checks its mirror against them */
  step: number;
  frame_hash: number;
  /* E1.31 packets per second shown (stream mode) */
  e131_pps: number;
  /* False while the device shows a mode its mirrors cannot draw (paint): the server then sends its frames */
  mirrorable: boolean;
  /* A live effect that saves its state runs: the mirrors follow it from the {t: 'live'} messages, no frames sent */
  live_followable?: boolean;
  /* Port of the display's own web page (zilloscope_web), when the YAML has it */
  web_port?: number;
  /* The capabilities present (components/zilloscope/capabilities.h), of those the YAML enables */
  capabilities?: string[];
  /* The extensions' entities' values as last published, by "extension.key" (as text: extension.h) */
  extension_values?: Record<string, string>;
  /* The setup assistants (components/zilloscope/setup.h) */
  setup?: SetupStatus;
}

/* The setup assistant running (extension empty without one), its step from 0, whether its condition is met, its live
   values; and where each procedure's result comes from ("set 2026-12-07", "from YAML", "not set"), by extension */
export interface SetupStatus {
  extension: string;
  step: number;
  ready: boolean;
  live: Record<string, string>;
  states: Record<string, string>;
}

/* The device's display state and notification text, as its display_state / display_notification sensors */
export interface DisplayState {
  state: string;
  text: string;
}

export type ServerMessage =
  | { t: 'describe'; description: Description; inputs: Record<string, string>; display: DisplayState;
      lab: LabDefinition[]; clock: ClockShift }
  /* The time shown changed (test bench): the mirrors shift theirs the same way */
  | { t: 'clock'; clock: ClockShift }
  /* A test bench definition the device applied: the mirrors apply it too */
  | { t: 'lab'; definition: LabDefinition }
  | { t: 'status'; status: Status }
  | { t: 'event'; key: string; value: string }
  /* A message of the display's live feature (components/zilloscope_web/live_feature.h), base64: to the mirror
     (Mirror.live). A page or card that connects gets the last snapshot and the values since (common/live-cache.ts). */
  | { t: 'live'; data: string }
  | { t: 'log'; line: string };

export type PageMessage =
  | { t: 'service'; name: string; args: Record<string, string> }
  | { t: 'input'; key: string; value: string }
  | { t: 'brightness'; value: number }  // percent, as the Brightness number of Home Assistant
  | { t: 'display'; on: boolean }
  /* no_time_ms: the time withheld that long after the start (the waiting screen) */
  | { t: 'restart'; no_time_ms?: number }
  /* Test bench: apply a definition (an effect is started at once), or restart without any */
  | { t: 'lab'; definition: LabDefinition }
  | { t: 'lab_reset' }
  /* Test bench: a built-in E1.31 source (1 or 2, to try the arbitration) sends a pattern to the device as an outside
     sender would, at a priority; stopping it sends the Stream_Terminated packets. color: of the solid pattern */
  | { t: 'source'; slot: number; pattern: string; priority: number; color?: string }
  | { t: 'source_stop'; slot: number }
  /* Test bench: the time shown, offset_ms from the real time (0: the real time) */
  | { t: 'clock'; offset_ms: number }
  /* A simulated OTA: the progress over ota_ms, then a reboot (success) or, from 60 %, an error and back */
  | { t: 'ota'; outcome: 'success' | 'error' }
  /* Capabilities (components/zilloscope/capabilities.h) the simulator brings itself: whether one is present, and the
     values they sense, as a binding gives them on the device (kept across restarts). One the YAML does not enable
     stays absent. */
  | { t: 'capability'; name: string; present: boolean }
  | { t: 'sensed'; values: Partial<Sensed> }
  /* An extension's entity set from the page, as Home Assistant sets it (a button: "press"); a declared setting is kept */
  | { t: 'extension'; extension: string; key: string; value: string }
  /* A setup assistant led from the page (components/zilloscope/controller.h): begin and reset name the extension,
     command a control's key and value (a button: "press"); one at a time */
  | { t: 'setup'; op: 'begin' | 'reset'; extension: string }
  | { t: 'setup'; op: 'command'; key: string; value: string }
  | { t: 'setup'; op: 'next' | 'cancel' };

/* The values the capabilities sense (capabilities.h, Sensed): lux, someone there, acceleration in g (x, y, z), dB, the
   taps on the frame so far (a change is a tap) */
export interface Sensed {
  lux: number;
  presence: boolean;
  acceleration: [number, number, number];
  sound_level: number;
  taps: number;
}
export const NO_SENSED: Sensed = { lux: 0, presence: false, acceleration: [0, 0, 0], sound_level: 0, taps: 0 };

/* Names and values as the simulated device and the mirrors read them (sim/arguments.h): a "name=value" a line; a value's
   backslashes and line breaks escaped, so that it arrives whole, as on the device (a notification's text, a list among a
   mode's options). */
export function argumentLines(values: Record<string, string>): string {
  const escape = (value: string) => value.replace(/\\/g, '\\\\').replace(/\n/g, '\\n').replace(/\r/g, '\\r');
  return Object.entries(values).map(([name, value]) => `${name}=${escape(value)}`).join('\n');
}
