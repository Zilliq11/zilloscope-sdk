#include "screens.h"

#include <cstdio>
#include <memory>

#include "../zilloscope_fonts/fonts.h"

namespace zillo {

using namespace zilloscope;

namespace {

// One centred line of text: 8 rows only hold one (its digits: rows 1 to 6), and 32 columns four or five letters. The
// core's status texts ("SINCE 12:30") are too wide: they are not drawn.
void label(Canvas &canvas, const char *text) {
  canvas.text(canvas.width() / 2, canvas.height() / 2 - 4, fonts::HUD_5, text, Rgb::hex(0xffffff), 1, Align::CENTER);
}

}  // namespace

PlaceholderScreen::PlaceholderScreen(const Params &params)
    : color_(Rgb::hex(param_color(params, "color", 0x101010))),
      duration_ms_(uint32_t(param_int(params, "duration_ms", 0))),
      label_(param_text(params, "label", "SCREEN")) {}

void PlaceholderScreen::render(Canvas &canvas, const ScreenContext &ctx) {
  canvas.clear(color_);
  label(canvas, label_.c_str());
  if (ctx.progress > 0)  // the OTA's progress, along the bottom edge
    canvas.hline(0, canvas.height() - 1, int(ctx.progress * float(canvas.width())), Rgb::hex(0x40ff40));
  canvas.set(int(ctx.rng.next() % uint32_t(canvas.width())), int(ctx.rng.next() % uint32_t(canvas.height())),
             Rgb::hex(0xffffff));
}

bool PlaceholderNotification::render(Canvas &canvas, const Notification &notification, const ScreenContext &ctx) {
  canvas.clear(Rgb::hex(0x000040));
  label(canvas, notification.text.c_str());
  return ctx.elapsed_ms < (notification.timeout_ms ? notification.timeout_ms : 5000);
}

void PlaceholderClockView::render(Canvas &canvas, const WallClock &clock, const ViewContext &ctx) {
  canvas.clear();
  char text[8];
  std::snprintf(text, sizeof(text), "%02d:%02d", int(clock.hour), int(clock.minute));
  label(canvas, clock.valid ? text : "--:--");
}

// add<C>: C built from its options when it takes them (C(params)), else with none.
void zillo_screens_register(Registry &registry) {
  registry.screens().add<PlaceholderScreen>("zillo_screen");
  registry.notifications().add<PlaceholderNotification>("zillo_notification");
  registry.views<ClockView>().add<PlaceholderClockView>("zillo_clock");
}

}  // namespace zillo
