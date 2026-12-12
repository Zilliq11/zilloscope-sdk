"""The effect bench (tools/bench_effects.py): each effect of a display's YAML rendered alone, outside a display's loop,
at the display's size, by tools/effect_bench/bench.cpp. Two places, the same code:

- the PC: the working tree's effects and the last commit's, built side by side; the hash of every frame tells whether
  an optimisation kept the pixels, and the render times how much it saved;
- a bare board of the display's chip (an ESP32 for the Zillominee, an ESP32-S3 for Megazillo), by USB: a plain
  ESP-IDF firmware (no ESPHome, no LEDs, no network) built with the ESP-IDF ESPHome installs and the display's compile
  settings (tools/effect_bench/board/, sdkconfig.defaults.<chip>); its render times are those of the device's
  computation alone, and its hashes, compared with the PC's, tell that the chip draws the same pixels.

The bench's folder: build/effect-bench/<project>/."""
import json
import os
import re
import shutil
import subprocess
import tarfile
import io
import time
from pathlib import Path

from . import ROOT
from .addon_options import load_yaml
from .displays import displays

BENCH = ROOT / "tools" / "effect_bench"
OUT = ROOT / "build" / "effect-bench"
CORE_SOURCES = ("zilloscope_fx", "zilloscope_gfx", "zilloscope_fonts")  # their .cpp are compiled; the others' headers
# The few sources of the other core folders that every effect links with: Effect::render_unavailable, the base class's
# only virtual function defined out of line; the byte reader's refill (bytes.cpp), which the picture decoders of
# zilloscope_gfx call.
CORE_FILES = {"zilloscope": ("unavailable.cpp", "bytes.cpp")}
REGISTER = re.compile(r"^\s*void\s+(register_\w+)\s*\(\s*zilloscope::Registry\s*&", re.M)
# registry.effects().add("<type>", ...) or registry.effects().add<Class>("<type>")
ADD_EFFECT = re.compile(r'effects\(\)\s*\.add(?:<[\w:]+>)?\(\s*"(\w+)"')
NAMESPACE = re.compile(r"^namespace\s+(\w+)\s*\{", re.M)
CHIPS = ("esp32", "esp32s3")  # those tools/effect_bench/board/ has settings for
VARIANT = re.compile(r"^esp32:[ \t]*\n(?:[ \t]+.*\n|[ \t]*\n)*?[ \t]+variant:[ \t]*(\w+)", re.M | re.I)
LINE = re.compile(r"^(?:BENCH )?(\S+) (unknown|([0-9a-f]{8}) (\d+) ([\d.]+) (\d+))$")


def option_text(value) -> str:
    """An option as the C++ reads it: as registry._option_text writes it"""
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, float) and value.is_integer():
        return str(int(value))
    return str(value)


def project_yaml(project: str) -> Path:
    found = displays(ROOT)
    if project not in found:
        raise SystemExit(f"unknown project {project}: {', '.join(found)}")
    return found[project]


def chip_of(project: str) -> str:
    """The chip of the display's hardware YAML (projects/<p>/esphome/devices/<p>-*.yaml): the variant of its esp32:
    block, esp32 when it names none. Exits when the hardware files disagree, or name a chip the bench has no settings
    for."""
    found = set()
    for path in sorted(project_yaml(project).parent.glob(f"{project}-*.yaml")):
        text = path.read_text(encoding="utf-8")
        if re.search(r"^esp32:", text, re.M):
            match = VARIANT.search(text)
            found.add(match.group(1).lower() if match else "esp32")
    if not found:
        return "esp32"
    if len(found) > 1:
        raise SystemExit(f"{project}'s hardware files name several chips ({', '.join(sorted(found))}): give --chip")
    chip = found.pop()
    if chip not in CHIPS:
        raise SystemExit(f"no bench settings for the {chip} ({', '.join(CHIPS)}: tools/effect_bench/board/)")
    return chip


def effect_types(shared: Path) -> list:
    """The effect types the project's components register (registry.effects().add<C>("<type>")), in or out of its
    YAML"""
    types = set()
    for folder in (shared.parents[1] / "components").glob("*_effects"):
        for source in folder.glob("*.cpp"):
            types.update(ADD_EFFECT.findall(source.read_text(encoding="utf-8")))
    return sorted(types)


def effects_of(shared: Path, names) -> tuple:
    """(width, height, [(name, type, {option: text})]) of the YAML's effects, those named if any; a name that is not
    in the YAML but is a type of the project's components (an effect not added to the YAML yet) is that type with
    its default options"""
    config = load_yaml(shared)
    block = config.get("zilloscope") or {}
    effects = []
    for entry in config.get("zilloscope_effects") or []:
        (effect_type, options), = entry.items()
        options = dict(options or {})
        name = str(options.pop("name"))
        effects.append((name, effect_type, {k: option_text(v) for k, v in options.items()}))
    in_yaml = {e[0] for e in effects}
    types = effect_types(shared) if any(name not in in_yaml for name in names) else []
    unknown = [name for name in names if name not in in_yaml and name not in types]
    if unknown:
        raise SystemExit(f"no effect {', '.join(unknown)} in {shared.name} ({', '.join(e[0] for e in effects)}), nor "
                         f"such a type in its components ({', '.join(types)})")
    if names:
        effects = [e for e in effects if e[0] in names] + [(name, name, {}) for name in names if name not in in_yaml]
    return int(block["width"]), int(block["height"]), effects


