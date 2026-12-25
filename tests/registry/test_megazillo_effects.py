"""Unit tests of the options of Megazillo's effects (projects/megazillo/esphome/components/megazillo_effects/
__init__.py) that a plain list of values does not check: those that cannot go together. The module is loaded with the
core's registry in the place of esphome.components.zilloscope's, as ESPHome gives it; run by tools/run_tests.py:

    ~/esphome/venv/bin/python -m unittest discover -s tests/registry
"""
import importlib.util
import re
import sys
import types
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "components" / "zilloscope"))

import esphome.config_validation as cv  # noqa: E402

import registry  # noqa: E402

EFFECTS = ROOT / "projects" / "megazillo" / "esphome" / "components" / "megazillo_effects"


def load_effects():
    """The module, imported once; esphome.components.zilloscope stands in only while it loads."""
    package = types.ModuleType("esphome.components.zilloscope")
    package.registry = registry
    spec = importlib.util.spec_from_file_location("unittest_megazillo_effects", EFFECTS / "__init__.py")
    module = importlib.util.module_from_spec(spec)
    with mock.patch.dict(sys.modules, {"esphome.components.zilloscope": package}):
        spec.loader.exec_module(module)
    return module


load_effects()


class Warp(unittest.TestCase):
    def setUp(self):
        self.warp = registry.get(registry.KIND_EFFECT, "warp")

    def test_ludicrous(self):
        for value in ("tour", "red", "green", "blue", "gold"):
            with self.subTest(value=value):
                self.assertEqual(self.warp.schema({"ludicrous": value, "hud": False, "speed": 2}),
                                 {"ludicrous": value, "hud": False, "speed": 2})
        with self.assertRaises(cv.Invalid):
            self.warp.schema({"ludicrous": "purple"})

    def test_ludicrous_goes_without_tunnel_nor_colors(self):
        for others, named, them in (({"tunnel": True}, "tunnel", "it"), ({"colors": True}, "colors", "it"),
                                    ({"tunnel": True, "colors": False}, "tunnel", "it"),
                                    ({"tunnel": True, "colors": True}, "tunnel and colors", "them")):
            with self.subTest(others=others):
                message = f"^warp: {named} cannot go with ludicrous.*: remove {them}, or"
                with self.assertRaisesRegex(cv.Invalid, message):
                    self.warp.schema({"ludicrous": "tour", **others})
                self.assertEqual(self.warp.schema(others), others)  # fine in the usual jump

    def test_ludicrous_goes_with_what_is_off(self):
        for others in ({"tunnel": False}, {"colors": False}, {"tunnel": False, "colors": False}):
            with self.subTest(others=others):
                options = {"ludicrous": "tour", **others}
                self.assertEqual(self.warp.schema(options), options)

    def test_sources(self):
        """Every file of the effect is named: the device leaves out those of the effects it does not use."""
        self.assertEqual(sorted(self.warp.sources), sorted(path.name for path in EFFECTS.glob("warp*")))


class Crossing(unittest.TestCase):
    def setUp(self):
        self.crossing = registry.get(registry.KIND_EFFECT, "crossing")

    def test_animals(self):
        """A number or its text, as YAML gives both; the C++ reads the text."""
        for value, read in ((6, "6"), ("6", "6"), (1, "1"), (10, "10"), ("random", "random"), ("Random", "random")):
            with self.subTest(value=value):
                self.assertEqual(self.crossing.schema({"animals": value}), {"animals": read})

    def test_animals_out_of_range(self):
        for value in (0, 11, "0", "11", -1, 2.5, "many", True, None):
            with self.subTest(value=value):
                message = f"^animals: {value} is not random nor a whole number from 1 to 10"
                with self.assertRaisesRegex(cv.Invalid, message):
                    self.crossing.schema({"animals": value})

    def test_sources(self):
        self.assertEqual(sorted(self.crossing.sources), sorted(path.name for path in EFFECTS.glob("crossing*")))


