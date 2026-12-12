/* The page's messages (page-protocol.ts), as the server applies them: to a fake device and to what it keeps */
import assert from 'node:assert/strict';
import { test } from 'node:test';

import { NO_CLOCK_SHIFT, type LabDefinition, type ServerMessage } from '../shared/messages';
import { CLOCK_SHIFT_AHEAD_MS, keptAtStart, onPageMessage, type PageContext, type PageFirmware } from './page-protocol';

function context(refuse: string[] = []) {
  const calls: string[] = [];
  const firmware: PageFirmware = {
    service: (name, args) => (calls.push(`service ${name} ${JSON.stringify(args)}`), !refuse.includes(name)),
    input: (key, value) => void calls.push(`input ${key}=${value}`),
    brightness: (percent) => void calls.push(`brightness ${percent}`),
    capability: (name, present) => (calls.push(`capability ${name} ${present}`), !refuse.includes(name)),
    sensed: (values) => void calls.push(`sensed ${values.lux}`),
    setDisplayOn: (on) => void calls.push(`display ${on}`),
    extensionControl: (extension, key, value) => (calls.push(`extension ${extension}.${key}=${value}`), true),
    setup: (op, a = '', b = '') => (calls.push(`setup ${op} ${a} ${b}`.trim()), true),
    lab: (definition) => (calls.push(`lab ${definition.name}`), !refuse.includes(definition.type)),
    stepStart: (epochMs) => epochMs - (epochMs % 33),
    stepMs: 33,
  };
  const sent: ServerMessage[] = [];
  const log: string[] = [];
  const ctx: PageContext & { restarts: number; otas: string[] } = {
    firmware: () => firmware,
    kept: keptAtStart(),
    broadcast: (message) => void sent.push(message),
    log: (line) => void log.push(line),
    restart: async () => void ctx.restarts++,
    sources: { start: () => true, stop: () => undefined },
    ota: (outcome) => void ctx.otas.push(outcome),
    now: () => 10_000,
    restarts: 0,
    otas: [],
  };
  return { ctx, calls, sent, log };
}

test('an input: given to the device, kept, and told to the mirrors', async () => {
  const { ctx, calls, sent } = context();
  await onPageMessage({ t: 'input', key: 'meteo.temperature', value: '21' }, ctx);
  assert.deepEqual(calls, ['input meteo.temperature=21']);
  assert.deepEqual(ctx.kept.inputs, { 'meteo.temperature': '21' });
  assert.deepEqual(sent, [{ t: 'event', key: 'input.meteo.temperature', value: '21' }]);
});

test('the brightness rounded within 0 to 100; a capability kept only when the device knows it', async () => {
  const { ctx, calls, log } = context(['radar']);
  await onPageMessage({ t: 'brightness', value: 140.4 }, ctx);
  await onPageMessage({ t: 'brightness', value: 12.6 }, ctx);
  await onPageMessage({ t: 'capability', name: 'light', present: true }, ctx);
  await onPageMessage({ t: 'capability', name: 'radar', present: true }, ctx);
  assert.deepEqual(calls, ['brightness 100', 'brightness 13', 'capability light true', 'capability radar true']);
  assert.deepEqual(ctx.kept.capabilities, { light: true });
  assert.deepEqual(log, ['capability radar: unknown']);
});

test('the sensed values merged and kept', async () => {
  const { ctx } = context();
  await onPageMessage({ t: 'sensed', values: { lux: 40 } }, ctx);
  await onPageMessage({ t: 'sensed', values: { presence: true } }, ctx);
  assert.equal(ctx.kept.sensed.lux, 40);
  assert.equal(ctx.kept.sensed.presence, true);
});

test('a setup operation: its arguments by kind', async () => {
  const { ctx, calls } = context();
  await onPageMessage({ t: 'setup', op: 'begin', extension: 'light' }, ctx);
  await onPageMessage({ t: 'setup', op: 'command', key: 'offset', value: '3' }, ctx);
  await onPageMessage({ t: 'setup', op: 'next' }, ctx);
  assert.deepEqual(calls, ['setup begin light', 'setup command offset 3', 'setup next']);
});

test('the test bench: a definition kept in place of the one of the same slot, its effect started; one refused', async () => {
  const { ctx, calls, sent, log } = context(['broken']);
  const first: LabDefinition = { kind: 'effect', name: 'lab', type: 'plasma', params: {} };
  const second: LabDefinition = { kind: 'effect', name: 'lab', type: 'fire', params: { block: '1' } };
  await onPageMessage({ t: 'lab', definition: first }, ctx);
  await onPageMessage({ t: 'lab', definition: second }, ctx);
  await onPageMessage({ t: 'lab', definition: { kind: 'mode', name: 'clock', type: 'broken', params: {} } }, ctx);
  assert.deepEqual(ctx.kept.lab, [second]);
  assert.deepEqual(sent, [{ t: 'lab', definition: first }, { t: 'lab', definition: second }]);
  assert.deepEqual(calls.filter((c) => c.startsWith('service')), Array(2).fill('service start_effect {"name":"lab"}'));
  assert.equal(log.at(-1), 'lab: mode clock (broken) refused');
  await onPageMessage({ t: 'lab_reset' }, ctx);
  assert.deepEqual(ctx.kept.lab, []);
  assert.equal(ctx.restarts, 1);
});

test('a time shown from a step well ahead, the previous shift kept until then', async () => {
  const { ctx, sent } = context();
  await onPageMessage({ t: 'clock', offset_ms: 3_600_000.4 }, ctx);
  const start = 10_000 - (10_000 % 33);
  const from = start + Math.ceil(CLOCK_SHIFT_AHEAD_MS / 33) * 33;
  assert.deepEqual(ctx.kept.clock, { offset_ms: 3_600_000, from_ms: from, previous_ms: NO_CLOCK_SHIFT.offset_ms });
  assert.deepEqual(sent, [{ t: 'clock', clock: ctx.kept.clock }]);
});

test('a restart withholds the time when asked; an OTA handed over', async () => {
  const { ctx } = context();
  await onPageMessage({ t: 'restart', no_time_ms: 10_000 }, ctx);
  assert.equal(ctx.kept.noTimeUntil, 20_000);
  await onPageMessage({ t: 'restart' }, ctx);
  assert.equal(ctx.kept.noTimeUntil, 0);
  assert.equal(ctx.restarts, 2);
  await onPageMessage({ t: 'ota', outcome: 'error' }, ctx);
  assert.deepEqual(ctx.otas, ['error']);
});
