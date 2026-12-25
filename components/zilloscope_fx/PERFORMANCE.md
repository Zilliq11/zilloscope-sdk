# Fast effects on the ESP32: what costs, how to make it cheaper, how to measure

Read this before writing, porting or speeding up an effect (the `new-effect` skill sends here). An effect renders once
per 33 ms step, on the device and in its mirrors. On the device the step also carries the rest of the loop (the LED
output, the network), and an effect that takes too long makes the controller catch up missed steps in the next loop:
the image stutters. The mirrors do not notice (same pixels, late), the room does.

The numbers below were measured on the Zillominee (ESP32 at 240 MHz, 35 x 25 WS2815) on 2026-12-03, and Megazillo's
computation alone on its own board (ESP32-S3 at 240 MHz, 192 x 64) on 2026-12-06; the later ones carry their date.

## The budget

On the Zillominee, in its real loop, an effect's render of **8 ms** never missed a step; **14 ms** missed 3 % of them,
**16 ms** about 20 %, **24 ms** all of them (about 13 frames per second instead of 30). Aim under **8 ms** there.
These were measured while ESPHome's loop still slept 16 ms after each pass (its `loop_interval`); the core's binding
has asked for a continuous loop since 2026-12-06, which leaves an effect more room: to measure again.
Its three `life` (integers and tables, 875 cells), measured there on 2026-12-22: colonies 0.9 ms, mandala 0.7,
machines 0.9, 4.5 at worst, one late step out of about 2 100.

Megazillo's ESP32-S3 is faster but draws 12 288 pixels, 14 times the Zillominee's 875: a cost per pixel is paid 14
times. **1 µs per pixel is 12 ms per frame**: an inner loop gets about 80 cycles per pixel for the whole of a 5 ms
effect. Its real loop, measured on the board with the panels wired (2026-12-09, HUB75 clock at 16 MHz; the output
measured again on 2026-12-14 with esp-hub75 0.4.2): the HUB75 output takes **13.7 ms** a frame (16.4 at worst with
0.4.2, 15.4 with Megazillo's fork), whatever the effect (the copy of the frame and its conversion into bit planes, in
PSRAM, by esp-hub75's fast whole-frame drawing, from the fork of 0.4.0 and merged in 0.4.2; 11.6 ms at 20 MHz, 29 ms
with 0.4.0 as released), the core's tick about 3 ms besides the effect, the other components about 1.5 ms (the IMU's
reading 0.64 ms, 30 times a second), and ESPHome's sleep of 16 ms after each pass is gone. All 26 of its effects
hold 30 frames a second without a late step, the heaviest (aquarium, full) at 7.7 ms (the three `bricks`, added and
measured on 2026-12-22: 1.6 to 1.7 ms, 4.8 at worst, no late step; the three `life`,
the same day: colonies 8.9 ms, the heaviest of all, mandala 7.7, machines 3.7, 17 at worst, no late step; `plumber`, sprites and plain
rectangles over a scenery redrawn whole, 4.1, 8.1 at worst, no late step; the four `meteors`, on 2026-12-23, over a
whole wave: 2.0 in bare lines, 4.1 with the neon grid, 3.5 in relief and in the larger world, 6.0 at worst, no late
step; the grid took four times as long on the PC while it went through the pen's `line` in floats, which plots each pixel from floats:
`for_line` on the canvas's bytes, and its wires at rest written as straight runs, draw the same pixels); about 14 ms is left for an
effect: aim **under 12 ms**, for the margin. The **PSRAM's bandwidth** is the other limit: the DMA reads the
framebuffers from PSRAM at every refresh, and at a 20 MHz HUB75 clock (96 refreshes a second) an effect that also
works the PSRAM hard (the plasmas, bubbles) starved it: the LCD peripheral stopped and the panels stayed dark until
a restart, while the loop ran on and measured nothing wrong. Megazillo runs at 16 MHz (77 refreshes a second at 8 bits
a colour, 72 at 10; all 26 effects held); an effect that moves a lot of PSRAM is to be watched on the panels, not only timed. Its effects' computation alone, on the bench (stage 2
below):

| Effect | avg | max |  | Effect | avg | max |
|---|---|---|---|---|---|---|
| aquarium (depth, inhabitants, life) | 6.1 ms | 6.5 ms |  | warp | 2.6 ms | 3.4 ms |
| plasma (neon) | 6.0 ms | 6.0 ms |  | sunset (city) | 2.6 ms | 2.6 ms |
| plasma (lava) | 5.8 ms | 5.9 ms |  | sunset (sea) | 2.3 ms | 2.4 ms |
| plasma | 5.2 ms | 5.3 ms |  | crystals | 2.0 ms | 2.0 ms |
| fire (block 1) | 5.1 ms | 146 ms |  | sunset, sunset (cycle) | 1.9 ms | 2.0 ms |
| aquarium | 5.1 ms | 5.4 ms |  | snow | 1.8 ms | 2.0 ms |
| aurora | 4.4 ms | 4.4 ms |  | fire | 1.3 ms | 20 ms |
| bubbles | 4.0 ms | 4.1 ms |  | matrix (origin) | 1.3 ms | 1.5 ms |
| warp (tunnel) | 3.6 ms | 5.4 ms |  | matrix | 0.7 ms | 0.8 ms |
| warp (colors) | 3.0 ms | 3.9 ms |  | trees | 0.6 ms | 0.6 ms |
| sunset (city, sea, cycle) | 2.9 ms | 3.0 ms |  | fire (block 4) | 0.5 ms | 3.5 ms |
| warp (no HUD) | 2.9 ms | 3.8 ms |  | aliens | 0.5 ms | 0.8 ms |

