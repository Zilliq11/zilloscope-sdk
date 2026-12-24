#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "demo_home.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../zilloscope_gfx/raster.h"
#include "cycles.h"

namespace megazillo {
namespace demo {

using namespace zilloscope;

namespace {

constexpr Rgb kWhite{255, 255, 255};
constexpr int kNameLetters = int(sizeof(kName)) - 1;

// ======================= copper bars, stars, water =======================

// The colour of a row of a copper bar of `high` rows: light in its middle, almost white.
Rgb copper_row(Rgb color, int row, int high) {
  const float light = wave((float(row) + 0.5f) * 128 / float(high));
  return pen::mixed(pen::scaled(color, light), kWhite, std::max(0.0f, light - 0.75f) * 2.4f);
}

// Stars that go to the left in three depths; `hidden`, if any, tells the rows that hide them.
void draw_stars(Pen &pen, float run, int count, const bool *hidden = nullptr) {
  for (int i = 0; i < count; i++) {
    const uint32_t hash = hash32(uint32_t(i), 5);
    const int depth = 1 + i % 3, y = int((hash >> 12) % uint32_t(kHeight));
    const float x = fx::wrapf(float(hash % 1920) / 10 - run * 0.35f * float(depth), kWidth);
    if (hidden == nullptr || !hidden[y])
      pen.put(int(x), y, pen::scaled(kStar, float(depth) / 3));
  }
}

// Under the row `top`, what is above it upside down, in moving water.
void draw_water(Pen &pen, int top, float t, Rgb tint, float clear) {
  for (int y = top; y < kHeight; y++) {
    const float deep = float(y - top);
    const int shift = pen::round(wave(t * 5 + deep * 34) * (0.6f + deep * 0.14f));
    const int from = std::clamp(top - 1 - pen::round(deep * 1.8f + wave(t * 3 + deep * 20)), 0, top - 1);
    const int part = pen::round(clear * (1 - deep / 40) * 256);
    const int red = tint.r * (256 - part), green = tint.g * (256 - part), blue = tint.b * (256 - part);
    const uint8_t *source = pen.row(from);
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3) {
      const uint8_t *c = source + std::clamp(x + shift, 0, kWidth - 1) * 3;
      q[0] = uint8_t((red + c[0] * part) >> 8);
      q[1] = uint8_t((green + c[1] * part) >> 8);
      q[2] = uint8_t((blue + c[2] * part) >> 8);
    }
  }
  pen.veil(0, top, kWidth, 1, kWhite, 64);
}

// ======================= words =======================

// The words along the display, `lead` steps after they came in from the right: `tenths` of a pixel a step. rise(x)
// lifts the letter that is at x. They follow each other without an end, and go on where they were the last time.
template<typename Rise>
void draw_words(Pen &pen, const Moment &now, int lead, int tenths, const Size &size, int y, const Shade &shade,
                const Rise &rise) {
  const int cell = size.w + 2, count = int(now.words.size());
  const int64_t gone = int64_t(now.past + uint64_t(now.step + lead)) * tenths - kWidth * 10;
  // The place of the left of the display along the words, in tenths of a pixel.
  const int at = gone < 0 ? int(gone) : int(gone % (int64_t(count) * cell * 10));
  Rgb rows[Size::kMostHigh];
  for (int j = 0; j < size.h; j++)
    rows[j] = pen::mixed(shade.from, shade.to, float(j) / float(size.h));
  for (int i = std::max(0, at / (cell * 10) - 1);; i++) {
    const float x = float(i * cell * 10 - at) / 10;
    if (x > float(kWidth))
      break;
    const int letter = letter_of(now.words[size_t(i % count)]);
    if (letter >= 0)
      draw_letter(pen, letter, size, pen::round(x), pen::round(float(y) + rise(x)),
                  [&rows](int, int j) { return rows[j]; }, kScrollerEdge);
  }
}

// The name in chrome, a light passing over it; rise(i) lifts its letter i.
template<typename Rise> void draw_logo(Pen &pen, int y, const Size &size, int t, const Rise &rise) {
  Rgb rows[Size::kMostHigh];
  for (int j = 0; j < size.h; j++) {
    const float down = float(j) / float(size.h) * 2;
    rows[j] = down < 1 ? pen::mixed(kChromeSky.from, kChromeSky.to, down)
                       : pen::mixed(kChromeGround.from, kChromeGround.to, down - 1);
  }
  const int left = (kWidth + 1 - kNameLetters * (size.w + 1)) / 2, shine = t * 3 % 420 - 40;
  for (int i = 0; i < kNameLetters; i++)
    draw_letter(pen, letter_of(kName[i]), size, left + i * (size.w + 1), pen::round(float(y) + rise(i)),
                [&rows, shine](int x, int j) {
                  const int off = std::abs(x * 2 + j - shine * 2);  // slanted, in halves of a pixel
                  return off < 12 ? pen::mixed(rows[j], kWhite, 1 - float(off) / 12) : rows[j];
                },
                kLogoEdge);
}

// ======================= solids =======================

struct Solid {
  float size;
  int corners, faces, sides;  // sides: of each face
  Point corner[12];
  uint8_t face[20][4];
};
constexpr float kGolden = 1.618f;
constexpr Solid kSolids[3] = {
    // A gem: two pyramids
    {1.15f, 6, 8, 3,
     {{0, -1.5f, 0}, {0, 1.5f, 0}, {1, 0, 0}, {0, 0, 1}, {-1, 0, 0}, {0, 0, -1}},
     {{0, 2, 3}, {0, 3, 4}, {0, 4, 5}, {0, 5, 2}, {1, 3, 2}, {1, 4, 3}, {1, 5, 4}, {1, 2, 5}}},
    // A cube
    {0.92f, 8, 6, 4,
     {{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1}, {-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}},
     {{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 1, 5, 4}, {2, 3, 7, 6}, {1, 2, 6, 5}, {0, 4, 7, 3}}},
    // Twenty triangles
    {0.82f, 12, 20, 3,
     {{-1, kGolden, 0}, {1, kGolden, 0}, {-1, -kGolden, 0}, {1, -kGolden, 0}, {0, -1, kGolden}, {0, 1, kGolden},
      {0, -1, -kGolden}, {0, 1, -kGolden}, {kGolden, 0, -1}, {kGolden, 0, 1}, {-kGolden, 0, -1}, {-kGolden, 0, 1}},
     {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6},
      {7, 1, 8}, {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7},
      {9, 8, 1}}},
};
constexpr Point kLight{-0.5f, -0.62f, 0.6f};

// A solid of `radius` pixels about (x, y), its faces in two colours; as glass, its back shows through its front.
void draw_solid(Pen &pen, const Solid &solid, float x, float y, float radius, const Turn &turn, Rgb even, Rgb odd,
                bool glass) {
  Point space[12];
  Corner flat[12];
  const float scale = radius * solid.size * 0.62f;
  for (int i = 0; i < solid.corners; i++) {
    space[i] = turn(solid.corner[i]);
    const float near = 5 / (5 - space[i].z * 0.6f) * scale;
    flat[i] = {pen::round((x + space[i].x * near) * 256), pen::round((y + space[i].y * near) * 256)};
  }
  for (const bool back : {true, false}) {
    if (back && !glass)
      continue;
    for (int f = 0; f < solid.faces; f++) {
      const uint8_t *face = solid.face[f];
      const Point &a = space[face[0]], &b = space[face[1]], &c = space[face[2]];
      const float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
      const Point n{uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx};
      // Outwards: away from the middle of the solid
      const float length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
      const float out = n.x * a.x + n.y * a.y + n.z * a.z < 0 ? -1 / length : 1 / length;
      if ((n.z * out < 0) != back)
        continue;
      const float light = std::max(0.0f, (n.x * kLight.x + n.y * kLight.y + n.z * kLight.z) * out);
      const Rgb color = pen::mixed(pen::scaled(f & 1 ? odd : even, 0.22f + 0.85f * light), kWhite,
                                   std::max(0.0f, light - 0.85f) * 3);
      Corner corners[4] = {};
      for (int i = 0; i < solid.sides; i++)
        corners[i] = flat[face[i]];
      if (!glass) {
        rows_of_polygon(corners, solid.sides, [&](int row, int left, int right) { pen.span(left, right, row, color); });
        continue;
      }
      const Rgb through = back ? pen::scaled(color, 0.8f) : color;
      const int part = back ? 128 : f & 1 ? 192 : 108;
      rows_of_polygon(corners, solid.sides, [&](int row, int left, int right) {
        uint8_t *q = pen.row(row) + left * 3;
        for (int i = left; i <= right; i++, q += 3)
          Pen::blend(q, through, part);
      });
    }
  }
}

// ======================= the ball =======================

// How far the light of the ball goes, in 128 levels, and the squares: a turn is 256.
constexpr float kDarkest = -0.75f, kLightRange = 1.77f;

// ======================= the beads =======================

constexpr int kBeads = HomeStyle::kBeads, kShapeSteps = 100;

// Where a bead is in a shape: a double helix, a flag, two rings, a ball.
Point bead_at(int shape, int i, float t) {
  switch (shape & 3) {
    case 0: {
      const float a = float(i * 8 + (i & 1) * 128);
      return {(float(i) / kBeads - 0.5f) * 168, 19 * wave(a), 19 * cosine(a)};
    }
    case 1:
      return {(float(i % 16) - 7.5f) * 10.5f, 10 * wave(float(i % 16 * 16) + t * 5) + 3, (float(i >> 4) - 1.5f) * 13};
    case 2: {
      const float a = float(i % 32 * 8);
      return i < 32 ? Point{30 * cosine(a) - 15, 22 * wave(a), 0} : Point{30 * cosine(a) + 15, 0, 22 * wave(a)};
    }
    default: {
      const float z = 1 - 2 * (float(i) + 0.5f) / kBeads, r = std::sqrt(1 - z * z), a = float(i) * 98.9f;
      return {42 * r * cosine(a), 25 * z, 25 * r * wave(a)};
    }
  }
}

// The light of a bead by the squared distance from its brightest point, in 64ths of its squared radius: 256ths.
struct Falls {
  uint16_t at[256];
};
constexpr Falls make_falls() {
  Falls falls{};
  for (int i = 0; i < 256; i++) {
    const float light = 1.15f - float(i) / 128;
    falls.at[i] = uint16_t((light < 0.18f ? 0.18f : light > 1.1f ? 1.1f : light) * 256);
  }
  return falls;
}
constexpr Falls kFalls = make_falls();
constexpr int kGlint = 6;  // under it, the light is on the bead

// A shining bead, lit from the upper left. No division per pixel: the inverse of its squared radius, in fixed point.
void draw_bead(Pen &pen, float x, float y, float r, Rgb color, float strength) {
  const int radius = pen::round(r * 16);
  const int inverse = (64 << 20) / (radius * radius);
  const int light_x = pen::round((x - r * 0.35f) * 16), light_y = pen::round((y - r * 0.4f) * 16);
  const int red = int(color.r * strength), green = int(color.g * strength), blue = int(color.b * strength);
  const Rgb glint = pen::mixed(pen::scaled(color, strength), kWhite, 0.85f);
  Pen::rows_of_disc(x, y, r, [&](int row, int left, int right) {
    const int dy = row * 16 - light_y;
    int dx = left * 16 - light_x, square = dx * dx + dy * dy;
    uint8_t *q = pen.row(row) + left * 3;
    for (int i = left; i <= right; i++, q += 3) {
      const int away = square * inverse >> 20;
      if (away < kGlint) {
        Pen::write(q, glint);
      } else {
        const int light = kFalls.at[std::min(away, 255)];
        q[0] = uint8_t(std::min(255, red * light >> 8));
        q[1] = uint8_t(std::min(255, green * light >> 8));
        q[2] = uint8_t(std::min(255, blue * light >> 8));
      }
      square += 32 * dx + 256;
      dx += 16;
    }
  });
}

}  // namespace

