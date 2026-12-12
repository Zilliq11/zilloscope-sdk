#pragma once
// The "flights" mode: the aircraft around the home, from the zilloscope_flights integration of Home Assistant (the
// contract string of its Display Feed sensor, flights_contract.h), drawn by a view of the project (FlightsView): a
// radar, cards, or both, as the project chooses. The mode gives the view the sky at the step (FlightsSky): the state
// of the source, the aircraft moved along their tracks to the step's time and blended from the previous reading, the
// tracked one (chosen by the integration), and the cards that take turns (the tracked aircraft first, then the
// closest). Its configuration and its options: flights_config.py.
//
// Without state: the sky is a function of the step's time, of its wall clock (step_epoch_ms) and of the contract's
// value and the one before it (inputs.h); the mode only keeps the parsed texts, to parse each once. A reading older
// than flights::kStaleMs is not shown (STALE), nor any without a known wall clock (WAITING).
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../zilloscope/item_rotation.h"
#include "../zilloscope/mode.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_gfx/transition.h"
#include "flights_contract.h"

namespace zilloscope {

namespace flights {

// What an aircraft shows, the same on every display: each view chooses only its colours and its layout, so that an
// aircraft is recognised on either (tests/flights_test.cpp).
// The callsign, else the registration, else the address in capitals.
std::string display_name(const Aircraft &aircraft);
// What its colour tells: an emergency first, then on the ground, no altitude, below 3 000 ft, 10 000 ft, 25 000 ft,
// above.
enum class AltitudeBand : uint8_t { EMERGENCY, GROUND, UNKNOWN, LOW, MIDDLE, HIGH, CRUISE };
constexpr size_t kAltitudeBands = 7;
AltitudeBand altitude_band(const Aircraft &aircraft);
// An airline's colour, one of a view's `count`, drawn from its name (no table of airlines in the firmware).
size_t airline_band(const std::string &airline, size_t count);
// A light aircraft or a glider (categories A1, B1).
bool light_aircraft(const Aircraft &aircraft);

}  // namespace flights

// WAITING: no reading yet (or not a contract, or no wall clock yet); OK, ERROR, LIMIT, OFF: the contract's state;
// STALE: the reading is older than flights::kStaleMs.
enum class FlightsState : uint8_t { WAITING, OK, ERROR, LIMIT, OFF, STALE };

// An aircraft at the step.
struct FlightsPlane {
  const flights::Aircraft *aircraft{nullptr};  // as the reading gives it (valid during the view's render)
  flights::Position position;                   // at the step's time, moved along its track (and blended)
  int32_t distance_m{0};                        // from the home
  int bearing_deg{0};                           // seen from the home, 0 north (angle.h)
  flights::Approach approach;                   // its closest approach to the home, from this position
  bool tracked{false};
};

struct FlightsSky {
  FlightsState state{FlightsState::WAITING};
  int radius_km{0};             // the readings' radius (0 while WAITING)
  int64_t epoch_ms{-1};         // the step's time since the Unix epoch (-1: no wall clock yet)
  int64_t reading_ms{0};        // the measurement's time, ms since the Unix epoch
  int64_t age_ms{-1};           // the reading's age at the step (-1: unknown)
  int resume_minute{-1};        // LIMIT: the local time the source accepts again, minutes of the day (-1: unknown)
  std::vector<FlightsPlane> planes;  // in the reading's order (by distance at the measurement); none unless OK,
                                     // ERROR or LIMIT (the last aircraft read, moved forward)
  int tracked{-1};                   // its index in planes, -1: none
  // The cards: indexes in planes, the tracked aircraft first, then the others in the reading's order, at most the
  // mode's `cards`; each shown for `dwell` in turn from the epoch, with the mode's transition (ItemRotation, as the
  // items of the tiles and media modes).
  std::vector<int> cards;
  int card{-1};              // the one shown, an index in cards (-1: none)
  int previous_card{-1};     // during a transition, the one leaving (an index in cards; -1: none)
  uint32_t card_elapsed_ms{0};  // since the transition began (while previous_card >= 0)
  uint64_t card_shown_ms{0};    // since the card shown came on screen (where a scrolling text starts)
  uint64_t card_since_ms{0};    // when it came on screen (the step's time, ms)
  uint32_t dwell_ms{0};         // each card's time on screen (the one leaving came on screen dwell_ms earlier)
  uint32_t transition_ms{0};
  Transition transition{Transition::CUT};
  WallClock clock;

  // Its readings are shown (OK, ERROR, LIMIT: the last aircraft read), not a state alone.
  bool live() const { return state == FlightsState::OK || state == FlightsState::ERROR || state == FlightsState::LIMIT; }

  // The cards' rotation at the step, for TransitionCanvases (item_rotation.h): the card, when it came on screen, the
  // one leaving and the transition. The leaving card came on screen at card_since_ms - dwell_ms.
  RotationShown card_rotation() const {
    RotationShown shown;
    shown.item = card;
    shown.since_ms = card_since_ms;
    shown.previous = previous_card;
    shown.elapsed_ms = card_elapsed_ms;
    shown.transition = transition;
    return shown;
  }
};

class FlightsView {
 public:
  static constexpr const char *kViewKind = "flights";
  virtual ~FlightsView() = default;
  // Everything: the radar, the cards, the messages of the states without aircraft. Keeps no state.
  virtual void render(Canvas &canvas, const FlightsSky &sky, const ViewContext &ctx) = 0;
};

class FlightsMode : public Mode {
 public:
  FlightsMode(std::unique_ptr<FlightsView> view, const Params &params);
  const char *type() const override { return "flights"; }
  void render(Canvas &canvas, const ModeContext &ctx) override;
  std::vector<InputSpec> inputs() const override;

  // The sky at `now_ms` (render() gives it to the view). For the tests.
  const FlightsSky &sky(uint64_t now_ms, const WallClock &clock, const Inputs &inputs);

 private:
  // A contract text and what it reads, kept to parse each text once.
  struct Parsed {
    std::string text;
    bool ok{false};
    flights::Reading reading;
  };
  const Parsed &parse_(Parsed &slot, const std::string &text);
  void named() override { key_ = name() + ".contract"; }
  void cards_(uint64_t now_ms);

  std::unique_ptr<FlightsView> view_;
  std::string entity_;
  size_t max_cards_{3};
  uint32_t dwell_ms_{6000};
  uint32_t transition_ms_{400};
  Transition transition_{Transition::SLIDE_UP};
  uint32_t blend_ms_{1000};
  ItemRotation rotation_;     // one item per card place
  std::vector<int> showable_;  // the card places of the step (reused)
  std::string key_;  // "<mode name>.contract", made once named
  Parsed current_, previous_;
  FlightsSky sky_;  // reused at every step
};

void zilloscope_mode_flights_register(Registry &registry);

}  // namespace zilloscope
