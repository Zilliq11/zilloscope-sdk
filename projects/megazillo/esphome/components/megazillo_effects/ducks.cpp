#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "ducks.h"

#include <algorithm>
#include <initializer_list>
#include <string>

namespace megazillo {

using namespace zilloscope;

namespace {

// The place of an option's value in a list, `otherwise` when it is not one of them.
int choice(const Params &params, const char *option, std::initializer_list<const char *> values, int otherwise) {
  const std::string wanted = param_text(params, option, "");
  int index = 0;
  for (const char *value : values) {
    if (wanted == value)
      return index;
    index++;
  }
  return otherwise;
}

ducks::Options options_of(const Params &params) {
  using ducks::Options;
  Options options;
  options.ducks = std::clamp(int(param_int(params, "ducks", options.ducks)), 2, ducks::kMostDucks);
  options.plumage = choice(params, "plumage", {"yellow", "white", "mallard", "pink", "blue"}, Options::kMixed);
  options.costume = choice(params, "costume",
                           {"party", "crown", "top_hat", "pirate", "cap", "propeller", "viking", "santa", "bow", "shades",
                            "none"},
                           Options::kRandom);
  options.time = ducks::Time(choice(params, "time", {"cycling", "day", "sunset", "night"}, 0));
  static constexpr const char *kWords[3] = {"QUACK", "COIN", nullptr};
  options.word = kWords[choice(params, "quack", {"quack", "coin", "none"}, 0)];
  options.gags = param_bool(params, "gags", options.gags);
  options.bubbles = std::clamp(int(param_int(params, "bubbles", options.bubbles)), 0, 30);
  return options;
}

std::unique_ptr<ducks::Scene> scene_of(const Params &params) {
  const ducks::Options options = options_of(params);
  switch (choice(params, "style", {"pond", "bath", "dance", "squadron", "popart"}, 0)) {
    case 1:
      return std::make_unique<ducks::Bath>(options);
    case 2:
      return std::make_unique<ducks::Dance>(options);
    case 3:
      return std::make_unique<ducks::Squadron>(options);
    case 4:
      return std::make_unique<ducks::PopArt>(options);
    default:
      return std::make_unique<ducks::Pond>(options);
  }
}

}  // namespace

DucksEffect::DucksEffect(const Params &params) : pace_(params), scene_(scene_of(params)) {}

void DucksEffect::start(Canvas &, Rng &rng) { scene_->start(rng.next()); }

void DucksEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  Pen pen(canvas.data());
  scene_->draw(pen, pace_.at(elapsed_ms));
}

void register_ducks(Registry &registry) { registry.effects().add<DucksEffect>("ducks"); }

}  // namespace megazillo
