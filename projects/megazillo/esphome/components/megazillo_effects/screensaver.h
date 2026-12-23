#pragma once
// What the screensavers effect asks of each of its savers (screensavers_<name>.h). To add one: its pair of files, its line
// in kSavers (screensavers.cpp), its name in the options and its files in the sources of the effect (__init__.py).
#include <cstdint>

#include "pen.h"

namespace megazillo {

class ScreenSaver {
 public:
  static constexpr int kShutting = 26;  // the last steps of a chapter: the tube shuts on the picture

  virtual ~ScreenSaver() = default;
  // Once, before the first picture: a chapter of `length` steps, drawn from its own seed.
  virtual void begin(uint32_t seed, int length) = 0;
  // The whole picture of the step `at` of the chapter, from 0 to length - 1. The steps come in order, but not all of them
  // (a speed above 1), some twice (below 1), and not always from the first (a mirror that joins): the picture depends on
  // the seed, the length and `at`, on nothing else.
  virtual void draw(Pen &pen, int at) = 0;
};

}  // namespace megazillo
