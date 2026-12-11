/* Zilloscope web simulator: plays one display (project.ts) with its logic compiled to WebAssembly, serves the page
   through Vite, streams the frames over a WebSocket and serves the ESPHome native API to Home Assistant (port 6054).
   Run: npm run dev -- <project>. */
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createServer as createHttpServer } from 'node:http';
import { join } from 'node:path';

import { createServer as createViteServer } from 'vite';
import { WebSocket, WebSocketServer } from 'ws';
import { parse } from 'yaml';

import { clockShiftAt, NO_CLOCK_SHIFT, NO_SENSED, type ClockShift, type LabDefinition, type PageMessage,
  type Sensed, type ServerMessage, type Status } from '../shared/messages.js';
import { startApi } from './api.js';
import { startE131 } from './e131.js';
import { BuiltinSources } from './e131-source.js';
import { Firmware, ROOT } from './firmware.js';
import { startWeb } from './web.js';
import { deviceSettings, PROJECT, projectConfig, SERVED_FILES, simulatorSettings, startInputs, STATE_DIR,
  WEB_MODULE } from './project.js';
import { originCheck } from './access.js';
import { LiveCache, liveToText } from '../../common/live-cache.js';
import { fetchKeptIcon, keptIconPlace } from '../../common/kept-icons.js';
import { relativeToHomeAssistant } from '../../common/remote-icons.js';

const config = projectConfig();
const settings = simulatorSettings();
const PORT = Number(process.env.ZS_PORT ?? settings.port ?? 8770);
const FRAME_MS = 33;
const CLOCK_SHIFT_AHEAD_MS = 1500;  // a new time shown (test bench) takes effect that much later, on every mirror at once
const TIME_SYNC_DELAY_MS = 1500;  // without Home Assistant, the time is taken from the PC after this delay (the waiting screen shows the wait)

/* Brightness percentage and display power, kept across restarts as the device keeps them in flash */
const DISPLAY_FILE = join(STATE_DIR, 'display.json');
function storedDisplay(): Record<string, string> {
  try {
    const kept = JSON.parse(readFileSync(DISPLAY_FILE, 'utf8')) as { brightness_percent?: number; display_on?: boolean };
    const out: Record<string, string> = {};
    if (typeof kept.brightness_percent === 'number') out.brightness_percent = String(kept.brightness_percent);
    if (typeof kept.display_on === 'boolean') out.display_on = String(kept.display_on);
    return out;
  } catch {
    return {};
  }
}
let keptDisplay = '';
function keepDisplay(status: { brightness_percent: number; display_on: boolean }): void {
  const text = JSON.stringify({ brightness_percent: status.brightness_percent, display_on: status.display_on });
  if (text === keptDisplay) return;
  keptDisplay = text;
  mkdirSync(join(DISPLAY_FILE, '..'), { recursive: true });
  writeFileSync(DISPLAY_FILE, text + '\n');
}

/* The encryption key Home Assistant set, kept across restarts as the device keeps it in flash */
const KEY_FILE = join(STATE_DIR, 'api_key');
/* Read once, then kept with what the server writes: the status (every 250 ms) no longer reads the disk */
let keyKept = existsSync(KEY_FILE) ? readFileSync(KEY_FILE, 'utf8').trim() : '';
const storedKey = () => keyKept;

let inputs: Record<string, string> = {};
/* Capabilities the simulator brings (shared/messages.ts): their presence by name and their values, kept across
   restarts */
let capabilities: Record<string, boolean> = {};
let sensed: Sensed = NO_SENSED;
/* Test bench definitions, applied again after each restart (until lab_reset) */
let lab: LabDefinition[] = [];
/* Test bench: the time shown, shifted (kept across restarts until set back to the real time) */
let clock: ClockShift = NO_CLOCK_SHIFT;
/* Restart test: the time withheld until then (the waiting screen) */
let noTimeUntil = 0;
let firmware: Firmware;
let bootedAt = 0;
/* The live feature's messages for the page and the cards: what one that connects needs (common/live-cache.ts) */
const live = new LiveCache();

