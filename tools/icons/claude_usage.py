"""Claude usage: a dial (an upper half disc) with a white needle and hub; a generic gauge, not Anthropic's logo, in
an orange close to Claude's own."""
import math

from kit import WHITE, Drawing, disc, rows, segment

SUBJECT = "claude_usage"
ORANGE = (255, 120, 40)


def _dial(cx: float, cy: float, r: float, size: int) -> frozenset:
    """The upper half of a disc, its flat side on the row above cy."""
    return frozenset((x, y) for x, y in disc(cx, cy, r, size) if y + 0.5 < cy)


def draw(size: int) -> Drawing:
    if size == 32:
        body = _dial(16, 24, 15.5, size)
        needle = segment(16, 23, 24.5, 13, 2.6, size) | disc(16, 22.5, 3.2, size)
        needle &= body
        # The dial's graduations: small notches along the arc, left as background
        ticks = set()
        for degrees in (150, 120, 90, 60, 30):
            a = math.radians(degrees)
            ticks |= disc(16 + 12.0 * math.cos(a), 24 - 12.0 * math.sin(a), 1.0, size)
        body -= frozenset(ticks) - needle
    elif size == 16:
        body = rows(["....########....",
                     "..############..",
                     ".##############.",
                     ".##############.",
                     "################",
                     "################",
                     "################",
                     "################"], y0=4)
        needle = rows(["..........#.....",
                       ".........#......",
                       "........#.......",
                       ".......##.......",
                       "......####......"], y0=7)
    else:
        body = rows(["..####..",
                     ".######.",
                     "########",
                     "########",
                     "########"], y0=2)
        needle = rows(["......",
                       ".....#",
                       "....#.",
                       "...##."], x0=0, y0=3)
    return Drawing(size, body - needle, ORANGE, symbols=((WHITE, needle),))
