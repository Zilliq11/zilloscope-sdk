#pragma once
// What the soldier of the demons effect sees: the walls, the floors and the ceilings of the map, the sky over the
// courtyards, and all that stands or flies there.
#include <cstdint>
#include <memory>

#include "demons_game.h"
#include "demons_stones.h"
#include "drawing.h"

namespace megazillo {

class Pen;

namespace demons {

// The view of a game, on the first rows of the display. For each column, a ray goes from cell to cell to the first
// wall; it draws the floor and the ceiling it goes over, and leaves the windows that what stands farther is seen
// through.
class View {
 public:
  static constexpr int kColumns = 192, kRows = 64;
  // The windows of a column, at most: a new one only where the floor or the ceiling changes. A column that has more
  // keeps the last one to its end.
  static constexpr int kWindows = 16;

  View();
  // The picture of the game at its step, `high` rows of it. What glows may light the rows under them: they are drawn
  // after.
  void draw(Pen &pen, const Game &game, int place, int high);
  // Paints a few rows of the stones of the next place, when it is another one.
  void prepare(int place, int rows);

  // What the tests ask
  int most_windows() const { return most_windows_; }  // of a column of the last picture
  void limit_windows(int most) { window_limit_ = most; }  // fewer than kWindows, to see columns that are full

 private:
  // Of a column: how far it is seen through a window, in 1024ths of a cell, and the rows of the window, both included.
  struct Windows {
    uint16_t reach[kColumns][kWindows];
    uint8_t top[kColumns][kWindows], bottom[kColumns][kWindows];
    uint8_t count[kColumns];
    uint16_t wall[kColumns];  // where the column ends
  };
  struct Flat {  // a floor or a ceiling in this picture
    float drop;             // from the eye to it, in rows at a distance of 1
    float light;            // as the map says, but for the lamps that flicker
    bool lit;               // the shades are worked out
    uint8_t shades[kRows];  // the light of each row, 128 for the whole colour
    uint8_t brightest;      // the largest of them
  };
  struct Tables {  // of this picture
    uint32_t inverse[kRows];  // of the rows from the horizon to each one, in 2^-20
    Flat floors[Level::kFlats], ceilings[Level::kFlats];
    int8_t sine[256];         // 127 for 1
    uint8_t sky[kRows];       // from its lowest colour, 0, to its highest one, 64
  };
  struct Spot {  // a place of the world on the display
    float x, y;
    float scale;  // columns to a cell
  };
  struct Item {
    float far;
    uint8_t what, index;
  };

  void look_(const Game &game, int place, int high);
  void draw_columns_(Pen &pen);
  void shade_(Flat &flat);
  float light_(float light, float far) const;
  void draw_flat_(uint8_t *q, int top, int bottom, Flat &flat, int pattern, float ray_x, float ray_y);
  void draw_pool_(uint8_t *q, int top, int bottom, const Flat &flat, float ray_x, float ray_y);
  void draw_wall_(uint8_t *q, int top, int bottom, int pattern, float across, float from, float step, int shade);
  void draw_leds_(uint8_t *pixels, int top, int bottom, int across);
  void draw_sky_(uint8_t *q, int column, int top, int bottom);

  void draw_things_(Pen &pen);
  bool spot_(float x, float y, float height, Spot &spot) const;
  void stand_(Pen &pen, const Drawing &body, float x, float y, float height, float size, float flat,
              const uint32_t *inks, int burnt);
  float light_at_(float x, float y, float far) const;
  void draw_foe_(Pen &pen, const Game::Foe &foe, float far);
  void draw_remains_(Pen &pen, const Game::Foe &foe, float far);
  void draw_gate_(Pen &pen, float far);
  void draw_shot_(Pen &pen, const Game::Shot &shot);
  void draw_event_(Pen &pen, const Game::Event &event);

  // Apart, so that each is small enough for the internal memory: they are read for each pixel or each column.
  std::unique_ptr<Stones> stones_;
  std::unique_ptr<Windows> windows_;
  std::unique_ptr<Tables> tables_;
  Stones next_stones_;  // of the next place

  // The picture that is drawn
  const Game *game_{nullptr};
  int place_{0}, high_{kRows}, at_{0};
  float middle_{0};  // the row of the horizon
  float eye_{0};
  float flash_{0}, glow_{0};  // the light of a shot, of an explosion
  uint32_t here_x_{0}, here_y_{0};  // where the eye is in its cell, in 2^-32
  uint32_t fog_ends_{0}, fog_middle_{0};
  int safe_[Stones::kPatterns];  // the most light for each pattern that saturates no colour
  bool sky_ready_{false};
  int most_windows_{0}, window_limit_{kWindows};

  // The lamps of the computers that blink: a bit per row, for each of the 32 columns of the pattern
  uint32_t leds_[Stones::kSide][2];
  int leds_at_[Stones::kSide];
  uint16_t bearings_[kColumns];  // of the columns, 65536 a turn
  uint8_t ashes_[32 * 32];       // when each pixel of a demon that burns goes, 0 to 15
  uint32_t sky_colors_[65];
  int sky_place_{-1};
};

}  // namespace demons
}  // namespace megazillo
