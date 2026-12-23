#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "fireworks.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

#include "../zilloscope/types.h"
#include "../zilloscope_gfx/raster.h"
#include "cycles.h"
#include "fireworks_art.h"
#include "pen.h"

namespace megazillo {

using namespace zilloscope;
using namespace fireworks;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kWater = 50;     // the first row of the river
constexpr int kFlash = 16;     // steps the flash of a shell lights the sky
constexpr float kCloseUp = 1.75f;  // the size of the shells of a close-up

// The parts of a show, in steps.
constexpr int kPairsFrom = 345, kFountainsFrom = 670, kFountainsStop = 880, kVolleyFrom = 915, kWillowsAt = 1134;
constexpr int kCountdownFrom = 40, kDigit = 30, kMidnight = kCountdownFrom + 5 * kDigit, kWishesFrom = 200;

constexpr float kQuarter = 64;  // of a turn, on the sine table
float cosine(float a) { return fx::wave(a + kQuarter); }

// ======================= the flight of a spark =======================

// Step by step after its shell opens: a spark slows down against the air, 1 - exp(-0.055 t) of its way made after t
// steps, and falls faster and faster up to a constant speed. By products: no exp, the same floats everywhere.
constexpr int kLast = 170;
struct Flight {
  float way[kLast + 1], fall[kLast + 1];
};
constexpr Flight make_flight() {
  constexpr float kDrag = 0.055f, kKept = 0.94648515f, kWeight = 0.019f;  // kKept: exp(-kDrag)
  Flight flight{};
  float left = 1;
  for (int t = 0; t <= kLast; t++) {
    flight.way[t] = 1 - left;
    flight.fall[t] = kWeight / kDrag * (float(t) - (1 - left) / kDrag);
    left *= kKept;
  }
  return flight;
}
constexpr Flight kFlight = make_flight();

float between_steps(const float (&table)[kLast + 1], float age) {
  if (!(age > 0))
    return table[0];
  const int step = std::min(int(std::min(age, float(kLast))), kLast - 1);
  return table[step] + (table[step + 1] - table[step]) * (std::min(age, float(kLast)) - float(step));
}

// ======================= points of light =======================

// A light to add, in whole levels, up to 511 (a point may be brighter than white: it is shared between pixels). Red and
// blue lie in one word, so that one product does both.
struct Light {
  uint32_t red_blue, green;
};
constexpr uint32_t kHalves = 64 << 16 | 64, kLevels = 511 << 16 | 511;
constexpr Light light_of(int r, int g, int b) { return {uint32_t(r) << 16 | uint32_t(b), uint32_t(g)}; }
constexpr Light light_of(Rgb c) { return light_of(c.r, c.g, c.b); }
// k 128ths of it.
constexpr Light dimmed(Light c, uint32_t k) {
  return {((c.red_blue * k + kHalves) >> 7) & kLevels, (c.green * k + 64) >> 7};
}

// Adds `part` 128ths of a light to a pixel.
inline void shine(uint8_t *q, Light c, uint32_t part) {
  const uint32_t red_blue = c.red_blue * part + kHalves, green = c.green * part + 64;
  q[0] = uint8_t(fx::min(255u, q[0] + (red_blue >> 23)));
  q[1] = uint8_t(fx::min(255u, q[1] + (green >> 7)));
  q[2] = uint8_t(fx::min(255u, q[2] + ((red_blue >> 7) & 511)));
}

// A point of light between pixels, shared by the four around it. Its place is in 128ths of a pixel.
inline void dot(Pen &pen, int x, int y, Light c) {
  const int left = x >> 7, top = y >> 7;
  const uint32_t u = uint32_t(x) & 127, v = uint32_t(y) & 127;
  const uint32_t both = u * v >> 7, right = u - both, below = v - both, here = 128 - u - below;
  if (uint32_t(left) < uint32_t(kWidth - 1) && uint32_t(top) < uint32_t(kHeight - 1)) {
    uint8_t *q = pen.row(top) + left * 3;
    shine(q, c, here);
    shine(q + 3, c, right);
    shine(q + kWidth * 3, c, below);
    shine(q + kWidth * 3 + 3, c, both);
    return;
  }
  const auto edge = [&](int i, int j, uint32_t part) {
    if (uint8_t *q = pen.at(i, j))
      shine(q, c, part);
  };
  edge(left, top, here);
  edge(left + 1, top, right);
  edge(left, top + 1, below);
  edge(left + 1, top + 1, both);
}

// A large and soft light over the sky.
struct Glow {
  float x, y, r;
  int red, green, blue;
};

}  // namespace

// ======================= the show =======================

