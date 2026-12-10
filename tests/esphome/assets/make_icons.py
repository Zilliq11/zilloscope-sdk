"""Makes the test project's icons (tests/esphome/assets/icons/), named by the testbed's effects icon_gif and icon_png:

- test_blink_16.gif: two frames of 300 and 700 ms, 4 colours, transparent corners (the 4-bit arrays);
- test_square_16.png: one frame of 20 colours, a transparent border (the 8-bit arrays).

    ~/esphome/venv/bin/python tests/esphome/assets/make_icons.py
"""
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent / "icons"


def blink():
    frames = []
    for body, dot in (((0, 200, 80), (255, 255, 255)), ((0, 90, 255), (255, 220, 0))):
        image = Image.new("P", (16, 16), 0)
        image.putpalette([0, 0, 0, *body, *dot, 255, 0, 0])
        for y in range(16):
            for x in range(16):
                corner = min(x, 15 - x) + min(y, 15 - y) < 3
                if not corner:
                    image.putpixel((x, y), 1)
        for x, y in ((7, 7), (8, 7), (7, 8), (8, 8)):
            image.putpixel((x, y), 2)
        image.putpixel((2, 13), 3)
        image.info["transparency"] = 0
        frames.append(image)
    frames[0].save(HERE / "test_blink_16.gif", save_all=True, append_images=frames[1:], duration=[300, 700], loop=0,
                   transparency=0, disposal=2, optimize=False)


def square():
    image = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
    for y in range(1, 15):
        for x in range(1, 15):
            k = (x - 1) // 3 + 5 * ((y - 1) // 4)  # 5 x 4 blocks: 20 colours
            image.putpixel((x, y), (40 + 10 * k, 255 - 12 * k, 60 + 9 * k, 255))
    image.save(HERE / "test_square_16.png")


if __name__ == "__main__":
    HERE.mkdir(parents=True, exist_ok=True)
    blink()
    square()
    print(f"{HERE}: test_blink_16.gif, test_square_16.png")
