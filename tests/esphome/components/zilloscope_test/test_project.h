#pragma once
// Test project of the core, valid at any size: one screen per slot, a notification screen, a clock view, a weather
// view, a tiles view, a media view and its effects (some of them using capabilities, one drawing a compiled icon). Each draws something that depends on its inputs and its
// generator (and its name in clear), so that a frame tells which screen drew it and whether a mirror follows the
// device. Used by the native tests (tests/test_project.h) and by the test display tests/esphome/devices/testbed.yaml.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "../zilloscope/controller.h"
#include "../zilloscope_fonts/fonts.h"
#include "../zilloscope_mode_clock/clock_mode.h"
#include "../zilloscope_mode_media/media_mode.h"
#include "../zilloscope_mode_tiles/tiles_mode.h"
#include "../zilloscope_mode_weather/weather_mode.h"

namespace zilloscope_test {

using namespace zilloscope;

// Two centred lines of text, clear of the corners the native tests read.
inline void label(Canvas &canvas, const char *top, const char *bottom) {
  const int y = canvas.height() / 2 - 8;
  canvas.text(canvas.width() / 2, y, fonts::HUD_5, top, Rgb::hex(0xffffff), 1, Align::CENTER);
  if (bottom != nullptr && *bottom)
    canvas.text(canvas.width() / 2, y + 9, fonts::HUD_5, bottom, Rgb::hex(0xc0c0c0), 1, Align::CENTER);
}

// Fills the canvas with `color` (an option), plus a dot at a random place every step.
class TestScreen : public Screen {
 public:
  explicit TestScreen(const Params &params)
      : color_(Rgb::hex(param_color(params, "color", 0x101010))),
        duration_ms_(uint32_t(param_int(params, "duration_ms", 0))),
        label_(param_text(params, "label", "SCREEN")) {}
  void render(Canvas &canvas, const ScreenContext &ctx) override {
    canvas.clear(color_);
    label(canvas, label_.c_str(), ctx.status);
    canvas.set(int(ctx.rng.next() % uint32_t(canvas.width())), int(ctx.rng.next() % uint32_t(canvas.height())),
               Rgb::hex(0xffffff));
  }
  uint32_t duration_ms() const override { return duration_ms_; }

 private:
  Rgb color_;
  uint32_t duration_ms_;
  std::string label_;
};

class TestNotification : public NotificationScreen {
 public:
  bool render(Canvas &canvas, const Notification &notification, const ScreenContext &ctx) override {
    canvas.clear(Rgb::hex(0x0000ff));
    label(canvas, notification.text.c_str(), "");
    canvas.set(0, 0, Rgb(uint8_t(notification.text.size()), uint8_t(notification.type), 0));
    return ctx.elapsed_ms < (notification.timeout_ms ? notification.timeout_ms : 2000);
  }
};

// The time as the first pixel: red = hour, green = minute, blue = second; the step's time as the second: red = its
// bits 24 to 31, green = 32 to 39 (a time that wraps at 2^32 ms shows here).
class TestClockView : public ClockView {
 public:
  void render(Canvas &canvas, const WallClock &clock, const ViewContext &ctx) override {
    canvas.clear(Rgb::hex(0x002000));
    char text[24];
    std::snprintf(text, sizeof(text), "%02d:%02d:%02d", clock.hour, clock.minute, clock.second);
    label(canvas, "CLOCK", clock.valid ? text : "--:--:--");
    canvas.set(0, 0, Rgb(uint8_t(clock.hour), uint8_t(clock.minute), uint8_t(clock.second)));
    canvas.set(1, 0, Rgb(uint8_t(ctx.now_ms >> 24), uint8_t(ctx.now_ms >> 32), 0));
  }
};

// The weather as the first pixel: red = temperature, green = low, blue = high (0 if unknown); second pixel: the
// length of the condition.
class TestWeatherView : public WeatherView {
 public:
  void render(Canvas &canvas, const WeatherData &weather, const ViewContext &ctx) override {
    auto value = [](float v) { return std::isnan(v) ? uint8_t(0) : uint8_t(std::lround(v)); };
    canvas.clear(Rgb::hex(0x200000));
    char text[24];
    std::snprintf(text, sizeof(text), "%d DEG", int(value(weather.temperature)));
    label(canvas, weather.condition.empty() ? "WEATHER" : weather.condition.c_str(), text);
    canvas.set(0, 0, Rgb(value(weather.temperature), value(weather.low), value(weather.high)));
    canvas.set(1, 0, Rgb(uint8_t(weather.condition.size()), 0, 0));
  }
};

// The tiles view of the test project (its traits in __init__.py: 16 x 16 icons, 2 rows, the styles value and gauge,
// the animations none, roll and flash for 1 s): everything an item gives, drawn plainly, so that the witness sees it.
class TestTilesView : public TilesView {
 public:
  static constexpr uint32_t kChangeMs = 1000;

