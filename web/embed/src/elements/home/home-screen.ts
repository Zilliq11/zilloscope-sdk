/* The display, live, in the home tab: the display's own drawing code (its mirror module, served by a display built
   with zilloscope_web mirror: true, and by the simulator) fed with the state the home feature sends, as the Home
   Assistant card does with the device's display_state sensor (web/common/mirror.ts). In the paint mode the mirror
   cannot know the drawing: a link to the paint tab instead. Without a mirror: the mode and the effect in big. The
   mirror draws only while the tab is shown (common/mirror-view.ts): not behind the paint tab. */
import { LitElement, css, html, nothing } from 'lit';

import { fetchKeptIcon, iconResponse, keptIconPlace, keptIcons, keptIconUrl, type StorageAsk } from '../../../../common/kept-icons.js';
import { StorageType } from '../../../../common/protocol.js';
import type { Channel } from '../../channel';
import { Mirror } from '../../../../common/mirror.js';
import { MirrorView } from '../../../../common/mirror-view.js';
import { emit } from '../../events';
import type { HomeClient } from '../../home/client';
import { icons } from '../../icons';
import { theme } from '../../style';

const MIRROR_URL = '/zilloscope/mirror.js';

export class HomeScreen extends LitElement {
  static properties = {
    client: { attribute: false },
    storage: { attribute: false },
    channel: { attribute: false },
    failed: { state: true },
    blind: { state: true },
    loading: { state: true },
  };

  declare client: HomeClient;
  /* The display's storage feature, when it has one: the icons it keeps, for the mirror (common/kept-icons.ts) */
  declare storage?: StorageAsk;
  /* Its channel, when it has the storage feature: an icon sent anew (its ITEMS) reloaded by the mirror at once */
  declare channel?: Channel;
  private kept?: Map<string, string>;  // the kept icons' url and id, from the last ITEMS
  private stopItems?: () => void;
  declare failed: string;
  declare blind: boolean;
  declare loading: boolean;
  private mirror?: Mirror;
  private view?: MirrorView;
  private stop?: () => void;
  private inputs = new Map<string, string>();

  constructor() {
    super();
    this.failed = '';
    this.blind = false;
    this.loading = false;
  }

  connectedCallback(): void {
    super.connectedCallback();
    this.stop = this.client.onChange(() => this.changed());
    this.stopItems = this.channel?.on(StorageType.ITEMS, (payload) => this.items(payload));
    this.changed();
    this.view?.start();
  }

  disconnectedCallback(): void {
    super.disconnectedCallback();
    this.stop?.();
    this.stopItems?.();
    this.view?.stop();
  }

  private changed(): void {
    if (this.client.info?.mirror && !this.mirror && !this.loading && !this.failed) void this.load();
    this.feed();
    this.requestUpdate();
  }

  private async load(): Promise<void> {
    this.loading = true;
    try {
      const mirror = await Mirror.load(MIRROR_URL, 250);
      // Its icons: those the display keeps read through the channel, the others fetched where they are
      mirror.iconFetcher = async (input, init) => {
        const url = String(input);
        if (!keptIconPlace(url)) return fetch(input, init);
        if (!this.storage) return new Response(null, { status: 404 });
        const etag = (init?.headers as Record<string, string> | undefined)?.['If-None-Match'] ?? '';
        return iconResponse(await fetchKeptIcon(this.storage, url, etag));
      };
      await this.updateComplete;
      const canvas = this.renderRoot.querySelector('canvas');
      if (!canvas) throw new Error('no canvas');
      this.view = new MirrorView(canvas, { known: (known) => { this.blind = !known; } });
      this.view.show(mirror, mirror.led);
      this.mirror = mirror;
      this.feed();
      if (this.isConnected) this.view.start();
    } catch (e) {
      this.failed = `the display's mirror did not load (${e})`;
    } finally {
      this.loading = false;
    }
  }

  /* The display's files (each list, and after each change): an icon it keeps sent anew or deleted, which it reloads
     at once, reloaded by the mirror too (conditionally: the id it holds as the ETag). The first list is only kept:
     the mirror asked for its icons at its start */
  private items(payload: Uint8Array): void {
    let icons;
    try {
      icons = keptIcons(payload);
    } catch {
      return;
    }
    const now = new Map<string, string>();
    for (const icon of icons) {
      const url = keptIconUrl(icon.volume, icon.name);
      if (!now.has(url)) now.set(url, icon.id);  // newest first
    }
    const before = this.kept;
    this.kept = now;
    if (!before) return;
    for (const url of new Set([...now.keys(), ...before.keys()]))
      if (now.get(url) !== before.get(url)) this.mirror?.reloadIcon(url);
  }

  /* The state and the Home Assistant values, to the mirror */
  private feed(): void {
    const state = this.client.state;
    if (!this.mirror || !state?.display) return;
    for (const [key, value] of Object.entries(state.inputs ?? {})) {
      if (this.inputs.get(key) === value) continue;
      this.inputs.set(key, value);
      this.mirror.input(key, value);
    }
    this.mirror.setState(state.display, state.text, this.client.receivedAt);
  }

  render() {
    const info = this.client.info, state = this.client.state;
    const live = Boolean(info?.mirror) && !this.failed;
    return html`<div class="screen ${live ? '' : 'text'}">
      ${live ? html`<canvas></canvas>` : html`<div class="big">
        <span class="label">mode</span><span class="value">${state?.mode ?? '...'}</span>
        ${state?.effect && state.effect !== 'none' && state.mode === 'effects' ? html`<span class="label">effect</span><span class="value">${state.effect}</span>` : nothing}
        ${state && !state.on ? html`<span class="off">display off</span>` : nothing}
      </div>`}
      ${live && this.blind ? html`<div class="blind">
        <p>Drawn from the page: only the paint tab shows it.</p>
        <button class="btn on" @click=${() => emit(this, 'open-tab', 'paint')}>${icons.pencil}Paint</button>
      </div>` : nothing}
      ${this.loading ? html`<p class="note">loading the display's mirror...</p>` : nothing}
      ${this.failed ? html`<p class="note">${this.failed}</p>` : nothing}
    </div>`;
  }

  static styles = [theme, css`
    :host { display: block; }
    .screen { position: relative; display: flex; justify-content: center; }
    canvas { display: block; width: 100%; height: auto; image-rendering: pixelated; background: #000;
      border: 4px solid #0b0c12; }
    .text { background: #0b0c12; border: 4px solid #0b0c12; min-height: 140px; align-items: center; }
    .big { display: grid; grid-template-columns: auto auto; gap: 6px 14px; align-items: baseline; padding: 20px;
      color: #f4f1e8; }
    .label { font-size: 11px; color: #9aa0b8; text-transform: uppercase; text-align: right; }
    .value { font-size: 22px; color: #f8b800; text-shadow: 3px 3px 0 #000; }
    .off { grid-column: 1 / -1; color: #f85858; text-align: center; text-transform: uppercase; }
    .blind { position: absolute; inset: 4px; display: flex; flex-direction: column; align-items: center;
      justify-content: center; gap: 12px; background: #0b0c12e0; color: #f4f1e8; text-align: center; padding: 12px; }
    .blind p { margin: 0; font-weight: 400; }
    .note { position: absolute; bottom: 8px; left: 0; right: 0; margin: 0; text-align: center; font-size: 11px;
      font-weight: 400; color: #9aa0b8; }
  `];
}

customElements.define('zs-home-screen', HomeScreen);
