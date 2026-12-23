#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "train.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>

#include "../zilloscope/types.h"
#include "../zilloscope_gfx/raster.h"
#include "cycles.h"
#include "pen.h"
#include "tour.h"
#include "train_art.h"
#include "train_scenery_art.h"

namespace megazillo {

using namespace zilloscope;
using namespace train;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kHorizon = 22, kRail = 46;  // rows
constexpr int kStretch = 1150;            // steps a stretch of country lasts, at the speed of its train
constexpr int kSpan = 1500;               // pixels: a bridge, or none, over each
constexpr int kSky = kHorizon + 4;        // rows the colours of the sky are spread over
constexpr int kDayMs = 240000;
constexpr float kNightHour = 0.85f;       // the city's, a place in the day

// ======================= the trains =======================

constexpr Rgb kWarm(255, 206, 110), kCold(226, 240, 255);  // lit windows

struct Smoke {
  int back, up;           // the chimney, from the nose and from the rail
  float bright, dull;     // the greys of its puffs
};
struct Rods {
  int first, last, piston;  // the wheels they join and the cylinder, in the columns of the engine
};
// From the nose: up to two engines or tenders, then coaches; twin: the engine again at the other end, turned around.
struct Composition {
  const Car *head[2];
  const Car *coach;  // none: wagons drawn at random
  int coaches;
  bool twin;
  int speed;            // in tenths of a pixel per step, at the rails
  int lamp_x, lamp_y;   // the head lamp, from the nose and from the rail
  Rgb panes;
  Rgb wheels;           // the large ones and their spokes
  int wire, arm;        // the wire's height over the rail, 0 for none; the pantograph, from the nose
  bool smooth;          // it never bounces
  Smoke smoke;          // up 0 for none
  int fumes[2];         // of a diesel
  Rods rods;            // piston 0 for none
};
constexpr Rgb kSteel(96, 98, 112);
constexpr Composition kCompositions[TrainRide::kTrains] = {
    {{&kEngineCar, &kTenderCar}, &kCoachCar, 5, false, 26, -1, 9, kWarm, {176, 60, 48}, 0, 0, false,
     {7, 21, 250, 160}, {}, {6, 26, 38}},
    {{&kBulletCar, nullptr}, &kBulletCoachCar, 5, true, 70, -3, 4, kCold, kSteel, 21, 44, true, {}, {}, {}},
    {{&kDieselCar, &kDieselCar}, nullptr, 11, false, 18, -1, 10, kWarm, kSteel, 0, 0, false, {}, {17, 32}, {}},
    {{&kNightCar, nullptr}, &kSleeperCar, 6, false, 32, -1, 6, kWarm, kSteel, 25, 14, false, {}, {}, {}},
    {{&kFrontierCar, &kWoodCar}, &kWagonCar, 4, false, 22, -7, 14, kWarm, {190, 44, 36}, 0, 0, false,
     {13, 22, 170, 90}, {}, {7, 17, 32}},
    {{&kMetroCar, nullptr}, &kMetroMiddleCar, 3, true, 30, -1, 5, kCold, kSteel, 22, 30, false, {}, {}, {}},
};
constexpr const Car *kWagons[6] = {&kBoxesCar, &kBoxesCar, &kTankCar, &kHopperCar, &kLogsCar, &kBoxesCar};

// ======================= the light of the hour =======================

struct Tone {
  float r, g, b;
};
constexpr Tone tone(Rgb c) { return {float(c.r), float(c.g), float(c.b)}; }
Tone mixed(Tone a, Tone b, float k) { return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; }
Tone scaled(Tone c, float k) { return {c.r * k, c.g * k, c.b * k}; }
Rgb whole(Tone c) { return Rgb(fx::channel(c.r), fx::channel(c.g), fx::channel(c.b)); }

struct Day {
  float hour;
  Tone top, middle, low;  // the sky, down to the horizon
  Tone light;             // on things, 1 at noon
  float night;            // 0 to 1
};
constexpr Day kHours[] = {
    {0, {8, 12, 44}, {16, 24, 70}, {38, 50, 104}, {0.27f, 0.34f, 0.62f}, 0},
    {5, {14, 20, 62}, {48, 42, 104}, {140, 84, 116}, {0.36f, 0.36f, 0.60f}, 0},
    {6.3f, {44, 66, 130}, {170, 110, 130}, {255, 170, 110}, {0.75f, 0.56f, 0.52f}, 0},
    {8, {60, 120, 200}, {130, 170, 215}, {240, 214, 180}, {1.0f, 0.92f, 0.80f}, 0},
    {12, {44, 110, 210}, {96, 160, 230}, {176, 212, 236}, {1.0f, 1.0f, 0.96f}, 0},
    {16.5f, {54, 104, 190}, {140, 160, 200}, {250, 206, 150}, {1.0f, 0.90f, 0.72f}, 0},
    {18.6f, {48, 46, 120}, {186, 86, 110}, {255, 140, 60}, {0.92f, 0.56f, 0.44f}, 0},
    {19.8f, {20, 24, 82}, {80, 46, 116}, {216, 92, 92}, {0.50f, 0.40f, 0.56f}, 0},
    {21.2f, {10, 14, 50}, {22, 28, 78}, {56, 56, 112}, {0.30f, 0.34f, 0.60f}, 0},
    {24, {8, 12, 44}, {16, 24, 70}, {38, 50, 104}, {0.27f, 0.34f, 0.62f}, 0},
};
constexpr int kLastHour = int(std::size(kHours)) - 1;

// The day by its hour, from a place in it: three quarters for the light, from 5 to 20, the rest for the night.
Day day_at(float place) {
  float hour = place < 0.75f ? 5 + place * 20 : 20 + (place - 0.75f) * 36;
  if (hour >= 24)
    hour -= 24;
  int i = 0;
  while (i < kLastHour - 1 && hour >= kHours[i + 1].hour)
    i++;
  const Day &a = kHours[i], &b = kHours[i + 1];
  const float k = fx::smoothstep(a.hour, b.hour, hour);
  Day day = {hour, mixed(a.top, b.top, k), mixed(a.middle, b.middle, k), mixed(a.low, b.low, k),
             mixed(a.light, b.light, k), 0};
  day.night = std::clamp((0.70f - day.light.r) / 0.34f, 0.0f, 1.0f);
  return day;
}

// A colour of noon in the light of the hour; far: how much of the haze of the horizon is over it.
Rgb lit(Tone c, const Day &day, float far = 0) {
  return whole(mixed({c.r * day.light.r, c.g * day.light.g, c.b * day.light.b}, day.low, far));
}
Rgb lit(Rgb c, const Day &day, float far = 0) { return lit(tone(c), day, far); }

// ======================= the time and the place =======================

// Lengths and rates are in 65536ths of a pixel (of a step of the sine table, for an angle), in 64 bits: exact however
// long it runs.
constexpr int64_t kOne = 65536;
constexpr int64_t fixed(float v) { return int64_t(v * 65536.0f + (v < 0 ? -0.5f : 0.5f)); }
constexpr float loose(int64_t v) { return float(v) / 65536.0f; }

// The remainder of a length in a loop of `period` pixels.
float wrapped(int64_t v, int period) {
  const int64_t rest = v % (period * kOne);
  return loose(rest < 0 ? rest + period * kOne : rest);
}

// Calls draw(x, number) for all that comes every `period` pixels along a way (positive), where it is on the display, a
// period more on each side.
template<typename Draw> void every(int64_t way, int period, const Draw &draw) {
  const int64_t first = way / (period * kOne);
  uint32_t number = uint32_t(first) - 1;
  for (int x = int((kOne / 2 - way % (period * kOne)) >> 16) - period; x < kWidth + period; x += period)
    draw(x, number++);
}

// The columns, from one at `at`, before one reaches `goal`, `step` further each.
int columns_to(int goal, int at, int step) { return goal <= at ? 0 : (goal - at + step - 1) / step; }

// ======================= the ground in perspective =======================

constexpr int kGroundTop = kHorizon + 1, kGroundRows = kHeight - kGroundTop;
struct Rows {
  int32_t zoom[kGroundRows];  // pixels of the rails in a pixel of the row
};
constexpr Rows make_rows() {
  Rows rows{};
  for (int i = 0; i < kGroundRows; i++)
    rows.zoom[i] = int32_t(int64_t(2 * (kHeight - kHorizon)) * kOne / (2 * i + 3));
  return rows;
}
constexpr Rows kRowsOfGround = make_rows();
// The plots of a row: those of one strip of land have the same number, fewer rows for the far ones.
constexpr uint8_t kStrips[kGroundRows] = {50, 48, 47, 46, 46, 45, 45, 44, 44, 44, 43, 43, 43, 43,
                                          43, 42, 42, 42, 42, 42, 42, 41, 41, 41, 41, 41, 41, 41,
                                          41, 40, 40, 40, 40, 40, 40, 40, 40, 40, 40, 40, 40};

// A hash of a place, for the grain of the ground.
inline uint32_t grain(uint32_t x, uint32_t y) {
  uint32_t h = x * 374761393u + y * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}

// ======================= shapes =======================

void stroke(Pen &pen, float x0, float y0, float x1, float y1, Rgb c) {
  const auto dot = [&](int x, int y) { pen.put(x, y, c); };
  for_line(pen::round(x0), pen::round(y0), pen::round(x1), pen::round(y1), dot, 512);
}
void tint(Pen &pen, int x, int y, Rgb c, float k) {
  if (uint8_t *q = pen.at(x, y))
    Pen::blend(q, c, int(k * 256));
}

// Columns `left` to `right` of a row, both included and on the display, under a veil: `part` 256ths of a colour. Four
// pixels are three words, each blended in two multiplications: its even bytes, then its odd ones.
void wash(Pen &pen, int left, int right, int y, Rgb c, int part) {
  const uint32_t rest = uint32_t(256 - part);
  const uint32_t red = uint32_t(c.r * part + 128), green = uint32_t(c.g * part + 128);
  const uint32_t blue = uint32_t(c.b * part + 128);
  uint8_t *q = pen.row(y) + left * 3;
  int x = left;
  const auto pixel = [&] {
    q[0] = uint8_t((q[0] * rest + red) >> 8);
    q[1] = uint8_t((q[1] * rest + green) >> 8);
    q[2] = uint8_t((q[2] * rest + blue) >> 8);
    q += 3;
    x++;
  };
  while (x <= right && (x & 3))
    pixel();
  const auto word = [rest](uint8_t *p, uint32_t even, uint32_t odd) {
    const uint32_t v = fx::load4(p);
    fx::store4(p, (((v & 0x00FF00FFu) * rest + even) >> 8 & 0x00FF00FFu) |
                      (((v >> 8 & 0x00FF00FFu) * rest + odd) & 0xFF00FF00u));
  };
  const uint32_t rb = red | blue << 16, gr = green | red << 16, bg = blue | green << 16;
  for (; x + 3 <= right; x += 4, q += 12) {  // rgbr gbrg brgb, the first byte in the low bits
    word(q, rb, gr);
    word(q + 4, gr, bg);
    word(q + 8, bg, rb);
  }
  while (x <= right)
    pixel();
}

// A round puff over what is there, k of it: a colour above the row `cut` pixels under its middle, another below.
void puff(Pen &pen, float cx, float cy, float r, Rgb above, Rgb below, float k, float cut) {
  const int part = int(k * 256 + 0.5f);
  if (part > 0)
    Pen::rows_of_disc(cx, cy, r, [&](int y, int left, int right) {
      wash(pen, left, right, y, float(y) < cy + cut ? above : below, part);
    });
}

// A disc of three colours: over the row `high`, under the row `low`, between them.
void ball(Pen &pen, float cx, float cy, float r, float high, float low, Rgb above, Rgb middle, Rgb below) {
  Pen::rows_of_disc(cx, cy, r, [&](int y, int left, int right) {
    pen.span(left, right, y, float(y) < high ? above : float(y) > low ? below : middle);
  });
}

// A drawing, its top left corner at (x, y).
void picture(Pen &pen, const Drawing &drawing, int x, int y, const Inks &inks, bool reversed) {
  const int first = std::max(0, -x), last = std::min(int(drawing.w), kWidth - x);
  const int bottom = std::min(int(drawing.h), kHeight - y), way = reversed ? -1 : 1;
  for (int j = std::max(0, -y); j < bottom && first < last; j++) {
    const char *key = drawing.rows[j] + (reversed ? drawing.w - 1 - first : first);
    uint8_t *q = pen.row(y + j) + (x + first) * 3;
    for (int i = first; i < last; i++, key += way, q += 3)
      if (*key != '.')
        Pen::write(q, inks.of[uint8_t(*key) & 127]);
  }
}

}  // namespace

