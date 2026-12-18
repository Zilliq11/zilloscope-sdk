/* Home Assistant card showing any zilloscope display as it is: the card runs the device's own logic (WebAssembly,
   common/mirror.ts) on the display state the device publishes (display_state / display_notification text sensors),
   so no frame travels and the animation stays smooth. One card for every display: the display state names the
   project, and the card loads that project's mirror module (/local/zilloscope/<project>.js) on demand.
   Installed as a dashboard resource (/local/zilloscope/zilloscope-card.js, type module).

   type: custom:zilloscope-card
   device: Zillominee                # the Home Assistant device (its name or id): its *_display_state sensor
   entity: sensor.x_display_state    # or the sensor itself (instead of device)
   notification_entity: …            # default: derived from entity (…_display_notification)
   led: { preset: diffuser }         # LED look (common/display.ts): a preset and/or parameters; default: the project's
   frame: true                       # the enclosure around the LEDs; frame_color: '#5a6236'
   delay: 500                        # minimum ms shown in the past; raised by itself to the device's lag
   controls: false                   # buttons for the device's services (tests); services: <ESPHome name> if several
   relay: ws://<relay>:8771/ws       # stream mode (E1.31): frames no mirror can compute; paint mode: the drawing,
                                     # which the relay fetches from the device while the card is on screen
   simulator: http://<pc>:8773       # a simulated device's page: its test bench in the card (folded), and the
                                     # definitions tried there (from any page or card) applied to this mirror too;
                                     # several addresses (a list) are tried together, the first to answer is kept
                                     # (the PC's browser may not reach WSL by the PC's own address: add localhost)
   module_url: /local/zilloscope/{project}.js   # where the mirror modules are, for a test

   The modes' Home Assistant values (weather…) are the ones of the device's YAML: the module names them. Device
   unavailable: the offline screen, in pixels like the device, since when. */
import type { LedDisplay } from '../common/display.js';
import { buildLab, type LabNode } from '../common/lab.js';
import { displayFields, Field } from '../common/display-state.js';
import { MIRROR_ABI, Mirror, MirrorPool, type DisplayHeader, type InputSource } from '../common/mirror.js';
import { MirrorView } from '../common/mirror-view.js';
import { NO_CLOCK_SHIFT, type Catalog } from '../simulator/shared/messages.js';
import { Controls } from './controls.js';
import { currentEntity, notificationEntity, offlineSince, readHeader, stubConfig, writeHeader, type CardConfig,
  type Hass } from './entities.js';
import { RelayLink, StreamFrames, relayIconUrl, relayMismatch } from './relay.js';
import { keptIconPlace } from '../common/kept-icons.js';
import { SimulatorLink } from './simulator-link.js';
import { LiveCache } from '../common/live-cache.js';
import { StreamTimeline } from '../common/stream-timeline.js';
import { STYLE } from './style.js';

/* The card's life: its configuration, its place on the page, Home Assistant's updates, the drawing of each frame.
   What it talks to has its own file: entities.ts (Home Assistant), relay.ts, simulator-link.ts, controls.ts. */
/* The mirrors shared by this page's cards */
const POOL = new MirrorPool();

/* The modules read again from Home Assistant (refreshMirror), by address, for every card of the page: one read at a
   time, its text's digest, when to read next (1 minute, then twice as long while the file stays the same, up to an
   hour). A module is imported again only when its text changed, at an address of that text (its digest): the browser
   never lets go of a module it imported, so a new address each minute kept a copy each minute for as long as the page
   stayed open; and an address numbered by a counter of the page named, in the next page, a file its HTTP cache had
   kept from before the copy (a module read again, the page reloaded, the old module imported again). */
interface Reread { digest?: number; version: number; at: number; wait: number; reading: boolean }
const REREAD = new Map<string, Reread>();
const REREAD_FIRST_MS = 60_000;
const REREAD_LAST_MS = 3_600_000;

/* FNV-1a: tells a module's file from another */
export function digest(text: string): number {
  let hash = 0x811c9dc5;
  for (let i = 0; i < text.length; i++) hash = Math.imul(hash ^ text.charCodeAt(i), 0x01000193);
  return hash >>> 0;
}