def effect_dirs(tree: Path, project: str) -> list:
    return sorted(p for p in (tree / "projects" / project / "esphome" / "components").glob("*_effects") if p.is_dir())


def stage(tree: Path, project: str, src: Path, width: int, height: int, effects: list, steps: int) -> None:
    """src/: the core's headers, the drawing kits' and the project's effects' sources, the bench and effects.inc"""
    if src.exists():
        shutil.rmtree(src)
    src.mkdir(parents=True)

    def copy(folder: Path, sources: bool):
        target = src / folder.name
        target.mkdir()
        for path in folder.iterdir():
            if "_esphome." in path.name or not path.is_file():
                continue
            if path.suffix == ".h" or (sources and path.suffix == ".cpp") or path.name in CORE_FILES.get(folder.name, ()):
                shutil.copy2(path, target / path.name)

    for folder in sorted((tree / "components").glob("zilloscope*")):
        if folder.is_dir():
            copy(folder, folder.name in CORE_SOURCES)
    registers = []
    for folder in effect_dirs(tree, project):
        copy(folder, True)
        for header in sorted(folder.glob("*.h")):
            text = header.read_text(encoding="utf-8")
            namespace = NAMESPACE.search(text)
            for function in REGISTER.findall(text):
                registers.append((f"{folder.name}/{header.name}", f"{namespace.group(1)}::{function}" if namespace
                                  else function))
    for name in ("bench.h", "bench.cpp"):
        shutil.copy2(BENCH / name, src / name)

    def literal(text: str) -> str:
        return json.dumps(text)  # a C++ string literal for these plain ASCII names

    lines = ["// Generated by tools/bench_effects.py: the effects of the display's YAML.", "#pragma once",
             "#include <vector>", '#include "bench.h"']
    lines += [f'#include "{header}"' for header in sorted({h for h, _ in registers})]
    lines += ["inline void register_effects(zilloscope::Registry &registry) {"]
    lines += [f"  {function}(registry);" for _, function in registers]
    lines += ["}", f"constexpr uint16_t kWidth = {width}, kHeight = {height};", f"constexpr uint32_t kSteps = {steps};",
              "static const std::vector<zilloscope_bench::BenchEffect> kEffects = {"]
    for name, effect_type, options in effects:
        params = ", ".join(f"{{{literal(k)}, {literal(v)}}}" for k, v in sorted(options.items()))
        lines.append(f"    {{{literal(name)}, {literal(effect_type)}, {{{params}}}}},")
    lines += ["};", ""]
    (src / "effects.inc").write_text("\n".join(lines), encoding="utf-8")


def head_tree(project: str, folder: Path) -> Path:
    """The last commit's core and project components, extracted into `folder`"""
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    archive = subprocess.run(["git", "archive", "HEAD", "components", f"projects/{project}/esphome/components"],
                             cwd=ROOT, capture_output=True, check=True).stdout
    with tarfile.open(fileobj=io.BytesIO(archive)) as tar:
        tar.extractall(folder, filter="data")
    return folder


def compiler() -> str:
    found = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not found:
        raise SystemExit("no C++ compiler (c++, g++ or clang++; or CXX)")
    return found


def native(src: Path, steps: int) -> dict:
    """Builds and runs the PC bench of `src`: {effect: (hash or None, renders, avg_us, max_us)}"""
    binary = src.parent / "bench"
    sources = [str(p) for p in sorted(src.rglob("*.cpp"))] + [str(BENCH / "native_main.cpp")]
    command = [compiler(), "-O2", "-std=gnu++20", "-ffp-contract=off", "-I", str(src), "-o", str(binary), *sources]
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit(f"the bench does not build ({src}):\n{result.stderr[-4000:]}")
    output = subprocess.run([str(binary), str(steps)], capture_output=True, text=True, check=True).stdout
    return parse(output)


def parse(text: str) -> dict:
    results = {}
    for line in text.splitlines():
        match = LINE.match(line.strip())
        if match:
            name, rest, digest, renders, avg, top = match.groups()
            results[name] = (None, 0, 0.0, 0) if rest == "unknown" else (digest, int(renders), float(avg), int(top))
    return results


# ---- the bare board

