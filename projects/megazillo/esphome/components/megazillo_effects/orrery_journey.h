#pragma once
// The journey of the orrery effect (orrery.h): the whole Solar System, then a zoom that never stops, down to one body,
// its moons, its name and three figures, then back; 16.5 s a body. The planets slow down while one is looked at.
//
// A frame follows from the seed and the time only. Every angle is worked out from the time within its own period, in
// whole milliseconds: exact after years.
#include <cstdint>
#include <vector>

#include "orrery_globes.h"

namespace megazillo {

class Pen;

namespace orrery {

class Journey {
 public:
  static constexpr int kStop = 500;  // steps for a body
  static constexpr int kStops = PLUTO + 1;  // the bodies in turn: the Sun, then the planets

  // stay: the body to stay with, or kTour: each in turn. hud: the marks around the next body, its name, its figures.
  Journey(int stay, bool hud) : stay_(stay), hud_(hud) {}
  void start(zilloscope::Rng &rng);
  // work: how much of the maps it may paint ahead (Globes::paint_ahead).
  void draw(Pen &pen, uint64_t now_ms, int work);

  // The body of a stop, counted since the start.
  Body body_of(uint64_t stop) const { return stay_ >= 0 ? Body(stay_) : Body((first_ + stop) % kStops); }
  const Globes &globes() const { return globes_; }

  // How many times larger than from afar, and how far the zoom has come (0 to 1), at a step of the stop of a body.
  static float zoom(Body body, float at);
  static float way(float at);

 private:
  static constexpr int kRocks = 150, kClock = 212;  // steps that the planets make in a stop
  struct Rock {
    float far, angle, light;
  };
  struct Spot {  // of a body, from the Sun, in pixels with the whole system on the display
    float x, y, angle;
  };
  struct View {  // from there to the display
    float x, y, zoom;
    float to_x(float at) const { return x + at * zoom; }
    float to_y(float at) const { return y + at * zoom; }
  };
  struct Moment {
    uint64_t now_ms, stop;
    float at;     // steps in the stop
    float clock;  // those of the planets
    Body body;
    float way, zoom;
    bool left;    // where the body is looked at: on the left, its name on the right
  };

  Spot spot_(Body body, uint64_t stop, float clock) const;
  void draw_orbits_(Pen &pen, const Moment &now, const View &view, const Spot (&spots)[kStops]) const;
  void draw_belt_(Pen &pen, const Moment &now, const View &view) const;
  void draw_planet_(Pen &pen, const Moment &now, const View &view, Body body, const Spot &spot, const Span *hidden);
  void draw_moon_(Pen &pen, float x, float y, float r, zilloscope::Rgb color, const Light &light, float shown) const;
  void draw_marks_(Pen &pen, const Moment &now, float x, float y) const;
  void draw_figures_(Pen &pen, const Moment &now) const;

  int stay_;
  bool hud_;
  uint32_t first_{0};
  uint8_t angles_[kStops]{};  // of the bodies at the start
  Rock rocks_[kRocks];
  Sky sky_;
  Globes globes_;
};

}  // namespace orrery
}  // namespace megazillo
