#pragma once
// The rotation of a mode shown item by item (the tiles mode, the media mode): each item for its dwell, in turn, from
// the epoch, among those the mode can show; Home Assistant's choice (the core's item service, its Current Item
// sensor, the next and previous buttons, Item Rotation); the transition from one item to the next (transition.h).
// Without state: what is shown is a function of the time, of the items the mode can show at that step and of the
// choice, so the device, the simulator and the mirrors show the same item at the same step. Its YAML options and the
// text it reads: item_rotation.py.
//
// The mode decides which items can be shown (an index list, in the YAML's order) and may impose one (the tiles mode's
// show_on_change); it draws an item through the callback render() is given.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../zilloscope_gfx/canvas.h"
#include "../zilloscope_gfx/transition.h"
#include "display_state.h"
#include "params.h"
#include "types.h"

namespace zilloscope {

// What a rotation shows at a step: the item (its index in the YAML's list), since when, and during a transition the
// one before it and the transition's elapsed time.
struct RotationShown {
  int item{-1};  // -1: nothing to show
  uint64_t since_ms{0};
  int previous{-1};  // -1: no transition
  uint32_t elapsed_ms{0};
  Transition transition{Transition::CUT};
};

// The order of a dissolve's pixels for what `shown` shows: drawn from the time the item came on screen, the same on the
// device, the simulator and the mirrors, another at each change.
uint32_t transition_seed(const RotationShown &shown);

// Draws what a rotation shows into a rectangle of the screen: the item alone on the screen itself, or, during a
// transition, both items on canvases of the rectangle's size, composed by the transition (transition_seed) and copied
// into the rectangle (composed on the screen itself when the rectangle is the whole of it). draw(canvas, x, y, item,
// since_ms) draws an item with its top left corner at (x, y) of `canvas`: the rectangle's of the screen, or (0, 0)
// of a canvas of the rectangle's size. The canvases are kept from one transition to the next.
class TransitionCanvases {
 public:
  template <typename Draw>
  void render(Canvas &canvas, int x, int y, int w, int h, const RotationShown &shown, uint64_t previous_since_ms,
              uint32_t transition_ms, Draw draw) {
    if (shown.item < 0)
      return;
    if (shown.previous < 0) {
      draw(canvas, x, y, shown.item, shown.since_ms);
      return;
    }
    const bool whole = x == 0 && y == 0 && w == canvas.width() && h == canvas.height();
    if (!from_ || from_->width() != w || from_->height() != h) {
      from_.reset(new Canvas(uint16_t(w), uint16_t(h)));
      to_.reset(new Canvas(uint16_t(w), uint16_t(h)));
      out_.reset();
    }
    if (!whole && !out_)
      out_.reset(new Canvas(uint16_t(w), uint16_t(h)));
    from_->clear();
    draw(*from_, 0, 0, shown.previous, previous_since_ms);
    to_->clear();
    draw(*to_, 0, 0, shown.item, shown.since_ms);
    Canvas &out = whole ? canvas : *out_;
    compose_transition(out, *from_, *to_, shown.transition, shown.elapsed_ms, transition_ms, transition_seed(shown));
    if (!whole)
      canvas.blit(out, x, y);
  }

 private:
  std::unique_ptr<Canvas> from_, to_, out_;  // the two items of a transition, and their composition
};

// An item the mode brings on screen by itself, from `since_ms` (-1: none).
struct RotationForced {
  int item{-1};
  uint64_t since_ms{0};
};

class ItemRotation {
 public:
  // The options item_rotation.params writes: dwell_ms, transition, transition_ms, and for each item i<k>.name,
  // i<k>.dwell_ms, i<k>.transition. `default_names`: one per item, its name when the options give none.
  ItemRotation(const Params &params, const std::vector<std::string> &default_names);

  size_t size() const { return items_.size(); }
  std::vector<std::string> names() const;
  uint32_t dwell_ms(int item) const { return items_[size_t(item)].dwell_ms; }
  uint32_t transition_ms() const { return transition_ms_; }

  // The item shown at `now_ms`, among `showable` (indexes, ascending). Home Assistant's choice first: the item chosen
  // from its step (the transition from the one shown then), held while the rotation is off (even one the mode would
  // not show), otherwise for its dwell, then the others in turn from the one after it. Else `forced`, else each of
  // `showable` for its dwell, in turn, from the epoch.
  RotationShown shown(uint64_t now_ms, const std::vector<int> &showable, const ItemChoice &choice,
                      const RotationForced &forced = RotationForced()) const;
  // The item `step` places after `from` (-1 before it), among `showable` (all of them when it is empty): the next and
  // previous buttons. From an item it would not show (or none): the next one after it in the list, or the one
  // before it.
  int step(int from, int step, const std::vector<int> &showable) const;
  // The place of `item` among `showable` (0 when it is not there): the page dots.
  static uint8_t position(int item, const std::vector<int> &showable);

  // Draws what `shown` shows on the whole canvas: draw(canvas, item, since_ms) once, or for both items of a
  // transition (TransitionCanvases).
  template <typename Draw>
  void render(Canvas &canvas, const RotationShown &shown, Draw draw) {
    const uint64_t previous_since =
        shown.previous < 0 ? 0 : shown.since_ms - items_[size_t(shown.previous)].dwell_ms;
    canvases_.render(canvas, 0, 0, canvas.width(), canvas.height(), shown, previous_since, transition_ms_,
                     [&draw](Canvas &target, int, int, int item, uint64_t since_ms) { draw(target, item, since_ms); });
  }

 private:
  struct Item {
    std::string name;  // what Home Assistant chooses it by
    uint32_t dwell_ms{0};
    Transition transition{Transition::CUT};
  };

  std::vector<Item> items_;
  uint32_t transition_ms_{0};
  TransitionCanvases canvases_;
};

}  // namespace zilloscope
