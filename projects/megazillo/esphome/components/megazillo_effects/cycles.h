#pragma once
// Randomness that depends on the time only: the core's (zilloscope_fx/cycles.h), under the names of these effects.
#include "../zilloscope_fx/cycles.h"

namespace megazillo {

using zilloscope::mix32;
using zilloscope::fx::cycle_at;
using zilloscope::fx::CycleAt;
using zilloscope::fx::hash32;
using zilloscope::fx::hash_xy;
using zilloscope::fx::rng_of;
using zilloscope::fx::unit;

}  // namespace megazillo
