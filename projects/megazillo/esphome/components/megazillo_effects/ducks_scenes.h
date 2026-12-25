#pragma once
// The five scenes of the ducks, one per style of the effect. Each is a function of the seed drawn at its start and of the
// time alone: what a scene keeps from a frame to the next are pictures and tables, never where something is.
#include <cstdint>
#include <memory>

#include "ducks_kit.h"

namespace megazillo {
namespace ducks {

class Scene {
 public:
  explicit Scene(const Options &options) : options_(options) {}
  virtual ~Scene() = default;
  virtual void start(uint32_t seed) = 0;
  virtual void draw(Pen &pen, uint64_t now) = 0;
  const Flock &flock() const { return flock_; }

 protected:
  const Options options_;
  uint32_t seed_{0};
  Flock flock_;
};

// A mother swims, her ducklings in a line behind her. Every 10 s something happens (gags): they answer her one by one, they
// dive one after the other, the last one falls asleep, a dragonfly makes them jump, she dives and comes back with a fish.
class Pond : public Scene {
 public:
  static constexpr uint32_t kSlot = 10000;  // ms
  static constexpr int kGags = 5;
  using Scene::Scene;
  void start(uint32_t seed) override;
  void draw(Pen &pen, uint64_t now) override;

 private:
  struct Moment;
  void water_(Pen &pen, const Moment &m);
  void swim_(Pen &pen, const Moment &m, int index, float x, const Pose &pose, float dive);
  void duckling_(Pen &pen, const Moment &m, int index);
  void mother_(Pen &pen, const Moment &m);
  void pads_(Pen &pen, const Moment &m) const;

  Clouds clouds_;
  int16_t line_[kWidth + 1];  // the row where the water hides the ducks, by column
};

// Ducks in fancy dress ride the waves of a bathtub, among foam and bubbles; every 13 s a large wave lifts them (gags).
class Bath : public Scene {
 public:
  static constexpr uint32_t kSlot = 13000;  // ms
  using Scene::Scene;
  void start(uint32_t seed) override;
  void draw(Pen &pen, uint64_t now) override;

 private:
  void wall_(Pen &pen, uint64_t now, int bottom) const;
  float surge_(float x, float k) const;
  float level_(int row, float x) const;  // the height of the water at the back, in the middle, in front
  void fill_(Pen &pen, int row, uint64_t now, int bottom) const;
  void float_(Pen &pen, int row, int index, int count, uint64_t now);
  void foam_(Pen &pen, uint64_t now) const;
  void bubbles_(Pen &pen, uint64_t now) const;

  float crest_{0};      // of the large wave, a column
  float phases_[5];     // of the waves
  int16_t rows_[3][kWidth];
};

// A troupe under a mirror ball, on the beat: 114 to the minute, another move every eight beats; a wave from one end to the
// other every fourth move (gags).
class Dance : public Scene {
 public:
  static constexpr int kBeat = 16;  // display steps
  static constexpr int kMoves = 7, kMostDancers = 7;
  using Scene::Scene;
  void start(uint32_t seed) override;
  void draw(Pen &pen, uint64_t now) override;

 private:
  void hall_(Pen &pen, uint64_t now, int beats, float hit, float hue) const;
  int move_(uint32_t bar) const;
  void dancer_(Pen &pen, int index, int count, uint32_t step);
};

// Ducks fly in formation over a patchwork of fields. Every 12 s something happens (gags): a roll call, loops one after the
// other, one that gets tired, falls and comes back under balloons, a cloud that leaves its wool on them.
class Squadron : public Scene {
 public:
  static constexpr uint32_t kSlot = 12000;  // ms
  static constexpr int kGags = 4;
  using Scene::Scene;
  void start(uint32_t seed) override;
  void draw(Pen &pen, uint64_t now) override;

 private:
  struct Moment;
  struct Line {  // what a duck says
    const char *text;
    float x, y;
  };
  void land_(Pen &pen, const Moment &m) const;
  Line bird_(Pen &pen, const Moment &m, int index);

  Clouds clouds_;
};

// Large portraits like screen prints, that talk in turn and look at whoever speaks. The inks change every 5.6 s through
// growing dots; one bar in two ends with a huge shout; some look the other way (gags).
class PopArt : public Scene {
 public:
  static constexpr uint32_t kBeat = 700;  // ms
  static constexpr int kBar = 8;          // beats
  using Scene::Scene;
  void start(uint32_t seed) override;
  void draw(Pen &pen, uint64_t now) override;

 private:
  void portrait_(Pen &pen, uint64_t now, int index);
  void paper_(Pen &pen, uint64_t now, int index, int from, int to, int look, int next, float turned) const;
  void burst_(Pen &pen, uint64_t now, float t) const;

  int count_{0}, scale_{100};
};

}  // namespace ducks
}  // namespace megazillo
