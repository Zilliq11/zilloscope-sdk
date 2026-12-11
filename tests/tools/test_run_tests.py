"""Unit tests of tools/run_tests.py: a suite that cannot run is told, and fails the run when strict:

    python3 -m unittest discover -s tests/tools
"""
import contextlib
import io
import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))

import run_tests  # noqa: E402


class Skipped(unittest.TestCase):
    def setUp(self):
        run_tests.skipped.clear()
        self.addCleanup(run_tests.skipped.clear)

    def run_quietly(self, function, *args):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            function(*args)
        return out.getvalue()

    def test_all_ran(self):
        self.assertEqual(self.run_quietly(run_tests.finish, True), "all suites ran\n")

    def test_without_cargo(self):
        with mock.patch.object(run_tests.shutil, "which", lambda name: None):
            self.assertIn("rust: skipped (no cargo", self.run_quietly(run_tests.rust_tests))
        self.assertEqual(run_tests.skipped, ["rust"])

    def test_without_node_modules(self):
        with mock.patch.object(run_tests, "ROOT", Path("/nowhere")):
            self.assertIn("web: skipped (no web/node_modules", self.run_quietly(run_tests.web_tests))
        self.assertEqual(run_tests.skipped, ["web"])

    def test_without_ha_test_venv(self):
        with mock.patch.object(run_tests, "ha_test_python", lambda: None):
            self.assertIn("integrations: skipped (no venv", self.run_quietly(run_tests.integration_tests))
        self.assertEqual(run_tests.skipped, ["integrations"])

    def test_listed_at_the_end(self):
        run_tests.skipped.extend(["rust", "web"])
        self.assertEqual(self.run_quietly(run_tests.finish, False), "skipped: rust, web\n")

    def test_strict_fails(self):
        run_tests.skipped.append("web")
        with self.assertRaises(SystemExit) as raised:
            run_tests.finish(True)
        self.assertIn("skipped: web", str(raised.exception))


if __name__ == "__main__":
    unittest.main()
