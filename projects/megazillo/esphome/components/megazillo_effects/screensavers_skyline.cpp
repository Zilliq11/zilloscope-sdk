#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "screensavers_skyline.h"

#include <algorithm>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr Rgb kWalls[] = {{10, 10, 26}, {14, 13, 32}, {8, 8, 20}};
constexpr Rgb kRed(255, 40, 40), kWhite(255, 255, 255);
constexpr Rgb kTelevision(130, 200, 255), kWarm(255, 160, 80), kPlain(255, 214, 130);  // the windows
constexpr int kMoonX = 158, kMoonY = 11;

}  // namespace

// The buildings side by side, from the left: a width, a height, some with a narrower top; then their windows.
void SkylineSaver::begin(uint32_t seed, int length) {
  seed_ = seed;
  std::fill(std::begin(top_), std::end(top_), uint8_t(Pen::kHeight));
  std::fill(std::begin(shade_), std::end(shade_), uint8_t(0));
  windows_.clear();
  windows_.reserve(700);  // about 450 of them
  for (int left = -3, number = 0; left < Pen::kWidth; number++) {
    const uint32_t h = hash32(seed, uint32_t(number), 1);
    const int wide = 9 + int(h % 16), top = Pen::kHeight - 10 - int((h >> 6) % 38), apart = int((h >> 17) & 1) + 2;
    const bool stepped = (h >> 14) % 3 == 0;
    for (int i = std::max(0, -left); i < wide && left + i < Pen::kWidth; i++) {
      top_[left + i] = uint8_t(top - (stepped && i > 2 && i < wide - 3 ? 5 : 0));
      shade_[left + i] = uint8_t((number + 1) % 3);
    }
    for (int y = top + 2; y < Pen::kHeight - 1; y += 3)
      for (int i = 2; i < wide - 1; i += apart) {
        const uint32_t q = hash32(seed, uint32_t(number * 97 + i), uint32_t(y));
        if (q % 100 >= 58 || left + i < 0 || left + i >= Pen::kWidth)
          continue;
        windows_.push_back({uint8_t(left + i), uint8_t(y), uint8_t((q >> 4) % 9),
                            uint16_t(20 + int((q >> 8) % uint32_t(length * 56 / 100))),
                            uint16_t(length * 77 / 100 + int((q >> 18) % uint32_t(length * 19 / 100)))});
      }
    left += wide + ((h >> 20) % 3 ? 0 : 2);
  }
  mast_ = std::min(int(std::min_element(std::begin(top_), std::end(top_)) - std::begin(top_)) + 3, Pen::kWidth - 1);
}

void SkylineSaver::sky_(Pen &pen, int at) const {
  for (int y = 0; y < Pen::kHeight; y++)
    pen.span(0, Pen::kWidth - 1, y, pen::mixed(Rgb(3, 4, 16), Rgb(26, 22, 54), float(y) / Pen::kHeight));
  for (uint32_t i = 0; i < kStars; i++) {
    const uint32_t h = hash32(seed_, i, 33);
    if (at > int(h % 200))
      pen.put(int(hash32(seed_, i, 31) % Pen::kWidth), int(hash32(seed_, i, 32) % 50),
              pen::scaled(Rgb(200, 214, 255), 0.35f + 0.3f * fx::isin(at * int(1 + h % 3) + int(h & 255))));
  }
  for (int y = -6; y <= 6; y++)  // the moon, a crescent
    for (int x = -6; x <= 6; x++)
      if (x * x + y * y <= 36 && (x + 3) * (x + 3) + (y + 2) * (y + 2) > 27)
        pen.put(kMoonX + x, kMoonY + y, Rgb(240, 236, 210));
  pen.glow(kMoonX, kMoonY, 16, Rgb(150, 150, 190), 0.25f);

  const CycleAt star = cycle_at(uint64_t(at), 290, 90);  // a shooting star
  if (star.at < 26) {
    const uint32_t h = hash32(seed_, star.index, 41);
    for (int i = 0; i < 14; i++) {
      const float gone = float(star.at) - float(i) * 0.7f;
      pen.add(pen::round(20 + float(h % 130) + gone * 2.2f), pen::round(3 + float((h >> 9) % 14) + gone * 0.7f),
              Rgb(220, 230, 255), (14 - i) * (26 - int(star.at)) * 256 / (14 * 26));
    }
  }
  const float x = fx::wrapf(float(at) * 0.33f + float(seed_ % 300), 300) - 30;  // a plane and its lights
  const int y = 9 + int(seed_ % 8), blink = at % 24;
  pen.put(pen::round(x), y, Rgb(120, 124, 150));
  if (blink < 3)
    pen.glow(x, float(y), 3, kWhite, 1);
  else if (blink > 11 && blink < 15)
    pen.glow(x - 2, float(y), 3, kRed, 1);
}

void SkylineSaver::town_(Pen &pen, int at) const {
  for (int y = *std::min_element(std::begin(top_), std::end(top_)); y < Pen::kHeight; y++) {
    uint8_t *q = pen.row(y);
    for (int x = 0; x < Pen::kWidth; x++, q += 3)
      if (y >= top_[x])
        Pen::write(q, kWalls[shade_[x]]);
  }
  const int foot = top_[mast_];
  pen.rect(mast_, foot - 7, 1, 7, Rgb(20, 20, 40));
  if (at % 60 < 30)
    pen.glow(float(mast_), float(foot - 8), 4, kRed, 1);
  const Rgb warm = pen::scaled(kWarm, 0.92f), plain = pen::scaled(kPlain, 0.92f);
  for (const Window &window : windows_) {
    if (at < window.on || at >= window.off)
      continue;
    uint8_t *q = pen.at(window.x, window.y);
    const bool television = window.kind == 0, lamp = window.kind < 3;
    if (at - window.on < 4)  // brighter for a moment
      Pen::write(q, pen::scaled(television ? kTelevision : lamp ? kWarm : kPlain, 1.4f));
    else if (television)
      Pen::write(q, pen::scaled(kTelevision, 0.75f + 0.25f * fx::isin(at * 17 + window.x * 31)));
    else
      Pen::write(q, lamp ? warm : plain);
  }
}

void SkylineSaver::draw(Pen &pen, int at) {
  sky_(pen, at);
  town_(pen, at);
}

}  // namespace megazillo
