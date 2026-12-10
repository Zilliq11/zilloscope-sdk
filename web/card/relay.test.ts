/* The card's link to the relay (relay.ts), against a fake WebSocket */
import assert from 'node:assert/strict';
import { beforeEach, mock, test } from 'node:test';

import { readFileSync } from 'node:fs';

import { FakeSocket } from './fake-socket';
import { RelayLink, relayIconUrl, relayMismatch } from './relay';

/* tests/relay-card/vectors.txt, shared with the relay's tests: a name, text (JSON) or binary (hexadecimal), the message */
const VECTORS = new Map<string, string | Uint8Array>();
for (const line of readFileSync(new globalThis.URL('../../tests/relay-card/vectors.txt', import.meta.url), 'utf8').split('\n')) {
  const match = /^(\S+)\s+(text|binary)\s+(.*)$/.exec(line.trim());
  if (!match || line.startsWith('#')) continue;
  VECTORS.set(match[1], match[2] === 'text' ? match[3]
    : Uint8Array.from(match[3].replace(/\s+/g, '').match(/../g) ?? [], (byte) => parseInt(byte, 16)));
}
const vector = <T extends string | Uint8Array>(name: string): T => {
  assert.ok(VECTORS.has(name), `no ${name} in tests/relay-card/vectors.txt`);
  return VECTORS.get(name) as T;
};
const asJson = (name: string): unknown => JSON.parse(vector<string>(name));

const URL = 'ws://relay:8771/ws/zillominee';
const SIZE = 35 * 25 * 3;

beforeEach(() => {
  FakeSocket.install();
  mock.timers.reset();
  mock.timers.enable({ apis: ['setTimeout'] });
});

function link(size: number | null = SIZE) {
  let changes = 0;
  const live: Uint8Array[] = [];
  const relay = new RelayLink(URL, { changed: () => changes++, size: () => size ?? undefined,
                                     live: (message) => live.push(message) });
  relay.open();
  return { relay, socket: FakeSocket.all.at(-1)!, changes: () => changes, live };
}

test('the relay\'s address of a kept icon: its display from the option, or the hello, or none', () => {
  assert.equal(relayIconUrl('ws://ha.local:8771/ws/megazillo', 'other', 'storage:my_logo'),
    'http://ha.local:8771/icon/megazillo?url=storage%3Amy_logo');
  assert.equal(relayIconUrl('ws://ha.local:8771/ws', 'Megazillo Sim', 'sd:x'),
    'http://ha.local:8771/icon/Megazillo%20Sim?url=sd%3Ax');
  assert.equal(relayIconUrl('wss://ha.example:8771/ws', undefined, 'sd:x'), 'https://ha.example:8771/icon?url=sd%3Ax');
  assert.equal(relayIconUrl('not an address', 'x', 'sd:x'), undefined);
});

test('the hello and the stream frames', () => {
  const { relay, socket, changes } = link();
  socket.open();
  socket.receive(JSON.stringify({ t: 'relay', name: 'Zillominee', width: 35, height: 25, active: false }));
  assert.deepEqual(relay.hello, { name: 'Zillominee', width: 35, height: 25 });
  assert.equal(relay.stream.active, false);
  assert.ok(changes() >= 2);
  assert.deepEqual(JSON.parse(socket.sent[0]), { t: 'frames', tagged: true }, 'typed frames asked at once');
  socket.receive(new Uint8Array(SIZE).fill(7));
  assert.equal(relay.stream.active, true, 'a frame: a stream is shown');
  assert.equal(relay.stream.take()?.[0], 7);
  assert.equal(relay.stream.take(), undefined, 'drawn once');
  socket.receive(new Uint8Array(SIZE + 3));
  assert.equal(relay.stream.take(), undefined, 'another display\'s size: not drawn');
  socket.receive('not json');
  socket.receive(JSON.stringify({ t: 'relay', width: 'x' }));
  assert.equal(relay.hello?.width, undefined, 'a field of another type is not taken');
});

test('watching the paint mode: said once, the drawing kept apart from the stream', () => {
  const { relay, socket } = link();
  relay.watch(true);
  assert.deepEqual(socket.sent, [], 'not before the connection');
  socket.open();
  assert.deepEqual(socket.sent.map((m) => JSON.parse(m)).slice(1), [{ t: 'watch', paint: true }], 'said at the connection');
  relay.watch(true);
  assert.equal(socket.sent.length, 2, 'once');
  socket.receive(JSON.stringify({ t: 'paint', live: true }));
  socket.receive(new Uint8Array(SIZE).fill(9));
  assert.equal(relay.paintFrame?.[0], 9);
  assert.equal(relay.paintNew, true);
  assert.equal(relay.stream.take(), undefined, 'not a stream frame');
  relay.watch(false);
  assert.deepEqual(JSON.parse(socket.sent.at(-1)!), { t: 'watch', paint: false });
  assert.equal(relay.paintLive, false);
  assert.equal(relay.paintFrame, undefined);
});

const tagged = (kind: number, value: number) => Uint8Array.from([kind, ...new Uint8Array(SIZE).fill(value)]);

