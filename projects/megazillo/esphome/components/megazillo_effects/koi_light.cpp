#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "koi_light.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace koi {

using namespace zilloscope;

namespace {

constexpr int kBits = 12;  // of a part of a colour here: 4096 for the whole of it
constexpr int kWhole = 1 << kBits;
int fine(float k) { return pen::round(k * kWhole); }

// From the first of two steps to the second, up, and down again at the end of a stay: `fade` steps each.
float stay(int from, int to, int fade, float t) {
  return fx::smoothstep(float(from), float(from + fade), t) * (1 - fx::smoothstep(float(to - fade), float(to), t));
}

}  // namespace

float turned(const Turn &turn, float t) { return fx::smoothstep(float(turn.from), float(turn.to), t); }

// ======================= the hour =======================

Light light_of(Style style, float t) {
  if (style != Style::CYCLING) {
    const Hour &hour = style == Style::DAY ? kNoon : kMidnight;
    return {hour.red, hour.green, hour.blue, style == Style::DAY ? 1.0f : 0.0f, 1, {4, 5, 1}, 0};
  }
  int i = 0;
  while (i + 2 < kHourCount && t >= float(kHours[i + 1].at))
    i++;
  const Hour &a = kHours[i], &b = kHours[i + 1];
  const float k = (t - float(a.at)) / float(b.at - a.at);
  Light light;
  light.red = a.red + (b.red - a.red) * k;
  light.green = a.green + (b.green - a.green) * k;
  light.blue = a.blue + (b.blue - a.blue) * k;
  light.day = std::clamp((light.green - kNightGreen) / (kDayGreen - kNightGreen), 0.0f, 1.0f);
  light.open = turned(kLiliesOpen, t) * (1 - turned(kLiliesClose, t));
  // The shadows go round with the sun, from the right to the left. They go out before those of the moon come, on the
  // other side, and the same before the sun is back.
  const float across = std::clamp((t - 100) / 1250, 0.0f, 1.0f), strong = 0.25f + 0.75f * light.day;
  if (t < float(kSunSets.to))
    light.shade = {7 - 14 * across, 4, strong * (1 - turned(kSunSets, t))};
  else if (t < float(kMoonSets.to))
    light.shade = {2, 4, 0.25f * turned(kMoonRises, t) * (1 - turned(kMoonSets, t))};
  else
    light.shade = {7, 4, strong * turned(kSunRises, t)};
  // Not eased here: the mist eases its own edges
  const auto straight = [t](const Turn &turn) {
    return std::clamp((t - float(turn.from)) / float(turn.to - turn.from), 0.0f, 1.0f);
  };
  light.mist = std::max(1 - straight(kMistGoes), straight(kMistComes));
  return light;
}

// ======================= the lanterns =======================

int lanterns_of(Style style, uint32_t seed, uint32_t number, float t, Lantern (&lanterns)[kLanterns]) {
  Rng rng = rng_of(seed, number, 101);
  int count = 0;
  for (int i = 0; i < kLanterns; i++) {
    const float k = float(i);
    const int right = rng.range(-12, 12);
    const int down = int(rng.below(30));
    Lantern lantern;
    lantern.x = float(34 + i * 62 + right) + 6 * fx::wave(t * 0.4f + k * 80);
    lantern.y = float(18 + down) + 4 * fx::wave(t * 0.33f + k * 50);
    lantern.flame = 0.92f + 0.08f * fx::wave(t * 7 + k * 60) + 0.05f * fx::wave(t * 17 + k * 9);
    lantern.lit = 1;
    if (style == Style::DAY)
      continue;
    if (style == Style::CYCLING) {  // one after the other: from an edge, lit once it is there, then to the other edge
      const float at = t - k * 55, leaves = t - k * 45;
      const float far = 1 - fx::smoothstep(1270, 1460, at), gone = fx::smoothstep(2270, 2460, leaves);
      if (far >= 1 || gone >= 1)
        continue;
      lantern.x += 20 * (gone - far);
      lantern.y += (i & 1 ? 62.0f : -62.0f) * (far - gone);
      lantern.lit = fx::smoothstep(1400, 1440, t - k * 60) * (1 - fx::smoothstep(2330, 2390, t - k * 40));
    }
    lanterns[count++] = lantern;
  }
  return count;
}

