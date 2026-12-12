"""Unit tests of the tiles mode's configuration (components/zilloscope_mode_tiles/tiles_config.py): the items' schema,
what the view's traits refuse, the options written for the C++ (tests/tiles_test.cpp reads the same), the icons named.
With ESPHome's Python, as tools/run_tests.py runs them:

    ~/esphome/venv/bin/python -m unittest discover -s tests/registry
"""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "components" / "zilloscope"))
sys.path.insert(0, str(ROOT / "components" / "zilloscope_mode_tiles"))

import esphome.config_validation as cv  # noqa: E402

import tiles_config  # noqa: E402

TRAITS = {"icon_size": 16, "rows": 2, "styles": ("value", "gauge"), "on_change": ("none", "roll", "flash"),
          "change_ms": 1000}


def validated(items, **mode):
    return cv.Schema(tiles_config.MODE_OPTIONS)({"items": items, **mode})


def params(items, traits=TRAITS, **mode):
    config = validated(items, **mode)
    tiles_config.check(config, traits, "test_tiles")
    return tiles_config.params(config, traits)


class Options(unittest.TestCase):
    def test_an_item_of_one_row(self):
        out = params([{"entity_id": "sensor.views", "label": "VIEWS", "icon": "test_blink_16.gif", "unit": "views",
                       "format": {"compact": True, "decimals": 2, "locale": "FR", "scale": 0.001},
                       "milestone": 1000000}])
        self.assertEqual(out, {
            "dwell_ms": "8000", "transition": "slide_left", "transition_ms": "400", "show_on_change": "false",
            "change_ms": "1000", "items": "1",
            "i0.name": "VIEWS", "i0.label": "VIEWS", "i0.icon": "test_blink_16", "i0.rows": "1",
            "i0.r0.entity": "sensor.views", "i0.r0.unit": "views", "i0.r0.style": "value", "i0.r0.on_change": "roll",
            "i0.r0.milestone": "1000000",
            "i0.r0.format.compact": "true", "i0.r0.format.decimals": "2", "i0.r0.format.locale": "fr",
            "i0.r0.format.scale": "0.001",
        })

    def test_rows_a_condition_and_the_items_own_choices(self):
        out = params([{"label": "USAGE", "dwell": "5s", "transition": "dissolve",
                       "show_if": {"entity_id": "sensor.state", "states": ["printing", "paused"]},
                       "rows": [{"label": "SESSION", "entity_id": "sensor.session", "attribute": "level",
                                 "style": "gauge", "min": 0, "max": 100, "on_change": "flash",
                                 "thresholds": [{"above": 90, "color": "#FF2020"}, {"above": 70.5, "color": "#ff9000"}],
                                 "detail": {"entity_id": "sensor.reset", "format": {"countdown": True}},
                                 "states": {"on": "Open", "off": "Shut"}},
                                {"entity_id": "sensor.week", "color": "#00ff00"}]}],
                     show_on_change=True, transition="fade")
        self.assertEqual(out["transition"], "fade")
        self.assertEqual(out["show_on_change"], "true")
        self.assertEqual((out["i0.dwell_ms"], out["i0.transition"]), ("5000", "dissolve"))
        self.assertEqual((out["i0.if.entity"], out["i0.if.states"]), ("sensor.state", "printing\npaused"))
        self.assertEqual(out["i0.r0.label"], "SESSION")
        self.assertEqual(out["i0.r0.attribute"], "level")
        self.assertEqual(out["i0.r0.thresholds"], "70.5\t#ff9000\n90\t#ff2020", "ascending, colours in lower case")
        self.assertEqual((out["i0.r0.min"], out["i0.r0.max"]), ("0", "100"))
        self.assertEqual(out["i0.r0.detail.entity"], "sensor.reset")
        self.assertEqual(out["i0.r0.detail.format.countdown"], "true")
        self.assertEqual(out["i0.r0.states"], "on\tOpen\noff\tShut")
        self.assertEqual(out["i0.r1.color"], "#00ff00")
        self.assertNotIn("i0.r1.label", out)

    def test_the_items_names(self):
        out = params([{"entity_id": "sensor.a", "label": "VIEWS"}, {"entity_id": "sensor.b", "name": "stars"},
                      {"entity_id": "sensor.c"}])
        self.assertEqual([out[f"i{n}.name"] for n in range(3)], ["VIEWS", "stars", "item 3"],
                         "its name, or its label, or its number")
        with self.assertRaisesRegex(cv.Invalid, r"items\[1\]: the name 'VIEWS' is another item's too"):
            params([{"entity_id": "sensor.a", "label": "VIEWS"}, {"entity_id": "sensor.b", "label": "VIEWS"}])
        params([{"entity_id": "sensor.a", "label": "VIEWS"}, {"entity_id": "sensor.b", "label": "VIEWS", "name": "v2"}])

    def test_a_numeric_condition(self):
        out = params([{"entity_id": "sensor.x", "show_if": {"entity_id": "sensor.power", "above": 10, "below": 2.5e3}}])
        self.assertEqual((out["i0.if.above"], out["i0.if.below"]), ("10", "2500"))

    def test_the_default_animation_is_roll_when_the_view_plays_it(self):
        self.assertEqual(params([{"entity_id": "sensor.x"}])["i0.r0.on_change"], "roll")
        traits = {**TRAITS, "on_change": ("none", "flash")}
        self.assertEqual(params([{"entity_id": "sensor.x"}], traits)["i0.r0.on_change"], "none")

    def test_the_icons_by_their_file(self):
        # a file: its name without the extension; an icon the display keeps: its name at the view's size
        config = validated([{"entity_id": "sensor.a", "icon": "one_16.gif"}, {"entity_id": "sensor.b"},
                            {"entity_id": "sensor.c", "icon": "two_16.png"},
                            {"entity_id": "sensor.d", "icon": {"name": "mine", "source": "storage"}}])
        used = tiles_config.used_icons(config, TRAITS)
        self.assertEqual(used, [("one_16", 16, "items[0]: icon", {"base": "one_16.gif"}),
                                ("two_16", 16, "items[2]: icon", {"base": "two_16.png"}),
                                ("mine_16", 16, "items[3]: icon", {"source": "storage", "base": "mine"})])
        self.assertEqual([getattr(name, "file", None) for name, *_ in used], ["one_16.gif", "two_16.png", None])
        self.assertEqual([tiles_config.params(config, TRAITS)[f"i{i}.icon"] for i in (0, 2, 3)],
                         ["one_16", "two_16", "mine_16"])
        self.assertEqual(tiles_config.used_icons(config, {**TRAITS, "icon_size": 0}), [])

    def test_a_downloaded_icon_and_its_reloading_entity(self):
        config = validated([{"entity_id": "sensor.a", "icon": {"name": "one.gif", "source": "url"}},
                            {"entity_id": "sensor.b", "icon": {"name": "two", "file": "https://x.org/two.gif"}}],
                           reload_entity_id="input_text.icons")
        config["name"] = "social"
        self.assertEqual(tiles_config.used_icons(config, TRAITS),
                         [("one", 16, "items[0]: icon", {"source": "url", "base": "one.gif", "reload_key": "social.reload"}),
                          ("two_16", 16, "items[1]: icon", {"file": "https://x.org/two.gif", "base": "two",
                                                            "reload_key": "social.reload"})])
        out = tiles_config.params(config, TRAITS)
        self.assertEqual((out["i0.icon"], out["reload.entity"]), ("one", "input_text.icons"))
        with self.assertRaisesRegex(cv.Invalid, "Unknown value .ftp."):
            validated([{"entity_id": "sensor.a", "icon": {"name": "one", "source": "ftp"}}])


