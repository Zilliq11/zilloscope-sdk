#include "speaker_extension.h"

#include <memory>

#include "../zilloscope/registry.h"

namespace zilloscope {

SpeakerExtension::SpeakerExtension(const Params &params)
    : Extension("speaker"),
      notifications_(uint32_t(param_int(params, "notifications", 0))),
      quiet_from_min_(int(param_int(params, "quiet_from_min", -1))),
      quiet_to_min_(int(param_int(params, "quiet_to_min", -1))),
      procedure_(notifications_) {}

void SpeakerExtension::on_step(const StepContext &context, StepRequests &requests) {
  const std::string trial = procedure_.take_trial();
  if (!trial.empty())
    requests.events.emplace_back(EventKind::SOUND, trial);
}

bool SpeakerExtension::quiet_hours(const WallClock &clock) const {
  const int from = quiet_from_min_, to = quiet_to_min_;
  if (from < 0 || to < 0 || from == to || !clock.valid)
    return false;
  const int now = clock.hour * 60 + clock.minute;
  return from < to ? now >= from && now < to : now >= from || now < to;
}

bool SpeakerExtension::sounds(size_t type, const StepContext &context) const {
  return (context.present & capability_bit(Capability::SPEAKER)) && (notifications_ >> type & 1) &&
         !quiet_hours(context.clock);
}

void speaker_extension_register(Registry &registry) {
  registry.extensions().add<SpeakerExtension>("speaker");
}

}  // namespace zilloscope
