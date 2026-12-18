/* The card element in a page (happy-dom): its configuration given twice, its place on the page, Home Assistant's
   updates, a module that does not load. The links it holds are tested on their own (relay.test.ts,
   simulator-link.test.ts); here, that the card opens and closes them when it should. */
import assert from 'node:assert/strict';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { after, before, beforeEach, test } from 'node:test';
import { pathToFileURL } from 'node:url';

import { Window } from 'happy-dom';

import { MIRROR_ABI } from '../common/mirror';
import { FakeSocket } from './fake-socket';
import type { Hass } from './entities';

// The card's module digest (FNV-1a), once the card is loaded below the DOM
let digest: (text: string) => number;

const window = new Window({ url: 'http://homeassistant.local:8123/' });
const frames: number[] = [];
before(async () => {
  for (const key of ['window', 'document', 'HTMLElement', 'customElements', 'IntersectionObserver', 'localStorage',
                     'HTMLCanvasElement', 'Node'] as const) {
    Object.defineProperty(globalThis, key, { value: key === 'window' ? window : window[key], configurable: true });
  }
  let next = 0;
  Object.assign(globalThis, {
    requestAnimationFrame: () => { frames.push(++next); return next; },
    cancelAnimationFrame: (id: number) => { frames.splice(frames.indexOf(id), 1); },
  });
  ({ digest } = await import('./zilloscope-card'));
});

beforeEach(() => {
  FakeSocket.install();
  frames.length = 0;
  window.document.body.replaceChildren();
  window.localStorage.clear();
});

type Card = HTMLElement & { setConfig(config: object): void; hass: Hass };

const STATE = '2;zillominee;35;25;abc123;0;main;0;clock;none;0;-1;0;0;255;1;1';

function hass(states: Record<string, string>): Hass {
  return {
    states: Object.fromEntries(Object.entries(states).map(([id, state]) => [id, { state, attributes: {} }])),
    services: {},
    devices: { d1: { id: 'd1', name: 'Zillominee' } },
    entities: { 'sensor.zillominee_display_state': { entity_id: 'sensor.zillominee_display_state', device_id: 'd1' } },
    callService: async () => undefined,
  };
}

function card(config: object): Card {
  const element = window.document.createElement('zilloscope-card') as unknown as Card;
  element.setConfig(config);
  window.document.body.append(element as never);
  return element;
}

const message = (c: Card) => (c.shadowRoot!.querySelector('.message') as HTMLElement);

test('configured again: the links of the first configuration closed, the new ones opened', () => {
  const c = card({ device: 'Zillominee', relay: 'ws://a:8771/ws/x', simulator: 'http://pc:8771' });
  const [relayA, sim] = [FakeSocket.to('ws://a:8771/ws/x')[0], FakeSocket.to('ws://pc:8771/ws')[0]];
  assert.ok(relayA && sim, 'both opened once on the page');
  c.setConfig({ device: 'Zillominee', relay: 'ws://b:8771/ws/x' });
  assert.equal(relayA.closed, true);
  assert.equal(sim.closed, true, 'no simulator any more');
  assert.equal(FakeSocket.to('ws://b:8771/ws/x').length, 1);
  relayA.drop();
  assert.equal(FakeSocket.to('ws://a:8771/ws/x').length, 1, 'the old relay is not tried again');
});

test('taken off the page: links closed, the frame loop stopped; put back: open again', () => {
  const c = card({ device: 'Zillominee', relay: 'ws://a:8771/ws/x', simulator: 'http://pc:8771' });
  assert.equal(frames.length, 1, 'one frame loop');
  c.remove();
  assert.ok(FakeSocket.all.every((s) => s.closed));
  assert.equal(frames.length, 0);
  window.document.body.append(c as never);
  assert.equal(FakeSocket.all.filter((s) => !s.closed).length, 2);
  assert.equal(frames.length, 1);
});

test('not configured on the page yet: nothing opened before it is put there', () => {
  const element = window.document.createElement('zilloscope-card') as unknown as Card;
  element.setConfig({ device: 'Zillominee', relay: 'ws://a:8771/ws/x' });
  assert.equal(FakeSocket.all.length, 0);
});