class VuMeter(unittest.TestCase):
    def setUp(self):
        self.vu_meter = registry.get(registry.KIND_EFFECT, "vu_meter")

    def test_finish(self):
        for finish in ("random", "cream", "blue", "green", "night"):
            with self.subTest(finish=finish):
                self.assertEqual(self.vu_meter.schema({"finish": finish}), {"finish": finish})
                options = {"style": "dials", "finish": finish}
                self.assertEqual(self.vu_meter.schema(options), options)
        with self.assertRaises(cv.Invalid):
            self.vu_meter.schema({"finish": "pink"})

    def test_finish_is_that_of_the_dials(self):
        self.assertEqual(self.vu_meter.schema({"style": "cassette", "speed": 2}), {"style": "cassette", "speed": 2})
        for finish in ("random", "cream"):
            with self.subTest(finish=finish):
                with self.assertRaisesRegex(cv.Invalid, "^vu_meter: finish is that of the dials.*remove finish"):
                    self.vu_meter.schema({"style": "cassette", "finish": finish})

    def test_needs_the_microphone(self):
        self.assertEqual(self.vu_meter.extensions, {"mic": registry.REQUIRED})

    def test_names_of_the_finishes(self):
        """The options are the names in the C++ (vu_meter_art.h), which takes another name for random."""
        art = (EFFECTS / "vu_meter_art.h").read_text(encoding="utf-8")
        names = re.findall(r'^    \{"(\w+)",$', art, re.MULTILINE)
        self.assertEqual(names, ["cream", "blue", "green", "night"])
        for name in names:
            self.vu_meter.schema({"finish": name})

    def test_sources(self):
        self.assertEqual(sorted(self.vu_meter.sources), sorted(path.name for path in EFFECTS.glob("vu_meter*")))


class Demo(unittest.TestCase):
    CHAPTERS = {"home": ("copper", "scroller", "rotozoom", "solids", "ball", "beads", "twister", "circles"),
                "pc": ("tunnel", "land", "knot", "bump", "dots")}

    def setUp(self):
        self.demo = registry.get(registry.KIND_EFFECT, "demo")

    def test_chapters_of_a_style(self):
        for style, chapters in self.CHAPTERS.items():
            for chapter in ("tour", *chapters):
                with self.subTest(style=style, chapter=chapter):
                    options = {"style": style, "chapter": chapter}
                    self.assertEqual(self.demo.schema(options), options)
        self.assertEqual(self.demo.schema({"chapter": "ball"}), {"chapter": "ball"})  # home is the default

    def test_chapter_of_the_other_style(self):
        for options, style, other in (({"chapter": "land"}, "home", "pc"),
                                      ({"style": "home", "chapter": "dots"}, "home", "pc"),
                                      ({"style": "pc", "chapter": "ball"}, "pc", "home")):
            with self.subTest(options=options):
                message = (f"{options['chapter']} is not a chapter of the style {style} "
                           rf"\(tour, {', '.join(self.CHAPTERS[style])}\): .* style: {other}")
                with self.assertRaisesRegex(cv.Invalid, message):
                    self.demo.schema(options)
        with self.assertRaises(cv.Invalid):
            self.demo.schema({"chapter": "plasma"})

    def test_text(self):
        for value, read in (("Hello, wall!", "Hello, wall!"), ("", ""), (2026, "2026"), ("x" * 255, "x" * 255)):
            with self.subTest(value=value):
                self.assertEqual(self.demo.schema({"text": value}), {"text": read})
        for value in ("x" * 256, ["a", "b"], True):
            with self.subTest(value=value), self.assertRaises(cv.Invalid):
                self.demo.schema({"text": value})

    def test_sources(self):
        self.assertEqual(sorted(self.demo.sources), sorted(path.name for path in EFFECTS.glob("demo*")
                                                           if not path.name.startswith("demons")))


class Rescue(unittest.TestCase):
    def test_sources(self):
        rescue = registry.get(registry.KIND_EFFECT, "rescue")
        self.assertEqual(sorted(rescue.sources), sorted(path.name for path in EFFECTS.glob("rescue*")))


class Koi(unittest.TestCase):
    def test_sources(self):
        koi = registry.get(registry.KIND_EFFECT, "koi")
        self.assertEqual(sorted(koi.sources), sorted(path.name for path in EFFECTS.glob("koi*")))