async function boot(): Promise<void> {
  firmware = await Firmware.load({ ...deviceSettings(config, settings), ...storedDisplay(), api_key: storedKey() });
  // Before the first step: the splash and the waiting screen take their definition at their start.
  for (const definition of lab) firmware.lab(definition);
  // A first step at once: the display state a page receives on (re)connection is then the splash's, at its step,
  // not the not-yet-started one (step 0).
  firmware.step(0, Date.now());
  live.clear();
  if (Object.keys(inputs).length === 0) inputs = startInputs(firmware.describe().inputs, settings);
  keptDisplay = '';
  for (const [key, value] of Object.entries(inputs)) firmware.input(key, value);
  for (const [name, present] of Object.entries(capabilities)) firmware.capability(name, present);
  firmware.sensed(sensed);
  bootedAt = Date.now();
}

await boot();

const API_PORT = Number(process.env.ZS_API_PORT ?? settings.api_port ?? 6054);
const api = await startApi(
  { port: API_PORT, host: '0.0.0.0', mdns: process.env.ZS_MDNS ? process.env.ZS_MDNS !== '0' : settings.mdns === true,
    name: deviceSettings(config, settings).name,
    log: (line) => console.log(line) },
  () => firmware,
);

/* The display's own web page (zilloscope_web), on its own port as on the device */
const WEB_PORT = Number(process.env.ZS_WEB_PORT ?? settings.web_port ?? PORT + 10);
if (config.web)
  startWeb({ port: WEB_PORT, name: deviceSettings(config, settings).friendly_name, width: config.width, height: config.height, features: [...config.web.features, ...(process.env.ZS_WEB_STORAGE ?? config.web.storage ? ['storage'] : [])],
    // The add-on's gallery: the YAML's, or another (ZS_GALLERY_URL, empty for none)
    gallery: process.env.ZS_GALLERY_URL ?? config.web.gallery ?? '',
    mirror: WEB_MODULE, log: (line) => console.log(line) }, () => firmware);

const httpServer = createHttpServer();
const vite = await createViteServer({
  root: join(ROOT, 'web/simulator'),
  server: { middlewareMode: true, hmr: { server: httpServer }, fs: SERVED_FILES },
  appType: 'spa',
  logLevel: 'warn',
});
/* The addresses of the icons the simulated device downloaded (remote_icons.h): the page's mirror fetches the same
   through /zilloscope/icon (a server of icons may refuse another origin: CORS); no other address */
const iconUrls = new Set<string>();
/* Home Assistant's address, for a picture it serves (a cover's relative entity_picture), as the device finds it:
   ZS_HA_URL, the simulator.json's homeassistant_url, else http://<the API client "Home Assistant"'s address>:8123 (in
   a container, the client's address is the container network's: give ZS_HA_URL) */
function homeAssistantUrl(): string | undefined {
  const given = process.env.ZS_HA_URL || settings.homeassistant_url;
  if (given) return given.replace(/\/$/, '');
  const host = api.homeAssistantHost();
  return host ? `http://${host}:8123` : undefined;
}
async function relayIcon(url: string, etag: string | undefined, res: import('node:http').ServerResponse): Promise<void> {
  try {
    if (relativeToHomeAssistant(url)) {
      const base = homeAssistantUrl();
      if (!base) {
        res.writeHead(503, { 'content-type': 'text/plain' }).end('Home Assistant not connected');
        return;
      }
      url = base + url;
    }
    const response = await fetch(url, etag ? { headers: { 'If-None-Match': etag } } : undefined);
    const headers: Record<string, string> = { 'cache-control': 'no-store' };
    const tag = response.headers.get('ETag');
    if (tag) headers.etag = tag;
    res.writeHead(response.status, headers).end(Buffer.from(await response.arrayBuffer()));
  } catch (error) {
    res.writeHead(502, { 'content-type': 'text/plain' }).end(String(error));
  }
}
/* The display's mirror module, at the path the Home Assistant card loads it from (/local/zilloscope/<project>.js) */
httpServer.on('request', (req, res) => {
  if (req.url?.split('?')[0] === `/zilloscope/${PROJECT}.js`) {
    res.writeHead(200, { 'content-type': 'text/javascript', 'cache-control': 'no-cache' });
    res.end(readFileSync(WEB_MODULE));
    return;
  }
  if (req.url?.split('?')[0] === '/zilloscope/icon') {
    const url = new URL(req.url, 'http://localhost').searchParams.get('url') ?? '';
    if (keptIconPlace(url)) {  // an icon the simulated device keeps: read from its storage, as the relay reads it
      const etag = req.headers['if-none-match'];
      void fetchKeptIcon(firmware.storageAsk(), url, (Array.isArray(etag) ? etag[0] : etag) ?? '').then((fetched) => {
        if (fetched.status === 'ok') res.writeHead(200, { etag: fetched.etag, 'cache-control': 'no-store' }).end(Buffer.from(fetched.bytes));
        else if (fetched.status === 'unchanged') res.writeHead(304).end();
        else res.writeHead(404, { 'content-type': 'text/plain' }).end(fetched.reason);
      });
      return;
    }
    if (!iconUrls.has(url)) {
      res.writeHead(403, { 'content-type': 'text/plain' }).end('not an icon of this display');
      return;
    }
    const etag = req.headers['if-none-match'];
    void relayIcon(url, Array.isArray(etag) ? etag[0] : etag, res);
    return;
  }
  vite.middlewares(req, res);
});