The fire's max is its first frame: a stepped simulation that replays its last seconds when it starts.

The 29 types added in December 2026 (and warp's `ludicrous`), **in the display's loop**, measured on 2026-12-24 (the
`ducks` and the `llamas` on 2026-12-25): the average over the whole run, the worst average of a 10 s window for the last ones measured, and the longest render, their
first 10 s left out (they hold the first frame, which builds the tables). No step late there, but for the `llamas`
when one spits on the glass: up to 38 of 304 in those 10 s ("Heavy shapes" below).

| Effect | avg | worst 10 s | max |  | Effect | avg | worst 10 s | max |
|---|---|---|---|---|---|---|---|---|
| orrery (low orbit, the Earth) | 12.2 ms | 12.4 ms | 14.5 ms |  | train | 4.7 to 5.7 ms |  | 6.5 ms |
| koi (night, summer) | 11.4 ms | 12.1 ms | 15.4 ms |  | dungeon | 5.3 ms |  | 6.5 ms |
| getaway (night) | 11.2 ms | 11.8 ms | 14.2 ms |  | demons | 5.0 ms |  | 6.9 ms |
| getaway (night, zoom 0.5) | 10.7 ms | 11.5 ms | 13.9 ms |  | muncher | 4.9 ms |  | 6.3 ms |
| koi | 10.3 ms | 11.4 ms | 13.1 ms |  | war_room | 4.7 ms | 7.3 ms | 10.8 ms |
| getaway (dynamic, a day) | 10.2 ms | 12.0 ms | 14.6 ms |  | artillery | 4.5 ms |  | 6.8 ms |
| llamas (weaving) | 9.5 ms | 12.7 ms | 20.2 ms |  | fretboard | 4.3 ms | 5.4 ms | 7.0 ms |
| speedster (pipe) | 9.2 ms |  | 13.4 ms |  | crossing | 4.2 ms |  | 5.4 ms |
| ducks (squadron) | 9.2 ms | 10.2 ms | 16.7 ms |  | shooter (shadows) | 4.1 ms |  | 6.7 ms |
| orrery (low orbit) | 8.8 ms | 9.6 ms | 12.5 ms |  | lightbikes | 3.9 ms |  | 5.4 ms |
| llamas | 8.6 ms | 13.2 ms | 20.5 ms |  | racer | 3.1 to 3.8 ms |  | 5.2 ms |
| lightbikes (arena) | 8.2 ms |  | 11.8 ms |  | war_room (cinema) | 3.8 ms | 6.2 ms | 8.2 ms |
| llamas (wool) | 7.7 ms | 13.3 ms | 19.8 ms |  | warp (ludicrous) | 3.7 ms |  | 9.1 ms |
| ducks (popart) | 7.6 ms | 8.9 ms | 21.7 ms |  | blocks | 3.6 ms |  | 6.9 ms |
| getaway | 7.2 ms | 7.9 ms | 10.6 ms |  | speedster (course) | 3.5 ms |  | 5.5 ms |
| tiny_racers | 7.0 ms |  | 12.4 ms |  | marble_run | 2.2 to 3.4 ms |  | 4.0 ms |
| storm | 6.7 ms | 7.4 ms | 9.8 ms |  | fireworks | 2.9 to 3.4 ms |  | 5.9 ms |
| lightbikes (behind) | 6.7 ms |  | 9.3 ms |  | fretboard (horizontal) | 3.4 ms | 4.6 ms | 6.2 ms |
| bombers (dark) | 6.6 ms |  | 10.2 ms |  | gold_runner | 2.7 to 3.3 ms |  | 4.6 ms |
| ducks (bath) | 6.5 ms | 7.7 ms | 19.5 ms |  | vu_meter | 2.7 to 3.2 ms | 3.4 ms | 4.5 ms |
| ducks (dance) | 6.4 ms | 7.4 ms | 18.4 ms |  | rescue | 2.9 ms | 4.6 ms | 6.1 ms |
| orrery | 6.3 ms | 7.7 ms | 12.6 ms |  | demo | 2.6 ms | 3.8 ms | 5.7 ms |
| war_room (archive) | 6.2 ms | 8.2 ms | 9.7 ms |  | shooter | 2.4 ms |  | 4.6 ms |
| ducks | 6.0 ms | 6.4 ms | 17.7 ms |  | screensavers | 2.2 ms |  | 3.2 ms |
| demo (PC) | 5.8 ms | 11.7 ms (the first 10 s) | 9.5 ms |  | bombers | 1.8 ms |  | 4.5 ms |

`koi` and `orrery` were over the budget at first: a summer night of the pond took 14.5 ms and missed 50 steps out of
2 683; one stop of the journey, Mercury with the Sun filling most of the display behind it, took 14.8 ms over 10 s and
missed 20. Both were made lighter at identical pixels (items 10, 11 and 13 below, and the loops of the first stage).
The heaviest left: the Earth in low orbit, and the city of `getaway` by night, which miss no step.
The first frame of `orrery` in low orbit takes 125 to 163 ms and makes 3 or 4 steps late: its tables are built then. That
of `koi` took 78 ms, 29 now that it spreads this over its first three steps.

What an effect keeps in the internal memory counts too: it stays there when the display goes to another mode, until
another effect starts. With `getaway`, 25 KB are left free, 11 KB in one piece (78 KB before any effect); an HTTPS
connection, which this display does not make, asks for a buffer of 16 KB in one piece (not tried).

After the kit of these effects moved to the core (the drawings in letters, the pen, the noise, the float surface folded
into the pen: 2026-12-24, same frames but for `demons` and `war_room`), the 94 effects of the display were measured
again in its loop, 35 s each from its start: none over 12 ms (the heaviest, `getaway` by night, 10.9), no step late.
Against the firmware from before the move, in the same runs:
- the 26 effects that drew with the former float surface take 2 % less together, none 4 % more; `bricks` 1.9 -> 1.6 ms
  and `lightbikes` 3.9 -> 3.6: their rectangles and their text were calls into the core, compiled for size, and are now
  compiled with the effect (`hot.h`);
- `koi` 9.6 -> 9.5 ms and `getaway` by night 10.8 -> 10.8, the means of four and five runs of 70 s;
- `storm` 6.6 -> 7.2 ms, the means of five runs (6.3 to 6.7 before, 6.6 to 7.8 after), and no cause found: the chip's
  code of its functions and of its noise has the same sizes in both firmwares, function by function. Where the code
  falls in the flash and in its cache is the suspect, not shown.

**One run does not measure 5 %.** The same firmware gave `getaway` by night 9.0 to 11.8 ms over four runs of 70 s,
and `demo` 2.4 to 2.7 over five; `screensavers` took 3.1 ms in a run of 35 s and 2.3 in one of 70; `life`, whose code
had not changed, 9.3 with one firmware and 8.7 with the other. What a run shows
depends on its seed, on the hour for some, and on where the code landed. To compare two firmwares: several runs of
each, the same effects in the same order, and the means. The PC's bench does not see these differences at all (`storm`
the same there), and on a busy PC it does not measure 5 % either: an effect whose code had not changed moved by 18 %.

