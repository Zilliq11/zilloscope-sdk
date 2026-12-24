# Architecture

A map of the repository, and where a new thing goes. The details are in the developer guide of
[zilloscope-docs](https://github.com/docteurzoidberg/zilloscope-docs) (`dev/architecture/`, `dev/custom/`); what the
system guarantees, and what checks it, is in [SPECS.md](SPECS.md).

## The layers

```
                 Python declarations (components/*/__init__.py, registry.py)
                 types, extensions, capabilities, their entities, services, tabs
                       │                                   │
             ESPHome codegen (main.cpp)            tools/gen_config.py
                       │                       (zilloscope_config.h, config.json)
                       ▼                                   ▼
  ┌──────────────────────────────────────────────────────────────────────────┐
  │ the core's shared logic, C++17, platform-free (components/*/*.cpp)       │
  │ controller, registry, modes, screens, effects, extensions, web channel  │
  └──────────────────────────────────────────────────────────────────────────┘
        │                      │                         │
  ESPHome binding        the simulator               the mirrors
  (*_esphome.*)          (sim/port, WebAssembly,     (sim/mirror, WebAssembly:
  the device             web/simulator: its API,     the card, the page's
                         its page)                   home tab)
```

- **The shared logic** is built three times from the same files: the firmware, the simulator, the mirrors. It knows
  neither ESPHome, ESP-IDF nor Emscripten.
- **The bindings** (`*_esphome.*`, left out of the WebAssembly build) give it the hardware and ESPHome: the display,
  the time, the preferences, the entities' classes, the HTTP server.
- **The simulator** runs the same controller in Node, answers ESPHome's native API (Home Assistant takes it for a
  device) and serves the display's page; **the mirrors** run it again in a browser from the published state, and
  draw the same pixels.
- **Everything a display is** comes from its YAML through Python: the device gets it from ESPHome's code generation,
  the simulator and the mirrors from `tools/gen_config.py`. Nothing is copied by hand from one side to the other.

## Types and extensions

A component brings two kinds of things to the core, each declared once in its Python:

| It brings | Declared by | Used how |
|---|---|---|
| **types**: screens, notification screens, mode platforms, views, effects | `registry.register_screen`, `register_mode_platform`, `register_view`, `register_effect` | named in the YAML (`zilloscope_mode:`, `zilloscope_effects:`, `screens:`) |
| **an extension**: Home Assistant entities and services, settings, declared settings, rules of the step, a setup assistant, a tab of the display's page | `registry.register_extension` (`capability.declare` for a capability) | compiled by its block in the shared YAML; a capability by `zilloscope: capabilities:` and its binding |

**The rule, from now on:** whatever a component brings besides types goes through an extension.

- No entity, service nor tab written by hand, neither in a binding nor in the simulator: the extension declares it
  (`registry.Entity`, `registry.Service`, `registry.Tab`), the core makes it on every platform (`extension.py` on the
  device, the generated tables in the simulator), and the extension's C++ (`zilloscope::Extension`,
  `components/zilloscope/extension.h`) gets the commands and publishes the states.
- The core is itself an extension, `core` (`CORE_ENTITIES`, `CORE_SERVICES`, its Home tab), implemented by the
  controller and `core_entities.h`.
- **Capabilities** are extensions bound to hardware (`light`, `mic`, `motion`, `presence`, `rtc`, `sd`,
  `speaker`): enabled in the shared YAML, present at run time through a binding in the hardware YAML. A capability
  enabled but not bound is never present; the simulator and the mirrors register those the display enables.
- **Effects, views and modes use extensions** (`extensions={"motion": registry.REQUIRED}`); they never declare one.
  A required extension the display lacks refuses the YAML; an optional one leaves the type running without it.
- An extension may bring types of its own and depend on another one (`requires=`).
- An extension that needs what only the platform has (a channel, a store, a socket) takes the requests, and the
  platform's object carries them out in the platform's loop: `paint` is the model.

Examples to copy, from the simplest:

