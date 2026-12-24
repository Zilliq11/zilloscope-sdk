#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "bricks.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "cycles.h"
#include "pen.h"

namespace megazillo {

using namespace zilloscope;
using fx::BrickGame;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr int kThick = 2;  // a paddle's thickness

constexpr Rgb kRainbow[6] = {Rgb(255, 50, 60),  Rgb(255, 130, 30), Rgb(250, 210, 40),
                             Rgb(70, 220, 90), Rgb(50, 170, 255), Rgb(160, 90, 255)};
constexpr Rgb kSilver(150, 165, 185), kPink(255, 90, 200), kBlue(60, 160, 255), kCyan(40, 190, 255),
    kOrange(255, 120, 30), kLaser(255, 60, 60), kWhite(255, 255, 255);
constexpr Rgb kPowers[3] = {Rgb(90, 230, 255), Rgb(120, 255, 120), Rgb(255, 120, 40)};  // BrickGame::Power

using Side = BrickGame::Side;
//                                     size            wall gap ball paddle speed drops balls serve trail twin  paddles
constexpr BrickGame::Rules kClassic = {kWidth, kHeight, 1, 1, 3, 24, 2.6f, 14, 4, 1, 16, true, 1, {{Side::BOTTOM, 60}}};
constexpr BrickGame::Rules kDuel = {kWidth, kHeight, 1, 1, 3, 15, 2.3f, 5, 4, 1, 24, true, 2,
                                    {{Side::LEFT, 5}, {Side::RIGHT, 187}}};
constexpr BrickGame::Rules kPictures = {kWidth, kHeight, 1, 1, 3, 24, 3.2f, 26, 6, 3, 16, true, 1,
                                        {{Side::BOTTOM, 60}}};

// ---- the walls ----

// 16 x 6 bricks of 11 x 3 pixels.
void classic_wall(BrickGame &game, uint32_t level) {
  constexpr int kCols = 16, kRows = 6;
  const int wall = int(level % 4);
  for (int j = 0; j < kRows; j++)
    for (int i = 0; i < kCols; i++) {
      Rgb color = kRainbow[j];
      int hits = 1;
      if (wall == 1) {  // a chequerboard under a full row
        if (j && !(((i >> 1) + j) & 1))
          continue;
        color = kRainbow[(i >> 1) % 6];
      } else if (wall == 2) {  // a pyramid, its point down
        if (j > std::min(i, kCols - 1 - i))
          continue;
        color = kRainbow[(i + j) % 6];
      } else if (wall == 3) {  // columns, on silver bricks to be hit twice
        if (i % 4 == 3)
          continue;
        if (j == kRows - 1) {
          color = kSilver;
          hits = 2;
        }
      }
      game.add_brick(1 + i * 12, 6 + j * 4, i == kCols - 1 ? 10 : 11, 3, color, hits);
    }
}

// Bricks of 9 x 5 pixels, ten rows on the whole height.
void duel_wall(BrickGame &game, uint32_t level) {
  const int wall = int(level % 3), cols = wall == 2 ? 8 : 6;
  for (int j = 0; j < 10; j++)
    for (int i = 0; i < cols; i++) {
      Rgb color = kRainbow[(i + j) % 6];
      if (wall == 0) {  // full, the same colours seen from both sides
        color = kRainbow[std::min(i, 5 - i)];
      } else if (wall == 1) {  // a diamond
        if (std::abs(2 * i - 5) * 10 + std::abs(2 * j - 9) * 7 >= 80)
          continue;
      } else {  // a chequerboard of pairs
        if ((i + (j >> 1)) % 2)
          continue;
        color = kRainbow[(j >> 1) % 6];
      }
      game.add_brick((wall == 2 ? 56 : 66) + i * 10, 2 + j * 6, 9, 5, color);
    }
}

// Pictures, a brick of 3 x 3 pixels per '#'.
constexpr const char *kZ[] = {"#####", "#####", "   ##", "  ## ", " ##  ", "#####", "#####", nullptr};
constexpr const char *kI[] = {"####", " ## ", " ## ", " ## ", " ## ", " ## ", "####", nullptr};
constexpr const char *kL[] = {"##   ", "##   ", "##   ", "##   ", "##   ", "#####", "#####", nullptr};
constexpr const char *kO[] = {" ### ", "#####", "## ##", "## ##", "## ##", "#####", " ### ", nullptr};
constexpr const char *kHeart[] = {" ## ## ", "#######", "#######", "#######", " ##### ", "  ###  ", "   #   ", nullptr};
constexpr const char *kBug[] = {"  #   #  ", "   # #   ", " ####### ", "## ### ##", "#########",
                                "# ##### #", "#  # #  #", "  ## ##  ", nullptr};
constexpr const char *kCat[] = {"#     #", "##   ##", "#######", "# ### #", "#######", "### ###", " ##### ", nullptr};

void picture(BrickGame &game, const char *const *rows, int x, int y, Rgb color, int green_per_row = 0) {
  for (int j = 0; rows[j]; j++)
    for (int i = 0; rows[j][i]; i++)
      if (rows[j][i] == '#')
        game.add_brick(x + i * 4, y + j * 4, 3, 3, Rgb(color.r, uint8_t(color.g + j * green_per_row), color.b));
}

void picture_wall(BrickGame &game, uint32_t level) {
  switch (level % 4) {
    case 0:
      picture(game, kZ, 32, 5, kRainbow[0]);
      picture(game, kI, 60, 5, kRainbow[1]);
      picture(game, kL, 84, 5, kRainbow[2]);
      picture(game, kL, 112, 5, kRainbow[3]);
      picture(game, kO, 140, 5, kRainbow[4]);
      break;
    case 1:
      picture(game, kBug, 14, 3, kRainbow[3]);
      picture(game, kBug, 78, 3, kRainbow[5]);
      picture(game, kBug, 142, 3, kRainbow[4]);
      break;
    case 2:
      for (int n = 0; n < 4; n++)
        picture(game, kHeart, 10 + n * 48, 5, Rgb(255, uint8_t(40 + n * 10), uint8_t(90 + n * 35)), 14);
      break;
    default:
      picture(game, kCat, 26, 5, kRainbow[1]);
      picture(game, kHeart, 82, 5, kRainbow[0]);
      picture(game, kCat, 138, 5, Rgb(170, 170, 190));
  }
}

// ---- the drawing ----

void add(Pen &pen, float x, float y, Rgb c, float a) {
  pen.add(x, y, int(float(c.r) * a), int(float(c.g) * a), int(float(c.b) * a));
}

// A ball: 3 x 3 pixels, its corners faint.
void draw_ball(Pen &pen, const float *p, Rgb c, float a) {
  const int x = fx::round_js(p[0] - 1.5f), y = fx::round_js(p[1] - 1.5f);
  for (int j = 0; j < 3; j++)
    for (int i = 0; i < 3; i++)
      add(pen, float(x + i), float(y + j), c, i != 1 && j != 1 ? a * 0.3f : a);
}

// Two digits of 3 x 5 cells of 4 x 4 pixels: a player's score, dim behind the game.
constexpr uint16_t kDigits[10] = {0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001011001111,
                                  0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001010010010,
                                  0b111101111101111, 0b111101111001111};
void draw_score(Pen &pen, int score, int x, int y, Rgb c) {
  const int digits[2] = {score / 10 % 10, score % 10};
  for (int n = 0; n < 2; n++)
    for (int cell = 0; cell < 15; cell++)
      if (kDigits[digits[n]] >> (14 - cell) & 1)
        pen.fill_rect(float(x + n * 16 + cell % 3 * 4), float(y + cell / 3 * 4), 4, 4, c.r, c.g, c.b);
}

}  // namespace