namespace {

// As Band::glow(), 15 pixels around the middle of a pixel: the left and the right of a row are the same.
void draw_halo(Band &pen, int x, int y, Rgb c, float k) {
  constexpr int kRadius = 15, kReach = kRadius * kRadius;
  constexpr uint32_t kInverse = (1u << 31) / (kReach * 256) * 256;
  const uint32_t both = uint32_t(float(c.r) * k) | uint32_t(float(c.b) * k) << 16, green = uint32_t(float(c.g) * k);
  const int bottom = std::min(y + kRadius, pen.bottom());
  for (int row = std::max(y - kRadius + 1, pen.top()); row < bottom; row++) {
    const int down = (row - y) * (row - y);
    uint8_t *const middle = pen.row(row) + x * 3;
    for (int away = 0; down + away * away < kReach; away++) {
      const uint32_t fall = pen::kFall.at[uint32_t(down + away * away) * kInverse >> 24];
      const uint32_t more = both * fall + 0x00800080;  // red and blue, 16 bits each: no more than 255 x 256 + 128
      const int red = int(more >> 8 & 255), more_green = int((green * fall + 128) >> 8), blue = int(more >> 24);
      const auto lit = [=](uint8_t *q) {
        q[0] = uint8_t(std::min(255, q[0] + red));
        q[1] = uint8_t(std::min(255, q[1] + more_green));
        q[2] = uint8_t(std::min(255, q[2] + blue));
      };
      if (uint32_t(x + away) < uint32_t(kWidth))
        lit(middle + away * 3);
      if (away && uint32_t(x - away) < uint32_t(kWidth))
        lit(middle - away * 3);
    }
  }
}

}  // namespace

void draw_lanterns(Band &pen, const Light &light, const Lantern *lanterns, int count) {
  constexpr Inks kInks = make_inks(kLanternInks);
  const Drawing art = drawing(kLantern);
  for (int i = 0; i < count; i++) {
    const Lantern &lantern = lanterns[i];
    const int x = pen::round(lantern.x), y = pen::round(lantern.y);
    if (!pen.near(float(y), 16))
      continue;
    if (lantern.lit > 0)
      draw_halo(pen, x, y, kLanternGlow, 0.55f * lantern.flame * lantern.lit);
    // Its paper shines, or it is seen by the light of the hour
    const float seen = 0.5f + 0.5f * std::max(lantern.lit, std::min(1.0f, light.green));
    const int k = pen::round((0.42f + 0.58f * lantern.lit) * seen * 256);
    pen.letters(art, x - art.w / 2, y - art.h / 2, [&](uint8_t *q, uint8_t letter) {
      const Rgb c = kInks.of[letter];
      Band::write(q, Rgb(uint8_t(c.r * k >> 8), uint8_t(c.g * k >> 8), uint8_t(c.b * k >> 8)));
    });
  }
}

// ======================= the hour over the display =======================

namespace {

constexpr float kReach = 2300;  // of a lantern: the square of the pixels that its light goes, a little less up and down
constexpr int kPairs = kWidth / 2;  // squares of two pixels by two have the same light from the lanterns
constexpr int kGlowBits = 7;        // of that light: 128 for the whole of a lantern
constexpr int kGlows = Tables::kGlows;  // more light than the last one is the same: all that is there is white
static_assert(kGlows == 2 << kGlowBits);

// Adds the light of a lantern along two rows to that of the others, and widens [left, right) to what it reaches: in
// pairs of pixels, the light in 4096ths.
void add_lantern(uint16_t *glow, int y, const Lantern &lantern, int strength, int &left, int &right) {
  const float dy = (float(y) + 0.5f - lantern.y) * 1.15f, square = kReach - dy * dy;
  if (square <= 0)
    return;
  const float half = std::sqrt(square) / 2, middle = (lantern.x - 0.5f) / 2;
  const int from = std::max(0, pen::ceil(middle - half)), to = std::min(kPairs, pen::floor(middle + half) + 1);
  if (from >= to)
    return;
  // 1 - d^2 / reach in 2^24ths, from a pair to the next by its differences
  constexpr float kUnit = 4 * 16777216 / kReach;
  const float dx = float(from) - middle;
  int near = int((half * half - dx * dx) * kUnit), slope = -int((2 * dx + 1) * kUnit);
  constexpr int kCurve = int(2 * kUnit);
  for (int i = from; i < to; i++, near += slope, slope -= kCurve) {
    const int k = std::max(near, 0) >> (24 - kBits);
    glow[i] = uint16_t(glow[i] + ((k * k >> kBits) * strength >> kBits));
  }
  left = std::min(left, from);
  right = std::max(right, to);
}

}  // namespace

