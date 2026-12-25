"""Unit tests of the add-on's display entries made from the projects' files (tools/zstool/addon_options.py):

    python3 -m unittest discover -s tests/tools
"""
import copy
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from zstool import addon_options  # noqa: E402


class AddonOptionsTest(unittest.TestCase):
    def setUp(self):
        self.projects = addon_options.projects_named([])
        self.options = {"displays": addon_options.entries(self.projects, "192.0.2.21"), "ws_port": 8771}

    def test_entries_from_the_projects(self):
        by_slug = {addon_options.slug(e["name"]): e for e in self.options["displays"]}
        self.assertEqual(set(by_slug), {"megazillo", "megazillo_sim", "zillo", "zillo_sim", "zillominee",
                                        "zillominee_sim"})
        self.assertEqual((by_slug["megazillo"]["width"], by_slug["megazillo"]["height"]), (192, 64))
        self.assertEqual(by_slug["zillominee_sim"]["target"], "192.0.2.21:5568")
        self.assertEqual(by_slug["megazillo_sim"]["web"], "192.0.2.21:8783")
        self.assertTrue(by_slug["zillominee"]["gallery"], "the device's page names the add-on's gallery")
        ranges = sorted((e["universe"], e["universe"] + addon_options.universes(e["width"], e["height"]) - 1)
                        for e in self.options["displays"])
        for (_, last), (first, _) in zip(ranges, ranges[1:]):
            self.assertLess(last, first, "the relay's input ranges do not overlap")
        self.assertEqual(addon_options.differences(self.options, self.projects), [])
        self.assertEqual(addon_options.missing(self.options, self.projects), [])

    def test_what_differs_is_said(self):
        options = copy.deepcopy(self.options)
        entry = {addon_options.slug(e["name"]): e for e in options["displays"]}
        entry["zillominee"]["device_universe"] = 2
        entry["zillominee"]["gallery"] = False
        entry["megazillo"]["width"] = 64
        entry["zillominee_sim"]["target"] = "pc:5570"
        entry["megazillo_sim"]["web"] = "pc:8781"
        options["displays"].append({"name": "Elsewhere", "width": 8, "height": 8, "universe": 900})
        said = "\n".join(addon_options.differences(options, self.projects))
        for expected in ("Zillominee: device_universe 2, the YAML's e131_universe 1",
                         "Zillominee: gallery False", "Megazillo: 64 x 64, the YAML's 192 x 64",
                         "Zillominee Sim: target pc:5570, the simulator's e131_port 5568",
                         "Megazillo Sim: web pc:8781, the simulator's web_port 8783",
                         "Elsewhere: no project named elsewhere"):
            self.assertIn(expected, said)

    def test_a_gallery_on_another_port_and_missing_entries(self):
        options = copy.deepcopy(self.options)
        options["ws_port"] = 9000
        options["displays"] = [e for e in options["displays"] if e["name"] != "Megazillo Sim"]
        said = "\n".join(addon_options.differences(options, self.projects))
        self.assertIn("the add-on's /gallery/zillominee on port 9000", said)
        self.assertEqual(addon_options.missing(options, self.projects), ["megazillo_sim"])

    def test_the_dashboards_relay_port(self):
        self.assertEqual(addon_options.differences(self.options, self.projects, 8771), [])
        said = addon_options.differences(self.options, self.projects, 9000)
        self.assertEqual(said, ["ws_port 8771, the dashboards' relay on port 9000: set ZS_RELAY_PORT=8771 in .env and "
                                "save the dashboards again"])

    def test_slug_as_the_relay(self):
        self.assertEqual(addon_options.slug("  Zillominee Sim! "), "zillominee_sim")
        self.assertEqual(addon_options.slug("Écran"), "cran")


if __name__ == "__main__":
    unittest.main()
