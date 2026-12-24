#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "demo_pc.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "cycles.h"

namespace megazillo {
namespace demo {

using namespace zilloscope;

namespace {

// ======================= what the tables are made of =======================

// A draw in [0, 1] for a cell of a grid.
float grain(int x, int y, uint32_t kind) { return float(hash32(90 + kind, uint32_t(x), uint32_t(y)) & 1023) / 1023; }

// A row of soft noise in [0, 1]: draws on a grid of `cells` x `cells` that comes again, joined smoothly. The pixel x is
// at x / wide + shift of the grid, the row at y. The draws are taken once per cell, not once per pixel.
template<int kLength>
void noise_row(float (&row)[kLength], float wide, float shift, float y, int cells, uint32_t kind) {
  const int top = pen::floor(y);
  const float down = fx::smoothstep(y - float(top));
  const auto at = [&](int cell) {
    const float a = grain(cell % cells, top % cells, kind), b = grain(cell % cells, (top + 1) % cells, kind);
    return a * (1 - down) + b * down;
  };
  const float step = 1 / wide;
  int cell = -1;
  float left = 0, right = 0;
  for (int x = 0; x < kLength; x++) {
    const float place = float(x) * step + shift;
    const int here = int(place);
    if (here != cell) {
      left = here == cell + 1 && cell >= 0 ? right : at(here);
      right = at(here + 1);
      cell = here;
    }
    const float across = fx::smoothstep(place - float(here));
    row[x] = left * (1 - across) + right * across;
  }
}

// x to the power 1.9, from 0 to 1, for the land: flat below, steep above. x squared over its tenth root, found by
// Newton's way while the code is built.
constexpr int kPowers = 64;
struct Powers {
  float at[kPowers + 2];
};
constexpr Powers make_powers() {
  Powers powers{};
  for (int i = 1; i < kPowers + 2; i++) {
    const double x = double(i) / kPowers;
    double root = 1;
    for (int n = 0; n < 60; n++) {
      double ninth = root;
      for (int k = 0; k < 8; k++)
        ninth *= root;
      root += (x / ninth - root) / 10;
    }
    powers.at[i] = float(x * x / root);
  }
  return powers;
}
constexpr Powers kPower = make_powers();
float steep(float x) {
  const float place = x * kPowers;
  const int i = int(place);
  return kPower.at[i] + (kPower.at[i + 1] - kPower.at[i]) * (place - float(i));
}

// ======================= the tunnel =======================

// The depth of a pixel is in eighths of a pixel of the bricks, from kNearest; the last one is black.
constexpr int kNearest = 96;
constexpr float kDepthUnit = 8;
// The light of a brick's pixel and that of its depth, multiplied: 147 for 1.
constexpr float kBrickLight = 192, kDepthLight = 196, kLightUnit = kBrickLight * kDepthLight / 256;

// ======================= the land =======================

constexpr float kWater = 30, kSand = 33, kGrass = 62, kRock = 84, kHighest = 150;  // where the kinds of ground end
constexpr float kDarkestGround = 0.4f, kGroundLights = 1.25f;                      // its light: 32 levels from there

// The steps of the sight, farther and farther apart.
constexpr int kSights = 80;
struct Sight {
  int32_t distance;  // in 256ths
  int32_t inverse;   // what half a unit of height makes on the display there, in 16384ths of a pixel
  int32_t haze;      // 256ths
};
struct Sights {
  Sight at[kSights];
};
constexpr Sights make_sights() {
  Sights sights{};
  float z = 22;
  for (Sight &sight : sights.at) {
    const float haze = (z - 90) / 130;
    sight = {int32_t(z * 256), int32_t(62 / z / 2 * 16384), int32_t((haze < 0 ? 0 : haze > 1 ? 1 : haze) * 256)};
    z *= 1.03f;
  }
  return sights;
}
constexpr Sights kSight = make_sights();

// k 256ths of the way from a colour to another, two channels at a time.
inline uint32_t between(uint32_t a, uint32_t b, uint32_t k) {
  constexpr uint32_t kOuter = 0xFF00FF, kInner = 0x00FF00;
  return (((a & kOuter) * (256 - k) + (b & kOuter) * k) >> 8 & kOuter) |
         (((a & kInner) * (256 - k) + (b & kInner) * k) >> 8 & kInner);
}

// ======================= the knot =======================

constexpr float kKnotUnit = 8192;

Point minus(const Point &a, const Point &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Point cross(const Point &a, const Point &b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Point one_long(const Point &a) {
  const float length = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
  return {a.x / length, a.y / length, a.z / length};
}
// The line that the knot goes round, a turn in 256 parts.
Point knot_line(float a) {
  const float r = 1 + 0.42f * cosine(a * 3);
  return {r * cosine(a * 2), r * wave(a * 2), 0.55f * wave(a * 3)};
}

// ======================= whole numbers =======================

// A turn in space in 16384ths.
struct WholeTurn {
  int row[3][3];
  explicit WholeTurn(const Turn &turn) {
    for (int i = 0; i < 3; i++) {
      row[i][0] = pen::round(turn.row(i).x * 16384);
      row[i][1] = pen::round(turn.row(i).y * 16384);
      row[i][2] = pen::round(turn.row(i).z * 16384);
    }
  }
  int operator()(int i, int x, int y, int z) const { return (row[i][0] * x + row[i][1] * y + row[i][2] * z) >> 14; }
};

}  // namespace

// ======================= the tables =======================

PcStyle::PcStyle() : tables_(new Tables), bricks_(new Bricks), work_(new Work) {
  // Under 16 KB, new takes the internal memory first on a chip that has PSRAM
  static_assert(sizeof(Bricks) < 16384 && sizeof(Work) < 16384, "too large for the internal memory");
}

int PcStyle::pieces(int chapter) const {
  switch (chapter) {
    case TUNNEL: return kHoleRows + kBrickSide;
    case LAND: return kLandSide + 1;
    case KNOT: return kRings + kHaloRows;
    case BUMP: return kHeight + 1;
    default: return 0;
  }
}

void PcStyle::make(int chapter, int piece) {
  switch (chapter) {
    case TUNNEL: return piece < kHoleRows ? make_hole_(piece) : make_bricks_(piece - kHoleRows);
    case LAND: return make_land_(piece);
    case KNOT: return piece < kRings ? make_knot_(piece) : make_halo_(piece - kRings);
    case BUMP: return make_plate_(piece);
    default: return;
  }
}

bool PcStyle::begins_(const Moment &now) {
  if (work_chapter_ == now.chapter && work_look_ == now.look)
    return false;
  work_chapter_ = now.chapter;
  work_look_ = now.look;
  return true;
}

void PcStyle::make_hole_(int row) {
  uint32_t *q = tables_->second.hole.pixels[row];
  const float y = (float(row) + 0.5f) * 1.25f;
  for (int i = 0; i < kHoleColumns; i++) {
    const float x = float(i) + 0.5f, depth = 2100 / std::max(3.0f, std::sqrt(x * x + y * y));
    const int level = std::clamp(pen::round(depth * kDepthUnit) - kNearest, 0, kDepths - 1);
    q[i] = uint32_t(pen::round(angle_of(y, x) * 256)) << 16 | uint32_t(level);
  }
}

void PcStyle::make_bricks_(int row) {
  float soft[kBrickSide];
  noise_row(soft, 4, 0, float(row) / 4, 16, 1);
  const int down = row & 15;
  for (int x = 0; x < kBrickSide; x++) {
    const int across = (x + (row & 16 ? 8 : 0)) & 15;
    const float light = down == 0 || across == 0     ? 0.25f
                        : down == 1 || across == 1   ? 1.15f
                        : down == 15 || across == 15 ? 0.55f
                                                     : 0.8f;
    bricks_->light[row * kBrickSide + x] = fx::channel(light * (0.8f + 0.35f * soft[x]) * kBrickLight);
  }
}

// The heights of a row, then the ground of the row before it: its light is that of the slope between the two.
void PcStyle::make_land_(int row) {
  Land &land = tables_->first.land;
  float(&heights)[kLandSide] = land.rows[row & 1];
  const int y = row % kLandSide;
  {
    float hills[kLandSide], stones[kLandSide];
    noise_row(heights, 32, 0, float(y) / 32, 8, 2);
    noise_row(hills, 13.5f, 3, float(y) / 13.5f, 19, 3);
    noise_row(stones, 5, 0, float(y) / 5, 51, 4);
    for (int x = 0; x < kLandSide; x++)
      heights[x] = std::max(kWater, kHighest * steep(heights[x] * 0.66f + hills[x] * 0.26f + stones[x] * 0.08f));
  }
  if (row % 2 == 0) {
    uint8_t *q = land.heights + row / 2 * (kHeights + 1);
    for (int x = 0; x <= kHeights; x++)
      q[x] = fx::channel((heights[x * 2 % kLandSide] - kWater) * 2);
  }
  if (row == 0)
    return;
  const float(&before)[kLandSide] = land.rows[(row - 1) & 1];
  uint8_t *q = land.ground + (row - 1) * kLandSide;
  for (int x = 0; x < kLandSide; x++) {
    const float z = before[x], slope = before[(x + 1) & 255] - heights[(x - 1) & 255];
    const float light = std::clamp(1 + slope * 0.1f, 0.45f, 1.5f) * (grain(x, row - 1, 5) * 0.2f + 0.9f);
    const int kind = z <= kWater  ? 0
                     : z < kSand  ? 1
                     : z < kGrass ? 2 + std::min(2, int((z - kSand) * (3 / (kGrass - kSand))))
                     : z < kRock  ? 5 + std::min(1, int((z - kGrass) * (2 / (kRock - kGrass))))
                                  : 7;
    const float level = ((kind == 0 ? 1.0f : light) - kDarkestGround) * (31 / kGroundLights);
    q[x] = uint8_t(kind << 5 | std::clamp(pen::round(level), 0, 31));
  }
}

void PcStyle::make_knot_(int ring) {
  Knot &knot = tables_->second.knot;
  const auto line = [](int i) { return knot_line(float(i * 256) / kRings); };
  const Point middle = line(ring), along = one_long(minus(line(ring + 1), line(ring + kRings - 1)));
  const Point u = one_long(cross(along, middle)), v = cross(along, u);
  for (int j = 0; j < kAround; j++) {
    const float a = float(j * 256) / kAround, s = wave(a), c = cosine(a);
    const Point n{u.x * c + v.x * s, u.y * c + v.y * s, u.z * c + v.z * s};
    int16_t *corner = knot.corners[ring * kAround + j], *normal = knot.normals[ring * kAround + j];
    corner[0] = int16_t(pen::round((middle.x + 0.27f * n.x) * kKnotUnit));
    corner[1] = int16_t(pen::round((middle.y + 0.27f * n.y) * kKnotUnit));
    corner[2] = int16_t(pen::round((middle.z + 0.27f * n.z) * kKnotUnit));
    normal[0] = int16_t(pen::round(n.x * kKnotUnit));
    normal[1] = int16_t(pen::round(n.y * kKnotUnit));
    normal[2] = int16_t(pen::round(n.z * kKnotUnit));
  }
}

void PcStyle::make_halo_(int row) {
  uint16_t *q = tables_->second.knot.halo[row];
  const float y = float(row);
  for (int i = 0; i < kHaloColumns; i++) {
    const float x = float(i), far = std::sqrt(x * x * 0.36f + y * y);
    const float light = std::clamp(1.7f - far / 42, 0.15f, 1.7f);
    q[i] = uint16_t((pen::round(angle_of(y, x) * 8) & 255) << 8 | pen::round(light * (255 / 1.7f)));
  }
}

// The heights of a row, then the slope of the row before it.
void PcStyle::make_plate_(int row) {
  Plate &plate = tables_->first.plate;
  if (row < kHeight) {
    // The letters, their edges softened over five pixels: down first, then across.
    constexpr int kTop = 15, kHigh = 34, kWide = 19, kApart = 21, kLeft = 3;
    constexpr int kSoft[5] = {1, 2, 3, 2, 1};
    int down[kWidth + 4] = {};  // two more columns on each side
    for (int j = 0; j < 5; j++) {
      const int y = row + j - 2 - kTop;
      if (y < 0 || y >= kHigh)
        continue;
      for (int i = 0; i < int(sizeof(kName)) - 1; i++) {
        const int letter = letter_of(kName[i]);
        const uint32_t bits = letter < 0 ? 0 : fine_letter(letter).rows[y * kFine / kHigh];
        for (int x = 0; x < kWide; x++)
          if (bits >> (kFine - 1 - x * kFine / kWide) & 1)
            down[2 + kLeft + i * kApart + x] += kSoft[j];
      }
    }
    float(&heights)[kWidth] = plate.rows[row % 3];
    noise_row(heights, 3, 0, float(row) / 3, 64, 6);
    for (int x = 0; x < kWidth; x++) {
      int metal = 0;
      for (int j = 0; j < 5; j++)
        metal += down[x + j] * kSoft[j];
      plate.pixels[row][x] = uint32_t(metal) << 16;
      heights[x] = float(metal) * (3.0f / 81) + 0.35f * heights[x] - (row == 10 || row == 53 ? 1.0f : 0.0f);
    }
    // Six rivets
    for (const int cx : {5, 96, 186})
      for (const int cy : {5, 58})
        for (int x = cx - 2; x <= cx + 2; x++) {
          const int d = 9 - (x - cx) * (x - cx) - (row - cy) * (row - cy);
          if (d > 0)
            heights[x] += std::sqrt(float(d)) * 0.6f;
        }
  }
  if (row == 0)
    return;
  constexpr float kPush = 26 * 2;  // how far a slope of 1 moves the light, in halves of a pixel
  const int y = row - 1;
  const float *up = plate.rows[std::max(0, y - 1) % 3], *here = plate.rows[y % 3];
  const float *below = plate.rows[std::min(kHeight - 1, y + 1) % 3];
  for (int x = 0; x < kWidth; x++) {
    const float across = here[std::min(kWidth - 1, x + 1)] - here[std::max(0, x - 1)], down = below[x] - up[x];
    const int dx = std::clamp(pen::round(across * kPush), -127, 127);
    const int dy = std::clamp(pen::round(down * kPush), -127, 127);
    plate.pixels[y][x] |= uint32_t(uint8_t(dx)) | uint32_t(uint8_t(dy)) << 8;
  }
}

// ======================= the chapters =======================

void PcStyle::draw(Pen &pen, const Moment &moment) {
  prepare(moment.chapter);
  switch (moment.chapter) {
    case TUNNEL: return tunnel_(pen, moment);
    case LAND: return land_(pen, moment);
    case KNOT: return knot_(pen, moment);
    case BUMP: return bump_(pen, moment);
    default: return dots_(pen, moment);
  }
}

// A tunnel of bricks, whose far end moves. All that a pixel shows but its brick depends on its depth: a frame works it
// out once per depth, then a pixel reads its angle and its depth, what goes with this depth, a light of the bricks, a
// colour.
void PcStyle::tunnel_(Pen &pen, const Moment &now) {
  auto &work = work_->tunnel;
  if (begins_(now)) {
    const Tunnel &ink = kTunnels[now.look % 3];
    for (int i = 0; i < 256; i++) {
      work.tones[0][i] = word(pen::scaled(ink.bricks, float(i) / kLightUnit));
      work.tones[1][i] = word(pen::scaled(ink.ring, float(i) / kLightUnit));
    }
  }
  const float t = float(now.step);
  // By the depth: how far the tunnel is twisted, 256 to a turn, in 256ths (16 bits); a ring of light or not (1); the
  // light (8); the column of the bricks (6).
  const auto twist = [t](int level) {  // smooth: worked out every eighth level
    return t * 0.7f + 64 + 20 * wave(float(level + kNearest) * (0.9f / 1.4f / kDepthUnit) + t);
  };
  const int gone = pen::round(t * 2.2f * kDepthUnit);
  int from = pen::round(twist(0) * 256);
  for (int first = 0; first < kDepths; first += 8) {
    const int to = pen::round(twist(first + 8) * 256);
    for (int i = first; i < std::min(first + 8, kDepths); i++) {
      const int place = (i + kNearest + gone) >> 3;
      const bool ring = (place & 127) < 16;
      const float light = std::clamp(1.25f - float(i + kNearest) * (1 / (1.4f * 95 * kDepthUnit)), 0.0f, 1.0f);
      const int lit = i == kDepths - 1 ? 0 : int(light * (ring ? 1.3f * kDepthLight : kDepthLight));
      work.levels[i] = uint32_t(from + ((to - from) * (i - first) >> 3)) << 16 | uint32_t(ring) << 14 |
                       uint32_t(lit) << 6 | uint32_t(place & 63);
    }
    from = to;
  }
  // The middle of the tunnel is between two pixels: (cx - 0.5, cy - 0.5).
  const int cx = 96 - pen::round(62 * wave(t * 0.9f)), cy = 32 - pen::round(24 * wave(t * 1.4f + 30));
  const uint32_t *levels = work.levels;
  const uint8_t *bricks = bricks_->light;
  const auto paint = [&](uint8_t *q, uint32_t level, uint32_t angle) {
    const uint32_t light = bricks[((level + angle) >> 24 & 63) << 6 | (level & 63)] * (level >> 6 & 255) >> 8;
    write(q, work.tones[level >> 14 & 1][light]);
  };
  for (int y = 0; y < kHeight; y++) {
    const bool lower = y >= cy;
    const uint32_t *row = tables_->second.hole.pixels[lower ? y - cy : cy - 1 - y];
    uint8_t *q = pen.row(y);
    // The angle goes one way in two quarters across from each other, the other way in the two others.
    const uint32_t mirrored = lower ? ~0u : 0;
    for (int x = 0; x < cx; x++, q += 3) {
      const uint32_t pixel = row[cx - 1 - x], angle = pixel & 0xFFFF0000;
      paint(q, levels[pixel & 0xFFFF], (angle ^ mirrored) - mirrored);
    }
    for (int x = cx; x < kWidth; x++, q += 3) {
      const uint32_t pixel = row[x - cx], angle = pixel & 0xFFFF0000;
      paint(q, levels[pixel & 0xFFFF], (angle ^ ~mirrored) - ~mirrored);
    }
  }
}

// A flight over mountains and lakes. A column of the display at a time, its sight goes away from the viewer over the
// land: where the ground shows above what is already drawn, the rows between the two take its colour. All in fixed
// point.
void PcStyle::land_(Pen &pen, const Moment &now) {
  auto &work = work_->land;
  if (begins_(now))
    for (int i = 0; i < 256; i++)
      work.ground[i] = word(pen::scaled(kGround[i >> 5], kDarkestGround + float(i & 31) * (kGroundLights / 31)));
  constexpr int kHorizon = 13, kSkyRows = 26;
  const float t = float(now.step);
  const Shade &sky = kLandSkies[now.look % 3];
  fill_shade(pen, sky, 0, kSkyRows);
  pen.rect(0, kSkyRows, kWidth, kHeight - kSkyRows, sky.to);
  const float sun = 130 + 30 * wave(t * 0.5f + 100);
  pen.disc(sun, 14, 8, kLandSun);
  pen.glow(sun, 14, 26, sky.to, 0.5f);

  const Land &land = tables_->first.land;
  const uint32_t haze = word(sky.to);
  // Where the viewer is, in 65536ths of a unit, and looks: the sights leave from there.
  const uint32_t x0 = uint32_t(pen::round((40 * wave(t * 0.5f)) * 65536)) + (uint32_t(now.look * 77) << 16);
  const uint32_t y0 = uint32_t(pen::round(t * 0.9f * 65536)) + (uint32_t(now.look * 31) << 16);
  const float heading = 18 * wave(t * 0.6f + 40), roll = 9 * wave(t * 0.8f + 20);
  const float ahead_x = wave(heading), ahead_y = cosine(heading);
  const int eye = pen::round((92 + 8 * wave(t * 0.7f) - kWater) * 2 * 256);  // as the heights, in 256ths
  constexpr int kTallest = 240 * 256;
  const uint32_t ripple = uint32_t(now.step * 6);
  constexpr int kDown = kWidth * 3;
  for (int column = 0; column < kWidth; column++) {
    const float side = float(column - 96) / 96;
    const int dx = pen::round((ahead_x + ahead_y * side * 0.75f) * 16384);
    const int dy = pen::round((ahead_y - ahead_x * side * 0.75f) * 16384);
    const int level = pen::round((kHorizon + side * roll + 0.5f) * (1 << 22));  // the row of the horizon, in 2^-22
    int low = kHeight;  // the rows from there are drawn
    for (const Sight &sight : kSight.at) {
      const uint32_t x = x0 + uint32_t(dx * sight.distance >> 6), y = y0 + uint32_t(dy * sight.distance >> 6);
      // The height there, between the four around it.
      const uint8_t *h = land.heights + (y >> 17 & 127) * (kHeights + 1) + (x >> 17 & 127);
      const int u = int(x >> 9 & 255), v = int(y >> 9 & 255);
      const int top = h[0] * 256 + (h[1] - h[0]) * u;
      const int bottom = h[kHeights + 1] * 256 + (h[kHeights + 2] - h[kHeights + 1]) * u;
      const int height = top + ((bottom - top) * v >> 8);
      const int row = (level + (eye - height) * sight.inverse) >> 22;
      if (row >= low)
        continue;
      uint32_t color = work.ground[land.ground[(y >> 16 & 255) << 8 | (x >> 16 & 255)]];
      if (height == 0)  // water: its ripples mirror the sky
        color = between(color, haze, uint32_t(64 + (fx::isin8(int(((x * 30 + y * 47) >> 16) + ripple)) >> 1)));
      if (sight.haze > 0)
        color = between(color, haze, uint32_t(sight.haze));
      const int end = low;
      low = std::max(0, row);
      uint8_t *q = pen.row(low) + column * 3;
      for (int i = low; i < end; i++, q += kDown)
        write(q, color);
      // Nothing farther shows above it, even the highest mountain, nearer to the horizon the farther it is.
      if (low == 0 || low <= (level + (eye - kTallest) * sight.inverse) >> 22)
        break;
    }
  }
}

// A knot of metal in rays of light. Its corners are turned in whole numbers, its faces sorted by their depth into
// buckets, then filled from the farthest one.
void PcStyle::knot_(Pen &pen, const Moment &now) {
  auto &work = work_->knot;
  const Knot &knot = tables_->second.knot;
  const float t = float(now.step);
  if (begins_(now)) {
    const Metal &metal = kMetals[now.look % 3];
    for (int i = 0; i < 256; i++)
      work.halo[i] = word(pen::scaled(metal.back, float(i) * (1.7f / 255)));
    for (int i = 0; i < kEnv; i++) {  // from -0.125 to 1.125, down the metal
      const float down = float(i) / 128 - 0.125f;
      work.env[i] = down < 0.36f   ? pen::mixed(metal.sky, metal.haze, std::max(0.0f, down / 0.36f))
                    : down < 0.52f ? pen::mixed(metal.haze, metal.ground, (down - 0.36f) / 0.16f)
                                   : pen::mixed(metal.ground, metal.floor, std::min(1.0f, (down - 0.52f) / 0.48f));
    }
  }
  const float middle = 96 + 58 * wave(t * 0.8f);

  // The rays: eight of them, that turn. A pixel has its place among them and its light by the distance.
  for (int i = 0; i < 256; i++)
    work.rays[i] = fx::channel((0.75f + 0.25f * wave(float(i) + t * 2)) * 255);
  const int cx = pen::round(middle);
  for (int y = 0; y < kHeight; y++) {
    const bool lower = y >= 32;
    const uint16_t *row = knot.halo[lower ? y - 32 : 32 - y];
    uint8_t *q = pen.row(y);
    const auto paint = [&](uint32_t pixel, uint32_t mirrored) {
      const uint32_t ray = work.rays[uint8_t((pixel >> 8 ^ mirrored) - mirrored)];
      write(q, work.halo[(pixel & 255) * ray >> 8]);
      q += 3;
    };
    const uint32_t left = lower ? ~0u : 0, right = ~left;
    for (int x = 0; x < cx; x++)
      paint(row[cx - x], left);
    for (int x = cx; x < kWidth; x++)
      paint(row[x - cx], right);
  }

  const WholeTurn turn(Turn(t * 1.5f, t * 0.9f, t * 0.6f));
  constexpr int kEye = 5 * 8192;  // from the middle of the knot
  constexpr int kAcross = int(25 * 1.1f * 64), kTall = int(25 * 0.95f * 64);  // its size, in 64ths of a pixel
  const int x0 = pen::round(middle * 64), y0 = 32 * 64;
  for (int i = 0; i < kCorners; i++) {
    const int16_t *p = knot.corners[i], *n = knot.normals[i];
    auto &corner = work.corners[i];
    const int z = turn(2, p[0], p[1], p[2]), near = (kEye << 12) / (kEye - z);  // 4096 for 1
    corner.x = int16_t(x0 + ((turn(0, p[0], p[1], p[2]) * near >> 13) * kAcross >> 12));
    corner.y = int16_t(y0 + ((turn(1, p[0], p[1], p[2]) * near >> 13) * kTall >> 12));
    corner.z = int16_t(z);
    corner.nx = int8_t(turn(0, n[0], n[1], n[2]) * 127 >> 13);
    corner.ny = int8_t(turn(1, n[0], n[1], n[2]) * 127 >> 13);
    corner.nz = int8_t(turn(2, n[0], n[1], n[2]) * 127 >> 13);
  }

  // The four corners of a face: those of its ring, then those of the next one.
  struct Face {
    int a, b, c, d;
  };
  const auto face = [](int i) {
    const int along = i < kCorners - kAround ? i + kAround : i + kAround - kCorners;
    const int across = i % kAround < kAround - 1 ? 1 : 1 - kAround;
    return Face{i, along, along + across, i + across};
  };
  std::fill(std::begin(work.first), std::end(work.first), int16_t(-1));
  for (int i = kCorners - 1; i >= 0; i--) {  // a bucket gives them back in their order
    const Face f = face(i);
    const auto &a = work.corners[f.a], &b = work.corners[f.b], &c = work.corners[f.c], &d = work.corners[f.d];
    if (a.nz + b.nz + c.nz + d.nz < -127)  // it looks away
      continue;
    const int bucket = (a.z + b.z + c.z + d.z + kBuckets * 128) >> 8;
    work.next[i] = work.first[bucket];
    work.first[bucket] = int16_t(i);
  }
  for (const int16_t first : work.first)
    for (int i = first; i >= 0; i = work.next[i]) {
      const Face f = face(i);
      const auto &a = work.corners[f.a], &b = work.corners[f.b], &c = work.corners[f.c], &d = work.corners[f.d];
      // What it mirrors, by where it looks; its light, by how much it looks at the viewer and how near it is.
      const Rgb env = work.env[std::clamp(80 + (((a.ny + c.ny) * 1032 + (a.nx + c.nx) * 248) >> 12), 0, kEnv - 1)];
      const int light = 141 + (std::max(0, a.nz + b.nz + c.nz + d.nz) * 58 >> 8) + ((a.z + b.z + c.z + d.z) * 61 >> 16);
      const uint32_t color =
          word(Rgb(pen::byte(env.r * light >> 8), pen::byte(env.g * light >> 8), pen::byte(env.b * light >> 8)));
      const Corner corners[4] = {{a.x * 4, a.y * 4}, {b.x * 4, b.y * 4}, {c.x * 4, c.y * 4}, {d.x * 4, d.y * 4}};
      rows_of_polygon(corners, 4, [&](int y, int left, int right) {
        uint8_t *q = pen.row(y) + left * 3;
        for (int x = left; x <= right; x++, q += 3)
          write(q, color);
      });
    }
}

// A plate of metal under two lamps that move. The slope of a pixel moves it away from a lamp, or closer: a table then
// gives the light of the lamp by the squared distance.
void PcStyle::bump_(Pen &pen, const Moment &now) {
  auto &work = work_->bump;
  constexpr uint32_t kTen = 1023;
  if (begins_(now)) {
    const Rgb lamps[2] = {hue(0.08f + drift(now.look, 30), 0.55f), hue(0.58f + drift(now.look, 30), 0.7f)};
    for (int i = 0; i < kReach; i++) {
      const float near = 1 - float(i) / kReach, light = near * near * near * 1.25f;
      for (int lamp = 0; lamp < 2; lamp++)
        work.light[lamp][i] = uint32_t(pen::round(lamps[lamp].r * light)) << 20 |
                              uint32_t(pen::round(lamps[lamp].g * light)) << 10 |
                              uint32_t(pen::round(lamps[lamp].b * light));
    }
    for (int i = 0; i <= 81; i++)
      work.metal[i] = pen::mixed(kPlateMetal.from, kPlateMetal.to, float(i) / 81);
  }
  const float t = float(now.step);
  // Where the lamps are, in halves of a pixel.
  const int ax = pen::round(2 * (96 + 90 * wave(t * 1.7f))), ay = pen::round(2 * (32 + 26 * wave(t * 2.6f + 30)));
  const int bx = pen::round(2 * (96 + 90 * wave(t * 1.3f + 128))), by = pen::round(2 * (32 + 28 * wave(t * 2.1f + 90)));
  constexpr int kFar = kReach * 16;         // their reach, 60 pixels, squared
  constexpr int kGlint = kReach / 10;       // a tenth of it: the lamp itself shows on the metal
  constexpr uint32_t kDark = 18 << 20 | 18 << 10 | 18;  // without any lamp
  for (int y = 0; y < kHeight; y++) {
    const uint32_t *pixels = tables_->first.plate.pixels[y];
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3) {
      const uint32_t pixel = pixels[x];
      const int px = x * 2 + int8_t(pixel), py = y * 2 + int8_t(pixel >> 8);
      const int far_a = (px - ax) * (px - ax) + (py - ay) * (py - ay);
      const int far_b = (px - bx) * (px - bx) + (py - by) * (py - by);
      uint32_t light = kDark;
      int glint = 0;
      if (far_a < kFar) {
        light += work.light[0][far_a >> 4];
        glint = std::max(0, kGlint - (far_a >> 4));
      }
      if (far_b < kFar) {
        light += work.light[1][far_b >> 4];
        glint += std::max(0, kGlint - (far_b >> 4));
      }
      const Rgb metal = work.metal[pixel >> 16];
      int red = std::min(255, metal.r * int(light >> 20) >> 8);
      int green = std::min(255, metal.g * int(light >> 10 & kTen) >> 8);
      int blue = std::min(255, metal.b * int(light & kTen) >> 8);
      if (glint > 0) {
        const int white = std::min(256, glint * 583 >> 8);
        red += (255 - red) * white >> 8;
        green += (255 - green) * white >> 8;
        blue += (255 - blue) * white >> 8;
      }
      q[0] = uint8_t(red);
      q[1] = uint8_t(green);
      q[2] = uint8_t(blue);
    }
  }
}

// A cloud of dots that goes from a shape to the next: a ball, a sheet that waves, a ring, a braid. Lengths are in
// 128ths of a pixel, angles in 65536ths of a turn; an inverse a dot for its distance.
void PcStyle::dots_(Pen &pen, const Moment &now) {
  auto &work = work_->dots;
  constexpr int kColumns = 48, kRows = kDots / kColumns, kShapeSteps = 75, kStays = 45;
  if (begins_(now)) {
    for (int i = 0; i < 1024; i++)
      work.sine[i] = int16_t(pen::round(wave(float(i) / 4) * 16384));
    for (int i = 0; i < kDots / 2; i++) {
      const float z = 1 - float(2 * i + 1) / kDots;
      work.width[i] = int16_t(pen::round(std::sqrt(1 - z * z) * (28 * 128)));
    }
    for (int i = 0; i < 256; i++)
      work.hues[i] = hue(0.5f + drift(now.look, 20) + float(i) / 256, 0.6f);
  }
  const auto sin_at = [&work](int angle) { return int(work.sine[(angle + 32) >> 6 & 1023]); };
  const auto cos_at = [&work](int angle) { return int(work.sine[(angle + 16384 + 32) >> 6 & 1023]); };
  const auto turns = [](float a) { return pen::round(a * 256); };  // from the units of the sine table

  fill_shade(pen, kDotsSky, 0, kHeight);
  const float t = float(now.step);

  // What the dots of a column have in common in a shape, and those of a row.
  struct Shape {
    int kind;
    int column[kColumns][3], row[kRows][2];
  };
  const auto lay_out = [&](Shape &shape, int kind) {
    shape.kind = kind & 3;
    for (int i = 0; i < kColumns; i++) {
      int(&c)[3] = shape.column[i];
      const float u = float(i) / kColumns;
      if (shape.kind == 1) {
        const float x = (u - 0.49f) * 196;
        c[0] = pen::round(x * 128);
        c[1] = sin_at(turns(x * 2 + t * 4));
      } else if (shape.kind == 2) {
        const float a = u * 256 + t * 0.8f;
        c[0] = cos_at(turns(a));
        c[1] = 8 * 128 * sin_at(turns(a * 2 + t * 3)) >> 14;
        c[2] = sin_at(turns(a));
      }
    }
    for (int i = 0; i < kRows; i++) {
      int(&r)[2] = shape.row[i];
      const float v = float(i) / kRows;
      if (shape.kind == 1) {
        const float z = (v - 0.48f) * 84;
        r[0] = 9 * 128 * cos_at(turns(z * 2.4f + t * 3)) >> 14;
        r[1] = pen::round(z * 128);
      } else if (shape.kind == 2) {
        r[0] = 10 * 128 * cos_at(turns(v * 256)) >> 14;
        r[1] = 10 * 128 * sin_at(turns(v * 256)) >> 14;
      }
    }
  };
  const int spin = turns(t * 1.6f), run = turns(t * 3);
  struct Dot {
    int x, y, z;
  };
  const auto place = [&](const Shape &shape, int row, int column) -> Dot {
    const int i = row * kColumns + column;
    const int *c = shape.column[column], *r = shape.row[row];
    switch (shape.kind) {
      case 0: {
        const int wide = work.width[std::min(i, kDots - 1 - i)];
        // Each dot 98.885 of the 256 parts of a turn from the last one
        const int angle = int(uint32_t(i) * 3240264u >> 7) + spin;
        return {wide * cos_at(angle) >> 14, 28 * 128 - ((2 * i + 1) * 12743 >> 12), wide * sin_at(angle) >> 14};
      }
      case 1: return {c[0], (c[1] * r[0] >> 14) + 4 * 128, r[1]};
      case 2: return {(66 * 128 + r[0]) * c[0] >> 14, r[1] + c[1], (30 * 128 + r[0]) * c[2] >> 14};
      default: {
        const int strand = i & 3, along = i >> 2, wide = (21 - (strand & 1) * 7) * 128;
        const int angle = (along * 36409 >> 6) + strand * 16384 + run;
        return {(along * 20935 >> 8) - 92 * 128, wide * sin_at(angle) >> 14, wide * cos_at(angle) >> 14};
      }
    }
  };

  const int number = now.step / kShapeSteps + now.look;
  const int on = pen::round(256 * ease(float(now.step % kShapeSteps - kStays) / (kShapeSteps - kStays)));
  Shape shape, next;
  lay_out(shape, number);
  if (on > 0)
    lay_out(next, number + 1);
  const WholeTurn turn(Turn(10 * wave(t * 0.9f), 16 + 6 * wave(t * 1.2f), 0));
  constexpr int kEye = 130 * 128;
  for (int row = 0; row < kRows; row++)
    for (int column = 0; column < kColumns; column++) {
      Dot p = place(shape, row, column);
      if (on > 0) {
        const Dot n = place(next, row, column);
        p = {p.x + ((n.x - p.x) * on >> 8), p.y + ((n.y - p.y) * on >> 8), p.z + ((n.z - p.z) * on >> 8)};
      }
      const int x = turn(0, p.x, p.y, p.z), y = turn(1, p.x, p.y, p.z), z = turn(2, p.x, p.y, p.z);
      const int near = (kEye << 12) / (kEye - z);  // 4096 for 1
      uint8_t *q = pen.at(96 + ((x * near + (1 << 18)) >> 19), 32 + ((y * near + (1 << 18)) >> 19));
      if (q == nullptr)
        continue;
      const int i = row * kColumns + column;
      const Rgb color = work.hues[(((i & 255) * 82 >> 8) + (x * 197 >> 16)) & 255];
      Pen::light(q, color, std::clamp(154 + (z * 117 >> 12), 46, 282));
    }
}

}  // namespace demo
}  // namespace megazillo
