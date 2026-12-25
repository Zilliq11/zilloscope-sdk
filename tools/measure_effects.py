#!/usr/bin/env python3
"""The effects' render times on the display itself, in its real loop (LED output, network): the last stage of
components/zilloscope_fx/PERFORMANCE.md, after the bench (tools/bench_effects.py).

    tools/measure_effects.py <device yaml> [effect ...] [--seconds N] [--device ADDRESS]
    tools/measure_effects.py <device yaml> --mode <mode> [<mode> ...] [--seconds N] [--device ADDRESS]

The device runs a firmware built with `zilloscope: effect_timing: true` (a measurement build: compile and flash only
with the user's agreement). By ESPHome's native API (its key: the YAML's `api: encryption: key: !secret <name>`, read
in the secrets.yaml next to it), it switches the display to the effects mode, runs each effect (all those of the
project's YAML when none is named; one that only the measurement firmware has, `<project>-timing.yaml`, by its name
there) for N seconds (default 35), reads the `effect timing` lines of its log, then puts the mode back. With --mode, the modes named instead (their views' render times: a view of the clock, the tiles,
the flights...). Prints, per effect or mode, the mean and the worst render time and the loop ticks that had to catch
up steps (the image stutters). The address: --device, else <esphome name>.local. Runs with ESPHome's Python (aioesphomeapi)."""
import asyncio
import os
import re
import sys
from pathlib import Path

import zstool
from zstool import effect_bench
from zstool.addon_options import load_yaml
from zstool.locate import require_esphome_python

USAGE = __doc__.split("\n\n")[1]
TIMING = re.compile(r"effect timing: (\S+) renders (\d+) avg (\d+) us max (\d+) us steps late (\d+)/(\d+)")


def secret_key(yaml: Path) -> str:
    text = yaml.read_text(encoding="utf-8")
    match = re.search(r"^api:\s*\n(?:[ \t]+.*\n)*?[ \t]+key:\s*!secret\s+(\S+)", text, re.M)
    if not match:
        raise SystemExit(f"{yaml.name}: no `api: encryption: key: !secret <name>`")
    secrets = load_yaml(yaml.parent / "secrets.yaml")
    if match.group(1) not in secrets:
        raise SystemExit(f"secrets.yaml: no {match.group(1)}")
    return str(secrets[match.group(1)])


def project_of(yaml: Path) -> str:
    parts = yaml.resolve().relative_to(effect_bench.ROOT).parts
    if len(parts) < 2 or parts[0] != "projects":
        raise SystemExit(f"{yaml}: not a project's YAML (projects/<project>/esphome/devices/)")
    return parts[1]


def effects_named(project: str, names: list) -> list:
    """The names of the effects to run: those of the project's YAML when none is given, else those given, in their
    order, each one of the project's YAML, a type of its components, or an entry of its measurement firmware alone."""
    timing = effect_bench.project_yaml(project).with_name(f"{project}-timing.yaml")
    alone = set()
    if timing.is_file():
        alone = {str((options or {}).get("name")) for entry in load_yaml(timing).get("zilloscope_effects") or []
                 for options in entry.values()}
    known = [name for name in names if name not in alone]
    _, _, effects = effect_bench.effects_of(effect_bench.project_yaml(project), known)  # refuses an unknown name
    return list(names) if names else [e[0] for e in effects]