| Example | What it shows |
|---|---|
| `tests/esphome/components/zilloscope_test_extension/` | an extension without hardware: entities, a declared setting, a service, a tab, a setup assistant |
| `components/zilloscope_presence/` | a capability: options, rules of the step, its binding |
| `components/zilloscope_paint/` | a complete extension: a mode platform that requires it, a feature of the web channel, entities, services, a tab, the display's images |
| `components/zilloscope/__init__.py` (`CORE_ENTITIES`, `CORE_SERVICES`) | the core's own extension |

Docs: `dev/custom/component-extension` (and `component-effect`, `component-mode`, `component-screen` for the types).

## Where a new thing goes

| A new… | Goes in | Load first |
|---|---|---|
| effect, screen, view drawn for one size | its project's components (`projects/<name>/esphome/components/`) | skill `new-effect`, `components/zilloscope_fx/PERFORMANCE.md` |
| mode platform | a component of the core, `zilloscope_mode_<name>`, its view drawn by each project | `dev/custom/component-mode` |
| entity, service, setting, tab | an extension (above) | `dev/custom/component-extension` |
| optional hardware function | a capability: its extension and its binding (`zilloscope_<name>`) | `dev/custom/component-extension` |
| feature of the display's page | a feature of the web channel (its message types in `components/zilloscope_web/protocol.json`), attached by the component that needs it, its tab declared by an extension | `components/zilloscope_web/protocol.h`, `components/zilloscope_paint/paint_feature.h` |
| display | `projects/<name>/`, made by `tools/new_display.py` | skill `new-display` |
| hash, text helper, drawing helper wanted twice | the core's kit, once: `zilloscope/hash.h` (hashes), `zilloscope/value_format.h` (texts: `clock_text`, `upper_text`), `zilloscope/wall_time.h` (the wall clock: ISO dates, the step's Unix time, `step_epoch_ms`), `zilloscope_gfx/int_math.h` (integer arithmetic: `div_round`, `isqrt`), `zilloscope_fx/fx.h` (effects' maths), `zilloscope_fx/pen.h` (the pen of pixel art at a project's size, `fx::Pen<W, H>`: shapes, light, drawings in letters, 3 x 5 text), `zilloscope_fx/brick_game.h` (the brick breaker's rules), `zilloscope_fx/rock_game.h` (the field of rocks: its rules and its autopilot), `zilloscope_fx/life.h` (the Game of Life and its cells' light; `life_patterns.h`: the famous patterns), `zilloscope_fx/cycles.h` (draws from the time only), `zilloscope_fx/noise.h` (smooth noise: a row or a cursor in floats, a lattice of bytes in whole numbers), `zilloscope_gfx/canvas.h` (`draw_rows`), `zilloscope_gfx/drawing.h` (drawings in letters and their colours: `Drawing`, `Inks`, `DRAWING_CHECK`), `zilloscope_gfx/scroll.h` (a text longer than its column); never a copy in a project | `components/zilloscope_fx/PERFORMANCE.md` |
| binary format read or written (a message, a snapshot, a file, a download), in the core or in `sim/` | `ByteReader`, `ByteWriter`, `ByteStream`, `load_le16` / `load_be32`… and `store_be16` / `store_le32` of `components/zilloscope/bytes.h`, never a reader of its own (but a parser fed byte by byte, `sim/api/frame.cpp`) | `components/zilloscope/bytes.h` |

## The repository

| Folder | What |
|---|---|
| `components/zilloscope/` | the core: controller, registry, extensions, the core's entities and services, the ESPHome binding |
| `components/zilloscope_*` | the core's other components: modes, effects, fonts, drawing kit, web channel, capabilities, paint |
| `projects/<name>/` | a display: its screens, views and effects, its shared and hardware YAML, its simulator settings |
| `sim/`, `web/` | the simulator (WebAssembly and its Node server), the display's page, the Home Assistant card, the mirror |
| `tools/` | the Python tools: builds, simulators, tests, code generation, new display, copies to Home Assistant |
| `addon/` | the Home Assistant add-on "Zilloscope Cast": E1.31 relay, DLNA casting |
| `integrations/<name>/` | the Home Assistant integrations, named `zilloscope-<name>` (domain `zilloscope_<name>`): `zilloscope-flights`, the aircraft around the home |
| `tests/` | native tests, the tools' tests, shared vectors, the test display (`testbed`), the reference lists |