// ======================= the tables =======================

HomeStyle::HomeStyle() : distances_(size_t(kFarRows * kFarColumns)) {
  static_assert(sizeof(HomeStyle) < 16384, "too large for the internal memory");
}

int HomeStyle::pieces(int chapter) const {
  return chapter == ROTOZOOM ? kTile : chapter == BALL ? kBallSide : chapter == CIRCLES ? kFarRows : 0;
}

void HomeStyle::make(int chapter, int piece) {
  if (chapter == ROTOZOOM)
    make_tiles_(piece);
  else if (chapter == BALL)
    make_ball_(piece);
  else if (chapter == CIRCLES)
    make_distances_(piece);
}

// A tile is 32 x 32, with a light edge and a dark one, and a sign of 24 x 24 on it. The numbers of its colours: 0 and 1
// the sign on a light tile and on a dark one, then for each of the two its ground, its light edge, its dark edge.
void HomeStyle::make_tiles_(int row) {
  constexpr int kSign = 24;
  const int down = row & 31, b = row >> 5;
  for (int x = 0; x < kTile; x++) {
    const int across = x & 31, a = x >> 5;
    const bool light = (a + b) & 1;
    bool sign = false;
    if (across >= 4 && down >= 4 && across < 28 && down < 28) {
      const int letter = letter_of(kTiles[a + b * 2]);
      sign = letter >= 0 &&
             fine_letter(letter).rows[(down - 4) * kFine / kSign] >> (kFine - 1 - (across - 4) * kFine / kSign) & 1;
    }
    const int edge = across == 0 || down == 0 ? 1 : across == 31 || down == 31 ? 2 : 0;
    near_.tiles[row * kTile + x] = uint8_t(sign ? (light ? 0 : 1) : (light ? 2 : 5) + edge);
  }
}

