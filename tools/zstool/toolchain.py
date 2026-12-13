"""Where the build tools run: on this machine (ZS_TOOLCHAIN=local) or in the repository's Docker image
(ZS_TOOLCHAIN=docker, docker/toolchain/Dockerfile). Without ZS_TOOLCHAIN: docker on Windows and macOS, where only
the image is supported (decision D3), local on Linux and WSL. Standard library only: the launcher must start on a machine
that has only Python, Git and Docker.

The entry scripts are of two kinds:
- the tools' scripts (build_wasm, run_tests, build_card, build_addon, gen_config) call zstool.start(sys.argv): in
  docker mode, maybe_reexec runs the whole script again in the image and exits with its exit code;
- this machine's scripts (doctor, deploy_card, deploy_addon, ha_api, simulator, new_display, parity, toolchain)
  call zstool.start(sys.argv, host=True) and never move: they copy to Home Assistant, keep detached instances, read
  this machine, build in both modes. For one tool, they run a tool script, or the command that command() gives.

The image's tag is a digest of the files it is built from (IMAGE_FILES) and the architecture it is built for: when
one of them changes, the tools want the new image instead of building with a stale one. They download it when GitHub
Actions has published it (REGISTRY), else ask for tools/toolchain.py build-image."""
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path, PureWindowsPath

from . import ROOT, env
from .locate import WINDOWS
from .run import output

MODES = ("local", "docker")
# Windows and macOS: the build tools in the image only; ZS_TOOLCHAIN=local still runs there, unsupported.
DOCKER_ONLY = WINDOWS or sys.platform == "darwin"
NAME = "zilloscope-toolchain"
# Where GitHub Actions publishes the image (.github/workflows/toolchain-image.yml), under the same tags: a machine
# without the image downloads it from there before building it itself.
REGISTRY = "ghcr.io/docteurzoidberg/zilloscope-toolchain"
# The machine's architecture, as Docker names it: the image is built for one, and its tag says which.
ARCHITECTURES = {"x86_64": "amd64", "amd64": "amd64", "aarch64": "arm64", "arm64": "arm64"}
INSIDE = "ZS_IN_TOOLCHAIN"
IMAGE_KEY = "ZS_TOOLCHAIN_IMAGE"  # given to the container: the tag it runs, for build_dir
HOME = "/home/zs"
HOME_VOLUME = "zilloscope-home"
# Not passed to the container: the image has its own Python and emsdk, and the guard of zstool.interpreter belongs
# to this machine's Python.
NOT_PASSED = frozenset({"ZS_PYTHON", "ESPHOME_PYTHON", "ZS_HA_TEST_PYTHON", "EMSDK_DIR", "ZS_TOOLCHAIN",
                        "ZS_TOOLS_PYTHON", INSIDE, IMAGE_KEY})
PASSED = ("SOURCE_DATE_EPOCH", "CI")  # CI: run_tests.py --strict
# What the image is built from, besides its Dockerfile: the versions (toolchain.versions), the tools' venv
# (requirements.lock: requirements.txt resolved, with hashes; tests/tools check they agree), the venv of the Home
# Assistant integrations' tests (requirements_test.lock, the same for requirements_test.txt), Rust (the add-on's
# rust-toolchain.toml).
IMAGE_FILES = ("tools/toolchain.versions", "tools/requirements.lock",
               "integrations/zilloscope-flights/requirements_test.lock", "addon/rust-toolchain.toml")


def or_local() -> str:
    """The way out of a Docker failure: none but Docker where only the image is supported."""
    return "" if DOCKER_ONLY else ", or set ZS_TOOLCHAIN=local"


def default_mode(docker_only: bool | None = None) -> str:
    return "docker" if (DOCKER_ONLY if docker_only is None else docker_only) else "local"


def mode() -> str:
    value = env.get("ZS_TOOLCHAIN") or default_mode()
    if value not in MODES:
        raise SystemExit(f"ZS_TOOLCHAIN={value}: expected one of {', '.join(MODES)}")
    return value


def inside() -> bool:
    """True in the image's container (the image sets ZS_IN_TOOLCHAIN)."""
    return bool(os.environ.get(INSIDE))


def elsewhere() -> bool:
    """True when the tools run in the image but this process does not."""
    return mode() == "docker" and not inside()


def identity() -> str:
    """Which tools build here: "local", or the image's tag in its container."""
    return os.environ.get(IMAGE_KEY, "docker") if inside() else "local"


