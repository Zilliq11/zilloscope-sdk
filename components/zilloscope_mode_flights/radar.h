#pragma once
// The radar's drawing kit, for any size (the flights mode's views; in its component, compiled only with a flights mode): rings, the sweep (its arm and its fading trail),
// a position as a pixel, the afterglow of an echo after the arm passed it, an aircraft drawn 7 x 7 in eight headings,
// and its wake. Without state and in integer arithmetic (angle.h): the device, the simulator and the mirrors draw
// the same pixels at the same step. Compass angles (0 north, clockwise); north is up on the canvas. The radar's
// centre (cx, cy) is the home's pixel; its radius, `radius` pixels, stands for the readings' radius. Checked by
// tests/flights_test.cpp and the test project's flights view (its witness).
#include <cstdint>

#include "../zilloscope_gfx/canvas.h"
#include "../zilloscope_gfx/color.h"

namespace zilloscope {

// The arm's bearing at `now_ms` (the step's time), one turn every `turn_ms` from the epoch: sixteenths of a degree,
// 0 to 5759.
int radar_arm(uint64_t now_ms, uint32_t turn_ms);

// The sweep's trail: lines from the centre to `radius` over the `trail_deg` degrees behind the arm (`arm16`, from
// radar_arm), `color` just behind it fading to black at the end; close enough to leave no gap at the radius.
void radar_trail(Canvas &canvas, int cx, int cy, int radius, int arm16, int trail_deg, Rgb color);
// The arm: a line from the centre to `radius`.
void radar_arm_line(Canvas &canvas, int cx, int cy, int radius, int arm16, Rgb color);
// `count` rings, at radius x k / count for k = 1 to count; `odd` for the odd ones, `even` for the even ones (the
// outer ring is the last).
void radar_rings(Canvas &canvas, int cx, int cy, int radius, int count, Rgb odd, Rgb even);

// The pixel of a position (metres east and north of the home) on a radar of `radius` pixels for `radius_m` metres.
struct RadarPoint {
  int x, y;
};
RadarPoint radar_point(int cx, int cy, int radius, int64_t radius_m, int64_t east_m, int64_t north_m);
// The point where the line from the centre to `point` leaves a circle of `radius` pixels (an aircraft beyond the
// readings' radius, drawn on its edge); `point` when it is within.
RadarPoint radar_edge(int cx, int cy, int radius, RadarPoint point);

// How lit an echo at `bearing_deg` (angle.h's bearing_deg) is when the arm is at `arm16`: 255 when the arm has just
// passed it, falling evenly to `lowest` just before the arm comes again.
uint8_t radar_afterglow(int arm16, int bearing_deg, uint8_t lowest);
// The time since the arm last passed `bearing_deg`, in ms (0 to turn_ms - 1): where an echo frozen until the next
// pass (a real radar's) was measured.
uint32_t radar_since_pass(uint64_t now_ms, uint32_t turn_ms, int bearing_deg);

// An aircraft, 7 x 7 centred on (x, y), its nose towards `heading8` (eighths of a turn, 0 north: heading8 of the
// flights contract).
void radar_plane(Canvas &canvas, int x, int y, int heading8, Rgb color);
// Its wake: the pixels behind (x, y) along `track_deg`, from `from` to `to` pixels away, `color` at `from` fading
// towards black.
void radar_wake(Canvas &canvas, int x, int y, int track_deg, int from, int to, Rgb color);

}  // namespace zilloscope
