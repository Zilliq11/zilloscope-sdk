#include "radar.h"

#include "angle.h"

namespace zilloscope {

namespace {

constexpr int kTurn16 = 360 * 16;

// The two drawings of an aircraft, nose up and nose up-right; the six others are them turned by quarter turns.
const char *const kPlaneNorth[7] = {"...#...", "...#...", "..###..", ".#.#.#.", "#..#..#", "...#...", "..#.#.."};
const char *const kPlaneNorthEast[7] = {"......#", ".....#.", ".####..", "...##..", "..#.#..", "##..#..", ".#....."};

uint64_t isqrt(uint64_t value) {
  uint64_t root = 0, bit = uint64_t(1) << 62;
  while (bit > value)
    bit >>= 2;
  while (bit != 0) {
    if (value >= root + bit) {
      value -= root + bit;
      root = (root >> 1) + bit;
    } else {
      root >>= 1;
    }
    bit >>= 2;
  }
  return root;
}

// The end of a line from the centre, `length` pixels towards `angle16`.
RadarPoint towards(int cx, int cy, int length, int angle16) {
  return {cx + int(div_round(int64_t(length) * sin_q14_fine(angle16), 16384)),
          cy - int(div_round(int64_t(length) * cos_q14_fine(angle16), 16384))};
}

}  // namespace

int radar_arm(uint64_t now_ms, uint32_t turn_ms) {
  if (turn_ms == 0)
    return 0;
  return int(now_ms % turn_ms * kTurn16 / turn_ms);
}

void radar_trail(Canvas &canvas, int cx, int cy, int radius, int arm16, int trail_deg, Rgb color) {
  if (trail_deg <= 0 || radius <= 0)
    return;
  // A line per sixteenths step small enough that the lines are at most a pixel apart at the radius (a degree is
  // radius / 57 pixels there).
  const int per_degree = 1 + radius / 48;
  const int step = 16 / (per_degree > 16 ? 16 : per_degree);
  const int span = trail_deg * 16;
  for (int back = span; back >= step; back -= step) {  // the oldest first: the newer lines cover the centre
    const RadarPoint end = towards(cx, cy, radius, arm16 - back);
    canvas.line(cx, cy, end.x, end.y, scale(color, uint8_t((span - back) * 255 / span)));
  }
}

void radar_arm_line(Canvas &canvas, int cx, int cy, int radius, int arm16, Rgb color) {
  const RadarPoint end = towards(cx, cy, radius, arm16);
  canvas.line(cx, cy, end.x, end.y, color);
}

void radar_rings(Canvas &canvas, int cx, int cy, int radius, int count, Rgb odd, Rgb even) {
  for (int k = 1; k <= count; k++)
    canvas.circle(cx, cy, int(div_round(int64_t(radius) * k, count)), k % 2 ? odd : even);
}

RadarPoint radar_point(int cx, int cy, int radius, int64_t radius_m, int64_t east_m, int64_t north_m) {
  if (radius_m <= 0)
    return {cx, cy};
  return {cx + int(div_round(east_m * radius, radius_m)), cy - int(div_round(north_m * radius, radius_m))};
}

RadarPoint radar_edge(int cx, int cy, int radius, RadarPoint point) {
  const int64_t dx = point.x - cx, dy = point.y - cy;
  const int64_t d = int64_t(isqrt(uint64_t(dx * dx + dy * dy)));
  if (d <= radius)
    return point;
  return {cx + int(div_round(dx * (radius + 1), d)), cy + int(div_round(dy * (radius + 1), d))};
}

uint8_t radar_afterglow(int arm16, int bearing_deg, uint8_t lowest) {
  const int behind = (((arm16 - bearing_deg * 16) % kTurn16) + kTurn16) % kTurn16;
  return uint8_t(255 - (255 - lowest) * behind / kTurn16);
}

uint32_t radar_since_pass(uint64_t now_ms, uint32_t turn_ms, int bearing_deg) {
  if (turn_ms == 0)
    return 0;
  const int behind = (((radar_arm(now_ms, turn_ms) - bearing_deg * 16) % kTurn16) + kTurn16) % kTurn16;
  return uint32_t(uint64_t(behind) * turn_ms / kTurn16);
}

void radar_plane(Canvas &canvas, int x, int y, int heading8, Rgb color) {
  const int h = ((heading8 % 8) + 8) % 8;
  const char *const *rows = h % 2 ? kPlaneNorthEast : kPlaneNorth;
  for (int row = 0; row < 7; row++)
    for (int column = 0; column < 7; column++) {
      if (rows[row][column] != '#')
        continue;
      int px = column, py = row;
      for (int turn = 0; turn < h / 2; turn++) {  // a quarter turn clockwise
        const int t = px;
        px = 6 - py;
        py = t;
      }
      canvas.set(x - 3 + px, y - 3 + py, color);
    }
}

void radar_wake(Canvas &canvas, int x, int y, int track_deg, int from, int to, Rgb color) {
  for (int i = from; i <= to; i++) {
    const int px = x - int(div_round(int64_t(i) * sin_q14(track_deg), 16384));
    const int py = y + int(div_round(int64_t(i) * cos_q14(track_deg), 16384));
    canvas.set(px, py, scale(color, uint8_t((to + 1 - i) * 255 / (to + 1))));
  }
}

}  // namespace zilloscope
