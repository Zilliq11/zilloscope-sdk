#pragma once
// The core's hashes, each written once: the same 32 bits on the ESP32, natively and in WebAssembly.
#include <cstddef>
#include <cstdint>
#include <string>

namespace zilloscope {

constexpr uint32_t kFnvOffset = 2166136261u;
constexpr uint32_t kFnvPrime = 16777619u;

// FNV-1a of `length` bytes, continuing from `hash` (kFnvOffset to start).
inline uint32_t fnv1a(uint32_t hash, const void *data, size_t length) {
  const uint8_t *p = static_cast<const uint8_t *>(data);
  for (size_t i = 0; i < length; i++) {
    hash ^= p[i];
    hash *= kFnvPrime;
  }
  return hash;
}
inline uint32_t fnv1a(const std::string &text) { return fnv1a(kFnvOffset, text.data(), text.size()); }

// FNV-1 (multiply, then xor): ESPHome's fnv1_hash, the key of an entity or a service in its native API.
inline uint32_t fnv1(const std::string &text) {
  uint32_t hash = kFnvOffset;
  for (unsigned char c : text) {
    hash *= kFnvPrime;
    hash ^= c;
  }
  return hash;
}

// MurmurHash3's finalizer: every bit of `h` stirred into every bit of the result.
inline uint32_t mix32(uint32_t h) {
  h ^= h >> 16;
  h *= 0x85ebca6bu;
  h ^= h >> 13;
  h *= 0xc2b2ae35u;
  h ^= h >> 16;
  return h;
}

// Another finalizer, lowbias32 (C. Wellons): orders the dissolve's pixels and the views' sparkles.
inline uint32_t lowbias32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

}  // namespace zilloscope