class ZilloscopeCard extends HTMLElement {
  private config?: CardConfig;
  private hassState?: Hass;
  private root?: ShadowRoot;
  private entityId?: string;
  private notificationId?: string;
  private header?: DisplayHeader;
  private loading?: string;  // URL of the module being loaded
  /* The last module that did not load: tried again when the display names another, or after `wait` ms (doubling) */
  private failed?: { url: string; at: number; wait: number };
  /* The version of the module read again (REREAD) this card loaded: 0, the module as first imported */
  private rereadVersion = 0;
  private mirror?: Mirror;
  private poolKey?: string;  // the shared mirror this card holds (POOL), released when it changes
  private view?: MirrorView;  // the screen: the mirror's frames, or the relay's
  private sources: InputSource[] = [];
  private readonly seen = new Map<string, string>();
  private mode = '';
  private modeType = '';  // its type ("paint", "effects"...), from the mirror: the YAML may name it otherwise
  private effect = '';
  private displayState = '';
  private offline = false;
  private problem = '';
  private visible = true;
  private observer?: IntersectionObserver;
  /* Stream frames (relay, simulator), the relay, the simulator's test bench: made again by each configuration */
  private stream = new StreamFrames();
  /* The steps of a live stream, for the frames to stay until the mirror has drawn the stream's end */
  private streams = new StreamTimeline();
  private relay?: RelayLink;
  private simulator?: SimulatorLink;
  /* A live effect's snapshot and values (from the simulator), for a mirror that loads (common/live-cache.ts) */
  private readonly live = new LiveCache();
  private labApplied = 0;  // definitions applied to the current mirror instance
  private bench?: LabNode;
  private controls?: Controls;
  private paintDrawn = false;
  private paintBrightness = -1;
  private blind?: HTMLElement;
  /* The dark screen behind the placeholder, drawn once */
  private blankDrawn = false;
  private screen?: HTMLCanvasElement;

  setConfig(config: CardConfig): void {
    if (!config?.device && !config?.entity) throw new Error('device (or entity, its display_state sensor) is required');
    this.config = { delay: 500, frame: true, controls: false, module_url: '/local/zilloscope/{project}.js', ...config };
    this.reset();
    this.build();
    if (this.isConnected) {
      this.openLinks();
      this.view!.start();
    }
    this.sync();
  }

  /* Everything learnt from the last configuration: another entity, relay or simulator starts from nothing */
  private reset(): void {
    this.closeLinks();
    this.view?.stop();
    this.view = undefined;
    const config = this.config!;
    this.entityId = this.notificationId = this.header = this.loading = this.failed = undefined;
    this.rereadVersion = 0;
    this.holdShared(undefined);
    this.mirror = undefined;
    this.sources = [];
    this.mode = this.modeType = this.effect = this.displayState = '';
    this.streams.clear();
    this.offline = false;
    this.problem = '';
    this.stream = new StreamFrames();
    this.relay = config.relay ? new RelayLink(config.relay, {
      changed: () => { this.sync(); this.updateWatch(); },
      size: () => this.mirror && this.mirror.width * this.mirror.height * 3,
      live: (message) => { this.live.add(message); this.mirror?.live(message, Date.now()); },
    }, this.stream) : undefined;
    this.simulator = config.simulator ? new SimulatorLink(config.simulator, {
      described: (base, project, catalog) => this.described(base, project, catalog),
      defined: (d) => { if (this.mirror?.lab(d.kind, d.name, d.type, d.params)) this.labApplied++; },
      clock: (clock) => { this.mirror?.setClock(clock); this.bench?.setClock(clock); },
      frame: (frame) => this.stream.push(frame),
      live: (message) => { this.live.add(message); this.mirror?.live(message, Date.now()); },
    }) : undefined;
    this.live.clear();
    this.labApplied = 0;
    this.bench = undefined;
    this.controls = undefined;
    this.paintDrawn = this.blankDrawn = false;
    this.seen.clear();
  }

  set hass(hass: Hass) {
    this.hassState = hass;
    this.sync();
  }

  getCardSize(): number {
    return this.config?.controls ? 7 : 3;
  }

