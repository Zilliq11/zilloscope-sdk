#include "core.h"

namespace zilloscope {

void zilloscope_register(Registry &registry) {
  registry.modes().add<EffectsMode>("effects");
}

}  // namespace zilloscope
