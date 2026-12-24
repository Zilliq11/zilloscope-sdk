// Megazillo's koi (megazillo_effects/koi.h), a pond of carps. A frame is the same alone as after all the others, in
// every style and every season, at any speed, after years, over a change of round and with the next round half painted (a
// mirror that joins late has only the time and the seed). A day goes on without a jump, the change of season included:
// the mist hides the whole pond when it happens. The lanterns are lit by night only. The carps come to their meal, by
// day and by night, and never leap. Every option counts.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/koi.h"

using megazillo::KoiEffect;
using megazillo::koi::kLanterns;
using megazillo::koi::kRound;
using megazillo::koi::kSeasonCount;
using megazillo::koi::kSeasons;
using megazillo::koi::Lantern;
using megazillo::koi::lanterns_of;
using megazillo::koi::Light;
using megazillo::koi::light_of;
using megazillo::koi::Place;
using megazillo::koi::School;
using megazillo::koi::Shoal;
using megazillo::koi::Style;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint32_t kSeed = 20261224;
constexpr uint64_t kStep = 33, kDay = 86400000, kYears = 3650 * kDay;
constexpr Style kStyles[] = {Style::CYCLING, Style::DAY, Style::NIGHT};
const char *const kStyleNames[] = {"cycling", "day", "night"};
const char *const kSeasonNames[] = {"spring", "summer", "autumn", "winter"};
using Frame = std::vector<uint8_t>;

int failures = 0, frames = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

std::string text(const Params &params) {
  std::string out;
  for (const auto &param : params)
    out += param.first + ": " + param.second + ", ";
  return out;
}

// An effect that starts, over a canvas full of something else.
struct Player {
  Canvas canvas{kWidth, kHeight};
  Rng rng;
  KoiEffect effect;
  explicit Player(const Params &params, uint32_t seed = kSeed, int before = 0x5A) : rng(seed), effect(params) {
    effect.start(canvas, rng);
    std::memset(canvas.data(), before, kBytes);
  }
  Frame at(uint64_t now) {
    effect.render(canvas, now, uint32_t(kStep), rng);
    frames++;
    return Frame(canvas.data(), canvas.data() + kBytes);
  }
};

Frame alone(const Params &params, uint64_t now, uint32_t seed = kSeed, int before = 0xA5) {
  return Player(params, seed, before).at(now);
}

// The mean change of a channel from a frame to another one.
double change(const Frame &a, const Frame &b) {
  uint64_t sum = 0;
  for (size_t i = 0; i < kBytes; i++)
    sum += uint64_t(std::abs(int(a[i]) - int(b[i])));
  return double(sum) / kBytes;
}

// ======================= the time and the seed alone =======================

// Plays steps [from, to), `by` steps at a time, and compares some of its frames with the same ones drawn alone.
void compare(Player &player, const Params &params, uint64_t start, int from, int to, int by, int every) {
  int turn = 0;
  for (int step = from; step < to; step += by) {
    const uint64_t now = start + uint64_t(step) * kStep;
    const Frame played = player.at(now);
    if (turn++ % every == 0)
      check(played == alone(params, now),
            text(params) + "step " + std::to_string(step) + " from " + std::to_string(start) + ": not the frame alone");
  }
}

void stateless() {
  for (int style = 0; style < 3; style++) {
    const int slot = KoiEffect::slot_of(kStyles[style]);
    const uint64_t slot_ms = uint64_t(slot) * kStep;
    for (int season = -1; season < kSeasonCount; season++) {
      Params params{{"style", kStyleNames[style]}};
      if (season >= 0)
        params["season"] = kSeasonNames[season];
      Player player(params);
      // A whole round, by leaps, then the next one's painting and the change, step after step
      compare(player, params, 0, 0, slot, 61, 2);
      const int paints = style == 0 ? 1990 : 770;
      compare(player, params, slot_ms, paints, paints + 60, 1, 7);
      compare(player, params, slot_ms, paints + 60, slot - 30, 13, 5);
      compare(player, params, slot_ms, slot - 30, slot + 20, 1, 9);
      // Later, and back: a display that starts again
      for (const uint64_t start : {kDay / slot_ms * slot_ms, 24 * kDay / slot_ms * slot_ms, kYears / slot_ms * slot_ms})
        compare(player, params, start, slot - 8, slot + 8, 1, 5);
      compare(player, params, 0, 300, 304, 1, 3);
    }
    for (const char *speed : {"0.4", "1.7", "3"}) {
      const Params params{{"style", kStyleNames[style]}, {"speed", speed}};
      Player player(params);
      compare(player, params, 0, 0, 2 * slot, 97, 3);
      compare(player, params, kYears, 0, 60, 1, 19);
    }
  }
}

