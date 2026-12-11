// Native tests of the mic capability's setup assistant (components/zilloscope_mic/mic_setup.h): the level brought
// between the floor and the ceiling, its bounds, a ceiling too close to the floor (or under it) refused, the procedure
// led step by step, the extension's loudness, and the loudness as the live values carry it to the mirrors.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../components/zilloscope/live_state.h"
#include "../components/zilloscope_mic/mic_extension.h"
#include "../components/zilloscope_mic/mic_setup.h"

using namespace zilloscope;

namespace {

int g_failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

bool same(float a, float b) { return std::fabs(a - b) < 1e-5f; }

void test_loudness() {
  check(same(loudness_of(-40, -60, -20), 0.5f), "loudness: halfway between floor and ceiling");
  check(same(loudness_of(-70, -60, -20), 0) && same(loudness_of(-5, -60, -20), 1), "loudness: clamped to 0 and 1");
  check(same(loudness_of(-40, -20, -60), 0) && same(loudness_of(-40, -30, -30), 0), "loudness: no range, 0");
  check(same(loudness_of(NAN, -60, -20), 0), "loudness: no level, 0");
}

struct Lead {
  MicProcedure procedure;
  SetupValues live;
  void run(size_t index, float level, uint32_t steps, bool present = true) {
    for (uint32_t i = 0; i < steps; i++) {
      StepContext context;
      context.present = present ? capability_bit(Capability::MIC) : 0;
      context.raw.sound_level = level;
      live.clear();
      procedure.on_step(index, context, live);
    }
  }
};

void test_procedure() {
  Lead lead;
  lead.procedure.begin(StepContext());
  lead.run(0, -55, MicProcedure::kQuietSteps / 2);
  lead.run(0, -50, 20, false);  // the microphone gone: not counted
  check(!lead.procedure.ready(0) && lead.live.at("level") == "-", "procedure: half of the 5 s, the mic gone");
  lead.run(0, -57, MicProcedure::kQuietSteps / 2);
  check(lead.procedure.ready(0) && lead.live.at("time") == "5.0", "procedure: 5 s of quiet");
  lead.run(1, -50, 5);
  check(!lead.procedure.ready(1) && lead.live.at("floor") == "-56.0", "procedure: 6 dB above the floor, not enough (" +
                                                                         lead.live.at("floor") + ")");
  lead.run(1, -22, 1);
  lead.run(1, -40, 3);
  check(lead.procedure.ready(1) && lead.live.at("peak") == "-22.0", "procedure: a loud noise, its loudest kept");
  const SetupValues result = lead.procedure.result();
  check(result.at("floor") == "-56.0" && result.at("ceiling") == "-22.0", "procedure: floor and ceiling");

  MicExtension extension;
  Sensed sensed;
  sensed.sound_level = -39;
  extension.correct(sensed);
  check(same(sensed.loudness, 0.525f), "extension: nothing kept, -60 to -20 dBFS");
  extension.setup()->use(result);
  extension.correct(sensed);
  check(same(sensed.loudness, 0.5f), "extension: the measured range");
  extension.setup()->use({{"floor", "-30"}, {"ceiling", "-40"}});
  extension.correct(sensed);
  check(same(sensed.loudness, 0.525f), "extension: a ceiling under the floor ignored");
  extension.setup()->use({{"floor", "-30"}, {"ceiling", "-25"}});
  check(same(extension.setup() != nullptr ? static_cast<MicProcedure *>(extension.setup())->ceiling() : 0, -20),
        "extension: a ceiling too close to the floor ignored");
}

void test_live() {
  Sensed sensed;
  sensed.sound_level = -42.5f;
  sensed.loudness = 0.4f;
  const Sensed q = quantize(sensed);
  std::vector<uint8_t> bytes;
  ByteWriter w(bytes);
  write_sensed(w, q, capability_bit(Capability::MIC));
  ByteReader r(bytes.data(), bytes.size());
  const Sensed back = read_sensed(r);
  check(back.sound_level == q.sound_level && back.loudness == q.loudness && same(back.loudness, 102.0f / 255),
        "live: the loudness carried to the mirrors, as the controller keeps it");
}

}  // namespace

int main() {
  test_loudness();
  test_procedure();
  test_live();
  std::printf("mic setup: %d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
