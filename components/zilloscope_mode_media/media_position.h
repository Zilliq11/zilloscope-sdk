#pragma once
// The position of a Home Assistant media player, without state (the media mode, media_mode.h): while it plays,
// media_position plus the time since media_position_updated_at, bounded by media_duration; otherwise
// media_position as it is. Integer arithmetic only: the device, the simulator and the mirrors give the same position
// at the same step. Checked by tests/media-position/vectors.txt (tests/contracts_test.cpp), natively and in
// WebAssembly.
#include <cstdint>
#include <string>

#include "../zilloscope/types.h"

namespace zilloscope {

// The step's time in milliseconds since the Unix epoch. `now_ms` (the step x kStepMs) wraps every 2^32 steps
// (types.h); the step's wall clock, taken at the start of the same step (step_start_ms), tells which turn it is in:
// the step whose time falls in the clock's second. A clock that does not agree with the step within a second (the
// simulator's shifted time, a test that sets it): the clock's second itself. -1 without a valid clock.
int64_t step_epoch_ms(uint64_t now_ms, const WallClock &clock);

// A number of seconds ("337", "8.33") in milliseconds, the fraction cut; -1 when it is not one, or below 0.
int64_t seconds_to_ms(const std::string *seconds);

// The position in milliseconds at `epoch_ms` (step_epoch_ms; -1: unknown, the position does not advance), from the
// player's state ("playing" advances it), media_position, media_position_updated_at (ISO 8601) and media_duration
// (each nullptr when absent); -1 without a position. Never below 0, nor beyond the duration when there is one.
int64_t media_position_ms(const std::string &state, const std::string *position, const std::string *updated_at,
                          const std::string *duration, int64_t epoch_ms);

}  // namespace zilloscope
