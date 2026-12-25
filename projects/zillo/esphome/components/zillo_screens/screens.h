#pragma once
// Screens of Zilloscope (32 x 8), placeholders made by tools/new_display.py: one screen type for every slot (its
// label, its colour, the status line given by the controller, a dot placed by the step's generator), a notification
// screen and a clock view. Stateless: each frame is a function of the step's context, as on every mirror.
#include <cstdint>
#include <string>

#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/screen.h"
#include "../zilloscope_mode_clock/clock_mode.h"

namespace zillo {

class PlaceholderScreen : public zilloscope::Screen {
 public:
  explicit PlaceholderScreen(const zilloscope::Params &params);
  void render(zilloscope::Canvas &canvas, const zilloscope::ScreenContext &ctx) override;
  uint32_t duration_ms() const override { return duration_ms_; }

 private:
  zilloscope::Rgb color_;
  uint32_t duration_ms_;
  std::string label_;
};

class PlaceholderNotification : public zilloscope::NotificationScreen {
 public:
  bool render(zilloscope::Canvas &canvas, const zilloscope::Notification &notification,
              const zilloscope::ScreenContext &ctx) override;
};

class PlaceholderClockView : public zilloscope::ClockView {
 public:
  void render(zilloscope::Canvas &canvas, const zilloscope::WallClock &clock,
              const zilloscope::ViewContext &ctx) override;
};

// Adds the screen, notification and view types of the project to the registry.
void zillo_screens_register(zilloscope::Registry &registry);

}  // namespace zillo
