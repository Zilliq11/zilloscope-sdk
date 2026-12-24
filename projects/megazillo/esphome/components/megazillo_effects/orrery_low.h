#pragma once
// The low orbit of the orrery effect (orrery.h): a probe goes around a world that fills the bottom of the display. The
// Sun rises, the clouds pass, night comes and the cities light up; 14 s a world, between two moments of black.
//
// What the display sees of the globe never moves: a table says once, for each pixel, the longitude, the latitude and
// the height of what it shows (two tables: the Earth is seen from the north). A frame then only adds how far the probe
// has gone, reads the map between its points and the light by its angle. The maps are 512 points around, but have only
// the parallels that are seen: one for this world, one for the next, painted a few rows a step.
#include <cstdint>
#include <memory>
#include <vector>

#include "orrery_globes.h"

namespace megazillo {

class Pen;

namespace orrery {

class LowOrbit {
 public:
  static constexpr int kWorld = 420;  // steps around a world
  static constexpr int kRows = 86;    // of a map

  // stay: the body to stay with, or kTour: each in turn. hud: the name of the world.
  LowOrbit(int stay, bool hud) : stay_(stay), hud_(hud) {}
  void start(zilloscope::Rng &rng);
  void draw(Pen &pen, uint64_t now_ms);

  // The world of a turn, counted since the start.
  Body body_of(uint64_t turn) const;
  size_t bytes() const;  // of the maps and of the tables
  // Whether the parallels that are seen are all in the maps.
  bool covered() const { return globes_[0].covered && globes_[1].covered; }
  // How many rows of maps the last frame had to paint at once because they were not ready.
  int late() const { return late_; }

 private:
  static constexpr int kTop = 12, kSeen = 52;  // the rows of the display with the globe or its air
  // What a pixel shows.
  struct Sight {
    uint16_t lon;    // 65536 a turn
    uint16_t row;    // of the map, in 256ths
    uint8_t height;  // above the middle of the globe, towards us, in 256ths of its radius
    uint8_t edge;    // how near the edge is: 0 from 9 pixels inside, then 16 a pixel, 255 out of the air
  };
  // What the display sees of a globe.
  struct Globe {
    std::vector<Sight> sights;  // of the pixels of the spans, one after the other
    Span seen[kSeen];           // the pixels with something of the globe or of its air
    Span hidden[64];            // those that the globe hides for good
    bool covered{true};
  };
  struct Stage {
    int body{-1};
    int painted{0};  // rows
    std::vector<uint8_t> ground;
    uint32_t tones[256];
  };
  // What the light does, by its angle: from -256 to 255, 256 in front of it.
  struct Shine {
    uint16_t bright;     // what a colour is multiplied by, in 1024ths
    uint8_t glow[3];     // what is added: the red of the evening
    uint8_t night;       // how much the cities are seen
    uint32_t rim, halo;  // the air, before the globe then around it
  };
  struct Moment {
    float at;       // steps
    int side;       // 1: the probe goes to the right, the ground to the left
    float up;       // how much the Sun is up as a world begins
    Light light;
    uint32_t spin, wind;  // how far the ground and the clouds have turned, 65536 a turn
  };

  void look_(Body body, Globe &globe) const;
  void light_(const BodyArt &art);
  void paint_(Stage &stage, Body body, int rows);
  void draw_sun_(Pen &pen, const Moment &now) const;
  void draw_rings_(Pen &pen, const Moment &now) const;
  template<bool kClouds> void draw_globe_(Pen &pen, const Moment &now) const;
  void draw_probe_(Pen &pen, int x, int y, int side, bool blinks) const;
  void draw_name_(Pen &pen, const Moment &now, const BodyArt &art) const;

  int stay_;
  bool hud_;
  uint32_t first_{0}, seed_{0};
  Sky sky_;
  std::unique_ptr<Painter> painter_;
  std::unique_ptr<Sphere> sphere_;
  Stage stages_[2];  // this world and the next one
  int shown_{0};
  std::vector<uint8_t> clouds_;  // of the Earth, with the lights of its cities in the lowest bits

  int late_{0};
  Globe globes_[2];     // the Earth, then any other world
  int lit_{-1};         // the world whose light is in the table
  std::unique_ptr<Shine[]> shine_;
  uint8_t rim_[256], halo_[256];  // by the edge: how much of the air there is, before the globe and around it
};

}  // namespace orrery
}  // namespace megazillo
