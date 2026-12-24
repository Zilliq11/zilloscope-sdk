#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "orrery_globes.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace orrery {

using namespace zilloscope;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;

// ---- what the colours of a map stand for ----

constexpr int kVeils = 8;          // of white over the clouds of Uranus and Neptune: 32 colours, 8 veils
constexpr int kBandLevels = 64, kBandVeils = 3;                      // Jupiter: its bands under veils of white,
constexpr int kSpotTones = kBandLevels * kBandVeils, kSpotLevels = 32;  // its red spot,
constexpr int kEdgeTones = kSpotTones + kSpotLevels, kEdgeLevels = 32;  // the light edge of the spot
constexpr float kEdgeFrom = 0.5f, kEdgeTo = 0.75f;                   // the bands that this edge is over
constexpr int kMarsLevels = 12, kMarsShades = 21, kMarsFlat = 11;    // Mars: the ground, from dark to lit
constexpr float kMarsShade = 0.115f;                                 // from a shade to the next
constexpr int kMarsIceTones = kMarsLevels * kMarsShades;             // then its ice, a quarter of a point to all of it
constexpr int kSeaLevels = 64, kLandLevels = 36;                     // the Earth from a low orbit
constexpr int kIceTone = kSeaLevels + kLandCount * kLandLevels;
constexpr int kSmallSea = 48, kSmallLand = 10;                       // and as a globe: a coast is a part of a point
constexpr int kSmallIce = kSmallSea + kLandCount * kSmallLand * 4;
static_assert(kEdgeTones + kEdgeLevels == 256 && kMarsIceTones + 4 <= 256 && kIceTone < 256 && kSmallIce + 4 <= 256,
              "more than 256 colours");

enum Kind : uint8_t { GROUND, ICE, SPOT, EDGE, LANDS };  // LANDS and on: a Land
constexpr int kOne = 4096;                               // 1 in the noise and in what is made of it

// v from a to b as 0 to 1, in 4096ths; `gain` for 1 / (b - a).
constexpr int part_of(int v, float a, float gain) {
  const int p = int(float(v - int(a * kOne)) * gain);
  return p < 0 ? 0 : p > kOne ? kOne : p;
}

// Chance for a colour between two of a map: 64 to 191 of 256, enough to break the line between them.
inline int speck(int x, int y) {
  return 64 + int(((uint32_t(x) * 0x9E3779B1u ^ uint32_t(y) * 0x85EBCA77u) * 0xC2B2AE35u) >> 25);
}
// a (0 to 65536) as one of `count` levels: now the one below, now the one above.
inline int level_of(uint32_t a, int count, int chance) {
  return std::min(int((a * uint32_t(count - 1) + uint32_t(chance) * 256) >> 16), count - 1);
}

Rgb mixed(const Shades &shades, float k) { return pen::mixed(shades.dark, shades.light, k); }

template<size_t N> Rgb band_at(const Band (&bands)[N], float at) {
  size_t k = 0;
  while (k < N - 2 && at > bands[k + 1].at)
    k++;
  return pen::mixed(bands[k].color, bands[k + 1].color, ease((at - bands[k].at) / (bands[k + 1].at - bands[k].at)));
}

// The colour of a path that has this red.
template<size_t N> Rgb by_red(const Rgb (&path)[N], int red) {
  if (red <= path[0].r)
    return pen::scaled(path[0], float(red) / path[0].r);
  size_t k = 0;
  while (k < N - 2 && red > path[k + 1].r)
    k++;
  return pen::mixed(path[k], path[k + 1], float(red - path[k].r) / float(path[k + 1].r - path[k].r));
}

// The level of the bands of Jupiter, in quarters, by the place between the poles in 256ths: as many levels for a sharp
// edge between two bands as for a soft one of the same colours. A fine map has them all where the low orbit looks.
constexpr int kQuarters = 4 * (kBandLevels - 1);
void take_band_levels(bool fine, uint8_t (&level)[257]) {
  const int first = fine ? 56 : 0, last = fine ? 176 : 256;
  int far[257];
  far[0] = 0;
  for (int i = 1; i <= 256; i++) {
    const Rgb a = band_at(kJupiterBands, float(i) / 256), b = band_at(kJupiterBands, float(i - 1) / 256);
    const int apart = std::max({std::abs(int(a.r) - b.r), std::abs(int(a.g) - b.g), std::abs(int(a.b) - b.b)});
    far[i] = far[i - 1] + (i > first && i <= last ? 1 + 2 * apart : 0);
  }
  for (int i = 0; i <= 256; i++)
    level[i] = uint8_t(far[i] * kQuarters / far[256]);
}

}  // namespace

Light light_from(float x, float y, float z) {
  const float length = std::sqrt(x * x + y * y + z * z);
  return {x / length, y / length, z / length};
}

// ======================= the tables of a sphere =======================

Sphere::Sphere() {
  int i = 0;  // the step of the sine table that holds s
  for (int k = 0; k <= kParts; k++) {
    const float s = float(k) / kParts;
    while (i < 63 && fx::isin(i + 1) < s)
      i++;
    turn[k] = uint16_t((float(i) + (s - fx::isin(i)) / (fx::isin(i + 1) - fx::isin(i))) * 256 + 0.5f);
    const float flat = std::sqrt(1 - s * s);
    widen[k] = uint16_t(std::min(1024 / std::max(flat, 0.001f), 65535.0f));
    height[k] = uint16_t(std::sqrt(1 - s) * 4096 + 0.5f);
  }
}

float Sphere::arcsine(float s) const {
  const float at = std::min(std::fabs(s), 1.0f) * kParts;
  const int k = std::min(int(at), kParts - 1);
  const float a = (float(turn[k]) + float(turn[k + 1] - turn[k]) * (at - float(k))) / 65536;
  return s < 0 ? -a : a;
}

// ======================= noise =======================

Painter::Weave &Painter::weave_(int cells, int seed, int octaves, int kept) {
  Weave &weave = weaves_[weaves_used_++];
  weave.count = octaves;
  float weights[kOctaves], k = 0.5f, sum = 0;
  for (int i = 0; i < octaves; i++) {
    weights[i] = k;
    sum += k;
    k *= 0.55f;
  }
  for (int i = 0; i < octaves; i++) {
    Octave &octave = weave.octaves[i];
    octave.cells = int16_t(cells << i);
    octave.seed = int16_t(seed + i);
    octave.kept = int16_t(kept);
    octave.weight = uint16_t(weights[i] / sum * kOne * 65536 / 65280 + 0.5f);
    octave.at = uint16_t(lattice_used_);
    std::fill(octave.held, octave.held + kKept, int16_t(-1));
    lattice_used_ += octave.cells * kept;
  }
  return weave;
}

const uint8_t *Painter::lattice_row_(Octave &octave, int row) {
  const int slot = row & (octave.kept - 1);
  uint8_t *points = lattice_ + octave.at + slot * octave.cells;
  if (octave.held[slot] != row) {
    octave.held[slot] = int16_t(row);
    for (int i = 0; i < octave.cells; i++)
      points[i] = grain(i, row, octave.seed);
  }
  return points;
}

