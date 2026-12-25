---
name: new-effect
description: Write, port, mock up or speed up an effect of a zilloscope display project (projects/<name>/, the effects mode) — animated HTML mock-ups for the user to choose from first, then the C++ on the shared drawing kits (the core's fx.h and zilloscope_gfx, the Zillominee's kit.h, Megazillo's cycles.h and palette.h), the determinism and short-memory rules, the registration and the YAML entry, the ESP32's render budget and what makes an effect fast, the measurement in three stages (native bench, bench firmware, the device), then the tests, the simulator, the mirror and the documentation. Load it for "new effect", "add an effect", "port this animation", "mock up an effect", "the effect stutters / is slow on the device", "optimise an effect".
---

# A new effect

An effect is a type of the `effects` mode, drawn by a display project for its size: a pair `<type>.cpp` / `<type>.h`
in the project's `esphome/components/<project>_effects/`, a `register_<type>` function, an entry in the component's
`__init__.py` and lines in the project's YAML. It runs on the device, in the simulator and in the card's WebAssembly
mirror, which must draw **the same pixels at the same step**. The core's rules are in `CLAUDE.md` at the root; to
create a whole display, the `new-display` skill.

**Read `components/zilloscope_fx/PERFORMANCE.md` before designing the effect**: what costs on the ESP32, the ways to
make it cheaper (tables per row and column, tables built in `start()`, integers in the inner loop, objects drawn only
within their reach, direct canvas writes), the sine table, the budgets and the measurement. Section 5 below is its
summary; when an optimisation teaches something new, add it to the sheet (with its measurement).

```
1 ask ─► 2 mock-ups, the user chooses ─► 3 write it on the kits ─► 4 register, YAML ─► 5 make it fast, measure
  ─► 6 tests, simulator, mirror ─► 7 illustrations, documentation
```

For an optimisation of an existing effect, go to section 5: the pixels must not change.

## 1. Ask

Which project (its size and chip), what the effect shows, and whether it ports something (an effect of another
project, Megazillo's animation lab, an original firmware). Read the project's `CLAUDE.md` and its effects folder:
its existing effects are the models (Zillominee: `projects/zillominee/esphome/components/zillominee_effects/`,
Megazillo: `projects/megazillo/esphome/components/megazillo_effects/`).

## 2. Mock-ups before code

Propose **an animated HTML page** before writing C++: the display at its size with its LED look, several variants
side by side (the existing or original effect first when there is one, then proposals A, B, C...), pause, restart,
speed, raw pixels. The user chooses one variant, or a mix that becomes options (`style`, booleans) of one effect type;
earlier rounds did exactly that (see `projects/zillominee/docs/mockups.md`).

- **Start from** `mockup-template.html` next to this file: set its `CONFIG` (size; `look` = the `"led"` of
  `projects/<p>/esphome/devices/<p>.simulator.json`, `diffuser` for the Zillominee, `panel` for Megazillo; `cell` 12 for
  35 x 25, 5 or 6 for 192 x 64), replace its three example variants. It already has the core's helpers in JavaScript
  under their C++ names (`fx.isin`, `fx.wave`, `fx.sin_phase`, `fx.tmul`, `Rng` = the core's xorshift32, `kit.hashf`,
  `kit.turn`, `kit.hsvf`, `hash32` / `rng_of` / `cycle_at`, the pixel-art `Pen` of `pen.h`, a float `Frame` rounded
  once): write the variants with them, as functions of the time since the start and of a seed drawn at the start, and
  the port will be line by line.
  Older examples, more elaborate: `projects/zillominee/docs/mockups/*.html` (one per effect) and `plans/mockups-web/`
  (web pages). These are out of git: open them by path, ripgrep skips them.
- **Draw with what exists, from the mock-up on.** Before the first shape, read the table of section 3, then `pen.h`
  and `fx.h` themselves: shapes, light, rings, drawings in letters, texts with an edge, easings and gradients are
  already there. A mock-up calls them **under their C++ names** (the template has the pen: `Pen`), never through a
  second version of its own; one that is missing in JavaScript is ported from the C++, into the template or the
  bench, not made up. A big word takes the 5 x 7 font (`text57` in the template, the pen's `text` with r, g, b in
  C++): enlarged, the 3 x 5 letters are hard to read, an M looks like an H. What has no equivalent in the core is
  said in the note of the round: it is the new code that the port will need.
- **A project may have its own bench** (Megazillo: `docs/mockups/lab/`, out of git, so not on every machine): when it
  is there, use it in place of the template. `lab/kit.js` has the helpers and a pen, `lab/toon.js` cartoon shapes with
  an outline, `lab/bench.js` the page; `node lab/snap.mjs <effect> <out.png> --v 0,1 --t 1,5 --join 1` draws a sheet
  without a browser and says when a late mirror would differ (`--jump 1`: quicker, the last frames only).
- **Where**: `projects/<p>/docs/mockups/<effect>.html`, and the round noted in `projects/<p>/docs/mockups.md` (date,
  file, the variants, the choice and the names it got in the YAML; this note is a document, in the user's language).
  **Mock-ups stay out of git**: every project's `docs/mockups/` and `docs/mockups.md` are ignored (`.gitignore`);
  check with `git check-ignore -v <path>` before writing elsewhere.
- **Code and page text in English** (the repository's rule for code); the notes and the conversation in the user's
  language.
- **Write the variants the way the C++ will be fast** (`PERFORMANCE.md`): one sample per pixel at 192 x 64, terms of
  x, of y and of x + y that can become tables, objects with a limited reach. A port from a smaller display is
  redrawn for the size, not scaled: the Zillominee's float effects would cost 12 to 50 ms at 192 x 64.
- **Serve it** for the user, bound to this machine, in the background, and stop it once they have chosen:
  `python3 -m http.server 8791 --bind 127.0.0.1` in the folder (any free port), then
  `http://localhost:8791/<effect>.html`. From WSL, a Windows browser reaches it through `localhost`.
- **Second rounds** are normal: keep the previous file (`<effect>-1.html`, `-2.html`) and note both rounds.

**Porting the chosen variant to C++**: `Math.random` becomes the scene's `Rng` (in `start`, or `rng_of(seed, ...)` per
cycle); the page's time becomes `render`'s `elapsed_ms`; `Math.sin(k * t)` becomes `fx::sin_phase(t, period)` or an
angle on the table (`kit::turn`, `fx::isin`, `fx::wave`); `Math.floor` / `Math.round` become `fx::floor` /
`fx::round_js`; `Math.atan2` becomes `fx::turn_of` or `fx::angle_of` (in table steps; the Zillominee's `kit::turn_of` gives it in turns); `Math.hypot` becomes `fx::sqrt(dx * dx + dy * dy)` (or no root at
all, section 5); `Math.exp(-x)` becomes `fx::decay`; `Math.pow`, `Math.log` and the other `Math.exp` become a table or a polynomial. JavaScript computes in double and
the device in float: the C++ is close to the mock-up, not equal, and it is the reference from then on (the pixel
witness).

## 2b. The colours Megazillo can show

An effect draws in RGB888; the panels show far fewer levels, above all in the dark. Mock-ups, simulator and GIFs show
all 256: a dark scene is judged on the device.

- **The chain**: the effect's value, the driver's table (CIE 1931, to 10 bits, `esp-hub75`), then 10 bit planes shown
  for longer and longer. A value is thus a **lightness**, not a light: 128 gives 18 % of white's light, and a fade in
  equal steps of the value looks even. No other gamma, and none to add in an effect.
- **The brightness** changes how long the planes are lit, not the table. At 10 bits the shortest planes get too short
  to tell apart at the lowest settings: 236 levels from the driver's 25 (of 255) up, 210 at 10 to 15, 174 at 5,
  measured. Megazillo's 30 % in Home Assistant is the driver's 46; its 10 % is 17 (210 levels, calculated).
- **The depth and the driver's option `HUB75_LSB_OE_WEIGHTING`** decide the number of levels. The display runs with
  the option since 2026-12-24 and at 10 bits since 2026-12-25; `megazillo-waveshare.yaml` sets both. The driver that
  has the option, and that draws fast above 8 bits, comes from Megazillo's fork until both are merged upstream: **a
  firmware built with a driver without the option goes back to the left column.**

| Per colour | 8 bits, without the option | 8 bits, with it | 10 bits, with it (the display) |
|---|---|---|---|
| refreshes a second | 77 | 77 | 72 |
| levels, of 256 values | 33 | 174 | **236** |
| of them for the values 0 to 63 | 4 | 12 | **44** |
| values that stay black | 0 to 4 | 0 to 4 | 0 and 1 |
| light of 16, 32, 64 (0.7, 1.5, 4.4 % expected) | 2.9, 5.9, 8.8 % | 0.8, 1.6, 4.3 % | 0.6, 1.4, 4.3 % |
| each value has a level of its own | nowhere | from 137 | from 43 |

The numbers of levels and the refresh rates come from the output signal measured on the board; the shares of light and
the values where a level starts are calculated from the driver's table, the light itself was not measured. By eye, on
the display: gradients much better with the option; at 10 bits the dark trails of `fireworks` clearly better than at
8, at 12 bits (253 levels, 69 Hz) only a little more. Flicker, ghosting and the tint of the dark tones were not judged.

At 10 bits with the option, a new level starts at each of these values, and nothing changes between two of them:
**2, 4, 6, 8, 11, 13, 15, 17, 20, 22, 24, 26, 28, 30, 31, 33, 34, 36, 37, 39, 40, 41**, then every value from 43.

What follows for an effect:
- **A channel under 2 is off**: a haze of `(1, 1, 3)` is a faint pure blue. The darkest tone that is still seen has 2
  in each channel it needs.
- **Two dark tones to tell apart** (a silhouette on a night sky, a floor and its shadow) need values on both sides of a
  start, better two starts apart: 8, 9 and 10 are the same grey, 10 and 11 are not.
- **A dark gradient still makes bands under 30**: from 2 to 29 over 28 rows, 13 tones. Fewer rows, a wider range, or a
  texture over it (stars, noise, rain) hides them.
- **The tint moves in the very dark**, since each channel changes level on its own: `(9, 5, 3)` and `(10, 4, 2)` come
  out the same. For a tint that holds under 30, choose the channels on the starts.
- **The end of a fade** goes out channel by channel, the weakest first: `(60, 20, 8)` at an eighth is `(7, 2, 1)`,
  without its blue. End the fade of a dark colour quickly, or bring its channels together on the way.
- From 43 up, draw as on a screen.
- **The existing effects were tuned at 8 bits**, where a channel under 5 was off and the levels started at 5, 14, 23,
  31, 37, 42, 47, 51, 55, 58, 62: a dark tone chosen on those starts is still right; a value that was hidden under 5
  (a haze, the end of a fade) now shows.

## 3. The drawing kits: use them, do not rewrite them

| Kit | What it has | For |
|---|---|---|
| `components/zilloscope_gfx/` (namespace `zilloscope`) | `Canvas` (`set`, `get`, `clear`, `fill_rect`, `rect`, `hline`, `vline`, `line`, `circle`, `fill_circle`, `text` with a `Font` and `Align`, `text_width`); `Rgb` with `hsv`, `scale`, `mix` (0..255 integers, `color.h`); `Rng` (xorshift32: `next`, `below`, `range`); `raster.h`: `for_line`, `for_circle`, `for_disc` for any surface; `draw_rows(canvas, rows, x, y, color, scale)` for a small picture written as rows of `#`; `components/zilloscope/hash.h`: `fnv1a`, `mix32`, `lowbias32` | plain shapes and text on the RGB888 canvas |
| `components/zilloscope_fx/fx.h` (namespace `zilloscope::fx`) | maths: `floor`, `sqrt` and `divide(a, b)` (exact, no library call), `clamp01`, `lerp(a, b, t)`, `isin` / `icos` (256 steps per turn, float), `isin8` (-127..127), `wave` and `cowave` (sine and cosine between the table's steps), `sin_phase` / `cos_phase(phase, period)` (exact for any uptime), `tmul(now, num, den)`, `round_js`, `channel` (rounded once, 0..255), `turn(now, period_ms)` (an angle on the table, once a period), `kUnits` / `units(radians)`, `wrapf` (a position in a looping world), `min` / `max` of two integer types, `below(rng, n)`, `rangef(rng, low, high)`; `smoothstep(t)`, `smoothstep(a, b, v)` and `ease(t)` (bounded to 0..1); `bounce(v, n)` (there and back); `turn_of(x, y)` (the quick arctangent, in table steps, 0 to 256) and `angle_of(x, y)` (the fine one, -128 to 128, for what steers a game or fills a table); `decay(x)` (e^-x); `Colorf` and `hsvf(h, s, v)` (a hue in floats); `word(rgb)`, `color_of`, `write(q, word)`, `between(a, b, k)` (colours in one word, for fast loops); `table_phase(now, rate)` (an angle on the table, exact for any uptime); `gradient({Stop...}, n)`; the 5 x 7 font: `text_pixels` (its pixels, on any surface), `mask_text`, `text_width` | the maths and the colours of any effect; what draws is the pen, below |
| Zillominee: `zillominee_effects/kit.h` (namespace `zillominee::kit`) | time as angles: `turn`, `kUnits` / `units`, `wrapf` (the core's, `fx.h`, taken by `using`), `sine`, `cosine`, `wave`, `wrapi`, `turn_of(x, y)` (an arctangent in turns); `hash(x, y)`, `hashf(x, y)` in [0, 1); float colours: `Color`, `rgb`, `mix`, `hsvf`; `Frame` over a member `std::vector<float>` (`put`, `set`, `mix`, `add`, `out(canvas)` rounds once); `Key` and `sprite(frame, rows, keys, x, y, left)` | the Zillominee's stateless style: soft blends in floats, supersampled scenes, hashes in place of random draws |
| `components/zilloscope_fx/noise.h` (namespace `zilloscope::fx`) | smooth noise from draws on a grid: in floats, `noise_row(out, count, x, dx, y, draw)` (a row at once, the draws taken once a cell) and `NoiseCursor` (read at any x along a row), with `draw(column, row)` of one's own or `fx::unit`; in whole numbers 0..255, `lattice_noise(kind, x, y)` and `LatticeColumns<W>` (all the columns of a row at once) | textures painted ahead (`koi`, `demo`, `tiny_racers`), clouds and water read at every step (`storm`) |
| `components/zilloscope_fx/life.h`, `life_patterns.h`, `brick_game.h`, `rock_game.h` | the Game of Life (board, light and halo of its cells, palettes, famous patterns); the rules of the brick breaker, and of a field of rocks with a ship that plays by itself | the `life` and `bricks` of both projects, Megazillo's `meteors` |
| Megazillo: `megazillo_effects/palette.h` (namespace `megazillo`) | `kLegacy[7][3]` (the legacy multicolour line) | Megazillo's legacy colours |
| `components/zilloscope_gfx/drawing.h` (namespace `zilloscope`; Megazillo's `drawing.h` takes its names) | a drawing as rows of letters, one per pixel, `.` transparent (`drawing(rows)`), the colours of its letters (`Ink`, `make_inks`, `change_inks` for a variant), `DRAWING_CHECK(rows, inks)` which stops the build at uneven rows or at a letter without a colour | pixel art in a header of its own, `<type>_art.h`, changed by hand without touching the code |
| `components/zilloscope_fx/pen.h` (`zilloscope::fx::Pen<W, H>` and `fx::pen`; a project names its pen once at its size: Megazillo's `megazillo_effects/pen.h`, `megazillo::Pen` and `megazillo::pen`) | `Pen` on the canvas's bytes, clipped at the edges: `put`, `add`, `mix`, `span`, `rect`, `veil`, `disc`, `glow` (negative: a shadow), `ring`, `draw` (a drawing in its inks, mirrored or not), `letters` (each letter of a drawing, for colours of one's own), `text` (3 x 5: digits, capitals, `! ? + - : . , / % $`; its first letters only, or over what is there), `outlined` (a text with an edge), `text_width`, `centred`; `draw_scaled`; `rows_of_disc`, `light`, `blend`, `brighten` for loops of one's own; and, for an effect ported line by line from an animation in floats, the same pen with float coordinates cut toward zero and whole channels bounded (NaN is outside): `set`, `add` (saturating), `max`, `plot` with `Blend`, `fill`, `fill_rect`, `line`, `circle`, `fill_circle`, `text` (5 x 7 font), `data` | the scenes of pixel art: integers in the inner loops, light in 256ths |
| Megazillo: `megazillo_effects/tour.h`, `_tour(...)` in `__init__.py` | `place_of(params, option, places)`: the place that the option names, or `kTour` | an effect with several places or themes: an option `tour` (the default, each in turn) or one of them |
| Megazillo: `megazillo_effects/stones.h` | `StonePatterns<n>`: textures of 32 x 32, a byte per pixel, painted a few rows a step | walls, floors and ceilings seen from inside (`demons`, `dungeon`) |
| `components/zilloscope_fx/cycles.h` (namespace `zilloscope::fx`; Megazillo's `cycles.h` takes its names) | `hash32(seed, a, b, c)`, `rng_of(seed, a, b, c)`, `cycle_at(now, period, offset)` → `{index, at}`, `unit(seed, a, b, c)` (a draw in [0, 1)), `hash_xy(x, y)` and `unit_xy(x, y)` (the hash of a place and the draw of it, without a seed), `unit_of(hash)` (any hash as a number in [0, 1)) | effects with particles or events: one seed taken in `start`, every draw from a hash of that seed and of a cycle or a step |

- Look at how the project's existing effects use them before inventing a helper (for instance `sunset.cpp`,
  `plasma.cpp` and `aquarium.cpp` for `kit.h`; `bubbles.cpp`, `matrix.cpp` and `fire.cpp` for `cycles.h`;
  `shooter.cpp` and `train.cpp` for `pen.h` and `drawing.h`).
- A helper wanted by **two projects** belongs in the core's kit (`components/zilloscope_fx/`): C++17 without any
  platform dependency, nothing specific to a resolution, with a native test. Never copy one project's kit into
  another. A helper of one project stays in that project's kit (a shared file like `kit.h` is never filtered out of
  the build).

## 4. Write, register, YAML

**The class** (`components/zilloscope/effect.h`): derive from `zilloscope::Effect`, return the type name from
`type()`, take the options in the constructor from `const zilloscope::Params &` (`param_float`, `param_text`,
`param_bool`, `param_int`, `param_color`, `components/zilloscope/params.h`). `start(canvas, rng)` once (draw the seed,
fixed layouts, tables); `render(canvas, elapsed_ms, dt_ms, rng)` draws **the whole canvas** at every step.
`elapsed_ms` is the time since the effect started, a multiple of 33 ms (Megazillo's headers call it `now_ms`, the same
value), in 64 bits: keep it in 64 bits through every product (`fx::tmul`, `fx::sin_phase` take it), and reduce
it modulo a period before an `int` (`int(t / 12 % w)`, not `int(t / 12) % w`). A `speed` option through the kit: a
member `zilloscope::fx::Pace pace_`, built from the params (`pace_(params)`), and `now = pace_.at(elapsed_ms)`; its
schema `cv.Optional("speed"): registry.SPEED`.

**The rules** (also in the docs' planned page `dev/custom/component-rules`):
- **Determinism**: 33 ms steps numbered from the epoch, given by the controller; never `millis()`, a clock or a
  static counter of one's own. Randomness only from the `Rng` the scene gets (or generators seeded from it), **one
  draw per statement or declarator**: never two draws among the arguments of one call
  (`canvas.set(rng.below(w), rng.below(h), ...)`, `Rgb(rng.next(), rng.next(), ...)`), whose order C++ leaves open
  (GCC evaluates them right to left on x86-64, left to right on ARM: the pixels then differ between machines).
- **The same floats on the ESP32, natively and in WebAssembly** (all built with `-ffp-contract=off`): `+ - * /`,
  `std::sqrt`, `std::fabs` and conversions are exactly rounded everywhere; library functions are not. No `std::sin`,
  `std::cos`, `std::exp`, `std::pow`, `std::atan2`, `std::log`, `std::hypot`: the sine table (`fx::isin`, `fx::wave`,
  `fx::sin_phase`), `fx::turn_of`, `fx::decay`, or a table of constants written out. A long time in float loses its fraction: an
  integer phase (`sin_phase(now, period)`, `now % period`) instead of `now / 1500.0f`.
- **`uint32_t` is `unsigned long` on the ESP32 and the ESP32-S3**, `unsigned int` natively: `std::min(t, 7000u)`
  builds on the PC and fails for the device; `fx::min(t, 7000u)` / `fx::max` take two integer types.
- **No NaN nor infinity to an `int`**: converting one is undefined, and the ESP32, the PC and WebAssembly do not
  agree. The kits' pixel calls in floats (the pen's `set`, `add`, `max`; the Zillominee's `kit::Frame`) draw nothing for such a coordinate; any other
  `int(x)` of a value that may not be finite (a division by an option or a distance that can be 0) is guarded first.
- **Short memory**: a mirror that joins late replays only the last minute (`Controller::kMaxCatchUpSteps`, 1820
  steps). A frame must depend only on (the seed drawn at the start, the time), or on the last seconds of a stepped
  simulation (Megazillo's `fire`: step n draws from `rng_of(seed_, n)`). Nothing summed since the start, no next event
  drawn when the previous one ends. Best: stateless, a frame drawn alone at any time equals the one drawn after all
  the others (what the Zillominee's effects do, and what `tests/zillominee_effects_test.cpp` checks).
- **Member buffers** (`std::vector` kept in the class and resized), no allocation per frame.
- **Flat component**: the files at the root of `<project>_effects/` (ESPHome compiles only those), included as
  `"../zilloscope/effect.h"`, `"../zilloscope_fx/fx.h"`. No ESPHome, ESP-IDF or Emscripten header in an effect.
- **No lambdas in the YAML**: everything the effect needs is C++ and options.

**Registration**, twice under the same type name:
- C++: `void register_<type>(zilloscope::Registry &registry)` adds the factory:
  `registry.effects().add<<Type>Effect>("<type>");` (the class built from its options, `<Type>Effect(params)`, when
  it takes them, else with none); a lambda `add("<type>", [](const Params &, Registry &) {...})` only when the
  factory does more (Megazillo's `fire` reads its options before building).
- Python, the component's `__init__.py`: one `_effect("<type>", cv.Schema({...}))` line, where
  `_effect = registry.effects_of("<project>", _SIZE, __name__)` (the `register_<type>` function and the files
  `<type>.cpp` / `<type>.h` of each effect, `extensions=` when it uses one); `_SIZE = registry.exactly(w, h)`;
  `FILTER_SOURCE_FILES = registry.source_filter(__name__)` keeps on the device only the effects its YAML names (the
  simulator builds them all, for its test bench). Options as `cv.Optional("speed"): registry.SPEED`,
  `cv.Optional("style"): cv.one_of(..., lower=True)`, `cv.boolean`, with a comment above saying what each does. The
  schema also gives the test bench its controls. The native build (`CMakeLists.txt`) globs the projects' `*.cpp`:
  nothing to add there.

**An effect that uses an extension** (a capability: `motion`, `light`, `mic`...): say so on its registration,
`_effect("<type>", schema, extensions={"motion": registry.REQUIRED})` (Megazillo's `marbles`), or `registry.OPTIONAL`.
A display that does not compile a required one refuses the YAML; an optional one may be missing, and the effect then
runs without it. The effect **uses** extensions, it never declares one. It draws in `draw_step(canvas, ctx)` instead
of `render`: `ctx.has(Capability::MOTION)`, `ctx.sensed` (the values taken at the start of the step); without a
required one, the core shows its unavailable screen (`render_unavailable`). An effect that draws such values is
*live*: its mirrors follow it from snapshots (`EffectCapabilities::live`). Docs: `dev/custom/component-effect`, and
`dev/custom/component-extension` for what an extension is (`ARCHITECTURE.md`: the extensions' rule).

**The YAML entry**: in the project's shared YAML (`projects/<p>/esphome/devices/<p>.yaml`, which the hardware YAML
includes), under `zilloscope_effects:`, one line per variant: `- <type>: { name: <entity name>, <options> }`, with a
short comment; the list's order is the effects' order. A variant chosen in the mock-up is a line with its options.
Each effect of the YAML also has its icon in `EFFECT_ICONS` of `projects/<p>/home-assistant/dashboard.py` (a test
compares the two lists).
Firmware: `python3 tools/toolchain.py run esphome config <yaml>` only; **never compile nor flash without the user's
explicit request**.

## 5. Make it fast

The full sheet: `components/zilloscope_fx/PERFORMANCE.md` (read it first); this section is its summary.

**Budget**: on the Zillominee (ESP32, 875 LEDs) aim **under 8 ms** per 33 ms step, in the device's loop (8 ms never
missed a step; 14 ms missed 3 %, 24 ms all of them: the image stutters at about 13 frames per second). Megazillo's
ESP32-S3 drives 12 288 pixels (1 µs per pixel is 12 ms a frame); in its real loop the panels' output takes 13.7 ms
(HUB75 clock at 16 MHz), the core's tick about 3 ms besides the effect and the other components about 1.5 ms, which
leaves about 14 ms: aim **under 12 ms** there (the measured times are in PERFORMANCE.md), and watch an effect that
moves a lot of PSRAM on the panels (same sheet).

**First line of every effect source file**: `#include "../zilloscope_fx/hot.h"`, before any other include: the file
is then compiled with `-O2` in ESPHome's `-Os` firmware (same pixels). Under `-Os` the small helpers of the inner
loops stay calls: aurora took 11.9 ms, 7.6 ms with it.

**Floats are the cost**. The same code runs about 50 times slower on the ESP32 than on a Ryzen PC when it is integer
and table work, about 200 times slower when it is float-heavy. The ESP32's FPU is single precision only:
- **never `double`** (software emulated): write float literals with `f` (`0.5f`; a bare `0.5` turns the expression
  into double), no `std::` maths on doubles;
- float division, `std::sqrt` and `std::floor` are library calls (`fx::divide`, `fx::sqrt` and `fx::floor` give the same
  floats without them, the first two still about 45 cycles each); those and the float/int conversions are
  expensive; 64-bit integer division is a library call on a 32-bit CPU too (fine once per frame, not per pixel);
- integer and table code is cheap: Megazillo's plasma on an 8-bit sine table takes 0.4 ms on the Zillominee's 875
  LEDs (ESP32), 5.2 ms on its own 12 288 pixels (ESP32-S3);
- tables built once in `start()` replace a `sqrt` or a division per pixel (distances, inverses), a lookup table
  replaces a colour computed per pixel, fixed point keeps the inner loop in integers, and `canvas.data()` written
  directly saves `canvas.set`'s call per pixel: Megazillo's lava lamp 14.6 → 5.8 ms (`PERFORMANCE.md`, worked
  example).

**Supersampling multiplies everything**: 3 x 3 samples per LED are 7 875 samples per frame on 35 x 25.

**What worked, at identical pixels** (measured on the Zillominee, before → after):
- compute once per row, per column or per frame what depends only on them (tables of waves of x, of y, of x + y; a
  sample row's palette colours, depths, stripes), **keeping the very same float expressions in the same order** so
  that the pixels do not change: `sunset` 24 ms → 5.5 ms, `plasma_neon` 16 ms → 4.8 ms (with `hot.h`) (`sample_row` in
  `zillominee_effects/sunset.cpp`, the `columns_`, `rows_`, `diagonals_` of `plasma.h`);
- `fx::floor` instead of `std::floor` everywhere: `plasma_arc_en_ciel` 4.7 → 3.7 ms, `aquarium` 8.6 → 6.8 ms;
- skip a `sqrt` when the squared distance already decides (`if (q >= r * r) return ...;`);
- member buffers instead of a vector allocated each frame.

**Approximations change pixels** (the fast inverse square root, fixed point, a coarser table...): tried apart, the fast
square root is invisible on the plasmas (1 or 2 levels, 15 at most) but visible on the edge of `sunset`'s sun (up to
74 levels); aurora's inner loop in fixed point moved a third of the LEDs by one level for only 19 %. The user accepts
a few pixels for a large gain, in the spirit of the original effect (the fire is all integers): measure the gain on
the bench before proposing it, and only with the user's agreement, and then the project's pixel witness is recorded again (`python3 tools/run_tests.py --record-witness`),
saying so in the commit.

An optimisation must leave **every pixel witness identical** (`tests/witness_test.cpp`, run by
`python3 tools/run_tests.py`). The detailed rules and the measurement tools: `components/zilloscope_fx/PERFORMANCE.md`.

### 5b. Measure, cheapest first

1. **Native bench on the PC** (seconds, no hardware): `python3 tools/bench_effects.py <project> [effect ...]`: the
   working tree's effects against the last commit's, the same frames or not (a hash of every frame; exit 1 when they
   changed), and the render times before → after. A name that is not in the YAML but is a type of the project's
   components is benched as that type with its default options: an effect is measured before it is added to the
   YAML (this works for stage 2 too). It does not give the device's milliseconds (the ratio PC / ESP32 depends on how much float work there
   is), but it ranks the effects and proves the pixels unchanged.
2. **The bench firmware on a dedicated test board** (see `PERFORMANCE.md`), optional: **offer it** with
   `AskUserQuestion` (load it with `ToolSearch` if it is deferred), a yes / no question: "measure the effect's
   performance on a test ESP of the same chip as the display?"; on "no", skip this stage. It is a plain ESP-IDF
   firmware (`tools/effect_bench/`), not ESPHome, built from the effects' sources with the ESP-IDF ESPHome installs and
   the display's settings, on a spare board of the display's chip (ESP32 for the Zillominee, ESP32-S3 for Megazillo:
   the chip of the hardware YAML, `--chip` to force it), flashed over USB: only the computation, no LEDs, no Wi-Fi. `python3 tools/bench_effects.py
   <project> [effect ...] --port /dev/ttyUSB0` (on WSL, attach the board first: `usbipd attach --wsl --busid <id>`;
   an ESP32-S3 on its own USB is `/dev/ttyACM0`, attached with `--auto-attach` since it disappears at each reset)
   prints each effect's render times and whether the chip draws the same frames as the PC. The display itself is not
   touched; the board's times are about 15 % under the display's loop. Compare with the budget above (about 8 ms on the ESP32, measured on the real
   Zillominee, which stays the reference).
3. **Final check on the real device**, only with the user's explicit agreement (it means compiling and flashing the
   display): the real loop, with the LED output and the network.
   - The measurement firmware: the project's `<p>-timing.yaml` when it has one (Megazillo: every effect in it, so that
     compiling it also says whether everything fits in the flash); else `effect_timing: true` in the `zilloscope:`
     block of the device's YAML, temporarily (or in a copy). The device then logs every 10 s, at INFO, tag `zilloscope`:
     `effect timing: <effect> renders <n> avg <us> us max <us> us steps late <late>/<ticks>` (the running effect's
     render time per step, and how many loop ticks had to catch up more than one step). It costs a clock read per
     step: for a measurement build only.
   - Compile and upload: `python3 tools/toolchain.py run esphome compile <yaml>`, then
     `python3 tools/toolchain.py run esphome upload <yaml> --device <address>`.
   - `python3 tools/measure_effects.py <yaml of the device> [effect ...] [--seconds N] [--device ADDRESS]`: connects
     by ESPHome's native API (the key from the YAML's secrets), switches to the effects mode, runs each effect (all of
     the YAML's when none is given) for N seconds (35 by default), reads the `effect timing` lines, prints a table
     (avg, max, steps late), and puts the previous mode back.
   - **Play only the effects being measured**, new or old: nothing before nor between them, above all not `sweep` (the
     example of the developer guide, which only the measurement firmware has). The display is in service, and whoever
     looks at it must see what is being tested. The tool drops the first window of 10 s, which began with the effect
     before; to know what an effect's start costs, read the `max` of that window in the log, against the `max` of the
     effect before: do not put a light effect in between.
   - Then flash the display's own firmware (without the option) **built from the last commit**: in a `git worktree` of `HEAD` when
     the working tree has uncommitted changes (copy the device's `secrets.yaml` and `.env` into it, never print them,
     and any ignored `*.local.h` of the project's components), so that the fingerprint the card checks matches the
     deployed card module.

## 6. Tests, simulator, mirror

- **Native tests and witnesses**: `python3 tools/run_tests.py`. For the Zillominee, add a `stateless("<type> ...",
  [] { return zillominee::<Type>Effect({...}); })` line per variant in `tests/zillominee_effects_test.cpp`. Adding the
  effect to a YAML that a witness replays may change that witness: record it again deliberately
  (`--record-witness`) and say why. The **late mirror** test (`tests/join_test.cpp`, the `JOINS` list of
  `tools/run_tests.py`) runs each effect of the witness configurations for 4 000 steps, then compares a fresh mirror
  for 60 steps: its list of diverging effects must stay empty.
- **Simulator** (load the `simulator` skill if this machine has it): `python3 tools/simulator.py <p> build`, then
  `python3 tools/simulator.py <p> test mirror` (the WebAssembly mirror replaying the simulator, `npm run test:mirror`
  in `web/`): **0 differences**. Then `run` and try every option on the page's test bench; compare with the chosen
  mock-up.
- The card's mirror module on Home Assistant (`card-deploy` skill) only when the user asks: it is visible there.

## 7. Illustrations and documentation

The documentation is in the separate repository `zilloscope-docs` (`../zilloscope-docs`, or `ZS_DOCS` of `.env`;
`CLAUDE.md`, "Documentation"). An effect is described on **its project's pages only**, the same way for every project;
the other pages link to them, and give no number nor list of effects.

- **The images** (`<p>`: the project, Megazillo or the Zillominee; a new or changed effect, or a core change that moves
  its pixels): for a new effect, an entry `effects/<name>: { effect: <name in the YAML> }` (`-` for `_` in the key) in
  `illustrations/<p>.yaml`; then `npm run illustrate -- <p>` in `web/` (through `python3 tools/toolchain.py run`),
  after `tools/build_wasm.py`; one row per image in `illustrations/MAP.md`.
- **The effects page**, `user/projects/<p>-effects.md` and its twin `fr/user/projects/<p>-effects.md`:
  - one block per effect, in the section of its type (`##`, a plain title: "Fire"; a new one goes last, before "Type
    options"): `` **`<name>`** (`<option>: <value>`, ...): what it shows. `` then its image. A type with several effects
    first says in a paragraph what they share, and names the type;
  - the number of effects and of types, at the top;
  - "Type options" ("Les options des types"), in alphabetical order: a row for a new type, or the new option in its
    row, with its values and its default (the schema in `<p>_effects/__init__.py`).
- **The grid of the project's page** (`user/projects/<p>.md`) shows six effects: a new one only in place of another.
- `npm test` there.
- The mock-up round and the choice in `projects/<p>/docs/mockups.md` (out of git).
- Commit only when the user asks, or as their own instructions say.