async def measure(address: str, key: str, effects: list, seconds: int, modes: bool = False) -> dict:
    """The effects named (or, with `modes`, the modes named) one after the other."""
    from aioesphomeapi import APIClient, LogLevel, TextSensorInfo, TextSensorState

    client = APIClient(address, 6053, None, noise_psk=key)
    await client.connect(login=True)
    entities, services = await client.list_entities_services()
    service = {s.name: s for s in services}
    for needed in ("mode",) if modes else ("mode", "start_effect"):
        if needed not in service:
            raise SystemExit(f"{address}: no {needed} service (custom_services: true in its api:)")
    sensors = {e.key: e.object_id for e in entities if isinstance(e, TextSensorInfo)}
    states, lines = {}, []
    client.subscribe_states(
        lambda s: isinstance(s, TextSensorState) and states.__setitem__(sensors.get(s.key), s.state))
    client.subscribe_logs(lambda m: lines.append(m.message.decode(errors="replace")), log_level=LogLevel.LOG_LEVEL_INFO)
    await asyncio.sleep(2)
    before = states.get("mode")
    results = {}
    try:
        if not modes:
            await client.execute_service(service["mode"], {"name": "effects"})
        for name in effects:
            if modes:
                await client.execute_service(service["mode"], {"name": name})
            else:
                await client.execute_service(service["start_effect"], {"name": name})
            lines.clear()
            await asyncio.sleep(seconds)
            label = f"mode:{name}" if modes else name
            windows = [m.groups() for m in map(TIMING.search, lines) if m and m.group(1) == label]
            windows = windows[1:]  # the first window began with the previous effect
            if not windows:
                print(f"{name}: no `effect timing` line (a firmware built with effect_timing: true?)", flush=True)
                continue
            renders = sum(int(w[1]) for w in windows)
            avg = sum(int(w[1]) * int(w[2]) for w in windows) / max(1, renders)
            results[name] = (avg, max(int(w[3]) for w in windows), sum(int(w[4]) for w in windows),
                             sum(int(w[5]) for w in windows))
            print(f"  {name}: {avg / 1000:.2f} ms", flush=True)
    finally:
        if before:
            await client.execute_service(service["mode"], {"name": before})
        await asyncio.sleep(1)
        await client.disconnect()
    return results


def main(argv) -> None:
    zstool.start(argv)
    args = argv[1:]
    if not args or args[0] in ("-h", "--help"):
        raise SystemExit(USAGE)
    try:
        import aioesphomeapi  # noqa: F401
    except ImportError:
        python = require_esphome_python("it brings aioesphomeapi")
        os.execv(str(python), [str(python), __file__, *args])
    yaml, seconds, device, names, modes = Path(args[0]), 35, None, [], False
    it = iter(args[1:])
    for arg in it:
        if arg == "--mode":
            modes = True
        elif arg == "--seconds":
            seconds = int(next(it, "35"))
        elif arg == "--device":
            device = next(it, None)
        elif arg.startswith("-"):
            raise SystemExit(USAGE)
        else:
            names.append(arg)
    if seconds < 30:
        raise SystemExit("--seconds: 30 at least (the device logs every 10 s; the first window, begun with the "
                         "previous effect, is dropped)")
    project = project_of(yaml)
    if modes:
        if not names:
            raise SystemExit("--mode: name the modes to measure")
        effects = list(names)
    else:
        effects = effects_named(project, names)
    if device is None:
        match = re.search(r"^esphome:\s*\n(?:[ \t]+.*\n)*?[ \t]+name:\s*(\S+)", yaml.read_text(encoding="utf-8"), re.M)
        if not match:
            raise SystemExit(f"{yaml.name}: no esphome name: give --device")
        device = f"{match.group(1)}.local"
    print(f"{device}: {len(effects)} {'mode' if modes else 'effect'}(s), {seconds} s each", flush=True)
    results = asyncio.run(measure(device, secret_key(yaml), effects, seconds, modes))
    print(f"{project} on {device}, in its loop (ms per render)")
    rows = [(n, f"{r[0] / 1000:.2f}", f"{r[1] / 1000:.2f}", f"{r[2]}/{r[3]}") for n, r in results.items()]
    header = ("mode" if modes else "effect", "avg", "max", "steps late")
    widths = [max(len(row[i]) for row in [header, *rows]) for i in range(4)]
    for row in [header, *rows]:
        print("  ".join(c.ljust(w) if i == 0 else c.rjust(w) for i, (c, w) in enumerate(zip(row, widths))))


if __name__ == "__main__":
    main(sys.argv)
