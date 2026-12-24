#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "storm.h"

#include "../zilloscope/types.h"
#include "cycles.h"
#include "pen.h"
#include "storm_art.h"
#include "storm_sea.h"
#include "storm_street.h"
#include "storm_window.h"
#include "tour.h"

namespace megazillo {

using namespace zilloscope;
using storm::kRound;
using storm::Place;

namespace {

constexpr int kFade = 12;  // steps, from black and back to it

std::unique_ptr<Place> make_place(int place, bool cat) {
  if (place == 0)
    return std::make_unique<storm::Window>(cat);
  if (place == 1)
    return std::make_unique<storm::Street>();
  return std::make_unique<storm::Sea>();
}

}  // namespace

StormEffect::StormEffect(const Params &params)
    : stay_(place_of(params, "place", {"window", "street", "sea"})), pace_(params) {
  const bool cat = param_bool(params, "cat", true);
  for (int i = 0; i < (stay_ == kTour ? kPlaces : 2); i++)
    places_[i] = make_place(stay_ == kTour ? i : stay_, cat);
}

void StormEffect::start(Canvas &, Rng &rng) { seed_ = rng.next(); }

StormEffect::Bill StormEffect::bill_of(uint32_t seed, uint32_t number, int place) {
  // In the tour the mood moves on by one more each time a place comes back, so that it does not keep the same.
  const uint32_t moods = seed % storm::kMoodCount + number % storm::kMoodCount;
  if (place != kTour)
    return {place, int(moods % storm::kMoodCount)};
  return {int((hash32(seed, 4) % kPlaces + number % kPlaces) % kPlaces),
          int((moods + number / kPlaces) % storm::kMoodCount)};
}

// Paints a round as far as it should be, this many steps after its painting began.
Place &StormEffect::paint_(uint32_t number, int steps) {
  const Bill bill = bill_of(seed_, number, stay_);
  Place &place = *places_[stay_ == kTour ? bill.place : int(number & 1)];
  place.paint({seed_, number, bill.mood}, steps);
  return place;
}

void StormEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) / kStepMs;
  const uint32_t number = uint32_t(step / kRound);
  const int at = int(step % kRound);
  Place &now = paint_(number, Place::kPaintSteps);
  if (at >= kRound - Place::kPaintSteps)  // the next one, ahead
    paint_(number + 1, at - (kRound - Place::kPaintSteps) + 1);

  Pen pen(canvas.data());
  if (at == 0) {  // black: a display that starts has its first round to paint then
    pen.rect(0, 0, Pen::kWidth, Pen::kHeight, Rgb(0, 0, 0));
    return;
  }
  now.draw(pen, at);
  const int dark = at < kFade ? kFade - at : at > kRound - kFade ? at - (kRound - kFade) : 0;
  if (dark)
    pen.veil(0, 0, Pen::kWidth, Pen::kHeight, Rgb(0, 0, 0), dark * 256 / kFade);
}

void register_storm(Registry &registry) { registry.effects().add<StormEffect>("storm"); }

}  // namespace megazillo
