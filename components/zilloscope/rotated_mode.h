#pragma once
// A mode shown item by item (the tiles mode, the media mode): what every such mode shares around its ItemRotation
// (item_rotation.h). Home Assistant's choice and the next and previous buttons (Mode's item methods), what is shown at
// a step and its transition, the place of an item among those shown (the page dots). The mode says which items it can
// show at a step, may bring one on screen by itself, and draws an item, or the screen without any.
#include <cstdint>
#include <string>
#include <vector>

#include "item_rotation.h"
#include "mode.h"

namespace zilloscope {

class RotatedMode : public Mode {
 public:
  void render(Canvas &canvas, const ModeContext &ctx) override;
  std::vector<std::string> item_names() const override { return rotation_.names(); }
  int shown_item(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice) override {
    return shown(now_ms, inputs, choice).item;
  }
  int step_item(int from, int step, const Inputs &inputs) override {
    return rotation_.step(from, step, showable_list(inputs));
  }

  // What render() shows at `now_ms`: the item (an index in the YAML's list), and during a transition the one before
  // it and the transition's elapsed time (ItemRotation::shown, with Home Assistant's choice). For the tests too.
  RotationShown shown(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice = ItemChoice());

 protected:
  // `default_names`: one per item, its name when the options give none (ItemRotation).
  RotatedMode(const Params &params, const std::vector<std::string> &default_names)
      : rotation_(params, default_names) {}

  // The items it can show at this step, indexes in ascending order, into `out` (empty when called).
  virtual void showable_items_(const Inputs &inputs, std::vector<int> &out) = 0;
  // An item it brings on screen by itself at `now_ms`, among `showable` (none by default).
  virtual RotationForced forced_(uint64_t now_ms, const Inputs &inputs, const std::vector<int> &showable) const {
    return RotationForced();
  }
  // Draws item `index`, on screen since `since_ms`, the `position`-th of the `count` it can show.
  virtual void draw_item_(Canvas &canvas, int index, uint64_t since_ms, uint8_t position, uint8_t count,
                          const ModeContext &ctx) = 0;
  // Nothing to show (nothing drawn by default).
  virtual void draw_nothing_(Canvas &canvas, const ModeContext &ctx) {}

  // The items it can show at this step (showable_items_), kept until the next call.
  const std::vector<int> &showable_list(const Inputs &inputs);
  const ItemRotation &rotation() const { return rotation_; }

 private:
  ItemRotation rotation_;
  std::vector<int> showable_;  // reused at every step
};

}  // namespace zilloscope
