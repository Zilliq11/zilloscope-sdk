#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "sapin.h"

#include "kit.h"

namespace zillominee {

using namespace zilloscope;
using namespace kit;

namespace {

constexpr int kColors = 6;  // the palette's first six colours (kit.h), as the original's

// ---- Santa and his reindeer: the original sprites and palette (display_effect.h, DisplaySnowEffect) ----

const Color kSantaColors[] = {rgb(0xff, 0xff, 0xff), rgb(0xc9, 0x24, 0x64), rgb(0x39, 0x34, 0x57), rgb(0xf7, 0xe4, 0x76),
                              rgb(0xf7, 0xb6, 0x9e), rgb(0xf9, 0x92, 0x52), rgb(0x9b, 0x9c, 0x82)};
constexpr int8_t kSanta[8][10] = {
    {-1, -1, -1, 0, 1, -1, -1, -1, -1, -1}, {-1, -1, -1, -1, 1, 1, -1, -1, -1, -1}, {-1, 3, 3, -1, 4, 4, -1, -1, -1, -1},
    {3, 1, 1, 5, 1, 2, 4, 3, 3, -1},         {5, 2, 1, 5, 1, 2, 3, 1, 2, 5},         {-1, 5, 2, 1, 5, 5, 1, 2, 5, -1},
    {-1, -1, 2, 2, 1, 1, 2, 5, -1, -1},     {-1, -1, -1, 2, 2, 2, 2, -1, -1, -1}};
constexpr int8_t kReindeer[8][8] = {
    {-1, -1, -1, 1, -1, 1, 1, -1}, {-1, -1, -1, -1, 1, -1, 1, -1}, {-1, -1, -1, -1, -1, 5, 5, -1},
    {-1, -1, -1, -1, 4, 4, 6, 1},  {5, 5, 5, 5, 4, 6, -1, -1},     {6, 6, 6, 6, 6, -1, -1, -1},
    {6, -1, -1, -1, 6, -1, -1, -1}, {-1, 6, -1, 6, -1, -1, -1, -1}};

template<size_t Rows, size_t Cols>
void draw_rows(Frame &f, const int8_t (&rows)[Rows][Cols], int x, int y, float alpha) {
  for (size_t ry = 0; ry < Rows; ry++)
    for (size_t rx = 0; rx < Cols; rx++)
      if (rows[ry][rx] >= 0)
        f.mix(float(x + int(rx)), float(y + int(ry)), kSantaColors[rows[ry][rx]], alpha);
}

// The sleigh crosses from left to right at 7 px/s, once every 18 s, on row 0 or 1 (a hash of its lap), bobbing.
void sleigh(Frame &f, uint64_t now_ms) {
  constexpr uint32_t kPeriodMs = 18000;
  constexpr int kReindeerCount = 3, kLength = kReindeerCount * 6 + 14;
  const uint64_t lap = now_ms / kPeriodMs;
  const uint32_t local_ms = uint32_t(now_ms % kPeriodMs);
  const float x = -kLength + float(local_ms) * 7 / 1000;
  if (x > f.width() + 2)
    return;
  const int bob = fx::round_js(sine(int(uint64_t(local_ms) * 162975 / 1000000)) * 0.6f);  // 4 radians per second
  const int y = int(fx::floor(hashf(int(lap), 77) * 2)) + bob;
  const int x0 = int(fx::floor(x));
  for (int n = 0; n < kReindeerCount; n++)
    draw_rows(f, kReindeer, x0 + 4 + kReindeerCount * 6 - n * 6, y + n % 2, 0.9f);
  draw_rows(f, kSanta, x0, y, 0.9f);
}

// ---- the tree ----

constexpr int kTreeX = 17;  // its axis

// Light snowfall: `count` flakes, each a function of time, falling 2.8 to 4.2 px/s and swaying.
void snowfall(Frame &f, int h, uint64_t now_ms) {
  constexpr int kSeed = 5, kCount = 14;
  const int span_y = h + 4, span_x = f.width() + 6;
  const int sway_turn = turn(now_ms, 4833);  // 1.3 radians per second
  for (int k = 0; k < kCount; k++) {
    // Speed in thousandths of a pixel per second; the fall as an exact integer, wrapped, then the start added.
    const uint32_t speed_mpx = uint32_t(fx::round_js(3.5f * (0.8f + 0.4f * hashf(kSeed * 7919 + 2, k)) * 1000));
    const uint32_t fall_mpx = uint32_t(uint64_t(now_ms) * speed_mpx / 1000 % uint64_t(span_y * 1000));
    const float y = wrapf(hashf(kSeed * 7919 + 1, k) * span_y + float(fall_mpx) / 1000, float(span_y)) - 2;
    const float sway = sine(sway_turn + units(k * 2.1f)) * 0.8f;
    const float x = wrapf(hashf(kSeed * 7919 + 3, k) * span_x + sway, float(span_x)) - 3;
    f.mix(x, y, rgb(220, 228, 250), 0.7f);
  }
}

}  // namespace

SapinEffect::SapinEffect(const Params &params)
    : pace_(params) {}

void SapinEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  // The whole scene runs at `speed` times the mock-up's pace.
  const uint64_t now_ms = pace_.at(elapsed_ms);  // 64 bits: `speed` times the time
  const int w = canvas.width(), h = canvas.height();
  light_.resize(size_t(w) * h * 3);
  Frame f(light_, w, h);

