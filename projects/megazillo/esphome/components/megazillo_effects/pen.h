#pragma once
// The pen of the effects drawn as pixel art on Megazillo's 192 x 64: the core's (zilloscope_fx/pen.h), at this size and
// under the names of these effects.
#include "../zilloscope_fx/pen.h"
#include "drawing.h"

namespace megazillo {

namespace pen = zilloscope::fx::pen;

// A class of its own, not a name for the core's: the headers of the effects declare it ahead (class Pen;).
class Pen : public zilloscope::fx::Pen<192, 64> {
 public:
  using zilloscope::fx::Pen<192, 64>::Pen;
};

}  // namespace megazillo
