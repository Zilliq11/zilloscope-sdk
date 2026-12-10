/* The display state a device publishes (its display_state sensor, the page's STATE): its fields, by position, as
   components/zilloscope/display_state.h writes them. Only the mirror module (WebAssembly) decodes it whole; the web
   code reads a few fields through these names.
   "2;project;width;height;fingerprint;at;state;since;mode;effect;effect_since;ntype;nsince;ntimeout;brightness;
    seed;live;clock;shift;utc_offset;capabilities;setup;item" */

export const DISPLAY_STATE_VERSION = '2';

export const Field = {
  VERSION: 0,
  PROJECT: 1,
  WIDTH: 2,
  HEIGHT: 3,
  FINGERPRINT: 4,
  AT: 5,
  STATE: 6,
  SINCE: 7,
  MODE: 8,
  EFFECT: 9,
  EFFECT_SINCE: 10,
  NOTIFICATION_TYPE: 11,
  NOTIFICATION_SINCE: 12,
  NOTIFICATION_TIMEOUT: 13,
  BRIGHTNESS: 14,
  SEED: 15,
  LIVE: 16,  // optional from here (an older device)
  CLOCK: 17,
  SHIFT: 18,
  UTC_OFFSET: 19,
  CAPABILITIES: 20,  // those present, a mask in hexadecimal (components/zilloscope/capabilities.h)
  SETUP: 21,  // the setup assistant running, "<extension>:<step>" (components/zilloscope/setup.h), empty without one
  ITEM: 22,  // Home Assistant's choice of an item in the current mode, "<item>:<from>:<since>:<rotate>" (hexadecimal), empty for none
} as const;

/* The fields of a display state of this version, undefined for another or a truncated one */
export function displayFields(state: string | undefined): string[] | undefined {
  const f = state?.split(';');
  return f && f.length >= Field.LIVE && f[Field.VERSION] === DISPLAY_STATE_VERSION ? f : undefined;
}

/* The device's offset from UTC in minutes (the time it shows); undefined for a device older than the field */
export function utcOffset(fields: string[]): number | undefined {
  const text = fields[Field.UTC_OFFSET];
  const minutes = text ? Number(text) : NaN;
  return Number.isInteger(minutes) ? minutes : undefined;
}

/* The setup assistant the device runs (its extension, its step from 0); undefined without one */
export function setupSession(fields: string[]): { extension: string; step: number } | undefined {
  const text = fields[Field.SETUP] ?? '';
  const colon = text.indexOf(':');
  if (colon <= 0) return undefined;
  const step = Number(text.slice(colon + 1));
  return Number.isInteger(step) && step >= 0 ? { extension: text.slice(0, colon), step } : undefined;
}

export interface WallTime {
  year: number; month: number; day: number; weekday: number; hour: number; minute: number; second: number;
}

/* The time shown at epochMs: in the device's zone (its offset from UTC, in minutes), or in this browser's when it is
   unknown. month: 1 to 12; weekday: 0 = Sunday. */
export function wallTime(epochMs: number, offsetMin?: number): WallTime {
  if (offsetMin === undefined) {
    const d = new Date(epochMs);
    return { year: d.getFullYear(), month: d.getMonth() + 1, day: d.getDate(), weekday: d.getDay(),
             hour: d.getHours(), minute: d.getMinutes(), second: d.getSeconds() };
  }
  const d = new Date(epochMs + offsetMin * 60_000);
  return { year: d.getUTCFullYear(), month: d.getUTCMonth() + 1, day: d.getUTCDate(), weekday: d.getUTCDay(),
           hour: d.getUTCHours(), minute: d.getUTCMinutes(), second: d.getUTCSeconds() };
}
