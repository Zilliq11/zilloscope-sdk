/* The home tab's icons (decision 29 of the tiles mode): the icons the display keeps for its tiles mode (sources
   storage and sd: components/zilloscope_web/storage_icons.h), listed, sent, deleted. A GIF or a PNG is sent as it is
   (the display decodes it where it shows it, at its view's size), under the name the YAML gives the icon (file:, or
   the icon's own name); one sent again under its name replaces the one shown, at once. */
import { LitElement, css, html, nothing } from 'lit';

import { iconNameOf, type KeptIcon } from '../../../../common/kept-icons.js';
import { icons } from '../../icons';
import type { DeviceStore } from '../../paint/stores';
import { volumeLabel } from '../../paint/stores';
import { theme } from '../../style';

const MAX_FILE = 60000;  // storage_feature.h kMaxIconFile

export class HomeIcons extends LitElement {
  static properties = {
    store: { attribute: false },
    list: { state: true },
    file: { state: true },
    name: { state: true },
    volume: { state: true },
    status: { state: true },
    busy: { state: true },
  };

  declare store: DeviceStore;
  declare list: KeptIcon[] | null;
  declare file: File | null;
  declare name: string;
  declare volume: string;
  declare status: string;
  declare busy: boolean;

  constructor() {
    super();
    this.list = null;
    this.file = null;
    this.name = '';
    this.volume = '';
    this.status = '';
    this.busy = false;
  }

  connectedCallback(): void {
    super.connectedCallback();
    void this.refresh();
  }

  private async refresh(): Promise<void> {
    try {
      this.list = await this.store.icons();
    } catch (e) {
      this.status = String(e instanceof Error ? e.message : e);
    }
  }

  private async send(): Promise<void> {
    const file = this.file, name = this.name;
    if (!file || !/^[a-z0-9_]{1,64}$/.test(name)) return;
    if (file.size > MAX_FILE) {
      this.status = `${file.name}: ${Math.round(file.size / 1000)} KB, the display keeps ${MAX_FILE / 1000} KB at most`;
      return;
    }
    this.busy = true;
    this.status = `sending ${name}...`;
    try {
      await this.store.saveIcon(name, new Uint8Array(await file.arrayBuffer()), this.volume);
      this.status = `${name}: sent`;
      this.file = null;
      this.clearFile();
    } catch (e) {
      this.status = `${name}: ${e instanceof Error ? e.message : e}`;
    } finally {
      this.busy = false;
      await this.refresh();
    }
  }

  private clearFile(): void {
    const input = this.renderRoot.querySelector('input[type=file]') as HTMLInputElement | null;
    if (input) input.value = '';
  }

  private async deleteIcon(icon: KeptIcon): Promise<void> {
    this.busy = true;
    try {
      await this.store.removeIcon(icon);
      this.status = `${icon.name}: deleted`;
    } catch (e) {
      this.status = `${icon.name}: ${e instanceof Error ? e.message : e}`;
    } finally {
      this.busy = false;
      await this.refresh();
    }
  }

  private picked(event: Event): void {
    const file = (event.target as HTMLInputElement).files?.[0] ?? null;
    this.file = file;
    if (file && !this.name) this.name = iconNameOf(file.name);
  }

  render() {
    const volumes = this.store.volumes;
    const valid = /^[a-z0-9_]{1,64}$/.test(this.name);
    return html`
      <p class="note">The tiles mode's icons kept on the display (an icon's <code>source: storage</code> or
        <code>sd</code>): a GIF or a PNG, shown at the view's size.</p>
      ${this.list === null ? html`<p class="note">reading...</p>` : this.list.length === 0
        ? html`<p class="note">none yet</p>`
        : html`<ul class="icons">${this.list.map((icon) => html`<li>
            <span class="grow">${icon.name}</span>
            ${volumes.length > 1 ? html`<span class="dim">${volumeLabel(icon.volume)}</span>` : nothing}
            <span class="dim">${(icon.length / 1000).toFixed(1)} KB</span>
            <button class="btn icon" title="Delete" ?disabled=${this.busy} @click=${() => this.deleteIcon(icon)}>${icons.trash}</button>
          </li>`)}</ul>`}
      <div class="row"><input type="file" accept="image/gif,image/png" aria-label="Icon file" @change=${this.picked}></div>
      <div class="row">
        <input class="field" placeholder="name (my_logo)" aria-label="Icon name" .value=${this.name} maxlength="64"
          @input=${(e: Event) => (this.name = (e.target as HTMLInputElement).value.trim())}>
        ${volumes.length > 1 ? html`<select class="field small" aria-label="Volume" .value=${this.volume}
          @change=${(e: Event) => (this.volume = (e.target as HTMLSelectElement).value)}>
          <option value="">default</option>
          ${volumes.map((v) => html`<option value=${v.name}>${volumeLabel(v.name)}</option>`)}
        </select>` : nothing}
        <button class="btn on" ?disabled=${this.busy || !this.file || !valid} @click=${this.send}>Send</button>
      </div>
      ${this.name && !valid ? html`<p class="note">a name of a-z, 0-9 and _</p>` : nothing}
      ${this.status ? html`<p class="note">${this.status}</p>` : nothing}`;
  }

  static styles = [theme, css`
    :host { display: block; }
    .note { margin: 0 0 10px; color: var(--dim); font-weight: 400; font-size: 12px; }
    .icons { list-style: none; margin: 0 0 12px; padding: 0; display: grid; gap: 6px; }
    .icons li { display: flex; align-items: center; gap: 10px; font-weight: 400; }
    .grow { flex: 1; overflow-wrap: anywhere; }
    .dim { color: var(--dim); font-size: 12px; }
    .btn.icon { padding: 3px 6px; }
    .btn.icon svg { width: 16px; height: 16px; }
    .row { display: flex; align-items: center; gap: 10px; }
    .row + .row { margin-top: 10px; }
    .field { flex: 1; width: 100%; background: var(--field); border: 3px solid var(--dark); padding: 6px 8px;
      font-weight: 400; color: var(--ink); }
    .field.small { flex: 0 0 auto; width: auto; }
    input[type=file] { font: inherit; font-weight: 400; color: var(--ink); max-width: 100%; }
  `];
}

customElements.define('zs-home-icons', HomeIcons);