struct TrainRide::Moment {
  uint64_t time;   // since the ride began, in 256ths of a step
  int64_t way;     // of the train since then
  int64_t place;   // on the ground, the middle of the display
  Day day;
  float air;       // how much of a storm there is, 0 to 1; 1 for any other weather, 0 for none

  uint64_t step() const { return time >> 8; }
  // What moves at a steady rate, as fixed() gives it: an angle on the sine table, or a length.
  float angle(int64_t rate) const { return float(uint32_t(time * uint64_t(rate) >> 8) & 0xFFFFFF) / 65536.0f; }
  int64_t gone(int64_t rate) const { return int64_t(time) * rate / 256; }
  // Where a layer of the horizon is, that goes by `rate` times slower than the rails.
  int64_t layer(float rate) const { return (place >> 16) * fixed(rate) + ((place & 0xFFFF) * fixed(rate) >> 16); }
};

namespace {

// A length times `rate`, modulo 256: where a layer of the horizon is in the noise.
float drift(int64_t layer, float rate) {
  return float(uint32_t(uint64_t(layer) * uint64_t(rate * 4294967296.0f) >> 32) & 0xFFFFFF) / 65536.0f;
}

}  // namespace

// ======================= the ride =======================

void TrainRide::couple_(const Car &car, bool reversed, int paint) {
  length_ += car.drawing.w + (count_ ? 1 : 0);
  coaches_[count_++] = {&car, int16_t(-length_), reversed, int8_t(paint)};
}

void TrainRide::begin(uint32_t seed, int style, int landscape) {
  seed_ = seed;
  style_ = style;
  landscape_ = landscape;
  const Composition &line = kCompositions[style];
  long_ = kStretch * line.speed / 10;
  for (int i = 0; i < kNoise; i++)
    noise_table_[i] = float(hash32(seed, uint32_t(i), 77) % 1000) / 1000.0f;
  for (int i = 0; i < 256; i++)
    waves_[i] = int8_t(fx::round_js(fx::isin(i) * 64));
  for (int i = 0; i < kStars; i++)
    stars_[i] = {uint8_t(hash32(seed, uint32_t(i), 1) % kWidth), uint8_t(hash32(seed, uint32_t(i), 2) % kHorizon),
                 uint8_t(hash32(seed, uint32_t(i), 3) % 100)};
  if (landscape == CITY)
    night_ = fx::gradient({{0, 8, 6, 26}, {0.5f, 38, 20, 66}, {0.8f, 92, 40, 92}, {1, 120, 60, 90}}, kHeight);
  count_ = length_ = 0;
  for (const Car *car : line.head)
    if (car)
      couple_(*car);
  for (int i = 0; i < line.coaches; i++) {
    const uint32_t h = hash32(seed, uint32_t(count_), 31);
    if (line.coach)
      couple_(*line.coach);
    else if (kWagons[h % 6] == &kBoxesCar)
      couple_(kBoxesCar, false, int((h >> 5) % std::size(kPaints)));
    else
      couple_(*kWagons[h % 6]);
  }
  if (line.twin)
    couple_(*line.head[0], true);
}

// A smooth noise, 0 to 1, that loops every 256. u: positive.
float TrainRide::noise_(float u) const {
  const int i = int(u);
  const float t = fx::smoothstep(u - float(i)), a = noise_table_[i & 255];
  return a + (noise_table_[(i + 1) & 255] - a) * t;
}

const Kind &TrainRide::kind_(int64_t stretch) const {
  const Land &land = kLands[landscape_];
  return *land.kind[(uint64_t(stretch) + seed_ % uint32_t(land.kinds)) % uint32_t(land.kinds)];
}

// ---- the sky ----

void TrainRide::sky_(Pen &pen, const Moment &now) const {
  const Day &day = now.day;
  const float night = day.night;
  const bool northern = landscape_ == NORTH && night > 0.3f;
  for (int y = 0; y <= kHorizon; y++) {
    const float t = float(y) / kSky;
    pen.span(0, kWidth - 1, y,
             whole(t < 0.55f ? mixed(day.top, day.middle, t / 0.55f)
                             : mixed(day.middle, day.low, (t - 0.55f) / 0.45f)));
  }
  if (night > 0.2f) {
    const float twinkle = now.angle(fixed(1.7f));
    for (const Star &star : stars_) {
      const float k = night * (0.35f + 0.35f * fx::wave(twinkle + float(star.phase * 9)));
      pen.add(star.x, star.y, Rgb(200, 210, 255), int(k * (star.phase > 60 ? 1.3f : 0.7f) * 256));
    }
  }
  if (northern) {
    const float slow = now.angle(fixed(0.35f)), back = now.angle(fixed(-0.5f)) + 60, quick = now.angle(fixed(1.1f)),
                wide = now.angle(fixed(-0.6f));
    for (int x = 0; x < kWidth; x++) {
      const float u = float(x), a = fx::wave(u * 1.3f + slow) + fx::wave(u * 2.9f + back) * 0.5f, end = 13 + a * 4;
      const float fine = 0.62f + 0.38f * fx::wave(u * 7.3f + quick + a * 40);
      const float k = fine * (0.66f + 0.34f * fx::wave(u * 0.9f + wide)) * night * 256;
      const int last = pen::ceil(end);
      const float inverse = 1 / end;
      uint8_t *q = pen.at(x, 0);
      for (int y = 0; y < last; y++, q += kWidth * 3) {
        const float t = float(y) * inverse;
        if (t < 0.45f)
          Pen::light(q, Rgb(120, 40, 190), int(k * (0.12f + t * 0.5f)));
        else
          Pen::light(q, Rgb(40, 230, 140), int(k * t * t * 0.85f));
      }
      pen.add(x, last, Rgb(30, 160, 110), int(k * 0.35f));
    }
  }
  const float sun = (day.hour - 6.2f) / 12, moon = (day.hour - (day.hour > 12 ? 19.0f : -5.0f)) / 12;
  if (sun > -0.05f && sun < 1.05f) {
    const float s = fx::wave(std::clamp(sun, 0.0f, 1.0f) * 128), x = 24 + sun * 144,
                y = kHorizon + 2 - s * (kHorizon - 5);
    pen.glow(x, y, 26, whole(mixed({255, 150, 60}, {255, 240, 200}, s)), 0.5f);
    pen.disc(x, y, 4.6f, Rgb(255, 246, 214));
  }
  if (moon > 0 && moon < 1) {
    const float x = 24 + moon * 144, y = kHorizon - fx::wave(moon * 128) * (kHorizon - 7);
    pen.glow(x, y, 15, Rgb(120, 140, 200), 0.35f * night);
    Pen::rows_of_disc(x, y, 4.2f, [&](int row, int left, int right) {
      const float dy = float(row) - y + 1;
      for (int i = left; i <= right; i++) {
        const float dx = float(i) - x - 2;
        if (dx * dx + dy * dy > 13)
          pen.put(i, row, Rgb(240, 240, 220));
      }
    });
  }
  if (kLands[landscape_].dry || northern)
    return;
  const Tone up = mixed({255, 255, 255}, day.low, 0.35f);
  const Rgb above = whole({up.r * std::min(1.0f, day.light.r + 0.12f), up.g * std::min(1.0f, day.light.g + 0.12f),
                           up.b * std::min(1.0f, day.light.b + 0.12f)});
  const Rgb below = whole(mixed(day.middle, {200 * day.light.r, 200 * day.light.g, 220 * day.light.b}, 0.6f));
  struct Clouds {
    int64_t rate;
    int base;
    float size;
    int gap;
  };
  constexpr Clouds kClouds[] = {{fixed(0.018f), 11, 3.2f, 47}, {fixed(0.042f), 6, 4.6f, 71}};
  for (const Clouds &layer : kClouds)
    every(now.gone(layer.rate) + 300 * kOne, layer.gap, [&](int x, uint32_t k) {
      if (hash32(seed_, k, uint32_t(layer.base)) % 5 < 2)
        return;
      const float base = float(layer.base + int(hash32(seed_, k, 5) % 6));
      for (int i = 0; i < 5; i++) {
        const uint32_t h = hash32(seed_, k * 7 + uint32_t(i), uint32_t(layer.base) + 1);
        const float r = layer.size * (0.55f + float(h % 50) / 90) * (i == 0 || i == 4 ? 0.7f : 1.0f);
        puff(pen, float(x) + float(i) * layer.size * 1.3f, base - r * 0.5f, r, above, below, 0.75f, 0);
      }
    });
}

// ---- the horizon, from far to near ----

void TrainRide::horizon_(Pen &pen, const Moment &now) const {
  for (const Horizon horizon : kLands[landscape_].horizon)
    switch (horizon) {
      case Horizon::NONE: break;
      case Horizon::MOUNTAINS: range_(pen, now, 0.86f, 26, 0.32f, Rgb(92, 100, 134)); break;
      case Horizon::PEAKS: range_(pen, now, 0.6f, 17, 0.8f, Rgb(84, 96, 136)); break;
      case Horizon::HILLS: hills_(pen, now, Rgb(64, 104, 74)); break;
      case Horizon::GREEN_HILLS: hills_(pen, now, Rgb(70, 124, 96)); break;
      case Horizon::RIDGE: ridge_(pen, now); break;
      case Horizon::TAIGA: taiga_(pen, now); break;
      case Horizon::VOLCANO: volcano_(pen, now); break;
      case Horizon::MESAS: mesas_(pen, now); break;
    }
}

namespace {

// The top row of something `height` pixels high on the horizon.
int top_of(float height) { return std::clamp(pen::round(kHorizon + 1 - height), 0, kHorizon + 1); }

// A column of the horizon, down to its last row.
void column(Pen &pen, int x, int top, int bottom, Rgb c) {
  uint8_t *q = pen.row(top) + x * 3;
  for (int y = top; y <= bottom; y++, q += kWidth * 3)
    Pen::write(q, c);
}

}  // namespace

// A chain of mountains; snow_line: how much of its height is under snow.
void TrainRide::range_(Pen &pen, const Moment &now, float high, float wide, float snow_line, Rgb rock) const {
  const Day &day = now.day;
  const Rgb snow = lit(Rgb(240, 244, 255), day, 0.2f), snow_shade = lit(Rgb(170, 186, 224), day, 0.25f),
            bare = lit(rock, day, 0.38f), bare_shade = lit(scaled(tone(rock), 0.76f), day, 0.38f);
  const int64_t layer = now.layer(0.004f);
  const float near = 1 / wide, a0 = drift(layer, near) + 60, b0 = drift(layer, near * 2.7f) + 162,
              c0 = drift(layer, near * 6.1f);
  for (int x = 0; x < kWidth; x++) {
    const float u = float(x) * near, a = a0 + u, b = b0 + u * 2.7f;
    const float body = noise_(a) * 10 + noise_(b) * 4;
    const bool sun = noise_(a + 0.05f) * 10 + noise_(b + 0.135f) * 4 > body;
    const float height = (3 + body) * high + noise_(c0 + u * 6.1f) * 1.6f;
    const int top = top_of(height), under = top + std::max(0, pen::ceil(height * snow_line) - 3 + x * 7 % 3);
    column(pen, x, top, std::min(under - 1, kHorizon), sun ? snow : snow_shade);
    if (under <= kHorizon)
      column(pen, x, under, kHorizon, sun ? bare : bare_shade);
  }
}

