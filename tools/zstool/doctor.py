"""What this machine has for the repository's tools: platform, tools and their versions against the expected ones,
Home Assistant, the settings of .env. It changes nothing: for a missing tool it gives the command to run.

The JSON form (tools/doctor.py --json) is read by /setup; its shape:

    {"platform": {"os", "wsl", "arch", "python"},
     "tools": {name: {"found", "optional", "version", "path", "expected", "ok", "hint", "where"}},
                where: "local" (this machine), or "image": with ZS_TOOLCHAIN=docker the build tools are the
                image's, found by this same report run in it; this machine then needs only git, docker, and
                smbprotocol for the copy method smb
     "toolchain": {"mode", "docker": {"found", "running", "version", "desktop", "host_network", "architecture"},
                   "image": {"expected", "present", "version"}},
     "ha": {"host", "port", "url", "reachable", "copy_methods", "copy"},   copy: the method ZS_HA_COPY gives;
                                                       url: ZS_HA_URL, or http on port 8123 of ZS_HA_HOST
     "env": {"file", "exposed", "from_example", "unset"}}     unset: keys left empty, the tools use their default;
                                                     exposed: a secret in a .env other accounts may read
"""
import hashlib
import importlib.metadata
import json
import os
import platform
import re
import shutil
import socket
import subprocess
import sys
from pathlib import Path

from . import MIN_PYTHON, ROOT, env, ha, ha_api, locate, toolchain
from .run import output as _output

HA_PORT = 8123


def _version(text: str | None) -> str | None:
    match = re.search(r"\d+(?:\.\d+)+", text or "")
    return match.group(0) if match else None


def _numbers(version: str) -> tuple:
    return tuple(int(part) for part in re.findall(r"\d+", version))


def satisfies(version: str | None, expected: str | None) -> bool | None:
    """True when version meets expected: ">=22.12" (at least), or "1.100" (same leading numbers). None when there is
    nothing to compare."""
    if not version or not expected:
        return None
    if expected.startswith(">="):
        return _numbers(version) >= _numbers(expected[2:])
    want = _numbers(expected)
    return _numbers(version)[:len(want)] == want


def expected_versions(root: Path = ROOT) -> dict:
    """The versions the repository expects, by tool: tools/toolchain.versions (KEY=value), ESPHome from
    tools/requirements.txt, cargo from addon/rust-toolchain.toml, Node from web/package.json's engines (looser than
    NODE, the image's exact version)."""
    expected = {key.lower(): value for key, value in env.read_file(root / "tools" / "toolchain.versions").items()}
    expected["python"] = ">=" + ".".join(map(str, MIN_PYTHON))
    cmake = root / "CMakeLists.txt"
    if cmake.is_file():
        match = re.search(r"cmake_minimum_required\(VERSION ([\d.]+)", cmake.read_text(encoding="utf-8"))
        if match:
            expected["cmake"] = ">=" + match.group(1)
    rust = root / "addon" / "rust-toolchain.toml"
    if rust.is_file():
        match = re.search(r'^channel = "(.+)"$', rust.read_text(encoding="utf-8"), re.MULTILINE)
        if match:
            expected["cargo"] = match.group(1)
    requirements = root / "tools" / "requirements.txt"
    if requirements.is_file():
        match = re.search(r"^esphome==(\S+)", requirements.read_text(encoding="utf-8"), re.MULTILINE)
        if match:
            expected["esphome"] = match.group(1)
    package = root / "web" / "package.json"
    if package.is_file():
        node = json.loads(package.read_text(encoding="utf-8")).get("engines", {}).get("node")
        if node:
            expected["node"] = node
    return expected


def is_wsl() -> bool:
    """A WSL distribution, not a container on Docker Desktop: that one has the same kernel ("microsoft" in its
    release) but neither WSL's interop nor /run/WSL."""
    return Path("/proc/sys/fs/binfmt_misc/WSLInterop").exists() or Path("/run/WSL").is_dir()