void HomeStyle::make_ball_(int row) {
  Ball &ball = near_.ball;
  // The axis leans by 12 of the 256 parts of a turn; the bands of squares are 16 high.
  const float lean_x = cosine(12), lean_y = wave(12), b = float(row - kRadius) / kRadius;
  int half = 0;
  while (half < kRadius && (half + 1) * (half + 1) + (row - kRadius) * (row - kRadius) <= kRadius * kRadius)
    half++;
  ball.half[row] = uint8_t(half);
  for (int i = 0; i < kBallSide; i++) {
    const float a = float(i - kRadius) / kRadius, z = std::sqrt(std::max(0.0f, 1 - a * a - b * b));
    const float x = a * lean_x + b * lean_y, y = b * lean_x - a * lean_y;
    int band = 0;
    while (band < 7 && y >= fx::isin(-48 + band * 16))
      band++;
    const float light = (z * 0.7f - a * 0.45f - b * 0.55f - kDarkest) / kLightRange;
    ball.round[row][i] = int8_t(std::clamp(pen::round(fx::angle_of(z, x) * 2), -128, 127));
    ball.light[row][i] = uint8_t(std::clamp(pen::round(light * 127), 0, 127) | (band & 1) << 7);
  }
}

constexpr float kRing = 256.0f / 7;  // a ring of `circles` is 7 pixels wide

