"""GitHub stars: a gold star, not GitHub's logo (readable at 8 pixels, nobody's trademark)."""
from kit import Drawing, rows, star

SUBJECT = "github_stars"
GOLD = (255, 196, 0)


def draw(size: int) -> Drawing:
    if size == 48:
        return Drawing(size, star(24.0, 25.5, 23.25, 9.45, size), GOLD, rim=True, sparkle=(40, 6))
    if size == 32:
        return Drawing(size, star(16.0, 17.0, 15.5, 6.3, size), GOLD, rim=True, sparkle=(27, 4))
    if size == 16:
        return Drawing(size, star(8.0, 8.6, 7.8, 3.2, size), GOLD, sparkle=(14, 1))
    return Drawing(size, rows(["...##...",
                               "...##...",
                               "########",
                               ".######.",
                               "..####..",
                               ".######.",
                               ".##..##.",
                               "##....##"]), GOLD)