BricksEffect::BricksEffect(const Params &params) : pace_(params) {
  const std::string style = param_text(params, "style", "classic");
  style_ = style == "duel" ? Style::DUEL : style == "pictures" ? Style::PICTURES : Style::CLASSIC;
}

void BricksEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  begun_ = false;
  for (int i = 0; i < 256; i++)
    hues_[i] = hsv(uint8_t(i), 204, 255);
}

void BricksEffect::begin_(uint32_t level) {
  level_ = level;
  begun_ = true;
  game_.reset(style_ == Style::DUEL ? kDuel : style_ == Style::PICTURES ? kPictures : kClassic, hash32(seed_, level) | 1);
  const uint32_t wall = level + seed_ % 12;  // the walls in turn, from any of them
  if (style_ == Style::DUEL)
    duel_wall(game_, wall);
  else if (style_ == Style::PICTURES)
    picture_wall(game_, wall);
  else
    classic_wall(game_, wall);
}

// They fall into place one after the other, in a diagonal; a glint crosses the wall now and then.
void BricksEffect::draw_bricks_(Pen &pen) const {
  const int step = game_.steps(), glint_at = step * 3 % (kWidth * 3);
  for (const BrickGame::Brick &b : game_.bricks()) {
    if (!b.hits)
      continue;
    const float late = float(step) - (float(b.x) * 18 / kWidth + float(kHeight - b.y) * 10 / kHeight);
    if (late < 0)
      continue;
    const float q = late < 16 ? 1 - late / 16 : 0.0f;
    const int up = fx::round_js(q * q * float(b.y + b.h));
    const int lit = (step - b.hit_step < 3 ? 160 : 0);
    for (int j = 0; j < b.h; j++) {
      const int y = b.y + j - up;
      if (y < 0)
        continue;
      const int m = j == 0 ? 256 : j == b.h - 1 ? 115 : 184;  // a lit top edge, a darker bottom one
      const int plus = lit + (b.hits > 1 && j == 0 ? 60 : 0);
      const int red = (b.color.r * m >> 8) + plus, green = (b.color.g * m >> 8) + plus, blue = (b.color.b * m >> 8) + plus;
      uint8_t *o = pen.data() + (y * kWidth + b.x) * 3;
      for (int i = 0; i < b.w; i++, o += 3) {
        const int d = std::abs(b.x + i + b.y + j - glint_at), glint = d < 8 ? 70 - d * 70 / 8 : 0;
        o[0] = uint8_t(std::min(255, red + glint));
        o[1] = uint8_t(std::min(255, green + glint));
        o[2] = uint8_t(std::min(255, blue + glint));
      }
    }
  }
}