void HomeStyle::make_distances_(int row) {
  uint16_t *q = &distances_[size_t(row * kFarColumns)];
  for (int x = 0; x < kFarColumns; x++)
    q[x] = uint16_t(std::sqrt(float(x * x + row * row)) * kRing);
}

// ======================= the chapters =======================

void HomeStyle::draw(Pen &pen, const Moment &moment) {
  prepare(moment.chapter);
  switch (moment.chapter) {
    case COPPER: return copper_(pen, moment);
    case SCROLLER: return scroller_(pen, moment);
    case ROTOZOOM: return rotozoom_(pen, moment);
    case SOLIDS: return solids_(pen, moment);
    case BALL: return ball_(pen, moment);
    case BEADS: return beads_(pen, moment);
    case TWISTER: return twister_(pen, moment);
    default: return circles_(pen, moment);
  }
}

// Copper bars that go up and down behind a logo and before it, over stars, and the words underneath. A colour a row:
// each row is written once.
void HomeStyle::copper_(Pen &pen, const Moment &now) const {
  constexpr int kBars = 6, kBar = 8;
  static constexpr Size kLogo(20, 27), kWordsSize(9, 9);
  const float t = float(now.step);
  Rgb rows[kHeight];
  bool bar[kHeight] = {};
  for (int y = 0; y < kHeight; y++)
    rows[y] = pen::mixed(kCopperSky.from, kCopperSky.to, float(y) / kHeight);
  int top[kBars];
  Rgb color[kBars];
  bool front[kBars];
  for (int i = 0; i < kBars; i++) {
    const float a = t * 2.1f + float(i * 13);
    top[i] = pen::round(27 + 25 * wave(a));
    front[i] = i % 3 == 0 && cosine(a) >= 0;
    color[i] = hue(float(i) / kBars + drift(now.look, 13), 0.8f);
    for (int j = 0; j < kBar && !front[i]; j++) {
      rows[top[i] + j] = copper_row(pen::scaled(color[i], 0.72f), j, kBar);
      bar[top[i] + j] = true;
    }
  }
  for (int y = 0; y < kHeight; y++)
    pen.span(0, kWidth - 1, y, rows[y]);
  draw_stars(pen, t, 70, bar);
  draw_logo(pen, 15, kLogo, now.step, [t](int i) { return 3 * wave(t * 4 + float(i * 16)); });
  for (int i = 0; i < kBars; i++)
    for (int j = 0; j < kBar && front[i]; j++)
      pen.span(0, kWidth - 1, top[i] + j, copper_row(color[i], j, kBar));
  draw_words(pen, now, 60, 16, kWordsSize, 53, kFire, [](float) { return 0.0f; });
}

