#pragma once
// The motion capability's setup assistant (setup.h; PLAN-CAPABILITIES H17, decision 19), platform-free. Three steps:
//   1. the display upright and still: the gravity averaged over 2 s gives "up"; the furniture's small slope becomes
//      the zero; the jolts at rest are the noise;
//   2. the display tilted a little to the right, still: the direction of the display's x axis (a pose too close to the
//      first one, under 5 degrees, is not taken);
//   3. three taps on the frame: the tap threshold, halfway between the noise and the weakest of the taps.
// Its result: a rotation (3 x 3, rows: the display's x, y and z in the IMU's axes, after the YAML's axis_map), which
// MotionExtension::correct applies to the acceleration before the effects see it, and the binding's tap threshold.
#include <cstddef>
#include <cstdint>
#include <string>

#include "../zilloscope/setup.h"

namespace zilloscope {

// The rotation from two averaged readings: upright (the reverse of the gravity, the display's y) and tilted to the
// right (its x points down that way). False when the poses are too close (under kMinTiltCos), or a reading is zero.
constexpr float kMinTiltCos = 0.9962f;  // cos(5 degrees)
bool motion_rotation(const float upright[3], const float tilted[3], float rotation[9]);
// As the result keeps it: nine numbers, rows first, separated by commas; and read back (false if it is not nine
// numbers, or not a rotation within 2 %).
std::string rotation_text(const float rotation[9]);
bool parse_rotation(const std::string &text, float rotation[9]);
// The tap threshold between the noise at rest and the weakest tap, in g.
float tap_threshold_between(float noise, float weakest);

class MotionProcedure : public SetupProcedure {
 public:
  // The numbers of the steps
  static constexpr uint32_t kUprightSteps = 60;  // ~2 s
  static constexpr uint32_t kTiltedSteps = 30;   // ~1 s
  static constexpr uint32_t kSetDownSteps = 30;  // ~1 s: set down after the tilt, before the taps
  static constexpr float kStill = 0.06f;         // g: the readings of a still display stay within this
  static constexpr float kMinTap = 0.15f;        // g: the weakest jolt counted as a tap
  static constexpr uint32_t kTapGap = 9;         // steps (~300 ms) between two taps
  static constexpr int kTaps = 3;
  // A jolt is one of the taps only if it reaches this share of the strongest: a small shake while tapping (the hand
  // on the table, the frame ringing) is not the weakest tap
  static constexpr float kTapShare = 0.4f;
  static constexpr int kMaxJolts = 16;  // the jolts kept on the taps step

  MotionProcedure();
  const SetupInfo &info() const override { return info_; }
  void begin(const StepContext &context) override;
  void on_step(size_t index, const StepContext &context, SetupValues &live) override;
  bool ready(size_t index) const override;
  SetupValues result() const override;
  void use(const SetupValues &kept) override;

  // The result in use: the rotation (identity without one) and whether there is one; the tap threshold, NaN without
  // one (the binding then keeps its YAML's).
  const float *rotation() const { return rotation_; }
  bool rotated() const { return rotated_; }
  float tap_threshold() const { return tap_threshold_; }

 private:
  // A still window of readings: their sum and spread; restarted when they move
  struct Window {
    uint32_t count{0};
    float sum[3]{}, low[3]{}, high[3]{};
    void add(const float a[3]);
    void mean(float out[3]) const;
  };

  SetupInfo info_;
  Window window_;
  float upright_[3]{}, tilted_[3]{};
  bool upright_done_{false}, tilted_done_{false}, set_down_done_{false};
  float noise_{0}, weakest_{0}, tilt_cos_{1};
  int taps_{0};
  float jolts_[kMaxJolts]{};
  int jolt_count_{0};
  uint32_t last_tap_step_{0};
  float rotation_[9]{1, 0, 0, 0, 1, 0, 0, 0, 1};
  bool rotated_{false};
  float tap_threshold_;
};

}  // namespace zilloscope
