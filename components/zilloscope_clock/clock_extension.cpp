#include "clock_extension.h"

#include <memory>

#include "../zilloscope/registry.h"

namespace zilloscope {

void clock_extension_register(Registry &registry) {
  registry.extensions().add<ClockExtension>("clock");
}

}  // namespace zilloscope
