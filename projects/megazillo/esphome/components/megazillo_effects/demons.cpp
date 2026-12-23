#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "demons.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../zilloscope/types.h"
#include "../zilloscope_gfx/raster.h"
#include "cycles.h"
#include "demons_art.h"
#include "demons_draws.h"

namespace megazillo {

using namespace zilloscope;
using namespace demons;

namespace {

constexpr Rgb kBlack(0, 0, 0);
constexpr Inks kColors = make_inks(kInks), kFaceColors = make_inks(kFaceInks);

// The weapons are lit by their own shots.
constexpr Inks brighter(Inks inks) {
  for (Rgb &c : inks.of) {
    const int r = c.r * 14 / 10, g = c.g * 14 / 10, b = c.b * 14 / 10;
    c = Rgb(uint8_t(r < 255 ? r : 255), uint8_t(g < 255 ? g : 255), uint8_t(b < 255 ? b : 255));
  }
  return inks;
}
constexpr Inks kLitColors = brighter(kColors);

constexpr Drawing kArms[3][2] = {{drawing(kShotgun), drawing(kShotgun)},
                                 {drawing(kChaingun), drawing(kChaingunTurned)},
                                 {drawing(kLauncher), drawing(kLauncher)}};
static_assert(kArms[0][0].w == kArms[1][0].w && kArms[0][0].w == kArms[1][1].w && kArms[0][0].w == kArms[2][0].w,
              "the weapons are as wide as each other");

void show(Pen &pen, const Drawing &what, int x, int y, const Inks &inks) {
  pen.letters(what, x, y, false, [&inks](uint8_t *q, uint8_t key, int, int) { Pen::write(q, inks.of[key]); });
}

// The pen's letters, and '/', ':' and '%'.
void write_text(Pen &pen, const char *text, int x, int y, Rgb c, int scale) {
  pen.text(text, x, y, c, scale);
  for (; *text; text++, x += 4 * scale) {
    const int cells = *text == '/' ? 011244 : *text == ':' ? 002020 : *text == '%' ? 051245 : 0;
    for (int i = 0; i < 15; i++)
      if (cells >> (14 - i) & 1)
        pen.rect(x + i % 3 * scale, y + i / 3 * scale, scale, scale, c);
  }
}
void write_large(Pen &pen, const char *text, int x, int y, Rgb c) {
  write_text(pen, text, x + 1, y + 1, kUnderText, 2);
  write_text(pen, text, x, y, c, 2);
}

}  // namespace

DemonsEffect::DemonsEffect(const Params &params)
    : stay_(place_of(params, "place", {"base", "citadel", "foundry", "inferno"})),
      hud_(param_bool(params, "hud", true)), pace_(params) {}

void DemonsEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  first_ = fx::below(rng, kPlaceCount);
  begun_ = false;
}

int DemonsEffect::place_of_game(uint32_t number) const {
  return stay_ != kTour ? stay_ : int((uint32_t(first_) + number % kPlaceCount) % kPlaceCount);
}

void DemonsEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) / kStepMs;
  const uint32_t number = uint32_t(step / kSlot);
  const int at = int(step % kSlot), place = place_of_game(number);
  if (!begun_ || number != number_ || game_.at() > at) {
    game_.begin(draw_of(seed_, number));
    number_ = number;
    begun_ = true;
  }
  while (game_.at() < at)  // one step, or from the beginning for a mirror that joins
    game_.step();

  Pen pen(canvas.data());
  if (hud_ && !bar_ready_) {
    paint_bar_(pen);
    std::memcpy(bar_, pen.row(kBarTop), sizeof(bar_));
    bar_ready_ = true;
  }
  const int high = hud_ ? kBarTop : Pen::kHeight;
  view_.draw(pen, game_, place, high);
  view_.prepare(place_of_game(number + 1), 1);
  draw_weapon_(pen, high);
  draw_light_(pen, high);
  if (hud_)
    draw_bar_(pen);
  draw_title_(pen, number, place, at);
  if (game_.done())
    draw_score_(pen, place, at - game_.done());
  constexpr int kFadeIn = 8, kFadeOut = 10;
  if (at < kFadeIn)
    pen.veil(0, 0, Pen::kWidth, Pen::kHeight, kBlack, 256 - at * 256 / kFadeIn);
  if (at > kSlot - kFadeOut)
    pen.veil(0, 0, Pen::kWidth, Pen::kHeight, kBlack, (at - kSlot + kFadeOut) * 256 / kFadeOut);
}

// ======================= over the view =======================

