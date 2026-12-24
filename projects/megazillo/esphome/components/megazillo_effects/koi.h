#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "koi_band.h"
#include "koi_fish.h"
#include "koi_light.h"
#include "koi_water.h"

namespace megazillo {

// A pond seen from above: carps of seven coats swim over the pebbles, under the leaves of the water lilies, and come
// together when they are fed. The water is in koi_water.h, the carps in koi_fish.h, the light of the hours in
// koi_light.h; the coats, the seasons, the drawings and the table of the hours in koi_art.h.
// Options: style (cycling, the default: a whole day in 86 s, from the mist of the dawn to the night under the lanterns,
// then the mist again; day or night: always that hour, a round every 43 s); season (tour, another one at each round or
// at each day, the default; or spring, summer, autumn, winter); rain (the shower of the summer, on by default); hud (the
// name of the season as it begins, on by default); speed.
// A frame follows from the seed and the time alone.
class KoiEffect : public zilloscope::Effect {
 public:
  explicit KoiEffect(const zilloscope::Params &params);
  const char *type() const override { return "koi"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // The steps of a round, or of a day.
  static constexpr int slot_of(koi::Style style) { return style == koi::Style::CYCLING ? koi::kDaySteps : koi::kRound; }
  // How the carps are in a style. The test reads it too.
  static const koi::School &school_of(koi::Style style);

 private:
  // A leaf of a water lily.
  struct Pad {
    float x, y, radius, phase;
    int hue;
    bool lily;
  };
  // A round: what is drawn in advance.
  struct Stage {
    bool begun{false};
    uint32_t number{0};
    const koi::Season *season{nullptr};
    int painted{0};  // pieces
    koi::Shoal shoal;
    Pad pads[koi::kMostPads];
    std::vector<uint8_t> bed;
  };

  // What is worked out once for a frame, before its bands.
  struct Afloat {
    float x, y, turn;
  };
  struct Spot {  // a piece that floats; a flake, or the ring that it leaves; a drop and its rings
    float x, y;
    float age;   // of a ring; below 0 for a flake
    float left;  // of the rings of a drop, 0 to 1
  };
  static constexpr int kMostSpots = 34;
  struct Moment {
    float t;
    uint32_t number;
    koi::Light light;
    float rain;  // how hard it falls, 0 to 1
    koi::Lantern lanterns[koi::kLanterns];
    int lantern_count;
    Afloat pads[koi::kMostPads];
    Spot spots[kMostSpots];  // a season has one of the three
    int spot_count{0};
  };

  const koi::Season &season_of_(uint32_t number) const;
  void begin_(Stage &stage, uint32_t number) const;
  void paint_(Stage &stage, int pieces);
  void play_(uint32_t number, float t, bool hidden);
  void paint_pad_();
  void paint_lily_();

  // Where a pad is at a time: it drifts and turns a little.
  static Afloat afloat_(const Pad &pad, float t);
  void take_pieces_(Moment &now) const;
  void take_snow_(Moment &now, uint32_t t_ms) const;
  void take_rain_(Moment &now, uint32_t t_ms) const;

  void draw_pond_(koi::Band &pen, const Moment &now) const;
  void draw_pad_shades_(koi::Band &pen, const Moment &now) const;
  void draw_pad_(koi::Band &pen, const Pad &pad, const Afloat &at, float open) const;
  void draw_lily_(koi::Band &pen, float x, float y, float size) const;
  void draw_meal_(koi::Band &pen, float t) const;
  void draw_pieces_(koi::Band &pen, const Moment &now) const;
  void draw_snow_(koi::Band &pen, const Moment &now) const;
  void draw_rain_(koi::Band &pen, const Moment &now) const;
  void draw_dragonfly_(koi::Band &pen, float t) const;
  void draw_name_(koi::Band &pen, float t) const;

  koi::Style style_;
  int stay_;                   // the season that the option names, or kTour
  bool rain_, hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  int first_{0};               // the tour's first season

  Stage stages_[2];  // this round, and the next one: painted little by little before it is shown
  int shown_{0};
  std::vector<uint8_t> ice_;  // the same every winter
  int iced_{0};               // its pieces painted so far

  // Read all along a frame: in blocks of less than 16 KB, that the display takes from its fast memory.
  static constexpr int kPadSize = 64;
  static constexpr int kLilyRings = 3, kPetals = 20, kDabs = 5;
  struct Lily {
    float across[kPetals], down[kPetals];  // which way each petal goes, ring after ring
    float wide[kDabs];                     // the discs of a petal, from the heart
    zilloscope::Rgb colors[kLilyRings][kDabs];
  };
  struct Quick {
    koi::Waves waves;
    koi::Tables tables;
    Lily lily;
    uint8_t pad[kPadSize][kPadSize];  // which part of a pad is where, in a square around it
  };
  std::unique_ptr<Quick> quick_;
  std::unique_ptr<koi::Swim> swim_;
};

// Adds the "koi" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_koi(zilloscope::Registry &registry);

}  // namespace megazillo