  for (int y = 0; y < h; y++)  // the night sky
    for (int x = 0; x < w; x++)
      f.put(x, y, mix(rgb(3, 6, 24), rgb(12, 22, 50), float(y) / float(h)));
  sleigh(f, now_ms);
  for (int x = 0; x < w; x++)  // the snow on the ground
    for (int y = 22; y < h; y++)
      f.set(float(x), float(y), y == 22 ? rgb(230, 236, 252) : rgb(195, 205, 235));

  // The fir, in tiers: each tier widens, then narrows back a little where the next one starts.
  for (int j = 0; j < 17; j++) {
    const int half = int(fx::floor(float(j % 6) * 0.9f + float(j) / 3)) + 1;
    for (int dx = -half; dx <= half; dx++)
      f.set(float(kTreeX + dx), float(4 + j), (dx + j) % 3 == 0 ? rgb(30, 130, 55) : rgb(18, 96, 40));
  }
  for (int dx = -1; dx <= 1; dx++)  // the trunk
    f.set(float(kTreeX + dx), 21, rgb(90, 55, 30));

  // The garland: one light every 3 pixels on every other row; a wave of light runs down it, the colours turn.
  const int wave_turn = turn(now_ms, 1571);                     // 4 radians per second
  const int colour_shift = int(uint64_t(now_ms) * 3 / 2000);  // a colour on to the next 1.5 times per second
  int k = 0;
  for (int j = 2; j < 17; j += 2) {
    const int half = int(fx::floor(float(j) / 2.1f)) + 1;
    for (int dx = -half; dx <= half; dx += 3, k++) {
      const float on = 0.5f + 0.5f * sine(wave_turn - units(k * 0.7f));
      const Color c = kPalette[(k + colour_shift) % kColors];
      const float level = 0.35f + 0.65f * on;
      f.set(float(kTreeX + dx + (j % 4 == 0 ? 1 : 0)), float(3 + j), Color{c.r * level, c.g * level, c.b * level});
    }
  }

  // The star: it twinkles, and now and then throws a flash.
  const float twinkle = 0.6f + 0.4f * sine(turn(now_ms, 1257));  // 5 radians per second
  f.set(kTreeX, 3, rgb(255, 240, 120));
  f.set(kTreeX, 2, rgb(255, 230, 90));
  static constexpr int kRays[3][2] = {{-1, 3}, {1, 3}, {0, 1}}, kFlash[3][2] = {{-2, 3}, {2, 3}, {0, 0}};
  for (const auto &r : kRays)
    f.mix(float(kTreeX + r[0]), float(r[1]), rgb(255, 230, 90), twinkle);
  if (sine(turn(now_ms, 3696)) > 0.93f)  // 1.7 radians per second
    for (const auto &r : kFlash)
      f.mix(float(kTreeX + r[0]), float(r[1]), rgb(255, 255, 200), 0.8f);

  // Three presents under the tree, ribbons across.
  struct Present {
    int x, w;
    Color box, ribbon;
  };
  static const Present kPresents[] = {{9, 4, rgb(200, 40, 60), rgb(255, 220, 80)},
                                      {23, 3, rgb(60, 120, 220), rgb(255, 255, 255)},
                                      {26, 4, rgb(70, 170, 90), rgb(255, 80, 80)}};
  for (const Present &p : kPresents) {
    for (int dx = 0; dx < p.w; dx++)
      for (int dy = 0; dy < 3; dy++)
        f.set(float(p.x + dx), float(19 + dy), dx == p.w / 2 || dy == 1 ? p.ribbon : p.box);
    f.set(float(p.x + p.w / 2 - 1), 18, p.ribbon);
    f.set(float(p.x + p.w / 2 + 1), 18, p.ribbon);
  }

  snowfall(f, h, now_ms);
  f.out(canvas);
}

void register_sapin(zilloscope::Registry &registry) {
  registry.effects().add("sapin", [](const zilloscope::Params &params, zilloscope::Registry &) {
    return std::unique_ptr<zilloscope::Effect>(new SapinEffect(params));
  });
}

}  // namespace zillominee
