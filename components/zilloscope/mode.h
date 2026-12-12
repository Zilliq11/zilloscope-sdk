#pragma once
// Modes: what the display shows in its main state. A mode holds data and behaviour (time, Home Assistant inputs);
// its view, brought by the project, draws them (one view interface per mode type, e.g. ClockView). The "effects"
// mode and the "stream" pseudo-mode are handled by the controller itself.
//
// Determinism: a mode and its view draw from the step's time and their data only, without state of their own; the
// paint mode keeps a canvas, changed between steps by the platform, and is not mirrored (mirrored()).
#include <cstdint>
#include <string>
#include <vector>

#include "../zilloscope_gfx/canvas.h"
#include "../zilloscope_gfx/rng.h"
#include "display_state.h"
#include "inputs.h"
#include "remote_icons.h"
#include "types.h"

namespace zilloscope {

// A mode draws on a cleared canvas, at each step, from these alone.
struct ModeContext {
  uint64_t now_ms;  // the step's time (step x kStepMs)
  uint32_t dt_ms;   // kStepMs
  const WallClock &clock;
  const Inputs &inputs;  // a mode reads its own under its name: "<name>.<field>"
  Rng &rng;              // seeded from (seed, mode name, step): the same draws at the same step everywhere
  const ItemChoice *choice = nullptr;  // a mode shown item by item: Home Assistant's choice (nullptr: none)
  const RemoteIcons *images = nullptr;  // the pictures it asked for (pictures()), each once decoded (nullptr: none)
};

// What a view receives besides its mode's data. A view keeps no state from one step to the next.
struct ViewContext {
  uint64_t now_ms;
  uint32_t dt_ms;
};

// A Home Assistant value a mode reads: the state of `entity`, or its `attribute`, stored in Inputs under `key`.
// The ESPHome binding subscribes to it, the simulator offers it in its page.
struct InputSpec {
  std::string key;  // "<mode name>.<field>", e.g. "meteo.condition"
  std::string entity;
  std::string attribute;  // empty: the state
};

class Mode {
 public:
  virtual ~Mode() = default;
  virtual const char *type() const = 0;
  virtual void render(Canvas &canvas, const ModeContext &ctx) = 0;
  virtual std::vector<InputSpec> inputs() const { return {}; }
  // The pictures it shows that the platform downloads (remote_icons.h: a player's cover), asked at each step it is
  // shown, before it renders; it finds them in ModeContext::images under their names. Their addresses come from its
  // inputs: the same requests on the device and in the mirrors.
  virtual void pictures(const Inputs &inputs, std::vector<PictureWant> &out) const {}
  // False for a mode drawn from data the mirrors do not receive (the paint mode's canvas, sent by the web page to the
  // device only): a mirror then cannot know the frame (Controller::frame_known) and shows a placeholder.
  virtual bool mirrored() const { return true; }

  // A mode shown item by item (RotatedMode, rotated_mode.h: the tiles, the media): the names of its items, in their
  // order (none for the others), which Home Assistant chooses from (the core's item service, its Current Item sensor).
  virtual std::vector<std::string> item_names() const { return {}; }
  // The item it shows at `now_ms` with that choice (an index of item_names()), -1 for none.
  virtual int shown_item(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice) { return -1; }
  // The item `step` places after `from` (-1 before it), among those it would show: the next and previous buttons.
  virtual int step_item(int from, int step, const Inputs &inputs) { return -1; }
  const std::string &name() const { return name_; }
  // Its name, set once right after it is made (Controller, the tests), before anything else is asked of it.
  void set_name(const std::string &name) {
    name_ = name;
    named();
  }

 protected:
  // Its name is set: where a mode makes its input keys, "<name>.<field>", once.
  virtual void named() {}

 private:
  std::string name_;  // seen by Home Assistant (services, sensors)
};


// The "effects" mode: draws nothing itself, the controller shows the current effect (registered by the core).
class EffectsMode : public Mode {
 public:
  const char *type() const override { return "effects"; }
  void render(Canvas &canvas, const ModeContext &ctx) override {}
};

}  // namespace zilloscope
