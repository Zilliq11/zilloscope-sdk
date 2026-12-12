#include "screens.h"

#include <memory>

#include "clock_view.h"
#include "notification.h"
#include "offline.h"
#include "ota_stream.h"
#include "splash.h"
#include "waiting.h"
#include "weather_view.h"

namespace megazillo {

using namespace zilloscope;

void megazillo_screens_register(Registry &registry) {
  auto &screens = registry.screens();
  screens.add<SplashScreen>("megazillo_splash");
  screens.add<WaitingScreen>("megazillo_waiting");
  screens.add<OtaScreen>("megazillo_ota");
  screens.add<StreamWaitingScreen>("megazillo_stream_waiting");
  screens.add<StreamRemoteScreen>("megazillo_stream_remote");
  screens.add<OfflineScreen>("megazillo_offline");
  registry.notifications().add<NotificationScreen>("megazillo_notification");
  registry.views<zilloscope::ClockView>().add<ClockView>("megazillo_clock");
  registry.views<zilloscope::WeatherView>().add<WeatherView>("megazillo_weather");
}

}  // namespace megazillo
