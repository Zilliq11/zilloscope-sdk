#include "value_format.h"

#include <cstdlib>

namespace zilloscope {

namespace {

constexpr int kMaxDigits = 18;     // significant digits kept by parse_decimal: an int64 holds them all
constexpr int kMaxExponent = 30;   // beyond, a number is refused (written as it is)
constexpr const char *kUnits[] = {"k", "M", "G", "T"};

bool is_digit(char c) { return c >= '0' && c <= '9'; }

std::string trim(const std::string &text) {
  size_t begin = 0, end = text.size();
  while (begin < end && (text[begin] == ' ' || text[begin] == '\t'))
    begin++;
  while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t'))
    end--;
  return text.substr(begin, end - begin);
}

uint64_t magnitude(int64_t value) { return value < 0 ? uint64_t(0) - uint64_t(value) : uint64_t(value); }

// The same number with no trailing zero in its mantissa.
Decimal normalized(Decimal value) {
  if (value.mantissa == 0)
    return {0, 0};
  while (value.mantissa % 10 == 0) {
    value.mantissa /= 10;
    value.exponent++;
  }
  return value;
}

// a x b; when the product would not fit, the larger mantissa loses its last digits first (cut, not rounded).
Decimal multiply(Decimal a, Decimal b) {
  a = normalized(a);
  b = normalized(b);
  while (a.mantissa != 0 && b.mantissa != 0 && magnitude(a.mantissa) > uint64_t(INT64_MAX) / magnitude(b.mantissa)) {
    Decimal &larger = magnitude(a.mantissa) >= magnitude(b.mantissa) ? a : b;
    larger.mantissa /= 10;
    larger.exponent++;
  }
  return {a.mantissa * b.mantissa, a.exponent + b.exponent};
}

// The digits of |value| x 10^decimals, rounded half away from zero, without leading zeros ("0" for zero).
std::string scaled_digits(const Decimal &value, int decimals) {
  std::string digits = std::to_string(magnitude(value.mantissa));
  if (digits == "0")
    return digits;
  const int shift = value.exponent + decimals;
  if (shift >= 0)
    return digits.append(size_t(shift), '0');
  const size_t cut = size_t(-shift);
  if (digits.size() <= cut)
    digits.insert(0, cut - digits.size() + 1, '0');
  const bool up = digits[digits.size() - cut] >= '5';
  digits.resize(digits.size() - cut);
  if (up) {
    size_t i = digits.size();
    while (i > 0 && digits[i - 1] == '9')
      digits[--i] = '0';
    if (i == 0)
      digits.insert(0, 1, '1');
    else
      digits[i - 1]++;
  }
  const size_t first = digits.find_first_not_of('0');
  return first == std::string::npos ? std::string("0") : digits.substr(first);
}

// The number whose digits are `scaled` (|value| x 10^decimals), with the locale's separators.
std::string number_text(bool negative, std::string scaled, int decimals, const ValueFormat &format) {
  if (scaled.size() < size_t(decimals) + 1)
    scaled.insert(0, size_t(decimals) + 1 - scaled.size(), '0');
  const std::string integer = scaled.substr(0, scaled.size() - size_t(decimals));
  const std::string fraction = scaled.substr(scaled.size() - size_t(decimals));
  const bool fr = format.locale == Locale::FR;
  std::string out = negative && scaled.find_first_not_of('0') != std::string::npos ? "-" : "";
  for (size_t i = 0; i < integer.size(); i++) {
    if (format.thousands && i > 0 && (integer.size() - i) % 3 == 0)
      out += fr ? kNarrowSpace : ",";
    out += integer[i];
  }
  if (decimals > 0)
    out += (fr ? "," : ".") + fraction;
  return out;
}

// The digits before the decimal point of |value| (0 below 1).
int integer_digits(const Decimal &value) {
  if (value.mantissa == 0)
    return 0;
  return int(std::to_string(magnitude(value.mantissa)).size()) + value.exponent;
}

std::string drop_trailing_zeros(std::string scaled, int &decimals) {
  while (decimals > 0 && scaled.size() > 1 && scaled.back() == '0') {
    scaled.pop_back();
    decimals--;
  }
  return scaled;
}

std::string number(const Decimal &value, const ValueFormat &format) {
  const bool negative = value.mantissa < 0;
  if (format.compact) {
    const int digits = integer_digits(value);
    int unit = digits >= 4 ? (digits - 1) / 3 : 0;
    if (unit > 4)
      unit = 4;
    for (;;) {
      const Decimal shown{value.mantissa, value.exponent - 3 * unit};
      int decimals = format.decimals >= 0 ? format.decimals : 1;
      std::string scaled = scaled_digits(shown, decimals);
      if (unit < 4 && scaled.size() >= size_t(decimals) + 4) {  // rounded up to 1000: the next unit
        unit++;
        continue;
      }
      if (format.decimals < 0)
        scaled = drop_trailing_zeros(scaled, decimals);
      std::string out = number_text(negative, scaled, decimals, format);
      if (unit > 0)
        out += std::string(kNarrowSpace) + kUnits[unit - 1];
      return out;
    }
  }
  int decimals = format.decimals;
  Decimal shown = value;
  if (decimals < 0) {
    shown = normalized(value);
    decimals = shown.exponent < 0 ? -shown.exponent : 0;
    if (decimals > kMaxDecimals)
      decimals = kMaxDecimals;
  }
  std::string scaled = scaled_digits(shown, decimals);
  if (format.decimals < 0)
    scaled = drop_trailing_zeros(scaled, decimals);  // a value rounded to kMaxDecimals
  return number_text(negative, scaled, decimals, format);
}

std::string two_digits(int64_t value) { return (value < 10 ? "0" : "") + std::to_string(value); }

std::string duration_text(int64_t seconds, DurationStyle style, Locale locale) {
  const std::string sign = seconds < 0 ? "-" : "";
  const int64_t s = seconds < 0 ? -seconds : seconds;
  const int64_t days = s / 86400, hours = s / 3600 % 24, minutes = s / 60 % 60, rest = s % 60;
  const std::string ns = kNarrowSpace;
  if (style == DurationStyle::CLOCK) {
    if (s >= 3600)
      return sign + std::to_string(s / 3600) + ":" + two_digits(minutes) + ":" + two_digits(rest);
    return sign + std::to_string(minutes) + ":" + two_digits(rest);
  }
  if (days > 0) {
    std::string out = sign + std::to_string(days) + ns + (locale == Locale::FR ? "j" : "d");
    if (hours > 0)
      out += ns + std::to_string(hours) + ns + "h";
    return out;
  }
  if (hours > 0)
    return sign + std::to_string(hours) + ns + "h" + ns + two_digits(minutes);
  if (minutes > 0)
    return sign + std::to_string(minutes) + ns + "min";
  return sign + std::to_string(rest) + ns + "s";
}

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

}  // namespace

bool parse_decimal(const std::string &input, Decimal &out) {
  const std::string text = trim(input);
  size_t i = 0;
  bool negative = false;
  if (i < text.size() && (text[i] == '+' || text[i] == '-'))
    negative = text[i++] == '-';
  int64_t mantissa = 0;
  int exponent = 0, kept = 0, seen = 0;
  bool point = false;
  for (; i < text.size(); i++) {
    const char c = text[i];
    if (c == '.' && !point) {
      point = true;
      continue;
    }
    if (!is_digit(c))
      break;
    seen++;
    if (kept == 0 && c == '0') {  // a leading zero: not significant
      if (point)
        exponent--;
      continue;
    }
    if (kept < kMaxDigits) {
      mantissa = mantissa * 10 + (c - '0');
      kept++;
      if (point)
        exponent--;
    } else if (!point) {
      exponent++;  // an integer digit beyond what is kept: cut
    }
  }
  if (seen == 0)
    return false;
  if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
    i++;
    bool minus = false;
    if (i < text.size() && (text[i] == '+' || text[i] == '-'))
      minus = text[i++] == '-';
    int power = 0, digits = 0;
    for (; i < text.size() && is_digit(text[i]); i++, digits++)
      if (power < 1000)
        power = power * 10 + (text[i] - '0');
    if (digits == 0)
      return false;
    exponent += minus ? -power : power;
  }
  if (i != text.size())
    return false;
  if (mantissa == 0)
    exponent = 0;
  if (exponent > kMaxExponent || exponent < -kMaxExponent - kMaxDigits)
    return false;
  out = {negative ? -mantissa : mantissa, exponent};
  return true;
}

