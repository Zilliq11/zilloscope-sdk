#pragma once
// The three scenes of the beach, one per value of the option `scene`. Each is a function of the seed drawn at its start and
// of the time alone: what a scene keeps from a frame to the next are tables, never where something is.
#include <cstdint>
#include <vector>

#include "beach_kit.h"

namespace megazillo {
namespace beach {

class Scene {
 public:
  virtual ~Scene() = default;
  virtual void start(uint32_t seed) = 0;
  virtual void draw(Pen &pen, uint64_t now) = 0;
  bool fits() const;
  // The times of the poses to show at the next draw(), by turn (pose_of(), in the time of the scene).
  static constexpr uint32_t kTurns = kHold;
  void pose(uint32_t turn, uint64_t then) { then_[turn] = then; }

 protected:
  uint32_t seed_{0};
  uint64_t then_[kTurns]{};
  toon::Toon toon_;
  // The pictures of all the figures, in one block: it goes to the PSRAM. Blocks of less than 16 KB stay in the internal
  // memory, which the Wi-Fi and the panels' driver need.
  std::vector<uint8_t> cells_;
  Figure her_, baby_, llama_, turtle_, legs_;  // turns 0, 2, 1, 3, 3 (small ones may share theirs)
  Figure still_;                               // baked once
  Figure passing_;                             // baked at each step
  std::vector<uint8_t> grain_;  // a draw per pixel: sand and foam
  int16_t sine_[256];           // the sine of fx.h, in 256ths

  void start_(uint32_t seed);
  int sine(int angle) const { return sine_[angle & 255]; }
};

// A cove seen from the sand, a day in three minutes: noon, sunset, a night by the fire, dawn. A llama naps in a hammock
// between two palms; Nessie goes by off the shore, and it lifts its sunglasses to see her.
class Cove : public Scene {
 public:
  static constexpr uint32_t kDay = 180000;  // ms
  void start(uint32_t seed) override;
  void draw(Pen &pen, uint64_t now) override;

 private:
  struct Hour;
  static constexpr int kHorizon = 24;
  static constexpr uint32_t kSwell = 8400;  // ms, from a wave on the sand to the next
  void sky_(Pen &pen, const Hour &hour, uint64_t now);
  void shore_(uint64_t now);
  void sea_(Pen &pen, const Hour &hour, uint64_t now) const;
  void foam_(Pen &pen, const Hour &hour, uint64_t now) const;
  void dolphins_(Pen &pen, const Hour &hour, uint64_t now);
  void nessie_(Pen &pen, const Hour &hour, const Visit &visit, uint64_t now);
  void fire_(Pen &pen, const Hour &hour, uint64_t now) const;
  void hammock_(Pen &pen, const Hour &hour, const Visit &visit, uint64_t now);

  float swell_[256], wet_[256];             // over a wave: how far up the sand it is, how far the sand is wet
  float shore_x_[kWidth], shift_[kWidth];   // by column: the mean edge of the water, how late the wave is
  int8_t hills_[2][kWidth];                 // the headlands, above the horizon
  float edge_[kWidth], rise_[kWidth];       // of this frame: the edge of the water, where the wave is (0 to 1)
  int16_t dry_[kWidth], damp_[kWidth];      // the first row of sand; the end of the wet sand, in 16ths of a row
};

// The beach from above: a lagoon, the swell that rolls in, parasols. Nessie is a shadow under the water, comes up, turns in
// front of the beach and goes.
class Sky : public Scene {
 public:
  void start(uint32_t seed) override;
  void draw(Pen &pen, uint64_t now) override;

 private:
  static constexpr int kSand = 104, kDepths = 176, kPalette = 32, kLevels = 8;
  static constexpr uint32_t kSwell = 7600, kRoll = 22800;  // ms
  void rocks_of_();
  void ground_(Pen &pen, uint64_t now) const;
  void creatures_(Pen &pen, uint64_t now);
  void nessie_(Pen &pen, const Visit &visit, uint64_t now);
  void floater_(Pen &pen, uint64_t now);
  void parasol_(Pen &pen, int x, int y, int r, Rgb a, Rgb b, uint64_t now) const;
  void beach_(Pen &pen, uint64_t now);
  void palms_(Pen &pen);

  static constexpr int kCrown = 41;  // cells a side
  struct Crown {
    std::vector<uint8_t> cells;
    uint64_t then{0};
    bool drawn{false};
  } crowns_[2];

  uint32_t depths_[kDepths];             // the water's colour by the distance to the shore, a word
  uint16_t net_[kDepths];                // how bright the net of light is there
  uint32_t sands_[kLevels][kPalette];    // dry (0) to wet
  std::vector<uint8_t> rocks_;           // by pixel up to the column kSand: how dark a rock makes the water
  std::vector<uint8_t> sand_;            // by pixel from the column kSand on: which colour
  float shore_y_[kHeight], late_[kHeight], swell_[256], wet_[256];
};

// The surface of the water across the display: holidays above, a garden of corals below. Nessie is seen whole.
class Waterline : public Scene {
 public:
  void start(uint32_t seed) override;
  void draw(Pen &pen, uint64_t now) override;

 private:
  static constexpr int kDepths = 176, kRays = 2 * (kWidth + 32);
  void above_(Pen &pen, uint64_t now) const;
  void water_(Pen &pen, uint64_t now);
  void garden_(Pen &pen, uint64_t now) const;
  void coral_(Pen &pen, float x, float y, int forks, float angle, float length, Rgb lit, Rgb dark) const;
  void creatures_(Pen &pen, uint64_t now);
  void floater_(Pen &pen, const Visit &visit, uint64_t now);

  float her_x_{0};
  float level_[kWidth];      // the surface, by column
  int16_t line_[kWidth];     // the first row under it
  float bed_[kWidth];
  uint32_t depths_[kDepths];  // by quarter of a row under the surface
  uint8_t fade_[kDepths];
  uint8_t rays_[kRays];       // the light that comes down aslant, by half column
};

}  // namespace beach
}  // namespace megazillo
