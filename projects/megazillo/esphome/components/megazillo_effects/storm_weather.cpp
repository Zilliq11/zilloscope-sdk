#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "storm_weather.h"

#include <algorithm>
#include <cstdlib>

#include "../zilloscope_gfx/raster.h"
#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace storm {

using namespace zilloscope;

namespace {

// ======================= the lattice of the noise =======================

struct Lattice {
  uint8_t at[64 * 64];
};
constexpr Lattice make_lattice() {
  Lattice lattice{};
  for (uint32_t i = 0; i < 64 * 64; i++) {
    uint32_t h = (i + 1) * 0x9e3779b1u;
    h = (h ^ (h >> 15)) * 0x85ebca6bu;
    h = (h ^ (h >> 13)) * 0xc2b2ae35u;
    lattice.at[i] = uint8_t(h ^ (h >> 16));
  }
  return lattice;
}
constexpr Lattice kLattice = make_lattice();

// The row y of a noise, read at any x.
struct LatticeRow {
  const uint8_t *points;
  int shift;
  LatticeRow(int kind, int y) : points(kLattice.at + ((y + 29 * kind) & 63) * 64), shift(17 * kind) {}
  int operator[](int x) const { return points[(x + shift) & 63]; }
};

int smooth(float t) { return std::min(255, int(fx::smoothstep(t) * 256)); }  // in 256ths

// ======================= the lightning =======================

// The light of a strike, step after step.
constexpr float kFlicker[] = {1,     0.6f,  0.18f, 0.95f, 1,    0.75f, 0.55f, 0.3f, 0.62f,
                              0.42f, 0.28f, 0.2f,  0.14f, 0.1f, 0.07f, 0.05f, 0.03f};
constexpr int kFlickers = int(sizeof(kFlicker) / sizeof(kFlicker[0]));

constexpr Rgb kBoltCore(250, 250, 255), kBoltGlow(130, 150, 255);

// A branch of a bolt: broken lines that go down, from which thinner ones leave.
struct Bolt {
  Pen &pen;
  const uint8_t *tops;
  Rng rng;
  int core, thin, glow, halo;  // 256ths: the bolt itself, its branches, the light on each side, then farther

  bool hidden(int x, int y) const { return tops && x >= 0 && x < kWidth && y >= tops[x]; }
  void light(int x, int y, int k) {
    if (!hidden(x, y))
      pen.add(x, y, kBoltGlow, k);
  }
  void branch(int x, int y, int end, int lean, int thick) {
    while (y < end) {
      const int down = 2 + fx::below(rng, 4), next = x + lean + rng.range(-4, 4), below = y + down;
      if (thick > 0 && rng.below(100) < 24) {
        const int side = rng.below(2) ? 1 : -1;
        const int stop = std::min(end - 2, below + 8 + fx::below(rng, 14));
        const int away = side * (1 + fx::below(rng, 3));
        branch(next, below, stop, away, thick - 1);
      }
      for_line(x, y, next, below, [&](int i, int j) {
        if (thick == 2) {
          light(i + 1, j, glow);
          light(i - 1, j, glow);
          light(i + 2, j, halo);
          light(i - 2, j, halo);
        }
        uint8_t *q = pen.at(i, j);
        if (q && !hidden(i, j))
          Pen::blend(q, kBoltCore, thick == 2 ? core : thin);
      });
      x = next;
      y = below;
    }
  }
};

}  // namespace

// ======================= a smooth noise =======================

int noise(int kind, float x, float y) {
  const float left = fx::floor(x), above = fx::floor(y);
  const int i = int(left), u = smooth(x - left), v = smooth(y - above);
  const LatticeRow top(kind, int(above)), under(kind, int(above) + 1);
  const int a = top[i] * 256 + (top[i + 1] - top[i]) * u, b = under[i] * 256 + (under[i + 1] - under[i]) * u;
  return (a * 256 + (b - a) * v) >> 16;
}

NoiseColumns::NoiseColumns(float wide, float from) {
  const float step = 1 / wide;
  first_ = int(fx::floor(from));
  from -= float(first_);
  for (int x = 0; x < kWidth; x++) {
    const float at = float(x) * step + from;
    const int point = int(at);
    point_[x] = uint8_t(point);
    part_[x] = uint8_t(smooth(at - float(point)));
  }
}

