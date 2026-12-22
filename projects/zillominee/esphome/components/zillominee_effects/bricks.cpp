#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "bricks.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../zilloscope/hash.h"
#include "kit.h"

namespace zillominee {

using namespace zilloscope;
using namespace kit;
using fx::BrickGame;

namespace {

constexpr int kWidth = 35, kHeight = 25;

constexpr Rgb kRainbow[6] = {Rgb(255, 50, 60),  Rgb(255, 130, 30), Rgb(250, 210, 40),
                             Rgb(70, 220, 90), Rgb(50, 170, 255), Rgb(160, 90, 255)};
constexpr Rgb kSilver(150, 165, 185);
constexpr Color kWhite = rgb(255, 255, 255), kLaser = rgb(255, 65, 60), kBody = rgb(170, 185, 205);
constexpr Color kPowers[3] = {rgb(90, 230, 255), rgb(120, 255, 120), rgb(255, 120, 40)};  // BrickGame::Power

using Side = BrickGame::Side;
//                                     size       wall gap ball paddle speed drops balls serve trail twin   paddles
constexpr BrickGame::Rules kClassic = {kWidth, kHeight, 0, 1, 2, 7, 0.72f, 8, 2, 1, 6, false, 1, {{Side::BOTTOM, 24}}};
constexpr BrickGame::Rules kDuel = {kWidth, kHeight, 0, 1, 2, 6, 0.36f, 5, 3, 1, 6, false, 2,
                                    {{Side::LEFT, 1}, {Side::RIGHT, 34}}};
constexpr BrickGame::Rules kPictures = {kWidth, kHeight, 0, 0, 2, 7, 0.62f, 8, 2, 1, 6, false, 1, {{Side::BOTTOM, 24}}};

Rgb shade(Rgb c, int k) { return Rgb(uint8_t(c.r * k >> 8), uint8_t(c.g * k >> 8), uint8_t(c.b * k >> 8)); }

// ---- the walls ----

// 7 x 5 bricks of 4 x 1 LEDs.
void classic_wall(BrickGame &game, uint32_t level) {
  constexpr int kCols = 7, kRows = 5;
  const int wall = int(level % 4);
  for (int j = 0; j < kRows; j++)
    for (int i = 0; i < kCols; i++) {
      Rgb color = kRainbow[j];
      int hits = 1;
      if (wall == 1) {  // a chequerboard under a full row
        if (j && ((i + j) & 1))
          continue;
        color = kRainbow[i % 6];
      } else if (wall == 2) {  // a pyramid, its point down
        if (j > std::min(i, kCols - 1 - i))
          continue;
        color = kRainbow[(i + j) % 6];
      } else if (wall == 3) {  // columns, on silver bricks to be hit twice
        if (i == 3)
          continue;
        if (j == kRows - 1) {
          color = kSilver;
          hits = 2;
        }
      }
      game.add_brick(i * 5, 1 + j * 2, 4, 1, color, hits);
    }
}

// Bricks of 3 x 2 LEDs, eight rows on the whole height.
void duel_wall(BrickGame &game, uint32_t level) {
  const int wall = int(level % 3), cols = wall ? 5 : 3;
  for (int j = 0; j < 8; j++)
    for (int i = 0; i < cols; i++) {
      Rgb color = kRainbow[j % 6];
      if (wall == 1 && (i + j) % 2)  // a chequerboard
        continue;
      if (wall == 2) {  // a diamond
        if (std::abs(i - 2) * 16 + std::abs(2 * j - 7) * 5 >= 42)
          continue;
        color = kRainbow[std::abs(i - 2) * 2 + (j > 3 ? 1 : 0)];
      }
      game.add_brick((wall ? 8 : 12) + i * 4, 1 + j * 3, 3, 2, color);
    }
}

// The pictures, a brick of 2 x 2 LEDs per letter (its colour, below): six rows, the balls keep half of the height.
constexpr const char *kArt[][6] = {
    {" rr rr ", "rrrrrrr", "rrrrrrr", " ppppp ", "  ppp  ", "   p   "},                       // a heart
    {"  g   g  ", " ggggggg ", "gg ggg gg", "ggggggggg", "g g   g g", "   g g   "},           // an invader
    {"o     o", "oo   oo", "ooooooo", "o ooo o", "ooooooo", " oo oo "},                       // a cat
    {"  yy     ", " yyyy    ", "oyyyy   y", "  yyyyyyy", "  yyyyyy ", "   yyyy  "},           // a duck
    {"   bbbb   b", " bbbbbbb bb", "bwbbbbbbbb ", "bbbbbbbbbb ", " bbbbbbb bb", "   bbbb   b"},  // a fish
    {"  vvvv  ", " vvvvvv ", " vwvvwv ", " vvvvvv ", " vvvvvv ", " v vv v "},               // a ghost
    {" rr        ", "  sssssss  ", "oosssbsbsrr", "oosssssssrr", "  sssssss  ", " rr        "},  // a rocket
    {"  rrrrr  ", " rrwrwrr ", "rwrrrrrwr", "rrrrrrrrr", "   sss   ", "   sss   "},           // a mushroom
};
constexpr uint32_t kPictureCount = sizeof(kArt) / sizeof(kArt[0]);

Rgb picture_color(char key) {
  switch (key) {
    case 'r': return kRainbow[0];
    case 'o': return kRainbow[1];
    case 'y': return kRainbow[2];
    case 'g': return kRainbow[3];
    case 'b': return kRainbow[4];
    case 'v': return kRainbow[5];
    case 'p': return Rgb(255, 80, 130);
    case 'w': return Rgb(235, 235, 245);
    default: return kSilver;
  }
}

// One picture at a time, centred, its bricks told apart by two shades.
void picture_wall(BrickGame &game, uint32_t level) {
  const char *const *rows = kArt[level % kPictureCount];
  const int x = (kWidth - 2 * int(std::strlen(rows[0]))) / 2;
  for (int j = 0; j < 6; j++)
    for (int i = 0; rows[j][i]; i++)
      if (rows[j][i] != ' ') {
        const bool dark = (i + j) % 2 && rows[j][i] != 'w';  // the whites (eyes, spots) all alike
        game.add_brick(x + i * 2, 1 + j * 2, 2, 2, shade(picture_color(rows[j][i]), dark ? 158 : 243));
      }
}

// ---- the drawing ----

Color color_of(Rgb c) { return rgb(c.r, c.g, c.b); }

// How much of [i, i + 1) is within [from, to).
float covered(int i, float from, float to) {
  return std::max(0.0f, std::min(float(i + 1), to) - std::max(float(i), from));
}

// A ball of 2 x 2 LEDs, its middle anywhere.
void draw_ball(Frame &f, const float *p, const Color &c, float a) {
  const int x0 = int(fx::floor(p[0] - 1)), y0 = int(fx::floor(p[1] - 1));
  for (int j = 0; j < 3; j++) {
    const float row = covered(y0 + j, p[1] - 1, p[1] + 1) * a;
    for (int i = 0; i < 3; i++)
      f.add(float(x0 + i), float(y0 + j), c, row * covered(x0 + i, p[0] - 1, p[0] + 1));
  }
}

// Two digits of 3 x 5 LEDs: a player's score, dim behind the game.
constexpr uint16_t kDigits[10] = {0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001011001111,
                                  0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001010010010,
                                  0b111101111101111, 0b111101111001111};
void draw_score(Frame &f, int score, int x, const Color &c) {
  const int digits[2] = {score / 10 % 10, score % 10};
  for (int n = 0; n < 2; n++)
    for (int cell = 0; cell < 15; cell++)
      if (kDigits[digits[n]] >> (14 - cell) & 1)
        f.put(x + n * 4 + cell % 3, 10 + cell / 3, c);
}

}  // namespace

BricksEffect::BricksEffect(const Params &params) : pace_(params) {
  const std::string style = param_text(params, "style", "classic");
  style_ = style == "duel" ? Style::DUEL : style == "pictures" ? Style::PICTURES : Style::CLASSIC;
}

void BricksEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  begun_ = false;
}