// The weapon in his hands: it sways as he walks, kicks when it fires, goes down and another one comes up.
void DemonsEffect::draw_weapon_(Pen &pen, int high) const {
  const Gun gun = game_.gun();
  const int since = game_.at() - game_.fired(), swap = game_.swap();
  const float sway = game_.aims() ? 0 : 1, stride = game_.walked() * 150;
  const float down = 3.4f * float(swap > 10 ? 20 - swap : swap);
  float kick = 0;
  if (gun == CHAINGUN)
    kick = since < 2 ? 1 : 0;
  else if (since < 10)
    kick = since < 3 ? 5 : 5 * (1 - float(since - 3) / 7);
  const float x = 64 + sway * 3.4f * fx::wave(stride);
  const float y = float(high - 27) + down + std::fabs(sway * 2 * fx::wave(stride + 64));
  const float tip_x = x + 31.5f, tip_y = y + kick + 2;
  if (since < 3 && !swap) {
    const float size = gun == LAUNCHER ? 15 : gun == SHOTGUN ? 13 : 9;
    pen.glow(tip_x, tip_y, size * 1.7f, kMuzzle, 1);
    for (int i = 0; i < 8; i++) {
      const int angle = i * 32 + game_.at() * 13;
      const float ray = size * (i & 1 ? 0.55f : 0.95f);
      for_line(pen::round(tip_x), pen::round(tip_y), pen::round(tip_x + fx::icos(angle) * ray),
               pen::round(tip_y + fx::isin(angle) * ray * 0.8f), [&](int u, int v) { pen.put(u, v, kMuzzleRay); });
    }
    pen.disc(tip_x, tip_y, size * 0.36f, kMuzzleHeart);
  }
  const bool turned = gun == CHAINGUN && since < 6 && (game_.at() & 1);
  show(pen, kArms[gun][turned], pen::round(x), pen::round(y + kick), since < 2 ? kLitColors : kColors);
  if (gun == SHOTGUN && since > 5 && since < 20) {  // the empty shell flies off
    const float e = float(since - 5);
    pen.rect(pen::ceil(x + 42 + e * 2), pen::ceil(y + 8 - e * 1.6f + e * e * 0.16f), 3, 2, kColors.of['R']);
  }
}

// Red when he is hit, gold when he picks something up.
void DemonsEffect::draw_light_(Pen &pen, int high) const {
  constexpr int kPain = 12, kJoy = 10;
  const int hurt = game_.at() - game_.hurt(), pleased = game_.at() - game_.pleased();
  if (hurt < kPain)
    pen.veil(0, 0, Pen::kWidth, high, Rgb(255, 0, 0), 107 - 107 * hurt / kPain);
  if (pleased < kJoy)
    pen.veil(0, 0, Pen::kWidth, high, Rgb(255, 220, 80), 72 - 72 * pleased / kJoy);
}

// ======================= the bar =======================

// Its stone, its grooves and its signs, in their place on the display.
void DemonsEffect::paint_bar_(Pen &pen) const {
  for (int y = kBarTop; y < Pen::kHeight; y++)
    for (int x = 0; x < Pen::kWidth; x++) {
      const float light = y == kBarTop ? 1.5f : y == Pen::kHeight - 1 ? 0.5f : 0.62f;
      const float grain = float(hash32(uint32_t(x), uint32_t(y), 8) % 100) / 100;
      pen.put(x, y, pen::scaled(kBar, light + 0.12f * grain));
    }
  for (const int x : {40, 84, 107, 151}) {
    pen.rect(x, 51, 1, 12, kGroove);
    pen.rect(x + 1, 51, 1, 12, kGrooveLight);
  }
  show(pen, drawing(kShells), 1, 51, kColors);
  pen.rect(45, 53, 3, 9, kLifeCross);
  pen.rect(42, 56, 9, 3, kLifeCross);
  pen.rect(86, 50, 20, 14, kFaceBack);
  show(pen, drawing(kArmorSign), 110, 52, kColors);
  pen.text("KILLS", 154, 52, kLabel);
}

void DemonsEffect::draw_bar_(Pen &pen) {
  std::memcpy(pen.row(kBarTop), bar_, sizeof(bar_));
  char text[16];
  std::snprintf(text, sizeof(text), "%02d", game_.shells());
  write_large(pen, text, 21, 52, kWellInk);
  const int life = game_.life();
  std::snprintf(text, sizeof(text), "%d", life);
  write_large(pen, text, 56, 52, life > kWounded ? kWellInk : life > kDying ? kWoundedInk : kDyingInk);
  std::snprintf(text, sizeof(text), "%d", game_.shield());
  write_large(pen, text, 124, 52, kShieldGreen);
  std::snprintf(text, sizeof(text), "%d/%d", game_.kills(), game_.foe_count());
  write_text(pen, text, 154, 58, kCount, 1);
  draw_face_(pen, 89, 51);
}

