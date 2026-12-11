/* The mirror's side of its module (mirror.ts): the version of the calls, checked before anything is called; the
   display header of a display state. */
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';

import { setupSession, utcOffset, wallTime } from './display-state';
import { MIRROR_ABI, Mirror, MirrorPool } from './mirror';

/* A module answering the calls the mirror makes; `abi`: its zsm_abi, none for an older module. Its tick goes to
   `step`, or runs `budget` steps from `reached` when `reached` is set (catching up). */
let step = 0;
let reached: number | undefined;
const budgets: number[] = [];
const times: number[][] = [];

function module(abi?: number) {
  const calls: string[] = [];
  const m: Record<string, unknown> = {
    HEAPU8: new Uint8Array(0),
    ccall: (name: string, _ret: unknown, _types: unknown, args: unknown[] = []) => {
      calls.push(name);
      if (name === 'zsm_set_time') times.push(args as number[]);
      if (name === 'zsm_tick_budget') {
        const budget = args[1] as number;
        budgets.push(budget);
        if (reached === undefined) return step;
        reached = Math.min(step, reached + budget);
        return reached;
      }
      return ({ zsm_abi: abi, zsm_init: 1, zsm_width: 35, zsm_height: 25, zsm_step_ms: 33, zsm_frame_known: 1,
                zsm_frame_hash: 0, zsm_frame: 0, zsm_live: 1 } as Record<string, unknown>)[name];
    },
  };
  if (abi !== undefined) m._zsm_abi = () => abi;
  return { factory: async () => m, calls };
}

test('the version of the calls: the module\'s is this code\'s', () => {
  const source = readFileSync(new URL('../../sim/mirror/mirror.cpp', import.meta.url), 'utf8');
  assert.equal(Number(/int zsm_abi\(\) \{ return (\d+); \}/.exec(source)?.[1]), MIRROR_ABI);
});

test('a module of another version: refused before any other call, with what to do', async () => {
  const other = module(MIRROR_ABI + 1);
  await assert.rejects(Mirror.create(other.factory),
                       new RegExp(`a mirror module of version ${MIRROR_ABI + 1}, this code calls version ${MIRROR_ABI}: copy the modules`));
  assert.deepEqual(other.calls, ['zsm_abi']);
  const same = module(MIRROR_ABI);
  assert.equal((await Mirror.create(same.factory)).width, 35);
  const older = module(undefined);
  await assert.rejects(Mirror.create(older.factory), /a mirror module of version 1,/, 'older than zsm_abi: version 1');
  assert.deepEqual(older.calls, [], 'nothing called');
});

test('the display header of a display state', () => {
  assert.deepEqual(Mirror.header('2;zillominee;35;25;abc;0;main;0;clock;none;0;-1;0;0;255;1;1'),
                   { project: 'zillominee', width: 35, height: 25, fingerprint: 'abc' });
  assert.equal(Mirror.header('1;main;clock'), undefined, 'an older display state');
  assert.equal(Mirror.header('2;zillominee;35'), undefined, 'cut');
  assert.equal(Mirror.header(undefined), undefined);
});

test('a frame of the same step: no call to the module', async () => {
  const { factory, calls } = module(MIRROR_ABI);
  const mirror = await Mirror.create(factory, 0);
  const at = Math.floor(1_764_700_000_000 / 33) * 33;  // a step's start: 33 ms of the same step after it
  step = Math.floor(at / 33) >>> 0;
  calls.length = 0;
  assert.notEqual(mirror.render(at), null);
  const first = calls.length;
  assert.ok(first > 0);
  assert.equal(mirror.render(at + 10), null);
  assert.equal(calls.length, first, 'the same step: nothing called');
  step++;
  assert.notEqual(mirror.render(at + 40), null, 'the next step: drawn');
});

test('far behind: a part of the steps at each frame, nothing drawn until the step is reached', async () => {
  const { factory } = module(MIRROR_ABI);
  const mirror = await Mirror.create(factory, 0);
  const at = Math.floor(1_764_700_000_000 / 33) * 33;
  step = Math.floor(at / 33) >>> 0;
  reached = step - 1000;  // a tab shown again after 33 s
  budgets.length = 0;
  let frames = 0;
  while (mirror.render(at) === null && frames < 200) frames++;
  assert.equal(reached, step, 'caught up');
  assert.ok(frames >= 1 && frames < 1000 / 30, `over a few frames (${frames})`);
  assert.ok(budgets.every((b) => b >= 30 && b <= 1820), 'bounded');
  reached = undefined;
});

