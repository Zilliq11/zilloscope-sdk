#pragma once
// A Home Assistant value written as text by a format (the tiles mode's): the locale's separators, decimals, a scale,
// compact units, thousands, a prefix and a suffix, durations, countdowns to a timestamp, a table of states.
// Integer arithmetic only, no printf of a float: the device, the simulator and the mirrors write the same text.
// Checked by tests/format/vectors.txt, natively and in WebAssembly (tests/contracts_test.cpp).
#include <cstdint>
#include <string>
#include <vector>

#include "types.h"

namespace zilloscope {

// A decimal number: mantissa x 10^exponent.
struct Decimal {
  int64_t mantissa = 0;
  int exponent = 0;
};

// Reads "12", "-3.25", "+0.5", ".5", "1.5e-3", with spaces around; refuses anything else ("on", "inf", "", "1,5").
// Beyond 18 significant digits, the next ones are dropped (the value is cut, not rounded).
bool parse_decimal(const std::string &text, Decimal &out);

// Seconds since the Unix epoch of an ISO 8601 date or time: "2026-12-10", "2026-12-10T15:04:05+01:00",
// "2026-12-10 15:04", "...Z", "...+0100"; fractions of a second ignored; without a zone, UTC.
bool parse_timestamp(const std::string &text, int64_t &seconds);
// The same in milliseconds: the fraction of a second read to the millisecond (the next digits dropped), as
// "2026-12-11T14:33:12.123456+00:00" gives (media_position_updated_at, the media mode).
bool parse_timestamp_ms(const std::string &text, int64_t &ms);

enum class Locale : uint8_t {
  EN,  // 12,345.6   days: d
  FR,  // 12 345,6   (a narrow no-break space between the thousands)   days: j
};

enum class DurationStyle : uint8_t {
  NONE,
  UNITS,  // 5 d 10 h, 1 h 02, 12 min, 45 s (the two largest units at most; a day without its hours when they are 0)
  CLOCK,  // 1:02:03, 4:05, 0:45 (hours past 24 go on: 50:03:04)
};

// A state's own text: shown as it is, before any other option (no prefix, no suffix).
struct StateText {
  std::string state;
  std::string text;
};

struct ValueFormat {
  Locale locale = Locale::EN;
  int decimals = -1;     // -1: the value's own (trailing zeros dropped), at most kMaxDecimals; compact: at most 1
  Decimal scale{1, 0};   // the value is multiplied by it first (W to kW: 0.001)
  bool compact = false;  // from 1000: k, M, G, T after a narrow space (1.2 k, 1.23 M)
  bool thousands = false;  // groups of three digits (the locale's separator)
  DurationStyle duration = DurationStyle::NONE;  // the value, after the scale, is a number of seconds
  bool countdown = false;  // the state is a timestamp: the seconds left until it (never below 0), as a duration
  std::string prefix;      // around a number or a duration
  std::string suffix;
  std::vector<StateText> states;
};

constexpr int kMaxDecimals = 6;
// U+202F, the narrow no-break space, in UTF-8: between the thousands (fr), between a number and its unit.
constexpr const char *kNarrowSpace = "\xe2\x80\xaf";

// Seconds since the Unix epoch of a local date and time, `utc_offset_min` east of Greenwich (a WallClock's fields).
int64_t epoch_seconds(int year, int month, int day, int hour, int minute, int second, int utc_offset_min);
// The step's time in milliseconds since the Unix epoch. `now_ms` (the step x kStepMs) wraps every 2^32 steps
// (types.h); the step's wall clock, taken at the start of the same step (step_start_ms), tells which turn it is in:
// the step whose time falls in the clock's second. A clock that does not agree with the step within a second (the
// simulator's shifted time, a test that sets it): the clock's second itself. -1 without a valid clock.
int64_t step_epoch_ms(uint64_t now_ms, const WallClock &clock);
// The text of `state`. `now_ms`: the time, in ms since the Unix epoch (the wall clock, epoch_seconds), for a
// countdown; not the steps' time, which wraps around every ~4.5 years (types.h).
// A state the format cannot read as a number (or a timestamp, for a countdown) is written as it is.
std::string format_value(const std::string &state, const ValueFormat &format, uint64_t now_ms = 0);

// A duration in seconds as a clock: 0:45, 4:05, 1:02:03 (hours past 24 go on); DurationStyle::CLOCK.
std::string clock_text(int64_t seconds);
// ASCII letters in capitals; any other byte (UTF-8 included) as it is.
std::string upper_text(std::string text);

}  // namespace zilloscope
