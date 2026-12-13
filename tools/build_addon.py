#!/usr/bin/env python3
"""Builds the Zilloscope Cast add-on's programs, the E1.31 relay and the cast service (the Cargo workspace of
addon/, built in build/rust/), as static binaries (musl) for the architecture of the Home Assistant they go to, then
gathers the add-on as Home Assistant reads it in build/addon/zilloscope_cast/: the files of addon/zilloscope_cast/ and
the binaries in bin/<arch>/, the files the add-on's image copies (its Dockerfile takes bin/${BUILD_ARCH}/). Tests and
clippy first, unless --quick. --bump raises the patch version in config.yaml first, so that Home Assistant offers the
update (it only reinstalls an add-on whose version changed). Then tools/deploy_addon.py.

    tools/build_addon.py [--quick] [--bump] [--arch amd64|aarch64]

The architecture: --arch, else ZS_HA_ARCH (.env), else amd64. Only that one is built and gathered (decision D-A2 of
the arm64 plan); aarch64 is cross-compiled here, its Rust target installed the first time it is needed (rustup target
add; the image has it already), never for a machine that does not deploy to an aarch64 Home Assistant (D-A1)."""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

import zstool
import zstool.env
from zstool import ROOT
from zstool.run import run

WORKSPACE = ROOT / "addon"
ADDON = WORKSPACE / "zilloscope_cast"
TARGET_DIR = ROOT / "build" / "rust"  # addon/.cargo/config.toml
# Home Assistant's architectures (config.yaml's arch:, the Supervisor's BUILD_ARCH) and their Rust targets.
TARGETS = {"amd64": "x86_64-unknown-linux-musl", "aarch64": "aarch64-unknown-linux-musl"}
DEFAULT_ARCH = "amd64"
CRATES = ("zilloscope-relay", "zilloscope-cast")  # the programs
TESTED = ("zilloscope-common", *CRATES)  # and what they share (addon/common)
STAGE = ROOT / "build" / "addon" / "zilloscope_cast"  # the add-on as Home Assistant reads it
SOURCES = ("config.yaml", "Dockerfile", "run.sh", "apparmor.txt", "DOCS.md", "translations/en.yaml",
           "translations/fr.yaml")
VERSION = re.compile(r'^version: "(.*)"$', re.MULTILINE)
USAGE = "usage: build_addon.py [--quick] [--bump] [--arch amd64|aarch64]"


def files(arch: str = DEFAULT_ARCH) -> tuple:
    """What goes to Home Assistant, relative to STAGE: the add-on's files and the programs of one architecture."""
    return (*SOURCES, *(f"bin/{arch}/{crate}" for crate in CRATES))


def architecture(arch: str | None = None) -> str:
    """The architecture to build for: the one given, else ZS_HA_ARCH, else amd64; refused when unknown."""
    chosen = arch or zstool.env.get("ZS_HA_ARCH") or DEFAULT_ARCH
    if chosen not in TARGETS:
        raise SystemExit(f"architecture {chosen}: expected {' or '.join(TARGETS)} (ZS_HA_ARCH, --arch)")
    return chosen


def version(config: Path) -> str:
    match = VERSION.search(config.read_text(encoding="utf-8"))
    if not match:
        raise SystemExit(f"{config}: no version line")
    return match.group(1)


def bump(config: Path) -> tuple:
    """Raises the last number of config.yaml's version: (old, new)."""
    old = version(config)
    parts = old.split(".")
    parts[-1] = str(int(parts[-1]) + 1)
    new = ".".join(parts)
    text = config.read_text(encoding="utf-8")
    config.write_text(VERSION.sub(f'version: "{new}"', text, count=1), encoding="utf-8", newline="\n")
    return old, new


def assemble(arch: str = DEFAULT_ARCH, addon: Path = ADDON, release: Path | None = None, stage: Path = STAGE) -> None:
    """Gathers the add-on in stage/ from scratch: the files of addon/zilloscope_cast/ as they are now, and the
    binaries of one architecture last built (in bin/<arch>/)."""
    release = release or TARGET_DIR / TARGETS[arch] / "release"
    missing = [crate for crate in CRATES if not (release / crate).is_file()]
    if missing:
        raise SystemExit(f"no {', '.join(missing)} in {release} (run tools/build_addon.py --arch {arch} first)")
    if stage.exists():
        shutil.rmtree(stage)
    for name in SOURCES:
        (stage / name).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(addon / name, stage / name)
    (stage / "bin" / arch).mkdir(parents=True)
    for crate in CRATES:
        shutil.copy2(release / crate, stage / "bin" / arch / crate)


