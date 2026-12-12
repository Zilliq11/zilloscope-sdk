#include "presence_setup.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../zilloscope/extension.h"

namespace zilloscope {

namespace {
std::string duration_text(uint32_t ms) {
  char text[24];
  const double s = ms / 1000.0;
  if (s < 60)
    std::snprintf(text, sizeof(text), "%.0f s", s);
  else if (s < 3600)
    std::snprintf(text, sizeof(text), "%g min", std::round(s / 6.0) / 10.0);
  else
    std::snprintf(text, sizeof(text), "%g h", std::round(s / 360.0) / 10.0);
  return text;
}
}  // namespace

std::string presence_delay_text(uint32_t ms) { return ms == 0 ? "never" : duration_text(ms); }

PresenceProcedure::PresenceProcedure(uint32_t yaml_ms) : yaml_ms_(yaml_ms), delay_ms_(yaml_ms) {
  info_.title = "PRESENCE";
  info_.version = 1;
  info_.results = {"after"};
  SetupStepInfo step;
  step.instruction = "WALK OUT, COME BACK";
  step.values = {{"sensor", "Sensor", ""}, {"since", "For", ""}, {"check", "Check", ""}, {"after", "Dark after", ""}};
  SetupControl slider;
  slider.kind = SetupControl::Kind::SLIDER;
  slider.key = "minutes";
  slider.label = "Minutes (0: never)";
  slider.min = 0;
  slider.max = kMaxMinutes;
  slider.step = 0.5f;
  step.controls = {slider};
  info_.steps = {step};
}

void PresenceProcedure::begin(const StepContext &context) {
  session_ = true;
  last_step_ = context.step;
  minutes_ = float(delay_ms_) / 60000.0f;
  known_ = someone_ = left_ = back_ = false;
  changed_step_ = context.step;
}

void PresenceProcedure::on_step(size_t, const StepContext &context, SetupValues &live) {
  last_step_ = context.step;
  const bool known = (context.present & capability_bit(Capability::PRESENCE)) != 0;
  const bool someone = known && context.raw.presence;
  if (known != known_ || someone != someone_) {
    if (known && known_ && !someone && someone_)
      left_ = true;
    if (known && known_ && someone && !someone_ && left_)
      back_ = true;
    known_ = known;
    someone_ = someone;
    changed_step_ = context.step;
  }
  live["sensor"] = !known ? "no state" : someone ? "someone there" : "nobody";
  live["since"] = duration_text((context.step - changed_step_) * kStepMs);
  live["check"] = back_ ? "seen leaving and coming back" : left_ ? "seen leaving: come back" : "walk out";
  char minutes[16];
  std::snprintf(minutes, sizeof(minutes), "%g", double(minutes_));
  live["minutes"] = minutes;  // the slider's start
  live["after"] = presence_delay_text(uint32_t(std::lround(minutes_ * 60000.0f)));
}

void PresenceProcedure::on_command(size_t, const std::string &key, const std::string &value) {
  if (key == "minutes")  // within its slider's bounds (setup.h)
    minutes_ = std::strtof(value.c_str(), nullptr);
}

SetupValues PresenceProcedure::result() const {
  return {{"after", std::to_string(long(std::lround(minutes_ * 60.0f)))}};  // seconds
}

void PresenceProcedure::use(const SetupValues &kept) {
  session_ = false;
  delay_ms_ = yaml_ms_;
  float seconds = 0;
  if (kept_number(kept, "after", 0, kMaxMinutes * 60 * 24, seconds))
    delay_ms_ = uint32_t(std::lround(seconds * 1000.0f));
}

}  // namespace zilloscope
