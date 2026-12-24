/* Draws the illustrations of the documentation site for one display: the list <docs>/illustrations/<project>.yaml,
   recorded by record.ts and rendered by make_gif.py with the project's LED look, into
   <docs>/public/media/<project>/<name>.webp (animated) and <name>.png (still). <docs> is the zilloscope-docs
   repository: ZS_DOCS of .env (see .env.example), a path relative to this repository's root. Run on the PC, after
   tools/build_wasm.py; the images are committed there (the site's build needs neither ESPHome nor Emscripten).

   npx tsx simulator/tools/illustrate.ts <project> [name...] [--force]

   Only what changed is drawn again. The manifest (illustrations/<project>.manifest.json) keeps, for each image, the
   digest of what drew it: the display's fingerprint (its configuration and the code of its pixels,
   components/zilloscope/registry.py), the entry of the list, its pictures and the recording tools; and of how it is rendered (LED
   look, size, still image, make_gif.py). When one changed, the illustration is recorded again; when its frames and
   its rendering are the same as before, the files are left as they are. Images no
   longer in the list are removed. */
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parse } from 'yaml';

import { resolveLook } from '../../common/display.js';
import { PROJECT, projectConfig, ROOT, simulatorSettings } from '../server/project.js';
import { localEnv, python } from './local-env.js';
import { picturePaths, record, writeFrames, type Frames, type Recording } from './record.js';

/* One moment among several: what differs from the entry (an option, its length), and where it begins */
interface Part extends Recording {
  from?: number;  // seconds left out at its start (default: none)
}

interface Entry extends Recording {
  parts?: Part[];  // several moments one after the other in the same image, an effect in several of its places
  fps?: number;  // default: the list's; fewer for a picture that moves whole, whose file is large
  max_mb?: number;  // default: the list's; more for a picture that keeps its LEDs at the size of the others
  still?: number;  // s from the start of the image, its parts joined
  loop?: number;  // a seamless loop: seconds recorded beyond `seconds`, faded into the start (make_gif.py)
}

interface List {
  defaults?: { fps?: number; cell?: number; seconds?: number; max_mb?: number };
  illustrations: Record<string, Entry>;
}

interface Drawn {
  recording: string;  // digest of what records it
  frames: string;     // digest of its frames
  render: string;     // digest of how they are rendered
}

const HERE = dirname(fileURLToPath(import.meta.url));
/* ZS_DOCS: the environment, else .env, else .env.example (local-env.ts, the rules of tools/zstool/env.py) */
const SITE = resolve(ROOT, localEnv('ZS_DOCS', '../zilloscope-docs')!);
if (!existsSync(join(SITE, '.vitepress'))) throw new Error(`${SITE}: not the documentation site (set ZS_DOCS in .env)`);
const LIST = join(SITE, 'illustrations', `${PROJECT}.yaml`);
const MANIFEST = join(SITE, 'illustrations', `${PROJECT}.manifest.json`);
const MEDIA = join(SITE, 'public/media', PROJECT);
const PICTURES = join(SITE, 'illustrations');  // the pictures an entry's `inputs` name (/covers/horizon.png)
const MAKE_GIF = join(HERE, 'make_gif.py');
const RECORDERS = ['record.ts', '../server/firmware.ts', '../server/project.ts', '../../common/mirror.ts']
  .map((file) => join(HERE, file));
const SCRATCH = join(ROOT, 'build/illustrations', PROJECT);

const digest = (...parts: (string | Uint8Array)[]): string => {
  const hash = createHash('sha256');
  for (const part of parts) hash.update(part).update('\0');
  return hash.digest('hex').slice(0, 16);
};
const fileDigest = (files: string[]): string => digest(...files.map((file) => readFileSync(file)));

const args = process.argv.slice(3);
const force = args.includes('--force');
const only = new Set(args.filter((a) => !a.startsWith('--')));

