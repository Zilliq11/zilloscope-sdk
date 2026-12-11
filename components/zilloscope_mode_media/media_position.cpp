#include "media_position.h"

#include "../zilloscope/value_format.h"

namespace zilloscope {

int64_t step_epoch_ms(uint64_t now_ms, const WallClock &clock) {
  if (!clock.valid)
    return -1;
  const int64_t wall_ms = epoch_seconds(clock.year, clock.month, clock.day, clock.hour, clock.minute, clock.second,
                                        clock.utc_offset_min) * 1000;
  if (wall_ms < 0)
    return -1;
  // The turn of the steps (2^32 of them) that puts this step nearest to the clock.
  const int64_t period = int64_t(1) << 32;
  const int64_t step = int64_t((now_ms / kStepMs) % uint64_t(period));
  const int64_t wanted = wall_ms / kStepMs;
  const int64_t turns = (wanted - step + period / 2) / period;
  const int64_t ms = (step + turns * period) * int64_t(kStepMs);
  // The step's start falls in the clock's second when both come from the same time (the device, a mirror).
  return ms >= wall_ms - int64_t(kStepMs) && ms < wall_ms + 1000 ? ms : wall_ms;
}

int64_t seconds_to_ms(const std::string *seconds) {
  Decimal value;
  if (seconds == nullptr || !parse_decimal(*seconds, value) || value.mantissa < 0)
    return -1;
  // mantissa x 10^(exponent + 3), the fraction cut; beyond 10^15 ms (31 000 years) refused.
  int64_t ms = value.mantissa;
  int exponent = value.exponent + 3;
  for (; exponent > 0; exponent--) {
    if (ms > 1000000000000000LL)
      return -1;
    ms *= 10;
  }
  for (; exponent < 0 && ms != 0; exponent++)
    ms /= 10;
  return ms;
}

int64_t media_position_ms(const std::string &state, const std::string *position, const std::string *updated_at,
                          const std::string *duration, int64_t epoch_ms) {
  int64_t ms = seconds_to_ms(position);
  if (ms < 0)
    return -1;
  int64_t updated_ms;
  if (state == "playing" && epoch_ms >= 0 && updated_at != nullptr && parse_timestamp_ms(*updated_at, updated_ms) &&
      epoch_ms > updated_ms)
    ms += epoch_ms - updated_ms;
  const int64_t length = seconds_to_ms(duration);
  if (length > 0 && ms > length)
    ms = length;
  return ms;
}

}  // namespace zilloscope
