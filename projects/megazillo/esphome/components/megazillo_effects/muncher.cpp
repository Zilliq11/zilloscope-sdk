#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "muncher.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../zilloscope/types.h"
#include "cycles.h"
#include "muncher_art.h"
#include "muncher_draws.h"
#include "pen.h"
#include "tour.h"

namespace megazillo {

using namespace zilloscope;
using namespace muncher;
using Level = MuncherLevel;
using Maze = MuncherMaze;
using Mood = Level::Mood;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kWorldCount = int(sizeof(kWorlds) / sizeof(kWorlds[0]));
static_assert(kWorldCount == FACTORY + 1, "a world for each name of the option");

constexpr Rgb kBlack(0, 0, 0), kWhite(255, 255, 255);

// The steps of a level: black at both ends, the name of the world, a flash once it is won, or a pause once it is lost, then the score.
constexpr int kFadeIn = 8, kFadeOut = 10, kTitle = 46, kFlash = 34, kPause = 12;
constexpr int kInterludeAt = Level::kSlot - Level::kInterlude;

constexpr int part(float k) { return int(k * 256); }  // of a colour, in 256ths

// ======================= the characters =======================

// The colours of a character; in the style retro, its body in one of them and no outline.
Inks dressed(Inks inks, bool retro) {
  if (retro) {
    const Rgb body = inks.of['c'];
    for (const char key : {'a', 'b', 'd', 'w', 'x', 'u', 'v'})
      inks.of[uint8_t(key)] = body;
    for (const char key : {'K', 'k', 'm'})
      inks.of[uint8_t(key)] = kBlack;
  }
  return inks;
}

// A drawing, its top left corner at (x, y); as many eighths of a pixel of it for a pixel of the display.
void show(Pen &pen, const Drawing &body, const Inks &inks, int x, int y, bool left, int eighths = 8) {
  const int wide = body.w * 8 / eighths, high = body.h * 8 / eighths;
  const int first = std::max(0, -x), last = std::min(wide, kWidth - x), bottom = std::min(high, kHeight - y);
  if (first >= last)
    return;
  for (int j = std::max(0, -y); j < bottom; j++) {
    const char *keys = body.rows[j * eighths >> 3];
    uint8_t *q = pen.row(y + j) + (x + first) * 3;
    for (int i = first; i < last; i++, q += 3) {
      const int column = i * eighths >> 3;
      const char key = keys[left ? body.w - 1 - column : column];
      if (key != '.')
        Pen::write(q, inks.of[uint8_t(key)]);
    }
  }
}

// ======================= what is written =======================

// Letters with a dark edge, x their left; or in the middle of the display.
void words(Pen &pen, const char *text, int x, int y, Rgb c, int scale) {
  constexpr int kAround[5][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {1, 1}};
  for (const auto &by : kAround)
    pen.text(text, x + by[0], y + by[1], kWordEdge, scale);
  pen.text(text, x, y, c, scale);
}
void centred(Pen &pen, const char *text, int y, Rgb c) {
  words(pen, text, (kWidth - Pen::text_width(text, 2)) / 2, y, c, 2);
}

}  // namespace

MuncherEffect::MuncherEffect(const Params &params)
    : retro_(param_text(params, "style", "modern") == "retro"),
      stay_(place_of(params, "world", {"garden", "reef", "manor", "factory"})), hud_(param_bool(params, "hud", true)),
      pace_(params) {}

void MuncherEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  begun_ = false;
  scenery_.start();
  for (int i = 0; i < Level::kPursuers; i++)
    pursuer_inks_[i] = dressed(make_inks(kPursuerInks[i].table), retro_);
  Inks fear = make_inks(kFearInks.table);
  fear_inks_ = dressed(change_inks(fear, kFearChanges), retro_);
  for (const char key : {'a', 'b', 'c', 'd'})
    fear.of[uint8_t(key)] = pen::mixed(fear.of[uint8_t(key)], kWhite, 0.75f);
  pale_inks_ = dressed(fear, retro_);
}

// ======================= the levels in turn =======================