// The noise along a row, 0 to 4096: v, 65536 from a pole to the other; u, 65536 a turn.
void Painter::noise_(Weave &weave, uint32_t v, const uint16_t *u, uint16_t *out) {
  std::fill(out, out + count_, uint16_t(0));
  for (int o = 0; o < weave.count; o++) {
    Octave &octave = weave.octaves[o];
    const int cells = octave.cells;
    if (!fine_ && cells >= kSmallWide) {  // as fine as the points of a small map: what it is worth on the whole
      const uint16_t half = octave.weight / 2;
      for (int x = 0; x < count_; x++)
        out[x] = uint16_t(out[x] + half);
      continue;
    }
    const uint32_t y = v * uint32_t(cells) / 2;
    const int g = kEase.at[y >> 8 & 255];
    const uint8_t *above = lattice_row_(octave, int(y >> 16)), *below = lattice_row_(octave, int(y >> 16) + 1);
    for (int i = 0; i < cells; i++)  // the row between those of the lattice
      line_[i] = above[i] * (256 - g) + below[i] * g;
    line_[cells] = line_[0];
    const uint32_t weight = octave.weight;
    for (int x = 0; x < count_; x++) {
      const uint32_t place = uint32_t(u[x]) * uint32_t(cells);
      const int *here = line_ + (place >> 16);
      const int value = here[0] + ((here[1] - here[0]) * kEase.at[place >> 8 & 255] >> 8);
      out[x] = uint16_t(out[x] + (uint32_t(value) * weight >> 16));
    }
  }
}

// The same where v changes along the row, by less than the rows of the lattice that are kept.
void Painter::wavy_noise_(Weave &weave, const uint32_t *v, const uint16_t *u, uint16_t *out) {
  std::fill(out, out + count_, uint16_t(0));
  for (int o = 0; o < weave.count; o++) {
    Octave &octave = weave.octaves[o];
    const int cells = octave.cells;
    int row = -1;
    const uint8_t *above = nullptr, *below = nullptr;
    for (int x = 0; x < count_; x++) {
      const uint32_t y = v[x] * uint32_t(cells) / 2, place = uint32_t(u[x]) * uint32_t(cells);
      if (int(y >> 16) != row) {
        row = int(y >> 16);
        above = lattice_row_(octave, row);
        below = lattice_row_(octave, row + 1);
      }
      const int a = int(place >> 16), b = a + 1 == cells ? 0 : a + 1;
      const int f = kEase.at[place >> 8 & 255], g = kEase.at[y >> 8 & 255];
      const int top = above[a] * 256 + (above[b] - above[a]) * f, low = below[a] * 256 + (below[b] - below[a]) * f;
      out[x] = uint16_t(out[x] + (uint32_t(top + ((low - top) * g >> 8)) * octave.weight >> 16));
    }
  }
}

// ======================= the grounds =======================

void Painter::begin(Body body, bool fine) {
  body_ = body;
  fine_ = fine;
  count_ = fine ? kWide : kWide / 2;
  weaves_used_ = lattice_used_ = pits_used_ = 0;
  for (int x = 0; x < count_; x++)
    u_[x] = uint16_t(fine ? x * 128 : x * 256 + 64);
  std::fill(shade_, shade_ + kWide, uint16_t(256));
  int pits = 0;
  switch (body) {
    case MERCURY:
      weave_(8, 1, 5);
      pits = 190;
      break;
    case VENUS:
      weave_(6, 10, 5, kKept);
      break;
    case EARTH:
      weave_(16, 22, 5);
      weave_(64, 20, 1);
      weave_(64, 21, 1);
      weave_(12, 86, 3);  // the clouds
      weave_(14, 80, 5);
      std::fill(mask_held_, mask_held_ + kMaskKept, int16_t(-1));
      break;
    case MARS:
      weave_(6, 30, 5);
      weave_(5, 36, 3);
      pits = 40;
      break;
    case JUPITER:
      weave_(12, 40, 5);
      weave_(24, 46, 5);
      take_band_levels(fine, level_);
      break;
    case SATURN:
      weave_(8, 50, 5);
      break;
    case URANUS:
      weave_(10, 56, 5);
      break;
    case NEPTUNE:
      weave_(8, 60, 5);
      weave_(12, 66, 5);
      break;
    case PLUTO:
      weave_(7, 70, 5);
      pits = 26;
      break;
    case MOON:
      weave_(4, 90, 3);
      weave_(16, 95, 5);
      pits = 150;
      break;
    case SUN:
      weave_(48, 100, 1);
      weave_(80, 101, 1);
      weave_(10, 102, 1);
      fine_ = true;  // every octave counts
      count_ = kSunWide;
      for (int x = 0; x < count_; x++)
        u_[x] = uint16_t(x * 256 + 128);
      break;
    default:
      break;
  }
  Rng rng = rng_of(77, uint32_t(row_length(kBodies[body].key)), 5);
  for (int i = 0; i < pits; i++) {
    Pit &pit = pits_[i];
    pit.x = int16_t(fx::below(rng, kWide));
    pit.y = int16_t(14 + fx::below(rng, kHigh - 28));
    const float draw = float(fx::below(rng, 100)) / 100;
    pit.size = 2 + draw * draw * draw * 13;
    pit.wide = 1 / std::max(0.3f, sine(float(pit.y) / 2));  // wider near a pole, for a map that is as wide there
  }
  pits_used_ = pits;
}

// The craters along a row: a floor in the shade on one side, a rim in the light, what was thrown out of them.
void Painter::dig_(float y) {
  if (!pits_used_)
    return;
  std::fill(shade_, shade_ + count_, uint16_t(256));
  const float apart = fine_ ? 1 : 2, first = fine_ ? 0 : 0.5f;  // the points of the row, in those of a fine map
  constexpr float kOut = 1.35f;
  for (int i = 0; i < pits_used_; i++) {
    const Pit &pit = pits_[i];
    const float dy = (y - float(pit.y)) / pit.size;
    if (dy >= kOut || dy <= -kOut)
      continue;
    const float scale = 1 / (pit.size * pit.wide), half = std::sqrt(kOut * kOut - dy * dy) / scale;
    const int from = pen::ceil((float(pit.x) - half - first) / apart);
    const int to = pen::floor((float(pit.x) + half - first) / apart);
    for (int k = from; k <= to; k++) {
      const float dx = (float(k) * apart + first - float(pit.x)) * scale, q = dx * dx + dy * dy;
      const float light = q < 0.64f ? 0.72f + 0.12f * (dx + dy) : q < 1.1025f ? 1.2f - 0.25f * (dx + dy) : 1.06f;
      uint16_t &shade = shade_[k & (count_ - 1)];
      shade = uint16_t(float(shade) * light);
    }
  }
}

