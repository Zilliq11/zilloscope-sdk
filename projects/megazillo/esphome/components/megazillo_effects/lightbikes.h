#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "lightbikes_round.h"

namespace megazillo {

class Pen;

// Four riders on machines of light who play by themselves, a round every 25 s: each leaves a wall, and the last one to
// ride wins. The rules are in lightbikes_round.h, the rounds that are shown in lightbikes_draws.h, the drawings in
// lightbikes_art.h; here is how a round is seen.
// Options: style above (the whole arena from above, 4 pixels a cell, the default), arena (the whole arena in
// perspective, from the stands) or behind (the camera rides behind one of the four, takes another when they lose, and
// goes round the winner); speed.
//
// The two views in depth share one camera. A wall is made of sheets, thin and upright, one for each straight piece of
// it; a sheet leaves a slice in every column of pixels it crosses. The slices of a column are kept from far to near and
// drawn in that order, with the machines and the blasts in between.
class LightbikesEffect : public zilloscope::Effect {
 public:
  // The most sheets a frame holds, the arena's four sides included: under 100 in 2000 rounds (the test counts them).
  // Beyond it, the last pieces of the last riders' walls would not be drawn.
  static constexpr int kSheets = 128;
  // The most slices a column keeps: 19 at most in 200 rounds of each view. Beyond it, the farthest are left out: a
  // pixel or two behind all the others.
  static constexpr int kDeep = 24;

  explicit LightbikesEffect(const zilloscope::Params &params);
  const char *type() const override { return "lightbikes"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  using Rgb = zilloscope::Rgb;
  static constexpr int kColumns = 192;
  static constexpr int kSky = 21;       // rows above the floor, at most
  static constexpr int kThings = 32;    // three rivals, the rider, four blasts, the ribbon
  static constexpr int kRibbon = 20;    // its pieces
  static constexpr int kRim = -1;       // the sides of the arena, in place of a rider
  static constexpr int kWeaves = 33, kWeave = 256;  // widths of the floor's lines, and the points of four cells
  static constexpr int kFogs = 1024;
  enum class Style : uint8_t { ABOVE, ARENA, BEHIND };

  // A place as the camera sees it, in cells: how far ahead, how far to the right.
  struct Spot {
    float depth, side;
  };
  struct Camera {
    float x, y, z;         // in cells, z above the floor
    float ahead, across;   // the cosine and the sine of where it looks
    float focal, horizon;  // in pixels
    Spot see(float px, float py) const {
      const float a = px - x, b = py - y;
      return {a * ahead + b * across, b * ahead - a * across};
    }
  };
  // What is a straight line on the screen along a sheet, in fixed point: its edges, and the inverse of its depth.
  struct Line {
    int at, step;     // its value in the sheet's first column, and what a column adds
    int least, most;  // its two ends
  };
  struct Sheet {
    int first;       // column
    Line top, foot;  // in 65536ths of a row
    // The same in floats, along its width from 0 to 1, for what is not straight: the part that a column is, the inverse
    // of the depth, and the cell of the path over the depth.
    float left, per_column;
    float inverse, inverse_gain;
    float place, place_gain;
    float high;
    int8_t rider;  // or kRim
    bool grows;    // the wall of the rider followed, low behind them
    Rgb color, body, edge;
  };
  struct Slice {  // four bytes: they move a lot
    uint16_t inverse;  // of the depth, kInverse for 1
    uint8_t sheet;
    uint8_t mark;  // in the arena, the light that runs there; behind a rider, the row from which a nearer wall hides it
  };
  struct Rows {  // where an edge is in a column, at its two sides, in 65536ths
    int least, most;
  };
  struct Quad {
    float x[4], y[4];
  };
  struct Piece {  // of the ribbon
    Quad outer, inner;
    uint8_t rider;
  };
  enum class Kind : uint8_t { MACHINE, LEADER, BLAST, RIBBON };
  struct Thing {
    Kind kind;
    uint8_t index;
    float depth, side;
    float wide;  // in cells, on each side of its middle: the columns whose far walls it needs drawn
  };

  void above_(Pen &pen) const;
  void light_floor_(Pen &pen, float cx, float cy, Rgb color) const;
  void walls_from_above_(Pen &pen) const;

  void arena_(Pen &pen);
  void crowd_(Pen &pen, float sway) const;
  void behind_(Pen &pen);
  void town_(Pen &pen, float angle) const;
  void map_(Pen &pen, int followed) const;

  void aim_(float x, float y, float z, float angle, float focal, float horizon);
  void weave_();
  const uint8_t *lines_of_(int period, float half) const;
  void draw_floor_(Pen &pen, int top, float reach) const;
  void raise_walls_();
  void add_sheet_(BikeRound::Point a, BikeRound::Point b, float from, float to, Sheet sheet);
  void keep_slice_(int x, Slice slice);
  void hide_slices_();
  static Rows rows_of_(const Line &edge, int column);
  Rows top_of_(int x, const Sheet &sheet) const;
  int fog_(int x, int inverse) const;
  void draw_slice_(Pen &pen, int x, const Slice &slice) const;
  void draw_slices_(Pen &pen, int x, int nearer);

  void add_thing_(Kind kind, int index, Spot spot, float nearer, float wide);
  void add_things_(int but);
  void add_ribbon_(int rider);
  void draw_things_(Pen &pen);
  void draw_thing_(Pen &pen, const Thing &thing) const;

  void words_(Pen &pen, zilloscope::Canvas &canvas, int y) const;
  void fade_(Pen &pen) const;

  Style style_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0}, number_{0};  // of the round
  bool begun_{false};
  BikeRound round_;

  // The views in depth, worked out for each frame.
  Rgb sky_[kSky];
  float half_[kWeaves];         // half the width of a line, in cells, from the thinnest to the widest
  std::vector<uint8_t> lines_;  // the light of the floor's lines, a cell apart then two, for each width
  Camera camera_{};
  uint16_t fogs_[kFogs];    // how much of a wall is seen, 256ths, by the inverse of its depth over 4
  int thick_{0};            // a wall nearer than this, in inverse of the depth, has an edge of two rows
  int leader_{kRim};        // the rider followed, whose wall grows
  float behind_leader_{0};  // cells their wall has grown by, standing still
  float open_{0};           // a wall nearer than this opens in front of the leader
  int opens_{65536};        // the same in inverse of the depth, where it begins to; 65536 for never
  int sheet_count_{0}, thing_count_{0}, piece_count_{0};
  Sheet sheets_[kSheets];
  Thing things_[kThings];
  Piece pieces_[kRibbon];
  uint8_t kept_[kColumns], drawn_[kColumns];  // the slices of each column, and how many are drawn
  std::vector<Slice> slices_;                 // kDeep for each column, the farthest first
};

// Adds the "lightbikes" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_lightbikes(zilloscope::Registry &registry);

}  // namespace megazillo
