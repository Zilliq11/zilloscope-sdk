#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "marbles.h"

#include <algorithm>
#include <cmath>

#include "../zilloscope_fx/fx.h"

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr float kRadius = 3.4f;
constexpr int kSubsteps = 2;           // per 33 ms step: the collisions stay tight
constexpr float kPull = 0.025f;        // 1 g, in pixels per substep, per substep
constexpr float kRolling = 0.997f;     // what the felt leaves of the speed, per substep
constexpr float kWall = 0.6f;          // what an edge gives back
constexpr float kKnock = 0.9f;         // each marble's share of a knock: 0.8 of the speed between them given back
constexpr uint8_t kPalette[][3] = {{230, 60, 60}, {60, 160, 240}, {250, 200, 40}, {80, 210, 110},
                                   {200, 90, 230}, {250, 130, 40}, {230, 230, 240}};
constexpr int kColors = int(sizeof(kPalette) / sizeof(kPalette[0]));

}  // namespace

MarblesEffect::MarblesEffect(const Params &params)
    : count_(int(std::min(80L, std::max(4L, param_int(params, "count", 34))))) {}

EffectCapabilities MarblesEffect::capabilities() const {
  const CapabilityMask motion = capability_bit(Capability::MOTION);
  return {motion, 0, motion};
}

void MarblesEffect::start(Canvas &canvas, Rng &rng) {
  const float width = float(canvas.width()), height = float(canvas.height());
  marbles_.assign(size_t(count_), Marble{});
  for (int i = 0; i < count_; i++) {
    Marble &m = marbles_[size_t(i)];
    m.x = fx::rangef(rng, kRadius, width - kRadius);  // anywhere: they fall into place at the first steps
    m.y = fx::rangef(rng, kRadius, height - kRadius);
    m.vx = m.vy = 0;
    m.color = uint8_t(i % kColors);
  }
  taps_known_ = false;
}

// 16 bytes a marble (its colour is its rank's), and the taps: ~550 bytes for 34, ~1.3 KB for 80.
void MarblesEffect::save_state(ByteWriter &out) const {
  out.u16(uint16_t(marbles_.size()));
  for (const Marble &m : marbles_) {
    out.f32(m.x);
    out.f32(m.y);
    out.f32(m.vx);
    out.f32(m.vy);
  }
  out.u32(taps_);
  out.u8(taps_known_ ? 1 : 0);
}

bool MarblesEffect::load_state(ByteReader &in) {
  if (in.u16() != marbles_.size())
    return false;  // another count: another configuration
  std::vector<Marble> loaded = marbles_;
  for (Marble &m : loaded) {
    m.x = in.f32();
    m.y = in.f32();
    m.vx = in.f32();
    m.vy = in.f32();
  }
  const uint32_t taps = in.u32();
  const bool known = in.u8() != 0;
  if (!in.done())
    return false;
  for (const Marble &m : loaded)  // nothing that is not a number reaches an int (the drawing's pixel coordinates)
    if (!std::isfinite(m.x) || !std::isfinite(m.y) || !std::isfinite(m.vx) || !std::isfinite(m.vy))
      return false;
  marbles_ = loaded;
  taps_ = taps;
  taps_known_ = known;
  return true;
}

