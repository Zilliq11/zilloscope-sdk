#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "war_room_film.h"

#include <cstdio>

#include "../zilloscope/types.h"
#include "cycles.h"
#include "war_room_art.h"

namespace megazillo {
namespace war_room {

using namespace zilloscope;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kMiddle = kWidth / 2;
constexpr int kGrain = 4096;  // values of noise, read from a new place at each row
constexpr int kCoarse = 13;   // the farthest one from 0

// What each draw of a showing is for: the second number of its hash.
enum Draws : uint32_t {
  kStarX = 20, kStarY, kStarLight, kStarFar, kSmokeSide, kSmokeGrey, kShakeLaunch, kShakeCity, kFlicker, kWide, kTall,
  kStays, kLit, kJagged, kEmbers, kAshX, kAshY, kAshFast, kAshGrey, kJump, kScratches, kScratchX, kSpecks, kSpeckX, kSpeckY,
  kGrainRow
};

Rgb heat_of(float v) {
  constexpr int kStops = int(sizeof(kHeat) / sizeof(kHeat[0]));
  int i = 1;
  while (i < kStops - 1 && v > kHeat[i].at)
    i++;
  return pen::mixed(kHeat[i - 1].color, kHeat[i].color, unit01((v - kHeat[i - 1].at) / (kHeat[i].at - kHeat[i - 1].at)));
}

int centered(const char *text, int scale) { return (kWidth - fx::text_width(text, scale)) / 2; }

// A drawing, its top left corner at (x, y).
void picture(Pen &pen, const Drawing &drawing, const Inks &inks, int x, int y) { pen.draw(drawing, x, y, inks); }

// Stars, `down` pixels lower than at first, the near ones more.
void stars(Pen &pen, uint32_t seed, float down) {
  for (uint32_t i = 0; i < 90; i++) {
    const uint8_t v = uint8_t(60 + 180 * unit(seed, kStarLight, i));
    const float y = float(hash32(seed, kStarY, i) % 64) + down * (0.3f + 0.7f * unit(seed, kStarFar, i));
    pen.put(int(hash32(seed, kStarX, i) % kWidth), int(fx::wrapf(y, 64)), Rgb(v, v, v));
  }
}

// A puff of smoke, from `dark` to `lit` towards (lx, ly), a vector of length 1 at most. Whole numbers along a row.
void puff(Pen &pen, float x, float y, float r, Rgb lit, Rgb dark, float lx, float ly) {
  constexpr int kShades = 32;
  Rgb shades[kShades + 1];
  for (int i = 0; i <= kShades; i++)
    shades[i] = Rgb(uint8_t(dark.r + (lit.r - dark.r) * i / kShades), uint8_t(dark.g + (lit.g - dark.g) * i / kShades),
                    uint8_t(dark.b + (lit.b - dark.b) * i / kShades));
  const float slope = kShades * 65536 * 0.625f / r;
  const int step = int(lx * slope);
  Pen::rows_of_disc(x, y, r, [&](int row, int left, int right) {
    int shade = int(kShades * 32768 + ((float(left) - x) * lx + (float(row) - y) * ly) * slope);
    uint8_t *q = pen.row(row) + left * 3;
    for (int i = left; i <= right; i++, q += 3, shade += step)
      Pen::write(q, shades[std::clamp(shade >> 16, 0, kShades)]);
  });
}

}  // namespace

void Film::start(uint32_t seed) {
  for (int i = 0; i < 256; i++)
    heat_[i] = heat_of(float(i) / 255);
  for (int x = 0; x < kWidth; x++)
    hills_[x] = uint8_t(std::max(0, fx::round_js(7 + 5 * fx::wave(float(x) * 1.7f + 30) + 3 * fx::wave(float(x) * 4.1f))));
  if (archive_) {
    Rng rng = rng_of(seed, kGrainRow);
    grain_.resize(kGrain);
    for (int8_t &grain : grain_)
      grain = int8_t(fx::below(rng, 2 * kCoarse + 1) - kCoarse);
    return;
  }
  angles_.resize(size_t(kWidth) * kHeight);
  for (int y = 0; y < kHeight; y++)  // the beacon is above the display
    for (int x = 0; x < kWidth; x++)
      angles_[size_t(y * kWidth + x)] = uint8_t(std::min(255, int(fx::angle_of(float(x - kMiddle), float(y + 14)) * 2)));
}

// ======================= the openings =======================

// Red, two beams that turn, hazard tape: the alert, then the seconds before the launch.
void Film::alert_(Pen &pen, fx::Fb &fb, uint32_t t) const {
  constexpr int kTape = 7;                    // rows, at the top and at the bottom
  constexpr uint32_t kCountdown = kAlert - 10000;  // ten seconds of it
  Rgb colors[256];                            // by the angle
  const float pulse = 0.5f + 0.5f * fx::sin_phase(t, 1000);
  const float beam = float(t * 128 % (256 * 625)) / 625;  // the two beams are half a turn apart: 256 here
  for (int i = 0; i < 256; i++) {
    const float away = std::fabs(fx::wrapf(float(i) - beam + 128, 256) - 128);
    const float v = std::max(0.0f, 1 - away * (7.0f / 256));
    colors[i] = Rgb(fx::channel(26 + 34 * pulse + 150 * v), fx::channel(14 * v), fx::channel(5 * v));
  }
  const uint8_t *angle = &angles_[size_t(kTape * kWidth)];
  uint8_t *q = pen.row(kTape);
  for (int i = 0; i < (kHeight - 2 * kTape) * kWidth; i++, q += 3)
    Pen::write(q, colors[angle[i]]);
  const int shift = int(t * 14 / 1000);
  for (int y = 0; y < kTape; y++) {
    uint8_t *top = pen.row(y), *bottom = pen.row(kHeight - 1 - y);
    for (int x = 0; x < kWidth; x++, top += 3, bottom += 3) {
      Pen::write(top, (x + y + shift) & 8 ? kStripeDark : kStripe);
      Pen::write(bottom, (x - y - shift) & 8 ? kStripeDark : kStripe);
    }
  }

  const bool blink = t % 660 < 430;
  if (t < kCountdown) {
    static constexpr Inks kInks = make_inks(kSignInks);
    static constexpr Drawing kDrawing = drawing(kSign);
    picture(pen, kDrawing, kInks, 18 - kDrawing.w / 2, 32 - kDrawing.h / 2);
    picture(pen, kDrawing, kInks, 173 - kDrawing.w / 2, 32 - kDrawing.h / 2);
    if (blink)
      write(fb, centered("ALERT", 4), 13, "ALERT", kWhite, 4);
    static constexpr char kMessage[] = "NUCLEAR LAUNCH DETECTED";
    if (t >= 690) {
      char text[sizeof(kMessage)];
      const int typed = std::min(int((t - 600) / 90), int(sizeof(kMessage)) - 1);
      std::memcpy(text, kMessage, size_t(typed));
      text[typed] = 0;
      pen.veil(24, 45, 144, 11, kBlack, 218);
      write(fb, 28, 47, text, kAmber);
    }
    return;
  }
  const uint32_t rest = kAlert - t;  // ms
  const int left = int((rest + 999) / 1000);
  const float fresh = float(rest % 1000) / 1000;  // from 1 to 0 through each second
  char digits[12];
  std::snprintf(digits, sizeof(digits), "%02d", left);
  pen.veil(58, 9, 76, 46, kBlack, 225);
  write(fb, 64, 11, digits, pen::mixed(kCount, kWhite, std::max(0.0f, fresh - 0.75f) * 4), 6);
  write(fb, 12, 18, "LAUNCH", kAmber);
  write(fb, 24, 28, "IN", kAmber);
  if (blink) {
    write(fb, 151, 18, "TAKE", kWhite);
    write(fb, 148, 28, "COVER", kWhite);
  }
  for (int i = 0; i < 10; i++)
    pen.rect(60 + i * 7, 55, 6, 2, i >= left ? kLeftOff : left <= 3 ? kLeftLast : kLeft);
}

// The leader of a reel: 5 to 1, a hand that sweeps the picture once for each.
void Film::leader_(Pen &pen, fx::Fb &fb, uint32_t t) const {
  constexpr uint32_t kEach = kLeader / 5;
  constexpr int kRow = kHeight / 2;
  const float turn = float(t % kEach) * 256 / kEach;  // clockwise from the top
  const float hand_x = fx::wave(turn), hand_y = -fx::wave(turn + 64);
  const bool late = turn >= 128;  // the right half is swept
  for (int y = 0; y < kHeight; y++) {
    uint8_t *q = pen.row(y);
    // Which side of the hand a pixel is: the sign of a product of two vectors, that grows evenly along the row.
    const float first = hand_x * float(y - kRow) + hand_y * float(kMiddle);
    const int step = int(-hand_y * 4096);
    int side = int(first * 4096);
    for (int x = 0; x < kWidth; x++, q += 3, side += step) {
      const bool right = x >= kMiddle, before = side < 0;
      const bool swept = late ? right || before : right && before;
      Pen::write(q, swept ? kLeaderSwept : kLeaderPaper);
    }
  }
  pen.span(0, kWidth - 1, kRow, kLeaderLine);
  pen.rect(kMiddle, 0, 1, kHeight, kLeaderLine);
  for (const float radius : {29.0f, 24.0f}) {
    const float outer = radius + 0.8f, inner = radius - 0.8f;
    Pen::rows_of_disc(float(kMiddle), float(kRow), outer, [&](int y, int left, int right) {
      const float dy = float(y - kRow), hole = inner * inner - dy * dy;
      if (hole <= 0) {
        pen.span(left, right, y, kLeaderLine);
        return;
      }
      const int half = pen::floor(std::sqrt(hole));
      pen.span(left, kMiddle - half - 1, y, kLeaderLine);
      pen.span(kMiddle + half + 1, right, y, kLeaderLine);
    });
  }
  const char digit[2] = {char('5' - t / kEach), 0};
  write(fb, 82, 12, digit, kLeaderInk, 6);
  write(fb, 12, 12, "CIVIL", kLeaderInk);
  write(fb, 12, 22, "DEFENSE", kLeaderInk);
  write(fb, 150, 12, "TOP", kLeaderInk);
  write(fb, 150, 22, "SECRET", kLeaderInk);
}

// ======================= the launch =======================

// A pad by night, the ignition, the climb: the view follows the missile.
void Film::launch_(Pen &pen, uint32_t t, uint32_t seed) const {
  constexpr float kLift = 1.8f;  // seconds: it leaves the ground
  const float s = float(t) / 1000, up = std::max(0.0f, s - kLift), high = 7 * up * up;
  const float view = std::max(0.0f, high - 12) * fx::smoothstep(kLift, 3.6f, s);
  const int soil = pen::round(54 + view);
  const float space = unit01(view / 260);
  for (int y = 0; y < std::min(kHeight, soil); y++)
    pen.span(0, kWidth - 1, y, pen::mixed(pen::mixed(kNight, kNightLow, float(y) / kHeight), kSpace, space));
  stars(pen, seed, view * 0.35f);

  if (soil < kHeight + 50) {  // what stands on the ground is still in sight
    for (int x = 0; x < kWidth; x++)
      pen.rect(x, soil - hills_[x], 1, hills_[x], kHills);
    pen.rect(0, soil, kWidth, kHeight, kSoil);
    pen.rect(78, soil, 36, 3, kPad);
    for (int j = 0; j < 40; j++) {
      const int y = soil - j, zigzag = j % 12;
      pen.put(114, y, kTower);
      pen.put(120, y, kTower);
      pen.put(114 + (zigzag < 6 ? zigzag : 12 - zigzag), y, kLattice);
      const float wide = 1 + float(j) * 0.14f, along = 70 - float(j) * 1.3f;
      const int light = 56 * (40 - j) / 40;  // of the searchlights
      for (const float x : {kMiddle - along, kMiddle + along})
        for (int i = pen::ceil(x - wide); float(i) <= x + wide; i++)
          pen.add(i, y, kSearchlight, light);
    }
    if (t % 1000 < 500)
      pen.glow(117, float(soil - 41), 6, kLamp, 1);
  }

  for (uint32_t i = 0; i < 80; i++) {  // the smoke: left on the way, spread over the ground
    const float born = 1 + float(i) * 0.075f, age = s - born;
    if (age < 0)
      break;
    const float from = std::max(0.0f, born - kLift), below = 10 - 7 * from * from;  // the nozzle then, from the ground
    const bool low = below >= -6;
    const float side = unit(seed, kSmokeSide, i) * 2 - 1, r = 3 + 8 * ease(age, 1.3f);
    const float x = kMiddle + side * (low ? 95 * ease(age, 1.4f) : 5 + 7 * ease(age, 1));
    const float y = 54 + view + std::min(below, -1.0f) - (low ? r * 0.4f : 0);
    if (y - r >= kHeight)
      continue;
    const float hot = unit01(1 - age * 0.9f), grey = 105 + 90 * unit(seed, kSmokeGrey, i);
    const Rgb lit(fx::channel(grey), fx::channel(grey * 0.92f), fx::channel(grey * 0.9f));
    puff(pen, x, y, r, pen::mixed(lit, kSmokeLit, hot), pen::mixed(kSmoke, kSmokeHot, hot), side * -0.6f, hot - 0.8f);
  }

  const float fire = fx::smoothstep(1.0f, kLift, s);
  const uint32_t step = t / zilloscope::kStepMs;
  const int x = kMiddle + (s > 1 && s < 4.5f ? int(hash32(seed, kShakeLaunch, step) % 3) - 1 : 0);
  const int y = pen::round(54 - high + view);  // of the nozzle
  if (fire > 0) {
    pen.glow(float(x), float(y + 6), 26, kFlame, 0.55f * fire);
    for (int j = 0; float(j) < 17 * fire; j++) {
      const int half = pen::round((4.2f - float(j) * 0.2f) * (0.8f + 0.3f * unit(seed, kFlicker, step * 32 + uint32_t(j))));
      pen.span(x - half, x + half, y + j, heat_[255 - j * 255 / 26]);
    }
  }
  static constexpr Inks kInks = make_inks(kMissileInks);
  static constexpr Drawing kDrawing = drawing(kMissile);
  picture(pen, kDrawing, kInks, x - kDrawing.w / 2, y - kDrawing.h + 1);
}

// ======================= the city =======================

// The city, s seconds after the blast (before it: s < 0). Each building stands until the shock wave comes, then falls to
// a jagged stump that burns.
void Film::buildings_(Pen &pen, float s, float lit, uint32_t t, uint32_t seed) const {
  constexpr int kWidest = 16;
  const int shake = s > 0 && s < 3 ? fx::round_js((unit(seed, kShakeCity, t / zilloscope::kStepMs) * 2 - 1) * 2.4f * (1 - s / 3)) : 0;
  const Rgb edge = pen::mixed(kEdge, kEdgeLit, lit);
  int x = -2;
  for (uint32_t n = 0; x < kWidth; n++) {
    const int w = 7 + int(hash32(seed, kWide, n) % 9);
    const float center = float(x) + float(w) / 2, away = std::fabs(center - kMiddle);
    const int whole = 10 + int(hash32(seed, kTall, n) % 17) + (away > 50 ? 8 : -3);
    const float hit = s - (away + 8) / 75 - 0.25f;  // seconds since the wave
    const float stays = hit > 0 ? 1 - ease(hit, 0.45f) * (0.45f + 0.4f * unit(seed, kStays, n)) : 1;
    const float tall = float(whole) * stays;
    const int columns = w - 1;  // an empty one between two buildings
    int tops[kWidest], highest = kHeight;
    for (int i = 0; i < columns; i++) {
      const float jag = hit > 0 ? float(hash32(seed, kJagged, n * 16 + uint32_t(i)) % 5) * (1 - stays) : 0;
      tops[i] = std::min(kHeight - 1, fx::round_js(kHeight - tall + jag));
      highest = std::min(highest, tops[i]);
    }
    const int left = x + shake, bright = center < kMiddle ? columns - 1 : 0;  // the side that sees the fire
    for (int i = 0; i < columns; i++) {
      const bool all = s >= 0 && i == bright;
      pen.rect(left + i, tops[i], 1, kHeight - tops[i], all ? edge : kWall);
      if (s >= 0)
        pen.put(left + i, tops[i], edge);
    }
    if (hit <= 0) {
      for (int i = 1; i < columns; i += 3)
        for (int y = kHeight - whole + 2; y < kHeight; y += 4)
          if (unit(seed, kLit, n * 1024 + uint32_t(i * 64 + y)) < 0.55f && (s < 0 || i != bright))
            pen.put(left + i, y, kWindow);
    } else {
      const uint32_t flicker = t / 200;
      const int embers = columns * (kHeight - highest) / 20;
      for (int i = 0; i < embers; i++) {
        const uint32_t where = hash32(seed, kEmbers, n * 64 + uint32_t(i), flicker);
        const int column = int(where % uint32_t(columns)), y = kHeight - 1 - int((where >> 8) % uint32_t(kHeight - highest));
        if (y > tops[column])
          pen.put(left + column, y, kEmber);
      }
      if (hit < 2.5f) {  // its dust, blown away from the blast
        const float r = 3 + hit * 3, cx = center + (center < kMiddle ? -7 : 7) * hit, cy = kHeight - tall * 0.6f;
        const int part = int(256 * 0.55f * (1 - hit / 2.5f));
        Pen::rows_of_disc(cx, cy, r, [&](int row, int first, int last) {
          pen.veil(first, row, last - first + 1, 1,
                   pen::mixed(kDust, kDustLit, unit01(0.5f - (float(row) - cy) * 0.625f / r)), part);
        });
      }
    }
    x += w;
  }
}

// The missile falls, the flash, the shock wave, the cloud, then ash.
void Film::city_(Pen &pen, uint32_t t, uint32_t seed) {
  constexpr int kGround = 57;
  constexpr float kWhole = 0.45f;  // seconds of a white screen
  const float s = (float(t) - kFall) / 1000;
  if (s >= 0 && s < kWhole) {
    pen.rect(0, 0, kWidth, kHeight, kBlastWhite);
    return;
  }
  const float lit = s < 0 ? 0 : decay(s / 6), sky = s < 0 ? 0 : 0.16f + 0.75f * lit;
  for (int y = 0; y < kHeight; y++) {
    const float down = float(y) / 58;
    pen.span(0, kWidth - 1, y, pen::mixed(pen::mixed(kDusk, kDuskLow, down), pen::mixed(kBurning, kBurningLow, down), sky));
  }
  if (s < 0) {
    stars(pen, seed, 0);
    const auto x_at = [](float k) { return 14 + 82 * k; };
    const auto y_at = [](float k) { return -6 + 58 * k * k; };
    const float along = float(t) / kFall;
    for (int i = 45; i >= 0; i--) {
      const float k = along - float(i) * 0.007f;
      if (k > 0)
        if (uint8_t *q = pen.at(pen::round(x_at(k)), pen::round(y_at(k))))
          Pen::blend(q, heat_[255 - i * 255 / 46], 256 - i * 256 / 46);
    }
    pen.glow(x_at(along), y_at(along), 9, kWarhead, 0.9f);
  } else {
    pen.glow(float(kMiddle), kGround - 26 * ease(s, 3.2f), 74, kBurningLow, 0.75f * lit);
    const float wave = 75 * s - 8;
    if (wave > 0 && wave < 130) {  // the shock wave in the air
      const int light = int(256 * 0.4f * (1 - wave / 130));
      int before_x = -1, before_y = -1;
      for (int i = 0; i <= 384; i++) {
        const float turn = 128 + float(i) / 3;
        const int x = pen::round(kMiddle + wave * fx::wave(turn + 64)), y = pen::round(kGround + wave * 0.62f * fx::wave(turn));
        if (y < kGround && (x != before_x || y != before_y))
          pen.add(x, y, kShock, light);
        before_x = x, before_y = y;
      }
    }
    cloud_.draw(pen, s, kGround, seed, heat_);
  }
  buildings_(pen, s, lit, t, seed);
  if (s > 4) {
    const int part = int(205 * fx::smoothstep(4.0f, 7.0f, s));
    for (uint32_t i = 0; i < 60; i++) {
      const float y = unit(seed, kAshY, i) * 64 + s * (5 + 6 * unit(seed, kAshFast, i));
      const float x = unit(seed, kAshX, i) * kWidth + 4 * fx::wave(s * 20 + float(i * 40)), v = 70 + 90 * unit(seed, kAshGrey, i);
      if (uint8_t *q = pen.at(pen::floor(x), int(fx::wrapf(y, 64))))
        Pen::blend(q, Rgb(uint8_t(v), uint8_t(v * 0.9f), uint8_t(v * 0.85f)), part);
    }
  }
  const int flash = s < 0 ? 0 : int(262 * decay((s - kWhole) / 0.55f)) - 6;  // over in two seconds, not in three
  if (flash > 0)
    pen.veil(0, 0, kWidth, kHeight, kBlastWhite, flash);
}

// ======================= the print =======================

// The picture as an old brown print shows it: its light alone, uneven, darker in the corners, its grain, scratches and
// specks, a jump now and then. Fifteen pictures a second.
void Film::print_(Pen &pen, uint32_t t, uint32_t seed) const {
  const uint32_t picture = t / 66;
  const float light = 1.12f * (0.9f + 0.14f * unit(seed, kFlicker, picture)) * 256;
  const int jump = unit(seed, kJump, picture) < 0.05f ? 1 : 0;
  int corner[kWidth];
  for (int x = 0; x < kWidth; x++) {
    const float dx = float(x - kMiddle) / 100;
    corner[x] = int(light * 0.35f * dx * dx);
  }
  // Both tables go on past their ends, so that nothing is clamped by pixel. The darks are raised: under the grain, the
  // cloud that cools would not be seen.
  uint8_t tones[300];  // the brightest light is 298 256ths
  for (int i = 0; i < int(sizeof(tones)); i++) {
    const int v = std::min(i, 255);
    tones[i] = uint8_t(v + v * (255 - v) * (255 - v) / (255 * 255));
  }
  Rgb browns[256 + 2 * kCoarse];
  for (int i = 0; i < 256 + 2 * kCoarse; i++) {
    const int v = pen::byte(i - kCoarse);
    browns[i] = Rgb(uint8_t(v), uint8_t(v * 225 >> 8), uint8_t(v * 174 >> 8));
  }
  const Rgb *brown = browns + kCoarse;
  for (int y = 0; y < kHeight; y++) {
    const float dy = float(y - kHeight / 2) / 34;
    const int middle = int(light * (1 - 0.2f * dy * dy));
    const int8_t *grain = &grain_[hash32(seed, kGrainRow, picture, uint32_t(y)) % uint32_t(kGrain - kWidth)];
    const uint8_t *from = pen.row(std::min(kHeight - 1, y + jump));
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3, from += 3) {
      const int grey = from[0] * 102 + from[1] * 123 + from[2] * 31;
      Pen::write(q, brown[tones[grey * (middle - corner[x]) >> 16] + grain[x]]);
    }
  }
  const uint32_t half_second = picture / 8;
  for (uint32_t i = 0; i < 2; i++)
    if (unit(seed, kScratches, half_second * 2 + i) < 0.5f)
      pen.veil(int(unit(seed, kScratchX, half_second * 2 + i) * kWidth), 0, 1, kHeight, kScratch, 90);
  for (uint32_t i = 0; i < 3; i++)
    if (unit(seed, kSpecks, picture * 3 + i) < 0.3f)
      pen.disc(unit(seed, kSpeckX, picture * 3 + i) * kWidth, unit(seed, kSpeckY, picture * 3 + i) * kHeight, 1.3f, kSpeck);
}

void Film::draw(Pen &pen, fx::Fb &fb, uint32_t t, uint32_t seed) {
  const uint32_t showing = t;
  // The acts of the cinema come out of the dark and go back to it; the reel is cut.
  const auto fade = [&](uint32_t at, uint32_t length, float in, float out) {
    const float seen = fx::smoothstep(0.0f, in, float(at)) * fx::smoothstep(0.0f, out, float(length - at));
    if (!archive_ && seen < 1)
      pen.veil(0, 0, kWidth, kHeight, kBlack, 256 - int(256 * seen));
  };
  if (t < opening()) {
    if (archive_)
      leader_(pen, fb, t);
    else
      alert_(pen, fb, t);
  } else if ((t -= opening()) < kLaunch) {
    launch_(pen, t, seed);
    fade(t, kLaunch, 300, 400);
  } else {
    t -= kLaunch;
    city_(pen, t, seed);
    fade(t, kCity, 400, 2000);
  }
  if (archive_)
    print_(pen, showing, seed);
}

}  // namespace war_room
}  // namespace megazillo
