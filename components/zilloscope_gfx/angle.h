#pragma once
// Angles in integer arithmetic, from a table of sines written out (Q14, one value per degree): the same results on
// the device, natively and in WebAssembly, where std::sin and std::atan2 round differently. Compass angles: 0 north,
// 90 east, clockwise; on a canvas, north is up (y decreasing). Used by the flights mode's radar kit and
// contract (components/zilloscope_mode_flights/radar.h, flights_contract.h), whose integration writes the same table in
// Python. Checked by tests/gfx_test.cpp and tests/flights/vectors.txt.
#include <cstdint>

#include "int_math.h"  // div_round, which the angles' users take with them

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

}  // namespace zilloscope
