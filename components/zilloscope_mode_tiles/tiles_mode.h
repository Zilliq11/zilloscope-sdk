#pragma once
// The "tiles" mode: a list of Home Assistant values shown in turn. Each item has a label, an icon (icon.h) and one
// or more rows; a row has a value written by its format (value_format.h), and may have a unit, a colour or colours by
// thresholds, a style, an animation when it changes and a detail (a second value, smaller). Drawn by a view of the
// project (TilesView), one item at a time; the transition from one item to the next is the core's (transition.h).
// Its configuration and its options: tiles_config.py.
//
// Without state: the item shown is a function of the time (each item for its dwell, in turn, from the epoch), of the
// items that can be shown (an item whose values are all unavailable, or whose show_if is false, is skipped) and of
// the inputs' history (inputs.h: the value before a change, the step it changed at).
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../zilloscope/mode.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/value_format.h"
#include "../zilloscope_gfx/icon.h"
#include "../zilloscope_gfx/transition.h"

namespace zilloscope {

// A row of an item, as the view draws it.
struct TileRow {
  static constexpr uint64_t kNoChange = UINT64_MAX;

  std::string label;
  bool available{false};       // the value is usable (else text is empty)
  std::string text;            // the value written by its format; while a "count" animates, the value it counts at
  std::string previous_text;   // the value before its last change, written the same way; empty without one
  uint64_t change_age_ms{kNoChange};  // since that change (kNoChange: none, the first value received)
  std::string on_change;       // the change animation, one of those the view declares ("none", "roll"...)
                               // "count" is the mode's: text counts from the value before to the new one
  bool milestone_crossed{false};  // the change went up past a multiple of the row's milestone ("celebrate")
  std::string unit;            // the unit, empty without one
  std::string style;           // one of the view's styles ("value", "gauge"...)
  int fraction_permille{-1};   // gauge and bar: the value between min and max, 0 to 1000; -1 unknown
  bool has_color{false};       // its colour, or the one of the highest threshold below the value
  Rgb color;
  std::string detail;          // the detail written by its format, empty without one or when unavailable
};

// The item the view draws.
struct TileItem {
  std::string label;
  const Icon *icon{nullptr};  // nullptr: none
  uint64_t shown_ms{0};       // since the item came on screen (its icon's animation starts there)
  uint8_t index{0};           // among the items that can be shown, and their count (for page dots)
  uint8_t count{1};
  std::vector<TileRow> rows;
};

class TilesView {
 public:
  static constexpr const char *kViewKind = "tiles";
  virtual ~TilesView() = default;
  virtual void render(Canvas &canvas, const TileItem &item, const ViewContext &ctx) = 0;
};

class TilesMode : public Mode {
 public:
  // The icons are looked up in `icons` (the registry's), by the names the options give.
  TilesMode(std::unique_ptr<TilesView> view, const Params &params, const IconTable &icons);
  const char *type() const override { return "tiles"; }
  void render(Canvas &canvas, const ModeContext &ctx) override;
  std::vector<InputSpec> inputs() const override;
  std::vector<std::string> item_names() const override;
  int shown_item(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice) override;
  int step_item(int from, int step, const Inputs &inputs) override;

  // What render() shows at `now_ms`: the item (index in the YAML's list), and during a transition the one before it
  // and the transition's elapsed time. For the tests.
  struct Shown {
    int item{-1};  // -1: nothing to show
    uint64_t since_ms{0};
    int previous{-1};  // -1: no transition
    uint32_t elapsed_ms{0};
    Transition transition{Transition::CUT};
  };
  // With Home Assistant's choice (decision 5): the item chosen from its step, the transition from the one shown then;
  // held while the rotation is off (even an item show_if hides), otherwise for its dwell, then the others in turn
  // from the one after it.
  Shown shown(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice = ItemChoice());

 private:
  struct Value {
    std::string entity, attribute;
    ValueFormat format;
    mutable std::string key;  // the input keys, "<name>.i0.r0"..., built for the mode's name (build_keys_)
  };
  struct Row {
    std::string label;
    Value value;
    bool unit_auto{false};
    std::string unit;
    mutable std::string unit_key;
    bool has_color{false};
    Rgb color;
    std::vector<std::pair<float, Rgb>> thresholds;  // ascending
    std::string style, on_change;
    float min{0}, max{0}, milestone{0};
    bool has_detail{false};
    Value detail;
  };
  struct Item {
    std::string name;  // what Home Assistant chooses it by (tiles_config.item_name)
    std::string label;
    const Icon *icon{nullptr};
    uint32_t dwell_ms{0};
    Transition transition{Transition::CUT};
    bool has_condition{false};
    std::string if_entity, if_attribute;
    mutable std::string if_key;
    std::vector<std::string> if_states;
    bool has_above{false}, has_below{false};
    float above{0}, below{0};
    std::vector<Row> rows;
  };

  void build_keys_() const;
  bool showable_(const Item &item, const Inputs &inputs) const;
  bool condition_(const Item &item, const Inputs &inputs) const;
  void showable_list_(const Inputs &inputs);  // fills showable_items_
  void fill_(TileItem &out, int index, uint64_t shown_ms, uint8_t position, uint8_t count, uint64_t now_ms,
             const WallClock &clock, const Inputs &inputs) const;
  void draw_(Canvas &canvas, int index, uint64_t since_ms, uint8_t position, uint8_t count, const ModeContext &ctx);

  std::unique_ptr<TilesView> view_;
  std::vector<Item> items_;
  uint32_t transition_ms_{0}, change_ms_{0};
  bool show_on_change_{false};
  std::string reload_entity_;  // its downloaded icons' reloading entity ("<name>.reload", remote_icons.h)
  mutable std::string keys_name_;
  std::vector<int> showable_items_;  // reused at every step
  TileItem tile_;
  std::unique_ptr<Canvas> from_, to_;  // the two items of a transition
};

// The "count" animation: the state between `before` and `after` (two numbers, parse_decimal) at `age_ms` of
// `duration_ms`, easing out (1 - (1 - p)^2), with the decimals of the more precise of the two; `after` itself from
// `duration_ms` on. Empty when one is not a number, or the two are too far apart in size (more than 15 digits).
// Integer arithmetic: the same text everywhere.
std::string count_between(const std::string &before, const std::string &after, uint32_t age_ms, uint32_t duration_ms);

void zilloscope_mode_tiles_register(Registry &registry);

}  // namespace zilloscope
