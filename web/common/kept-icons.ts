/* The icons a display keeps (sources storage and sd of the tiles mode: components/zilloscope_web/storage_icons.h),
   read through its web channel's storage feature (storage_feature.h): LIST, the newest icon of that name on that
   volume in ITEMS, then GET of its id. Its id is the ETag: an unchanged one is not read again. Shared by the display's
   page (its channel) and the simulator's server (its device's HTTP fallback); the add-on's relay does the same in
   Rust for the cards (addon/relay/src/icons.rs). */
import { StorageType } from './protocol.js';
import type { IconFetch } from './remote-icons.js';

/* One request of the storage feature: its answer's payload (of type `answer`), or an error */
export type StorageAsk = (type: number, payload: Uint8Array, answer: number) => Promise<Uint8Array>;

/* storage:<name> is on the "flash" volume, sd:<name> on "sd" */
export function keptIconPlace(url: string): { volume: string; name: string } | undefined {
  const match = /^(storage|sd):(.+)$/.exec(url);
  if (!match) return undefined;
  return { volume: match[1] === 'storage' ? 'flash' : 'sd', name: match[2] };
}

/* An icon's address from its place: storage:<name> on the flash volume, sd:<name> on the card */
export function keptIconUrl(volume: string, name: string): string {
  return `${volume === 'sd' ? 'sd' : 'storage'}:${name}`;
}

export interface KeptIcon {
  id: string;
  name: string;
  saved: number;  // seconds since the epoch
  volume: string;
  length: number;
}

/* The icons of an ITEMS (JSON), newest first */
export function keptIcons(items: Uint8Array | string): KeptIcon[] {
  const parsed = JSON.parse(typeof items === 'string' ? items : new TextDecoder().decode(items)) as {
    images: { id: string; name: string; saved: number; volume?: string; icon?: boolean; length?: number }[];
  };
  return parsed.images.filter((image) => image.icon)
    .map((image) => ({ id: image.id, name: image.name, saved: image.saved, volume: image.volume ?? 'flash',
      length: image.length ?? 0 }));
}

/* The newest icon of that name on that volume */
export function newestIcon(icons: KeptIcon[], volume: string, name: string): KeptIcon | undefined {
  let found: KeptIcon | undefined;
  for (const icon of icons)
    if (icon.volume === volume && icon.name === name &&
        (!found || icon.saved > found.saved || (icon.saved === found.saved && icon.id > found.id)))
      found = icon;
  return found;
}

function text(value: string): Uint8Array {
  const bytes = new TextEncoder().encode(value).slice(0, 255);
  return new Uint8Array([bytes.length, ...bytes]);
}

/* The name an icon's file suggests: its name without its extension nor a size suffix, as an icon's ([a-z0-9_]) */
export function iconNameOf(file: string): string {
  return file.replace(/\.[^.]*$/, '').toLowerCase().replace(/_\d+$/, '').replace(/[^a-z0-9_]+/g, '_')
    .replace(/^_+|_+$/g, '').slice(0, 64);
}

/* SAVE's payload for an icon: saved u32, name, kind 1, its file's length u32, its volume ('': the default one) */
export function encodeIconSave(saved: number, name: string, length: number, volume: string): Uint8Array {
  const head = new Uint8Array(4);
  new DataView(head.buffer).setUint32(0, saved, true);
  const size = new Uint8Array(4);
  new DataView(size.buffer).setUint32(0, length, true);
  return new Uint8Array([...head, ...text(name), 1, ...size, ...text(volume)]);
}

/* GET's payload: the id, then its volume */
export function encodeGet(id: string, volume: string): Uint8Array {
  return new Uint8Array([...text(id), ...text(volume)]);
}

/* A kept icon's file, as a mirror fetches it (remote-icons.ts): unchanged when its id is the ETag held */
export async function fetchKeptIcon(ask: StorageAsk, url: string, etag: string): Promise<IconFetch> {
  const place = keptIconPlace(url);
  if (!place) return { status: 'failed', reason: `not a kept icon: ${url}` };
  try {
    const icon = newestIcon(keptIcons(await ask(StorageType.LIST, new Uint8Array(), StorageType.ITEMS)),
      place.volume, place.name);
    if (!icon) return { status: 'failed', reason: `no icon ${place.name} on ${place.volume}` };
    if (icon.id === etag) return { status: 'unchanged' };
    const answer = await ask(StorageType.GET, encodeGet(icon.id, icon.volume), StorageType.IMAGE);
    return { status: 'ok', bytes: answer.slice(1 + answer[0]), etag: icon.id };
  } catch (error) {
    return { status: 'failed', reason: error instanceof Error ? error.message : String(error) };
  }
}

/* An IconFetch as a Response, for a fetcher (Mirror.iconFetcher) */
export function iconResponse(fetched: IconFetch): Response {
  if (fetched.status === 'ok') return new Response(new Uint8Array(fetched.bytes), { status: 200, headers: { ETag: fetched.etag } });
  if (fetched.status === 'unchanged') return new Response(null, { status: 304 });
  return new Response(fetched.reason, { status: 404 });
}