int MuncherEffect::world_of_(uint32_t number) const {
  return stay_ != kTour ? stay_ : int((hash32(seed_, 3) + number) % uint32_t(kWorldCount));
}

// The level of this step, as far as it has gone: one step more, or from its beginning for a mirror that joins.
void MuncherEffect::play_(uint64_t step) {
  const uint32_t number = uint32_t(step / Level::kSlot);
  at_ = int(step % Level::kSlot);
  if (!begun_ || number != number_ || level_.at() > at_ + 1) {
    begun_ = true;
    number_ = number;
    world_ = world_of_(number);
    hero_inks_ = dressed(make_inks(kWorlds[world_].inks.table), retro_);
    level_.begin(draw_of(seed_, number));
  }
  while (level_.at() <= at_)
    level_.step();
}

// The first `rows` rows of the scenery of a level, those not painted yet.
void MuncherEffect::paint_ahead_(uint32_t number, int rows) {
  if (!scenery_.rows() || painted_number_ != number) {
    painted_number_ = number;
    scenery_.begin(Level::maze_of(draw_of(seed_, number)), world_of_(number), retro_);
  }
  scenery_.paint(rows);
}

void MuncherEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  play_(pace_.at(elapsed_ms) / kStepMs);
  Pen pen(canvas.data());
  if (at_ == 0) {  // black: the very first level is painted in two steps, all the others are already
    paint_ahead_(number_, kHeight / 2);
    std::memset(pen.row(0), 0, size_t(kWidth) * kHeight * 3);
    return;
  }
  if (at_ >= kInterludeAt) {
    paint_ahead_(number_ + 1, at_ - kInterludeAt + 1);
    draw_interlude_(pen, at_ - kInterludeAt);
  } else {
    paint_ahead_(number_, kHeight);
    draw_maze_(pen);
    if (!level_.over() || (level_.won() && at_ < level_.won() + kFlash)) {
      if (!level_.dying())
        draw_pursuers_(pen);
      draw_hero_(pen);
    }
    if (world_ == MANOR && !retro_)
      draw_lamplight_(pen);
    draw_events_(pen);
    if (hud_ && !level_.over())
      draw_board_(pen);
    draw_words_(pen);
  }
  if (at_ < kFadeIn)
    pen.veil(0, 0, kWidth, kHeight, kBlack, 256 - at_ * 256 / kFadeIn);
  else if (at_ > Level::kSlot - kFadeOut)
    pen.veil(0, 0, kWidth, kHeight, kBlack, (at_ - (Level::kSlot - kFadeOut)) * 256 / kFadeOut);
}

// ======================= the maze =======================

// Where the middle of an actor is; it leaves by one side in the tunnel, and comes back by the other.
MuncherEffect::Place MuncherEffect::place_(Level::Spot spot) {
  constexpr int kAll = Maze::kColumns * Level::kParts, kHalf = Level::kParts / 2;
  constexpr float kPart = float(kCell) / Level::kParts;
  const int x = spot.x < -kHalf ? spot.x + kAll : spot.x > kAll - kHalf ? spot.x - kAll : spot.x;
  return {float(kLeft + kCell / 2) + float(x) * kPart, float(kTop + kCell / 2) + float(spot.y) * kPart};
}

void MuncherEffect::draw_maze_(Pen &pen) const {
  std::memcpy(pen.row(0), scenery_.pixels(), size_t(kWidth) * kHeight * 3);
  if (world_ == REEF && !retro_)
    draw_water_(pen);
  if (const int since = at_ - level_.won(); level_.won() && since < kFlash && (since >> 2 & 1)) {
    uint8_t *q = pen.row(0);
    for (int i = 0; i < kWidth * kHeight * 3; i++, q++)
      *q = uint8_t(std::min(255, (*q * part(1.9f) >> 8) + 14));
  }
  draw_crumbs_(pen);
  const World &colors = kWorlds[world_];
  pen.rect(kLeft + Maze::kMiddle * kCell + 2, kTop + Maze::kPenRow * kCell - 1, kCell - 3, 2,
           retro_ ? kRetroDoor : pen::mixed(colors.ink, kWhite, 0.2f));
}

