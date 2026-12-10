/* The home tab (mockup H3 of PLAN-WEB): the display live, four quick buttons (power, brightness, mode, effect), then
   sections that fold: modes, effects, brightness and power, notification, device. Everything through the home
   feature of the channel (home/client.ts): the same on every display, with or without ESPHome's interface. */
import { LitElement, css, html, nothing } from 'lit';

import { displayFields, Field } from '../../../../common/display-state.js';
import type { Channel } from '../../channel';
import { HomeClient } from '../../home/client';
import { DeviceStore } from '../../paint/stores';
import { icons, type IconName } from '../../icons';
import { theme } from '../../style';
import './home-icons';
import './home-screen';

const MODE_ICONS: Record<string, IconName> = { clock: 'clock', weather: 'weather', effects: 'effects', paint: 'pencil',
  tiles: 'list' };
const BRIGHTNESS_STEP = 10;
const OPEN_KEY = 'zilloscope-home-open';  // the sections left open, kept in the browser

export class HomeView extends LitElement {
  static properties = {
    channel: { attribute: false },
    open: { state: true },
    draft: { state: true },
  };

  declare channel: Channel;
  declare open: Set<string>;
  declare draft: { text: string; type: number };
  private client?: HomeClient;
  /* The display's storage feature, when it has one: the icons it keeps (home-icons.ts, and the mirror's) */
  private store?: DeviceStore;
  private stop?: () => void;
  private brightnessTimer = 0;
  private pendingBrightness: number | null = null;

  constructor() {
    super();
    this.draft = { text: '', type: 0 };
    let open: string[] = ['modes'];
    try {
      open = JSON.parse(localStorage.getItem(OPEN_KEY) ?? '["modes"]') as string[];
    } catch { /* the default */ }
    this.open = new Set(open);
  }

  connectedCallback(): void {
    super.connectedCallback();
    this.client ??= new HomeClient(this.channel);
    if (!this.store && this.channel.info.features.includes('storage'))
      this.store = new DeviceStore(this.channel, this.channel.info.width, this.channel.info.height);
    this.stop = this.client.onChange(() => this.requestUpdate());
  }

  disconnectedCallback(): void {
    super.disconnectedCallback();
    this.stop?.();
  }

  private toggle(section: string, event: Event): void {
    const open = (event.currentTarget as HTMLDetailsElement).open;
    const sections = new Set(this.open);
    if (open) sections.add(section);
    else sections.delete(section);
    this.open = sections;
    localStorage.setItem(OPEN_KEY, JSON.stringify([...sections]));
  }

  /* The slider sends at most every 150 ms, then its last value */
  private setBrightness(percent: number): void {
    this.pendingBrightness = percent;
    if (this.brightnessTimer) return;
    this.client!.brightness(percent);
    this.pendingBrightness = null;
    this.brightnessTimer = window.setTimeout(() => {
      this.brightnessTimer = 0;
      if (this.pendingBrightness !== null) this.setBrightness(this.pendingBrightness);
    }, 150);
  }

  private notify(): void {
    if (!this.draft.text.trim()) return;
    this.client!.call('notify', { type: this.draft.type, content: this.draft.text.trim() });
    this.draft = { ...this.draft, text: '' };
  }

  private section(id: string, icon: IconName, title: string, body: unknown) {
    return html`<details class="panel section" ?open=${this.open.has(id)} @toggle=${(e: Event) => this.toggle(id, e)}>
      <summary>${icons[icon]}<span>${title}</span></summary><div class="body">${body}</div></details>`;
  }

