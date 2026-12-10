/* Control panel: the same services as Home Assistant, the simulated Home Assistant inputs, and display options. */
import type { ClockShift, Description, PageMessage, Status } from '../shared/messages.js';
import { LED_PRESETS, type LedDisplay, type LedLook } from '../../common/display.js';
import { el } from '../../common/dom.js';
import { NOTIFICATION_TYPES } from '../../common/notification-types.js';
import { buildLab } from '../../common/lab.js';
import { buildExtensions } from './extensions.js';

const CONDITIONS = ['sunny', 'clear-night', 'partlycloudy', 'cloudy', 'rainy', 'pouring', 'snowy', 'snowy-rainy',
  'hail', 'lightning', 'lightning-rainy', 'fog', 'windy', 'windy-variant', 'exceptional'];


function card(title: string, ...rows: HTMLElement[]): HTMLElement {
  return el('div', { className: 'card' }, el('h2', {}, title), ...rows);
}

/* Tests of what only a mirror or a real device shows: the offline screen (the mirror's, as a card when the device
   is unavailable) */
export interface PanelTests {
  setOffline(on: boolean): void;
  /* Stream mode: the frames relayed by the server hidden, as a card without relay (the stream_remote screen) */
  setHideRelay(on: boolean): void;
}

/* The weather mode's numbers: a number field; any other input is a text (tiles: states, timestamps) */
const NUMBER_FIELDS = new Set(['temperature', 'low', 'high']);

