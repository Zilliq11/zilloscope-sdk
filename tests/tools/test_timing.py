"""The measurement firmware of a display (projects/<name>/esphome/devices/<name>-timing.yaml) has every type of effect
of the project, those that the display's own YAML leaves out included: it says whether everything fits in the flash."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from zstool import effect_bench  # noqa: E402
from zstool.addon_options import load_yaml  # noqa: E402


def entries(yaml: Path) -> list:
    """(type, name) of the effects that a YAML lists itself, without those of the files it includes."""
    return [(kind, (options or {}).get("name")) for entry in load_yaml(yaml).get("zilloscope_effects") or []
            for kind, options in entry.items()]


class Timing(unittest.TestCase):
    def test_every_effect(self):
        found = sorted(ROOT.glob("projects/*/esphome/devices/*-timing.yaml"))
        self.assertTrue(found)
        for timing in found:
            project = timing.name.removesuffix("-timing.yaml")
            with self.subTest(project=project):
                shared = effect_bench.project_yaml(project)
                own, others = entries(shared), entries(timing)
                listed = {kind for kind, _ in own + others}
                self.assertEqual(sorted(set(effect_bench.effect_types(shared)) - listed), [],
                                 f"types of effect to add to {timing.name}")
                names = [name for _, name in own + others]
                self.assertEqual(len(names), len(set(names)), "a name twice")


if __name__ == "__main__":
    unittest.main()
