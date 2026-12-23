"""Unit tests of the options of Megazillo's effects (projects/megazillo/esphome/components/megazillo_effects/
__init__.py) that a plain list of values does not check: those that cannot go together. The module is loaded with the
core's registry in the place of esphome.components.zilloscope's, as ESPHome gives it; run by tools/run_tests.py:

    ~/esphome/venv/bin/python -m unittest discover -s tests/registry
"""
import importlib.util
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


if __name__ == "__main__":
    unittest.main()
