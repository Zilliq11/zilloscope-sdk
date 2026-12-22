#pragma once
// What the drawings of the plumber effect are made of (plumber_art.h, plumber_hero.h).
#include <cstdint>

#include "../zilloscope_gfx/color.h"

namespace megazillo {

// A drawing kept in flash: h rows of w keys, one after the other; '.' is transparent.
struct PlumberPicture {
  int16_t w, h;
  const char *keys;
};

struct PlumberColor {
  char key;
  zilloscope::Rgb color;
};

// The hero's poses, at one of his two sizes: up to three images for his run.
struct PlumberHero {
  PlumberPicture stand;
  int runs;
  PlumberPicture run[3];
  PlumberPicture jump;
  PlumberPicture win;
};

}  // namespace megazillo
