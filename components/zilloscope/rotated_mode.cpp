#include "rotated_mode.h"

namespace zilloscope {

const std::vector<int> &RotatedMode::showable_list(const Inputs &inputs) {
  showable_.clear();
  showable_items_(inputs, showable_);
  return showable_;
}

RotationShown RotatedMode::shown(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice) {
  const std::vector<int> &showable = showable_list(inputs);
  return rotation_.shown(now_ms, showable, choice, forced_(now_ms, inputs, showable));
}

void RotatedMode::render(Canvas &canvas, const ModeContext &ctx) {
  const RotationShown shown = this->shown(ctx.now_ms, ctx.inputs, ctx.choice != nullptr ? *ctx.choice : ItemChoice());
  if (shown.item < 0) {
    draw_nothing_(canvas, ctx);
    return;
  }
  const uint8_t count = uint8_t(showable_.size());
  rotation_.render(canvas, shown, [&](Canvas &target, int index, uint64_t since_ms) {
    draw_item_(target, index, since_ms, ItemRotation::position(index, showable_), count, ctx);
  });
}

}  // namespace zilloscope
