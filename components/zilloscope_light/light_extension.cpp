#include "light_extension.h"

#include <algorithm>
#include <memory>

#include "../zilloscope/registry.h"

namespace zilloscope {

namespace {
AutoBrightness yaml_curve(const Params &params) {
  AutoBrightness curve;
  parse_auto_brightness(param_text(params, "curve"), curve);
  return curve;
}
}  // namespace

LightExtension::LightExtension(const Params &params) : Extension("light"), procedure_(yaml_curve(params)) {}

void LightExtension::on_step(const StepContext &context, StepRequests &requests) {
  // The assistant running: the brightness its slider sets, the curve left as it is
  const float preview = procedure_.preview(context.step);
  if (preview >= 0) {
    requests.brightness_limit = std::min(requests.brightness_limit, preview);
    return;
  }
  if (curve_number_ != procedure_.curve_number()) {  // a curve learned, or the YAML's again: followed from now
    curve_number_ = procedure_.curve_number();
    follower_.reset();
  }
  const AutoBrightness &curve = procedure_.curve();
  if (curve.count == 0)
    return;
  if (context.present & capability_bit(Capability::LIGHT))
    follower_.step(curve, context.sensed.lux, kStepMs);
  else
    follower_.reset();
  requests.brightness_limit = std::min(requests.brightness_limit, follower_.limit());
}

void light_extension_register(Registry &registry) {
  registry.extensions().add<LightExtension>("light");
}

}  // namespace zilloscope