test('a viewer\'s clock ahead of the device\'s: one late state ignored, a series followed up to 10 s', async () => {
  const { factory } = module(MIRROR_ABI);
  const mirror = await Mirror.create(factory, 500);
  let at = 54_412_727;
  // The device's state changed at step `at`, received `lateMs` after that step on this viewer's clock (lags are
  // counted in steps of 33 ms)
  const receive = (lateMs: number) => {
    at += 30;
    mirror.setState(`2;zillominee;35;25;abc;${at};main;0;clock;;0;0;0;0;255;1;1`, '', at * 33 + lateMs);
  };
  receive(0);  // the first: a snapshot, tells nothing
  receive(99);
  assert.equal(mirror.delay, 500);
  receive(4950);
  assert.equal(mirror.delay, 500, 'one late state: one sent again');
  assert.equal(mirror.clockAhead, 0);
  receive(99);
  receive(4950);
  receive(4950);
  assert.equal(mirror.delay, 4950 + 80, 'a series: this clock is ahead, the mirror shows the device that late');
  assert.equal(mirror.clockAhead, 4950);
  receive(4950);
  receive(198);
  assert.equal(mirror.clockAhead, 0, 'on time again: nothing to say');
  for (let i = 0; i < 20; i++) receive(14850);
  assert.equal(mirror.clockAhead, 0, 'more than 10 s: not followed');
});

test('the last step rendered and its frame, for the views sharing the mirror', async () => {
  const { factory } = module(MIRROR_ABI);
  const mirror = await Mirror.create(factory, 0);
  assert.equal(mirror.renderedStep, -1);
  assert.equal(mirror.frame, null);
  const at = Math.floor(1_764_800_000_000 / 33) * 33;
  step = Math.floor(at / 33) >>> 0;
  const frame = mirror.render(at);
  assert.equal(mirror.renderedStep, step);
  assert.equal(mirror.frame, frame);
});

test('the pool: one mirror per key while a view holds it, a failed load not kept', async () => {
  const pool = new MirrorPool();
  let loads = 0;
  const { factory } = module(MIRROR_ABI);
  const load = () => { loads++; return Mirror.create(factory, 0); };
  const [a, b] = await Promise.all([pool.acquire('zillominee', load), pool.acquire('zillominee', load)]);
  assert.equal(a, b);
  assert.equal(loads, 1);
  assert.equal(pool.users('zillominee'), 2);
  await pool.acquire('megazillo', load);
  assert.equal(loads, 2, 'another key, another mirror');
  pool.release('zillominee');
  pool.release('zillominee');
  assert.equal(pool.users('zillominee'), 0);
  await pool.acquire('zillominee', load);
  assert.equal(loads, 3, 'released by every view: loaded again');
  const refused = pool.acquire('broken', () => Promise.reject(new Error('refused')));
  await assert.rejects(refused);
  await Promise.resolve();
  assert.equal(pool.users('broken'), 0, 'a failed load is forgotten: the next try loads again');
});

test('a state that arrives late raises the delay at once; it comes down when the last 12 are clearly earlier', async () => {
  const { factory } = module(MIRROR_ABI);
  const mirror = await Mirror.create(factory, 500);
  let at = 54_500_000;
  const receive = (lateMs: number) => {
    at += 30;
    mirror.setState(`2;zillominee;35;25;abc;${at};main;0;clock;;0;0;0;0;255;1;1`, '', at * 33 + lateMs);
  };
  receive(5000);  // the first: a snapshot, however late
  assert.equal(mirror.delay, 500);
  receive(1500);  // 45 steps late: 1485 ms
  assert.equal(mirror.delay, 1485 + 80, 'above the lag, with a margin');
  for (let i = 0; i < 11; i++) receive(99);
  assert.equal(mirror.delay, 1565, 'the late one still among the last 12');
  receive(99);
  assert.equal(mirror.delay, 500, 'back to the card\'s delay');
  receive(500);  // 495 + 80 = 575: up at once
  assert.equal(mirror.delay, 575);
  for (let i = 0; i < 12; i++) receive(99);
  assert.equal(mirror.delay, 575, 'down only by a clear margin (each change jumps the animation)');
});

