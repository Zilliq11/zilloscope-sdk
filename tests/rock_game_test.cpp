// The field of rocks and the ship that plays by itself (components/zilloscope_fx/rock_game.h), in worlds of several
// sizes, with one ship and two, with a camera: the field is always clear before the wave ends, everything stays in the
// world, the ships do play (they hit something every few seconds, and are not destroyed all the time), the same seed
// plays the same wave.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "../components/zilloscope_fx/rock_game.h"

using zilloscope::fx::RockGame;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what.c_str());
  }
}

struct Case {
  const char *name;
  RockGame::Rules rules;
  float most_deaths;  // ships lost per wave, on average
};

const Case kCases[] = {
    {"192 x 64", {192, 64, 0, 0, 1, 4, 15, 1, true}, 1.2f},
    {"192 x 64, no bonus", {192, 64, 0, 0, 1, 4, 15, 1, false}, 1.2f},
    {"192 x 64, two ships", {192, 64, 0, 0, 2, 4, 22, 1, true}, 2.5f},
    {"288 x 96, a camera", {288, 96, 192, 64, 1, 9, 46, 1.35f, true}, 1.2f},
    {"78 x 56", {78, 56, 0, 0, 1, 2, 8, 0.8f, true}, 2.5f},
};

bool within(float x, float y, const RockGame::Rules &rules, float margin) {  // false for a NaN too
  return x >= -margin && y >= -margin && x <= float(rules.width) + margin && y <= float(rules.height) + margin;
}

void waves(const Case &c) {
  constexpr int kWaves = 200;
  int deaths = 0, most_rocks = 0, longest = 0, ringed = 0, saucers = 0, worst = 0;
  for (uint32_t seed = 1; seed <= kWaves; seed++) {
    const std::string what = std::string(c.name) + ", seed " + std::to_string(seed);
    RockGame game, twin;
    game.reset(c.rules, seed);
    twin.reset(c.rules, seed);
    bool inside = true, same = true, had = false;
    int score = 0, since = 0;
    for (int n = 0; n < RockGame::kSlot; n++) {
      if (n == RockGame::kRing)
        ringed += game.rock_count();
      game.step();
      twin.step();
      same &= game.rock_count() == twin.rock_count() && game.shot_count() == twin.shot_count();
      for (int i = 0; i < game.rock_count(); i++)
        inside &= within(game.rock(i).x, game.rock(i).y, c.rules, 18);
      for (int i = 0; i < game.shot_count(); i++)
        inside &= within(game.shot(i).x, game.shot(i).y, c.rules, 0);
      int now = 0;
      for (int i = 0; i < c.rules.ships; i++) {
        const RockGame::Ship &ship = game.ship(i);
        if (n >= RockGame::kIntro && n < RockGame::kOutro)
          inside &= within(ship.x, ship.y, c.rules, 0);
        same &= ship.x == twin.ship(i).x && ship.y == twin.ship(i).y && ship.angle == twin.ship(i).angle;
        now += ship.score;
      }
      if (game.saucer().here)
        inside &= within(game.saucer().x, game.saucer().y, c.rules, 10);
      saucers += game.saucer().here && !had;
      had = game.saucer().here;
      since = now != score || n < RockGame::kIntro || n >= RockGame::kLastRock ? 0 : since + 1;
      score = now;
      longest = std::max(longest, since);
      most_rocks = std::max(most_rocks, game.rock_count());
    }
    check(inside, what + ": everything in the world");
    check(same, what + ": the same wave from the same seed");
    check(game.rock_count() == 0, what + ": no rock left");
    check(game.steps() == RockGame::kSlot, what + ": a wave of its slot");
    int lost = 0;
    for (int i = 0; i < c.rules.ships; i++)
      lost += 3 - game.ship(i).lives;
    deaths += lost;
    worst = std::max(worst, lost);
  }
  const float mean = float(deaths) / kWaves;
  check(mean < c.most_deaths, std::string(c.name) + ": the ships know how to fly");
  check(longest * 0.033f < 9, std::string(c.name) + ": something hit every few seconds");
  check(saucers == 2 * kWaves, std::string(c.name) + ": two saucers a wave");
  std::printf("  %s: %.2f ship(s) lost a wave, %d at most; %d rocks at most, %.1f left to the ring; %.1f s at most "
              "without a hit\n", c.name, mean, worst, most_rocks, float(ringed) / kWaves, longest * 0.033f);
}

}  // namespace

int main() {
  for (const Case &c : kCases)
    waves(c);
  std::printf("rock game: %d failure(s), %d bytes\n", failures, int(sizeof(RockGame)));
  return failures ? 1 : 0;
}
