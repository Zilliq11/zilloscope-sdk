#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "screensavers_logo.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "screensavers_logo_art.h"

namespace megazillo {

using namespace zilloscope;
using namespace logo;

namespace {

constexpr Drawing kNameBody = drawing(kName), kDiscBody = drawing(kDisc);
constexpr Rgb kDarkInk = make_inks(kInks).of[uint8_t('x')];
constexpr float kRoomX = float(Pen::kWidth - kWide), kRoomY = float(Pen::kHeight - kHigh);  // for its top left corner
constexpr float kSpeedX = 0.86f;                                                            // in pixels per step
constexpr int kParty = 90, kSparks = 120, kFlash = 6;  // steps of the fireworks, sparks, steps of the flash

// A place that goes to and fro between 0 and n.
float bounce(float v, float n) {
  v = fx::wrapf(v, 2 * n);
  return v < n ? v : 2 * n - v;
}

}  // namespace

void LogoSaver::begin(uint32_t seed, int length) {
  seed_ = seed;
  hit_ = length * 38 / 100 + int(hash32(seed, 1) % uint32_t(length * 41 / 100));
  const uint32_t side = hash32(seed, 3);
  left_ = side & 1;
  top_ = side & 2;
  const uint32_t first = hash32(seed, 2) % 100;
  for (uint32_t i = 0; i < 100; i++) {  // the first of the speeds, from the one drawn, that does not hit a second corner
    vy_ = 0.5f + float((first + i) % 100) / 700;
    if (once_(length))
      break;
  }
}

// Whether the other edges it meets in the chapter are met away from a corner: 3 pixels at least.
bool LogoSaver::once_(int length) const {
  constexpr float kCross = kRoomX / kSpeedX;  // steps from an edge to the other one
  for (int n = -int(float(hit_) / kCross); n <= int(float(length - hit_) / kCross); n++) {
    const float y = bounce(float(n) * kCross * vy_, kRoomY);
    if (n != 0 && std::min(y, kRoomY - y) < 3)
      return false;
  }
  return true;
}

LogoSaver::Place LogoSaver::place(float t) const {
  const float a = bounce(t * kSpeedX, kRoomX), b = bounce(t * vy_, kRoomY);
  return {pen::round(left_ ? a : kRoomX - a), pen::round(top_ ? b : kRoomY - b)};
}

void LogoSaver::draw(Pen &pen, int at) {
  constexpr Rgb kDark(4, 4, 12), kPale(8, 8, 20);
  for (int y = 0; y < Pen::kHeight; y++)  // a chequerboard: a row of each kind, copied
    if (y == 0 || y == 8)
      for (int x = 0; x < Pen::kWidth; x += 8)
        pen.span(x, x + 7, y, ((x + y) & 8) == 0 ? kPale : kDark);
    else
      std::memcpy(pen.row(y), pen.row(y & 8), Pen::kWidth * 3);
  const float t = float(at - hit_), across = t * kSpeedX, down = t * vy_;
  const Place now = place(t);
  const int bounces = pen::floor(across / kRoomX) + pen::floor(down / kRoomY);
  const float hue = 0.137f * float(bounces) + float(hash32(seed_, 4) % 100) / 100;
  const Rgb c = hsv(uint8_t(pen::floor(hue * 256) & 255), 209, 255);
  pen.glow(float(now.x + kWide / 2), float(now.y + kHigh / 2), 44, c, 0.16f);
  const auto paint = [&pen](const Drawing &what, int x, int y, Rgb color) {
    pen.letters(what, x, y, false,
                [color](uint8_t *p, uint8_t key, int, int) { Pen::write(p, key == 'c' ? color : kDarkInk); });
  };
  for (int echo = 3; echo > 0; echo--) {
    const Place then = place(t - float(echo * 5));
    paint(kNameBody, then.x + kNameX, then.y + kNameY, pen::scaled(c, 0.3f - float(echo) * 0.07f));
  }
  // White at each edge, for a moment
  const float age = std::min(fx::wrapf(across, kRoomX) / kSpeedX, fx::wrapf(down, kRoomY) / vy_);
  const Rgb lit = age < 5 ? pen::mixed(Rgb(255, 255, 255), c, age / 5) : c;
  paint(kNameBody, now.x + kNameX, now.y + kNameY, lit);
  paint(kDiscBody, now.x + kDiscX, now.y + kDiscY, lit);
  if (at >= hit_ && at < hit_ + kParty)
    fireworks_(pen, at - hit_);
}

// The corner at last: a flash, sparks out of the corner, a word.
void LogoSaver::fireworks_(Pen &pen, int t) const {
  constexpr Rgb kWhite(255, 255, 255);
  if (t < kFlash)
    pen.veil(0, 0, Pen::kWidth, Pen::kHeight, kWhite, 128 - t * 20);
  const float x = left_ ? 0.0f : float(Pen::kWidth), y = top_ ? 0.0f : float(Pen::kHeight), steps = float(t);
  const int light = 256 - t * 256 / kParty;
  for (uint32_t i = 0; i < kSparks; i++) {
    const uint32_t q = hash32(seed_, i, 9);
    const int turn = int(q % 64);  // within the quarter that opens from the corner
    const float far = (0.8f + float((q >> 8) % 100) / 45) * steps;
    const float dx = fx::icos(turn) * far, dy = fx::isin(turn) * far * 0.8f;
    pen.add(pen::round(left_ ? x + dx : x - dx), pen::round((top_ ? y + dy : y - dy) + steps * steps * 0.008f),
            hsv(uint8_t((q >> 16) % 100 * 256 / 100), 179, 255), light);
  }
  if (t > 8 && t / 4 % 4)
    pen.text("CORNER!", (Pen::kWidth - Pen::text_width("CORNER!", 2)) / 2, 27, kWhite, 2);
}

}  // namespace megazillo
