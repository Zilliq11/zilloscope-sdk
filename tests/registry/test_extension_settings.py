"""The capabilities' settings (each component's settings function, registry.register_extension): what each extension's
implementation gets of its block of the shared YAML (components/zilloscope_<capability>/<capability>_extension.h).
The components are imported as ESPHome imports them, from the repository's components folder:

    ~/esphome/venv/bin/python -m unittest discover -s tests/registry
"""
import importlib
import unittest
from pathlib import Path

import esphome.components

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT / "components") not in esphome.components.__path__:
    esphome.components.__path__.append(str(ROOT / "components"))


def component(name):
    return importlib.import_module(f"esphome.components.{name}")


class CapabilitySettings(unittest.TestCase):
    def test_light(self):
        # the curve as the extension parses it (auto_brightness.h); none without a curve
        light = component("zilloscope_light")
        block = {"curve": [{"lux": 0, "brightness": 0.1}, {"lux": 150.5, "brightness": 0.6}], "smoothing": 10000,
                 "hysteresis": 0.05, "floor": 0.03}
        self.assertEqual(light.settings(block), {"curve": "0:10,150.5:60;10000;5;3"})
        self.assertEqual(light.settings({"smoothing": 10000, "hysteresis": 0.05, "floor": 0}), {})

    def test_presence(self):
        # the absence that darkens the display, in milliseconds; none without when_absent
        presence = component("zilloscope_presence")
        self.assertEqual(presence.settings({"when_absent": {"after": 600000, "action": "screen_off"}}),
                         {"absent_off_ms": 600000})
        self.assertEqual(presence.settings({}), {})

    def test_motion(self):
        # the action on a tap; none without on_tap
        motion = component("zilloscope_motion")
        self.assertEqual(motion.settings({"on_tap": "next_effect"}), {"on_tap": "next_effect"})
        self.assertEqual(motion.settings({}), {})

    def test_speaker(self):
        # the notification types that sound as a mask (all by default), the quiet hours in minutes, when given
        speaker = component("zilloscope_speaker")
        self.assertEqual(speaker.settings({}), {"notifications": 0b1111})
        rule = {"notifications": ["alert", "info"], "quiet_hours": {"from": {"hour": 22, "minute": 30, "second": 0},
                                                                  "to": {"hour": 7, "minute": 0, "second": 0}}}
        self.assertEqual(speaker.settings(rule), {"notifications": 0b0101, "quiet_from_min": 1350, "quiet_to_min": 420})

    def test_declared(self):
        # each capability with a rule hands its settings function to its declaration
        for name in ("light", "presence", "motion", "speaker"):
            module = component(f"zilloscope_{name}")
            info = module.capability.registry.extension(name)
            self.assertIs(info.settings, module.settings, name)


if __name__ == "__main__":
    unittest.main()


class BindingCalibration(unittest.TestCase):
    """A binding's calibration (capability.py, binding_schema): its options, and its values as the extension gets
    them."""

    def setUp(self):
        self.capability = component("zilloscope.capability")
        self.cls = component("zilloscope").zilloscope_ns.class_("TestBinding")

    def keys(self, schema):
        return {str(key) for key in schema.schema}

    def test_options(self):
        import esphome.config_validation as cv
        plain = self.capability.binding_schema(self.cls, {})
        self.assertNotIn("calibration", self.keys(plain))
        self.assertNotIn("setup_state", self.keys(plain))
        calibrated = self.capability.binding_schema(self.cls, {}, calibration={"offset": cv.float_})
        self.assertIn("calibration", self.keys(calibrated))
        self.assertIn("setup_state", self.keys(calibrated))

    def test_text(self):
        text = self.capability.calibration_text
        self.assertEqual(text(True), "true")
        self.assertEqual(text(0.1234567891), "0.1234567891")  # every digit kept
        self.assertEqual(text(3), "3")
        self.assertEqual(text("xy"), "xy")


