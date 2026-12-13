#!/usr/bin/env python3
"""Checks that the build tools give the same files on this machine and in the Docker image (the guarantee of
SPECS.md, "The local tools and the image build the same files"): builds with ZS_TOOLCHAIN=docker, then with
ZS_TOOLCHAIN=local (so that the tree ends as the local tools leave it), keeps a copy of each output in
build/parity/<mode>/, and compares them byte for byte.

    tools/parity.py [--no-addon] [--mirror] [--keep]

What is built and compared, for every display and the testbed:
  - tools/build_wasm.py: build/generated/<project>/config.json and zilloscope_config.h, build/wasm/<project>_sim.mjs,
    <project>_sim.wasm and <project>_web.mjs (the build date is the last commit's: SOURCE_DATE_EPOCH);
  - npm run card (web/, through tools/toolchain.py run): build/card/;
  - tools/build_addon.py --quick: build/addon/zilloscope_cast/, its binaries included (--no-addon leaves it out: the
    longest part).
--mirror also runs tools/simulator.py <project> test mirror in both modes (0 steps that differ, in each). --keep
leaves build/parity/ in place, to look at a difference.

Needs the image of the expected tag (tools/toolchain.py build-image) and the local tools (tools/doctor.py). Each
build starts from scratch in build/wasm and build/native when the other mode built them last (toolchain.build_dir):
count a few minutes. Exit code 0 when every file is identical; 1 otherwise, with the files that differ. Logs in
~/.cache/zilloscope/parity-<mode>-<step>.log."""
import argparse
import hashlib
import os
import shutil
import sys
import time
from pathlib import Path

import zstool
from zstool import ROOT
from zstool.displays import displays
from zstool.locate import cache_dir
from zstool.run import logged, tail

MODES = ("docker", "local")  # docker first: the tree ends as this machine's tools leave it
PARITY = ROOT / "build" / "parity"


def outputs(projects, addon: bool) -> list:
    """The files compared, relative to the repository."""
    files = []
    for project in projects:
        files += [f"build/generated/{project}/config.json", f"build/generated/{project}/zilloscope_config.h",
                  f"build/wasm/{project}_sim.mjs", f"build/wasm/{project}_sim.wasm", f"build/wasm/{project}_web.mjs"]
    card = ROOT / "build" / "card"
    files += sorted(f"build/card/{file.name}" for file in card.iterdir() if file.is_file()) if card.is_dir() else []
    if addon:
        stage = ROOT / "build" / "addon" / "zilloscope_cast"
        files += sorted(str(file.relative_to(ROOT)) for file in stage.rglob("*") if file.is_file())
    return files


def steps(projects, addon: bool, mirror: bool) -> list:
    """(name, command, cwd) of each build, in order."""
    python = sys.executable
    tools = ROOT / "tools"
    out = [("wasm", [python, tools / "build_wasm.py", *projects], ROOT),
           ("card", [python, tools / "toolchain.py", "run", "npm", "run", "card"], ROOT / "web")]
    if addon:
        out.append(("addon", [python, tools / "build_addon.py", "--quick"], ROOT))
    if mirror:
        out += [(f"mirror-{project}", [python, tools / "simulator.py", project, "test", "mirror"], ROOT)
                for project in projects]
    return out


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest() if path.is_file() else "missing"


def build(mode: str, projects, addon: bool, mirror: bool) -> dict:
    """Builds in one mode, copies the outputs to build/parity/<mode>/; {file: sha256}."""
    environ = dict(os.environ, ZS_TOOLCHAIN=mode)
    for name, command, cwd in steps(projects, addon, mirror):
        log = cache_dir() / f"parity-{mode}-{name}.log"
        started = time.monotonic()
        if not logged(command, log, cwd=cwd, env=environ):
            print(f"{mode:6}  {name:16}  FAILED, {log}")
            print(tail(log))
            sys.exit(1)
        print(f"{mode:6}  {name:16}  {time.monotonic() - started:5.0f} s")
    copy = PARITY / mode
    shutil.rmtree(copy, ignore_errors=True)
    result = {}
    for relative in outputs(projects, addon):
        source = ROOT / relative
        result[relative] = digest(source)
        if source.is_file():
            (copy / relative).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, copy / relative)
    return result


def main(argv) -> None:
    zstool.start(argv, host=True)  # starts the builds in either mode itself
    parser = argparse.ArgumentParser(prog="tools/parity.py", description=__doc__.split("\n\n")[0])
    parser.add_argument("--no-addon", action="store_true", help="leave out the add-on's binaries")
    parser.add_argument("--mirror", action="store_true", help="also run test mirror in both modes")
    parser.add_argument("--keep", action="store_true", help="keep build/parity/ to look at a difference")
    args = parser.parse_args(argv[1:])
    projects = list(displays())
    addon = not args.no_addon
    results = {mode: build(mode, projects, addon, args.mirror) for mode in MODES}
    files = sorted(set(results["docker"]) | set(results["local"]))
    differ = [file for file in files
              if results["docker"].get(file, "missing") != results["local"].get(file, "missing")
              or results["local"].get(file) == "missing"]
    for file in differ:
        print(f"DIFFERS  {file}  (docker {results['docker'].get(file, 'missing')[:12]}, "
              f"local {results['local'].get(file, 'missing')[:12]})")
    if not args.keep and not differ:
        shutil.rmtree(PARITY, ignore_errors=True)
    print(f"{len(files) - len(differ)} / {len(files)} files identical in both modes"
          + (f"; copies in {PARITY.relative_to(ROOT)}/" if differ or args.keep else ""))
    sys.exit(1 if differ else 0)


if __name__ == "__main__":
    main(sys.argv)