namespace {

// parse_timestamp and parse_timestamp_ms: the seconds, and the milliseconds of the fraction.
bool parse_timestamp_(const std::string &input, int64_t &seconds, int &millis) {
  millis = 0;
  const std::string text = trim(input);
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

std::string format_value(const std::string &state, const ValueFormat &format, uint64_t now_ms) {
  for (const StateText &entry : format.states)
    if (entry.state == state)
      return entry.text;
  if (format.countdown) {
    int64_t at;
    if (!parse_timestamp(state, at))
      return state;
    const int64_t left_ms = at * 1000 - int64_t(now_ms);
    const int64_t left = left_ms <= 0 ? 0 : (left_ms + 999) / 1000;
    const DurationStyle style = format.duration == DurationStyle::NONE ? DurationStyle::UNITS : format.duration;
    return format.prefix + duration_text(left, style, format.locale) + format.suffix;
  }
  Decimal value;
  if (!parse_decimal(state, value))
    return state;
  value = multiply(value, format.scale);
  if (format.duration != DurationStyle::NONE) {
    const std::string scaled = scaled_digits(value, 0);
    if (scaled.size() > size_t(kMaxDigits))
      return state;
    const int64_t seconds = std::strtoll(scaled.c_str(), nullptr, 10);
    return format.prefix + duration_text(value.mantissa < 0 ? -seconds : seconds, format.duration, format.locale) +
           format.suffix;
  }
  return format.prefix + number(value, format) + format.suffix;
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

std::string clock_text(int64_t seconds) { return duration_text(seconds, DurationStyle::CLOCK, Locale::EN); }

std::string upper_text(std::string text) {
  for (char &c : text)
    if (c >= 'a' && c <= 'z')
      c = char(c - 'a' + 'A');
  return text;
}

}  // namespace zilloscope
