#!/usr/bin/env python3
"""Copies the add-on to Home Assistant's /addons/zilloscope_cast/, with the copy method of ZS_HA_COPY (see
tools/zstool/ha.py): gathered again first in build/addon/zilloscope_cast/ (the files of addon/zilloscope_cast/ as they
are now, the binaries last built by tools/build_addon.py), and only that goes, never the Rust sources. Only the files
whose SHA-256 differs from Home Assistant's are copied, in order: the binaries first, config.yaml (the version that
makes Home Assistant build the add-on again) last; a copy cut halfway leaves the former version. Then, in Home
Assistant: install it the first time, or update / rebuild it. With ZS_HA_COPY=manual, nothing is copied and the
script says which files go where.

    tools/deploy_addon.py"""
import sys

import zstool
from zstool import ROOT
from zstool.ha import DOC_ADDON, Folder, copier, sha256

from build_addon import STAGE, architecture, assemble, files

FOLDER = Folder("addons", "zilloscope_cast")


def ordered(names) -> list:
    """The copy order: the binaries, the other files, config.yaml last."""
    return sorted(names, key=lambda name: (0 if name.startswith("bin/") else 2 if name == "config.yaml" else 1))


def main(argv) -> None:
    zstool.start(sys.argv, host=True)
    if argv:
        raise SystemExit("usage: deploy_addon.py")
    arch = architecture()  # ZS_HA_ARCH: the programs of the Home Assistant they go to, and only those
    assemble(arch)
    FILES = files(arch)  # noqa: N806
    method = copier()
    if not method.automatic:
        for name in FILES:
            print(f"  {(STAGE / name).relative_to(ROOT).as_posix()}")
        print(f"manual copy (ZS_HA_COPY=manual): copy these files to {method.where(FOLDER)} on Home Assistant, "
              f"keeping their folders, then install or update the add-on: see {DOC_ADDON}")
        return
    remote = method.hashes(FOLDER, FILES)
    changed = [name for name in ordered(FILES) if sha256((STAGE / name).read_bytes()) != remote.get(name)]
    for name in FILES:
        print(f"  {name}: {'unchanged' if name not in changed else 'absent' if remote.get(name) is None else 'changed'}")
    if not changed:
        print("nothing to copy")
        return
    method.put(FOLDER, STAGE, changed)
    for name, size in method.listing(FOLDER):
        print(f"  {name}  {size} bytes")
    print(f"copied to {method.where(FOLDER)}")


if __name__ == "__main__":
    main(sys.argv[1:])
