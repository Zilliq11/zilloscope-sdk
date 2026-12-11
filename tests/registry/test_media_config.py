"""Unit tests of the media mode's configuration (components/zilloscope_mode_media/media_config.py): the players'
schema, what it refuses, the options written for the C++ (tests/media_test.cpp reads the same). With ESPHome's
Python, as tools/run_tests.py runs them:

    ~/esphome/venv/bin/python -m unittest discover -s tests/registry
"""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "components" / "zilloscope"))
sys.path.insert(0, str(ROOT / "components" / "zilloscope_mode_media"))

import esphome.config_validation as cv  # noqa: E402

import media_config  # noqa: E402


def validated(players, **mode):
    return cv.Schema(media_config.MODE_OPTIONS)({"players": players, **mode})


def params(players, **mode):
    config = validated(players, **mode)
    media_config.check(config)
    return media_config.params(config)


class Options(unittest.TestCase):
    def test_the_defaults(self):
        self.assertEqual(params([{"entity_id": "media_player.living_room"}]), {
            "dwell_ms": "8000", "transition": "slide_left", "transition_ms": "400", "show_volume": "true",
            "players": "1", "i0.name": "media_player.living_room", "i0.entity": "media_player.living_room",
        })

    def test_a_player_with_its_name_dwell_and_transition(self):
        out = params([{"entity_id": "media_player.living_room"},
                      {"entity_id": "media_player.everywhere", "name": "Everywhere", "dwell": "12s",
                       "transition": "fade"}],
                     dwell="10s", transition="dissolve", transition_ms="600ms", show_volume=False)
        self.assertEqual(out, {
            "dwell_ms": "10000", "transition": "dissolve", "transition_ms": "600", "show_volume": "false",
            "players": "2",
            "i0.name": "media_player.living_room", "i0.entity": "media_player.living_room",
            "i1.name": "Everywhere", "i1.label": "Everywhere", "i1.entity": "media_player.everywhere",
            "i1.dwell_ms": "12000", "i1.transition": "fade",
        })

    def test_cover(self):
        self.assertEqual(validated([{"entity_id": "media_player.a"}])["cover"], False)
        self.assertNotIn("cover", params([{"entity_id": "media_player.a"}]))
        self.assertEqual(params([{"entity_id": "media_player.a"}], cover=True)["cover"], "true")


class Refused(unittest.TestCase):
    def test_not_a_media_player(self):
        with self.assertRaises(cv.Invalid):
            validated([{"entity_id": "sensor.views"}])

    def test_no_player(self):
        with self.assertRaises(cv.Invalid):
            validated([])

    def test_too_many_players(self):
        with self.assertRaises(cv.Invalid):
            validated([{"entity_id": f"media_player.p{i}"} for i in range(media_config.MAX_PLAYERS + 1)])

    def test_the_same_player_twice(self):
        with self.assertRaisesRegex(cv.Invalid, "another item's too"):
            params([{"entity_id": "media_player.a"}, {"entity_id": "media_player.a"}])

    def test_a_transition_as_long_as_a_dwell(self):
        with self.assertRaisesRegex(cv.Invalid, "must be shorter"):
            params([{"entity_id": "media_player.a"}, {"entity_id": "media_player.b", "dwell": "400ms"}])

    def test_an_unknown_option(self):
        with self.assertRaises(cv.Invalid):
            validated([{"entity_id": "media_player.a", "label": "A"}])


if __name__ == "__main__":
    unittest.main()