export function buildPanel(root: HTMLElement, description: Description, inputs: Record<string, string>,
                           send: (message: PageMessage) => void, display: LedDisplay, tests: PanelTests) {
  const service = (name: string, args: Record<string, string> = {}) => send({ t: 'service', name, args });
  const button = (label: string, onclick: () => void) => el('button', { textContent: label, onclick });

  const modeButtons = new Map<string, HTMLButtonElement>();
  const modeRow = el('div', { className: 'row' });
  for (const mode of description.modes) {
    const b = button(mode, () => service('mode', { name: mode }));
    modeButtons.set(mode, b);
    modeRow.append(b);
  }
  const streamButton = button('stream', () => service('start_stream'));
  const modes = card('Modes', modeRow,
    el('div', { className: 'row' }, button('◄ prev', () => service('mode_prev')), button('next ►', () => service('mode_next'))),
    el('div', { className: 'row' }, streamButton, button('stop stream', () => service('stop_stream'))));

  const effectButtons = new Map<string, HTMLButtonElement>();
  const effectRow = el('div', { className: 'row' });
  for (const effect of description.effects) {
    const b = button(effect, () => service('start_effect', { name: effect }));
    effectButtons.set(effect, b);
    effectRow.append(b);
  }
  const effects = card('Effects', effectRow, el('div', { className: 'row' },
    button('◄ prev', () => service('previous_effect')), button('next ►', () => service('next_effect')),
    button('stop', () => service('stop_effect'))));

  const type = el('select', {}, ...NOTIFICATION_TYPES
    .map(([value, , label]) => el('option', { value, textContent: label })));
  const content = el('input', { type: 'text', value: 'HELLO FROM HOME ASSISTANT' });
  const timeout = el('input', { type: 'number', value: '0', min: '0', title: 'timeout in s, 0 = one pass' });
  const notify = card('Notification',
    el('div', { className: 'row' }, type, content),
    el('div', { className: 'row' }, el('label', {}, 'timeout s', timeout), button('send', () => {
      const seconds = Number(timeout.value) || 0;
      service(seconds > 0 ? 'notify_timed' : 'notify',
        { type: type.value, content: content.value, ...(seconds > 0 ? { timeout: String(seconds) } : {}) });
    })));

  // Home Assistant values the modes read (description.inputs, "<mode>.<field>", the field itself dotted for the tiles
  // mode: "<mode>.i0.r0"): one card per mode, a list of conditions for a "condition" field, a number for the weather's
  // temperatures, a text otherwise (a state, a timestamp, a number).
  const input = (key: string, value: string) => send({ t: 'input', key, value });
  const fields = new Map<string, HTMLInputElement | HTMLSelectElement>();
  const inputCards: HTMLElement[] = [];
  const byMode = new Map<string, string[]>();
  for (const key of description.inputs) {
    const mode = key.slice(0, key.indexOf('.'));
    byMode.set(mode, [...(byMode.get(mode) ?? []), key]);
  }
  for (const [mode, keys] of byMode) {
    const row = el('div', { className: 'row' });
    for (const key of keys) {
      const field = key.slice(key.indexOf('.') + 1);
      const changed = (e: Event) => input(key, (e.target as HTMLInputElement | HTMLSelectElement).value);
      const control: HTMLInputElement | HTMLSelectElement = field === 'condition'
        ? el('select', { onchange: changed }, ...CONDITIONS.map((c) => el('option', { value: c, textContent: c })))
        : NUMBER_FIELDS.has(field)
          ? el('input', { type: 'number', step: '0.5', onchange: changed })
          : el('input', { type: 'text', size: 12, onchange: changed });
      control.value = inputs[key] ?? '';
      fields.set(key, control);
      row.append(el('label', {}, field, control));
    }
    inputCards.push(card(`Home Assistant: ${mode}`, row));
  }

  // As Home Assistant's Brightness number and Display switch: the panels change, not this page (black when off).
  const brightness = el('input', { type: 'range', min: '0', max: '100', value: '100' });
  brightness.oninput = () => send({ t: 'brightness', value: Number(brightness.value) });
  const percent = el('span', { textContent: '100 %' });
  const power = el('input', { type: 'checkbox', checked: true, onchange: () => send({ t: 'display', on: power.checked }) });
  const raw = el('input', { type: 'checkbox', onchange: () => { display.raw = raw.checked; } });
  const device = card('Device',
    el('div', { className: 'row' }, el('label', {}, power, 'display on'),
      el('label', {}, 'brightness', brightness, percent)),
    el('div', { className: 'row' }, el('label', {}, raw, 'raw pixels')));

  // Tests: an OTA played by the simulated device (its frames shown meanwhile), the mirror's offline screen.
  const offline = el('input', { type: 'checkbox', onchange: () => tests.setOffline(offline.checked) });
  const hideRelay = el('input', { type: 'checkbox', onchange: () => tests.setHideRelay(hideRelay.checked) });
  const testCard = card('Tests',
    el('div', { className: 'row' }, button('restart', () => send({ t: 'restart' })),
      button('restart without time (10 s)', () => send({ t: 'restart', no_time_ms: 10000 }))),
    el('div', { className: 'row' }, button('OTA ok', () => send({ t: 'ota', outcome: 'success' })),
      button('OTA error', () => send({ t: 'ota', outcome: 'error' }))),
    el('div', { className: 'row' }, el('label', {}, offline, 'offline (as a card sees an unavailable device)')),
    el('div', { className: 'row' }, el('label', {}, hideRelay, 'hide the relayed frames (stream: as a card without relay)')));
  const labCard = description.catalog ? [buildLab(description.catalog, send)] : [];

  // Capabilities the YAML enables (components/zilloscope/capabilities.h): present or not, as their binding would say
  // on the device; sd is the memory card, in or out (the display's "sd" volume of images).
  const capabilityBoxes = new Map<string, HTMLInputElement>();
  // What the light capability senses: lux on a logarithmic slider, 0 to 10 000 (the automatic brightness's curve)
  const luxSlider = el('input', { type: 'range', min: '0', max: '4', step: '0.02', value: '2' });
  const luxValue = el('span', {});
  const luxOf = () => Math.round(10 ** Number(luxSlider.value) - 1);
  const showLux = () => { luxValue.textContent = `${luxOf()} lx`; };
  luxSlider.oninput = () => { showLux(); send({ t: 'sensed', values: { lux: luxOf() } }); };
  showLux();
  // What the presence capability senses: someone there or not (its rule darkens the display after a while without)
  const someone = el('input', { type: 'checkbox', checked: true,
    onchange: () => send({ t: 'sensed', values: { presence: someone.checked } }) });
  // What the motion capability senses, and taps on the frame. The display's attitude in two angles: its roll (turned
  // clockwise as the viewer sees it, its right side down) and its lean (back from upright, 90 lying face up); the
  // reading is an accelerometer's along the display's axes (capabilities.h, Sensed): (0, 1, 0) upright.
  const roll = el('input', { type: 'range', min: '-90', max: '90', step: '1', value: '0' });
  const lean = el('input', { type: 'range', min: '0', max: '90', step: '1', value: '0' });
  const attitude = el('span', {});
  let taps = 0;
  const acceleration = (): [number, number, number] => {
    const r = Number(roll.value) * Math.PI / 180, l = Number(lean.value) * Math.PI / 180;
    return [-Math.sin(r) * Math.cos(l), Math.cos(r) * Math.cos(l), Math.sin(l)];
  };
  const showAttitude = () => { attitude.textContent = `${roll.value}° ${lean.value}°`; };
  roll.oninput = lean.oninput = () => { showAttitude(); send({ t: 'sensed', values: { acceleration: acceleration() } }); };
  showAttitude();
  const tap = el('button', { textContent: 'tap', title: 'a tap on the frame',
    onclick: () => send({ t: 'sensed', values: { taps: ++taps } }) });
  // What the mic capability senses: the microphone's level in dBFS, -80 (silence) to 0 (the loudest)
  const soundSlider = el('input', { type: 'range', min: '-80', max: '0', step: '1', value: '-50' });
  const soundValue = el('span', {});
  const showSound = () => { soundValue.textContent = `${soundSlider.value} dBFS`; };
  soundSlider.oninput = () => { showSound(); send({ t: 'sensed', values: { sound_level: Number(soundSlider.value) } }); };
  showSound();
  const capabilityCard = description.capabilities?.length ? [card('Capabilities',
    el('div', { className: 'row' }, ...description.capabilities.map((name) => {
      const box = el('input', { type: 'checkbox',
        onchange: () => {
          if (name === 'light' && box.checked) send({ t: 'sensed', values: { lux: luxOf() } });
          if (name === 'presence' && box.checked) send({ t: 'sensed', values: { presence: someone.checked } });
          if (name === 'motion' && box.checked) send({ t: 'sensed', values: { acceleration: acceleration() } });
          if (name === 'mic' && box.checked) send({ t: 'sensed', values: { sound_level: Number(soundSlider.value) } });
          send({ t: 'capability', name, present: box.checked });
        } });
      capabilityBoxes.set(name, box);
      return el('label', { title: `the ${name} capability present` }, box, name === 'sd' ? 'SD card in' : name);
    })),
    ...(description.capabilities.includes('light')
      ? [el('div', { className: 'row' }, el('label', { title: 'the illuminance the light capability senses' },
        'light', luxSlider, luxValue))] : []),
    ...(description.capabilities.includes('motion')
      ? [el('div', { className: 'row' }, el('label', { title: 'the display turned clockwise, its right side down' },
        'roll', roll), el('label', { title: 'the display leaning back from upright (90: lying face up)' }, 'lean', lean),
        attitude, tap)] : []),
    ...(description.capabilities.includes('mic')
      ? [el('div', { className: 'row' }, el('label', { title: 'the level the mic capability senses' },
        'sound level', soundSlider, soundValue))] : []),
    ...(description.capabilities.includes('presence')
      ? [el('div', { className: 'row' }, el('label', { title: 'what the presence capability senses' },
        someone, 'someone there'))] : []))] : [];

  // LED look of this page only: try it here, then write it in <project>.simulator.json ("led").
  const look = display.currentLook;
  const preset = el('select', {}, el('option', { value: '', textContent: 'custom' }),
    ...Object.keys(LED_PRESETS).map((name) => el('option', { value: name, textContent: name })));
  const shape = el('select', {}, el('option', { value: 'square', textContent: 'square' }),
    el('option', { value: 'round', textContent: 'round' }));
  const slider = (min: number, max: number) => el('input', { type: 'range', min: String(min), max: String(max), step: '0.01' });
  const size = slider(0.3, 1), glow = slider(0, 1), smoke = slider(0, 1);
  const surface = el('input', { type: 'color' }), grid = el('input', { type: 'color' });
  const json = el('code', { className: 'look' });
  const show = (current: LedLook) => {
    shape.value = current.shape;
    size.value = String(current.size);
    glow.value = String(current.glow);
    smoke.value = String(current.smoke);
    surface.value = current.surface;
    grid.value = current.grid;
    const match = Object.entries(LED_PRESETS).find(([, p]) => JSON.stringify(p) === JSON.stringify(current));
    preset.value = match ? match[0] : '';
    json.textContent = `"led": ${JSON.stringify(match ? { preset: match[0] } : current)}`;
  };
  const change = () => {
    display.setLook({ shape: shape.value as LedLook['shape'], size: Number(size.value), glow: Number(glow.value),
      smoke: Number(smoke.value), surface: surface.value, grid: grid.value });
    show(display.currentLook);
  };
  for (const input of [shape, size, glow, smoke, surface, grid]) input.oninput = change;
  preset.onchange = () => {
    if (preset.value) display.setLook({ preset: preset.value });
    show(display.currentLook);
  };
  show(look);
  const leds = card('LED look',
    el('div', { className: 'row' }, el('label', {}, 'preset', preset), el('label', {}, 'shape', shape),
      el('label', {}, 'size', size)),
    el('div', { className: 'row' }, el('label', {}, 'glow', glow), el('label', {}, 'smoke', smoke)),
    el('div', { className: 'row' }, el('label', {}, 'unlit cell', surface), el('label', {}, 'grid', grid)),
    el('div', { className: 'row' }, json));

  const logList = el('ol', { className: 'log' });
  const log = card('Native API log', logList);
  log.classList.add('wide');

  // The extensions' entities (extension.h): their values, the settings and the writable ones set from here
  const extensions = buildExtensions(description.extension_entities ?? [], send);
  // The setup assistants (components/zilloscope/setup.h) are led from the display's own page, its Setup tab: a link
  // there, in the Capabilities card (else the Extensions card, else a card of its own), once the status names some.
  const setupLink = el('a', { textContent: 'setup assistants: the display page\'s Setup tab', target: '_blank' });
  const setupRow = el('div', { className: 'row' }, setupLink);
  setupRow.hidden = true;
  const setupCard = capabilityCard[0] ?? extensions.card;
  if (setupCard) setupCard.append(setupRow);

  const ownSetupCard = setupCard ? undefined : card('Setup', setupRow);
  if (ownSetupCard) ownSetupCard.hidden = true;
  root.replaceChildren(modes, effects, notify, ...inputCards, device, ...capabilityCard,
                       ...(extensions.card ? [extensions.card] : []), ...(ownSetupCard ? [ownSetupCard] : []), testCard, ...labCard, leds, log);

  return {
    update(status: Status) {
      for (const [mode, b] of modeButtons) b.classList.toggle('active', mode === status.mode);
      streamButton.classList.toggle('active', status.mode === 'stream');
      for (const [effect, b] of effectButtons) b.classList.toggle('active', effect === status.effect);
      display.setBrightness(status.brightness);
      if (document.activeElement !== brightness) brightness.value = String(status.brightness_percent);
      percent.textContent = `${status.brightness_percent} %`;
      power.checked = status.display_on;
      for (const [name, box] of capabilityBoxes) box.checked = status.capabilities?.includes(name) ?? false;
      extensions.update(status.extension_values);
      const assistants = Object.entries(status.setup?.states ?? {});
      setupRow.hidden = !assistants.length || !status.web_port;
      if (ownSetupCard) ownSetupCard.hidden = setupRow.hidden;
      if (!setupRow.hidden) {
        setupLink.href = `http://${location.hostname}:${status.web_port}/#setup`;
        setupLink.textContent = `setup assistants (${assistants.map(([name, where]) => `${name}: ${where}`).join(', ')})` +
          `: the display page's Setup tab`;
      }
    },
    /* A line of the ESPHome native API, newest first */
    log(line: string) {
      const time = new Date().toLocaleTimeString('fr-FR');
      const item = el('li', {}, el('span', { className: 'time' }, time), line);
      if (line.startsWith('ha:')) item.classList.add('from-ha');
      else if (line.includes('service')) item.classList.add('service');
      logList.prepend(item);
      while (logList.children.length > 14) logList.lastChild?.remove();
    },
    /* The time shown by the device (test bench) */
    setClock(clock: ClockShift) {
      for (const lab of labCard) lab.setClock(clock);
    },
    /* A Home Assistant state received by the device: shown in its mode's card */
    setInput(key: string, value: string) {
      const field = fields.get(key);
      if (field && document.activeElement !== field) field.value = value;
    },
  };
}
