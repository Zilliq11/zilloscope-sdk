#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "warp_ludicrous.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "pen.h"

namespace megazillo {

using namespace zilloscope;
using ludicrous::kTartanCount;
using ludicrous::kTartans;
using ludicrous::kThreads;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr float kCruise = 0.18f, kLight = 2.2f, kRidiculous = 5, kLudicrous = 10;  // depths per second

// The steps of a cycle.
constexpr int kRidiculousAt = 276, kLudicrousAt = 356;
constexpr int kPlaidAt = 432, kOpen = 26;    // the cloth opens from the centre
constexpr int kBrakesAt = 576;
constexpr int kTornAt = 580, kTear = 16;     // and tears off
constexpr int kStopAt = 600, kSettled = 604;  // nothing moves; the quake ends
constexpr int kOffAt = 646;

struct Key {
  int at;
  float pace;
};
constexpr Key kKeys[] = {{0, kCruise},           {180, kCruise},      {226, kLight},     {270, kLight},
                         {306, kRidiculous},     {350, kRidiculous},  {392, kLudicrous}, {kBrakesAt, kLudicrous},
                         {kStopAt, 0},           {kOffAt, 0},         {LudicrousJump::kSlot, kCruise}};

// The depth flown per second at a step of the cycle.
float pace_at(int at) {
  const Key *key = kKeys;
  while (at >= key[1].at)
    key++;
  const float part = float(at - key[0].at) / float(key[1].at - key[0].at);
  return key[0].pace + (key[1].pace - key[0].pace) * fx::smoothstep(part);
}

// How much of the cloth is there, 0 to 1.
float woven_at(int at) {
  if (at < kPlaidAt)
    return 0;
  if (at < kTornAt)
    return std::min(1.0f, float(at - kPlaidAt) / kOpen);
  return std::max(0.0f, 1 - float(at - kTornAt) / kTear);
}

// How far the ship shakes, in pixels.
float quake_at(int at) {
  if (at < kRidiculousAt || at >= kSettled)
    return 0;
  return at < kLudicrousAt ? 0.5f : at < kBrakesAt ? 1.0f : 2.6f * (1 - float(at - kBrakesAt) / (kSettled - kBrakesAt));
}

// The flash as the cloth opens, from the step before it, in 256ths.
constexpr int kFlash[] = {174, 243, 174, 113, 62, 22};
constexpr int kFlashSteps = int(sizeof(kFlash) / sizeof(kFlash[0]));

constexpr Rgb kWhite{255, 255, 255}, kEnd{255, 250, 225};  // the light at the end of the tunnel

constexpr uint32_t kThreadsFlown = 26;  // the threads that go by in a depth of 1

// Copies `count` pixels of a row from the colours of their levels: `line` is the first pixel's, the next one's is
// `line_step` bytes further; `step`, 3 or -3, goes away from the centre. flip: 0, or -1 to read the threads backwards.
// kFaded: over what is there, of which `keep` 256ths stay.
template<bool kFaded>
void lay(uint8_t *q, int step, int count, const uint8_t *threads, int flip, const uint8_t *line, int line_step,
         const uint16_t *keep, int keep_step) {
  for (int i = 0; i < count; i++, q += step, line += line_step, keep += keep_step) {
    const uint8_t *c = line + ((threads[i] ^ flip) - flip);
    if (kFaded) {
      const int k = *keep;
      q[0] = uint8_t(std::min(255, c[0] + (q[0] * k >> 8)));
      q[1] = uint8_t(std::min(255, c[1] + (q[1] * k >> 8)));
      q[2] = uint8_t(std::min(255, c[2] + (q[2] * k >> 8)));
    } else {
      q[0] = c[0];
      q[1] = c[1];
      q[2] = c[2];
    }
  }
}

struct Stage {
  int at;
  const char *name;
  int steps;  // on the display
  Rgb color;
};
constexpr Stage kStages[] = {{186, "LIGHT SPEED", 58, {255, 176, 48}},
                             {kRidiculousAt, "RIDICULOUS SPEED", 58, {255, 120, 40}},
                             {kLudicrousAt, "LUDICROUS SPEED!", 58, {255, 60, 60}},
                             {kPlaidAt, "PLAID", 35, {255, 255, 255}}};

// Large letters in the middle, with a black edge.
void write_large(Pen &pen, const char *text, Rgb color) {
  const int x = (kWidth - Pen::text_width(text, 2)) >> 1, y = 25;
  constexpr int kEdge[][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {1, 1}};
  for (const auto &by : kEdge)
    pen.text(text, x + by[0], y + by[1], Rgb(), 2);
  pen.text(text, x, y, color, 2);
}

}  // namespace