// The words in large letters that wave, over a sunset that the water mirrors with them.
void HomeStyle::scroller_(Pen &pen, const Moment &now) const {
  constexpr int kShore = 46;
  static constexpr Size kLarge(22, 22);
  const float t = float(now.step);
  fill_shade(pen, kSunsetSky, 0, kShore);
  draw_stars(pen, t * 0.4f, 40);
  Pen::rows_of_disc(150, 40, 17, [&](int y, int left, int right) {
    if (y < kShore && (y < 32 || (y - 23) % 5 != 0))
      pen.span(left, right, y, pen::mixed(kSunsetSun.from, kSunsetSun.to, float(y - 23) / 23));
  });
  int hills[kWidth];
  for (int x = 0; x < kWidth; x++)
    hills[x] = pen::ceil(40 - 5 * std::fabs(wave(float(x) * 1.7f + 30)) - 3 * std::fabs(wave(float(x) * 4.1f)));
  for (int y = 32; y < kShore; y++) {
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3)
      if (y >= hills[x])
        Pen::write(q, kSunsetHills);
  }
  draw_words(pen, now, 70, 26, kLarge, 11, now.look & 1 ? kSea : kFire,
             [t](float x) { return 9 * wave(x * 1.25f + t * 4); });
  draw_water(pen, kShore, t, kSunsetWater, 0.75f);
}

// Four tiles that turn and zoom: along a row of the display the texture is read along a slanted line, by a step that
// never changes, in 65536ths of a pixel.
void HomeStyle::rotozoom_(Pen &pen, const Moment &now) {
  const float t = float(now.step);
  const float turn = 90 * wave(t * 0.55f) + t * 0.5f, zoom = 1.05f + 0.75f * wave(t * 1.3f + 20);
  const int dx = pen::round(cosine(turn) * zoom * 65536), dy = pen::round(wave(turn) * zoom * 65536);
  const int x0 = pen::round((t * 0.8f + 40 * wave(t * 0.8f)) * 65536);
  const int y0 = pen::round(40 * wave(t * 0.6f + 50) * 65536);

  // The eight colours of the tiles, darker and darker towards the edges of the display.
  const Shade &ink = kTileInks[now.look % 3];
  const Rgb colors[8] = {ink.to,
                         kTileMark,
                         ink.from,
                         pen::scaled(ink.from, 1.25f),
                         pen::scaled(ink.from, 0.7f),
                         ink.to,
                         pen::scaled(ink.to, 1.25f),
                         pen::scaled(ink.to, 0.7f)};
  uint32_t(&tones)[kLevels * 8] = work_.tones;
  for (int level = 0; level < kLevels; level++) {
    const int light = 256 - level * 113 / (kLevels - 1);  // 0.44 less in the corners
    for (int i = 0; i < 8; i++)
      tones[level * 8 + i] = word(Rgb(uint8_t(colors[i].r * light >> 8), uint8_t(colors[i].g * light >> 8),
                                      uint8_t(colors[i].b * light >> 8)));
  }
  // The level of a pixel is the sum of its column's and its row's, in 32nds of its place in the table.
  uint16_t dark[kWidth];
  for (int x = 0; x < kWidth; x++)
    dark[x] = uint16_t((x - 96) * (x - 96) * (kLevels * 128 - 1) / 9216);
  const uint8_t *tiles = near_.tiles;
  for (int y = 0; y < kHeight; y++) {
    const int down = y - 32;
    const uint32_t row = uint32_t(down * down * (kLevels * 128 - 1) / 1024);
    uint32_t u = uint32_t(x0) - uint32_t(96 * dx) - uint32_t(down * dy);
    uint32_t v = uint32_t(y0) - uint32_t(96 * dy) + uint32_t(down * dx);
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3) {
      write(q, tones[((dark[x] + row) >> 5 & ~7u) | tiles[(v >> 10 & 63 * 64) | (u >> 16 & 63)]]);
      u += uint32_t(dx);
      v += uint32_t(dy);
    }
  }
}

