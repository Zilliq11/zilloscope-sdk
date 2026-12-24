#pragma once
// Test bench of the simulator page: a definition changed while running (Controller::redefine_effect, set_screen,
// redefine_mode), applied the same way by the simulated device (sim/port) and by the page's mirror (sim/mirror), so
// that the mirror keeps rendering what the device renders.
#include <string>

#include "arguments.h"
#include "controller.h"

namespace zilloscope {

// kind: "effect", "screen" (name = the slot, "notification" included) or "mode"; params: "key=value" lines (arguments.h).
inline bool apply_lab(Controller &controller, const std::string &kind, const std::string &name,
                      const std::string &type, const char *params_text) {
  const Params params = parse_arguments(params_text);
  if (kind == "effect")
    return controller.redefine_effect(name, type, params);
  if (kind == "screen")
    return controller.set_screen(name, type, params);
  if (kind == "mode")
    return controller.redefine_mode(name, type, params);
  return false;
}

}  // namespace zilloscope
