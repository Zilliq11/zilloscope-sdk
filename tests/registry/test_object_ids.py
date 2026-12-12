"""The object id the simulator gives an extension's entity (extension.entity_object_id, written by tools/gen_config.py
into zilloscope_config.h): the device's, by ESPHome's rule, for names with accents, apostrophes and brackets too. With
ESPHome's Python, as test_registry.py."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "components"))

from zilloscope import extension  # noqa: E402


class ObjectIds(unittest.TestCase):
    def test_as_the_device(self):
        for name, object_id in (("Display state", "display_state"), ("Wi-Fi signal", "wi-fi_signal"),
                                ("Paint images", "paint_images"), ("Luminosité", "luminosit_"),
                                ("Display (main)", "display__main_"), ("Mode d'affichage", "mode_d_affichage")):
            self.assertEqual(extension.entity_object_id(name), object_id, name)


if __name__ == "__main__":
    unittest.main()
