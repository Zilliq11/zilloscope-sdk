#include "flights_mode.h"

#include "../zilloscope/hash.h"
#include "../zilloscope/value_format.h"
#include "../zilloscope/wall_time.h"
#include "../zilloscope_gfx/angle.h"

namespace zilloscope {

namespace flights {

std::string display_name(const Aircraft &aircraft) {
  if (!aircraft.callsign.empty())
    return aircraft.callsign;
  if (!aircraft.registration.empty())
    return aircraft.registration;
  return upper_text(aircraft.hex);
}

AltitudeBand altitude_band(const Aircraft &aircraft) {
  if (aircraft.emergency)
    return AltitudeBand::EMERGENCY;
  if (aircraft.ground)
    return AltitudeBand::GROUND;
  if (aircraft.altitude_ft == kNoAltitude)
    return AltitudeBand::UNKNOWN;
  if (aircraft.altitude_ft < 3000)
    return AltitudeBand::LOW;
  if (aircraft.altitude_ft < 10000)
    return AltitudeBand::MIDDLE;
  if (aircraft.altitude_ft < 25000)
    return AltitudeBand::HIGH;
  return AltitudeBand::CRUISE;
}

size_t airline_band(const std::string &airline, size_t count) { return mix32(fnv1a(airline)) % count; }

bool light_aircraft(const Aircraft &aircraft) { return aircraft.category == "A1" || aircraft.category == "B1"; }

}  // namespace flights

namespace {

// The rotation's options for the cards: the mode's dwell and transition, none when it would last the whole dwell.
Params rotation_params(uint32_t dwell_ms, uint32_t transition_ms, Transition transition) {
  return {{"dwell_ms", std::to_string(dwell_ms)}, {"transition", transition_name(transition)},
          {"transition_ms", std::to_string(transition_ms)}};
}

uint32_t dwell_of(const Params &params) {
  const uint32_t dwell_ms = uint32_t(param_int(params, "dwell_ms", 6000));
  return dwell_ms == 0 ? 1 : dwell_ms;
}

uint32_t transition_ms_of(const Params &params) {
  const uint32_t transition_ms = uint32_t(param_int(params, "transition_ms", 400));
  return transition_ms >= dwell_of(params) ? 0 : transition_ms;
}

Transition transition_of(const Params &params) {
  Transition transition = Transition::SLIDE_UP;
  transition_from_name(param_text(params, "transition", "slide_up"), transition);
  return transition;
}

}  // namespace

FlightsMode::FlightsMode(std::unique_ptr<FlightsView> view, const Params &params)
    : view_(std::move(view)),
      entity_(param_text(params, "entity")),
      max_cards_(size_t(param_int(params, "cards", 3))),
      dwell_ms_(dwell_of(params)),
      transition_ms_(transition_ms_of(params)),
      transition_(transition_of(params)),
      blend_ms_(uint32_t(param_int(params, "blend_ms", 1000))),
      rotation_(rotation_params(dwell_ms_, transition_ms_, transition_),
                std::vector<std::string>(max_cards_, std::string())) {}

std::vector<InputSpec> FlightsMode::inputs() const { return {{key_, entity_, "contract"}}; }

const FlightsMode::Parsed &FlightsMode::parse_(Parsed &slot, const std::string &text) {
  if (slot.text != text) {
    slot.text = text;
    slot.ok = flights::parse(text, slot.reading);
  }
  return slot;
}

const FlightsSky &FlightsMode::sky(uint64_t now_ms, const WallClock &clock, const Inputs &inputs) {
  const std::string &key = key_;
  FlightsSky &sky = sky_;
  sky.state = FlightsState::WAITING;
  sky.radius_km = 0;
  sky.epoch_ms = step_epoch_ms(now_ms, clock);
  sky.reading_ms = 0;
  sky.age_ms = -1;
  sky.resume_minute = -1;
  sky.planes.clear();
  sky.tracked = -1;
  sky.cards.clear();
  sky.card = sky.previous_card = -1;
  sky.card_elapsed_ms = 0;
  sky.card_shown_ms = 0;
  sky.card_since_ms = 0;
  sky.dwell_ms = dwell_ms_;
  sky.transition_ms = transition_ms_;
  sky.transition = transition_;
  sky.clock = clock;

  const std::string *text = inputs.usable(key);
  if (text == nullptr || sky.epoch_ms < 0)
    return sky;
  const Parsed &current = parse_(current_, *text);
  if (!current.ok)
    return sky;
  const flights::Reading &reading = current.reading;
  sky.radius_km = reading.radius_km;
  sky.reading_ms = reading.time_ms;
  sky.age_ms = sky.epoch_ms - reading.time_ms;
  if (sky.age_ms > flights::kStaleMs) {
    sky.state = FlightsState::STALE;
    return sky;
  }
  switch (reading.state) {
    case flights::SourceState::OK:
      sky.state = FlightsState::OK;
      break;
    case flights::SourceState::ERROR:
      sky.state = FlightsState::ERROR;
      break;
    case flights::SourceState::LIMIT:
      sky.state = FlightsState::LIMIT;
      if (reading.resume_ms >= 0) {
        const int64_t local_min = (reading.resume_ms / 1000 + int64_t(clock.utc_offset_min) * 60) / 60;
        sky.resume_minute = int(((local_min % 1440) + 1440) % 1440);
      }
      break;
    case flights::SourceState::OFF:
      sky.state = FlightsState::OFF;
      return sky;
  }

  // The previous reading, while the new one blends in.
  const flights::Reading *before = nullptr;
  int64_t since_ms = 0;
  uint64_t age = 0;
  const std::string *previous_text = inputs.previous(key);
  if (blend_ms_ > 0 && inputs.change_age_ms(key, now_ms, age)) {
    since_ms = int64_t(age);
    if (since_ms < int64_t(blend_ms_)) {
      const Parsed &parsed = parse_(previous_, *previous_text);
      if (parsed.ok)
        before = &parsed.reading;
    }
  }

  for (size_t i = 0; i < reading.aircraft.size(); i++) {
    const flights::Aircraft &aircraft = reading.aircraft[i];
    FlightsPlane plane;
    plane.aircraft = &aircraft;
    plane.position = flights::position_at(aircraft, reading.time_ms, sky.epoch_ms);
    if (before != nullptr)
      for (const flights::Aircraft &old : before->aircraft)
        if (old.hex == aircraft.hex) {
          plane.position = flights::blend(flights::position_at(old, before->time_ms, sky.epoch_ms), plane.position,
                                          since_ms, blend_ms_);
          break;
        }
    plane.distance_m = flights::distance_m(plane.position);
    plane.bearing_deg = bearing_deg(plane.position.east_m, plane.position.north_m);
    plane.approach = flights::approach(aircraft, plane.position);
    plane.tracked = int(i) == reading.tracked;
    if (plane.tracked)
      sky.tracked = int(i);
    sky.planes.push_back(plane);
  }
  cards_(now_ms);
  return sky;
}

void FlightsMode::cards_(uint64_t now_ms) {
  FlightsSky &sky = sky_;
  if (sky.tracked >= 0)
    sky.cards.push_back(sky.tracked);
  for (int i = 0; i < int(sky.planes.size()) && sky.cards.size() < max_cards_; i++)
    if (i != sky.tracked)
      sky.cards.push_back(i);
  if (sky.cards.empty())
    return;
  // Each card for the dwell, in turn from the epoch: the rotation of the tiles and media modes, without a choice
  showable_.clear();
  for (int i = 0; i < int(sky.cards.size()); i++)
    showable_.push_back(i);
  const RotationShown shown = rotation_.shown(now_ms, showable_, ItemChoice());
  sky.card = shown.item;
  sky.card_since_ms = shown.since_ms;
  sky.card_shown_ms = now_ms - shown.since_ms;
  sky.previous_card = shown.previous;
  sky.card_elapsed_ms = shown.elapsed_ms;
}

void FlightsMode::render(Canvas &canvas, const ModeContext &ctx) {
  view_->render(canvas, sky(ctx.now_ms, ctx.clock, ctx.inputs), ViewContext{ctx.now_ms, ctx.dt_ms});
}

void zilloscope_mode_flights_register(Registry &registry) {
  add_view_mode<FlightsMode, FlightsView>(registry, "flights");
}

}  // namespace zilloscope
