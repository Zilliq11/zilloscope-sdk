#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
// The fire effect algorithm is Liemmerle's; see fire.h.
#include "fire.h"
#include "pen.h"

#include <cmath>

#include <algorithm>

namespace megazillo {

using namespace zilloscope;

void FireEffect::start(Canvas &canvas, Rng &rng) {
  const int w = canvas.width(), h = canvas.height();
  fw_ = w / block_;
  fh_ = h / block_;
  // Heat lost per simulated row (base + random bits & mask) and steps per second, per block size.
  if (block_ == 1) {
    mask_ = 7, base_ = 1, rate_ = 40;
  } else if (block_ == 2) {
    mask_ = 15, base_ = 2, rate_ = 24;
  } else {
    mask_ = 31, base_ = 4, rate_ = 15;
  }
  heat_.assign(size_t(fw_) * (fh_ + 1), 0);
  if (lut_.empty())
    lut_ = fx::gradient({{0, 0, 0, 0}, {0.12f, 0, 0, 0}, {0.3f, 120, 8, 0}, {0.5f, 220, 50, 0}, {0.68f, 255, 130, 0},
                         {0.84f, 255, 210, 40}, {1, 255, 255, 190}},
                        256);
  seed_ = rng.next();
  Pen pen(canvas.data());
  pen.fill(0);
  // Pre-heat so that the first frame is lit: the steps before the start, as a late mirror runs them.
  for (int64_t n = -int64_t(fh_) - 2; n <= 0; n++)
    step_(uint32_t(n));
  last_step_ = 0;
  now_ms_ = 0;
  draw_(pen);
}

// Step n (from the effect's start, at rate_ per second): the heat at that time, from step n's own draws.
void FireEffect::step_(uint32_t n) {
  Rng rng = rng_of(seed_, n);
  const uint32_t now = uint32_t(int64_t(int32_t(n)) * 1000 / rate_);  // the step's time (before 0 for the pre-heat)
  uint8_t *heat = heat_.data();
  // Seed row (index fh): integer sine sum + noise.
  const int p1 = int(now >> 4) & 255, p2 = int(now >> 3) & 255, row = fh_ * fw_;
  for (int x = 0; x < fw_; x++) {
    const int xs = x * block_;
    const int v = 168 + (fx::isin8(xs * 5 + p1) >> 1) + (fx::isin8(xs * 13 - p2) >> 2) + int(rng.next() & 31);
    heat[row + x] = uint8_t(v < 0 ? 0 : v > 255 ? 255 : v);
  }
  // Wind: drift table chosen from a slow integer sine.
  const int wind = fx::isin8(int(now >> 7));
  if (wind > 80) {
    drift_[0] = 0, drift_[1] = 1, drift_[2] = 1, drift_[3] = 0;
  } else if (wind < -80) {
    drift_[0] = 0, drift_[1] = -1, drift_[2] = -1, drift_[3] = 0;
  } else {
    drift_[0] = -1, drift_[1] = 0, drift_[2] = 1, drift_[3] = 0;
  }
  // Propagate upward (gather): every cell written once from the row below.
  uint32_t bits = 0;
  int left = 0;
  for (int y = 0; y < fh_; y++) {
    const int dst = y * fw_, src = (y + 1) * fw_;
    for (int x = 0; x < fw_; x++) {
      if (left == 0) {
        bits = rng.next();
        left = 4;
      }
      const int r = int(bits & 255);
      bits >>= 8;
      left--;
      int nx = x + drift_[r >> 6];
      if (nx < 0)
        nx += fw_;
      else if (nx >= fw_)
        nx -= fw_;
      const int v = ((heat[src + nx] + heat[src + x]) >> 1) - base_ - (r & mask_);
      heat[dst + x] = uint8_t(v < 0 ? 0 : v);
    }
  }
}

void FireEffect::draw_(Pen &pen) {
  const uint8_t *heat = heat_.data(), *lut = lut_.data();
  uint8_t *p = pen.data();
  const int w = pen.width();
  for (int cy = 0; cy < fh_; cy++)
    for (int cx = 0; cx < fw_; cx++) {
      const uint8_t *c = lut + heat[cy * fw_ + cx] * 3;
      for (int yy = 0; yy < block_; yy++) {
        uint8_t *q = p + ((cy * block_ + yy) * w + cx * block_) * 3;
        for (int xx = 0; xx < block_; xx++, q += 3) {
          q[0] = c[0];
          q[1] = c[1];
          q[2] = c[2];
        }
      }
    }
  // Sparks: each one rises every kSparkPeriod ms, from a time, a place and a speed of its cycle.
  const int width = fw_ * block_, height = fh_ * block_;
  for (int i = 0; i < kSparks; i++) {
    const CycleAt c = cycle_at(now_ms_, kSparkPeriod, hash32(seed_, 1000 + i) % kSparkPeriod);
    Rng rng = rng_of(seed_, 1000 + i, c.index);
    const float launch = fx::rangef(rng, 0, 900), life = fx::rangef(rng, 900, 2200);
    const float age = float(c.at) - launch;
    if (age < 0 || age >= life)
      continue;
    const uint32_t launched = now_ms_ - c.at + uint32_t(launch);
    const int wind = fx::isin8(int(launched >> 7));
    const float x = float(rng.below(uint32_t(width))), y = float(height - 4 - int(rng.below(10)));
    const float vx = float(wind >> 5) + fx::rangef(rng, -3, 3), vy = -fx::rangef(rng, 18, 34);
    const float k = std::min(1.0f, (life - age) / 900.0f);
    pen.add(x + vx * age / 1000, y + vy * age / 1000, int(255 * k), int(150 * k * k), int(40 * k * k));
  }
}

void FireEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now_ms = pace_.at(elapsed_ms);  // the speed option
  // The steps due by now; after a gap (a mirror joining), only the last ones: the heat comes from them alone.
  const int64_t due = int64_t(now_ms) * rate_ / 1000;
  if (due - last_step_ > fh_ + 2)
    last_step_ = due - fh_ - 2;
  const bool stepped = due > last_step_;
  while (last_step_ < due)
    step_(uint32_t(++last_step_));
  now_ms_ = now_ms;
  if (stepped) {
    Pen pen(canvas.data());
    draw_(pen);
  }
}

void register_fire(Registry &registry) {
  registry.effects().add("fire", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new FireEffect(int(param_int(params, "block", 2)), fx::Pace(params)));
  });
}

}  // namespace megazillo