def build_dir(path: Path) -> Path:
    """A build folder (build/wasm, build/native) for the tools that run now. Built by others (the local tools, or
    another image), it starts again from scratch: CMake does not notice that /usr/bin/c++ is another compiler, and
    would mix the objects of both."""
    mark = path / ".zs-toolchain"
    here = identity()
    if path.is_dir() and (not mark.is_file() or mark.read_text(encoding="utf-8").strip() != here):
        before = mark.read_text(encoding="utf-8").strip() if mark.is_file() else "unknown tools"
        print(f"{path.relative_to(ROOT).as_posix() if path.is_relative_to(ROOT) else path}: built by {before}, "
              f"built again from scratch with {here}", file=sys.stderr, flush=True)
        shutil.rmtree(path)
    path.mkdir(parents=True, exist_ok=True)
    mark.write_text(here + "\n", encoding="utf-8")
    return path


def dockerfile(root: Path = ROOT) -> Path:
    return root / "docker" / "toolchain" / "Dockerfile"


def versions(root: Path = ROOT) -> dict:
    """tools/toolchain.versions: the versions of the build tools, the image's build arguments."""
    return env.read_file(root / "tools" / "toolchain.versions")


def architecture(machine: str | None = None) -> str:
    """This machine's architecture as Docker names it (amd64, arm64); any other, as the system gives it."""
    name = (machine if machine is not None else platform.machine()).lower()
    return ARCHITECTURES.get(name, name)


def image(root: Path = ROOT, arch: str | None = None) -> str:
    """The tag the image must have: a digest of the files it is built from (the Dockerfile and IMAGE_FILES), then
    the architecture it is built for (this machine's): zilloscope-toolchain:<digest>-amd64."""
    digest = hashlib.sha256()
    for file in (dockerfile(root), *(root / name for name in IMAGE_FILES)):
        digest.update(file.name.encode() + b"\0" + (file.read_bytes() if file.is_file() else b"") + b"\0")
    return f"{NAME}:{digest.hexdigest()[:12]}-{arch or architecture()}"


def published(tag: str) -> str:
    """The name of an image's published copy: the same tag, under REGISTRY."""
    return f"{REGISTRY}:{tag.split(':', 1)[1]}"


def image_version(root: Path = ROOT) -> str:
    """The version people see of the image this copy of the repository wants (IMAGE_VERSION, toolchain.versions)."""
    return versions(root).get("IMAGE_VERSION", "")


def named(root: Path = ROOT, arch: str | None = None) -> tuple:
    """The published names a person reads, besides the digest: <version>-<arch>, and latest-<arch> for the newest."""
    arch = arch or architecture()
    return f"{REGISTRY}:{image_version(root)}-{arch}", f"{REGISTRY}:latest-{arch}"


def latest_version(arch: str | None = None, timeout: float = 10) -> str | None:
    """The version of the newest image published for an architecture (the label of latest-<arch> on ghcr.io, read
    without logging in), or None when it cannot be read (no network, nothing published yet)."""
    import json
    import urllib.request

    repository = REGISTRY.split("/", 1)[1]
    accept = ("application/vnd.oci.image.manifest.v1+json, application/vnd.docker.distribution.manifest.v2+json")
    try:
        with urllib.request.urlopen(f"https://ghcr.io/token?scope=repository:{repository}:pull", timeout=timeout) as r:
            token = json.load(r)["token"]

        def get(path: str, kind: str = accept):
            request = urllib.request.Request(f"https://ghcr.io/v2/{repository}/{path}",
                                             headers={"Authorization": f"Bearer {token}", "Accept": kind})
            with urllib.request.urlopen(request, timeout=timeout) as response:
                return json.load(response)

        manifest = get(f"manifests/latest-{arch or architecture()}")
        config = get(f"blobs/{manifest['config']['digest']}", "application/json")
        return config.get("config", {}).get("Labels", {}).get("org.opencontainers.image.version")
    except (OSError, ValueError, KeyError):
        return None


def relative_to_root(path, root, windows: bool = WINDOWS):
    """path's parts under root (a tuple, empty for root itself), or None when it is not under it. On Windows the case
    does not count, as for its file system: C:\\dev\\zs and c:\\dev\\zs\\projects\\x.yaml (a path typed, a terminal's
    folder)."""
    kind = PureWindowsPath if windows else Path
    parts, base = kind(path).parts, kind(root).parts
    fold = (lambda items: [item.lower() for item in items]) if windows else list
    if len(parts) < len(base) or fold(parts[:len(base)]) != fold(base):
        return None
    return tuple(parts[len(base):])


