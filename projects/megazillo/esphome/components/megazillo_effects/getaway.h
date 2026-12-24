#pragma once
#include <cstdint>
#include <memory>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

namespace getaway {
class Chase;
class Picture;
class Plan;
}  // namespace getaway

// A city seen from the sky, whose buildings lean as the eye goes by. Somebody takes a car, the alarm goes, the stars go
// up: police behind, a helicopter, a road block to leap over, then the paint shop, and out again in another colour.
// Nobody is hurt. A new job every 50 s, in another district. A job and what is played in it: getaway_chase.h; its city:
// getaway_city.h; a frame: getaway_picture.h, getaway_scenery.h (the city), getaway_garage.h (the vehicles); the
// drawings, the colours and the words: getaway_art.h.
// Options: time (day, the default, night, or cycling: a whole day in two jobs); zoom_level (0.5, more city and more
// cars, to 1.5; 1 by default; or dynamic: the faster the car, the higher the eye); district (tour, each in turn, the
// default, or the one to stay in); hud (the stars, the money and the pager, on by default); speed.
class GetawayEffect : public zilloscope::Effect {
 public:
  explicit GetawayEffect(const zilloscope::Params &params);
  ~GetawayEffect() override;
  const char *type() const override { return "getaway"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // The job that is shown, as far as it has been played; the test reads them too.
  const getaway::Chase &chase() const { return *chase_; }
  int district_of(uint32_t number) const;
  size_t bytes() const;  // what it takes of the memory

 private:
  enum class Time : uint8_t { DAY, NIGHT, CYCLING };

  void play_(uint64_t step);
  float dark_at_(uint64_t step) const;

  Time time_;
  int stay_;  // the district, kTour for each in turn
  float zoom_;  // 0: follows the speed of the car
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  int first_{0};  // the district of the first job

  // The plan of the job that is shown, and the next one, made ready during the end of this one.
  struct Stage {
    std::unique_ptr<getaway::Plan> plan;
    uint32_t number{0};
    bool begun{false};
  } stages_[2];
  int shown_{0};
  int64_t played_{-1};  // the last step that was asked for
  std::unique_ptr<getaway::Chase> chase_;
  std::unique_ptr<getaway::Picture> picture_;
};

// Adds the "getaway" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_getaway(zilloscope::Registry &registry);

}  // namespace megazillo
