#pragma once
// The flights contract, version 1: the text the zilloscope_flights integration of Home Assistant publishes for the
// flights mode (the aircraft around the home), and what the display computes from it without state. Written by the
// integration (integrations/zilloscope-flights/custom_components/zilloscope_flights/contract.py), read here; checked
// by tests/flights/vectors.txt (tests/contracts_test.cpp natively and in WebAssembly, and the integration's tests).
//
// The text: a header line, then one line per aircraft, '\n' between lines.
//   v1;<time>;<radius>;<state>;<resume>;<tracked>
//     time     the measurement's time, ms since the Unix epoch (the source's own clock)
//     radius   the perimeter's radius, km (1 to 500)
//     state    ok | error (the source cannot be read: the aircraft are the last ones) | limit (the source refuses
//              until <resume>) | off (the integration does not read: its switch is off); a reading too old
//              (kStaleMs) is told by the display itself, from its time
//     resume   with limit: ms since the Unix epoch when the source accepts again; else empty
//     tracked  the index of the tracked aircraft among the lines below (chosen by the integration), or empty
//   <hex>,<east>,<north>,<track>,<speed>,<altitude>,<vertical>,<callsign>,<registration>,<type>,<operator>,<from>,
//   <to>,<category>,<flags>
//     hex          the ICAO address, 6 hexadecimal digits in lower case ('~' first for a non-ICAO one)
//     east, north  the position relative to the home, hectometres (-10000 to 10000): the home's position is in no
//                  text, no firmware, no card
//     track        degrees from north, 0 to 359, or empty; speed: knots over the ground, 0 to 2000, or empty
//     altitude     feet (-2000 to 99999), G on the ground, or empty; vertical: feet per minute, or empty
//     callsign, registration, type (ICAO, A320), operator (a short name), from, to (IATA or ICAO airports),
//     category (A0 to D7): texts without ',', ';' nor a line break, cut at 8, 10, 4, 24, 4, 4 and 2 bytes
//     flags        letters in any order: E an emergency (squawk 7500, 7600, 7700), M military
// The lines are in the order of the distance at the measurement, then of the address; at most 16 of them (the
// integration keeps the 16 closest), the whole text at most 2 048 bytes (16 aircraft with every field at its longest
// take 1 803). It travels as an attribute of the integration's entity, out of the recorder. A header that is not one refuses the
// reading; a line that is not one is left out; fields after the last are ignored (later additions to v1).
//
// Everything below is integer arithmetic: the device, the simulator and the mirrors compute the same positions.
#include <cstdint>
#include <string>
#include <vector>

namespace zilloscope {
namespace flights {

constexpr int kVersion = 1;
constexpr size_t kMaxAircraft = 16;
constexpr size_t kMaxText = 2048;
constexpr int64_t kStaleMs = 150000;   // a reading older than this is not shown (the aircraft would be guesses)
constexpr int64_t kMaxMoveMs = kStaleMs;  // how far forward an aircraft is moved at most

enum class SourceState : uint8_t { OK, ERROR, LIMIT, OFF };

constexpr int kUnknown = -1;                // a track or a speed not given
constexpr int32_t kNoAltitude = INT32_MIN;  // an altitude not given
constexpr int32_t kNoVertical = INT32_MIN;  // a vertical speed not given

struct Aircraft {
  std::string hex;
  int32_t east_hm = 0, north_hm = 0;
  int track = kUnknown, speed_kt = kUnknown;
  bool ground = false;
  int32_t altitude_ft = kNoAltitude;
  int32_t vertical_fpm = kNoVertical;
  std::string callsign, registration, type, operator_name, from, to, category;
  bool emergency = false, military = false;
};

struct Reading {
  int64_t time_ms = 0;
  int radius_km = 0;
  SourceState state = SourceState::OK;
  int64_t resume_ms = -1;  // -1: none
  int tracked = -1;        // index in aircraft, -1: none
  std::vector<Aircraft> aircraft;
};

// Reads a text of the contract. False when it is not one (no text, another version, a header that is not one): `out`
// is then empty, and `error` (when given) says why. Lines that are not aircraft are left out.
bool parse(const std::string &text, Reading &out, std::string *error = nullptr);

// A position relative to the home, metres east and north.
struct Position {
  int32_t east_m = 0, north_m = 0;
};

// The sine of a whole number of degrees, x 16384, from a table of 91 values (rounded): the core's
// (components/zilloscope_gfx/angle.h), named here for the vectors.
int32_t sin_q14(int degrees);
int32_t cos_q14(int degrees);

// The aircraft at `epoch_ms`: its measured position moved along its track at its speed for the time since the
// measurement (`time_ms`), at least 0 and at most kMaxMoveMs; as measured without a track or a speed.
Position position_at(const Aircraft &aircraft, int64_t time_ms, int64_t epoch_ms);

// From `from` to `to` over `blend_ms`, `since_ms` into it (bounded to 0..blend_ms): the passage from the previous
// reading's position of an aircraft to the new one's. `to` without a blend.
Position blend(const Position &from, const Position &to, int64_t since_ms, int64_t blend_ms);

// Distance from the home, metres (floor of the root).
int32_t distance_m(const Position &position);

// The direction of a position seen from the home in eighths of a turn, 0 north, 1 north-east ... 7 north-west (the
// borders at 22.5 degrees, tan as 4142 / 10000); 0 at the home.
int compass8(const Position &position);

// A track in eighths of a turn (the aircraft's drawing), 0 north: the nearest.
int heading8(int track);

// The closest approach of an aircraft to the home, moving straight at its speed: the time to it (ms, negative once
// past, bounded to a million seconds), how close it comes (m) and where it is along its path from that point (m,
// negative before it). `known` false without a track or a speed.
struct Approach {
  bool known = false;
  int64_t time_ms = 0;
  int32_t miss_m = 0;
  int32_t along_m = 0;
};
Approach approach(const Aircraft &aircraft, const Position &position);

// The integer square root, floor.
uint64_t isqrt(uint64_t value);

}  // namespace flights
}  // namespace zilloscope