void NoiseColumns::row(uint8_t *out, int kind, float y) const {
  const float above = fx::floor(y);
  const int v = smooth(y - above);
  const LatticeRow top(kind, int(above)), under(kind, int(above) + 1);
  int points[kPoints];
  const int count = point_[kWidth - 1] + 2;
  for (int i = 0; i < count; i++) {
    const int a = top[first_ + i];
    points[i] = a * 256 + (under[first_ + i] - a) * v;
  }
  for (int x = 0; x < kWidth; x++) {
    const int *point = points + point_[x];
    out[x] = uint8_t((point[0] * 256 + (point[1] - point[0]) * part_[x]) >> 16);
  }
}

// ======================= the lightning =======================

void Lightning::draw(uint32_t seed, uint32_t number) {
  Rng rng = rng_of(seed, number, 5);
  count = 0;
  int at = 120 + fx::below(rng, 60);
  while (at < kRound - 60 && count < kMost) {
    Strike &strike = strikes[count++];
    strike.at = int16_t(at);
    strike.x = int16_t(rng.range(20, 172));
    strike.bolt = rng.below(100) < 68;
    strike.force = fx::rangef(rng, 0.65f, 1);
    strike.id = rng.below(99999);
    if (rng.below(4) == 0)
      at += 22 + fx::below(rng, 12);  // another one at once
    else
      at += 110 + fx::below(rng, 150);
  }
}

Flash::Flash(const Lightning &lightning, int at) {
  for (int i = 0; i < lightning.count; i++) {
    const Strike &each = lightning.strikes[i];
    const int since = at - each.at;
    if (since < 0 || since >= kFlickers || kFlicker[since] * each.force <= light)
      continue;
    light = kFlicker[since] * each.force;
    age = since;
    strike = each;
  }
}

void draw_bolt(Pen &pen, const Flash &flash, int bottom, const uint8_t *tops) {
  const float light = kFlicker[flash.age];
  if (light <= 0.05f)
    return;
  Bolt bolt{pen,
            tops,
            rng_of(flash.strike.id, 1, 2),
            std::min(256, part(light * 1.4f)),
            part(light * 0.7f),
            part(light * 0.5f),
            part(light * 0.2f)};
  const int lean = bolt.rng.range(-1, 1);
  bolt.branch(flash.strike.x, 0, bottom, lean, 2);
}

Glare::Glare(const Flash &flash, const Look &look, float cloud)
    : columns_(13), dark_(part(look.dark)), bright_(part(look.bright)), height_(look.height), cloud_(cloud) {
  const float slope = 1 / float(look.reach);
  for (int x = 0; x < kWidth; x++) {
    const float away = float(std::abs(x - flash.strike.x)) * slope, near = away < 1 ? 1 - away : 0;
    light_[x] = uint8_t(part(flash.light * (look.far + look.near * (look.soft ? near * near : near))));
  }
}

void Glare::row(uint8_t *light, int y) const {
  columns_.row(light, 7, float(y) / 6 + cloud_);
  const int fade = height_ ? 256 - y * 256 / height_ : 256;
  const int dark = dark_ * fade >> 8, more = (bright_ - dark_) * fade >> 8;
  for (int x = 0; x < kWidth; x++)
    light[x] = uint8_t(std::min(255, light_[x] * (dark + (light[x] * more >> 8)) >> 8));
}

// ======================= the rain =======================

// A drop in three is near: longer, faster, brighter.
void draw_rain(Pen &pen, int at, float lean, float strength) {
  constexpr int kDrops = 120, kAround = kWidth + 40, kWay = 780;  // tenths of a row
  struct Depth {
    int speed, length, light;  // tenths of a row a step, rows, 256ths
    Rgb color;
  };
  constexpr Depth kDepths[2] = {{36, 4, part(0.62f), {120, 136, 180}}, {52, 7, 256, {190, 206, 240}}};
  const int slope = int(lean * 0.02f * 65536);  // 65536ths of a column for a tenth of a row
  const int shift = pen::round(lean * 5.4f);    // so that both sides get as much at the middle of the display
  const int light = part(strength);
  for (uint32_t i = 0; i < kDrops; i++) {
    const Depth &depth = kDepths[i % 3 == 0];
    const int way = at * depth.speed + int(hash32(i, 151) % 900) * 10;
    const int y = way % kWay - 100;
    const int x = int(hash32(uint32_t(way / kWay), i, 152) % kAround) - 20 + shift;
    const int bottom = (y + 105) / 10 - 10;
    int column = x * 65536 - y * slope + 32768;
    for (int j = 0; j < depth.length; j++, column += 10 * slope)
      if (uint8_t *q = pen.at(column >> 16, bottom - j))
        Pen::blend(q, depth.color, light * depth.light * (depth.length - j) / depth.length >> 8);
  }
}

}  // namespace storm
}  // namespace megazillo
