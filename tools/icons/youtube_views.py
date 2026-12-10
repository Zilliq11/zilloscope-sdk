"""YouTube views: a red rounded body, a white play triangle."""
from kit import WHITE, Drawing, rounded_rect, rows

SUBJECT = "youtube_views"
RED = (255, 0, 0)


def _triangle(x0: int, width: float, yc: float, half: float) -> frozenset:
    """A play triangle pointing right, from column x0, `half` rows above and below yc at its base."""
    out = set()
    for x in range(x0, x0 + int(width) + 1):
        h = half * (1 - (x - x0 + 0.5) / width)
        for y in range(int(yc - half) - 1, int(yc + half) + 2):
            if h > 0 and abs(y + 0.5 - yc) < h + 1e-9:
                out.add((x, y))
    return frozenset(out)


def draw(size: int) -> Drawing:
    if size == 48:
        body, play = rounded_rect(1, 9, 46, 30, 9), _triangle(18, 15.0, 24.0, 9.0)
    elif size == 32:
        body, play = rounded_rect(1, 6, 30, 20, 6), _triangle(12, 10.0, 16.0, 6.0)
    elif size == 16:
        body = rounded_rect(0, 2, 16, 11, 3)
        play = rows(["#...",
                     "##..",
                     "###.",
                     "####",
                     "###.",
                     "##..",
                     "#..."], x0=6, y0=4)
    else:
        body = rounded_rect(0, 1, 8, 6, 1)
        play = rows(["#.",
                     "##",
                     "##",
                     "#."], x0=3, y0=2)
    return Drawing(size, body - play, RED, symbols=((WHITE, play),))
