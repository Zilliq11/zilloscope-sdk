# Fonts

Fonts shared by the displays. The TTF fonts are **not** under the repository's MIT license: each keeps its own, its
C++ conversion by `tools/make_font.py` included (`components/zilloscope_fonts/font_*.h`). `tiny-3x5.txt` was drawn for
the repository and is under its MIT license.

| File | Font | Author | License | Generated header |
|---|---|---|---|---|
| `PressStart2P-Regular.ttf` | Press Start 2P 2.14 | © 2012 Cody "CodeMan38" Boisclair, reserved name "Press Start 2P" | SIL Open Font License 1.1: `OFL-PressStart2P.txt` | `font_press_start_8.h` |
| `8-bit-hud.ttf` | 8-bit HUD 1.0 | © 2018 lSPl, made with FontStruct ([the font's page](https://fontstruct.com/fontstructions/show/1558832/8-bit-hud)) | SIL Open Font License 1.1: `OFL-8-bit-HUD.txt` | `font_hud_5.h` |
| `tiny-3x5.txt` | tiny 3 x 5 (capitals, digits, signs; a lowercase letter drawn as its capital) | drawn for this repository (2026-12-13) | the repository's MIT license | `font_tiny_5.h` |
| `pixelmix.ttf` | pixelmix | © 2012 Andrew Tyler ([andrewtyler.net](http://www.andrewtyler.net)) | Creative Commons BY-NC-ND 3.0 US (non-commercial): `LICENSE-pixelmix.txt`, see below | `font_pixelmix_8.h` |

The authors and the licenses are those of the name table of each TTF file.

## pixelmix

pixelmix, © 2012 Andrew Tyler ([andrewtyler.net](http://www.andrewtyler.net)), is under the
[Creative Commons Attribution-NonCommercial-NoDerivs 3.0 United States](https://creativecommons.org/licenses/by-nc-nd/3.0/us/)
license (CC BY-NC-ND 3.0 US), according to the file's name table. Notice: `LICENSE-pixelmix.txt`.

- `pixelmix.ttf` is the original file, **unmodified**.
- `components/zilloscope_fonts/font_pixelmix_8.h` is its **format conversion** for the microcontroller (glyphs
  rendered at 8 px, one bit per dot, by `tools/make_font.py`): section 3 of the license allows "modifications that are
  technically necessary to exercise the rights in other media and formats". Neither the glyph drawings nor the font's
  name are changed.
- **Non-commercial use only.** For a commercial use (for example a display sold with this firmware), you need the
  author's commercial license, or another font: `fonts::PIXELMIX_8` is only used by Megazillo's screens
  (`projects/megazillo/esphome/components/megazillo_screens/`: clock, notification, weather, OTA, offline).
