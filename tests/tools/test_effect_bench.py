"""Unit tests of the effect bench's generation and reading (tools/zstool/effect_bench.py) and of the timing lines
tools/measure_effects.py reads:

    python3 -m unittest discover -s tests/tools
"""
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from zstool import effect_bench  # noqa: E402


class EffectBenchTest(unittest.TestCase):
    def test_options_as_the_registry_writes_them(self):
        self.assertEqual([effect_bench.option_text(v) for v in (True, False, 1.5, 4.0, 3, "glyphs")],
                         ["true", "false", "1.5", "4", "3", "glyphs"])

    def test_chip_of_a_project(self):
        # From the hardware YAML: Megazillo's esp32: block names its variant, the Zillominee's only a board
        self.assertEqual(effect_bench.chip_of("megazillo"), "esp32s3")
        self.assertEqual(effect_bench.chip_of("zillominee"), "esp32")
        self.assertEqual(effect_bench.chip_of("testbed"), "esp32")  # no hardware file
        self.assertTrue(all((ROOT / "tools" / "effect_bench" / "board" / f"sdkconfig.defaults.{chip}").is_file()
                            for chip in effect_bench.CHIPS))

    def test_effects_of_a_project(self):
        width, height, effects = effect_bench.effects_of(effect_bench.project_yaml("zillominee"), [])
        self.assertEqual((width, height), (35, 25))
        names = [e[0] for e in effects]
        self.assertIn("aurora", names)
        self.assertEqual(dict((e[0], e[2]) for e in effects)["warp_tunnel"], {"hud": "false", "tunnel": "true"})
        _, _, chosen = effect_bench.effects_of(effect_bench.project_yaml("zillominee"), ["feu", "aurora"])
        self.assertEqual(sorted(e[0] for e in chosen), ["aurora", "feu"])
        with self.assertRaises(SystemExit):
            effect_bench.effects_of(effect_bench.project_yaml("zillominee"), ["nothing"])
        # A type of the project's components, not in its YAML: benched with its default options
        self.assertIn("sweep", effect_bench.effect_types(effect_bench.project_yaml("megazillo")))
        _, _, typed = effect_bench.effects_of(effect_bench.project_yaml("megazillo"), ["plasma", "sweep"])
        self.assertEqual(typed, [("plasma", "plasma", {}), ("sweep", "sweep", {})])

    def test_stage_registers_every_effect_type(self):
        with tempfile.TemporaryDirectory() as folder:
            src = Path(folder) / "src"
            width, height, effects = effect_bench.effects_of(effect_bench.project_yaml("megazillo"), [])
            effect_bench.stage(ROOT, "megazillo", src, width, height, effects, 10)
            inc = (src / "effects.inc").read_text()
            registered = set(re.findall(r"megazillo::register_(\w+)\(registry\)", inc))
            self.assertTrue({e[1] for e in effects} <= registered, registered)
            self.assertIn("kWidth = 192, kHeight = 64", inc)
            self.assertFalse(any("_esphome." in p.name for p in src.rglob("*")))
            self.assertTrue((src / "zilloscope_fx" / "fx.cpp").is_file())
            self.assertFalse((src / "zilloscope" / "controller.cpp").exists())

    def test_reading_results(self):
        text = "noise\nBENCH aurora 1f0fa037 900 7590.5 8291\nBENCH ghost unknown\nfeu 0a0b0c0d 3000 40.9 100\n"
        self.assertEqual(effect_bench.parse(text), {"aurora": ("1f0fa037", 900, 7590.5, 8291),
                                                    "ghost": (None, 0, 0.0, 0),
                                                    "feu": ("0a0b0c0d", 3000, 40.9, 100)})

    def test_the_device_timing_line(self):
        import measure_effects
        line = "[I][zilloscope:412]: effect timing: plasma_neon renders 304 avg 5520 us max 7880 us steps late 0/304"
        self.assertEqual(measure_effects.TIMING.search(line).groups(), ("plasma_neon", "304", "5520", "7880", "0", "304"))
        # Outside the effects mode, the mode shown (its view)
        line = "[I][zilloscope:530]: effect timing: mode:flights renders 300 avg 2100 us max 3400 us steps late 0/300"
        self.assertEqual(measure_effects.TIMING.search(line).group(1), "mode:flights")

    def test_the_effects_to_measure(self):
        import measure_effects
        # None named: those of the project's YAML, without the measurement firmware's own
        every = measure_effects.effects_named("megazillo", [])
        self.assertIn("life", every)
        self.assertNotIn("orrery_orbit_earth", every)
        # Named: in their order, an entry of the measurement firmware alone among them
        self.assertEqual(measure_effects.effects_named("megazillo", ["orrery_orbit_earth", "life"]),
                         ["orrery_orbit_earth", "life"])
        with self.assertRaises(SystemExit):
            measure_effects.effects_named("megazillo", ["no_such_effect"])


if __name__ == "__main__":
    unittest.main()
