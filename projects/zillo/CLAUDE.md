# Zilloscope: instructions for Claude

Display project, 32 × 8, on the zilloscope core (`CLAUDE.md` at the root of the repository: its rules apply here).
Skeleton made by `tools/new_display.py` (skill `new-display`).

- Screens, views and effects of this size: `esphome/components/zillo_screens/` and `zillo_effects/`
  (namespace `zillo`); one `<type>.cpp` / `<type>.h` file and one `register_<type>` function per effect; they draw
  with `zillo_effects/pen.h`, the core's pen of pixel art at this size.
- YAML shared by the device and the simulator: `esphome/devices/zillo.yaml`; the hardware in a separate file.
- Simulator: skill `simulator` (`tools/simulator.py zillo build`, `run`, `test`); ports in
  `esphome/devices/zillo.simulator.json`.
- Effects: skill `new-effect`, and the core's sheet on fast effects, `components/zilloscope_fx/PERFORMANCE.md`, read
  before designing one (what costs on the ESP32, how to make it cheaper, the measurement on the display's chip).
- Language: as the root's `CLAUDE.md` says.
