"""Unit tests of the icons a display compiles in (components/zilloscope/icons.py): the option naming one, the file read
and refused, the arrays as icon.h reads them, the icons a configuration uses and its fingerprint. With ESPHome's Python
(Pillow), as tools/run_tests.py runs them:

    ~/esphome/venv/bin/python -m unittest discover -s tests/registry
"""
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "components" / "zilloscope"))

import esphome.config_validation as cv  # noqa: E402
from PIL import Image  # noqa: E402

import icons  # noqa: E402
import registry  # noqa: E402
from test_registry import Registered, name  # noqa: E402

TEST_ICONS = ROOT / "tests" / "esphome" / "assets" / "icons"


def unpacked(icon, frame):
    """The palette indices of a frame, as icon.cpp reads its arrays (icon_index)."""
    pixels = icon.frames[frame][0]
    if icon.bits == 8:
        return list(pixels)
    row_bytes = (icon.size + 1) // 2
    return [pixels[y * row_bytes + x // 2] >> (4 if x % 2 == 0 else 0) & 0x0F
            for y in range(icon.size) for x in range(icon.size)]


class Option(unittest.TestCase):
    def test_the_name_of_its_file(self):
        validate = icons.icon(48)
        name = validate("youtube_views_48.gif")
        self.assertEqual((name, name.file), ("youtube_views_48", "youtube_views_48.gif"))
        self.assertEqual(validate.zs_icon, 48)
        self.assertEqual(registry.icon(16)("a1.png"), "a1")
        # an option is text for the C++ (its name in the table), and keeps its file
        self.assertEqual(registry._option_text(name).file, "youtube_views_48.gif")

    def test_refused_names(self):
        for bad in ("youtube_views", "YouTube.gif", "a-b.gif", "a__b.gif", "_a.gif", "a b.gif", "a/b.gif", "a.jpg",
                    "a.GIF", ".gif", ""):
            with self.subTest(bad=bad), self.assertRaises(cv.Invalid):
                icons.icon(16)(bad)


class Loading(unittest.TestCase):
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.folder)

    def test_a_gif_of_two_frames_in_4_bits(self):
        icon = icons.load(TEST_ICONS, "test_blink_16", 16)
        self.assertEqual((icon.size, icon.bits, len(icon.frames)), (16, 4, 2))
        self.assertEqual([duration for _, duration in icon.frames], [300, 700])
        self.assertEqual(icon.palette[0], 0)
        # every pixel: transparent (0) where the file is, else the RGB565 of its colour
        with Image.open(icon.path) as gif:
            for frame in range(2):
                gif.seek(frame)
                rgba = gif.convert("RGBA").tobytes()
                expected = [0 if rgba[i + 3] < 128 else icons.rgb565(*rgba[i:i + 3]) for i in range(0, len(rgba), 4)]
                self.assertEqual([icon.palette[i] if i else 0 for i in unpacked(icon, frame)], expected)

    def test_a_png_of_20_colours_in_8_bits(self):
        icon = icons.load(TEST_ICONS, "test_square_16", 16)
        self.assertEqual((icon.bits, len(icon.palette), len(icon.frames)), (8, 21, 1))
        self.assertEqual(icon.frames[0][1], icons.DEFAULT_DURATION_MS)
        self.assertEqual(unpacked(icon, 0)[0], 0, "a transparent corner")

    def test_odd_width_rows_start_a_new_byte(self):
        Image.new("RGBA", (5, 5), (255, 0, 0, 255)).save(self.folder / "odd_5.png")
        icon = icons.load(self.folder, "odd_5", 5)
        self.assertEqual(len(icon.frames[0][0]), 3 * 5)
        self.assertEqual(unpacked(icon, 0), [1] * 25)

    def test_refusals(self):
        Image.new("RGBA", (16, 16)).save(self.folder / "small_16.png")
        Image.new("RGBA", (16, 16)).save(self.folder / "wrong_48.png")
        many = Image.new("RGB", (16, 16))
        for i in range(256):  # 256 colours, distinct in RGB565
            many.putpixel((i % 16, i // 16), ((i % 32) << 3, (i // 32) << 2, 0))
        many.save(self.folder / "many_16.png")
        frames = [Image.new("RGB", (16, 16), (255, 0, 0) if i % 2 else (0, 0, 255)) for i in range(icons.MAX_FRAMES + 1)]
        frames[0].save(self.folder / "long_16.gif", save_all=True, append_images=frames[1:], duration=20)
        cases = {
            ("missing_16", 16): "no file missing_16.gif or missing_16.png",
            ("wrong_48", 48): "is 16 x 16, the type draws it at 48 x 48",
            ("many_16", 16): "256 colours, 255 at most",
            ("long_16", 16): f"{icons.MAX_FRAMES + 1} frames, {icons.MAX_FRAMES} at most",
        }
        for (icon_name, size), message in cases.items():
            with self.subTest(icon=icon_name), self.assertRaisesRegex(cv.Invalid, message):
                icons.load(self.folder, icon_name, size)
        self.assertEqual(icons.load(self.folder, "small_16", 16).bits, 4)
        # named by its file: that file, not another of the same name
        with self.assertRaisesRegex(cv.Invalid, "icon 'small_16': no file small_16.gif in"):
            icons.load(self.folder, icons.IconFile("small_16.gif"), 16)
        self.assertEqual(icons.load(self.folder, icons.IconFile("small_16.png"), 16).name, "small_16")

    def test_a_frame_without_duration(self):
        # A GIF counts in hundredths of a second: 0 (or less than 10 ms) is shown as browsers do, 100 ms.
        frames = [Image.new("RGB", (2, 2), color) for color in ((255, 0, 0), (0, 255, 0), (0, 0, 255))]
        frames[0].save(self.folder / "fast_2.gif", save_all=True, append_images=frames[1:], duration=[0, 10, 40])
        self.assertEqual([d for _, d in icons.load(self.folder, "fast_2", 2).frames],
                         [icons.DEFAULT_DURATION_MS, 10, 40])

    def test_the_source(self):
        icon = icons.load(TEST_ICONS, "test_blink_16", 16)
        text = icons.source([icon])
        self.assertIn('static const zilloscope::Icon kIcon0 = {"test_blink_16", 16, 16, 4, 6, kPalette0, 2, kFrames0, '
                      'kPixels0};', text)
        self.assertIn("static const zilloscope::IconFrame kFrames0[] = {{0, 300}, {128, 700}};", text)
        self.assertIn("registry.icons().add(&kIcon0);", text)


class UsedIcons(Registered):
    def setUp(self):
        super().setUp()
        self.folder = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.folder)
        shutil.copy(TEST_ICONS / "test_blink_16.gif", self.folder)
        shutil.copy(TEST_ICONS / "test_square_16.png", self.folder)
        registry.register_screen(name("screen"), "p::screens")
        registry.register_effect(name("badge"), "p::effects", schema=cv.Schema({cv.Optional("icon"): registry.icon(16)}))
        registry.register_mode_platform(name("effects"), "effects", "zilloscope::effects_register")
        for patch in (mock.patch.object(registry, "code_digest", lambda: "code-1"),
                      mock.patch.object(registry.CORE, "config_path", self.folder / "devices" / "lab.yaml")):
            patch.start()
            self.addCleanup(patch.stop)

    def full(self, *badges):
        screen = {"kind": "screen", "type": name("screen"), "options": {}}
        effects = [{"name": f"badge{i}", "effect": registry.type_ref("effect")({"type": name("badge"), **options})}
                   for i, options in enumerate(badges)]
        return {
            "zilloscope": {"project": "lab", "width": 35, "height": 25, "splash": True, "waiting_min_ms": 3000,
                           "seed": 7, "max_brightness": 1.0, "full_white_watts": 12.5, "e131_universe": 1,
                           "screens": {"splash": screen}, "icons_dir": str(self.folder)},
            "zilloscope_mode": [{"platform": name("effects"), "name": "effects"}],
            "zilloscope_effects": effects,
        }

    def test_the_icons_named_once_each(self):
        full = self.full({"icon": "test_blink_16.gif"}, {}, {"icon": "test_square_16.png"}, {"icon": "test_blink_16.gif"})
        self.assertEqual(registry.used_icons(full), [("test_blink_16", 16, "effect badge0: icon"),
                                                     ("test_square_16", 16, "effect badge2: icon")])
        self.assertEqual([icon.name for icon in registry.configuration(full).icons], ["test_blink_16", "test_square_16"])

    def test_the_icons_a_mode_names(self):
        # a mode platform names icons through its own options (the tiles mode's items): after the types', once each
        registry.register_mode_platform(name("tiles"), "tiles", "zilloscope::tiles_register",
                                        icons=lambda mode: [(icons.table_name(icon, 16), 16, "items") for icon in mode["icons"]])
        full = self.full({"icon": "test_blink_16.gif"})
        full["zilloscope_mode"].append({"platform": name("tiles"), "name": "tiles",
                                        "icons": ["test_square_16.png", "test_blink_16.gif"]})
        self.assertEqual(registry.used_icons(full), [("test_blink_16", 16, "effect badge0: icon"),
                                                     ("test_square_16", 16, "mode tiles: items")])

    def tiles(self, full, *named, reload_key=""):
        """A mode naming its icons as the tiles mode does: (name, spec) each"""
        registry.register_mode_platform(
            name("tiles"), "tiles", "zilloscope::tiles_register",
            icons=lambda mode: [(icons.table_name(icon, 16), 16, "items", {**spec, "base": icon,
                                                             **({"reload_key": reload_key} if reload_key else {})})
                                for icon, spec in mode["icons"]])
        full["zilloscope_mode"].append({"platform": name("tiles"), "name": "tiles", "icons": list(named)})
        return full

    def test_the_sources_of_the_icons(self):
        full = self.full({"icon": "test_blink_16.gif"})
        full["zilloscope"]["icons"] = {"source": "compiled", "base_url": "http://ha.local:8123/local/icons"}
        self.tiles(full, ("test_square_16.png", {}), ("logo.gif", {"source": "url"}),
                   ("star", {"source": "url", "file": "https://x.org/s.png"}), ("mine", {"source": "storage"}),
                   ("card", {"source": "sd", "file": "other"}), reload_key="tiles.reload")
        self.assertEqual(registry.used_icons(full), [("test_blink_16", 16, "effect badge0: icon"),
                                                     ("test_square_16", 16, "mode tiles: items")])
        self.assertEqual(registry.remote_icon_calls(full), [
            ("add_remote_icon", "logo", "http://ha.local:8123/local/icons/logo.gif",
             {"size": "16", "mode": "tiles", "reload_key": "tiles.reload"}),
            ("add_remote_icon", "star_16", "https://x.org/s.png",
             {"size": "16", "mode": "tiles", "reload_key": "tiles.reload"}),
            ("add_remote_icon", "mine_16", "storage:mine", {"size": "16", "mode": "tiles", "reload_key": "tiles.reload"}),
            ("add_remote_icon", "card_16", "sd:other", {"size": "16", "mode": "tiles", "reload_key": "tiles.reload"}),
        ])
        calls = registry.configuration(full).calls
        self.assertEqual([c[0] for c in calls if c[0] != "add_effect"], ["set_screen", *["add_remote_icon"] * 4,
                                                                         "add_mode", "add_mode"])

    def test_the_displays_source_by_default(self):
        full = self.full()
        full["zilloscope"]["icons"] = {"source": "storage"}
        self.tiles(full, ("mine", {}))
        self.assertEqual(registry.used_icons(full), [])
        self.assertEqual(registry.remote_icon_calls(full)[0][2], "storage:mine")

    def test_refused_icon_sources(self):
        full = self.tiles(self.full(), ("logo.gif", {"source": "url"}))
        with self.assertRaisesRegex(cv.Invalid, "give its file as a whole URL, or zilloscope: icons: base_url"):
            registry.remote_icon_calls(full)
        full = self.tiles(self.full({"icon": "test_blink_16.gif"}), ("test_blink_16.gif", {"source": "url"}))
        full["zilloscope"]["icons"] = {"base_url": "http://ha.local:8123/local/icons"}
        with self.assertRaisesRegex(cv.Invalid, "comes from two places"):
            registry.used_icons(full)

    def test_names_against_their_source(self):
        cases = [
            (("test_blink", {}), "icon 'test_blink' is compiled in: give the name of its file in the icons folder, "
                                 r"with its extension \(test_blink_16.gif or .png\)"),
            (("logo", {"source": "url"}), "icon 'logo' is downloaded from base_url: give the name of its file"),
            (("mine.gif", {"source": "storage"}), "icon 'mine.gif' is kept on the display .* without an extension"),
            (("card", {"source": "sd", "file": "card.png"}), "icon 'card.png' is kept on the display"),
        ]
        for icon, message in cases:
            full = self.tiles(self.full(), icon)
            full["zilloscope"]["icons"] = {"base_url": "http://ha.local:8123/local/icons"}
            with self.subTest(icon=icon), self.assertRaisesRegex(cv.Invalid, message):
                registry.icon_uses(full)
        # downloaded from its whole address: any name
        full = self.tiles(self.full(), ("star", {"source": "url", "file": "https://x.org/s.png"}))
        self.assertEqual(registry.remote_icon_calls(full)[0][1:3], ("star_16", "https://x.org/s.png"))

    def test_a_downloaded_file_at_one_size(self):
        registry.register_mode_platform(
            name("tiles"), "tiles", "zilloscope::tiles_register",
            icons=lambda mode: [(icons.table_name("logo.gif", size), size, "items", {"source": "url", "base": "logo.gif"})
                                for size in mode["sizes"]])
        full = self.full()
        full["zilloscope"]["icons"] = {"base_url": "http://ha.local:8123/local/icons"}
        full["zilloscope_mode"].append({"platform": name("tiles"), "name": "tiles", "sizes": [16, 48]})
        with self.assertRaisesRegex(cv.Invalid, "icon 'logo.gif' is drawn at two sizes"):
            registry.icon_uses(full)

    def test_a_kept_icon_needs_the_page(self):
        full = self.tiles(self.full(), ("mine", {"source": "storage"}), ("card", {"source": "sd"}))
        with self.assertRaisesRegex(cv.Invalid, "mode tiles: items: icon mine_16 kept on the display .* zilloscope_web:"):
            registry.check_kept_icons(full)
        full["zilloscope_web"] = {}
        registry.check_kept_icons(full)  # its storage and its card reader: the hardware's YAML

    def test_a_missing_file_says_where_it_is_named(self):
        with self.assertRaisesRegex(cv.Invalid, "effect badge0: icon: icon 'nothing_16': no file nothing_16.gif in"):
            registry.loaded_icons(self.full({"icon": "nothing_16.gif"}))

    def test_the_default_folder_is_the_projects_assets(self):
        self.assertEqual(icons.icons_dir({}, "/p/esphome/devices/p.yaml"), Path("/p/assets/icons").resolve())

    def test_fingerprint(self):
        without = registry.configuration(self.full({}))
        self.assertEqual(without.icons, [])
        first = registry.configuration(self.full({"icon": "test_blink_16.gif"}))
        self.assertNotEqual(first.fingerprint, without.fingerprint)
        self.assertEqual(registry.configuration(self.full({"icon": "test_blink_16.gif"})).fingerprint, first.fingerprint)
        # another drawing in the same file: another fingerprint
        Image.new("RGBA", (16, 16), (255, 0, 0, 255)).save(self.folder / "test_blink_16.gif")
        self.assertNotEqual(registry.configuration(self.full({"icon": "test_blink_16.gif"})).fingerprint, first.fingerprint)


if __name__ == "__main__":
    unittest.main()