def _tool(name, path, version, expected, hint, optional=False) -> dict:
    found = path is not None
    return {"found": found, "optional": optional, "version": version if found else None,
            "path": str(path) if found else None,
            "expected": expected.get(name), "ok": satisfies(version, expected.get(name)) if found else False,
            "hint": None if found else hint}


# The build tools: in the image with ZS_TOOLCHAIN=docker. The others always stay on this machine.
UNSUPPORTED = "ZS_TOOLCHAIN=docker (or empty): on this system only the Docker image is supported"
BUILD = ("node", "npm", "node_modules", "cmake", "ninja", "c++", "bash", "cargo", "ffmpeg", "esphome", "emsdk",
         "rust_musl")


def tools(expected: dict, docker: bool = False, copy: str | None = None) -> dict:
    """The tools, in a fixed order; with docker, the build tools as the image has them."""
    found = _host_tools(expected, docker, copy) if docker else {**_build_tools(expected),
                                                                 **_host_tools(expected, docker, copy)}
    for tool in found.values():
        tool["where"] = "local"
    if not docker and toolchain.DOCKER_ONLY:  # local mode where it is unsupported: the way out, not install hints
        for name in BUILD:
            if name in found and not found[name]["found"]:
                found[name]["hint"] = UNSUPPORTED
    if docker:
        image = toolchain.image_tools()
        for name in BUILD:
            if image is not None and name in image:
                found[name] = {**image[name], "where": "image"}
            else:
                found[name] = {"found": False, "optional": name in ("ninja", "cargo", "ffmpeg", "rust_musl"),
                               "version": None, "path": None, "expected": expected.get(name), "ok": False,
                               "hint": "tools/toolchain.py build-image", "where": "image"}
    order = ["python", *BUILD[:7], "git", "cargo", "ffmpeg", "ssh", "pixel-cast", "esphome", "emsdk", "rust_musl",
             "docker", "smbprotocol"]
    return {name: found[name] for name in order if name in found}


def _host_tools(expected: dict, docker: bool, copy: str | None) -> dict:
    found = {"python": _tool("python", sys.executable, platform.python_version(), expected,
                             "Python 3.10 or later")}
    for name, flag, optional, hint in (
            ("git", "--version", False, "install Git"),
            ("ssh", "-V", True, "install an OpenSSH client (copy to Home Assistant over SSH only)"),
            ("pixel-cast", "--version", True,
             "cargo install --git https://github.com/docteurzoidberg/pixel-cast (test streams only)"),
            ("docker", "--version", not docker and not toolchain.DOCKER_ONLY,
             "install Docker (ZS_TOOLCHAIN=docker; the only way on Windows and macOS)")):
        path = shutil.which(name)
        found[name] = _tool(name, path, _version(_output([path, flag])) if path else None, expected, hint, optional)
    try:
        smb = importlib.metadata.version("smbprotocol")
    except importlib.metadata.PackageNotFoundError:
        smb = None
    found["smbprotocol"] = _tool("smbprotocol", sys.executable if smb else None, smb, expected,
                                 "pip install -r tools/requirements.txt, or pip install smbprotocol "
                                 "(copy to Home Assistant with ZS_HA_COPY=smb)", optional=copy != "smb")
    return found