void MarblesEffect::draw_step(Canvas &canvas, const EffectContext &ctx) {
  // The gravity on the canvas (its y goes down), from the accelerometer's reading (capabilities.h, Sensed)
  const float gx = -ctx.sensed.acceleration[0], gy = ctx.sensed.acceleration[1];
  if (taps_known_ && ctx.sensed.taps != taps_) {
    for (Marble &m : marbles_) {  // a knock: they jump against the gravity, and a little sideways
      const float kick = fx::rangef(ctx.rng, 1.0f, 2.5f);
      m.vx += -gx * kick + fx::rangef(ctx.rng, -1.0f, 1.0f);
      m.vy += -gy * kick * 1.6f;
    }
  }
  taps_ = ctx.sensed.taps;
  taps_known_ = true;
  const float width = float(canvas.width()), height = float(canvas.height());
  for (int sub = 0; sub < kSubsteps; sub++) {
    for (Marble &m : marbles_) {
      m.vx = (m.vx + gx * kPull) * kRolling;
      m.vy = (m.vy + gy * kPull) * kRolling;
      m.x += m.vx;
      m.y += m.vy;
      if (m.x < kRadius) {
        m.x = kRadius;
        m.vx = -m.vx * kWall;
      } else if (m.x > width - kRadius) {
        m.x = width - kRadius;
        m.vx = -m.vx * kWall;
      }
      if (m.y < kRadius) {
        m.y = kRadius;
        m.vy = -m.vy * kWall;
      } else if (m.y > height - kRadius) {
        m.y = height - kRadius;
        m.vy = -m.vy * kWall;
      }
    }
    knock();
  }
  draw(canvas);
}

// The knocks between marbles: each pair that overlaps is pushed apart, and the speed between them along the line of
// their centres exchanged, minus what the knock loses.
void MarblesEffect::knock() {
  const size_t n = marbles_.size();
  const float touch = 4 * kRadius * kRadius;
  for (size_t i = 0; i < n; i++)
    for (size_t j = i + 1; j < n; j++) {
      Marble &a = marbles_[i], &b = marbles_[j];
      const float dx = b.x - a.x, dy = b.y - a.y, d2 = dx * dx + dy * dy;
      if (d2 >= touch || d2 == 0)
        continue;
      const float d = std::sqrt(d2), nx = dx / d, ny = dy / d, push = (2 * kRadius - d) * 0.5f;
      a.x -= nx * push;
      a.y -= ny * push;
      b.x += nx * push;
      b.y += ny * push;
      const float closing = (b.vx - a.vx) * nx + (b.vy - a.vy) * ny;
      if (closing < 0) {
        const float impulse = -closing * kKnock;
        a.vx -= nx * impulse;
        a.vy -= ny * impulse;
        b.vx += nx * impulse;
        b.vy += ny * impulse;
      }
    }
}

void MarblesEffect::draw(Canvas &canvas) const {
  const int width = canvas.width(), height = canvas.height();
  uint8_t *out = canvas.data();
  for (int y = 0; y < height; y++)  // the felt: a fine weave of two greens
    for (int x = 0; x < width; x++, out += 3) {
      const bool odd = ((x + y) & 1) != 0;
      out[0] = odd ? 14 : 12;
      out[1] = odd ? 22 : 19;
      out[2] = odd ? 16 : 14;
    }
  out = canvas.data();
  const float inverse = 1.0f / (kRadius * kRadius);
  for (const Marble &m : marbles_) {
    const uint8_t *color = kPalette[m.color];
    const int x0 = int(fx::floor(m.x - kRadius)), y0 = int(fx::floor(m.y - kRadius));
    for (int y = std::max(0, y0); y <= std::min(height - 1, y0 + 7); y++)
      for (int x = std::max(0, x0); x <= std::min(width - 1, x0 + 7); x++) {
        const float dx = float(x) + 0.5f - m.x, dy = float(y) + 0.5f - m.y;
        const float q = (dx * dx + dy * dy) * inverse;
        if (q > 1)
          continue;
        // lit from the top left: a highlight there, darker towards the rim
        const float hx = dx + 1.3f, hy = dy + 1.3f;
        const float lit = std::max(0.0f, 1.0f - (hx * hx + hy * hy) * (1.0f / 2.2f));
        const float dark = 0.55f + 0.45f * (1 - q);
        uint8_t *p = out + (size_t(y) * size_t(width) + size_t(x)) * 3;
        for (int c = 0; c < 3; c++)
          p[c] = uint8_t(std::min(255.0f, float(color[c]) * dark + 200.0f * lit) + 0.5f);
      }
  }
}

void register_marbles(Registry &registry) {
  registry.effects().add("marbles", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new MarblesEffect(params));
  });
}

}  // namespace megazillo
