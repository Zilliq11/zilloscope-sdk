#pragma once
// Capabilities: optional hardware functions a display enables at build time (zilloscope: capabilities:, in its shared
// YAML). The device binds each one to a generic ESPHome component (a sensor, ESPHome's motion component...); the
// simulator brings its own, or reports it absent. Each is an extension declared by its component (zilloscope_<name>,
// registry.py's capabilities()): the same names, in the same order, by name (tests/tools/test_core_tables.py).
//
// At run time a capability is present or not (a card taken out, a sensor unavailable): the platform tells the
// controller, which applies it at the start of a step and publishes it in the display state. The values the
// capabilities sense (Sensed) are taken at the start of a step too, rounded, and only ever read from there.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace zilloscope {

enum class Capability : uint8_t { LIGHT, MIC, MOTION, PRESENCE, RTC, SD, SPEAKER, COUNT };
inline constexpr size_t kCapabilityCount = size_t(Capability::COUNT);
// light: an illuminance sensor; mic: a microphone's sound level; motion: an IMU; presence: a presence sensor; rtc: a
// battery-backed real-time clock (a chip); sd: a microSD card; speaker: a speaker.
inline constexpr const char *kCapabilityNames[] = {"light", "mic", "motion", "presence", "rtc", "sd", "speaker"};
// As the unavailable screen shows them (unavailable.h).
inline constexpr const char *kCapabilityLabels[] = {"LIGHT", "MIC", "MOTION", "PRESENCE", "RTC", "SD CARD", "SPEAKER"};

// A set of capabilities, one bit each (bit n: Capability n).
using CapabilityMask = uint32_t;
constexpr CapabilityMask capability_bit(Capability capability) { return CapabilityMask(1) << unsigned(capability); }
inline constexpr CapabilityMask kAllCapabilities = (CapabilityMask(1) << kCapabilityCount) - 1;

inline bool capability_from_name(const char *name, Capability &capability) {
  for (size_t i = 0; i < kCapabilityCount; i++)
    if (std::strcmp(name, kCapabilityNames[i]) == 0) {
      capability = Capability(i);
      return true;
    }
  return false;
}

// The values the capabilities sense, as the controller hands them to the effects at a step. A value whose capability
// is not present holds its default.
struct Sensed {
  float lux{0};                       // light: illuminance, in lux (whole)
  bool presence{false};               // presence: someone there
  // motion: along the display's x, y and z, in g (1/256 g), as an accelerometer reads it (the axes of a phone): x
  // to the right of the picture, y up it, z out of it towards the viewer; still, it reads the reverse of the gravity,
  // (0, 1, 0) for a display standing upright, (0, 0, 1) for one lying face up. The gravity on the canvas (whose y goes
  // down) is then (-x, y). The hardware YAML's axis_map brings the IMU's axes to these.
  float acceleration[3]{0, 0, 0};
  uint32_t taps{0};                   // motion: the taps on the frame so far (the binding counts them; a change is one)
  float sound_level{0};               // mic: the sound level in dBFS, 0 the loudest, negative below (tenths)
  // mic: the same level brought between the room's quiet (0) and a loud noise (1), as its setup assistant measured
  // them (mic_setup.h; -60 and -20 dBFS without it), for the effects that follow the sound (1/255)
  float loudness{0};
};

namespace detail {
inline float round_to(float value, float steps) { return std::isfinite(value) ? std::floor(value * steps + 0.5f) / steps : 0; }
}  // namespace detail

// Rounded as the controller keeps them: the platform's noise below these steps changes nothing.
inline Sensed quantize(const Sensed &in) {
  Sensed out;
  out.lux = detail::round_to(in.lux, 1);
  out.presence = in.presence;
  out.taps = in.taps;
  for (int i = 0; i < 3; i++)
    out.acceleration[i] = detail::round_to(in.acceleration[i], 256);
  out.sound_level = detail::round_to(in.sound_level, 10);
  out.loudness = detail::round_to(in.loudness, 255);
  return out;
}

}  // namespace zilloscope
