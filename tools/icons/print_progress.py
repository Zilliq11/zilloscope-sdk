"""3D print progress: a printer's frame (a gantry over its base), a white nozzle on the gantry and a white part on
the bed; a generic printer, not a brand's machine."""
import math

from kit import WHITE, Drawing, rows, rounded_rect

SUBJECT = "print_progress"
BLUE = (0, 170, 255)


def _box(x0: int, y0: int, x1: int, y1: int, s: float = 1.0) -> frozenset:
    """The box from (x0, y0) to (x1, y1) included, laid out at 32 and scaled by s (symmetry kept)."""
    return frozenset((x, y) for y in range(math.floor(y0 * s), math.ceil((y1 + 1) * s))
                     for x in range(math.floor(x0 * s), math.ceil((x1 + 1) * s)))


def draw(size: int) -> Drawing:
    if size in (48, 32):  # laid out at 32 and scaled
        s = size / 32
        frame = rounded_rect(1, 1, size - 2, size - 2, round(3 * s)) - _box(5, 8, 26, 25, s)
        nozzle = (_box(12, 8, 19, 11, s) | _box(13, 12, 18, 12, s) | _box(14, 13, 17, 13, s)
                  | _box(15, 14, 16, 14, s))
        part = _box(9, 19, 22, 25, s)
        return Drawing(size, frame, BLUE, symbols=((WHITE, nozzle | part),))
    if size == 16:
        frame = rows([".##############.",
                      ".##############.",
                      ".##..........##.",
                      ".##..........##.",
                      ".##..........##.",
                      ".##..........##.",
                      ".##..........##.",
                      ".##..........##.",
                      ".##..........##.",
                      ".##..........##.",
                      ".##############.",
                      ".##############."], y0=2)
        symbols = rows(["......####......",
                        ".......##.......",
                        "................",
                        "................",
                        ".....######.....",
                        ".....######.....",
                        ".....######....."], y0=4)
        return Drawing(size, frame, BLUE, symbols=((WHITE, symbols),))
    frame = rows(["########",
                  "#......#",
                  "#......#",
                  "#......#",
                  "#......#",
                  "########"], y0=1)
    symbols = rows(["...##...",
                    "........",
                    "..####..",
                    "..####.."], y0=2)
    return Drawing(size, frame, BLUE, symbols=((WHITE, symbols),))
