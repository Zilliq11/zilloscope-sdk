#include "screens.h"
#include "style.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../zilloscope_fonts/fonts.h"
#include "clock_view.h"
#include "notification.h"
#include "offline.h"
#include "ota_stream.h"
#include "splash.h"
#include "waiting.h"
#include "weather_icons.h"
#include "../zilloscope_mode_weather/weather_mode.h"

namespace zillominee {

using namespace zilloscope;

namespace {


// Weather: the animated icon (Megazillo's set, redrawn for the Zillominee) on the left, the temperature on the right,
// over it. Options:
// - speed: pace of the icons' animation, 1 = Megazillo's (default 2);
// - temp_colors: the temperature's colour by steps, "below:#rrggbb;...;:#rrggbb" (ascending, the last one without a
//   threshold for the warmest), the shown (rounded) value compared; default below.
class WeatherView : public zilloscope::WeatherView {
 public:
  explicit WeatherView(const Params &params)
      : pace_(params, "speed", 2.0f),
        steps_(parse_steps(param_text(params, "temp_colors", kDefaultSteps))) {
    if (steps_.empty())
      steps_ = parse_steps(kDefaultSteps);
  }

  void render(Canvas &canvas, const WeatherData &weather, const ViewContext &ctx) override {
    canvas.clear();
    draw_weather_icon(canvas, kIconX, kIconY, weather.condition,
                      pace_.at(ctx.now_ms));
    char text[12];
    Rgb color = kUnknown;
    if (std::isnan(weather.temperature)) {
      std::snprintf(text, sizeof(text), "--");
    } else {
      const long shown = std::lround(weather.temperature);
      std::snprintf(text, sizeof(text), "%ld\xc2\xb0", shown);
      color = color_of(shown);
    }
    // Centred on kTempX, moved left when too wide (-18°), up to the right edge.
    const int width = text_width(fonts::HUD_5, text);
    const int left = std::min(kTempX - width / 2, canvas.width() - width);
    // In front of the icon, which may cross it (wind, a wide cloud): its lit pixels only, the icon showing between
    // them (a black outline hid the cloud).
    canvas.text(left, kTempY, fonts::HUD_5, text, color, 1, Align::LEFT);
    style::color_line(canvas, canvas.height() - 1, ctx.now_ms, 80);
  }

 private:
  struct Step {
    bool open;  // the last step: no threshold
    float below;
    Rgb color;
  };
  // Freezing violet, cold cyan, mild green, warm yellow, hot orange, very hot red.
  static constexpr const char *kDefaultSteps = "0:#a271ff;10:#61d3e3;20:#71e392;25:#ebd320;30:#ff7930;:#ff3c28";
  static constexpr Rgb kUnknown = Rgb::hex(0x61d3e3);
  static constexpr int kIconX = 10, kIconY = 11;
  static constexpr int kTempX = 28, kTempY = 8;

  static std::vector<Step> parse_steps(const std::string &text) {
    std::vector<Step> steps;
    size_t start = 0;
    while (start <= text.size()) {
      const size_t end = std::min(text.find(';', start), text.size());
      const std::string item = text.substr(start, end - start);
      const size_t colon = item.find(':');
      if (colon != std::string::npos) {
        const std::string threshold = item.substr(0, colon), hex = item.substr(colon + 1);
        const uint32_t value = uint32_t(std::strtoul(hex.c_str() + (hex[0] == '#' ? 1 : 0), nullptr, 16));
        steps.push_back({threshold.empty(), threshold.empty() ? 0 : std::strtof(threshold.c_str(), nullptr),
                         Rgb::hex(value & 0xFFFFFF)});
      }
      start = end + 1;
    }
    return steps;
  }

  Rgb color_of(long shown) const {
    for (const auto &step : steps_)
      if (step.open || float(shown) < step.below)
        return step.color;
    return steps_.back().color;
  }

  zilloscope::fx::Pace pace_;  // the speed option (2: the icons twice as fast as Megazillo's)
  std::vector<Step> steps_;
};

template<class T> std::unique_ptr<T> owned(T *value) { return std::unique_ptr<T>(value); }

}  // namespace

void zillominee_screens_register(Registry &registry) {
  auto &screens = registry.screens();
  screens.add("zillominee_splash", [](const Params &, Registry &) -> std::unique_ptr<Screen> {
    return owned<Screen>(new SplashScreen());
  });
  screens.add("zillominee_waiting", [](const Params &, Registry &) -> std::unique_ptr<Screen> {
    return owned<Screen>(new WaitingScreen());
  });
  screens.add("zillominee_ota", [](const Params &, Registry &) -> std::unique_ptr<Screen> {
    return owned<Screen>(new OtaScreen());
  });
  screens.add("zillominee_stream_waiting", [](const Params &, Registry &) -> std::unique_ptr<Screen> {
    return owned<Screen>(new StreamWaitingScreen());
  });
  screens.add("zillominee_stream_remote", [](const Params &, Registry &) -> std::unique_ptr<Screen> {
    return owned<Screen>(new StreamRemoteScreen());
  });
  screens.add("zillominee_offline", [](const Params &params, Registry &) -> std::unique_ptr<Screen> {
    return owned<Screen>(new OfflineScreen(params));
  });
  registry.notifications().add("zillominee_notification", [](const Params &params, Registry &) {
    return owned<zilloscope::NotificationScreen>(new NotificationScreen(params));
  });
  registry.views<zilloscope::ClockView>().add("zillominee_clock", [](const Params &params, Registry &) {
    return owned<zilloscope::ClockView>(new ClockView(params));
  });
  registry.views<zilloscope::WeatherView>().add("zillominee_meteo", [](const Params &params, Registry &) {
    return owned<zilloscope::WeatherView>(new WeatherView(params));
  });
}

}  // namespace zillominee