// What the points of a row are made of, at v: 65536 from a pole to the other.
void Painter::sample_(uint32_t v) {
  const float south = float(v) / 65536, y = south * kHigh;
  dig_(y);
  uint16_t *n = noises_[0], *m = noises_[1];
  switch (body_) {
    case MERCURY: {
      noise_(weaves_[0], v, u_, n);
      const int low = kMercuryGround[0].r * 256, more = kMercuryGround[1].r * 256 - low;
      for (int x = 0; x < count_; x++)
        set_(x, std::min((low + (more * n[x] >> 12)) * shade_[x] >> 8, 255 * 256));
      break;
    }
    case MOON: {
      noise_(weaves_[0], v, u_, n);
      noise_(weaves_[1], v, u_, m);
      const int low = kMoonGround[0].r * 256, more = kMoonGround[1].r * 256 - low, top = kMoonGround[2].r * 256;
      for (int x = 0; x < count_; x++) {
        const int red = low + (more * part_of(n[x], 0.38f, 5) >> 12);
        set_(x, std::min((red + ((top - red) * (m[x] >> 2) >> 12)) * shade_[x] >> 8, 255 * 256));
      }
      break;
    }
    case VENUS: {
      const float q = std::fabs(south - 0.5f);
      const uint32_t aside = uint32_t(q * q * 1.6f * 65536);
      for (int x = 0; x < count_; x++) {
        shifted_[x] = uint16_t(u_[x] + aside);
        v_[x] = uint32_t(std::max(0.0f, (south * 2.2f + 0.05f * fx::isin(u_[x] >> 7)) * 65536));
      }
      wavy_noise_(weaves_[0], v_, shifted_, n);
      for (int x = 0; x < count_; x++)
        set_(x, part_of(n[x], 0.28f, 2.2f) * 16);
      break;
    }
    case EARTH:
      sample_earth_(v);
      break;
    case MARS:
      sample_mars_(v);
      break;
    case JUPITER:
      sample_jupiter_(v);
      break;
    case SATURN:
      noise_(weaves_[0], v * 4, u_, n);
      for (int x = 0; x < count_; x++)
        set_(x, std::clamp(int(v) + (n[x] - kOne / 2) * 16 / 50, 0, 65535));
      break;
    case URANUS: {
      noise_(weaves_[0], v * 5, u_, n);
      const int base = int(ease(1 - south) * 65536);
      for (int x = 0; x < count_; x++)
        set_(x, base, part_of(n[x], 0.55f, 6) * 16);
      break;
    }
    case NEPTUNE:
      sample_neptune_(v);
      break;
    case PLUTO:
      sample_pluto_(v);
      break;
    default:
      break;
  }
}

void Painter::sample_neptune_(uint32_t v) {
  uint16_t *n = noises_[0], *m = noises_[1];
  noise_(weaves_[0], v * 4, u_, n);
  noise_(weaves_[1], v * 7, u_, m);
  constexpr int kDark = kOne * 4 / 10;  // from the spot to the darkest clouds, then up to the lightest
  const float dy = (float(v) / 65536 - 0.62f) / 0.055f;
  for (int x = 0; x < count_; x++) {
    int a = kDark + (kOne - kDark) * n[x] / kOne;
    const float dx = (float(u_[x]) / 65536 - 0.4f) * 20, q = dx * dx + dy * dy;
    if (q < 1)
      a = int(float(a) * q);
    set_(x, a * 16, part_of(m[x], 0.62f, 7) * 16);
  }
}

void Painter::sample_pluto_(uint32_t v) {
  uint16_t *n = noises_[0];
  noise_(weaves_[0], v, u_, n);
  const float south = float(v) / 65536, y = (south - 0.52f) / 0.17f, up = (y + 0.25f) * (y + 0.25f);
  const auto red = [&](int k) { return kPlutoGround[k].r * 256; };
  for (int x = 0; x < count_; x++) {
    const float dx = (float(u_[x]) / 65536 - 0.5f) * (2 / 0.17f), side = std::fabs(dx), lobe = side - 0.5f;
    const bool heart = lobe * lobe + up < 0.62f * 0.62f || (y > -0.2f && side < 1.05f - (y + 0.2f) * 0.95f);
    const int a = heart ? red(3) + ((red(4) - red(3)) * n[x] >> 12)
                  : south > 0.56f && south < 0.7f && n[x] > int(0.4f * kOne) ? red(0)
                                                                            : red(1) + ((red(2) - red(1)) * n[x] >> 12);
    set_(x, std::min(a * shade_[x] >> 8, 255 * 256));
  }
}

void Painter::sample_jupiter_(uint32_t v) {
  uint16_t *n = noises_[0], *m = noises_[1];
  noise_(weaves_[0], v * 3, u_, n);
  noise_(weaves_[1], v * 4, u_, m);
  const float south = float(v) / 65536, dy = (south - 0.635f) / 0.045f;
  for (int x = 0; x < count_; x++) {
    const float turbulence = float(n[x] - kOne / 2) * (0.05f / kOne) +
                             0.006f * fx::isin(int((uint32_t(u_[x]) * 2560 >> 16) + (v * 900 >> 16)));
    float at = south + turbulence;
    if (dy > -2 && dy < 2) {
      const float dx = (float(u_[x]) / 65536 - 0.3f) * (2 / 0.085f), q = dx * dx + dy * dy;
      if (q < 4) {
        const float e = std::sqrt(q);
        if (e < 1) {
          set_(x, int((0.5f + 0.5f * sine(e * 400)) * 65535), 0, SPOT);
          continue;
        }
        at += dy < 0 ? -0.02f * (2 - e) : 0.02f * (2 - e);
        if (e < 1.25f) {
          set_(x, int(std::clamp((at - kEdgeFrom) / (kEdgeTo - kEdgeFrom), 0.0f, 1.0f) * 65535), 0, EDGE);
          continue;
        }
      }
    }
    set_(x, int(std::clamp(at, 0.0f, 1.0f) * 65535), part_of(m[x], 0.55f, 5) * 16);
  }
}

void Painter::sample_mars_(uint32_t v) {
  uint16_t *n = noises_[0], *m = noises_[1];
  noise_(weaves_[0], v, u_, n);
  noise_(weaves_[1], v, u_, m);
  const float south = float(v) / 65536, q = std::fabs(south - 0.5f) * 2;
  // The volcanoes: where they are and their size
  constexpr float kVolcanoes[4][3] = {{0.13f, 0.4f, 0.03f}, {0.18f, 0.5f, 0.016f}, {0.165f, 0.46f, 0.016f},
                                      {0.2f, 0.46f, 0.016f}};
  for (int x = 0; x < count_; x++) {
    const float ground = float(n[x]) / kOne, east = float(u_[x]) / 65536;
    if (q > 0.86f + 0.32f * (ground - 0.5f)) {
      set_(x, 0, 0, ICE);
      continue;
    }
    // From dark (-1) to lit (1)
    float shade = -float(part_of(m[x], 0.55f, 7)) / kOne;
    shade = std::max(shade, -0.8f);
    const float pit = float(shade_[x]) / 256 - 1;
    shade += pit < 0 ? pit * 1.8f : pit * 2.5f;
    if (east > 0.2f && east < 0.4f && south > 0.49f && south < 0.58f) {  // the great canyon
      const float middle = 0.535f + 0.012f * sine(east * 900) + 0.006f * sine(east * 2700);
      const float wide = 0.012f * sine((east - 0.2f) * 640), off = std::fabs(south - middle);
      if (off < wide)
        shade = -1.28f;
      else if (off < wide + 0.006f)
        shade = 0.95f;
    }
    for (const auto &volcano : kVolcanoes) {
      const float dx = (east - volcano[0]) * 2, dy = south - volcano[1], far = dx * dx + dy * dy;
      if (far < volcano[2] * volcano[2]) {
        const float d = std::sqrt(far) / volcano[2];
        shade = d < 0.25f ? -0.7f : 1 - d + shade * d;
      }
    }
    const float level = std::clamp(shade / kMarsShade + kMarsFlat, 0.0f, float(kMarsShades - 1));
    set_(x, part_of(n[x], 0.1f, 1.25f) * 16, int(level * (65536.0f / (kMarsShades - 1))) + 1);
  }
}

// ---- the Earth ----

