#include "wall_time.h"

namespace zilloscope {

namespace {

bool is_digit(char c) { return c >= '0' && c <= '9'; }

// Exactly `count` digits at text[i], read into out.
bool read_digits(const std::string &text, size_t &i, int count, int &out) {
  out = 0;
  for (int k = 0; k < count; k++, i++) {
    if (i >= text.size() || !is_digit(text[i]))
      return false;
    out = out * 10 + (text[i] - '0');
  }
  return true;
}

bool leap(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

// Days from 1970-01-01 to a date of the proleptic Gregorian calendar (H. Hinnant's days_from_civil).
int64_t days_from_civil(int64_t y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

// parse_timestamp and parse_timestamp_ms: the seconds, and the milliseconds of the fraction.
bool parse_timestamp_(const std::string &input, int64_t &seconds, int &millis) {
  millis = 0;
  size_t begin = 0, end = input.size();  // without the blanks around
  while (begin < end && (input[begin] == ' ' || input[begin] == '\t'))
    begin++;
  while (end > begin && (input[end - 1] == ' ' || input[end - 1] == '\t'))
    end--;
  const std::string text = input.substr(begin, end - begin);
  size_t i = 0;
  int year, month, day, hour = 0, minute = 0, second = 0;
  if (!read_digits(text, i, 4, year) || i >= text.size() || text[i++] != '-' || !read_digits(text, i, 2, month) ||
      i >= text.size() || text[i++] != '-' || !read_digits(text, i, 2, day))
    return false;
  static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12 || day < 1 || day > kDays[month - 1] + (month == 2 && leap(year)))
    return false;
  int offset = 0;
  if (i < text.size()) {
    if (text[i] != 'T' && text[i] != 't' && text[i] != ' ')
      return false;
    i++;
    if (!read_digits(text, i, 2, hour) || i >= text.size() || text[i++] != ':' || !read_digits(text, i, 2, minute))
      return false;
    if (i < text.size() && text[i] == ':') {
      i++;
      if (!read_digits(text, i, 2, second))
        return false;
      if (i < text.size() && text[i] == '.') {
        i++;
        const size_t start = i;
        while (i < text.size() && is_digit(text[i])) {
          if (i - start < 3)
            millis = millis * 10 + (text[i] - '0');
          i++;
        }
        if (i == start)
          return false;
        for (size_t n = i - start; n < 3; n++)
          millis *= 10;
      }
    }
    if (hour > 23 || minute > 59 || second > 59)
      return false;
    if (i < text.size() && (text[i] == 'Z' || text[i] == 'z')) {
      i++;
    } else if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
      const bool minus = text[i++] == '-';
      int zone_hours, zone_minutes;
      if (!read_digits(text, i, 2, zone_hours))
        return false;
      if (i < text.size() && text[i] == ':')
        i++;
      if (!read_digits(text, i, 2, zone_minutes) || zone_hours > 23 || zone_minutes > 59)
        return false;
      offset = (zone_hours * 3600 + zone_minutes * 60) * (minus ? -1 : 1);
    }
    if (i != text.size())
      return false;
  }
  seconds = days_from_civil(year, month, day) * 86400 + hour * 3600 + minute * 60 + second - offset;
  return true;
}

}  // namespace

bool parse_timestamp(const std::string &text, int64_t &seconds) {
  int millis;
  return parse_timestamp_(text, seconds, millis);
}

bool parse_timestamp_ms(const std::string &text, int64_t &ms) {
  int64_t seconds;
  int millis;
  if (!parse_timestamp_(text, seconds, millis))
    return false;
  ms = seconds * 1000 + millis;
  return true;
}

int64_t epoch_seconds(int year, int month, int day, int hour, int minute, int second, int utc_offset_min) {
  return days_from_civil(year, month, day) * 86400 + hour * 3600 + minute * 60 + second - int64_t(utc_offset_min) * 60;
}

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

}  // namespace zilloscope
