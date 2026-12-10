"""The shared kit of the tiles mode's icons: one drawing style for every icon (rules: the new-icon skill).

An icon module (tools/icons/<subject>.py) only describes shapes, for each size: a body in one base colour, symbols
drawn over it, a sparkle's place. The kit derives the other colours from the base colour, animates every icon the
same way (a diagonal light sweep across the body, an optional sparkle, a hold) and writes the GIFs into the
projects' assets/icons/ folders, at the sizes of each project's tiles view.
"""
from __future__ import annotations

import math
from dataclasses import dataclass
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]

# The icon size of each project's tiles view (STUDY-MODE-TILES, decisions 12 and 23): Megazillo 48, the Zillominee 8.
# Only these sizes are made into GIFs.
PROJECT_SIZES = {"megazillo": (48,), "zillominee": (8,)}
# Every size a module draws: the projects' sizes, and 32 and 16 kept for other displays (no GIF until one uses them).
SIZES = (48, 32, 16, 8)

Colour = tuple  # (r, g, b)
Pixels = frozenset  # of (x, y)

TRANSPARENT = (0, 0, 0)  # palette index 0, transparent: black is never a colour of an icon (a LED off)
WHITE = (255, 255, 255)
SHINE_MIX = 0.5  # the sweep's band: the base colour halfway to white
SOFT_MIX = 0.25  # its soft edges
RIM_SHADE = 0.75  # the rim, at 32 and more: the base colour darkened

# Per size: the sweep band's width, its soft edge on each side, its step per frame (pixels along x + y // 2).
SWEEP = {48: (6, 3, 6), 32: (4, 2, 4), 16: (2, 1, 2), 8: (1, 0, 1)}
SPARKLE_ARM = {48: 3, 32: 2, 16: 1, 8: 0}  # no sparkle at 8: no room
SWEEP_MS = 60
SPARKLE_MS = 120
HOLD_MS = 2000
MAX_FRAMES = 24
MAX_COLOURS = 8  # transparent included


def mix(colour: Colour, other: Colour, t: float) -> Colour:
    return tuple(round(a + (b - a) * t) for a, b in zip(colour, other))


def shade(colour: Colour, factor: float) -> Colour:
    return tuple(round(a * factor) for a in colour)


@dataclass(frozen=True)
class Drawing:
    """An icon at one size. `body`: the pixels swept by the light, in `base`. `symbols`: ((colour, pixels), ...)
    drawn over the body, never swept (a play triangle, a letter). `rim`: the body's outer pixels darkened (32 and more).
    `sparkle`: (x, y) of a sparkle on the background after the sweep (16 and more), or None."""
    size: int
    body: Pixels
    base: Colour
    symbols: tuple = ()
    rim: bool = False
    sparkle: tuple | None = None


# Shapes: sets of pixels, tested at pixel centres.

def rows(pattern: list, x0: int = 0, y0: int = 0, mark: str = "#") -> Pixels:
    """Pixels drawn by hand: one string per row, `mark` for a pixel (the 8 and often the 16 pixel sizes)."""
    return frozenset((x0 + x, y0 + y) for y, row in enumerate(pattern) for x, c in enumerate(row) if c == mark)


def rounded_rect(x: int, y: int, w: int, h: int, r: int) -> Pixels:
    """A rectangle with round corners of radius r (r = 1: the four corner pixels removed)."""
    out = set()
    for py in range(y, y + h):
        for px in range(x, x + w):
            cx, cy = px + 0.5, py + 0.5
            dx = max(x + r - cx, 0, cx - (x + w - r))
            dy = max(y + r - cy, 0, cy - (y + h - r))
            if dx * dx + dy * dy <= (r - 0.5) ** 2:
                out.add((px, py))
    return frozenset(out)


def polygon(points: list, size: int) -> Pixels:
    """The pixels whose centre lies inside the polygon (even-odd rule)."""
    def inside(px, py):
        hit = False
        for (x1, y1), (x2, y2) in zip(points, points[1:] + points[:1]):
            if (y1 > py) != (y2 > py) and px < x1 + (py - y1) * (x2 - x1) / (y2 - y1):
                hit = not hit
        return hit
    return frozenset((x, y) for y in range(size) for x in range(size) if inside(x + 0.5, y + 0.5))


def disc(cx: float, cy: float, r: float, size: int) -> Pixels:
    """The pixels whose centre is within r of (cx, cy)."""
    return frozenset((x, y) for y in range(size) for x in range(size)
                     if (x + 0.5 - cx) ** 2 + (y + 0.5 - cy) ** 2 <= r * r)


def segment(x0: float, y0: float, x1: float, y1: float, width: float, size: int) -> Pixels:
    """A thick line: the pixels whose centre is within width / 2 of the segment from (x0, y0) to (x1, y1)."""
    dx, dy = x1 - x0, y1 - y0
    length2 = dx * dx + dy * dy or 1.0
    out = set()
    for y in range(size):
        for x in range(size):
            px, py = x + 0.5, y + 0.5
            t = max(0.0, min(1.0, ((px - x0) * dx + (py - y0) * dy) / length2))
            if (px - x0 - t * dx) ** 2 + (py - y0 - t * dy) ** 2 <= (width / 2) ** 2:
                out.add((x, y))
    return frozenset(out)


def star(cx: float, cy: float, outer: float, inner: float, size: int, points: int = 5) -> Pixels:
    """A star pointing up."""
    corners = []
    for k in range(2 * points):
        a = math.radians(-90 + 180 / points * k)
        r = outer if k % 2 == 0 else inner
        corners.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return polygon(corners, size)


