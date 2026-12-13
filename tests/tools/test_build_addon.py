"""Unit tests of tools/build_addon.py (the version of the add-on's config.yaml, its build environment, the add-on
gathered in build/addon/):

    python3 -m unittest discover -s tests/tools
"""
import os
import re
import sys
import unittest
from pathlib import Path
from unittest import mock

from helpers import temporary_folder

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))

import build_addon  # noqa: E402
from build_addon import CRATES, SOURCES, architecture, assemble, bump, files, version  # noqa: E402


class Version(unittest.TestCase):
    def test_bump(self):
        config = Path(temporary_folder()) / "config.yaml"
        config.write_text('name: Zilloscope Cast\nversion: "0.1.9"\nslug: zilloscope_cast\n', encoding="utf-8")
        self.assertEqual(bump(config), ("0.1.9", "0.1.10"))
        self.assertEqual(version(config), "0.1.10")
        self.assertEqual(config.read_text(encoding="utf-8"),
                         'name: Zilloscope Cast\nversion: "0.1.10"\nslug: zilloscope_cast\n')

    def test_repository(self):
        self.assertRegex(version(Path(__file__).resolve().parents[2] / "addon/zilloscope_cast/config.yaml"),
                         r"^\d+\.\d+\.\d+$")


class Reproducible(unittest.TestCase):
    def test_paths_rewritten_and_rust_linker(self):
        environ = build_addon.reproducible({"CARGO_HOME": "/home/jean dupont/.cargo"})
        flags = environ["CARGO_ENCODED_RUSTFLAGS"].split("\x1f")  # each flag whole, spaces included
        self.assertEqual(flags, [f"--remap-path-prefix={build_addon.WORKSPACE}=/zilloscope/addon",
                                 f"--remap-path-prefix={build_addon.TARGET_DIR}=/zilloscope/build/rust",
                                 "--remap-path-prefix=/home/jean dupont/.cargo=/cargo"])
        self.assertEqual(environ["CARGO_TARGET_X86_64_UNKNOWN_LINUX_MUSL_LINKER"], "rust-lld")
        self.assertEqual(environ["CARGO_TARGET_DIR"], str(build_addon.TARGET_DIR))

    def test_linker_of_the_target_built(self):
        environ = build_addon.reproducible({}, target="aarch64-unknown-linux-musl")
        self.assertEqual(environ["CARGO_TARGET_AARCH64_UNKNOWN_LINUX_MUSL_LINKER"], "rust-lld")
        self.assertNotIn("CARGO_TARGET_X86_64_UNKNOWN_LINUX_MUSL_LINKER", environ)


class Architecture(unittest.TestCase):
    def test_given_then_setting_then_amd64(self):
        with mock.patch.dict(os.environ, {"ZS_HA_ARCH": "aarch64"}):
            self.assertEqual(architecture("amd64"), "amd64")
            self.assertEqual(architecture(), "aarch64")
        with mock.patch.object(build_addon.zstool.env, "get", lambda key, **options: None):
            self.assertEqual(architecture(), "amd64")

    def test_unknown_refused(self):  # decision D-A6: no 32-bit Home Assistant
        with self.assertRaises(SystemExit):
            architecture("armv7")

    def test_files_of_one_architecture(self):
        self.assertEqual(files("aarch64")[-2:], ("bin/aarch64/zilloscope-relay", "bin/aarch64/zilloscope-cast"))
        self.assertTrue(set(SOURCES) <= set(files("amd64")))

class Assemble(unittest.TestCase):
    def setUp(self):
        root = Path(temporary_folder())
        self.addon, self.release, self.stage = root / "zilloscope_cast", root / "release", root / "stage"
        for name in SOURCES:
            (self.addon / name).parent.mkdir(parents=True, exist_ok=True)
            (self.addon / name).write_text(name, encoding="utf-8")
        self.release.mkdir()

    def test_sources_and_binaries_only(self):
        for crate in CRATES:
            (self.release / crate).write_bytes(crate.encode())
            (self.release / crate).chmod(0o755)
        (self.addon / "notes.txt").write_text("not shipped", encoding="utf-8")
        (self.stage / "bin").mkdir(parents=True)
        (self.stage / "bin" / "old-binary").write_bytes(b"gone")
        assemble("aarch64", self.addon, self.release, self.stage)
        found = sorted(path.relative_to(self.stage).as_posix() for path in self.stage.rglob("*") if path.is_file())
        self.assertEqual(found, sorted(files("aarch64")))  # one architecture only, the old binary gone
        self.assertEqual((self.stage / "config.yaml").read_text(encoding="utf-8"), "config.yaml")
        self.assertTrue((self.stage / "bin" / "aarch64" / CRATES[0]).stat().st_mode & 0o100)

    def test_binaries_missing(self):
        with self.assertRaises(SystemExit):
            assemble("amd64", self.addon, self.release, self.stage)
        self.assertFalse(self.stage.exists())


if __name__ == "__main__":
    unittest.main()


class DeployOrder(unittest.TestCase):
    def test_binaries_first_config_last(self):
        from deploy_addon import ordered
        names = ordered(files("amd64"))
        self.assertEqual(names[-1], "config.yaml")
        self.assertEqual(set(names[:2]), {"bin/amd64/zilloscope-relay", "bin/amd64/zilloscope-cast"})
        self.assertEqual(sorted(names), sorted(files("amd64")))


class DeployArchitecture(unittest.TestCase):
    """deploy_addon.py refuses programs of another processor than Home Assistant's (plan arm64, A5)."""

    def test_same_processor_goes(self):
        from deploy_addon import check_arch
        check_arch("aarch64", supervisor_arch=lambda: "aarch64")

    def test_other_processor_refused(self):
        from deploy_addon import check_arch
        with self.assertRaises(SystemExit) as raised:
            check_arch("amd64", supervisor_arch=lambda: "aarch64")
        self.assertIn("ZS_HA_ARCH=aarch64", str(raised.exception))

    def test_no_answer_goes_on(self):
        from deploy_addon import check_arch
        check_arch("amd64", supervisor_arch=lambda: None)


class AddonArchitectures(unittest.TestCase):
    def test_config_offers_the_built_ones(self):  # decision D-A6: no 32-bit
        text = (build_addon.ADDON / "config.yaml").read_text(encoding="utf-8")
        listed = re.findall(r"^  - (\w+)$", text.split("arch:", 1)[1].split("\n\n", 1)[0], re.M)
        self.assertEqual(sorted(listed), sorted(build_addon.TARGETS))
