#!/usr/bin/env python3
"""Writes build/dashboards/megazillo.yaml: Megazillo's Home Assistant dashboard (the "Megazillo" dashboard,
lovelace-tests), laid out like the Zillominee's, with one view per entry of VIEWS: the real device (the megazillo_*
entities, the esphome.megazillo_* services) and its simulator. The effects are read from esphome/devices/megazillo.yaml.

The labels are in the language of --lang, else of ZS_LANG (.env), else English; the layout and the translations are
in tools/zstool/dashboard.py, shared with the other projects.

Usage: dashboard.py [--json] [--lang en|fr] (YAML by default, JSON for lovelace/config/save)."""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[2] / "tools"))
from zstool import dashboard  # noqa: E402

DEVICE_YAML = HERE.parent / "esphome" / "devices" / "megazillo.yaml"
SIMULATOR_JSON = HERE.parent / "esphome" / "devices" / "megazillo.simulator.json"
SIMULATOR = dashboard.simulator_pages(SIMULATOR_JSON)

# Each view: the card's device (its name in Home Assistant: the entities' IDs are made of it and of the names the
# YAML gives them, tools/zstool/dashboard.py), the relay stream, the ESPHome service prefix, the display's web page.
VIEWS = [
    {
        "kind": "device",
        "device": "Megazillo",
        "stream": "megazillo",
        "services": "megazillo",
        "web": dashboard.device_page("megazillo"),
    },
    {
        "kind": "simulator",
        "device": "Megazillo Simulator",
        "stream": "megazillo_sim",
        "services": "megazillo_sim",
        "simulator": SIMULATOR,
        "web": dashboard.simulator_web_page(SIMULATOR_JSON),
    },
]

# The mode buttons: (mode, label in tools/zstool/dashboard.py's LABELS, icon).
MODES = [("clock", "clock", "mdi:clock-outline"), ("weather", "weather", "mdi:weather-partly-cloudy"),
         ("effects", "effects", "mdi:auto-fix")]

EFFECT_ICONS = {
    "fire": "mdi:fire",
    "bubbles": "mdi:chart-bubble",
    "aquarium": "mdi:fish",
    "aquarium_full": "mdi:jellyfish",
    "snow": "mdi:snowflake",
    "crystals": "mdi:snowflake-variant",
    "matrix": "mdi:matrix",
    "matrix_origin": "mdi:view-column",
    "trees": "mdi:pine-tree",
    "aliens": "mdi:alien",
    "aurora": "mdi:weather-night",
    "warp": "mdi:rocket-launch",
    "hyperspace": "mdi:star-shooting",
    "warp_tunnel": "mdi:tunnel",
    "warp_rainbow": "mdi:looks",
    "warp_ludicrous": "mdi:checkerboard",
    "sunset": "mdi:weather-sunset",
    "sunset_cycle": "mdi:weather-sunset-down",
    "sunset_city": "mdi:city",
    "sunset_sea": "mdi:waves",
    "sunset_all": "mdi:weather-night",
    "plasma": "mdi:blur",
    "plasma_lava": "mdi:lava-lamp",
    "plasma_neon": "mdi:sine-wave",
    "fire_fine": "mdi:fire-circle",
    "fire_coarse": "mdi:campfire",
    "marbles": "mdi:billiards",
    "bricks": "mdi:wall",
    "bricks_duel": "mdi:table-tennis",
    "bricks_pictures": "mdi:puzzle",
    "life": "mdi:bacteria",
    "life_mandala": "mdi:flower",
    "life_machines": "mdi:grid",
    "plumber": "mdi:gamepad-variant",
    "meteors": "mdi:rocket-launch",
    "meteors_neon": "mdi:grid-large",
    "meteors_relief": "mdi:meteor",
    "meteors_deep": "mdi:radar",
    "shooter": "mdi:rocket",
    "shooter_shadows": "mdi:weather-sunset-up",
    "train": "mdi:train",
    "train_steam": "mdi:smoke",
    "train_bullet": "mdi:train-variant",
    "train_freight": "mdi:train-car-container",
    "train_night": "mdi:weather-night",
    "train_frontier": "mdi:cactus",
    "train_metro": "mdi:city-variant",
    "bombers": "mdi:bomb",
    "bombers_dark": "mdi:flashlight",
    "screensavers": "mdi:television-classic",
    "marble_run": "mdi:ferris-wheel",
    "marble_run_neon": "mdi:led-strip-variant",
    "marble_run_close_up": "mdi:magnify-plus-outline",
    "fireworks": "mdi:firework",
    "fireworks_new_year": "mdi:party-popper",
    "fireworks_close_up": "mdi:creation",
    "racer": "mdi:car-convertible",
    "racer_motorbike": "mdi:motorbike",
    "racer_formula": "mdi:flag-checkered",
    "gold_runner": "mdi:gold",
    "gold_runner_close_up": "mdi:run-fast",
    "gold_runner_retro": "mdi:controller-classic",
    "lightbikes": "mdi:motorbike-electric",
    "lightbikes_arena": "mdi:stadium-variant",
    "lightbikes_behind": "mdi:road-variant",
    "speedster": "mdi:rabbit",
    "speedster_course": "mdi:rabbit-variant",
    "speedster_pipe": "mdi:pipe",
    "blocks": "mdi:toy-brick",
    "demons": "mdi:emoticon-devil",
    "tiny_racers": "mdi:go-kart",
    "muncher": "mdi:cookie",
    "muncher_retro": "mdi:cookie-outline",
    "artillery": "mdi:bullseye-arrow",
    "artillery_close_up": "mdi:bullseye",
    "crossing": "mdi:duck",
    "dungeon": "mdi:treasure-chest",
    "storm": "mdi:weather-lightning-rainy",
    "vu_meter": "mdi:gauge",
    "vu_meter_cassette": "mdi:cassette",
    "demo": "mdi:desktop-classic",
    "demo_pc": "mdi:desktop-tower-monitor",
    "rescue": "mdi:pickaxe",
    "koi": "mdi:spa",
    "orrery": "mdi:orbit",
    "orrery_orbit": "mdi:earth",
    "getaway": "mdi:car-sports",
    "getaway_night": "mdi:police-badge",
    "getaway_dynamic": "mdi:helicopter",
    "fretboard": "mdi:guitar-electric",
    "fretboard_horizontal": "mdi:guitar-pick",
    "war_room": "mdi:nuke",
    "war_room_cinema": "mdi:rocket-launch",
    "war_room_archive": "mdi:filmstrip",
    "ducks": "mdi:feather",
    "ducks_bath": "mdi:bathtub",
    "ducks_dance": "mdi:dance-ballroom",
    "ducks_squadron": "mdi:bird",
    "ducks_popart": "mdi:palette",
    "llamas": "mdi:image-filter-hdr",
    "llamas_wool": "mdi:sheep",
    "llamas_weaving": "mdi:rug",
    "beach": "mdi:beach",
    "beach_sky": "mdi:umbrella-beach",
    "beach_waterline": "mdi:waves",
}


if __name__ == "__main__":
    dashboard.main("Megazillo", VIEWS, MODES, EFFECT_ICONS, DEVICE_YAML)
