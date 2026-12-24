// The levels of Megazillo's rescue (megazillo_effects/rescue_cave.h), played from their draws and looked at from
// outside: nobody ever stands inside the rock, in the air nor in the water, nobody falls for ever nor leaves the
// display, a job is given once, whoever holds the others back is let go, a bridge has water under it to the end, the
// ground changes nowhere else than where the level says so. In those that are shown (rescue_draws.h), all twenty get
// home in good time and every kind of job is seen. Then the effect (rescue.h): a frame drawn alone is the one of who
// has seen everything.
//     zs_rescue_cave_test choose
// chooses the levels again after a change of the rules, and writes the lines of kDraws.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/rescue.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/rescue_art.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/rescue_draws.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/tour.h"

using megazillo::RescueCave;
using megazillo::RescueEffect;
using namespace megazillo::rescue;

namespace {

using Cave = RescueCave;
using Task = Cave::Task;
constexpr int kTasks = 6;

int failures = 0;

void check(bool ok, const char *what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what);
  }
}

// ======================= the rules =======================

struct Played {
  std::string fault;       // the first one, empty when there is none
  bool seen[kTasks] = {};  // the jobs that somebody has done
  int events{0}, dug{0};   // at most at once
  int longest_wait{0};     // between one who gets home and the next, in steps
  int longest_fall{0};     // pixels
};

using Ground = std::vector<uint8_t>;  // a byte for each pixel

void take_ground(const Cave &cave, Ground &ground) {
  ground.resize(size_t(Cave::kWide) * Cave::kHigh);
  for (int y = 0; y < Cave::kHigh; y++)
    for (int x = 0; x < Cave::kWide; x++)
      ground[size_t(y * Cave::kWide + x)] = cave.solid(x, y);
}

// Plays a level to the end of its time. Every step, each gnome is compared with the ground around it. close: the ground
// itself is compared too, pixel by pixel.
Played play(Cave &cave, uint32_t draw, bool close) {
  Played played;
  cave.begin(draw);
  static Ground before, after;
  if (close)
    take_ground(cave, before);
  int home = 0, last_home = 0, afloat[Cave::kCrowd] = {}, last_x[Cave::kCrowd] = {}, last_y[Cave::kCrowd] = {};
  bool was_there[Cave::kCrowd] = {}, was_home[Cave::kCrowd] = {}, done[Cave::kMostJobs] = {};
  int given[Cave::kMostJobs];
  std::fill(std::begin(given), std::end(given), -1);
  while (cave.at() < Cave::kSlot && played.fault.empty()) {
    const int t = cave.at();
    cave.step();
    const auto expect = [&](bool ok, const char *what, int who) {
      if (!ok && played.fault.empty())
        played.fault = std::string(what) + ", " + std::to_string(who) + ", step " + std::to_string(t);
    };
    played.events = std::max(played.events, cave.event_count());
    played.dug = std::max(played.dug, cave.dug_count());
    if (cave.home() > home) {
      if (home)
        played.longest_wait = std::max(played.longest_wait, t - last_home);
      home = cave.home();
      last_home = t;
    }

    int homes = 0;
    for (int i = 0; i < cave.gnome_count(); i++) {
      const Cave::Gnome &gnome = cave.gnome(i);
      const int x = gnome.x, y = gnome.y;
      homes += gnome.home > 0;
      expect(x > 3 && x < Cave::kWide - 4 && y >= 0 && y < Cave::kHigh, "out of the display", i);
      if (was_there[i])
        expect(std::abs(x - last_x[i]) <= 3 && std::abs(y - last_y[i]) <= 4, "a leap", i);
      was_there[i] = true;
      last_x[i] = x;
      last_y[i] = y;
      expect(!was_home[i] || gnome.home, "out again", i);
      if (gnome.home) {
        expect(std::abs(x - cave.door_x()) < 2 && y == cave.door_y(), "home somewhere else", i);
        was_home[i] = true;
        continue;
      }
      // Somebody may dig under who has just gone by: it is on the ground again a moment later.
      afloat[i] = gnome.falls || cave.solid(x, y) ? 0 : afloat[i] + 1;
      expect(afloat[i] < 3, "in the air", i);
      expect(!cave.solid(x, y - 1), "inside the rock", i);
      played.longest_fall = std::max(played.longest_fall, int(gnome.fallen));
      for (int k = 0; k < cave.pool_count(); k++) {
        const Cave::Pool &pool = cave.pool(k);
        expect(x < pool.x || x >= pool.x + pool.w || y < pool.y || y >= pool.y + pool.h, "in the water", i);
      }
      if (gnome.job >= 0)
        expect(cave.job(gnome.job).who == i && !cave.job(gnome.job).done, "a job that is not its own", i);
    }
    expect(homes == cave.home() && (homes == Cave::kCrowd) == (cave.end() > 0), "over when all are home only", 0);

    for (int i = 0; i < cave.job_count(); i++) {
      const Cave::Job &job = cave.job(i);
      expect(given[i] < 0 || job.who == given[i], "a job given twice", i);
      expect(!done[i] || job.done, "a job done, then not", i);
      given[i] = job.who;
      done[i] = job.done > 0;
      played.seen[int(job.task)] |= done[i];
      if (job.task == Task::HOLD && job.who >= 0)
        expect(done[i] == (cave.job(job.with).done > 0), "it holds the others back for nothing", i);
    }
    for (int i = 0; i < cave.pool_count() && (cave.dug_count() || !t); i++) {
      const Cave::Pool &pool = cave.pool(i);
      for (int x = pool.x - 1; x <= pool.x + pool.w; x++)
        expect(cave.solid(x, pool.y + pool.h) && (x >= pool.x && x < pool.x + pool.w) != cave.solid(x, pool.y),
               "water that runs away", i);
    }
    if (!close || !(cave.dug_count() || t % 100 == 0))
      continue;
    take_ground(cave, after);
    for (int y = 0; y < Cave::kHigh; y++)
      for (int x = 0; x < Cave::kWide; x++) {
        const size_t at = size_t(y * Cave::kWide + x);
        if (before[at] == after[at])
          continue;
        bool told = false;
        for (int i = 0; i < cave.dug_count(); i++) {
          const Cave::Box &box = cave.dug(i);
          told |= x >= box.left && x <= box.right && y >= box.top && y <= box.bottom;
        }
        expect(told, "a hole that nobody dug", x);
        expect(cave.solid(x, y) == !cave.was_solid(x, y), "rock out of nothing", x);
      }
    std::swap(before, after);
  }
  return played;
}

