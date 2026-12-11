#include "angle.h"

namespace zilloscope {

namespace {

// sin(d) x 16384 for d = 0 to 90 degrees, rounded (the integration's contract.py has the same table).
constexpr int16_t kSinQ14[91] = {
    0,     286,   572,   857,   1143,  1428,  1713,  1997,  2280,  2563,  2845,  3126,  3406,  3686,  3964,  4240,
    4516,  4790,  5063,  5334,  5604,  5872,  6138,  6402,  6664,  6924,  7182,  7438,  7692,  7943,  8192,  8438,
    8682,  8923,  9162,  9397,  9630,  9860,  10087, 10311, 10531, 10749, 10963, 11174, 11381, 11585, 11786, 11982,
    12176, 12365, 12551, 12733, 12911, 13085, 13255, 13421, 13583, 13741, 13894, 14044, 14189, 14330, 14466, 14598,
    14726, 14849, 14968, 15082, 15191, 15296, 15396, 15491, 15582, 15668, 15749, 15826, 15897, 15964, 16026, 16083,
    16135, 16182, 16225, 16262, 16294, 16322, 16344, 16362, 16374, 16382, 16384};

// The angle from the axis `along` towards `across` (both >= 0), in whole degrees 0 to 90: the largest d whose
// tangent does not exceed across / along.
int quadrant_deg(int64_t across, int64_t along) {
  int low = 0, high = 90;
  while (low < high) {
    const int mid = (low + high + 1) / 2;
    if (int64_t(kSinQ14[mid]) * along <= int64_t(kSinQ14[90 - mid]) * across)
      low = mid;
    else
      high = mid - 1;
  }
  return low;
}

}  // namespace

int32_t sin_q14(int degrees) {
  const int d = ((degrees % 360) + 360) % 360;
  if (d <= 90)
    return kSinQ14[d];
  if (d <= 180)
    return kSinQ14[180 - d];
  if (d <= 270)
    return -kSinQ14[d - 180];
  return -kSinQ14[360 - d];
}

int32_t cos_q14(int degrees) { return sin_q14(degrees + 90); }

int32_t sin_q14_fine(int sixteenths) {
  const int s = ((sixteenths % 5760) + 5760) % 5760;
  const int d = s / 16, f = s % 16;
  const int32_t a = sin_q14(d);
  return f == 0 ? a : a + int32_t(div_round(int64_t(sin_q14(d + 1) - a) * f, 16));
}

int32_t cos_q14_fine(int sixteenths) { return sin_q14_fine(sixteenths + 90 * 16); }

int bearing_deg(int64_t east, int64_t north) {
  const int64_t e = east < 0 ? -east : east, n = north < 0 ? -north : north;
  if (e == 0 && n == 0)
    return 0;
  if (east >= 0)
    return north >= 0 ? quadrant_deg(e, n) : 90 + quadrant_deg(n, e);
  return north < 0 ? 180 + quadrant_deg(e, n) : 270 + quadrant_deg(n, e);
}

}  // namespace zilloscope
