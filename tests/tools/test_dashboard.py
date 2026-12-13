"""Unit tests of the dashboards (tools/zstool/dashboard.py and the projects' dashboard.py), in each language:

    python3 -m unittest discover -s tests/tools
"""
import importlib.util
import json
import os
import re
import sys
import unittest
from pathlib import Path
from unittest import mock

from helpers import temporary_folder

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from zstool import dashboard  # noqa: E402

PROJECTS = sorted(path.parent for path in ROOT.glob("projects/*/home-assistant/dashboard.py"))


def load(script: Path):
    """A project's dashboard.py, with the PC's address it needs for its simulator views (ZS_PC_HOST) given when
    this copy of the repository has none in .env (a fresh clone, GitHub's runners): a documentation address."""
    spec = importlib.util.spec_from_file_location(f"dashboard_{script.parent.parent.name}", script)
    module = importlib.util.module_from_spec(spec)
    from zstool import env
    pc = {} if env.origin("ZS_PC_HOST") == ".env" or os.environ.get("ZS_PC_HOST") else {"ZS_PC_HOST": "192.0.2.50"}
    with mock.patch.dict(os.environ, pc):
        spec.loader.exec_module(module)
    return module


def names(node):
    """The labels a dashboard shows: titles, headings and names."""
    if isinstance(node, dict):
        for key, value in node.items():
            if key in ("title", "heading", "name") and isinstance(value, str):
                yield value
            else:
                yield from names(value)
    elif isinstance(node, list):
        for value in node:
            yield from names(value)


def paths(config):
    return [view["path"] for view in config["views"]]


class Labels(unittest.TestCase):
    def test_same_keys_in_every_language(self):
        keys = set(dashboard.LABELS["en"])
        for lang in dashboard.LANGUAGES:
            self.assertEqual(set(dashboard.LABELS[lang]), keys, lang)

    def test_language(self):
        root = Path(temporary_folder())
        (root / ".env.example").write_text("ZS_LANG=\n", encoding="utf-8")
        self.assertEqual(dashboard.language(None, root=root), "en")
        self.assertEqual(dashboard.language("FR", root=root), "fr")
        (root / ".env").write_text("ZS_LANG=fr\n", encoding="utf-8")
        self.assertEqual(dashboard.language(None, root=root), "fr")
        self.assertEqual(dashboard.language("en", root=root), "en")
        with self.assertRaises(SystemExit):
            dashboard.language("de", root=root)

    def test_parse(self):
        self.assertEqual(dashboard.parse([]), (False, None))
        self.assertEqual(dashboard.parse(["--json", "--lang", "fr"]), (True, "fr"))
        for wrong in (["--lang"], ["--yaml"], ["fr"]):
            with self.assertRaises(SystemExit):
                dashboard.parse(wrong)


@unittest.skipUnless(importlib.util.find_spec("yaml"), "PyYAML (tools/requirements.txt)")
class Projects(unittest.TestCase):
    def config(self, project: Path, lang: str) -> dict:
        module = load(project / "dashboard.py")
        name = project.parent.name.capitalize()
        return dashboard.dashboard(name, module.VIEWS, module.MODES, module.EFFECT_ICONS, module.DEVICE_YAML, lang)

    def test_the_relay_on_the_add_ons_port(self):
        root = Path(temporary_folder())
        (root / ".env.example").write_text("ZS_HA_HOST=ha.lan\nZS_RELAY_PORT=\n", encoding="utf-8")
        module = load(PROJECTS[0] / "dashboard.py")

        def ports():
            config = dashboard.dashboard("X", module.VIEWS, module.MODES, module.EFFECT_ICONS, module.DEVICE_YAML, "en",
                                         root=root)
            return set(re.findall(r"ws://[^/\"]+:(\d+)/ws/", json.dumps(config)))

        self.assertEqual(ports(), {"8771"}, "the add-on's ws_port by default")
        (root / ".env").write_text("ZS_RELAY_PORT=9000\n", encoding="utf-8")
        self.assertEqual(ports(), {"9000"})
        (root / ".env").write_text("ZS_RELAY_PORT=port\n", encoding="utf-8")
        with self.assertRaises(SystemExit):
            ports()

    def test_every_project_in_every_language(self):
        self.assertTrue(PROJECTS)
        french = set(dashboard.LABELS["fr"].values()) - set(dashboard.LABELS["en"].values())
        for project in PROJECTS:
            configs = {lang: self.config(project, lang) for lang in dashboard.LANGUAGES}
            # The views' paths are URLs: the same in every language, in English.
            self.assertEqual(paths(configs["en"]), paths(configs["fr"]), project)
            self.assertNotIn("simulateur", json.dumps(paths(configs["en"])))
            # No French label left in the English dashboard.
            leftovers = [label for label in names(configs["en"]) if label in french or "(simulateur)" in label]
            self.assertEqual(leftovers, [], project)
            # A view that names the display's web page has a row opening it.
            for view, spec in zip(configs["en"]["views"], load(project / "dashboard.py").VIEWS):
                urls = [row["url"] for section in view["sections"] for card in section["cards"]
                        for row in card.get("entities", []) if row.get("type") == "weblink"]
                self.assertEqual(urls, [spec["web"]] if spec.get("web") else [], project)
            # Every mode button has a label in LABELS.
            for _, label, _ in load(project / "dashboard.py").MODES:
                self.assertIn(label, dashboard.LABELS["en"])

    def test_names_from_the_yaml(self):
        for project in PROJECTS:
            module = load(project / "dashboard.py")
            config = dashboard.load_yaml(module.DEVICE_YAML)
            # A mode renamed in the YAML: its button would call an unknown mode
            modes = {mode.get("name") for mode in config.get("zilloscope_mode", [])}
            self.assertLessEqual({name for name, _, _ in module.MODES}, modes, project)
            # An effect renamed: its icon would be the default one, the old key left (PR10)
            self.assertEqual(set(module.EFFECT_ICONS), set(dashboard.effect_names(module.DEVICE_YAML)), project)
            # The device's brightness given by the view: a light of its hardware YAML
            for spec in module.VIEWS:
                brightness = spec.get("brightness")
                if not brightness:
                    continue
                hardware = module.DEVICE_YAML.parent.glob(f"{project.parent.name}-*.yaml")
                lights = [light.get("name") for path in hardware
                          for light in dashboard.load_yaml(path).get("light") or [] if isinstance(light, dict)]
                self.assertIn(brightness, {f"light.{dashboard.object_id(spec['device'])}_{dashboard.object_id(name)}"
                                           for name in lights if name}, project)

    def test_entity_ids_follow_the_names_of_the_yaml(self):
        folder = Path(temporary_folder())
        device_yaml = folder / "x.yaml"
        device_yaml.write_text("zilloscope:\n  mode_sensor: {name: Current Mode}\n  display_switch: {name: Écran}\n"
                               "  brightness_number: !remove\n", encoding="utf-8")
        ids = dashboard.entities(device_yaml, "Big Display Simulator")
        self.assertEqual(ids, {"mode": "sensor.big_display_simulator_current_mode",
                               "display": "switch.big_display_simulator_ecran"})
        self.assertEqual(dashboard.object_id("  Zillo--minee 2 "), "zillo_minee_2")


if __name__ == "__main__":
    unittest.main()
