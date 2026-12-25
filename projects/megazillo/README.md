# Megazillo

A 192 × 64 wall display (6 HUB75 panels of 64 × 32, P2.5, a Waveshare ESP32-S3-RGB-Matrix board) on the zilloscope core.
Code taken on 2026-11-27 from Megazillo's original repository,
[docteurzoidberg/megazillo](https://github.com/docteurzoidberg/megazillo) (commit `41971da`), and rewritten in the
core's format: same drawings, same effects, same entity names. Without the git history, which stays in the original
repository; the hardware (enclosure designed in Fusion, printing, datasheets) and the studies stay there too. The
enclosure in 3D, assembled or exploded: [the mockup](https://docteurzoidberg.github.io/megazillo/?lang=en).

| Folder | Content |
|---|---|
| `esphome/components/megazillo_screens/` | one core screen per file: `splash` (the falling title), `waiting` (the radar), `notification`, `ota_stream` (OTA with its progress, waiting for and live stream), `offline`; views `clock_view`, `weather_view` (with `weather_icons`), `tiles_view`, `media_view` and `flights_view`; the shared look in `style.h`; registration in `screens.cpp` |
| `esphome/components/megazillo_effects/` | the effect types, one per file (their options: [Megazillo's effects](https://docteurzoidberg.github.io/zilloscope-docs/user/projects/megazillo-effects)); `palette.h`, the legacy Zillominee palette, the project's own |
| `esphome/devices/megazillo.yaml` | shared YAML: screens, modes `clock`, `weather`, `effects`, `paint`, `tiles`, `media`, `flights`, the list of effects, the core's entities, the paint extension (`zilloscope_paint:`), the web page (`zilloscope_web:`), the capabilities |
| `esphome/devices/megazillo-waveshare.yaml` | hardware: ESP32-S3, octal PSRAM, `hub75` (with [esp-hub75 0.4.2](https://github.com/esphome-libs/esp-hub75/releases/tag/v0.4.2), which draws whole frames in DMA buffer order: at 8 bits, 13.7 ms a frame at the 16 MHz HUB75 clock instead of 29; for now from Megazillo's fork, with `HUB75_LSB_OE_WEIGHTING` and the same fast drawing above 8 bits, for 10 bits a colour: 236 levels instead of 33, until both are merged upstream), Wi-Fi, API, OTA, time, diagnostics (device only) |
| `esphome/devices/megazillo-timing.yaml` | the measurement firmware: the display's own, with every effect, those that the display leaves out too, and their render times in the log; compiled, it says whether everything fits in the flash |
| `esphome/devices/megazillo.simulator.json` | simulator: page 8773, E1.31 5588; the identity of the former simulator, which HA knows ("Megazillo Simulator": API 6054, MAC `02:4D:5A:00:00:01`, mDNS) |
| `home-assistant/` | `dashboard.py` writes `build/dashboards/megazillo.yaml` (out of git, addresses taken from the root's `.env`; labels in the language of `--lang` or `ZS_LANG`), HA's "Megazillo" dashboard (`/lovelace-tests`), one view for the device (`device: Megazillo`, relay `/ws/megazillo`) and one for its simulator (`device: Megazillo Simulator`, relay `/ws/megazillo_sim`): the `zilloscope-card` card, commands, modes, effects |
| `tests/witness/` | `scenario.txt` and `megazillo-port.witness`, the port's witness |

## Witness

`tools/run_tests.py` replays the scenario (5,305 steps) on the core's controller (`tests/witness_test.cpp`, configured
by `megazillo.yaml`) and compares each frame with `megazillo-port.witness`: any difference fails the test.
After a deliberate change of a drawing: `tools/run_tests.py --record-witness`. The rendering did not have to stay
identical to the former firmware's (decision of 2026-11-27). Moving to the core, 17 sections of the scenario moved
away from it. The witness recorded on the former firmware, `megazillo.witness`, was used to list them; it was removed
on 2026-11-29 and stays in the git history. The differences:

| Sections | Cause |
|---|---|
| boot (`boot_syncing`, `boot_starting`, `splash`) | the core's order: the title first, then the radar if it has to wait |
| `effect_snow`, `effect_aliens`, `effect_sunset` | the core's sine table written out (Megazillo computed it in float); checked: identical with the former computation |
| `effect_aurora` | the same table, and the curtains' attenuation written out instead of `std::exp` |
| weather icons (`weather_sunny`, `partlycloudy`, `rainy`, `pouring`, `snowy`, `lightning_rainy`, `fog`) | `fx::sin_phase` / `cos_phase` instead of `std::sin` / `std::cos` |
| `weather_unavailable`, and the weather of `stream_terminated` | the core's weather mode reads "unavailable" as missing: "--" instead of "UNAVAILABLE" |
| `ota` | the screen shows the progress and the result the core gives it (`UPDATED`, `FAILED`) |

Re-recorded since:

| Date | Sections | Cause |
|---|---|---|
| 2026-12-02 | the precipitation of `weather_rainy`, `weather_pouring`, `weather_snowy`, `weather_snowy_rainy`, `weather_lightning_rainy` | the time in 64 bits (no overflow after 49 days) |
| 2026-12-02 | `effects_first`, `effect_fire`, `effect_bubbles`, `effect_snow`, `effect_matrix`, `effect_trees`, `effect_aliens`, `effect_warp`, `effect_fire_fine`, `effect_fire_coarse`, `effect_next`, `effect_previous` | the effects drawn from the time, for a mirror joining late (section below) |
| 2026-12-06 | `effect_next` | `marbles` after `fire_coarse` in the list: the next effect is it (its unavailable screen, no IMU in the scenario), no longer `fire` |

No more calls to `std::sin`, `std::cos` or `std::exp`: the ESP32 and the WebAssembly mirrors compute the same pixels.

## A mirror joining late

`tests/join_test.cpp` (`tools/run_tests.py`) runs each effect 4,000 steps on the device, then has a fresh mirror
follow it: it must draw the same pixels. A late mirror replays only the last minute of an effect
(`kMaxCatchUpSteps`), so an effect may not keep a state from further back: a random draw at each step, a position
summed since the start, the next event drawn when the last one ended. Megazillo's effects draw what moves from the
time since their start and from a seed taken at their start (`megazillo_effects/cycles.h`):

- `fire`: each step of the heat draws from a generator of its own, numbered from the time; the heat is the sum of the
  last rows' steps only, which a late mirror runs too. The sparks rise each once per 3.2 s.
- `bubbles`, the flakes of `snow` and `trees`, the stars of `warp`: each keeps its speed, and starts again (at the
  bottom, the top, depth 1) at another place each time, a place drawn from its number of passes.
- `matrix`: each column falls once per period of its own (3 to 8 s); a cell's brightness is the time since the head
  passed it.
- the sleigh of `snow` and the saucer of `aliens` cross once per 26 s cycle, at a time drawn for the cycle (the first
  at 2.5 s and 4 s); the Kriks walk from one spot to the next once per 9 s cycle.

These effects drew from their past until 2026-12-02: a card opened while one of them ran showed another scene than
the display. Their look changed little (same speeds, sizes and colours); the sleigh and the saucer now come back
about every 26 s instead of 18 to 27 s and 18 to 26 s.

## In Home Assistant

- **Device**: the ESPHome device "Megazillo" (`megazillo.local`): entities `*.megazillo_*`, services
  `esphome.megazillo_*`, the media player `media_player.megazillo_speaker`.
- **Simulator**: an ESPHome device "Megazillo Simulator" (name, MAC and port from
  `esphome/devices/megazillo.simulator.json`): entities `*.megazillo_simulator_*`, services `esphome.megazillo_sim_*`.
- **Card**: `custom:zilloscope-card` and the mirror module `megazillo.js` (`tools/deploy_card.py`).
- **"Zilloscope Cast" add-on**: one entry per display in `displays`, for example `Megazillo` (universes 1 to 73) and
  `Megazillo Sim` (the simulator, E1.31 port 5588 of the PC); one DLNA player for each.
