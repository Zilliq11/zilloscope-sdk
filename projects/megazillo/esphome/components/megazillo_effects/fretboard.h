#pragma once
#include <cstdint>
#include <memory>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "fretboard_song.h"
#include "fretboard_stage.h"

namespace megazillo {

class Pen;

namespace fretboard {
class SteepNeck;
class LongNeck;
}  // namespace fretboard

// Notes of five colours that come down the neck of a guitar and are struck on the beat, before a band on its stage. It
// plays by itself, misses a note now and then, and once a song the crowd gives it its power: a blue neck, and flames.
// A song every 50 s: its title, its count, its notes, then the result and its stars. No sound: the display shows the
// beat. The songs are in fretboard_song.h, the two necks and what moves on them in fretboard_neck.h, the walls, the
// beams, the band and the crowd in fretboard_stage.h, the drawings, the words and the colours in fretboard_art.h.
// Options: orientation (vertical, the default: the neck in perspective in the middle, the band on both sides; or
// horizontal: the neck along the display, the notes from the right, the whole band above); stage (tour, another one at
// each song, the default; or club, arena, festival); hud (the score, the multiplier, the streak, the needle and the
// calls, on by default; the title and the result stay without it); speed.
class FretboardEffect : public zilloscope::Effect {
 public:
  explicit FretboardEffect(const zilloscope::Params &params);
  ~FretboardEffect() override;
  const char *type() const override { return "fretboard"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // The song that was drawn last, its place and its stage; the memory of the stage and of the neck: for the test.
  const fretboard::Song &song() const { return song_; }
  int place() const { return place_; }
  const fretboard::Stage &stage() const { return stage_; }
  size_t bytes() const;

 private:
  void draw_vertical_(Pen &pen, const fretboard::Now &now);
  void draw_horizontal_(Pen &pen, const fretboard::Now &now);
  void draw_needle_(Pen &pen, int x, int y, const fretboard::Now &now) const;
  void draw_call_(Pen &pen, const fretboard::Now &now) const;
  void draw_result_(Pen &pen, const fretboard::Now &now) const;
  void draw_star_(Pen &pen, int cx, int cy, bool large, zilloscope::Rgb color) const;
  void draw_title_(Pen &pen, const fretboard::Now &now) const;

  static constexpr int kStarReach = 11;  // the large one, on each side of its middle

  bool hud_;
  int stay_;  // the place that the option names, or kTour
  zilloscope::fx::Pace pace_;
  uint32_t seed_{0}, number_{0};
  int first_{0}, place_{0};  // the place of the first song, of this one
  bool begun_{false};
  fretboard::Song song_;
  fretboard::Stage stage_;
  std::unique_ptr<fretboard::SteepNeck> steep_;  // one of the two
  std::unique_ptr<fretboard::LongNeck> long_;
  uint32_t star_[2][2 * kStarReach];  // the small star and the large one, a bit per pixel
};

// Adds the "fretboard" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_fretboard(zilloscope::Registry &registry);

}  // namespace megazillo