def ensure_target(target: str) -> None:
    """Installs a Rust target the first time it is needed (rustup target add, for the toolchain of
    addon/rust-toolchain.toml); nothing without rustup: cargo then says what is missing."""
    rustup = shutil.which("rustup")
    if rustup is None:
        return
    installed = subprocess.run([rustup, "target", "list", "--installed"], cwd=WORKSPACE, capture_output=True,
                               text=True, encoding="utf-8", errors="replace").stdout.split()
    if target not in installed:
        print(f"rustup target add {target} (the first build for this architecture)")
        run([rustup, "target", "add", target], cwd=WORKSPACE)


def reproducible(environ=None, target: str = TARGETS[DEFAULT_ARCH]) -> dict:
    """The environment of the musl build, for the same binaries byte for byte on every machine and in the image:
    the version of addon/rust-toolchain.toml, paths of this copy of the repository and of CARGO_HOME rewritten
    (they end up in the panic messages), Rust's own linker instead of the system's cc and binutils.
    The flags go in CARGO_ENCODED_RUSTFLAGS, separated by 0x1F: a path may hold a space, where Cargo cuts the other
    variables. With --target, they reach the target's code only (not the build scripts), and take precedence over a
    RUSTFLAGS of the machine."""
    environ = dict(os.environ if environ is None else environ)
    cargo_home = Path(environ.get("CARGO_HOME") or Path.home() / ".cargo")
    variable = "CARGO_TARGET_" + target.upper().replace("-", "_")
    environ["CARGO_ENCODED_RUSTFLAGS"] = "\x1f".join((f"--remap-path-prefix={WORKSPACE}=/zilloscope/addon",
                                                      f"--remap-path-prefix={TARGET_DIR}=/zilloscope/build/rust",
                                                      f"--remap-path-prefix={cargo_home}=/cargo"))
    environ.pop(variable + "_RUSTFLAGS", None)
    environ[variable + "_LINKER"] = "rust-lld"
    environ["CARGO_TARGET_DIR"] = str(TARGET_DIR)  # as addon/.cargo/config.toml, but without addon/../ in it
    # The add-on's version in the programs (their log, the DLNA players' announces): config.yaml's
    environ["ZS_ADDON_VERSION"] = version(ADDON / "config.yaml")
    return environ


def main(argv) -> None:
    zstool.start(sys.argv)
    given = None
    if "--arch" in argv:
        at = argv.index("--arch")
        if at + 1 >= len(argv):
            raise SystemExit(USAGE)
        given, argv = argv[at + 1], argv[:at] + argv[at + 2:]
    if not set(argv) <= {"--quick", "--bump"}:
        raise SystemExit(USAGE)
    arch = architecture(given)
    target = TARGETS[arch]
    cargo = shutil.which("cargo")
    if cargo is None:
        raise SystemExit("cargo not found: install Rust with rustup, then rustup toolchain install in addon/")

    if "--quick" not in argv:
        for crate in TESTED:
            result = subprocess.run([cargo, "test", "--quiet", "-p", crate], cwd=WORKSPACE, capture_output=True,
                                    text=True, encoding="utf-8", errors="replace")
            output = result.stdout + result.stderr
            if result.returncode != 0:
                print("\n".join(output.splitlines()[-40:]), file=sys.stderr)
                raise SystemExit(f"{crate}: tests fail")
            summary = next((line for line in output.splitlines() if line.startswith("test result")), "")
            print(f"{crate}: {summary}")
        if subprocess.run([cargo, "clippy", "--quiet", "--all-targets", "--", "-D", "warnings"],
                          cwd=WORKSPACE).returncode != 0:
            raise SystemExit("clippy warnings")
    config = ADDON / "config.yaml"
    if "--bump" in argv:  # before the build: the programs carry the version
        old, new = bump(config)
        print(f"version {old} -> {new}")
    ensure_target(target)
    run([cargo, "build", "--quiet", "--release", "--locked", "--target", target], cwd=WORKSPACE,
        env=reproducible(target=target))

    assemble(arch)
    print(f"add-on {version(config)} ({arch}) in {STAGE.relative_to(ROOT).as_posix()}/:")
    for crate in CRATES:
        print(f"  bin/{arch}/{crate}  {(STAGE / 'bin' / arch / crate).stat().st_size} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
