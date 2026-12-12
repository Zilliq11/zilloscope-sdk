---
name: simulator
description: Build, run, stop, watch and test the simulators of the zilloscope displays (the projects of this repository, and the core's testbed, 192 × 64) — one script, short output, detached instances that outlive the session, fixed ports per display. Load it before building the WebAssembly, starting or restarting a simulator, checking that one runs or that Home Assistant is connected to it, or running test mirror and the device / simulator comparison.
---
<!-- Produced by /setup on {{date}} from .claude/setup/templates/simulator/: run /setup again rather than editing this file. -->

# The displays' simulators

One simulator code (the core's); each display has an instance of it: a Node process that runs the simulated device
(`build/wasm/<project>_sim.mjs`), serves the page with its mirror (`<project>_web.mjs`) and answers ESPHome's native
API. How it works in detail: the headers of `tools/build_wasm.py`, `tools/gen_config.py` and
`web/simulator/server/project.ts`.

Always through the script, from the repository's root (short output, full logs in `{{paths.cache}}`):

```bash
cd {{paths.root}}
{{python}} tools/simulator.py list                       # displays: ports, mDNS, build date, running instance
{{python}} tools/simulator.py status                     # running instances: state, mode, fps, HA connected or not
{{python}} tools/simulator.py <project> [sim|web] build  # gen_config --check, then WebAssembly (sim = device, web = mirror)
{{python}} tools/simulator.py <project> run [--watch] [--mdns|--no-mdns]
{{python}} tools/simulator.py <project> stop | restart | status | logs [n]
{{python}} tools/simulator.py <project> test [config|native|mirror|all] [seconds]
{{python}} tools/simulator.py all stop
```

Exit code 0 = OK; otherwise `FAILED` and the useful lines.
<!-- if docker -->

The build tools are the repository's Docker image (`ZS_TOOLCHAIN=docker`): `build` and `test` run in it by
themselves, and an instance is a container of the image, `zs-sim-<project>` ("container zs-sim-<project>" where a
local instance shows its pid). `{{python}} tools/toolchain.py version` lists the image's tools.
<!-- if not mdns.possible -->
A container has no mDNS here (Docker Desktop has no host network): its ports are published on this machine, and
`--mdns` says why it cannot be.
<!-- end -->
<!-- end -->

## Displays and settings

- A display = `projects/<project>/esphome/devices/<project>.yaml` (the shared YAML, no hardware), plus `testbed`
  (`tests/esphome/devices/testbed.yaml`, 192 × 64, the core's test project). This installation's projects:
  {{projects}}.
- The simulator's settings are next to the YAML, in `<project>.simulator.json`: `port`, `api_port`, `mdns`,
  identity (`name`, `friendly_name`, `mac`), Home Assistant's starting values (`inputs`), the LEDs' look (`led`:
  `preset` `panel` or `diffuser`, and any parameter of `LedLook` in `web/common/display.ts`). The page's "LED look"
  card tries a look live and shows the `"led"` line to copy into the JSON (restart the instance afterwards). The
  variables `ZS_PORT`, `ZS_API_PORT`, `ZS_MDNS` come first.
- The display's own web page (`zilloscope_web` in the YAML): served on `web_port` of the `simulator.json` (default:
  the page's port + 10), with its home feature, paint (the paint extension, `zilloscope_paint:`) and, if the YAML says so, storage (`storage:`: `.zsi` files as on
  the device, in `web/simulator/.state/<project>/storage/flash`, kept across restarts; `ZS_STORAGE_DIR` for another
  folder). With the `sd` capability, a second volume, the memory card, in `storage/sd` (64 MB, `ZS_SD_STORAGE`): out
  until the page's **Capabilities** card puts it in, and out again after a restart of the server. From the sources by default (`ZS_WEB_PAGE=built`: the built
  `page.html`, as on the device). `ZS_GALLERY_URL` gives the page an add-on gallery (empty: none), `ZS_WEB_STORAGE`
  another storage size in bytes.
- Ports and mDNS of every display: `{{python}} tools/simulator.py list`. A new display gets free ports in its
  `simulator.json` (`tools/new_display.py` picks them). `run` refuses a port already taken.

## Rules

<!-- if not mdns.possible -->
- **No mDNS with the Docker image here**: `run` turns it off ("mDNS off (Docker Desktop)").
<!-- if mdns == "ask" -->
  With local tools: **mDNS only with the user's agreement** (the announcement makes Home Assistant discover a new
  device).