void TrainRide::hills_(Pen &pen, const Moment &now, Rgb green) const {
  const Day &day = now.day;
  const Rgb c = lit(green, day, 0.28f), crest = lit(scaled(tone(green), 1.4f), day, 0.24f),
            wood = whole(mixed(tone(c), day.low, 0.12f));
  const int64_t layer = now.layer(0.016f);
  const float a = drift(layer, 1 / 34.0f) + 9, b = drift(layer, 0.1f);
  const int first = int((layer >> 16) % 11);
  for (int x = 0; x < kWidth; x++) {
    const int top = top_of(1.5f + noise_(a + float(x) / 34) * 6 + noise_(b + float(x) * 0.1f) * 1.5f);
    if (top > kHorizon)
      continue;
    uint8_t *q = pen.row(top) + x * 3;
    Pen::write(q, crest);
    q += kWidth * 3;
    for (int y = top + 1, k = (first + x) * 5 + y * 3; y <= kHorizon; y++, k += 3, q += kWidth * 3)
      Pen::write(q, k % 11 < 3 ? wood : c);
  }
}

// The plains: a far line, then trees and a town now and then.
void TrainRide::ridge_(Pen &pen, const Moment &now) const {
  const Rgb far = lit(Rgb(150, 140, 96), now.day, 0.45f), near = lit(Rgb(120, 130, 84), now.day, 0.3f);
  const int64_t layer = now.layer(0.02f);
  const float a = drift(now.layer(0.01f), 1 / 40.0f), b = drift(layer, 0.2f);
  const int64_t first = layer >> 16;
  for (int x = 0; x < kWidth; x++) {
    column(pen, x, top_of(1.5f + noise_(a + float(x) / 40) * 3), kHorizon, far);
    const int in = int((first + x) % 90);
    float height = noise_(b + float(x) * 0.2f) > 0.6f ? 2.6f : 0.6f;
    if (in < 9 && hash32(uint32_t((first + x) / 90), 3) % 3 == 0)
      height += in < 3 ? 8 : 5;
    column(pen, x, top_of(height), kHorizon, near);
  }
}

void TrainRide::taiga_(Pen &pen, const Moment &now) const {
  const Rgb c = lit(Rgb(70, 98, 116), now.day, 0.3f), light = lit(Rgb(96, 124, 140), now.day, 0.3f);
  const int64_t layer = now.layer(0.02f), first = layer >> 16;
  const float a = drift(layer, 1 / 30.0f);
  for (int x = 0; x < kWidth; x++) {
    const int in = int((first + x) % 5), h = int(hash32(uint32_t((first + x) / 5), 5) % 7);
    float height = 1 + noise_(a + float(x) / 30) * 1.5f;
    if (h < 4 && in < 4)
      height += float(in == 0 ? 1 : in == 2 ? 4 + h % 2 : 2 + h % 2);
    column(pen, x, top_of(height), kHorizon, in < 2 ? light : c);
  }
}

void TrainRide::volcano_(Pen &pen, const Moment &now) const {
  // Its slope, by the distance to its middle: 25 e^(-d / 23) - 2.4.
  constexpr float kSlope[] = {
      22.6f, 21.54f, 20.52f, 19.54f, 18.61f, 17.72f, 16.86f, 16.04f, 15.26f, 14.5f, 13.79f, 13.1f, 12.44f, 11.81f,
      11.2f, 10.62f, 10.07f, 9.54f, 9.03f, 8.54f, 8.08f, 7.63f, 7.21f, 6.8f, 6.41f, 6.03f, 5.67f, 5.33f, 5.0f, 4.69f,
      4.38f, 4.1f, 3.82f, 3.55f, 3.3f, 3.06f, 2.83f, 2.6f, 2.39f, 2.19f, 1.99f, 1.8f, 1.63f, 1.45f, 1.29f, 1.13f,
      0.98f, 0.84f, 0.7f, 0.57f, 0.44f, 0.32f, 0.21f, 0.1f, 0.0f};
  constexpr int kReach = int(std::size(kSlope)) - 1;
  const Day &day = now.day;
  const Rgb rock = lit(Rgb(84, 96, 140), day, 0.34f), dark = lit(Rgb(64, 74, 118), day, 0.34f),
            snow = lit(Rgb(246, 248, 255), day, 0.12f), shade = lit(Rgb(180, 192, 228), day, 0.2f);
  const float x0 = 240 - wrapped(110 * kOne + now.gone(fixed(0.012f)), 300);
  for (int x = std::max(0, pen::floor(x0 - kReach) + 1); x < kWidth && float(x) < x0 + kReach; x++) {
    const float d = std::max(2.6f, std::fabs(float(x) - x0));
    const int i = int(d);
    const int top = top_of(kSlope[i] + (kSlope[i + 1] - kSlope[i]) * (d - float(i)));
    const int cap = 9 + int(grain(uint32_t(pen::round(float(x) - x0)), 4) % 4);  // where the snow ends
    uint8_t *q = pen.row(top) + x * 3;
    for (int y = top; y <= kHorizon; y++, q += kWidth * 3)
      Pen::write(q, y <= cap ? (float(x) < x0 + 1 ? snow : shade) : float(x) < x0 + float(y - 4) * 0.3f ? rock : dark);
  }
  const Rgb steam = lit(Rgb(230, 230, 240), day), under = whole(day.middle);
  const float at = wrapped(now.gone(fixed(0.25f)), 120);
  for (int i = 0; i < 5; i++) {
    float u = at + float(i * 24);
    if (u >= 120)
      u -= 120;
    puff(pen, x0 + u * 0.22f, 1.6f - u * 0.03f, 1.2f + u * 0.03f, steam, under, 0.5f * (1 - u / 120), 0);
  }
}

void TrainRide::mesas_(Pen &pen, const Moment &now) const {
  constexpr Rgb kBands[5] = {{226, 120, 74}, {198, 92, 60}, {178, 78, 56}, {214, 108, 66}, {160, 68, 54}};
  struct Mesas {
    float rate, wide, high, haze, seat;
  };
  for (const Mesas &mesas : {Mesas{0.005f, 30, 1.15f, 0.42f, 20}, Mesas{0.014f, 24, 0.8f, 0.2f, 90}}) {
    Rgb face[5], side[5];
    for (int i = 0; i < 5; i++) {
      face[i] = lit(kBands[i], now.day, mesas.haze);
      side[i] = lit(scaled(tone(kBands[i]), 0.7f), now.day, mesas.haze);
    }
    const int64_t layer = now.layer(mesas.rate), first = layer >> 16;
    const float near = 1 / mesas.wide;
    const float a = drift(layer, near) + mesas.seat, b = drift(layer, near * 2.3f) + mesas.seat + 40;
    float height[kWidth + 2];
    for (int x = 0; x < kWidth + 2; x++) {
      const float n = noise_(a + float(x) * near);
      height[x] = 1.5f + (n > 0.62f ? 13 : n > 0.5f ? 3 + (n - 0.5f) * 30 : n * 5) * mesas.high;
      if (n > 0.7f && noise_(b + float(x) * near * 2.3f) > 0.5f)
        height[x] += 2.5f;
    }
    // The layers of the rock, a block of 7 columns after the other.
    uint8_t band[kHorizon + 1];
    for (int x = 0, in = int(first % 7); x < kWidth; x++, in = in == 6 ? 0 : in + 1) {
      if (x == 0 || in == 0) {
        const uint32_t block = uint32_t((first + x) / 7);
        for (int y = 0; y <= kHorizon; y++)
          band[y] = uint8_t((y * 2 + int(grain(block, uint32_t(y)) & 1)) % 5);
      }
      const float h = height[x];
      const int top = top_of(h);
      const bool shaded = height[x + 2] < h - 1.2f, crack = h > 6 && (first + x) % 6 == 0;
      const int dark = shaded ? kHorizon + 1 : crack ? top + pen::ceil(h * 0.6f) : 0;
      uint8_t *q = pen.row(top) + x * 3;
      for (int y = top; y <= kHorizon; y++, q += kWidth * 3)
        Pen::write(q, y < dark ? side[band[y]] : face[band[y]]);
    }
  }
}

// ---- the ground ----

void TrainRide::ground_(Pen &pen, const Moment &now, int bottom) const {
  const Day &day = now.day;
  const Tone high = mixed(day.middle, day.low, 0.5f);
  const Tone flooded = mixed(high, tone(lit(Rgb(90, 130, 110), day)), 0.22f);
  const Rgb rice = whole(mixed(flooded, tone(lit(Rgb(84, 150, 74), day)), 0.75f));
  const int stretch = long_ << 16;
  for (int y = kGroundTop; y < bottom; y++) {
    const int zoom = kRowsOfGround.zoom[y - kGroundTop];
    const uint32_t strip = kStrips[y - kGroundTop];
    const float haze = std::clamp(0.42f - float(y - kHorizon) * 0.035f, 0.0f, 0.4f);
    const int64_t left = now.place - int64_t(kWidth / 2) * zoom;
    uint8_t *const row = pen.row(y);
    for (int x = 0; x < kWidth;) {  // from one stretch of country to the next
      const int64_t place = left + int64_t(x) * zoom, number = place / stretch;
      const int in = int(place - number * stretch);
      const int end = std::min(kWidth, x + columns_to(stretch, in, zoom));
      const Kind &kind = kind_(number);
      uint8_t *q = row + x * 3;
      if (kind.cover == Cover::WATER) {
        const int beach = std::max(0, int((float(zoom) / 65536 * 10.4f + 8 * fx::isin(y * 40)) * 65536));
        const int from = std::min(end, x + columns_to(beach, in, zoom)),
                  to = std::max(from, std::min(end, x + columns_to(stretch - beach, in, zoom)));
        const Rgb sand[2] = {lit(kind.color[1], day), lit(kind.color[2], day)};
        const auto shore = [&](int until) {
          for (; x < until; x++, q += 3)
            Pen::write(q, sand[grain(uint32_t((left + int64_t(x) * zoom) >> 17), uint32_t(y)) % 5 ? 0 : 1]);
        };
        shore(from);
        const Tone sea = tone(lit(kind.color[0], day)), foam = mixed(sea, day.low, 0.8f);
        const Rgb calm = whole(mixed(sea, foam, 0.08f + haze * 0.5f)), ripple = whole(mixed(sea, foam, 0.36f)),
                  crest = whole(mixed(sea, foam, 0.8f));
        // Two waves, as angles whose top byte is a step of the sine table.
        const uint64_t at = uint64_t(left + int64_t(x) * zoom);
        const float whole_zoom = float(zoom) / 65536;
        uint32_t short_wave = uint32_t(at * uint64_t(3.6f / whole_zoom * 16777216.0f) >> 16) +
                              uint32_t(now.time * 2 << 16) + (uint32_t(y * 53) << 24);
        uint32_t long_wave = uint32_t(at * uint64_t(0.23f * 16777216.0f) >> 16) - uint32_t(now.time * 3 << 16) +
                             (uint32_t(y * 91) << 24);
        const uint32_t short_step = uint32_t(3.6f * 16777216.0f);
        const uint32_t long_step = uint32_t(0.23f * whole_zoom * 16777216.0f);
        for (; x < to; x++, q += 3) {
          const int wave = waves_[short_wave >> 24] + waves_[long_wave >> 24];
          Pen::write(q, wave > 80 ? crest : wave > 45 ? ripple : calm);
          short_wave += short_step;
          long_wave += long_step;
        }
        shore(end);
      } else if (kind.cover == Cover::GRAIN) {
        Rgb color[10];
        for (int i = 0; i < kind.colors; i++)
          color[i] = lit(kind.color[i], day, haze);
        const int patch = zoom * kind.size + (5 << 16), least = patch / zoom;
        uint32_t k = uint32_t(place / patch);
        int at = int(place % patch), until = x + columns_to(patch, at, zoom);
        for (;;) {
          const Rgb c = color[grain(k, uint32_t(y)) % uint32_t(kind.colors)];
          for (const int stop = std::min(until, end); x < stop; x++, q += 3)
            Pen::write(q, c);
          if (x >= end)
            break;
          k++;
          at += columns_to(patch, at, zoom) * zoom - patch;
          until = x + least + (at + least * zoom < patch ? 1 : 0);
        }
      } else {
        const int wide = kind.size + int(strip % 3) * 40, plot = wide << 16;
        const int64_t shifted = place + int64_t(strip) * wide * 24248;  // each strip starts elsewhere
        uint32_t k = uint32_t(shifted / plot);
        int at = int(shifted % plot);
        const int border = zoom * (wide / 10) / 5;
        const Rgb edge = lit(kind.edge, day, haze);
        while (x < end) {
          const uint32_t h = hash32(seed_, k, strip);
          const Rgb color = kind.color[h % uint32_t(kind.colors)];
          const int stop = std::min(end, x + columns_to(plot, at, zoom));
          const int body = std::min(stop, x + columns_to(border, at, zoom));
          Rgb base, dark;
          int furrows = 0;
          if (color == kFlooded) {
            base = whole(flooded);
            dark = rice;
            furrows = zoom < 6 * kOne ? 6 : 0;
          } else {
            base = lit(color, day, haze);
            if (kind.furrows && zoom < 5 * kOne && (h >> 4) % 4) {
              furrows = kind.furrows + int((h >> 6) % 3) * 2;
              dark = lit(scaled(tone(color), 0.78f), day, haze);
            }
          }
          at += (stop - x) * zoom - plot;
          k++;
          for (; x < body; x++, q += 3)
            Pen::write(q, edge);
          if (furrows) {
            const int period = furrows << 16, half = period / 100 * 45;
            int f = int((left + int64_t(x) * zoom) % period);
            for (; x < stop; x++, q += 3) {
              Pen::write(q, f < half ? dark : base);
              f += zoom;
              if (f >= period)
                f -= period;
            }
          } else {
            for (; x < stop; x++, q += 3)
              Pen::write(q, base);
          }
        }
      }
      x = end;
    }
  }
}

