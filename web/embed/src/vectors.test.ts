/* The page's side of the web channel's shared messages, tests/web-channel/vectors.txt and payloads.txt: the ones it
   writes are those bytes (HELLO_REQUEST, PING, CANVAS_REQUEST, OPS, CALL, REQUEST, POWER, BRIGHTNESS, and the
   storage's SAVE, DATA, LIST, GET, DELETE), the ones it reads give what they say (HELLO, PONG, ERROR, CANVAS, ACK,
   DRAWN, the fallback's framing, INFO, STATE, NEXT, ITEMS, IMAGE, /zilloscope/info), read by the page's own code. The
   display's and the relay's tests read the same files. */
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { mock, test } from 'node:test';

import { DISPLAY_STATE_VERSION, Field, displayFields } from '../../common/display-state';
import { Writer } from '../../common/paint';
import { HomeType, PaintType, SetupType, StorageType } from '../../common/protocol';
import { Channel, ErrorCode, HEADER, Type, VERSION, frame, helloFeatures, unframe, type ChannelHost } from './channel';
import { HomeClient, encodeCall, parseInfo, parseState } from './home/client';
import { PaintSession } from './paint/session';
import { encodeCommand, encodeText, parseProcedure, parseSetupState } from './setup/client';
import { DeviceStore, encodeSave, type StorageChannel } from './paint/stores';
import { encodeIconSave } from '../../common/kept-icons';

const VECTORS = new Map<string, Uint8Array>();
for (const line of readFileSync(new URL('../../../tests/web-channel/vectors.txt', import.meta.url), 'utf8').split('\n')) {
  if (!line.trim() || line.startsWith('#')) continue;
  const [name, ...hex] = line.trim().split(/\s+/);
  VECTORS.set(name, Uint8Array.from(hex.join('').match(/../g) ?? [], (byte) => parseInt(byte, 16)));
}
const vector = (name: string): Uint8Array => {
  const bytes = VECTORS.get(name);
  assert.ok(bytes, `no ${name} in tests/web-channel/vectors.txt`);
  return bytes;
};
const payload = (name: string) => vector(name).subarray(HEADER);

/* payloads.txt: a name, then the JSON as the display writes it */
const PAYLOADS = new Map<string, string>();
for (const line of readFileSync(new URL('../../../tests/web-channel/payloads.txt', import.meta.url), 'utf8').split('\n')) {
  if (!line.trim() || line.startsWith('#')) continue;
  const match = /^(\S+)\s+(.*)$/.exec(line.trim());
  if (match) PAYLOADS.set(match[1], match[2]);
}
const json = (name: string): string => {
  const text = PAYLOADS.get(name);
  assert.ok(text, `no ${name} in tests/web-channel/payloads.txt`);
  return text;
};
/* A message the display sends: its header, then a JSON payload */
const withJson = (type: number, request: number, name: string): Uint8Array =>
  frame(type, new TextEncoder().encode(json(name)), request);
/* What the page sent (type and payload) is the vector's message, whatever its request number */
const sentAs = (name: string, sent: { type: number; payload?: Uint8Array }) =>
  assert.deepEqual(frame(sent.type, sent.payload ?? new Uint8Array(), vector(name)[2]), vector(name), name);

test('what the page writes: the shared bytes', () => {
  assert.deepEqual(frame(Type.HELLO_REQUEST, new Uint8Array()), vector('hello_request'));
  assert.deepEqual(frame(Type.PING, Uint8Array.of(1, 2, 3, 4)), vector('ping'));
  assert.deepEqual(frame(PaintType.CANVAS_REQUEST, new Uint8Array(), 7), vector('canvas_request'));
  assert.deepEqual(frame(HomeType.CALL, encodeCall('notify', { type: 1, content: 'Hello' }), 5), vector('call_notify'));
  assert.deepEqual(frame(StorageType.SAVE, encodeSave(300, 'left'), 9), vector('save'));
  assert.deepEqual(frame(StorageType.SAVE, encodeIconSave(300, 'logo', 6, 'flash'), 14), vector('save_icon'));
});

/* A channel that reads what it is given, as from the display */
function channel(): { channel: Channel; dispatch: (message: Uint8Array) => void } {
  const host: ChannelHost = { socket: () => { throw new Error('no socket'); }, fetch: () => new Promise(() => {}), now: () => 0 };
  const c = new Channel({ name: 't', protocol: VERSION, width: 35, height: 25, ws_port: 81, esphome_ui: false, features: [] },
                        host);
  return { channel: c, dispatch: (message) => (c as unknown as { dispatch(m: Uint8Array): void }).dispatch(message) };
}

