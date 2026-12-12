#include "speaker_setup.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../zilloscope/extension.h"
#include "../zilloscope/types.h"

namespace zilloscope {

namespace {
std::string percent(float value) {
  char text[16];
  std::snprintf(text, sizeof(text), "%.0f", double(value));
  return text;
}
}  // namespace

SpeakerProcedure::SpeakerProcedure(uint32_t notifications) : kept_(std::nanf("")), session_volume_(std::nanf("")) {
  info_.title = "SPEAKER";
  info_.version = 1;
  info_.results = {"volume"};
  SetupStepInfo step;
  step.instruction = "TRY THE SOUNDS, SET THEIR VOLUME";
  step.values = {{"volume", "Chimes' volume", "%"}, {"last", "Last trial", ""}};
  SetupControl slider;
  slider.kind = SetupControl::Kind::SLIDER;
  slider.key = "volume";
  slider.label = "Volume";
  slider.min = 0;
  slider.max = 100;
  slider.step = 1;
  step.controls.push_back(slider);
  for (size_t type = 0; type < kNotificationTypeCount; type++) {
    if (!(notifications >> type & 1))
      continue;
    SetupControl trial;
    trial.key = std::string("try.") + kNotificationTypeNames[type];
    trial.label = std::string("Try ") + kNotificationTypeNames[type];
    step.controls.push_back(trial);
  }
  info_.steps = {step};
}

void SpeakerProcedure::begin(const StepContext &) {
  session_volume_ = std::isfinite(kept_) ? kept_ : kStartVolume;
  trial_.clear();
  last_.clear();
}

void SpeakerProcedure::on_step(size_t, const StepContext &, SetupValues &live) {
  live["volume"] = percent(session_volume_);
  live["last"] = last_.empty() ? "-" : last_;
}

void SpeakerProcedure::on_command(size_t, const std::string &key, const std::string &value) {
  if (key == "volume") {  // within its slider's bounds (setup.h)
    session_volume_ = std::strtof(value.c_str(), nullptr);
  } else if (key.rfind("try.", 0) == 0) {
    trial_ = key.substr(4);
  }
}

SetupValues SpeakerProcedure::result() const { return {{"volume", percent(session_volume_)}}; }

void SpeakerProcedure::use(const SetupValues &kept) {
  session_volume_ = std::nanf("");
  trial_.clear();
  kept_ = std::nanf("");
  kept_number(kept, "volume", 0, 100, kept_);
}

float SpeakerProcedure::volume() const { return std::isfinite(session_volume_) ? session_volume_ : kept_; }

std::string SpeakerProcedure::take_trial() {
  std::string trial;
  trial.swap(trial_);
  if (!trial.empty())
    last_ = trial + " at " + percent(session_volume_) + " %";
  return trial;
}

}  // namespace zilloscope