void BricksEffect::begin_(uint32_t level) {
  level_ = level;
  begun_ = true;
  const uint32_t seed = mix32(mix32(seed_ + 0x9e3779b9u) ^ (level * 0x85ebca6bu + 1)) | 1;
  const uint32_t wall = level + seed_ % 24;  // the walls in turn, from any of them
  if (style_ == Style::DUEL) {
    game_.reset(kDuel, seed);
    duel_wall(game_, wall);
  } else if (style_ == Style::CLASSIC) {
    game_.reset(kClassic, seed);
    classic_wall(game_, wall);
  } else {
    game_.reset(kPictures, seed);
    picture_wall(game_, wall);
  }
}

// They fall into place one after the other, in a diagonal; a glint crosses the wall now and then.
void BricksEffect::draw_bricks_(Frame &f) const {
  const int step = game_.steps(), glint_at = step % (kWidth * 5);
  for (const BrickGame::Brick &b : game_.bricks()) {
    if (!b.hits)
      continue;
    const float late = float(step) - (float(b.x) * 18 / kWidth + float(kHeight - b.y) * 10 / kHeight);
    if (late < 0)
      continue;
    const float q = late < 16 ? 1 - late / 16 : 0.0f;
    const int up = fx::round_js(q * q * float(b.y + b.h));
    const float lit = step - b.hit_step < 3 ? 160.0f : b.hits > 1 ? 30.0f : 0.0f;
    // A lit top edge on the duel's bricks, the only ones with the room for it.
    const Color c = color_of(b.color);
    for (int j = 0; j < b.h; j++) {
      const int y = b.y + j - up;
      if (y < 0)
        continue;
      const float m = style_ == Style::PICTURES ? 1.0f : b.h == 1 ? 0.8f : j == 0 ? 0.95f : 0.55f;
      for (int i = 0; i < b.w; i++) {
        const int d = std::abs(b.x + i + b.y + j - glint_at);
        const float plus = lit + (d < 4 ? float(4 - d) * 17.5f : 0.0f);
        f.put(b.x + i, y, {c.r * m + plus, c.g * m + plus, c.b * m + plus});
      }
    }
  }
}

