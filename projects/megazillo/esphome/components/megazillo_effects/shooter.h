#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "tour.h"

namespace megazillo {

class Pen;

// A raid of the shooter, played step by step from the seed and its number alone: what comes and when is written when it
// begins, a pilot flies the ship, and everything else follows. A raid lasts kSlot steps whatever happens in it: waves of
// enemies, two carriers that leave a capsule (the pod, then the drones), a warning, the boss of the world, one last beam
// that ends it. Lengths in pixels of the display, times in steps of the raid; the drawings give the enemies' sizes.
class ShooterRaid {
 public:
  static constexpr int kSlot = 1455;  // 48 s: a mirror that joins late replays the raid it joins, no more
  // The first wave, the warning, the boss coming, its guns open, its eye open for good, its end, the way out.
  static constexpr int kWaves = 78, kWarning = 868, kBossComes = 930, kReady = 1000, kLast = 1262, kKill = 1322,
                       kGone = 1392;
  static constexpr float kScroll = 1.1f;  // of the ground, in pixels per step
  static constexpr int kGround = 256;     // columns of ground, that loop

  enum World : int { BELT, HIVE, CLOUDS, FOUNDRY };  // in the order of shooter_art.h and shooter_bosses.h
  static constexpr int kWorlds = 4;
  enum class Kind : uint8_t { WASP, DISC, HEAD, RING, TURRET, MINE, CARRIER, MISSILE };
  enum class Gift : uint8_t { NONE, POD, DRONES };
  struct Ship {
    float x, y, vy;
    int safe;  // nothing touches it until then
    int dead;  // since then, 0 when alive
  };
  struct Foe {
    Kind kind;
    Gift gift;
    bool up;    // a turret under the roof
    bool gone;
    float x, y, vx, vy;
    float hp;
    float y0, wide, phase;  // its path: a wave around y0
    int born, hit, lag;     // hit: when it was last
    int by, by_at;          // the last shot that went through it, and when
  };
  enum class Bolt : uint8_t { SHOT, DOT, FAN, RING, WAVE, BIG };
  struct Shot {
    Bolt kind;
    bool gone;
    float x, y, vx, vy, y0;
    float hurt;
    int born, number;
  };
  struct Ball {
    float x, y, vx, vy;
    bool heavy;  // it falls: embers
    bool gone;
  };
  enum class Blast : uint8_t { FIRE, SPARK, GIFT, WAVE };
  struct Burst {
    float x, y, size;
    Blast kind;
    int at;
    uint32_t seed;
  };
  struct Drop {
    float x, y;
    Gift gift;
    bool gone;
  };
  struct Boss {
    bool here, dead;
    float x, y;          // the top left corner of its drawing
    float eye_x, eye_y;  // the middle of its eye
    float hp;            // 1 at first
    float open;          // its eye, 0 to 1
    int hit;
    int beams;           // its two beams start then, 0 for none
    float beam_y[2];
  };
  struct Point {
    float x, y;
  };

  void begin(uint32_t seed, uint32_t number, int world = kTour);  // world: the one to stay in, if any
  void step();

  int at() const { return at_; }  // steps played
  uint32_t number() const { return number_; }
  int world() const { return world_; }
  bool roofed() const { return world_ != CLOUDS; }
  int floor_height(int column) const { return floor_[column & (kGround - 1)]; }
  int roof_height(int column) const { return roof_[column & (kGround - 1)]; }
  const Ship &ship() const { return ship_; }
  const Boss &boss() const { return boss_; }
  int lost() const { return lost_; }  // ships
  int score() const { return score_; }
  int pod() const { return pod_; }        // since when it has it, 0 for not yet
  int drones() const { return drones_; }
  float charge() const { return charge_; }  // of the big shot, 0 to 1
  float shake() const { return shake_; }
  Point drone(int i) const { return drone_(i, at_ - 1); }  // the place of a drone, on the way of the ship
  Point aim(float x, float y) const;      // the direction of the ship from there, a unit long
  int foe_count() const { return foe_count_; }
  const Foe &foe(int i) const { return foes_[i]; }
  int shot_count() const { return shot_count_; }
  const Shot &shot(int i) const { return shots_[i]; }
  int ball_count() const { return ball_count_; }
  const Ball &ball(int i) const { return balls_[i]; }
  int drop_count() const { return drop_count_; }
  const Drop &drop(int i) const { return drops_[i]; }
  int burst_count() const { return burst_count_; }
  const Burst &burst(int i) const { return bursts_[i]; }  // the oldest first

 private:
  static constexpr int kFoes = 32, kShots = 40, kBalls = 34, kBursts = 48, kDrops = 4, kEvents = 128, kTrail = 8;
  struct Event {  // an enemy to come
    int at;
    Kind kind;
    Gift gift;
    bool up;
    float y0, wide, phase;
  };

