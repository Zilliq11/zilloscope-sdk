#include "presence_extension.h"

#include <memory>

#include "../zilloscope/registry.h"

namespace zilloscope {

PresenceExtension::PresenceExtension(const Params &params)
    : Extension("presence"), procedure_(uint32_t(param_int(params, "absent_off_ms", 0))) {}

void PresenceExtension::on_step(const StepContext &context, StepRequests &requests) {
  const uint32_t absent_off_ms = procedure_.absent_off_ms();
  if (absent_off_ms == 0)
    return;
  const CapabilityMask bit = capability_bit(Capability::PRESENCE);
  // The assistant running: the user walks out to check the sensor, nothing darkens (counted again from its end)
  if (procedure_.running(context.step) || !(context.present & bit) || !(context.was_present & bit) ||
      context.sensed.presence) {
    last_seen_step_ = context.step;
    off_ = false;
  } else if (uint64_t(context.step - last_seen_step_) * kStepMs >= absent_off_ms) {
    off_ = context.display_on;  // switched off by hand: not this rule's darkness (nothing to wake)
  }
  requests.off = requests.off || off_;
}

void PresenceExtension::on_display_power(bool on, const StepContext &context) {
  if (on) {  // switched on by hand while nobody is there: lit, and the absence counted from now
    off_ = false;
    last_seen_step_ = context.step;
  }
}

void presence_extension_register(Registry &registry) {
  registry.extensions().add<PresenceExtension>("presence");
}

}  // namespace zilloscope