**Megazillo at 10 bits a colour** (since 2026-12-25; 8 bits before, and in every figure above). The driver's write of
a frame grows with the depth (on a bench without the core: 9.4 ms a frame at 8 bits, 12.1 at 10; not measured in the
display's loop, nor at 12 bits), so less of the 33 ms is left for the effect, and it is the **worst** render that
counts, not the average. The five heaviest effects in the display's loop, 70 s each, one run per firmware: the render's
average / worst in ms, then the late steps / the steps. The driver is esp-hub75's `main` at 8 bits, then Megazillo's
fork of it (the option of the low bit planes and the fast drawing above 8 bits) at 8, 10 and 12 bits.

| Effect | 8 bits, upstream | 8 bits, fork | 10 bits, fork (the display) | 12 bits, fork |
|---|---|---|---|---|
| `life` | 8.9 / 16.8, 0/1823 | 8.7 / 16.7, 0/1520 | 9.3 / 17.5, **6/1514** | 8.5 / 16.8, **8/1815** |
| `lightbikes_arena` | 8.5 / 12.5, 0/1520 | 9.0 / 13.7, 0/1824 | 8.5 / 12.6, 0/1520 | 8.3 / 11.4, 0/1520 |
| `speedster_pipe` | 9.1 / 13.3, 0/1520 | 9.1 / 12.2, 0/1520 | 9.1 / 11.8, 0/1824 | 9.1 / 11.9, 0/1519 |
| `orrery_orbit` | 9.0 / 12.3, 2/1822 | 8.9 / 12.0, 0/1520 | 8.9 / 11.6, 0/1520 | 9.7 / 14.5, **35/1786** |
| `getaway_night` | 10.0 / 13.3, 0/1520 | 9.9 / 12.7, 0/1824 | 9.2 / 12.2, 0/1824 | 9.3 / 11.8, 0/1520 |

The render times do not depend on the depth (the differences are one run's). At 10 bits `life` missed steps (0.4 %):
its worst render was 17 ms at every depth, and no longer fitted. At 12 bits `orrery_orbit` missed 2 % too. The 2 late
steps with the upstream driver: one run, no cause looked for. The other 89 effects were not measured at 10 bits.

Both were then made lighter at identical pixels, and measured at 10 bits in the same loop, the firmware before and the
one after, in runs of 70 s (three of `life`, two of the Earth) and a tour of 150 s:

| At 10 bits, before → after | avg | worst | late steps |
|---|---|---|---|
| `life` | 8.6 to 9.1 → 5.3 to 5.6 ms | 17.0 to 17.7 → 8.3 to 8.9 ms | 5 or 6 a run → 0 |
| the Earth of the low orbit, on its own | 12.5 → 11.9 ms | 14.7 to 15.3 → 13.8 to 14.4 ms | 19 of 1 498, 24 of 1 797 → 0 |
| `orrery_orbit`, a tour | 9.5 → 9.5 ms | 14.9 → 13.8 ms | 11 of 3 940, all on the Earth → 0 |

- **`life`'s peaks were the sweep that ends a scene**, 18 steps every 22.5 s: the disc that clears the board and its
  ring of light went through the 12 288 cells in floats, twice a display step. In a row both are runs of cells, whose
  ends come from a root set right by the very test of each cell (`Life::clear`, `LifeLight::ring`, and their test
  against the rule cell by cell); the ring is worked out for a quarter of the board. The average fell too: the halo
  keeps the even and the odd cells of a word apart (a neighbour is a word moved by 16 bits, no mask along the way: 108
  instructions a word down to 51 along y), and the colonies are drawn by short functions that are not inlined, each
  with what it needs in the registers (69 instructions a lit pixel down to 44, 23 for a pixel without light, from a
  table). It costs memory: the blurred rows 6 KB instead of 1.5, the tables 3.4 KB more.
- **The Earth is the heaviest frame of the display**, and still is at 11.9 ms: where the clouds and their shadow are
  empty, most of its ground, their sums are skipped, and the next world's map is painted while night falls. It missed
  1.3 % of its steps at 10 bits and misses none in these runs, with little margin; 12 bits was not measured again.
- **A run does not see everything.** `orrery_orbit` shows the Earth 14 s out of 140, and starts on one of four
  worlds: the runs of 70 s above saw at most its last 4 s, and found nothing late at 10 bits. Measure the worst place
  of an effect on its own: an entry of the measurement firmware (`orrery_orbit_earth` in `megazillo-timing.yaml`,
  named to `measure_effects.py` like any effect), or a run as long as the effect's whole cycle.
- **Watch the worst frame, not the average**: 9 ms on average missed steps with a worst frame of 17, and 11.9 does not
  with one of 14. A heavy step (a sweep, a generation, a table built) is cut down or spread over several.
- The estimate from the instructions counted was right for `life` (5.3 to 5.6 ms said, 5.3 to 5.6 measured; its worst
  frame said 9.5 to 10.5, measured 8.3 to 8.9) and twice too kind for the Earth (1.4 to 1.9 ms said, 0.6 measured).

An estimate from the instructions counted is not a measurement: right within 1 ms for `koi`, `orrery` and `fretboard`,
it said 7.3 ms for `getaway` by night, which takes 11.2.

A port from a smaller display is **redrawn for its size**, not scaled: the Zillominee's effects, in floats and often
supersampled, would take 12 to 50 ms each at 192 x 64.

## What costs

| What | Cost on the ESP32 / ESP32-S3 | Instead |
|---|---|---|
| integer add, multiply, shift, compare; a table read | about a cycle | the inner loop's material |
| float add, multiply | a few cycles (single-precision FPU) | fine, in moderation |
| float / int conversion | a few cycles | once per row or per object, not per pixel and per object |
| float division, `std::sqrt` | 75 and 89 cycles in a loop on the ESP32-S3: a library call each, around which no float stays in a register | `fx::divide`, `fx::sqrt` (42 and 46 cycles, the same float: 800 000 values compared on the chip); better, a table of inverses or of distances, or squared distances compared |
| `double`, a literal without `f` (`0.5`) | computed in software | `0.5f`; never `double` in an effect |
| `std::floor`, `std::fmod` | a call into newlib | `fx::floor` (the same float, no call) |
| `std::sin`, `cos`, `exp`, `pow`, `atan2`, `log` | hundreds of cycles, and **not the same float** on the ESP32, the PC and WebAssembly | forbidden: the sine table, `fx::turn_of` and `fx::angle_of` (the quick and the fine arctangent), `fx::decay` (e^-x), a table written out |
| 64-bit division or modulo | a library call on a 32-bit CPU | once per frame, not per pixel |
| a small helper in the inner loop, under `-Os` | a real function call | `hot.h` (below) |
| `std::memcpy` of four bytes (the portable way to read a word) | a real call in ESP-IDF's builds, one instruction on the PC | `fx::load4`, `fx::store4` (below) |
| `canvas.set(x, y, c)` per pixel | a call and a bounds check | write `canvas.data()` (below) |
| per pixel, a loop over N objects | N x the pixel count | each object drawn only within its reach |
| supersampling n x n | everything inside paid n^2 times | one sample per pixel: a 192 x 64 pixel is finer than the Zillominee's 2 x 2 samples per LED |
| a per-pixel float buffer | 48 KB at 192 x 64 | `uint16_t` or `uint8_t` in fixed point |

Integer and table code is cheap: the Zillominee's fire, all integers, takes 2.8 ms on 875 LEDs; Megazillo's plasma
on an 8-bit sine table, 0.4 ms there, 5.2 ms on 12 288 pixels.

## How to make it cheaper

In order of what to try first. Most keep the pixels identical (an optimisation of an existing effect must: see
"Checking" below).

1. **`hot.h` first.** The first line of every effect source file is `#include "../zilloscope_fx/hot.h"`: the file is
   compiled with `-O2` in ESPHome's `-Os` firmware (GCC only; same pixels, `-ffp-contract=off` still holds). Aurora
   11.9 -> 7.6 ms, sapin 1.8 -> 0.65 ms; flash +37 KB for the Zillominee's 21 effects.
2. **Out of the pixel loop, what does not depend on the pixel.** Per frame (phases, positions), per row, per column,
   per diagonal (`x + y`): a table filled before the loop. A term `wave(x * k + p)` is a table per column; a sum of
   terms of x, of y and of x + y is three tables (Megazillo's and the Zillominee's neon plasma).
3. **Tables computed once in `start()`**, for what depends on no time:
   - the sine table (next section);
   - distances: `sqrt(dx^2 + dy^2)` for every |dx|, |dy| of the display, in `uint16_t` (24 KB at 192 x 64), read
     around a centre that **stays on a pixel** (no `sqrt` per pixel). Not around one that drifts: rounded to a pixel,
     it steps, and all that is drawn from it jerks. The neon plasma's rings did so until 2026-12-25: their centre
     stepped 10 times a second, and those frames changed three times as much as the others. They now take a `sqrt` per
     pixel (of a table of dx^2 per column plus the row's dy^2) and read one turn of their wave, 1024 steps built in
     `start()`: about 15 % more on the PC, not measured on the board yet;
   - inverses: `1 / (d^2 + c)` by steps of d^2 (the lava lamp's blobs: no division per pixel);
   - and, each frame, a table **per distance** of what depends only on the distance: the warp's tunnel sums its
     eight rings' light per 1/16 pixel of distance (a few hundred entries), then each pixel reads its distance and
     adds that light (3.6 ms with the tunnel, 2.9 without, instead of eight rings per pixel);
   - colours: a lookup table from a value to its colour and its blend (the lava's wax: 1024 levels of the field),
     a palette (`fx::gradient`).
4. **Integers in the inner loop**, in fixed point: a weight x 64 times an inverse x 32768, `>> 11`; a blend
   `(a * (256 - k) + b * k) >> 8`. Floats stay outside the loop (per row, per object).
5. **Only where it matters.** An object drawn only within its reach, row by row over the columns of that row (one
   `sqrt` per row and per object gives the span of a circle), the far contributions left out when they are below
   what shows (the lava: under 0.06 of a field whose edge is at 0.8). Skip a `sqrt` when the squared distance
   already decides (`if (q >= r * r) return ...;`). A scene wider than the screen (the aquarium's world of 512 pixels)
   draws only what is within reach of the screen: 11.9 → 7.4 ms with the water done row by row.
6. **What changes slowly, at a lower resolution.** The neon's colour drifts over 200 pixels: one per 4 x 4 block,
   multiplied by the line's brightness per pixel. The aquarium's water colour, per block of 4 columns and per row;
   its caustics, from smooth tiles, per pair of columns.
7. **Write the canvas directly**: `uint8_t *o = canvas.data();`, then `o[0] = r, o[1] = g, o[2] = b; o += 3` along
   the rows (or the pen, `fx::Pen`). 0.7 ms saved on the lava lamp's 12 288 pixels. On the ESP32-S3 even a near copy costs
   about 40 cycles per pixel once it reads a few fields per column and tests a branch or two: fewer tests and loads per
   pixel is what pays. The aquarium's rows above the sand go by blocks of 4 columns that share their colour and
   their caustics, with the sand's test left to the rows that have sand: 5.9 → 5.1 ms, the same pixels.
   (`__restrict` on the row pointer changed nothing there: the time was the work, not reloads.)
   **Four bytes at once**: a board or a mask of one byte per cell is read by words, `fx::load4(p)` (`p` a multiple of
   4), to skip four empty cells with one test, and two bytes are summed in one word (the halo of `life.cpp`). Not with
   `std::memcpy`: it stays a function call in ESP-IDF's builds, invisible on the PC. The Game of Life's colonies on
   Megazillo, in its loop: 15.3 -> 8.9 ms, a generation of 12 288 cells 4.5 -> 1.1 ms, by that change alone.
8. **Stateless and hashed**: a particle's position as a function of the time and of a hash of its cycle
   (Megazillo's `cycles.h`, the Zillominee's `kit::hashf`) costs nothing to replay, and keeps the mirrors' short
   memory; a simulation stepped frame by frame costs its catch-up when it starts (the fire's first frame).
9. **Last, a coarser grid** for a smooth field (cells of 2 x 2 pixels, interpolated): it changes the picture, and
   the steps above usually give as much. The lava lamp: 14.6 ms -> 5.9 ms on a 2 x 2 grid, 5.8 ms at full
   resolution with steps 3 to 5 and 7.
10. **A body that turns** (Megazillo's `koi`: a carp, 26 bones along its way): rows of points across it, 0.66
   pixel apart at most so that no pixel is missed. That is more than two points a pixel: a mask of bits, in a box around
   the body, keeps the first one, and the pixels found go in a list, which serves for the shadow, then for the body. What
   a pixel looks like is worked out in a second loop, for those that are kept. The ways of eight such bodies are worked
   out again at every frame, from points at fixed times: nothing to keep, nothing to replay.
11. **A globe that turns** (Megazillo's `orrery`): no root, no arcsine and no division per pixel. Three tables of a
   sphere, made in `start()`: the arcsine, the inverse of a parallel's radius, the height by squared distance; a pixel
   of a disc of any size gives with them its latitude, its longitude and its light. When only the ground moves (its low
   orbit), one more table keeps where each pixel of the display looks on the map, and a frame just adds the longitude.
   Seen from near, one globe hides the others: the columns that the nearest ones cover for good are worked out first,
   row by row, and neither the sky nor what is behind them is drawn there. A row of a disc goes through short loops,
   each a function that is not inlined (where it looks, its colours, its light), over a small line of colours: the Sun
   went from about 180 instructions a pixel to 102. The colours are kept in the order of the canvas's bytes: four pixels
   are three words.
12. **A map too long to paint in one frame** is painted ahead: a byte a pixel, an index into a palette, in PSRAM. Each
   step has a budget of work, not of rows (a row of a world with six levels of noise costs more than a row of a bare
   one: count the instructions of each), and the maps go in the order in which the scene needs them, those that can wait
   after the heavy steps. A native test counts the maps that come late: none.
   What starts in the middle, a mirror that joins, paints at once what it needs: its first frame is the dear one. The
   display always starts at the beginning: `koi` spreads its first painting over the steps where nothing is seen yet.
13. **Many layers over the whole display: band after band** (Megazillo's `koi`). The canvas is in PSRAM, behind a data
   cache of 32 KB, in lines of 32 bytes; at 192 x 64 a frame takes 36 KB. A layer over the whole display pushes the one
   before it out of the cache, and each layer reads and writes all of the PSRAM again. All the layers of 16 rows, then
   those of the next 16: what a band reads and writes stays in the cache (`koi_band.h`: the same pen, that keeps to its
   rows). What does not depend on the band is worked out once, before them. The tables that are read all along a frame go
   in blocks of less than 16 KB, which `new` takes from the internal memory. The PSRAM lines of a frame of `koi`, by a
   model of the cache: 5,300 to 10,200 before, by the hour, 3,900 now at any hour.
14. **A city from the sky, at a zoom that moves** (Megazillo's `getaway`): no picture of it, which would take 2 MB,
   and nothing prepared at a zoom, since it changes at every step.
   - *The ground*: the streets go along the axes, so what a pixel shows follows from its column and from its row. Each
     is looked at once a frame; the few kinds of rows give a line of the display each; a pixel is then a byte of that
     line, a grain and a shadow, read in one table of colours.
   - *What leans*: along a line parallel to the foot of a wall, the height and the scale are the same: one division a
     line, then whole numbers. The roofs go by spans of one material. The ground under a roof is not drawn: a mask of
     bits, filled before it, tells which.
   - *What is thinner than a pixel* (road markings, the storeys of a wall, an edge, a joint) blinks when the zoom
     moves, if a pixel shows what is at its middle. It keeps its part of the pixel instead, worked out once a line, or
     at the two ends of a span, never for each pixel.
   - *What is only read now and then* (the plan of a city, of a way: 56 KB, twice) is one block with its arrays
     inside, and goes to the PSRAM; as several lists of less than 16 KB each, it took 60 KB more of the internal
     memory, which the Wi-Fi and the panels' driver need. What is read for each pixel stays in blocks of less than 16
     KB.
15. **A board in perspective, always at the same place** (Megazillo's `fretboard`: the neck of a guitar whose notes come
   towards us). Only what lies on it moves: which cell of the board a pixel shows is a table made in `start()`, a byte a
   pixel. A frame colours 48 cells a row, 12 instructions each (39 when a light runs along the board), then copies them,
   one read of the table a pixel. And what always hides the same pixels says so once, by row, from which column to which:
   the wall, the beams and the crowd are not drawn there, a quarter of the display that nobody would see.
16. **Cartoon figures with an outline** (Megazillo's `ducks`, in `toon.h`): shapes described once a pose, baked into a
   picture of a byte a pixel, which is all that the frame draws. The mock-up asked each of the 9 points of a pixel how
   far it was from each shape; here a row of points is made of the spans of the shapes, two or three square roots a
   shape and a row, and the 9 points then vote. Three things keep the bakes few:
   - *poses in whole numbers* (a tilt by steps, eight beats of a wing): the picture serves as long as the pose is the
     same, and a picture that is a function of the pose alone needs nothing from the frames before;
   - *no two poses in the same step*: dancers on the beat all change at once. Each is a step or two behind the one
     before it, which nobody sees: the 99th centile of a frame went from 438 to 235 us on the PC, the same average
     (the portraits, 440 to 250). On the device, 6.0 to 9.2 ms on average according to the style, and the frames that
     bake are the longest, 17 to 22 ms: over the budget for a frame on its own, but no step late in 90 s of each;
   - *what never changes* (clouds) is baked in `start()`.

   Figures that sway all the time have no pose twice. Megazillo's `beach` holds each pose for 4 steps instead, the figures
   in turn, and stamps the picture at its place of the moment, so that what moves across the display stays smooth
   (`pose_of()`, `Figure::due()` in `beach_kit.h`). The time of a pose is a function of the step alone, so a mirror that
   joins late bakes the same one. With Nessie on the display, her three scenes take 112, 155 and 122 us on average on the
   PC, against 146 for the ducks' squadron in the same run; not measured on the device.

### Heavy shapes: redrawn one step in two, in turn

Megazillo's llamas are volumes with a depth, drawn into sprites. The shapes are drawn again one step in two only, the
herd on the odd steps and the head of the close-up on the even ones; what moves (the place where a sprite is stamped)
still moves at every step. The step to draw is computed from the time, not kept from the previous frame, so that a frame
drawn alone stays the same as the one played.

On the display, the steps that draw the head took 16.6 ms on average (17.5 for the wool), then 13.6 (15.2) at identical
pixels:
- *three rows of depth, not the whole picture*: the head's depth buffer took 33 KB, more than the data cache (32 KB). The
  picture is made row by row, each row by the shapes that reach it, and only its neighbours are kept, for the edges;
- *the colour of a shape worked out once*, unless a pattern makes it depend on the place;
- *`fx::sqrt` and `fx::divide`*: their library calls also sent to the stack all that the loop held in registers;
- *a sprite kept as long as its pose is the same*: a llama that grazes does not move for seconds.

Its memory: a block of less than 16 KB goes to the internal memory, and each llama of the herd took 10.5 KB of it. The
sprites are now one block, which goes to the PSRAM: 15 KB of internal memory in place of 71.

The heaviest left is the close-up of a llama that spits: its head, the jet and the water on the glass take 11 to 18 ms a
step, and 25 to 38 steps of 304 were late in the 10 s around it (`llamas`, `llamas_wool`).

### Worked example: Megazillo's lava lamp

Thirteen blobs of wax, a metaball field (each blob adds `r^2 / (d^2 + 0.5)`), the wax's colour by the field's value.

| Version | ESP32-S3 |
|---|---|
| per pixel, every blob: floats, a division, `canvas.set` | 14.6 ms |
| each blob only within 16 units, per row the span of its circle; d^2 from per-column and per-row integer squares; the inverse from a table; weight x inverse in fixed point; the colour from a 1024-level table; `canvas.data()` | 5.8 ms |

`projects/megazillo/esphome/components/megazillo_effects/plasma.cpp`, `lava_`.

## The sine table

Never `std::sin` in an effect: it is slow and does not give the same float on the three platforms. The core's table
does both jobs (`fx.h`):

| Helper | What |
|---|---|
| `fx::isin(a)`, `fx::icos(a)` | a float sine, 256 steps per turn, `a` any `int` (`a & 255`: the wrap is free) |
| `fx::isin8(a)` | the same, -127..127, for integer code |
| `fx::wave(a)` | the table read between its steps, at a fractional angle (smooth motion) |
| `fx::sin_phase(phase, period)`, `fx::cos_phase` | the sine of a time: `phase / period` of a turn, exact for any uptime (a 64-bit time, no wrap) |
| `fx::tmul(now, num, den)` | `now * num / den` on a millisecond time, exact |

- **Angles as integers**: 256 per turn, in a `uint8_t` or an `int` masked by 255: adding a phase and wrapping cost
  nothing. Megazillo's plasma keeps its own 8-bit table (`uint8_t(127.5 + 127.5 * fx::isin(i))`, built in `start()`)
  and works only in `uint8_t`.
- **Time as a phase, not a float**: `now_ms / 1500.0f` loses its fraction after a few days. `fx::sin_phase(now,
  period)`, or an integer phase kept within a turn (`now * rate / 1000 % 256000` in thousandths of a step, the
  plasmas' `phase()`), stays exact.
- **A table per row or column of a wave**, filled each frame, replaces one `wave()` per pixel (item 2 above).

## Integer types

`uint32_t` is `unsigned long` on the ESP32 and the ESP32-S3 (ESP-IDF 5), `unsigned int` on the PC and in WebAssembly:
`std::min(t, 7000u)` builds natively and fails for the device. `fx::min` / `fx::max` take two integers of different
types (the bench firmware catches the others: it builds the effects for the chip).

## Measure, cheapest first

1. **On the PC** (seconds, no hardware):

   ```bash
   tools/bench_effects.py <project> [effect ...]
   ```

   Builds the working tree's effects and the last commit's side by side and renders each effect alone (1000 steps
   from 0 ms, a day and 23 days): whether its frames changed (a hash of every frame; exit 1 when they did) and the
   render time before and after. An effect named but not in the YAML is the project's type of that name, with its
   default options. The PC is 40 to 200 times faster than the ESP32 (more so on float code): use it to compare two
   versions, not for the budget.

   To choose between two ways of writing a loop, read what the chip's compiler makes of it (`xtensa-esp32s3-elf-g++`
   and `xtensa-esp32s3-elf-objdump -d -C`, in the ESP-IDF that ESPHome installs) and count the instructions of a turn.
   Those of the PC flatter the loops of tables: x86 reads a table inside an addition, the ESP32 works out the address,
   then reads, then adds. The bed of `koi`, whose light comes from tables: 90 instructions for 4 pixels on the PC, 121
   on the chip. To count a whole frame: the chip's emulator (Espressif's QEMU, `-d exec,nochain,in_asm`) runs the code
   that is compiled for it and lists the blocks it goes through. `orrery`, fitted to its times on the display: about
   1.75 cycles an instruction, 12 ms for 1.6 million. What reading its loops taught, at identical pixels:
   - the chip has about 14 registers for a loop. One that needs more reads and writes the stack at every turn: two loops
     in a row, with a small buffer on the stack between them, are cheaper than one (the bed and its light: 99);
   - the compiler works ahead: what follows an `if` is computed before the test, whether it is needed or not.
     `__builtin_expect` for the way that skips it, or a loop of its own for what is kept (the points of the carps);
   - an unaligned word is two aligned ones and a funnel shift: `n ? a >> n | b << (32 - n) : a`, `n` from 0 to 31, is
     three instructions (`fx::load4` wants a multiple of 4);
   - two small numbers in a word are multiplied, or added, at once: red and blue 16 bits apart, two angles of 16 bits;
   - what is the same on both sides of a middle (a halo, a ring) is worked out once for two pixels.

2. **On a board of the display's chip** (a bare ESP32 DevKit for the Zillominee; for Megazillo an ESP32-S3, its own
   board before it is in service), by USB:

   ```bash
   tools/bench_effects.py <project> [effect ...] --port /dev/ttyUSB0
   ```

   A plain ESP-IDF firmware (`tools/effect_bench/board/`): no ESPHome, no LEDs, no network, the effects' code built
   with the ESP-IDF ESPHome installs and the display's settings (`-Os`, 240 MHz, no fused multiply-add; the chip's
   own in `sdkconfig.defaults.<chip>`: flash in DIO at 40 MHz on the ESP32, octal flash and PSRAM at 80 MHz on the
   ESP32-S3). The chip is the one of the project's hardware YAML (`--chip esp32s3` to force it). It prints the render
   time of the computation alone, and whether the chip draws the same frames as the PC (it did for every effect of
   both projects). About 15 % under the times in the device's loop. It flashes the board: a test board, never a
   display in use. On WSL, attach it first (`usbipd attach --wsl --busid <id>`); the ESP32-S3's console is the chip's
   own USB (`/dev/ttyACM0`), which disappears at each reset: attach it with `--auto-attach`. Compile an ESP32 display
   once before, for ESPHome to install its ESP-IDF.

3. **On the display**, last, with the user's agreement (it means flashing it): a measurement build with
   `effect_timing: true` in the `zilloscope:` block (Megazillo has a file for it, `megazillo-timing.yaml`, with every
   effect of the project) logs every 10 s the running effect's render times and the loop
   ticks that caught up steps; then

   ```bash
   tools/measure_effects.py projects/zillominee/esphome/devices/zillominee-esp32.yaml [effect ...] --seconds 35
   ```

   switches the display to each effect through ESPHome's API, reads those lines and puts the mode back. Outside the
   effects mode the lines time the mode shown (`mode:<name>`, its view): `--mode <mode> ...` measures modes instead
   (a view is drawn at every step too, within the same budget). The option
   is the device's alone (the fingerprint does not change). Flash the regular firmware afterwards (built from the
   last commit: a `git worktree` of HEAD when the working tree has changes).

## Checking

An optimisation of an existing effect keeps its pixels. The rule that keeps them: compute once what depends only on
a row, a column or the frame, **with the very same float expression, its operands in the same order**. A table of
`wave(x * k + p)` per column gives the same floats as computing it per pixel; `a + b + c` summed in another order does
not.

Then `tools/bench_effects.py <project>` says `same` for every effect, the pixel witnesses of `tools/run_tests.py`
stay identical, and `tools/simulator.py <project> test mirror` shows no difference. A new effect has no reference
yet: its first C++ version is the reference, the bench's `frames vs PC` must say `same`.

### What worked, at identical pixels

Measured on the test board, before -> after (the Zillominee, `-Os` then `hot.h`):

| Effect | Before | After | How |
|---|---|---|---|
| sunset (4 variants) | 23 to 27 ms | 4.3 to 5.5 ms | per sample row: palettes, the sun's stripes, the grid's depth, the sea's reflection; `sqrt` skipped when the squared distance already decides |
| plasma neon | 16 ms | 4.8 ms | tables of the waves of x, of y and of x + y (three of the field's four terms) |
| aurora | 16 ms | 7.6 ms | the sky per sample row; `hot.h` |
| aquarium, plasma rainbow | 8.6, 4.7 ms | 3.4, 2.0 ms | `fx::floor`; `hot.h` |
| the Zillominee's flyover (flights mode, an aircraft of 16 polygons, 4 x 4 samples per pixel) | 15.3 ms | 4.1 ms | each row of samples filled by spans, shape after shape (the edges' crossings of the row, in integers), instead of a point-in-polygon test per sample and shape; `hot.h` |

### Approximations: tried, not kept

They change pixels (the witnesses are then recorded again, `tools/run_tests.py --record-witness`, with the user's
agreement). Worth it only for a large gain:

- the fast inverse square root (one Newton step) instead of `std::sqrt`: invisible on the plasmas (1 to 2 levels,
  at most 15), visible on the sun's edge of sunset (up to 74 levels);
- aurora's inner loop in fixed point (heights x 256, colours x 4096): a third of the LEDs one level off (14 at
  most), 7.6 -> 6.1 ms only: the per-column waves, the sky and the frame's rounding stay in floats. A large gain
  would mean writing the effect in integers throughout, as the fire is.

## Writing a new effect

The `new-effect` skill (`.claude/skills/new-effect/`) goes through it: mock-ups, the kits, the rules, this sheet's
costs and stages. The developer guide's pages "An effect, step by step" and "Fast on the ESP32" (the
`zilloscope-docs` site) tell it to a reader.