namespace fireworks {

float way(float age) { return between_steps(kFlight.way, age); }
float fall(float age) { return between_steps(kFlight.fall, age); }
bool alive(int kind, float age) { return age >= 0 && age < float(kKinds[kind].life) * 1.05f; }

void write_show(std::vector<Shell> &show, uint32_t seed, uint32_t number, bool close_up, bool new_year) {
  show.clear();
  Rng rng = rng_of(seed, number, 1);
  // The kinds are drawn like cards: all of them pass before one comes back.
  uint8_t pack[SALUTE];
  int cards = 0;
  const auto draw = [&]() {
    if (!cards)
      for (; cards < SALUTE; cards++)
        pack[cards] = uint8_t(cards);
    const int card = fx::below(rng, cards);
    const uint8_t kind = pack[card];
    std::copy(pack + card + 1, pack + cards, pack + card);
    cards--;
    return int(kind);
  };
  const auto colors = [&](int kind) {
    const Kind &k = kKinds[kind];
    return k.colors[k.color_count > 1 ? fx::below(rng, k.color_count) : 0];
  };
  const auto height = [&]() { return close_up ? 20 + fx::below(rng, 18) : 13 + fx::below(rng, 9); };
  const auto add = [&](int at, int x, int y, int kind, float size, const Colors *chosen) {
    Shell shell;
    shell.at = int16_t(at);
    shell.kind = uint8_t(kind);
    shell.first = -1;
    shell.from = float(x + fx::below(rng, 17) - 8);
    shell.x = float(x);
    shell.y = float(y);
    shell.size = size * kKinds[kind].size * (close_up ? kCloseUp : 1.0f);
    const Colors pair = chosen ? *chosen : colors(kind);
    shell.young = pair.first;
    shell.old = pair.second;
    shell.seed = hash32(seed, number, uint32_t(show.size()), 9);
    show.push_back(shell);
  };

  // One at a time, after the wishes of a new year.
  for (int t = new_year ? 330 : 16; t < 330;) {
    const int x = 28 + fx::below(rng, 136), kind = draw(), y = height();
    add(t, x, y, kind, 1, nullptr);
    t += 34 + fx::below(rng, 16);
  }
  // In pairs, the same on both sides, and now and then another one in the middle.
  for (int t = new_year ? 400 : kPairsFrom; t < 660;) {
    const int kind = draw();
    const Colors pair = colors(kind);
    const int x = 24 + fx::below(rng, 42);
    add(t, x, 17, kind, 1, &pair);
    add(t, kWidth - 1 - x, 17, kind, 1, &pair);
    if (fx::below(rng, 2)) {
      const int middle = draw(), y = height();
      add(t + 12, 96, y, middle, 1.1f, nullptr);
    }
    t += 56 + fx::below(rng, 14);
  }
  // Over the fountains.
  for (int t = 690; t < 900;) {
    const int x = 20 + fx::below(rng, 152), kind = draw(), y = height();
    add(t, x, y, kind, 0.85f, nullptr);
    t += 20 + fx::below(rng, 10);
  }
  // The volley.
  for (int t = kVolleyFrom, i = 0; t < 1120; i++) {
    const int kind = kVolley[fx::below(rng, int(std::size(kVolley)))];
    const int x = 16 + (i * 67 + fx::below(rng, 24)) % 160;
    const float size = 0.9f + float(fx::below(rng, 25)) / 100;
    const int y = height();
    add(t, x, y, kind, size, nullptr);
    if (i % 4 == 3) {
      const int side = 20 + fx::below(rng, 152), high = 8 + fx::below(rng, 20);
      add(t + 5, side, high, SALUTE, 1, nullptr);
    }
    t += 11 + fx::below(rng, 6);
  }
  // Five willows side by side, the one in the middle first, among salutes.
  constexpr int kDelays[5] = {8, 4, 0, 4, 8};
  for (int i = 0; i < 5; i++)
    add(kWillowsAt + kDelays[i], 20 + i * 38, close_up ? 18 : 12, WILLOW, 1.15f, nullptr);
  for (int i = 0; i < 9; i++)
    add(1128 + i * 3, 12 + i * 21, 10 + i * 7 % 16, SALUTE, 1, nullptr);
}

// ======================= the shapes of the shells =======================

Aim aim(int kind, uint32_t seed, int spark) {
  const Kind &k = kKinds[kind];
  const int part = k.part, rest = spark - part;
  const float i = float(spark), n = float(k.sparks);
  const uint32_t hash = hash32(seed, uint32_t(spark), 4);
  // Sparks spread evenly over a ball seen from the side, `count` of them.
  const auto ball = [&](int count, float radius) {
    const float z = 1 - 2 * (i + 0.5f) / float(count), around = std::sqrt(1 - z * z);
    const float a = i * 97.79f;  // the golden angle
    const float r = radius * (0.93f + float(hash32(seed, uint32_t(spark), 3) % 100) / 700);
    return Aim{around * cosine(a) * r, z * r};
  };
  // On a circle, flattened then leaned by up to an eighth of a turn.
  const auto ring = [&](float turn, float radius, float flat) {
    const int lean = int(hash32(seed, 2) % 64) - 32;
    const float c = fx::icos(lean), s = fx::isin(lean), x = cosine(turn) * radius, y = fx::wave(turn) * flat;
    return Aim{x * c - y * s, x * s + y * c};
  };
  switch (kind) {
    case RING:
      if (rest >= 0) {
        const float a = float(rest) * 256 / float(k.sparks - part);
        return {cosine(a) * 0.36f, fx::wave(a) * 0.36f};
      }
      return ring(i * 256 / float(part), 1, 0.25f + float(hash32(seed, 1) % 50) / 100);
    case SATURN:
      if (rest < 0)
        return ball(part, 0.62f);
      return ring(float(rest) * 256 / float(k.sparks - part), 1.12f, 0.3f);
    case HEART: {
      const float a = i * 256 / n, s = fx::wave(a);
      return {s * s * s,
              0.3125f * cosine(2 * a) + 0.125f * cosine(3 * a) + 0.0625f * cosine(4 * a) - 0.8125f * cosine(a)};
    }
    case STAR: {
      const auto corner = [](int j) {  // ten of them, far and near
        const float a = float(j) * 25.6f, r = j & 1 ? 0.42f : 1.0f;
        return Aim{fx::wave(a) * r, -cosine(a) * r};
      };
      const int side = spark * 10 / k.sparks;
      const float along = i * 10 / n - float(side);
      const Aim a = corner(side), b = corner(side + 1);
      return {a.x + (b.x - a.x) * along, a.y + (b.y - a.y) * along};
    }
    case SMILE: {
      if (rest < 0)
        return {cosine(i * 256 / float(part)), fx::wave(i * 256 / float(part))};
      if (rest < 8)  // the eyes, two columns of two sparks each
        return {(rest < 4 ? -0.36f : 0.36f) + (rest & 1 ? 0.05f : -0.05f), -0.28f + (rest & 2 ? 0.12f : -0.12f)};
      const float a = 14 + float(rest - 8) * 100 / float(k.sparks - part - 9);
      return {cosine(a) * 0.6f, fx::wave(a) * 0.56f};
    }
    case PALM: {  // upwards
      const float a = 128 + 128 * (i + 0.5f) / n + float(hash % 9) - 4;
      return {cosine(a) * (0.9f + float(hash % 30) / 100), fx::wave(a) * (0.75f + float(hash % 25) / 100)};
    }
    case SPIRAL: {
      const float r = 0.18f + 0.82f * float(spark >> 2) / (n / 4), a = float(spark & 3) * 64 + r * 120;
      return {cosine(a) * r, fx::wave(a) * r};
    }
    case WILLOW: {
      const Aim round = ball(k.sparks, 1);
      return {round.x, round.y * 0.8f - 0.22f};
    }
    case CROSS:
      return ball(k.sparks, 0.75f);
    default:
      return ball(k.sparks, 1);
  }
}

}  // namespace fireworks

