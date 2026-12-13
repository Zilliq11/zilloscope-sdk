#pragma once
// The rtc capability's extension (extension.h), declared in this component's __init__.py. Platform-free: the binding
// to hardware is rtc_esphome.h. Its setup assistant (rtc_setup.h) checks the RTC chip and writes the time into
// it; the binding (or the simulator) serves its requests.
#include "../zilloscope/extension.h"
#include "rtc_setup.h"

namespace zilloscope {

class Registry;

class RtcExtension : public Extension {
 public:
  RtcExtension() : Extension("rtc") {}
  SetupProcedure *setup() override { return &procedure_; }
  RtcProcedure &procedure() { return procedure_; }

 private:
  RtcProcedure procedure_;
};

// Registers the extension's implementation under its name, "rtc". On the device, the binding calls it (a capability
// enabled but not bound has none); the simulator and the mirrors, for a display that enables it.
void rtc_extension_register(Registry &registry);

}  // namespace zilloscope
