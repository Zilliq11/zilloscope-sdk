// Native tests of the motion capability's setup assistant (components/zilloscope_motion/motion_setup.h): the rotation
// taken from two poses (a board mounted askew, upside down, a sloping piece of furniture), a pose too close to the
// first refused, the rotation as text, the procedure led step by step (stillness, tilt, taps, threshold), and the
// extension that applies the result to the acceleration before the effects see it.
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include "../components/zilloscope_motion/motion_extension.h"
#include "../components/zilloscope_motion/motion_setup.h"

using namespace zilloscope;

namespace {

int g_failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

constexpr float kDegree = 0.0174532925f;

// A rotation about an axis (x 0, y 1, z 2), as a 3 x 3 matrix, rows first
void about(int axis, float degrees, float m[9]) {
  const float c = std::cos(degrees * kDegree), s = std::sin(degrees * kDegree);
  const int a = (axis + 1) % 3, b = (axis + 2) % 3;
  for (int i = 0; i < 9; i++)
    m[i] = 0;
  m[3 * axis + axis] = 1;
  m[3 * a + a] = c;
  m[3 * a + b] = -s;
  m[3 * b + a] = s;
  m[3 * b + b] = c;
}
void apply(const float m[9], const float v[3], float out[3]) {
  for (int i = 0; i < 3; i++)
    out[i] = m[3 * i] * v[0] + m[3 * i + 1] * v[1] + m[3 * i + 2] * v[2];
}
// The IMU's reading of a display-frame vector, the board mounted as `mount` (display = mount x imu: imu = mount^T x d)
void imu_of(const float mount[9], const float display[3], float out[3]) {
  for (int i = 0; i < 3; i++)
    out[i] = mount[i] * display[0] + mount[3 + i] * display[1] + mount[6 + i] * display[2];
}
bool near(const float a[3], float x, float y, float z, float tolerance = 0.01f) {
  return std::fabs(a[0] - x) < tolerance && std::fabs(a[1] - y) < tolerance && std::fabs(a[2] - z) < tolerance;
}

// The display's reading upright (leaning back `slope` degrees, the furniture's) and tilted right by `roll` degrees
void pose(float slope, float roll, float out[3]) {
  const float r = roll * kDegree, l = slope * kDegree;
  out[0] = -std::sin(r) * std::cos(l);
  out[1] = std::cos(r) * std::cos(l);
  out[2] = std::sin(l);
}

void test_rotation() {
  const struct {
    const char *name;
    int axis;
    float degrees;
  } mounts[] = {{"straight", 2, 0}, {"askew 30 degrees", 2, 30}, {"upside down", 1, 180}, {"on its side", 0, 90},
                {"turned 135 degrees", 2, 135}};
  for (const auto &m : mounts) {
    float mount[9], upright_d[3], tilted_d[3], upright[3], tilted[3], r[9];
    about(m.axis, m.degrees, mount);
    pose(0, 0, upright_d);
    pose(0, 12, tilted_d);
    imu_of(mount, upright_d, upright);
    imu_of(mount, tilted_d, tilted);
    check(motion_rotation(upright, tilted, r), std::string("rotation: ") + m.name + ": taken");
    // Upright, tilted right, and a reading lying face up, back on the display's axes
    float back[3], face_up[3] = {0, 0, 1}, raw[3];
    apply(r, upright, back);
    check(near(back, 0, 1, 0), std::string("rotation: ") + m.name + ": upright is (0, 1, 0)");
    apply(r, tilted, back);
    check(near(back, tilted_d[0], tilted_d[1], tilted_d[2]), std::string("rotation: ") + m.name + ": tilted right");
    imu_of(mount, face_up, raw);
    apply(r, raw, back);
    check(near(back, 0, 0, 1), std::string("rotation: ") + m.name + ": lying face up is (0, 0, 1)");
  }
  // A sloping piece of furniture: its slope becomes the zero
  float upright[3], tilted[3], r[9], back[3];
  pose(4, 0, upright);
  pose(4, 10, tilted);
  check(motion_rotation(upright, tilted, r), "rotation: on a slope, taken");
  apply(r, upright, back);
  check(near(back, 0, 1, 0), "rotation: on a slope, upright is the zero");
  apply(r, tilted, back);
  check(back[0] < -0.1f && std::fabs(back[2]) < 0.01f, "rotation: on a slope, the tilt along x only");
  // Too close to the first pose
  pose(0, 3, tilted);
  pose(0, 0, upright);
  check(!motion_rotation(upright, tilted, r), "rotation: a pose 3 degrees off the first refused");
  const float zero[3] = {0, 0, 0};
  check(!motion_rotation(zero, tilted, r), "rotation: no reading refused");
}

void test_text() {
  float m[9], back[9];
  about(2, 30, m);
  const std::string text = rotation_text(m);
  check(parse_rotation(text, back), "text: read back (" + text + ")");
  bool same = true;
  for (int i = 0; i < 9; i++)
    same = same && std::fabs(back[i] - m[i]) < 1e-4f;
  check(same, "text: the same rotation");
  check(!parse_rotation("1,0,0,0,1,0,0,0", back) && !parse_rotation("1,0,0,0,1,0,0,0,1,0", back) &&
            !parse_rotation("2,0,0,0,1,0,0,0,1", back) && !parse_rotation("1,0,0,1,0,0,0,0,1", back) &&
            !parse_rotation("a,0,0,0,1,0,0,0,1", back),
        "text: not nine numbers, or not a rotation, refused");
  check(std::fabs(tap_threshold_between(0.1f, 0.7f) - 0.4f) < 1e-6f, "threshold: halfway");
}

// The procedure led as the controller leads it: a step at a time, the raw values and the jolt peaks
struct Lead {
  MotionProcedure procedure;
  std::map<std::string, float> peaks;
  uint32_t step{1000};
  SetupValues live;
  float mount[9];

