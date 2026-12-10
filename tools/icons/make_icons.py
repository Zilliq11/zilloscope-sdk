"""Makes the tiles mode's icons from their modules (tools/icons/<subject>.py, drawn with kit.py), into the projects'
assets/icons/ folders, at each project's size (kit.PROJECT_SIZES); every module also draws the kit's other sizes
(kit.SIZES), kept for other displays: drawn and checked, not written. Needs Pillow (ESPHome's Python has it).

    python3 tools/icons/make_icons.py                       # every icon
    python3 tools/icons/make_icons.py github_stars          # one icon
    python3 tools/icons/make_icons.py --preview sheet.png   # also a sheet of every frame, to look at
    python3 tools/icons/make_icons.py --check               # the GIFs match their modules (nothing written)
"""
from __future__ import annotations

import importlib
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import kit  # noqa: E402

NOT_ICONS = {"kit", "make_icons"}


def subjects() -> list:
    return sorted(p.stem for p in HERE.glob("*.py") if p.stem not in NOT_ICONS)


def drawings(subject: str, sizes=None) -> list:
    module = importlib.import_module(subject)
    if module.SUBJECT != subject:
        raise SystemExit(f"{subject}.py: SUBJECT is {module.SUBJECT!r}, not its file's name")
    return [module.draw(size) for size in (sizes or kit.SIZES)]


def check(subject: str) -> list:
    """What differs between the GIFs on disk and what the module draws."""
    problems = []
    for d in drawings(subject, kit.made_sizes()):
        file = kit.path(subject, d.size)
        if not file.exists():
            problems.append(f"{file.relative_to(kit.ROOT)}: missing")
        elif kit.decoded(kit.read(file)) != kit.decoded(kit.frames(d)):
            problems.append(f"{file.relative_to(kit.ROOT)}: not what {subject}.py draws (run make_icons.py)")
    return problems


def main(argv) -> int:
    preview = None
    if "--preview" in argv:
        i = argv.index("--preview")
        if i + 1 >= len(argv):
            raise SystemExit(__doc__)
        preview = Path(argv[i + 1])
        argv = argv[:i] + argv[i + 2:]
    checking = "--check" in argv
    names = [a for a in argv if a != "--check"] or subjects()
    unknown = [n for n in names if n not in subjects()]
    if unknown:
        raise SystemExit(f"no icon module: {', '.join(unknown)} (known: {', '.join(subjects())})")
    if checking:
        problems = [p for n in names for p in check(n)]
        print("\n".join(problems) or f"{len(names)} icons match their modules")
        return 1 if problems else 0
    sheet = []
    for name in names:
        for d in drawings(name):
            if d.size in kit.made_sizes():
                out = kit.write(name, d)
                print(f"{out.relative_to(kit.ROOT)}  {len(kit.frames(d))} frames")
            sheet.append(d)
    if preview:
        kit.preview(sheet, preview)
        print(f"preview: {preview}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
