/* Where the page keeps images (PLAN-WEB, study E1): this browser always; the display itself when it has a storage
   partition (zilloscope_web storage:, the channel's storage feature); the add-on's gallery of the display when the
   display names it (zilloscope_web gallery, told by /zilloscope/info). The last two are shared by every browser.
   The same calls for all: list, save the pixels, delete, read the pixels back. */
import { encodeIconSave, encodeGet, keptIcons, type KeptIcon, type StorageAsk } from '../../../common/kept-icons';
import { ErrorCode, StorageType } from '../../../common/protocol';
import type { Channel } from '../channel';
import { Gallery, toPixels, toPng } from './gallery';

export interface StoredImage {
  id: string;
  name: string;
  png: string;  // what an <img> shows: a data: URL, or the add-on's address of the PNG; '' for none
  // milliseconds since the epoch, whatever the store (the display's ITEMS give seconds: its list() converts)
  saved: number;
  /* The png is read when shown, by the store's thumbnail() (the display's images: their pixels, one by one) */
  lazy?: boolean;
  /* Saved on the display for another size of it (its YAML changed since): listed, to delete, not to show */
  otherSize?: boolean;
  /* The display's volume that has it ("flash", "sd"), when the display has more than one */
  volume?: string;
}

export interface ImageStore {
  readonly id: string;
  readonly label: string;  // the tab
  readonly title: string;  // the drawer's title
  list(): Promise<StoredImage[]>;
  save(name: string, pixels: Uint8Array): Promise<void>;
  remove(image: StoredImage): Promise<void>;
  pixels(image: StoredImage): Promise<Uint8Array>;
  /* The png of a lazy image, read when the drawer shows it */
  thumbnail?(image: StoredImage): Promise<string>;
  /* The room used and in all, when the store knows it (the display's, after a list: its default volume) */
  readonly room?: { used: number; total: number };
  /* The display's volumes there, when it has more than one: each one's room, the default one (where Save goes) */
  readonly volumes?: DeviceVolume[];
}

export class BrowserStore implements ImageStore {
  readonly id = 'browser';
  readonly label = 'Browser';
  readonly title = 'Images in this browser';
  private readonly gallery: Gallery;

  constructor(private readonly width: number, private readonly height: number) {
    this.gallery = new Gallery(width, height);
  }

  async list(): Promise<StoredImage[]> {
    return this.gallery.list();
  }

  async save(name: string, pixels: Uint8Array): Promise<void> {
    try {
      this.gallery.add(imageName(name), pixels);
    } catch {
      throw new Error('the browser\'s storage is full: delete some images');
    }
  }

  async remove(image: StoredImage): Promise<void> {
    this.gallery.remove(image.id);
  }

  pixels(image: StoredImage): Promise<Uint8Array> {
    return toPixels(image.png, this.width, this.height);
  }
}

/* The add-on's gallery (addon/relay/src/gallery.rs): GET the list, POST a PNG, GET and DELETE an image */
export class AddonStore implements ImageStore {
  readonly id = 'addon';
  readonly label = 'Add-on';
  readonly title = 'Images in the add-on';

  constructor(private readonly url: string, private readonly width: number, private readonly height: number,
    private readonly fetcher: typeof fetch = fetch.bind(globalThis)) {}

  async list(): Promise<StoredImage[]> {
    const answer = await this.call(this.url);
    // saved: milliseconds since the epoch already (addon/relay/src/gallery.rs)
    const { images } = await answer.json() as { images: { id: string; name: string; saved: number }[] };
    return images.map((image) => ({ ...image, png: `${this.url}/${image.id}` }));
  }

  async save(name: string, pixels: Uint8Array): Promise<void> {
    const png = await (await this.fetcher(toPng(this.width, this.height, pixels))).blob();
    await this.call(`${this.url}?name=${encodeURIComponent(imageName(name))}`, { method: 'POST', body: png,
      headers: { 'Content-Type': 'image/png' } });
  }

  async remove(image: StoredImage): Promise<void> {
    await this.call(`${this.url}/${image.id}`, { method: 'DELETE' });
  }

  /* Read as a blob: an <img> of another origin would taint the canvas toPixels reads */
  async pixels(image: StoredImage): Promise<Uint8Array> {
    return toPixels(await (await this.call(image.png)).blob(), this.width, this.height);
  }

  private async call(url: string, init?: RequestInit): Promise<Response> {
    let answer: Response;
    try {
      answer = await this.fetcher(url, init);
    } catch {
      throw new Error('the add-on does not answer');
    }
    if (!answer.ok) throw new Error(`the add-on refused: ${(await answer.text()).trim() || answer.status}`);
    return answer;
  }
}

/* The longest name of an image, in UTF-8 bytes: the display's (storage_feature.h kMaxName, a longer one is refused)
   and the add-on's gallery's (gallery.rs MAX_NAME), so that an image goes from one store to another by its name */
export const MAX_NAME = 64;

