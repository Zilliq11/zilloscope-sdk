#pragma once
// The flights mode's view (the mock-ups of projects/megazillo/docs/mockups/flights/, chosen on 2026-12-11): two
// options that combine, `radar` and `card` (at least one, both by default), every aircraft in the colour of its
// altitude (green under 3 000 ft, yellow-green under 10 000, orange under 25 000, red above, grey on the ground; an
// emergency always red).
//
//   radar + card  the radar 64 x 64 on the left, the cards of the closest aircraft on the right in turn (the tracked
//                 one first): callsign, type, airline, route, altitude and trend, speed, distance or "OVERHEAD IN
//                 40 S"; the aircraft of the card shown ringed on the radar
//   radar         the radar on the whole width, at the same scale (the readings' circle, more rings around it), the
//                 tracked aircraft labelled, the radius and the number of aircraft in the corners
//   card          a departure board: the airline's band (its colour drawn from its name), the route in large letters
//                 (the callsign without a route), the callsign or registration, altitude, speed, distance
//
// The radar: rings, a dashed cross, north, the sweep (one turn in kTurnMs) and its trail, each aircraft by its
// heading with its wake, lit by the arm's afterglow, those beyond the circle as a dot on its edge (with the cards).
// The states without aircraft as two lines of text (the radar alone: one line at the bottom); a source in trouble
// while the last aircraft are still shown, as a word in a corner. Keeps no state (its canvases are scratch: the
// cards are drawn on them during a transition only).
#include <memory>

#include "../zilloscope/params.h"
#include "../zilloscope_mode_flights/flights_mode.h"

namespace megazillo {

class FlightsView : public zilloscope::FlightsView {
 public:
  static constexpr uint32_t kTurnMs = 4000;  // one turn of the sweep
  // A long text (the airline's name): held at its start, then scrolled to the left in a loop.
  static constexpr int kScrollPixelsPerSecond = 30;
  static constexpr uint32_t kScrollHoldMs = 1500;
  static constexpr int kScrollGap = 20;

  explicit FlightsView(const zilloscope::Params &params);
  void render(zilloscope::Canvas &canvas, const zilloscope::FlightsSky &sky,
              const zilloscope::ViewContext &ctx) override;

 private:
  void render_both_(zilloscope::Canvas &canvas, const zilloscope::FlightsSky &sky, uint64_t now_ms);
  void render_radar_(zilloscope::Canvas &canvas, const zilloscope::FlightsSky &sky, uint64_t now_ms);
  void render_board_(zilloscope::Canvas &canvas, const zilloscope::FlightsSky &sky, uint64_t now_ms);
  // The card shown, w x h at (x, y): drawn there by `draw`, or during a transition drawn with the one leaving on
  // canvases of w x h, composed by the mode's transition and copied there.
  template <typename Draw>
  void cards_(zilloscope::Canvas &canvas, const zilloscope::FlightsSky &sky, uint64_t now_ms, int x, int y, int w,
              int h, Draw draw);

  bool radar_;
  bool card_;
  zilloscope::TransitionCanvases transition_;  // the cards' transition
  std::unique_ptr<zilloscope::Canvas> strip_;  // a scrolling line of text (scratch)
};

// Its own registration (its sources compiled only when the device's YAML has a flights mode: screens' __init__.py).
void register_flights_view(zilloscope::Registry &registry);

}  // namespace megazillo
