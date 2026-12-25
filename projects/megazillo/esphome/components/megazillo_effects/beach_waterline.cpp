#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "beach_scenes.h"

#include <cmath>

namespace megazillo {
namespace beach {

using namespace zilloscope;
using fx::between;
using fx::word;
using fx::wave;

namespace {

constexpr int kLevel = 24;           // the row of the surface, about
constexpr float kFloaterX = 128;

// A fish of 7 x 3 pixels; band: the white one of a clownfish.
void fish(Pen &pen, int x, int y, int toward, Rgb body, Rgb tail) {
  pen.span(x - 1, x + 1, y - 1, body);
  pen.span(x - 2, x + 2, y, body);
  pen.span(x - 1, x + 1, y + 1, tail);
  pen.rect(x - toward * 3, y - 1, 1, 3, tail);
  pen.rect(x, y - 1, 1, 3, kWhite);
  pen.put(x + toward * 2, y, Rgb(16, 20, 40));
}

}  // namespace

void Waterline::start(uint32_t seed) {
  start_(seed);
  for (int x = 0; x < kWidth; x++)
    bed_[x] = 58 + 1.6f * wave(float(x) * 2.3f + 30) + 0.8f * wave(float(x) * 5.7f);
  static constexpr struct {
    float at;
    Rgb color;
  } kSea[] = {{0, {84, 214, 216}}, {0.35f, {30, 158, 196}}, {0.75f, {14, 100, 160}}, {1, {12, 76, 134}}};
  for (int i = 0; i < kDepths; i++) {
    const float k = float(i) / 4 / 38;
    int stop = 1;
    while (stop < 3 && kSea[stop].at < k)
      stop++;
    depths_[i] = word(mixed(kSea[stop - 1].color, kSea[stop].color, fx::clamp01((k - kSea[stop - 1].at) / (kSea[stop].at - kSea[stop - 1].at))));
    fade_[i] = uint8_t(255 * fx::clamp01(1 - k * 0.75f));
  }
}

void Waterline::above_(Pen &pen, uint64_t now) const {
  for (int y = 0; y < 28; y++) {
    const float t = std::min(1.0f, float(y) / 26);
    pen.span(0, kWidth - 1, y, mixed({64, 158, 236}, {214, 240, 244}, t * fx::sqrt(t)));
  }
  pen.glow(160, 5, 34, 71, 62, 36, 0, 28);
  pen.disc(160, 5, 5.5f, Rgb(255, 248, 206));
  clouds(pen, seed_, now, 700, kWhite, Rgb(206, 228, 242), 215, 28);
  // An island, its hut and its palm.
  for (int x = 15; x < 62; x++) {
    const float u = float(x - 38) / 24, high = 5 * (1 - u * u);
    for (int j = 0; float(j) <= high; j++)
      pen.put(x, 25 - j, float(j) > high - 1.2f ? Rgb(255, 236, 180) : Rgb(240, 208, 146));
  }
  palm(pen, 36, 22, 42, 10, 10, now, 40, Light());
  pen.rect(27, 18, 6, 4, Rgb(170, 110, 74));
  for (int j = 0; j < 4; j++)
    pen.span(28 - j, 31 + j, 14 + j, j & 1 ? Rgb(214, 170, 90) : Rgb(240, 200, 116));
  pen.rect(29, 19, 2, 3, Rgb(90, 54, 50));
  sail(pen, float(cycle_at(now, 130000, 70000).at) * 225 / 130000 - 15, kLevel + whole(0.7f * swing(now, 3100)), 1, Light(), 0);
  for (int i = 0; i < 3; i++)
    gull(pen, drift(now, 85, 400, float(60 + i * 10)) - 20, float(7 + i * 2) + 2 * swing(now, 6100, float(i * 40)),
         now + uint64_t(i) * 400, kWhite, i == 0);
}

void Waterline::water_(Pen &pen, uint64_t now) {
  const float t1 = float(uint32_t(now % 40960)) / 160, t2 = float(uint32_t(now % 61440)) / 240;
  const float a1 = float(uint32_t(now % 25600)) / 100, a2 = float(uint32_t(now % 17920)) / 70;
  int quarter[kWidth];
  for (int x = 0; x < kWidth; x++) {
    const float c = float(x), d = (c - her_x_) / 22;
    float level = kLevel + 1.1f * wave(c * 3.2f + a1) + 0.7f * wave(c * 7.1f - a2 + 60);
    if (d * d < 8)
      level -= 1.6f * fx::decay(d * d) * swing(now, 1900, c * 6);
    level_[x] = level;
    line_[x] = int16_t(pen::ceil(level));
    quarter[x] = int(level * 4);
  }
  for (int i = 0; i < kRays; i++) {
    const float s = float(i) / 2;
    const float light = wave(s * 4.1f + t1) + 0.6f * wave(s * 9.3f - t2 * 2) + 0.7f * wave(s * 2.2f - t2) - 0.5f;
    rays_[i] = uint8_t(light > 0 ? light * 77 : 0);
  }
  const uint32_t beam = word(Rgb(190, 250, 236)), sun = word(Rgb(250, 250, 210)), stone = word(Rgb(90, 100, 110));
  const int first = kLevel - 4, bend = int(t1);
  for (int y = first; y < kHeight; y++) {
    const uint8_t *ray = rays_ + (y - first) * 7 / 5;
    uint8_t *q = pen.row(y);
    const int four = y * 4;
    for (int x = 0; x < kWidth; x++, q += 3, ray += 2) {
      const int depth = four - quarter[x];
      if (y < line_[x])
        continue;
      if (y >= 55 && float(y) >= bed_[x]) {
        uint32_t c = word(mixed({214, 196, 150}, {130, 150, 140}, fx::clamp01((float(y) - bed_[x]) / 6)));
        if (grain_[size_t(y * kWidth + x)] < 40)
          c = between(c, stone, 90);
        if (sine(x * 8 + y * 11 + (30 * sine(x * 3 + bend) >> 8)) > 205)
          c = between(c, sun, 115);
        fx::write(q, c);
        continue;
      }
      uint32_t c = depths_[depth];
      if (*ray)
        c = between(c, beam, uint32_t(*ray * fade_[depth]) >> 8);
      fx::write(q, c);
    }
  }
  for (int x = 0; x < kWidth; x++) {
    pen.put(x, line_[x], Rgb(236, 255, 252));
    pen.mix(x, line_[x] + 1, kWhite, 102);
  }
}

void Waterline::coral_(Pen &pen, float x, float y, int forks, float angle, float length, Rgb lit, Rgb dark) const {
  const float ux = wave(angle + 64), uy = wave(angle);
  for (int k = 0; float(k) <= length; k++) {
    pen.put(whole(x + ux * float(k)), whole(y + uy * float(k)), lit);
    if (forks > 1)
      pen.put(whole(x + ux * float(k)) + 1, whole(y + uy * float(k)), dark);
  }
  if (forks <= 1)
    return;
  coral_(pen, x + ux * length, y + uy * length, forks - 1, angle - 26, length * 0.75f, lit, dark);
  coral_(pen, x + ux * length, y + uy * length, forks - 1, angle + 24, length * 0.7f, lit, dark);
}

// Weeds, corals, and a chest that opens and lets bubbles out.
void Waterline::garden_(Pen &pen, uint64_t now) const {
  for (uint32_t i = 0; i < 15; i++) {
    const int x = 6 + int(hash32(seed_, i, 81) % 180), high = 7 + int(hash32(seed_, i, 82) % 13), foot = whole(bed_[x]);
    const uint32_t z = hash32(seed_, i, 83) & 255;
    for (int k = 0; k < high; k++) {
      const float q = float(k) / float(high);
      const int column = whole(float(x) + 2.6f * q * swing(now, 4300, float(z) + float(k * 9)));
      pen.put(column, foot - k, q > 0.7f ? Rgb(120, 214, 120) : z & 1 ? Rgb(40, 150, 104) : Rgb(52, 170, 96));
      if (k % 3 == 0)
        pen.put(column + (k & 1 ? 1 : -1), foot - k, Rgb(36, 128, 100));
    }
  }
  coral_(pen, 58, 60, 4, -64, 5, Rgb(255, 116, 130), Rgb(214, 70, 104));
  coral_(pen, 118, 60, 4, -60, 4.4f, Rgb(255, 170, 80), Rgb(220, 116, 60));
  coral_(pen, 178, 61, 4, -68, 5.4f, Rgb(190, 120, 230), Rgb(140, 80, 190));

  constexpr int x = 88, y = 53;
  const int at = int(cycle_at(now, 16000, 3000).at);
  const int open = at < 3400 ? whole(3 * fx::ease(float(at) / 400) * (1 - fx::ease(float(at - 3000) / 400))) : 0;
  constexpr Rgb kBrass{226, 176, 70};
  pen.rect(x, y + 3, 11, 5, Rgb(140, 84, 48));
  pen.span(x, x + 10, y + 5, kBrass);
  pen.put(x + 5, y + 4, Rgb(255, 230, 130));
  if (open)
    pen.span(x + 1, x + 9, y + 2, Rgb(255, 226, 110));
  pen.rect(x, y + 1 - open, 11, 2, Rgb(170, 106, 60));
  pen.span(x, x + 10, y + 2 - open, kBrass);
  for (int i = 0; i < 9; i++) {
    const float t = float(at - 300 - i * 260), row = 52 - t * 0.012f;
    if (t > 0 && row > 27)
      pen.ring(float(x + 3 + i * 5 % 7) + 1.4f * swing(now, 900, float(i * 60)), row, 1.2f, 0.9f, Rgb(170, 220, 230), 0.9f);
  }
  for (uint32_t i = 0; i < 8; i++) {
    const uint32_t period = 9000 + i * 900;
    const CycleAt c = cycle_at(now, period, i * 1700);
    const float row = 57 - float(c.at) / float(period) * 32;
    if (row > 27)
      pen.mix(whole(float(hash32(seed_, i, 91, c.index) % kWidth) + swing(now, 1500, float(i * 40))), whole(row), Rgb(210, 250, 250), 170);
  }
}

void Waterline::creatures_(Pen &pen, uint64_t now) {
  // A shoal, that goes down as she passes.
  const float gx = drift(now, 70, 270) - 38, gy = 43 + 3 * swing(now, 8000);
  for (uint32_t i = 0; i < 18; i++) {
    const float x = gx + 35.2f * (unit(seed_, i, 71) - 0.5f) + 2 * swing(now, 2700, float(i * 50));
    float y = gy + 13 * (unit(seed_, i, 72) - 0.5f);
    const float dx = x - her_x_, dy = (y - 32) * 1.3f, square = dx * dx + dy * dy;
    if (square < 900)
      y += (30 - fx::sqrt(square)) * 0.45f;
    const int column = whole(x), row = whole(std::min(y, 55.0f));
    pen.span(column - 1, column + 1, row, Rgb(214, 236, 240));
    pen.put(column - 2, row - (swing(now, 420, float(i * 30)) > 0 ? 0 : 1), Rgb(130, 190, 214));
    pen.put(column + 1, row - 1, Rgb(150, 206, 226));
  }
  const int cx = whole(214 - drift(now, 120, 260, 50));
  fish(pen, cx, whole(49 + 2 * swing(now, 4100)), -1, Rgb(255, 140, 50), Rgb(226, 90, 40));
  fish(pen, cx + 9, whole(52 + 2 * swing(now, 3700, 40)), -1, Rgb(255, 140, 50), Rgb(226, 90, 40));

  static constexpr toon::Tones kShell{{116, 152, 76}, {176, 196, 96}, {220, 214, 150}}, kLimb{{176, 186, 108}, {206, 210, 130}, {140, 150, 90}};
  const int x = whole(drift(now, 160, 300, 120) - 30), y = whole(44 + 5 * swing(now, 14000));
  if (turtle_.due(then_[3])) {
    const float stroke = 3 * swing(then_[3], 2100);
    toon::Toon &t = turtle_.describe(1);
    t.group().stroke(-5, 1, -8, 3, 1, 0.6f, kLimb).stroke(6, -0.6f, 8, -1, 1.6f, 1.6f, kLimb).stroke(-3, -0.5f, 3, -0.5f, 3, 3.2f, kShell);
    t.stroke(2, 1, -2, 5 + stroke, 1.4f, 0.7f, kLimb);
    turtle_.bake();
  }
  turtle_.stamp(pen, x, y, false, Light(), Rgb(26, 72, 84));
  pen.put(x + 8, y - 1, Rgb(16, 30, 40));
}

// The llama on its flamingo, its legs in the water, rocked by her wake.
void Waterline::floater_(Pen &pen, const Visit &visit, uint64_t now) {
  const float x = kFloaterX + 3 * swing(now, 17000), d = (x - her_x_) / 40, near = visit.there ? fx::decay(d * d) : 0.0f;
  const float y = level_[whole(x)] - 1 + near * 1.6f * swing(now, 1500);
  const int px = whole(x), py = whole(y), toward = visit.there && her_x_ < x ? -1 : 1;
  const bool wow = near > 0.5f;
  static constexpr toon::Tones kWetWool{{170, 206, 204}, {200, 226, 214}, {120, 170, 184}}, kPink{{255, 104, 150}, {255, 160, 190}, {220, 66, 120}};
  if (legs_.due(then_[3])) {
    const float kick = 2 * swing(then_[3], 1800);
    legs_.describe(1).group().stroke(-2, 2, -3 + kick, 9, 1.4f, 1.1f, kWetWool).stroke(3, 2, 3 - kick, 9, 1.4f, 1.1f, kWetWool);
    legs_.bake();
  }
  legs_.stamp(pen, px, py, false, Light(), Rgb(30, 90, 116));
  if (llama_.due(then_[1], uint32_t(toward + 1) * 2 + wow)) {
    toon::Toon &llama = llama_.describe(1);
    llama.group().stroke(3, -6, 4, -11, 2.7f, 2.4f, kWool).stroke(-1, -4, 2, -4, 4.2f, 4.2f, kWool);
    add_head(llama, 4, -13, float(toward), wow, then_[1]);
    llama_.bake();
  }
  llama_.stamp(pen, px, py, false, Light(), kWoolEdge);
  draw_glasses(pen, float(px + 4), float(py - 13), toward, wow, Light());
  if (still_.due(0)) {
    toon::Toon &flamingo = still_.describe(1);
    flamingo.group().stroke(-10, -1, -13, -4, 1.6f, 0.8f, kPink).stroke(10, -1, 14, -5, 1.8f, 1.3f, kPink);
    flamingo.stroke(14, -5, 12, -10, 1.3f, 1.2f, kPink).stroke(12, -11, 14, -11, 1.6f, 1.4f, kPink).stroke(-9, 0, 9, 0, 2.4f, 2.4f, kPink);
    still_.bake();
  }
  still_.stamp(pen, px, py, false, Light(), Rgb(130, 30, 80));
  constexpr Rgb kBeak{30, 20, 30};
  pen.put(px + 16, py - 10, kBeak);
  pen.put(px + 16, py - 11, Rgb(255, 250, 240));
  pen.put(px + 13, py - 12, kBeak);
  if (wow && visit.u < 0.5f)
    pen.outlined("!", px + 14, std::max(1, py - 21), Rgb(255, 240, 120), Rgb(60, 30, 50));
}

void Waterline::draw(Pen &pen, uint64_t now) {
  const Visit visit = Visit::at(seed_, now);
  her_x_ = !visit.there ? -999.0f : visit.right ? lerp(-36, 228, visit.way) : lerp(228, -36, visit.way);
  above_(pen, now);
  water_(pen, now);
  garden_(pen, now);
  creatures_(pen, now);
  if (visit.there) {
    int16_t under[kWidth];
    for (int x = 0; x < kWidth; x++)
      under[x] = int16_t(line_[x] + 1);
    beach::draw(pen, Family{her_, baby_, then_[0], then_[2]},
                Nessie{her_x_, 28 + 0.8f * swing(now, 2900), visit.right, 1, visit.looks, visit.outfit, true}, Light(), Water{under, 212});
  }
  floater_(pen, visit, now);
}

}  // namespace beach
}  // namespace megazillo
