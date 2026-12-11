"""Unit tests of the tools' shared code (tools/zstool), with the standard library only:

    python3 -m unittest discover -s tests/tools
"""
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from helpers import temporary_folder

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))

from build_wasm import parse  # noqa: E402
from zstool import ROOT, env, interpreter, locate, toolchain  # noqa: E402
from zstool.displays import displays  # noqa: E402
from zstool.doctor import expected_versions, satisfies  # noqa: E402


class Env(unittest.TestCase):
    def setUp(self):
        self.root = Path(temporary_folder())
        (self.root / ".env.example").write_text(
            "# comment\nA=example\nB=example\nC=\nQ=\"quoted value\"\nW=\\\\host\nD=first\nD=last\n", encoding="utf-8")
        (self.root / ".env").write_text("B = local \nC=local\nE=\n", encoding="utf-8")

    def get(self, key, environ=None, default=None):
        return env.get(key, default, root=self.root, environ=environ or {})

    def test_precedence(self):
        self.assertEqual(self.get("A"), "example")
        self.assertEqual(self.get("B"), "local")
        self.assertEqual(self.get("B", {"B": "environment"}), "environment")

    def test_empty_means_not_set(self):
        self.assertEqual(self.get("C"), "local")            # empty in .env.example, set in .env
        self.assertEqual(self.get("A", {"A": ""}), "example")  # empty in the environment
        self.assertIsNone(self.get("E"))
        self.assertEqual(self.get("E", default="fallback"), "fallback")

    def test_values_as_written(self):
        self.assertEqual(self.get("Q"), "quoted value")
        self.assertEqual(self.get("W"), "\\\\host")
        self.assertEqual(self.get("D"), "last")

    def test_require_and_origin(self):
        with self.assertRaises(SystemExit):
            env.require("MISSING", root=self.root, environ={})
        self.assertEqual(env.origin("A", root=self.root, environ={}), ".env.example")
        self.assertEqual(env.origin("B", root=self.root, environ={}), ".env")
        self.assertEqual(env.origin("B", root=self.root, environ={"B": "x"}), "environment")

    def test_an_example_only_key_is_refused_from_the_example(self):
        (self.root / ".env.example").write_text("ZS_PC_HOST=192.0.2.21\n", encoding="utf-8")
        with self.assertRaises(SystemExit) as refused:
            env.require("ZS_PC_HOST", root=self.root, environ={})
        self.assertIn("example", str(refused.exception))
        self.assertEqual(env.get("ZS_PC_HOST", root=self.root, environ={}), "192.0.2.21")  # still shown as it is
        self.assertEqual(env.require("ZS_PC_HOST", root=self.root, environ={"ZS_PC_HOST": "10.0.0.5"}), "10.0.0.5")
        (self.root / ".env").write_text("ZS_PC_HOST=10.0.0.6\n", encoding="utf-8")
        self.assertEqual(env.require("ZS_PC_HOST", root=self.root, environ={}), "10.0.0.6")


class Displays(unittest.TestCase):
    def test_projects_then_testbed(self):
        root = Path(temporary_folder())
        for project in ("zeta", "alpha"):
            devices = root / "projects" / project / "esphome" / "devices"
            devices.mkdir(parents=True)
            (devices / f"{project}.yaml").write_text("", encoding="utf-8")
            (devices / f"{project}-esp32.yaml").write_text("", encoding="utf-8")  # hardware: not a display
        (root / "projects" / "notes").mkdir()
        testbed = root / "tests" / "esphome" / "devices"
        testbed.mkdir(parents=True)
        (testbed / "testbed.yaml").write_text("", encoding="utf-8")
        self.assertEqual(list(displays(root)), ["alpha", "zeta", "testbed"])

    def test_repository(self):
        self.assertIn("testbed", displays(ROOT))


class BuildWasmArguments(unittest.TestCase):
    known = {"alpha": None, "beta": None, "testbed": None}

    def test_defaults(self):
        self.assertEqual(parse([], self.known), (["alpha", "beta", "testbed"], ("sim", "web")))

    def test_names_and_part(self):
        self.assertEqual(parse(["beta", "web"], self.known), (["beta"], ("web",)))
        self.assertEqual(parse(["sim", "alpha", "web"], self.known), (["alpha"], ("web",)))

    def test_unknown(self):
        with self.assertRaises(SystemExit) as raised:
            parse(["gamma"], self.known)
        self.assertIn("unknown display: gamma", str(raised.exception))


class Locate(unittest.TestCase):
    def test_cache_dir(self):
        with mock.patch.dict(os.environ, {"XDG_CACHE_HOME": "/tmp/xdg"}), mock.patch.object(locate, "WINDOWS", False):
            self.assertEqual(locate.cache_dir(), Path("/tmp/xdg/zilloscope"))
        with mock.patch.dict(os.environ, {"LOCALAPPDATA": "C:/Users/u/AppData/Local"}), \
                mock.patch.object(locate, "WINDOWS", True):
            self.assertEqual(locate.cache_dir(), Path("C:/Users/u/AppData/Local/zilloscope"))


    def test_ha_test_python(self):
        with tempfile.TemporaryDirectory() as folder:
            python = Path(folder) / "python"
            with mock.patch.object(locate.env, "get", lambda key: str(python) if key == "ZS_HA_TEST_PYTHON" else ""):
                self.assertIsNone(locate.ha_test_python())  # set but missing
                python.touch()
                self.assertEqual(locate.ha_test_python(), python)
            with mock.patch.object(locate.env, "get", lambda key: ""), \
                    mock.patch.object(locate, "cache_dir", lambda: Path(folder)), \
                    mock.patch.object(locate, "WINDOWS", False):
                self.assertIsNone(locate.ha_test_python())
                venv = Path(folder) / "venv-ha-test" / "bin"
                venv.mkdir(parents=True)
                (venv / "python").touch()
                self.assertEqual(locate.ha_test_python(), venv / "python")


