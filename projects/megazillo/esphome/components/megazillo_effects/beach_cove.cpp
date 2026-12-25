#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "beach_scenes.h"

#include <cmath>

namespace megazillo {
namespace beach {

using namespace zilloscope;
using fx::between;
using fx::word;
using fx::wave;

// The colours of an hour, and the light it puts on things.
struct Cove::Hour {
  Rgb top, low, far, near, sand;  // the sky, the sea, the beach
  Light light;
  float night;       // 0 to 1
  bool sun, moon;    // what is up, where
  float x, y;
  Rgb shine, foam;

  static Hour at(uint64_t now);
};

namespace {

struct Time {
  float at;  // part of the day
  Rgb top, low, far, near, sand, light;
  float night;
};
constexpr Time kTimes[] = {
    {0, {46, 140, 226}, {170, 224, 242}, {20, 120, 178}, {70, 206, 200}, {240, 210, 150}, {255, 255, 255}, 0},
    {0.24f, {46, 140, 226}, {180, 226, 238}, {20, 120, 178}, {70, 206, 200}, {240, 210, 150}, {255, 255, 255}, 0},
    {0.36f, {78, 116, 200}, {255, 204, 128}, {50, 106, 160}, {130, 180, 170}, {242, 190, 124}, {255, 228, 192}, 0},
    {0.45f, {84, 48, 132}, {255, 116, 60}, {96, 58, 124}, {214, 112, 104}, {208, 130, 104}, {240, 172, 160}, 0},
    {0.53f, {24, 22, 76}, {136, 58, 112}, {32, 34, 88}, {64, 60, 116}, {104, 74, 100}, {150, 126, 176}, 0.4f},
    {0.61f, {4, 6, 28}, {18, 30, 72}, {6, 18, 48}, {18, 48, 84}, {52, 50, 78}, {104, 114, 172}, 1},
    {0.84f, {4, 6, 28}, {18, 30, 72}, {6, 18, 48}, {18, 48, 84}, {52, 50, 78}, {104, 114, 172}, 1},
    {0.92f, {66, 78, 154}, {255, 170, 150}, {74, 100, 156}, {160, 172, 184}, {204, 162, 142}, {226, 196, 204}, 0.1f},
    {1, {46, 140, 226}, {170, 224, 242}, {20, 120, 178}, {70, 206, 200}, {240, 210, 150}, {255, 255, 255}, 0},
};
constexpr Rgb kBlueFoam{70, 220, 255};  // by night the foam shines by itself
constexpr float kFireX = 156;

}  // namespace

Cove::Hour Cove::Hour::at(uint64_t now) {
  float day = float(uint32_t(now % kDay)) / float(kDay) + 0.24f;  // it starts in the afternoon
  if (day >= 1)
    day -= 1;
  int i = 1;
  while (kTimes[i].at < day)
    i++;
  const Time &a = kTimes[i - 1], &b = kTimes[i];
  const float k = (day - a.at) / (b.at - a.at);
  Hour hour;
  hour.top = mixed(a.top, b.top, k);
  hour.low = mixed(a.low, b.low, k);
  hour.far = mixed(a.far, b.far, k);
  hour.near = mixed(a.near, b.near, k);
  hour.sand = mixed(a.sand, b.sand, k);
  const Rgb light = mixed(a.light, b.light, k);
  hour.light = {light.r + 1, light.g + 1, light.b + 1};
  hour.night = lerp(a.night, b.night, k);
  const float sun = (day + 0.1f >= 1 ? day - 0.9f : day + 0.1f) / 0.57f, moon = (day - 0.55f) / 0.36f;
  hour.sun = sun < 1;
  hour.moon = !hour.sun && moon > 0 && moon < 1;
  hour.x = hour.sun ? 84 + 56 * sun : 92 + 70 * moon;
  hour.y = hour.sun ? 29 - 25 * wave(sun * 128) : hour.moon ? 30 - 24 * wave(moon * 128) : 64;
  hour.shine = hour.sun ? mixed({255, 250, 210}, {255, 150, 70}, fx::clamp01((hour.y - 8) / 12)) : Rgb(190, 210, 255);
  hour.foam = mixed(light, kBlueFoam, hour.night * 0.65f);
  return hour;
}

void Cove::start(uint32_t seed) {
  start_(seed);
  const auto swell = [](float turn) {  // it comes up fast, and goes slowly
    turn = fx::wrapf(turn, 1);
    return 5.5f * (turn < 0.34f ? fx::ease(turn / 0.34f) : 1 - fx::ease((turn - 0.34f) / 0.66f));
  };
  for (int i = 0; i < 256; i++) {
    const float turn = float(i) / 256;
    swell_[i] = swell(turn);
    wet_[i] = 0;
    for (int k = 0; k < 9; k++)
      wet_[i] = std::max(wet_[i], swell(turn - float(k * 550) / float(kSwell)) - float(k) * 0.28f);
  }
  for (int x = 0; x < kWidth; x++) {
    const float c = float(x);
    shore_x_[x] = 44.5f + 1.6f * wave(c * 2.1f + 90) + 0.8f * wave(c * 5.3f);
    shift_[x] = 18 * wave(c * 1.7f + 30);
    const float u = (c - 158) / 30, v = (c - 196) / 34;
    hills_[0][x] = int8_t(x < 128 ? 0 : whole(5 * std::max(0.0f, 1 - u * u) + 0.5f * wave(c * 9)));
    hills_[1][x] = int8_t(x < 128 ? 0 : whole(9 * std::max(0.0f, 1 - v * v) + 0.6f * wave(c * 13)));
  }
}

void Cove::sky_(Pen &pen, const Hour &hour, uint64_t now) {
  const Rgb low = hour.low;
  for (int y = 0; y < kHorizon; y++) {
    const float t = float(y) / float(kHorizon - 1);
    pen.span(0, kWidth - 1, y, mixed(hour.top, low, t * fx::sqrt(t)));
  }
  if (hour.night > 0.2f)
    for (uint32_t i = 0; i < 46; i++) {
      const uint32_t z = hash32(seed_, i, 13) & 255;
      const float light = 90 + float(z) * 0.4f + 60 * swing(now, 2000 + z * 12, float(z));
      pen.add(int(hash32(seed_, i, 11) % kWidth), int(hash32(seed_, i, 12) % 22), Rgb(220, 226, 255), int(hour.night * light));
    }
  if (hour.night > 0.8f) {  // a shooting star
    const CycleAt c = cycle_at(now, 11000, hash32(seed_, 21) % 11000);
    if (c.at < 700) {
      Rng rng = rng_of(seed_, 22, c.index);
      const float x = float(80 + fx::below(rng, 100));
      const float y = float(1 + fx::below(rng, 7));
      for (int k = 0; k < 14; k++) {
        const float gone = float(c.at) / 700 * 34 - float(k);
        if (gone > 0)
          pen.add(whole(x - gone), whole(y + gone * 0.35f), kWhite, (14 - k) * 230 / 14);
      }
    }
  }
  if (hour.sun) {
    pen.glow(hour.x, hour.y, 34, hour.shine, 0.35f);
    const Rgb disc = mixed(hour.shine, kWhite, 0.35f);
    Pen::rows_of_disc(hour.x, hour.y, 6, [&](int y, int left, int right) { pen.span(left, right, y, disc); }, 0, kHorizon);
  } else if (hour.moon) {
    pen.glow(hour.x, hour.y, 20, hour.shine, 0.22f);
    Pen::rows_of_disc(hour.x, hour.y, 4.6f, [&](int y, int left, int right) {
      const float dy = float(y) - hour.y + 1.4f;
      for (int x = left; x <= right; x++) {
        const float dx = float(x) - hour.x - 2.4f;
        if (dx * dx + dy * dy > 15)
          pen.put(x, y, Rgb(240, 240, 220));
      }
    }, 0, kHorizon);
  }
  const Rgb cloud = mixed(low, hour.night > 0.5f ? Rgb(70, 84, 130) : kWhite, 0.55f);
  clouds(pen, seed_, now, 760, cloud, mixed(low, cloud, 0.45f), 200, kHorizon);
  const Rgb back = mixed(low, hour.far, 0.45f), front = mixed(low, mixed(hour.far, hour.light.of({20, 90, 70}), 0.6f), 0.75f);
  for (int x = 128; x < kWidth; x++) {
    for (int k = 1; k <= hills_[0][x]; k++)
      pen.put(x, kHorizon - k, back);
    for (int k = 1; k <= hills_[1][x]; k++)
      pen.put(x, kHorizon - k, front);
  }
}

// Where the water is on the sand, by column.
void Cove::shore_(uint64_t now) {
  const float turn = float(uint32_t(now % kSwell)) * 256 / float(kSwell), high = 0.8f + 0.2f * swing(now, 53000);
  for (int x = 0; x < kWidth; x++) {
    const float at = fx::wrapf(turn + shift_[x], 256);
    const int i = int(at) & 255;
    rise_[x] = at / 256;
    edge_[x] = shore_x_[x] + swell_[i] * high;
    dry_[x] = int16_t(pen::ceil(edge_[x]));
    damp_[x] = int16_t((shore_x_[x] + wet_[i] * high) * 16);
  }
}

void Cove::sea_(Pen &pen, const Hour &hour, uint64_t now) const {
  const int t1 = int(now % 25600) * 256 / 100, t2 = int(now % 40960) * 256 / 160;  // in 256ths of a step of the table
  const bool orb = hour.sun || hour.moon;
  const Rgb pale = hour.light.of({255, 240, 200});
  const uint32_t grit = word(Rgb(90, 60, 50)), wet = word(mixed(mixed(hour.sand, hour.low, 0.35f), {60, 40, 50}, 0.22f));
  for (int y = kHorizon; y < kHeight; y++) {
    // The colours of the row: the water, its lights and its hollows; the sand, dry to wet, plain or with grit.
    const float k = std::min(1.0f, float(y - kHorizon) / 22);
    const Rgb plain = mixed(hour.far, hour.near, k * (0.5f * k + 0.5f));
    const uint32_t sea = word(plain), lit = word(mixed(plain, hour.low, 0.28f + k * 0.12f)),
                   hollow = word(mixed(plain, hour.far, 0.45f));
    uint32_t sand[8][3];
    if (y >= 40) {
      sand[0][0] = word(mixed(hour.sand, pale, fx::clamp01(float(y - 50) / 26) * 0.4f));
      sand[0][1] = between(sand[0][0], grit, 18);
      sand[0][2] = between(sand[0][0], grit, 46);
      for (uint32_t level = 1; level < 8; level++)
        for (int i = 0; i < 3; i++)
          sand[level][i] = between(sand[0][i], wet, level * 256 / 7);
    }
    const int step1 = whole((9 - 6 * k) * 256), step2 = whole((5 - 3 * k) * 256);
    int a = (y * 47 * 256 + t1) & 0xFFFF, b = (-y * 71 * 256 - t2) & 0xFFFF;
    const uint8_t *grain = &grain_[size_t(y) * kWidth];
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3, a += step1, b += step2) {
      if (y < dry_[x]) {
        const int v = sine_[a >> 8 & 255] + sine_[b >> 8 & 255];
        fx::write(q, v > 230 ? lit : v < -281 ? hollow : sea);
      } else {
        const int grade = grain[x] < 26 ? 2 : grain[x] < 70 ? 1 : 0, damp = damp_[x] - y * 16;
        fx::write(q, sand[damp > 0 ? std::min(7, 2 + (damp * 17 >> 6)) : 0][grade]);
      }
    }
    if (!orb)
      continue;
    // The sun or the moon on the water, wider as it comes near.
    const float reach = 4 + float(y - kHorizon) * 0.75f, inverse = 1 / reach;
    const int first = std::max(0, pen::ceil(hour.x - reach)), last = std::min(kWidth - 1, pen::floor(hour.x + reach));
    a = (y * 47 * 256 + t1 + step1 * first) & 0xFFFF, b = (-y * 71 * 256 - t2 + step2 * first) & 0xFFFF;
    const float strong = hour.sun ? 0.85f * 256 : 0.6f * 256;
    for (int x = first; x <= last; x++, a += step1, b += step2) {
      const float d = std::fabs(float(x) - hour.x) * inverse;
      const int v = sine_[a >> 8 & 255] + sine_[b >> 8 & 255];
      if (y < dry_[x] && float(v) > d * 384 - 128)
        pen.mix(x, y, hour.shine, int((1 - d) * strong));
    }
  }
}

// The wave that rolls in, then what it leaves at the edge of the sand.
void Cove::foam_(Pen &pen, const Hour &hour, uint64_t now) const {
  const int t1 = int(now % 25600) / 100, t2 = int(now % 40960) / 160;
  for (int x = 0; x < kWidth; x++) {
    const float rise = rise_[x], roll = 31 + 14 * rise, thick = 0.5f + rise * 1.4f;
    const int torn = sine(x * 6 + (40 * sine((x * 589 >> 8) + t2) >> 8));
    if (float(torn) > 128 - rise * 384)
      for (int y = pen::ceil(roll - thick); y < std::min(int(dry_[x]), pen::floor(roll + thick) + 1); y++)
        pen.mix(x, y, hour.foam, int(64 + 166 * rise));
    for (int y = dry_[x] - 1; y > dry_[x] - 7; y--) {
      const float far = edge_[x] - float(y);
      if (far < 1.3f)
        pen.put(x, y, hour.foam);
      else if (far < 6 && float(grain_[size_t(y * kWidth + x)] + (60 * sine(x * 11 + y * 30 + t1) >> 8)) > 120 + far * 22)
        pen.mix(x, y, hour.foam, int((0.7f - far * 0.08f) * 256));
    }
  }
}

// Two of them, that leap one after the other.
void Cove::dolphins_(Pen &pen, const Hour &hour, uint64_t now) {
  static constexpr toon::Tones kBack{{92, 124, 164}, {140, 170, 200}, {220, 230, 236}};
  constexpr int kLevel = 33;
  const CycleAt c = cycle_at(now, 37000, 14000);
  if (c.at >= 5000)
    return;
  const float from = float(96 + hash32(seed_, 41, c.index) % 60), toward = hash32(seed_, 42, c.index) & 1 ? 1.0f : -1.0f;
  int16_t level[kWidth];
  std::fill(level, level + kWidth, int16_t(kLevel));
  for (int k = 0; k < 6; k++) {
    const float t = float(int(c.at) - k * 700) / 1300;
    if (t <= 0 || t >= 1)
      continue;
    const float x = from + toward * (float(k * 9) + t * 16), y = kLevel - 10 * wave(t * 128);
    const float vx = 16, vy = -31.416f * wave(t * 128 + 64), n = 1 / fx::sqrt(vx * vx + vy * vy), ux = vx * n, uy = vy * n;
    toon::Toon &shape = passing_.describe(1);
    shape.group().stroke(0, -1, -ux * 2, -3.4f, 0.9f, 0.3f, kBack.base);
    shape.stroke(ux * 2, uy * 2, ux * 5, uy * 5, 1.4f, 0.5f, kBack).stroke(-ux * 4, -uy * 4, ux * 2, uy * 2, 0.8f, 1.9f, kBack);
    passing_.bake();
    passing_.stamp(pen, whole(x), whole(y), toward < 0, hour.light, Rgb(34, 54, 88), Water{level, 0});
    if (t < 0.16f || t > 0.84f)
      for (int i = -2; i <= 2; i++)
        pen.put(whole(x) + i, kLevel - (i > -2 && i < 2 ? 1 : 0), hour.foam);
  }
}

void Cove::nessie_(Pen &pen, const Hour &hour, const Visit &visit, uint64_t now) {
  constexpr float kLevel = 38;
  const float toward = visit.right ? 1.0f : -1.0f;
  // She stops in the open, clear of the palms.
  const float x = 96 + toward * (visit.way - 0.5f) * 260 + (34 - toward * 17) * wave(visit.way * 128);
  const float deep = 1 - fx::ease((visit.u - 0.08f) / 0.12f) + fx::ease((visit.u - 0.84f) / 0.12f);
  int16_t level[kWidth];
  const float ripple = float(uint32_t(now % 3584)) / 14;
  for (int i = 0; i < kWidth; i++)
    level[i] = int16_t(pen::ceil(kLevel + 0.8f * wave(float(i * 10) + ripple)));
  beach::draw(pen, Family{her_, baby_, then_[0], then_[2]},
              Nessie{x, kLevel + deep * 34, visit.right, 1.05f, visit.looks, visit.outfit, false}, hour.light, Water{level, 0});
  if (deep >= 0.8f)
    return;
  for (int i = -20; i < 17; i++) {
    const int column = whole(x + toward * float(i));
    if (column >= 0 && column < kWidth && sine(i * 31 + int(now % 2304) / 9) > -77)
      pen.mix(column, level[column], hour.foam, 190);
  }
  for (int k = 0; k < 26; k++)
    if (k % 5 < 3) {
      pen.mix(whole(x - toward * (18 + float(k) * 1.6f)), whole(39 + float(k) * 0.12f), hour.foam, 150 - k * 5);
      pen.mix(whole(x - toward * (12 + float(k) * 1.6f)), whole(41 + float(k) * 0.05f), hour.foam, 120 - k * 4);
    }
  if (hour.night > 0.3f)
    pen.glow(x, 40, 26, kBlueFoam, hour.night * 0.22f);
}

void Cove::fire_(Pen &pen, const Hour &hour, uint64_t now) const {
  const int x = int(kFireX);
  const Rgb log = hour.light.of({120, 74, 52}), under = hour.light.of({90, 54, 44});
  for (int i = -5; i <= 5; i++) {
    pen.put(x + i, 60 - ((i + 5) >> 2), log);
    pen.put(x + i, 58 + ((i + 5) >> 2), under);
  }
  static constexpr int8_t kStones[6][2] = {{-7, 60}, {-5, 61}, {-2, 62}, {2, 62}, {5, 61}, {7, 60}};
  for (const auto &stone : kStones) {
    pen.put(x + stone[0], stone[1], hour.light.of({150, 140, 140}));
    pen.put(x + stone[0] + 1, stone[1], hour.light.of({110, 100, 110}));
  }
  const float lit = fx::clamp01((hour.night - 0.1f) * 2);
  if (lit <= 0)
    return;
  const float flicker = 1 + 0.12f * swing(now, 370) + 0.1f * swing(now, 610);
  pen.glow(kFireX, 56, 34 * flicker, Rgb(255, 130, 40), 0.5f * lit);
  struct Flame {
    Rgb color;
    float r, high;
  };
  static constexpr Flame kFlames[3] = {{{236, 70, 24}, 4, 9}, {{255, 150, 36}, 3, 7}, {{255, 232, 130}, 1.8f, 4}};
  for (const Flame &flame : kFlames)
    for (int k = 0; k <= 6; k++) {
      const float z = float(k) / 6;
      pen.disc(kFireX + z * 2.4f * swing(now, 540, float(k * 40)), 58 - z * flame.high * flicker * lit,
               flame.r * (1 - z * 0.85f) * lit, flame.color);
    }
  for (uint32_t i = 0; i < 9; i++) {  // sparks
    const uint32_t period = 1700 + i * 130;
    const CycleAt c = cycle_at(now, period, i * 300);
    const float t = float(c.at) / float(period), from = float(hash32(seed_, 51, i, c.index) >> 8) / 16777216.0f - 0.5f;
    pen.add(whole(kFireX + from * 8 + t * 5 * swing(now, 1300, float(i * 30))), whole(51 - t * 26), Rgb(255, 150, 50),
            int((1 - t) * 220 * lit));
  }
  for (uint32_t i = 0; i < 7; i++)  // fireflies
    pen.add(whole(float(90 + i * 14) + 9 * swing(now, 9100 + i * 700, float(i * 50))),
            whole(48 + 6 * swing(now, 7300 + i * 500, float(i * 80))), Rgb(200, 255, 90),
            int(std::max(0.0f, swing(now, 2300 + i * 210, float(i * 37))) * 200 * lit));
}

void Cove::hammock_(Pen &pen, const Hour &hour, const Visit &visit, uint64_t now) {
  const Light &light = hour.light;
  const bool wow = visit.there && visit.u > 0.37f && visit.u < 0.715f;
  const float sway = 2.2f * swing(now, 5200), y = 48 + 0.4f * swing(now, 3600);
  const int lx = whole(40 + sway), ly = whole(y);
  pen.glow(42 + sway, 62, 15, -45, -40, -30);
  if (llama_.due(then_[1], wow)) {
    toon::Toon &t = llama_.describe(1);
    t.group().stroke(-15, -8, -19, -5, 1.5f, 1.3f, kFace).stroke(-9, -1, -15, -8, 2, 1.6f, kWool);
    t.stroke(-8, 0, 8, 0, 4.6f, 5.2f, kWool).stroke(9, -1, 13, -8, 3.2f, 2.6f, kWool);
    add_head(t, 14, -11, 1, wow, then_[1]);
    llama_.bake();
  }
  llama_.stamp(pen, lx, ly, false, light, kWoolEdge);
  draw_glasses(pen, float(lx + 14), float(ly - 11), 1, wow, light);

  // On its belly a coconut, a straw, a paper parasol.
  const int cx = lx + 2, cy = ly - 7;
  const Rgb straw = light.of({240, 70, 90});
  pen.rect(cx - 2, cy, 5, 3, light.of({126, 76, 50}));
  pen.span(cx - 2, cx + 2, cy, light.of({250, 244, 226}));
  pen.put(cx + 1, cy - 1, straw);
  pen.put(cx + 2, cy - 2, straw);
  pen.put(cx - 1, cy - 1, light.of({90, 60, 50}));
  pen.span(cx - 3, cx, cy - 2, light.of({255, 190, 60}));
  pen.span(cx - 2, cx - 1, cy - 3, light.of({90, 210, 200}));

  // The net in front, between the two palms.
  static constexpr Rgb kStripes[4] = {{230, 70, 80}, {250, 236, 210}, {40, 160, 170}, {250, 190, 70}};
  const Rgb rope = light.of({236, 220, 190}), hem = light.of({120, 50, 70});
  for (int x = 15; x <= 69; x++) {
    const float z = float(x - 14) / 56, bend = wave(z * 128), at = z - sway * bend / 56;
    const int top = whole(37 + 60 * at * (1 - at) - 0.3f * std::fabs(sway) * bend);
    const float wide = 5.5f * fx::clamp01(bend * 1.7f - 0.35f);
    if (wide < 0.5f) {
      pen.put(x, top, rope);
      continue;
    }
    const Rgb stripe = light.of(kStripes[x >> 1 & 3]);
    for (int k = 0; float(k) <= wide; k++)
      pen.put(x, top - 1 + k, float(k) >= wide - 1 ? hem : stripe);
  }
  if (wow && visit.u < 0.46f)
    pen.outlined("!", lx + 23, 29, Rgb(255, 240, 120), Rgb(60, 30, 50));
  if (!visit.there && hour.night > 0.35f)
    for (uint32_t i = 0; i < 3; i++) {  // z z z
      const float up = float(cycle_at(now, 4200, i * 1400).at) / 4200;
      pen.text("Z", whole(float(lx + 18) + up * 9), whole(34 - up * 12), Rgb(220, 230, 255), 1, 1, int((1 - up) * 230));
    }
}

void Cove::draw(Pen &pen, uint64_t now) {
  const Hour hour = Hour::at(now);
  const Visit visit = Visit::at(seed_, now);
  const Light &light = hour.light;
  sky_(pen, hour, now);
  shore_(now);
  sea_(pen, hour, now);
  foam_(pen, hour, now);
  sail(pen, 215 - float(cycle_at(now, 150000, 60000).at) / 600, 27, -1, light, hour.night);
  if (hour.night < 0.3f)
    for (int i = 0; i < 3; i++)
      gull(pen, drift(now, 90, 420, float(40 + i * 9)) - 20, float(9 + i * 2) + 2 * swing(now, 6100, float(i * 40)),
           now + uint64_t(i) * 400, mixed(light.of({250, 250, 250}), hour.top, 0.15f), i == 0);
  if (visit.there)
    nessie_(pen, hour, visit, now);
  else
    dolphins_(pen, hour, now);
  castle(pen, 104, 49, light);
  const CycleAt c = cycle_at(now, 43000, 20000);
  if (c.at < 21000) {  // the crab, sideways, a stop between two runs
    const float way = float(c.at) / 21000 * 11, run = way - fx::floor(way);
    const float at = (fx::floor(way) + fx::ease(run * 1.6f)) / 11;
    crab(pen, whole(c.index & 1 ? lerp(-10, 200, at) : lerp(200, -10, at)), 58, now, run >= 0.6f, light);
  }
  fire_(pen, hour, now);
  palm(pen, 5, 66, 13, 17, 17, now, 0, light);
  palm(pen, 79, 61, 70, 15, 18, now, 90, light);
  hammock_(pen, hour, visit, now);
}

}  // namespace beach
}  // namespace megazillo