// ======================= the effect =======================

struct FireworksEffect::Moment {
  uint64_t step;  // since the effect started
  float part;     // of that step gone by: 0 at the speed 1
  int at;         // the step of the show
  float t;        // the same with its part
};

FireworksEffect::FireworksEffect(const Params &params)
    : new_year_(param_bool(params, "new_year", false)),
      close_up_(param_bool(params, "close_up", false)),
      pace_(params) {}

void FireworksEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  show_.clear();
  show_.reserve(96);
  sparks_.clear();
  sparks_.reserve(1200);  // 10 KB, more than a show ever keeps (tests/fireworks_show_test.cpp)
  open_.clear();
  open_.reserve(32);
  for (int y = 0; y < kHeight; y++)
    rows_[y] = close_up_ ? pen::mixed(Rgb(2, 2, 8), Rgb(6, 5, 18), float(y) / kHeight)
                         : pen::mixed(Rgb(4, 5, 20), Rgb(24, 18, 50), std::min(1.0f, float(y) / kWater));
  for (int i = 0; i < kStars; i++) {
    const uint32_t hash = hash32(seed_, uint32_t(i), 33);
    stars_[i] = {uint8_t(hash32(seed_, uint32_t(i), 31) % kWidth),
                 uint8_t(hash32(seed_, uint32_t(i), 32) % uint32_t(close_up_ ? kHeight : 44)), uint8_t(1 + hash % 3),
                 uint8_t(hash)};
  }
  build_town_();
  for (int d = 0; d < kWaterRows; d++)
    for (int a = 0; a < 256; a++)
      waver_[d][a] = int8_t(fx::round_js(fx::isin(a) * (0.5f + float(d) * 0.16f)));
}

// Houses side by side, some with a gable, then the clock tower and the church in front of them.
void FireworksEffect::build_town_() {
  std::fill(std::begin(roofs_), std::end(roofs_), uint8_t(kWater - 3));
  windows_.clear();
  if (close_up_)
    return;
  uint32_t house = 0;
  for (int x = -4; x < kWidth;) {
    const uint32_t hash = hash32(seed_, house++, 21);
    const int wide = 6 + int(hash % 11), top = kWater - 5 - int((hash >> 6) % 8);
    const bool gable = (hash >> 12) % 3 == 0;
    for (int i = std::max(0, -x); i < wide && x + i < kWidth; i++)
      roofs_[x + i] = uint8_t(top - (gable ? std::max(0, 3 - std::abs(i - wide / 2)) : 0));
    for (int y = top + 2; y < kWater - 2; y += 3)
      for (int i = 1; i < wide - 1; i += 2) {
        const int column = x + i;
        if (column < 0 || column >= kWidth || (column >= 57 && column <= 65) || (column >= 107 && column <= 128))
          continue;
        if (hash32(seed_, uint32_t(column), uint32_t(y)) % 5 >= 2)
          continue;
        const uint32_t own = hash32(seed_, uint32_t(column), uint32_t(y), 1);
        windows_.push_back({uint8_t(column), uint8_t(y), uint8_t(own % 11), own % 7 == 0});
      }
    x += wide;
  }
  constexpr uint8_t kTower[9] = {29, 29, 27, 24, 22, 24, 27, 29, 29};
  std::copy(std::begin(kTower), std::end(kTower), roofs_ + 57);
  constexpr uint8_t kChurch[7] = {37, 36, 35, 29, 35, 36, 37};
  std::copy(std::begin(kChurch), std::end(kChurch), roofs_ + 108);
  std::fill(roofs_ + 115, roofs_ + 128, uint8_t(42));
}

void FireworksEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t time = pace_.at(elapsed_ms) * 256 / kStepMs;  // in 256ths of a step
  Moment now;
  now.step = time >> 8;
  now.part = float(uint32_t(time & 255)) / 256;
  now.at = int(now.step % kShowSteps);
  now.t = float(now.at) + now.part;
  const uint32_t number = uint32_t(now.step / kShowSteps);
  if (show_.empty() || number != number_) {
    write_show(show_, seed_, number, close_up_, new_year_);
    number_ = number;
    open_.clear();
  }
  throw_sparks_(now.t);

  Pen pen(canvas.data());
  points_ = 0;
  float light[3] = {0, 0, 0};  // that the flashes throw on the town
  sky_(pen, now, light);
  shells_(pen, now);
  if (new_year_)
    words_(pen, now);
  if (close_up_)
    return;
  town_(pen, now, light);
  fountains_(pen, now);
  water_(pen, now);
}

// Works out the sparks of the shells that open, once, and forgets those of the shells that are gone.
void FireworksEffect::throw_sparks_(float t) {
  const auto is_open = [&](const Shell &shell) { return alive(shell.kind, t - float(shell.at + kRise)); };
  size_t used = 0, kept = 0;
  for (const uint8_t index : open_) {
    Shell &shell = show_[index];
    if (!is_open(shell)) {
      shell.first = -1;
      continue;
    }
    const size_t count = size_t(kKinds[shell.kind].sparks);
    if (size_t(shell.first) != used)
      std::copy(sparks_.begin() + shell.first, sparks_.begin() + shell.first + int(count), sparks_.begin() + int(used));
    shell.first = int(used);
    used += count;
    open_[kept++] = index;
  }
  open_.resize(kept);
  sparks_.resize(used);
  for (size_t index = 0; index < show_.size(); index++) {
    Shell &shell = show_[index];
    if (shell.first >= 0 || !is_open(shell))
      continue;
    shell.first = int(sparks_.size());
    open_.push_back(uint8_t(index));
    for (int i = 0; i < kKinds[shell.kind].sparks; i++) {
      const Aim to = aim(shell.kind, shell.seed, i);
      sparks_.push_back({int16_t(fx::round_js(to.x * 4096)), int16_t(fx::round_js(to.y * 4096)),
                         hash32(shell.seed, uint32_t(i), 4)});
    }
  }
}