bool same(const Cave &a, const Cave &b) {
  bool same = a.at() == b.at() && a.end() == b.end() && a.home() == b.home() && a.busy() == b.busy() &&
              a.gnome_count() == b.gnome_count() && a.event_count() == b.event_count() &&
              a.bomb_count() == b.bomb_count() && a.job_count() == b.job_count();
  for (int i = 0; same && i < a.gnome_count(); i++) {
    const Cave::Gnome &one = a.gnome(i), &other = b.gnome(i);
    same &= one.x == other.x && one.y == other.y && one.dir == other.dir && one.job == other.job &&
            one.falls == other.falls && one.home == other.home && one.walked == other.walked;
  }
  return same;
}

// Levels that nobody chose: what must hold in any of them.
void check_rules() {
  constexpr uint32_t kLevels = 2000;
  static Cave cave, again;
  int over = 0, events = 0, dug = 0, fall = 0, faults = 0, seen[kTasks] = {};
  for (uint32_t draw = 1; draw <= kLevels; draw++) {
    const Played played = play(cave, draw * 7 + 60000, draw % 25 == 0);
    if (!played.fault.empty() && faults++ < 10)
      std::printf("FAIL draw %u: %s\n", unsigned(draw * 7 + 60000), played.fault.c_str());
    over += cave.end() > 0;
    events = std::max(events, played.events);
    dug = std::max(dug, played.dug);
    fall = std::max(fall, played.longest_fall);
    for (int i = 0; i < kTasks; i++)
      seen[i] += played.seen[i];
  }
  failures += faults;
  check(over > int(kLevels) * 99 / 100, "nearly every level ends well, whatever the draw");
  check(events < 60 && dug < Cave::kMostDug, "room for all that happens");
  check(fall < 40, "a fall that is too long");
  bool every = true;
  for (const int count : seen)
    every &= count > int(kLevels) / 3;
  check(every, "every kind of job, often");

  bool alike = true;
  for (uint32_t draw = 1; draw <= 40; draw++) {  // whatever was played before in the same object
    again.begin(draw + 1000);
    for (int n = 0; n < 700; n++)
      again.step();
    again.begin(draw);
    static Cave other;
    other = Cave();
    other.begin(draw);
    for (int n = 0; n < Cave::kSlot; n++) {
      again.step();
      other.step();
      alike &= same(again, other);
    }
    Ground one, two;
    take_ground(again, one);
    take_ground(other, two);
    alike &= one == two;
  }
  check(alike, "the same level from the same draw");
  std::printf("%d levels, %d where all are home; at most %d events at once and a fall of %d pixels; %d bytes\n",
              int(kLevels), over, events, fall, int(sizeof(Cave)));
}

