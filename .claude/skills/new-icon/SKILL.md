---
name: new-icon
description: Draw an icon of the tiles mode (an entity of Home Assistant shown with its icon: YouTube views, GitHub stars...) in the one style every icon shares — a module of tools/icons/ drawn with the shared kit (kit.py: one base colour, the derived shine and rim, the same light sweep, sparkle and hold), made at each project's size (Megazillo 48, the Zillominee 8; 32 and 16 drawn too, for other displays) into projects/<name>/assets/icons/, looked at on a preview sheet beside the other icons, checked by tests/icons/. Load it for "new icon", "draw an icon", "make the icon of <service>", "icon in three sizes", "animated GIF icon", "change an icon", or before checking an icon the user drew by hand.
---

# A new icon

The tiles mode (`plans/history/study-mode-tiles.md`, `plans/history/plan-mode-tiles.md`, out of git on the user's PC) shows a list
of Home Assistant entities, each with its icon: a small animated GIF. **Every icon looks like it belongs to the same
set**: that is what this skill and the kit are for. The style is not a suggestion: the kit enforces most of it, the
tests check the rest, and what neither can check (the drawing itself) is in section 2.

```
1 the subject ─► 2 draw the shapes by the rules ─► 3 make, preview beside the others ─► 4 check, test, commit
```

## 1. What an icon is

- **One subject, four sizes**: 48, 32, 16 and 8 (`SIZES` in `tools/icons/kit.py`). Only the sizes of the projects'
  tiles views become files (`PROJECT_SIZES`): `<subject>_48.gif` in `projects/megazillo/assets/icons/`,
  `<subject>_8.gif` in `projects/zillominee/assets/icons/`. The 32 and 16 are drawn and checked for the displays to
  come, without a file until one uses them: a new display adds its size to `PROJECT_SIZES` and runs `make_icons.py`. The subject says **what the value is**, in snake case English: `youtube_views`,
  `github_stars`, not `youtube` or `star`.
- **One module** draws them all: `tools/icons/<subject>.py`, with `SUBJECT` and `draw(size) -> kit.Drawing`. It
  only describes shapes and one colour; the kit does the colours, the motion and the file.
- The GIFs are in git (with their module). A display whose YAML has the tiles mode compiles in the icons it lists:
  changing one changes that display's fingerprint (recompile, then redeploy the card). A display without the tiles
  mode compiles none.

## 2. The style

### Shapes

- **One simple silhouette, the body**, that fills its square: at 48 and 32, at most 1 pixel of margin on its long side,
  centred by eye (a play triangle's weight is left of its box centre); at 16 and 8 it may touch the edges. Wide
  subjects stay wide (YouTube's body: 46 x 30 at 48, 30 x 20 at 32, 16 x 11 at 16, 8 x 6 at 8).
- **Symbols** go inside the body (YouTube's play triangle): drawn over it, never swept by the light. Thick enough to
  read: 3 pixels at least at 48, 2 at 32, 1 at 16 and 8. Not more than two symbol colours.
- **Each size is drawn for itself**, never a downscale. The 48 and the 32 may share one geometry, laid out at 32
  and scaled by `size / 32` (the models do), never an image resized. At 8, and at 16 when geometry leaves notches or
  single stray pixels, draw by hand with `kit.rows([...])` (one string per row, `#` a pixel). Test the 8: the
  silhouette must be recognisable alone, at a glance.
- **The rim** (`rim=True`, the body's outer pixels darkened) is for a bare silhouette at 48 and 32 only (the star); a body
  that carries symbols does without.
- No antialiasing, no half transparency, no gradient: the background is transparent, every other pixel opaque.

### Colour

- **One base colour per icon, saturated and bright**: the LEDs show dark colours badly. Its strongest channel near
  255 (YouTube red `(255, 0, 0)`, the star's gold `(255, 196, 0)`). The kit derives the rest: the sweep's band (the
  base halfway to white), its soft edges (a quarter of the way), the rim (the base at 75 %).
- **Symbols in white** as a rule; another colour only when the subject's own identity needs it.
- **Never black**: on the panels it is a LED off. Black is the transparent index of the GIF, nothing else.
- Use the brand's colour when there is one; otherwise a colour no other icon uses yet (look at the preview sheet).

### Motion

The kit's motion and nothing else, the same for every icon:

| Phase | What | Timing |
|---|---|---|
| sweep | a diagonal band of light (slope: x + y / 2) crosses the body from left to right | 60 ms a frame; band and step 6 / 4 / 2 / 1 pixels at 48 / 32 / 16 / 8 |
| sparkle (optional) | a small white cross grows and shrinks on the background, near a corner of the body (`sparkle=(x, y)`), 16 and more | 120 ms a frame |
| hold | the icon still | 2 s |

**Never**: a blinking icon, rotation, scaling, colour cycling, a moving body. The tiles mode animates the *value*
when it changes (`roll`, `flash`, `bounce`, `celebrate`): the icon stays calm so that those read.

### Brands

- **A generic symbol before a logo**: GitHub stars are a gold star, not GitHub's cat. A logo only when the service
  must be recognised (YouTube's play button), **redrawn by us** in this style.
- **Never copy** another icon set: LaMetric's gallery (the usual 8 x 8 icons of LED clocks) is "All Rights
  Reserved"; Material Design Icons and Simple Icons have their own licences. Look at them for ideas only.
- A logo is a trademark: say so to the user, who decides whether it goes into the public repository.

## 3. Make it, look at it

```bash
python3 tools/icons/make_icons.py <subject> --preview /tmp/<scratch>/icons.png   # writes its GIFs, previews every size
python3 tools/icons/make_icons.py --preview /tmp/<scratch>/all.png               # every icon, to compare
```

Pillow is needed: the system's Python may have it, ESPHome's always does (`tools/zstool/locate.py`,
`require_esphome_python`). **Open the preview** (the Read tool shows images): one row per size, every frame,
enlarged. Look at:

- each size alone: is the subject obvious, at 8 above all;
- the sheet of every icon: same weight, same margins, same sweep; the new one must not stand out;
- the first sweep frames: the band enters at once (no frames without it);
- stray pixels, notches, asymmetry: fix them by hand with `rows()` rather than by tuning radii.

Show the user the preview, and say what was redrawn by hand.

## 4. Check, test, commit

```bash
python3 tools/icons/make_icons.py --check        # the GIFs on disk are what the modules draw
python3 tools/run_tests.py                       # includes tests/icons/ (with ESPHome's Python)
```

`tests/icons/test_icons.py` checks every GIF of `projects/*/assets/icons/`: name and size per project, every
subject at every size, a loop that ends on a hold, few colours, no black, no half transparency; and that each
module draws its files. Commit the module and its GIFs together (message in English).

If `plans/history/study-mode-tiles.md` exists, add the icon to its examples (section 9): the entity, the format, the icon.

## 5. An icon the user drew

The user may draw an icon by hand (decision 2 of the study). Put the GIFs at their sizes and names; there is no
module. The tests still apply: if one fails, or if the drawing breaks a rule of section 2 that they cannot check
(a dark colour, a blinking body), tell the user what and why, and offer the fix; do not change their drawing
without asking.

## 6. The kit, in short (`tools/icons/kit.py`)

| Name | What |
|---|---|
| `Drawing(size, body, base, symbols=(), rim=False, sparkle=None)` | an icon at one size; `symbols`: `((colour, pixels), ...)` |
| `rows(pattern, x0=0, y0=0)` | pixels drawn by hand |
| `rounded_rect(x, y, w, h, r)` | a body with round corners (`r = 1`: the corner pixels removed) |
| `polygon(points, size)`, `star(cx, cy, outer, inner, size, points=5)` | shapes tested at pixel centres |
| `disc(cx, cy, r, size)`, `segment(x0, y0, x1, y1, width, size)` | a disc, a thick line (a needle, a stroke) |
| `WHITE`, `SWEEP`, `SPARKLE_ARM`, `SWEEP_MS`, `SPARKLE_MS`, `HOLD_MS` | the style's constants: change them only with the user, for every icon at once |

The models: `tools/icons/youtube_views.py` (a body with a symbol), `tools/icons/github_stars.py` (a bare silhouette
with a rim and a sparkle), `tools/icons/claude_usage.py` (a dial: geometry laid out at 32 for the 48 and the 32, notches
left as background, by hand at 16 and 8), `tools/icons/print_progress.py` (a hollow frame with symbols inside).