class Orrery(unittest.TestCase):
    PLANETS = ("mercury", "venus", "earth", "mars", "jupiter", "saturn", "uranus", "neptune", "pluto")

    def setUp(self):
        self.orrery = registry.get(registry.KIND_EFFECT, "orrery")

    def test_bodies(self):
        """Each style has the planets, and a body of its own; the journey is the default."""
        for style, own in (({}, "sun"), ({"style": "journey"}, "sun"), ({"style": "orbit"}, "moon")):
            for planet in ("tour", own, *self.PLANETS):
                with self.subTest(style=style, planet=planet):
                    options = {**style, "planet": planet}
                    self.assertEqual(self.orrery.schema(options), options)
            self.assertEqual(self.orrery.schema(style), style)

    def test_bodies_of_the_other_style(self):
        for style, other, own in (({}, "moon", "journey style has no moon; its bodies: sun, mercury, .*, pluto"),
                                  ({"style": "orbit"}, "sun", "orbit style has no sun; its bodies: mercury, .*, moon")):
            with self.subTest(style=style):
                with self.assertRaisesRegex(cv.Invalid, f"^orrery: the {own}, or tour"):
                    self.orrery.schema({**style, "planet": other})
        with self.assertRaises(cv.Invalid):
            self.orrery.schema({"planet": "vulcan"})

    def test_sources(self):
        self.assertEqual(sorted(self.orrery.sources), sorted(path.name for path in EFFECTS.glob("orrery*")))


class Getaway(unittest.TestCase):
    def setUp(self):
        self.getaway = registry.get(registry.KIND_EFFECT, "getaway")

    def test_zoom_level(self):
        """A number or its text, or dynamic; the C++ reads the text."""
        for value, read in ((1, "1"), (1.0, "1"), ("1", "1"), (0.5, "0.5"), (1.5, "1.5"), ("0.75", "0.75"),
                            ("dynamic", "dynamic"), ("Dynamic", "dynamic")):
            with self.subTest(value=value):
                self.assertEqual(self.getaway.schema({"zoom_level": value}), {"zoom_level": read})

    def test_zoom_level_refused(self):
        for value in (0, 0.4, 1.6, "2", -1, "high", "nan", "inf", True, None):
            with self.subTest(value=value):
                message = f"^zoom_level: {value} is not dynamic nor a number from 0.5 to 1.5"
                with self.assertRaisesRegex(cv.Invalid, message):
                    self.getaway.schema({"zoom_level": value})

    def test_zoom_level_on_the_test_bench(self):
        """What it offers is what the schema takes."""
        schema = self.getaway.schema.schema
        validator = next(schema[key] for key in schema if key == "zoom_level")
        self.assertEqual(validator.zs_option["choices"][:3], ["dynamic", "0.5", "0.6"])
        for choice in validator.zs_option["choices"]:
            with self.subTest(choice=choice):
                self.assertEqual(self.getaway.schema({"zoom_level": choice}), {"zoom_level": choice})

    def test_sources(self):
        self.assertEqual(sorted(self.getaway.sources), sorted(path.name for path in EFFECTS.glob("getaway*")))


class Fretboard(unittest.TestCase):
    def setUp(self):
        self.fretboard = registry.get(registry.KIND_EFFECT, "fretboard")

    def test_options(self):
        """Every value of an option; none is needed: the C++ has the defaults."""
        self.assertEqual(self.fretboard.schema({}), {})
        for option, values in (("orientation", ("vertical", "horizontal")),
                               ("stage", ("tour", "club", "arena", "festival")), ("hud", (True, False))):
            for value in values:
                with self.subTest(option=option, value=value):
                    self.assertEqual(self.fretboard.schema({option: value}), {option: value})
        self.assertEqual(self.fretboard.schema({"orientation": "Horizontal"}), {"orientation": "horizontal"})

    def test_options_refused(self):
        for options in ({"orientation": "diagonal"}, {"stage": "garage"}, {"hud": "score"}, {"neck": "long"}):
            with self.subTest(options=options):
                with self.assertRaises(cv.Invalid):
                    self.fretboard.schema(options)

    def test_sources(self):
        self.assertEqual(sorted(self.fretboard.sources), sorted(path.name for path in EFFECTS.glob("fretboard*")))


