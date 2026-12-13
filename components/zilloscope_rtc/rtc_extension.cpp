#include "rtc_extension.h"

#include <memory>

#include "../zilloscope/registry.h"

namespace zilloscope {

void rtc_extension_register(Registry &registry) {
  registry.extensions().add<RtcExtension>("rtc");
}

}  // namespace zilloscope