// A row of the mask: a bit per point, the land.
void Painter::fill_mask_(int y) {
  uint8_t *bits = mask_[y & (kMaskKept - 1)];
  mask_held_[y & (kMaskKept - 1)] = int16_t(y);
  std::memset(bits, 0, kMaskWide / 8);
  const float lat = 90 - (float(y) + 0.5f) * (180.0f / kMaskHigh);
  const auto fill = [&](const Outline &outline, bool land) {
    float crossings[kMostPoints];
    int count = 0;
    for (int i = 0, j = outline.count - 1; i < outline.count; j = i++) {
      const Point &a = outline.points[i], &b = outline.points[j];
      if ((float(a.lat) > lat) != (float(b.lat) > lat))
        crossings[count++] = float(b.lon - a.lon) * (lat - float(a.lat)) / float(b.lat - a.lat) + float(a.lon);
    }
    for (int i = 1; i < count; i++)
      for (int j = i; j > 0 && crossings[j] < crossings[j - 1]; j--)
        std::swap(crossings[j], crossings[j - 1]);
    const auto column = [](float lon) {
      return std::clamp(pen::ceil((lon + 180) * (kMaskWide / 360.0f) - 0.5f), 0, kMaskWide);
    };
    for (int i = 0; i + 1 < count; i += 2)
      for (int x = column(crossings[i]), end = column(crossings[i + 1]); x < end; x++) {
        if (land)
          bits[x >> 3] = uint8_t(bits[x >> 3] | 1 << (x & 7));
        else
          bits[x >> 3] = uint8_t(bits[x >> 3] & ~(1 << (x & 7)));
      }
  };
  for (const Outline &outline : kLands)
    fill(outline, true);
  for (const Outline &outline : kWaters)
    fill(outline, false);
}

bool Painter::land_(int x, int y) {
  if (x < 0 || y < 0 || x >= kMaskWide || y >= kMaskHigh)
    return false;
  if (mask_held_[y & (kMaskKept - 1)] != y)
    fill_mask_(y);
  return mask_[y & (kMaskKept - 1)][x >> 3] >> (x & 7) & 1;
}

void Painter::sample_earth_(uint32_t v) {
  uint16_t *n = noises_[0], *east = noises_[1], *north = noises_[2], *m = noises_[3];
  noise_(weaves_[0], v, u_, n);
  noise_(weaves_[1], v, u_, east);
  noise_(weaves_[2], v, u_, north);
  // The coasts are made rough: a point is what the outlines say up to 3.5 degrees east or west of it, 2.5 north or
  // south
  constexpr int kEast = 7 * kMaskWide * 256 / 360, kNorth = 5 * kMaskHigh * 256 / 180;  // in 256ths of the mask
  for (int x = 0; x < count_; x++) {
    const int mx = (u_[x] * 4 + (kEast * (east[x] - kOne / 2) >> 12)) >> 8;
    const int my = (int(v) * 2 - (kNorth * (north[x] - kOne / 2) >> 12)) >> 8;
    const int lon = mx * 360 / kMaskWide - 180, lat10 = 900 - my * 1800 / kMaskHigh, lat = lat10 / 10;
    if (lat < -68 || (lat > 78 && n[x] > int(0.4f * kOne))) {
      set_(x, 0, 0, ICE);
      continue;
    }
    if (!land_(mx, my)) {
      set_(x, std::clamp(n[x] * 13 / 10 - kOne / 5, 0, kOne) * 16);
      continue;
    }
    const auto in = [&](const Region &region) {
      return lon >= region.west && lon < region.east && lat >= region.south && lat < region.north;
    };
    if (std::any_of(std::begin(kSnows), std::end(kSnows), in)) {
      set_(x, std::clamp((lat10 - 600) * 65536 / 140, 0, 65536), 0, int(LANDS) + TUNDRA);
      continue;
    }
    const Land land = std::any_of(std::begin(kDeserts), std::end(kDeserts), in) ? DESERT
                      : lat > -13 && lat < 13                                   ? JUNGLE
                      : lat >= 50                                               ? FOREST
                                                                                : FIELDS;
    set_(x, n[x] * 16, 0, int(LANDS) + land);
  }

  // The clouds, stretched by the winds
  const float south = float(v) / 65536;
  const int wind = int((0.03f * sine(south * 1100) + std::fabs(south - 0.5f) * 0.35f) * 65536);
  noise_(weaves_[3], v, u_, m);
  for (int x = 0; x < count_; x++)
    shifted_[x] = uint16_t(u_[x] + wind + (m[x] * 1966 >> 12));  // 0.03 of a turn
  noise_(weaves_[4], v * 3 / 2, shifted_, m);
  for (int x = 0; x < count_; x++)
    cloud_[x] = uint8_t(std::min(part_of(m[x], 0.565f, 7), int(0.94f * kOne)) * 255 >> 12);
}

// ======================= from what they are made of to a colour =======================

// cover: how many of the four samples of a point of a small map are this ground; 4 on a fine map.
uint8_t Painter::tone_(const Matter &matter, int cover, int x, int y) const {
  const uint32_t a = fx::min(matter.a, 65535u);
  switch (body_) {
    case JUPITER: {
      if (matter.kind == SPOT)
        return uint8_t(kSpotTones + level_of(a, kSpotLevels, 128));
      if (matter.kind == EDGE)
        return uint8_t(kEdgeTones + level_of(a, kEdgeLevels, 128));
      const int k = int(a >> 8), quarters = level_[k] * 256 + (level_[k + 1] - level_[k]) * int(a & 255);
      const int level = std::min((quarters + speck(x, y) * 4) >> 10, kBandLevels - 1);
      return uint8_t(level * kBandVeils + level_of(matter.b, kBandVeils, speck(y, x)));
    }
    case URANUS:
    case NEPTUNE:
      return uint8_t(level_of(a, 256 / kVeils, speck(x, y)) * kVeils + level_of(matter.b, kVeils, speck(y, x)));
    case MARS:
      if (matter.kind == ICE)
        return uint8_t(kMarsIceTones + cover - 1);
      return uint8_t(level_of(a, kMarsLevels, speck(x, y)) * kMarsShades +
                     level_of(matter.b, kMarsShades, speck(y, x)));
    case EARTH:
      if (fine_) {
        if (matter.kind == ICE)
          return kIceTone;
        if (matter.kind == GROUND)
          return uint8_t(level_of(a, kSeaLevels, 128));
        return uint8_t(kSeaLevels + (matter.kind - LANDS) * kLandLevels + level_of(a, kLandLevels, 128));
      }
      if (matter.kind == ICE)
        return uint8_t(kSmallIce + cover - 1);
      if (matter.kind == GROUND)
        return uint8_t(level_of(a, kSmallSea, 128));
      return uint8_t(kSmallSea + ((matter.kind - LANDS) * kSmallLand + level_of(a, kSmallLand, speck(x, y))) * 4 +
                     cover - 1);
    default:  // a colour per 256th
      return uint8_t(a >> 8);
  }
}