if (!existsSync(LIST)) throw new Error(`${LIST} missing: the list of the illustrations of ${PROJECT}`);
const list = parse(readFileSync(LIST, 'utf8')) as List;
for (const name of only) if (!list.illustrations[name]) throw new Error(`${name}: not in ${LIST}`);
const manifest = (existsSync(MANIFEST) ? JSON.parse(readFileSync(MANIFEST, 'utf8')) : {}) as Record<string, Drawn>;
const config = projectConfig();
const look = resolveLook(simulatorSettings().led ?? config.led);  // as record.ts
const recorders = fileDigest(RECORDERS);
const renderer = fileDigest([MAKE_GIF]);
const defaults = { fps: 15, cell: 8, seconds: 4, max_mb: 4, ...list.defaults };
mkdirSync(SCRATCH, { recursive: true });

/* The frames of an entry: one recording, or its parts one after the other */
async function framesOf(what: Recording, parts: Part[] | undefined, fps: number): Promise<Frames> {
  if (!parts) return record(what, fps, PICTURES);
  const joined: Uint8Array[] = [];
  let last: Frames | undefined;
  for (const { from = 0, ...part } of parts) {
    const seconds = from + (part.seconds ?? what.seconds ?? 0);
    last = await record({ ...what, ...part, options: { ...what.options, ...part.options }, seconds }, fps, PICTURES);
    joined.push(...last.frames.slice(Math.round(from * fps)));
  }
  if (!last) throw new Error('parts: at least one');
  return { ...last, frames: joined };
}

const counts = { unchanged: 0, same: 0, drawn: 0, removed: 0 };
for (const [name, entry] of Object.entries(list.illustrations)) {
  if (only.size && !only.has(name)) continue;
  const { still, loop = 0, parts, fps = defaults.fps, max_mb = defaults.max_mb, ...wanted } = entry;
  const what: Recording = { seconds: defaults.seconds, ...wanted };
  if (loop && what.seconds) what.seconds += loop;
  if (what.scenario === 'boot' || what.scenario === 'tour') delete what.seconds;  // their own length
  const webp = join(MEDIA, `${name}.webp`), png = join(MEDIA, `${name}.png`);
  const present = existsSync(webp) && existsSync(png);
  const was = manifest[name];
  const pictures = [what, ...parts ?? []].flatMap(({ inputs }) => picturePaths(inputs))
    .map((path) => readFileSync(join(PICTURES, path)));
  const recording = digest(JSON.stringify({ what, parts, fps }), config.fingerprint, recorders, ...pictures);
  const render = digest(JSON.stringify({ look, cell: defaults.cell, max_mb, still: still ?? 'middle', loop }),
                        renderer);
  if (!force && present && was?.recording === recording && was.render === render) {
    counts.unchanged++;
    continue;
  }
  const frames = await framesOf(what, parts, fps);
  const framesDigest = digest(...frames.frames);
  const seconds = frames.frames.length / frames.fps - loop;
  const stillAt = Math.min(still ?? seconds / 2, seconds);
  if (!force && present && was?.frames === framesDigest && was.render === render) {
    manifest[name] = { recording, frames: framesDigest, render };
    counts.same++;
    continue;
  }
  const bin = join(SCRATCH, `${name.replace(/\//g, '-')}.bin`);
  writeFrames(bin, frames);
  mkdirSync(dirname(webp), { recursive: true });
  const out = execFileSync(python(), [MAKE_GIF, bin, webp, '--cell', String(defaults.cell),
    '--max-mb', String(max_mb), '--loop-blend', String(loop), '--still', String(stillAt), png],
    { encoding: 'utf8' });
  console.log(`${name}: ${out.trim().split('\n').filter((l) => l.includes('MB')).join(' ')}`);
  manifest[name] = { recording, frames: framesDigest, render };
  counts.drawn++;
}
if (!only.size) {
  for (const name of Object.keys(manifest)) {
    if (list.illustrations[name]) continue;
    rmSync(join(MEDIA, `${name}.webp`), { force: true });
    rmSync(join(MEDIA, `${name}.png`), { force: true });
    delete manifest[name];
    counts.removed++;
  }
}
const sorted = Object.fromEntries(Object.entries(manifest).sort(([a], [b]) => a.localeCompare(b)));
writeFileSync(MANIFEST, `${JSON.stringify(sorted, null, 2)}\n`);
console.log(`${PROJECT} (fingerprint ${config.fingerprint}): ${counts.drawn} drawn, ${counts.same} recorded with the ` +
  `same frames, ${counts.unchanged} unchanged, ${counts.removed} removed`);
