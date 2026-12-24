#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope_gfx/color.h"
#include "vu_meter.h"

namespace megazillo {

// Two dials of an amplifier: the level on the left, the peak on the right, with a red lamp when it is loud. The front
// is painted once, and its two windows a second time with their lamps down: a frame copies the front, mixes the two
// windows by how much the lamps are lit, and draws only the needles, the red lamp and the pilot light.
class VuDials : public VuMachine {
 public:
  static constexpr int kRandom = -1;
  // finish: one of vu::kFinishes, or kRandom: drawn at the start.
  explicit VuDials(int finish) : stay_(finish) {}

  void start(zilloscope::Rng &rng) override;
  void step(const VuEar &ear, uint64_t index) override {}
  void draw(Pen &pen, const VuEar &ear, float part) override;
  void save(zilloscope::ByteWriter &out) const override;
  bool load(zilloscope::ByteReader &in) override;

 private:
  void paint_();
  void paint_front_(Pen &pen) const;
  void paint_windows_(Pen &pen, float lit) const;
  void paint_scale_(Pen &pen, int left, const char *word, int scale, int word_y, float lit) const;
  void paint_middle_(Pen &pen) const;
  void copy_(Pen &pen, int lit) const;
  void draw_needle_(Pen &pen, int left, float place, int aside, zilloscope::Rgb color, int strength, int length) const;

  int stay_;
  std::vector<uint8_t> front_;  // the whole picture, its lamps lit: 36 KB
  std::vector<uint8_t> dim_;    // its two windows with the lamps down, row by row, one beside the other: 26 KB

  // What it remembers.
  uint8_t finish_{0};
  float shown_[2]{0, 0};  // the needles in the last frame: the blur of their moves
};

}  // namespace megazillo
