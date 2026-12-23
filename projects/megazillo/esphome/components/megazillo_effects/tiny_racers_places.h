#pragma once
// The tables of the tiny racers (tiny_racers.h): a surface, the road on it, what is spilt, a start line, a ramp, and
// the things that lie around, each a function of a point that gives a colour or nothing (tiny_racers_places.cpp).
//
// A table is 600 x 200 pixels, far too many to paint and to keep. So nothing but the road is ready before a pixel is
// asked for (paint): the surface is worked out there and then, from the road's map and a few hashes, and only for the
// pixels that come into the picture. The things cost more, nine points a pixel: each is painted once, by itself, a few
// rows at a time while the race goes on (brush), and at the latest when a pixel of it is asked for. So a pixel is the
// same whenever it is painted, and however far the things are.
#include <cstdint>
#include <vector>

#include "tiny_racers_race.h"

namespace megazillo {
namespace tiny_racers {

// The painted things of two tables: the one shown fills it from an end, the next one from the other.
class Shelf {
 public:
  // More than the largest table of tiny_racers_draws.h and what the next one shows at its start: the test counts them.
  static constexpr int kBytes = 112 * 1024;

  void begin() {
    bytes_.assign(kBytes, 0);
    used_[0] = used_[1] = 0;
    full_ = false;
  }
  void clear(int end) { used_[end] = 0; }
  // Where so many bytes are, -1 when it is full.
  int take(int end, int count) {
    if (used_[0] + used_[1] + count > kBytes) {
      full_ = true;
      return -1;
    }
    used_[end] += count;
    return end ? kBytes - used_[1] : used_[0] - count;
  }
  uint8_t *at(int place) { return &bytes_[size_t(place)]; }
  const uint8_t *at(int place) const { return &bytes_[size_t(place)]; }
  int used(int end) const { return used_[end]; }
  bool full() const { return full_; }  // something has not been kept: never, in the races that are shown

 private:
  std::vector<uint8_t> bytes_;
  int used_[2]{};
  bool full_{false};
};

struct Area {  // pixels of the table, x1 and y1 excluded
  int x0, y0, x1, y1;
};

class Table {
 public:
  static constexpr int kMostThings = 28, kMostFlecks = 320, kMostRows = 960;
  // The picture that paint() fills: as large as the display, it wraps around in both directions, so that it scrolls
  // without moving.
  static constexpr int kPictureWide = 192, kPictureHigh = 64;

  // One of the things on the table.
  struct Thing {
    uint8_t kind;
    float x, y, ahead_x, ahead_y;  // its middle, where it looks
    float half, round;             // the room it takes: what is within `round` of a segment, `half` on each side,
    float knob_x, knob_y, knob;    // and a disc, its radius 0 for none
    Area box;                      // without its shadow
    int first_row, painted;        // rows
    int rows() const { return box.y1 - box.y0; }
  };
  // What has been done so far.
  struct Work {
    int brushed{0};  // pixels of things, nine points each
    int laid{0};     // pixels of the picture
    int spent{0};    // the time of it all, in pixels laid: so that a step does not do too much
  };

  // The table of a race. It is ready once prepare() has done all its parts, one a call; `end`: its end of the shelf.
  void begin(Place place, uint32_t draw, Shelf &shelf, int end);
  bool ready() const { return part_ >= kLastPart; }
  void prepare();

  Place place() const { return place_; }
  const Circuit &circuit() const { return circuit_; }
  int thing_count() const { return thing_count_; }
  const Thing &thing(int i) const { return things_[i]; }
  int row_count() const { return row_count_; }
  // Whether a thing covers a pixel of the table, in part at least, once it is painted: for the test.
  bool covers(const Thing &thing, int x, int y) const;
  const Work &work() const { return work_; }

  // Paints a row of a thing ahead of time: first those of the picture, then those that it will come to from a place of
  // the road on, so many marks ahead at most (0: the picture alone). False when nothing is left.
  bool brush(const Area &picture, float from, int most_ahead);
  // Every pixel of an area in its place in the picture.
  void paint(const Area &area, uint8_t *picture);

 private:
  static constexpr int kThingsPart = Circuit::kParts + 2, kLastPart = kThingsPart + kMostThings;
  static constexpr int kGrain = 3;                // points of a pixel, in each direction
  static constexpr int kStamp = 8 * kGrain;       // a fleck, in points
  static constexpr int kStamps = 4;
  struct Row {  // of a thing: the pixels it covers
    int16_t left, count;
    int32_t at;  // on the shelf
  };
  struct Fleck {  // a ball, a buoy or a cereal beside the road
    int16_t x, y;  // its middle, in points
    uint8_t stamp;
  };

  void lay_thing_(int kind, int tries);
  bool fits_(const Thing &thing) const;
  void lay_flecks_(int side);
  int next_thing_(const Area &picture, float from, int most_ahead) const;
  void brush_row_(Thing &thing);
  void finish_(Thing &thing);

  void draw_surface_(int y, int x0, int x1, uint8_t *line) const;
  void draw_spills_(int y, int x0, int x1, uint8_t *line) const;
  void draw_start_(int y, int x0, int x1, uint8_t *line) const;
  void draw_ramp_(int y, int x0, int x1, uint8_t *line) const;
  void draw_thing_(const Thing &thing, int y, int x0, int x1, uint8_t *line) const;
  void draw_fleck_(const Fleck &fleck, bool shadow, int y, int x0, int x1, uint8_t *line) const;
  int cover_(const Row &row, int x) const;

  Place place_{BREAKFAST};
  uint32_t draw_{0};
  int part_{0};
  Shelf *shelf_{nullptr};
  int end_{0};
  Circuit circuit_;
  zilloscope::Rng rng_;
  int thing_count_{0}, row_count_{0}, fleck_count_{0};
  int brushed_thing_{-1};  // the one under way
  Work work_;
  Thing things_[kMostThings];
  Row rows_[kMostRows];
  Fleck flecks_[kMostFlecks];
  uint8_t stamps_[kStamps][kStamp][kStamp][3];  // black: nothing there
};

}  // namespace tiny_racers
}  // namespace megazillo