  render() {
    const client = this.client!;
    const info = client.info, state = client.state;
    if (!info || !state) return html`<p class="wait">waiting for the display...</p>`;
    const modeType = info.modes.find((m) => m.name === state.mode)?.type ?? '';
    const effectsMode = info.modes.find((m) => m.type === 'effects');
    // The controller keeps the last effect outside the effects mode: shown only in it
    const effect = modeType === 'effects' ? state.effect : 'none';
    const brightness = state.brightness;
    return html`<div class="home">
      <section class="panel display">
        <span class="title">Display</span>
        <zs-home-screen .client=${client} .storage=${this.store?.asker()} .channel=${this.store ? this.channel : undefined}></zs-home-screen>
      </section>

      <div class="quick">
        <button class=${state.on ? 'btn quick-btn on' : 'btn quick-btn'} title=${state.on ? 'Turn off' : 'Turn on'}
          @click=${() => client.power(!state.on)}>${icons.power}<span>${state.on ? 'on' : 'off'}</span></button>
        <button class="btn quick-btn" title="Brightness: a step up, to 0 after 100"
          @click=${() => this.setBrightness(brightness >= 100 ? 0 : Math.min(100, brightness + BRIGHTNESS_STEP))}>
          ${icons.bulb}<span>${brightness} %</span></button>
        <button class="btn quick-btn" title="Next mode" @click=${() => client.call('mode_next')}>
          ${icons[MODE_ICONS[modeType] ?? 'mode']}<span>${state.mode}</span></button>
        <button class="btn quick-btn" title=${effectsMode ? 'Next effect' : 'No effects mode'} ?disabled=${!effectsMode}
          @click=${() => client.call('next_effect')}>${icons.effects}<span>${effect === 'none' ? '-' : effect}</span></button>
      </div>

      ${this.section('modes', 'mode', 'Modes', html`<div class="modes">
        ${info.modes.map((m) => html`<button class=${m.name === state.mode ? 'btn tile on' : 'btn tile'}
          @click=${() => client.call('mode', { name: m.name })}>${icons[MODE_ICONS[m.type] ?? 'mode']}<span>${m.name}</span></button>`)}
      </div>`)}

      ${info.effects.length ? this.section('effects', 'effects', 'Effects', html`<div class="chips">
        ${info.effects.map((name) => html`<button class=${name === effect ? 'btn chip on' : 'btn chip'}
          @click=${() => client.call('start_effect', { name })}>${name}</button>`)}
        ${effect !== 'none' ? html`<button class="btn chip" @click=${() => client.call('stop_effect')}>${icons.stop}stop</button>` : nothing}
      </div>`) : nothing}

      ${this.section('power', 'bulb', 'Brightness and power', html`
        <div class="row"><span class="grow">Display</span>
          <button class=${state.on ? 'switch on' : 'switch'} role="switch" aria-checked=${state.on} aria-label="Display"
            @click=${() => client.power(!state.on)}></button></div>
        <div class="row"><input type="range" min="0" max="100" .value=${String(brightness)} aria-label="Brightness"
          @input=${(e: Event) => this.setBrightness(Number((e.target as HTMLInputElement).value))}>
          <span class="value">${brightness} %</span></div>`)}

      ${this.section('notify', 'message', 'Notification', html`
        <div class="row">
          <select class="field" aria-label="Type" .value=${String(this.draft.type)}
            @change=${(e: Event) => (this.draft = { ...this.draft, type: Number((e.target as HTMLSelectElement).value) })}>
            ${info.notification_types.map((t) => html`<option value=${t.value} ?selected=${t.value === this.draft.type}>${t.name}</option>`)}
          </select></div>
        <div class="row"><input class="field" placeholder="text to show" .value=${this.draft.text} maxlength="200"
          @input=${(e: Event) => (this.draft = { ...this.draft, text: (e.target as HTMLInputElement).value })}
          @keydown=${(e: KeyboardEvent) => { if (e.key === 'Enter') this.notify(); }}>
          <button class="btn on" ?disabled=${!this.draft.text.trim()} @click=${this.notify}>Send</button></div>
        ${state.text ? html`<p class="shown">shown: ${state.text}</p>` : nothing}`)}

      ${this.store ? this.section('icons', 'list', 'Icons', html`<zs-home-icons .store=${this.store}></zs-home-icons>`)
        : nothing}

      ${this.section('device', 'chip', 'Device', html`<dl class="facts">
        <dt>name</dt><dd>${this.channel.info.name}</dd>
        <dt>project</dt><dd>${info.project}</dd>
        <dt>size</dt><dd>${this.channel.info.width} × ${this.channel.info.height}</dd>
        <dt>fingerprint</dt><dd>${displayFields(state.display)?.[Field.FINGERPRINT] ?? '?'}</dd>
        <dt>link</dt><dd>${this.channel.state}${this.channel.ping !== null ? `, ${this.channel.ping.toFixed(0)} ms` : ''}</dd>
        <dt>live view</dt><dd>${info.mirror ? 'yes (mirror)' : 'no (zilloscope_web mirror: true)'}</dd>
      </dl>`)}
    </div>`;
  }

