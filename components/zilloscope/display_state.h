#pragma once
// The display state a device publishes (its display_state sensor, the web page's STATE) and its mirrors read:
// everything they need apart from the notification text, as one line of text under kMaxDisplayState characters (a
// Home Assistant state). Encoded and decoded here only; the web code reads it through web/common/display-state.ts,
// which names the same fields:
//
//   "2;project;width;height;fingerprint;at;state;since;mode;effect;effect_since;ntype;nsince;ntimeout;brightness;
//    seed;live;clock;shift;utc_offset;capabilities;setup;item"
//
// at: the step from which it applies (every change applies from the start of a step); state: state_name(); ntype:
// the shown notification's type, -1 without one; seed: hexadecimal; live: the stream has a live source; clock: the
// device has the time (shown by the waiting screen); shift: the steps its time jumps skipped (Controller);
// utc_offset: the offset from UTC of the time it shows, in minutes (WallClock::utc_offset_min), 0 without the time;
// capabilities: those present, a CapabilityMask in hexadecimal (capabilities.h); setup: the setup assistant running
// (setup.h), "<extension>:<step>" with its step from 0, empty without one; item: Home Assistant's choice of an item
// in the current mode (ItemChoice), "<item>:<from>:<since step>:<rotate 1|0>" in hexadecimal (from empty
// for none), empty for none (the rotation from the
// epoch).
#include <cstddef>
#include <cstdint>
#include <string>

namespace zilloscope {

constexpr size_t kMaxDisplayState = 255;
// The longest name of a mode or an effect (_NAME in __init__.py; tests/tools/test_core_tables.py): keeps the
// display state within its limit.
constexpr size_t kMaxItemName = 24;
// The names the controller keeps for itself: the stream pseudo-mode, no effect; and the type of the effects mode.
constexpr char kStreamMode[] = "stream";
constexpr char kNoEffect[] = "none";
constexpr char kEffectsModeType[] = "effects";

// A mode's or an effect's name: 1 to kMaxItemName lowercase letters, digits and '_', not one of the reserved ones.
bool valid_item_name(const std::string &name);

// The item Home Assistant chose in a mode shown item by item (the tiles; decision 5 of the tiles mode), as the
// display state carries it (display_state.h): the mirrors get the same and follow the same rotation.
struct ItemChoice {
  int item{-1};           // the item chosen (its index in the mode's list), -1: none, the rotation from the epoch
  int from{-1};           // the item shown when it was chosen (the transition from it), -1: none
  uint32_t since_step{0};  // the step it was chosen at
  bool rotate{true};      // false: the item stays (the rotation switched off)
  bool operator==(const ItemChoice &o) const {
    return item == o.item && from == o.from && since_step == o.since_step && rotate == o.rotate;
  }
  bool operator!=(const ItemChoice &o) const { return !(*this == o); }
};

struct DisplayState {
  std::string project;
  uint16_t width{0}, height{0};
  std::string fingerprint;
  uint32_t at{0};
  std::string state;
  uint32_t since{0};
  std::string mode, effect;
  uint32_t effect_since{0};
  int notification_type{-1};
  uint32_t notification_since{0}, notification_timeout_ms{0};
  uint8_t brightness{0};
  uint32_t seed{0};
  bool live{true}, clock{true};
  uint32_t shift{0};
  int16_t utc_offset{0};
  bool utc_offset_known{true};  // false: a device older than the field (its mirrors use their own time zone)
  uint32_t capabilities{0};      // CapabilityMask; 0 from a device older than the field
  std::string setup_extension;   // the setup assistant running, empty without one (or from an older device)
  uint32_t setup_step{0};
  ItemChoice item;               // in the current mode; none from an older device
};

std::string encode_display_state(const DisplayState &state);
// False if the text is not a display state of this version. The fields after the seed may be missing (a device
// older than them): live and clock are then true, shift 0, utc_offset unknown, no capability, no setup, no item
// chosen.
bool decode_display_state(const std::string &text, DisplayState &state);

}  // namespace zilloscope