def _build_tools(expected: dict) -> dict:
    found = {}
    for name, flag, optional, hint in (
            ("node", "--version", False, "install Node.js (see web/package.json: engines)"),
            ("npm", "--version", False, "comes with Node.js"),
            ("cmake", "--version", False, "install CMake 3.20 or later"),
            ("ninja", "--version", True, "install Ninja"),
            ("cargo", "--version", True,
             "install Rust with rustup, then rustup toolchain install in addon/ (the add-on only)"),
            ("ffmpeg", "-version", True, "install ffmpeg (GIF and video streams only)")):
        path = shutil.which(name)
        # cargo in addon/: rustup then picks addon/rust-toolchain.toml's channel, not the default one
        version = _version(_output([path, flag], cwd=ROOT / "addon" if name == "cargo" else None)) if path else None
        found[name] = _tool(name, path, version, expected, hint, optional)

    compiler = next((found for found in map(shutil.which, ("c++", "g++", "clang++")) if found), None)
    found["c++"] = _tool("c++", compiler, _version(_output([compiler, "--version"])) if compiler else None, expected,
                         "install a C++17 compiler (g++ or clang++): the tests and the bench")
    if os.name != "nt":  # emsdk's environment is read through bash (locate.emsdk_environment)
        path = shutil.which("bash")
        found["bash"] = _tool("bash", path, _version(_output([path, "--version"])) if path else None, expected,
                              "install bash (emsdk's environment)", optional=True)
    found["node_modules"] = _node_modules(ROOT)

    python = locate.esphome_python()
    output = _output([python, "-c", "import esphome.const as c; print(c.__version__)"]) if python else None
    found["esphome"] = _tool("esphome", python if output else None, output, expected,
                             "pip install -r tools/requirements.txt in a venv, then ZS_PYTHON in .env")

    emsdk = locate.emsdk_dir()
    emcc = shutil.which("emcc")
    version = None
    if emcc:
        version = _version(_output([emcc, "--version"]))
    elif emsdk and (emsdk / "upstream" / "emscripten" / "emscripten-version.txt").is_file():
        emcc = emsdk / "upstream" / "emscripten" / "emcc"
        version = (emsdk / "upstream" / "emscripten" / "emscripten-version.txt").read_text().strip().strip('"')
    found["emsdk"] = _tool("emsdk", emcc, version, expected,
                           "install emsdk (https://emscripten.org/docs/getting_started/), then EMSDK_DIR in .env")

    rustup = shutil.which("rustup")
    targets = _output([rustup, "target", "list", "--installed"], cwd=ROOT / "addon") if rustup else None
    # The musl target of the Home Assistant the add-on goes to (ZS_HA_ARCH; tools/build_addon.py installs it itself)
    arch = env.get("ZS_HA_ARCH") or "amd64"
    musl = {"amd64": "x86_64-unknown-linux-musl", "aarch64": "aarch64-unknown-linux-musl"}.get(arch,
                                                                                               "x86_64-unknown-linux-musl")
    has_musl = bool(targets and musl in targets.split())
    found["rust_musl"] = {"found": has_musl, "optional": True, "version": None, "path": None, "expected": None,
                          "ok": None, "hint": None if has_musl else
                          f"rustup target add {musl} (the add-on for an {arch} Home Assistant; build_addon.py does it)"}

    return found


def _node_modules(root: Path) -> dict:
    """web/node_modules: installed (npm ci), and not older than web/package-lock.json"""
    modules, lock = root / "web" / "node_modules", root / "web" / "package-lock.json"
    marker = modules / ".package-lock.json"  # npm writes it at each install
    present = marker.is_file()
    stamp = modules / ".zs-package-lock"  # the image's volume: the lock's digest at its last npm ci (toolchain.prepare)
    if present and stamp.is_file() and lock.is_file():
        stale = stamp.read_text(encoding="utf-8").strip() != hashlib.sha256(lock.read_bytes()).hexdigest()
    else:
        stale = present and lock.is_file() and marker.stat().st_mtime < lock.stat().st_mtime
    return {"found": present, "optional": False, "version": "stale" if stale else None,
            "path": str(modules) if present else None, "expected": None, "ok": False if stale else None,
            "hint": "cd web && npm ci" if not present else None,
            **({"note": "older than package-lock.json: cd web && npm ci"} if stale else {})}


def reachable(host: str, port: int, timeout: float = 2.0) -> bool:
    try:
        with socket.create_connection((host, port), timeout=timeout):
            return True
    except OSError:
        return False