// The night, lit by the shells that have just opened, and its stars. The large lights of a close-up are soft enough
// for one value per 2 x 2 pixels, summed before anything is written.
void FireworksEffect::sky_(Pen &pen, const Moment &now, float (&light)[3]) const {
  constexpr int kMostGlows = 24;
  constexpr float kLarge = 40;
  Glow glows[kMostGlows];  // the large ones first
  int large = 0, small = kMostGlows;
  for (const Shell &shell : show_) {
    const float age = now.t - float(shell.at + kRise);
    if (!(age >= 0 && age < kFlash) || large == small)
      continue;
    const float left = 1 - age / kFlash, k = left * left, strength = 0.3f * k;
    light[0] += float(shell.young.r) * k;
    light[1] += float(shell.young.g) * k;
    light[2] += float(shell.young.b) * k;
    const float reach = shell.size * 1.5f;
    glows[reach >= kLarge ? large++ : --small] = {shell.x,
                                                  shell.y,
                                                  reach,
                                                  int(float(shell.young.r) * strength),
                                                  int(float(shell.young.g) * strength),
                                                  int(float(shell.young.b) * strength)};
  }
  for (float &channel : light)
    channel = std::min(channel, 255.0f);

  const int bottom = close_up_ ? kHeight : kWater;
  int cells[kWidth / 2][3];
  for (int y = 0; y < bottom; y += 2) {
    bool lit = false;
    for (int i = 0; i < large; i++) {
      const Glow &glow = glows[i];
      // In sixteenths of a pixel, from the middle of the cells.
      const int x16 = pen::round(glow.x * 16) - 8, dy = y * 16 + 8 - pen::round(glow.y * 16);
      const int reach = int(glow.r * glow.r * 256), square = reach - dy * dy;
      if (square <= 0)
        continue;
      const int half = int(std::sqrt(float(square)));
      const int left = std::max(0, (x16 - half + 31) >> 5), right = std::min(kWidth / 2 - 1, (x16 + half) >> 5);
      if (left > right)
        continue;
      if (!lit)
        std::memset(cells, 0, sizeof(cells));
      lit = true;
      const uint32_t inverse = (1u << 31) / uint32_t(reach);
      int dx = left * 32 - x16, q = dx * dx + dy * dy;
      for (int cell = left; cell <= right; cell++) {
        const int part = pen::kFall.at[uint32_t(q) * inverse >> 24];
        cells[cell][0] += glow.red * part;
        cells[cell][1] += glow.green * part;
        cells[cell][2] += glow.blue * part;
        q += 64 * dx + 1024;
        dx += 32;
      }
    }
    for (int row = y; row < y + 2; row++) {
      const Rgb c = rows_[row];
      if (!lit) {
        pen.span(0, kWidth - 1, row, c);
        continue;
      }
      uint8_t *p = pen.row(row);
      for (const auto &cell : cells) {
        p[0] = p[3] = uint8_t(std::min(255, c.r + ((cell[0] + 128) >> 8)));
        p[1] = p[4] = uint8_t(std::min(255, c.g + ((cell[1] + 128) >> 8)));
        p[2] = p[5] = uint8_t(std::min(255, c.b + ((cell[2] + 128) >> 8)));
        p += 6;
      }
    }
  }
  for (int i = small; i < kMostGlows; i++)
    pen.glow(glows[i].x, glows[i].y, glows[i].r, glows[i].red, glows[i].green, glows[i].blue);

  for (const Star &star : stars_) {
    const int k = int(256 * (0.22f + 0.16f * fx::isin(int(uint32_t(now.step) * star.rate + star.phase))));
    const Rgb dark = rows_[star.y];
    uint8_t *q = pen.row(star.y) + star.x * 3;  // in place of the sky: the light of the shells stays
    q[0] = pen::byte(q[0] - dark.r + (190 * k >> 8));
    q[1] = pen::byte(q[1] - dark.g + (205 * k >> 8));
    q[2] = pen::byte(q[2] - dark.b + (255 * k >> 8));
  }
}

void FireworksEffect::point_(Pen &pen, float x, float y, Rgb color, float strength) {
  dot(pen, pen::round(x * 128), pen::round(y * 128), dimmed(light_of(color), uint32_t(pen::round(strength * 128))));
  points_++;
}

void FireworksEffect::shells_(Pen &pen, const Moment &now) {
  for (const Shell &shell : show_) {
    const float age = now.t - float(shell.at);
    if (shell.first >= 0)
      burst_(pen, shell, age - kRise);
    else if (age >= 0 && age < kRise)
      rise_(pen, shell, age);
  }
}

// A shell that goes up: a white point and its orange tail. A salute only shows at the end of its way.
void FireworksEffect::rise_(Pen &pen, const Shell &shell, float age) {
  if (shell.kind == SALUTE && age < kRise - 8)
    return;
  const float ground = close_up_ ? kHeight + 4 : kWater;
  for (int j = 0; j < 9; j++) {
    const float u = (age - float(j) * 0.7f) / kRise;
    if (u < 0)
      break;
    const float up = 1 - (1 - u) * (1 - u);
    float x = shell.from + (shell.x - shell.from) * u;
    if (j)
      x += (float(hash32(shell.seed, uint32_t(int(age) - j), 5) % 100) / 100 - 0.5f) * float(j) * 0.18f;
    point_(pen, x, ground + (shell.y - ground) * up, j ? kOrange : kWhite, (1 - float(j) / 9) * (j ? 0.55f : 1.0f));
  }
}