void Painter::paint(int y, uint8_t *ground, uint8_t *clouds) {
  if (fine_) {
    sample_(uint32_t(y) * 256);
    for (int x = 0; x < kWide; x++)
      ground[x] = tone_(matter_[x], 4, x, y);
    if (clouds)
      for (int x = 0; x < kWide; x++)
        clouds[x] = uint8_t(cloud_[x] & ~kCity);
    return;
  }
  // Four samples to a point: two by two
  Matter *first = matter_ + kWide / 2;
  uint8_t *cloud = cloud_ + kWide / 2;
  sample_(uint32_t(y) * 1024 + 128);
  std::copy(matter_, matter_ + count_, first);
  std::copy(cloud_, cloud_ + count_, cloud);
  sample_(uint32_t(y) * 1024 + 640);
  for (int x = 0; x < kSmallWide; x++) {
    const Matter four[4] = {first[x * 2], first[x * 2 + 1], matter_[x * 2], matter_[x * 2 + 1]};
    // The ground that most of them are; a land, or ice, even when it is only one of them: a coast
    int kind = GROUND, most = 0, cover = 0;
    for (const Matter &matter : four) {
      const int same = int(std::count_if(four, four + 4, [&](const Matter &m) { return m.kind == matter.kind; }));
      const bool before = body_ == JUPITER ? same > most : (matter.kind != GROUND && (kind == GROUND || same > most));
      if (before || most == 0) {
        kind = matter.kind;
        most = same;
      }
      cover += matter.kind != GROUND;
    }
    Matter mean = {0, 0, uint8_t(kind)};
    for (const Matter &matter : four)
      if (matter.kind == kind) {
        mean.a += matter.a;
        mean.b += matter.b;
      }
    mean.a /= uint32_t(most);
    mean.b /= uint32_t(most);
    ground[x] = tone_(mean, std::max(cover, 1), x, y);
    if (clouds)
      clouds[x] = uint8_t((cloud[x * 2] + cloud[x * 2 + 1] + cloud_[x * 2] + cloud_[x * 2 + 1] + 2) / 4);
  }
}

void Painter::light_cities(uint8_t *clouds, int first, int rows) {
  Rng rng = rng_of(77, uint32_t(row_length(kBodies[EARTH].key)), 5);
  for (const Point &city : kCities) {
    const float cx = float(city.lon + 180) / 360 * kWide, cy = float(90 - city.lat) / 180 * kHigh;
    for (int i = 0; i < 22; i++) {
      const float angle = float(fx::below(rng, 256));
      const int one = fx::below(rng, 10), other = fx::below(rng, 10);
      const float far = float(one * other) / 12;
      const int x = pen::round(cx + far * cosine(angle)) & (kWide - 1);
      const int y = std::clamp(pen::round(cy + far * sine(angle)), 0, kHigh - 1) - first;
      if (y < 0 || y >= rows)
        continue;
      uint8_t &point = clouds[y * kWide + x];
      const int light = far < 2 ? 3 : far < 4 ? 2 : 1;
      point = uint8_t((point & ~kCity) | std::max(point & kCity, light));
    }
  }
}

// ---- the Sun ----

namespace {
constexpr int kFire = 112;     // 1 of the light of the Sun: from its dark grains, 0, to its bright ones, 1; a spot: -1
constexpr int kFireBase = 57;  // what the sum of its two maps is at -1
}  // namespace

void Painter::paint_sun(int y, uint8_t *fire, uint8_t *boil) {
  const uint32_t v = uint32_t(y) * 512 + 256;
  uint16_t *n = noises_[0], *small = noises_[1], *big = noises_[2];
  noise_(weaves_[0], v, u_, n);
  noise_(weaves_[1], v, u_, small);
  noise_(weaves_[2], v, u_, big);
  const bool spots = std::abs(int(v) - 32768) < int(0.2f * 65536);
  for (int x = 0; x < kSunWide; x++) {
    float light = float(n[x]) * (0.935f / kOne) + 0.2f * (float(big[x]) / kOne - 0.5f);
    if (spots) {
      const float dark = std::min(float(part_of(big[x], 0.8f, 9)) / kOne, 0.8f);
      light = light * (1 - dark) - dark;
    }
    fire[x] = uint8_t(std::clamp((light + 1) * kFire, 0.0f, 255.0f));
    boil[x] = uint8_t(float(small[x]) * (0.765f / kOne) * kFire);
  }
}

// ======================= the colours of the maps =======================

void Painter::take_sun_tones(uint32_t *tones) {
  for (int i = 0; i < 256; i++) {
    const float light = float(i - kFire) / kFire;
    tones[i] = pack(light < 0 ? pen::mixed(kSunFire.dark, kSunSpot, std::min(-light, 1.0f))
                              : mixed(kSunFire, std::min(light, 1.0f)));
  }
}

void Painter::take_tones(Body body, bool fine, uint32_t *tones) {
  constexpr Rgb kWhite(255, 255, 255);
  const auto up = [](int i, int count) { return float(i) / float(count - 1); };
  for (int i = 0; i < 256; i++) {
    Rgb c;
    switch (body) {
      case MERCURY:
        c = by_red(kMercuryGround, i);
        break;
      case MOON:
        c = by_red(kMoonGround, i);
        break;
      case PLUTO:
        c = by_red(kPlutoGround, i);
        break;
      case VENUS:
        c = mixed(kVenusClouds, up(i, 256));
        break;
      case SATURN:
        c = band_at(kSaturnBands, up(i, 256));
        break;
      case URANUS:
        c = pen::mixed(mixed(kUranusClouds, up(i / kVeils, 256 / kVeils)), kWhite, 0.12f * up(i % kVeils, kVeils));
        break;
      case NEPTUNE: {
        const float at = up(i / kVeils, 256 / kVeils);
        c = at < 0.4f ? pen::mixed(kNeptuneSpot, kNeptuneClouds.dark, at / 0.4f)
                      : mixed(kNeptuneClouds, (at - 0.4f) / 0.6f);
        c = pen::mixed(c, Rgb(236, 246, 255), 0.9f * up(i % kVeils, kVeils));
        break;
      }
      case MARS: {
        if (i >= kMarsIceTones) {
          c = pen::mixed(mixed(kMarsGround, 0.5f), kMarsIce, float(std::min(i - kMarsIceTones, 3) + 1) / 4);
          break;
        }
        const float shade = float(i % kMarsShades - kMarsFlat) * kMarsShade;
        c = mixed(kMarsGround, 0.1f + 0.8f * up(i / kMarsShades, kMarsLevels));
        c = shade < 0 ? pen::mixed(c, kMarsDark, -shade) : pen::mixed(c, kMarsLit, shade);
        break;
      }
      case EARTH: {
        const int sea = fine ? kSeaLevels : kSmallSea, ice = fine ? kIceTone : kSmallIce;
        if (i < sea) {
          c = mixed(kSea, up(i, sea));
        } else if (i >= ice) {
          c = fine ? kIce : pen::mixed(mixed(kSea, 0.5f), kIce, float(std::min(i - ice, 3) + 1) / 4);
        } else if (fine) {
          c = mixed(kLandColors[(i - sea) / kLandLevels], up((i - sea) % kLandLevels, kLandLevels));
        } else {
          const int level = (i - sea) / 4;
          c = pen::mixed(mixed(kSea, 0.5f), mixed(kLandColors[level / kSmallLand], up(level % kSmallLand, kSmallLand)),
                         float((i - sea) % 4 + 1) / 4);
        }
        break;
      }
      default:
        break;
    }
    tones[i] = pack(c);
  }
  if (body != JUPITER)
    return;
  uint8_t level[257];
  take_band_levels(fine, level);
  const auto veiled = [&](Rgb c, float veil) { return pack(pen::mixed(c, Rgb(255, 250, 236), veil)); };
  for (int i = 0, k = 0; i < kBandLevels; i++) {
    while (k < 256 && level[k] < 4 * i)  // the first place of this level
      k++;
    for (int veil = 0; veil < kBandVeils; veil++)
      tones[i * kBandVeils + veil] = veiled(band_at(kJupiterBands, float(k) / 256), 0.25f * up(veil, kBandVeils));
  }
  for (int i = 0; i < kSpotLevels; i++)
    tones[kSpotTones + i] = pack(mixed(kJupiterSpot, up(i, kSpotLevels)));
  for (int i = 0; i < kEdgeLevels; i++)
    tones[kEdgeTones + i] = pack(pen::mixed(
        kJupiterSpotEdge, band_at(kJupiterBands, kEdgeFrom + (kEdgeTo - kEdgeFrom) * up(i, kEdgeLevels)), 0.3f));
}