// Light that moves on the floor: two waves, one along the rows, one along the columns, each bent by another; what goes
// above kLeast shows, on the floor out of the shadows.
void MuncherEffect::draw_water_(Pen &pen) const {
  constexpr float kLeast = 1.2f;
  // The second wave is 1 at most: nothing shows but where the first one is above 0.2, 14 columns out of 32
  constexpr int kTurn = 256, kFrom = 9, kLit = 14;
  int16_t bend[kWidth];
  for (int x = 0; x < kWidth; x++)
    bend[x] = int16_t(pen::round(30 * fx::isin(x * 4)));
  for (int y = 0; y < kHeight; y++) {
    const int phase = pen::round(40 * fx::isin(y * 5 + at_) + float(at_) * 1.2f) & (kTurn - 1);
    const int second = y * 11 - at_, first = -((phase - kFrom) >> 3);  // 8 steps of the table a column
    uint8_t *row = pen.row(y);
    for (int left = first; left < kWidth; left += kTurn / 8)
      for (int x = std::max(left, 0); x < std::min(left + kLit, kWidth); x++) {
        const float light = fx::isin(phase + x * 8) + fx::isin(second + bend[x]);
        uint8_t *q = row + x * 3;
        if (light > kLeast && q[2] >= 60 && q[0] <= 40)
          Pen::light(q, kWater, int((light - kLeast) * 1.2f * 256));
      }
  }
}

void MuncherEffect::draw_crumbs_(Pen &pen) const {
  const World &colors = kWorlds[world_];
  const Rgb shade = retro_ ? colors.crumb : pen::scaled(colors.crumb, 0.7f);
  const auto small = [&](int x, int y) {
    pen.rect(x - 1, y - 1, 2, 2, colors.crumb);
    pen.put(x, y, shade);
  };
  const float pulse = 0.5f + 0.5f * fx::isin(at_ * 9), r = 3 + pulse * 0.9f;
  const Rgb body = pen::scaled(colors.big, 0.8f), glint = pen::mixed(colors.big, kWhite, 0.6f);
  for (int cell = 0; cell < Maze::kCells; cell++) {
    const int x = kLeft + kCell / 2 + cell % Maze::kColumns * kCell;
    const int y = kTop + kCell / 2 + cell / Maze::kColumns * kCell;
    if (level_.crumb(cell) == 1) {
      small(x, y);
    } else if (level_.crumb(cell) == 2) {
      const float cx = float(x) - 0.5f, cy = float(y) - 0.5f;
      if (!retro_)
        pen.glow(float(x), float(y), r * 2.4f, colors.big, 0.4f + 0.3f * pulse);
      pen.disc(cx, cy, r, body);
      pen.disc(cx - r * 0.2f, cy - r * 0.2f, r * 0.5f, glint);
    }
    if (level_.crumb_after(cell, Maze::RIGHT))
      small(x + kCell / 2, y);
    if (level_.crumb_after(cell, Maze::DOWN))
      small(x, y + kCell / 2);
  }
}

// ======================= the hero and his pursuers =======================

void MuncherEffect::draw_pursuers_(Pen &pen) const {
  constexpr int kLastSteps = 50;  // they blink before their fear ends
  for (int i = 0; i < Level::kPursuers; i++) {
    const Level::Pursuer &pursuer = level_.pursuer(i);
    Place at = place_(level_.pursuer_spot(i));
    const bool waits = pursuer.mood == Mood::WAITS, afraid = pursuer.mood == Mood::FLEES;
    if (pursuer.mood == Mood::RETURNS || (waits && pursuer.waited < Level::kSettles)) {
      draw_bubble_(pen, at);
      continue;
    }
    if (waits && pursuer.wait > Level::kSettles)
      at.y += 1.2f * fx::isin(at_ * 12 + i * 60);
    if (afraid && at_ & 1)  // it trembles
      at.x += 0.6f;
    const Drawing &body = kWorlds[world_].pursuer.small[(at_ + i * 3) >> 2 & 1 ? 0 : 1];
    const bool blinks = level_.afraid() < kLastSteps && (at_ >> 2 & 1);
    const Inks &inks = !afraid ? pursuer_inks_[i] : blinks ? pale_inks_ : fear_inks_;
    show(pen, body, inks, pen::round(at.x - float(body.w) * 0.5f), pen::round(at.y - float(body.h) * 0.5f),
         pursuer.left);
  }
}

