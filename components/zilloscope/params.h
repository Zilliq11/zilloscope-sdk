#pragma once
// Options of a mode, an effect, a view or a screen, as text, the way the YAML gives them. The ESPHome binding and
// the configuration generated for the simulator and the mirrors pass the same text, so every platform reads it the
// same way.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>

namespace zilloscope {

using Params = std::map<std::string, std::string>;

inline std::string param_text(const Params &params, const char *key, const char *fallback = "") {
  auto it = params.find(key);
  return it == params.end() ? std::string(fallback) : it->second;
}

// Decimal, or hexadecimal after 0x: "010" is ten (the test bench sends free text, not only the YAML's).
inline long param_int(const Params &params, const char *key, long fallback) {
  auto it = params.find(key);
  if (it == params.end() || it->second.empty())
    return fallback;
  const char *text = it->second.c_str();
  const char *digits = text + (*text == '-' || *text == '+' ? 1 : 0);
  const int base = digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X') ? 16 : 10;
  char *end = nullptr;
  const long value = std::strtol(text, &end, base);
  return *end == '\0' ? value : fallback;
}

// true, 1, yes, on / false, 0, no, off (the YAML gives true or false); anything else: the fallback.
inline bool param_bool(const Params &params, const char *key, bool fallback) {
  auto it = params.find(key);
  if (it == params.end())
    return fallback;
  const std::string &v = it->second;
  if (v == "true" || v == "1" || v == "yes" || v == "on")
    return true;
  if (v == "false" || v == "0" || v == "no" || v == "off")
    return false;
  return fallback;
}

// A number, wholly; the fallback for an empty text or another (a part of a table option: the tiles' thresholds).
inline float text_float(const std::string &text, float fallback) {
  if (text.empty())
    return fallback;
  char *end = nullptr;
  const float value = std::strtof(text.c_str(), &end);
  // strtof also reads nan and inf, which no schema allows (the test bench could send them)
  return *end == '\0' && std::isfinite(value) ? value : fallback;
}

inline float param_float(const Params &params, const char *key, float fallback) {
  auto it = params.find(key);
  return it == params.end() ? fallback : text_float(it->second, fallback);
}

// 0xRRGGBB, #RRGGBB or a decimal number; the fallback for an empty text or another.
inline uint32_t text_color(const std::string &text, uint32_t fallback) {
  if (text.empty())
    return fallback;
  const char *start = text.c_str();
  int base = 10;
  if (text[0] == '#') {
    start++;
    base = 16;
  } else if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
    base = 16;
  }
  char *end = nullptr;
  const unsigned long value = std::strtoul(start, &end, base);
  return *end == '\0' ? uint32_t(value & 0xFFFFFF) : fallback;
}

inline uint32_t param_color(const Params &params, const char *key, uint32_t fallback) {
  auto it = params.find(key);
  return it == params.end() ? fallback : text_color(it->second, fallback);
}

}  // namespace zilloscope
