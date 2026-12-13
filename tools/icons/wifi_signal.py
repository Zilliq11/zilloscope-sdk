"""Wi-Fi signal: three arcs over a dot, the usual signal symbol, in a bright green. The 48 is the icon first made by
hand on Megazillo's storage (2026-12-10), measured back into geometry: laid out at 48, scaled for the 32, by hand at
16 and 8."""
import math

from kit import Drawing, disc, rows

SUBJECT = "wifi_signal"
GREEN = (40, 255, 120)

# At 48: the arcs' common centre, their (inner, outer) radii, the half angle of each arc from the vertical, and the
# dot's radius. The arcs are cut along their radii (pointed ends), not rounded.
CENTRE = (24.0, 40.5)
RINGS = ((29.5, 34.5), (19.5, 25.0), (9.5, 14.75))
HALF_ANGLE = 44.5
DOT = 4.5


def _ring(cx: float, cy: float, inner: float, outer: float, half_angle: float, size: int) -> frozenset:
    """The pixels of an annulus whose centre is within half_angle degrees of straight up."""
    out = set()
    for y in range(size):
        for x in range(size):
            dx, dy = x + 0.5 - cx, y + 0.5 - cy
            if inner <= math.hypot(dx, dy) <= outer and abs(math.degrees(math.atan2(dx, -dy))) <= half_angle:
                out.add((x, y))
    return frozenset(out)


def draw(size: int) -> Drawing:
    if size in (48, 32):  # geometry, laid out at 48 and scaled
        s = size / 48
        cx, cy = CENTRE[0] * s, CENTRE[1] * s
        body = disc(cx, cy, DOT * s, size)
        for inner, outer in RINGS:
            body |= _ring(cx, cy, inner * s, outer * s, HALF_ANGLE, size)
        sparkle = (41, 6) if size == 48 else (27, 4)
        return Drawing(size, body, GREEN, rim=True, sparkle=sparkle)
    if size == 16:
        body = rows([".....######.....",
                     "..############..",
                     ".###........###.",
                     "##............##",
                     "................",
                     ".....######.....",
                     "...##########...",
                     "..##........##..",
                     "................",
                     "......####......",
                     ".....######.....",
                     "....##....##....",
                     "................",
                     ".......##.......",
                     "......####......",
                     ".......##......."])
        return Drawing(size, body, GREEN, sparkle=(14, 6))
    body = rows([".######.",
                 "#......#",
                 "..####..",
                 ".#....#.",
                 "........",
                 "...##...",
                 "...##..."], y0=1)
    return Drawing(size, body, GREEN)