// ======================= the levels that are shown =======================

// Whether a level that was played is one to show.
bool shows(const Cave &cave, const Played &played) {
  return played.fault.empty() && cave.end() >= kFirstEnd && cave.end() <= kLastEnd &&
         played.longest_wait <= kLongestWait && played.seen[int(Task::BRIDGE)] && played.seen[int(Task::TUNNEL)] &&
         played.seen[int(Task::BOMB)] && played.seen[int(Task::HOLD)];
}

// The first draws that give levels to show, enough of them with a shaft and with a ramp, then mixed. No level is in two
// places.
int choose() {
  static Cave cave;
  uint32_t draw = 0;
  std::string lines;
  for (int place = 0; place < kPlacesDrawn; place++) {
    std::vector<uint32_t> taken;
    int shafts = 0, ramps = 0;
    while (int(taken.size()) < kEach && ++draw < 65536) {
      const Played played = play(cave, draw, false);
      if (!shows(cave, played))
        continue;
      const int left = kEach - int(taken.size()) - 1;  // to take after this one
      const bool shaft = played.seen[int(Task::SHAFT)], ramp = played.seen[int(Task::RAMP)];
      if (kWithShaft - shafts - shaft > left || kWithRamp - ramps - ramp > left)
        continue;
      shafts += shaft;
      ramps += ramp;
      taken.push_back(draw);
    }
    if (int(taken.size()) < kEach) {
      std::printf("Not enough levels are fit to be shown: change the rules, or what is asked of a level.\n");
      return 1;
    }
    const auto key = [](uint32_t one) { return megazillo::hash32(one, 3); };
    std::sort(taken.begin(), taken.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });
    lines += "    {";
    for (size_t i = 0; i < taken.size(); i++)
      lines += (i ? ", " : "") + std::to_string(taken[i]);
    lines += "},\n";
  }
  std::printf("The lines of kDraws, in projects/megazillo/esphome/components/megazillo_effects/rescue_draws.h:\n%s",
              lines.c_str());
  return 0;
}

void check_shown() {
  static Cave cave;
  int wrong = 0, missing = 0, first = Cave::kSlot, last = 0;
  std::set<uint32_t> draws;
  for (const auto &place : kDraws) {
    int shafts = 0, ramps = 0;
    for (const uint32_t draw : place) {
      const Played played = play(cave, draw, true);
      if (!shows(cave, played) && !wrong++)
        std::printf("draw %u: %s\n", unsigned(draw), played.fault.empty() ? "not one to show" : played.fault.c_str());
      draws.insert(draw);
      shafts += played.seen[int(Task::SHAFT)];
      ramps += played.seen[int(Task::RAMP)];
      first = std::min(first, cave.end());
      last = std::max(last, cave.end());
    }
    missing += shafts < kWithShaft || ramps < kWithRamp;
  }
  const int twice = kPlacesDrawn * kEach - int(draws.size());
  if (wrong || twice || missing) {
    failures++;
    std::printf("FAIL rescue_cave: choose the levels again. The rules or the list have changed: %d level(s) of kDraws\n"
                "are not fit to be shown, %d are there twice, in %d place(s) a shaft or a ramp is not seen enough.\n"
                "Run\n"
                "    build/native/zs_rescue_cave_test choose\n"
                "and put the lines that it writes in kDraws, in "
                "projects/megazillo/esphome/components/megazillo_effects/rescue_draws.h.\n",
                wrong, twice, missing);
  }
  std::printf("%d levels shown, all home between the steps %d and %d of %d\n", kPlacesDrawn * kEach, first, last,
              Cave::kSlot);
}