// His face looks where he turns, frowns at a demon, winces when he is hit, grins at what he finds.
void DemonsEffect::draw_face_(Pen &pen, int x, int y) const {
  const int at = game_.at();
  const bool hurt = at - game_.hurt() < 14, grins = at - game_.pleased() < 30;
  show(pen, drawing(kFace), x, y, kFaceColors);
  const int worn = 100 - game_.life();
  if (worn > 30) {
    constexpr int kScratches[4][2] = {{3, 8}, {4, 9}, {10, 5}, {9, 9}};
    for (int i = 0; i < 4 && i * 25 < worn; i++)
      pen.put(x + kScratches[i][0], y + kScratches[i][1], kScratch);
  }
  const float turning = game_.turning();
  const int look = turning < -2 ? -1 : turning > 2 ? 1 : (at >> 5) % 3 - 1;
  for (const int eye : {x + 2, x + 8}) {
    if (hurt) {
      pen.rect(eye, y + 6, 4, 1, kFaceColors.of['S']);
      pen.rect(eye, y + 7, 4, 1, kShutEye);
      continue;
    }
    pen.rect(eye + 1 + look, y + 6, 2, 2, kPupil);
    if (game_.aims())
      pen.rect(eye, y + 5, 4, 1, kBrow);
  }
  if (hurt) {
    pen.rect(x + 4, y + 9, 6, 3, kOpenMouth);
    pen.rect(x + 5, y + 9, 4, 1, kTeeth);
  } else if (grins) {
    pen.rect(x + 3, y + 9, 8, 2, kTeeth);
    pen.rect(x + 3, y + 11, 8, 1, kFaceColors.of['S']);
  }
}

// ======================= the cards =======================

// The name of the place, at the start of a map.
void DemonsEffect::draw_title_(Pen &pen, uint32_t number, int place, int at) const {
  constexpr int kShown = 60, kComes = 6, kGoes = 12;
  if (at >= kShown)
    return;
  const float open = std::min({1.0f, float(at) / kComes, float(kShown - at) / kGoes});
  pen.veil(0, 13, Pen::kWidth, 24, kBlack, int(154 * open));
  if (open <= 0.6f)
    return;
  char level[16];
  std::snprintf(level, sizeof(level), "LEVEL %d", int(number % 9) + 1);
  pen.text(level, (Pen::kWidth - Pen::text_width(level)) / 2, 16, kTitle);
  const char *name = kPlaces[place].name;
  const int x = (Pen::kWidth - Pen::text_width(name, 2)) / 2;
  pen.text(name, x + 1, 25, kUnderTitle, 2);
  pen.text(name, x, 24, kPlaces[place].ink, 2);
}

// Past the gate, a flash, then what he has done.
void DemonsEffect::draw_score_(Pen &pen, int place, int since) const {
  constexpr int kFlash = 14, kFirst = 22, kEach = 10;
  const Rgb ink = kPlaces[place].ink;
  if (since < kFlash) {
    pen.veil(0, 0, Pen::kWidth, Pen::kHeight, ink, since * 256 / kFlash);
    return;
  }
  pen.veil(0, 0, Pen::kWidth, Pen::kHeight, kBlack, 210);
  constexpr const char *kClear = "LEVEL CLEAR";
  pen.text(kClear, (Pen::kWidth - Pen::text_width(kClear, 2)) / 2, 6, ink, 2);
  int found = 0;
  for (int i = 0; i < game_.find_count(); i++)
    found += game_.find(i).taken != 0;
  char kills[8], items[8], time[12];
  std::snprintf(kills, sizeof(kills), "%d%%", 100 * game_.kills() / std::max(1, game_.foe_count()));
  std::snprintf(items, sizeof(items), "%d%%", 100 * found / std::max(1, game_.find_count()));
  std::snprintf(time, sizeof(time), "0:%02d", int(game_.done() * int(kStepMs) / 1000));
  const char *const lines[3][2] = {{"KILLS", kills}, {"ITEMS", items}, {"TIME", time}};
  for (int i = 0; i < 3 && since > kFirst + i * kEach; i++) {
    pen.text(lines[i][0], 62, 24 + i * 13, kScore, 2);
    write_text(pen, lines[i][1], 118, 24 + i * 13, kScoreCount, 2);
  }
}

void register_demons(Registry &registry) { registry.effects().add<DemonsEffect>("demons"); }

}  // namespace megazillo