// distance: from the centre, in rows; light: of a wall or of the floor; across: the thread there.
LudicrousJump::Level LudicrousJump::level_(float distance, float light, int across) {
  const float blur = std::clamp((15 - distance) / 9, 0.0f, 1.0f), core = std::max(0.0f, 1 - distance / 7);
  const float cloth = light * (0.62f + distance / 46) * (1 - core * core) * 4096;
  Level level;
  level.distance = distance;
  level.across = uint8_t(across % kThreads);
  level.over = uint16_t(fx::round_js(cloth * (1 - blur) * 0.68f));
  level.under = uint16_t(fx::round_js(cloth * (1 - blur) * 0.32f));
  level.haze = uint16_t(fx::round_js(cloth * blur));
  level.glow = uint16_t(fx::round_js(core * core * 4096));
  return level;
}

void LudicrousJump::start(uint32_t seed) {
  first_ = int(hash32(seed, kStars) % kTartanCount);  // a number that no star has

  flown_[0] = 0;
  for (int at = 0; at < kSlot; at++)
    flown_[at + 1] = flown_[at] + uint32_t(fx::round_js(pace_at(at) * (0.033f * (1 << kDepthBits))));

  // The pixel (i, j) from the centre is (i + 0.5) / 3 and j + 0.5 away from it: the tunnel is three times as wide as
  // tall, like the display. The farther of the two gives its wall and its level, the other one its long thread: 72 of
  // them from the middle of the floor to its edge, 24 on the walls.
  for (int j = 0; j < kRows; j++)
    for (int i = 0; i < kColumns; i++) {
      const int wide = 2 * i + 1, tall = 2 * j + 1;
      const int thread = 3 * tall > wide ? (48 * wide + tall) / (2 * tall) : (144 * tall + wide) / (2 * wide);
      thread_[j][i] = uint8_t(thread % kThreads * 3);
    }
  for (int j = 0; j < kRows; j++)
    floor_[j] = level_(float(j) + 0.5f, 1.12f, 1120 / (2 * j + 1));
  for (int i = 0; i < kColumns; i++)
    wall_[i] = level_((float(i) + 0.5f) / 3, 0.86f, 3360 / (2 * i + 1));
}

uint64_t LudicrousJump::depth(uint64_t now_ms) const {
  const uint64_t step = now_ms / kStepMs;
  const uint32_t at = uint32_t(step % kSlot);
  const uint32_t between = uint32_t(now_ms % kStepMs);  // the speed option gives times between two steps
  return step / kSlot * flown_[kSlot] + flown_[at] + (flown_[at + 1] - flown_[at]) * between / kStepMs;
}

int LudicrousJump::tartan(uint64_t cycle) const {
  return stay_ != kTour ? stay_ : int((uint32_t(first_) + uint32_t(cycle % kTartanCount)) % kTartanCount);
}

void LudicrousJump::weave_(const Level &level, int run, int part, uint8_t *line) const {
  const int across = (level.across + run) % kThreads;
  const int over = level.over * part >> 8, under = level.under * part >> 8;
  const int haze = level.haze * part >> 8, glow = level.glow * part >> 8;
  const Rgb thread = cloth_->thread[across];
  const uint16_t *far = haze_[across >> 2];
  const int red = far[0] * haze + kEnd.r * glow + 2048, green = far[1] * haze + kEnd.g * glow + 2048,
            blue = far[2] * haze + kEnd.b * glow + 2048;
  // Over and under by twos: the long thread is over the one across, or under it.
  const int weight[2] = {over, under};
  const int rest[2][3] = {{red + thread.r * under, green + thread.g * under, blue + thread.b * under},
                          {red + thread.r * over, green + thread.g * over, blue + thread.b * over}};
  for (int t = 0; t < kThreads; t++, line += 3) {
    const Rgb c = cloth_->thread[t];
    const int below = (t + across) >> 1 & 1, k = weight[below];
    const int *base = rest[below];
    line[0] = uint8_t(std::min(255, (c.r * k + base[0]) >> 12));
    line[1] = uint8_t(std::min(255, (c.g * k + base[1]) >> 12));
    line[2] = uint8_t(std::min(255, (c.b * k + base[2]) >> 12));
  }
  line[0] = line[-kLast];
  line[1] = line[1 - kLast];
  line[2] = line[2 - kLast];
}

