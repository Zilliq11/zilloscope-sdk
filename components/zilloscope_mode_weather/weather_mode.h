#pragma once
// The "weather" mode: a Home Assistant weather entity, drawn by a view of the project (WeatherView). Options:
// view (the view's type), entity (weather.*: condition from its state, temperature from its attribute), optionally
// low_entity and high_entity (sensors of the day's low and high), then whatever the view reads. Its inputs are
// stored under the mode's name: "<name>.condition", "<name>.temperature", "<name>.low", "<name>.high".
#include <cmath>
#include <memory>
#include <string>

#include "../zilloscope/mode.h"
#include "../zilloscope/registry.h"

namespace zilloscope {

// Home Assistant's weather conditions (the states of a weather entity), for the views' icons: they switch on this
// enum, so that a condition one of them forgets is a compiler warning, not a silent default.
enum class WeatherCondition {
  UNKNOWN,  // empty, or a state Home Assistant does not list
  CLEAR_NIGHT,
  CLOUDY,
  EXCEPTIONAL,
  FOG,
  HAIL,
  LIGHTNING,
  LIGHTNING_RAINY,
  PARTLYCLOUDY,
  POURING,
  RAINY,
  SNOWY,
  SNOWY_RAINY,
  SUNNY,
  WINDY,
  WINDY_VARIANT,
};
// "sunny", "clear-night"... as Home Assistant names them.
WeatherCondition weather_condition_from_name(const std::string &name);

struct WeatherData {
  std::string condition;  // Home Assistant condition ("sunny", "partlycloudy"...), empty if unknown
  float temperature{NAN};  // NAN if unknown, like low and high
  float low{NAN};
  float high{NAN};
};

class WeatherView {
 public:
  static constexpr const char *kViewKind = "weather";
  virtual ~WeatherView() = default;
  virtual void render(Canvas &canvas, const WeatherData &weather, const ViewContext &ctx) = 0;
};

class WeatherMode : public Mode {
 public:
  WeatherMode(std::unique_ptr<WeatherView> view, const Params &params);
  const char *type() const override { return "weather"; }
  void render(Canvas &canvas, const ModeContext &ctx) override;
  std::vector<InputSpec> inputs() const override;

 private:
  std::unique_ptr<WeatherView> view_;
  std::string entity_, low_entity_, high_entity_;
  void named() override;
  // The input keys, "<name>.condition"..., made once named.
  enum Key { CONDITION, TEMPERATURE, LOW, HIGH, KEY_COUNT };
  std::string keys_[KEY_COUNT];
};

void zilloscope_mode_weather_register(Registry &registry);

}  // namespace zilloscope
