#pragma once
// Setting up an extension in place (PLAN-CAPABILITIES, H14): an assistant of a few steps, led by the controller, that
// measures, lets the user act, then keeps a result. An extension that has one returns it from Extension::setup().
//
// The procedure is described in data (SetupInfo: steps, live values, commands), so that the display's page draws it
// without code of its own for each extension. Its logic is the extension's: at each step of the session it measures
// (on_step, from the step's snapshot), takes the commands, says whether the step's condition is met (ready). Applying
// gives a result, values as text by key, which the controller keeps in the settings store (settings_store.h, under
// the procedure's version: a result kept under another version is not read back) and hands to the extension (use).
// Cancelling hands back the result kept before; resetting erases it (the YAML's values again).
//
// A result acts in the extension, before the values the effects get (Sensed), or through what the controller already
// publishes (the brightness): the mirrors never recompute it. During a session the display shows the setup screen
// (setup_screen.h): the extension, the step and its instruction, from the display state alone.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace zilloscope {

struct StepContext;

// A value the page shows while a step runs (live, by its key).
struct SetupValue {
  std::string key, label, unit;
};

// A command of a step: a button (its value "press") or a bounded slider (its value as text). A slider starts at the
// live value of its own key when the step gives one (on_step), else at its minimum. The controller hands a procedure a
// slider's value only as a finite number within [min, max] (Controller::setup_command): the procedure reads it with
// std::strtof and bounds it no further.
struct SetupControl {
  enum class Kind : uint8_t { BUTTON, SLIDER };
  Kind kind{Kind::BUTTON};
  std::string key, label;
  float min{0}, max{1}, step{1};
};

struct SetupStepInfo {
  std::string instruction;  // short: the display shows it (setup_screen.h)
  std::vector<SetupValue> values;
  std::vector<SetupControl> controls;
};

struct SetupInfo {
  std::string title;                 // as the display shows it (capitals)
  std::vector<SetupStepInfo> steps;  // one at least
  std::vector<std::string> results;  // the keys of the result it keeps (none: a check or an action, nothing kept)
  uint32_t version{1};               // of the result's form: a result kept under another one is not read back
};

using SetupValues = std::map<std::string, std::string>;

// A number of a kept result (SetupProcedure::use): `out` set only when the key is there and its value wholly a finite
// number within [min, max] (a result kept by another firmware, or edited by hand, is then not used).
inline bool kept_number(const SetupValues &kept, const char *key, float min, float max, float &out) {
  const auto found = kept.find(key);
  if (found == kept.end() || found->second.empty())
    return false;
  char *end = nullptr;
  const float value = std::strtof(found->second.c_str(), &end);
  if (*end != '\0' || !std::isfinite(value) || value < min || value > max)
    return false;
  out = value;
  return true;
}

class SetupProcedure {
 public:
  virtual ~SetupProcedure() = default;
  virtual const SetupInfo &info() const = 0;
  // A session starts.
  virtual void begin(const StepContext &context) {}
  // At each step of the display while the session is on its step `index`: measures, and sets the live values.
  virtual void on_step(size_t index, const StepContext &context, SetupValues &live) {}
  // A command of step `index` (SetupControl's key; a button: "press").
  virtual void on_command(size_t index, const std::string &key, const std::string &value) {}
  // Whether step `index`'s condition is met: the session goes on (next, or apply after the last one) only then.
  virtual bool ready(size_t index) const { return true; }
  // Applying, after the last step: the result to keep, by key (info().results).
  virtual SetupValues result() const { return {}; }
  // The result in use: the one kept (at the start, after applying, when a session is cancelled), or none (nothing
  // kept, or reset: the YAML's values).
  virtual void use(const SetupValues &kept) {}
};

}  // namespace zilloscope
