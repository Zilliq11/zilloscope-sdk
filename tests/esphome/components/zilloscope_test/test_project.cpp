#include "test_project.h"

namespace zilloscope_test {

void test_project_register(Registry &registry) {
  registry.screens().add<TestScreen>("test_screen");
  registry.notifications().add<TestNotification>("test_notification");
  registry.views<ClockView>().add<TestClockView>("test_clock");
  registry.views<WeatherView>().add<TestWeatherView>("test_weather");
  registry.views<TilesView>().add<TestTilesView>("test_tiles");
  registry.views<MediaView>().add<TestMediaView>("test_media");
  registry.views<FlightsView>().add<TestFlightsView>("test_flights");
  registry.effects().add<SparksEffect>("sparks");
  registry.effects().add<FillEffect>("fill");
  registry.effects().add<TiltEffect>("tilt");
  registry.effects().add<GlowEffect>("glow");
  registry.effects().add<RollEffect>("roll");
  registry.effects().add("icon", [](const Params &p, Registry &r) -> std::unique_ptr<Effect> {
    return std::unique_ptr<Effect>(new IconEffect(r.icons().find(param_text(p, "icon"))));
  });
}

}  // namespace zilloscope_test
