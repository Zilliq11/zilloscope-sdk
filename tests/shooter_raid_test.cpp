// The raids of Megazillo's shooter (megazillo_effects/shooter.h), played from a seed and a number: over thousands of
// them, in the four worlds, the pilot knows how to fly (it loses few ships, and has one for the last shot, in line with
// the boss's eye), the boss always ends at the same step, everything stays where it is drawn and within what the raid
// can hold, both capsules come, the ship leaves by the right, and the same raid comes out of the same seed.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "../projects/megazillo/esphome/components/megazillo_effects/shooter.h"

using megazillo::ShooterRaid;

namespace {

int failures = 0;

bool within(float x, float y, float left, float right, float top, float bottom) {  // false for a NaN too
  return x >= left && x <= right && y >= top && y <= bottom;
}

// Plays a raid; what is wrong with it, the first fault found; empty when none.
struct Played {
  std::string fault;
  int foes{0}, shots{0}, balls{0}, bursts{0};
};
Played play(ShooterRaid &raid) {
  Played played;
  const auto check = [&](bool ok, const char *what) {
    if (!ok && played.fault.empty())
      played.fault = std::string(what) + " at step " + std::to_string(raid.at() - 1);
  };
  while (raid.at() < ShooterRaid::kSlot) {
    raid.step();
    const int n = raid.at() - 1;  // the step just played
    const ShooterRaid::Ship &ship = raid.ship();
    check(within(ship.x, ship.y, -40, 1000, 8, 56), "the ship out of its way");
    for (int i = 0; i < raid.foe_count(); i++)
      check(within(raid.foe(i).x, raid.foe(i).y, -20, 215, -10, 74), "an enemy lost");
    for (int i = 0; i < raid.shot_count(); i++)
      check(within(raid.shot(i).x, raid.shot(i).y, -10, 200, 0, 64), "a shot lost");
    for (int i = 0; i < raid.ball_count(); i++)
      check(within(raid.ball(i).x, raid.ball(i).y, -4, 200, -8, 66), "a ball lost");
    const ShooterRaid::Boss &boss = raid.boss();
    check(boss.here == (n >= ShooterRaid::kBossComes && n < ShooterRaid::kGone), "the boss comes and goes in time");
    check(boss.dead == (n >= ShooterRaid::kKill), "the boss ends at its step");
    if (n == ShooterRaid::kReady)
      check(raid.pod() > 0, "no pod in front of the boss");
    if (n == ShooterRaid::kKill) {
      check(!ship.dead, "no ship for the last shot");
      check(std::fabs(ship.y + 2 - boss.eye_y) < 6, "the last shot misses the eye");
    }
    played.foes = std::max(played.foes, raid.foe_count());
    played.shots = std::max(played.shots, raid.shot_count());
    played.balls = std::max(played.balls, raid.ball_count());
    played.bursts = std::max(played.bursts, raid.burst_count());
  }
  check(raid.ship().x > 192 + 12, "the ship still there");
  return played;
}

}  // namespace

int main() {
  constexpr uint32_t kRaids = 4000;
  ShooterRaid raid, again;
  Played most;
  int lost = 0, worst = 0, worlds[ShooterRaid::kWorlds] = {}, spoiled = 0, armed = 0;
  for (uint32_t i = 0; i < kRaids; i++) {
    const uint32_t seed = i * 7919 + 1, number = i % 64;
    raid.begin(seed, number);
    const Played played = play(raid);
    if (!played.fault.empty() && failures++ < 10)
      std::printf("FAIL seed %u raid %u: %s\n", unsigned(seed), unsigned(number), played.fault.c_str());
    lost += raid.lost();
    worst = std::max(worst, raid.lost());
    spoiled += raid.lost() > 1;
    armed += raid.drones() > 0;
    worlds[raid.world()]++;
    most.foes = std::max(most.foes, played.foes);
    most.shots = std::max(most.shots, played.shots);
    most.balls = std::max(most.balls, played.balls);
    most.bursts = std::max(most.bursts, played.bursts);
  }
  const float mean = float(lost) / kRaids;
  const auto check = [](bool ok, const char *what) {
    if (!ok) {
      failures++;
      std::printf("FAIL %s\n", what);
    }
  };
  check(mean < 0.6f, "the pilot knows how to fly");
  check(worst <= 5, "a raid that no pilot can win");
  check(armed > int(kRaids) * 3 / 4, "the drones, most of the time");
  check(most.foes < 32 && most.shots < 40 && most.balls < 34, "a raid holds all that comes");
  for (const int count : worlds)
    check(count > int(kRaids) / 5, "every world in turn");
  for (int world = 0; world < ShooterRaid::kWorlds; world++)  // one world for good, but not one raid
    for (uint32_t number = 0; number < 8; number++) {
      raid.begin(5, number, world);
      const Played played = play(raid);
      check(played.fault.empty() && raid.world() == world, "a raid in the world to stay in");
    }
  // A raid depends on nothing but the seed and the number, whatever was played before in the same object.
  raid.begin(5, 2);
  again.begin(5, 2);
  bool same = true;
  for (int n = 0; n < ShooterRaid::kSlot; n++) {
    raid.step();
    again.step();
    same &= raid.ship().x == again.ship().x && raid.ship().y == again.ship().y && raid.score() == again.score() &&
            raid.foe_count() == again.foe_count() && raid.burst_count() == again.burst_count();
  }
  check(same, "the same raid from the same seed");
  std::printf("%u raids, %.2f ship(s) lost a raid, %d at most, more than one in %.1f %%; at most %d enemies, %d shots, "
              "%d balls, %d blasts: %d failure(s), %d bytes\n",
              unsigned(kRaids), double(mean), worst, double(spoiled) * 100 / kRaids, most.foes, most.shots, most.balls,
              most.bursts, failures, int(sizeof(ShooterRaid)));
  return failures ? 1 : 0;
}