// What is left of one who was caught: two eyes in a bubble.
void MuncherEffect::draw_bubble_(Pen &pen, Place at) const {
  constexpr float kRound = kCell * 0.3f, kEdge = kRound - 1.4f;
  Pen::rows_of_disc(at.x, at.y, kRound, [&](int y, int left, int right) {
    const float dy = float(y) - at.y;
    for (int x = left; x <= right; x++) {
      const float dx = float(x) - at.x;
      const bool edge = dx * dx + dy * dy > kEdge * kEdge;
      Pen::blend(pen.at(x, y), edge ? kBubbleEdge : kBubble, edge ? part(0.8f) : part(0.2f));
    }
  });
  for (const float side : {-0.12f, 0.12f}) {
    const int x = pen::round(at.x + side * kCell), y = pen::round(at.y);
    pen.rect(x - 1, y - 1, 2, 2, kWhite);
    pen.put(x, y, kBubbleEye);
  }
}

void MuncherEffect::draw_hero_(Pen &pen) const {
  const World &colors = kWorlds[world_];
  const Place at = place_(Level::spot(level_.hero()));
  if (level_.dying()) {
    draw_last_turns_(pen, at);
    return;
  }
  if (level_.afraid() && !retro_)
    pen.glow(at.x, at.y, kCell * 1.1f, colors.big, 0.3f);
  const Drawing &body = colors.hero.small[level_.ready() && (at_ >> 2 & 1) ? 1 : 0];
  show(pen, body, hero_inks_, pen::round(at.x - float(body.w) * 0.5f), pen::round(at.y - float(body.h) * 0.5f),
       level_.hero().left);
}

// A life lost: he turns, faster and faster, and grows small; then a few sparks.
void MuncherEffect::draw_last_turns_(Pen &pen, Place at) const {
  const Drawing &body = kWorlds[world_].hero.small[0];
  const float gone = std::min(1.0f, float(at_ - level_.dying()) / Level::kDies);
  const float size = 1 - fx::smoothstep(0.35f, 1.0f, gone), angle = gone * gone * (30 * fx::kUnits);
  if (size > 0.05f) {
    const float reach = float(body.w) * 0.8f * size, zoom = 1 / size;
    const float along = fx::wave(angle + 64) * zoom, across = fx::wave(angle) * zoom;
    const float middle_x = float(body.w) * 0.5f, middle_y = float(body.h) * 0.5f;
    for (int y = pen::ceil(at.y - reach); y <= pen::floor(at.y + reach); y++)
      for (int x = pen::ceil(at.x - reach); x <= pen::floor(at.x + reach); x++) {
        const float dx = float(x) - at.x, dy = float(y) - at.y;
        const int i = pen::floor(dx * along + dy * across + middle_x);
        const int j = pen::floor(dy * along - dx * across + middle_y);
        if (i >= 0 && j >= 0 && i < body.w && j < body.h && body.rows[j][i] != '.')
          pen.put(x, y, hero_inks_.of[uint8_t(body.rows[j][i])]);
      }
  }
  constexpr float kBursts = 0.6f;
  const float far = (gone - kBursts) * kCell * 1.6f;
  for (int spark = 0; far > 0 && spark < 256; spark += 32)
    pen.put(pen::floor(at.x + fx::icos(spark) * far), pen::floor(at.y + fx::isin(spark) * far),
            kWorlds[world_].ink);
}