  void render(Canvas &canvas, const TileItem &item, const ViewContext &ctx) override {
    canvas.clear(Rgb::hex(0x000818));
    if (item.icon != nullptr)
      draw_icon(canvas, 2, 2, *item.icon, item.shown_ms);
    canvas.text(22, 2, fonts::HUD_5, item.label.c_str(), Rgb::hex(0xffffff));
    for (size_t j = 0; j < item.rows.size() && j < 2; j++) {
      const TileRow &row = item.rows[j];
      const int y = 22 + int(j) * 18;
      const Rgb color = row.has_color ? row.color : Rgb::hex(0xc0c0c0);
      canvas.text(2, y, fonts::HUD_5, row.label.c_str(), Rgb::hex(0x808080));
      const std::string value = row.available ? row.text + (row.unit.empty() ? "" : " " + row.unit) : "--";
      const bool changing = row.change_age_ms < kChangeMs && row.on_change != "none";
      if (changing && row.on_change == "roll") {
        // The old value goes up and the new one comes from below, in a 9-pixel window.
        const int shift = int(row.change_age_ms * 9 / kChangeMs);
        canvas.text(60, y - shift, fonts::HUD_5, row.previous_text.c_str(), color);
        canvas.text(60, y + 9 - shift, fonts::HUD_5, value.c_str(), color);
      } else if (changing && row.on_change == "flash") {
        canvas.fill_rect(58, y - 1, 70, 9, row.change_age_ms / 250 % 2 == 0 ? Rgb::hex(0xffffff) : Rgb::hex(0x202020));
        canvas.text(60, y, fonts::HUD_5, value.c_str(), Rgb::hex(0x000000));
      } else {
        canvas.text(60, y, fonts::HUD_5, value.c_str(), color);
      }
      if (row.style == "gauge" && row.fraction_permille >= 0) {
        canvas.rect(130, y, 42, 7, Rgb::hex(0x404040));
        canvas.fill_rect(131, y + 1, row.fraction_permille * 40 / 1000, 5, color);
      }
      if (!row.detail.empty())
        canvas.text(canvas.width() - 2, y + 9, fonts::HUD_5, row.detail.c_str(), Rgb::hex(0x60a0ff), 1, Align::RIGHT);
      if (row.milestone_crossed && changing)
        canvas.rect(0, 0, canvas.width(), canvas.height(), Rgb::hex(0xffd000));
    }
    for (int k = 0; k < item.count; k++)
      canvas.fill_rect(canvas.width() / 2 - item.count * 3 + k * 6, canvas.height() - 3, 3, 2,
                       k == item.index ? Rgb::hex(0xffffff) : Rgb::hex(0x404040));
  }
};

// The media view of the test project: everything a player gives, drawn plainly, so that the witness sees it: its
// name, a mark of its state, the title scrolling from text_ms, the artist and the album, the position and the
// duration, a bar, page dots, and the volume's gauge for MediaView::kVolumeMs after it changed. Nothing playing: a
// grey frame and the time.
class TestMediaView : public MediaView {
 public:
  void render(Canvas &canvas, const MediaItem &item, const ViewContext &ctx) override {
    canvas.clear(Rgb::hex(0x100808));
    canvas.text(2, 1, fonts::HUD_5, item.name.c_str(), Rgb::hex(0x808080));
    static const Rgb kStates[] = {Rgb::hex(0x40d860), Rgb::hex(0xffb000), Rgb::hex(0x40a0ff), Rgb::hex(0x404040)};
    canvas.fill_rect(canvas.width() - 7, 1, 5, 5, kStates[int(item.state)]);
    const int scroll = int(item.text_ms / 50 % 96);
    canvas.text(2 - scroll, 11, fonts::HUD_5, item.title.c_str(), Rgb::hex(0xffffff));
    canvas.text(2, 21, fonts::HUD_5, item.artist.c_str(), Rgb::hex(0xc0c0c0));
    canvas.text(2, 31, fonts::HUD_5, item.album.c_str(), Rgb::hex(0x808080));
    const std::string position = time_text(item.position_ms) + "/" + time_text(item.duration_ms);
    canvas.text(2, 43, fonts::HUD_5, position.c_str(), Rgb::hex(0xffb000));
    if (item.duration_ms > 0 && item.position_ms >= 0)
      canvas.fill_rect(2, 53, int(item.position_ms * (canvas.width() - 4) / item.duration_ms), 3, Rgb::hex(0xffb000));
    for (int k = 0; k < item.count; k++)
      canvas.fill_rect(canvas.width() / 2 - item.count * 3 + k * 6, canvas.height() - 3, 3, 2,
                       k == item.index ? Rgb::hex(0xffffff) : Rgb::hex(0x404040));
    if (item.volume_age_ms < kVolumeMs) {
      canvas.fill_rect(40, 18, 100, 12, Rgb::hex(0x000000));
      canvas.rect(40, 18, 100, 12, item.muted ? Rgb::hex(0xff2020) : Rgb::hex(0xffffff));
      if (item.volume_permille >= 0)
        canvas.fill_rect(42, 20, item.volume_permille * 96 / 1000, 8, item.muted ? Rgb::hex(0x404040) : Rgb::hex(0x40d860));
    }
  }
  void render_idle(Canvas &canvas, const MediaIdle &idle, const ViewContext &ctx) override {
    canvas.clear();
    canvas.rect(0, 0, canvas.width(), canvas.height(), Rgb::hex(0x404040));
    canvas.text(4, 4, fonts::HUD_5, "NOTHING", Rgb::hex(0x808080));
    if (idle.clock.valid) {
      char text[16];
      std::snprintf(text, sizeof(text), "%02d:%02d", int(idle.clock.hour), int(idle.clock.minute));
      canvas.text(4, 20, fonts::HUD_5, text, Rgb::hex(0xffb000));
    }
  }

