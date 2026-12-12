#pragma once
// The flights mode's view (the mock-ups of projects/zillominee/docs/mockups/flights/, chosen on 2026-12-11): the card
// or the radar, never both (no room for both in 35 x 25), every aircraft in the colour of its altitude (green under
// 3 000 ft, yellow-green under 10 000, orange under 25 000, red above, grey on the ground; an emergency always red).
//
//   card   a small departure board: the airline's band (its colour drawn from its name) with the origin, the
//          destination in large letters, the callsign below; without a route, the callsign in large letters and the
//          altitude; the cards of the closest aircraft in turn, with the mode's transition
//   radar  the scope on the whole width, without text: one ring of 12 LEDs, the sweep (one turn in kTurnMs) and its
//          wide trail, the echoes of five LEDs frozen where the arm saw them (a real radar's), lit when it passes and
//          fading until the next turn, those beyond the radius on the ring; the tracked aircraft with gold corners
//          that blink. An aircraft passing within 2 km of the home (any aircraft: decision 19 of the plan) takes the
//          screen while it is within kFlyoverM of that point along its path: a large aircraft seen from the side, in
//          smooth shapes (its fin in the airline's colour; a light aircraft with a high wing), crosses it in time with
//          the real passage, over the home in the middle; its callsign, route and level scroll below.
//
// The states without aircraft as a small icon. Keeps no state: the frozen echoes and the passage are functions of the
// step's time and of the reading (its canvases and its table of the scope's pixels are scratch, or constant).
#include <cstdint>
#include <memory>

#include "../zilloscope/params.h"
#include "../zilloscope_mode_flights/flights_mode.h"

namespace zillominee {

class FlightsView : public zilloscope::FlightsView {
 public:
  static constexpr uint32_t kTurnMs = 4000;    // one turn of the sweep
  static constexpr int32_t kFlyoverM = 5000;   // the screen stands for twice this along the aircraft's path
  static constexpr int32_t kOverheadM = 2000;  // how close to the home an aircraft passes to fly over the screen
  // A long text: held at its start, then scrolled to the left in a loop.
  static constexpr int kScrollPixelsPerSecond = 20;
  static constexpr uint32_t kScrollHoldMs = 1500;
  static constexpr int kScrollGap = 12;

  explicit FlightsView(const zilloscope::Params &params);
  void render(zilloscope::Canvas &canvas, const zilloscope::FlightsSky &sky,
              const zilloscope::ViewContext &ctx) override;

 private:
  void render_card_(zilloscope::Canvas &canvas, const zilloscope::FlightsSky &sky, uint64_t now_ms);
  void render_radar_(zilloscope::Canvas &canvas, const zilloscope::FlightsSky &sky, uint64_t now_ms);
  void render_flyover_(zilloscope::Canvas &canvas, const zilloscope::FlightsSky &sky, const zilloscope::FlightsPlane &plane,
                       uint64_t now_ms);

  bool radar_;
  zilloscope::TransitionCanvases transition_;  // the cards' transition
  std::unique_ptr<zilloscope::Canvas> strip_;
  // The scope's pixels, computed once: their bearing from its centre (degrees) and their squared distance from it
  // (quarter pixels).
  int16_t bearing_[25][35];
  int16_t distance2_[25][35];
};

// Its own registration (its sources compiled only when the device's YAML has a flights mode: screens' __init__.py).
void register_flights_view(zilloscope::Registry &registry);

}  // namespace zillominee