// ---- what stands on the ground ----

namespace {

constexpr Rgb kWalls[] = {{236, 224, 200}, {214, 190, 160}, {226, 206, 190}};
constexpr Rgb kRoofs[] = {{178, 76, 54}, {150, 66, 52}, {96, 88, 100}};
constexpr Rgb kLogWalls[] = {{120, 78, 56}}, kSnowRoofs[] = {{232, 240, 250}};
constexpr Rgb kBarnWalls[] = {{176, 52, 42}}, kBarnRoofs[] = {{214, 214, 220}};

float turning(uint64_t time, int64_t rate) {
  return float(uint32_t(time * uint64_t(rate) >> 8) & 0xFFFFFF) / 65536.0f;
}

// A place where something stands: its foot at (x, base), drawn `size` times as large as beside the rails, in the haze
// of its distance; `h` is a hash of its own.
struct Stand {
  Pen &pen;
  const Day &day;
  uint64_t time;
  int x, base;
  float size, haze;
  uint32_t h;

  Rgb lit(Rgb c) const { return megazillo::lit(c, day, haze); }
  Rgb lit(Rgb c, float k) const { return megazillo::lit(scaled(tone(c), k), day, haze); }
  int part(float v) const { return pen::round(v * size); }
  float angle(int64_t rate) const { return turning(time, rate); }

  void crown(int at, float high, uint32_t seed, bool blossom) const {
    constexpr Rgb kLeaves[2][3] = {{{70, 116, 50}, {92, 134, 48}, {58, 104, 60}},
                                   {{240, 150, 186}, {250, 178, 204}, {226, 130, 172}}};
    const Rgb leaves = kLeaves[blossom][seed % 3];
    const Rgb c = lit(leaves), bright = lit(leaves, blossom ? 1.12f : 1.35f), dark = lit(leaves, 0.68f);
    const float r = high * 0.36f, foot = float(base);
    pen.rect(at, pen::round(foot - high * 0.4f), high > 14 ? 2 : 1, pen::ceil(high * 0.4f) + 1, lit(Rgb(80, 58, 42)));
    struct Bough {
      float x, y, r;
    };
    for (const Bough &bough : {Bough{-0.5f, 0.55f, 0.8f}, Bough{0.5f, 0.6f, 0.75f}, Bough{0, 0.72f, 1}}) {
      const float y = foot - high * bough.y;
      ball(pen, float(at) + bough.x * r, y, r * bough.r, y - r * 0.25f, y + r * 0.35f, bright, c, dark);
    }
  }
  void cherries() const {
    for (uint32_t i = 0; i <= h % 3; i++)
      crown(x + int(i) * pen::round(16 * size + 3), 19 * size + 2.5f, h + i, true);
  }
  void poplars() const {
    const Rgb c = lit(Rgb(60, 104, 54)), bright = lit(Rgb(88, 136, 66));
    const float high = 32 * size + 3;
    for (int i = 0; i < 5; i++) {
      const int at = x + pen::round(float(i) * std::max(3.0f, 9 * size));
      for (int y = 0; float(y) < high; y++) {
        const float turn = std::min(1.0f, float(y) / high * 1.02f) * 3.1f * fx::kUnits;
        const int w = std::max(0, pen::round(high * 0.11f * fx::wave(turn) + 0.2f));
        pen.span(at - w, at - 1, base - y, bright);
        pen.span(at, at + w, base - y, c);
      }
    }
  }
  // A fir, in rows from its foot; draw(y, half its width, how far the row is down its tier).
  template<typename Draw> void fir(int from, float least, const Draw &draw) const {
    const float high = 30 * size + 3, tier = std::max(3.0f, high / 4);
    for (int y = from; float(y) < high; y++) {
      const float down = high - float(y), in = down - tier * fx::floor(down / tier);
      draw(base - y, int(down * 0.3f * (least + (1 - least) * in / tier) + 0.4f), in, down);
    }
  }
  void pine() const {
    const Rgb c = lit(h & 4 ? Rgb(34, 80, 56) : Rgb(44, 94, 58)), bright = lit(Rgb(72, 124, 74));
    pen.rect(x, base - 2, 1, 3, lit(Rgb(70, 48, 38)));
    fir(2, 0.65f, [&](int y, int w, float, float down) {
      pen.span(x - w, x + w, y, down < 2 ? bright : c);
      pen.put(x - w, y, bright);
    });
  }
  void snow_pine() const {
    const Rgb c = lit(Rgb(30, 66, 74)), snow = lit(Rgb(226, 236, 250));
    pen.rect(x, base - 1, 1, 2, lit(Rgb(70, 54, 50)));
    fir(1, 0.6f, [&](int y, int w, float in, float) {
      pen.span(x - w, x + w, y, c);
      if (w && in > 0)
        pen.span(x - w, x - w + (w > 2 ? 1 : 0), y, snow);
    });
  }
  template<size_t W, size_t R> void house(float s, uint32_t seed, const Rgb (&walls)[W], const Rgb (&roofs)[R]) const {
    const int w = std::max(3, pen::round(26 * s)), t = std::max(2, pen::round(13 * s)),
              r = std::max(2, pen::round(8 * s)), side = std::max(1, w >> 2);
    const Rgb own = walls[seed % W], dark = lit(own, 0.68f), roof = lit(roofs[(seed >> 3) % R]);
    pen.rect(x, base - t, w, t + 1, lit(own));
    pen.rect(x + w - side, base - t, side, t + 1, dark);
    for (int i = 0; i < r; i++)
      pen.rect(x - 1 + i * 7 / 10, base - t - 1 - i, w + 2 - i * 14 / 10, 1,
               i == r - 1 ? pen::scaled(roof, 1.2f) : roof);
    const bool on = day.night > 0.35f;
    const Rgb pane = on ? kWarm : lit(Rgb(70, 84, 110));
    for (int i = 0; i < std::max(1, w / 6); i++)
      if (!on || (seed >> i) % 3) {
        pen.put(x + 1 + i * 5, base - t + 1, pane);
        if (on && s > 0.3f)
          pen.glow(float(x + 2 + i * 5), float(base - t + 2), 4, Rgb(255, 170, 60), 0.35f);
      }
    if (s <= 0.35f)
      return;
    pen.rect(x + w - 4, base - t - r - 1, 2, 4, dark);  // its chimney
    const float at = angle(fixed(2)), age = wrapped(int64_t(time) * fixed(0.6f) / 256, 45);
    for (int i = 0; i < 5; i++) {
      const float u = age + float(i * 9) - (age + float(i * 9) >= 45 ? 45.0f : 0.0f);
      tint(pen, pen::round(float(x + w - 3) + u * 0.15f + fx::wave(at + float(i * 50))),
           pen::round(float(base - t - r - 2) - u * 0.25f), Rgb(210, 210, 216), 0.35f * (1 - u / 45));
    }
  }
  void church() const {
    house(size * 1.15f, 8, kWalls, kRoofs);
    const int high = part(24) + 3, w = std::max(2, part(7));
    pen.rect(x - w, base - high, w, high + 1, lit(Rgb(206, 196, 180)));
    pen.rect(x - 1, base - high, 1, high + 1, lit(Rgb(140, 130, 124)));
    for (int i = 0; i < w * 2; i++)
      pen.rect(x - w + (i >> 2), base - high - 1 - i, std::max(1, w - (i >> 1)), 1, lit(Rgb(84, 82, 104)));
  }
  void pagoda() const {
    const int floors = size > 0.3f ? 4 : 3, f = std::max(2, part(7)), mast = part(6) + 1;
    const Rgb red = lit(Rgb(190, 56, 48)), roof = lit(Rgb(64, 72, 96)), bright = lit(Rgb(100, 110, 140));
    for (int i = 0; i < floors; i++) {
      const int w = part(15 - float(i) * 2.4f) + 1, y = base - i * f, eaves = w + std::max(2, part(5));
      pen.rect(x - (w >> 1), y - f + 1, w, f, red);
      if (day.night > 0.3f && size > 0.25f)
        pen.put(x, y - (f >> 1) + 1, kWarm);
      pen.rect(x - (eaves >> 1), y - f, eaves, 1, roof);
      if (f > 3)
        pen.rect(x - (eaves >> 1) + 1, y - f - 1, eaves - 2, 1, bright);
    }
    pen.rect(x, base - floors * f - mast, 1, mast, lit(Rgb(220, 180, 80)));
  }
  void silos() const {
    const int high = part(38) + 3, w = std::max(2, part(9));
    const Rgb c = lit(Rgb(206, 210, 218)), bright = lit(Rgb(238, 240, 246)), dark = lit(Rgb(150, 156, 170));
    for (int i = 0; i < 3; i++) {
      const int at = x + i * (w + (size > 0.3f ? 1 : 0)), t = high - (i == 1 ? 0 : pen::round(float(high) * 0.18f));
      pen.rect(at, base - t, w, t + 1, c);
      pen.rect(at, base - t, 1, t + 1, bright);
      pen.rect(at + w - 1, base - t, 1, t + 1, dark);
      pen.rect(at + 1, base - t - 1, std::max(1, w - 2), 1, bright);
    }
  }
  void turbine() const {
    const float high = 46 * size + 6, hub = float(base) - high;
    const Rgb c = lit(Rgb(236, 238, 244));
    stroke(pen, float(x), float(base), float(x), hub, c);
    for (int i = 0; i < 3; i++) {
      const float a = angle(fixed(1.6f)) + float(h & 255) + float(i) * 85.33f;
      stroke(pen, float(x), hub, float(x) + fx::wave(a + 64) * high * 0.5f, hub + fx::wave(a) * high * 0.5f, c);
    }
  }
  void pump() const {
    const float high = 15 * size + 2, tilt = fx::wave(angle(fixed(1.5f)) + float(x)) * 3 * size, n = 11 * size + 1.5f;
    const float at = float(x), foot = float(base), top = foot - high;
    const Rgb c = lit(Rgb(60, 56, 66));
    stroke(pen, at - 2 * size, foot, at, top, c);
    stroke(pen, at + 2 * size, foot, at, top, c);
    stroke(pen, at - n, top + tilt, at + n, top - tilt, lit(Rgb(196, 70, 44)));
    stroke(pen, at - n, top + tilt, at - n, foot, c);
    pen.rect(pen::round(at + n - 1), pen::round(top - tilt), pen::ceil(3 * size), pen::ceil(5 * size), c);
  }
  void water_tower() const {
    const int high = part(20) + 2, w = part(14) + 2, tank = part(11);
    const float left = float(x), right = float(x + w - 1), foot = float(base), top = float(base - high);
    const Rgb c = lit(Rgb(104, 70, 48)), roof = lit(Rgb(120, 62, 50));
    stroke(pen, left, foot, left + 1, top, c);
    stroke(pen, right, foot, float(x + w - 2), top, c);
    stroke(pen, left, foot, right, top, c);
    pen.rect(x, base - high - tank - 1, w, tank + 1, lit(Rgb(166, 112, 72)));
    pen.rect(x, base - high - part(5), w, 1, c);
    for (int i = 0; i * 2 < w; i++)
      pen.rect(x + i, base - high - tank - 2 - (i >> 1), w - i * 2, 1, roof);
  }
  void lighthouse() const {
    if (base < kHorizon + 5 || base > kHorizon + 7)
      return;
    const int high = part(70) + 5, w = std::max(2, part(9));
    const float middle = float(x) + float(w) / 2, lamp = float(base - high), band = std::max(2.0f, float(high) / 5);
    pen.disc(middle, float(base + 2), float(w) * 1.6f, lit(Rgb(96, 90, 92)));
    for (int i = 0; i < high; i++)
      pen.rect(x, base - i, w, 1, lit(int(float(i) / band) & 1 ? Rgb(200, 50, 44) : Rgb(236, 236, 230)));
    pen.rect(x, base - high - 1, w, 2, Rgb(255, 244, 190));
    if (day.night <= 0.2f)
      return;
    pen.glow(middle, lamp, 7, Rgb(255, 240, 170), 0.9f * day.night);
    const float a = fx::wave(angle(fixed(2.2f)));  // its beams turn
    for (int i = 0; i < 70; i++) {
      const int k = int(0.22f * day.night * (1 - float(i) / 70) * 256), wide = i * 2 / 14;
      for (const int side : {-1, 1}) {
        const int at = pen::round(middle + float(side * i) * a);
        for (int j = 0; j <= wide; j++)
          pen.add(at, pen::round(lamp - float(i) / 14 + float(j)), Rgb(255, 236, 160), k);
      }
    }
  }
  void cactus() const {
    const int t = part(17) + 2, w = size > 0.25f ? 2 : 1, arm = part(4) + 1, tip = int(h >> 4 & 1);
    const Rgb c = lit(Rgb(64, 120, 66)), bright = lit(Rgb(112, 164, 84));
    pen.rect(x, base - t, w, t + 1, c);
    pen.rect(x, base - t, 1, t + 1, bright);
    const int left = pen::round(float(base) - float(t) * 0.42f), right = pen::round(float(base) - float(t) * 0.58f);
    pen.rect(x - arm, left, arm, 1, c);
    pen.rect(x - arm, left - arm - tip, 1, arm + 1, bright);
    pen.rect(x + w, right, arm, 1, c);
    pen.rect(x + w + arm - 1, right - arm - tip, 1, arm + 1, c);
  }
  void bush() const {
    const Rgb c = lit(Rgb(132, 124, 62)), bright = lit(Rgb(168, 156, 80));
    const float high = float(base) - 2 * size;
    for (int i = 0; i < 3; i++)
      ball(pen, float(x) + float(i * 4) * size, float(base) - 1.4f * size, 2.6f * size + 0.5f, high, 999, bright, c, c);
  }
  void rock() const {
    const float r = float(6 + h % 5) * size + 1, foot = float(base), middle = float(x);
    const Rgb c = lit(Rgb(176, 84, 58)), bright = lit(Rgb(220, 124, 80)), dark = lit(Rgb(116, 54, 46));
    Pen::rows_of_disc(middle, foot, r, [&](int y, int left, int right) {
      for (int i = left; i <= right && y <= base; i++) {
        const float dx = float(i) - middle;
        pen.put(i, y, dx + float(y - base) * 0.6f < -r * 0.5f ? bright : dx > r * 0.35f ? dark : c);
      }
    });
    Pen::rows_of_disc(middle + r, foot, r * 0.6f, [&](int y, int left, int right) {
      for (int i = left; i <= right && y <= base; i++)
        pen.put(i, y, float(i) > middle + r ? dark : c);
    });
  }
  // Drawings, `count` of them `gap` pixels apart, in the haze; scattered: some a little further, turned around.
  template<size_t H> void pictures(const char *const (&rows)[H], int count, int gap, bool scattered) const {
    Inks inks;
    for (const Ink &ink : kSceneryInks)
      inks.of[uint8_t(ink.key) & 127] = lit(ink.color);
    const Drawing body = drawing(rows);
    for (int i = 0; i < count; i++) {
      const int right = scattered ? int(h >> i & 3) : 0, down = scattered ? int(h >> (i + 2) & 1) : 0;
      picture(pen, body, x + i * gap + right - body.w / 2, base + down - body.h + 1, inks, right & 1);
    }
  }

