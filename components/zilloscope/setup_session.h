#pragma once
// The setup assistants of a display's extensions (setup.h): one session at a time, its step and live values, the
// results kept in the settings store under each procedure's version (with the day they were applied), the YAML's
// values while none is kept, and the state each extension publishes (setup_state). The controller owns one and keeps
// its setup_* calls as a facade: it alone decides when a session may run (not on a mirror, only over the modes), and
// gives it the extensions' procedures, the store and the publisher.
#include <cstdint>
#include <functional>
#include <map>
#include <string>

#include "../zilloscope_gfx/canvas.h"
#include "extension.h"
#include "settings_store.h"
#include "setup.h"
#include "types.h"

namespace zilloscope {

class SetupSession {
 public:
  // The extension's procedure, nullptr without one; called again for each use (the extensions outlive the session)
  using Find = std::function<SetupProcedure *(const std::string &extension)>;

  // changed: what the display state carries changed (a session begun, its step, its end)
  SetupSession(Find find, std::function<void()> changed) : find_(std::move(find)), changed_(std::move(changed)) {}

  void set_store(SettingsStore *store) {
    store_ = store;
    cache_.clear();
  }
  void set_publisher(Extension::Publisher publisher) { publisher_ = std::move(publisher); }
  void add_default(const std::string &extension, const std::string &key, const std::string &value);

  // Controller::setup_* (controller.h) for what each does; the caller checks the display first.
  bool begin(const std::string &extension, const StepContext &context);
  bool command(const std::string &key, const std::string &value);
  bool next(const WallClock &clock);  // the day it is applied, when the clock is known
  bool cancel();
  bool reset(const std::string &extension);
  bool kept(const std::string &extension) const;
  bool ready() const;
  std::string state(const std::string &extension) const;
  SetupValues values(const std::string &extension) const;

  // At the start: the extension's procedure given its kept result (or the YAML's values), its state published
  void apply_kept(const std::string &extension);
  // A step: the running procedure's measures, from the step's snapshot
  void on_step(const StepContext &context);
  // The setup screen of the running session (the extension's name alone without its procedure's text)
  void render(Canvas &canvas) const;
  // A mirror follows the session from the display state
  void follow(const std::string &extension, uint32_t step) {
    extension_ = extension;
    step_ = step;
  }

  const std::string &extension() const { return extension_; }
  uint32_t step() const { return step_; }
  const SetupValues &live() const { return live_; }

 private:
  // setup_state() and setup_values() as last read, by extension: the web channel asks for them at every step, and the
  // device reads them from its NVS; forgotten when they can change (applied, reset, a YAML value, another store)
  struct Cache {
    bool state_known{false}, values_known{false};
    std::string state;
    SetupValues values;
  };

  bool load_(const std::string &extension, const SetupInfo &info, SetupValues &kept) const;
  std::string state_read_(const std::string &extension) const;  // from the store, not cached
  void publish_state_(const std::string &extension);
  void end_();

  Find find_;
  std::function<void()> changed_;
  SettingsStore *store_{nullptr};
  Extension::Publisher publisher_;
  // The session (a mirror: as the display state says), and the live values of its last step
  std::string extension_;
  uint32_t step_{0};
  SetupValues live_;
  std::map<std::string, SetupValues> defaults_;  // by extension
  mutable std::map<std::string, Cache> cache_;
};

}  // namespace zilloscope