// The four places in turn, or only one, and in each of them the whole list before a level comes back.
void check_order() {
  bool turns = true, stays = true, all = true, another = true;
  for (uint32_t seed = 0; seed < 300; seed++)
    for (const uint32_t from : {0u, 1000u + seed}) {
      std::set<uint32_t> seen[kPlacesDrawn], alone;
      for (uint32_t i = 0; i < uint32_t(kPlacesDrawn * kEach); i++) {
        const Pick pick = level_of(seed * 7919, from + i, megazillo::kTour);
        const Pick next = level_of(seed * 7919, from + i + 1, megazillo::kTour);
        turns &= next.place == (pick.place + 1) % kPlacesDrawn;
        another &= next.draw != pick.draw;
        seen[pick.place].insert(pick.draw);
      }
      const int stay = int(seed % uint32_t(kPlacesDrawn));
      for (uint32_t i = 0; i < uint32_t(kEach); i++) {
        const Pick pick = level_of(seed * 7919, from + i, stay);
        stays &= pick.place == stay;
        another &= pick.draw != level_of(seed * 7919, from + i + 1, stay).draw;
        alone.insert(pick.draw);
      }
      all &= int(alone.size()) == kEach;
      for (const std::set<uint32_t> &levels : seen)
        all &= int(levels.size()) == kEach;
    }
  check(turns, "the four places in turn");
  check(stays, "always the place that the option names");
  check(another, "never the same level twice in a row");
  check(all, "the whole list before a level comes back");
}

// ======================= the effect =======================

// The frames of who has seen everything, and those of who comes at a step, with nothing replayed: for one frame here
// and there, and for a while at the seams between two levels, while the next picture is painted and once it is shown.
bool drawn_alone(const zilloscope::Params &params, uint32_t seed) {
  constexpr uint64_t kStep = 33;
  constexpr int kEnd = 2 * Cave::kSlot + 200;
  zilloscope::Canvas canvas(192, 64), late_canvas(192, 64);
  RescueEffect effect(params);
  zilloscope::Rng rng(seed);
  effect.start(canvas, rng);
  std::vector<RescueEffect> late;  // the one that came last, if it goes on
  zilloscope::Rng late_rng(seed);
  for (int n = 0; n < kEnd; n++) {
    effect.render(canvas, uint64_t(n) * kStep, uint32_t(kStep), rng);
    const bool seam = n % Cave::kSlot < 20 || n % Cave::kSlot > Cave::kSlot - 80;
    if (n % 101 == 0 || (seam && n % 17 == 0)) {
      late.clear();
      late.emplace_back(params);
      late_rng = zilloscope::Rng(seed);
      late.back().start(late_canvas, late_rng);
      std::fill(late_canvas.data(), late_canvas.data() + 192 * 64 * 3, uint8_t(77));
    } else if (!seam && n / 101 % 3) {
      continue;
    }
    late.back().render(late_canvas, uint64_t(n) * kStep, uint32_t(kStep), late_rng);
    if (std::memcmp(canvas.data(), late_canvas.data(), 192 * 64 * 3) != 0) {
      std::printf("seed %u: another frame at step %d\n", unsigned(seed), n);
      return false;
    }
  }
  return true;
}

}  // namespace

int main(int argc, char **argv) {
  if (argc > 1 && !std::strcmp(argv[1], "choose"))
    return choose();
  static_assert(kPlaceCount == kPlacesDrawn, "levels for every place");
  check_rules();
  check_shown();
  check_order();
  check(drawn_alone({}, 11) && drawn_alone({}, 12), "a frame drawn alone");
  check(drawn_alone({{"place", "ice"}, {"hud", "false"}}, 13), "a frame drawn alone, in one place");
  check(drawn_alone({{"place", "works"}, {"speed", "2.5"}}, 14), "a frame drawn alone, faster");
  std::printf("%d levels in %d places: %d failure(s)\n", kPlacesDrawn * kEach, kPlacesDrawn, failures);
  return failures ? 1 : 0;
}
