#pragma once
#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

// The Zillominee's aquarium, redrawn for 192 x 64: a world 512 pixels wide that loops in 85 s, from a lit reef
// (corals, an anemone and its clownfish, a starfish, an air stone, a yellow school) down a slope of kelp to the abyss
// (two jellyfish, plankton, a crab, a chest letting out bubbles) and back; the camera glides along it at 6 px/s, the far
// rocks at 3. Options, which combine freely:
// - depth: a near plane of dark kelp and rocks passing in front at 10 px/s, soft light shafts breathing slowly, the
//   fish beating their tails;
// - inhabitants: a sunken ship with a lantern in a porthole, an anglerfish and its lure, garden eels, tube sponges and
//   sea urchins;
// - life: a second clownfish, a shoal of fourteen silver fish, a sea turtle every 45 s;
// - speed.
// Stateless: each frame is a function of the time and of the seed drawn at the start. The water is drawn column by
// column in integers: its colours per world column computed once, the caustics read from two noise tiles built once.
class AquariumEffect : public zilloscope::Effect {
 public:
  explicit AquariumEffect(const zilloscope::Params &params);
  const char *type() const override { return "aquarium"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  static constexpr int kWorld = 512, kFar = 256, kTile = 128, kTileRows = 32;
  // What depends only on the world column: the water's colours at the top and the bottom, the sand's, the caustics'
  // and the shafts' strength (both fade towards the abyss), the sand's height.
  struct Column {
    uint8_t top[3], bottom[3], sand_light[3], sand_dark[3];
    uint16_t caustics;  // 256 on the reef
    uint16_t light;     // the caustics' gain, 160 x caustics x 65536 / 65025
    uint8_t ray;        // a hard shaft's strength, 20 x caustics
    uint8_t sand_top;
    uint8_t depth;      // 0 on the reef, 255 in the abyss
  };

  // What the water needs per screen column in a frame.
  struct Screen {
    int32_t light;              // the caustics' gain
    int32_t shafts;             // the shafts' strength, x 256
    uint16_t wx;
    uint8_t ray_phase;          // the shafts' angle on the sine table at the top row
    uint8_t ca, cb;             // the column in each caustic tile
    uint8_t far_top;            // the far rocks' top row
    uint8_t sand_top;
  };
  void water_(zilloscope::Canvas &canvas, uint64_t now, int cam);

  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  bool depth_, inhabitants_, life_;
  uint32_t seed_{0};
  Column columns_[kWorld]{};
  uint8_t caustics_a_[kTile * kTileRows]{}, caustics_b_[kTile * kTileRows]{};
  uint8_t far_[kFar]{};
  uint16_t fade_[64]{}, shade_[64]{};  // per row: the caustics' fade with depth (x 256), the shafts' (x 256)
  uint32_t weight_[64]{};              // per row: how far down, 0 to 65536
  uint16_t shaft_[256]{};              // a shaft's light by its angle on the sine table, x 256
  uint8_t sand_[kWorld][7]{};          // the sand's mix of its dark and light colours, rows 57 to 63, 0..256 halved
  Screen screen_[256]{};
  uint8_t rot_[56][2]{};  // the wreck's holes: per column, a bit per row (16 rows from its top)
  // Per block of 4 screen columns: the water's colour at the top and the bottom, and behind the far rocks (which keep
  // 0.3 of the light and take 0.7 of a darker water); then, per row, the colours themselves.
  int32_t ends_[64][12]{};
  int32_t row_[64][6]{};
};

// Adds the "aquarium" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_aquarium(zilloscope::Registry &registry);

}  // namespace megazillo
