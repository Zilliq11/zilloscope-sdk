"""3D print progress: a printer's frame (a gantry over its base), a white nozzle on the gantry and a white part on
the bed; a generic printer, not a brand's machine."""
from kit import WHITE, Drawing, rows, rounded_rect

SUBJECT = "print_progress"
BLUE = (0, 170, 255)


def _box(x0: int, y0: int, x1: int, y1: int) -> frozenset:
    return frozenset((x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1))


def draw(size: int) -> Drawing:
    if size == 32:
        frame = rounded_rect(1, 1, 30, 30, 3) - _box(5, 8, 26, 25)
        nozzle = _box(12, 8, 19, 11) | _box(13, 12, 18, 12) | _box(14, 13, 17, 13) | _box(15, 14, 16, 14)
        part = _box(9, 19, 22, 25)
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
