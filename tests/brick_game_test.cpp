// The brick breaker that plays by itself (components/zilloscope_fx/brick_game.h), at 192 x 64 and 35 x 25, with one
// paddle and two: a level is always cleared before its slot ends, the balls and the paddles stay in the display, the
// same seed plays the same level.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../components/zilloscope_fx/brick_game.h"

using zilloscope::Rgb;
using zilloscope::fx::BrickGame;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what.c_str());
  }
}

using Side = BrickGame::Side;

struct Case {
  const char *name;
  BrickGame::Rules rules;
  int x, y, cols, rows, w, h;  // the wall: its corner, its bricks and the size of one with its gap
};

const Case kCases[] = {
    {"192 x 64, bottom", {192, 64, 1, 1, 3, 24, 2.6f, 14, 4, 1, 16, true, 1, {{Side::BOTTOM, 60}}}, 1, 6, 15, 6, 12, 4},
    {"192 x 64, two paddles", {192, 64, 1, 1, 3, 15, 2.3f, 5, 4, 1, 24, true, 2, {{Side::LEFT, 5}, {Side::RIGHT, 187}}},
     66, 2, 6, 10, 10, 6},
    {"192 x 64, 252 bricks", {192, 64, 1, 1, 3, 24, 2.7f, 14, 5, 2, 16, true, 1, {{Side::BOTTOM, 60}}},
     10, 3, 42, 6, 4, 4},
    {"35 x 25, bottom", {35, 25, 0, 1, 1, 7, 0.72f, 8, 2, 1, 6, false, 1, {{Side::BOTTOM, 24}}}, 0, 1, 7, 5, 5, 2},
};

void begin(BrickGame &game, const Case &c, uint32_t seed) {
  game.reset(c.rules, seed);
  for (int j = 0; j < c.rows; j++)
    for (int i = 0; i < c.cols; i++)
      game.add_brick(c.x + i * c.w, c.y + j * c.h, c.w - 1, c.h - 1, Rgb(255, 0, 0), j == 0 ? 2 : 1);
}

void levels(const Case &c) {
  int lasers = 0, swept = 0, soonest = BrickGame::kSlot, latest = 0;
  for (uint32_t seed = 1; seed <= 200; seed++) {
    const std::string what = std::string(c.name) + ", seed " + std::to_string(seed);
    BrickGame game, twin;
    begin(game, c, seed);
    begin(twin, c, seed);
    check(game.left() == c.cols * c.rows, what + ": every brick in the display");
    bool inside = true, same = true;
    while (game.steps() < BrickGame::kSlot - 1) {
      game.step();
      twin.step();
      same &= game.left() == twin.left() && game.ball_count() == twin.ball_count();
      for (int i = 0; i < game.ball_count(); i++) {
        const BrickGame::Ball &ball = game.ball(i);
        const float speed = std::sqrt(ball.v[0] * ball.v[0] + ball.v[1] * ball.v[1]);
        inside &= ball.p[0] > -8 && ball.p[0] < float(c.rules.width + 8) && ball.p[1] > -8 &&
                  ball.p[1] < float(c.rules.height + 8) && std::fabs(speed - 1) < 0.001f;
        same &= ball.p[0] == twin.ball(i).p[0] && ball.p[1] == twin.ball(i).p[1];
      }
      for (int i = 0; i < c.rules.pads; i++) {
        const BrickGame::Pad &pad = game.pad(i);
        const float side = float(pad.normal ? c.rules.width : c.rules.height);
        inside &= pad.pos - pad.len / 2 > -1 && pad.pos + pad.len / 2 < side + 1;
      }
    }
    check(inside, what + ": the balls and the paddles in the display");
    check(same, what + ": the same level from the same seed");
    check(game.left() == 0 && game.cleared() > 0 && game.cleared() <= BrickGame::kSlot - BrickGame::kSweepEnd, what + ": cleared in time");
    int score = 0;
    for (int i = 0; i < c.rules.pads; i++)
      score += game.pad(i).score;
    check(score == c.cols * c.rows, what + ": every brick counted once");
    lasers += game.cleared() > BrickGame::kLasers;
    swept += game.cleared() > BrickGame::kSweep;
    soonest = std::min(soonest, game.cleared());
    latest = std::max(latest, game.cleared());
  }
  std::printf("  %s: cleared from %.0f to %.0f s, %d/200 with lasers, %d/200 by the sweep\n", c.name,
              soonest * 0.033, latest * 0.033, lasers, swept);
}

// What does not fit is left out: a brick outside the display, one more than the map can number.
void bounds() {
  BrickGame game;
  game.reset(kCases[0].rules, 1);
  game.add_brick(-1, 0, 3, 3, Rgb());
  game.add_brick(190, 0, 3, 3, Rgb());
  game.add_brick(0, 62, 3, 3, Rgb());
  check(game.left() == 0, "a brick outside the display is left out");
  for (int i = 0; i < 300; i++)
    game.add_brick(i % 60 * 3, i / 60 * 3, 2, 2, Rgb());
  check(game.left() == BrickGame::kMaxBricks, "no more bricks than the map numbers");
}

}  // namespace

int main() {
  for (const Case &c : kCases)
    levels(c);
  bounds();
  std::printf("brick game: %d failure(s)\n", failures);
  return failures ? 1 : 0;
}