// ======================= the globes =======================

namespace {

constexpr float kDetailFrom = 4.5f, kDetailTo = 6;  // the radius at which a globe shows its map, little by little
constexpr float kFireFrom = 9, kFireTo = 13;        // the same for the Sun
constexpr float kAir = 2.2f;                        // pixels of air around a globe

// Calls row(y) for each row of a disc on the display, then dot(x, q) for its pixels: x from the middle, in 4096ths of
// the radius, q its squared distance likewise, up to 4096. dot gives the colour; the edge of the disc is smooth. row
// takes y as dot takes x.
template<typename Row, typename Dot>
void draw_disc(Pen &pen, float cx, float cy, float r, const Row &row, const Dot &dot) {
  const float scale = 65536 / r, solid = r - 0.5f;
  const int step = pen::round(scale), one = Sphere::kParts * 4;
  Pen::rows_of_disc(cx, cy, r + 0.5f, [&](int y, int left, int right) {
    const float dy = float(y) - cy, inside = solid * solid - dy * dy;
    const float half = solid > 0 && inside > 0 ? std::sqrt(inside) : -1.0f;
    const int from = half < 0 ? right + 1 : pen::ceil(cx - half), to = half < 0 ? right : pen::floor(cx + half);
    const int down = std::clamp(int(dy * scale) / 16, -one, one);
    row(down);
    int across = int((float(left) - cx) * scale);
    uint8_t *o = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, o += 3, across += step) {
      const int dx = across >> 4;
      const uint32_t c = dot(dx, std::min((dx * dx + down * down) >> 12, one));
      if (x >= from && x <= to) {
        o[0] = uint8_t(c >> 16);
        o[1] = uint8_t(c >> 8);
        o[2] = uint8_t(c);
      } else {
        const float off = float(x) - cx, cover = r + 0.5f - std::sqrt(off * off + dy * dy);
        if (cover > 0)
          Pen::blend(o, Rgb(uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)), int(std::min(cover, 1.0f) * 256));
      }
    }
  });
}

// A point of light between pixels, shared by the four around it.
void spark(Pen &pen, float x, float y, Rgb c, float k) {
  const int left = pen::floor(x), top = pen::floor(y);
  const float u = x - float(left), v = y - float(top);
  pen.add(left, top, c, int(k * (1 - u) * (1 - v) * 256));
  pen.add(left + 1, top, c, int(k * u * (1 - v) * 256));
  pen.add(left, top + 1, c, int(k * (1 - u) * v * 256));
  pen.add(left + 1, top + 1, c, int(k * u * v * 256));
}

}  // namespace

void Globes::start() {
  painter_ = std::make_unique<Painter>();
  sphere_ = std::make_unique<Sphere>();
  look_ = std::make_unique<Look>();
  maps_.assign(size_t(kPlanets + 1) * kMapBytes, 0);
  sun_.assign(size_t(kSunBytes) * 2, 0);
  tones_.assign(size_t(kPlanets + 1) * 256, 0);
  for (int planet = 0; planet <= kPlanets; planet++) {
    uint32_t *tones = tones_.data() + planet * 256;
    if (planet < kPlanets)
      Painter::take_tones(Body(MERCURY + planet), false, tones);
    else
      Painter::take_sun_tones(tones);
  }
  std::fill(std::begin(painted_), std::end(painted_), uint8_t(0));
  sun_painted_ = late_ = work_ = 0;
  missing_ = kPlanets * Painter::kSmallHigh + Painter::kSunHigh;

  for (int i = 0; i <= 512; i++) {
    const float light = std::clamp(float(i - 256) / 256 * 1.35f + 0.1f, 0.0f, 1.0f);
    look_->bright[i] = uint16_t((0.05f + 1.02f * light) * 256 + 0.5f);
    look_->lit[i] = fx::channel(light * 255);
  }
  for (int i = 0; i <= Sphere::kParts; i++) {
    const float q = float(i) / Sphere::kParts, e = std::sqrt(q);
    look_->rim[i] = uint8_t(std::clamp((e - 0.72f) * 1.5f, 0.0f, 0.45f) * 256);
    look_->ember[i] = uint8_t(q * q * e * 0.75f * 255);
  }
  const Ring &ring = kBodies[SATURN].ring;
  for (int i = 0; i < 256; i++) {
    const float far = std::sqrt((float(i) + 0.5f) / 256) * (ring.outer + 0.04f);
    const float f = (far - ring.inner) / (ring.outer - ring.inner);
    const bool gap = f > 0.6f && f < 0.68f;  // a dark division
    const float tone = std::clamp(f * 1.4f, 0.0f, 1.0f) * (f < 0.6f ? 1 : 0.72f);
    const float stripe = 0.84f + 0.14f * sine(f * 700);
    look_->rings[i] = pack(pen::scaled(mixed(kSaturnRings, tone), stripe));
    look_->dense[i] = uint8_t((gap ? 0.1f : f < 0.16f ? 0.35f : f > 0.95f ? 0.4f : 0.92f) * 255);
  }
}

void Globes::paint_rows_(int planet, int rows) {
  const Body body = Body(MERCURY + planet);
  if (painted_[planet] == Painter::kSmallHigh)
    return;
  if (painter_->body() != body)
    painter_->begin(body, false);
  for (; rows > 0 && painted_[planet] < Painter::kSmallHigh; rows--, missing_--) {
    const int y = painted_[planet]++, at = y * Painter::kSmallWide;
    painter_->paint(y, map_(planet) + at, body == EARTH ? map_(kPlanets) + at : nullptr);
  }
}

void Globes::paint_sun_rows_(int rows) {
  if (sun_painted_ == Painter::kSunHigh)
    return;
  if (painter_->body() != SUN)
    painter_->begin(SUN, false);
  for (; rows > 0 && sun_painted_ < Painter::kSunHigh; rows--, missing_--) {
    uint8_t *fire = sun_.data() + sun_painted_ * Painter::kSunWide;
    painter_->paint_sun(sun_painted_++, fire, fire + kSunBytes);
  }
}

const uint8_t *Globes::map_of_(Body body) {
  late_ += Painter::kSmallHigh - painted_[body - MERCURY];
  paint_rows_(body - MERCURY, Painter::kSmallHigh);
  return map_(body - MERCURY);
}

void Globes::paint_ahead(Body first, int work) {
  // What a row costs, from the Sun to Pluto
  constexpr uint8_t kWork[] = {1, 4, 6, 11, 6, 6, 3, 4, 6, 4};
  // In the order the first zoom needs them, whichever it goes to: the largest show their maps from the farthest
  constexpr Body kOrder[] = {SUN, SUN, JUPITER, SATURN, URANUS, NEPTUNE, VENUS, EARTH, MARS, MERCURY, PLUTO};
  if (missing_ == 0)
    return;
  work_ += work;
  for (size_t i = 0; i < std::size(kOrder); i++) {
    const Body body = i == 1 ? first : kOrder[i];
    if (body > PLUTO)
      continue;
    const int left = body == SUN ? Painter::kSunHigh - sun_painted_ : Painter::kSmallHigh - painted_[body - MERCURY];
    const int rows = std::min(left, work_ / kWork[body]);
    if (body == SUN)
      paint_sun_rows_(rows);
    else
      paint_rows_(body - MERCURY, rows);
    work_ -= rows * kWork[body];
    if (rows < left)
      return;
  }
}