  /* Sections view: the whole width of a section (half at least), as tall as the display needs */
  getGridOptions(): { columns: number; min_columns: number } {
    return { columns: 12, min_columns: 6 };
  }

  static getStubConfig(hass: Hass): Partial<CardConfig> {
    return stubConfig(hass);
  }

  connectedCallback(): void {
    this.view?.start();
    this.observer ??= new IntersectionObserver((entries) => {
      this.visible = entries.some((e) => e.isIntersecting);
      this.updateWatch();
    });
    this.observer.observe(this);
    document.addEventListener('visibilitychange', this.updateWatch);
    this.openLinks();
  }

  disconnectedCallback(): void {
    this.view?.stop();
    this.observer?.disconnect();
    document.removeEventListener('visibilitychange', this.updateWatch);
    this.closeLinks();
  }

  private openLinks(): void {
    this.relay?.open();
    this.simulator?.open();
  }

  private closeLinks(): void {
    this.relay?.close();
    this.simulator?.close();
  }

  private build(): void {
    const config = this.config!;
    const root = this.root = this.shadowRoot ?? this.attachShadow({ mode: 'open' });
    root.innerHTML = `<style>${STYLE}</style><ha-card><div class="frame${config.frame ? '' : ' bare'}">` +
      `<div class="bezel"><canvas class="empty"></canvas><div class="blind" hidden></div></div></div>` +
      `<div class="message" hidden></div>` +
      `<div class="controls" hidden></div><details class="bench" hidden><summary>Test bench</summary>` +
      `<div class="lab"></div></details></ha-card>`;
    if (config.frame_color) (root.querySelector('.frame') as HTMLElement).style.setProperty('--zs-frame', config.frame_color);
    this.blind = root.querySelector('.blind') as HTMLElement;
    this.screen = root.querySelector('canvas')!;
    this.screen.setAttribute('role', 'img');
    this.describe();
    this.view = new MirrorView(this.screen, { override: this.override });
    if (config.controls) {
      this.controls = new Controls(root.querySelector('.controls') as HTMLElement, () => this.config, () => this.hassState,
        (on) => { const display = this.view?.screen as LedDisplay | undefined; if (display) display.raw = on; });
    }
  }

  private setMessage(text: string, retry?: () => void): void {
    if (text === this.problem) return;
    this.problem = text;
    const message = this.root?.querySelector('.message') as HTMLElement | null;
    if (!message) return;
    message.hidden = !text;
    message.textContent = text;
    if (retry) {
      const button = document.createElement('button');
      button.textContent = 'retry';
      button.style.marginLeft = '8px';
      button.onclick = retry;
      message.append(button);
    }
  }

  /* ---- mirror */

  /* The module of the display's project and configuration, for this card's version of the calls */
  private moduleUrl(header: DisplayHeader): string {
    return `${this.config!.module_url!.replace('{project}', header.project)}?v=${header.fingerprint}&abi=${MIRROR_ABI}`;
  }

