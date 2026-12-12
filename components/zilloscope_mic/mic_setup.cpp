#include "mic_setup.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "../zilloscope/extension.h"

namespace zilloscope {

namespace {
std::string decibels(float value) {
  char text[16];
  std::snprintf(text, sizeof(text), "%.1f", double(value));
  return text;
}
}  // namespace

float loudness_of(float level, float floor, float ceiling) {
  if (!(ceiling > floor) || !std::isfinite(level))
    return 0;
  const float x = (level - floor) / (ceiling - floor);
  return x < 0 ? 0 : x > 1 ? 1 : x;
}

MicProcedure::MicProcedure() {
  info_.title = "MIC";
  info_.version = 1;
  info_.results = {"floor", "ceiling"};
  SetupStepInfo quiet;
  quiet.instruction = "QUIET PLEASE";
  quiet.values = {{"level", "Level", "dBFS"}, {"time", "Measured", "s"}};
  SetupStepInfo loud;
  loud.instruction = "MAKE A LOUD NOISE";
  loud.values = {{"level", "Level", "dBFS"}, {"peak", "Loudest", "dBFS"}, {"floor", "Quiet", "dBFS"}};
  info_.steps = {quiet, loud};
}

void MicProcedure::begin(const StepContext &) {
  quiet_count_ = 0;
  quiet_sum_ = 0;
  measured_floor_ = 0;
  peak_ = -1000;
}

void MicProcedure::on_step(size_t index, const StepContext &context, SetupValues &live) {
  const bool present = (context.present & capability_bit(Capability::MIC)) != 0;
  const float level = context.raw.sound_level;
  live["level"] = present ? decibels(level) : "-";
  if (index == 0) {
    if (present && quiet_count_ < kQuietSteps) {
      quiet_sum_ += level;
      quiet_count_++;
      measured_floor_ = float(quiet_sum_ / quiet_count_);
    }
    live["time"] = decibels(float(quiet_count_) * kStepMs / 1000.0f);
    return;
  }
  if (present && level > peak_)
    peak_ = level;
  live["peak"] = peak_ > -1000 ? decibels(peak_) : "-";
  live["floor"] = decibels(measured_floor_);
}

bool MicProcedure::ready(size_t index) const {
  return index == 0 ? quiet_count_ >= kQuietSteps : peak_ >= measured_floor_ + kMinRange;
}

SetupValues MicProcedure::result() const {
  return {{"floor", decibels(measured_floor_)}, {"ceiling", decibels(peak_)}};
}

void MicProcedure::use(const SetupValues &kept) {
  float f = kDefaultFloor, c = kDefaultCeiling, kf = 0, kc = 0;
  if (kept_number(kept, "floor", -INFINITY, INFINITY, kf) && kept_number(kept, "ceiling", -INFINITY, INFINITY, kc) &&
      kc >= kf + kMinRange) {
    f = kf;
    c = kc;
  }
  floor_ = f;
  ceiling_ = c;
}

}  // namespace zilloscope