/* A name cut to MAX_NAME bytes, between two characters */
export function imageName(name: string): string {
  const encoder = new TextEncoder();
  let out = '', bytes = 0;
  for (const character of name.trim()) {
    bytes += encoder.encode(character).length;
    if (bytes > MAX_NAME) break;
    out += character;
  }
  return out.trimEnd();
}

/* The channel's storage feature (components/zilloscope_web/storage_feature.h) */
export { StorageType };
const CHUNK = 1000;  // DATA: offset u32 and these bytes, within the device's 1024 bytes per message
const TIMEOUT_MS = 8000;

/* The part of the channel the store uses */
export interface StorageChannel {
  nextRequest(): number;
  /* False when nothing was sent (not connected) */
  send(type: number, payload?: Uint8Array, request?: number): boolean;
  on(type: number, listener: (payload: Uint8Array, request: number) => void): () => void;
  onError(listener: (code: number, type: number, request: number) => void): () => void;
}


export interface DeviceRoom {
  used: number;
  total: number;
}

/* A volume of the display (storage_feature.h): "flash", "sd" (a memory card, listed while it is in) */
export interface DeviceVolume extends DeviceRoom {
  name: string;
  default: boolean;
}

/* What the drawer calls a volume */
export function volumeLabel(name: string): string {
  return name === 'sd' ? 'SD card' : name === 'flash' ? 'Flash' : name;
}

function text(value: string): Uint8Array {
  const bytes = new TextEncoder().encode(value).slice(0, 255);
  return new Uint8Array([bytes.length, ...bytes]);
}

/* SAVE's payload: when it is saved (seconds, u32), then its name (length u8, cut to MAX_NAME bytes) */
export function encodeSave(saved: number, name: string): Uint8Array {
  const head = new Uint8Array(4);
  new DataView(head.buffer).setUint32(0, saved, true);
  return new Uint8Array([...head, ...text(imageName(name))]);
}

/* The display's own storage: one request at a time (an upload's pieces follow each other), each answer known by its
   request number. The list says the names only; a thumbnail is drawn from an image's pixels when the drawer shows it,
   read once (an image never changes under its id): opening the page reads nothing, and an unreadable image fails
   alone. */
export class DeviceStore implements ImageStore {
  readonly id = 'device';
  readonly label = 'Display';
  readonly title = 'Images on the display';
  room: DeviceRoom = { used: 0, total: 0 };
  volumes: DeviceVolume[] = [];
  private queue = Promise.resolve();
  /* A LIST waiting for its turn: the next callers get the same one, not another behind it */
  private listing: Promise<StoredImage[]> | null = null;
  private readonly thumbnails = new Map<string, Promise<string>>();  // read or being read
  private readonly drawn = new Map<string, string>();

  constructor(private readonly channel: StorageChannel, private readonly width: number, private readonly height: number,
              private readonly draw: (width: number, height: number, pixels: Uint8Array) => string = toPng) {}

  list(): Promise<StoredImage[]> {
    this.listing ??= this.exclusive(async () => {
      this.listing = null;  // started: a later call asks again (the list may change meanwhile)
      const items = await this.ask(StorageType.LIST, new Uint8Array(), StorageType.ITEMS);
      return this.images(items);
    });
    return this.listing;
  }

  save(name: string, pixels: Uint8Array): Promise<void> {
    return this.exclusive(async () => {
      const save = encodeSave(Math.floor(Date.now() / 1000), name);
      let next = this.offset(await this.ask(StorageType.SAVE, save, StorageType.NEXT));
      while (next < pixels.length) {
        const piece = new Uint8Array(4 + Math.min(CHUNK, pixels.length - next));
        new DataView(piece.buffer).setUint32(0, next, true);
        piece.set(pixels.subarray(next, next + piece.length - 4), 4);
        next = this.offset(await this.ask(StorageType.DATA, piece, StorageType.NEXT));
      }
    });
  }

  remove(image: StoredImage): Promise<void> {
    return this.exclusive(async () => {
      await this.ask(StorageType.DELETE, this.which(image), StorageType.ITEMS);
      this.thumbnails.delete(key(image));
      this.drawn.delete(key(image));
    });
  }

  pixels(image: StoredImage): Promise<Uint8Array> {
    if (image.otherSize) return Promise.reject(new Error('this image was saved for another size of the display'));
    return this.exclusive(() => this.read(image));
  }

  thumbnail(image: StoredImage): Promise<string> {
    let png = this.thumbnails.get(key(image));
    if (!png) {
      png = this.pixels(image).then((pixels) => {
        const drawn = this.draw(this.width, this.height, pixels);
        this.drawn.set(key(image), drawn);
        return drawn;
      });
      this.thumbnails.set(key(image), png);
      png.catch(() => this.thumbnails.delete(key(image)));  // asked again next time
    }
    return png;
  }

