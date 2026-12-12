#include "clock_mode.h"

namespace zilloscope {

void ClockMode::render(Canvas &canvas, const ModeContext &ctx) {
  view_->render(canvas, ctx.clock, ViewContext{ctx.now_ms, ctx.dt_ms});
}

void zilloscope_mode_clock_register(Registry &registry) {
  add_view_mode<ClockMode, ClockView>(registry, "clock");
}

}  // namespace zilloscope
