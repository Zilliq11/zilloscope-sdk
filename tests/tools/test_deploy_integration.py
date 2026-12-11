"""Unit tests of tools/deploy_integration.py (which files go to Home Assistant's custom_components/):

    python3 -m unittest discover -s tests/tools
"""
import contextlib
import io
import sys
import unittest
from pathlib import Path

from helpers import temporary_folder

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))

import deploy_integration  # noqa: E402
import zstool.ha  # noqa: E402


class FakeHome:
    """A copy method over a dict {path on Home Assistant: bytes}."""

    automatic = True

    def __init__(self, held=None):
        self.held = dict(held or {})
        self.put_calls = []

    def where(self, folder):
        return folder.absolute

    def hashes(self, folder, names):
        return {n: zstool.ha.sha256(self.held[f"{folder.path}/{n}"]) if f"{folder.path}/{n}" in self.held else None
                for n in names}

    def listing(self, folder):
        prefix = folder.path + "/"
        return [(k[len(prefix):], len(v)) for k, v in self.held.items() if k.startswith(prefix)]

    def put(self, folder, source, names):
        self.put_calls.append(list(names))
        for name in names:
            self.held[f"{folder.path}/{name}"] = (source / name).read_bytes()


class Integration(unittest.TestCase):
    def setUp(self):
        self.folder = Path(temporary_folder()) / "custom_components" / "zilloscope_demo"
        (self.folder / "translations").mkdir(parents=True)
        (self.folder / "__pycache__").mkdir()
        (self.folder / "manifest.json").write_text('{"domain": "zilloscope_demo", "version": "1.2.3"}')
        (self.folder / "__init__.py").write_text("init")
        (self.folder / "translations" / "en.json").write_text("{}")
        (self.folder / "__pycache__" / "x.cpython-314.pyc").write_bytes(b"cache")
        (self.folder / "stray.pyc").write_bytes(b"cache")

    def run_deploy(self, home, dry=False):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            copied = deploy_integration.deploy("zilloscope-demo", self.folder, home, dry)
        return copied, out.getvalue()

    def test_files_leave_the_caches_out(self):
        self.assertEqual(deploy_integration.files(self.folder), ["__init__.py", "manifest.json",
                                                                 "translations/en.json"])

    def test_copies_only_what_differs(self):
        home = FakeHome({"custom_components/zilloscope_demo/__init__.py": b"init",
                         "custom_components/zilloscope_demo/manifest.json": b"old",
                         "custom_components/zilloscope_demo/gone.py": b"old file",
                         "custom_components/zilloscope_demo/__pycache__/y.pyc": b"cache"})
        copied, text = self.run_deploy(home)
        self.assertTrue(copied)
        self.assertEqual(home.put_calls, [["manifest.json", "translations/en.json"]])
        self.assertIn("zilloscope_demo 1.2.3", text)
        self.assertIn("gone.py: on Home Assistant only (not removed)", text)
        self.assertNotIn("y.pyc", text)
        copied, text = self.run_deploy(home)
        self.assertFalse(copied)
        self.assertIn("nothing to copy", text)

    def test_dry_run_copies_nothing(self):
        home = FakeHome()
        copied, text = self.run_deploy(home, dry=True)
        self.assertTrue(copied)
        self.assertEqual(home.put_calls, [])
        self.assertIn("dry run", text)

    def test_manual_says_where(self):
        copied, text = self.run_deploy(zstool.ha.Manual())
        self.assertTrue(copied)
        self.assertIn("custom_components/zilloscope_demo", text)


class Arguments(unittest.TestCase):
    def test_the_repository_has_zilloscope_flights(self):
        known = deploy_integration.integrations()
        self.assertEqual(known["zilloscope-flights"].name, "zilloscope_flights")

    def test_parse(self):
        known = {"zilloscope-flights": Path("x")}
        self.assertEqual(deploy_integration.parse([], known), (False, ["zilloscope-flights"]))
        self.assertEqual(deploy_integration.parse(["--dry-run", "zilloscope-flights"], known),
                         (True, ["zilloscope-flights"]))
        with self.assertRaises(SystemExit):
            deploy_integration.parse(["other"], known)
        with self.assertRaises(SystemExit):
            deploy_integration.parse(["--force"], known)


if __name__ == "__main__":
    unittest.main()