  void draw(Thing thing) const {
    switch (thing) {
      case Thing::NOTHING: break;
      case Thing::TREE: crown(x, 20 * size + 2.5f, h, false); break;
      case Thing::CHERRY: cherries(); break;
      case Thing::POPLARS: poplars(); break;
      case Thing::PINE: pine(); break;
      case Thing::SNOW_PINE: snow_pine(); break;
      case Thing::HOUSE: house(size, h, kWalls, kRoofs); break;
      case Thing::CABIN: house(size, h, kLogWalls, kSnowRoofs); break;
      case Thing::BARN: house(size * 1.3f, h, kBarnWalls, kBarnRoofs); break;
      case Thing::CHURCH: church(); break;
      case Thing::PAGODA: pagoda(); break;
      case Thing::SILOS: silos(); break;
      case Thing::TURBINE: turbine(); break;
      case Thing::PUMP: pump(); break;
      case Thing::WATER_TOWER: water_tower(); break;
      case Thing::LIGHTHOUSE: lighthouse(); break;
      case Thing::CACTUS: cactus(); break;
      case Thing::BUSH: bush(); break;
      case Thing::ROCK: rock(); break;
      // Those that are drawn at one size: where it is right.
      case Thing::BOAT:
        if (size < 0.16f)
          pictures(kFarBoat, 1, 0, false);
        else if (base < kHorizon + 13)
          pictures(kNearBoat, 1, 0, false);
        break;
      case Thing::COWS:
        if (size > 0.2f && base < 36)
          pictures(kCow, 4, 9, true);
        break;
      case Thing::SHEEP:
        if (size > 0.2f && base < 36)
          pictures(kSheep, 4, 9, true);
        break;
      case Thing::BALES:
        if (size > 0.3f)
          pictures(kBale, 3, 12, false);
        break;
    }
  }
};

}  // namespace

// What stands on the ground, in four rows, from far to near.
void TrainRide::things_(Pen &pen, const Moment &now) const {
  struct Line {
    int row, gap;
  };
  for (const Line &line : {Line{25, 300}, Line{28, 230}, Line{33, 240}, Line{40, 300}}) {
    const float size = (float(line.row - kHorizon) + 0.5f) / (kHeight - kHorizon);
    const float haze = std::clamp(0.36f - float(line.row - kHorizon) * 0.03f, 0.0f, 0.34f);
    const int zoom = kRowsOfGround.zoom[line.row - kGroundTop];
    const int64_t half = int64_t(115) * zoom, gap = line.gap * kOne;
    for (int64_t k = (now.place - half) / gap; k * gap < now.place + half; k++) {
      const uint32_t h = hash32(seed_, uint32_t(k), uint32_t(line.row));
      const int64_t place = k * gap + int64_t(h % 100) * line.gap * 7 * kOne / 1000;
      const int chance = int((h >> 8) % 100);
      const Chance *what = kind_(place / (long_ * kOne)).things;
      while (chance >= what->up_to)
        what++;
      if (what->thing != Thing::NOTHING)
        Stand{pen, now.day, now.time, kWidth / 2 + pen::round(loose(place - now.place) * size), line.row, size, haze, h}
            .draw(what->thing);
    }
  }
}

// ---- what carries the rails ----

// The rails, then a bank, or a bridge over a valley.
void TrainRide::bank_(Pen &pen, const Moment &now) const {
  const Land &land = kLands[landscape_];
  const Day &day = now.day;
  constexpr int kTop = kRail + 2;
  const Rgb rail = lit(Rgb(170, 172, 186), day), tie = lit(Rgb(84, 60, 48), day);
  const Rgb ballast[2] = {lit(land.ballast[0], day), lit(land.ballast[1], day)};
  const Rgb grass[2] = {lit(land.bank[0], day), lit(land.bank[1], day)};
  const Rgb valley[2] = {lit(land.valley[0], day), lit(land.valley[1], day)};
  const Rgb river = lit(Rgb(40, 90, 126), day), shine = whole(mixed(tone(river), day.low, 0.6f));
  Rgb brick[4];
  for (int i = 0; i < 4; i++)
    brick[i] = lit(land.bridge->inks.of['a' + i], day);
  const int64_t first = now.way >> 16;
  const int flow = int(now.angle(fixed(3)));
  int tile = int(first % kBridgeWidth), sleeper = int(first % 6), in = int(first % kSpan);
  int64_t span = first / kSpan;
  const auto bridged = [&] { return land.viaduct || hash32(seed_, uint32_t(span), 6) % 5 < 3; };
  bool bridge = bridged();
  for (int x = 0; x < kWidth; x++) {
    const uint32_t v = uint32_t(first + x);
    // The bank comes down over 90 columns at each end of a bridge.
    const int open = !bridge ? 0 : land.viaduct ? 90 : std::clamp(std::min(in, kSpan - in) - 60, 0, 90);
    uint8_t *q = pen.row(kRail + 1) + x * 3;
    Pen::write(q, rail);
    q += kWidth * 3;
    Pen::write(q, sleeper < 3 ? tie : open ? brick[0] : ballast[1]);
    q += kWidth * 3;
    const int depth = open == 90 ? kHeight : open ? 2 + open * 17 / 90 : 0;  // of the bridge
    for (int r = 1; r < kHeight - kTop; r++, q += kWidth * 3) {
      const int y = kTop + r;
      if (r > depth) {
        if (!open && r < 3)
          Pen::write(q, ballast[grain(v, uint32_t(y)) & 1]);
        else
          Pen::write(q, grass[(grain(v >> 1, uint32_t(y)) & 3) == 0]);
        continue;
      }
      const char key = land.bridge->rows[r - 1][tile];
      if (key != '.')
        Pen::write(q, brick[key - 'a']);
      else if (land.viaduct)
        continue;
      else if (y > kHeight - 5 && !land.dry)
        Pen::write(q, fx::isin(int(v * 5) + y * 60 + flow) > 0.5f ? shine : river);
      else
        Pen::write(q, valley[grain(v / 5, uint32_t(y >> 1)) & 1]);
    }
    tile = tile == kBridgeWidth - 1 ? 0 : tile + 1;
    sleeper = sleeper == 5 ? 0 : sleeper + 1;
    if (++in == kSpan) {
      in = 0;
      span++;
      bridge = bridged();
    }
  }
}