// The manor is dark but around the hero: every pixel is multiplied, by less and less up to kReach from him. In 256ths.
void MuncherEffect::draw_lamplight_(Pen &pen) const {
  constexpr int kReach = 55, kSquare = kReach * kReach;
  constexpr int kDark = 159, kLamp = 128, kBlue = 15;  // far from him, more next to him, more for the blue
  constexpr int kBits = 12, kFall = (kLamp << kBits) / kSquare;
  const Place at = place_(Level::spot(level_.hero()));
  const int cx = pen::round(at.x), cy = pen::round(at.y);
  for (int y = 0; y < kHeight; y++) {
    const int dy = y - cy, square = kSquare - dy * dy;
    const int half = square > 0 ? int(std::sqrt(float(square))) : -1;
    const int left = std::clamp(cx - half, 0, kWidth), right = std::clamp(cx + half + 1, left, kWidth);
    uint8_t *q = pen.row(y);
    const auto dark = [&](int count) {
      for (; count > 0; count--, q += 3) {
        q[0] = uint8_t((q[0] * kDark + 128) >> 8);
        q[1] = uint8_t((q[1] * kDark + 128) >> 8);
        q[2] = uint8_t((q[2] * (kDark + kBlue) + 128) >> 8);
      }
    };
    dark(left);
    int dx = left - cx, light = (square - dx * dx) * kFall;
    for (int x = left; x < right; x++, q += 3) {
      const int k = kDark + (light >> kBits);
      q[0] = uint8_t(std::min(255, (q[0] * k + 128) >> 8));
      q[1] = uint8_t(std::min(255, (q[1] * k + 128) >> 8));
      q[2] = uint8_t(std::min(255, (q[2] * (k + kBlue) + 128) >> 8));
      light -= (2 * dx + 1) * kFall;
      dx++;
    }
    dark(kWidth - right);
  }
}

// ======================= what is told =======================

// A ring from a large crumb, the points of a pursuer who is caught.
void MuncherEffect::draw_events_(Pen &pen) const {
  constexpr int kRing = 16;  // steps
  for (int i = 0; i < level_.event_count(); i++) {
    const Level::Event &event = level_.event(i);
    const Place at = place_(event.spot);
    const float age = float(at_ - event.at);
    if (event.kind == Level::Kind::LARGE) {
      if (age < kRing)
        pen.ring(at.x, at.y, age * kCell * 0.16f, 2, kWorlds[world_].big, 1 - age / kRing);
      continue;
    }
    char points[8];
    std::snprintf(points, sizeof(points), "%d", event.points);
    const int left = pen::round(at.x - float(Pen::text_width(points)) * 0.5f);
    const int top = pen::round(at.y - kCell * 0.6f - age * 0.2f);  // they go up
    words(pen, points, std::clamp(left, 1, kWidth - 16), std::clamp(top, 1, kHeight - 7), kPoints, 1);
  }
}

// The lives on the left, the crumbs eaten on the right.
void MuncherEffect::draw_board_(Pen &pen) const {
  constexpr int kHigh = 60, kGauge = kWidth - 4;
  const int eaten = kHigh - (kHigh * level_.crumbs() + level_.all_crumbs() / 2) / level_.all_crumbs();
  pen.rect(kGauge, kTop, 2, kHigh, kGaugeBack);
  pen.rect(kGauge, kTop + kHigh - eaten, 2, eaten, kWorlds[world_].ink);
  const int lives = level_.lives() - (level_.dying() ? 1 : 0);
  for (int i = 0; i < Level::kLives; i++)
    pen.rect(1, 3 + i * 6, 3, 4, i < lives ? hero_inks_.of['c'] : kLifeLost);
}

void MuncherEffect::draw_words_(Pen &pen) const {
  const World &colors = kWorlds[world_];
  if (at_ < kTitle) {
    const int shown = std::min({at_, kTitle - at_, 8});  // eighths
    pen.veil(0, 20, kWidth, 23, kBand, part(0.72f) * shown / 8);
    if (shown > 4)
      centred(pen, colors.name, 27, colors.ink);
  } else if (at_ < Level::kReady) {
    centred(pen, "READY", 27, kWhite);
  }
  const int since = at_ - level_.over() - (level_.won() ? kFlash : kPause);
  if (!level_.over() || since < 0)
    return;
  constexpr int kCounts = 44;  // the score goes up for as long
  const int shown = std::min(since, 8);
  pen.veil(0, 12, kWidth, 40, kBand, part(0.78f) * shown / 8);
  if (shown <= 4)
    return;
  char score[12];
  std::snprintf(score, sizeof(score), "%d", level_.score() * std::min(since, kCounts) / kCounts);
  centred(pen, level_.won() ? "WELL DONE" : "GAME OVER", 18, level_.won() ? colors.ink : kGameOver);
  centred(pen, score, 34, kWhite);
}