// The bricks just broken: a flash, then shards that fall.
void BricksEffect::draw_bursts_(Frame &f) const {
  for (int n = 0; n < game_.burst_count(); n++) {
    const BrickGame::Burst &burst = game_.burst(n);
    const int age = game_.steps() - burst.step;
    if (age > 16)
      continue;
    const BrickGame::Brick &b = game_.bricks()[burst.brick];
    if (age < 2)
      for (int j = 0; j < b.h; j++)
        for (int i = 0; i < b.w; i++)
          f.put(b.x + i, b.y + j, rgb(200, 200, 200));
    Rng rng(burst.seed);
    const float t = float(age), fade = 1 - t / 17;
    const Color c = color_of(b.color);
    for (int i = 0; i < 3; i++) {
      const float vx = fx::rangef(rng, -0.4f, 0.4f);
      const float vy = fx::rangef(rng, -0.36f, 0.2f);
      const float x = fx::rangef(rng, 0, b.w);
      const float y = fx::rangef(rng, 0, b.h);
      f.add(float(b.x) + x + vx * t - 0.5f, float(b.y) + y + vy * t + 0.02f * t * t - 0.5f, c, fade);
    }
  }
}

// The paddles, the balls and their trails, the capsules, the lasers.
void BricksEffect::draw_players_(Frame &f) const {
  const int step = game_.steps(), over = game_.cleared() ? step - game_.cleared() : 0;
  if (step < BrickGame::kIntro - 24 || over >= 20)
    return;
  const float a = over ? 1 - float(over) / 20 : std::min(1.0f, float(step - BrickGame::kIntro + 24) / 16);
  const BrickGame::Rules &rules = game_.rules();
  const Color colors[2] = {style_ == Style::DUEL ? rgb(40, 190, 255)
                                                 : style_ == Style::PICTURES ? rgb(255, 90, 200) : rgb(60, 160, 255),
                           rgb(255, 120, 30)};
  for (int n = 0; n < rules.pads; n++) {
    const BrickGame::Pad &pad = game_.pad(n);
    const float from = pad.pos - pad.len / 2, to = pad.pos + pad.len / 2;
    const float hot = 80 * std::clamp(1 - float(step - pad.flash_step) / 6, 0.0f, 1.0f);
    const Color tip = step >= BrickGame::kLasers ? kLaser : colors[n];
    const float across = float(pad.out > 0 ? pad.line : pad.line - 1);
    for (int i = int(fx::floor(from)); float(i) < to; i++) {
      const Color c = float(i) < from + 1 || float(i + 1) > to - 1 ? tip : kBody;
      f.add(pad.normal ? float(i) : across, pad.normal ? across : float(i), {c.r + hot, c.g + hot, c.b + hot},
            a * covered(i, from, to));
    }
    if (game_.serving()) {  // the ball waits on its paddle
      float p[2];
      p[pad.normal] = float(pad.line - pad.out);
      p[1 - pad.normal] = pad.pos;
      draw_ball(f, p, kWhite, a);
    }
  }
  const bool fire = game_.fire();
  for (int n = 0; n < game_.ball_count(); n++) {
    const BrickGame::Ball &ball = game_.ball(n);
    const Color trail = rules.pads > 1 ? colors[ball.owner] : fire ? rgb(255, 90, 10) : rgb(80, 150, 255);
    for (int i = 1; i < ball.trail_count; i += 2) {
      const float k = 1 - float(i) / float(ball.trail_count);
      draw_ball(f, ball.behind(i), trail, a * 0.3f * k * k);
    }
    draw_ball(f, ball.p, fire ? rgb(255, 220, 120) : kWhite, a);
  }
  for (int n = 0; n < game_.drop_count(); n++) {
    const BrickGame::Drop &drop = game_.drop(n);
    f.add(drop.p[0] - 0.5f, drop.p[1] - 0.5f, kPowers[int(drop.power)], (step >> 2) % 2 ? 1.0f : 0.7f);
  }
  for (int n = 0; n < game_.bolt_count(); n++) {
    const BrickGame::Bolt &bolt = game_.bolt(n);
    const BrickGame::Pad &pad = game_.pad(bolt.pad);
    for (int i = 0; i < 2; i++) {
      float p[2] = {float(bolt.p[0]), float(bolt.p[1])};
      p[pad.normal] += float(pad.out * i);
      f.add(p[0], p[1], kLaser, 1 - float(i) * 0.5f);
    }
  }
}

