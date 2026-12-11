"""Unit tests of the flights mode's configuration (components/zilloscope_mode_flights/flights_config.py): the
defaults, what it refuses, the options written for the C++ (tests/flights_test.cpp reads the same). With ESPHome's
Python, as tools/run_tests.py runs them:

    ~/esphome/venv/bin/python -m unittest discover -s tests/registry
"""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "components" / "zilloscope"))
sys.path.insert(0, str(ROOT / "components" / "zilloscope_mode_flights"))

import esphome.config_validation as cv  # noqa: E402

import flights_config  # noqa: E402


def params(**mode):
    config = cv.Schema(flights_config.MODE_OPTIONS)(mode)
    flights_config.check(config)
    return flights_config.params(config)


class Options(unittest.TestCase):
    def test_defaults(self):
        self.assertEqual(params(), {
            "entity": "sensor.zilloscope_flights_display_feed", "cards": "3", "dwell_ms": "6000",
            "transition": "slide_up", "transition_ms": "400", "blend_ms": "1000"})

    def test_options(self):
        written = params(entity_id="sensor.other_feed", cards=1, dwell="10s", transition="fade",
                         transition_ms="1s", blend="0s")
        self.assertEqual(written["entity"], "sensor.other_feed")
        self.assertEqual((written["cards"], written["dwell_ms"], written["transition"], written["transition_ms"],
                          written["blend_ms"]), ("1", "10000", "fade", "1000", "0"))

    def test_one_card_needs_no_short_transition(self):
        self.assertEqual(params(cards=1, dwell="1s", transition_ms="2s")["cards"], "1")

    def test_refused(self):
        for bad in ({"cards": 0}, {"cards": 17}, {"transition": "spin"}, {"entity_id": "not an entity"}):
            with self.subTest(bad=bad), self.assertRaises(cv.Invalid):
                params(**bad)
        with self.assertRaises(cv.Invalid):
            params(dwell="1s", transition_ms="1s")


if __name__ == "__main__":
    unittest.main()