class MotionCalibration(unittest.TestCase):
    """The motion binding's calibration: (zilloscope_motion): the setup assistant's rotation and tap threshold."""

    def test_declared(self):
        motion = component("zilloscope_motion")
        self.assertTrue(motion.capability.registry.extension("motion").setup)

    def test_rotation(self):
        import esphome.config_validation as cv
        rotation = component("zilloscope_motion")._rotation
        quarter = "0.00000,-1.00000,0.00000,1.00000,0.00000,0.00000,0.00000,0.00000,1.00000"
        self.assertEqual(rotation(quarter), quarter)
        for wrong in ("1,0,0,0,1,0,0,0", "2,0,0,0,1,0,0,0,1", "1,0,0,1,0,0,0,0,1", "a,0,0,0,1,0,0,0,1"):
            with self.assertRaises(cv.Invalid, msg=wrong):
                rotation(wrong)


class MicCalibration(unittest.TestCase):
    """The mic binding's calibration: (zilloscope_mic): the room's quiet and a loud noise."""

    def test_declared(self):
        self.assertTrue(component("zilloscope_mic").capability.registry.extension("mic").setup)

    def test_range(self):
        import esphome.config_validation as cv
        mic = component("zilloscope_mic")
        self.assertEqual(mic._decibels("-58.5dB"), -58.5)
        ok = {"calibration": {"floor": -60.0, "ceiling": -20.0}}
        self.assertEqual(mic._check_range(ok), ok)
        self.assertEqual(mic._check_range({}), {})
        for wrong in ({"floor": -30.0, "ceiling": -25.0}, {"floor": -20.0, "ceiling": -60.0}, {"floor": -60.0}):
            with self.assertRaises(cv.Invalid, msg=str(wrong)):
                mic._check_range({"calibration": wrong})


class LightCalibration(unittest.TestCase):
    """The light binding's calibration: (zilloscope_light): the learned points of the automatic brightness."""

    def test_declared(self):
        self.assertTrue(component("zilloscope_light").capability.registry.extension("light").setup)

    def test_points(self):
        import esphome.config_validation as cv
        points = component("zilloscope_light")._points
        self.assertEqual(points("3:8,120:35,800:80"), "3:8,120:35,800:80")
        for wrong in ("3:8", "3:8,2:20", "3:8,120", "3:8,120:135", "a:8,120:35", ",".join(f"{i}:{i}" for i in range(9))):
            with self.assertRaises(cv.Invalid, msg=wrong):
                points(wrong)


class RtcCheck(unittest.TestCase):
    """The rtc binding (zilloscope_rtc): its assistant, a check; the RTC platforms it can write the time to."""

    def test_declared(self):
        rtc = component("zilloscope_rtc")
        self.assertTrue(rtc.capability.registry.extension("rtc").setup)
        self.assertIn("pcf85063", rtc.WRITABLE)
        self.assertNotIn("homeassistant", rtc.WRITABLE)


class SpeakerCalibration(unittest.TestCase):
    """The speaker binding's calibration: (zilloscope_speaker): the chimes' volume, in percent."""

    def test_declared(self):
        self.assertTrue(component("zilloscope_speaker").capability.registry.extension("speaker").setup)

    def test_volume(self):
        import esphome.config_validation as cv
        volume = component("zilloscope_speaker")._volume
        self.assertEqual(volume("40%"), 40.0)
        self.assertEqual(volume(55), 55.0)
        for wrong in (-1, 101, "loud"):
            with self.assertRaises(cv.Invalid, msg=str(wrong)):
                volume(wrong)


class SdCheck(unittest.TestCase):
    """The sd binding (zilloscope_sd): its assistant, a check."""

    def test_declared(self):
        self.assertTrue(component("zilloscope_sd").capability.registry.extension("sd").setup)


class PresenceCalibration(unittest.TestCase):
    """The presence binding's calibration: (zilloscope_presence): the delay before the display goes dark."""

    def test_declared(self):
        self.assertTrue(component("zilloscope_presence").capability.registry.extension("presence").setup)

    def test_after(self):
        import esphome.config_validation as cv
        after = component("zilloscope_presence")._after
        self.assertEqual(after(300), 300.0)
        self.assertEqual(after("5min"), 300.0)
        self.assertEqual(after(0), 0.0)
        for wrong in (-5, 200000, "soon"):
            with self.assertRaises(cv.Invalid, msg=str(wrong)):
                after(wrong)
