#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "drawing.h"
#include "tiny_racers_places.h"
#include "tiny_racers_race.h"
#include "tour.h"

namespace megazillo {

class Pen;

// Four tiny racers at home and around it, seen from above, who play by themselves, a race every 45 s: cars on the
// breakfast table, boats in the bath, planes over the garden... The picture follows the first one; whoever is left
// behind is out, the last one scores, and all start again from there. The rules are in tiny_racers_race.h, the races
// that are shown in tiny_racers_draws.h, the tables in tiny_racers_places.h, the drawings and the colours in
// tiny_racers_art.h. Options: place (tour, all of them in turn, the default, or the one to stay in: breakfast, desk,
// workbench, billiards, bath, pond, bedroom, garden); hud (the points of the four, on by default; the words at the
// start and at the end of a race stay without it); speed.
//
// The part of the table that is seen is kept, and only the rows and the columns that come into the picture are painted.
// What costs more is done ahead of time, a little in each step: the things that lie farther along the road, then the
// next table and its first picture. The very first race has nothing to be made ready behind: it opens on its title
// alone.
class TinyRacersEffect : public zilloscope::Effect {
 public:
  using Race = tiny_racers::Race;
  using Table = tiny_racers::Table;
  static constexpr int kOpening = 44;  // steps of the first race with its title alone
  // The most painted in a step, but for the end of the last row of a thing (Table::Work::spent): in the opening, and
  // then.
  static constexpr int kOpeningWork = 1400, kWork = 400;

  explicit TinyRacersEffect(const zilloscope::Params &params);
  const char *type() const override { return "tiny_racers"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // For the test: what is shown, and what has been painted so far.
  const Race &race() const { return stages_[shown_].race; }
  const Table &table() const { return stages_[shown_].table; }
  Table::Work work() const;
  const tiny_racers::Shelf &shelf() const { return shelf_; }

 private:
  using Rgb = zilloscope::Rgb;
  static constexpr int kWidth = 192, kHeight = 64;
  static constexpr int kGlints = 1024;  // steps of a turn
  static constexpr int kShot = 40;

  // A vehicle turned, its middle at a place of the display: the colour of each pixel, and how much of it is covered, in
  // 256ths.
  struct Shot {
    int left, top, right, bottom;  // the last two excluded
    struct Pixel {
      Rgb color;
      uint8_t part;  // 255 for all of it
    } pixels[kShot * kShot];
  };

  // A race and its table.
  struct Stage {
    uint32_t draw{0};
    Table table;
    Race race;
    std::vector<uint8_t> picture;  // of the table: its pixel (x, y) at (x % kWidth, y % kHeight)
    int left{0}, top{0};           // of the table, the pixel in the corner of the picture
    int rows{0};                   // of the picture, those that are painted
  };

  tiny_racers::Place place_of_(uint32_t number) const;
  bool opening_(int at) const { return number_ == 0 && at < kOpening; }
  void begin_(int stage, uint32_t number);
  void prepare_(Stage &stage);
  bool make_ready_(Stage &stage);
  void play_(uint32_t number, int at);
  void scroll_(Stage &stage);
  void work_ahead_(int most);

  // Where a place of the table is on the display.
  tiny_racers::Point seen_(float x, float y) const {
    return {x - float(stages_[shown_].left), y - float(stages_[shown_].top)};
  }
  void draw_table_(Pen &pen) const;
  void draw_glints_(Pen &pen, int at) const;
  void draw_tracks_(Pen &pen, int at) const;
  void draw_wakes_(Pen &pen) const;
  void draw_dust_(Pen &pen, int at) const;
  void draw_vehicles_(Pen &pen, int at);
  void draw_vehicle_(Pen &pen, const Race::Car &car, int driver, int at);
  template<int kGrain> void shoot_(const Race::Car &car, int driver, float x, float y, float size);
  void draw_clouds_(Pen &pen, int at) const;
  void draw_events_(Pen &pen, int at) const;
  void draw_points_(Pen &pen) const;
  void draw_words_(Pen &pen, int at) const;
  void draw_winner_(Pen &pen, int at) const;

  int stay_;  // in this place, or kTour
  bool hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  int first_{0};  // the place that begins

  bool begun_{false};
  uint32_t number_{0};  // of the race shown
  uint64_t step_{0};    // the last one drawn
  int shown_{0};        // the other one is the next
  Stage stages_[2];
  tiny_racers::Shelf shelf_;
  int16_t glints_[kGlints];  // a sine, in 1024ths
  Shot shot_;
};

// Adds the "tiny_racers" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_tiny_racers(zilloscope::Registry &registry);

}  // namespace megazillo