// A shell that has opened. What its sparks share is worked out once: for each point of their trails, the way made, the
// fall and the light; a point then costs two products for its place, two for its colour. All in integers: places in
// 128ths of a pixel, aims in 4096ths, ages in 1024ths of a life, lights in 128ths.
void FireworksEffect::burst_(Pen &pen, const Shell &shell, float age) {
  constexpr int kMostPoints = 20 * 3 / 2 + 1;  // of a trail, in a close-up (kinds_fit)
  struct Point {
    int way, y;        // from the middle of the shell for an aim of 1; the row of a spark that would only fall
    uint32_t light;        // of its colour
    uint32_t fresh, gone;  // the same light for the willow: of its colour, and of its embers
  };
  const Kind &kind = kKinds[shell.kind];
  const int step = int(age);
  const int trail = close_up_ ? kind.trail * 3 / 2 : kind.trail;
  const float span = shell.size * 1.06f * 128;
  Point trails[kMostPoints];
  int count = 0;
  for (; count <= trail; count++) {
    const float then = age - float(count * kind.gap);
    if (then < 0)
      break;
    const float left = 1 - float(count) / float(trail + 1), k = count ? 0.8f * left * left : 1.7f;
    const int light = pen::round(k * 128), fresh = pen::round(k * left * 128);
    trails[count] = {pen::round(way(then) * span), pen::round((shell.y + fall(then) * kind.sink) * 128),
                     uint32_t(light), uint32_t(fresh), uint32_t(light - fresh)};
  }
  const int x0 = pen::round(shell.x * 128);
  const int bottom = ((close_up_ ? kHeight + 4 : kWater) + 1) * 128;  // nothing shows below

  // The arms of the cross, once its sparks have split.
  const bool split = shell.kind == CROSS && age > 20;
  int split_way = 0, split_y = 0, arms[3] = {0, 0, 0};
  if (split) {
    split_way = pen::round(way(20) * span);
    split_y = pen::round((shell.y + fall(20) * kind.sink + fall(age) - fall(20)) * 128);
    for (int j = 0; j < 3; j++)
      arms[j] = pen::round(way(age - 20 - float(j * 2)) * shell.size * 0.42f * 128);
  }

  const bool embers = shell.kind == WILLOW, burns = embers || shell.kind == PALM;
  const uint32_t scaled_age = uint32_t(age * 1024 * 400);
  const int white = age < 7 ? int(age * 256 / 7) : 256;  // how far from the white of the opening
  const Rgb young = shell.young, old = shell.old;
  const Spark *spark = &sparks_[size_t(shell.first)];
  int points = 0;
  for (int i = 0; i < kind.sparks; i++, spark++) {
    const uint32_t hash = spark->hash;
    // The part of its life gone by: a spark lives 0.8 to 1.05 times the life of its kind.
    const int gone = int(scaled_age / (uint32_t(kind.life) * (320 + (hash >> 8) % 100)));
    if (gone >= 1024)
      continue;
    uint32_t strength = 128;
    if (gone > 563) {  // it fades from 0.55 on
      const uint32_t left = uint32_t(1024 - gone) * 256 / 461;
      strength = left * (90 + (166 * left >> 8)) >> 9;
    }
    int aged;  // from its first colour to the second
    if (burns)
      aged = std::clamp((gone * 11 / 10 - 410) >> 2, 0, 256);
    else if (kind.part)
      aged = shell.kind != SMILE && i >= kind.part ? 256 : 0;
    else {
      const int s = std::clamp(gone - 328, 0, 256);
      aged = s * s * (768 - 2 * s) >> 16;
    }
    int r = young.r + ((old.r - young.r) * aged >> 8), g = young.g + ((old.g - young.g) * aged >> 8),
        b = young.b + ((old.b - young.b) * aged >> 8);
    if (white < 256) {
      r = kWhite.r + ((r - kWhite.r) * white >> 8);
      g = kWhite.g + ((g - kWhite.g) * white >> 8);
      b = kWhite.b + ((b - kWhite.b) * white >> 8);
    }
    bool wink = false;  // a white spark, at the head of its trail
    if (embers) {  // half of the willow's end white, the others twinkle
      wink = gone > 563 && (hash >> 31 || ((hash >> 3) + uint32_t(step)) % 9 < 2);
    } else if (shell.kind == STROBE) {  // half of the strobe's blink, white, the others stay
      if (age > 14) {
        if (!(hash >> 31) && ((hash >> 5) + uint32_t(step)) % 11 > 2)
          continue;
        wink = true;
      }
      if (gone < 819)
        strength = 128;
    } else if (shell.kind == CRACKLE && gone > 614) {
      if (hash32(hash, uint32_t(step), 6) % 9 == 0) {  // a flash around it, rather above
        const int x = x0 + (spark->x * trails[0].way >> 12) + (int(hash % 5) - 2) * 128;
        const int y = trails[0].y + (spark->y * trails[0].way >> 12) + (int((hash >> 4) % 9) - 6) * 128;
        dot(pen, x, y, dimmed(light_of(kWhite), 166));
        points++;
      }
      if (gone > 768)
        continue;
    }

    if (split) {
      const int x = x0 + (spark->x * split_way >> 12), y = split_y + (spark->y * split_way >> 12);
      const int c = int(fx::icos(int(hash & 63)) * 4096), s = int(fx::isin(int(hash & 63)) * 4096);
      const int turns[4][2] = {{c, s}, {-s, c}, {-c, -s}, {s, -c}};
      for (int j = 0; j < 3; j++) {
        const Light arm = dimmed(j ? light_of(old) : light_of(r, g, b), strength * uint32_t(3 - j) / 3);
        for (const auto &turn : turns)
          dot(pen, x + (turn[0] * arms[j] >> 12), y + (turn[1] * arms[j] >> 12), arm);
      }
      points += 12;
      continue;
    }

    const Light color = dimmed(light_of(r, g, b), strength), ember = dimmed(light_of(old), strength);
    for (int j = 0; j < count; j++) {
      const Point &point = trails[j];
      const int y = point.y + (spark->y * point.way >> 12);
      if (y > bottom)
        continue;
      Light light;
      if (!j && wink) {
        light = dimmed(dimmed(light_of(kWhite), strength), point.light);
      } else if (embers) {
        light.red_blue = ((color.red_blue * point.fresh + ember.red_blue * point.gone + kHalves) >> 7) & kLevels;
        light.green = (color.green * point.fresh + ember.green * point.gone + 64) >> 7;
      } else {
        light = dimmed(color, point.light);
      }
      if (!(light.red_blue | light.green))  // nothing left, nor for the next ones
        break;
      dot(pen, x0 + (spark->x * point.way >> 12), y, light);
      points++;
    }
  }
  points_ += points;
}

