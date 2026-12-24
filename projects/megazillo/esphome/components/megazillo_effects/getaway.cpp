#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "getaway.h"

#include <algorithm>
#include <string>

#include "getaway_chase.h"
#include "getaway_picture.h"
#include "tour.h"

namespace megazillo {

using namespace zilloscope;
using namespace getaway;

namespace {

constexpr uint64_t kStepMs = zilloscope::kStepMs;
constexpr int kAhead = 300;  // steps over which the next job is made ready, a piece a step: it has about 150 of them

}  // namespace

GetawayEffect::GetawayEffect(const Params &params)
    : stay_(kTour), pace_(params), chase_(std::make_unique<Chase>()),
      picture_(std::make_unique<Picture>(param_bool(params, "hud", true))) {
  const std::string time = param_text(params, "time", "day"), district = param_text(params, "district", "tour");
  time_ = time == "night" ? Time::NIGHT : time == "cycling" ? Time::CYCLING : Time::DAY;
  zoom_ = param_text(params, "zoom_level") == "dynamic" ? 0
                                                        : std::clamp(param_float(params, "zoom_level", 1), 0.5f, 1.5f);
  for (int i = 0; i < kDistrictCount; i++)
    if (district == kDistricts[i].key)
      stay_ = i;
  for (Stage &stage : stages_)
    stage.plan = std::make_unique<Plan>();
}

GetawayEffect::~GetawayEffect() = default;

void GetawayEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  first_ = int(rng.below(uint32_t(kDistrictCount)));
  shown_ = 0;
  played_ = -1;
  for (Stage &stage : stages_)
    stage.begun = false;
}

int GetawayEffect::district_of(uint32_t number) const {
  return stay_ == kTour ? int((uint32_t(first_) + number) % uint32_t(kDistrictCount)) : stay_;
}

size_t GetawayEffect::bytes() const {
  return sizeof(*this) + 2 * sizeof(Plan) + sizeof(Chase) + chase_->bytes() + picture_->bytes();
}

// The job of this step, as far as it has gone: one step more, or from its beginning for a mirror that joins. Then a
// piece of the next one.
void GetawayEffect::play_(uint64_t step) {
  const uint32_t number = uint32_t(step / kJob);
  const int at = int(step % kJob);
  const auto begin = [this](Stage &stage, uint32_t of) {
    stage.begun = true;
    stage.number = of;
    stage.plan->begin(seed_, of, district_of(of));
  };
  const auto has = [](const Stage &stage, uint32_t of) { return stage.begun && stage.number == of; };

  bool again = played_ < 0 || uint64_t(played_) > step;
  if (!has(stages_[shown_], number) || played_ < 0) {
    if (has(stages_[shown_ ^ 1], number))
      shown_ ^= 1;
    else
      begin(stages_[shown_], number);
    while (stages_[shown_].plan->work()) {
    }
    again = true;
  }
  if (again)
    chase_->begin(*stages_[shown_].plan, zoom_);
  while (chase_->at() <= at)
    chase_->step();

  const int64_t gone = again ? 1 : int64_t(step) - played_;
  played_ = int64_t(step);
  if (at < kJob - kAhead)
    return;
  Stage &next = stages_[shown_ ^ 1];
  if (!has(next, number + 1))
    begin(next, number + 1);
  for (int64_t i = 0; i < gone && next.plan->work(); i++) {
  }
}

// From 0, the day, to 1, the night. In the cycle, two jobs make a whole day: the sun sets at the end of the first one,
// and rises at the end of the second.
float GetawayEffect::dark_at_(uint64_t step) const {
  constexpr int kTurn = 420;
  if (time_ != Time::CYCLING)
    return time_ == Time::NIGHT ? 1 : 0;
  const int at = int(step % (2 * kJob)), into = at % kJob - (kJob - kTurn);
  const float turned = into <= 0 ? 0 : fx::smoothstep(float(into) / kTurn);
  return at < kJob ? turned : 1 - turned;
}

void GetawayEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) / kStepMs;
  play_(step);
  picture_->draw(canvas.data(), *chase_, dark_at_(step));
}

void register_getaway(Registry &registry) { registry.effects().add<GetawayEffect>("getaway"); }

}  // namespace megazillo