  private images(items: Uint8Array): StoredImage[] {
    const parsed = JSON.parse(new TextDecoder().decode(items)) as {
      images: { id: string; name: string; saved: number; volume?: string; other_size?: boolean; icon?: boolean }[];
      used: number; total: number; volumes?: DeviceVolume[];
    };
    this.room = { used: parsed.used, total: parsed.total };
    this.volumes = parsed.volumes ?? [];  // none from a display before the volumes
    const several = this.volumes.length > 1;
    // The tiles mode's icons kept beside the images: the home tab's (icons())
    return parsed.images.filter((image) => !image.icon).map((image) => {
      const saved = image.saved * 1000;
      const out: StoredImage = { id: image.id, name: image.name, saved, png: '' };
      if (several && image.volume) out.volume = image.volume;
      if (image.other_size) return { ...out, otherSize: true };
      const png = this.drawn.get(key(out));
      return png ? { ...out, png } : { ...out, lazy: true };
    });
  }

  /* The icons of the tiles mode it keeps (storage_icons.h), newest first; the volumes there with it */
  icons(): Promise<KeptIcon[]> {
    return this.exclusive(async () => {
      const items = await this.ask(StorageType.LIST, new Uint8Array(), StorageType.ITEMS);
      this.images(items);  // the room and the volumes
      return keptIcons(items);
    });
  }

  /* Sends an icon's file (a GIF or a PNG, as it is): kept on `volume` ('': the default one), the newest of its name */
  saveIcon(name: string, file: Uint8Array, volume: string): Promise<void> {
    return this.exclusive(async () => {
      const save = encodeIconSave(Math.floor(Date.now() / 1000), name, file.length, volume);
      let next = this.offset(await this.ask(StorageType.SAVE, save, StorageType.NEXT));
      while (next < file.length) {
        const piece = new Uint8Array(4 + Math.min(CHUNK, file.length - next));
        new DataView(piece.buffer).setUint32(0, next, true);
        piece.set(file.subarray(next, next + piece.length - 4), 4);
        next = this.offset(await this.ask(StorageType.DATA, piece, StorageType.NEXT));
      }
    });
  }

  removeIcon(icon: KeptIcon): Promise<void> {
    return this.exclusive(async () => {
      await this.ask(StorageType.DELETE, encodeGet(icon.id, icon.volume), StorageType.ITEMS);
    });
  }

  /* Its requests one at a time, for common/kept-icons.ts (a mirror's icons) */
  asker(): StorageAsk {
    return (type, payload, answer) => this.exclusive(() => this.ask(type, payload, answer));
  }

  /* GET's and DELETE's payload: the id, then its volume when the display has more than one (the same id may be on
     two of them) */
  private which(image: StoredImage): Uint8Array {
    return image.volume ? new Uint8Array([...text(image.id), ...text(image.volume)]) : text(image.id);
  }

  private async read(image: StoredImage): Promise<Uint8Array> {
    const answer = await this.ask(StorageType.GET, this.which(image), StorageType.IMAGE);
    return answer.slice(1 + answer[0]);
  }

  private offset(payload: Uint8Array): number {
    return new DataView(payload.buffer, payload.byteOffset, payload.byteLength).getUint32(0, true);
  }

  /* One request: its answer, or the display's refusal (another browser's ITEMS, sent on the display's own, has
     another number) */
  private ask(type: number, payload: Uint8Array, answer: number): Promise<Uint8Array> {
    const request = this.channel.nextRequest();
    return new Promise((resolve, reject) => {
      const stops: (() => void)[] = [];
      const done = () => { stops.forEach((stop) => stop()); clearTimeout(timer); };
      const timer = setTimeout(() => { done(); reject(new Error('the display does not answer')); }, TIMEOUT_MS);
      stops.push(this.channel.on(answer, (p, number) => {
        if (number !== request) return;
        done();
        resolve(p);
      }));
      stops.push(this.channel.onError((code, _type, number) => {
        if (number !== request) return;
        done();
        if (code === ErrorCode.BUSY) reject(new Error('the display is saving an image from another browser: try again in a moment'));
        else if (type === StorageType.SAVE || type === StorageType.DATA) reject(new Error('the display refused the image: no room left?'));
        else reject(new Error('the display refused: no such image?'));
      }));
      if (!this.channel.send(type, payload, request)) {
        done();
        reject(new Error('the display is not connected: try again once it is'));
      }
    });
  }

  private exclusive<T>(work: () => Promise<T>): Promise<T> {
    const run = this.queue.then(work, work);
    this.queue = run.then(() => undefined, () => undefined);
    return run;
  }
}

/* An image's key among the display's: its volume and its id */
function key(image: StoredImage): string {
  return `${image.volume ?? ''}/${image.id}`;
}

export function imageStores(width: number, height: number, info: { gallery?: string; features: string[] },
  channel?: StorageChannel): ImageStore[] {
  const stores: ImageStore[] = [new BrowserStore(width, height)];
  if (channel && info.features.includes('storage')) stores.push(new DeviceStore(channel, width, height));
  if (info.gallery) stores.push(new AddonStore(info.gallery.replace(/\/+$/, ''), width, height));
  return stores;
}