// The poles, the wire of the pantograph and the one that holds it.
void TrainRide::wires_(Pen &pen, const Moment &now) const {
  constexpr int kGap = 130;
  const int up = kCompositions[style_].wire, y = kRail - up;
  const Rgb pole = lit(Rgb(116, 122, 138), now.day), shade = pen::scaled(pole, 0.7f),
            wire = whole(mixed(tone(lit(Rgb(60, 62, 76), now.day)), now.day.middle, 0.3f));
  every(now.way, kGap, [&](int x, uint32_t) {
    pen.rect(x, y - 6, 1, up + 7, pole);
    pen.rect(x + 1, y - 6, 1, up + 7, shade);
    stroke(pen, float(x), float(y - 4), float(x - 9), float(y - 1), pole);
  });
  const float from = wrapped(now.way + 9 * kOne, kGap);
  int hanger = int((now.way >> 16) % 13);
  uint8_t *q = pen.row(y);
  for (int x = 0; x < kWidth; x++, q += 3) {
    float t = (from + float(x)) * (1.0f / kGap);
    t -= float(int(t));
    Pen::blend(q, wire, 230);
    Pen::blend(q + (pen::round(4 * t * (1 - t) * 3.4f) - 5) * kWidth * 3, wire, 205);
    if (hanger == 0)
      Pen::blend(q - kWidth * 3, wire, 154);
    hanger = hanger == 12 ? 0 : hanger + 1;
  }
}

// ---- the train ----

// The column of the nose: the camera stays by the engine, then slides to the last car and comes back, in a minute.
float TrainRide::nose_(const Moment &now) const {
  constexpr int kTrip = 1800 * 256;
  const float u = float(uint32_t(now.time % kTrip)) / kTrip;
  const float slide = fx::smoothstep(0.42f, 0.62f, u) - fx::smoothstep(0.76f, 0.96f, u);
  const float by_engine = 164 + fx::wave(now.angle(fixed(0.11f))) * 9;
  const float by_end = std::max(by_engine, float(length_ + 34));
  return by_engine + (by_end - by_engine) * slide;
}

namespace {

void wheel(Pen &pen, int x, float r, float turn, Rgb rim, Rgb dark, Rgb spokes, Rgb hub) {
  if (x < -5 || x > kWidth + 5)
    return;
  const float y = kRail - r + 0.5f, inside = (r - 0.8f) * (r - 0.8f);
  const float middle = float(x);
  Pen::rows_of_disc(middle, y, r + 0.3f, [&](int row, int left, int right) {
    const float dy = float(row) - y, square = inside - dy * dy;
    uint8_t *q = pen.row(row) + left * 3;
    for (int i = left; i <= right; i++, q += 3) {
      const float dx = float(i) - middle;
      Pen::write(q, dx * dx > square ? rim : dark);
    }
  });
  if (r > 3)
    for (int i = 0; i < 3; i++) {
      const float a = turn + float(i) * 42.7f, c = fx::wave(a + 64) * (r - 1), s = fx::wave(a) * (r - 1);
      stroke(pen, middle - c, y - s, middle + c, y + s, spokes);
    }
  pen.put(x, pen::round(y), hub);
}

}  // namespace

void TrainRide::cars_(Pen &pen, const Moment &now) const {
  const Composition &line = kCompositions[style_];
  const Day &day = now.day;
  const bool on = day.night > 0.3f;  // its lamps
  const int x0 = pen::round(nose_(now));

  if (line.smoke.up)
    smoke_(pen, now, x0);
  if (line.fumes[0]) {
    const Rgb above = lit(Rgb(120, 116, 122), day), below = lit(Rgb(70, 66, 74), day);
    const float age = wrapped(int64_t(now.time) * 256, 40);
    for (const int chimney : line.fumes)
      for (int i = 7; i >= 0; i--) {
        const float a = age + float(i * 5) - (age + float(i * 5) >= 40 ? 40.0f : 0.0f);
        puff(pen, float(x0 - 47 + chimney) - a * 1.5f, kRail - 18 - a * 0.16f, 1 + a * 0.08f, above, below,
             0.42f * (1 - a / 40), 0);
      }
  }

  Inks inks;
  const auto shine = [&](Rgb c) {
    return whole({float(c.r) * day.light.r * 1.08f + 5, float(c.g) * day.light.g * 1.08f + 5,
                  float(c.b) * day.light.b * 1.08f + 6});
  };
  for (const Ink &ink : kInks)
    inks.of[uint8_t(ink.key) & 127] = shine(ink.color);
  if (on)
    inks.of[uint8_t('m')] = line.panes;
  const Rgb rim = lit(Rgb(74, 72, 84), day), dark = lit(Rgb(30, 26, 32), day), hub = lit(Rgb(200, 180, 130), day),
            large = lit(line.wheels, day), spokes = pen::scaled(large, 0.85f);
  const auto turn = [&](float r) {  // of a wheel of that radius, by the way it has rolled
    return float(uint32_t(uint64_t(now.way) * uint64_t(fx::kUnits / r * 65536) >> 16) & 0xFFFFFF) / 65536.0f;
  };
  const int bump = int((now.way >> 16) / 26 % 6);
  for (int i = 0; i < count_; i++) {
    const Coach &coach = coaches_[i];
    const Car &car = *coach.car;
    const Drawing &body = car.drawing;
    const int x = x0 + coach.at, hop = (bump + i) % 6 == 0 && !line.smooth ? 1 : 0;
    if (x > kWidth + 4 || x + body.w < -4)
      continue;
    for (int j = 0; j < car.wheels; j++)
      if (car.wheel[j].radius <= 3)
        wheel(pen, x + (coach.reversed ? body.w - 1 - car.wheel[j].x : car.wheel[j].x), car.wheel[j].radius, 0, rim,
              dark, spokes, hub);
    if (coach.paint >= 0) {
      const Paint &paint = kPaints[coach.paint];
      inks.of[uint8_t('6')] = shine(paint.paint);
      inks.of[uint8_t('7')] = shine(paint.edge);
      inks.of[uint8_t('5')] = shine(paint.foot);
    }
    picture(pen, body, x, kRail - car.rise - hop, inks, coach.reversed);
    for (int j = 0; j < car.wheels; j++)
      if (car.wheel[j].radius > 3)
        wheel(pen, x + car.wheel[j].x, car.wheel[j].radius, turn(car.wheel[j].radius), large, dark, spokes, hub);
    if (on)  // the light of the windows on the ground
      for (int c = std::max(0, -x); c < body.w && x + c < kWidth; c++) {
        const int column = coach.reversed ? body.w - 1 - c : c;
        for (int j = 0; j < 10 && j < body.h; j++)
          if (body.rows[j][column] == 'm') {
            for (int y = 2; y < 6; y++)
              pen.add(x + c, kRail + y, line.panes, 67 - y * 8);
            break;
          }
      }
    if (i == count_ - 1 && x > -6) {
      pen.rect(x, kRail - 5, 1, 2, Rgb(255, 50, 40));
      pen.glow(float(x), kRail - 4, 5, Rgb(255, 40, 30), 0.3f + 0.5f * day.night);
    }
  }

  if (line.rods.piston) {
    const int x = x0 + coaches_[0].at;
    const float y = kRail - 3.5f, a = turn(4), dx = fx::wave(a + 64) * 2.4f, dy = fx::wave(a) * 2.4f;
    const float last = float(x + line.rods.last) + dx, piston = float(x + line.rods.piston);
    const Rgb steel = lit(Rgb(210, 214, 226), day);
    stroke(pen, float(x + line.rods.first) + dx, y + dy, last, y + dy, steel);
    stroke(pen, last, y + dy, piston, y - 0.5f, steel);
    pen.rect(x + line.rods.piston - 2, kRail - 6, 6, 3, lit(Rgb(90, 94, 106), day));
    if (now.step() / 6 % 3 == 0)
      pen.glow(piston, kRail, 5, Rgb(220, 220, 230), 0.35f * day.light.r + 0.05f);
  }
  if (line.wire) {  // the pantograph
    const int x = x0 - line.arm, y = kRail - line.head[0]->rise, top = kRail - line.wire;
    const Rgb c = lit(Rgb(60, 62, 74), day);
    const float knee = float(y + top) / 2;
    stroke(pen, float(x - 3), float(y), float(x + 2), knee, c);
    stroke(pen, float(x + 2), knee, float(x - 1), float(top + 1), c);
    pen.rect(x - 4, top + 1, 6, 1, c);
    if (on && hash32(uint32_t(now.step() >> 1), 7) % 23 == 0) {
      pen.glow(float(x - 1), float(top), 9, Rgb(160, 210, 255), 0.9f);
      pen.put(x - 1, top, Rgb(255, 255, 255));
    }
  }
  if (day.night > 0.2f) {  // the head lamp and its beam
    const int x = x0 + line.lamp_x, y = kRail - line.lamp_y;
    for (int i = 0; i < 60 && x + i < kWidth; i++) {
      const int k = int(0.30f * day.night * (1 - float(i) / 60) * 256);
      for (int j = -(i * 12 / 100); j <= i / 5; j++)
        pen.add(x + i, y + j, Rgb(255, 236, 170), k);
    }
    pen.glow(float(x), float(y), 6, Rgb(255, 240, 180), day.night);
  }
}

// A puff leaves the chimney every three steps, and stays where it is in the land: older, it is higher, wider, paler.
void TrainRide::smoke_(Pen &pen, const Moment &now, int x0) const {
  constexpr int kPuffs = 45, kEvery = 3, kLife = 130;
  const Composition &line = kCompositions[style_];
  const Smoke &smoke = line.smoke;
  const Day &day = now.day;
  const bool on = day.night > 0.3f;
  const float back = float(line.speed) * 0.09f;  // pixels a step
  const uint64_t newest = now.step() / kEvery;
  const float youngest = float(uint32_t(now.time - newest * kEvery * 256)) / 256;
  for (int i = kPuffs - 1; i >= 0; i--) {
    const float age = youngest + float(i * kEvery);
    const uint32_t h = hash32(seed_, uint32_t(newest - uint64_t(i)) & 0xFFFF, 8);
    const float x = float(x0 - smoke.back - int(h % 7) + 3) - age * back;
    if (age > kLife || x < -12 || x > kWidth + 12)
      continue;
    // 13 (1 - 0.955^age), by thirds of the way: close to it, without a power
    const float still = 1 / (1 + age * 0.046f + age * age * 0.00106f + age * age * age * 0.0000163f);
    const float y = float(kRail - smoke.up) - 13 * (1 - still) - age * 0.045f +
                    float(int((h >> 4) % 7) - 3) * std::min(1.0f, age / 22);
    const float r = 1.6f + std::sqrt(age) * 0.72f + float((h >> 8) % 3) * 0.4f;
    const float grey = smoke.bright + (smoke.dull - smoke.bright) * float((h >> 12) % 10) / 22;
    const Tone above = {grey * std::min(1.0f, day.light.r + 0.1f), grey * std::min(1.0f, day.light.g + 0.1f),
                        grey * std::min(1.0f, day.light.b + 0.12f)};
    const Tone below = {above.r * 0.55f + day.low.r * 0.22f, above.g * 0.55f + day.low.g * 0.22f,
                        above.b * 0.55f + day.low.b * 0.22f};
    puff(pen, x, y, r, whole(above), whole(below), std::clamp(1.05f - age / kLife, 0.0f, 0.9f) * 0.62f, -r * 0.1f);
    if (on && age < 9)
      pen.glow(x, y, 6, Rgb(255, 130, 40), 0.6f - age * 0.06f);
  }
}

