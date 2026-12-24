/* Zilloscope web simulator: plays one display (project.ts) with its logic compiled to WebAssembly, serves the page
   through Vite, streams the frames over a WebSocket and serves the ESPHome native API to Home Assistant (port 6054).
   Run: npm run dev -- <project>. */
import { readFileSync } from 'node:fs';
import { createServer as createHttpServer } from 'node:http';
import { join } from 'node:path';

import { createServer as createViteServer } from 'vite';
import { WebSocket, WebSocketServer } from 'ws';

import { type PageMessage, type ServerMessage, type Status } from '../shared/messages.js';
import { startApi } from './api.js';
import { startE131 } from './e131.js';
import { BuiltinSources } from './e131-source.js';
import { Firmware, ROOT } from './firmware.js';
import { SimulatedOta } from './ota.js';
import { keptAtStart, onPageMessage, type PageContext } from './page-protocol.js';
import { IconRelay } from './icon-relay.js';
import { KeptState } from './kept-state.js';
import { startWeb } from './web.js';
import { deviceSettings, PROJECT, projectConfig, SERVED_FILES, simulatorSettings, startInputs, STATE_DIR,
  WEB_MODULE } from './project.js';
import { originCheck } from './access.js';
import { LiveCache, liveToText } from '../../common/live-cache.js';

const config = projectConfig();
const settings = simulatorSettings();
const PORT = Number(process.env.ZS_PORT ?? settings.port ?? 8770);
const FRAME_MS = 33;
const TIME_SYNC_DELAY_MS = 1500;  // without Home Assistant, the time is taken from the PC after this delay (the waiting screen shows the wait)

/* The brightness, the display's power and the encryption key, kept across restarts as the device keeps them */
const keptState = new KeptState(STATE_DIR);

/* What the page gave, kept across the device's restarts (page-protocol.ts) */
const kept = keptAtStart();
let firmware: Firmware;
let bootedAt = 0;
/* The live feature's messages for the page and the cards: what one that connects needs (common/live-cache.ts) */
const live = new LiveCache();

async function boot(): Promise<void> {
  firmware = await Firmware.load({ ...deviceSettings(config, settings), ...keptState.display(), api_key: keptState.key });
  // Before the first step: the splash and the waiting screen take their definition at their start.
  for (const definition of kept.lab) firmware.lab(definition);
  // A first step at once: the display state a page receives on (re)connection is then the splash's, at its step,
  // not the not-yet-started one (step 0).
  firmware.step(0, Date.now());
  live.clear();
  if (Object.keys(kept.inputs).length === 0) kept.inputs = startInputs(firmware.describe().inputs, settings);
  keptState.forgetWritten();
  for (const [key, value] of Object.entries(kept.inputs)) firmware.input(key, value);
  for (const [name, present] of Object.entries(kept.capabilities)) firmware.capability(name, present);
  firmware.sensed(kept.sensed);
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
/* Home Assistant's address, for a picture it serves (a cover's relative entity_picture), as the device finds it:
   ZS_HA_URL, the simulator.json's homeassistant_url, else http://<the API client "Home Assistant"'s address>:8123 (in
   a container, the client's address is the container network's: give ZS_HA_URL) */
function homeAssistantUrl(): string | undefined {
  const given = process.env.ZS_HA_URL || settings.homeassistant_url;
  if (given) return given.replace(/\/$/, '');
  const host = api.homeAssistantHost();
  return host ? `http://${host}:8123` : undefined;
}
const icons = new IconRelay(() => firmware, homeAssistantUrl);
/* The display's mirror module, at the path the Home Assistant card loads it from (/local/zilloscope/<project>.js) */
httpServer.on('request', (req, res) => {
  if (req.url?.split('?')[0] === `/zilloscope/${PROJECT}.js`) {
    res.writeHead(200, { 'content-type': 'text/javascript', 'cache-control': 'no-cache' });
    res.end(readFileSync(WEB_MODULE));
    return;
  }
  if (req.url?.split('?')[0] === '/zilloscope/icon') {
    icons.serve(req, res);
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
    await onPageMessage(message, pageContext);
  });
});

function describeMessage(): ServerMessage {
  return { t: 'describe', description: { ...firmware.describe(), led: settings.led, catalog: config.catalog },
           inputs: kept.inputs, display: firmware.display(), lab: kept.lab, clock: kept.clock };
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

/* A simulated OTA (page, Device card): ota.ts; the device restarted after a success */
let ota: SimulatedOta | undefined;
async function otaTick(now: number): Promise<void> {
  if (!ota) return;
  const next = ota.tick(now, firmware);
  if (next === 'running') return;
  ota = undefined;
  if (next === 'reboot') await restart();
}

const e131 = startE131(() => firmware, apiLog, Number(process.env.ZS_E131_PORT ?? settings.e131_port ?? 5568));
/* Test bench: E1.31 sources of the simulator itself */
const sources = new BuiltinSources(() => firmware, e131, apiLog);
/* The page's messages (page-protocol.ts) */
const pageContext: PageContext = {
  firmware: () => firmware, kept, broadcast, log: apiLog, restart, sources, now: () => Date.now(),
  ota: (outcome) => {
    if (!ota) ota = new SimulatedOta(firmware, outcome, performance.now(), apiLog);
  },
};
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
  if (epochMs >= kept.noTimeUntil && (firmware.haTime() || epochMs - bootedAt >= TIME_SYNC_DELAY_MS)) {
    firmware.showTime(epochMs, kept.clock);
  }
  void otaTick(now);
  firmware.step(dt, epochMs);
  void firmware.serveIcons((request) => icons.urls.add(request.url), (line) => console.log(line), homeAssistantUrl);
  keptState.takeKey(firmware.apiTakeKey());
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
      kept.inputs[key.slice(6)] = value;
      apiLog(`ha: ${key.slice(6)} = ${value}`);
    } else if (key === 'sound') {
      const [type, volume] = value.split('@');
      apiLog(`sound: ${type}${volume ? ` at ${volume} %` : ''} (the device plays its sound for it)`);
    }
    broadcast({ t: 'event', key, value });
  }
  const deviceStatus = firmware.status();
  keptState.keepDisplay(deviceStatus);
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
      api_clients: firmware.apiClients(), api_encrypted: keptState.key !== '',
      step: firmware.stepIndex(), frame_hash: firmware.frameHash(),
      ...(config.web ? { web_port: WEB_PORT } : {}),
    };
    broadcast({ t: 'status', status });
  }
}, FRAME_MS);

httpServer.listen(PORT, () =>
  console.log(`${PROJECT} simulator (${config.width} x ${config.height}, ${config.fingerprint}): http://localhost:${PORT}/`));