// ======================= a day =======================

// The means of a frame and of its blocks of 32 x 32 pixels.
struct Means {
  double all[3]{}, block[2][6][3]{};
  explicit Means(const Frame &frame) {
    for (int y = 0; y < kHeight; y++)
      for (int x = 0; x < kWidth; x++)
        for (int c = 0; c < 3; c++) {
          const int value = frame[size_t(y * kWidth + x) * 3 + size_t(c)];
          all[c] += value / double(kWidth * kHeight);
          block[y / 32][x / 32][c] += value / 1024.0;
        }
  }
};

// Three days, step after step: the change of a pixel, that of the light of the whole pond, that of a part of it.
void smooth_day() {
  const int slot = KoiEffect::slot_of(Style::CYCLING);
  double most = 0, light = 0, part = 0;
  int most_at = 0, light_at = 0, part_at = 0;
  Player player({{"hud", "false"}});  // a title is not the light of the pond
  Frame before = player.at(0);
  Means means(before);
  for (int step = 1; step < 3 * slot; step++) {
    Frame now = player.at(uint64_t(step) * kStep);
    const Means next(now);
    const double moved = change(before, now);
    if (moved > most)
      most = moved, most_at = step;
    if (step % slot == 0)
      check(moved < 1, "cycling: the change of season is seen: " + std::to_string(moved));
    for (int c = 0; c < 3; c++) {
      const double all = std::fabs(next.all[c] - means.all[c]);
      if (all > light)
        light = all, light_at = step;
      for (int j = 0; j < 2; j++)
        for (int i = 0; i < 6; i++)
          if (const double block = std::fabs(next.block[j][i][c] - means.block[j][i][c]); block > part)
            part = block, part_at = step;
    }
    before = std::move(now);
    means = next;
  }
  std::printf("a day, from a step to the next: %.2f of a channel at most (step %d), its light %.2f (step %d), a part of "
              "it %.2f (step %d)\n", most, most_at, light, light_at, part, part_at);
  check(most < 9, "cycling: a frame that is not the next one");
  check(light < 3, "cycling: the light jumps");
  check(part < 9, "cycling: something comes at once");

  // The mist hides everything when the season changes: whichever they are, the same picture
  for (const uint64_t days : {uint64_t(0), uint64_t(1), kYears / (uint64_t(slot) * kStep)}) {
    const uint64_t midnight = days * uint64_t(slot) * kStep;
    const Frame summer = alone({{"season", "summer"}}, midnight);
    for (const char *season : kSeasonNames)
      check(alone({{"season", season}}, midnight) == summer, std::string("the pond is seen through the mist in ") + season);
    check(alone({{"season", "summer"}}, midnight + 700 * kStep) != alone({{"season", "winter"}}, midnight + 700 * kStep),
          "summer and winter are the same by day");
  }
  check(light_of(Style::CYCLING, 0).mist == 1, "no whole mist at midnight");
  check(light_of(Style::CYCLING, 1000).mist == 0 && light_of(Style::CYCLING, 1900).mist == 0, "mist out of its hours");
}

// The lanterns: by night only, all of them then.
void lanterns() {
  Lantern lit[kLanterns];
  for (uint32_t number = 0; number < 40; number++) {
    for (int step = 0; step < KoiEffect::slot_of(Style::CYCLING); step++) {
      const float t = float(step);
      const Light light = light_of(Style::CYCLING, t);
      const int count = lanterns_of(Style::CYCLING, kSeed, number, t, lit);
      int burning = 0;
      for (int i = 0; i < count; i++)
        burning += lit[i].lit > 0;
      const std::string when = "day " + std::to_string(number) + " step " + std::to_string(step);
      check(burning == 0 || light.day < 0.4f, when + ": a lantern is lit by day");  // from the dusk to the dawn
      check(count == 0 || light.day < 1, when + ": a lantern at noon");
      check(burning == kLanterns || step < 1570 || step > 2270, when + ": a lantern is out by night");
      if (step < kRound) {
        check(lanterns_of(Style::DAY, kSeed, number, t, lit) == 0, when + ": a lantern in the style day");
        check(lanterns_of(Style::NIGHT, kSeed, number, t, lit) == kLanterns && lit[0].lit == 1 && lit[2].lit == 1,
              when + ": not all the lanterns in the style night");
      }
    }
  }
}

// ======================= the carps =======================

