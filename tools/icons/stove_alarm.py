"""A stove's alarm: a flame, a white exclamation mark inside it; a generic flame, not a stove maker's logo."""
import math

from kit import WHITE, Drawing, disc, polygon, rows

SUBJECT = "stove_alarm"
FIRE = (255, 72, 0)  # between YouTube's red and Claude's orange: no other icon's


def _box(x0: int, y0: int, x1: int, y1: int, s: float = 1.0) -> frozenset:
    """The box from (x0, y0) to (x1, y1) included, laid out at 32 and scaled by s (symmetry kept)."""
    return frozenset((x, y) for y in range(math.floor(y0 * s), math.ceil((y1 + 1) * s))
                     for x in range(math.floor(x0 * s), math.ceil((x1 + 1) * s)))


def draw(size: int) -> Drawing:
    if size in (48, 32):  # laid out at 32 and scaled
        s = size / 32
        base = disc(16 * s, 21 * s, 10 * s, size)
        tongue = polygon([(6 * s, 21 * s), (9 * s, 9 * s), (13 * s, 14 * s), (17 * s, 1 * s), (21 * s, 11 * s),
                          (24 * s, 7 * s), (26 * s, 21 * s)], size)
        mark = _box(14, 11, 17, 21, s) | _box(14, 24, 17, 27, s)
        return Drawing(size, base | tongue, FIRE, symbols=((WHITE, mark),))
    if size == 16:
        body = rows([".........#......",
                     "........##......",
                     "........###.....",
                     ".......####.....",
                     "...#...#####....",
                     "...##.#######...",
                     "..############..",
                     "..#############.",
                     ".##############.",
                     ".##############.",
                     ".##############.",
                     ".##############.",
                     "..############..",
                     "...##########...",
                     ".....######....."])
        mark = rows(["........",
                     "........",
                     "........",
                     "........",
                     "........",
                     ".......##",
                     ".......##",
                     ".......##",
                     ".......##",
                     ".......##",
                     "........",
                     ".......##",
                     ".......##"])
        return Drawing(size, body, FIRE, symbols=((WHITE, mark),))
    body = rows(["....#...",
                 "...##...",
                 "...###..",
                 ".#.####.",
                 ".######.",
                 "########",
                 "########",
                 ".######."])
    mark = rows(["....#",
                 "....#",
                 "....#",
                 ".....",
                 "....#"], y0=3)
    return Drawing(size, body, FIRE, symbols=((WHITE, mark),))
