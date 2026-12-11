#!/usr/bin/env python3
"""Deploys the repository's Home Assistant integrations (integrations/<name>/custom_components/<domain>/) to Home
Assistant's /config/custom_components/<domain>/: only the files whose content differs from Home Assistant's, never
the caches (__pycache__, *.pyc). The copy method is ZS_HA_COPY (see zstool.ha); with manual, nothing is copied and
the script says which folder goes where.

    tools/deploy_integration.py [--dry-run] [name...]   (default: every integration of integrations/)

Home Assistant loads an integration's code when it starts: after a copy, it must restart
(tools/ha_api.py restart, only when the user agreed), then tools/ha_api.py integration <domain> shows its entries
and entities. A file on Home Assistant that the repository no longer has is listed, not removed."""
import json
import sys
from pathlib import Path

import zstool
import zstool.ha
from zstool import ROOT
from zstool.ha import Folder, copier

USAGE = "usage: deploy_integration.py [--dry-run] [name...]"
INTEGRATIONS = ROOT / "integrations"
SKIPPED_PARTS = {"__pycache__", ".pytest_cache"}
SKIPPED_SUFFIXES = {".pyc", ".pyo"}


def integrations() -> dict:
    """{name: the folder Home Assistant reads}, for every integrations/<name>/custom_components/<domain>/ that has a
    manifest.json."""
    found = {}
    for manifest in sorted(INTEGRATIONS.glob("*/custom_components/*/manifest.json")):
        found[manifest.parents[2].name] = manifest.parent
    return found


def files(folder: Path) -> list:
    """The files of an integration to copy, relative to its folder, in POSIX form."""
    return sorted(path.relative_to(folder).as_posix() for path in folder.rglob("*")
                  if path.is_file() and not SKIPPED_PARTS.intersection(path.relative_to(folder).parts)
                  and path.suffix not in SKIPPED_SUFFIXES)


def parse(argv, known) -> tuple:
    """(dry, names) from the arguments; no name: every integration."""
    dry, names = False, []
    for argument in argv:
        if argument == "--dry-run":
            dry = True
        elif argument.startswith("-"):
            raise SystemExit(USAGE)
        else:
            names.append(argument)
    for name in names:
        if name not in known:
            raise SystemExit(f"no integration {name} (known: {', '.join(known) or 'none'})")
    return dry, names or list(known)


def deploy(name: str, folder: Path, method, dry: bool) -> bool:
    """Copies one integration; True when something was (or, dry, would be) copied."""
    domain = folder.name
    version = json.loads((folder / "manifest.json").read_text(encoding="utf-8")).get("version", "?")
    target = Folder("config", f"custom_components/{domain}")
    names = files(folder)
    print(f"{name} ({domain} {version}): {len(names)} files")
    if not method.automatic:
        shown = folder.relative_to(ROOT) if folder.is_relative_to(ROOT) else folder
        print(f"  manual copy (ZS_HA_COPY=manual): copy {shown}/ to {method.where(target)} on "
              "Home Assistant (without __pycache__), then restart Home Assistant")
        return True
    remote = method.hashes(target, names)
    changed = []
    for f in names:
        if zstool.ha.sha256((folder / f).read_bytes()) != remote.get(f):
            print(f"  {f}: {'absent from Home Assistant' if remote.get(f) is None else 'changed'}")
            changed.append(f)
    if hasattr(method, "listing") and any(remote.values()):
        extra = sorted(path for path, _ in method.listing(target)
                       if path not in names and not SKIPPED_PARTS.intersection(path.split("/"))
                       and Path(path).suffix not in SKIPPED_SUFFIXES)
        for f in extra:
            print(f"  {f}: on Home Assistant only (not removed)")
    if not changed:
        print("  nothing to copy")
        return False
    if dry:
        print("  dry run: nothing copied")
        return True
    method.put(target, folder, changed)
    print(f"  copied to {method.where(target)}: {len(changed)} files")
    return True


def main(argv) -> None:
    zstool.start(sys.argv, host=True)
    known = integrations()
    dry, names = parse(argv, known)
    method = copier()
    copied = [name for name in names if deploy(name, known[name], method, dry)]
    if copied and not dry and method.automatic:
        print("Home Assistant loads integrations when it starts: restart it (tools/ha_api.py restart, with the "
              "user's agreement), then check with tools/ha_api.py integration <domain>")


if __name__ == "__main__":
    main(sys.argv[1:])
