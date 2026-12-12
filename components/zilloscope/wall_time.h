#pragma once
// The wall clock's time, read and computed the same way on the device, the simulator and the mirrors: ISO 8601 dates
// as Home Assistant gives them (a countdown's timestamp, a media position's update), seconds since the Unix epoch of
// a WallClock's fields, and the step's time in milliseconds since the epoch (the modes that follow the clock: media,
// flights). Integer arithmetic only. Checked by tests/format/vectors.txt (timestamps) and tests/contracts_test.cpp.
#include <cstdint>
#include <string>

#include "types.h"

namespace zilloscope {

// Seconds since the Unix epoch of an ISO 8601 date or time: "2026-12-10", "2026-12-10T15:04:05+01:00",
// "2026-12-10 15:04", "...Z", "...+0100"; fractions of a second ignored; without a zone, UTC.
bool parse_timestamp(const std::string &text, int64_t &seconds);
// The same in milliseconds: the fraction of a second read to the millisecond (the next digits dropped), as
// "2026-12-11T14:33:12.123456+00:00" gives (media_position_updated_at, the media mode).
bool parse_timestamp_ms(const std::string &text, int64_t &ms);

// Seconds since the Unix epoch of a local date and time, `utc_offset_min` east of Greenwich (a WallClock's fields).
int64_t epoch_seconds(int year, int month, int day, int hour, int minute, int second, int utc_offset_min);
// The step's time in milliseconds since the Unix epoch. `now_ms` (the step x kStepMs) wraps every 2^32 steps
// (types.h); the step's wall clock, taken at the start of the same step (step_start_ms), tells which turn it is in:
// the step whose time falls in the clock's second. A clock that does not agree with the step within a second (the
// simulator's shifted time, a test that sets it): the clock's second itself. -1 without a valid clock.
int64_t step_epoch_ms(uint64_t now_ms, const WallClock &clock);

}  // namespace zilloscope
