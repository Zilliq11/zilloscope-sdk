#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "orrery.h"

#include <algorithm>
#include <iterator>
#include <string>

#include "orrery_journey.h"
#include "orrery_low.h"
#include "pen.h"
#include "tour.h"

namespace megazillo {

using namespace zilloscope;
using namespace orrery;

namespace {

constexpr int kWork = 84;  // on the maps of the journey, a step: those of the first zoom are ready when it needs them

// The body that the option names, for the style; kTour when it names none that this style has.
int body_of(const Params &params, bool low) {
  const std::string wanted = param_text(params, "planet", "tour");
  for (int body = 0; body < kBodyCount; body++)
    if (wanted == orrery::kBodies[body].key)
      return low ? (std::find(std::begin(kWorlds), std::end(kWorlds), Body(body)) != std::end(kWorlds) ? body : kTour)
                 : (body < Journey::kStops ? body : kTour);
  return kTour;
}

}  // namespace

OrreryEffect::OrreryEffect(const Params &params) : pace_(params) {
  const bool low = param_text(params, "style", "journey") == "orbit", hud = param_bool(params, "hud", true);
  if (low)
    low_ = std::make_unique<LowOrbit>(body_of(params, true), hud);
  else
    journey_ = std::make_unique<Journey>(body_of(params, false), hud);
}

OrreryEffect::~OrreryEffect() = default;

void OrreryEffect::start(Canvas &, Rng &rng) {
  if (low_)
    low_->start(rng);
  else
    journey_->start(rng);
}

void OrreryEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now = pace_.at(elapsed_ms);
  Pen pen(canvas.data());
  if (low_)
    low_->draw(pen, now);
  else
    journey_->draw(pen, now, pace_.thousandths() > 1000 ? 2 * kWork : kWork);
}

void register_orrery(Registry &registry) { registry.effects().add<OrreryEffect>("orrery"); }

}  // namespace megazillo
