// The machine of Megazillo's marble run (megazillo_effects/marble_run.h): on each of its three ways, a marble is always
// on a rail, carried by something (the lift, the see-saw, the wheel, the bowl) or in the air, where it only falls; two
// marbles never touch, except in the box at the foot of the lift; the same tables come out whatever was built before;
// the close up follows each marble to the end of its way, without a jump. Then the effect: a mirror that joins late
// draws the same frames, in both styles, with and without neon, at any speed.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/marble_run.h"

using megazillo::MarbleMachine;
using Point = MarbleMachine::Point;
using Way = MarbleMachine::Way;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
  if (ok)
    return;
  if (failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

float length(float x, float y) { return std::sqrt(x * x + y * y); }
float distance(Point a, Point b) { return length(a.x - b.x, a.y - b.y); }
float distance(Point p, Point a, Point b) {  // to the piece from a to b
  const float dx = b.x - a.x, dy = b.y - a.y;
  const float t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
  return length(p.x - a.x - dx * t, p.y - a.y - dy * t);
}
bool within(Point p, float left, float right, float top, float bottom) {  // false for a NaN too
  return p.x >= left && p.x <= right && p.y >= top && p.y <= bottom;
}
bool in_the_box(Point p) { return p.x < MarbleMachine::kBoxRight && p.y > MarbleMachine::kBoxTop; }

bool on_a_rail(const MarbleMachine &machine, Point p) {
  const std::vector<Point> &points = machine.points();
  for (const MarbleMachine::Rail &rail : machine.rails())
    for (int i = rail.first; i + 1 < rail.first + rail.count; i++)
      if (distance(p, points[size_t(i)], points[size_t(i) + 1]) < 0.02f)
        return true;
  return false;
}
bool carried(Point p) {
  return (std::fabs(p.x - 8) < 0.01f && p.y >= 7 && p.y <= 62.01f) ||       // the lift
         within(p, 75.9f, 88.1f, 29.9f, 34.1f) ||                           // the see-saw
         std::fabs(distance(p, {160, 25}) - 20) < 0.02f ||                  // the wheel
         within(p, 126, 131, 32, 37) ||                                     // the gate, on the side of the bowl
         within(p, 96.9f, 127.1f, 41, 51.6f) ||                             // the bowl
         in_the_box(p);
}

// A way, step by step; returns the longest time in the air.
int follow(const MarbleMachine &machine, Way way, int bounces_wanted) {
  int flying = 0, longest = 0, bounces = 0;
  const std::string name = "way " + std::to_string(int(way)) + ", step ";
  for (int step = 0; step < machine.length(way); step++) {
    const Point p = machine.place(way, step);
    const std::string where = name + std::to_string(step);
    check(within(p, 2, 192 - MarbleMachine::kRadius, MarbleMachine::kRadius, 70), where + ": out of the machine");
    if (step)
      check(distance(p, machine.place(way, step - 1)) < 1.7f, where + ": a jump");
    if (on_a_rail(machine, p) || carried(p)) {
      flying = 0;
      continue;
    }
    longest = std::max(longest, ++flying);
    if (flying < 3)
      continue;
    const Point before = machine.place(way, step - 1), first = machine.place(way, step - 2);
    const float pull = p.y - 2 * before.y + first.y, push = p.x - 2 * before.x + first.x;
    if (pull < -0.1f) {
      bounces++;
      flying = 0;
    } else {
      check(pull > 0 && pull < 0.07f && std::fabs(push) < 0.1f, where + ": it does not fall as things do");
    }
  }
  check(bounces == bounces_wanted, name + "all: " + std::to_string(bounces) + " bounces in the air");
  check(machine.place(way, machine.length(way) - 1).y > 64 + MarbleMachine::kRadius, name + "last: it does not leave");
  return longest;
}

// The closest two marbles ever come to each other, out of the box: every way starts again after four marbles.
float closest(const MarbleMachine &machine) {
  float closest = 1e9f;
  std::vector<Point> marbles;
  for (int step = 0; step < 4 * MarbleMachine::kPeriod; step++)
    for (const float part : {0.0f, 0.5f}) {
      marbles.clear();
      for (int i = 0; i <= machine.longest() / MarbleMachine::kPeriod + 4; i++) {  // the marble 3 - i
        const Way way = MarbleMachine::way_of(uint32_t(3 - i));
        const int gone = step + (i - 3) * MarbleMachine::kPeriod;
        if (gone >= 0 && gone < machine.length(way))
          marbles.push_back(machine.place(way, gone, part));
      }
      for (size_t a = 0; a < marbles.size(); a++)
        for (size_t b = a + 1; b < marbles.size(); b++)
          if (!in_the_box(marbles[a]) && !in_the_box(marbles[b]))
            closest = std::min(closest, distance(marbles[a], marbles[b]));
    }
  return closest;
}

bool same(const MarbleMachine &a, const MarbleMachine &b) {
  for (int way = 0; way < MarbleMachine::kWays; way++) {
    if (a.length(Way(way)) != b.length(Way(way)))
      return false;
    for (int step = 0; step < a.length(Way(way)); step++) {
      const Point p = a.place(Way(way), step), q = b.place(Way(way), step);
      if (p.x != q.x || p.y != q.y)
        return false;
    }
  }
  return std::memcmp(&a.marks(), &b.marks(), sizeof(MarbleMachine::Marks)) == 0 &&
         a.rails().size() == b.rails().size() && a.points().size() == b.points().size();
}

// The close up, over two rounds of the marbles it follows.
void look(const MarbleMachine &machine) {
  bool seen[MarbleMachine::kWays] = {};
  MarbleMachine::Followed last = MarbleMachine::followed(0);
  Point eye = machine.eye(0, 0);
  check(last.step == 0, "the close up starts with a marble in the box");
  for (uint64_t step = 1; step < 8000; step++) {
    const std::string where = "the close up at " + std::to_string(step) + ": ";
    const MarbleMachine::Followed marble = MarbleMachine::followed(step);
    if (marble.step == 0)
      check(last.step >= machine.length(last.way) - 1, where + "it leaves a marble on its way");
    else
      check(marble.way == last.way && marble.step == last.step + 1, where + "another marble");
    const Point now = machine.eye(step, 0);
    check(distance(now, eye) < 1.7f, where + "a jump");
    const Point p = machine.place(marble.way, std::min(marble.step, machine.length(marble.way) - 1));
    check(in_the_box(p) || within(p, now.x - 48, now.x + 48, now.y - 16, now.y + 16), where + "the marble unseen");
    seen[marble.way] = true;
    last = marble;
    eye = now;
  }
  check(seen[0] && seen[1] && seen[2], "the close up follows the three ways");
}

// A frame depends on the seed and on the time only: an effect that has drawn nothing before draws the same.
void join(const char *style, const char *neon, const char *speed) {
  constexpr uint64_t kDays = 23ull * 86400 * 1000 / 33;  // steps
  const zilloscope::Params params = {{"style", style}, {"neon", neon}, {"speed", speed}};
  const std::string name = std::string(style) + ", neon " + neon + ", speed " + speed;
  zilloscope::Canvas canvas(192, 64), late(192, 64), before(192, 64);
  zilloscope::Rng rng(5);
  megazillo::MarbleRunEffect effect(params);
  effect.start(canvas, rng);
  const size_t bytes = 192 * 64 * 3;
  int still = 0;
  for (const uint64_t from : {uint64_t(0), kDays})
    for (uint64_t step = from; step < from + 1300; step++) {
      std::memcpy(before.data(), canvas.data(), bytes);
      effect.render(canvas, step * 33, 33, rng);
      still += std::memcmp(before.data(), canvas.data(), bytes) == 0;
      if (step % 97)
        continue;
      zilloscope::Rng again(5);
      megazillo::MarbleRunEffect mirror(params);
      std::memset(late.data(), int(step & 255), bytes);  // nothing left of what was there
      mirror.start(late, again);
      mirror.render(late, step * 33, 33, again);
      check(std::memcmp(late.data(), canvas.data(), bytes) == 0, name + ": another frame at " + std::to_string(step));
    }
  check(still == 0, name + ": " + std::to_string(still) + " frames that do not move");
}

}  // namespace

int main() {
  MarbleMachine machine, again;
  machine.build();
  const int flights[] = {follow(machine, Way::BARS, MarbleMachine::kBars), follow(machine, Way::WHEEL, 0),
                         follow(machine, Way::BOWL, 0)};
  for (const int steps : flights)
    check(steps < 55, "too long in the air");
  const float near = closest(machine);
  check(near > 2 * MarbleMachine::kRadius + 0.5f, "two marbles touch");
  again.build();
  check(same(machine, again), "the same machine");
  again.build();
  check(same(machine, again), "the same machine, built twice in the same object");
  look(machine);
  for (const char *style : {"workshop", "close_up"})
    for (const char *neon : {"false", "true"})
      for (const char *speed : {"1", "0.25", "4"})
        join(style, neon, speed);
  std::printf("ways of %d, %d and %d steps, %d, %d and %d of them in a row in the air, marbles %.1f apart at least: "
              "%d failure(s)\n",
              machine.length(Way::BARS), machine.length(Way::WHEEL), machine.length(Way::BOWL), flights[0], flights[1],
              flights[2], double(near), failures);
  return failures ? 1 : 0;
}
