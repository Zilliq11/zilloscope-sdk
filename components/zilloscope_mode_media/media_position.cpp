#include "media_position.h"

#include "../zilloscope/value_format.h"

namespace zilloscope {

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