// The bricks just broken: a flash, then shards that fall.
void BricksEffect::draw_bursts_(Pen &pen) const {
  for (int n = 0; n < game_.burst_count(); n++) {
    const BrickGame::Burst &burst = game_.burst(n);
    const int age = game_.steps() - burst.step;
    if (age > 16)
      continue;
    const BrickGame::Brick &b = game_.bricks()[burst.brick];
    if (age < 2)
      pen.fill_rect(b.x, b.y, b.w, b.h, 200, 200, 200);
    Rng rng(burst.seed);
    const float t = float(age), fade = 1 - t / 17;
    for (int i = 0; i < 7; i++) {
      const float vx = fx::rangef(rng, -1, 1);
      const float vy = fx::rangef(rng, -0.9f, 0.5f);
      const float x = fx::rangef(rng, 0, b.w);
      const float y = fx::rangef(rng, 0, b.h);
      add(pen, float(b.x) + x + vx * t, float(b.y) + y + vy * t + 0.05f * t * t, b.color, fade);
    }
  }
}

// The paddles, the balls and their trails, the capsules, the lasers.
void BricksEffect::draw_players_(Pen &pen) const {
  const int step = game_.steps(), over = game_.cleared() ? step - game_.cleared() : 0;
  if (step < BrickGame::kIntro - 24 || over >= 20)
    return;
  const float a = over ? 1 - float(over) / 20 : std::min(1.0f, float(step - BrickGame::kIntro + 24) / 16);
  const BrickGame::Rules &rules = game_.rules();
  const Rgb colors[2] = {style_ == Style::DUEL ? kCyan : style_ == Style::PICTURES ? kPink : kBlue, kOrange};
  for (int n = 0; n < rules.pads; n++) {
    const BrickGame::Pad &pad = game_.pad(n);
    const int len = fx::round_js(pad.len), first = fx::round_js(pad.pos - pad.len / 2);
    const float hot = 80 * std::clamp(1 - float(step - pad.flash_step) / 6, 0.0f, 1.0f);
    const Rgb tip = step >= BrickGame::kLasers ? kLaser : colors[n];
    for (int i = 0; i < len; i++) {
      const Rgb c = std::min(i, len - 1 - i) < 3 ? tip : Rgb(170, 185, 205);
      for (int j = 0; j < kThick; j++) {
        const float m = j ? 0.55f * a : a;
        const float across = float(pad.out > 0 ? pad.line + j : pad.line - 1 - j), along = float(first + i);
        pen.add(pad.normal ? along : across, pad.normal ? across : along, int(float(c.r) * m + hot),
               int(float(c.g) * m + hot), int(float(c.b) * m + hot));
      }
    }
    if (game_.serving()) {  // the ball waits on its paddle
      float p[2];
      p[pad.normal] = float(pad.line) - float(pad.out) * 1.5f;
      p[1 - pad.normal] = pad.pos;
      draw_ball(pen, p, kWhite, a);
    }
  }
  const bool fire = game_.fire();
  for (int n = 0; n < game_.ball_count(); n++) {
    const BrickGame::Ball &ball = game_.ball(n);
    const Rgb trail = rules.pads > 1 ? colors[ball.owner] : fire ? Rgb(255, 90, 10) : Rgb(80, 150, 255);
    for (int i = 0; i < ball.trail_count; i += 2) {
      const float k = 1 - float(i) / float(ball.trail_count);
      draw_ball(pen, ball.behind(i), trail, a * 0.4f * k * k);
    }
    draw_ball(pen, ball.p, fire ? Rgb(255, 220, 120) : kWhite, a);
  }
  for (int n = 0; n < game_.drop_count(); n++) {
    const BrickGame::Drop &drop = game_.drop(n);
    const float on = (step >> 2) % 2 ? 1.0f : 0.7f;
    for (int j = -1; j <= 1; j++)
      for (int i = -2; i <= 2; i++)
        add(pen, drop.p[0] + float(i), drop.p[1] + float(j), i || j ? kPowers[int(drop.power)] : kWhite, on);
  }
  for (int n = 0; n < game_.bolt_count(); n++) {
    const BrickGame::Bolt &bolt = game_.bolt(n);
    const BrickGame::Pad &pad = game_.pad(bolt.pad);
    for (int i = 0; i < 4; i++) {
      float p[2] = {float(bolt.p[0]), float(bolt.p[1])};
      p[pad.normal] += float(pad.out * i);
      add(pen, p[0], p[1], kLaser, 1 - float(i) * 0.22f);
    }
  }
}