// Rounded once: the light of the hour changes slowly, a channel goes from a level to the next one by itself.
Sky::Sky(Tables &tables, const Light &light, const Lantern (&lanterns)[kLanterns], int count, float rain)
    : tables_(tables), lanterns_(lanterns) {
  const float dark = 1 - light.day * 0.8f;  // a lantern does little by day
  for (int i = 0; i < kLanterns; i++) {
    const bool shines = i < count && lanterns[i].lit > 0;
    strength_[i] = shines ? fine(lanterns[i].flame * lanterns[i].lit * dark) : 0;
    lit_ += shines;
  }
  nothing_ = light.red == 1 && light.green == 1 && light.blue == 1 && !lit_ && rain <= 0;
  if (nothing_)
    return;
  const int hour[3] = {fine(light.red), fine(light.green), fine(light.blue)};
  const int keep = 256 - pen::round(rain * 256), shade[3] = {kRainShade.r * (256 - keep), kRainShade.g * (256 - keep),
                                                             kRainShade.b * (256 - keep)};
  for (int c = 0; c < 3; c++) {
    const int each = keep * hour[c];
    int level = shade[c] * hour[c] + (1 << (kBits + 7));
    for (int i = 0; i < 256; i++, level += each)
      tables.plain[c][i] = uint8_t(std::min(255, level >> (kBits + 8)));
  }
  if (!lit_)
    return;
  // Near the lanterns, what the sky of the shower adds is the same as far from them: a level or two less than it should
  const int lamp[3] = {fine(kLanternRed), fine(kLanternGreen), fine(kLanternBlue)};
  for (int c = 0; c < 3; c++)
    over_[c] = (shade[c] * hour[c] >> 8) + (1 << (kBits - 1));
  safe_ = 0;
  for (int i = 0; i < kGlows; i++) {
    const auto times = [&](int c) { return uint16_t((hour[c] + (lamp[c] * i >> kGlowBits)) * keep >> 8); };
    const Tables::Times &all = tables.times[i] = {times(0), times(1), times(2), 0};
    const auto fits = [this](int by, int c) { return (255 * by + over_[c]) >> kBits <= 255; };
    if (safe_ == i << (kBits - kGlowBits) && fits(all.red, 0) && fits(all.green, 1) && fits(all.blue, 2))
      safe_ = (i + 1) << (kBits - kGlowBits);
  }
}

// Squares of two pixels by two, from the one at q. Few of them, close to a lantern, take more light than they had: only
// there a channel may go over 255.
void Sky::draw_near_(uint8_t *q, const uint16_t *glow, int pairs) const {
  const Tables::Times *const times = tables_.times;
  const int red_over = over_[0], green_over = over_[1], blue_over = over_[2];
  const uint32_t safe = uint32_t(safe_);
  uint8_t *p = q + 3 * kWidth;
  for (const uint16_t *const end = glow + pairs; glow != end; q += 6, p += 6) {
    uint32_t level = *glow++;
    if (level < safe) {
      const Tables::Times &by = times[level >> (kBits - kGlowBits)];
      const uint32_t red = by.red, green = by.green, blue = by.blue;
      const auto lit = [&](uint8_t *to) {
        to[0] = uint8_t((to[0] * red + uint32_t(red_over)) >> kBits);
        to[1] = uint8_t((to[1] * green + uint32_t(green_over)) >> kBits);
        to[2] = uint8_t((to[2] * blue + uint32_t(blue_over)) >> kBits);
      };
      lit(q);
      lit(q + 3);
      lit(p);
      lit(p + 3);
    } else {
      level = std::min(level >> (kBits - kGlowBits), uint32_t(kGlows - 1));
      const Tables::Times &by = times[level];
      const auto lit = [&](uint8_t *to) {
        to[0] = uint8_t(std::min(255, (to[0] * by.red + red_over) >> kBits));
        to[1] = uint8_t(std::min(255, (to[1] * by.green + green_over) >> kBits));
        to[2] = uint8_t(std::min(255, (to[2] * by.blue + blue_over) >> kBits));
      };
      lit(q);
      lit(q + 3);
      lit(p);
      lit(p + 3);
    }
  }
}

