#pragma once
// What a mirror needs to follow a live effect (EffectCapabilities::live: an effect that draws what the display senses):
// a snapshot of the effect's state, taken by the device at a step, then the values sensed at each step after it. The
// mirror loads the snapshot and runs the same steps with the same values: the same pixels as the device. Bytes in
// little-endian order, floats bit for bit (their exact value: a simulation drifts apart from the smallest error).
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "bytes.h"
#include "capabilities.h"

namespace zilloscope {

namespace detail {
// A quantized value (capabilities.h, quantize: a whole number of steps, divided by `steps`) as that whole number:
// read back as float(n) / steps, the very float quantize gave.
inline long whole_steps(float value, float steps, long low, long high) {
  const float n = std::floor(value * steps + 0.5f);
  return n < float(low) ? low : n > float(high) ? high : long(n);
}
}  // namespace detail

// The values of one step, only those of the capabilities in `mask` (the live ones of the running effect), as the
// controller keeps them (quantized), so written as whole numbers of their steps. The mask first.
inline void write_sensed(ByteWriter &w, const Sensed &s, CapabilityMask mask) {
  w.u8(uint8_t(mask));
  if (mask & capability_bit(Capability::LIGHT))
    w.u32(uint32_t(detail::whole_steps(s.lux, 1, 0, 2147483647L)));
  if (mask & capability_bit(Capability::PRESENCE))
    w.u8(s.presence ? 1 : 0);
  if (mask & capability_bit(Capability::MOTION)) {
    for (float a : s.acceleration)
      w.i16(int16_t(detail::whole_steps(a, 256, -32768, 32767)));
    w.u32(s.taps);
  }
  if (mask & capability_bit(Capability::MIC)) {
    w.i16(int16_t(detail::whole_steps(s.sound_level, 10, -32768, 32767)));
    w.u8(uint8_t(detail::whole_steps(s.loudness, 255, 0, 255)));
  }
}

// Reads what write_sensed wrote: the values it carries, the others at their default.
inline Sensed read_sensed(ByteReader &r, CapabilityMask *mask = nullptr) {
  const CapabilityMask m = r.u8();
  Sensed s;
  if (m & capability_bit(Capability::LIGHT))
    s.lux = float(r.u32());
  if (m & capability_bit(Capability::PRESENCE))
    s.presence = r.u8() != 0;
  if (m & capability_bit(Capability::MOTION)) {
    for (float &a : s.acceleration)
      a = float(r.i16()) / 256;
    s.taps = r.u32();
  }
  if (m & capability_bit(Capability::MIC)) {
    s.sound_level = float(r.i16()) / 10;
    s.loudness = float(r.u8()) / 255;
  }
  if (mask != nullptr)
    *mask = m;
  return s;
}

}  // namespace zilloscope