  void raise_(uint8_t *heights, int low);
  void write_();
  void write_(const Event &event);
  int wave_(int kind, int at);
  void burst_(float x, float y, float size, Blast kind = Blast::FIRE);
  void shoot_(float x, float y, float vx, float vy, Bolt kind, float hurt);
  void ball_(float x, float y, float angle, float speed, bool heavy = false);
  void aimed_ball_(float x, float y, float speed);
  void missile_(float x, float y);
  void hurt_(Foe &foe, float much);
  Point drone_(int i, int flown) const;  // flown: the last step the ship has flown
  bool touches_(float x, float y, float w, float h) const;
  void crash_();
  void pilot_();
  void fly_();
  void fire_();
  void move_shots_();
  void move_foes_();
  void move_boss_();
  void move_balls_();
  void move_drops_();

  zilloscope::Rng rng_;
  uint32_t number_{0};
  int world_{0}, at_{0};
  int weapon_{0};  // of the pod
  Ship ship_{};
  Boss boss_{};
  int lost_{0}, score_{0}, pod_{0}, drones_{0}, shots_fired_{0};
  float charge_{0}, shake_{0};
  Point trail_[kTrail];  // where the ship was at the last steps, each at its step modulo kTrail
  uint8_t floor_[kGround], roof_[kGround];
  Event events_[kEvents];  // in the order of their times
  int event_count_{0}, next_{0};
  Foe foes_[kFoes];
  Shot shots_[kShots];
  Ball balls_[kBalls];
  Burst bursts_[kBursts];
  Drop drops_[kDrops];
  int foe_count_{0}, shot_count_{0}, ball_count_{0}, burst_count_{0}, drop_count_{0};
};

// A side-scrolling shooter that plays by itself, a raid every 48 s, in four worlds in turn: a belt of rocks, a hive, the
// clouds, a foundry, each with its boss. The drawings are in shooter_art.h and shooter_bosses.h.
// Options: style console (shaded sprites in painted worlds, the default) or shadows (the same game as dark shapes
// against a bright sky); world (tour, the four in turn, the default, or the one to stay in: belt, hive, clouds, foundry);
// hud (the score, the charge and the boss's strength, on by default); speed.
class ShooterEffect : public zilloscope::Effect {
 public:
  explicit ShooterEffect(const zilloscope::Params &params);
  const char *type() const override { return "shooter"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  static constexpr int kHeight = 64;
  static constexpr int kPlanetRadius = 17, kPlanetWidth = 61, kPlanetHeight = 37;
  static constexpr int kGearRadius = 18, kGearWidth = 2 * kGearRadius + 1;
  static constexpr int kFlung = 48;
  static constexpr int kEdge = 16;                 // rows of the ground's map: the floor's from 0, the roof's from 8
  static constexpr int kHills = 3, kHillRows = 28;  // the shadows' hills: how many, how high at most
  struct Look;                                     // how the drawings take their colours

  void begin_(uint32_t number);
  void paint_planet_();
  void cut_gear_();
  void paint_ground_();
  void paint_back_(int sun);

  void console_(Pen &pen);
  void belt_(Pen &pen) const;
  void hive_(Pen &pen) const;
  void clouds_(Pen &pen) const;
  void foundry_(Pen &pen) const;
  void draw_ground_(Pen &pen) const;
  void shadows_(Pen &pen);
  void draw_hills_(Pen &pen) const;

  void actors_(Pen &pen, const Look &look) const;
  void boss_(Pen &pen, const Look &look) const;
  void foe_(Pen &pen, const Look &look, const ShooterRaid::Foe &foe) const;
  void shot_(Pen &pen, const ShooterRaid::Shot &shot) const;
  void ship_(Pen &pen, const Look &look) const;
  void burst_(Pen &pen, const ShooterRaid::Burst &burst) const;
  void overlay_(Pen &pen, zilloscope::Rgb ink) const;

  bool shadows_style_;
  int stay_;  // in this world, or kTour
  bool hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0}, scenery_{0};
  bool begun_{false};
  ShooterRaid raid_;
  float flung_[kFlung];             // how far a spark has gone after n steps
  zilloscope::Rgb sky_[kHeight];    // of the world, per row
  std::vector<uint8_t> back_;       // the sky and its sun, a whole frame
  int back_sun_{-1};                // where its sun is, in the raid's
  std::vector<uint8_t> planet_;     // the belt's: a colour of kPlanetTones per pixel, 0 for none
  std::vector<uint16_t> gear_;      // the foundry's: the angle of each pixel, its part of the wheel above
  // The ground: per column and per depth from its edge, a tone; in shadows, the heights with their grass.
  std::vector<uint8_t> ground_;
  uint8_t floor_top_[ShooterRaid::kGround], roof_top_[ShooterRaid::kGround];
  // Shadows: what is dark and what is less so, per row; per hill, the colour by depth under its top and by row.
  zilloscope::Rgb dark_[kHeight], pale_[kHeight];
  std::vector<zilloscope::Rgb> hills_;
};

// Adds the "shooter" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_shooter(zilloscope::Registry &registry);

}  // namespace megazillo
