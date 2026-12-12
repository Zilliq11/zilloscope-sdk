#!/usr/bin/env python3
"""Convert a pixel font into a C++ header for the zilloscope_fonts component.

A TTF font: each glyph is rendered without anti-aliasing at the given pixel size, cropped to its ink and packed one
bit per pixel, row by row. A font drawn by hand (a .txt file, as assets/fonts/tiny-3x5.txt): one block per glyph, its
character (or `space`, `degree`) then its rows of `#` and `.`, all SIZE rows high; a lowercase letter without a block
takes its capital's. Code points 32..126 are kept; slot 127 holds the degree sign, which the renderer maps from UTF-8.

Usage: make_font.py FONT.ttf|FONT.txt SIZE NAME OUTPUT.h
"""
import sys
from pathlib import Path

import zstool

if __name__ == "__main__":
    zstool.start(sys.argv)  # the tools' venv (Pillow), UTF-8, as every tool

from PIL import Image, ImageDraw, ImageFont  # noqa: E402

FIRST, LAST = 32, 127
DEGREE_SLOT = 127


def render_glyph(font: ImageFont.FreeTypeFont, char: str, canvas_height: int):
    advance = max(1, round(font.getlength(char)))
    image = Image.new("1", (advance + 16, canvas_height), 0)
    draw = ImageDraw.Draw(image)
    draw.fontmode = "1"
    draw.text((0, 0), char, font=font, fill=1)
    box = image.getbbox()
    if box is None:
        return advance, 0, 0, 0, 0, []
    left, top, right, bottom = box
    width, height = right - left, bottom - top
    rows = []
    for y in range(top, bottom):
        row = [0] * ((width + 7) // 8)
        for x in range(left, right):
            if image.getpixel((x, y)):
                bit = x - left
                row[bit // 8] |= 0x80 >> (bit % 8)
        rows.extend(row)
    return advance, width, height, left, top, rows


def drawn_glyphs(path: Path, size: int) -> dict:
    """The glyphs of a font drawn by hand: {code: rows of '#' and '.'}."""
    blocks, lines = {}, [line.rstrip() for line in path.read_text(encoding="utf-8").splitlines()
                         if not line.startswith("#") or set(line.rstrip()) <= {"#", "."}]
    i = 0
    while i < len(lines):
        if not lines[i]:
            i += 1
            continue
        key, rows = lines[i], lines[i + 1:i + 1 + size]
        if len(rows) != size or any(len(r) != len(rows[0]) or set(r) - {"#", "."} for r in rows):
            sys.exit(f"{path}: glyph {key!r}: {size} rows of '#' and '.', all as wide")
        code = {"space": 32, "degree": DEGREE_SLOT}.get(key, ord(key) if len(key) == 1 else None)
        if code is None:
            sys.exit(f"{path}: {key!r} is neither a character nor space or degree")
        blocks[code] = rows
        i += 1 + size
    for code in range(ord("a"), ord("z") + 1):
        blocks.setdefault(code, blocks.get(code - 32))
    return blocks


def drawn_glyph(rows: list):
    """(advance, width, height, x offset, y offset, bitmap rows) of a glyph drawn by hand: its rows cropped to their
    ink from the top and the bottom, its whole width kept; one pixel after it."""
    width = len(rows[0])
    lit = [y for y, row in enumerate(rows) if "#" in row]
    if not lit:
        return width + 1, 0, 0, 0, 0, []
    out = []
    for row in rows[lit[0]:lit[-1] + 1]:
        packed = [0] * ((width + 7) // 8)
        for x, c in enumerate(row):
            if c == "#":
                packed[x // 8] |= 0x80 >> (x % 8)
        out.extend(packed)
    return width + 1, width, lit[-1] - lit[0] + 1, 0, lit[0], out


def main() -> None:
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    path, size, name, output = Path(sys.argv[1]), int(sys.argv[2]), sys.argv[3], Path(sys.argv[4])
    glyphs, bitmap = [], []
    if path.suffix == ".txt":
        drawn = drawn_glyphs(path, size)
        missing = [chr(c) for c in range(FIRST, LAST) if drawn.get(c) is None]
        if missing or DEGREE_SLOT not in drawn:
            sys.exit(f"{path}: no glyph for {missing + ([] if DEGREE_SLOT in drawn else ['degree'])}")
        ascent, descent = size, 1
        for code in range(FIRST, LAST + 1):
            advance, width, height, x_off, y_off, rows = drawn_glyph(drawn[code])
            glyphs.append((len(bitmap), width, height, x_off, y_off, advance))
            bitmap.extend(rows)
        write(path, size, name, output, glyphs, bitmap, ascent, descent)
        return
    font = ImageFont.truetype(str(path), size)
    ascent, descent = font.getmetrics()
    canvas_height = ascent + descent + 8
    for code in range(FIRST, LAST + 1):
        if code == DEGREE_SLOT:
            # A drawn ring: pixel fonts render the degree sign too small or as a blob.
            ring = [0x60, 0x90, 0x90, 0x60] if ascent >= 7 else [0x40, 0xa0, 0x40]
            glyphs.append((len(bitmap), len(ring), len(ring), 0, 0, len(ring) + 1))
            bitmap.extend(ring)
            continue
        advance, width, height, x_off, y_off, rows = render_glyph(font, chr(code), canvas_height)
        glyphs.append((len(bitmap), width, height, x_off, y_off, advance))
        bitmap.extend(rows)
    write(path, size, name, output, glyphs, bitmap, ascent, descent)


def write(path: Path, size: int, name: str, output: Path, glyphs: list, bitmap: list, ascent: int, descent: int):
    upper = name.upper()
    lines = [
        "// Generated by tools/make_font.py from " + path.name + f", size {size}. Do not edit.",
        "#pragma once",
        '#include "../zilloscope_gfx/font.h"',
        "",
        "namespace zilloscope {",
        "namespace fonts {",
        "",
        f"inline constexpr uint8_t {upper}_BITMAP[] = {{",
    ]
    for i in range(0, len(bitmap), 16):
        lines.append("    " + ", ".join(f"0x{b:02x}" for b in bitmap[i:i + 16]) + ",")
    lines += ["};", "", f"inline constexpr Glyph {upper}_GLYPHS[] = {{"]
    for code, glyph in zip(range(FIRST, LAST + 1), glyphs):
        offset, width, height, x_off, y_off, advance = glyph
        label = "degree" if code == DEGREE_SLOT else repr(chr(code))
        lines.append(f"    {{{offset}, {width}, {height}, {x_off}, {y_off}, {advance}}},  // {label}")
    lines += [
        "};",
        "",
        f'inline constexpr Font {upper} = {{"{name}", {FIRST}, {LAST}, {ascent}, {ascent + descent}, '
        f"{upper}_GLYPHS, {upper}_BITMAP}};",
        "",
        "}  // namespace fonts",
        "}  // namespace zilloscope",
        "",
    ]
    output.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    print(f"{output}: {LAST - FIRST + 1} glyphs, {len(bitmap)} bytes, ascent {ascent}, line {ascent + descent}")


if __name__ == "__main__":
    main()