class Refusals(unittest.TestCase):
    def refused(self, message, items, traits=TRAITS, **mode):
        with self.assertRaisesRegex(cv.Invalid, message):
            params(items, traits, **mode)

    def test_the_schema(self):
        self.refused("an item needs entity_id, or rows", [{"label": "X"}])
        self.refused("an item with rows has its values in them, not entity_id",
                     [{"entity_id": "sensor.a", "rows": [{"entity_id": "sensor.b"}]}])
        self.refused("style gauge needs min and max", [{"entity_id": "sensor.a", "style": "gauge", "min": 0}])
        self.refused(r"max \(5.0\) must be above min \(5.0\)", [{"entity_id": "sensor.a", "min": 5, "max": 5}])
        self.refused("show_if: one of state, states, or above and/or below",
                     [{"entity_id": "sensor.a", "show_if": {"entity_id": "sensor.b", "state": "on", "above": 3}}])
        self.refused("show_if: one of", [{"entity_id": "sensor.a", "show_if": {"entity_id": "sensor.b"}}])
        self.refused("colour 'red'", [{"entity_id": "sensor.a", "color": "red"}])
        self.refused("is not a decimal number", [{"entity_id": "sensor.a", "format": {"scale": "1,5"}}])
        self.refused("icon 'YouTube'", [{"entity_id": "sensor.a", "icon": "YouTube"}])
        self.refused("icon 'youtube.jpg'", [{"entity_id": "sensor.a", "icon": "youtube.jpg"}])
        self.refused("Unknown value 'spin'", [{"entity_id": "sensor.a"}], transition="spin")
        self.refused("at most 16", [{"entity_id": "sensor.a"}] * 17)

    def test_what_the_view_does_not_draw(self):
        three = [{"entity_id": f"sensor.r{n}"} for n in range(3)]
        self.refused(r"items\[0\]: 3 rows, view 'test_tiles' shows 2 at most", [{"rows": three}])
        self.refused(r"items\[0\]: style bar, view 'test_tiles' draws value, gauge",
                     [{"entity_id": "sensor.a", "style": "bar", "min": 0, "max": 1}])
        self.refused(r"items\[0\].rows\[1\]: on_change bounce, view 'test_tiles' plays none, roll, flash",
                     [{"rows": [{"entity_id": "sensor.a"}, {"entity_id": "sensor.b", "on_change": "bounce"}]}])
        self.refused(r"items\[0\]: on_change celebrate needs a milestone",
                     [{"entity_id": "sensor.a", "on_change": "celebrate"}], {**TRAITS, "on_change": ("none", "celebrate")})
        self.refused(r"items\[0\]: an icon, view 'test_tiles' draws none", [{"entity_id": "sensor.a", "icon": "x"}],
                     {**TRAITS, "icon_size": 0})
        self.refused(r"items\[1\]: transition_ms \(400 ms\) must be shorter than its dwell \(400 ms\)",
                     [{"entity_id": "sensor.a"}, {"entity_id": "sensor.b", "dwell": "400ms"}])
        params([{"entity_id": "sensor.a", "dwell": "100ms"}])  # one item: no transition, any dwell

    def test_the_views_traits(self):
        self.refused("view 'test_tiles' does not declare its change_ms", [{"entity_id": "sensor.a"}],
                     {key: value for key, value in TRAITS.items() if key != "change_ms"})
        self.refused("its styles have 'value' and its on_change 'none'", [{"entity_id": "sensor.a"}],
                     {**TRAITS, "on_change": ("roll",)})


if __name__ == "__main__":
    unittest.main()
