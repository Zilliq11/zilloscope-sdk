#include "mic_extension.h"

#include <memory>

#include "../zilloscope/registry.h"

namespace zilloscope {

void mic_extension_register(Registry &registry) {
  registry.extensions().add<MicExtension>("mic");
}

}  // namespace zilloscope
