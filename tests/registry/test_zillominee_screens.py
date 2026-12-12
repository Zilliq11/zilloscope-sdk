"""Unit tests of the Zillominee's screens and views options (projects/zillominee/esphome/components/
zillominee_screens/__init__.py): the clock view's colours and the weather view's temperature colours, written as the
C++ reads them. The module is loaded with the core's registry in the place of esphome.components.zilloscope's, as
ESPHome gives it; run by tools/run_tests.py:

    ~/esphome/venv/bin/python -m unittest discover -s tests/registry
"""
import importlib.util
import sys
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "components" / "zilloscope"))

import esphome.config_validation as cv  # noqa: E402

import registry  # noqa: E402


def load_screens():
    """The module, imported once; esphome.components.zilloscope stands in only while it loads."""
    package = types.ModuleType("esphome.components.zilloscope")
    package.registry = registry
    before = sys.modules.get("esphome.components.zilloscope")
    sys.modules["esphome.components.zilloscope"] = package
    try:
        path = ROOT / "projects" / "zillominee" / "esphome" / "components" / "zillominee_screens" / "__init__.py"
        spec = importlib.util.spec_from_file_location("unittest_zillominee_screens", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module
    finally:
        if before is None:
            del sys.modules["esphome.components.zilloscope"]
        else:
            sys.modules["esphome.components.zilloscope"] = before


SCREENS = load_screens()


class Colors(unittest.TestCase):
    def test_clock_colours(self):
        schema = registry._TYPES[(registry.view_kind("clock"), "zillominee_clock")].schema
        self.assertEqual(schema({"hour_color": "#A271FF"})["hour_color"], "#a271ff")
        for value in (0xA271FF, "a271ff", "0xa271ff"):
            with self.subTest(value=value), self.assertRaises(cv.Invalid):
                schema({"hour_color": value})

    def test_temperature_colours(self):
        steps = [{"below": 0, "color": "#A271FF"}, {"below": 12.5, "color": "#61d3e3"}, {"color": "#ff3c28"}]
        self.assertEqual(SCREENS._temp_colors(steps), "0:#a271ff;12.5:#61d3e3;:#ff3c28")
        with self.assertRaises(cv.Invalid):
            SCREENS._temp_colors([{"below": 0, "color": 0xA271FF}, {"color": "#ff3c28"}])
        with self.assertRaises(cv.Invalid):
            SCREENS._temp_colors([{"color": "#ff3c28"}])  # one step


if __name__ == "__main__":
    unittest.main()