void LudicrousJump::draw_cloth_(Canvas &canvas, int at, uint64_t depth, int ox, int oy) {
  const float woven = woven_at(at);
  const int run = int((depth * kThreadsFlown >> kDepthBits) % kThreads);
  // Far away, four threads across make one, and the long ones are lost.
  int mean[3] = {0, 0, 0};
  for (const Rgb c : cloth_->thread) {
    mean[0] += c.r;
    mean[1] += c.g;
    mean[2] += c.b;
  }
  for (int i = 0; i < kThreads / 4; i++) {
    const Rgb c = cloth_->thread[i * 4];
    haze_[i][0] = uint16_t((mean[0] * 13 / kThreads + c.r * 7) / 20);
    haze_[i][1] = uint16_t((mean[1] * 13 / kThreads + c.g * 7) / 20);
    haze_[i][2] = uint16_t((mean[2] * 13 / kThreads + c.b * 7) / 20);
  }

  // It opens from the centre with a soft edge, and tears off everywhere at once.
  const auto part_of = [at, woven](const Level &level) {
    const float part = at < kTornAt ? std::clamp((woven * 44 - level.distance) / 6, 0.0f, 1.0f) : woven;
    return fx::round_js(part * 256);
  };
  const int wide = kWidth / 2 + std::abs(ox), tall = kHeight / 2 + std::abs(oy);
  int rows = 0, columns = 0;  // the cloth's, on each side of the centre
  bool faded = false;
  for (; rows < tall; rows++) {
    const int part = part_of(floor_[rows]);
    if (part == 0)
      break;
    weave_(floor_[rows], run, part, floor_lines_[rows]);
    floor_keep_[rows] = uint16_t(256 - part);
    faded |= part < 256;
  }
  for (; columns < wide; columns++) {
    const int part = part_of(wall_[columns]);
    if (part == 0)
      break;
    weave_(wall_[columns], run, part, wall_lines_[columns]);
    wall_keep_[columns] = uint16_t(256 - part);
    faded |= part < 256;
  }

  const auto draw = faded ? lay<true> : lay<false>;
  const int cx = kWidth / 2 + ox, cy = kHeight / 2 + oy;  // the first column and the first row past the centre
  for (int y = std::max(0, cy - rows); y < std::min(kHeight, cy + rows); y++) {
    const bool lower = y >= cy;
    const int j = lower ? y - cy : cy - 1 - y;
    const uint8_t *threads = thread_[j];
    uint8_t *middle = canvas.data() + (y * kWidth + cx) * 3;
    for (const bool right : {true, false}) {
      const int end = std::min(columns, right ? kWidth - cx : cx), edge = std::min(end, 3 * j + 1);
      const int step = right ? 3 : -3;
      uint8_t *q = right ? middle : middle - 3;
      draw(q, step, edge, threads, right ? 0 : -1, floor_lines_[j] + (right ? 0 : kLast), 0, &floor_keep_[j], 0);
      if (edge < end)
        draw(q + edge * step, step, end - edge, threads + edge, lower ? 0 : -1,
             wall_lines_[edge] + (lower ? 0 : kLast), kLine, &wall_keep_[edge], 1);
    }
  }
}

