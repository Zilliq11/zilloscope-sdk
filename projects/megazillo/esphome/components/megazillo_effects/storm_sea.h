#pragma once
// The sea of the storm effect (storm.h): clouds, five rows of waves, a boat that pitches, a lighthouse on its rock and
// its beam that turns.
#include <vector>

#include "storm_art.h"
#include "storm_place.h"

namespace megazillo {
namespace storm {

class Sea : public Place {
 public:
  Sea();
  void draw(Pen &pen, int at) override;

 private:
  using Rgb = zilloscope::Rgb;
  static constexpr int kSkyRows = 37;   // above the highest wave
  static constexpr int kThick = 128;    // levels of the clouds
  static constexpr int kWaves = 5;      // rows of them, from the horizon to us
  static constexpr int kDeep = 136;     // quarters of a pixel under the top of a wave
  static constexpr int kIslandLeft = 47, kIslandWide = 2 * kIslandLeft + 1, kIslandTop = 7;  // around the tower
  static constexpr int kIslandHigh = kHeight - kIslandTop;

  // The colours of a wave, by the depth under its top: the water, where it shines, where it foams.
  enum { PLAIN, GLINT, FOAM, kKinds };
  struct Water {
    Rgb of[kKinds][kDeep];
  };

  void begin_() override;
  int pieces_() const override;
  void paint_(int piece) override;
  void paint_clouds_(int y);
  void paint_rock_(int y);
  void paint_tower_();
  void mix_water_();

  void draw_clouds_(Pen &pen, int at, const Flash &flash) const;
  void draw_beam_(Pen &pen, int toward, float strength) const;
  void light_water_(const Flash &flash);
  void raise_waves_(int at);
  void draw_wave_(Pen &pen, int wave, int at, bool lit) const;
  void draw_boat_(Pen &pen, int at, const Flash &flash) const;
  void draw_island_(Pen &pen, const Flash &flash) const;
  void draw_lantern_(Pen &pen, float toward_us) const;
  void draw_spray_(Pen &pen, int at) const;

  int tower_{0};                 // its column
  std::vector<uint8_t> clouds_;  // kSkyRows x kThick colours of three bytes
  std::vector<uint8_t> island_;  // the rock and the tower, kIslandHigh x kIslandWide pixels; black: nothing
  std::vector<Water> water_;     // of each wave, then the same lit by a flash
  // The top of each wave in 64ths of a pixel, for each column and two more; then what is under the nearest: nothing.
  std::vector<int16_t> tops_;
};

}  // namespace storm
}  // namespace megazillo