// Three solids that turn above the water, the one in the middle of glass.
void HomeStyle::solids_(Pen &pen, const Moment &now) const {
  constexpr int kShore = 50;
  constexpr struct {
    int x, hue;
  } kPlaces[3] = {{36, 62}, {96, 2}, {156, 33}};
  const float t = float(now.step);
  fill_shade(pen, kSolidsSky, 0, kShore);
  for (int i = 0; i < 5; i++) {
    const Rgb color = pen::scaled(hue(0.55f + float(i) * 0.05f + drift(now.look, 20), 0.8f), 0.5f);
    for (int j = 0; j < 4; j++)
      pen.span(0, kWidth - 1, 6 + i * 9 + j, copper_row(color, j, 4));
  }
  for (int i = 0; i < 3; i++) {
    const bool glass = i == 1;
    const float h = float(kPlaces[i].hue) / 100 + drift(now.look, 17);
    const float above = 60 * (1 - ease((t - 6 - float(i * 9)) / 26));  // they come down one after the other
    draw_solid(pen, kSolids[(i + now.look) % 3], float(kPlaces[i].x) + 4 * wave(t * 1.7f + float(i * 60)),
               25 + 3 * wave(t * 3 + float(i * 80)) - above, glass ? 27 : 23,
               Turn(t * 1.6f + float(i * 40), t * 1.1f + float(i * 70), t * 0.7f),
               glass ? kGlass : hue(h + 0.12f, 0.6f), hue(h, 0.75f), glass);
  }
  draw_water(pen, kShore, t, kSolidsWater, 0.7f);
}

// The ball, red and white in its time, that turns and bounces in a room of lines. It is a picture made in advance,
// moved by whole pixels: how far round each of its pixels is, to which its turn is added.
void HomeStyle::ball_(Pen &pen, const Moment &now) {
  constexpr int kFloor = 52;
  const float t = float(now.step);
  const Room &room = kRooms[now.look % 3];
  fill_shade(pen, {pen::scaled(room.wall, 0.8f), room.wall}, 0, kFloor);
  pen.rect(0, kFloor, kWidth, kHeight - kFloor, pen::scaled(room.wall, 1.15f));
  for (int y = 3; y < kFloor; y += 12)
    pen.span(0, kWidth - 1, y, room.lines);
  for (const int y : {52, 55, 60})
    pen.span(0, kWidth - 1, y, room.lines);
  for (int y = 0; y < kFloor; y++) {
    uint8_t *row = pen.row(y);
    for (int x = 0; x <= kWidth; x += 12)
      Pen::write(row + std::min(kWidth - 1, x) * 3, room.lines);
  }
  for (int k = -16; k <= 16; k++)
    for_line(96 + k * 12, kFloor, 96 + k * 24, kHeight, [&](int x, int y) { pen.put(x, y, room.lines); });

  constexpr float kWay = 140;  // from a side to the other
  const float gone = fx::wrapf(t * 0.95f + float(now.look * 60 % 280), 2 * kWay), way = std::min(gone, 2 * kWay - gone);
  const int cx = pen::round(26 + way), cy = pen::round(35 - 24 * std::fabs(wave(t * 2.4f)));
  Pen::rows_of_disc(float(cx + 12), float(cy + 5), kRadius, [&](int y, int left, int right) {
    uint8_t *q = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, q += 3)
      Pen::blend(q, kBallShadow, 115);
  });

  uint32_t(&tones)[2][128] = work_.ball_tones;  // white, then the colour
  const Rgb inks[2] = {kBallWhite, hue(0.5f + drift(now.look, 27), 0.85f)};
  for (int i = 0; i < 128; i++) {
    const float light = float(i) / 127 * kLightRange + kDarkest;
    const float shade = std::clamp(0.25f + 0.85f * light, 0.2f, 1.1f);
    const float glint = std::clamp((light - 0.9f) * 9, 0.0f, 1.0f);
    for (int ink = 0; ink < 2; ink++)
      tones[ink][i] = word(pen::mixed(pen::scaled(inks[ink], shade), kWhite, glint));
  }
  const int spin = pen::round(way * 1.6f * 2);  // in 512ths of a turn; a square is 64 of them wide
  const Ball &ball = near_.ball;
  for (int row = std::max(0, kRadius - cy); row < std::min(kBallSide, kRadius - cy + kHeight); row++) {
    const int half = ball.half[row], first = std::max(kRadius - half, kRadius - cx);
    const int last = std::min(kRadius + half, kRadius - cx + kWidth - 1);
    const int8_t *round = ball.round[row];
    const uint8_t *light = ball.light[row];
    uint8_t *q = pen.row(cy - kRadius + row) + (cx - kRadius + first) * 3;
    for (int i = first; i <= last; i++, q += 3)
      write(q, tones[((round[i] + spin) >> 6 ^ light[i] >> 7) & 1][light[i] & 127]);
  }
}