// ---- the air, and what is nearer than the train ----

void TrainRide::front_(Pen &pen, const Moment &now) const {
  if (landscape_ == CITY)
    return;
  const int64_t way = now.way * 17 / 10;  // quicker than the rails
  const Rgb tuft = lit(kLands[landscape_].tuft, now.day);
  every(way, 9, [&](int x, uint32_t k) {
    const int h = int(hash32(seed_, k, 12) % 7);
    if (h < 4)
      for_line(x, kHeight, x + 1, kHeight - 2 - h, [&](int i, int j) { pen.put(i, j, tuft); });
  });
  every(way, 760, [&](int x, uint32_t) {  // a sign: whistle
    pen.rect(x, 52, 2, 12, lit(Rgb(230, 230, 230), now.day));
    pen.rect(x - 3, 47, 8, 7, lit(Rgb(245, 245, 245), now.day));
    pen.text("Z", x - 1, 48, Rgb(30, 30, 40));
  });
}

void TrainRide::air_(Pen &pen, const Moment &now) const {
  const Air air = landscape_ == CITY ? Air::RAIN : kLands[landscape_].air;
  const float k = now.air, speed = float(kCompositions[style_].speed) / 10;
  if (air == Air::CLEAR || k <= 0)
    return;
  if (air == Air::PETALS) {
    const Rgb petals[2] = {lit(Rgb(250, 160, 194), now.day), lit(Rgb(255, 190, 214), now.day)};
    const float sway = now.angle(fixed(2));
    for (int i = 0; i < 34; i++) {
      const uint32_t h = hash32(seed_, uint32_t(i), 41);
      const int64_t across = int(h % 400) * kOne - now.gone(fixed(1.6f) + int((h >> 9) % 10) * fixed(0.16f));
      const int64_t down = int((h >> 14) % 80) * kOne + now.gone(fixed(0.16f) + int((h >> 20) % 10) * fixed(0.02f)) +
                           fixed(fx::wave(sway + float(i * 31)) * 2);
      pen.put(pen::round(wrapped(across, 210)) - 9, pen::round(wrapped(down, 70)) - 3, petals[i & 1]);
    }
    return;
  }
  if (air == Air::SNOW) {
    const float sway = now.angle(fixed(1));
    int64_t across[3], down[3];
    for (int near = 0; near < 3; near++) {
      across[near] = now.gone(fixed(speed * 0.3f + 0.4f + float(near) * 0.6f));
      down[near] = now.gone(fixed(0.25f + float(near) * 0.2f));
    }
    for (int i = 0; i < 80; i++) {
      const uint32_t h = hash32(seed_, uint32_t(i), 42);
      const int near = i % 3;
      const float x = wrapped(int(h % 400) * kOne - across[near], 200);
      const int64_t swing = fixed(fx::wave(sway + float(i * 40)) * 1.5f);
      const float y = wrapped(int((h >> 12) % 70) * kOne + down[near] + swing, 68);
      tint(pen, pen::round(x) - 4, pen::round(y) - 2, Rgb(236, 242, 255), (0.35f + float(near) * 0.25f) * k);
    }
    return;
  }
  const float part = float(uint32_t(now.time & 255)) / 256;  // of the step
  for (int i = 0; float(i) < 40 * k; i++) {
    const CycleAt fall = cycle_at(now.step(), uint32_t(8 + i % 5), uint32_t(i * 3));
    const uint32_t h = hash32(seed_, uint32_t(i), fall.index + 7);
    const float at = float(fall.at) + part;
    const int x = int(h % 240) - pen::round(at * 6), y = pen::round(at * 9) - 8;
    for_line(x, y, x - 3, y + 5, [&](int a, int b) { tint(pen, a, b, Rgb(170, 180, 214), 0.3f); });
  }
  if (air != Air::STORM)
    return;
  const CycleAt strike = cycle_at(now.step(), 170, 0);
  const uint32_t h = hash32(seed_, strike.index, 44);
  const int t = int(strike.at) - int(h % 100);
  if (t < 0 || t >= 8)
    return;
  const int flash = int((t < 2 ? 46.0f : t == 4 ? 26.0f : 8.0f) * k);
  for (uint8_t *q = pen.row(0), *end = q + kWidth * kHeight * 3; q < end; q++)
    *q = uint8_t(std::min(255, *q + flash));
  if (t >= 6)
    return;
  int x = 20 + int((h >> 8) % 150);
  for (int i = 0; i < 6; i++) {
    const int next = x + int(hash32(h, uint32_t(i)) % 9) - 4;
    for_line(x, i * 4, next, i * 4 + 4, [&](int a, int b) { pen.put(a, b, Rgb(240, 240, 255)); });
    x = next;
  }
}

// ======================= the city =======================

namespace {

constexpr Rgb kNeon[6] = {{255, 60, 130}, {60, 220, 255},  {255, 190, 50},
                          {130, 255, 120}, {190, 110, 255}, {255, 90, 60}};
constexpr int kStreet = kRail + 7;  // its top row: the line is above it

struct Layer {
  float rate;      // how fast it goes by, of the rails
  int wide, low, tall;
  Rgb body;
  int pitch;       // between two windows
  int lit;         // of a hundred windows
  Rgb windows[3];
};
constexpr Layer kLayers[3] = {
    {0.050f, 11, 28, 16, {34, 26, 66}, 2, 30, {{54, 90, 115}, {115, 93, 54}, {115, 68, 32}}},
    {0.125f, 19, 26, 22, {24, 20, 48}, 3, 38, {{78, 130, 166}, {166, 134, 78}, {166, 98, 46}}},
    {0.275f, 34, 34, 24, {14, 12, 28}, 4, 34, {{96, 160, 204}, {204, 165, 96}, {204, 120, 56}}},
};

constexpr int kGlowReach = 24;  // how far a tower lights beside it, at most

// A colour of a layer of the city in the haze of the nearer ones, thicker from two rows down.
class Hazed {
 public:
  Hazed(Rgb c, int layer) : colors_{c, c, c} {
    constexpr Rgb kHaze(70, 36, 90);
    if (layer < 2)
      colors_[1] = colors_[2] = pen::mixed(c, kHaze, 0.16f);
    if (layer < 1)
      colors_[2] = pen::mixed(pen::mixed(c, kHaze, 0.32f), kHaze, 0.16f);
  }
  Rgb at(int row) const { return colors_[row < 28 ? 0 : row < 32 ? 1 : 2]; }

 private:
  Rgb colors_[3];
};

// An invented sign, 5 x 6: strokes from its number, no letter of any alphabet.
void glyph(Pen &pen, uint32_t number, int x, int y, Rgb c) {
  constexpr int8_t kStrokes[7][4] = {{0, 0, 4, 0}, {2, 0, 2, 5}, {0, 3, 4, 3}, {0, 0, 0, 5},
                                     {4, 0, 4, 5}, {0, 5, 4, 5}, {4, 1, 0, 5}};
  const uint32_t q = hash32(number, 1, 2);
  for (uint32_t i = 0; i < 7; i++)
    if ((q >> i & 1) || i == q % 3) {
      const int8_t *s = kStrokes[i];
      for_line(x + s[0], y + s[1], x + s[2], y + s[3], [&](int a, int b) { pen.put(a, b, c); });
    }
}

}  // namespace

// The silhouettes of a layer of towers; the haze is over what is behind the nearer ones, deeper towards the ground.
struct TrainRide::Skyline {
  uint8_t tops[4][kWidth];  // per column, the top row of the nearest tower of the layers from this one on
};

// Calls draw(x, hash, top row, width) for each tower of a layer that may show.
template<typename Draw> void TrainRide::each_tower_(const Moment &now, int number, const Draw &draw) const {
  const Layer &layer = kLayers[number];
  const int64_t way = now.gone(fixed(layer.rate * float(kCompositions[style_].speed) / 10)) + 5000 * kOne;
  every(way, layer.wide, [&](int x, uint32_t k) {
    const uint32_t h = hash32(seed_, k, uint32_t(number));
    const int wide = layer.wide - int((h >> 5) % 3) - (number == 2 ? 4 : 0);
    if (x < kWidth + kGlowReach && x + wide + kGlowReach > 0)
      draw(x, h, layer.low - int(h % uint32_t(layer.tall)), wide);
  });
}

void TrainRide::towers_(Pen &pen, const Moment &now, int number, const Skyline &skyline) const {
  const Layer &layer = kLayers[number];
  const int pitch = layer.pitch, pane = number == 2 ? 2 : 1;
  const Hazed body(layer.body, number), edge(pen::scaled(layer.body, 1.5f), number);
  const Hazed windows[3] = {{layer.windows[0], number}, {layer.windows[1], number}, {layer.windows[2], number}};
  const uint8_t *hidden = skyline.tops[number + 1];  // from that row down, by the nearer layers
  const uint64_t step = now.step();
  each_tower_(now, number, [&](int x, uint32_t h, int top, int wide) {
    for (int i = std::max(0, -x); i < wide && x + i < kWidth; i++) {
      const Hazed &color = i ? body : edge;
      uint8_t *q = pen.row(top) + (x + i) * 3;
      for (int y = top, bottom = hidden[x + i]; y < bottom; y++, q += kWidth * 3)
        Pen::write(q, color.at(y));
    }
    const auto light = [&](int i, int y, const Hazed &color) {
      for (int a = std::max(0, x + i); a < std::min(kWidth, x + std::min(wide, i + pane)); a++)
        for (int b = y; b < y + pane && b < hidden[a]; b++)
          pen.put(a, b, color.at(b));
    };
    for (int i = 1; i < wide - 1; i += pitch) {
      const int a = std::clamp(x + i, 0, kWidth - 1);
      if (x + i + pane <= 0 || x + i >= kWidth)
        continue;
      const uint32_t column = hash32(h, uint32_t(i));
      for (int y = 2; top + y < hidden[a]; y += pitch) {
        const uint32_t q = grain(column, uint32_t(y));
        if (int(q % 100) < layer.lit)
          light(i, top + y, windows[q % 7 == 0 ? 0 : q % 5 ? 1 : 2]);
      }
    }
    for (uint32_t i = 0; i < 2; i++) {  // someone goes to bed
      const uint32_t b = hash32(h, i, uint32_t(step >> 6));
      if (b % 3 == 0)
        light(1 + int((b >> 8) % 4) * pitch, top + 2 + int(b % 9) * pitch, body);
    }
    if (number && h % 3 == 0) {  // a sign down its front, that flickers
      const Rgb c = kNeon[(h >> 7) % 6];
      const int signs = 3 + int((h >> 10) % 2), left = x + ((h >> 13) & 1 ? 1 : wide - 7);
      pen.rect(left - 1, top + 3, 7, signs * 7 + 1, pen::scaled(c, 0.12f));
      if ((step + h) % 260 > 9 || (step & 2)) {
        pen.glow(float(left + 2), float(top + 3) + float(signs) * 3.5f, 14, c, 0.30f);
        for (int j = 0; j < signs; j++)
          glyph(pen, h + uint32_t(j), left, top + 5 + j * 7, c);
      }
    }
    if (number == 1 && h % 7 == 1) {  // a mast and its red light
      const int middle = x + wide / 2;
      if (step % 40 < 20)
        pen.glow(float(middle), float(top - 4), 4, Rgb(255, 40, 40), 0.9f);
      pen.rect(middle, top - 4, 1, 5, layer.body);
    }
    if (number == 2 && h % 4 == 2 && top > 12) {  // a screen on its roof
      const Tone a = tone(kNeon[(h >> 4) % 6]), b = tone(kNeon[(h >> 9) % 6]);
      Rgb shades[33];
      for (int i = 0; i <= 32; i++)
        shades[i] = whole(mixed(a, b, float(i) / 32));
      pen.rect(x + 2, top - 11, 24, 11, Rgb(8, 8, 14));
      const int across = int(now.angle(fixed(5))), down = int(now.angle(fixed(-3)));
      for (int i = std::max(0, -x - 3); i < 22 && x + 3 + i < kWidth; i++) {
        const int own = waves_[(i * 9 + across) & 255];
        uint8_t *q = pen.row(top - 10) + (x + 3 + i) * 3;
        for (int j = 0; j < 9; j++, q += kWidth * 3)
          Pen::write(q, shades[(own + waves_[(j * 17 + i * 5 + down) & 255] + 130) >> 3]);
      }
      pen.glow(float(x + 14), float(top - 5), 22, whole(a), 0.18f);
    }
  });
}

