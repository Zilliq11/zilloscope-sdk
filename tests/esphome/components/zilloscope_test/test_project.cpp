#include "test_project.h"

namespace zilloscope_test {

void test_project_register(Registry &registry) {
  registry.screens().add("test_screen", [](const Params &p, Registry &) -> std::unique_ptr<Screen> {
    return std::unique_ptr<Screen>(new TestScreen(p));
  });
  registry.notifications().add("test_notification", [](const Params &, Registry &) {
    return std::unique_ptr<NotificationScreen>(new TestNotification());
  });
  registry.views<ClockView>().add("test_clock", [](const Params &, Registry &) {
    return std::unique_ptr<ClockView>(new TestClockView());
  });
  registry.views<WeatherView>().add("test_weather", [](const Params &, Registry &) {
    return std::unique_ptr<WeatherView>(new TestWeatherView());
  });
  registry.views<TilesView>().add("test_tiles", [](const Params &, Registry &) {
    return std::unique_ptr<TilesView>(new TestTilesView());
  });
  registry.views<MediaView>().add("test_media", [](const Params &, Registry &) {
    return std::unique_ptr<MediaView>(new TestMediaView());
  });
  registry.views<FlightsView>().add("test_flights", [](const Params &, Registry &) {
    return std::unique_ptr<FlightsView>(new TestFlightsView());
  });
  registry.effects().add("sparks", [](const Params &, Registry &) {
    return std::unique_ptr<Effect>(new SparksEffect());
  });
  registry.effects().add("fill", [](const Params &p, Registry &) -> std::unique_ptr<Effect> {
    return std::unique_ptr<Effect>(new FillEffect(p));
  });
  registry.effects().add("tilt", [](const Params &, Registry &) { return std::unique_ptr<Effect>(new TiltEffect()); });
  registry.effects().add("glow", [](const Params &, Registry &) { return std::unique_ptr<Effect>(new GlowEffect()); });
  registry.effects().add("roll", [](const Params &, Registry &) { return std::unique_ptr<Effect>(new RollEffect()); });
  registry.effects().add("icon", [](const Params &p, Registry &r) -> std::unique_ptr<Effect> {
    return std::unique_ptr<Effect>(new IconEffect(r.icons().find(param_text(p, "icon"))));
  });
}

}  // namespace zilloscope_test