// Shining beads that go from a shape to the next, the farthest drawn first.
void HomeStyle::beads_(Pen &pen, const Moment &now) {
  const float t = float(now.step);
  for (int y = 0; y < kHeight; y++) {
    const Rgb sky = pen::mixed(kBeadsSky.from, kBeadsSky.to, float(y) / kHeight);
    pen.span(0, kWidth - 1, y, (y + (now.step >> 1)) % 16 == 0 ? pen::mixed(sky, kBeadsLine, 0.4f) : sky);
  }
  const int shape = now.step / kShapeSteps + now.look;
  const float on = ease((float(now.step % kShapeSteps) - 74) / 26);
  const Turn turn(14 * wave(t * 0.9f), t * 1.5f, 8 * wave(t * 1.1f));
  Point(&beads)[kBeads] = work_.beads.at;
  int(&order)[kBeads] = work_.beads.order;
  for (int i = 0; i < kBeads; i++) {
    Point p = bead_at(shape, i, t);
    if (on > 0) {
      const Point next = bead_at(shape + 1, i, t);
      p = {p.x + (next.x - p.x) * on, p.y + (next.y - p.y) * on, p.z + (next.z - p.z) * on};
    }
    beads[i] = turn(p);
    order[i] = pen::round((beads[i].z + 128) * 256) * kBeads + i;
  }
  std::sort(order, order + kBeads);
  Rgb colors[4];
  for (int i = 0; i < 4; i++)
    colors[i] = hue(float(kBeadHues[i]) / 100 + drift(now.look, 10), 0.75f);
  for (const int key : order) {
    const int i = key & (kBeads - 1);
    const float near = 110 / (110 - beads[i].z);
    draw_bead(pen, 96 + beads[i].x * near, 32 + beads[i].y * near, 3.6f * near, colors[i & 3], 0.45f + 0.45f * near);
  }
}