void LudicrousJump::draw_stars_(Canvas &canvas, int at, uint64_t depth, float pace, float ox, float oy,
                                const WarpStars &stars) const {
  constexpr float kOne = 1 << kDepthBits;
  fx::Fb fb(canvas);
  WarpStars::draw_sky(fb, std::clamp((pace - kCruise) / (kLight - kCruise), 0.0f, 1.0f));
  // From ridiculous speed on, the streaks take the colours of the cloth, until the ship stops.
  const float dyed = at < kStopAt ? std::clamp(float(at - kRidiculousAt) / 60, 0.0f, 1.0f) : 0.0f;
  const auto dye = [this, dyed](float edge, float bri, WarpStars::Light &light) {
    const Rgb c = cloth_->thread[int(edge * (kThreads / 8))];
    const float bright = bri / 160;
    light.r += (float(c.r) * bright - light.r) * dyed;
    light.g += (float(c.g) * bright - light.g) * dyed;
    light.b += (float(c.b) * bright - light.b) * dyed;
  };
  const float cx = WarpStars::kCenterX + ox, cy = WarpStars::kCenterY + oy, tail = pace * WarpStars::kTail;
  for (int i = 0; i < stars.count(); i++) {
    // Its flights since the start, whole ones, and how far it is in the last one.
    const float span = (1 - stars.exit(i)) * kOne;
    const uint32_t whole = uint32_t(span);
    const uint64_t far = depth + uint32_t(stars.offset(i) * span), flight = far / whole;
    const float z = 1 - float(uint32_t(far - flight * whole)) / kOne;
    stars.draw(fb, i, {uint32_t(flight), z}, cx, cy, tail, dye);
  }
}

void LudicrousJump::draw_panel_(Pen &pen, int at, float pace) const {
  const Stage *stage = nullptr;
  for (const Stage &next : kStages)
    if (at >= next.at)
      stage = &next;
  if (stage != nullptr && at - stage->at < stage->steps) {
    const int since = at - stage->at;
    if (since >= 4 || since % 2 == 1)  // it flickers, then stays
      write_large(pen, stage->name, since < 6 ? kWhite : stage->color);
  }
  if (at >= kStopAt + 6 && at < kOffAt - 2) {
    if (at >> 3 & 1)
      write_large(pen, "FULL STOP", {255, 90, 60});
    return;
  }
  if (at >= kPlaidAt - 6 && at < kSettled)
    return;  // the cloth alone

  const int tenths = fx::round_js((1 + pace * 4.2f) * 10);
  char text[16];
  const int length = std::snprintf(text, sizeof(text), "WARP %d %d", tenths / 10, tenths % 10);
  const Rgb color = pace > 4 ? Rgb(255, 90, 60) : Rgb(255, 176, 48);
  pen.text(text, 3, 57, color);
  pen.put(3 + 4 * (length - 2) + 1, 61, color);  // the point: the pen has none

  constexpr int kBars = 22;
  for (int i = 0; i < kBars; i++) {
    const bool lit = float(i) < pace / kLudicrous * kBars;
    pen.rect(188 - (kBars - 1 - i) * 3, 61 - (i >> 2), 2, 2 + (i >> 2),
             lit ? pen::mixed({255, 200, 60}, {255, 40, 40}, float(i) / (kBars - 1)) : Rgb(40, 36, 30));
  }
}

void LudicrousJump::render(Canvas &canvas, uint64_t now_ms, const WarpStars &stars) {
  const uint64_t step = now_ms / kStepMs, flown = depth(now_ms);
  const int at = int(step % kSlot);
  cloth_ = &kTartans[tartan(step / kSlot)];
  const float pace = pace_at(at), woven = woven_at(at), quake = quake_at(at);
  const int shake = int(step & 255);
  const float ox = quake * fx::isin(shake * 71), oy = quake * fx::isin(shake * 53 + 40);
  if (woven < 1)  // else the cloth hides them
    draw_stars_(canvas, at, flown, pace, ox, oy, stars);
  if (woven > 0)
    draw_cloth_(canvas, at, flown, fx::round_js(ox), fx::round_js(oy));
  Pen pen(canvas.data());
  const int flash = at - (kPlaidAt - 1);
  if (flash >= 0 && flash < kFlashSteps)
    pen.veil(0, 0, kWidth, kHeight, kWhite, kFlash[flash]);
  if (hud_)
    draw_panel_(pen, at, pace);
}

}  // namespace megazillo