 private:
  // m:ss, or "-" when unknown.
  static std::string time_text(int64_t ms) {
    if (ms < 0)
      return "-";
    char text[24];
    std::snprintf(text, sizeof(text), "%d:%02d", int(ms / 60000), int(ms / 1000 % 60));
    return text;
  }
};

// Random dots that stay: the effect's state is its canvas, a late mirror has to replay it.
class SparksEffect : public Effect {
 public:
  const char *type() const override { return "sparks"; }
  void render(Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, Rng &rng) override {
    canvas.set(int(rng.next() % uint32_t(canvas.width())), int(rng.next() % uint32_t(canvas.height())),
               Rgb(uint8_t(rng.next()), uint8_t(rng.next()), uint8_t(rng.next())));
  }
};

class FillEffect : public Effect {
 public:
  explicit FillEffect(const Params &params) : color_(Rgb::hex(param_color(params, "color", 0x404040))) {}
  const char *type() const override { return "fill"; }
  void render(Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, Rng &rng) override { canvas.clear(color_); }

 private:
  Rgb color_;
};

// An icon the display compiles in (icon.h), named by its option `icon` (16 x 16): drawn at the centre on a dark
// ground, its frame chosen from the time; a red cross when the display does not have it.
class IconEffect : public Effect {
 public:
  explicit IconEffect(const Icon *icon) : icon_(icon) {}
  const char *type() const override { return "icon"; }
  void render(Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, Rng &rng) override {
    canvas.clear(Rgb::hex(0x101018));
    const int x = canvas.width() / 2 - 8, y = canvas.height() / 2 - 8;
    if (icon_ == nullptr) {
      canvas.line(x, y, x + 15, y + 15, Rgb::hex(0xff0000));
      canvas.line(x + 15, y, x, y + 15, Rgb::hex(0xff0000));
      return;
    }
    draw_icon(canvas, x, y, *icon_, now_ms);
  }

