import assert from 'node:assert/strict';
import { test } from 'node:test';

import {
  deliverIcon, fetchIcon, parseIconRequests, relativeToHomeAssistant, serveIcons, type IconModule,
} from './remote-icons.js';

/* A module that asks for what `requests` says and records what it is given (its memory: 64 bytes) */
function fakeModule(requests: string, result = 0) {
  const calls: Array<{ name: string; args: unknown[] }> = [];
  let asked = false;
  const m: IconModule = {
    HEAPU8: new Uint8Array(64),
    _malloc: () => 8,
    _free: () => undefined,
    ccall(name, _ret, _types, args) {
      calls.push({ name, args });
      if (name.endsWith('_icon_requests')) {
        const text = asked ? '' : requests;
        asked = true;
        return text;
      }
      if (name.endsWith('_icon_bytes')) return result;
      return undefined;
    },
  };
  return { m, calls };
}

const reply = (status: number, body = '', etag?: string): typeof fetch =>
  async () => new Response(status === 304 ? null : body, { status, headers: etag ? { ETag: etag } : {} });

test('the requests as the modules give them: name, generation, URL, ETag, local address', () => {
  assert.deepEqual(parseIconRequests('logo_16\t3\thttps://x.org/logo_16.gif\t"abc"\t\nstar_8\t1\thttp://h/s.gif\t\n' +
    'media.cover0\t2\thttp://ma:8097/i?x=1\t\t/api/media_player_proxy/m?token=t&cache=c\n'), [
    { name: 'logo_16', generation: 3, url: 'https://x.org/logo_16.gif', etag: '"abc"', local: '' },
    { name: 'star_8', generation: 1, url: 'http://h/s.gif', etag: '', local: '' },
    { name: 'media.cover0', generation: 2, url: 'http://ma:8097/i?x=1', etag: '',
      local: '/api/media_player_proxy/m?token=t&cache=c' },
  ]);
  assert.deepEqual(parseIconRequests(''), []);
  assert.deepEqual(parseIconRequests(undefined), []);
});

test('a fetch: the bytes and the ETag, a 304 kept, a failure said', async () => {
  const ok = await fetchIcon('u', '', reply(200, 'GIF', '"v1"'));
  assert.equal(ok.status, 'ok');
  assert.deepEqual(ok.status === 'ok' && [...ok.bytes], [71, 73, 70]);
  assert.equal(ok.status === 'ok' && ok.etag, '"v1"');
  let sent: HeadersInit | undefined;
  const unchanged = await fetchIcon('u', '"v1"', async (_u, init) => { sent = init?.headers; return new Response(null, { status: 304 }); });
  assert.deepEqual(unchanged, { status: 'unchanged' });
  assert.deepEqual(sent, { 'If-None-Match': '"v1"' }, 'a conditional request when an image is held');
  assert.deepEqual(await fetchIcon('u', '', reply(404)), { status: 'failed', reason: 'HTTP 404' });
  const thrown = await fetchIcon('u', '', async () => { throw new Error('offline'); });
  assert.deepEqual(thrown, { status: 'failed', reason: 'offline' });
});

test('the bytes copied into the module, its result named; a failure told to it', () => {
  const { m, calls } = fakeModule('', 5);
  const request = { name: 'logo_16', generation: 2, url: 'u', etag: '', local: '' };
  assert.equal(deliverIcon(m, 'zsm', request, { status: 'ok', bytes: Uint8Array.from([1, 2, 3]), etag: '"e"' }), 'too_large');
  assert.deepEqual([...m.HEAPU8.subarray(8, 11)], [1, 2, 3]);
  assert.deepEqual(calls.at(-1), { name: 'zsm_icon_bytes', args: ['logo_16', 2, 8, 3, '"e"'] });
  assert.equal(deliverIcon(m, 'zs', request, { status: 'failed', reason: 'HTTP 500' }), 'failed: HTTP 500');
  assert.deepEqual(calls.at(-1), { name: 'zs_icon_failed', args: ['logo_16', 2] });
  const before = calls.length;
  assert.equal(deliverIcon(m, 'zs', request, { status: 'unchanged' }), 'unchanged');
  assert.equal(calls.length, before, 'a 304: the image held stays, nothing to tell');
});

test('each request served once, with what it gave', async () => {
  const { m } = fakeModule('a_8\t1\thttp://h/a.gif\t\nb_8\t1\thttp://h/b.gif\t\n');
  const outcomes: string[] = [];
  const fetcher: typeof fetch = async (url) => new Response(String(url).endsWith('a.gif') ? 'GIF' : null,
    { status: String(url).endsWith('a.gif') ? 200 : 404 });
  await serveIcons(m, 'zsm', fetcher, (request, outcome) => outcomes.push(`${request.name} ${outcome}`));
  assert.deepEqual(outcomes.sort(), ['a_8 ok', 'b_8 failed: HTTP 404']);
  await serveIcons(m, 'zsm', fetcher, (request, outcome) => outcomes.push(`${request.name} ${outcome}`));
  assert.equal(outcomes.length, 2, 'no request the second time');
});

test('a card fetches a cover at its local address when it has one, the others at theirs', async () => {
  const { m } = fakeModule('media.cover0\t1\thttp://ma:8097/i\t\t/api/media_player_proxy/m?cache=1\nlogo_8\t1\thttp://h/l.gif\t\t\n');
  const asked: string[] = [];
  const fetcher: typeof fetch = async (url) => { asked.push(String(url)); return new Response(null, { status: 404 }); };
  await serveIcons(m, 'zsm', fetcher, undefined, undefined, true);
  assert.deepEqual(asked.sort(), ['/api/media_player_proxy/m?cache=1', 'http://h/l.gif']);
  assert.ok(relativeToHomeAssistant('/api/x') && !relativeToHomeAssistant('http://h/x'));
});
