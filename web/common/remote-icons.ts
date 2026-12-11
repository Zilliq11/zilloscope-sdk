/* The icons a display downloads (components/zilloscope/remote_icons.h), and its modes' pictures (a media player's
   cover): its module asks for them, each request once, numbered by a generation ("name\tgeneration\turl\tetag\tlocal"
   lines, zs_icon_requests / zsm_icon_requests); whoever runs it
   (the simulator's server, the page's and the card's mirrors) fetches the bytes and hands them back. The module
   decodes them itself (image_decoder.h): the same bytes, the same pixels. Shared by the server (Node) and the
   browsers. */

export interface IconRequest {
  name: string;
  generation: number;
  url: string;
  etag: string;  // of the image held: a conditional request (If-None-Match), 304 keeping it
  local: string;  // a picture's same image on Home Assistant's origin (entity_picture_local), or empty: a card's choice
}

/* An address relative to Home Assistant ("/api/media_player_proxy/..."): the simulator puts Home Assistant's before
   it, a card fetches it from its own origin */
export function relativeToHomeAssistant(url: string): boolean {
  return url.startsWith('/');
}

export type IconFetch =
  | { status: 'ok'; bytes: Uint8Array; etag: string }
  | { status: 'unchanged' }
  | { status: 'failed'; reason: string };

export function parseIconRequests(text: string | undefined): IconRequest[] {
  const out: IconRequest[] = [];
  for (const line of (text ?? '').split('\n')) {
    if (!line) continue;
    const [name, generation, url, etag, local] = line.split('\t');
    if (!name || !url) continue;
    out.push({ name, generation: Number(generation) >>> 0, url, etag: etag ?? '', local: local ?? '' });
  }
  return out;
}

/* Fetches an icon's image; a 304 to a conditional request keeps the image held. `fetcher`: fetch, or one going
   through a server (the simulator page's, whose origin a server of icons may refuse: CORS). */
export async function fetchIcon(url: string, etag: string, fetcher: typeof fetch = fetch): Promise<IconFetch> {
  try {
    const response = await fetcher(url, etag ? { headers: { 'If-None-Match': etag } } : undefined);
    if (response.status === 304) return { status: 'unchanged' };
    if (!response.ok) return { status: 'failed', reason: `HTTP ${response.status}` };
    return { status: 'ok', bytes: new Uint8Array(await response.arrayBuffer()), etag: response.headers.get('ETag') ?? '' };
  } catch (error) {
    return { status: 'failed', reason: error instanceof Error ? error.message : String(error) };
  }
}

/* The calls of a module that hands out requests and takes bytes (prefix "zs" for the simulator, "zsm" for a mirror) */
export interface IconModule {
  HEAPU8: Uint8Array;
  _malloc(size: number): number;
  _free(pointer: number): void;
  ccall(name: string, ret: string | null, types: string[], args: unknown[]): unknown;
}

/* The module's ImageResult names (image_decoder.h), by their number */
export const IMAGE_RESULTS = ['ok', 'not_an_image', 'truncated', 'corrupt', 'unsupported', 'too_large', 'stopped'];

/* Hands a fetch's result to the module; the result's name ("ok", "unchanged", "failed: ...", a decoding's). */
export function deliverIcon(m: IconModule, prefix: 'zs' | 'zsm', request: IconRequest, fetched: IconFetch): string {
  if (fetched.status === 'unchanged') return 'unchanged';
  if (fetched.status === 'failed') {
    m.ccall(`${prefix}_icon_failed`, null, ['string', 'number'], [request.name, request.generation]);
    return `failed: ${fetched.reason}`;
  }
  const pointer = m._malloc(Math.max(1, fetched.bytes.length));
  try {
    m.HEAPU8.set(fetched.bytes, pointer);
    const result = m.ccall(`${prefix}_icon_bytes`, 'number', ['string', 'number', 'number', 'number', 'string'],
      [request.name, request.generation, pointer, fetched.bytes.length, fetched.etag]) as number;
    return IMAGE_RESULTS[result] ?? String(result);
  } finally {
    m._free(pointer);
  }
}

/* Serves a module's requests, each fetched once; `log` gets each outcome. Returns when they are all handed back.
   `preferLocal`: a picture fetched at its address on Home Assistant's origin when it has one (a card: the same bytes,
   without asking another server, which may refuse the card's origin). */
export async function serveIcons(m: IconModule, prefix: 'zs' | 'zsm', fetcher: typeof fetch = fetch,
  log?: (request: IconRequest, outcome: string) => void, seen?: (request: IconRequest) => void,
  preferLocal = false): Promise<void> {
  const requests = parseIconRequests(m.ccall(`${prefix}_icon_requests`, 'string', [], []) as string | undefined);
  await Promise.all(requests.map(async (request) => {
    seen?.(request);
    const url = preferLocal && request.local ? request.local : request.url;
    const fetched = await fetchIcon(url, request.etag, fetcher);
    const outcome = deliverIcon(m, prefix, request, fetched);
    log?.(request, outcome);
  }));
}