test('the messages of what is missing, and a stored header that is unreadable', async () => {
  const c = card({ device: 'Nowhere' });
  c.hass = hass({});
  assert.match(message(c).textContent!, /Nowhere: no such device/);
  window.localStorage.setItem('zilloscope-card:sensor.zillominee_display_state', '{broken');
  const d = card({ device: 'Zillominee' });
  assert.doesNotThrow(() => { d.hass = hass({ 'sensor.zillominee_display_state': 'unavailable' }); });
  assert.match(message(d).textContent!, /waiting for the device's display state/);
  d.hass = hass({ 'sensor.zillominee_display_state': STATE });
  assert.equal(window.localStorage.getItem('zilloscope-card:sensor.zillominee_display_state'),
               JSON.stringify({ project: 'zillominee', width: 35, height: 25, fingerprint: 'abc123' }), 'kept for the next time');
});

test('a module that does not load: said, with a retry button', async () => {
  const c = card({ device: 'Zillominee', module_url: '/nowhere/{project}.js' });
  c.hass = hass({ 'sensor.zillominee_display_state': STATE });
  for (let i = 0; i < 50 && message(c).hidden; i++) await new Promise((r) => setTimeout(r, 10));
  assert.match(message(c).textContent!, /zillominee: mirror module not loaded \(\/nowhere\/zillominee\.js\?v=abc123&abi=\d+\)/);
  assert.match(message(c).textContent!, /tried again in 30 s/);
  assert.ok(message(c).querySelector('button'), 'retry');
});

/* A mirror module answering the calls of a card, counting its instances (globalThis.zsFakeMirrors) */
/* …and the addresses it was imported at (globalThis.zsFakeImports: once per address, as a browser does) */
const FAKE = `globalThis.zsFakeImports = [...(globalThis.zsFakeImports ?? []), import.meta.url.split('?')[1]];
export default async () => {
  globalThis.zsFakeMirrors = (globalThis.zsFakeMirrors ?? 0) + 1;
  const answers = { zsm_abi: ${MIRROR_ABI}, zsm_init: 1, zsm_width: 35, zsm_height: 25, zsm_step_ms: 33, zsm_inputs: '',
    zsm_led: '{}', zsm_list: '', zsm_fingerprint: 'abc123', zsm_project: 'zillominee', zsm_mode_type: 'clock',
    zsm_brightness: 255, zsm_frame_known: 1, zsm_frame_hash: 0, zsm_frame: 0 };
  return { HEAPU8: new Uint8Array(35 * 25 * 3), _zsm_abi: () => ${MIRROR_ABI}, ccall: (name) => answers[name] };
};
`;
const folder = mkdtempSync(join(tmpdir(), 'zs-card-test-'));
after(() => rmSync(folder, { recursive: true, force: true }));

test('cards of the same device, module and delay share one mirror; another delay or a simulator, their own', async () => {
  writeFileSync(join(folder, 'zillominee.mjs'), FAKE);
  const module_url = `${pathToFileURL(folder).href}/{project}.mjs`;
  const loaded = () => (globalThis as { zsFakeMirrors?: number }).zsFakeMirrors ?? 0;
  const before = loaded();
  const states = hass({ 'sensor.zillominee_display_state': STATE });
  const shown = (c: Card) => !c.shadowRoot!.querySelector('canvas')!.classList.contains('empty');
  const cards = [card({ device: 'Zillominee', module_url }), card({ device: 'Zillominee', module_url }),
                 card({ device: 'Zillominee', module_url, delay: 900 })];
  for (const c of cards) c.hass = states;
  for (let i = 0; i < 100 && !cards.every(shown); i++) await new Promise((r) => setTimeout(r, 10));
  assert.ok(cards.every(shown), 'every card shows its mirror');
  assert.equal(loaded() - before, 2, 'one instance for the first two cards, one for the third');
  // Configured again with the third card's delay: it joins that mirror
  cards[0].setConfig({ device: 'Zillominee', module_url, delay: 900 });
  cards[0].hass = states;
  for (let i = 0; i < 100 && !shown(cards[0]); i++) await new Promise((r) => setTimeout(r, 10));
  assert.ok(shown(cards[0]));
  assert.equal(loaded() - before, 2);
});

test('a module of another fingerprint: read again, imported again only when its file changed', async (t) => {
  writeFileSync(join(folder, 'zillominee.mjs'), FAKE);
  const module_url = `${pathToFileURL(folder).href}/{project}.mjs`;
  const imports = () => ((globalThis as { zsFakeImports?: string[] }).zsFakeImports ?? [])
    .filter((address) => address.startsWith('v=def456'));
  let now = 1_000_000, reads = 0, text = FAKE;
  t.mock.method(performance, 'now', () => now);
  t.mock.method(globalThis, 'fetch', async () => { reads++; return new Response(text); });
  const states = hass({ 'sensor.zillominee_display_state': STATE.replace('abc123', 'def456') });
  const c = card({ device: 'Zillominee', module_url });
  const settle = async () => {
    for (let i = 0; i < 20; i++) {
      c.hass = { ...states };
      await new Promise((r) => setTimeout(r, 5));
    }
  };
  await settle();
  assert.match(message(c).textContent!, /built from another configuration or code than the device \(def456\)/);
  // Read again: imported at the address of the text read (its digest), never at a number another page may have used
  // for an older file the browser still keeps
  assert.deepEqual(imports(), [`v=def456&abi=${MIRROR_ABI}`, `v=def456&abi=${MIRROR_ABI}&r=${digest(FAKE).toString(16)}`],
    'the module, then once read again (its first text)');
  for (let minute = 1; minute <= 10; minute++) {
    now += 60_000;
    await settle();
  }
  assert.equal(imports().length, 2, 'the same file for ten minutes: not imported again');
  assert.equal(reads, 4, 'read at 0, 1, 3 and 7 minutes: twice as long each time');
  text = `${FAKE}// copied again\n`;
  now += 8 * 60_000;
  await settle();
  assert.deepEqual(imports().slice(2), [`v=def456&abi=${MIRROR_ABI}&r=${digest(text).toString(16)}`],
    'a new file: imported again, once, at the address of its text');
});

test('a live effect: said to the relay while the mirror draws it, its messages to the mirror, kept for a new one', () => {
  type Inside = {
    override(mirror: object): Uint8Array | 'hold' | undefined;
    modeType: string;
    mirror?: object;
    blind: HTMLElement;
    live: { messages(): Uint8Array[] };
  };
  const c = card({ device: 'Zillominee', relay: 'ws://r:8771/ws/live' }) as unknown as Inside;
  const socket = FakeSocket.to('ws://r:8771/ws/live')[0];
  socket.open();
  const given: number[][] = [];
  const mirror = { frameKnown: false, liveEffect: false, width: 2, height: 1, brightness: 255,
                   live: (m: Uint8Array) => given.push([...m]) };
  c.mirror = mirror;
  c.modeType = 'effects';
  const watched = () => socket.sent.map((m) => JSON.parse(m)).filter((m) => m.t === 'watch' && 'live' in m);
  c.override(mirror);
  assert.deepEqual(watched(), [], 'not a live effect: nothing said');
  mirror.liveEffect = true;
  assert.equal(c.override(mirror), 'hold', 'no message yet: the placeholder, over the dark screen drawn before');
  assert.equal(c.blind.hidden, false);
  assert.deepEqual(watched(), [{ t: 'watch', live: true }], 'the mirror reaches a live effect: said once');
  c.override(mirror);
  assert.equal(watched().length, 1);
  // The relay's cache, then a step's values: to the mirror, kept for a mirror that loads again
  const part = [2, 2, 41, 0, 0, 0, 0, 1, 9];
  const values = [2, 2, 42, 0, 1, 5, 0, 0, 0, 0];
  socket.receive(Uint8Array.from(part));
  socket.receive(Uint8Array.from(values));
  assert.deepEqual(given, [part.slice(1), values.slice(1)]);
  assert.equal(c.live.messages().length, 2);
  mirror.frameKnown = true;  // the mirror follows: its own frames
  assert.equal(c.override(mirror), undefined);
  assert.equal(c.blind.hidden, true);
  mirror.frameKnown = false;  // values late beyond a second: the placeholder again
  c.override(mirror);
  assert.equal(c.blind.hidden, false);
  assert.match(c.blind.textContent!, /live.*what the display senses/);
  mirror.liveEffect = false;
  c.override(mirror);
  assert.deepEqual(watched().at(-1), { t: 'watch', live: false }, 'another effect: said');
});

test('a frame the mirror cannot know: a placeholder over a dark screen, or the frames a simulator sends', () => {
  type Inside = {
    override(mirror: object): Uint8Array | 'hold' | undefined;
    modeType: string;
    simulator?: object;
    stream: { push(frame: Uint8Array): void };
    blind: HTMLElement;
  };
  const c = card({ device: 'Zillominee' }) as unknown as Inside;
  const mirror = { frameKnown: false, width: 2, height: 1, brightness: 255 };
  c.modeType = 'effects';
  const dark = c.override(mirror);
  assert.deepEqual(dark, new Uint8Array(6), 'an effect drawing what the display senses: a dark screen');
  assert.equal(c.override(mirror), 'hold', 'drawn once');
  assert.equal(c.blind.hidden, false);
  assert.match(c.blind.textContent!, /live.*what the display senses/);
  c.modeType = 'paint';
  c.override(mirror);
  assert.match(c.blind.textContent!, /paint/, 'the paint mode says so');
  c.modeType = 'effects';
  c.simulator = {};  // a card with a simulator's test bench: the simulator sends the device's frames
  const sent = new Uint8Array([1, 2, 3, 4, 5, 6]);
  c.stream.push(sent);
  assert.equal(c.override(mirror), sent, 'the simulator\'s frame');
  assert.equal(c.blind.hidden, true);
  assert.equal(c.override({ ...mirror, frameKnown: true }), undefined, 'known again: the mirror\'s frame');
});
