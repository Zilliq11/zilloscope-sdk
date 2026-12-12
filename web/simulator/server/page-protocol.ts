/* The messages of the simulator's page and of the cards' test bench (shared/messages.ts, PageMessage): what each does
   to the simulated device, and to what the server keeps across the device's restarts. Without a server: main.ts hands
   it its WebSocket's messages, page-protocol.test.ts a fake device. */
import { clockShiftAt, NO_CLOCK_SHIFT, NO_SENSED, type ClockShift, type LabDefinition, type PageMessage,
  type Sensed, type ServerMessage } from '../shared/messages.js';
import type { BuiltinSources } from './e131-source.js';
import type { Firmware } from './firmware.js';
import type { OtaOutcome } from './ota.js';

export const CLOCK_SHIFT_AHEAD_MS = 1500;  // a new time shown (test bench) takes effect that much later, on every mirror at once

/* What the server keeps across the device's restarts, as given from the page */
export interface Kept {
  inputs: Record<string, string>;  // Home Assistant's values
  capabilities: Record<string, boolean>;  // the simulator's capabilities, present or not
  sensed: Sensed;  // the values they sense
  lab: LabDefinition[];  // the test bench's definitions, applied again after each restart (until lab_reset)
  clock: ClockShift;  // the time shown, shifted (until set back to the real time)
  noTimeUntil: number;  // the restart test: the time withheld until then (the waiting screen)
}

export function keptAtStart(): Kept {
  return { inputs: {}, capabilities: {}, sensed: NO_SENSED, lab: [], clock: NO_CLOCK_SHIFT, noTimeUntil: 0 };
}

/* What of the simulated device the page drives */
export type PageFirmware = Pick<Firmware, 'service' | 'input' | 'brightness' | 'capability' | 'sensed' | 'setDisplayOn'
  | 'extensionControl' | 'setup' | 'lab' | 'stepStart' | 'stepMs'>;

export interface PageContext {
  firmware(): PageFirmware;  // the device of now (a restart replaces it)
  kept: Kept;
  broadcast(message: ServerMessage): void;  // to every page and card
  log(line: string): void;  // the server's log, shown in the pages
  restart(): Promise<void>;
  sources: Pick<BuiltinSources, 'start' | 'stop'>;  // the built-in E1.31 sources
  ota(outcome: OtaOutcome): void;  // a simulated OTA, unless one runs
  now(): number;  // the PC's clock, that numbers the device's steps
}

export async function onPageMessage(message: PageMessage, ctx: PageContext): Promise<void> {
  const firmware = ctx.firmware();
  const kept = ctx.kept;
  switch (message.t) {
    case 'service':
      if (!firmware.service(message.name, message.args)) console.warn(`service ${message.name} refused`);
      break;
    case 'input':
      kept.inputs[message.key] = message.value;
      firmware.input(message.key, message.value);
      ctx.broadcast({ t: 'event', key: `input.${message.key}`, value: message.value });  // mirrors follow
      break;
    case 'brightness':
      firmware.brightness(Math.max(0, Math.min(100, Math.round(message.value))));
      break;
    case 'capability':  // the mirrors learn it from the display state
      if (firmware.capability(message.name, message.present)) kept.capabilities[message.name] = message.present;
      else ctx.log(`capability ${message.name}: unknown`);
      break;
    case 'sensed':
      kept.sensed = { ...kept.sensed, ...message.values };
      firmware.sensed(kept.sensed);
      break;
    case 'display':
      firmware.setDisplayOn(message.on);
      break;
    case 'extension':
      if (!firmware.extensionControl(message.extension, message.key, message.value))
        ctx.log(`extension ${message.extension}.${message.key}: unknown`);
      break;
    case 'setup': {
      const taken = message.op === 'begin' || message.op === 'reset' ? firmware.setup(message.op, message.extension)
        : message.op === 'command' ? firmware.setup('command', message.key, message.value)
        : firmware.setup(message.op);
      if (!taken) ctx.log(`setup ${message.op}: refused`);
      break;
    }
    case 'restart':
      kept.noTimeUntil = message.no_time_ms ? ctx.now() + message.no_time_ms : 0;
      await ctx.restart();
      break;
    case 'lab': {
      const definition = message.definition;
      if (!firmware.lab(definition)) {
        ctx.log(`lab: ${definition.kind} ${definition.name} (${definition.type}) refused`);
        break;
      }
      kept.lab = [...kept.lab.filter((d) => d.kind !== definition.kind || d.name !== definition.name), definition];
      ctx.broadcast({ t: 'lab', definition });
      ctx.log(`lab: ${definition.kind} ${definition.name} = ${definition.type} ${JSON.stringify(definition.params)}`);
      if (definition.kind === 'effect') firmware.service('start_effect', { name: definition.name });
      else if (definition.kind === 'mode') firmware.service('mode', { name: definition.name });
      break;
    }
    case 'clock': {
      // From a step well ahead: the mirrors draw the past (250 ms on the page, 500 ms in a card), and this PC's WSL
      // clock, which numbers the device's steps, wanders by some hundreds of ms from the viewers' clock.
      const start = firmware.stepStart(ctx.now());
      const from = start + Math.ceil(CLOCK_SHIFT_AHEAD_MS / firmware.stepMs) * firmware.stepMs;
      kept.clock = { offset_ms: Math.round(message.offset_ms), from_ms: from, previous_ms: clockShiftAt(kept.clock, start) };
      ctx.broadcast({ t: 'clock', clock: kept.clock });
      ctx.log(kept.clock.offset_ms ? `clock: shown ${new Date(from + kept.clock.offset_ms).toLocaleString('fr-FR')}`
        : 'clock: real time');
      break;
    }
    case 'source':
      if (!ctx.sources.start(message.slot, message.pattern, message.priority, message.color))
        ctx.log(`e131: built-in source ${message.slot}: ${message.pattern} refused`);
      break;
    case 'source_stop':
      ctx.sources.stop(message.slot);
      break;
    case 'lab_reset':
      kept.lab = [];
      ctx.log('lab: back to the YAML');
      await ctx.restart();
      break;
    case 'ota':
      ctx.ota(message.outcome);
      break;
  }
}
