import assert from 'node:assert/strict';
import { test } from 'node:test';

import { encodeGet, fetchKeptIcon, iconNameOf, iconResponse, keptIconPlace, keptIconUrl, keptIcons, newestIcon } from './kept-icons.js';
import { StorageType } from './protocol.js';

const ITEMS = JSON.stringify({
  images: [
    { id: '7d3', name: 'picture', saved: 2003, volume: 'flash' },
    { id: '7d2', name: 'my_logo', saved: 2002, volume: 'sd', icon: true, length: 9 },
    { id: '7d1', name: 'my_logo', saved: 2001, volume: 'flash', icon: true, length: 4 },
    { id: '7d0', name: 'my_logo', saved: 2001, volume: 'flash', icon: true, length: 4 },
  ],
  used: 0, total: 0, volumes: [],
});

test('a kept icon\'s place, from its address', () => {
  assert.deepEqual(keptIconPlace('storage:my_logo'), { volume: 'flash', name: 'my_logo' });
  assert.deepEqual(keptIconPlace('sd:star'), { volume: 'sd', name: 'star' });
  assert.equal(keptIconPlace('https://x.org/a.gif'), undefined);
  assert.equal(keptIconPlace('sd:'), undefined);
  assert.equal(keptIconUrl('flash', 'my_logo'), 'storage:my_logo');
  assert.equal(keptIconUrl('sd', 'star'), 'sd:star');
});

test('the icons of ITEMS, the newest of a name and volume', () => {
  const icons = keptIcons(ITEMS);
  assert.deepEqual(icons.map((icon) => icon.id), ['7d2', '7d1', '7d0'], 'the images left out');
  assert.equal(newestIcon(icons, 'flash', 'my_logo')?.id, '7d1', 'the newest; the same second: the greater id');
  assert.equal(newestIcon(icons, 'sd', 'my_logo')?.id, '7d2');
  assert.equal(newestIcon(icons, 'flash', 'other'), undefined);
});

/* A display's storage feature: its answers, and the requests it was given */
function display(file: Uint8Array) {
  const asked: Array<{ type: number; payload: number[] }> = [];
  const ask = async (type: number, payload: Uint8Array, answer: number) => {
    asked.push({ type, payload: [...payload] });
    if (type === StorageType.LIST && answer === StorageType.ITEMS) return new TextEncoder().encode(ITEMS);
    if (type === StorageType.GET && answer === StorageType.IMAGE) return Uint8Array.of(3, 55, 100, 49, ...file);
    throw new Error('the display refused');
  };
  return { ask, asked };
}

test('a kept icon read as a mirror reads it: LIST, then GET of the newest; unchanged when its id is held', async () => {
  const { ask, asked } = display(Uint8Array.of(71, 73, 70, 56));
  const fetched = await fetchKeptIcon(ask, 'storage:my_logo', '');
  assert.deepEqual(fetched, { status: 'ok', bytes: Uint8Array.of(71, 73, 70, 56), etag: '7d1' });
  assert.deepEqual(asked[1], { type: StorageType.GET, payload: [...encodeGet('7d1', 'flash')] });
  assert.deepEqual(await fetchKeptIcon(ask, 'storage:my_logo', '7d1'), { status: 'unchanged' });
  assert.equal(asked.length, 3, 'unchanged: no GET');
  assert.deepEqual(await fetchKeptIcon(ask, 'sd:nothing', ''), { status: 'failed', reason: 'no icon nothing on sd' });
  const refused = await fetchKeptIcon(async () => { throw new Error('the display does not answer'); }, 'sd:x', '');
  assert.deepEqual(refused, { status: 'failed', reason: 'the display does not answer' });
});

test('the name a file suggests', () => {
  assert.equal(iconNameOf('My Logo_48.GIF'), 'my_logo');
  assert.equal(iconNameOf('github-stars.png'), 'github_stars');
  assert.equal(iconNameOf('--x--.gif'), 'x');
});

test('a fetch as a Response, for a mirror\'s fetcher', async () => {
  const ok = iconResponse({ status: 'ok', bytes: Uint8Array.of(1, 2), etag: '7d1' });
  assert.equal(ok.status, 200);
  assert.equal(ok.headers.get('ETag'), '7d1');
  assert.deepEqual([...new Uint8Array(await ok.arrayBuffer())], [1, 2]);
  assert.equal(iconResponse({ status: 'unchanged' }).status, 304);
  assert.equal(iconResponse({ status: 'failed', reason: 'x' }).status, 404);
});
