#pragma once
// The light over the pond of the koi effect (koi.cpp): the hour, the sun and the moon in the water, the lanterns, the
// fireflies, the mist. All of it follows from the time and the seed.
#include <cstdint>

#include "koi_fish.h"

namespace megazillo {
namespace koi {

// The styles of the effect: a whole day, or always the same hour.
enum class Style : uint8_t { CYCLING, DAY, NIGHT };

// The light of a moment.
struct Light {
  float red, green, blue;  // how much of each colour stays
  float day;               // how much daylight, 0 to 1
  float open;              // how open the water lilies are, 0 to 1
  Shade shade;             // of what is in the water
  float mist;              // 0 to 1, whole
};
Light light_of(Style style, float t);

// How far a turn of koi_art.h has come at a step, 0 to 1.
float turned(const Turn &turn, float t);

struct Lantern {
  float x, y;
  float flame;  // how strong it burns
  float lit;    // 0 to 1
};
constexpr int kLanterns = 3;
// Those that are on the pond. By night alone: in a day, they come at dusk and leave before dawn.
int lanterns_of(Style style, uint32_t seed, uint32_t number, float t, Lantern (&lanterns)[kLanterns]);

// Room for the tables that are made for a frame: too large for the stack of the display's loop.
struct Tables {
  static constexpr int kGlows = 256, kVeils = 128;
  struct Veil {
    uint16_t keep, r, g, b;  // 256ths of what is under the mist, and what comes in its place, in 256ths
  } veils[kVeils];            // by how thick it is
  uint8_t plain[3][256];      // what a channel becomes, away from the lanterns
  struct Times {
    uint16_t red, green, blue, none;
  } times[kGlows];            // what it is multiplied by near them, by the light that comes from them
};

// The hour over the whole display: every pixel takes its light, and that of the lanterns near it. rain: how much the
// sky of the shower darkens it, 0 to 1. For a frame: then it draws band after band.
class Sky {
 public:
  Sky(Tables &tables, const Light &light, const Lantern (&lanterns)[kLanterns], int count, float rain);
  void draw(Band &pen) const;

 private:
  void draw_near_(uint8_t *q, const uint16_t *glow, int pairs) const;

  const Tables &tables_;
  const Lantern (&lanterns_)[kLanterns];
  bool nothing_;             // to do: the light of the day
  int lit_{0};               // how many lanterns shine
  int strength_[kLanterns];  // of each one, 0 when it does not
  int over_[3];              // what comes with the light near them
  int safe_;                 // the first light from them that may take a channel over 255
};

// What shines on the water, over all of it.
void draw_orbs(Band &pen, Style style, uint32_t number, float t);
void draw_lanterns(Band &pen, const Light &light, const Lantern *lanterns, int count);
void draw_fireflies(Band &pen, Style style, float t);

// One of the two noises of the mist, `wide` x `high` pixels for a whole number of it, that drifts. Along a row, the
// noise at a pixel is on the way from an edge to the next: the edges are worked out once a row, the way once a frame.
class Drift {
 public:
  static constexpr int kApart = 4, kPlaces = kWidth / kApart + 1;  // pixels; the last place is past the display
  void begin(float wide, float high, float x, uint32_t kind, int share);
  void take_row(int y);
  // At a place of the row, `share` when it is the most.
  int at(int i) const {
    const int *edge = edge_ + column_[i];
    return edge[0] + ((edge[1] - edge[0]) * part_[i] >> 8);
  }

 private:
  float draw_(int column, int row) const;
  static constexpr int kMostEdges = 26;
  float inverse_;
  int first_;
  uint32_t kind_;
  int share_, edges_, row_;
  uint8_t column_[kPlaces], part_[kPlaces];
  float above_[kMostEdges], below_[kMostEdges];
  int edge_[kMostEdges];
};

// The mist of a frame: then it draws band after band, from the top.
class Mist {
 public:
  Mist(Tables &tables, float mist, float t);
  // Whether nothing is seen through it.
  bool whole() const { return whole_; }
  void draw(Band &pen);

 private:
  const Tables &tables_;
  bool none_, whole_{false};
  int clear_{0};  // from this noise on, there is no mist
  Drift slow_, quick_;
};

// A point of light between pixels, shared by the four around it.
void draw_dot(Band &pen, float x, float y, Rgb c, float k);

}  // namespace koi
}  // namespace megazillo
