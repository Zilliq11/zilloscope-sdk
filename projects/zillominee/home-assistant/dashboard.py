#!/usr/bin/env python3
"""Writes build/dashboards/zillominee.yaml: the Zillominee's Home Assistant dashboard, laid out like Megazillo's, with
one view for the real device (first) and one for its simulator. Both views come from the same template; only the
entities and the ESPHome service prefix differ. The effects are read from esphome/devices/zillominee.yaml.

The labels are in the language of --lang, else of ZS_LANG (.env), else English; the layout and the translations are
in tools/zstool/dashboard.py, shared with the other projects.

Usage: dashboard.py [--json] [--lang en|fr] (YAML by default, JSON for lovelace/config/save)."""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[2] / "tools"))
from zstool import dashboard  # noqa: E402

DEVICE_YAML = HERE.parent / "esphome" / "devices" / "zillominee.yaml"
SIMULATOR_JSON = HERE.parent / "esphome" / "devices" / "zillominee.simulator.json"
SIMULATOR = dashboard.simulator_pages(SIMULATOR_JSON)

# Each view: the card's device (its name in Home Assistant: the entities' IDs are made of it and of the names the
# YAML gives them, tools/zstool/dashboard.py), the relay stream, the ESPHome service prefix, the display's web page.
VIEWS = [
    {
        "kind": "device",
        "device": "Zillominee",
        "stream": "zillominee",
        "services": "zillominee",
        "web": dashboard.device_page("zillominee"),
        "brightness": "light.zillominee_matrix",  # the device's brightness is its light's
    },
    {
        "kind": "simulator",
        "device": "Zillominee Simulator",
        "stream": "zillominee_sim",
        "services": "zillominee_sim",
        "simulator": SIMULATOR,
        "web": dashboard.simulator_web_page(SIMULATOR_JSON),
    },
]

# The mode buttons: (mode, label in tools/zstool/dashboard.py's LABELS, icon).
MODES = [("time", "time", "mdi:clock-outline"), ("meteo", "weather", "mdi:weather-partly-cloudy"),
         ("effects", "effects", "mdi:auto-fix")]

EFFECT_ICONS = {
    "feu": "mdi:fire",
    "aquarium": "mdi:fishbowl-outline",
    "sapin": "mdi:pine-tree",
    "neige": "mdi:snowflake",
    "aliens": "mdi:alien",
    "aurora": "mdi:weather-night",
    "matrice": "mdi:matrix",
    "matrice_glyphes": "mdi:format-letter-matches",
    "matrice_origine": "mdi:history",
    "plasma": "mdi:blur",
    "plasma_arc_en_ciel": "mdi:looks",
    "plasma_lave": "mdi:lava-lamp",
    "plasma_neon": "mdi:lightbulb-fluorescent-tube-outline",
    "warp": "mdi:rocket-launch",
    "hyperespace": "mdi:star-shooting",
    "warp_tunnel": "mdi:tunnel",
    "warp_arc_en_ciel": "mdi:looks",
    "sunset": "mdi:weather-sunset",
    "sunset_coucher": "mdi:weather-sunset-down",
    "sunset_ville": "mdi:city",
    "sunset_mer": "mdi:waves",
    "briques": "mdi:wall",
    "briques_duel": "mdi:table-tennis",
    "briques_images": "mdi:puzzle",
    "vie": "mdi:bacteria",
    "vie_mandala": "mdi:flower",
    "vie_machines": "mdi:grid",
}


if __name__ == "__main__":
    dashboard.main("Zillominee", VIEWS, MODES, EFFECT_ICONS, DEVICE_YAML)