def idf_env(python: str) -> dict:
    """The environment of the ESP-IDF ESPHome uses (tools/effect_bench/idf_env.py, run by ESPHome's Python)"""
    OUT.mkdir(parents=True, exist_ok=True)
    result = subprocess.run([python, str(BENCH / "idf_env.py"), str(OUT)], capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit(f"no ESP-IDF environment: {result.stderr.strip()[-2000:]}")
    return json.loads(result.stdout)


def flash(folder: Path, chip: str, port: str, python: str, log) -> None:
    """Builds the ESP-IDF project in `folder` (the template and src/) for `chip` and flashes it on `port`"""
    template = BENCH / "board"
    for path in template.iterdir():
        if path.is_file():
            shutil.copy2(path, folder / path.name)
    main = folder / "main"
    main.mkdir(exist_ok=True)
    for path in (template / "main").iterdir():
        shutil.copy2(path, main / path.name)
    # The sources' list for main/CMakeLists.txt, rewritten only when it changes (CMake configures again then)
    sources = sorted(path.relative_to(folder).as_posix() for path in (folder / "src").rglob("*.cpp"))
    listing = ("# Generated by tools/bench_effects.py: the sources of src/.\nset(BENCH_SOURCES\n"
               + "".join(f'    "${{CMAKE_CURRENT_LIST_DIR}}/../{source}"\n' for source in sources) + ")\n")
    if not (main / "sources.cmake").is_file() or (main / "sources.cmake").read_text(encoding="utf-8") != listing:
        (main / "sources.cmake").write_text(listing, encoding="utf-8")
    info = idf_env(python)
    env = info["env"]
    idf_python = str(Path(env["IDF_PYTHON_ENV_PATH"]) / "bin" / "python")
    idf_py = str(Path(env["IDF_PATH"]) / "tools" / "idf.py")
    with open(log, "w", encoding="utf-8") as out:
        fresh = not (folder / "build").is_dir()
        command = [idf_python, idf_py, "-B", "build", "set-target", chip] if fresh else None
        if command and subprocess.run(command, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT).returncode:
            raise SystemExit(f"set-target failed: see {log}")
        command = [idf_python, idf_py, "-B", "build", "-p", port, "build", "flash"]
        if subprocess.run(command, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT).returncode != 0:
            raise SystemExit(f"the bench firmware did not build or flash (ESP-IDF {info['version']}): see {log}")


def open_console(port: str, deadline: float) -> int:
    """The board's console at 115200 baud, raw; waits for the port to appear (a USB console comes back after a reset;
    on WSL, usbipd attaches it again only with --auto-attach)"""
    import termios

    while True:
        try:
            fd = os.open(port, os.O_RDWR | os.O_NOCTTY)
            break
        except OSError:
            if time.monotonic() >= deadline:
                raise SystemExit(f"{port} did not come back (on WSL: usbipd attach --wsl --auto-attach --busid <id>)")
            time.sleep(0.2)
    attrs = termios.tcgetattr(fd)
    attrs[0] = 0  # raw: no input processing
    attrs[1] = 0
    attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    attrs[3] = 0
    attrs[4] = attrs[5] = termios.B115200
    attrs[6][termios.VMIN] = 0
    attrs[6][termios.VTIME] = 5
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    return fd


def console_gone(fd: int, port: str) -> bool:
    """The port behind `fd` was removed (a hung-up USB console reads nothing, without an error): its node is gone, or
    is a new one"""
    try:
        return os.stat(port).st_ino != os.fstat(fd).st_ino
    except OSError:
        return True


def read_board(port: str, timeout_s: float, on_line) -> str:
    """Resets the board through the serial lines (as esptool does: on a USB bridge, DTR and RTS drive IO0 and EN; the
    ESP32-S3's USB Serial/JTAG reads them the same way), then reads its console until a round of the bench ends: its
    lines. A console on the chip's own USB disappears at the reset: it is opened again (the firmware waits 5 s before
    its first round), and a round begun meanwhile is skipped for the next one."""
    import fcntl
    import termios

    deadline = time.monotonic() + timeout_s
    fd = open_console(port, time.monotonic() + 30)
    try:
        dtr, rts = termios.TIOCM_DTR.to_bytes(4, "little"), termios.TIOCM_RTS.to_bytes(4, "little")
        fcntl.ioctl(fd, termios.TIOCMBIC, dtr)  # IO0 high: boot the firmware
        fcntl.ioctl(fd, termios.TIOCMBIS, rts)  # EN low: reset
        time.sleep(0.1)
        fcntl.ioctl(fd, termios.TIOCMBIC, rts)
        termios.tcflush(fd, termios.TCIFLUSH)
        lines, pending, begun = [], b"", False
        while time.monotonic() < deadline:
            try:
                chunk = os.read(fd, 4096)
            except OSError:
                chunk = None
            if chunk is None or (not chunk and console_gone(fd, port)):  # the USB console went away with a reset
                os.close(fd)
                fd = -1
                time.sleep(0.5)
                fd = open_console(port, min(deadline, time.monotonic() + 30))
                lines, pending, begun = [], b"", False
                continue
            pending += chunk
            while b"\n" in pending:
                raw, pending = pending.split(b"\n", 1)
                line = raw.decode(errors="replace").strip()
                if not line.startswith("BENCH "):
                    continue
                if line.startswith("BENCH begin"):
                    begun, lines = True, []
                elif line.startswith("BENCH end") and begun:
                    return "\n".join(lines)
                elif begun:
                    lines.append(line)
                    on_line(line)
        raise SystemExit(f"no complete round of the bench on {port} within {timeout_s:.0f} s")
    finally:
        if fd >= 0:
            os.close(fd)