<!-- end -->
<!-- elif mdns == "ask" -->
- **mDNS only with the user's agreement**: the announcement makes Home Assistant discover a new device. Off by
  default; `--mdns` or `"mdns": true` once agreed.
<!-- else -->
- mDNS is allowed (the user's choice in /setup): `--mdns` or `"mdns": true`; Home Assistant then discovers the
  device.
<!-- end -->
<!-- if ha -->
- Home Assistant keeps a device's API port: never change the port of a device already added.
<!-- end -->
- Detached instances: they outlive the Claude session. State and log in `web/simulator/.state/<project>/` (with the
  encryption key set by Home Assistant; ignored by git). Stop them with `stop` when they no longer serve, unless the
  user keeps them.
- `--watch`: the instance restarts by itself when `build` rewrites `<project>_sim.wasm`; the page reloads. After a
  change of the C++ or of the YAML: `build`, nothing else.
- `build` and `test config` compare the device's calls `set_screen`, `add_mode`, `add_effect` (the `main.cpp`
  ESPHome generates in memory, without compiling) with the simulator's: a difference = the simulator does not do what
  the device does, to fix before anything else.
- `test mirror` replays in virtual time: `0 / N steps differ` expected for every mode. It is the reference.
- What Home Assistant sees (entities, services, their options): `web/simulator/tools/api_check.py --port <api>
  [--psk <key>] --reference tests/api-reference/<display>.json` on a running instance, `identical` expected (the key
  is in `web/simulator/.state/<display>/api_key`); `--write-reference` after a deliberate change.
- No firmware compiled or uploaded here: on explicit request only, with
  `{{python}} tools/toolchain.py run esphome compile <yaml>`.

## Tests and test bench (the simulator's page)

Shared by every project, from the core:

- the **Tests** card:
  - `restart`: splash, then the mode;
  - `restart without time (10 s)`: the waiting screen;
  - `OTA ok` / `OTA error`: an OTA played by the simulated device in 8 s, then OK and a restart, or ERR at 60 % and
    back to the mode. Its frames are shown meanwhile, as it publishes nothing;
  - `offline`: the mirror's offline screen, as a card in front of an unavailable device;
  - `hide the relayed frames`: in stream mode with a source, the mirror's `stream_remote` screen.
- the **Extensions** card: the extensions' entities as Home Assistant sees them (their values), the declared settings
  (⚙) and the other writable ones set from the page as Home Assistant sets them. A declared setting is kept in
  `web/simulator/.state/<display>/settings/<extension>.txt` (the device: its NVS), so it survives a `restart`.
- **setup assistants** (`setup.h`): led from the **Setup** tab of the display's page
  (`http://localhost:<web_port>/#setup`), there when a compiled extension has one; the Capabilities card (else
  Extensions) links to it. The result is kept in the same file as the settings (`setup.<key>`). The testbed has the
  test extension's assistant (press, then set an offset) and its "Test setup state" sensor.
- the **Test bench** card: an effect by its type (tried under the name `lab`), a screen by its slot or a mode's view,
  redefined with a type and its options, on the simulated device and on the page's mirror (`sim/lab.h`). They stay
  applied after a `restart`; `back to the YAML` restarts without them. The forms come from the catalog of
  `config.json` (`catalog.catalog`, `components/zilloscope/catalog.py`: the compiled types and the options described from their schemas). A custom
  validator describes itself with `@registry.option_kind("color")` (or `"text"`, `hint=`). The same bench is in the
  Home Assistant cards that have the option `simulator:` (folded under the display, `web/common/lab.ts`): they follow
  the definitions applied from any page or card; the other cards do not know them and stop following during a try.
- the bench's **time** line: the time shown by the simulated device (a date and a time, then it runs; `23:59:50` of
  the day shown to see midnight; `real time` to go back). Only the time shown moves, the steps keep the PC's clock;
  the offset takes effect 1.5 s later, at the same step on the device and on every linked mirror (page, cards with
  `simulator:`)<!-- if wsl -->, as WSL's clock drifts from Windows' by a few hundred ms<!-- end -->. It stays after a
  `restart`, not after the server restarts.