// Three rows of towers in the haze, and the street under the line.
void TrainRide::city_(Pen &pen, const Moment &now) const {
  Skyline skyline;
  std::fill(std::begin(skyline.tops[3]), std::end(skyline.tops[3]), uint8_t(kRail + 1));
  for (int number = 2; number >= 0; number--) {
    uint8_t *tops = skyline.tops[number];
    std::copy(std::begin(skyline.tops[number + 1]), std::end(skyline.tops[number + 1]), tops);
    each_tower_(now, number, [&](int x, uint32_t, int top, int wide) {
      for (int i = std::max(0, x); i < std::min(kWidth, x + wide); i++)
        tops[i] = std::min(tops[i], uint8_t(top));
    });
  }
  const int lowest = *std::max_element(std::begin(skyline.tops[0]), std::end(skyline.tops[0]));
  for (int y = 0; y < lowest; y++) {
    const uint8_t *c = &night_[size_t(y) * 3];
    pen.span(0, kWidth - 1, y, Hazed(Rgb(c[0], c[1], c[2]), 0).at(y));
  }
  pen.glow(150, 11, 20, Rgb(150, 120, 170), 0.4f);
  pen.disc(150, 11, 6, Rgb(240, 226, 220));
  for (int number = 0; number < 3; number++)
    towers_(pen, now, number, skyline);
  street_(pen, now);
}

void TrainRide::street_(Pen &pen, const Moment &now) const {
  const float speed = float(kCompositions[style_].speed) / 10;
  for (int y = kStreet; y < kHeight; y++)
    pen.span(0, kWidth - 1, y, whole(mixed({26, 20, 40}, {16, 14, 24}, float(y - kStreet) / 10)));
  const int64_t near = now.gone(fixed(speed * 0.5f));
  const float ripple = now.angle(fixed(3));
  for (uint32_t i = 0; i < 24; i++) {  // the neons in the wet road
    const uint32_t h = hash32(seed_, i, 61);
    const float x = wrapped(int(h % 260) * kOne - near, 230) - 18;
    for (int y = kStreet + 1; y < kHeight; y++)
      pen.add(pen::round(x + fx::wave(float(y * 40) + ripple)), y, kNeon[h % 6], 56);
  }
  for (uint32_t i = 0; i < 9; i++) {  // the cars, going away then coming
    const float own = float(i % 3);
    const int64_t slow = now.gone(fixed(speed * 0.5f - 0.9f + own * 0.2f));
    const int64_t fast = now.gone(fixed(speed * 0.6f + 1.6f + own * 0.3f));
    const float away = wrapped(int(hash32(seed_, i, 3) % 300) * kOne - slow, 300);
    const float coming = wrapped(int(hash32(seed_, i, 4) % 300) * kOne - fast, 300);
    pen.glow(away - 50, 56, 5, Rgb(255, 40, 30), 0.7f);
    pen.rect(pen::round(away) - 50, 56, 3, 1, Rgb(255, 90, 70));
    pen.glow(coming - 50, 61, 6, Rgb(255, 240, 200), 0.6f);
    pen.rect(pen::round(coming) - 50, 61, 3, 1, Rgb(255, 250, 230));
  }
  every(now.way, 58, [&](int x, uint32_t) {  // the pillars of the line
    pen.rect(x, kStreet, 6, kHeight - kStreet, Rgb(40, 38, 56));
    pen.rect(x, kStreet, 1, kHeight - kStreet, Rgb(84, 80, 112));
  });
  int at = int((now.way >> 16) % 12);
  uint8_t *q = pen.row(kRail + 1);
  for (int x = 0; x < kWidth; x++, q += 3) {
    constexpr int kDown = kWidth * 3;
    const Rgb side = at == 0 ? Rgb(84, 80, 112) : Rgb(46, 42, 62);
    Pen::write(q, Rgb(150, 150, 176));
    Pen::write(q + kDown, at % 6 < 3 ? Rgb(30, 28, 42) : Rgb(60, 56, 80));
    for (int j = 2; j < 5; j++)
      Pen::write(q + j * kDown, side);
    Pen::write(q + 5 * kDown, Rgb(22, 20, 32));
    at = at == 11 ? 0 : at + 1;
  }
}

// ======================= a frame =======================

void TrainRide::render(Pen &pen, uint64_t time, float hour, bool weather) const {
  const Composition &line = kCompositions[style_];
  Moment now;
  now.time = time;
  now.way = int64_t(time) * line.speed * 256 / 10;
  now.place = now.way + (4000 + int64_t(seed_ % 7) * long_) * kOne;
  now.air = weather ? 1 : 0;
  if (landscape_ == CITY) {
    now.day = day_at(kNightHour);
    now.day.light = {0.6f, 0.58f, 0.78f};
    city_(pen, now);
  } else {
    const Land &land = kLands[landscape_];
    if (hour < 0) {
      constexpr uint64_t kLoop = uint64_t(kDayMs) * 256;
      hour = float(uint32_t(time * kStepMs % kLoop)) / float(kLoop) + land.dawn;
      hour -= float(int(hour));
    }
    now.day = day_at(hour);
    if (land.air == Air::STORM && weather) {  // it comes and goes
      now.air = fx::smoothstep(0, 1, fx::wave(now.angle(fixed(0.12f)) - 40) * 1.6f);
      Day &day = now.day;
      const float dim = 0.3f + 0.7f * day.light.r;
      const Tone cloud = scaled({64, 70, 88}, dim);
      day.top = mixed(day.top, cloud, now.air * 0.85f);
      day.middle = mixed(day.middle, cloud, now.air * 0.85f);
      day.low = mixed(day.low, scaled({150, 150, 150}, dim), now.air * 0.85f);
      day.light = scaled(day.light, 1 - now.air * 0.25f);
    }
    sky_(pen, now);
    horizon_(pen, now);
    ground_(pen, now, land.viaduct ? kHeight : kRail + 1);
    things_(pen, now);
    bank_(pen, now);
  }
  if (line.wire)
    wires_(pen, now);
  cars_(pen, now);
  front_(pen, now);
  if (weather)
    air_(pen, now);
}

// ======================= the effect =======================

namespace {

// The land of each train.
constexpr int kOwnLand[TrainRide::kTrains] = {TrainRide::COUNTRY, TrainRide::BAY,    TrainRide::PLAINS,
                                              TrainRide::NORTH,   TrainRide::DESERT, TrainRide::CITY};

constexpr float kLights[] = {0.17f, 0.35f, 0.67f, 0.85f};  // morning, day, evening, night: places in the day

}  // namespace

TrainEffect::TrainEffect(const Params &params)
    : style_(place_of(params, "style", {"steam", "bullet", "freight", "night", "frontier", "metro"})),
      landscape_(place_of(params, "landscape", {"country", "bay", "plains", "north", "desert", "city"})),
      hour_(-1),
      weather_(param_bool(params, "weather", true)),
      pace_(params) {
  const int light = place_of(params, "light", {"morning", "day", "evening", "night"});
  if (light >= 0)
    hour_ = kLights[light];
}

void TrainEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  begun_ = false;
}

// A chapter of the tour: the trains in an order drawn for each round. Without the tour, there is one chapter.
void TrainEffect::begin_(uint32_t chapter) {
  int train = style_;
  uint32_t seed = seed_;
  if (style_ == kTour) {
    int order[TrainRide::kTrains];
    for (int i = 0; i < TrainRide::kTrains; i++)
      order[i] = i;
    Rng rng = rng_of(seed_, chapter / TrainRide::kTrains, 3);
    for (int i = TrainRide::kTrains - 1; i > 0; i--)
      std::swap(order[i], order[fx::below(rng, i + 1)]);
    train = order[chapter % TrainRide::kTrains];
    seed = hash32(seed_, chapter, 9);
  }
  ride_.begin(seed, train, landscape_ < 0 ? kOwnLand[train] : landscape_);
  chapter_ = chapter;
  begun_ = true;
}

// The cliff that hides the change of train, t steps after it has come in: it covers the whole display at kCliff.
// ask: draws nothing, says whether it does.
bool TrainEffect::cliff_(Pen &pen, float t, bool ask) const {
  constexpr Rgb kRock[4] = {{58, 52, 60}, {48, 43, 52}, {68, 61, 66}, {40, 36, 46}};
  constexpr int kEdge = 26, kLong = 680;
  const int left = kWidth + 20 - pen::round(t * 14), right = left + kLong;
  if (ask)
    return left < -16 && right > kWidth + 16;
  Rgb tones[2][4][kEdge + 1];  // darker inside
  for (int light = 0; light < 2; light++)
    for (int i = 0; i < 4; i++)
      for (int e = 0; e <= kEdge; e++)
        tones[light][i][e] = pen::scaled(kRock[i], (1.15f - float(e) / kEdge * 0.72f) * (light ? 1.0f : 0.8f));
  for (int y = 0; y < kHeight; y++) {
    const int lean = pen::ceil(float(kHeight - y) * 0.16f) + int(grain(uint32_t(y >> 2), chapter_) & 3);
    const int first = std::max(0, left + lean), last = std::min(kWidth - 1, right - lean);
    const auto &row = tones[(y & 3) != 0];
    uint8_t *q = pen.row(y) + first * 3;
    const Rgb *rock = row[0];
    for (int x = first; x <= last; x++, q += 3) {
      const int v = x - left, u = v + (y >> 1);
      if (x == first || (u & 7) == 0)
        rock = row[grain(uint32_t(u >> 3), uint32_t(y >> 2)) & 3];
      Pen::write(q, rock[std::min(kEdge, std::min(v, right - x))]);
    }
  }
  return true;
}

void TrainEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t time = pace_.at(elapsed_ms) * 256 / kStepMs;  // in 256ths of a step
  Pen pen(canvas.data());
  if (style_ != kTour) {
    if (!begun_)
      begin_(0);
    ride_.render(pen, time, hour_, weather_);
    return;
  }
  constexpr uint32_t kLong = kChapter * 256;
  const uint32_t chapter = uint32_t(time / kLong), at = uint32_t(time % kLong);
  if (!begun_ || chapter != chapter_)
    begin_(chapter);
  // The end of the cliff that hid the change, or the beginning of the next one.
  const float step = float(at) / 256;
  float t = -1;
  if (step < kCliff && chapter > 0)
    t = step + kCliff;
  else if (step >= kChapter - kCliff)
    t = step - (kChapter - kCliff);
  if (t < 0 || !cliff_(pen, t, true))
    ride_.render(pen, at + 40 * 256, hour_, weather_);
  if (t >= 0)
    cliff_(pen, t, false);
}

void register_train(Registry &registry) { registry.effects().add<TrainEffect>("train"); }

}  // namespace megazillo
