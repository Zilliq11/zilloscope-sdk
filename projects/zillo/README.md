# Zilloscope

A 32 × 8 display on the zilloscope core. Skeleton made by `tools/new_display.py`: the screens are placeholders (one
`zillo_screen` type for every slot), a single example effect (`gradient`).

| Folder | Content |
|---|---|
| `esphome/components/zillo_screens/` | screens (one per slot), notification, views of the modes |
| `esphome/components/zillo_effects/` | effects, a pair of files per effect; `pen.h`, the core's pen at this size |
| `esphome/devices/zillo.yaml` | shared YAML: screens, modes, effects, entities seen by Home Assistant |
| `esphome/devices/zillo.simulator.json` | ports of the simulator, mDNS, look of the LEDs |

To do: draw the screens, add the effects, write the hardware's YAML, then the Home Assistant dashboard and the add-on's
entry (skill `new-display`).