// The wall is down: a ring of light leaves the last brick, then fireworks until the next level.
void BricksEffect::draw_fireworks_(Frame &f) const {
  const int over = game_.steps() - game_.cleared();
  const float cx = game_.last_brick()[0] - 0.5f, cy = game_.last_brick()[1] - 0.5f, radius = float(over) * 1.1f;
  const float light = std::min(1.0f, 1.2f - radius / kWidth);
  if (light > 0) {
    const float inner = std::max(0.0f, radius - 2.5f), outer = radius + 2.5f;
    for (int y = 0; y < kHeight; y++)
      for (int x = 0; x < kWidth; x++) {
        const float dx = float(x) - cx, dy = float(y) - cy, square = dx * dx + dy * dy;
        if (square <= inner * inner || square >= outer * outer)
          continue;
        const float k = 1 - std::fabs(std::sqrt(square) - radius) / 2.5f;
        f.add(float(x), float(y), hsvf(float(x + y + over) / 40, 0.8f, 1), k * light);
      }
  }
  const float end = std::min(1.0f, float(BrickGame::kSlot - game_.steps()) / 20);  // dark for the next wall
  for (int n = std::max(0, (over - 44) / 14); n * 14 + 10 <= over; n++) {
    const int age = over - 10 - n * 14;
    if (age > 34)
      continue;
    Rng rng(mix32(game_.seed() ^ mix32(uint32_t(n) + 0x9e3779b9u)) | 1);
    const float x = float(rng.below(kWidth)), y = float(4 + rng.below(15));
    const float hue = fx::rangef(rng, 0, 1);
    const float t = float(age), reach = t * (1 - t / 90) * 0.35f, fall = 0.0028f * t * t, fade = (1 - t / 35) * end;
    for (int i = 0; i < 14; i++) {
      const int angle = int(rng.below(256));
      const float speed = fx::rangef(rng, 0.3f, 1.1f);
      f.add(x + fx::icos(angle) * speed * reach, y + fx::isin(angle) * speed * reach + fall,
            hsvf(hue + float(i % 3) * 0.04f, 0.75f, 1), fade);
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

  light_.assign(size_t(kWidth) * kHeight * 3, 0.0f);
  Frame f(light_, kWidth, kHeight);
  if (style_ == Style::DUEL) {
    draw_score(f, game_.pad(0).score, 3, rgb(10, 44, 60));
    draw_score(f, game_.pad(1).score, 25, rgb(60, 28, 8));
  }
  draw_bricks_(f);
  draw_bursts_(f);
  draw_players_(f);
  if (game_.cleared())
    draw_fireworks_(f);
  f.out(canvas);
}

void register_bricks(Registry &registry) { registry.effects().add<BricksEffect>("bricks"); }

}  // namespace zillominee
