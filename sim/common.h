#pragma once
// What the simulated device (sim/port) and the page's mirror (sim/mirror) do the same way: start the controller of
// the compiled configuration, and read the wall time the server or the page gives.
#include <memory>

#include "controller.h"
#include "zilloscope_config.h"

namespace zilloscope {

// The controller of the compiled configuration (tools/gen_config.py), its types registered: the device's, and the test
// bench's others (register_lab_types). Not set up yet: each module does that its own way.
inline std::unique_ptr<Controller> make_controller(Registry &registry, const ControllerConfig &config) {
  zilloscope_config::register_types(registry);
  zilloscope_config::register_lab_types(registry);  // the test bench's other types (not the device's)
  std::unique_ptr<Controller> controller(new Controller(config, registry));
  zilloscope_config::configure(*controller);
  return controller;
}

// The wall time the server gives (zs_set_time) or the page (zsm_set_time): always valid.
inline WallClock wall_clock(int year, int month, int day, int weekday, int hour, int minute, int second,
                            int utc_offset_min) {
  WallClock clock;
  clock.valid = true;
  clock.utc_offset_min = int16_t(utc_offset_min);
  clock.year = int16_t(year);
  clock.month = int8_t(month);
  clock.day = int8_t(day);
  clock.weekday = int8_t(weekday);
  clock.hour = int8_t(hour);
  clock.minute = int8_t(minute);
  clock.second = int8_t(second);
  return clock;
}

}  // namespace zilloscope
