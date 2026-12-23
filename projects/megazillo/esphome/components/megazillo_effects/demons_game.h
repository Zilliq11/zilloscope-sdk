#pragma once
// The game of the demons effect, and the mind that plays the soldier; no drawing here (demons_view.cpp).
#include <cstdint>

#include "../zilloscope_gfx/rng.h"
#include "demons_level.h"

namespace megazillo {
namespace demons {

// The direction of (x, y) in steps of the sine table (256 a turn), from -128 to 128, within a twentieth of a step.
float direction(float x, float y);

// The figure of his life in the bar changes its colour under these.
inline constexpr int kWounded = 50, kDying = 25;

enum Gun : uint8_t { SHOTGUN, CHAINGUN, LAUNCHER };

// What tells a demon from another.
struct Nature {
  float strength;
  float pace;    // cells a step
  float near;    // it comes no nearer
  int rest;      // steps between two strikes, at least
  int fires;     // balls of fire at a time; 0: it bites
  float height;  // over the ground, for the one that flies
};
inline constexpr Nature kNatures[] = {
    {70, 0.024f, 2.6f, 62, 1, 0},      // FIEND
    {150, 0.034f, 1.1f, 40, 0, 0},     // BRUTE
    {45, 0.05f, 1.0f, 36, 0, 0.28f},   // SKULL
    {520, 0.02f, 3.0f, 54, 3, 0},      // LORD
};

// A game: the soldier goes through a map alone, room after room, to the gate; the demons of a room wake up when he
// comes. It is played step by step from its draw alone. Places in cells, angles in steps of the sine table (256 a
// turn), times in steps of the game.
class Game {
 public:
  static constexpr int kLongAgo = -99;
  static constexpr float kEye = 0.52f;     // the height of the eyes
  static constexpr int kStrike = 16;       // the steps that a demon's strike takes
  static constexpr int kRemembered = 40;   // how long an event is kept
  static constexpr int kMostShots = 24, kMostEvents = 40;

  struct Foe {
    float x, y;
    Kind kind;
    uint8_t room;
    bool seen;  // by the soldier, at this step
    float strength;
    int wait;            // steps before it may strike
    int hit, struck;     // the last time it was hit, that it began to strike
    int dead;            // when it died, 0 until then
    int walked;          // steps
  };
  struct Find {
    float x, y;
    uint8_t room;  // 1: a medical kit, 2: shells, 3: an armour
    int taken;     // when, 0 until then
  };
  struct Keg {
    float x, y;
    int gone;  // when it blew up, 0 until then
  };
  struct Shot {
    float x, y, z;
    float go_x, go_y;  // in half a step
    float force;
    int at;
    bool ours;  // a rocket; or a ball of fire
  };
  enum class What : uint8_t { PUFF, SPARK, BLAST };  // a bullet that hits, a ball of fire on a wall, an explosion
  struct Event {
    What what;
    float x, y, z;
    float size;
    int at;
  };

  // The game of this draw, at its first step. False when no map comes from the draw: there is then nothing to play.
  bool begin(uint32_t draw);
  void step();

  const Level &level() const { return level_; }
  int at() const { return at_; }      // steps played
  int done() const { return done_; }  // when he went through the gate, 0 until then

  // The soldier
  float x() const { return x_; }
  float y() const { return y_; }
  float eye() const { return eye_; }  // its height
  float angle() const { return angle_; }
  float cos() const { return cos_; }
  float sin() const { return sin_; }
  float turning() const { return turning_; }  // how far he still has to turn
  bool aims() const { return target_ >= 0; }
  float walked() const { return walked_; }  // cells
  int life() const { return life_; }
  int shield() const { return shield_; }
  int shells() const { return shells_; }
  int hurt() const { return hurt_; }        // the last time he was hit
  int pleased() const { return pleased_; }  // the last time he picked something up
  Gun gun() const { return gun_; }
  // Steps before the next weapon is in hand, 0 when it is; the first half of them puts the other one away
  int swap() const { return swap_; }
  int fired() const { return fired_; }  // the last time he fired
  int kills() const { return kills_; }
  int room() const { return level_.cells()[here_()].room; }

  int foe_count() const { return level_.foe_count(); }
  const Foe &foe(int i) const { return foes_[i]; }
  int find_count() const { return level_.find_count(); }
  const Find &find(int i) const { return finds_[i]; }
  int keg_count() const { return level_.keg_count(); }
  const Keg &keg(int i) const { return kegs_[i]; }
  int shot_count() const { return shot_count_; }
  const Shot &shot(int i) const { return shots_[i]; }
  int event_count() const { return event_count_; }
  const Event &event(int i) const { return events_[i]; }  // the oldest first
  float ground(float x, float y) const { return level_.floor(cell_(x, y)).height; }

  // What the tests ask
  int stuck() const { return stuck_; }    // for how long he has neither moved nor aimed
  int pushed() const { return pushed_; }  // the steps when he had to be pushed off a corner
  int rounds(Gun gun) const { return rounds_[gun]; }  // fired with it
  int searches() const { return searches_; }          // the ways looked for so far

 private:
  static int cell_(float x, float y) { return Level::cell(int(x), int(y)); }
  int here_() const { return cell_(x_, y_); }
  bool sees_(float x, float y) const;
  void find_way_();
  template<typename Open> static bool move_(float &x, float &y, float dx, float dy, const Open &open);
  void look_around_(int room_ahead);
  void walk_(float late);
  void pick_up_();
  void fire_(float late);
  void fly_();
  void act_(Foe &foe);
  void wound_(Foe &foe, float strength);
  void suffer_(int strength);
  void tell_(What what, float x, float y, float z, float size = 1);
  void shoot_(const Shot &shot);

  Level level_;
  zilloscope::Rng rng_;
  int at_{0}, done_{0};
  float x_{0}, y_{0}, eye_{0}, angle_{0}, cos_{1}, sin_{0}, turning_{0}, walked_{0};
  float bearing_{0}, distance_{0};  // of the demon he aims at
  int goal_{0};                     // the stop he goes to
  int target_{-1};                  // the demon he aims at, -1 when none is in sight
  bool alone_{true};                // no demon around
  int saw_{0};                      // the last time one was in sight
  int side_{1}, side_left_{0};      // where he steps aside, and for how long
  int stuck_{0}, pushed_{0}, searches_{0};
  Gun gun_{SHOTGUN}, next_gun_{SHOTGUN};
  int swap_{0}, loading_{0}, fired_{kLongAgo}, rounds_[3]{};
  int life_{0}, shield_{0}, shells_{0}, hurt_{kLongAgo}, pleased_{kLongAgo}, kills_{0};
  Foe foes_[Level::kMostFoes];
  Find finds_[Level::kMostFinds];
  Keg kegs_[Level::kMostKegs];
  Shot shots_[kMostShots];
  Event events_[kMostEvents];
  int shot_count_{0}, event_count_{0};
  uint8_t away_[Level::kCells];  // how far each cell of the way is from the stop he goes to, kNoWay beside the way
  static constexpr uint8_t kNoWay = 255;
};

}  // namespace demons
}  // namespace megazillo
