#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope_gfx/color.h"
#include "vu_meter.h"

namespace megazillo {

// A cassette deck: two bars of light, the last seconds of the sound, a counter, five keys, and a tape, drawn at the
// start, that turns and goes slowly from a reel to the other. It stops after a few seconds of silence, and starts again
// with the sound. The front is painted once, every light out and every key up: a frame copies it and draws what is lit,
// what turns and the key that is down.
class VuDeck : public VuMachine {
 public:
  void start(zilloscope::Rng &rng) override;
  void step(const VuEar &ear, uint64_t index) override;
  void draw(Pen &pen, const VuEar &ear, float part) override;
  void save(zilloscope::ByteWriter &out) const override;
  bool load(zilloscope::ByteReader &in) override;

 private:
  static constexpr int kPast = 60;  // columns of the last seconds, three steps each: 6 s
  static constexpr int kInsideWide = 26, kInsideHigh = 14;  // the window between the reels

  // A pixel of the window: how far it is from the two reels, and the tape there when it is wound on one or the other.
  struct Spot {
    uint16_t left_square, right_square;
    zilloscope::Rgb left, right;
  };

  void paint_();
  void paint_front_(Pen &pen) const;
  void paint_cassette_(Pen &pen);
  void paint_display_(Pen &pen) const;
  void draw_tape_(Pen &pen) const;
  void draw_reel_(Pen &pen, int middle, float angle) const;
  void draw_bar_(Pen &pen, int y, float level, float mark) const;
  void draw_past_(Pen &pen) const;
  void draw_counter_(Pen &pen) const;
  static void draw_key_(Pen &pen, int key, bool down);

  std::vector<uint8_t> front_;              // the whole picture: 36 KB
  Spot spots_[kInsideWide * kInsideHigh];  // 3.6 KB

  // What it remembers.
  uint8_t tape_{0};
  float run_{1};           // the speed of the tape, 0 to 1
  float turn_{0};          // of the reels, in steps of the sine table, within kTurns
  float wound_{0.25f};     // the part of the tape that is on the right reel
  float count_{0};         // the counter, within 1000
  uint8_t past_[kPast]{};  // the heights of the last seconds, the oldest first: 1 to 12 pixels
};

}  // namespace megazillo
