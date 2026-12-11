#include "flights_contract.h"

namespace zilloscope {
namespace flights {

namespace {

// sin(d degrees) x 16384, rounded, d = 0..90 (the integration's contract.py has the same table).
constexpr int16_t kSinQ14[91] = {
    0,     286,   572,   857,   1143,  1428,  1713,  1997,  2280,  2563,  2845,  3126,  3406,  3686,  3964,  4240,
    4516,  4790,  5063,  5334,  5604,  5872,  6138,  6402,  6664,  6924,  7182,  7438,  7692,  7943,  8192,  8438,
    8682,  8923,  9162,  9397,  9630,  9860,  10087, 10311, 10531, 10749, 10963, 11174, 11381, 11585, 11786, 11982,
    12176, 12365, 12551, 12733, 12911, 13085, 13255, 13421, 13583, 13741, 13894, 14044, 14189, 14330, 14466, 14598,
    14726, 14849, 14968, 15082, 15191, 15296, 15396, 15491, 15582, 15668, 15749, 15826, 15897, 15964, 16026, 16083,
    16135, 16182, 16225, 16262, 16294, 16322, 16344, 16362, 16374, 16382, 16384};

// a / b rounded to the nearest, halves away from zero; b > 0.
int64_t div_round(int64_t a, int64_t b) { return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b); }

std::vector<std::string> split(const std::string &text, char separator) {
  std::vector<std::string> out(1);
  for (char c : text) {
    if (c == separator)
      out.emplace_back();
    else
      out.back() += c;
  }
  return out;
}

// A whole number: an optional '-', then 1 to 15 digits.
bool parse_int(const std::string &text, int64_t &out) {
  size_t i = 0;
  const bool negative = !text.empty() && text[0] == '-';
  if (negative)
    i = 1;
  if (i >= text.size() || text.size() - i > 15)
    return false;
  int64_t value = 0;
  for (; i < text.size(); i++) {
    if (text[i] < '0' || text[i] > '9')
      return false;
    value = value * 10 + (text[i] - '0');
  }
  out = negative ? -value : value;
  return true;
}

// Empty: `unknown`; else a whole number within low..high.
bool parse_optional(const std::string &text, int64_t low, int64_t high, int64_t unknown, int64_t &out) {
  if (text.empty()) {
    out = unknown;
    return true;
  }
  return parse_int(text, out) && out >= low && out <= high;
}

bool is_hex(const std::string &text) {
  const size_t start = !text.empty() && text[0] == '~' ? 1 : 0;
  if (text.size() != start + 6)
    return false;
  for (size_t i = start; i < text.size(); i++) {
    const char c = text[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
      return false;
  }
  return true;
}

std::string cut(const std::string &text, size_t bytes) { return text.size() <= bytes ? text : text.substr(0, bytes); }

bool parse_aircraft(const std::string &line, Aircraft &out) {
  const std::vector<std::string> f = split(line, ',');
  if (f.size() < 15 || !is_hex(f[0]))
    return false;
  int64_t east, north, track, speed, vertical;
  if (!parse_int(f[1], east) || east < -10000 || east > 10000 || !parse_int(f[2], north) || north < -10000 ||
      north > 10000 || !parse_optional(f[3], 0, 359, kUnknown, track) ||
      !parse_optional(f[4], 0, 2000, kUnknown, speed) ||
      !parse_optional(f[6], -20000, 20000, kNoVertical, vertical))
    return false;
  out = Aircraft();
  if (f[5] == "G") {
    out.ground = true;
  } else if (!f[5].empty()) {
    int64_t altitude;
    if (!parse_int(f[5], altitude) || altitude < -2000 || altitude > 99999)
      return false;
    out.altitude_ft = int32_t(altitude);
  }
  out.hex = f[0];
  out.east_hm = int32_t(east);
  out.north_hm = int32_t(north);
  out.track = int(track);
  out.speed_kt = int(speed);
  out.vertical_fpm = int32_t(vertical);
  out.callsign = cut(f[7], 8);
  out.registration = cut(f[8], 10);
  out.type = cut(f[9], 4);
  out.operator_name = cut(f[10], 24);
  out.from = cut(f[11], 4);
  out.to = cut(f[12], 4);
  out.category = cut(f[13], 2);
  for (char c : f[14]) {
    if (c == 'E')
      out.emergency = true;
    else if (c == 'M')
      out.military = true;
  }
  return true;
}

}  // namespace

bool parse(const std::string &text, Reading &out, std::string *error) {
  out = Reading();
  auto refuse = [&](const char *why) {
    out = Reading();
    if (error != nullptr)
      *error = why;
    return false;
  };
  if (text.empty())
    return refuse("empty");
  if (text.size() > kMaxText)
    return refuse("size");
  std::vector<std::string> lines = split(text, '\n');
  for (std::string &line : lines) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
  }
  const std::vector<std::string> head = split(lines[0], ';');
  if (head[0] != "v1")
    return refuse(head[0].size() > 1 && head[0][0] == 'v' ? "version" : "header");
  if (head.size() < 6)
    return refuse("header");
  int64_t time, radius, resume, tracked;
  if (!parse_int(head[1], time) || time < 0 || !parse_int(head[2], radius) || radius < 1 || radius > 500 ||
      !parse_optional(head[4], 0, INT64_MAX / 2, -1, resume) || !parse_optional(head[5], 0, 1000, -1, tracked))
    return refuse("header");
  if (head[3] == "ok")
    out.state = SourceState::OK;
  else if (head[3] == "error")
    out.state = SourceState::ERROR;
  else if (head[3] == "limit")
    out.state = SourceState::LIMIT;
  else if (head[3] == "off")
    out.state = SourceState::OFF;
  else
    return refuse("state");
  out.time_ms = time;
  out.radius_km = int(radius);
  out.resume_ms = resume;
  // The aircraft lines, the tracked index following the lines that are kept.
  int written = 0;
  for (size_t i = 1; i < lines.size(); i++) {
    if (lines[i].empty())
      continue;
    Aircraft aircraft;
    const bool kept = out.aircraft.size() < kMaxAircraft && parse_aircraft(lines[i], aircraft);
    if (kept) {
      if (written == tracked)
        out.tracked = int(out.aircraft.size());
      out.aircraft.push_back(aircraft);
    }
    written++;
  }
  return true;
}

int32_t sin_q14(int degrees) {
  const int d = ((degrees % 360) + 360) % 360;
  if (d <= 90)
    return kSinQ14[d];
  if (d <= 180)
    return kSinQ14[180 - d];
  if (d <= 270)
    return -kSinQ14[d - 180];
  return -kSinQ14[360 - d];
}

int32_t cos_q14(int degrees) { return sin_q14(degrees + 90); }

Position position_at(const Aircraft &aircraft, int64_t time_ms, int64_t epoch_ms) {
  Position out;
  out.east_m = aircraft.east_hm * 100;
  out.north_m = aircraft.north_hm * 100;
  if (aircraft.track < 0 || aircraft.speed_kt < 0)
    return out;
  int64_t dt = epoch_ms - time_ms;
  dt = dt < 0 ? 0 : (dt > kMaxMoveMs ? kMaxMoveMs : dt);
  // The distance flown, mm: knots x 1852 m/h over the time.
  const int64_t flown_mm = div_round(int64_t(aircraft.speed_kt) * 1852 * dt, 3600);
  out.east_m += int32_t(div_round(flown_mm * sin_q14(aircraft.track), 16384 * 1000));
  out.north_m += int32_t(div_round(flown_mm * cos_q14(aircraft.track), 16384 * 1000));
  return out;
}

Position blend(const Position &from, const Position &to, int64_t since_ms, int64_t blend_ms) {
  if (blend_ms <= 0 || since_ms >= blend_ms)
    return to;
  const int64_t since = since_ms < 0 ? 0 : since_ms;
  Position out;
  out.east_m = from.east_m + int32_t(div_round(int64_t(to.east_m - from.east_m) * since, blend_ms));
  out.north_m = from.north_m + int32_t(div_round(int64_t(to.north_m - from.north_m) * since, blend_ms));
  return out;
}

uint64_t isqrt(uint64_t value) {
  uint64_t root = 0, bit = uint64_t(1) << 62;
  while (bit > value)
    bit >>= 2;
  while (bit != 0) {
    if (value >= root + bit) {
      value -= root + bit;
      root = (root >> 1) + bit;
    } else {
      root >>= 1;
    }
    bit >>= 2;
  }
  return root;
}

int32_t distance_m(const Position &p) {
  return int32_t(isqrt(uint64_t(int64_t(p.east_m) * p.east_m + int64_t(p.north_m) * p.north_m)));
}

int compass8(const Position &p) {
  const int64_t e = p.east_m < 0 ? -int64_t(p.east_m) : p.east_m, n = p.north_m < 0 ? -int64_t(p.north_m) : p.north_m;
  if (e * 10000 <= n * 4142)
    return p.north_m >= 0 ? 0 : 4;
  if (n * 10000 <= e * 4142)
    return p.east_m >= 0 ? 2 : 6;
  if (p.east_m >= 0)
    return p.north_m >= 0 ? 1 : 3;
  return p.north_m >= 0 ? 7 : 5;
}

int heading8(int track) {
  const int d = ((track % 360) + 360) % 360;
  return ((d * 2 + 45) / 90) % 8;
}

Approach approach(const Aircraft &aircraft, const Position &p) {
  Approach out;
  if (aircraft.track < 0 || aircraft.speed_kt <= 0)
    return out;
  // The velocity, mm/s.
  const int64_t ve = div_round(int64_t(aircraft.speed_kt) * 1852000 * sin_q14(aircraft.track), int64_t(3600) * 16384);
  const int64_t vn = div_round(int64_t(aircraft.speed_kt) * 1852000 * cos_q14(aircraft.track), int64_t(3600) * 16384);
  const int64_t vv = ve * ve + vn * vn;
  if (vv == 0)
    return out;
  const int64_t pe = int64_t(p.east_m) * 1000, pn = int64_t(p.north_m) * 1000;  // mm
  int64_t t = div_round(-(pe * ve + pn * vn) * 1000, vv);
  const int64_t bound = 1000000000;  // a million seconds
  t = t < -bound ? -bound : (t > bound ? bound : t);
  const int64_t ce = pe + div_round(ve * t, 1000), cn = pn + div_round(vn * t, 1000);
  out.known = true;
  out.time_ms = t;
  out.miss_m = int32_t(div_round(int64_t(isqrt(uint64_t(ce * ce + cn * cn))), 1000));
  out.along_m = int32_t(div_round(-t * int64_t(isqrt(uint64_t(vv))), 1000000));
  return out;
}

}  // namespace flights
}  // namespace zilloscope