// The wall is down: a ring of light leaves the last brick, then fireworks until the next level.
void BricksEffect::draw_fireworks_(Pen &pen) const {
  const int over = game_.steps() - game_.cleared();
  const float cx = game_.last_brick()[0], cy = game_.last_brick()[1], radius = float(over) * 3.2f;
  const float light = std::min(1.0f, 1.2f - radius / kWidth);
  if (light > 0) {
    const float inner = std::max(0.0f, radius - 5), outer = radius + 5;
    for (int y = 0; y < kHeight; y++) {
      const float dy = float(y) - cy;
      uint8_t *o = pen.data() + y * kWidth * 3;
      for (int x = 0; x < kWidth; x++, o += 3) {
        const float dx = float(x) - cx, square = dx * dx + dy * dy;
        if (square <= inner * inner || square >= outer * outer)
          continue;
        const int k = int((1 - std::fabs(std::sqrt(square) - radius) / 5) * light * 256);
        const Rgb c = hues_[((x + y) * 2 + over * 6) & 255];
        o[0] = uint8_t(std::min(255, o[0] + (c.r * k >> 8)));
        o[1] = uint8_t(std::min(255, o[1] + (c.g * k >> 8)));
        o[2] = uint8_t(std::min(255, o[2] + (c.b * k >> 8)));
      }
    }
  }
  const float end = std::min(1.0f, float(BrickGame::kSlot - game_.steps()) / 20);  // dark for the next wall
  for (int n = std::max(0, (over - 44) / 14); n * 14 + 10 <= over; n++) {
    const int age = over - 10 - n * 14;
    if (age > 34)
      continue;
    Rng rng = rng_of(game_.seed(), uint32_t(n));
    const float x = float(rng.below(kWidth)), y = float(4 + rng.below(38));
    const int hue = int(rng.below(256));
    const float t = float(age), reach = t * (1 - t / 90), fall = 0.008f * t * t, fade = (1 - t / 35) * end;
    for (int i = 0; i < 34; i++) {
      const int angle = int(rng.below(256));
      const float speed = fx::rangef(rng, 0.3f, 1.1f);
      add(pen, x + fx::icos(angle) * speed * reach, y + fx::isin(angle) * speed * reach + fall,
          hues_[(hue + i % 3 * 10) & 255], fade);
    }
  }
}

void BricksEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) / BrickGame::kStepMs;
  const uint32_t level = uint32_t(step / BrickGame::kSlot);
  const int at = int(step % BrickGame::kSlot);
  if (!begun_ || level != level_ || at < game_.steps())
    begin_(level);
  while (game_.steps() < at)  // one step, or the level so far for a mirror that joins
    game_.step();

  Pen pen(canvas.data());
  pen.fill(0);
  for (int x = 0; x < kWidth; x++) {  // the walls the balls bounce off
    pen.set(float(x), 0, 16, 20, 34);
    if (style_ == Style::DUEL)
      pen.set(float(x), kHeight - 1, 16, 20, 34);
  }
  if (style_ == Style::DUEL) {
    draw_score(pen, game_.pad(0).score, 18, 22, Rgb(6, 26, 36));
    draw_score(pen, game_.pad(1).score, 144, 22, Rgb(36, 16, 4));
  } else {
    for (int y = 1; y < kHeight; y++) {
      pen.set(0, float(y), 16, 20, 34);
      pen.set(kWidth - 1, float(y), 16, 20, 34);
    }
  }
  draw_bricks_(pen);
  draw_bursts_(pen);
  draw_players_(pen);
  if (game_.cleared())
    draw_fireworks_(pen);
}

void register_bricks(Registry &registry) { registry.effects().add<BricksEffect>("bricks"); }

}  // namespace megazillo