test('a live effect\'s values: the delay follows how late they come, not the old ones of a cache', async () => {
  const mirror = await Mirror.create(module(MIRROR_ABI).factory, 500);
  /* SENSED: 4 steps from `first`, each its number and an empty mask */
  const values = (first: number) => {
    const bytes = [2, 42, 0, 4];
    for (let i = 0; i < 4; i++) bytes.push(...new Uint8Array(new Uint32Array([first + i]).buffer), 0);
    return Uint8Array.from(bytes);
  };
  const now = 2_000_000 * 33;  // step 2 000 000
  for (let i = 0; i < 20; i++) mirror.live(values(2_000_000 - 300 + i * 4));
  assert.equal(mirror.delay, 500, 'given again from a cache (no time): not measured');
  // A relay's kept values at first, seconds old, then the live ones, 2 s late (a device whose clock lags)
  for (let i = 0; i < 8; i++) mirror.live(values(2_000_000 - 150 + i * 4), now);
  for (let i = 0; i < 12; i++) mirror.live(values(2_000_000 - 63 + i * 4), now + i * 132);
  assert.equal(mirror.delay, 60 * 33 + 250, 'the smallest lag of the last 12, plus the margin');
  // The device catches up: the delay comes down once clearly smaller
  for (let i = 0; i < 12; i++) mirror.live(values(2_000_000 - 3 + i * 4), now + i * 132);
  assert.equal(mirror.delay, 500);
  mirror.live(values(2_000_000 - 1000), now);
  assert.equal(mirror.delay, 500, 'over 10 s late: not followed');
  mirror.live(Uint8Array.from([2, 41, 0, 1, 0, 0, 1, 7]), now);
  assert.equal(mirror.delay, 500, 'a snapshot\'s part: no step to measure');
});

test('the time shown: the device\'s offset from UTC, or this browser\'s zone for an older device', () => {
  assert.deepEqual(wallTime(Date.UTC(2026, 2, 29, 0, 59, 30), 60),
                   { year: 2026, month: 3, day: 29, weekday: 0, hour: 1, minute: 59, second: 30 });
  assert.deepEqual(wallTime(Date.UTC(2026, 0, 1, 2, 0), -300),
                   { year: 2025, month: 12, day: 31, weekday: 3, hour: 21, minute: 0, second: 0 }, 'west: the day before');
  const local = new Date(2026, 5, 1, 12, 34, 56);
  assert.equal(wallTime(local.getTime()).hour, 12, 'no offset: this browser\'s zone');
  assert.equal(utcOffset('2;z;35;25;f;0;main;0;time;none;0;-1;0;0;255;1;1;1;0;-300'.split(';')), -300);
  assert.equal(utcOffset('2;z;35;25;f;0;main;0;time;none;0;-1;0;0;255;1;1;1;0'.split(';')), undefined, 'older');
});

test('the setup assistant the device runs, from its display state', () => {
  const base = '2;z;35;25;f;0;main;0;time;none;0;-1;0;0;255;1;1;1;0;60;5a';
  assert.deepEqual(setupSession(`${base};motion:2`.split(';')), { extension: 'motion', step: 2 });
  assert.equal(setupSession(`${base};`.split(';')), undefined, 'none running');
  assert.equal(setupSession(base.split(';')), undefined, 'an older device');
});

test('the mirror shows the device\'s time, the new offset from its step on', async () => {
  const stepMs = 33, delay = 500;
  const state = (at: number, offset: number) => `2;zillominee;35;25;f;${at};main;0;time;none;0;-1;0;0;255;1;1;1;0;${offset}`;
  const mirror = await Mirror.create(module(MIRROR_ABI).factory, delay);
  const at = 1_000_000;  // the step of the change of summer time
  const hourOf = (step: number) => {
    times.length = 0;
    mirror.render(step * stepMs + delay);
    return times[0][4];
  };
  mirror.setState(state(10, 60));
  const winter = hourOf(at - 1);
  mirror.setState(state(at, 120));
  assert.equal(hourOf(at - 1), winter, 'before its step: the offset of before');
  assert.equal(hourOf(at), (new Date(at * stepMs).getUTCHours() + 2) % 24, 'from its step: UTC + 2');
  assert.equal(times[0][7], 120, 'the offset given with the time');
  assert.equal(mirror.utcOffset, 120);
});
