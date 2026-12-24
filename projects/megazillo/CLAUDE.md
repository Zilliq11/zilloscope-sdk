# Megazillo: instructions for Claude

Display project, 192 × 64, on the zilloscope core (`CLAUDE.md` at the root of the repository: its rules apply here).
Skeleton made by `tools/new_display.py` (skill `new-display`), then Megazillo's code taken from its original
repository (its local path, if any: the root's `CLAUDE.local.md`) and rewritten in the core's format (2026-11-27);
that original repository keeps the hardware, the studies and the history. Never compile nor flash without an
explicit request.

- Screens, views and effects of this size: `esphome/components/megazillo_screens/` (one core class per screen) and
  `megazillo_effects/` (namespace `megazillo`); one `<type>.cpp` / `<type>.h` file and one `register_<type>` function
  per effect; the project's palette in `megazillo_effects/palette.h`.
- YAML shared by the device and the simulator: `esphome/devices/megazillo.yaml`; hardware: `megazillo-waveshare.yaml`
  (secrets `wifi_ssid`, `wifi_password`, `megazillo_api_key`, never read).
- Measurement firmware: `megazillo-timing.yaml`, which holds every effect; one that leaves `megazillo.yaml` goes there
  (`tests/tools/test_timing.py`).
- The names of the effects set their randomness: changing them changes their pictures.
- Witness: `tools/run_tests.py` (see `README.md`); a difference with `megazillo-port.witness` is a regression, or a
  deliberate change: then `tools/run_tests.py --record-witness`.
- Code in the core's format: qualified `zilloscope::` headers, `using namespace zilloscope;` only in the `.cpp`
  files; no `std::sin` / `cos` / `exp` (the ESP32 and WebAssembly round differently): `fx::isin`, `fx::sin_phase`,
  `fx::cos_phase` or a table written out.
- Simulator: skill `simulator` (`tools/simulator.py megazillo build`, `run`, `test`); ports in
  `esphome/devices/megazillo.simulator.json`.
- Effects: skill `new-effect`, and the core's sheet on fast effects, `components/zilloscope_fx/PERFORMANCE.md`, read
  before designing one: 12 288 pixels on an ESP32-S3, aim under 12 ms per frame (the bench firmware runs on
  Megazillo's own board, `tools/bench_effects.py megazillo ... --port /dev/ttyACM0`).
- Language: as the root's `CLAUDE.md` says.
