#include "sd_extension.h"

#include <memory>

#include "../zilloscope/registry.h"

namespace zilloscope {

void sd_extension_register(Registry &registry) {
  registry.extensions().add<SdExtension>("sd");
}

}  // namespace zilloscope
