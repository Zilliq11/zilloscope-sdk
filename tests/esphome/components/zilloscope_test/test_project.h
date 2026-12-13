#pragma once
// Test project of the core, valid at any size: one screen per slot, a notification screen, a clock view, a weather
// view, a tiles view, a media view, a flights view and its effects (some of them using capabilities, one drawing a compiled icon). Each draws something that depends on its inputs and its
// generator (and its name in clear), so that a frame tells which screen drew it and whether a mirror follows the
// device. Used by the native tests (tests/test_project.h) and by the test display tests/esphome/devices/testbed.yaml.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "../zilloscope/controller.h"
#include "../zilloscope/value_format.h"
#include "../zilloscope_fonts/fonts.h"
#include "../zilloscope_mode_flights/radar.h"
#include "../zilloscope_mode_clock/clock_mode.h"
#include "../zilloscope_mode_flights/flights_mode.h"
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

// A dot at a random place, its two draws in a fixed order. The arguments of one call are evaluated in an order C++
// leaves open: GCC takes them right to left on x86-64 and left to right on ARM, so canvas.set(rng() % w, rng() % h)
// put the dot elsewhere on each (the testbed's witness on GitHub's ARM runner, plan arm64 A3). The order kept is
// x86-64's, the one the witnesses were recorded with: y first, then x (and a colour's channels last to first).
inline void random_dot(Canvas &canvas, Rng &rng, Rgb color) {
  const int y = int(rng.next() % uint32_t(canvas.height()));
  const int x = int(rng.next() % uint32_t(canvas.width()));
  canvas.set(x, y, color);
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
    random_dot(canvas, ctx.rng, Rgb::hex(0xffffff));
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
  // m:ss (h:mm:ss from an hour), or "-" when unknown.
  static std::string time_text(int64_t ms) { return ms < 0 ? "-" : zilloscope::clock_text(ms / 1000); }
};

// The flights view of the test project: the radar kit on a 64 x 64 radar at the left (rings, the sweep, each
// aircraft by its heading with its wake and afterglow, those beyond the radius on its edge, the tracked one in gold),
// and at the right the card shown, composed with the mode's transition from the one leaving: its place among the
// cards, the callsign, the route, the altitude, the distance, the closest approach. The state, the age and the time
// a limited source resumes in the corner; the states without aircraft as words.
class TestFlightsView : public FlightsView {
 public:
  static constexpr uint32_t kTurnMs = 4000;

  void render(Canvas &canvas, const FlightsSky &sky, const ViewContext &ctx) override {
    canvas.clear(Rgb::hex(0x000804));
    const int cx = 32, cy = 32, radius = 30;
    const int arm = radar_arm(ctx.now_ms, kTurnMs);
    radar_trail(canvas, cx, cy, radius, arm, 60, Rgb::hex(0x0c3a18));
    radar_rings(canvas, cx, cy, radius, 2, Rgb::hex(0x0f2a15), Rgb::hex(0x1c4a26));
    radar_arm_line(canvas, cx, cy, radius, arm, Rgb::hex(0x30c050));
    canvas.set(cx, cy, Rgb::hex(0x9fbf6f));
    for (size_t i = 0; i < sky.planes.size(); i++) {
      const FlightsPlane &plane = sky.planes[i];
      const Rgb color = plane.aircraft->emergency ? Rgb::hex(0xff2a2a)
                        : plane.tracked           ? Rgb::hex(0xffcc33)
                                                  : Rgb::hex(0x8ec8ff);
      const RadarPoint at = radar_point(cx, cy, radius, int64_t(sky.radius_km) * 1000, plane.position.east_m,
                                        plane.position.north_m);
      const RadarPoint edge = radar_edge(cx, cy, radius, at);
      if (edge.x != at.x || edge.y != at.y) {
        canvas.set(edge.x, edge.y, scale(color, 150));
        continue;
      }
      const Rgb lit = scale(color, radar_afterglow(arm, plane.bearing_deg, 100));
      if (plane.aircraft->track >= 0)
        radar_wake(canvas, at.x, at.y, plane.aircraft->track, 3, 7, scale(lit, 128));
      radar_plane(canvas, at.x, at.y, flights::heading8(plane.aircraft->track < 0 ? 0 : plane.aircraft->track), lit);
    }
    const char *word = state_word(sky);
    if (word != nullptr)
      canvas.text(100, 24, fonts::HUD_5, word, Rgb::hex(0xffb000));
    char corner[40];
    std::snprintf(corner, sizeof(corner), "%s %ds", kStates[int(sky.state)], int(sky.age_ms < 0 ? -1 : sky.age_ms / 1000));
    canvas.text(canvas.width() - 2, 1, fonts::HUD_5, corner, Rgb::hex(0x606060), 1, Align::RIGHT);
    if (sky.resume_minute >= 0) {
      std::snprintf(corner, sizeof(corner), "UNTIL %02d:%02d", sky.resume_minute / 60, sky.resume_minute % 60);
      canvas.text(canvas.width() - 2, canvas.height() - 7, fonts::HUD_5, corner, Rgb::hex(0xff8c1a), 1, Align::RIGHT);
    }
    if (sky.card < 0)
      return;
    // The card fills its rectangle (card() clears its canvas): drawn on a canvas of its size, copied into it; during
    // a transition, both composed there (item_rotation.h)
    const int width = canvas.width() - 66, height = canvas.height() - 18;
    transition_.render(canvas, 66, 9, width, height, sky.card_rotation(), sky.card_since_ms - sky.dwell_ms,
                       sky.transition_ms, [&](Canvas &target, int x, int y, int index, uint64_t) {
                         if (&target != &canvas) {
                           card(target, sky, index);
                           return;
                         }
                         if (!scratch_ || scratch_->width() != width || scratch_->height() != height)
                           scratch_.reset(new Canvas(uint16_t(width), uint16_t(height)));
                         card(*scratch_, sky, index);
                         canvas.blit(*scratch_, x, y);
                       });
  }