class WarRoom(unittest.TestCase):
    def setUp(self):
        self.war_room = registry.get(registry.KIND_EFFECT, "war_room")

    def test_options(self):
        self.assertEqual(self.war_room.schema({}), {})
        self.assertEqual(self.war_room.schema({"speed": 2}), {"speed": 2})
        for style in ("phosphor", "cinema", "archive"):
            with self.subTest(style=style):
                self.assertEqual(self.war_room.schema({"style": style}), {"style": style})
        for wrong in ({"level": 1}, {"style": "tour"}):
            with self.subTest(wrong=wrong), self.assertRaises(cv.Invalid):
                self.war_room.schema(wrong)

    def test_sources(self):
        self.assertEqual(sorted(self.war_room.sources), sorted(path.name for path in EFFECTS.glob("war_room*")))


class Ducks(unittest.TestCase):
    def setUp(self):
        self.ducks = registry.get(registry.KIND_EFFECT, "ducks")

    def test_options(self):
        """Every value of an option; none is needed: the C++ has the defaults."""
        self.assertEqual(self.ducks.schema({}), {})
        for option, values in (("style", ("pond", "bath", "dance", "squadron", "popart")), ("ducks", (2, 9)),
                               ("plumage", ("mixed", "yellow", "white", "mallard", "pink", "blue")),
                               ("costume", ("random", "none", "party", "crown", "top_hat", "pirate", "cap", "propeller",
                                            "viking", "santa", "bow", "shades")),
                               ("time", ("cycling", "day", "sunset", "night")), ("quack", ("quack", "coin", "none")),
                               ("gags", (True, False)), ("speed", (0.5, 2))):
            for value in values:
                with self.subTest(option=option, value=value):
                    self.assertEqual(self.ducks.schema({option: value}), {option: value})

    def test_options_refused(self):
        for options in ({"style": "lake"}, {"ducks": 1}, {"ducks": 10}, {"plumage": "green"}, {"costume": "wig"},
                        {"time": "noon"}, {"quack": "woof"}, {"style": "bath", "bubbles": 31}):
            with self.subTest(options=options), self.assertRaises(cv.Invalid):
                self.ducks.schema(options)

    def test_options_of_other_styles(self):
        """An option that a style would not look at is refused there."""
        for option, value, styles in (("plumage", "pink", ("pond", "bath", "dance", "squadron")),
                                      ("time", "night", ("pond", "squadron")), ("bubbles", 20, ("bath",))):
            for style in ("pond", "bath", "dance", "squadron", "popart"):
                options = {"style": style, option: value}
                with self.subTest(options=options):
                    if style in styles:
                        self.assertEqual(self.ducks.schema(options), options)
                    else:
                        with self.assertRaises(cv.Invalid):
                            self.ducks.schema(options)
        with self.assertRaises(cv.Invalid):
            self.ducks.schema({"bubbles": 20})  # the pond, by default

    def test_sources(self):
        self.assertEqual(sorted(self.ducks.sources), sorted(path.name for path in EFFECTS.glob("ducks*")))


class Llamas(unittest.TestCase):
    def setUp(self):
        self.llamas = registry.get(registry.KIND_EFFECT, "llamas")

    def test_options(self):
        self.assertEqual(self.llamas.schema({}), {})
        self.assertEqual(self.llamas.schema({"speed": 2}), {"speed": 2})
        for style in ("pixel", "wool", "weaving"):
            with self.subTest(style=style):
                self.assertEqual(self.llamas.schema({"style": style}), {"style": style})
        for wrong in ({"count": 1}, {"style": "tour"}):
            with self.subTest(wrong=wrong), self.assertRaises(cv.Invalid):
                self.llamas.schema(wrong)

    def test_sources(self):
        self.assertEqual(sorted(self.llamas.sources), sorted(path.name for path in EFFECTS.glob("llamas*")))


class Beach(unittest.TestCase):
    def setUp(self):
        self.beach = registry.get(registry.KIND_EFFECT, "beach")

    def test_options(self):
        self.assertEqual(self.beach.schema({}), {})
        self.assertEqual(self.beach.schema({"speed": 2}), {"speed": 2})
        for scene in ("cove", "sky", "waterline"):
            with self.subTest(scene=scene):
                self.assertEqual(self.beach.schema({"scene": scene}), {"scene": scene})
        for wrong in ({"count": 1}, {"scene": "lake"}):
            with self.subTest(wrong=wrong), self.assertRaises(cv.Invalid):
                self.beach.schema(wrong)

    def test_sources(self):
        self.assertEqual(sorted(self.beach.sources), sorted(path.name for path in EFFECTS.glob("beach*")))


if __name__ == "__main__":
    unittest.main()