void Sky::draw(Band &pen) const {
  if (nothing_)
    return;
  const uint8_t *const red = tables_.plain[0], *const green = tables_.plain[1], *const blue = tables_.plain[2];
  const auto away = [=](uint8_t *q, int pairs) {
    for (; pairs > 0; pairs--, q += 6) {
      q[0] = red[q[0]];
      q[1] = green[q[1]];
      q[2] = blue[q[2]];
      q[3] = red[q[3]];
      q[4] = green[q[4]];
      q[5] = blue[q[5]];
    }
  };
  uint16_t glow[kPairs];
  for (int y = pen.top(); y < pen.bottom(); y += 2) {
    int left = kPairs, right = 0;
    if (lit_) {
      std::memset(glow, 0, sizeof(glow));
      for (int i = 0; i < kLanterns; i++)
        if (strength_[i] > 0)
          add_lantern(glow, y, lanterns_[i], strength_[i], left, right);
    }
    if (left >= right)
      left = right = kPairs;
    uint8_t *const q = pen.row(y);
    for (int row = 0; row < 2; row++) {
      away(q + row * 3 * kWidth, left);
      away(q + row * 3 * kWidth + right * 6, kPairs - right);
    }
    draw_near_(q + left * 6, glow + left, right - left);
  }
}

// ======================= in the water: the sun, the moon =======================

namespace {

// A disc in bands, that the waves move and cut.
void draw_orb(Band &pen, float x, float y, int radius, Rgb c, float strength, float t) {
  const int k = pen::round(strength * 256);
  if (k <= 0)
    return;
  for (int v = -radius; v <= radius; v++) {
    const int row = pen::round(y + float(v));
    if (!pen.has(row))
      continue;
    const float half = std::sqrt(float(radius * radius - v * v));
    const int middle = pen::round(x + 1.7f * fx::wave(float(v) * 30 + t * 4));
    const int left = std::max(pen::floor(-half), -middle), right = std::min(pen::floor(half), kWidth - 1 - middle);
    int turn = pen::floor((float(v) * 44 - t * 5) * 256) + left * 768;
    uint8_t *q = pen.row(row) + (middle + left) * 3;
    for (int u = left; u <= right; u++, q += 3, turn += 768)
      if (fx::isin(turn >> 8) > -0.72f)
        Band::blend(q, c, k);
  }
}

}  // namespace

void draw_orbs(Band &pen, Style style, uint32_t number, float t) {
  if (style == Style::DAY)
    return;
  if (style == Style::NIGHT) {
    const Orb &moon = kOrbs[sizeof(kOrbs) / sizeof(kOrbs[0]) - 1];
    draw_orb(pen, float(160 - int(number % 3) * 60), moon.y, moon.radius, moon.color, moon.strength, t);
    return;
  }
  for (const Orb &orb : kOrbs) {
    const float k = stay(orb.from, orb.to, orb.fade, t);
    if (k <= 0)
      continue;
    const float since = t - float(orb.from), x = orb.x + since * orb.to_x;
    const float y = orb.y + since * orb.to_y - orb.rise * fx::wave(128 * since / float(orb.to - orb.from));
    if (!(orb.glow == Rgb()))
      pen.glow(x, y, float(orb.radius) * 3.4f, orb.glow, 0.5f * orb.strength * k);
    draw_orb(pen, x, y, orb.radius, orb.color, orb.strength * k, t);
  }
}

// ======================= the fireflies =======================

void draw_dot(Band &pen, float x, float y, Rgb c, float k) {
  if (!pen.near(y, 2))
    return;
  const float left = fx::floor(x), top = fx::floor(y), u = x - left, v = y - top;
  const int i = int(left), j = int(top);
  pen.add(i, j, c, pen::round(256 * k * (1 - u) * (1 - v)));
  pen.add(i + 1, j, c, pen::round(256 * k * u * (1 - v)));
  pen.add(i, j + 1, c, pen::round(256 * k * (1 - u) * v));
  pen.add(i + 1, j + 1, c, pen::round(256 * k * u * v));
}

void draw_fireflies(Band &pen, Style style, float t) {
  const float awake = style == Style::NIGHT ? 1.0f : style == Style::DAY ? 0.0f : stay(1540, 2360, 120, t);
  if (awake <= 0)
    return;
  for (int i = 0; i < 12; i++) {
    const float n = float(i), y = 32 + 34 * fx::wave(t * 0.43f + n * 97);
    if (!pen.near(y, 4))
      continue;
    const float k = fx::wave(t * 3 + n * 50) * awake;
    if (k <= 0)
      continue;
    const float x = 96 + 100 * fx::wave(t * 0.31f + n * 61) + 9 * fx::wave(t * 1.7f + n * 20);
    pen.glow(x, y, 3, kFireflyGlow, 0.7f * k);
    draw_dot(pen, x, y, kFirefly, k);
  }
}

