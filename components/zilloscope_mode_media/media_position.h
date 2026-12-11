#pragma once
// The position of a Home Assistant media player, without state (the media mode, media_mode.h): while it plays,
// media_position plus the time since media_position_updated_at, bounded by media_duration; otherwise
// media_position as it is. Integer arithmetic only: the device, the simulator and the mirrors give the same position
// at the same step. Checked by tests/media-position/vectors.txt (tests/contracts_test.cpp), natively and in
// WebAssembly.
#include <cstdint>
#include <string>

#include "../zilloscope/types.h"
#include "../zilloscope/value_format.h"

namespace zilloscope {

// The step's time since the Unix epoch, step_epoch_ms, is the core's (value_format.h).

// A number of seconds ("337", "8.33") in milliseconds, the fraction cut; -1 when it is not one, or below 0.
int64_t seconds_to_ms(const std::string *seconds);

// The position in milliseconds at `epoch_ms` (step_epoch_ms; -1: unknown, the position does not advance), from the
// player's state ("playing" advances it), media_position, media_position_updated_at (ISO 8601) and media_duration
// (each nullptr when absent); -1 without a position. Never below 0, nor beyond the duration when there is one.
int64_t media_position_ms(const std::string &state, const std::string *position, const std::string *updated_at,
                          const std::string *duration, int64_t epoch_ms);

}  // namespace zilloscope
