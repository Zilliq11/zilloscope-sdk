#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "vu_meter.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "../zilloscope/types.h"
#include "cycles.h"
#include "pen.h"
#include "vu_meter_art.h"
#include "vu_meter_deck.h"
#include "vu_meter_dials.h"

namespace megazillo {

using namespace zilloscope;

// ======================= the ear =======================

void VuEar::step(float level) {
  const float v = level >= 0 ? std::min(level, 1.0f) : 0.0f;  // not a number: 0

  needle_before = needle;
  speed += (v - needle) * 0.16f - speed * 0.5f;
  needle = std::clamp(needle + speed, -0.02f, 1.04f);
  if (needle >= 1.04f && speed > 0)
    speed *= -0.3f;  // it knocks against its stop

  peak_before = peak;
  if (v > peak) {
    peak += (v - peak) * 0.6f;
    hold = 14;
  } else if (hold > 0) {
    hold--;
  } else {
    peak += (v - peak) * 0.035f;
  }

  if (v >= high) {
    high = v;
    fall = 0;
  } else if (fall < 24) {
    fall++;
  } else {
    high = std::max(v, high - 0.012f);
  }

  glow += (v - glow) * (v > glow ? 0.3f : 0.07f);
  over = v > vu::kRed ? 10 : over > 0 ? uint8_t(over - 1) : 0;
  quiet = v < 0.05f ? uint8_t(std::min(quiet + 1, 200)) : 0;
  if (quiet > kDim)
    awake += (0.3f - awake) * 0.02f;
  else
    awake += (1 - awake) * 0.2f;
}

void VuEar::save(ByteWriter &out) const {
  for (const float value : {needle, speed, peak, high, glow, awake, needle_before, peak_before})
    out.f32(value);
  out.u8(hold).u8(fall).u8(over).u8(quiet);
}

bool VuEar::load(ByteReader &in) {
  for (float *value : {&needle, &speed, &peak, &high, &glow, &awake, &needle_before, &peak_before}) {
    *value = in.f32();
    if (!(std::fabs(*value) <= 2))  // not a number neither: it would reach an int
      return false;
  }
  hold = in.u8();
  fall = in.u8();
  over = in.u8();
  quiet = in.u8();
  return in.ok() && over <= 10;
}

// ======================= the grain =======================

void VuGrain::row(int layer, float y, int first, int count) {
  const auto knot = [&](int i, int j) {
    return float(hash32(uint32_t(510 + layer), uint32_t(i), uint32_t(j)) & 1023) / 1023;
  };
  const int above = pen::floor(y);
  const float part = fx::smoothstep(y - float(above));
  first_ = first;
  for (int i = 0; i < std::min(count, kKnots); i++) {
    const float here = knot(first + i, above), under = knot(first + i, above + 1);
    knots_[i] = here + (under - here) * part;
  }
}

float VuGrain::at(float x) const {
  const float left = fx::floor(x);
  const float *knot = knots_ + (int(left) - first_);
  return knot[0] + (knot[1] - knot[0]) * fx::smoothstep(x - left);
}

// ======================= the effect =======================

VuMeterEffect::VuMeterEffect(const Params &params)
    : cassette_(param_text(params, "style", "dials") == "cassette"), pace_(params) {
  if (cassette_) {
    machine_ = std::make_unique<VuDeck>();
    return;
  }
  const std::string wanted = param_text(params, "finish", "random");
  int finish = VuDials::kRandom;
  for (int i = 0; i < vu::kFinishCount; i++)
    if (wanted == vu::kFinishes[i].name)
      finish = i;
  machine_ = std::make_unique<VuDials>(finish);
}

EffectCapabilities VuMeterEffect::capabilities() const {
  const CapabilityMask mic = capability_bit(Capability::MIC);
  return {mic, 0, mic};
}

void VuMeterEffect::start(Canvas &, Rng &rng) {
  ear_ = VuEar();
  machine_->start(rng);
}

// The last step begun at this time, at the pace of the option.
uint64_t VuMeterEffect::steps_(uint64_t elapsed_ms) const { return (pace_.at(elapsed_ms) + kStepMs - 1) / kStepMs; }

void VuMeterEffect::draw_step(Canvas &canvas, const EffectContext &ctx) {
  // The steps begun since the last frame: one at speed 1, up to four above it, none on some frames under it, which show
  // the needles on their way. They follow from the time alone, as all that depends on it.
  const uint64_t last = steps_(ctx.now_ms);
  for (uint64_t i = ctx.now_ms < kStepMs ? 0 : steps_(ctx.now_ms - kStepMs) + 1; i <= last; i++) {
    ear_.step(ctx.sensed.loudness);
    machine_->step(ear_, i);
  }
  const float part = 1 - float(int(last * kStepMs - pace_.at(ctx.now_ms))) / float(kStepMs);
  Pen pen(canvas.data());
  machine_->draw(pen, ear_, part);
}

// 46 bytes for the dials, 114 for the deck.
void VuMeterEffect::save_state(ByteWriter &out) const {
  out.u8(cassette_ ? 1 : 0);
  ear_.save(out);
  machine_->save(out);
}

bool VuMeterEffect::load_state(ByteReader &in) {
  if (in.u8() != (cassette_ ? 1 : 0))
    return false;  // of the other machine: another configuration
  VuEar ear;
  if (!ear.load(in) || !machine_->load(in))
    return false;
  ear_ = ear;
  return true;
}

void register_vu_meter(Registry &registry) { registry.effects().add<VuMeterEffect>("vu_meter"); }

}  // namespace megazillo