  /* Loads the project's module named by the display state (or the last one seen for this entity). One that failed is
     tried again when the display names another, or after 30 s, 60 s, 120 s… (each try of a refused one is a new
     WebAssembly instance; hass changes many times a second) */
  private loadMirror(header: DisplayHeader, again: number | false = false): void {
    const url = this.moduleUrl(header);
    if (this.loading === url && again === false) return;
    const failed = this.failed;
    if (failed?.url === url && again === false && performance.now() - failed.at < failed.wait) return;
    this.loading = url;
    // The browser imports a module once per address. Cards of the same device, module and delay share one instance
    // (POOL); a card with a simulator's test bench runs its own, which the bench changes. A module read again gets
    // the address of its text (`again`: the digest REREAD read, or a retry's time), the cards of that text share it.
    const address = again === false ? url : `${url}&r=${again.toString(16)}`;
    const delay = this.config!.delay;
    const key = this.config!.simulator ? undefined : `${address} ${this.entityId} ${this.notificationId} ${delay}`;
    const loading = key ? POOL.acquire(key, () => Mirror.load(address, delay)) : Mirror.load(address, delay);
    loading.then((mirror) => {
      if (this.loading !== url) {
        if (key) POOL.release(key);
        return;
      }
      this.holdShared(key);
      this.failed = undefined;
      this.mirror = mirror;
      // The icons the display keeps (sources storage and sd): from the relay, which reads them on the display; the
      // others where they are; a cover at its address on Home Assistant (this card's origin) when it has one
      mirror.preferLocalPictures = true;
      mirror.iconFetcher = (input, init) => {
        const url = String(input);
        if (!keptIconPlace(url)) return fetch(input, init);
        const relay = this.config?.relay;
        const address = relay ? relayIconUrl(relay, this.relay?.hello?.name, url) : undefined;
        return address ? fetch(address, init) : Promise.resolve(new Response('no relay: option relay', { status: 404 }));
      };
      this.sources = mirror.inputs();
      this.screen!.classList.remove('empty');
      this.view!.show(mirror, { ...mirror.led, ...this.config!.led });
      this.seen.clear();
      const lab = this.simulator?.lab ?? [];
      for (const d of lab) mirror.lab(d.kind, d.name, d.type, d.params);
      this.labApplied = lab.length;
      mirror.setClock(this.simulator?.clock ?? NO_CLOCK_SHIFT);
      for (const message of this.live.messages()) mirror.live(message);
      this.controls?.build(mirror);
      this.controls?.highlight(this.mode, this.modeType, this.effect);
      this.sync();
    }).catch((error: Error) => {
      if (this.loading !== url) return;
      this.loading = undefined;
      const wait = this.failed?.url === url ? Math.min(this.failed.wait * 2, 300_000) : 30_000;
      this.failed = { url, at: performance.now(), wait };
      this.setMessage(`${header.project}: mirror module not loaded (${url}): ${error.message}; ` +
        `tried again in ${wait / 1000} s`, () => {
        this.failed = undefined;
        this.loadMirror(header, Date.now());  // a failed import stays failed under its address
      });
    });
  }

  /* The shared mirror the card now holds (undefined: none, or one of its own): the one it held before released */
  private holdShared(key: string | undefined): void {
    if (this.poolKey !== undefined) POOL.release(this.poolKey);
    this.poolKey = key;
  }

  /* The module's fingerprint is not the device's although its address names the device's: the browser kept the
     file of before (its cache keeps /local files a month), or the new one is not on Home Assistant yet. Its text is
     read again (REREAD), and imported again once it changed. */
  private refreshMirror(header: DisplayHeader): void {
    const url = this.moduleUrl(header);
    let reread = REREAD.get(url);
    if (!reread) REREAD.set(url, reread = { version: 0, at: -Infinity, wait: REREAD_FIRST_MS, reading: false });
    const r = reread;
    if (!r.reading && performance.now() - r.at >= r.wait) {
      r.reading = true;
      r.at = performance.now();
      fetch(url, { cache: 'reload' }).then((answer) => (answer.ok ? answer.text() : '')).catch(() => '').then((text) => {
        r.reading = false;
        const read = text ? digest(text) : undefined;
        if (read !== undefined && read !== r.digest) {
          r.digest = read;
          r.version++;
          r.wait = REREAD_FIRST_MS;
          this.sync();
        } else {
          r.wait = Math.min(r.wait * 2, REREAD_LAST_MS);
        }
      });
    }
    if (r.version !== this.rereadVersion && r.digest !== undefined) {
      this.rereadVersion = r.version;
      this.loadMirror(header, r.digest);
    }
  }