- the bench's **E1.31** line: two sources built into the simulator (`server/e131-source.ts`), without `pixel-cast` or
  `stream.ts`: a pattern (`grid`, `plasma`, `gradient`, `chase`, `universes`, `solid` and its colour) at 30 frames/s,
  at a priority. The device switches to stream mode by itself; source 1 wins at equal priority (smaller CID),
  otherwise the higher priority; `stop` sends the end of stream (3 `Stream_Terminated` packets per universe). The
  packets follow the UDP path (same `e131:` report in the log). The cards with `simulator:` get the stream's frames
  through the simulator's page (no need of Home Assistant's relay).
- the bench offers **every** type of the project's components, even those the YAML does not use
  (`registry.load_available_components`): the simulator compiles them and registers them apart
  (`register_lab_types`, outside the configuration and the fingerprint). The device compiles only the types its YAML
  declares: a type declared with `sources=` and `component=__name__`, in a component that sets
  `FILTER_SOURCE_FILES = registry.source_filter(__name__)`, sends its files to the compiler only if it is used
  (example: `zillominee_effects`, one function `register_<type>` per effect).
- a component that brings types is not declared in the YAML: an unknown type makes the local external components
  import (`registry.discover`), and `zilloscope`, `zilloscope_mode` and `zilloscope_effects` load those of the chosen
  types (`AUTO_LOAD = registry.auto_load(...)`).
<!-- if ha -->

## Home Assistant card

`{{python}} tools/deploy_card.py --dry-run` builds the card and gathers the mirror modules in `build/card/`
(`zilloscope-card.js`, `<project>.js`, never `testbed`), then compares them with Home Assistant's
`/config/www/zilloscope/` without copying<!-- if produced.card_deploy --> (deploying: skill `card-deploy`)<!-- end -->.
After a change of the YAML **or of the C++ code that draws** (the core's and the project's components, but the
`*_esphome.*` bindings), copy `<project>.js` again: otherwise the card reports a module "built from another
configuration or code". The fingerprint covers both (`registry.code_digest`, a digest of the sources, the field
`code` of `config.json`): a module built again changes address (`?v=<fingerprint>`), and the browser's cache no
longer hides it.
<!-- end -->

## Pitfalls

- **A simulator's MAC identifies it in Home Assistant.** Without `"mac"` in its `simulator.json` it takes the
  default one, `02:5A:53:00:00:01`: two simulators with it are one device for Home Assistant, which then moves the
  existing entry to the newcomer's address. Before adding a simulator to Home Assistant, check that its MAC is its own
  (`tools/new_display.py` gives each new display one).
<!-- if ha -->
- A card still reports "built from another configuration or code" after copying `<project>.js`: the browser keeps
  the old module under the same address (`?v=<fingerprint of the device>`, cached 31 days) if it loaded it before the
  copy, the device restarted with the new fingerprint. The card reads it again by itself, without cache, while the
  fingerprints differ (after a minute, then twice as long each time while the file stays the same, up to an hour);
  if the message stays, reload it once without cache
  (`fetch(url, {cache: 'reload'})` in the page, or Ctrl+F5). Only `sim/mirror/mirror.cpp` (the module's glue, absent
  from the device) escapes the fingerprint, and the card's own check with it: after a change of that file alone, the
  same reload, by hand.
<!-- end -->
<!-- if wsl -->
- Transient differences `mirror ≠ device` in the page when the mode changes: the clock drift between WSL and
  Windows (430 to 760 ms), not a fault of the mirror if `test mirror` is at 0. A fix is planned.
<!-- end -->
- `status` without a state line: the page's WebSocket does not answer (an instance starting, or stuck) → `logs`.
- `port … taken by pid …`: an instance started outside the script (or another project); stop it first.
- Card's test bench silent, `/ws: origin … refused` in `logs`: the browser opens Home Assistant by another address
  than `ZS_HA_HOST`; add that origin to `ZS_SIM_ORIGINS` in `.env` (or `"origins"` in `<project>.simulator.json`),
  then `restart`. The simulator never serves `web/simulator/.state/` (the keys Home Assistant set) nor files
  outside `web/`.
<!-- if docker -->
- The tools' Python (ESPHome, for `gen_config`) is the image's: `{{python}} tools/toolchain.py run <command>` runs a
  command of the image.
<!-- else -->
- The tools' Python (ESPHome, for `gen_config`): `{{paths.tools_python}}` (or `ZS_PYTHON`); the tools switch to it
  by themselves.
<!-- end -->