def container_path(path, windows: bool = WINDOWS) -> str:
    """Where a path of this machine is seen in the container: the same one, or /c/Users/... for C:\\Users\\... on
    Windows (where the repository cannot be mounted at its own path)."""
    if not windows:
        return str(path)
    parts = PureWindowsPath(path)
    return "/" + "/".join([parts.drive.rstrip(":").lower(), *parts.parts[1:]])


def docker() -> str:
    path = shutil.which("docker")
    if path is None:
        raise SystemExit(f"ZS_TOOLCHAIN=docker: docker not found; install Docker{or_local()}")
    return path


def pull(tag: str) -> bool:
    """Downloads the published copy of the image (several GB the first time) and gives it the local tag; False when
    it is not published (a tag not built by GitHub Actions yet, a fork, no network)."""
    remote = published(tag)
    print(f"ZS_TOOLCHAIN=docker: no image {tag} here; downloading {remote}", file=sys.stderr, flush=True)
    if subprocess.run([docker(), "pull", remote], stdout=sys.stderr).returncode != 0:
        return False
    subprocess.run([docker(), "tag", remote, tag], check=True)
    subprocess.run([docker(), "image", "rm", remote], capture_output=True)  # the local tag is the one used
    return True


def require_image(root: Path = ROOT) -> str:
    """The expected tag, once it is sure the image is there: downloaded when it is published, else to build."""
    tag = image(root)
    result = subprocess.run([docker(), "image", "inspect", "--format", "{{.Id}}", tag], capture_output=True, timeout=60,
                            text=True, encoding="utf-8", errors="replace")
    if result.returncode != 0:
        if "no such image" not in result.stderr.lower():  # the daemon is down, or Docker Desktop is stopped
            raise SystemExit(f"ZS_TOOLCHAIN=docker: Docker does not answer; start it{or_local()}")
        if not pull(tag):
            raise SystemExit(f"ZS_TOOLCHAIN=docker: no image {tag}, here or published (one of the files it is built "
                             "from changed since): tools/toolchain.py build-image")
    ensure_volumes(tag, root)
    return tag


def ensure_volumes(tag: str, root: Path = ROOT) -> None:
    """Creates the volumes once, open to every user: a new volume mounted where the image has no folder
    (web/node_modules) belongs to root, and the container runs as this machine's user."""
    for volume in (HOME_VOLUME, node_volume(root)):
        if subprocess.run([docker(), "volume", "inspect", volume], capture_output=True, timeout=60).returncode == 0:
            continue
        subprocess.run([docker(), "volume", "create", volume], capture_output=True, check=True, timeout=60)
        subprocess.run([docker(), "run", "--rm", "--user", "0", "-v", f"{volume}:/volume", tag,
                        "chmod", "1777", "/volume"], capture_output=True, check=True, timeout=120)


def node_volume(root: Path = ROOT) -> str:
    """The volume of web/node_modules in the container: one per copy of the repository (a worktree has its own)."""
    return f"zilloscope-node-modules-{hashlib.sha256(str(root).encode()).hexdigest()[:8]}"


def public_settings(root: Path = ROOT) -> Path | None:
    """The .env the containers see, in place of the repository's: its lines without the secrets (env.SECRETS, which
    no tool of the image needs), read only; written to build/toolchain/env when .env changed. It also covers a
    worktree's .env linked to another copy, which the container would not see. None without .env."""
    settings = root / ".env"
    if not settings.is_file():
        return None
    public = root / "build" / "toolchain" / "env"
    text = env.without_secrets(settings.read_text(encoding="utf-8"))
    if not public.is_file() or public.read_text(encoding="utf-8") != text:
        public.parent.mkdir(parents=True, exist_ok=True)
        public.write_text(text, encoding="utf-8", newline="\n")
    return public


