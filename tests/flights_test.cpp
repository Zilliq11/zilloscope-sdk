// Native tests of the flights mode (components/zilloscope_mode_flights/flights_mode.h): the sky the view gets from the
// contract (the states, a reading too old, the aircraft moved to the step's time and blended from the previous
// reading, the tracked one, the time a limited source resumes), the cards in turn and their transition, the input
// the mode declares. Its options are written as flights_config.py writes them. The contract itself:
// tests/flights/vectors.txt (tests/contracts_test.cpp); the radar kit: tests/gfx_test.cpp.
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "../components/zilloscope_mode_flights/flights_mode.h"
#include "../components/zilloscope_mode_flights/radar.h"

using namespace zilloscope;

namespace {

int g_failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

class CountingView : public FlightsView {
 public:
  explicit CountingView(int *count) : count_(count) {}
  void render(Canvas &, const FlightsSky &, const ViewContext &) override { (*count_)++; }

 private:
  int *count_;
};

Params test_params(const char *cards = "3") {
  return {{"entity", "sensor.zilloscope_flights_display_feed"}, {"cards", cards}, {"dwell_ms", "6000"},
          {"transition", "fade"}, {"transition_ms", "400"}, {"blend_ms", "1000"}, {"view", "counting"}};
}

// 2026-12-11 14:33:12 UTC. The steps' time below does not agree with it: the step's time is the clock's second.
const WallClock kClock{true, 2026, 12, 11, 4, 14, 33, 12, 0};
const int64_t kEpochMs = int64_t(1796999592) * 1000;

// A reading `age_s` old at kClock, in `state`: an airliner 10 km east flying west, the tracked one 2 km west of
// north flying east (an emergency), a vehicle on the ground.
std::string contract(int age_s, const char *state = "ok", const char *resume = "", int east_hm = 100) {
  return "v1;" + std::to_string(kEpochMs - int64_t(age_s) * 1000) + ";40;" + state + ";" + resume + ";1\n" +
         "4ca123," + std::to_string(east_hm) + ",0,270,400,35000,0,AFR12,F-GKXA,A320,Air France,CDG,LIS,A3,\n" +
         "3c6444,-20,10,90,120,2500,-300,DLH4,D-AIAB,A20N,Lufthansa,FRA,MUC,A3,E\n" +
         "~aa0001,30,30,,,G,,,,,,,,C2,\n";
}

struct Fixture {
  int renders{0};
  std::unique_ptr<FlightsMode> mode;
  Inputs inputs;
  explicit Fixture(const char *cards = "3") {
    mode.reset(new FlightsMode(std::unique_ptr<FlightsView>(new CountingView(&renders)), test_params(cards)));
    mode->set_name("flights");
  }
  void set(const std::string &text, uint64_t ms) { inputs.set("flights.contract", text, uint32_t(ms / kStepMs)); }
  const FlightsSky &sky(uint64_t now_ms, const WallClock &clock = kClock) { return mode->sky(now_ms, clock, inputs); }
};

void test_states() {
  Fixture f;
  check(f.sky(99000).state == FlightsState::WAITING && f.sky(99000).planes.empty(), "states: no value, waiting");
  f.set("not a contract", 0);
  check(f.sky(99000).state == FlightsState::WAITING, "states: not a contract, waiting");
  f.set(contract(10), 0);
  check(f.sky(99000, WallClock{}).state == FlightsState::WAITING, "states: no wall clock yet, waiting");
  const FlightsSky &ok = f.sky(99000);
  check(ok.state == FlightsState::OK && ok.radius_km == 40 && ok.age_ms == 10000 && ok.planes.size() == 3,
        "states: ok, the radius, the age, the aircraft");
  f.set(contract(151), 0);
  check(f.sky(99000).state == FlightsState::STALE && f.sky(99000).planes.empty(), "states: older than 150 s, stale");
  f.set(contract(10, "off"), 0);
  check(f.sky(99000).state == FlightsState::OFF && f.sky(99000).planes.empty(), "states: off, no aircraft");
  f.set(contract(10, "error"), 0);
  check(f.sky(99000).state == FlightsState::ERROR && f.sky(99000).planes.size() == 3,
        "states: error, the last aircraft read");
  // Resumes at 15:05 UTC, shown at 16:05 an hour east of Greenwich.
  f.set(contract(10, "limit", std::to_string(kEpochMs + (31 * 60 + 48) * 1000).c_str()), 0);
  WallClock paris = kClock;
  paris.hour = 15;
  paris.utc_offset_min = 60;
  const FlightsSky &limit = f.sky(99000, paris);
  check(limit.state == FlightsState::LIMIT && limit.resume_minute == 16 * 60 + 5,
        "states: limit, the local time it resumes (" + std::to_string(limit.resume_minute) + ")");
}

void test_planes() {
  Fixture f;
  f.set(contract(10), 0);
  const FlightsSky &sky = f.sky(99000);
  const flights::Aircraft &airliner = *sky.planes[0].aircraft;
  const flights::Position moved = flights::position_at(airliner, kEpochMs - 10000, kEpochMs);
  check(sky.planes[0].position.east_m == moved.east_m && moved.east_m == 10000 - 2058 && moved.north_m == 0,
        "planes: moved along the track for the reading's age (" + std::to_string(sky.planes[0].position.east_m) +
            ")");
  check(sky.planes[0].distance_m == 7942 && sky.planes[0].bearing_deg == 90, "planes: distance and bearing");
  check(sky.tracked == 1 && sky.planes[1].tracked && !sky.planes[0].tracked && sky.planes[1].aircraft->emergency,
        "planes: the tracked one, as the integration chose it");
  check(sky.planes[2].aircraft->ground && sky.planes[2].position.east_m == 3000 && !sky.planes[2].approach.known,
        "planes: without track nor speed, as measured, no approach");
  check(sky.planes[0].approach.known && sky.planes[0].approach.time_ms > 0 && sky.planes[0].approach.miss_m == 0,
        "planes: the airliner flies over the home");
}

void test_blend() {
  Fixture f;
  f.set(contract(10, "ok", "", 100), 0);
  f.set(contract(10, "ok", "", 120), 30000);  // the airliner 2 km further east in the new reading
  const uint64_t changed = uint64_t(30000 / kStepMs) * kStepMs;
  const FlightsSky &half = f.sky(changed + 495);
  const int32_t from = 10000 - 2058, to = 12000 - 2058;
  check(half.planes[0].position.east_m == from + (to - from) * 495 / 1000,
        "blend: halfway between the previous reading's position and the new one (" +
            std::to_string(half.planes[0].position.east_m) + ")");
  check(f.sky(changed + 1000).planes[0].position.east_m == to, "blend: the new position after the blend");
  Fixture none;
  none.set(contract(10, "ok", "", 120), 30000);
  check(none.sky(changed + 495).planes[0].position.east_m == to, "blend: none for the first reading");
  // Home Assistant back after it was gone (Controller::set_api_connected): a reading after "unavailable", no blend.
  Fixture back;
  back.set(contract(10, "ok", "", 100), 0);
  back.set("unavailable", 20000);
  back.set(contract(10, "ok", "", 120), 30000);
  check(back.sky(changed + 495).planes[0].position.east_m == to, "blend: none from unavailable (Home Assistant back)");
}

void test_cards() {
  Fixture f;
  f.set(contract(10), 0);
  const FlightsSky &sky = f.sky(10000);
  check(sky.cards == std::vector<int>{1, 0, 2}, "cards: the tracked aircraft first, then the reading's order");
  check(sky.card == 1 && sky.previous_card < 0 && sky.card_shown_ms == 4000, "cards: each for its dwell, in turn");
  const FlightsSky &t = f.sky(12100);
  check(t.card == 2 && t.previous_card == 1 && t.card_elapsed_ms == 100 && t.transition == Transition::FADE &&
            t.transition_ms == 400,
        "cards: the transition from the card before");
  Fixture two("2");
  two.set(contract(10), 0);
  check(two.sky(10000).cards == std::vector<int>{1, 0}, "cards: at most the mode's cards");
  Fixture off;
  off.set(contract(10, "off"), 0);
  check(off.sky(10000).card == -1 && off.sky(10000).cards.empty(), "cards: none without aircraft");
  // The first period after the epoch: the first card, from the last one, as the items of the tiles and media modes
  // (ItemRotation: the turn goes on before the epoch)
  const FlightsSky &first = f.sky(100);
  check(first.card == 0 && first.previous_card == 2 && first.card_shown_ms == 100 && first.card_since_ms == 0,
        "cards: the first period, from the last card");
  const FlightsSky &second = f.sky(6100);
  check(second.card == 1 && second.previous_card == 0 && second.card_elapsed_ms == 100 && second.card_since_ms == 6000,
        "cards: the second period, the transition from the first");
  const RotationShown rotation = second.card_rotation();
  check(rotation.item == 1 && rotation.previous == 0 && rotation.since_ms == 6000 && rotation.elapsed_ms == 100 &&
            rotation.transition == Transition::FADE,
        "cards: their rotation, for the view's transition");
}

void test_inputs_and_render() {
  Fixture f;
  const std::vector<InputSpec> specs = f.mode->inputs();
  check(specs.size() == 1 && specs[0].key == "flights.contract" &&
            specs[0].entity == "sensor.zilloscope_flights_display_feed" && specs[0].attribute == "contract",
        "inputs: the Display Feed sensor's contract attribute");
  Canvas canvas{16, 8};
  Rng rng{1};
  f.mode->render(canvas, ModeContext{1000, kStepMs, kClock, f.inputs, rng});
  check(f.renders == 1, "render: the view draws the sky once a step");
}

// What an aircraft shows on every display (the views choose only their colours and layout): its name, its altitude
// band, its airline's band among a view's colours, a light aircraft; whether the sky is live (its readings shown).
void test_display_rules() {
  flights::Aircraft a;
  a.hex = "3c6444";
  check(flights::display_name(a) == "3C6444", "name: the address in capitals, without anything else");
  a.registration = "F-GKXA";
  check(flights::display_name(a) == "F-GKXA", "name: the registration before the address");
  a.callsign = "AFR1234";
  check(flights::display_name(a) == "AFR1234", "name: the callsign first");
  using Band = flights::AltitudeBand;
  check(flights::altitude_band(a) == Band::UNKNOWN, "band: no altitude");
  const std::pair<int32_t, Band> bands[] = {{-200, Band::LOW},     {2999, Band::LOW},   {3000, Band::MIDDLE},
                                           {9999, Band::MIDDLE},  {10000, Band::HIGH}, {24999, Band::HIGH},
                                           {25000, Band::CRUISE}, {41000, Band::CRUISE}};
  for (const auto &band : bands) {
    a.altitude_ft = band.first;
    check(flights::altitude_band(a) == band.second, "band: at " + std::to_string(band.first) + " ft");
  }
  a.ground = true;
  check(flights::altitude_band(a) == Band::GROUND, "band: on the ground, whatever its altitude");
  a.emergency = true;
  check(flights::altitude_band(a) == Band::EMERGENCY, "band: an emergency before anything else");
  // The airline's band, drawn from its name: the same on both displays (an aircraft recognised on either)
  check(flights::airline_band("Air France", 8) == 0 && flights::airline_band("easyJet", 8) == 2 &&
            flights::airline_band("Light", 8) == 1 && flights::airline_band("AFR1234", 8) == 3,
        "airline band: from the name's hash");
  flights::Aircraft light;
  light.category = "A1";
  flights::Aircraft glider;
  glider.category = "B1";
  check(flights::light_aircraft(light) && flights::light_aircraft(glider) && !flights::light_aircraft(a),
        "light aircraft: A1 and B1");
  FlightsSky sky;
  const std::pair<FlightsState, bool> states[] = {{FlightsState::WAITING, false}, {FlightsState::OFF, false},
                                                  {FlightsState::STALE, false},   {FlightsState::OK, true},
                                                  {FlightsState::ERROR, true},    {FlightsState::LIMIT, true}};
  for (const auto &state : states) {
    sky.state = state.first;
    check(sky.live() == state.second, "live: state " + std::to_string(int(state.first)));
  }
}

// The radar kit (radar.h): integer arithmetic, the same on every platform, so plain values.
void test_radar() {
  check(radar_arm(1000, 4000) == 90 * 16 && radar_arm(4000, 4000) == 0, "radar: the arm, a turn every 4 s");
  check(radar_afterglow(90 * 16, 90, 100) == 255 && radar_afterglow(90 * 16, 91, 100) == 101 &&
            radar_afterglow(270 * 16, 90, 100) == 255 - 155 / 2,
        "radar: the afterglow, full after the arm, lowest before it");
  check(radar_since_pass(1000, 4000, 0) == 1000 && radar_since_pass(1000, 4000, 90) == 0,
        "radar: the time since the arm passed");
  const RadarPoint p = radar_point(32, 32, 30, 40000, 20000, -10000);
  check(p.x == 47 && p.y == 40, "radar: a position as a pixel");
  const RadarPoint e = radar_edge(32, 32, 30, RadarPoint{32 + 60, 32});
  check(e.x == 63 && e.y == 32 && radar_edge(32, 32, 30, p).x == p.x, "radar: beyond the radius, on its edge");
  Canvas canvas{16, 16};
  radar_plane(canvas, 8, 8, 2, Rgb(255, 255, 255));
  int lit = 0;
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 16; x++)
      lit += canvas.get(x, y).r != 0;
  check(lit == 14 && canvas.get(11, 8).r == 255 && canvas.get(8, 5).r == 0, "radar: the aircraft heading east");
  canvas.clear();
  radar_wake(canvas, 8, 8, 0, 1, 3, Rgb(200, 0, 0));
  check(canvas.get(8, 9).r == 149 && canvas.get(8, 11).r == 49 && canvas.get(8, 7).r == 0,
        "radar: the wake behind a northbound aircraft, fading");
  canvas.clear();
  radar_arm_line(canvas, 8, 8, 5, 90 * 16, Rgb(0, 255, 0));
  check(canvas.get(13, 8).g == 255 && canvas.get(8, 3).g == 0, "radar: the arm towards the east");
}

}  // namespace

int main() {
  test_radar();
  test_display_rules();
  test_states();
  test_planes();
  test_blend();
  test_cards();
  test_inputs_and_render();
  std::printf("flights: %d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