const wss = new WebSocketServer({ noServer: true });
/* /ws drives the simulator (restart, test bench, OTA, sources): only for its own page, Home Assistant's (the card's
   test bench) and the tools; a page of another site, which a browser would let open it, is refused */
const allowed = originCheck([...(process.env.ZS_SIM_ORIGINS ?? '').split(','), ...(settings.origins ?? [])]);
httpServer.on('upgrade', (req, socket, head) => {
  if (req.url !== '/ws') return;
  if (!allowed(req.headers.origin, req.headers.host)) {
    console.log(`/ws: origin ${req.headers.origin} refused (add it to "origins" in ${PROJECT}.simulator.json, ` +
      'or to ZS_SIM_ORIGINS in .env)');
    socket.end('HTTP/1.1 403 Forbidden\r\n\r\n');
    return;
  }
  wss.handleUpgrade(req, socket, head, (ws) => wss.emit('connection', ws, req));
});

function send(ws: WebSocket, message: ServerMessage): void {
  if (ws.readyState === WebSocket.OPEN) ws.send(JSON.stringify(message));
}

/* FNV-1a of a frame, as zsm_frame_hash() of the mirror */
function frameHash(frame: Uint8Array): number {
  let h = 2166136261;
  for (let i = 0; i < frame.length; i++) h = Math.imul(h ^ frame[i], 16777619) >>> 0;
  return h >>> 0;
}

/* Last lines of the native API log, replayed to a page that connects */
const logHistory: string[] = [];
function apiLog(line: string): void {
  console.log(line);
  logHistory.push(line);
  if (logHistory.length > 14) logHistory.shift();
  broadcast({ t: 'log', line });
}

function broadcast(message: ServerMessage | Uint8Array): void {
  for (const ws of wss.clients) {
    if (ws.readyState !== WebSocket.OPEN) continue;
    ws.send(message instanceof Uint8Array ? message : JSON.stringify(message));
  }
}