def time_zone_args(environ, platform: str = sys.platform, localtime: Path = Path("/etc/localtime")) -> list:
    """This machine's time zone in the container (firmware build times, logs). Linux mounts its /etc/localtime.
    Elsewhere the zone passes by name, as TZ: Docker Desktop mounts only the folders it shares, and on macOS
    /etc/localtime links to /var/db/timezone/zoneinfo/..., which it may refuse. The name is TZ of this machine's
    environment, else (macOS) the end of that link; none on Windows without TZ: the container keeps UTC."""
    if platform.startswith("linux"):
        return ["-v", f"{localtime}:/etc/localtime:ro"] if localtime.exists() else []
    name = environ.get("TZ")
    if not name and platform != "win32":
        try:
            target = os.readlink(localtime)
        except OSError:
            target = ""
        name = target.split("zoneinfo/", 1)[1] if "zoneinfo/" in target else None
    return ["-e", f"TZ={name}"] if name else []


def docker_args(cwd=None, *, root: Path = ROOT, environ=None, detach: bool = False, name: str | None = None,
                ports=(), network: str | None = None, labels=(), tty: bool | None = None,
                executable: str | None = None) -> list:
    """The common docker run line, without the image and its command (process.py adds its own for the simulator).
    Settings pass by name (-e KEY), their values by the environment of docker itself: none shows in a process list.
    The secrets (env.SECRETS) do not pass at all, and the container's .env is a copy without them (public_settings)."""
    environ = os.environ if environ is None else environ
    if (root / "web" / "node_modules").is_symlink():
        raise SystemExit("web/node_modules is a link: Docker cannot mount the image's web/node_modules over it "
                         "(npm would write through it); make it a folder, or remove it")
    repo = container_path(root)
    cwd = Path(cwd or Path.cwd())
    inside = relative_to_root(cwd.absolute(), root)
    workdir = repo if inside is None else container_path(root.joinpath(*inside))
    args = [executable or docker(), "run"]
    if detach:  # a long-lived instance: --init passes docker stop's signal on to the whole tree
        args += ["-d", "--init"]
    else:
        args += ["--rm", "-i"]
        if tty if tty is not None else (sys.stdin.isatty() and sys.stdout.isatty()):
            args.append("-t")
    if name:
        args += ["--name", name]
    for label in labels:
        args += ["--label", label]
    if network:
        args += ["--network", network]
    if not WINDOWS and hasattr(os, "getuid"):  # files written in the repository belong to this machine's user
        args += ["--user", f"{os.getuid()}:{os.getgid()}"]
    args += ["-e", f"HOME={HOME}", "-v", f"{root}:{repo}", "-w", workdir,
             "-v", f"{HOME_VOLUME}:{HOME}", "-v", f"{node_volume(root)}:{repo}/web/node_modules"]
    args += time_zone_args(environ)
    public = public_settings(root)
    if public is not None:
        args += ["-v", f"{public}:{repo}/.env:ro"]
    docs = env.get("ZS_DOCS", root=root, environ=environ)
    if docs and (root / docs).is_dir():
        docs_path = (root / docs).resolve()
        args += ["-v", f"{docs_path}:{container_path(docs_path)}"]
    for key in sorted(environ):
        if (key.startswith("ZS_") and key not in NOT_PASSED and key not in env.SECRETS) or key in PASSED:
            args += ["-e", key]
    for port in ports:
        args += ["-p", str(port)]
    return args


def _in_container(args, root: Path = ROOT) -> list:
    """Paths of the repository in args, as the container sees them."""
    converted = []
    for arg in args:
        inside = relative_to_root(arg, root) if isinstance(arg, Path) or os.path.isabs(str(arg)) else None
        converted.append(str(arg) if inside is None else container_path(root.joinpath(*inside)))
    return converted


def maybe_reexec(argv) -> None:
    """A tool script's first call: returns when it runs where it should (local tools, or already in the image);
    otherwise runs it again in the image and exits with its exit code."""
    if not elsewhere():
        return
    tag = require_image()
    script = Path(argv[0]).absolute()
    command = docker_args() + ["-e", f"{IMAGE_KEY}={tag}", tag, "python3", container_path(script),
                               *_in_container(argv[1:])]
    sys.exit(subprocess.run(command).returncode)


def tool(name: str) -> str:
    """The program to put in a command: its name in the image, or where it is on this machine."""
    if elsewhere():
        return name
    return shutil.which(name) or (f"{name}.cmd" if WINDOWS and name in ("npm", "npx") else name)