test('what the page reads: HELLO, ERROR, the fallback framing', () => {
  assert.deepEqual(helloFeatures(payload('hello')), [{ name: 'home', first: 24, last: 29 }, { name: 'paint', first: 16, last: 20 }]);
  const { channel: c, dispatch } = channel();
  dispatch(vector('hello'));
  assert.equal(c.problem, null, 'the display of the vectors: the page\'s size, the page\'s ranges');
  const errors: number[][] = [];
  c.onError((code, type, request) => errors.push([code, type, request]));
  dispatch(vector('error_version'));
  assert.deepEqual(errors, [[ErrorCode.VERSION, Type.PING, 0]]);
  assert.deepEqual(unframe(vector('http_pong_hello')), [vector('pong'), vector('hello')]);
  assert.equal(new DataView(payload('pong').buffer, payload('pong').byteOffset).getUint32(0, true), 0x04030201,
               'PONG gives the token back');
});

test('what the page reads: CANVAS', () => {
  const session = new PaintSession(2, 1, { send: () => true }, () => 0);
  session.canvas.data.fill(255);
  session.receive(PaintType.CANVAS, payload('canvas'));
  assert.deepEqual([...session.canvas.data], [0, 0, 0, 0, 0, 0], 'the 2 x 1 drawing, black');
});

test('the paint mode: OPS written, ACK and DRAWN read', () => {
  const sent: { type: number; payload?: Uint8Array }[] = [];
  const session = new PaintSession(2, 1, { send: (type, payload) => { sent.push({ type, payload }); } }, () => 0);
  const red = new Writer();
  red.stroke(1, [255, 0, 0], [[0, 0]]);
  session.draw([red.bytes]);
  assert.equal(sent.length, 1);
  sentAs('ops', sent[0]);
  assert.equal(session.idle, false, 'the batch in flight');
  session.receive(PaintType.ACK, payload('ack'));
  assert.equal(session.idle, true, 'acknowledged');
  const other = new PaintSession(2, 1, { send: () => true }, () => 0);
  other.receive(PaintType.DRAWN, payload('drawn'));
  assert.deepEqual([...other.canvas.data], [255, 0, 0, 0, 0, 0], 'another browser\'s batch drawn');
});

test('the home tab: REQUEST, POWER and BRIGHTNESS written; INFO and STATE read', () => {
  mock.timers.enable({ apis: ['setInterval'] });
  try {
    const sent: { type: number; payload?: Uint8Array }[] = [];
    const listeners = new Map<number, (payload: Uint8Array, request: number) => void>();
    const channel = {
      state: 'live',
      on: (type: number, listener: (payload: Uint8Array, request: number) => void) => { listeners.set(type, listener); },
      onConnect: () => {},
      send: (type: number, payload?: Uint8Array) => { sent.push({ type, payload }); return true; },
    };
    const home = new HomeClient(channel as unknown as Channel);
    home.request();
    home.power(false);
    home.brightness(40);
    sentAs('home_request', sent[0]);
    sentAs('power_off', sent[1]);
    sentAs('brightness_40', sent[2]);
    listeners.get(HomeType.INFO)!(withJson(HomeType.INFO, 7, 'info').subarray(HEADER), 7);
    listeners.get(HomeType.STATE)!(withJson(HomeType.STATE, 7, 'state').subarray(HEADER), 7);
    assert.ok(parseInfo(json('info')) && parseState(json('state')), 'both read');
    assert.equal(home.info?.project, 'test');
    assert.deepEqual(home.info?.modes[0], { name: 'time', type: 'clock' });
    assert.deepEqual(home.info?.effects, ['sparks', 'fill']);
    assert.deepEqual(home.info?.notification_types.map((n) => n.value), [0, 1, 2, 4]);
    assert.equal(home.info?.mirror, false);
    assert.equal(home.state?.mode, 'time');
    assert.equal(home.state?.effect, 'none', 'none outside the effects mode');
    assert.equal(home.state?.on, true);
    assert.equal(home.state?.brightness, 100);
    const fields = displayFields(home.state?.display);
    assert.ok(fields, 'a display state of this version');
    assert.equal(fields[Field.VERSION], DISPLAY_STATE_VERSION);
    assert.equal(fields[Field.PROJECT], 'test');
    assert.equal(fields[Field.MODE], 'time');
    assert.equal(fields[Field.EFFECT], 'none');
    assert.equal(fields[Field.NOTIFICATION_TYPE], '-1', 'no notification');
    assert.equal(Object.keys(Field).length, fields.length, 'every field the page knows, none more');
  } finally {
    mock.timers.reset();
  }
});