def report(offline: bool = False, root: Path = ROOT) -> dict:
    expected = expected_versions(root)
    try:
        copy = ha.chosen()
    except SystemExit as wrong:  # a wrong ZS_HA_COPY: reported, the survey goes on
        copy = f"invalid ({wrong})"
    found = tools(expected, docker=toolchain.elsewhere(), copy=copy)
    url = ha_api.base_url(required=False) if root == ROOT else None
    if url:
        host, port = ha_api.origin_parts(url)
    else:
        host, port = env.get("ZS_HA_HOST", root=root), HA_PORT
        url = f"http://{host}:{port}" if host else None
    example = env.read_file(root / ".env.example")
    return {
        "platform": {"os": {"nt": "windows", "posix": "macos" if sys.platform == "darwin" else "linux"}[os.name],
                     "wsl": is_wsl(), "arch": platform.machine(), "python": platform.python_version()},
        "tools": found,
        "toolchain": toolchain.doctor(),
        "ha": {"host": host, "port": port, "url": url,
               "reachable": None if offline or not host else reachable(host, port),
               "copy_methods": ha.available(), "copy": copy},
        "env": {"file": (root / ".env").is_file(), "exposed": env.exposed(root),
                "from_example": sorted(key for key in example if env.origin(key, root=root) == ".env.example"),
                "unset": sorted(key for key in example if env.get(key, root=root) is None)},
    }


def tool_line(name: str, tool: dict, where: bool = True) -> str:
    """A tool's line of the report (also tools/toolchain.py version, without where it is)."""
    if not tool["found"]:
        return f"{name:<13}{'absent' if tool['optional'] else 'MISSING':<9}{'':<12}{tool['hint'] if where else ''}"
    state = {True: "ok", False: "MISMATCH", None: "ok"}[tool["ok"]]
    want = f" (expected {tool['expected']})" if tool["expected"] else ""
    place = ("(in the image)" if tool.get("where") == "image" else tool["path"] or "") if where else ""
    note = f"; {tool['note']}" if tool.get("note") else ""
    return f"{name:<13}{state:<9}{tool['version'] or '':<12}{place}{want}{note}".rstrip()


def human(data: dict) -> str:
    platform_ = data["platform"]
    lines = [f"platform     {platform_['os']}{' (WSL)' if platform_['wsl'] else ''} {platform_['arch']}, "
             f"Python {platform_['python']}"]
    lines += [tool_line(name, tool) for name, tool in data["tools"].items()]
    toolchain_ = data["toolchain"]
    docker = toolchain_["docker"]
    if not docker["found"]:
        engine = "Docker absent"
    elif not docker["running"]:
        engine = "Docker not running"
    else:
        engine = (f"Docker {docker['version']}{' (Docker Desktop)' if docker['desktop'] else ''}, image "
                  f"{toolchain_['image']['expected']}"
                  f"{' (version ' + toolchain_['image']['version'] + ')' if toolchain_['image'].get('version') else ''} "
                  f"{'present' if toolchain_['image']['present'] else 'absent'}")
        expected = toolchain_["image"]["expected"].rsplit("-", 1)[-1]
        if docker.get("architecture") and docker["architecture"] != expected:  # a remote or emulated Docker
            engine += (f"; Docker runs {docker['architecture']} images, this machine wants {expected}: "
                       "the image would run emulated, slowly (not supported)")
    unsupported = "" if toolchain_.get("supported", True) else " (NOT SUPPORTED on this system: ZS_TOOLCHAIN=docker)"
    lines.append(f"toolchain    {toolchain_['mode']}{unsupported}; {engine}")
    ha = data["ha"]
    state = {True: "reachable", False: "NOT REACHABLE", None: "not checked"}[ha["reachable"]]
    lines.append(f"HA           {ha['host']}:{ha['port']} {state}; copy: {ha['copy']} "
                 f"(possible here: {', '.join(ha['copy_methods'])})")
    settings = data["env"]
    examples = [key for key in settings["from_example"] if key in env.EXAMPLE_ONLY]
    lines.append(f".env         {'present' if settings['file'] else 'MISSING (copy .env.example to .env)'}"
                 + (f"; from .env.example: {' '.join(settings['from_example'])}" if settings["from_example"] else "")
                 + (f"; example only, to set: {' '.join(examples)}" if examples else "")
                 + (f"; tools' defaults: {' '.join(settings['unset'])}" if settings["unset"] else ""))
    if settings.get("exposed"):
        lines.append("             WARNING: .env holds a secret and other accounts may read it: chmod 600 .env")
    return "\n".join(lines)