// ======================= the mist =======================

void Drift::begin(float wide, float high, float x, uint32_t kind, int share) {
  inverse_ = 1 / high;
  first_ = int(x);
  kind_ = kind;
  share_ = share;
  row_ = -2;  // none yet
  for (int i = 0; i < kPlaces; i++) {
    const float at = x + float(kApart * i) / wide;
    const int column = int(at);
    column_[i] = uint8_t(column - first_);
    part_[i] = uint8_t(std::min(255, int(fx::smoothstep(at - float(column)) * 256)));
  }
  edges_ = column_[kPlaces - 1] + 2;
}

float Drift::draw_(int column, int row) const {
  return float(hash32(110 + kind_, uint32_t(first_ + column), uint32_t(row)) & 1023) * (1.0f / 1023);
}

void Drift::take_row(int y) {
  const float at = float(y) * inverse_ + 40;
  const int row = int(at);
  const float down = fx::smoothstep(at - float(row));
  if (row != row_) {  // a few rows share theirs
    for (int i = 0; i < edges_; i++) {
      above_[i] = row == row_ + 1 ? below_[i] : draw_(i, row);
      below_[i] = draw_(i, row + 1);
    }
    row_ = row;
  }
  for (int i = 0; i < edges_; i++)
    edge_[i] = int((above_[i] + (below_[i] - above_[i]) * down) * float(share_));
}

// It drifts the same way before and after midnight.
Mist::Mist(Tables &tables, float mist, float t) : tables_(tables), none_(mist <= 0) {
  if (none_)
    return;
  if (t > float(kDaySteps) / 2)
    t -= float(kDaySteps);
  constexpr int kLevels = Tables::kVeils;
  constexpr int kAll = (kLevels - 1) * 256, kQuick = kAll * 35 / 100;  // the share of each noise
  slow_.begin(22, 11, t * 0.012f + 40, 121, kAll - kQuick);
  quick_.begin(9, 6, 90 - t * 0.02f, 122, kQuick);
  whole_ = true;
  for (int i = 0; i < kLevels; i++) {
    const float n = float(i) / (kLevels - 1), k = fx::smoothstep(std::clamp(mist * 2 - n, 0.0f, 1.0f));
    const Rgb c = pen::scaled(pen::mixed(kMist[0], kMist[1], 0.35f + 0.65f * n), k);
    const auto over = [](int channel) { return uint16_t(channel * 256 + 128); };
    tables.veils[i] = {uint16_t(256 - pen::round(k * 256)), over(c.r), over(c.g), over(c.b)};
    whole_ &= !tables.veils[i].keep;
    if (tables.veils[i].keep < 256 || !(c == Rgb()))
      clear_ = (i + 1) * 256 + 3;  // 3: the steps between two places are rounded down
  }
}

void Mist::draw(Band &pen) {
  if (none_)
    return;
  const auto &veils = tables_.veils;
  const auto cover = [&](uint8_t *q, int level) {
    const Tables::Veil &veil = veils[level];
    const int keep = veil.keep;
    q[0] = uint8_t((q[0] * keep + veil.r) >> 8);
    q[1] = uint8_t((q[1] * keep + veil.g) >> 8);
    q[2] = uint8_t((q[2] * keep + veil.b) >> 8);
  };
  for (int y = pen.top(); y < pen.bottom(); y++) {
    slow_.take_row(y);
    quick_.take_row(y);
    uint8_t *q = pen.row(y);
    // The noise from a place to the next one, by equal steps
    static_assert(Drift::kApart == 4);
    int here = slow_.at(0) + quick_.at(0);
    for (int i = 1; i < Drift::kPlaces; i++, q += 12) {
      const int next = slow_.at(i) + quick_.at(i), step = (next - here) >> 2;
      if (std::min(here, next) >= clear_) {
        here = next;
        continue;
      }
      cover(q, here >> 8);
      cover(q + 3, (here + step) >> 8);
      cover(q + 6, (here + 2 * step) >> 8);
      cover(q + 9, (here + 3 * step) >> 8);
      here = next;
    }
  }
}

}  // namespace koi
}  // namespace megazillo