  /* Feeds the mirror with what changed in Home Assistant */
  private sync(): void {
    const hass = this.hassState, config = this.config;
    if (!hass || !config || !this.root) return;
    const entityId = currentEntity(config, hass, this.entityId);
    if (!entityId) {
      this.setMessage(`${config.device}: no such device with a display_state sensor`);
      return;
    }
    if (entityId !== this.entityId) {
      this.entityId = entityId;
      this.notificationId = notificationEntity(config, entityId, hass);
      this.seen.delete('state');
    }
    const entity = hass.states[entityId];
    const state = entity?.state;
    const header = Mirror.header(state);
    if (header) {
      if (this.changed('header', JSON.stringify(header))) writeHeader(entityId, header);
      this.header = header;
    } else {
      this.header ??= readHeader(entityId);
    }
    if (!this.header) {
      this.setMessage(entity === undefined ? `${entityId}: not found`
        : state?.startsWith('1;') ? `${entityId}: an older firmware (display state 1;), without the project's name`
        : `${entityId}: waiting for the device's display state`);
      return;
    }
    this.loadMirror(this.header);
    const mirror = this.mirror;
    if (!mirror) return;
    const relay = this.relay;
    const relayProblem = relay ? relay.refused || relayMismatch(relay.url, relay.hello, mirror.width, mirror.height) : '';
    if (header && header.fingerprint !== mirror.fingerprint) {
      this.setMessage(`${header.project}: the card's module (${mirror.fingerprint}) was built from another configuration or ` +
        `code than the device (${header.fingerprint}): copy the new module to Home Assistant (the card reads it again, ` +
        `every minute at first)`);
      this.refreshMirror(header);
    } else if (relayProblem) {
      this.setMessage(relayProblem);
    } else if (this.modeType === 'paint' && relay?.paintProblem) {
      this.setMessage(`paint mode: the relay cannot show the drawing: ${relay.paintProblem}`);
    } else if (mirror.clockAhead > 0) {
      this.setMessage(`this browser's clock is ${Math.round(mirror.clockAhead / 1000)} s ahead of the display's: the ` +
        `mirror follows it that late (set the clocks by NTP)`);
    } else {
      this.setMessage(entity === undefined ? `${entityId}: not found` : '');
    }
    // Device unavailable (or not yet known): the offline screen.
    if (this.offline !== !header) {
      this.offline = !header;
      this.describe();
    }
    this.updateWatch();
    mirror.setOffline(this.offline, this.offline ? offlineSince(entity, new Date(), mirror.utcOffset) : '');
    const text = hass.states[this.notificationId!]?.state ?? '';
    if (header && this.changed('state', state + '\n' + text)) {
      mirror.setState(state!, text);
      this.streams.push(state);
      const fields = displayFields(state) ?? [];
      this.displayState = fields[Field.STATE] ?? '';
      this.mode = fields[Field.MODE] ?? '';
      this.modeType = mirror.modeType(this.mode);
      this.effect = fields[Field.EFFECT] ?? '';
      this.controls?.highlight(this.mode, this.modeType, this.effect);
      this.describe();
      this.updateWatch();
    }
    // The Home Assistant values the device's modes subscribe to.
    for (const source of this.sources) {
      const input = hass.states[source.entity];
      if (!input) continue;
      const value = source.attribute ? String(input.attributes[source.attribute] ?? '') : input.state;
      if (this.changed(`input:${source.key}`, value)) mirror.input(source.key, value);
    }
  }

  /* What a screen reader says of the display: its name, its mode (and effect) */
  private describe(): void {
    const name = this.header?.project ?? this.config?.device ?? this.config?.entity ?? 'display';
    const what = this.offline ? 'offline' : this.mode ? `mode ${this.mode}${this.modeType === 'effects' && this.effect &&
      this.effect !== 'none' ? `, effect ${this.effect}` : ''}` : 'waiting for its state';
    this.screen?.setAttribute('aria-label', `${name}: ${what}`);
  }

  private changed(key: string, value: string): boolean {
    if (this.seen.get(key) === value) return false;
    this.seen.set(key, value);
    return true;
  }