class Versions(unittest.TestCase):
    def test_satisfies(self):
        self.assertTrue(satisfies("22.18.0", ">=22.12"))
        self.assertFalse(satisfies("22.11.9", ">=22.12"))
        self.assertTrue(satisfies("1.100.0", "1.100"))
        self.assertFalse(satisfies("1.99.2", "1.100"))
        self.assertTrue(satisfies("2026.11.1", "2026.11.1"))
        self.assertIsNone(satisfies("1.0", None))

    def test_expected_versions(self):
        expected = expected_versions(ROOT)
        self.assertRegex(expected["esphome"], r"^\d{4}\.\d+\.\d+$")
        self.assertTrue(expected["node"].startswith(">="))



class DoctorDocker(unittest.TestCase):
    def test_build_tools_come_from_the_image(self):
        from unittest import mock
        from zstool import doctor
        image = {name: {"found": True, "optional": False, "version": "1", "path": "/opt/x", "expected": None,
                        "ok": None, "hint": None, "where": "local"} for name in doctor.BUILD}
        with mock.patch("zstool.toolchain.image_tools", return_value=image):
            tools = doctor.tools({}, docker=True, copy="smb")
        self.assertEqual({name for name, tool in tools.items() if tool["where"] == "image"}, set(doctor.BUILD))
        self.assertEqual(tools["git"]["where"], "local")
        self.assertFalse(tools["docker"]["optional"])
        self.assertFalse(tools["smbprotocol"]["optional"])  # the copy method needs it

    def test_without_the_image(self):
        from unittest import mock
        from zstool import doctor
        with mock.patch("zstool.toolchain.image_tools", return_value=None):
            tools = doctor.tools({}, docker=True, copy="manual")
        self.assertFalse(tools["node"]["found"])
        self.assertEqual(tools["node"]["hint"], "tools/toolchain.py build-image")
        self.assertTrue(tools["smbprotocol"]["optional"])

    def test_local_where_unsupported(self):  # D3: Windows and macOS, ZS_TOOLCHAIN=local
        from unittest import mock
        from zstool import doctor
        with mock.patch("zstool.toolchain.DOCKER_ONLY", True), mock.patch("shutil.which", return_value=None), \
                mock.patch("zstool.locate.esphome_python", return_value=None), \
                mock.patch("zstool.locate.emsdk_dir", return_value=None):
            tools = doctor.tools({}, docker=False, copy="manual")
        self.assertEqual(tools["cmake"]["hint"], doctor.UNSUPPORTED)
        self.assertEqual(tools["emsdk"]["hint"], doctor.UNSUPPORTED)
        self.assertNotEqual(tools["git"]["hint"], doctor.UNSUPPORTED)
        self.assertFalse(tools["docker"]["optional"])



class Reexec(unittest.TestCase):
    """The tools running themselves again: with the tools' venv (interpreter.ensure), in the image (maybe_reexec)."""

    def test_again_with_the_venv(self):
        venv = Path(temporary_folder()) / "python"
        venv.write_text("")
        with mock.patch.dict(os.environ, {}, clear=False), mock.patch.object(interpreter, "WINDOWS", False), \
                mock.patch.object(interpreter, "esphome_python", lambda: venv), \
                mock.patch.object(interpreter.os, "execv") as execv:
            os.environ.pop(interpreter.GUARD, None)
            interpreter.ensure(["tools/x.py", "--flag"])
            execv.assert_called_once_with(str(venv), [str(venv), "tools/x.py", "--flag"])
            self.assertEqual(os.environ[interpreter.GUARD], "1")
            execv.reset_mock()
            interpreter.ensure(["tools/x.py"])  # the guard: once only
            execv.assert_not_called()

    def test_stays_without_a_venv_or_in_it(self):
        with mock.patch.dict(os.environ, {}, clear=False), mock.patch.object(interpreter.os, "execv") as execv:
            os.environ.pop(interpreter.GUARD, None)
            with mock.patch.object(interpreter, "esphome_python", lambda: None):
                interpreter.ensure(["tools/x.py"])
            with mock.patch.object(interpreter, "esphome_python", lambda: Path(sys.executable)):
                interpreter.ensure(["tools/x.py"])
            execv.assert_not_called()

    def test_into_the_image(self):
        with mock.patch.object(toolchain, "elsewhere", lambda: True), \
                mock.patch.object(toolchain, "require_image", lambda: "zilloscope-toolchain:abc"), \
                mock.patch.object(toolchain, "docker_args", lambda: ["docker", "run"]), \
                mock.patch.object(toolchain.subprocess, "run", return_value=mock.Mock(returncode=3)) as run:
            with self.assertRaises(SystemExit) as stopped:
                toolchain.maybe_reexec([str(ROOT / "tools" / "x.py"), str(ROOT / "projects" / "a.yaml"), "--flag"])
        self.assertEqual(stopped.exception.code, 3)
        command = run.call_args[0][0]
        self.assertEqual(command[:4], ["docker", "run", "-e", f"{toolchain.IMAGE_KEY}=zilloscope-toolchain:abc"])
        inside = toolchain.container_path
        self.assertEqual(command[4:], ["zilloscope-toolchain:abc", "python3", inside(ROOT / "tools" / "x.py"),
                                       inside(ROOT / "projects" / "a.yaml"), "--flag"])

    def test_stays_here_in_local_mode(self):
        with mock.patch.object(toolchain, "elsewhere", lambda: False):
            self.assertIsNone(toolchain.maybe_reexec(["tools/x.py"]))


if __name__ == "__main__":
    unittest.main()