// A bar of four faces that twists, a column at a time: each face that is seen there is a run of rows.
void HomeStyle::twister_(Pen &pen, const Moment &now) {
  const float t = float(now.step);
  const uint32_t stripes[2] = {word(hue(0.72f + drift(now.look, 21), 0.7f, 0.2f)),
                               word(hue(0.62f + drift(now.look, 21), 0.7f, 0.32f))};
  for (int y = 0; y < kHeight; y++) {
    uint8_t *q = pen.row(y);
    int along = y + now.step;
    for (int x = 0; x < kWidth; x++, along++, q += 3)
      write(q, stripes[along >> 4 & 1]);
  }
  Slice(&slices)[kWidth] = work_.slices;
  const float swing = 110 * wave(t * 0.7f);
  for (int i = 0; i < kWidth; i++) {
    const float x = float(i);
    slices[i] = {t * 2.4f + swing * wave(x * 0.55f + t * 1.1f) + x * 0.35f, 20 + 5 * wave(x * 2 - t * 3),
                 32 + 6 * wave(x * 0.9f + t * 2)};
  }
  constexpr int kShadow = 5;
  for (int x = kShadow; x < kWidth; x++) {
    const Slice &slice = slices[x - kShadow];
    const int bottom = std::min(kHeight, pen::ceil(slice.middle + slice.radius + kShadow));
    for (int y = std::max(0, pen::round(slice.middle - slice.radius + kShadow)); y < bottom; y++) {
      uint8_t *q = pen.row(y) + x * 3;
      q[0] = uint8_t(q[0] * 154 >> 8);
      q[1] = uint8_t(q[1] * 154 >> 8);
      q[2] = uint8_t(q[2] * 154 >> 8);
    }
  }
  const float base = drift(now.look, 21);
  const Rgb tones[4] = {hue(base, 0.8f), hue(base + 0.13f, 0.75f), hue(base + 0.5f, 0.75f), hue(base + 0.63f, 0.7f)};
  for (int x = 0; x < kWidth; x++) {
    const Slice &slice = slices[x];
    float edges[5];
    for (int k = 0; k < 4; k++)
      edges[k] = slice.middle + slice.radius * wave(slice.angle + float(k * 64));
    edges[4] = edges[0];
    for (int k = 0; k < 4; k++) {
      const float top = edges[k], high = edges[k + 1] - top;
      if (high <= 0)
        continue;
      const float light = 0.25f + 0.8f * high / (slice.radius * 1.42f);
      int y = std::max(0, pen::round(top));
      const int bottom = std::min(kHeight, pen::round(edges[k + 1]));
      const auto fill = [&](int end, Rgb color) {
        const uint32_t tone = word(pen::scaled(color, light));
        for (end = std::min(end, bottom); y < end; y++)
          write(pen.row(y) + x * 3, tone);
      };
      fill(pen::ceil(top + high * 0.1f), kWhite);
      if (((x >> 3) + k) & 1) {
        fill(pen::floor(top + high * 0.28f) + 1, tones[k]);
        fill(pen::ceil(top + high * 0.72f), kTwisterHoles);
      }
      fill(pen::floor(top + high * 0.9f) + 1, tones[k]);
      fill(bottom, kWhite);
    }
  }
}

// Two sets of circles that cross. Their centres move by whole pixels, so that the distances come from a table; the rows
// are cut where a centre is passed, where the table is read the other way. Between the centres the two distances add up
// to how far they are from each other: `missing` makes it the exact one, so that the colour there changes in time.
void HomeStyle::circles_(Pen &pen, const Moment &now) const {
  const float t = float(now.step);
  const float left = 96 + 70 * wave(t * 1.3f), top = 32 + 26 * wave(t * 1.9f + 40);
  const float right = 96 + 70 * wave(t * 1.1f + 128), bottom = 32 + 26 * wave(t * 1.6f + 10);
  const int ax = pen::round(left), ay = pen::round(top), bx = pen::round(right), by = pen::round(bottom);
  const auto apart = [](float x, float y) { return std::sqrt(x * x + y * y) * kRing; };
  const float missing = apart(right - left, bottom - top) - apart(float(bx - ax), float(by - ay));
  uint32_t tones[2][16];  // where the rings of one set meet those of the other, and elsewhere
  for (int i = 0; i < 16; i++) {
    const float v = 0.5f + 0.5f * std::fabs(float(i % 8) - 3.5f) / 3.5f;
    const Rgb color = hue(float(i) / 32 + drift(now.look, 30) + t * 0.0015f, 0.75f, v);
    tones[1][i] = word(color);
    tones[0][(i + 8) & 15] = word(pen::scaled(color, 0.18f));
  }
  const uint32_t run = uint32_t(4096 * 16 + pen::round(missing - t * (0.12f * 256)));
  const int cuts[4] = {0, std::min(ax, bx), std::max(ax, bx), kWidth};
  for (int y = 0; y < kHeight; y++) {
    const uint16_t *a = &distances_[size_t(std::abs(y - ay) * kFarColumns)];
    const uint16_t *b = &distances_[size_t(std::abs(y - by) * kFarColumns)];
    uint8_t *q = pen.row(y);
    for (int part = 0; part < 3; part++) {
      const int from = cuts[part], count = cuts[part + 1] - from;
      const int step_a = from >= ax ? 1 : -1, step_b = from >= bx ? 1 : -1;
      const uint16_t *pa = a + std::abs(from - ax), *pb = b + std::abs(from - bx);
      for (int i = 0; i < count; i++, q += 3, pa += step_a, pb += step_b) {
        const uint32_t da = *pa, db = *pb;
        write(q, tones[(da ^ db) >> 8 & 1][(da + db + run) >> 8 & 15]);
      }
    }
  }
}

}  // namespace demo
}  // namespace megazillo
