#include "item_rotation.h"

namespace zilloscope {

ItemRotation::ItemRotation(const Params &params, const std::vector<std::string> &default_names)
    : transition_ms_(uint32_t(param_int(params, "transition_ms", 400))) {
  const uint32_t dwell_ms = uint32_t(param_int(params, "dwell_ms", 8000));
  Transition transition = Transition::SLIDE_LEFT;
  transition_from_name(param_text(params, "transition", "slide_left"), transition);
  for (size_t i = 0; i < default_names.size(); i++) {
    const std::string at = "i" + std::to_string(i) + ".";
    Item item;
    item.name = param_text(params, (at + "name").c_str());
    if (item.name.empty())
      item.name = default_names[i];
    item.dwell_ms = uint32_t(param_int(params, (at + "dwell_ms").c_str(), dwell_ms));
    if (item.dwell_ms == 0)
      item.dwell_ms = 1;
    item.transition = transition;
    const std::string own = param_text(params, (at + "transition").c_str());
    if (!own.empty())
      transition_from_name(own, item.transition);
    items_.push_back(std::move(item));
  }
}

std::vector<std::string> ItemRotation::names() const {
  std::vector<std::string> names;
  for (const Item &item : items_)
    names.push_back(item.name);
  return names;
}

RotationShown ItemRotation::shown(uint64_t now_ms, const std::vector<int> &showable, const ItemChoice &choice,
                                  const RotationForced &forced) const {
  RotationShown shown;
  // Home Assistant's choice: the item from its step (the transition from the one shown then), for its dwell, or for
  // as long as the rotation is off.
  const bool chosen = choice.item >= 0 && size_t(choice.item) < items_.size() &&
                      now_ms >= uint64_t(choice.since_step) * kStepMs;
  const uint64_t chosen_ms = uint64_t(choice.since_step) * kStepMs;
  if (chosen && (!choice.rotate || now_ms - chosen_ms < items_[size_t(choice.item)].dwell_ms)) {
    const Item &item = items_[size_t(choice.item)];
    shown.item = choice.item;
    shown.since_ms = chosen_ms;
    const uint64_t elapsed = now_ms - chosen_ms;
    if (choice.from >= 0 && size_t(choice.from) < items_.size() && choice.from != choice.item &&
        item.transition != Transition::CUT && elapsed < transition_ms_) {
      shown.previous = choice.from;
      shown.elapsed_ms = uint32_t(elapsed);
      shown.transition = item.transition;
    }
    return shown;
  }
  if (showable.empty())
    return shown;
  if (forced.item >= 0) {
    shown.item = forced.item;
    shown.since_ms = forced.since_ms;
    return shown;
  }
  // In turn, each for its dwell: from the epoch; after a chosen item, from the end of its dwell and from the item
  // after it in the list.
  const size_t count = showable.size();
  size_t first = 0;
  uint64_t origin = 0;
  if (chosen) {
    origin = chosen_ms + items_[size_t(choice.item)].dwell_ms;
    while (first < count && showable[first] <= choice.item)
      first++;
    first %= count;
  }
  auto ordered = [&](size_t k) { return showable[(first + k) % count]; };
  uint64_t cycle = 0;
  for (int index : showable)
    cycle += items_[size_t(index)].dwell_ms;
  const uint64_t since_origin = now_ms - origin;
  uint64_t at = since_origin % cycle, start = 0;
  size_t position = 0;
  while (at >= start + items_[size_t(ordered(position))].dwell_ms) {
    start += items_[size_t(ordered(position))].dwell_ms;
    position++;
  }
  const Item &item = items_[size_t(ordered(position))];
  shown.item = ordered(position);
  shown.since_ms = now_ms - (at - start);
  const uint64_t elapsed = now_ms - shown.since_ms;
  // Before the first of the first turn after a choice: the chosen item; otherwise the one before in the turn.
  const int previous = chosen && position == 0 && since_origin < cycle ? choice.item
                                                                        : ordered((position + count - 1) % count);
  if (previous != shown.item && item.transition != Transition::CUT && elapsed < transition_ms_) {
    shown.previous = previous;
    shown.elapsed_ms = uint32_t(elapsed);
    shown.transition = item.transition;
  }
  return shown;
}

int ItemRotation::step(int from, int step, const std::vector<int> &showable) const {
  std::vector<int> order = showable;
  if (order.empty())
    for (size_t i = 0; i < items_.size(); i++)
      order.push_back(int(i));
  if (order.empty())
    return -1;
  const int count = int(order.size());
  for (int k = 0; k < count; k++)
    if (order[size_t(k)] == from)
      return order[size_t(((k + step) % count + count) % count)];
  // From an item it would not show (or none): the next one after it in the list, or the one before it
  if (step >= 0) {
    for (int index : order)
      if (index > from)
        return index;
    return order.front();
  }
  for (int k = count - 1; k >= 0; k--)
    if (order[size_t(k)] < from)
      return order[size_t(k)];
  return order.back();
}

uint8_t ItemRotation::position(int item, const std::vector<int> &showable) {
  for (size_t k = 0; k < showable.size(); k++)
    if (showable[k] == item)
      return uint8_t(k);
  return uint8_t(0);
}

uint32_t ItemRotation::seed_(const RotationShown &shown) {
  return transition_hash(uint32_t(shown.since_ms) ^ transition_hash(uint32_t(shown.since_ms >> 32)));
}

}  // namespace zilloscope