// ======================= between two levels =======================

// The hunt in large: the pursuers after the hero, then a very large hero after them.
void MuncherEffect::draw_interlude_(Pen &pen, int at) const {
  constexpr int kBack = 100;  // steps
  constexpr int kGround = 54, kFeet = 59, kAway = 44;  // pixels; kFeet: of the very large one
  constexpr float kPace = 3.4f;
  const World &colors = kWorlds[world_];
  const bool back = at >= kBack;
  const float ran = float(back ? at - kBack : at);
  if (retro_) {
    std::memset(pen.row(0), 0, size_t(kWidth) * kHeight * 3);
  } else {
    const Rgb far = pen::scaled(colors.floor[0], 0.7f), near = pen::scaled(colors.floor[1], 1.5f);
    for (int y = 0; y < kGround; y++)
      pen.span(0, kWidth - 1, y, pen::mixed(far, near, float(y) / kGround));
    for (int y = kGround; y < kHeight; y++) {
      const float light = y == kGround ? 1.0f : 0.55f;
      pen.span(0, kWidth - 1, y, pen::scaled(colors.wall[1], light));
      const Rgb grain = pen::scaled(colors.wall[2], light);
      for (int x = (7 - y * 3 % 7) % 7; x < kWidth; x += 7)
        pen.put(x, y, grain);
    }
    for (uint32_t i = 0; i < 26; i++) {  // what is far goes by
      const uint32_t draw = hash32(i, 91);
      const float x = fx::wrapf(float(draw % 260) + (back ? ran : -ran) * 1.1f, 260) - 30;
      Pen::rows_of_disc(x, float((draw >> 9) % 46 + 2), float(1 + (draw >> 16) % 3), [&](int y, int left, int right) {
        pen.veil(left, y, right - left + 1, 1, colors.wall[2], part(0.16f));
      });
    }
  }

  const auto hop = [&](int who) { return pen::round(2 * std::fabs(fx::isin(at * 14 + who * 50))); };
  const auto run = [&](const Drawing &body, const Inks &inks, float x, int who) {
    if (x < -kAway || x > kWidth + 4)
      return;
    if (!retro_)  // the middle of a disc
      Pen::rows_of_disc(x + 20, kGround, 15, [&](int y, int left, int right) {
        if (std::abs(y - kGround) < 3)
          pen.veil(left, y, right - left + 1, 1, kFootShadow, part(0.4f));
      });
    show(pen, body, inks, pen::round(x), kGround - body.h - hop(who), back);
  };
  const Drawing &hero = colors.hero.large[at >> 2 & 1];
  if (!back)
    run(hero, hero_inks_, ran * kPace - kAway, 0);
  for (int i = 0; i < Level::kPursuers; i++) {
    const Drawing &body = colors.pursuer.large[(at + i) >> 2 & 1 ? 0 : 1];
    if (back)
      run(body, fear_inks_, float(kWidth + 4 + i * 36) - ran * kPace, i + 1);
    else
      run(body, pursuer_inks_[i], ran * (kPace * 1.06f) - float(104 + i * 36), i + 1);
  }
  if (back) {  // 1.6 times as large: five eighths of a pixel of the drawing for one of the display
    const float x = float(kWidth + 170) - ran * (kPace * 1.12f);
    show(pen, hero, hero_inks_, pen::floor(x), kFeet - hero.h * 8 / 5, true, 5);
  }
}

void register_muncher(Registry &registry) { registry.effects().add<MuncherEffect>("muncher"); }

}  // namespace megazillo
