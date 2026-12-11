"""Where the tools are: ESPHome's Python, emsdk, the cache of logs. A setting (environment, .env) always wins; then
the places the tools usually are, the first that exists."""
import importlib.util
import os
import shutil
import subprocess
import sys
from pathlib import Path

from . import env

WINDOWS = os.name == "nt"


def _venv_python(venv: Path) -> Path:
    return venv / ("Scripts/python.exe" if WINDOWS else "bin/python")


def esphome_python() -> Path | None:
    """The Python interpreter of the tools, the venv of tools/requirements.txt (it has ESPHome): ZS_PYTHON, else
    ESPHOME_PYTHON (its former name), else the one running this tool if it has ESPHome, else ~/esphome/venv. None
    when none of them does."""
    for key in ("ZS_PYTHON", "ESPHOME_PYTHON"):
        setting = env.get(key)
        if setting:
            return Path(setting).expanduser()
    if importlib.util.find_spec("esphome") is not None:
        return Path(sys.executable)
    candidate = _venv_python(Path.home() / "esphome" / "venv")
    return candidate if candidate.exists() else None


def require_esphome_python(why: str = "") -> Path:
    """esphome_python(), or the tool stops with what to do."""
    python = esphome_python()
    if python is None:
        raise SystemExit(f"no Python with ESPHome{f' ({why})' if why else ''}: pip install -r tools/requirements.txt "
                         f"in a venv, then set ZS_PYTHON in .env (see .env.example)")
    return python


def ha_test_python() -> Path | None:
    """The Python of the Home Assistant integrations' tests (integrations/*/requirements_test.txt), a venv of its
    own: ZS_HA_TEST_PYTHON, else venv-ha-test in cache_dir(). None when it does not exist."""
    setting = env.get("ZS_HA_TEST_PYTHON")
    candidate = Path(setting).expanduser() if setting else _venv_python(cache_dir() / "venv-ha-test")
    return candidate if candidate.exists() else None


def emsdk_dir() -> Path | None:
    """emsdk's directory: EMSDK_DIR, else EMSDK (set by emsdk_env), else ~/sdk/emsdk or ~/emsdk."""
    for setting in (env.get("EMSDK_DIR"), os.environ.get("EMSDK")):
        if setting:
            return Path(setting).expanduser()
    for candidate in (Path.home() / "sdk" / "emsdk", Path.home() / "emsdk"):
        if (candidate / "emsdk.py").exists():
            return candidate
    return None


def emsdk_environment(base: dict | None = None) -> dict:
    """The environment with Emscripten's tools: unchanged when emcc is already on PATH, else the one emsdk_env
    gives (EMSDK, EMSDK_NODE, PATH). Exits when emsdk cannot be found."""
    base = dict(os.environ if base is None else base)
    if shutil.which("emcc", path=base.get("PATH")):
        return base
    directory = emsdk_dir()
    if directory is None:
        raise SystemExit("emcc not found: install emsdk, or set EMSDK_DIR in .env (see .env.example)")
    if WINDOWS:
        command = ["cmd", "/d", "/c", f'call "{directory / "emsdk_env.bat"}" >nul 2>&1 && set']
        separator = "\r\n"
    else:
        # emsdk_env.sh writes to stdout and reads undefined variables.
        command = ["bash", "-c", 'set +u; . "$1" >/dev/null 2>&1; env -0', "_", str(directory / "emsdk_env.sh")]
        separator = "\0"
    result = subprocess.run(command, env=base, capture_output=True, text=True, encoding="utf-8")
    if result.returncode != 0:
        raise SystemExit(f"{directory}: emsdk_env failed\n{result.stderr.strip()}")
    environment = dict(line.split("=", 1) for line in result.stdout.split(separator) if "=" in line)
    if not shutil.which("emcc", path=environment.get("PATH")):
        raise SystemExit(f"{directory}: emsdk_env gives no emcc (is a version activated? emsdk activate latest)")
    return environment


def cache_dir() -> Path:
    """The tools' logs and caches: %LOCALAPPDATA%\\zilloscope on Windows, else $XDG_CACHE_HOME/zilloscope, else
    ~/.cache/zilloscope."""
    if WINDOWS and os.environ.get("LOCALAPPDATA"):
        base = Path(os.environ["LOCALAPPDATA"])
    elif os.environ.get("XDG_CACHE_HOME"):
        base = Path(os.environ["XDG_CACHE_HOME"])
    else:
        base = Path.home() / ".cache"
    return base / "zilloscope"