 private:
  const Icon *icon_;
};

// Capabilities: requires motion, uses light if present, and draws both (live): red = the acceleration along x (128 at
// rest), green = the illuminance, plus a dot from its generator. Without motion, the core's unavailable screen.
class TiltEffect : public Effect {
 public:
  const char *type() const override { return "tilt"; }
  EffectCapabilities capabilities() const override {
    const CapabilityMask motion = capability_bit(Capability::MOTION), light = capability_bit(Capability::LIGHT);
    return {motion, light, motion | light};
  }
  void draw_step(Canvas &canvas, const EffectContext &ctx) override {
    const float x = ctx.sensed.acceleration[0];
    canvas.clear(Rgb(uint8_t(std::lround(128 + 100 * x)), ctx.has(Capability::LIGHT) ? uint8_t(ctx.sensed.lux) : 0,
                     0x20));
    canvas.set(int(ctx.rng.next() % uint32_t(canvas.width())), int(ctx.rng.next() % uint32_t(canvas.height())),
               Rgb::hex(0xffffff));
  }
};

// A live effect with state (motion required and live): a dot that rolls with the tilt (its place and speed kept from
// step to step), a tap that throws it up, and a dot of its generator. It saves its state: a mirror follows it from a
// snapshot (zilloscope/live_state.h).
class RollEffect : public Effect {
 public:
  const char *type() const override { return "roll"; }
  EffectCapabilities capabilities() const override {
    const CapabilityMask motion = capability_bit(Capability::MOTION);
    return {motion, 0, motion};
  }
  void start(Canvas &canvas, Rng &rng) override {
    x_ = float(rng.below(uint32_t(canvas.width())));
    v_ = 0;
  }
  void draw_step(Canvas &canvas, const EffectContext &ctx) override {
    const float width = float(canvas.width() - 1);
    if (seen_ && ctx.sensed.taps != taps_)
      v_ += 3.0f;
    taps_ = ctx.sensed.taps;
    seen_ = true;
    v_ = (v_ - ctx.sensed.acceleration[0] * 0.3f) * 0.98f;
    x_ += v_;
    if (x_ < 0 || x_ > width) {
      x_ = x_ < 0 ? 0 : width;
      v_ = -v_ * 0.5f;
    }
    canvas.clear(Rgb(0, 0, 0x10));
    canvas.fill_rect(int(x_), 0, 2, canvas.height(), Rgb::hex(0xffcc00));
    canvas.set(int(ctx.rng.next() % uint32_t(canvas.width())), int(ctx.rng.next() % uint32_t(canvas.height())),
               Rgb::hex(0xffffff));
  }
  bool saves_state() const override { return true; }
  void save_state(StateWriter &out) const override {
    out.f32(x_);
    out.f32(v_);
    out.u32(taps_);
    out.u8(seen_ ? 1 : 0);
  }
  bool load_state(StateReader &in) override {
    x_ = in.f32();
    v_ = in.f32();
    taps_ = in.u32();
    seen_ = in.u8() != 0;
    return in.ok();
  }

 private:
  float x_{0}, v_{0};
  uint32_t taps_{0};
  bool seen_{false};
};

// Capabilities: uses the SD card if present, without drawing its values (mirrored): dots that stay, blue with the
// card, red without; its state is its canvas, so a mirror has to replay it with the presence the device had.
class GlowEffect : public Effect {
 public:
  const char *type() const override { return "glow"; }
  EffectCapabilities capabilities() const override { return {0, capability_bit(Capability::SD), 0}; }
  void draw_step(Canvas &canvas, const EffectContext &ctx) override {
    const uint8_t level = uint8_t(64 + ctx.rng.next() % 192);
    canvas.set(int(ctx.rng.next() % uint32_t(canvas.width())), int(ctx.rng.next() % uint32_t(canvas.height())),
               ctx.has(Capability::SD) ? Rgb(0, 0, level) : Rgb(level, 0, 0));
  }
};

void test_project_register(Registry &registry);

}  // namespace zilloscope_test
