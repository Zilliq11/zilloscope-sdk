#pragma once
// The field of the "llamas" effect (llamas.h): the Andes, the hills, the grass and its flowers, painted once at the
// start; the clouds, the wind on the grass and the blades in front move. In each style of the effect.
#include <cstdint>
#include <vector>

#include "llamas_model.h"
#include "pen.h"

namespace megazillo {
namespace llamas {

class Scenery {
 public:
  void start(uint32_t seed, Style style);
  void behind(Pen &pen, uint64_t now) const;    // everything behind the llamas
  void in_front(Pen &pen, uint64_t now) const;  // the blades of grass; the threads and the border of the weaving

 private:
  static constexpr int kCloudWide = 33, kCloudHigh = 14, kCloudMiddle = 16, kClouds = 4;
  static constexpr int kCloudRoad = 260;  // pixels, from one passage of a cloud to the next

  uint32_t seed_{0};
  Style style_{Style::PIXEL};
  std::vector<uint8_t> base_;         // the painted field, RGB
  uint8_t ridge_[Pen::kWidth];        // the first row of the mountains, by column
  uint8_t threads_[2][256];           // a channel of the weaving, on a low and on a high thread
  uint8_t wind_[256];                 // the light of the wind on a tuft of grass, by its angle, in 256ths
  std::vector<uint8_t> cloud_;        // how much of a cloud each pixel of its box is, in 255ths, by its row
};

}  // namespace llamas
}  // namespace megazillo
