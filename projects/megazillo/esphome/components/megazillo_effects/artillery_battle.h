#pragma once
// The rules of the artillery (artillery.h), without any drawing: two teams of three moles on a land that every shell
// digs. In turn, one of them looks, walks a little, aims against the wind and fires. A team wins when nobody is left in
// the other one.
#include <cstdint>

#include "../zilloscope_gfx/rng.h"

namespace megazillo {

// A battle, played step by step from its place, its draw and the shots that were chosen for it (artillery_draws.h): the
// moles do not think here, whoever chooses the battles has done it for them. Everything is counted in pixels of the
// field, 192 x 64, whatever the view; y goes down. Floats, but only in ways that every machine rounds alike: + - * /,
// square roots and the sine table.
class ArtilleryBattle {
 public:
  static constexpr int kSlot = 1680;  // steps, 55.4 s: a battle lasts as long whatever happens in it
  static constexpr int kReady = 60;   // the moles only fall on their feet until then
  static constexpr int kWide = 192, kHigh = 64;
  static constexpr int kFine = 2;  // the land is a mask twice as fine as the field, so that it is fine close up too
  static constexpr int kColumns = kWide * kFine, kRows = kHigh * kFine;  // cells
  static constexpr int kTeams = 2, kUnits = 6, kKegs = 3;
  static constexpr int kPoints = 60;  // of a mole
  static constexpr int kPlaces = 4, kMoon = 3;

  // What a mole fires, then what comes out of it, then a barrel that blows up.
  enum class Weapon : uint8_t { ROCKET, GRENADE, CLUSTER, BOMBER, BIT, BOMB, BARREL };
  struct Power {
    float reach;  // of the hole, in pixels; moles are hurt almost twice as far
    float hurt;   // points, at the middle
  };
  static const Power &power(Weapon weapon);

  // What a mole decides. angle: above the horizon, in 512ths of a turn, less than 0 to the left. force: in hundredths.
  // For the bomber: angle, -1 when who calls it looks to the left (it comes from there), 1 to the right; force, the
  // column it aims at.
  struct Shot {
    Weapon weapon;
    int8_t angle;
    uint8_t force;
  };

  enum class Phase : uint8_t {
    READY,  // the first steps
    NEXT,   // everything comes to rest, the points go down, those who have none left go
    LOOK,   // a mole shows itself
    WALK,
    THINK,  // one step: its shot is read at the next one
    AIM,
    FLY,
  };

  // What falls and stands on the land; y: that of its feet.
  struct Body {
    float x{0}, y{0}, vx{0}, vy{0};
    bool air{true};
    int sunk{0};  // the step it went under water, 0 before
  };
  struct Unit : Body {
    int team{0};
    int points{kPoints}, shown{kPoints};  // shown: they go down one after the other
    bool left{false};                     // which way it looks
    float angle{12};                      // of its aim, in steps of the sine table
    int dead{0};                          // the step it went, 0 before
    int hit{-99};                         // the last step it lost points
    int walk{0};                          // steps walked in a row
  };
  struct Keg : Body {
    int fuse{0};  // the step it will blow up, 0 before a blast is near
    int gone{0};
  };
  struct Shell {
    Weapon weapon;
    float x, y, vx, vy;
    int age{0};
    bool done{false};
    // the bomber alone
    int team{0};
    int load{0};    // bombs left
    float goal{0};  // the column of the middle one
  };
  enum class Kind : uint8_t { BLAST, PUFF, SPLASH };  // PUFF: a mole goes
  struct Event {
    Kind kind;
    float x, y;
    float reach;  // of a blast
    int at;
  };

  // `shots`: those of the battle, one a turn, `count` of them; they must outlive it.
  void begin(int place, uint32_t draw, const Shot *shots, int count);
  void step();

  int at() const { return at_; }          // steps played
  int over() const { return over_; }      // the step it ended at, 0 before
  int winner() const { return winner_; }  // the team, once it is over; -1 when nobody is left
  Phase phase() const { return phase_; }
  int since() const { return at_ - since_; }  // steps in this phase
  int turns() const { return turn_; }         // shots read: the next one is this one of the list
  // Whose turn it is, nullptr before the first one; what it fires, from AIM on; how far it has drawn, 0 to 1.
  const Unit *playing() const { return unit_ < 0 ? nullptr : &units_[unit_]; }
  const Shot &shot() const { return shot_; }
  float pull() const { return pull_; }
  float wind() const { return wind_; }  // added to the speed of what flies, each step
  static constexpr float kStrongest = 0.013f;
  bool calls(int team) const { return bombers_[team] > 0; }  // whether a team still has its bomber

  const Unit &unit(int i) const { return units_[i]; }
  int keg_count() const { return keg_count_; }
  const Keg &keg(int i) const { return kegs_[i]; }
  int shell_count() const { return shell_count_; }
  const Shell &shell(int i) const { return shells_[i]; }
  // What happened in the last kRecent steps, the latest last.
  static constexpr int kRecent = 60;
  int event_count() const { return event_count_; }
  const Event &event(int i) const { return events_[i]; }

  // The land.
  bool cell(int column, int row) const { return land_[row][column >> 5] >> (column & 31) & 1; }
  bool solid(float x, float y) const;
  // Whether a blast reaches the middle of a cell, (dx, dy) pixels from its own: its edge is rough, by half a pixel.
  static bool within(int column, int row, float dx, float dy, float reach);

  // A shot as it leaves the paws of a mole, and one step of its flight: true once it has met something. For whoever
  // chooses the shots, too.
  Shell launch(const Unit &unit, const Shot &shot) const;
  bool fly(Shell &shell) const;
  bool alive(int team) const;

 private:
  static constexpr int kShells = 12, kEvents = 24;

  void raise_land_(zilloscope::Rng &rng);
  void place_units_(zilloscope::Rng &rng);
  void enter_(Phase phase);
  void fall_(Body &body, Unit *unit);
  void hurt_(Unit &unit, int points);
  void drown_(Body &body);
  void move_shells_();
  void add_shell_(const Shell &shell);
  void blow_(float x, float y, Weapon weapon);
  void tell_(Kind kind, float x, float y, float reach);
  bool settled_() const;
  void next_();
  void walk_(Unit &unit);
  void aim_(Unit &unit);

  int at_{0}, over_{0}, winner_{-1};
  Phase phase_{Phase::READY};
  int since_{0};
  uint32_t draw_{0};
  const Shot *shots_{nullptr};
  int count_{0}, turn_{0};
  float gravity_{0}, strength_{0};

  Unit units_[kUnits];
  Keg kegs_[kKegs];
  Shell shells_[kShells];
  Event events_[kEvents];
  int keg_count_{0}, shell_count_{0}, event_count_{0};

  int team_{0}, unit_{-1};
  int last_[kTeams];     // the unit that played last in each team
  int bombers_[kTeams];  // left
  float wind_{0}, pull_{0}, from_{0};
  int stroll_{0}, way_{1};  // steps left to walk, to the right or to the left
  int quake_{-99};          // the last blast
  Shot shot_{};

  uint32_t land_[kRows][kColumns / 32];
};

}  // namespace megazillo