  /* What the mirror cannot know, drawn instead of its frame: the paint mode's drawing that the relay brings (drawn
     again only when it or the brightness changes), a stream's frames (the relay's, or a simulator's), the frames a
     simulator sends of what its mirrors cannot draw (an effect drawing what the display senses that does not save its
     state). A notification shown over the stream is the mirror's (the relay only sees the stream). Otherwise a
     placeholder, over a dark screen: a live effect's until the relay's messages let the mirror follow it. */
  private readonly override = (mirror: Mirror): Uint8Array | 'hold' | undefined => {
    this.relay?.watchLive(this.watchesLive(mirror));  // the mirror reaches a live effect, or leaves it
    const known = mirror.frameKnown;
    const relay = this.relay;
    const painted = !known && !this.offline && this.modeType === 'paint' && !!relay?.paintLive && !!relay.paintFrame;
    const relayed = !known && !painted && !this.offline && !!this.simulator && this.stream.live;
    const blind = this.blind;
    const shown = known || painted || relayed;
    if (blind && blind.hidden !== shown) blind.hidden = shown;
    // What the placeholder says: an update (the device publishes nothing until it reboots), an effect that draws what
    // the display senses (live), or the paint mode
    const why = this.displayState === 'ota' ? 'ota' : this.modeType === 'effects' ? 'live' : 'paint';
    if (blind && blind.dataset.why !== why) {
      blind.dataset.why = why;
      blind.innerHTML = why === 'ota' ? 'update<small>the display installs a new firmware</small>'
        : why === 'live' ? 'live<small>drawn from what the display senses</small>'
          : 'paint<small>drawn from the display\'s web page</small>';
    }
    if (relayed) return this.stream.take() ?? 'hold';
    if (!shown) {  // the mirror's own frame would be a guess (an effect without the values it draws)
      if (this.blankDrawn) return 'hold';
      this.blankDrawn = true;
      return new Uint8Array(mirror.width * mirror.height * 3);
    }
    this.blankDrawn = false;
    if (painted) {
      if (this.paintDrawn && !relay!.paintNew && this.paintBrightness === mirror.brightness) return 'hold';
      this.paintDrawn = true;
      relay!.paintNew = false;
      this.paintBrightness = mirror.brightness;
      return relay!.paintFrame;
    }
    this.paintDrawn = false;
    // A stream's frames: from the device's newest state on (they come before the mirror, which draws the past, reaches
    // the stream), until the mirror has drawn the stream's last step.
    const streaming = this.mode === 'stream' && this.displayState === 'main';
    if (!this.offline && this.stream.live && (streaming || this.streams.liveAt(mirror.renderedStep))) {
      return this.stream.take() ?? 'hold';  // shown as sent, as the device does
    }
    return undefined;
  };

  /* The relay connects to the device (one of its few WebSocket places) only while a card shows its paint mode or a
     live effect on screen: the card says when it starts and stops. */
  private readonly updateWatch = (): void => {
    this.relay?.watch(this.modeType === 'paint' && this.onScreen());
    this.relay?.watchLive(this.watchesLive(this.mirror));
  };

  private onScreen(): boolean {
    return !this.offline && this.visible && !document.hidden && this.isConnected;
  }

  /* The mirror draws a live effect, the card on screen: it follows it from the relay's messages */
  private watchesLive(mirror: Mirror | undefined): boolean {
    return !!mirror?.liveEffect && this.onScreen();
  }

  /* ---- test bench of a simulated device */

  private described(base: string, project: string, catalog: Catalog | undefined): void {
    if (this.header && project !== this.header.project) {
      this.setMessage(`simulator: ${base} is the simulator of ${project}, not of ${this.header.project}`);
      return;
    }
    const simulator = this.simulator!;
    this.mirror?.setClock(simulator.clock);
    if (catalog) this.buildBench(catalog);
    if (this.mirror && this.header) {
      if (this.labApplied > 0) {
        // Back to the YAML (or the simulator restarted): a fresh mirror, then the definitions still applied.
        this.loading = undefined;
        this.loadMirror(this.header);
      } else {
        for (const d of simulator.lab) this.mirror.lab(d.kind, d.name, d.type, d.params);
        this.labApplied = simulator.lab.length;
      }
    }
  }

  private buildBench(catalog: Catalog): void {
    const bench = this.root?.querySelector('.bench') as HTMLDetailsElement | null;
    if (!bench) return;
    bench.hidden = false;
    this.bench = buildLab(catalog, (m) => this.simulator?.send(m), 'lab-form', null);
    this.bench.setClock(this.simulator!.clock);
    bench.querySelector('.lab')!.replaceChildren(this.bench);
  }
}

customElements.define('zilloscope-card', ZilloscopeCard);
(window as unknown as { customCards?: object[] }).customCards ??= [];
(window as unknown as { customCards: object[] }).customCards.push({
  type: 'zilloscope-card',
  name: 'Zilloscope display',
  description: 'A zilloscope LED display (Megazillo, Zillominee…), rendered in the browser from its published display state.',
  preview: false,
});
