#pragma once
// Home Assistant values read by the screens, by key (e.g. "weather.condition"). The binding fills them from its
// Home Assistant subscriptions, the simulator from the API or its page, a mirror from the card's.
//
// Each value keeps its history, for the animations of a change (the tiles mode): the value before it, and the step it
// changed at, set by whoever receives the value (Controller::set_input: the step it applies from). The first value
// received has no previous one, so a mirror that joins late plays no change already begun. Checked by
// tests/input-history/vectors.txt (tests/contracts_test.cpp), natively and in WebAssembly.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>

#include "types.h"

namespace zilloscope {

class Inputs {
 public:
  // A new value at `step`; the same value again changes nothing.
  void set(const std::string &key, const std::string &value, uint32_t step) {
    auto it = values_.find(key);
    if (it == values_.end()) {
      values_.emplace(key, Entry{value, std::string(), step, false});
      return;
    }
    Entry &entry = it->second;
    if (entry.value == value)
      return;
    entry.previous = std::move(entry.value);
    entry.value = value;
    entry.step = step;
    entry.has_previous = true;
  }
  // The value, if usable (neither missing, empty, "unavailable" nor "unknown"); else nullptr.
  const std::string *usable(const std::string &key) const {
    auto it = values_.find(key);
    return it == values_.end() || !usable_(it->second.value) ? nullptr : &it->second.value;
  }
  bool has(const std::string &key) const { return usable(key) != nullptr; }
  std::string text(const std::string &key) const {
    auto it = values_.find(key);
    return it == values_.end() ? std::string() : it->second.value;
  }
  float number(const std::string &key) const { return number_(usable(key)); }

  // The value before the last change, if there was one and it is usable; else nullptr (the first value received,
  // or a change from "unavailable").
  const std::string *previous(const std::string &key) const {
    auto it = values_.find(key);
    return it == values_.end() || !it->second.has_previous || !usable_(it->second.previous) ? nullptr
                                                                                            : &it->second.previous;
  }
  float previous_number(const std::string &key) const { return number_(previous(key)); }
  // The step of the last change (of the first value if it never changed); false if the key has no value.
  bool changed_step(const std::string &key, uint32_t &step) const {
    auto it = values_.find(key);
    if (it == values_.end())
      return false;
    step = it->second.step;
    return true;
  }
  // The time of the last change, on the clock of the steps (step × kStepMs, the now_ms modes and screens get): its
  // age is now_ms − changed_ms. False if the key has no value.
  bool changed_ms(const std::string &key, uint64_t &ms) const {
    uint32_t step;
    if (!changed_step(key, step))
      return false;
    ms = uint64_t(step) * kStepMs;
    return true;
  }
  // The age at `now_ms` of the last change: a change from a usable value (previous()), not the first value received;
  // 0 for a change dated after the step (a mirror given a value for a step to come). False without such a change.
  // The modes' animations of a change count from it (the tiles' rows, the media volume, the flights' blend).
  bool change_age_ms(const std::string &key, uint64_t now_ms, uint64_t &age) const {
    uint64_t changed = 0;
    if (previous(key) == nullptr || !changed_ms(key, changed))
      return false;
    age = now_ms >= changed ? now_ms - changed : 0;
    return true;
  }

 private:
  struct Entry {
    std::string value;
    std::string previous;
    uint32_t step;
    bool has_previous;
  };
  static bool usable_(const std::string &value) {
    return !value.empty() && value != "unavailable" && value != "unknown";
  }
  static float number_(const std::string *value) {
    if (value == nullptr)
      return NAN;
    char *end = nullptr;
    const float result = std::strtof(value->c_str(), &end);
    return end == value->c_str() ? NAN : result;
  }
  std::map<std::string, Entry> values_;
};

}  // namespace zilloscope
