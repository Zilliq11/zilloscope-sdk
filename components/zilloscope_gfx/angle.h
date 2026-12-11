#pragma once
// Angles in integer arithmetic, from a table of sines written out (Q14, one value per degree): the same results on
// the device, natively and in WebAssembly, where std::sin and std::atan2 round differently. Compass angles: 0 north,
// 90 east, clockwise; on a canvas, north is up (y decreasing). Used by the radar kit (radar.h) and the flights
// contract (components/zilloscope_mode_flights/flights_contract.h), whose integration writes the same table in
// Python. Checked by tests/gfx_test.cpp and tests/flights/vectors.txt.
#include <cstdint>

namespace zilloscope {

// The sine of a whole number of degrees (any, negative too), x 16384, rounded.
int32_t sin_q14(int degrees);
int32_t cos_q14(int degrees);

// The same for an angle in sixteenths of a degree, interpolated between the table's degrees.
int32_t sin_q14_fine(int sixteenths);
int32_t cos_q14_fine(int sixteenths);

// The compass bearing of a vector, `east` and `north` (any unit), in whole degrees 0 to 359 (the floor): 0 north,
// 90 east. 0 for the null vector.
int bearing_deg(int64_t east, int64_t north);

// a / b rounded to the nearest, halves away from zero; b > 0.
inline int64_t div_round(int64_t a, int64_t b) { return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b); }

}  // namespace zilloscope