# Frames: the same motion for every icon.

def _palette(d: Drawing) -> list:
    colours = [TRANSPARENT, d.base, mix(d.base, WHITE, SHINE_MIX), mix(d.base, WHITE, SOFT_MIX)]
    if d.rim:
        colours.append(shade(d.base, RIM_SHADE))
    for colour, _ in d.symbols:
        colours.append(colour)
    if d.sparkle:
        colours.append(WHITE)
    unique = []
    for c in colours:
        if c not in unique:
            unique.append(c)
    return unique


def _frame(d: Drawing, palette: list, offset, sparkle_step=None) -> Image.Image:
    img = Image.new("P", (d.size, d.size), 0)
    img.putpalette([c for rgb in palette for c in rgb])
    img.info["transparency"] = 0
    index = {c: i for i, c in enumerate(palette)}
    width, soft, _ = SWEEP[d.size]
    for x, y in d.body:
        rim = d.rim and d.size >= 32 and any(
            (x + dx, y + dy) not in d.body for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
        colour = shade(d.base, RIM_SHADE) if rim else d.base
        if offset is not None:
            k = x + y // 2 - offset
            if 0 <= k < width:
                colour = mix(d.base, WHITE, SHINE_MIX)
            elif -soft <= k < 0 or width <= k < width + soft:
                colour = mix(d.base, WHITE, SOFT_MIX)
        img.putpixel((x, y), index[colour])
    for colour, pixels in d.symbols:
        for p in pixels:
            img.putpixel(p, index[colour])
    if sparkle_step is not None:
        sx, sy = d.sparkle
        arm = SPARKLE_ARM[d.size]
        reach = min(sparkle_step, 2 * arm - sparkle_step)  # grows, then shrinks
        img.putpixel((sx, sy), index[WHITE])
        for r in range(1, reach + 1):
            for dx, dy in ((r, 0), (-r, 0), (0, r), (0, -r)):
                p = (sx + dx, sy + dy)
                if 0 <= p[0] < d.size and 0 <= p[1] < d.size and p not in d.body:
                    img.putpixel(p, index[WHITE])
    return img


def frames(d: Drawing) -> list:
    """(image, duration in ms) of the loop: the sweep, the sparkle if any, the hold."""
    width, soft, step = SWEEP[d.size]
    palette = _palette(d)
    first = min(x + y // 2 for x, y in d.body) - width - soft + 1
    last = max(x + y // 2 for x, y in d.body) + soft
    out = [(_frame(d, palette, o), SWEEP_MS) for o in range(first, last + 1, step)]
    if d.sparkle and SPARKLE_ARM[d.size]:
        out += [(_frame(d, palette, None, k), SPARKLE_MS) for k in range(2 * SPARKLE_ARM[d.size] + 1)]
    out.append((_frame(d, palette, None), HOLD_MS))
    return out


def made_sizes() -> tuple:
    """The sizes made into GIFs: those of the projects' tiles views."""
    return tuple(sorted({s for sizes in PROJECT_SIZES.values() for s in sizes}, reverse=True))


def path(subject: str, size: int) -> Path:
    project = next((name for name, sizes in PROJECT_SIZES.items() if size in sizes), None)
    if project is None:
        raise ValueError(f"{size}: no project's tiles view uses this size")
    return ROOT / "projects" / project / "assets" / "icons" / f"{subject}_{size}.gif"


def write(subject: str, d: Drawing) -> Path:
    fs = frames(d)
    out = path(subject, d.size)
    out.parent.mkdir(parents=True, exist_ok=True)
    images = [image for image, _ in fs]
    images[0].save(out, save_all=True, append_images=images[1:], duration=[ms for _, ms in fs], loop=0,
                   transparency=0, disposal=2, optimize=False)
    return out


def decoded(images_and_durations) -> list:
    """Comparable frames: (RGBA pixels, duration) of each frame, every transparent pixel as (0, 0, 0, 0)."""
    def pixels(image):
        data = image.convert("RGBA").tobytes()
        quads = (tuple(data[i:i + 4]) for i in range(0, len(data), 4))
        return tuple(p if p[3] else (0, 0, 0, 0) for p in quads)
    return [(pixels(image), ms) for image, ms in images_and_durations]


def read(file: Path) -> list:
    """(image, duration) of each frame of a GIF."""
    out = []
    with Image.open(file) as gif:
        for i in range(gif.n_frames):
            gif.seek(i)
            out.append((gif.copy(), gif.info.get("duration", 0)))
    return out


def preview(drawings: list, file: Path, scale: int = 8) -> None:
    """A sheet of every frame, a row per drawing, enlarged to the same height, on a dark grey background."""
    rows_ = []
    for d in drawings:
        zoom = scale * 32 // d.size
        fs = [image.convert("RGBA") for image, _ in frames(d)]
        row = Image.new("RGB", ((d.size * zoom + 4) * len(fs), d.size * zoom + 4), (40, 40, 40))
        for i, f in enumerate(fs):
            tile = Image.new("RGB", f.size, (0, 0, 0))
            tile.paste(f, (0, 0), f)
            row.paste(tile.resize((d.size * zoom, d.size * zoom), Image.NEAREST), (i * (d.size * zoom + 4) + 2, 2))
        rows_.append(row)
    sheet = Image.new("RGB", (max(r.width for r in rows_), sum(r.height for r in rows_)), (20, 20, 20))
    y = 0
    for r in rows_:
        sheet.paste(r, (0, y))
        y += r.height
    sheet.save(file)