// ======================= the new year =======================

// The countdown, a white flash at midnight, then the wishes, a word after the other.
void FireworksEffect::words_(Pen &pen, const Moment &now) {
  if (now.at >= kCountdownFrom && now.at < kMidnight) {
    const int digit = (now.at - kCountdownFrom) / kDigit;
    const char text[2] = {kCountdown[digit], 0};
    word_(pen, text, kCountdownMiddle, 21, 4, now.t - float(kCountdownFrom + digit * kDigit), 16,
          kCountdownColors[digit], uint32_t(digit));
  }
  for (int i = 0; i < int(std::size(kWishes)); i++)
    word_(pen, kWishes[i].text, kWishes[i].middle, 14, 2, now.t - float(kWishesFrom + i * 14), 110 - i * 8,
          kWishes[i].color, uint32_t(50 + i));
  const float flash = (now.t - kMidnight) * 0.04f;
  if (flash >= 0 && flash < 0.4f)
    pen.veil(0, 0, kWidth, close_up_ ? kHeight : kWater, kWhite, int((0.4f - flash) * 256));
}

// A word of sparks: they fly from its middle, stay for `hold` steps, then fall one after the other.
// gap: pixels between two sparks; from 3 on, a spark is a square with a bright corner.
void FireworksEffect::word_(Pen &pen, const char *text, int middle, int row, int gap, float age, int hold, Rgb color,
                            uint32_t seed) {
  if (age < 0 || age > float(hold + 46))
    return;
  const int left = middle - (row_length(text) * 6 - 1) * gap / 2, step = int(age);
  const float made = way(age * 4);
  uint32_t spark = 0;
  for (int n = 0; text[n]; n++) {
    const Letter *letter = std::find_if(std::begin(kLetters), std::end(kLetters),
                                        [&](const Letter &one) { return one.key == text[n]; });
    if (letter == std::end(kLetters))
      continue;
    for (int cell = 0; cell < 35; cell++) {
      const int u = cell % 5, v = cell / 5;
      if (letter->rows[v][u] != '#')
        continue;
      const uint32_t hash = hash32(seed, spark++, 41);
      const float falling = std::max(0.0f, age - float(hold + int(hash % 12))), k = 1 - falling / 36;
      if (k <= 0)
        continue;
      float x = float(left + (n * 6 + u) * gap), y = float(row + (v - 3) * gap);  // its place in the word
      if (made <= 0.985f || falling > 0) {
        x = float(middle) + (x - float(middle)) * made;
        y = float(row) + (y - float(row)) * made + falling * falling * 0.016f;
      }
      // One in nine sparkles.
      const bool sparkles = (falling > 0 ? hash32(hash, uint32_t(step), 42) : hash + uint32_t(step >> 1)) % 9 == 0;
      point_(pen, x, y, age < 5 ? kWhite : color, sparkles ? 1.6f : 1.05f * k);
      if (gap > 2 && k > 0.2f) {
        point_(pen, x + 1, y, color, k * 0.5f);
        point_(pen, x, y + 1, color, k * 0.5f);
        point_(pen, x + 1, y + 1, color, k * 0.5f);
      }
    }
  }
}

// ======================= the town =======================

// The big wheel, the houses against the sky, their windows, the clock, the quay and its lamps. The shells light them.
void FireworksEffect::town_(Pen &pen, const Moment &now, const float (&light)[3]) {
  const auto lit = [&](Rgb c, float k) {
    return Rgb(fx::channel(float(c.r) + light[0] * k), fx::channel(float(c.g) + light[1] * k),
               fx::channel(float(c.b) + light[2] * k));
  };
  const auto line = [&](float x0, float y0, float x1, float y1, Rgb c) {
    const auto put = [&](int x, int y) { pen.put(x, y, c); };
    for_line(pen::round(x0), pen::round(y0), pen::round(x1), pen::round(y1), put, 64);
  };

  constexpr float kHubX = 160.5f, kHubY = 34.5f;
  constexpr Rgb kCabins[4] = {kPink, kCyan, kLemon, kViolet};
  const float turn = (float(uint32_t(now.step % 5120)) + now.part) * 0.35f;  // 7 whole turns in 5120 steps
  line(kHubX, kHubY, 154, kWater, Rgb(40, 38, 70));
  line(kHubX, kHubY, 167, kWater, Rgb(40, 38, 70));
  for (int i = 0; i < 6; i++) {
    const float a = turn + float(i) * 256 / 6;
    line(kHubX, kHubY, kHubX + cosine(a) * 11, kHubY + fx::wave(a) * 11, Rgb(34, 32, 66));
  }
  const int chase = int(now.step >> 4 & 3);
  for (int i = 0; i < 24; i++) {
    const float a = turn + float(i) * 256 / 24;
    point_(pen, kHubX + cosine(a) * 11.5f, kHubY + fx::wave(a) * 11.5f, kCabins[(i + chase) & 3], 0.75f);
  }

  const Rgb wall = lit(Rgb(9, 9, 24), 0.07f), roof = lit(Rgb(22, 20, 44), 0.3f);
  for (int x = 0; x < kWidth; x++) {
    const int top = roofs_[x];
    uint8_t *q = pen.row(top) + x * 3;
    Pen::write(q, roof);
    for (int y = top + 1; y < kWater - 1; y++)
      Pen::write(q += kWidth * 3, wall);
  }
  const int hour = int(now.step / 64 % 11);  // a window in eleven is dark, never the same for long
  for (const Window &window : windows_)
    if ((window.turn + hour) % 11)
      pen.put(window.x, window.y, window.cold ? Rgb(140, 190, 230) : Rgb(220, 160, 80));

  pen.disc(61, 33, 3.2f, Rgb(214, 190, 130));
  const float before = new_year_ ? std::clamp((kMidnight - now.t) / (5 * kDigit), 0.0f, 1.0f) : 0.4f;
  const float hand = -kQuarter - before * 40;
  line(61, 33, 61 + float(pen::round(cosine(hand) * 2)), 33 + float(pen::round(fx::wave(hand) * 2)), Rgb(30, 24, 40));
  line(61, 33, 61, 31, Rgb(30, 24, 40));

  pen.span(0, kWidth - 1, kWater - 1, lit(Rgb(30, 26, 40), 0.12f));
  for (int x = 5; x < kWidth; x += 13) {
    pen.put(x, kWater - 3, Rgb(255, 210, 130));
    pen.glow(float(x), kWater - 3, 3, Rgb(255, 180, 90), 0.25f);
  }
}

