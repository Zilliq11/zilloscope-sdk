#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope_gfx/rng.h"
#include "screensaver.h"

namespace megazillo {

// Pipes: three at a time grow in a box, turn at random, cross and fill it. A pipe is a ball moved along its path over a
// depth buffer: that alone gives a shaded cylinder and the right crossings.
// The one saver with a memory, its picture and the depth of each pixel: it plays its steps from the first of the chapter,
// all of them at once when it is asked for a later one.
class PipesSaver : public ScreenSaver {
 public:
  void begin(uint32_t seed, int length) override;
  void draw(Pen &pen, int at) override;

 private:
  static constexpr int kAcross = 22, kUp = 7, kDeep = 6;  // cells of the box
  static constexpr int kPipes = 3, kSteps = 6, kLongest = 26;  // at a time, per cell, cells of a pipe at most
  struct Pipe {
    bool grows;
    int x, y, z;
    int way;    // in kWays
    int step;   // towards the next cell, of kSteps
    int cells;  // gone through
    zilloscope::Rgb color;
  };

  uint8_t &used_at_(int x, int y, int z) { return used_[(z * kUp + y) * kAcross + x]; }
  bool free_(int x, int y, int z);
  void start_(Pipe &pipe);
  bool turn_(Pipe &pipe);
  void ball_(float x, float y, float z, float size, zilloscope::Rgb c);
  void grow_(Pipe &pipe, int number);

  zilloscope::Rng rng_;
  int played_{0};
  int count_{0};  // of the pipes so far, for their colours
  Pipe pipes_[kPipes];
  uint8_t used_[kAcross * kUp * kDeep];
  std::vector<uint8_t> image_;
  std::vector<uint16_t> depth_;  // per pixel, from the front, 8192 to a cell
};

}  // namespace megazillo