def image_command(args, cwd=None, environ=None, **options) -> list:
    """The docker run line of a command in the image, by tools/toolchain.py run (which first installs
    web/node_modules in its volume when needed); options go to docker_args (detach, name, ports...)."""
    tag = require_image()
    return (docker_args(cwd, environ=environ, **options)
            + ["-e", f"{IMAGE_KEY}={tag}", tag, "python3", container_path(ROOT / "tools" / "toolchain.py"), "run",
               "--", *_in_container(args)])


def command(args, cwd=None, environ=None) -> list:
    """For this machine's scripts: the command as it is with the local tools, or run in the image. Run it with
    the same environ, so that its settings reach the container."""
    if not elsewhere():
        return [str(arg) for arg in args]
    return image_command(args, cwd, environ)


def host_network() -> bool:
    """True when a container can share this machine's network (--network host: mDNS, every port as it is): a
    Docker of Linux itself. Not Docker Desktop (Windows, macOS, WSL), whose host is its own virtual machine."""
    if sys.platform != "linux" or shutil.which("docker") is None:
        return False
    system = output([shutil.which("docker"), "info", "--format", "{{.OperatingSystem}}"])
    return bool(system) and "Docker Desktop" not in system


def prepare(root: Path = ROOT) -> None:
    """In the container: npm ci into web/node_modules (a volume) when web/package-lock.json changed since the last
    one. Its output goes to the errors, so that a tool's own output stays as it is."""
    lock = root / "web" / "package-lock.json"
    modules = root / "web" / "node_modules"
    if not inside() or not lock.is_file():
        return
    stamp = modules / ".zs-package-lock"
    digest = hashlib.sha256(lock.read_bytes()).hexdigest()

    def current() -> bool:
        return stamp.is_file() and stamp.read_text(encoding="utf-8").strip() == digest

    if current():
        return
    import fcntl  # the image is Linux

    # Two tools started together (two simulators, a simulator and npm run card) would run npm ci at once in the same
    # volume. The lock lives in the home volume, shared by the containers: npm ci empties node_modules.
    with open(Path.home() / f".{node_volume(root)}.lock", "w") as held:
        fcntl.flock(held, fcntl.LOCK_EX)
        if current():  # the other one did it
            return
        print("web/node_modules: npm ci in the image's volume (package-lock.json changed)", file=sys.stderr,
              flush=True)
        result = subprocess.run(["npm", "ci", "--no-audit", "--no-fund"], cwd=root / "web", stdout=sys.stderr)
        if result.returncode != 0:
            raise SystemExit("npm ci failed in the image")
        stamp.write_text(digest + "\n", encoding="utf-8")


def image_tools(root: Path = ROOT) -> dict | None:
    """The build tools of the image, as tools/doctor.py sees them there (its "tools" section); None without Docker
    or without the image of the expected tag."""
    path = shutil.which("docker")
    tag = image(root)
    if path is None or not output([path, "image", "inspect", "--format", "{{.Id}}", tag]):
        return None
    ensure_volumes(tag, root)
    result = subprocess.run(docker_args(root, root=root, tty=False)
                            + ["-e", f"{IMAGE_KEY}={tag}", tag, "python3", container_path(root / "tools" / "doctor.py"),
                               "--json", "--offline"], capture_output=True, text=True, encoding="utf-8",
                            errors="replace")
    if result.returncode != 0:
        last = (result.stderr.strip().splitlines() or ["?"])[-1]
        raise SystemExit(f"tools/doctor.py failed in the image {tag}: {last}")
    return json.loads(result.stdout)["tools"]


def doctor(root: Path = ROOT) -> dict:
    """The toolchain section of tools/doctor.py --json."""
    path = shutil.which("docker")
    version = output([path, "version", "--format", "{{.Server.Version}}"]) if path else None
    engine = output([path, "version", "--format", "{{.Server.Arch}}"]) if version else None
    system = output([path, "info", "--format", "{{.OperatingSystem}}"]) if version else None
    desktop = bool(system and "Docker Desktop" in system)
    tag = image(root)
    present = bool(version and output([path, "image", "inspect", "--format", "{{.Id}}", tag]))
    current = mode()
    return {"mode": current, "docker_only": DOCKER_ONLY, "supported": current == "docker" or not DOCKER_ONLY,
            "docker": {"found": path is not None, "running": version is not None, "version": version,
                       "desktop": desktop, "host_network": bool(version) and not desktop and sys.platform == "linux",
                       "architecture": architecture(engine) if engine else None},
            "image": {"expected": tag, "present": present, "version": image_version(root)}}
