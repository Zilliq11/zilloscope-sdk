// The levels of Megazillo's platform game (megazillo_effects/plumber.h), planned from a seed and a number: over
// thousands of them, the hero never walks on a hole nor through a block, a pipe or a stone, no foe walks where it
// could not, the gifts reach him, and every level is won before its time.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "../projects/megazillo/esphome/components/megazillo_effects/plumber.h"

using megazillo::PlumberLevel;
using Move = PlumberLevel::Move;

namespace {

int failures = 0;

constexpr float kT = PlumberLevel::kTile;

// What is wrong with a level, the first fault found; empty when none.
std::string fault(const PlumberLevel &level) {
  const auto text = [](const char *what, float t) { return std::string(what) + " at " + std::to_string(t) + " s"; };
  if (!(level.done < 45.5f))
    return text("won too late,", level.done);
  for (float t = 2; t < level.done; t += 0.033f) {
    const PlumberLevel::Place p = level.at(t);
    if (!std::isfinite(p.x) || !std::isfinite(p.y))
      return text("no place", t);
    if (p.y < 0.5f) {
      const bool carried = level.bridge.on || p.move == Move::RIDE ||
                           std::any_of(level.rafts.begin(), level.rafts.end(), [&](const PlumberLevel::Raft &r) {
                             return std::fabs(p.x - r.x - r.speed * (t - r.t)) < kT * 1.3f;
                           });
      for (const PlumberLevel::Pit &pit : level.pits)
        if (!carried && p.x > pit.x0 + 2 && p.x < pit.x1 - 2)
          return text("over a hole", t);
      for (const PlumberLevel::Stone &s : level.stones)
        if (p.x > s.x + 3 && p.x < s.x + float(s.tiles) * kT - 3)
          return text("in a stone", t);
    }
    const float head = p.y + (level.tall(t) ? 27.0f : 20.0f);
    for (const PlumberLevel::Block &b : level.blocks)
      if (!(b.breaks && t >= b.hit) && std::fabs(p.x - b.x) < kT / 2 && p.y < b.y + kT - 3 && head > b.y + 3)
        return text("in a block", t);
    for (const PlumberLevel::Pipe &pipe : level.pipes)
      if (std::fabs(p.x - pipe.x) < kT && p.y < pipe.h - 3)
        return text("in a pipe", t);
  }
  for (const PlumberLevel::Foe &f : level.foes) {
    if (f.kind == PlumberLevel::Kind::BULLET)
      continue;
    for (float before = 0; before < 1.6f; before += 0.1f) {
      const float x = f.x + f.speed * before;
      for (const PlumberLevel::Pit &pit : level.pits)
        if (x > pit.x0 && x < pit.x1)
          return text("a foe over a hole", f.t);
      for (const PlumberLevel::Stone &s : level.stones)
        if (x > s.x && x < s.x + float(s.tiles) * kT)
          return text("a foe in a stone", f.t);
      for (const PlumberLevel::Pipe &pipe : level.pipes)
        if (std::fabs(x - pipe.x) < kT)
          return text("a foe in a pipe", f.t);
    }
  }
  if (level.items.size() != 2)
    return "not two gifts";
  for (const PlumberLevel::Item &i : level.items) {
    const float way = i.taken - i.born, fall = way - 0.8f * kT / i.speed;
    if (way < 0.3f || way > 1.6f || std::fabs(i.x + i.speed * way - level.at(i.taken).x) > 5 ||
        std::fabs(i.y - 0.5f * PlumberLevel::kGravity * fall * fall) > 3)
      return text("a gift that misses him", i.taken);
  }
  return "";
}

}  // namespace

int main() {
  constexpr uint32_t kLevels = 4000;
  PlumberLevel level, again;
  float first = 1e9f, last = 0;
  for (uint32_t i = 0; i < kLevels; i++) {
    level.plan(i * 7919 + 1, i % 16);
    first = std::min(first, level.done);
    last = std::max(last, level.done);
    const std::string wrong = fault(level);
    if (!wrong.empty() && failures++ < 10)
      std::printf("FAIL seed %u level %u: %s\n", unsigned(i * 7919 + 1), unsigned(i % 16), wrong.c_str());
  }
  for (int world = 0; world < 4; world++)  // one world for good, but not one level
    for (uint32_t i = 0; i < 250; i++) {
      level.plan(i * 7919 + 1, i % 16, world);
      const std::string wrong = int(level.world) == world ? fault(level) : "not the world to stay in";
      if (!wrong.empty() && failures++ < 10)
        std::printf("FAIL seed %u level %u, world %d: %s\n", unsigned(i * 7919 + 1), unsigned(i % 16), world, wrong.c_str());
    }
  // A plan depends on nothing but the seed and the number, whatever was planned before in the same object.
  level.plan(5, 2);
  again.plan(5, 2);
  if (level.done != again.done || level.segments.size() != again.segments.size() || level.end_x != again.end_x) {
    failures++;
    std::printf("FAIL the same level planned twice differs\n");
  }
  std::printf("%u levels, won between %.1f and %.1f s: %d failure(s)\n", unsigned(kLevels), double(first), double(last),
              failures);
  return failures ? 1 : 0;
}