  static styles = [theme, css`
    :host { display: block; height: 100%; overflow: auto; }
    .wait { padding: 24px; color: var(--dim); font-weight: 400; }
    .home { max-width: 560px; margin: 0 auto; padding: 26px 16px 30px; display: grid; gap: 22px; }
    .display { padding: 18px 12px 12px; }

    .quick { display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 8px; }
    .quick-btn { flex-direction: column; gap: 3px; padding: 8px 4px; font-size: 11px; min-width: 0; }
    .quick-btn span { max-width: 100%; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }

    .section { padding: 0; }
    .section > summary { list-style: none; cursor: pointer; padding: 12px 14px; display: flex; align-items: center;
      gap: 10px; text-transform: uppercase; }
    .section > summary::-webkit-details-marker { display: none; }
    .section > summary::after { content: '+'; margin-left: auto; color: var(--accent); }
    .section[open] > summary::after { content: '-'; }
    .section > summary svg { width: 20px; height: 20px; color: var(--accent); }
    .body { padding: 0 14px 14px; }

    .modes { display: grid; grid-template-columns: repeat(auto-fill, minmax(86px, 1fr)); gap: 6px; }
    .tile { flex-direction: column; gap: 6px; padding: 10px 4px; font-size: 11px; min-width: 0; }
    .tile svg { width: 28px; height: 28px; }
    .tile span { max-width: 100%; overflow: hidden; text-overflow: ellipsis; }
    .chips { display: flex; flex-wrap: wrap; gap: 6px; }
    .chip { font-size: 11px; padding: 3px 8px; text-transform: none; }
    .chip svg { width: 14px; height: 14px; }

    .row { display: flex; align-items: center; gap: 10px; }
    .row + .row { margin-top: 12px; }
    .grow { flex: 1; }
    .value { min-width: 52px; text-align: right; }
    input[type=range] { flex: 1; accent-color: var(--on); }
    .field { flex: 1; width: 100%; background: var(--field); border: 3px solid var(--dark); padding: 6px 8px;
      font-weight: 400; color: var(--ink); }
    .shown { margin: 10px 0 0; color: var(--dim); font-weight: 400; font-size: 12px; }
    .switch { position: relative; width: 58px; height: 28px; border: 3px solid var(--dark); background: var(--field);
      cursor: pointer; padding: 0; flex: none; }
    .switch::after { content: ''; position: absolute; top: 2px; left: 2px; width: 20px; height: 18px;
      background: var(--button); box-shadow: var(--bevel); }
    .switch.on { background: var(--on); }
    .switch.on::after { left: 30px; }

    dl.facts { display: grid; grid-template-columns: auto 1fr; gap: 6px 14px; margin: 0; }
    dt { color: var(--dim); font-size: 11px; text-transform: uppercase; }
    dd { margin: 0; text-align: right; font-weight: 400; overflow-wrap: anywhere; }
  `];
}

customElements.define('zs-home', HomeView);