test('the display\'s storage: SAVE, DATA, LIST, GET, DELETE written; NEXT, ITEMS, IMAGE read', async () => {
  const answers = new Map<number, Uint8Array>([
    [9, vector('next_0')], [10, vector('next_6')], [11, withJson(StorageType.ITEMS, 11, 'items')],
    [12, vector('image')], [13, withJson(StorageType.ITEMS, 13, 'items_empty')],
  ]);
  const sent: Uint8Array[] = [];
  const listeners = new Set<{ type: number; listener: (payload: Uint8Array, request: number) => void }>();
  let next = 9;
  const channel: StorageChannel = {
    nextRequest: () => next++,
    send: (type, payload = new Uint8Array(), request = 0) => {
      sent.push(frame(type, payload, request));
      const answer = answers.get(request)!;
      queueMicrotask(() => {
        for (const l of [...listeners]) if (l.type === answer[1]) l.listener(answer.subarray(HEADER), answer[2]);
      });
      return true;
    },
    on: (type, listener) => { const l = { type, listener }; listeners.add(l); return () => listeners.delete(l); },
    onError: () => () => {},
  };
  const store = new DeviceStore(channel, 2, 1, () => 'png');
  mock.method(Date, 'now', () => 300_500);
  try {
    await store.save('left', Uint8Array.of(255, 0, 0, 0, 255, 0));
  } finally {
    mock.restoreAll();
  }
  assert.deepEqual(sent, [vector('save'), vector('data')]);
  const images = await store.list();
  assert.deepEqual(sent.at(-1), vector('list'));
  assert.deepEqual(images.map(({ id, name, saved }) => ({ id, name, saved })), [{ id: '12c', name: 'left', saved: 300_000 }]);
  assert.deepEqual(store.room, { used: 6, total: 60 });
  assert.deepEqual([...await store.pixels(images[0])], [255, 0, 0, 0, 255, 0]);
  assert.deepEqual(sent.at(-1), vector('get'));
  await store.remove(images[0]);
  assert.deepEqual(sent.at(-1), vector('delete'));
});

test('/zilloscope/info as the page reads it', () => {
  const info = JSON.parse(json('web_info')) as Record<string, unknown>;
  assert.equal(info.protocol, VERSION);
  assert.equal(typeof info.name, 'string');
  for (const key of ['width', 'height', 'ws_port']) assert.equal(typeof info[key], 'number', key);
  assert.equal(typeof info.esphome_ui, 'boolean');
  assert.ok(Array.isArray(info.features) && info.features.every((f) => typeof f === 'string'));
  assert.ok(Array.isArray(info.home_entities));
});

test('the setup feature: what the page writes, and the procedure and state it reads', () => {
  sentAs('setup_request', { type: SetupType.REQUEST });
  sentAs('setup_begin', { type: SetupType.BEGIN, payload: encodeText('test') });
  sentAs('setup_command', { type: SetupType.COMMAND, payload: encodeCommand('mark', 'press') });
  sentAs('setup_next', { type: SetupType.NEXT });
  sentAs('setup_cancel', { type: SetupType.CANCEL });
  sentAs('setup_reset', { type: SetupType.RESET, payload: encodeText('test') });
  const procedure = parseProcedure(json('setup_procedure'));
  assert.ok(procedure, 'setup_procedure read');
  assert.equal(procedure.extension, 'test');
  assert.deepEqual(procedure.steps.map((s) => s.instruction), ['PRESS THE BUTTON', 'SET THE OFFSET']);
  assert.deepEqual(procedure.steps[1].controls[0], { kind: 'slider', key: 'offset', label: 'Offset', min: 0, max: 10, step: 1 });
  const state = parseSetupState(json('setup_state'));
  assert.ok(state, 'setup_state read');
  assert.equal(state.extension, '');
  assert.deepEqual(state.states, { test: 'not set' });
});