void meals() {
  int away = 0, seen = 0;
  float fastest = 0;
  for (const Style style : kStyles) {
    const School &school = KoiEffect::school_of(style);
    const bool day = style == Style::CYCLING;
    std::vector<Shoal> shoals(1);  // too large for a stack
    Shoal &shoal = shoals[0];
    for (uint32_t number = 0; number < 30; number++) {
      shoal.begin(school, kSeed, number, day, kSeasons[number % kSeasonCount]);
      check(shoal.count() == school.count, "a carp is missing");
      const std::string where = std::string(kStyleNames[int(style)]) + " round " + std::to_string(number);
      for (int carp = 0; carp < shoal.count(); carp++) {
        Place before = shoal.nose(carp, 0);
        for (int step = 1; step < KoiEffect::slot_of(style); step++) {
          const Place now = shoal.nose(carp, float(step)), plate = shoal.meal(float(step));
          const float dx = now.x - before.x, dy = now.y - before.y;
          fastest = std::max(fastest, std::sqrt(dx * dx + dy * dy));
          before = now;
          const int at = step % kRound;
          const bool near = std::fabs(now.x - plate.x) <= 2.1f * school.ring + 0.1f &&
                            std::fabs(now.y - plate.y) <= 1.2f * school.ring + 0.1f;
          if (at >= 770 && at <= 960)  // around the crumbs, in both rounds of a day
            check(near && shoal.at_meal(float(step)) == 1, where + ": carp " + std::to_string(carp) + " not at its meal");
          if (at == 300)
            away += !near, seen++;
        }
      }
    }
  }
  std::printf("carps: %.2f pixels a step at most, %d of %d away from the place of the meal before it\n", double(fastest), away,
              seen);
  check(fastest < 2.5f, "a carp leaps");
  check(away * 2 > seen, "the carps are always at their meal");

  // The crumbs are there, by day, for them to eat
  const Frame meal = alone({{"style", "day"}, {"season", "winter"}}, 700 * kStep);
  int crumbs = 0;
  for (size_t i = 0; i < kBytes; i += 3)
    crumbs += meal[i] == 214 && meal[i + 1] == 150 && meal[i + 2] == 80;
  check(crumbs >= 5, "no crumbs: " + std::to_string(crumbs));
}

// ======================= the options =======================

void options() {
  const uint64_t noon = 700 * kStep, shower = 400 * kStep, name = 20 * kStep;
  check(alone({}, noon) == alone({{"style", "cycling"}, {"season", "tour"}, {"rain", "true"}, {"hud", "true"}}, noon),
        "not the default options");
  check(alone({}, noon) == alone({{"speed", "1"}}, noon), "not the default speed");
  check(alone({}, noon) != alone({}, noon, kSeed + 1), "the seed counts for nothing");
  std::vector<Frame> all;
  for (const char *style : kStyleNames)
    for (const char *season : kSeasonNames)
      all.push_back(alone({{"style", style}, {"season", season}}, noon + 1000 * kStep * (style == kStyleNames[0])));
  for (size_t i = 0; i < all.size(); i++)
    for (size_t j = 0; j < i; j++)
      check(change(all[i], all[j]) > 2, "two styles or seasons look the same");
  for (const char *style : kStyleNames)
    for (const char *season : kSeasonNames) {
      const bool rains = std::strcmp(season, "summer") == 0;
      check((alone({{"style", style}, {"season", season}}, shower) !=
             alone({{"style", style}, {"season", season}, {"rain", "false"}}, shower)) == rains,
            std::string("rain in ") + season);
    }
  for (const char *style : {"day", "night"})
    check(alone({{"style", style}}, name) != alone({{"style", style}, {"hud", "false"}}, name), "hud: no name");
  check(alone({}, 70 * kStep) != alone({{"hud", "false"}}, 70 * kStep), "hud: no name in the mist");
  check(alone({}, noon) == alone({{"hud", "false"}}, noon), "hud: something else than the name");
  // The tour: every season, one a round
  for (const char *style : kStyleNames) {
    const uint64_t slot_ms = uint64_t(KoiEffect::slot_of(style == kStyleNames[0] ? Style::CYCLING : Style::DAY)) * kStep;
    int found[kSeasonCount] = {};
    for (uint64_t round = 0; round < uint64_t(kSeasonCount); round++)
      for (int season = 0; season < kSeasonCount; season++)
        found[season] += alone({{"style", style}}, round * slot_ms + noon) ==
                         alone({{"style", style}, {"season", kSeasonNames[season]}}, round * slot_ms + noon);
    for (const int times : found)
      check(times == 1, std::string("the tour does not take every season once, in the style ") + style);
  }
}

}  // namespace

int main() {
  stateless();
  smooth_day();
  lanterns();
  meals();
  options();
  if (failures) {
    std::printf("koi pond: %d failures\n", failures);
    return 1;
  }
  std::printf("koi pond: %d frames, the same alone as played, days without a jump, meals by day and by night\n", frames);
  return 0;
}