wss.on('connection', (ws) => {
  send(ws, describeMessage());
  for (const line of logHistory) send(ws, { t: 'log', line });
  for (const message of live.messages()) send(ws, { t: 'live', data: liveToText(message) });
  ws.on('message', async (data, isBinary) => {
    if (isBinary) return;
    let message: PageMessage;
    try {
      message = JSON.parse(String(data)) as PageMessage;
    } catch {
      return;
    }
    switch (message.t) {
      case 'service':
        if (!firmware.service(message.name, message.args)) console.warn(`service ${message.name} refused`);
        break;
      case 'input':
        inputs[message.key] = message.value;
        firmware.input(message.key, message.value);
        broadcast({ t: 'event', key: `input.${message.key}`, value: message.value });  // mirrors follow
        break;
      case 'brightness':
        firmware.brightness(Math.max(0, Math.min(100, Math.round(message.value))));
        break;
      case 'capability':  // the mirrors learn it from the display state
        if (firmware.capability(message.name, message.present)) capabilities[message.name] = message.present;
        else apiLog(`capability ${message.name}: unknown`);
        break;
      case 'sensed':
        sensed = { ...sensed, ...message.values };
        firmware.sensed(sensed);
        break;
      case 'display':
        firmware.setDisplayOn(message.on);
        break;
      case 'extension':
        if (!firmware.extensionControl(message.extension, message.key, message.value))
          apiLog(`extension ${message.extension}.${message.key}: unknown`);
        break;
      case 'setup': {
        const taken = message.op === 'begin' || message.op === 'reset' ? firmware.setup(message.op, message.extension)
          : message.op === 'command' ? firmware.setup('command', message.key, message.value)
          : firmware.setup(message.op);
        if (!taken)
          apiLog(`setup ${message.op}: refused`);
        break;
      }
      case 'restart':
        noTimeUntil = message.no_time_ms ? Date.now() + message.no_time_ms : 0;
        await restart();
        break;
      case 'lab': {
        const definition = message.definition;
        if (!firmware.lab(definition)) {
          apiLog(`lab: ${definition.kind} ${definition.name} (${definition.type}) refused`);
          break;
        }
        lab = [...lab.filter((d) => d.kind !== definition.kind || d.name !== definition.name), definition];
        broadcast({ t: 'lab', definition });
        apiLog(`lab: ${definition.kind} ${definition.name} = ${definition.type} ${JSON.stringify(definition.params)}`);
        if (definition.kind === 'effect') firmware.service('start_effect', { name: definition.name });
        else if (definition.kind === 'mode') firmware.service('mode', { name: definition.name });
        break;
      }
      case 'clock': {
        // From a step well ahead: the mirrors draw the past (250 ms on the page, 500 ms in a card), and this PC's WSL
        // clock, which numbers the device's steps, wanders by some hundreds of ms from the viewers' clock.
        const start = firmware.stepStart(Date.now());
        const from = start + Math.ceil(CLOCK_SHIFT_AHEAD_MS / firmware.stepMs) * firmware.stepMs;
        clock = { offset_ms: Math.round(message.offset_ms), from_ms: from, previous_ms: clockShiftAt(clock, start) };
        broadcast({ t: 'clock', clock });
        apiLog(clock.offset_ms ? `clock: shown ${new Date(from + clock.offset_ms).toLocaleString('fr-FR')}` : 'clock: real time');
        break;
      }
      case 'source':
        if (!sources.start(message.slot, message.pattern, message.priority, message.color))
          apiLog(`e131: built-in source ${message.slot}: ${message.pattern} refused`);
        break;
      case 'source_stop':
        sources.stop(message.slot);
        break;
      case 'lab_reset':
        lab = [];
        apiLog('lab: back to the YAML');
        await restart();
        break;
      case 'ota':
        if (ota) break;
        ota = { startedAt: performance.now(), outcome: message.outcome, endedAt: 0 };
        firmware.otaStart();
        apiLog(`ota: started (simulated, ${message.outcome})`);
        break;
    }
  });
});

function describeMessage(): ServerMessage {
  return { t: 'describe', description: { ...firmware.describe(), led: settings.led, catalog: config.catalog }, inputs,
           display: firmware.display(), lab, clock };
}

/* As the restart button and the device's reboot after an OTA: splash and waiting again. One after the other: two
   asked together (two pages, a button and an OTA) would run two boot() at once, each replacing the firmware. */
let restarting: Promise<void> = Promise.resolve();
function restart(): Promise<void> {
  restarting = restarting.catch(() => undefined).then(async () => {
    api.reset();
    await boot();
    broadcast(describeMessage());
  });
  return restarting;
}

/* A simulated OTA (page, Device card): the progress as the device smooths it, then the outcome shown, then a reboot
   (success) or the mode again (error). The device publishes nothing meanwhile: the pages get its frames, as in the
   stream mode. */
const OTA_MS = 8000;              // an upload of about 1 MB, as on the Zillo Devkit
const OTA_ERROR_AT = 0.6;         // an error stops it there
const OTA_REBOOT_MS = 1500;       // OK shown, then the reboot
const OTA_RESUME_MS = 3000;       // ERR shown, then back to the mode (zilloscope_esphome.cpp)
let ota: { startedAt: number; outcome: 'success' | 'error'; endedAt: number } | undefined;

async function otaTick(now: number): Promise<void> {
  if (!ota) return;
  if (ota.endedAt) {
    const success = ota.outcome === 'success';
    if (now - ota.endedAt < (success ? OTA_REBOOT_MS : OTA_RESUME_MS)) return;
    ota = undefined;
    if (success) {
      apiLog('ota: rebooting');
      await restart();
    } else {
      firmware.otaResume();
      apiLog('ota: back to the mode');
    }
    return;
  }
  const fraction = Math.min(1, (now - ota.startedAt) / OTA_MS);
  if (ota.outcome === 'error' && fraction >= OTA_ERROR_AT) {
    firmware.otaEnd(false);
    ota.endedAt = now;
    apiLog('ota: error');
  } else if (fraction >= 1) {
    firmware.otaProgress(1);
    firmware.otaEnd(true);
    ota.endedAt = now;
    apiLog('ota: done');
  } else {
    firmware.otaProgress(fraction);
  }
}