  explicit Lead(int axis, float degrees) {
    about(axis, degrees, mount);
    StepContext context;
    procedure.begin(context);
  }
  // `steps` steps on step `index`, the display as `display`, a jolt of `jolt` g at each
  void run(size_t index, const float display[3], uint32_t steps, float jolt = 0) {
    for (uint32_t i = 0; i < steps; i++) {
      StepContext context;
      context.step = ++step;
      context.present = capability_bit(Capability::MOTION);
      imu_of(mount, display, context.raw.acceleration);
      peaks.clear();
      if (jolt > 0)
        peaks["motion.jolt"] = jolt;
      context.peaks = &peaks;
      live.clear();
      procedure.on_step(index, context, live);
    }
  }
};

void test_procedure() {
  Lead lead(2, 30);  // a board mounted 30 degrees askew
  float upright[3], moved[3], tilted[3], small[3];
  pose(0, 0, upright);
  pose(0, 8, moved);
  pose(0, 10, tilted);
  pose(0, 2, small);
  lead.run(0, upright, MotionProcedure::kUprightSteps - 10, 0.04f);
  check(!lead.procedure.ready(0), "procedure: upright, not yet 2 s");
  lead.run(0, moved, 1);
  lead.run(0, upright, MotionProcedure::kUprightSteps - 2, 0.04f);
  check(!lead.procedure.ready(0) && lead.live.at("still") == "1.9", "procedure: moved, the 2 s counted again (" +
                                                                       lead.live.at("still") + " s)");
  lead.run(0, upright, 2, 0.04f);
  check(lead.procedure.ready(0), "procedure: upright and still for 2 s");
  lead.run(1, small, MotionProcedure::kTiltedSteps * 2);
  check(!lead.procedure.ready(1) && lead.live.at("tilt") == "2", "procedure: 2 degrees, too close to upright (" +
                                                                     lead.live.at("tilt") + ")");
  lead.run(1, tilted, MotionProcedure::kTiltedSteps);
  check(lead.procedure.ready(1) && lead.live.at("tilt") == "10", "procedure: tilted 10 degrees, still for 1 s");
  // Set down: the jolts of setting it down are not taps (no step counts them); still for 1 s, then NEXT
  lead.run(2, moved, 1, 0.9f);
  lead.run(2, upright, 1, 0.7f);
  lead.run(2, tilted, MotionProcedure::kSetDownSteps - 5);
  check(!lead.procedure.ready(2), "procedure: set down, not yet still for 1 s");
  lead.run(2, tilted, 5);
  check(lead.procedure.ready(2) && lead.live.at("still") == "1.0", "procedure: set down and still for 1 s");
  // Taps: the noise at rest (0.04 g) is not one; three taps, apart; one too soon after another is the same tap
  lead.run(3, tilted, 5, 0.05f);
  lead.run(3, tilted, 1, 0.8f);
  lead.run(3, tilted, 2, 0.6f);  // the same knock ringing
  lead.run(3, tilted, MotionProcedure::kTapGap, 0);
  lead.run(3, tilted, 1, 0.5f);
  lead.run(3, tilted, MotionProcedure::kTapGap, 0);
  check(!lead.procedure.ready(3) && lead.live.at("taps") == "2", "procedure: two taps (" + lead.live.at("taps") + ")");
  lead.run(3, tilted, 1, 0.9f);
  check(lead.procedure.ready(3) && lead.live.at("weakest") == "0.50", "procedure: three taps, the weakest 0.5 g");
  {
    // A small shake among the taps (0.2 g, under 40 % of the strongest) is not the weakest tap
    Lead shaken(2, 30);
    shaken.run(0, upright, MotionProcedure::kUprightSteps, 0.02f);
    shaken.run(1, tilted, MotionProcedure::kTiltedSteps);
    shaken.run(2, tilted, MotionProcedure::kSetDownSteps);
    const float jolts[] = {0.2f, 0.9f, 0.18f, 0.7f};
    for (float jolt : jolts) {
      shaken.run(3, tilted, 1, jolt);
      shaken.run(3, tilted, MotionProcedure::kTapGap, 0);
    }
    check(!shaken.procedure.ready(3) && shaken.live.at("taps") == "2",
          "procedure: the small shakes are not taps (" + shaken.live.at("taps") + ")");
    shaken.run(3, tilted, 1, 0.8f);
    check(shaken.procedure.ready(3) && shaken.live.at("weakest") == "0.70",
          "procedure: three taps, the weakest 0.7 g (" + shaken.live.at("weakest") + ")");
  }
  const SetupValues result = lead.procedure.result();
  check(result.at("tap_threshold") == "0.270", "procedure: the threshold halfway between 0.04 and 0.5 g (" +
                                                   result.at("tap_threshold") + ")");
  // The result used: the board's 30 degrees undone
  MotionExtension extension(Params{});
  extension.setup()->use(result);
  Sensed sensed;
  imu_of(lead.mount, tilted, sensed.acceleration);
  extension.correct(sensed);
  check(near(sensed.acceleration, tilted[0], tilted[1], tilted[2]), "extension: the acceleration on the display's axes");
  check(std::fabs(extension.tap_threshold() - 0.27f) < 1e-6f, "extension: the tap threshold for the binding");
  extension.setup()->use(SetupValues());
  float raw[3];
  imu_of(lead.mount, tilted, raw);
  imu_of(lead.mount, tilted, sensed.acceleration);
  extension.correct(sensed);
  check(near(sensed.acceleration, raw[0], raw[1], raw[2], 1e-6f) && std::isnan(extension.tap_threshold()),
        "extension: nothing kept, the readings as they come and the YAML's threshold");
}

}  // namespace

int main() {
  test_rotation();
  test_text();
  test_procedure();
  std::printf("motion setup: %d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
