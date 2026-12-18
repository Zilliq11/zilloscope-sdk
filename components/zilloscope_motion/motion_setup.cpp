#include "motion_setup.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../zilloscope/extension.h"

namespace zilloscope {

namespace {

float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float length(const float a[3]) { return std::sqrt(dot(a, a)); }
bool normalize(float a[3]) {
  const float n = length(a);
  if (!(n > 1e-6f))
    return false;
  for (int i = 0; i < 3; i++)
    a[i] /= n;
  return true;
}
std::string number(float value, const char *format = "%.3f") {
  char text[24];
  std::snprintf(text, sizeof(text), format, double(value));
  return text;
}

}  // namespace

bool motion_rotation(const float upright[3], const float tilted[3], float rotation[9]) {
  float y[3] = {upright[0], upright[1], upright[2]}, t[3] = {tilted[0], tilted[1], tilted[2]};
  if (!normalize(y) || !normalize(t) || dot(y, t) > kMinTiltCos)
    return false;
  // Tilted to the right, the gravity's reverse leans towards the display's -x: x is the opposite of the tilt off y
  float x[3];
  const float along = dot(t, y);
  for (int i = 0; i < 3; i++)
    x[i] = -(t[i] - along * y[i]);
  if (!normalize(x))
    return false;
  const float z[3] = {x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0]};
  for (int i = 0; i < 3; i++) {
    rotation[i] = x[i];
    rotation[3 + i] = y[i];
    rotation[6 + i] = z[i];
  }
  return true;
}

std::string rotation_text(const float rotation[9]) {
  std::string out;
  for (int i = 0; i < 9; i++)
    out += (i ? "," : "") + number(rotation[i], "%.5f");
  return out;
}

bool parse_rotation(const std::string &text, float rotation[9]) {
  const char *p = text.c_str();
  float r[9];
  for (int i = 0; i < 9; i++) {
    char *end = nullptr;
    r[i] = std::strtof(p, &end);
    if (end == p || !std::isfinite(r[i]))
      return false;
    p = end;
    if (i < 8) {
      if (*p != ',')
        return false;
      p++;
    }
  }
  if (*p != '\0')
    return false;
  // Rows of length 1, at right angles
  for (int i = 0; i < 3; i++)
    for (int j = i; j < 3; j++)
      if (std::fabs(dot(r + 3 * i, r + 3 * j) - (i == j ? 1.0f : 0.0f)) > 0.02f)
        return false;
  for (int i = 0; i < 9; i++)
    rotation[i] = r[i];
  return true;
}

float tap_threshold_between(float noise, float weakest) { return (noise + weakest) / 2; }

void MotionProcedure::Window::add(const float a[3]) {
  for (int i = 0; i < 3; i++) {
    if (count == 0 || a[i] < low[i])
      low[i] = a[i];
    if (count == 0 || a[i] > high[i])
      high[i] = a[i];
    sum[i] += a[i];
  }
  count++;
}

void MotionProcedure::Window::mean(float out[3]) const {
  for (int i = 0; i < 3; i++)
    out[i] = count ? sum[i] / float(count) : 0;
}

MotionProcedure::MotionProcedure() : tap_threshold_(std::nanf("")) {
  info_.title = "MOTION";
  info_.version = 1;
  info_.results = {"rotation", "tap_threshold"};
  SetupStepInfo upright;
  upright.instruction = "STAND IT UPRIGHT, KEEP IT STILL";
  upright.values = {{"still", "Still", "s"}, {"x", "x", "g"}, {"y", "y", "g"}, {"z", "z", "g"}};
  SetupStepInfo tilted;
  tilted.instruction = "TILT IT A LITTLE TO THE RIGHT, KEEP IT STILL";
  tilted.values = {{"still", "Still", "s"}, {"tilt", "Tilt", "°"}};
  // Setting the display down after the tilt jolts it like taps: the taps are counted only once it is down and the
  // user says so (NEXT)
  SetupStepInfo set_down;
  set_down.instruction = "SET IT DOWN, KEEP IT STILL, THEN NEXT";
  set_down.values = {{"still", "Still", "s"}};
  SetupStepInfo taps;
  taps.instruction = "TAP THE FRAME 3 TIMES";
  taps.values = {{"taps", "Taps", ""}, {"weakest", "Weakest", "g"}, {"noise", "Noise at rest", "g"}};
  info_.steps = {upright, tilted, set_down, taps};
}

void MotionProcedure::begin(const StepContext &) {
  window_ = Window();
  upright_done_ = tilted_done_ = set_down_done_ = false;
  noise_ = weakest_ = 0;
  tilt_cos_ = 1;
  taps_ = 0;
  jolt_count_ = 0;
  last_tap_step_ = 0;
}

