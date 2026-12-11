/* The display the simulator plays: one project of projects/, chosen by ZS_PROJECT or the first argument (the only
   built one otherwise). Its configuration comes from build/generated/<project>/config.json (tools/gen_config.py,
   run by tools/build_wasm.py), its WebAssembly from build/wasm/<project>_sim.mjs and <project>_web.mjs. The
   optional <project>.simulator.json, next to the display's shared YAML, sets what the YAML does not say: identity of
   the simulated device (name, friendly_name, mac), ports, mDNS announcement, and the Home Assistant values to start
   with (inputs). Environment variables (ZS_PORT, ZS_API_PORT, ZS_MDNS) override it. */
import type { LedSettings } from '../../common/display.js';
import { DENIED_FILES } from './access.js';
import { existsSync, mkdirSync, readdirSync, readFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

export const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '../../..');

export interface ProjectConfig {
  project: string;
  source: string;
  fingerprint: string;
  width: number;
  height: number;
  max_brightness: number;
  /* Default LED look of the page and the card (the YAML's), before <project>.simulator.json */
  led?: LedSettings;
  e131_universe: number;
  modes: string[];
  effects: string[];
  catalog?: import('../shared/messages.js').Catalog;
  /* The display's own web page (zilloscope_web): its features; ESPHome's interface is not simulated */
  web?: { features: string[]; esphome_ui: boolean; gallery?: string; storage?: number };
}

export interface SimulatorSettings {
  name?: string;
  friendly_name?: string;
  mac?: string;
  port?: number;
  api_port?: number;
  /* The display's own web page and its WebSocket (zilloscope_web), as the device serves them on ports 80 and 81.
     Default: port + 10. */
  web_port?: number;
  /* E1.31 input (stream mode): one per simulator on the PC. Default 5568. */
  e131_port?: number;
  /* Announce the device over mDNS: Home Assistant discovers it (a new device to add). Default false. */
  mdns?: boolean;
  inputs?: Record<string, string>;
  /* LED look of the page: { "preset": "panel" | "diffuser", and any parameter of common/display.ts LedLook } */
  led?: LedSettings;
  /* Origins whose pages may drive the simulator (its WebSocket /ws), besides its own page and Home Assistant's
     (ZS_SIM_ORIGINS): "http://host:port" */
  origins?: string[];
  /* Home Assistant's address for a picture it serves (a cover's relative entity_picture), as the device's
     homeassistant_url: ZS_HA_URL before it; neither: http://<its API connection's address>:8123 */
  homeassistant_url?: string;
}

function chooseProject(): string {
  const dir = join(ROOT, 'build/generated');
  if (process.env.ZS_PROJECT) return process.env.ZS_PROJECT;
  const argument = process.argv[2];
  if (argument && existsSync(join(dir, argument, 'config.json'))) return argument;
  const built = existsSync(dir) ? readdirSync(dir).filter((p) => existsSync(join(dir, p, 'config.json'))) : [];
  if (built.length === 1) return built[0];
  throw new Error(`which display? ${built.length ? built.join(', ') : 'none built (tools/build_wasm.py)'}: ` +
    'give its name as the first argument or in ZS_PROJECT');
}

export const PROJECT = chooseProject();
export const GENERATED = join(ROOT, 'build/generated', PROJECT);
export const SIM_MODULE = join(ROOT, 'build/wasm', `${PROJECT}_sim.mjs`);
export const WEB_MODULE = join(ROOT, 'build/wasm', `${PROJECT}_web.mjs`);
export const STATE_DIR = join(ROOT, 'web/simulator/.state', PROJECT);
/* The display's kept images (zilloscope_web storage:): its flash, a folder of the host; ZS_STORAGE_DIR for another */
export const STORAGE_DIR = process.env.ZS_STORAGE_DIR ?? join(STATE_DIR, 'storage', 'flash');
/* Its memory card (the sd capability): another folder; ZS_SD_STORAGE_DIR for another */
export const SD_STORAGE_DIR = process.env.ZS_SD_STORAGE_DIR ?? join(STATE_DIR, 'storage', 'sd');
/* The extensions' declared settings (settings_store.h): a file per extension, as the device keeps them in flash */
export const SETTINGS_DIR = join(STATE_DIR, 'settings');

/* What the simulator's Vite server may serve: web/ (its page, web/common, node_modules) but DENIED_FILES */
export const SERVED_FILES = { allow: [join(ROOT, 'web')], deny: DENIED_FILES };

export function projectConfig(): ProjectConfig {
  const file = join(GENERATED, 'config.json');
  if (!existsSync(file)) throw new Error(`${file} missing: run tools/build_wasm.py`);
  return JSON.parse(readFileSync(file, 'utf8')) as ProjectConfig;
}

export function simulatorSettings(): SimulatorSettings {
  const file = join(ROOT, dirname(projectConfig().source), `${PROJECT}.simulator.json`);
  return existsSync(file) ? JSON.parse(readFileSync(file, 'utf8')) as SimulatorSettings : {};
}

/* Default Home Assistant values for the simulated inputs, by field ("<mode>.<field>", mode.h InputSpec) */
const DEFAULT_INPUTS: Record<string, string> = {
  condition: 'partlycloudy',
  temperature: '12.4',
  low: '8',
  high: '15',
};

export function startInputs(keys: string[], settings: SimulatorSettings): Record<string, string> {
  const inputs: Record<string, string> = {};
  for (const key of keys) {
    const field = key.slice(key.lastIndexOf('.') + 1);
    if (DEFAULT_INPUTS[field] !== undefined) inputs[key] = DEFAULT_INPUTS[field];
  }
  return { ...inputs, ...(settings.inputs ?? {}) };
}

/* The settings the simulated device takes (sim.cpp, zs_config): its identity, its storage, its settings' folder (its
   entities are compiled in) */
export function deviceSettings(config: ProjectConfig, settings: SimulatorSettings): Record<string, string> {
  const out: Record<string, string> = {};
  const title = config.project.charAt(0).toUpperCase() + config.project.slice(1);
  out.name = settings.name ?? `${config.project}-sim`;
  out.friendly_name = settings.friendly_name ?? `${title} Simulator`;
  if (settings.mac) out.mac = settings.mac;
  mkdirSync(SETTINGS_DIR, { recursive: true });
  out.settings_dir = SETTINGS_DIR;
  if (config.web) {
    out.web_features = config.web.features.join(',');
    // Images kept on the display (zilloscope_web storage:, in bytes; ZS_WEB_STORAGE for another size): .zsi files, as
    // on the device, in a folder of the host kept across restarts (STORAGE_DIR)
    const storage = process.env.ZS_WEB_STORAGE ?? config.web.storage;
    if (storage) {
      mkdirSync(STORAGE_DIR, { recursive: true });
      out.web_storage = String(storage);
      out.web_storage_dir = STORAGE_DIR;
    }
    // Its memory card, if the YAML enables the sd capability (the simulator decides): another folder, in while the
    // page says the capability is present; ZS_SD_STORAGE for another size (64 MB)
    mkdirSync(SD_STORAGE_DIR, { recursive: true });
    out.web_sd_storage = process.env.ZS_SD_STORAGE ?? String(64 * 1024 * 1024);
    out.web_sd_storage_dir = SD_STORAGE_DIR;
  }
  return out;
}
