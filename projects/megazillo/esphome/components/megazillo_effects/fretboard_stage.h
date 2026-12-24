#pragma once
// The stage of the fretboard effect (fretboard.h): the wall, the beams, the band and the crowd, all of them on the
// beat. The drawings and the colours are in fretboard_art.h.
#include <cstdint>
#include <vector>

#include "fretboard_art.h"
#include "fretboard_song.h"
#include "pen.h"
#include "tour.h"

namespace megazillo {
namespace fretboard {

// A time of a song.
struct Now {
  int step;     // since the song began
  int quarter;  // the same, in quarters of a step: what moves on a neck goes on between two steps at a low speed
  float beat;   // beats since the first one, below 0 before it
  float part;   // of the beat, 0 to 1
  float pulse;  // 1 on the beat, 0 before the next one; 0 when nobody plays
  bool live;    // the band plays
  bool power;
};

// What the neck hides once it is drawn, for each row: the columns from..to - 1, both multiples of 4. Nothing of the
// stage is drawn there.
struct Cover {
  uint8_t from[Pen::kHeight]{}, to[Pen::kHeight]{};
  bool hides(int x, int y) const { return x >= from[y] && x < to[y]; }
};

// A spot of light, ready to be added: a byte per pixel, 255 for the whole colour. N is odd.
template<int N> struct Spot {
  uint8_t at[N][N]{};
  // A ring, `wide` pixels on each side of its radius.
  void ring(float radius, float wide);
  void draw(Pen &pen, int cx, int cy, Rgb color, int k = 256) const;
};

class Stage {
 public:
  // rows: how many of them are seen, from the top. place: the one to stay in, or kTour.
  void start(const Cover &cover, int rows, int place);
  // Paints a little of the walls that are not painted yet: they all are in the first seconds.
  void prepare();

  // The wall, its lights and the beams, that stop at the row `floor`.
  void draw_back(Pen &pen, Place place, const Now &now, int floor);
  void draw_musician(Pen &pen, const Musician &who, int x, int feet, const Now &now) const;
  void draw_drums(Pen &pen, int x, int feet, const Now &now) const;
  void draw_jet(Pen &pen, int x, int foot, const Now &now, int beat) const;
  // wild: more arms are up.
  void draw_crowd(Pen &pen, int top, const Now &now, bool wild) const;

  bool ready() const { return stay_ != kTour || painted_[kPlaces - 1] == rows_; }  // every wall is painted
  size_t bytes() const { return walls_.size(); }

 private:
  void paint_(int place, int rows);
  void paint_row_(Place place, int y, uint8_t *row) const;
  void take_colors_(Place place);
  void draw_wall_(Pen &pen, Place place);
  void draw_bars_(Pen &pen, const Now &now) const;
  void draw_neon_(Pen &pen, const Now &now) const;
  void draw_beams_(Pen &pen, const PlaceArt &art, const Now &now, int floor) const;
  void span_(Pen &pen, int left, int right, int y, Rgb color) const;

  Cover cover_;
  int rows_{0}, stay_{kTour};
  std::vector<uint8_t> walls_;  // of each place in turn, a byte per pixel: a tone in one of four grains
  int painted_[kPlaces]{};      // rows
  uint32_t colors_[256];        // of the bytes of a wall, 0x00BBGGRR
  int colors_of_{-1};           // the place that these are of
  Spot<21> neon_;
};

}  // namespace fretboard
}  // namespace megazillo