void Globes::draw(Pen &pen, float cx, float cy, float r, Body body, float spin, float cloud_lead, const Light &light) {
  const BodyArt &art = kBodies[body];
  const Sphere &sphere = *sphere_;
  const Look &look = *look_;
  const float sl = sine(art.lean), cl = cosine(art.lean);
  const int sl12 = int(sl * 4096), cl12 = int(cl * 4096);
  const int lx = int(light.x * 4096), ly = int(light.y * 4096), lz = int(light.z * 4096);
  const bool air = has_air(art);
  const uint32_t air_color = pack(art.air), tint = pack(art.tint);

  // The air around it, on the side of the light
  if (air && r > 6) {
    const float strength = 0.5f * 256 * std::min((r - 6) / 2, 1.0f), solid = r - 0.5f;
    Pen::rows_of_disc(cx, cy, r + kAir, [&](int y, int left, int right) {
      const float dy = float(y) - cy, inside = solid * solid - dy * dy;
      const float half = inside > 0 ? std::sqrt(inside) : 0;
      const int from = inside > 0 ? pen::ceil(cx - half) : right + 1, to = inside > 0 ? pen::floor(cx + half) : right;
      for (int x = left; x <= right; x++) {
        if (x == from)
          x = to + 1;
        const float dx = float(x) - cx, far = std::sqrt(dx * dx + dy * dy);
        const float k = 1 - (far - r) / kAir, day = (dx * light.x + dy * light.y) / far + 0.35f;
        if (far > r + 0.5f && k > 0 && day > 0 && x <= right)
          Pen::light(pen.row(y) + x * 3, art.air, int(k * day * strength));
      }
    });
  }

  // What the light and the air make of a colour, at a place of the globe
  int down = 0;
  const auto shine = [&](uint32_t c, int dx, int q) {
    const int day = (dx * lx + down * ly + sphere.height[q >> 2] * lz) >> 16;  // -256 to 256
    const int at = std::clamp(day + 256, 0, 512);
    const uint32_t bright = look.bright[at];
    uint32_t red = fx::min((c >> 16) * bright >> 8, 255u), green = fx::min((c >> 8 & 255) * bright >> 8, 255u);
    uint32_t blue = fx::min((c & 255) * bright >> 8, 255u);
    c = red << 16 | green << 8 | blue;
    if (air && look.rim[q >> 2])
      c = between(c, between(0, air_color, look.lit[at] + 1), look.rim[q >> 2]);
    return c;
  };
  const uint32_t detail = uint32_t(std::clamp((r - kDetailFrom) / (kDetailTo - kDetailFrom), 0.0f, 1.0f) * 256);
  if (!detail) {
    draw_disc(pen, cx, cy, r, [&](int y) { down = y; }, [&](int dx, int q) { return shine(tint, dx, q); });
    return;
  }

  const uint8_t *map = map_of_(body), *clouds = body == EARTH ? map_(kPlanets) : nullptr;
  const uint32_t *tones = tones_.data() + (body - MERCURY) * 256;
  const uint32_t turned = uint32_t(int((spin - fx::floor(spin)) * 65536)) - 256;  // a map is read between its points
  const uint32_t blown = uint32_t(int((cloud_lead - fx::floor(cloud_lead)) * 65536));
  const bool shadow = art.ring.outer > 2;  // that wide rings throw on the globe
  constexpr int kLast = Painter::kSmallWide - 1;
  draw_disc(
      pen, cx, cy, r, [&](int y) { down = y; },
      [&](int dx, int q) {
        const int xr = (dx * cl12 + down * sl12) >> 12, yr = (down * cl12 - dx * sl12) >> 12;
        const int high = std::min(std::abs(yr) >> 2, Sphere::kParts), lat = sphere.turn[high] * 2;
        const int row = std::min((yr < 0 ? 32768 - lat : 32768 + lat) >> 10, Painter::kSmallHigh - 1);
        const int wide = std::min(std::abs(xr) * sphere.widen[high] >> 12, Sphere::kParts), lon = sphere.turn[wide];
        const uint32_t u = turned + uint32_t(xr < 0 ? -lon : lon);
        const uint8_t *line = map + row * Painter::kSmallWide;
        uint32_t c = between(tones[line[u >> 9 & kLast]], tones[line[((u >> 9) + 1) & kLast]], u >> 1 & 255);
        if (clouds) {
          const uint32_t w = u + blown;
          const uint8_t *sky = clouds + row * Painter::kSmallWide;
          const uint32_t f = w >> 1 & 255, cloud = sky[w >> 9 & kLast] * (256 - f) + sky[((w >> 9) + 1) & kLast] * f;
          c = between(c, 0xFFFFFF, cloud >> 8);
        }
        if (shadow && std::abs(yr + 532 + (sphere.height[q >> 2] * 41 >> 8)) < 307)
          c = c >> 1 & 0x7F7F7F;
        return shine(detail < 256 ? between(tint, c, detail) : c, dx, q);
      });
}

void Globes::draw_ring(Pen &pen, float cx, float cy, float r, Body body, const Light &light, int side) const {
  const BodyArt &art = kBodies[body];
  const Ring &ring = art.ring;
  const float sl = sine(art.lean), cl = cosine(art.lean), inv = 1 / r;
  const float outer = ring.outer + 0.04f, inner = ring.inner - 0.04f, most = outer * outer, least = inner * inner;
  const float across_x = cl, across_y = sl, along_x = -sl / ring.open, along_y = cl / ring.open;
  const float level = std::sqrt(light.x * light.x + light.z * light.z), lx = light.x / level, lz = light.z / level;
  const float a = across_x * across_x + along_x * along_x;
  const int bottom = std::min(kHeight - 1, pen::floor(cy + r * outer));
  for (int y = std::max(0, pen::ceil(cy - r * outer)); y <= bottom; y++) {
    // The pixels of the row in the ellipse of the outer edge
    const float dy = (float(y) - cy) * inv, b = dy * (across_x * across_y + along_x * along_y);
    const float c = dy * dy * (across_y * across_y + along_y * along_y) - most, square = b * b - a * c;
    if (!(square > 0))
      continue;
    const float root = std::sqrt(square);
    const int left = std::max(0, pen::ceil(cx + r * (-b - root) / a));
    const int right = std::min(kWidth - 1, pen::floor(cx + r * (-b + root) / a));
    uint8_t *o = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, o += 3) {
      const float dx = (float(x) - cx) * inv;
      const float along = dx * along_x + dy * along_y;
      if ((along < 0) != (side < 0))
        continue;
      const float across = dx * across_x + dy * across_y, q = across * across + along * along;
      if (q < least || q > most)
        continue;
      // In the shadow of the globe, whose radius is 1, on the side away from the light
      float lit = 1;
      if (across * lx + along * lz < 0) {
        const float off = std::fabs(across * lz - along * lx);
        lit = 0.16f + 0.84f * std::clamp((off - 0.9f) * 6, 0.0f, 1.0f);
      }
      const uint32_t dark = uint32_t(lit * 256);
      if (art.ring.outer <= 2) {  // a thin one
        const uint32_t color = pack(kUranusRing);
        Pen::blend(o, Rgb(uint8_t(color >> 16), uint8_t(color >> 8), uint8_t(color)), int(108 * dark >> 8));
        continue;
      }
      const int at = std::min(int(q / most * 256), 255);
      const uint32_t color = between(0, look_->rings[at], dark);
      Pen::blend(o, Rgb(uint8_t(color >> 16), uint8_t(color >> 8), uint8_t(color)), look_->dense[at]);
    }
  }
}

