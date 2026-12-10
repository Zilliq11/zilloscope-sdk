"""Tests of the tiles mode's icons (projects/*/assets/icons/): the style rules of the new-icon skill, and every GIF
made by a module of tools/icons/ is what that module draws. Needs Pillow: run with ESPHome's Python, as
tools/run_tests.py does.

    python3 -m unittest discover -s tests/icons
"""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "icons"))

import kit  # noqa: E402
import make_icons  # noqa: E402

NAME = re.compile(r"^(?P<subject>[a-z0-9]+(?:_[a-z0-9]+)*)_(?P<size>\d+)\.gif$")


def icon_files() -> list:
    return sorted(ROOT.glob("projects/*/assets/icons/*.gif"))


class StyleRules(unittest.TestCase):
    def test_there_are_icons(self):
        self.assertTrue(icon_files())

    def test_every_file_is_named_by_subject_and_size_at_its_projects_size(self):
        for file in icon_files():
            with self.subTest(file=file.name):
                match = NAME.match(file.name)
                self.assertIsNotNone(match, "<subject>_<size>.gif, in lower case")
                project = file.parents[2].name
                size = int(match["size"])
                self.assertIn(size, kit.PROJECT_SIZES.get(project, ()), f"not a size of {project}'s tiles view")
                frames = kit.read(file)
                self.assertTrue(all(image.size == (size, size) for image, _ in frames))

    def test_every_subject_exists_at_every_projects_size(self):
        subjects = {NAME.match(f.name)["subject"] for f in icon_files() if NAME.match(f.name)}
        for subject in subjects:
            for size in kit.made_sizes():
                with self.subTest(subject=subject, size=size):
                    self.assertTrue(kit.path(subject, size).exists())

    def test_the_animation_loops_and_ends_on_a_hold(self):
        for file in icon_files():
            with self.subTest(file=file.name):
                frames = kit.read(file)
                self.assertLessEqual(len(frames), kit.MAX_FRAMES)
                durations = [ms for _, ms in frames]
                self.assertTrue(all(ms > 0 and ms % 10 == 0 for ms in durations), durations)
                if len(frames) > 1:
                    with kit.Image.open(file) as gif:
                        self.assertEqual(gif.info.get("loop"), 0, "loops forever")
                    self.assertGreaterEqual(durations[-1], 1500, "ends on a hold")

    def test_few_colours_and_no_black(self):
        for file in icon_files():
            with self.subTest(file=file.name):
                colours = set()
                for pixels, _ in kit.decoded(kit.read(file)):
                    colours.update(p for p in pixels if p[3])
                    self.assertTrue(all(p[3] in (0, 255) for p in pixels), "no half transparency")
                self.assertLessEqual(len(colours) + 1, kit.MAX_COLOURS)
                self.assertNotIn((0, 0, 0, 255), colours, "black is a LED off: transparent instead")


class Generated(unittest.TestCase):
    def test_every_module_draws_the_files_on_disk(self):
        for subject in make_icons.subjects():
            with self.subTest(subject=subject):
                self.assertEqual(make_icons.check(subject), [])

    def test_every_module_draws_every_size_within_the_rules(self):
        # the sizes kept for other displays (no GIF yet) must stay valid too
        for subject in make_icons.subjects():
            for d in make_icons.drawings(subject):
                with self.subTest(subject=subject, size=d.size):
                    pixels = d.body.union(*(p for _, p in d.symbols))
                    self.assertTrue(pixels)
                    self.assertTrue(all(0 <= x < d.size and 0 <= y < d.size for x, y in pixels), "inside its square")
                    frames = kit.frames(d)
                    self.assertLessEqual(len(frames), kit.MAX_FRAMES)
                    self.assertLessEqual(len(kit._palette(d)), kit.MAX_COLOURS)

    def test_the_kit_s_motion(self):
        d = kit.Drawing(16, kit.rounded_rect(0, 2, 16, 11, 3), (255, 0, 0), sparkle=(14, 1))
        frames = kit.frames(d)
        durations = [ms for _, ms in frames]
        self.assertEqual(durations[-1], kit.HOLD_MS)
        self.assertEqual(durations.count(kit.SPARKLE_MS), 2 * kit.SPARKLE_ARM[16] + 1)
        self.assertTrue(all(ms == kit.SWEEP_MS for ms in durations[:-(2 * kit.SPARKLE_ARM[16] + 2)]))



def tiles_views(project):
    """(view, icon size) of the tiles views a project's components declare (registry.register_view(..., traits=)),
    read by importing them against a registry that only records."""
    import importlib.util
    import types
    from unittest import mock

    recorder = mock.MagicMock()
    package = types.ModuleType("esphome.components.zilloscope")
    package.registry = recorder
    with mock.patch.dict(sys.modules, {"esphome.components.zilloscope": package}):
        for init in sorted((ROOT / "projects" / project / "esphome" / "components").glob("*/__init__.py")):
            spec = importlib.util.spec_from_file_location(f"zs_icons_test.{project}.{init.parent.name}", init)
            try:
                spec.loader.exec_module(importlib.util.module_from_spec(spec))
            except ImportError:
                continue  # a component importing more of the core than the registry: it declares no view here
    return [(call.args[1], call.kwargs["traits"]["icon_size"]) for call in recorder.register_view.call_args_list
            if call.args[0] == "tiles" and "traits" in call.kwargs]


class ViewSizes(unittest.TestCase):
    def test_a_tiles_view_draws_its_icons_at_its_projects_size(self):
        # One truth for a project's icon size: kit.PROJECT_SIZES, the GIFs it makes, and what its views declare.
        found = 0
        for project, sizes in kit.PROJECT_SIZES.items():
            for view, size in tiles_views(project):
                found += 1
                with self.subTest(view=view):
                    self.assertIn(size, sizes, f"{view} declares icons of {size}, {project}'s are {sizes}")
        self.assertGreater(found, 0, "no tiles view found: the test reads nothing")


if __name__ == "__main__":
    unittest.main()