test('typed frames: the drawing and the stream told apart by their first byte', () => {
  const { relay, socket } = link();
  socket.open();
  relay.watch(true);
  socket.receive(JSON.stringify({ t: 'paint', live: true }));
  socket.receive(tagged(0, 5));
  assert.equal(relay.stream.take()?.[0], 5, 'a stream frame while the paint mode is watched: the stream');
  assert.equal(relay.paintFrame, undefined);
  socket.receive(tagged(1, 6));
  const drawing = (): Uint8Array | undefined => relay.paintFrame;  // read again: not narrowed by the asserts above
  assert.equal(drawing()?.[0], 6);
  assert.equal(drawing()?.length, SIZE);
  relay.watch(false);
  socket.receive(tagged(1, 7));
  assert.equal(relay.paintFrame, undefined, 'a drawing that crossed the end of the watch: dropped');
  assert.equal(relay.stream.take(), undefined, 'and not taken for the stream');
  socket.receive(tagged(9, 1));
  assert.equal(relay.stream.take(), undefined, 'a kind unknown: ignored');
});

test('no drawing: why', () => {
  const { relay, socket } = link();
  socket.open();
  relay.watch(true);
  socket.receive(JSON.stringify({ t: 'paint', live: false, problem: 'protocol version 1 on the device, 2 in the relay' }));
  assert.equal(relay.paintProblem, 'protocol version 1 on the device, 2 in the relay');
  socket.receive(JSON.stringify({ t: 'paint', live: true }));
  assert.equal(relay.paintProblem, '');
});

test('frames before the card knows its size: not drawn', () => {
  const { relay, socket } = link(null);
  socket.open();
  socket.receive(new Uint8Array(SIZE));
  assert.equal(relay.stream.take(), undefined);
});

test('refused twice: said, tried again all the same; close() stops for good', () => {
  const { relay, socket } = link();
  socket.drop();
  assert.equal(relay.refused, '');
  mock.timers.tick(3000);
  assert.equal(FakeSocket.all.length, 2, 'tried again after 3 s');
  FakeSocket.all[1].drop();
  assert.match(relay.refused, /does not answer/);
  mock.timers.tick(3000);
  FakeSocket.all[2].open();
  assert.equal(relay.refused, '', 'open again: the message goes');
  relay.close();
  assert.equal(FakeSocket.all[2].closed, true);
  FakeSocket.all[2].drop();
  mock.timers.tick(10_000);
  assert.equal(FakeSocket.all.length, 3, 'no retry after close()');
});

test('the relay\'s display must be the card\'s', () => {
  assert.equal(relayMismatch(URL, { width: 35, height: 25 }, 35, 25), '');
  assert.equal(relayMismatch(URL, undefined, 35, 25), '');
  assert.match(relayMismatch(URL, { name: 'Megazillo', width: 192, height: 64 }, 35, 25),
               /serves a display of 192 × 64 \(Megazillo\), not this 35 × 25 one/);
});

test('the messages shared with the relay (tests/relay-card/vectors.txt)', () => {
  const { relay, socket } = link(2 * 1 * 3);
  socket.open();
  assert.deepEqual(JSON.parse(socket.sent[0]), asJson('frames_tagged'), 'what the card writes');
  relay.watch(true);
  assert.deepEqual(JSON.parse(socket.sent.at(-1)!), asJson('watch_paint'));
  socket.receive(vector<string>('relay_hello'));
  assert.deepEqual(relay.hello, { name: 'Mini', width: 35, height: 25 }, 'what it reads');
  socket.receive(vector<string>('paint_live'));
  assert.equal(relay.paintLive, true);
  socket.receive(vector<Uint8Array>('paint_frame'));
  assert.deepEqual([...relay.paintFrame ?? []], [0, 0, 255, 0, 0, 0], 'the drawing, after its byte');
  socket.receive(vector<Uint8Array>('stream_frame'));
  assert.deepEqual([...relay.stream.take() ?? []], [255, 0, 0, 0, 255, 0], 'the stream, after its byte');
  socket.receive(vector<string>('paint_problem'));
  assert.equal(relay.paintLive, false);
  assert.equal(relay.paintProblem, 'protocol version 1');
  relay.watch(false);
  assert.deepEqual(JSON.parse(socket.sent.at(-1)!), asJson('watch_stop'));
});

test('the live feature\'s messages (tests/relay-card/vectors.txt): said, passed on to the mirror while watched', () => {
  const { relay, socket, live } = link(2 * 1 * 3);
  socket.open();
  socket.receive(vector<Uint8Array>('live_message'));
  assert.equal(live.length, 0, 'not watched: dropped');
  relay.watchLive(true);
  assert.deepEqual(JSON.parse(socket.sent.at(-1)!), asJson('watch_live'), 'what the card writes');
  relay.watchLive(true);
  assert.equal(socket.sent.length, 2, 'said once');
  socket.receive(vector<Uint8Array>('live_message'));
  assert.deepEqual([...live[0]], [2, 42, 0, 1, 1, 0, 0, 0, 0], 'the message, after its byte');
  assert.equal(relay.stream.take(), undefined, 'not a frame');
  socket.receive(Uint8Array.from([2, 0, 0, 0, 0, 0]));
  assert.equal(live.length, 1, 'an untagged frame of an older relay that starts with 2: not a live message');
  assert.deepEqual([...relay.stream.take() ?? []], [2, 0, 0, 0, 0, 0]);
  relay.watch(true);
  assert.deepEqual(JSON.parse(socket.sent.at(-1)!), asJson('watch_paint'), 'paint said apart');
  relay.watchLive(false);
  assert.deepEqual(JSON.parse(socket.sent.at(-1)!), asJson('watch_live_stop'));
  socket.drop();
  mock.timers.tick(3000);
  const again = FakeSocket.all.at(-1)!;
  relay.watchLive(true);
  again.open();
  assert.deepEqual(again.sent.map((m) => JSON.parse(m)).slice(1), [{ t: 'watch', paint: true }, { t: 'watch', live: true }],
                   'connected again: what the card watches said again');
});