// ======================= the Sun =======================

// Its light around it: not where its disc will be.
void Globes::draw_glow_(Pen &pen, float cx, float cy, float r) const {
  const float far = r < 8 ? r * 3.6f : std::max(28.8f, r * 1.75f), hole = r - 1;
  uint32_t light[257];
  for (int i = 0; i <= 256; i++) {
    const float q = float(i) / 256, wide = 1 - q, near = std::max(1 - q / 0.4356f, 0.0f);
    const float one = 0.8f * wide * wide, two = 0.5f * near * near;
    light[i] = pack(Rgb(fx::channel(255 * one + 255 * two), fx::channel(130 * one + 200 * two),
                        fx::channel(30 * one + 90 * two)));
  }
  const int x16 = pen::round(cx * 16), y16 = pen::round(cy * 16), reach = int(far * far * 256);
  const uint32_t inverse = (1u << 31) / uint32_t(reach);
  Pen::rows_of_disc(cx, cy, far, [&](int y, int left, int right) {
    const int dy = y * 16 - y16;
    const auto shine = [&](int from, int to) {
      uint8_t *o = pen.row(y) + from * 3;
      int dx = from * 16 - x16, q = dx * dx + dy * dy;
      for (int x = from; x <= to; x++, o += 3) {
        const uint32_t add = light[fx::min(uint32_t(q) * inverse >> 23, 256u)];
        o[0] = uint8_t(fx::min(255u, o[0] + (add >> 16)));
        o[1] = uint8_t(fx::min(255u, o[1] + (add >> 8 & 255)));
        o[2] = uint8_t(fx::min(255u, o[2] + (add & 255)));
        q += 32 * dx + 256;
        dx += 16;
      }
    };
    const float off = float(y) - cy, square = hole * hole - off * off;
    if (square <= 0) {
      shine(left, right);
      return;
    }
    const float half = std::sqrt(square);
    shine(left, std::min(right, pen::floor(cx - half)));
    shine(std::max(left, pen::ceil(cx + half)), right);
  });
}

// Arches of fire on its edge, that rise and fall.
void Globes::draw_arches_(Pen &pen, float cx, float cy, float r, uint64_t now_ms) const {
  const float strength = std::min((r - 12) / 3, 1.0f);
  const int parts = std::clamp(int(r * 1.5f), 40, 120);
  const float swing = steps_in(now_ms, 2560);  // 0.3, then 0.9 of it: whole turns in 2560 steps
  for (int i = 0; i < 5; i++) {
    const float middle = float(i * 51 + 20) + 6 * sine(swing * 0.3f + float(i * 40));
    const float height = r * (0.2f + 0.13f * sine(swing * 0.9f + float(i * 77))), wide = float(12 + i * 2);
    for (int k = 0; k <= parts; k++) {
      const float along = float(k) / float(parts), angle = middle + (along - 0.5f) * wide;
      const float x = cosine(angle), y = sine(angle), far = r - 1 + height * sine(along * 128) * 1.1f;
      spark(pen, cx + far * x, cy + far * y, Rgb(255, 110, 50), 0.7f * strength);
      spark(pen, cx + (far - 1) * x, cy + (far - 1) * y, Rgb(255, 190, 110), 0.35f * strength);
    }
  }
}

void Globes::draw_sun(Pen &pen, float cx, float cy, float r, uint64_t now_ms) {
  draw_glow_(pen, cx, cy, r);
  if (r > 12)
    draw_arches_(pen, cx, cy, r, now_ms);

  if (cx + r < -1 || cx - r > kWidth || cy + r < -1 || cy - r > kHeight)
    return;  // only its light is on the display

  const Sphere &sphere = *sphere_;
  const uint32_t middle = pack(Rgb(255, 255, 230)), edge = pack(Rgb(255, 200, 90));  // from afar: only light
  if (r <= kFireFrom) {
    draw_disc(pen, cx, cy, r, [](int) {}, [&](int, int q) { return between(middle, edge, uint32_t(q) >> 4); });
    return;
  }
  // Its grains are the sum of two maps; the boiling moves the first one from side to side, row by row, the second one
  // up and down, column by column.
  late_ += Painter::kSunHigh - sun_painted_;
  paint_sun_rows_(Painter::kSunHigh);
  constexpr int kWide = Painter::kSunWide, kHigh = Painter::kSunHigh, kSeen = kWide / 2 + 8;
  const uint8_t *fire = sun_.data(), *boil = fire + kSunBytes;
  const uint32_t *tones = tones_.data() + kPlanets * 256;
  const uint32_t spin = uint32_t(int(steps_in(now_ms, 2500) * (65536.0f / 2500)));
  const uint32_t first = ((spin - 16384) >> 8) - 3;  // the first column that is seen, 3 less for the boiling
  const float sway = steps_in(now_ms, 128) * 2, swell = steps_in(now_ms, 2560) * 1.7f;
  int16_t up[kSeen];
  for (int i = 0; i < kSeen; i++)
    up[i] = int16_t(131 * sine(swell + float((first + uint32_t(i)) & (kWide - 1)) * 5));  // 256ths of a row
  const uint32_t fires = uint32_t(std::clamp((r - kFireFrom) / (kFireTo - kFireFrom), 0.0f, 1.0f) * 256);
  const uint32_t red = pack(kSunEdge);

  int grains[kSeen], bubbles[kSeen];  // the maps along a row of the display
  uint32_t aside = 0;
  int widen = 0;
  draw_disc(
      pen, cx, cy, r,
      [&](int y) {
        const int high = std::min(std::abs(y) >> 2, Sphere::kParts), lat = sphere.turn[high] * 2;
        widen = sphere.widen[high];
        const int v = y < 0 ? 32768 - lat : 32768 + lat, at = std::clamp((v >> 1) - 128, 0, (kHigh - 1) * 256 - 1);
        const uint8_t *above = fire + (at >> 8) * kWide, *below = above + kWide;
        for (int i = 0; i < kSeen; i++) {
          const uint32_t column = (first + uint32_t(i)) & (kWide - 1);
          grains[i] = above[column] * (256 - (at & 255)) + below[column] * (at & 255);
          const int there = std::clamp(at + up[i], 0, (kHigh - 1) * 256 - 1);
          const uint8_t *two = boil + (there >> 8) * kWide + column;
          bubbles[i] = two[0] * (256 - (there & 255)) + two[kWide] * (there & 255);
        }
        aside = uint32_t(int(262 * sine(sway + float(v) * (900.0f / 65536)))) + spin - 128 - (first << 8);
      },
      [&](int dx, int q) {
        const int wide = std::min(std::abs(dx) * widen >> 12, Sphere::kParts), lon = sphere.turn[wide];
        const uint32_t a = (aside + uint32_t(dx < 0 ? -lon : lon)) & 0xFFFF;
        const uint32_t b = (spin - 128 - (first << 8) + uint32_t(dx < 0 ? -lon : lon)) & 0xFFFF;
        const int *one = grains + (a >> 8), *other = bubbles + (b >> 8), f = int(a & 255), g = int(b & 255);
        const int light = (one[0] * (256 - f) + one[1] * f + other[0] * (256 - g) + other[1] * g) >> 16;
        uint32_t c = tones[std::clamp(light - kFireBase, 0, 255)];
        c = between(c, red, look_->ember[q >> 2]);
        return fires < 256 ? between(between(middle, edge, uint32_t(q) >> 4), c, fires) : c;
      });
}

}  // namespace orrery
}  // namespace megazillo