void FireworksEffect::fountains_(Pen &pen, const Moment &now) {
  constexpr int kDrops = 74, kFlight = 46;  // the steps a drop is in the air
  if (now.at <= kFountainsFrom || now.at >= kFountainsStop + kFlight)
    return;
  for (int f = 0; f < 3; f++) {
    const int going = now.at - kFountainsFrom - f * 10;
    if (going < 0)
      continue;
    const Rgb color = kFountains[(f + now.at / 78) % 3];
    for (int i = 0; i < kDrops; i++) {
      const uint32_t hash = hash32(seed_, uint32_t(i), uint32_t(51 + f));
      const int late = int(hash % kFlight), step = (going + late) % kFlight;
      if (going < late || now.at - step > kFountainsStop)
        continue;
      const float a = float(step) + now.part;
      const float y = float(kWater - 1) - (float((hash >> 8) % 100) / 260 + 0.95f) * a + a * a * 0.0215f;
      if (y > kWater)
        continue;
      const float x = float(40 + f * 56) + (float((hash >> 16) % 200) / 100 - 1) * a * 0.3f;
      point_(pen, x, y, step < 6 ? kWhite : color, 1 - a / 52);
    }
  }
}

// The river: each row takes a row of the picture above, higher and higher, moved by the waves; then the three barges
// the shells leave from.
void FireworksEffect::water_(Pen &pen, const Moment &now) const {
  const int wave = pen::floor((float(uint32_t(now.step % 1280)) + now.part) * 2.2f);  // 11 whole turns in 1280 steps
  uint8_t ripples[kWidth];
  for (int x = 0; x < kWidth; x++)
    ripples[x] = uint8_t(pen::round(fx::isin(int(uint32_t(now.step)) + x * 5) * 14));
  const int glint = int((now.step >> 2) % 57);
  for (int d = 0; d < kWaterRows; d++) {
    const int source = kWater - 1 - pen::round(float(d) + float(d * d) * 0.19f);
    const uint8_t *near = pen.row(source), *far = pen.row(std::max(0, source - 1));
    uint8_t *row = pen.row(kWater + d), *q = row;
    const int angle = d * 47 + wave;
    for (int x = 0; x < kWidth; x++, q += 3) {
      const int from = std::clamp(x + waver_[d][(angle + ripples[x]) & 255], 0, kWidth - 1) * 3;
      const uint8_t *a = near + from, *b = far + from;
      q[0] = uint8_t((std::max(a[0], b[0]) * 159 + 640) >> 8);
      q[1] = uint8_t((std::max(a[1], b[1]) * 164 + 1152) >> 8);
      q[2] = uint8_t((std::max(a[2], b[2]) * 184 + 3200) >> 8);
    }
    // Glints, one every 19 columns on two rows out of three.
    int first = 0;
    while (first < 19 && (first * 3 + d * 41 + glint) % 57 >= 2)
      first++;
    if (first < 19)
      for (int x = first; x < kWidth; x += 19)
        for (int i = 0; i < 3; i++)
          row[x * 3 + i] = uint8_t(std::min(255, row[x * 3 + i] * 5 / 4));
  }
  constexpr Rgb kLamps[3] = {kRed, kLemon, kGreen};
  for (int i = 0; i < 3; i++) {
    const int x = 40 + i * 56;
    pen.rect(x - 4, kWater, 9, 2, Rgb(12, 10, 20));
    pen.rect(x - 2, kWater - 1, 5, 1, Rgb(18, 16, 28));
    if ((now.step + uint64_t(x)) % 40 < 22)
      pen.put(x - 4, kWater - 1, kLamps[i]);
  }
}

void register_fireworks(Registry &registry) { registry.effects().add<FireworksEffect>("fireworks"); }

}  // namespace megazillo
