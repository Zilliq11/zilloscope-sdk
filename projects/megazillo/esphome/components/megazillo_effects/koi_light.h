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
  uint8_t plain[3][256];      // what a channel becomes, away from the lanterns
  uint16_t times[kGlows][3];  // what it is multiplied by near them, by the light that comes from them
  struct Veil {
    uint16_t keep, r, g, b;  // 256ths of what is under the mist, and what comes in its place, in 256ths
  } veils[kVeils];            // by how thick it is
};

// The hour over the whole display: every pixel takes its light, and that of the lanterns near it. rain: how much the
// sky of the shower darkens it, 0 to 1.
void draw_hour(Pen &pen, Tables &tables, const Light &light, const Lantern *lanterns, int count, float rain);
// What shines on the water, over all of it.
void draw_orbs(Pen &pen, Style style, uint32_t number, float t);
void draw_lanterns(Pen &pen, const Light &light, const Lantern *lanterns, int count);
void draw_fireflies(Pen &pen, Style style, float t);
void draw_mist(Pen &pen, Tables &tables, float mist, float t);

// A point of light between pixels, shared by the four around it.
void draw_dot(Pen &pen, float x, float y, Rgb c, float k);

}  // namespace koi
}  // namespace megazillo