 private:
  static constexpr const char *kStates[] = {"WAIT", "OK", "ERR", "LIM", "OFF", "OLD"};

  static const char *state_word(const FlightsSky &sky) {
    switch (sky.state) {
      case FlightsState::WAITING:
        return "LOOKING";
      case FlightsState::OFF:
        return "PAUSED";
      case FlightsState::STALE:
        return "NO FRESH DATA";
      default:
        return sky.planes.empty() ? "NO PLANES" : nullptr;
    }
  }

  // A card: its place among the cards, then the aircraft's fields, one per line.
  static void card(Canvas &canvas, const FlightsSky &sky, int index) {
    canvas.clear(Rgb::hex(0x101018));
    const FlightsPlane &plane = sky.planes[size_t(sky.cards[size_t(index)])];
    const flights::Aircraft &a = *plane.aircraft;
    char line[48];
    std::snprintf(line, sizeof(line), "%d/%d %s", index + 1, int(sky.cards.size()),
                  a.callsign.empty() ? a.hex.c_str() : a.callsign.c_str());
    canvas.text(1, 1, fonts::HUD_5, line, plane.tracked ? Rgb::hex(0xffcc33) : Rgb::hex(0xffffff));
    std::snprintf(line, sizeof(line), "%s > %s %s", a.from.c_str(), a.to.c_str(), a.type.c_str());
    canvas.text(1, 10, fonts::HUD_5, line, Rgb::hex(0xc0c0c0));
    if (a.ground)
      std::snprintf(line, sizeof(line), "GROUND");
    else
      std::snprintf(line, sizeof(line), "%d FT", int(a.altitude_ft == flights::kNoAltitude ? -1 : a.altitude_ft));
    canvas.text(1, 19, fonts::HUD_5, line, Rgb::hex(0xffb000));
    static const char *const kCompass[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    std::snprintf(line, sizeof(line), "%d.%d KM %s", int(plane.distance_m / 1000), int(plane.distance_m / 100 % 10),
                  kCompass[flights::compass8(plane.position)]);
    canvas.text(1, 28, fonts::HUD_5, line, Rgb::hex(0x9fbf6f));
    if (plane.approach.known && plane.approach.time_ms > 0 && plane.approach.miss_m < 2000) {
      std::snprintf(line, sizeof(line), "OVER IN %d S", int(plane.approach.time_ms / 1000));
      canvas.text(1, 37, fonts::HUD_5, line, Rgb::hex(0x40ff70));
    }
  }

  TransitionCanvases transition_;   // the cards' transition
  std::unique_ptr<Canvas> scratch_;  // a card drawn on the screen: on a canvas of its own first
};

// Random dots that stay: the effect's state is its canvas, a late mirror has to replay it.
class SparksEffect : public Effect {
 public:
  const char *type() const override { return "sparks"; }
  void render(Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, Rng &rng) override {
    const uint8_t blue = uint8_t(rng.next()), green = uint8_t(rng.next()), red = uint8_t(rng.next());
    random_dot(canvas, rng, Rgb(red, green, blue));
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
    random_dot(canvas, ctx.rng, Rgb::hex(0xffffff));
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
    random_dot(canvas, ctx.rng, Rgb::hex(0xffffff));
  }
  bool saves_state() const override { return true; }
  void save_state(ByteWriter &out) const override {
    out.f32(x_);
    out.f32(v_);
    out.u32(taps_);
    out.u8(seen_ ? 1 : 0);
  }
  bool load_state(ByteReader &in) override {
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
    random_dot(canvas, ctx.rng, ctx.has(Capability::SD) ? Rgb(0, 0, level) : Rgb(level, 0, 0));
  }
};

void test_project_register(Registry &registry);

}  // namespace zilloscope_test
