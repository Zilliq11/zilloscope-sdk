"""Unit tests of the relay to the Docker image (tools/zstool/toolchain.py), without Docker:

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

from zstool import toolchain  # noqa: E402


def repository() -> Path:
    root = Path(temporary_folder())
    (root / "tools").mkdir()
    (root / "docker" / "toolchain").mkdir(parents=True)
    (root / "web").mkdir()
    (root / "tools" / "toolchain.versions").write_text("NODE=22\n", encoding="utf-8")
    (root / "tools" / "requirements.txt").write_text("esphome==1\n", encoding="utf-8")
    (root / "tools" / "requirements.lock").write_text("esphome==1 \\\n    --hash=sha256:00\n", encoding="utf-8")
    (root / "integrations" / "zilloscope-flights").mkdir(parents=True)
    (root / "integrations" / "zilloscope-flights" / "requirements_test.lock").write_text(
        "pytest-homeassistant==1 \\\n    --hash=sha256:00\n", encoding="utf-8")
    (root / "docker" / "toolchain" / "Dockerfile").write_text("FROM scratch\n", encoding="utf-8")
    (root / ".env.example").write_text("ZS_TOOLCHAIN=local\n", encoding="utf-8")
    return root


class Paths(unittest.TestCase):
    def test_posix_path_is_kept(self):
        self.assertEqual(toolchain.container_path("/home/a/repo", windows=False), "/home/a/repo")

    def test_windows_drive_becomes_a_folder(self):
        self.assertEqual(toolchain.container_path(r"C:\Users\a\repo", windows=True), "/c/Users/a/repo")

    def test_under_the_root_whatever_the_case_on_windows(self):
        self.assertEqual(toolchain.relative_to_root(r"c:\dev\ZS\projects\x.yaml", r"C:\dev\zs", windows=True),
                         ("projects", "x.yaml"))
        self.assertEqual(toolchain.relative_to_root(r"C:\dev\zs", r"c:\DEV\zs", windows=True), ())
        self.assertIsNone(toolchain.relative_to_root(r"C:\dev\zs2\x", r"C:\dev\zs", windows=True))

    def test_under_the_root_by_parts_on_posix(self):
        self.assertEqual(toolchain.relative_to_root("/home/a/repo/web", "/home/a/repo", windows=False), ("web",))
        self.assertIsNone(toolchain.relative_to_root("/home/a/repo2/web", "/home/a/repo", windows=False))
        self.assertIsNone(toolchain.relative_to_root("/home/A/repo", "/home/a/repo", windows=False))


class Lock(unittest.TestCase):
    """Each lock the image installs (tools/requirements.lock, the integrations' tests' requirements_test.lock) pins
    what its requirements file pins."""

    def check(self, requirements: Path, lock: Path):
        pinned = dict(re.findall(r"^([a-z0-9_.-]+)==(\S+)", requirements.read_text(), re.M | re.I))
        locked = dict(re.findall(r"^([a-z0-9_.-]+)==(\S+) ", lock.read_text(), re.M | re.I))
        self.assertTrue(pinned)
        for name, version in pinned.items():
            self.assertEqual(locked.get(name.lower()), version, f"{name}: generate {lock.name} again")
        unpinned = re.findall(r"^([a-z][a-z0-9_.-]*)\s*$", requirements.read_text(), re.M | re.I)
        for name in unpinned:
            self.assertIn(name.lower(), locked, f"{name}: missing from {lock.name}")

    def test_same_pins(self):
        tools = Path(__file__).resolve().parents[2] / "tools"
        self.check(tools / "requirements.txt", tools / "requirements.lock")

    def test_integration_tests_same_pins(self):
        root = Path(__file__).resolve().parents[2]
        locks = [name for name in toolchain.IMAGE_FILES if name.endswith("requirements_test.lock")]
        self.assertTrue(locks)
        for name in locks:
            lock = root / name
            self.check(lock.with_suffix(".txt"), lock)


class Image(unittest.TestCase):
    def test_tag_follows_the_files_it_is_built_from(self):
        root = repository()
        first = toolchain.image(root)
        self.assertTrue(first.startswith("zilloscope-toolchain:"))
        self.assertEqual(toolchain.image(root), first)
        for file in ("tools/toolchain.versions", "tools/requirements.lock",
                     "integrations/zilloscope-flights/requirements_test.lock", "docker/toolchain/Dockerfile"):
            path = root / file
            before = path.read_text(encoding="utf-8")
            path.write_text(before + "# changed\n", encoding="utf-8")
            self.assertNotEqual(toolchain.image(root), first, file)
            path.write_text(before, encoding="utf-8")
        self.assertEqual(toolchain.image(root), first)

    def test_tag_ends_with_the_architecture(self):
        root = repository()
        digest = toolchain.image(root, "amd64").split(":", 1)[1][:-len("-amd64")]
        self.assertRegex(digest, r"^[0-9a-f]{12}$")
        self.assertEqual(toolchain.image(root, "arm64"), f"zilloscope-toolchain:{digest}-arm64")
        with mock.patch.object(toolchain.platform, "machine", lambda: "aarch64"):
            self.assertTrue(toolchain.image(root).endswith("-arm64"))

    def test_architecture_as_docker_names_it(self):
        for machine, expected in (("x86_64", "amd64"), ("AMD64", "amd64"), ("aarch64", "arm64"), ("arm64", "arm64"),
                                  ("riscv64", "riscv64")):
            self.assertEqual(toolchain.architecture(machine), expected, machine)

    def test_published_copy_keeps_the_tag(self):
        self.assertEqual(toolchain.published("zilloscope-toolchain:0123456789ab-arm64"),
                         f"{toolchain.REGISTRY}:0123456789ab-arm64")


class RequireImage(unittest.TestCase):
    def run_with(self, inspect_code, pull_code):
        calls = []

        def run(args, **options):
            calls.append(args[1:3])
            code = inspect_code if args[1:3] == ["image", "inspect"] else pull_code if args[1] == "pull" else 0
            return mock.Mock(returncode=code, stderr="Error: No such image" if code else "", stdout="")

        with mock.patch.object(toolchain, "docker", lambda: "docker"), \
                mock.patch.object(toolchain.subprocess, "run", run), \
                mock.patch.object(toolchain, "ensure_volumes", lambda tag, root: None), \
                mock.patch.object(toolchain, "image", lambda root: "zilloscope-toolchain:abc-amd64"), \
                mock.patch("sys.stderr"):
            try:
                return toolchain.require_image(), calls
            except SystemExit as error:
                return str(error), calls

    def test_present_nothing_downloaded(self):
        tag, calls = self.run_with(0, 0)
        self.assertEqual(tag, "zilloscope-toolchain:abc-amd64")
        self.assertEqual(calls, [["image", "inspect"]])

    def test_missing_downloaded_then_tagged(self):
        tag, calls = self.run_with(1, 0)
        self.assertEqual(tag, "zilloscope-toolchain:abc-amd64")
        self.assertEqual([call[0] for call in calls], ["image", "pull", "tag", "image"])

    def test_missing_and_not_published_asks_to_build(self):
        message, calls = self.run_with(1, 1)
        self.assertIn("tools/toolchain.py build-image", message)
        self.assertEqual([call[0] for call in calls], ["image", "pull"])


class DockerArgs(unittest.TestCase):
    def args(self, root, environ, **options):
        return toolchain.docker_args(root / "web", root=root, environ=environ, tty=False, executable="docker",
                                     **options)

    def test_settings_pass_by_name_only(self):
        root = repository()
        environ = {"ZS_HA_TOKEN": "secret", "ZS_PROJECT": "testbed", "ZS_PYTHON": "/venv/bin/python",
                   "ZS_TOOLCHAIN": "docker", "SOURCE_DATE_EPOCH": "1", "CI": "true", "HOME": "/home/me"}
        args = self.args(root, environ)
        passed = [args[i + 1] for i, arg in enumerate(args) if arg == "-e"]
        self.assertNotIn("ZS_HA_TOKEN", passed)  # a secret: no tool of the image needs it
        self.assertIn("ZS_PROJECT", passed)
        self.assertIn("SOURCE_DATE_EPOCH", passed)
        self.assertIn("CI", passed)
        self.assertNotIn("ZS_PYTHON", passed)
        self.assertNotIn("ZS_TOOLCHAIN", passed)
        self.assertFalse(any("secret" in arg for arg in args))

    def test_mounts_and_working_directory(self):
        root = repository()
        args = self.args(root, {})
        self.assertEqual(args[:4], ["docker", "run", "--rm", "-i"])
        self.assertIn(f"{root}:{root}", args)
        self.assertEqual(args[args.index("-w") + 1], str(root / "web"))
        self.assertIn(f"{toolchain.node_volume(root)}:{root}/web/node_modules", args)
        if hasattr(os, "getuid"):
            self.assertIn(f"{os.getuid()}:{os.getgid()}", args)

    def test_linked_env_is_mounted(self):
        root, other = repository(), Path(temporary_folder())
        (other / ".env").write_text("ZS_HA_HOST=x\n", encoding="utf-8")
        (root / ".env").symlink_to(other / ".env")
        public = root / "build" / "toolchain" / "env"
        self.assertIn(f"{public}:{root}/.env:ro", self.args(root, {}))
        self.assertEqual(public.read_text(encoding="utf-8"), "ZS_HA_HOST=x\n")

    def test_env_without_secrets(self):
        root = repository()
        (root / ".env").write_text("ZS_HA_HOST=x\nZS_HA_TOKEN=abc\n ZS_HA_SMB_PASSWORD = pw\nZS_HA_SMB_USER=u\n",
                                   encoding="utf-8")
        args = self.args(root, {})
        public = root / "build" / "toolchain" / "env"
        self.assertIn(f"{public}:{root}/.env:ro", args)
        self.assertEqual(public.read_text(encoding="utf-8"), "ZS_HA_HOST=x\nZS_HA_SMB_USER=u\n")

    def test_no_env_nothing_mounted(self):
        self.assertFalse(any(arg.endswith("/.env:ro") for arg in self.args(repository(), {})))

    def test_linked_node_modules_refused(self):
        root, other = repository(), Path(temporary_folder())
        (root / "web" / "node_modules").symlink_to(other)
        with self.assertRaises(SystemExit):
            self.args(root, {})

    def test_detached_with_ports(self):
        args = self.args(repository(), {}, detach=True, name="zs-sim-testbed", ports=("8772:8772", "5578:5578/udp"))
        self.assertIn("-d", args)
        self.assertNotIn("--rm", args)
        self.assertEqual(args[args.index("--name") + 1], "zs-sim-testbed")
        self.assertIn("5578:5578/udp", args)

    def test_time_zone(self):
        folder = Path(temporary_folder())
        localtime = folder / "localtime"
        self.assertEqual(toolchain.time_zone_args({}, "linux", localtime), [])
        (folder / "zoneinfo" / "Europe").mkdir(parents=True)
        (folder / "zoneinfo" / "Europe" / "Paris").write_bytes(b"TZif")
        localtime.symlink_to(folder / "zoneinfo" / "Europe" / "Paris")
        # Linux mounts the file; macOS passes the name its link gives, or TZ; Windows only TZ
        self.assertEqual(toolchain.time_zone_args({}, "linux", localtime), ["-v", f"{localtime}:/etc/localtime:ro"])
        self.assertEqual(toolchain.time_zone_args({}, "darwin", localtime), ["-e", "TZ=Europe/Paris"])
        self.assertEqual(toolchain.time_zone_args({"TZ": "Asia/Tokyo"}, "darwin", localtime), ["-e", "TZ=Asia/Tokyo"])
        self.assertEqual(toolchain.time_zone_args({}, "darwin", folder / "none"), [])
        self.assertEqual(toolchain.time_zone_args({}, "win32", localtime), [])
        self.assertEqual(toolchain.time_zone_args({"TZ": "Europe/Paris"}, "win32"), ["-e", "TZ=Europe/Paris"])

    def test_one_volume_per_copy(self):
        self.assertNotEqual(toolchain.node_volume(Path("/a/repo")), toolchain.node_volume(Path("/a/repo-docker")))


class BuildDir(unittest.TestCase):
    def test_other_tools_start_again(self):
        build = Path(temporary_folder()) / "native"
        with mock.patch.dict(os.environ, {"ZS_IN_TOOLCHAIN": "", "ZS_TOOLCHAIN_IMAGE": ""}):
            toolchain.build_dir(build)
            (build / "object.o").write_text("local", encoding="utf-8")
            toolchain.build_dir(build)
            self.assertTrue((build / "object.o").is_file())  # same tools: kept
        with mock.patch.dict(os.environ, {"ZS_IN_TOOLCHAIN": "1", "ZS_TOOLCHAIN_IMAGE": "zilloscope-toolchain:x"}):
            with mock.patch("sys.stderr"):
                toolchain.build_dir(build)
            self.assertFalse((build / "object.o").exists())  # other tools: from scratch
            self.assertEqual((build / ".zs-toolchain").read_text(encoding="utf-8").strip(), "zilloscope-toolchain:x")


class LocalMode(unittest.TestCase):
    def test_command_unchanged(self):
        with mock.patch.dict(os.environ, {"ZS_TOOLCHAIN": "local"}):
            self.assertEqual(toolchain.command(["npx", "tsx", Path("a.ts")]), ["npx", "tsx", "a.ts"])
            toolchain.maybe_reexec(["x.py"])  # returns

    def test_inside_the_image_nothing_moves(self):
        with mock.patch.dict(os.environ, {"ZS_TOOLCHAIN": "docker", "ZS_IN_TOOLCHAIN": "1"}):
            self.assertFalse(toolchain.elsewhere())
            self.assertEqual(toolchain.command(["npm", "run", "card"]), ["npm", "run", "card"])

    def test_default_mode_by_system(self):  # D3: Windows and macOS through the image only
        self.assertEqual(toolchain.default_mode(docker_only=True), "docker")
        self.assertEqual(toolchain.default_mode(docker_only=False), "local")
        with mock.patch.dict(os.environ, {"ZS_TOOLCHAIN": ""}), mock.patch("zstool.env.get", return_value=None), \
                mock.patch.object(toolchain, "DOCKER_ONLY", True):
            self.assertEqual(toolchain.mode(), "docker")
        with mock.patch.dict(os.environ, {"ZS_TOOLCHAIN": "local"}), mock.patch.object(toolchain, "DOCKER_ONLY", True):
            self.assertEqual(toolchain.mode(), "local")  # still possible, unsupported

    def test_unknown_mode(self):
        with mock.patch.dict(os.environ, {"ZS_TOOLCHAIN": "podman"}):
            with self.assertRaises(SystemExit):
                toolchain.mode()


if __name__ == "__main__":
    unittest.main()


class DoctorArchitecture(unittest.TestCase):
    """tools/doctor.py says when Docker runs images of another architecture than the machine's (decision D-A7 of the
    arm64 plan: no emulated image)."""

    def line(self, engine):
        from zstool import doctor

        data = {"platform": {"os": "linux", "wsl": False, "arch": "x86_64", "python": "3.12.3"}, "tools": {},
                "toolchain": {"mode": "docker", "docker": {"found": True, "running": True, "version": "28.4.0",
                                                           "desktop": False, "host_network": True,
                                                           "architecture": engine},
                              "image": {"expected": "zilloscope-toolchain:0123456789ab-amd64", "present": True}},
                "ha": {"host": "ha", "port": 8123, "reachable": None, "copy": "smb", "copy_methods": ["smb"]},
                "env": {"file": True, "from_example": [], "unset": []}}
        return next(line for line in doctor.human(data).splitlines() if line.startswith("toolchain"))

    def test_same_architecture_says_nothing(self):
        self.assertNotIn("emulated", self.line("amd64"))

    def test_other_architecture_is_said(self):
        self.assertIn("Docker runs arm64 images, this machine wants amd64", self.line("arm64"))

    def test_docker_architecture_as_docker_names_it(self):
        self.assertEqual(toolchain.architecture("aarch64"), "arm64")


class Named(unittest.TestCase):
    """The names people read on ghcr.io, besides the digest the tools look for."""

    def test_version_then_architecture(self):
        versioned, latest = toolchain.named(arch="arm64")
        self.assertEqual(versioned, f"{toolchain.REGISTRY}:{toolchain.image_version()}-arm64")
        self.assertEqual(latest, f"{toolchain.REGISTRY}:latest-arm64")

    def test_the_repository_has_a_version(self):
        self.assertRegex(toolchain.image_version(), r"^\d+\.\d+(\.\d+)?$")

    def test_newest_unknown_without_network(self):
        from unittest import mock
        with mock.patch("urllib.request.urlopen", side_effect=OSError("no network")):
            self.assertIsNone(toolchain.latest_version("amd64"))