const e131 = startE131(() => firmware, apiLog, Number(process.env.ZS_E131_PORT ?? settings.e131_port ?? 5568));
/* Test bench: E1.31 sources of the simulator itself */
const sources = new BuiltinSources(() => firmware, e131, apiLog);
let e131Count = 0, e131Pps = 0;

let last = performance.now();
let frames = 0;
let fps = 0;
let fpsSince = last;
let statusAt = 0;

setInterval(() => {
  const now = performance.now();
  const dt = Math.max(1, Math.round(now - last));
  last = now;
  // One clock numbers the display steps and gives the time shown, as on the mirrors: the PC's (NTP). The time
  // counts as set once Home Assistant gave it, or after a short delay without it (the waiting screen shows the wait).
  const epochMs = Date.now();
  if (epochMs >= noTimeUntil && (firmware.haTime() || epochMs - bootedAt >= TIME_SYNC_DELAY_MS)) {
    const start = firmware.stepStart(epochMs);
    firmware.setTime(new Date(start + clockShiftAt(clock, start)));
  }
  void otaTick(now);
  firmware.step(dt, epochMs);
  firmware.serveIcons((request) => iconUrls.add(request.url), (line) => console.log(line), homeAssistantUrl);
  const key = firmware.apiTakeKey();
  if (key.startsWith('set:')) {
    mkdirSync(join(KEY_FILE, '..'), { recursive: true });
    writeFileSync(KEY_FILE, key.slice(4) + '\n', { mode: 0o600 });
    keyKept = key.slice(4).trim();
  } else if (key === 'clear:') {
    rmSync(KEY_FILE, { force: true });
    keyKept = '';
  }
  api.flush();
  for (const line of firmware.logs()) apiLog(line);
  frames++;
  if (now - fpsSince >= 1000) {
    fps = (frames * 1000) / (now - fpsSince);
    e131Pps = Math.round(((e131.packets - e131Count) * 1000) / (now - fpsSince));
    e131Count = e131.packets;
    frames = 0;
    fpsSince = now;
  }
  for (const [key, value] of firmware.events()) {
    if (key.startsWith('input.')) {
      inputs[key.slice(6)] = value;
      apiLog(`ha: ${key.slice(6)} = ${value}`);
    } else if (key === 'sound') {
      const [type, volume] = value.split('@');
      apiLog(`sound: ${type}${volume ? ` at ${volume} %` : ''} (the device plays its sound for it)`);
    }
    broadcast({ t: 'event', key, value });
  }
  const deviceStatus = firmware.status();
  keepDisplay(deviceStatus);
  // A live effect that saves its state: the mirrors follow it from the live feature's messages, as a card follows the
  // device through the add-on's relay (no frames)
  const liveMessages = firmware.livePending();
  if (!deviceStatus.live_followable) live.clear();
  for (const message of liveMessages) live.add(message);
  if (wss.clients.size === 0) return;
  for (const message of liveMessages) broadcast({ t: 'live', data: liveToText(message) });
  // Stream mode: the frames come from outside, the mirrors cannot compute them; they get them from here (relay).
  // The same for a mode they cannot draw (paint: its drawing comes from the display's web page), and a live effect
  // that does not save its state.
  const followed = deviceStatus.mirrorable || deviceStatus.live_followable;
  if (deviceStatus.mode === 'stream' || ota || !followed) broadcast(firmware.frame());
  if (now - statusAt >= 250) {
    statusAt = now;
    const status: Status = {
      ...deviceStatus, fps: Math.round(fps * 10) / 10, e131_pps: e131Pps,
      api_clients: firmware.apiClients(), api_encrypted: storedKey() !== '',
      step: firmware.stepIndex(), frame_hash: frameHash(firmware.frame()),
      ...(config.web ? { web_port: WEB_PORT } : {}),
    };
    broadcast({ t: 'status', status });
  }
}, FRAME_MS);

httpServer.listen(PORT, () =>
  console.log(`${PROJECT} simulator (${config.width} x ${config.height}, ${config.fingerprint}): http://localhost:${PORT}/`));