void MotionProcedure::on_step(size_t index, const StepContext &context, SetupValues &live) {
  const bool present = (context.present & capability_bit(Capability::MOTION)) != 0;
  const float *a = context.raw.acceleration;
  float jolt = 0;
  if (context.peaks != nullptr) {
    const auto found = context.peaks->find("motion.jolt");
    if (found != context.peaks->end())
      jolt = found->second;
  }
  if (index == 3) {
    // Taps: a jolt clearly above the noise, apart from the one before
    if (present && taps_ < kTaps && jolt_count_ < kMaxJolts && jolt >= std::fmax(kMinTap, 3 * noise_) &&
        (jolt_count_ == 0 || context.step - last_tap_step_ >= kTapGap)) {
      jolts_[jolt_count_++] = jolt;
      last_tap_step_ = context.step;
      // The taps: the jolts within kTapShare of the strongest; the weakest of them sets the threshold
      float strongest = 0;
      for (int i = 0; i < jolt_count_; i++)
        strongest = std::fmax(strongest, jolts_[i]);
      taps_ = 0;
      for (int i = 0; i < jolt_count_; i++)
        if (jolts_[i] >= kTapShare * strongest) {
          weakest_ = taps_ == 0 ? jolts_[i] : std::fmin(weakest_, jolts_[i]);
          taps_++;
        }
    }
    live["taps"] = std::to_string(taps_);
    live["weakest"] = taps_ ? number(weakest_, "%.2f") : "-";
    live["noise"] = number(noise_, "%.2f");
    return;
  }
  if (index == 2) {
    // Set down: still for a second, whatever the pose
    if (!present) {
      window_ = Window();
    } else if (!set_down_done_) {
      window_.add(a);
      bool still = true;
      for (int i = 0; i < 3; i++)
        still = still && window_.high[i] - window_.low[i] <= kStill;
      if (!still) {
        window_ = Window();
        window_.add(a);
      }
      if (window_.count >= kSetDownSteps) {
        set_down_done_ = true;
        window_ = Window();
      }
    }
    live["still"] = number(float(set_down_done_ ? kSetDownSteps : window_.count) * kStepMs / 1000.0f, "%.1f");
    return;
  }
  const bool done = index == 0 ? upright_done_ : tilted_done_;
  const uint32_t needed = index == 0 ? kUprightSteps : kTiltedSteps;
  if (!present) {
    window_ = Window();
  } else if (!done) {
    window_.add(a);
    bool still = true;
    for (int i = 0; i < 3; i++)
      still = still && window_.high[i] - window_.low[i] <= kStill;
    if (!still) {  // moved: again from this reading
      window_ = Window();
      window_.add(a);
      if (index == 0)
        noise_ = 0;
    }
    if (index == 0)
      noise_ = std::fmax(noise_, jolt);
    if (window_.count >= needed) {
      if (index == 0) {
        window_.mean(upright_);
        upright_done_ = true;
        window_ = Window();
      } else {
        float mean[3], u[3] = {upright_[0], upright_[1], upright_[2]};
        window_.mean(mean);
        if (normalize(u) && normalize(mean))
          tilt_cos_ = dot(u, mean);
        if (tilt_cos_ <= kMinTiltCos) {
          for (int i = 0; i < 3; i++)
            tilted_[i] = mean[i];
          tilted_done_ = true;
        }
        window_ = Window();  // too close to upright: measured again
      }
    }
  }
  const uint32_t count = done ? needed : window_.count;
  live["still"] = number(float(count) * kStepMs / 1000.0f, "%.1f");
  if (index == 0) {
    live["x"] = number(a[0], "%.2f");
    live["y"] = number(a[1], "%.2f");
    live["z"] = number(a[2], "%.2f");
  } else {
    float u[3] = {upright_[0], upright_[1], upright_[2]}, now[3] = {a[0], a[1], a[2]};
    const float c = normalize(u) && normalize(now) ? dot(u, now) : 1;
    live["tilt"] = number(std::acos(std::fmax(-1.0f, std::fmin(1.0f, c))) * 57.29578f, "%.0f");  // shown only
  }
}

bool MotionProcedure::ready(size_t index) const {
  return index == 0 ? upright_done_ : index == 1 ? tilted_done_ : index == 2 ? set_down_done_ : taps_ >= kTaps;
}

SetupValues MotionProcedure::result() const {
  float rotation[9];
  if (!motion_rotation(upright_, tilted_, rotation))
    return {};
  return {{"rotation", rotation_text(rotation)}, {"tap_threshold", number(tap_threshold_between(noise_, weakest_))}};
}

void MotionProcedure::use(const SetupValues &kept) {
  const auto rotation = kept.find("rotation");
  rotated_ = rotation != kept.end() && parse_rotation(rotation->second, rotation_);
  if (!rotated_) {
    const float identity[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (int i = 0; i < 9; i++)
      rotation_[i] = identity[i];
  }
  float t = 0;  // above 0
  tap_threshold_ = kept_number(kept, "tap_threshold", 0, INFINITY, t) && t > 0 ? t : std::nanf("");
}

}  // namespace zilloscope
