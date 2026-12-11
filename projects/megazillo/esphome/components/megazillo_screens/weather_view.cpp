#include "weather_view.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

#include "../zilloscope/value_format.h"
#include "../zilloscope_fonts/fonts.h"
#include "style.h"
#include "weather_icons.h"

namespace megazillo {

using namespace zilloscope;

void WeatherView::render(Canvas &canvas, const WeatherData &weather, const ViewContext &ctx) {
  const uint64_t now_ms = ctx.now_ms;
  canvas.clear();
  const std::string &condition = weather.condition;
  draw_weather_icon(canvas, 32, 30, condition, now_ms);
  const float temperature = weather.temperature;
  char text[32];
  if (std::isnan(temperature)) {
    canvas.text(128, 18, fonts::PIXELMIX_8, "NO WEATHER DATA", kDimKhaki, 1, Align::CENTER);
  } else {
    std::snprintf(text, sizeof(text), "%d\xc2\xb0", int(std::lround(temperature)));
    canvas.text(128, 6, fonts::PRESS_START_8, text, kAmber, 3, Align::CENTER);
  }
  std::string label = upper_text(condition.empty() ? std::string("--") : condition);
  for (auto &c : label)
    c = c == '-' ? ' ' : c;
  if (label == "PARTLYCLOUDY")
    label = "PARTLY CLOUDY";
  canvas.text(128, 36, fonts::PIXELMIX_8, label.c_str(), kKhaki, 1, Align::CENTER);
  const float low = weather.low, high = weather.high;
  if (!std::isnan(low) && !std::isnan(high)) {
    std::snprintf(text, sizeof(text), "LOW %d\xc2\xb0  HIGH %d\xc2\xb0", int(std::lround(low)),
                  int(std::lround(high)));
    canvas.text(128, 48, fonts::PIXELMIX_8, text, kDimKhaki, 1, Align::CENTER);
  }
  draw_color_line(canvas, canvas.height() - 2, 2, now_ms);
}

}  // namespace megazillo
