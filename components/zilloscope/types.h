#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "capabilities.h"
#include "params.h"

namespace zilloscope {

// In order: the controller reads them back by name from SPLASH to SHUTDOWN (a mirror).
enum class State : uint8_t { SPLASH, WAITING, MAIN, NOTIFY, OTA, SHUTDOWN };
const char *state_name(State state);

// Local wall clock, given by the platform (ESPHome time component, or the simulator).
struct WallClock {
  bool valid{false};
  int16_t year{0};
  int8_t month{0};    // 1..12
  int8_t day{0};      // 1..31
  int8_t weekday{0};  // 0 = Sunday
  int8_t hour{0};
  int8_t minute{0};
  int8_t second{0};
  // Its offset from UTC at this time, in minutes (east of Greenwich positive): published to the mirrors, which show
  // the device's time whatever their own time zone.
  int16_t utc_offset_min{0};
};

// The notification types as Home Assistant lists them (notification type select), and their numbers for notify.
// NOTIFICATION_TYPES in __init__.py: the same names (tests/tools/test_core_tables.py).
inline constexpr const char *kNotificationTypeNames[] = {"info", "warning", "alert", "text"};
inline constexpr int kNotificationTypeValues[] = {0, 1, 2, 4};
inline constexpr size_t kNotificationTypeCount = 4;

struct Notification {
  int type{0};
  std::string text;
  uint32_t timeout_ms{0};   // 0: one scroll pass (or 4 s if the text fits)
  uint32_t since_step{0};   // step at which it was shown
};

// Time base shared by the device, the simulator and every mirror (HA card, simulator page): fixed steps of
// kStepMs numbered from the Unix epoch (epoch_ms / kStepMs, wrapping at 2^32, every ~4.5 years). Animations only
// use step differences, so the wrap is harmless.
constexpr uint32_t kStepMs = 33;
inline uint32_t step_of_epoch_ms(uint64_t epoch_ms) { return uint32_t(epoch_ms / kStepMs); }
// The time shown during a step is the time at its start, not the time it is computed at: a step can straddle a
// second, and the device and its mirrors compute it at different moments. Feed set_time() with this.
inline uint64_t step_start_ms(uint64_t epoch_ms) { return epoch_ms - epoch_ms % kStepMs; }

// Settings of the controller. Modes, effects and screens are added after construction (Controller::add_mode,
// add_effect, set_screen), from the device's YAML.
struct ControllerConfig {
  // The display (projects/<project>) and the fingerprint of its configuration (registry.py, tools/gen_config.py),
  // published in the display state: a mirror loads the project's module and checks it was built from the same YAML.
  std::string project;
  std::string fingerprint;
  uint16_t width{0};  // set by the project (none in the core): ready() refuses 0
  uint16_t height{0};
  std::string default_mode;  // empty: the first mode added
  bool splash{true};         // at power-on, played whole, if a splash screen is set
  uint32_t waiting_min_ms{3000};  // without a splash: the waiting screen's shortest time, to avoid a flash
  // Shared by the device and its mirrors: with the step at which a scene starts, it fixes every random draw.
  uint32_t seed{0x4d5a4c4f};
  // Panel brightness at 100 % (0..255): the cap the Home Assistant percentage is taken of.
  uint8_t max_brightness{255};
  // Estimated power of a full white frame at full brightness, in watts (0: no estimate).
  float full_white_watts{0};
  // The LED driver's gamma, applied before the power is drawn (1: none; the Zillominee's light, 1.8), and the most the
  // driver lets the display draw, in watts (a current cap that dims bright frames; 0: none).
  float power_gamma{1};
  float max_watts{0};
  // Stream mode: first E1.31 universe (width x height lights, 170 per universe).
  uint16_t e131_universe{1};
  // Without a client of the API (Home Assistant) for this long, every value Home Assistant gave becomes "unavailable"
  // (Controller::set_api_connected); 0: never. A restart of Home Assistant usually takes less.
  uint32_t ha_grace_ms{300000};
  // The capabilities the display enables (capabilities.h), from its YAML: only these can be present.
  CapabilityMask capabilities{0};
  // The extensions' settings, by extension (registry.py, register_extension's settings): each gets its own when the
  // controller creates it (extension.h), none when absent.
  std::map<std::string, Params> extension_params;
};

// The core's events (Controller::add_event_listener), at the step they happen, on the device and in the simulator,
// never in a mirror: what other features follow (the speaker capability, embedded automations), apart from the pixels.
enum class EventKind : uint8_t {
  NOTIFICATION,  // a notification starts showing: name its type (kNotificationTypeNames), value its number
  MODE,          // a mode is entered: name the mode
  SOUND,         // a sound to play, by an extension's rule (Extension::sounds): name the notification type it announces
  TAP,           // a tap on the frame (the motion capability), whatever its action
};

struct Event {
  EventKind kind;
  std::string name;
  int value{0};
  uint32_t step{0};
};

}  // namespace zilloscope
