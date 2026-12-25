#pragma once
// The pen of the effects of Zilloscope: the core's pen of pixel art (zilloscope_fx/pen.h: shapes, light, drawings in
// letters, 3 x 5 text), at this display's 32 x 8 and under the names of these effects.
#include "../zilloscope_fx/pen.h"

namespace zillo {

namespace pen = zilloscope::fx::pen;
using Pen = zilloscope::fx::Pen<32, 8>;

}  // namespace zillo
