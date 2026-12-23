#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "bombers.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../zilloscope/types.h"
#include "bombers_art.h"
#include "cycles.h"
#include "pen.h"

namespace megazillo {

using namespace zilloscope;
using namespace bombers;
using Round = BomberRound;
using Block = Round::Block;
using Item = Round::Item;
using Blaze = Round::Blaze;

namespace {

constexpr int kCells = Round::kCells;
constexpr int16_t kNever = 30000;
constexpr uint8_t kNone = 255;  // no cell

// The maze, the same for every round.
struct Grid {
  uint8_t column[kCells], row[kCells];
  uint8_t next[kCells][4];  // the cell on each side, in the order of Way
  bool pillar[kCells];
  int16_t falls[kCells];  // when a block lands on it: in a spiral from the first corner
  int last;               // the cell where none does
};
constexpr Grid make_grid() {
  constexpr int kLastColumn = Round::kColumns - 1, kLastRow = Round::kRows - 1;
  Grid grid{};
  for (int c = 0; c < kCells; c++) {
    const int x = c % Round::kColumns, y = c / Round::kColumns;
    grid.column[c] = uint8_t(x);
    grid.row[c] = uint8_t(y);
    grid.next[c][Round::RIGHT] = x < kLastColumn ? uint8_t(c + 1) : kNone;
    grid.next[c][Round::DOWN] = y < kLastRow ? uint8_t(c + Round::kColumns) : kNone;
    grid.next[c][Round::LEFT] = x > 0 ? uint8_t(c - 1) : kNone;
    grid.next[c][Round::UP] = y > 0 ? uint8_t(c - Round::kColumns) : kNone;
    grid.pillar[c] = (x & 1) && (y & 1);
    grid.falls[c] = kNever;
  }
  int order[kCells] = {}, count = 0;
  bool seen[kCells] = {};
  for (int c = 0, way = 0, walked = 0; walked < kCells; walked++) {
    seen[c] = true;
    if (!grid.pillar[c])
      order[count++] = c;
    const uint8_t ahead = grid.next[c][way];
    if (ahead == kNone || seen[ahead])
      way = (way + 1) & 3;
    if (walked + 1 < kCells)
      c = grid.next[c][way];
  }
  const int many = count - 1;
  for (int k = 0; k < many; k++)
    grid.falls[order[k]] = int16_t(Round::kFall + k * (Round::kStop - 20 - Round::kFall) / many);
  grid.last = order[many];
  return grid;
}
constexpr Grid kGrid = make_grid();

int distance(int a, int b) {
  return std::abs(kGrid.column[a] - kGrid.column[b]) + std::abs(kGrid.row[a] - kGrid.row[b]);
}

// A number for each thing of a place, for its details: cheap, and always the same.
uint32_t grain_of(int a, int b) { return lowbias32(uint32_t(a) * 0x9e3779b9u + uint32_t(b) * 0x85ebca6bu + 1); }

}  // namespace

// ======================= a round =======================

void Round::begin(uint32_t seed, uint32_t number) {
  rng_ = rng_of(seed, number, 21);
  number_ = number;
  at_ = over_ = 0;
  winner_ = -1;
  shake_ = 0;
  bomb_count_ = spark_count_ = 0;
  // Who has which colour: the players act one after the other, and the last ones win a little more often
  shift_ = int(hash32(seed, number, 22) % kPlayers);
  for (int c = 0; c < kCells; c++) {
    block_[c] = kGrid.pillar[c] ? Block::WALL : Block::NONE;
    item_[c] = Item::NONE;
    blaze_[c] = laid_[c] = 0;
    burns_[c] = broken_[c] = -99;
    if (kGrid.pillar[c] || rng_.below(100) >= 72)
      continue;
    block_[c] = Block::CRATE;
    const uint32_t draw = rng_.below(100);
    item_[c] = draw < 16 ? Item::FLAME : draw < 30 ? Item::BOMB : draw < 38 ? Item::BOOTS : Item::NONE;
  }
  int corners[kPlayers] = {0, kCells - 1, kColumns - 1, kCells - kColumns};
  for (int i = kPlayers - 1; i > 0; i--)
    std::swap(corners[i], corners[rng_.below(uint32_t(i) + 1)]);
  for (int i = 0; i < kPlayers; i++) {
    Player &p = players_[i];
    p = {};
    p.cell = p.to = corners[i];
    p.pace = 9;
    p.way = DOWN;
    p.reach = 2;
    p.bombs = 1;
    p.wait = fx::below(rng_, 12);
    p.brave = 10 + fx::below(rng_, 24);
    p.hearts = 2;
    p.hurt = -99;
    const auto clear = [this](int c) {  // room to begin with
      if (block_[c] == Block::CRATE)
        block_[c] = Block::NONE;
      item_[c] = Item::NONE;
    };
    clear(p.cell);
    for (int way = 0; way < 4; way++)
      for (int k = 0, c = kGrid.next[p.cell][way]; k < 2 && c != kNone; k++, c = kGrid.next[c][way])
        clear(c);
  }
}

int Round::falling(int cell) const { return kGrid.falls[cell] - at_; }

Round::Point Round::place(const Player &player) {
  const float x = kGrid.column[player.cell], y = kGrid.row[player.cell];
  if (!player.left)
    return {x, y};
  const float part = 1 - float(player.left) / float(player.pace);
  return {x + float(kGrid.column[player.to] - kGrid.column[player.cell]) * part,
          y + float(kGrid.row[player.to] - kGrid.row[player.cell]) * part};
}

// Calls burn(cell, way, last) for each cell that the flames of a bomb reach, its own first (way -1). A wall stops them;
// a crate too, unless they go `through` it.
template<typename Burn> void Round::spread_(int cell, int reach, bool through, const Burn &burn) const {
  burn(cell, -1, false);
  for (int way = 0; way < 4; way++)
    for (int k = 1, c = kGrid.next[cell][way]; k <= reach && c != kNone; k++, c = kGrid.next[c][way]) {
      const Block block = block_[c];
      if (block == Block::WALL)
        break;
      burn(c, way, k == reach);
      if (block == Block::CRATE && !through)
        break;
    }
}

// When each cell burns or is crushed, with one more bomb or not. The players believe that a crate stops the flames; it
// does not (blast_): that is what catches them, and without it they would hardly ever lose a heart.
void Round::foresee_(Search &search, const Bomb *more) const {
  for (int c = 0; c < kCells; c++)
    search.danger[c] = burns_[c] > at_ ? int16_t(at_) : kGrid.falls[c] - at_ < 90 ? kGrid.falls[c] : kNever;
  const Bomb *all[kBombs + 1];
  int until[kBombs + 1], count = 0;
  for (int i = 0; i < bomb_count_; i++)
    all[count++] = &bombs_[i];
  if (more)
    all[count++] = more;
  for (int i = 0; i < count; i++)
    until[i] = all[i]->until;
  bool sooner = count > 1;  // a bomb in the flames of another goes with it
  for (int pass = 0; pass < 3 && sooner; pass++) {
    sooner = false;
    for (int i = 0; i < count; i++)
      spread_(all[i]->cell, all[i]->reach, false, [&](int c, int, bool) {
        if (!laid_[c] && !(more && more->cell == c))
          return;
        for (int j = 0; j < count; j++)
          if (all[j]->cell == c && until[j] > until[i]) {
            until[j] = until[i];
            sooner = true;
          }
      });
  }
  for (int i = 0; i < count; i++)
    spread_(all[i]->cell, all[i]->reach, false,
            [&](int c, int, bool) { search.danger[c] = std::min(search.danger[c], int16_t(until[i])); });
}

// Where he can go, and when he would be there: never in a cell while it burns, nor under a block about to fall.
void Round::explore_(Search &search, const Player &player) const {
  const int pace = player.pace;
  std::fill(search.when, search.when + kCells, kNever);
  search.when[player.cell] = int16_t(at_);
  search.from[player.cell] = kNone;
  search.queue[0] = uint8_t(player.cell);
  int tail = 1;
  for (int head = 0; head < tail; head++) {
    const int c = search.queue[head], then = search.when[c] + pace;
    for (int way = 0; way < 4; way++) {
      const int e = kGrid.next[c][way];
      if (e == kNone || search.when[e] != kNever || block_[e] != Block::NONE || laid_[e])
        continue;
      const int danger = search.danger[e];
      if (danger != kNever && then + pace > danger - 6 && then - pace < danger + kFlame + 3)
        continue;
      if (kGrid.falls[e] < then + 40)
        continue;
      search.when[e] = int16_t(then);
      search.from[e] = uint8_t(c);
      search.queue[tail++] = uint8_t(e);
    }
  }
  search.count = tail;
}

// The nearest quiet cell, -1 for none.
int Round::refuge_(const Search &search) {
  for (int i = 0; i < search.count; i++)
    if (search.danger[search.queue[i]] == kNever)
      return search.queue[i];
  return -1;
}

int Round::crates_around_(int cell) const {
  int count = 0;
  for (const uint8_t side : kGrid.next[cell])
    count += side != kNone && block_[side] == Block::CRATE;
  return count;
}

int Round::alive_() const {
  int count = 0;
  for (const Player &p : players_)
    count += !p.dead;
  return count;
}

// Lays a bomb if it is worth it, and returns the cell to go to next, -1 to stay.
int Round::think_(int index) {
  Player &me = players_[index];
  const int here = me.cell;
  foresee_(search_, nullptr);
  explore_(search_, me);
  const Search *path = &search_;
  int goal = -1;
  const bool wild = rng_.below(1000) < 2;
  int rivals[kPlayers], rival_count = 0;
  for (int i = 0; i < kPlayers; i++)
    if (i != index && !players_[i].dead)
      rivals[rival_count++] = players_[i].cell;

  // The first cell of the way there
  const auto toward = [&](int c) {
    if (c == here || c < 0)
      return -1;
    while (path->from[c] != here)
      c = path->from[c];
    return c;
  };

  if (search_.danger[here] != kNever && !wild) {  // out of here
    goal = refuge_(search_);
    if (goal < 0)  // or where it burns the latest
      for (int i = 0, late = 0; i < search_.count; i++)
        if (const int c = search_.queue[i]; search_.danger[c] > late) {
          late = search_.danger[c];
          goal = c;
        }
    return toward(goal);
  }

  const bool falling = at_ > kFall;
  if (me.out < me.bombs && at_ > me.ready && at_ < kStop - 30) {
    int worth = crates_around_(here) * 40;
    spread_(here, me.reach, false, [&](int c, int, bool) {
      for (int i = 0; i < rival_count; i++)
        if (rivals[i] == c)
          worth += at_ > 300 ? 45 : 12;
    });
    if (at_ > 300)
      for (int i = 0; i < rival_count; i++)
        if (distance(rivals[i], here) < 5)
          worth += falling ? 30 : 14;
    if (worth > (falling ? 12 : 30) && fx::below(rng_, 100) < worth + me.brave + (falling ? 25 : 0)) {
      const Bomb bomb = {here, me.reach, index, at_, at_ + kFuse, false};
      foresee_(with_bomb_, &bomb);
      explore_(with_bomb_, me);
      goal = refuge_(with_bomb_);
      if (goal >= 0 && bomb_count_ < kBombs) {  // not without a way out
        bombs_[bomb_count_++] = bomb;
        laid_[here]++;
        me.out++;
        me.ready = at_ + 14;
        path = &with_bomb_;
        return toward(goal);
      }
      goal = -1;
    }
  }

  float best = 0;
  for (int i = 0; i < search_.count; i++) {  // things to pick up, crates to break, rivals to come near
    const int c = search_.queue[i];
    if (search_.danger[c] != kNever)
      continue;
    int value = item_[c] != Item::NONE && block_[c] == Block::NONE ? 300 : crates_around_(c) * 52;  // in halves
    for (int k = 0; k < rival_count; k++)
      if (const int away = distance(rivals[k], c); away < 9)
        value += (9 - away) * (at_ > 420 ? 14 : 3);
    const float v = float(value) * 0.5f / float(search_.when[c] - at_ + 26) +
                    float(grain_of(c, index + (at_ >> 6)) & 15) * 0.004f;
    if (v > best) {
      best = v;
      goal = c;
    }
  }
  return toward(goal);
}

void Round::walk_(int index) {
  Player &p = players_[index];
  if (p.left > 0 && --p.left == 0)
    p.cell = p.to;
  if (p.left == 0) {
    if (item_[p.cell] != Item::NONE && block_[p.cell] == Block::NONE) {
      switch (item_[p.cell]) {
        case Item::FLAME: p.reach = std::min(kLongest, p.reach + 1); break;
        case Item::BOMB: p.bombs = std::min(kMostBombs, p.bombs + 1); break;
        default: p.pace = std::max(5, p.pace - 2); break;
      }
      item_[p.cell] = Item::NONE;
      if (spark_count_ < kSparks)
        sparks_[spark_count_++] = {p.cell, at_};
    }
    if (p.wait > 0) {
      p.wait--;
    } else if (const int next = think_(index); next < 0) {
      p.wait = 2;
    } else if (block_[next] == Block::NONE) {
      p.to = next;
      p.left = p.pace;
      for (int way = 0; way < 4; way++)
        if (kGrid.next[p.cell][way] == next)
          p.way = way;
    }
  }
  if (burns_[stands(p)] > at_ + 1)
    lose_heart_(p, false);
}

void Round::blast_(Bomb &bomb) {
  bomb.gone = true;
  laid_[bomb.cell]--;
  players_[bomb.owner].out--;
  spread_(bomb.cell, bomb.reach, true, [&](int c, int way, bool last) {
    const bool upright = way == DOWN || way == UP;
    const Blaze along = upright ? Blaze::COLUMN : Blaze::ROW, across = upright ? Blaze::ROW : Blaze::COLUMN;
    if (way < 0 || (burns_[c] > at_ && blaze_[c] == uint8_t(across)))
      blaze_[c] = uint8_t(Blaze::CROSS);
    else
      blaze_[c] = uint8_t(last ? int(Blaze::END) + way : int(along));
    burns_[c] = int16_t(at_ + kFlame);
    if (block_[c] == Block::CRATE) {
      block_[c] = Block::NONE;
      broken_[c] = int16_t(at_);
    } else {
      item_[c] = Item::NONE;
    }
    if (laid_[c])
      for (int i = 0; i < bomb_count_; i++)
        if (!bombs_[i].gone && bombs_[i].cell == c)
          bombs_[i].until = std::min(bombs_[i].until, at_ + 2);
  });
  shake_ = std::min(3.0f, shake_ + 1.2f);
}

// A block lands on a cell, and on what is there.
void Round::land_(int cell) {
  block_[cell] = Block::WALL;
  item_[cell] = Item::NONE;
  for (int i = 0; i < bomb_count_; i++)
    if (bombs_[i].cell == cell) {
      bombs_[i].gone = true;
      laid_[cell]--;
      players_[bombs_[i].owner].out--;
    }
  sweep_bombs_();
  for (Player &p : players_)
    if (!p.dead && stands(p) == cell) {
      lose_heart_(p, true);
      p.flat = true;
    }
}

void Round::lose_heart_(Player &player, bool crushed) {
  if (at_ < player.safe && !crushed)
    return;
  const int left = alive_();
  if (left == 1)  // the last one standing has won
    return;
  if (left == 2 && at_ < kStop - 190)  // no end before 36 s: the last two are only stunned
    player.hearts = std::max(player.hearts, 2);
  if (--player.hearts > 0 && !crushed) {
    player.safe = at_ + 60;
    player.hurt = at_;
  } else {
    player.dead = at_;
  }
}

void Round::sweep_bombs_() {
  bomb_count_ = int(std::remove_if(bombs_, bombs_ + bomb_count_, [](const Bomb &b) { return b.gone; }) - bombs_);
}

void Round::step() {
  shake_ *= 0.8f;
  for (int i = 0; i < bomb_count_; i++)
    if (!bombs_[i].gone && at_ >= bombs_[i].until)
      blast_(bombs_[i]);
  sweep_bombs_();
  if (at_ >= kFall)
    for (int c = 0; c < kCells; c++)
      if (kGrid.falls[c] == at_)
        land_(c);
  if (at_ == kStop - 2) {  // the nearest to the last cell stays, or the quickest
    int kept = -1;
    const auto far = [&](int i) { return std::abs(players_[i].cell - kGrid.last) * 16 + players_[i].pace; };
    for (int i = 0; i < kPlayers; i++)
      if (!players_[i].dead && (kept < 0 || far(i) < far(kept)))
        kept = i;
    for (int i = 0; i < kPlayers; i++)
      if (!players_[i].dead && i != kept)
        lose_heart_(players_[i], true);
  }
  if (!over_ && at_ > kStart && alive_() == 1) {
    bool fresh = false;  // the last death: the bombs still laid may blow meanwhile
    for (const Player &p : players_)
      fresh |= p.dead && at_ - p.dead < 12;
    if (!fresh || !bomb_count_ || at_ >= kStop - 1) {
      over_ = at_;
      for (int i = 0; i < kPlayers; i++)
        if (!players_[i].dead)
          winner_ = i;
      bomb_count_ = 0;
      std::fill(laid_, laid_ + kCells, uint8_t(0));
    }
  }
  if (at_ > kStart && !over_) {
    bool playing[kPlayers];
    for (int i = 0; i < kPlayers; i++)
      playing[i] = !players_[i].dead;
    for (int i = 0; i < kPlayers; i++)
      if (playing[i])
        walk_(i);
  }
  const int now = at_;
  spark_count_ = int(std::remove_if(sparks_, sparks_ + spark_count_, [now](const Spark &s) { return now - s.at >= 14; }) -
                     sparks_);
  at_++;
}

// ======================= the drawing =======================

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kMazeX = 4, kMazeY = 4, kMazeRight = kMazeX + Round::kColumns * 8, kMazeBottom = kMazeY + Round::kRows * 8;
constexpr Rgb kBlack(0, 0, 0), kWhite(255, 255, 255), kNight(10, 8, 26);

int left_of(int cell) { return kMazeX + kGrid.column[cell] * 8; }
int top_of(int cell) { return kMazeY + kGrid.row[cell] * 8; }

// ---- the colours of the letters ----

constexpr Inks kPlain = make_inks(kInks);
constexpr Inks kSuitInks[Round::kPlayers] = {change_inks(kPlain, kSuits[0]), change_inks(kPlain, kSuits[1]),
                                             change_inks(kPlain, kSuits[2]), change_inks(kPlain, kSuits[3])};
constexpr Inks kArenaInks[] = {change_inks(kPlain, kArenas[0]), change_inks(kPlain, kArenas[1]),
                               change_inks(kPlain, kArenas[2]), change_inks(kPlain, kArenas[3])};
constexpr int kArenaCount = sizeof(kArenas) / sizeof(kArenas[0]);
static_assert(sizeof(kArenaInks) / sizeof(kArenaInks[0]) == kArenaCount, "the inks of every arena");

constexpr uint8_t between(int a, int b, int k) { return uint8_t(a + (b - a) * k / 256); }
constexpr Rgb between(Rgb a, Rgb b, int k) { return Rgb(between(a.r, b.r, k), between(a.g, b.g, k), between(a.b, b.b, k)); }
constexpr Inks make_hot(Inks inks) {
  for (Rgb &c : inks.of)
    c = between(c, kHot, 154);
  return inks;
}
constexpr Inks kHotInks = make_hot(kPlain);  // a bomb about to blow

// ---- the drawings ----

constexpr Drawing kCheerBody = drawing(kCheer), kHeartBody = drawing(kHeart);
constexpr Drawing kBombBody[2] = {drawing(kBombSmall), drawing(kBombLarge)};
constexpr Drawing kWallBody = drawing(kWall), kCrateBody = drawing(kCrate);
constexpr Drawing kFloorBody[2] = {drawing(kFloorBare), drawing(kFloorGrit)};
constexpr Drawing kItemBody[3] = {drawing(kFlameItem), drawing(kBombItem), drawing(kBootsItem)};

// The tiles of an arena. A floor: its tone, its grit (floor_), then in the shadow of a block above it.
constexpr int kOddTone = 1, kGritty = 2, kShaded = 4, kWallTile = 8, kCrateTile = 9;
constexpr int kItemTiles = 10;  // two for each thing to pick up: plain, shining

// A drawing with its top left corner at (x, y), seen in a mirror or not; tint(letter) gives its colours.
template<typename Tint> void show(Pen &pen, const Drawing &body, int x, int y, bool mirrored, const Tint &tint) {
  for (int j = 0; j < body.h; j++)
    for (int i = 0; i < body.w; i++) {
      const char key = body.rows[j][mirrored ? body.w - 1 - i : i];
      if (key == '.')
        continue;
      if (uint8_t *q = pen.at(x + i, y + j))
        Pen::write(q, tint(uint8_t(key)));
    }
}
void show(Pen &pen, const Drawing &body, int x, int y, const Inks &inks, bool mirrored = false) {
  show(pen, body, x, y, mirrored, [&](uint8_t key) { return inks.of[key]; });
}

// How far each pixel of a cell is from the heart of its flames, in 256ths of a pixel: a table for each Blaze, the ends
// of the arms one after the other. An end gets thinner towards its tip.
struct Flames {
  uint16_t far[7][64];
};
constexpr Flames make_flames() {
  Flames flames{};
  for (int blaze = 0; blaze < 7; blaze++)
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 8; x++) {
        const int across = (x * 2 > 7 ? x * 2 - 7 : 7 - x * 2) * 128, down = (y * 2 > 7 ? y * 2 - 7 : 7 - y * 2) * 128;
        const int way = blaze - int(Blaze::END);
        int far = blaze == int(Blaze::CROSS) ? (across < down ? across : down)
                  : blaze == int(Blaze::ROW) || way == Round::RIGHT || way == Round::LEFT ? down
                                                                                          : across;
        if (way >= 0) {
          const int along = (way == Round::RIGHT ? x : way == Round::DOWN ? y : way == Round::LEFT ? 7 - x : 7 - y) * 256;
          if (along > 922)
            far += (along - 922) * 230 / 256;
        }
        flames.far[blaze][y * 8 + x] = uint16_t(far);
      }
  return flames;
}
constexpr Flames kShapes = make_flames();

// Half the width of the flames in pixels, by their age in steps: they burst out, then die down.
float half_width(int age) {
  return 4 * (age < 3 ? 0.6f + float(age) * 0.15f : 1.05f * std::sqrt(float(Round::kFlame - age) / float(Round::kFlame - 2)));
}

float rise(float t) { return fx::smoothstep(std::clamp(t, 0.0f, 1.0f)); }

constexpr int kDark = Round::kStart + 10;  // the style dark: the light goes from then on

}  // namespace

BombersEffect::BombersEffect(const Params &params)
    : dark_(param_text(params, "style", "classic") == "dark"),
      stay_(place_of(params, "arena", {"garden", "ice", "factory", "beach"})), pace_(params) {}

void BombersEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  begun_ = false;
  if (!dark_)
    return;
  light_.assign(size_t(kNodeColumns) * kNodeRows * 3, 0);
  fire_.assign(size_t(kNodeColumns) * kNodeRows, 0);
  glow_.assign(size_t(kGlowWidth) * kGlowWidth, 0);
  for (int y = -kGlowRadius; y <= kGlowRadius; y++)
    for (int x = -kGlowRadius; x <= kGlowRadius; x++) {
      const int left = std::max(0, kGlowRadius * kGlowRadius - x * x - y * y);
      glow_[size_t((y + kGlowRadius) * kGlowWidth + x + kGlowRadius)] =
          uint8_t(left * left * 255 / (kGlowRadius * kGlowRadius * kGlowRadius * kGlowRadius));
    }
}

void BombersEffect::begin_(uint32_t number) {
  begun_ = true;
  round_.begin(seed_, number);
  arena_ = stay_ != kTour ? stay_ : int((number + hash32(seed_, 5) % kArenaCount) % kArenaCount);
  for (int c = 0; c < kCells; c++) {
    const int x = kGrid.column[c], y = kGrid.row[c];
    floor_[c] = uint8_t(((x + y) & 1 ? kOddTone : 0) | (grain_of(x + 40, y + int(number)) % 5 == 0 ? kGritty : 0));
  }
  paint_tiles_();
}

void BombersEffect::paint_tiles_() {
  const Inks &inks = kArenaInks[arena_];
  // tint(colour, row)
  const auto paint = [this](int tile, const Drawing &body, const auto &tint) {
    for (int i = 0; i < kCell * kCell; i++)
      Pen::write(tiles_[tile] + i * 3, tint(uint8_t(body.rows[i >> 3][i & 7]), i >> 3));
  };
  for (int tile = 0; tile < kWallTile; tile++)
    paint(tile, kFloorBody[tile & kGritty ? 1 : 0], [&](uint8_t key, int row) {
      const Rgb c = inks.of[key == 'f' && (tile & kOddTone) ? 'F' : key];
      return (tile & kShaded) && row < 2 ? between(c, kBlack, 82) : c;
    });
  const auto plain = [&](uint8_t key, int) { return inks.of[key]; };
  paint(kWallTile, kWallBody, plain);
  paint(kCrateTile, kCrateBody, plain);
  for (int i = 0; i < 3; i++) {
    paint(kItemTiles + i * 2, kItemBody[i], plain);
    paint(kItemTiles + i * 2 + 1, kItemBody[i], [&](uint8_t key, int) { return between(inks.of[key], kWhite, 90); });
  }
}

void BombersEffect::draw_maze_(Pen &pen) const {
  const Inks &inks = kArenaInks[arena_];
  const int at = round_.at();
  const Rgb edge = inks.of['e'], shade = pen::scaled(edge, 0.55f), shine = pen::scaled(edge, 1.4f);
  pen.rect(0, 0, kWidth, kMazeY - 1, edge);
  pen.rect(0, kMazeY - 1, kWidth, 1, shade);
  pen.rect(0, kMazeBottom, kWidth, 1, shine);
  pen.rect(0, kMazeBottom + 1, kWidth, kHeight - kMazeBottom - 1, edge);
  pen.rect(0, kMazeY, kMazeX - 1, kMazeBottom - kMazeY, edge);
  pen.rect(kMazeRight + 1, kMazeY, kWidth - kMazeRight - 1, kMazeBottom - kMazeY, edge);
  pen.rect(kMazeX - 1, kMazeY, 1, kMazeBottom - kMazeY + 1, shade);
  pen.rect(kMazeRight, kMazeY - 1, 1, kMazeBottom - kMazeY + 1, shine);
  // The time left before the blocks fall
  const float left = std::max(0.0f, 1 - float(at) / Round::kFall);
  pen.rect(kMazeX, 1, pen::round(float(kMazeRight - kMazeX) * left), 1,
           left < 0.25f && at % 10 < 5 ? Rgb(255, 80, 60) : Rgb(255, 236, 150));

  const bool shining = at % 24 < 5;
  for (int c = 0; c < kCells; c++) {
    int tile;
    if (round_.block(c) == Block::WALL) {
      tile = kWallTile;
    } else if (round_.block(c) == Block::CRATE) {
      tile = kCrateTile;
    } else if (round_.item(c) != Item::NONE) {
      tile = kItemTiles + (int(round_.item(c)) - 1) * 2 + shining;
    } else {
      const int above = kGrid.next[c][Round::UP];
      tile = floor_[c] | (above != kNone && round_.block(above) != Block::NONE ? kShaded : 0);
    }
    const uint8_t *from = tiles_[tile];
    uint8_t *to = pen.at(left_of(c), top_of(c));
    for (int y = 0; y < kCell; y++, from += kCell * 3, to += kWidth * 3)
      for (int b = 0; b < kCell * 3; b += 4)
        fx::store4(to + b, fx::load4(from + b));
  }
  // The crates that have just been broken go to pieces
  const Rgb ember = between(inks.of['5'], kFlames[2], 154);
  for (int c = 0; c < kCells; c++) {
    const int age = round_.broken(c);
    if (age >= 12)
      continue;
    const uint32_t gone = uint32_t(age) * (1u << 24) / 12;
    uint8_t *q = pen.at(left_of(c), top_of(c));
    for (int y = 0; y < kCell; y++, q += (kWidth - kCell) * 3)
      for (int x = 0; x < kCell; x++, q += 3)
        if (grain_of(x + c * 9, y) >> 8 > gone)
          Pen::write(q, ember);
  }
}

void BombersEffect::draw_bombs_(Pen &pen) const {
  const int at = round_.at();
  for (int i = 0; i < round_.bomb_count(); i++) {
    const Round::Bomb &bomb = round_.bomb(i);
    const Drawing &body = kBombBody[(at - bomb.born) % 16 < 8 ? 0 : 1];
    const int x = left_of(bomb.cell) + (kCell - body.w) / 2, y = top_of(bomb.cell) + kCell - body.h;
    pen.veil(left_of(bomb.cell) + 1, top_of(bomb.cell) + 6, 6, 2, kBlack, 90);
    show(pen, body, x, y, bomb.until - at < 14 && (at & 2) ? kHotInks : kPlain);
    pen.glow(float(x + kFuseColumn) + 0.5f, float(y), 2.6f, kFuse, at & 1 ? 1.0f : 0.6f);
  }
}

// A cross of fire for each blast, that flickers and gets thinner as it dies.
void BombersEffect::draw_flames_(Pen &pen) const {
  const int at = round_.at();
  int flicker[Round::kColumns * 8 + Round::kRows * 8];  // per diagonal of the maze, up to half a pixel
  bool lit = false;
  for (int c = 0; c < kCells; c++) {
    const int left = round_.burning(c);
    if (left <= 0)
      continue;
    if (!lit) {
      lit = true;
      for (int i = 0; i < int(sizeof(flicker) / sizeof(flicker[0])); i++)
        flicker[i] = int(fx::isin((i + kMazeX + kMazeY) * 21 + at * 31) * 128);
    }
    const int age = Round::kFlame - left;
    const int thin = int(1024 / (half_width(age) + 0.01f));  // from 256ths of a pixel to 1024ths of the width, >> 8
    const int older = age * 115343;                          // the colours get darker: 0.11 of one per step, << 20
    const uint16_t *far = kShapes.far[round_.blaze(c)];
    uint8_t *q = pen.at(left_of(c), top_of(c));
    const int *wave = flicker + kGrid.column[c] * 8 + kGrid.row[c] * 8;
    for (int y = 0; y < kCell; y++, q += (kWidth - kCell) * 3, wave++)
      for (int x = 0; x < kCell; x++, q += 3) {
        const int part = (*far++ + wave[x]) * thin >> 8;
        if (part < 1024)
          Pen::write(q, kFlames[std::clamp((part * 3482 + older) >> 20, 0, 4)]);
      }
  }
}

void BombersEffect::draw_player_(Pen &pen, int index) const {
  const Round::Player &p = round_.player(index);
  const int at = round_.at();
  const Inks &inks = kSuitInks[round_.suit(index)];
  const Rgb light = inks.of['C'];
  const Round::Point place = Round::place(p);
  const float left = float(kMazeX) + place.x * 8, top = float(kMazeY) + place.y * 8;  // of his cell
  // A body stands on the last row but one of its cell, in its middle
  const auto put = [&](const Drawing &body, float up, bool mirrored, const auto &tint) {
    show(pen, body, pen::round(left + float(kCell - body.w) * 0.5f), pen::round(top + float(kCell - 1 - body.h) - up),
         mirrored, tint);
  };
  const auto suit = [&](uint8_t key) { return inks.of[key]; };
  if (!p.dead) {
    if (round_.over() && round_.winner() == index) {
      put(kCheerBody, std::fabs(fx::isin(at * 9)) * 4, false, suit);
    } else if (at >= p.safe || (at & 2)) {
      const Drawing *walk = p.way == Round::DOWN ? kFront : p.way == Round::UP ? kBack : kSide;
      put(walk[p.left > 0 ? 1 + (at >> 2 & 1) : 0], 0, p.way == Round::LEFT, suit);
    }
    if (at - p.hurt < 24)
      show(pen, kHeartBody, pen::round(left + 1.5f), pen::round(top - 9 - float(at - p.hurt) * 0.2f), kPlain);
    return;
  }
  const int k = at - p.dead;
  if (k >= 26)
    return;
  if (p.flat) {
    pen.rect(pen::round(left - 0.5f), pen::round(top + 5), 9, 2, light);
  } else {  // white, then he fades away colour by colour as he rises
    const Rgb ground = kArenaInks[arena_].of['f'];
    put(kFront[0], float(k) * 0.9f, k & 2, [&](uint8_t key) {
      const Rgb c = inks.of[key];
      return k < 8 ? kWhite : (grain_of(c.r + k, c.g) >> 8) < uint32_t(k) * (1u << 24) / 26 ? ground : c;
    });
  }
  pen.ring(left + 3.5f, top + 1 - float(k) * 0.5f, float(k) * 0.7f, 1.6f, light, 1 - float(k) / 26);
}

// The players, the lowest on the display last.
void BombersEffect::draw_players_(Pen &pen) const {
  int order[Round::kPlayers];
  float rows[Round::kPlayers];
  for (int i = 0; i < Round::kPlayers; i++) {
    const float row = Round::place(round_.player(i)).y;
    int k = i;
    for (; k > 0 && rows[k - 1] > row; k--) {
      rows[k] = rows[k - 1];
      order[k] = order[k - 1];
    }
    rows[k] = row;
    order[k] = i;
  }
  for (const int i : order)
    draw_player_(pen, i);
}

// The blocks about to land, over their shadow.
void BombersEffect::draw_blocks_(Pen &pen) const {
  if (round_.at() <= Round::kFall - 20)
    return;
  for (int c = 0; c < kCells; c++) {
    const int left = round_.falling(c);
    if (left <= 0 || left >= 14)
      continue;
    pen.veil(left_of(c), top_of(c), kCell, kCell, kBlack, 128 - left * 8);
    show(pen, kWallBody, left_of(c), pen::round(float(top_of(c)) - float(left * left) * 0.35f), kArenaInks[arena_]);
  }
}

// The blasts shake the display from side to side.
void BombersEffect::shake_rows_(Pen &pen) const {
  const int by = pen::round(fx::isin(round_.at() * 90) * round_.shake() * 0.45f);
  if (!by)
    return;
  const int kept = (kWidth - std::abs(by)) * 3;
  for (int y = 0; y < kHeight; y++) {
    uint8_t *row = pen.row(y);
    if (by > 0) {
      std::memmove(row, row + by * 3, size_t(kept));
      for (int x = kWidth - by; x < kWidth; x++)
        std::copy(row + kept - 3, row + kept, row + x * 3);
    } else {
      std::memmove(row - by * 3, row, size_t(kept));
      for (int x = 0; x < -by; x++)
        std::copy(row - by * 3, row - by * 3 + 3, row + x * 3);
    }
  }
}

// The end of a round: the winner, large, and confetti.
void BombersEffect::draw_winner_(Pen &pen) const {
  constexpr int kIn = 26, kOpen = 16, kScale = 3;
  const int since = round_.at() - round_.over();
  if (!round_.over() || since < kIn)
    return;
  const int half = pen::round(36 * rise(float(since - kIn) / kOpen));
  pen.veil(0, kHeight / 2 - half, kWidth, half * 2, kNight, 210);
  if (since < kIn + kOpen)
    return;
  const int t = since - kIn - kOpen;
  for (int i = 0; i < 70; i++) {
    const uint32_t draw = hash32(round_.number() + 5, uint32_t(i), 3);
    const float fallen = float(t) * (0.7f + float((draw >> 9) % 60) / 90) + float((draw >> 16) % 80);
    pen.rect(pen::round(float(draw % kWidth) + fx::isin(since * 6 + i * 30) * 3), pen::round(fx::wrapf(fallen, 80) - 10),
             1 + (i & 1), 1, kConfetti[i & 7]);
  }
  const Inks &inks = kSuitInks[round_.suit(round_.winner())];
  constexpr const char *kText = "WINNER";
  const int wide = Pen::text_width(kText, kScale), x = (kWidth - wide - 13 - kCheerBody.w * kScale) / 2;
  pen.text(kText, x + 1, 26, kBlack, kScale);
  pen.text(kText, x, 25, inks.of['C'], kScale);
  const int jump = pen::round(std::fabs(fx::isin(since * 8)) * 7);
  for (int j = 0; j < kCheerBody.h; j++)
    for (int i = 0; i < kCheerBody.w; i++)
      if (const char key = kCheerBody.rows[j][i]; key != '.')
        pen.rect(x + wide + 12 + i * kScale, 16 - jump + j * kScale, kScale, kScale, inks.of[uint8_t(key)]);
}

void BombersEffect::draw_ready_(Pen &pen) const {
  const int at = round_.at();
  if (at <= 22 || at >= Round::kStart + 14)
    return;
  const bool go = at >= Round::kStart;
  const char *text = go ? "GO!" : "READY";
  pen.veil(0, 21, kWidth, 21, kNight, 179);
  pen.text(text, (kWidth - Pen::text_width(text, 3)) / 2, 24, go ? Rgb(120, 255, 140) : Rgb(255, 236, 150), 3);
}

// Between two rounds, squares that close, then open.
void BombersEffect::draw_curtain_(Pen &pen) const {
  constexpr int kLong = 22;
  const int at = round_.at();
  const float shut = float(at < kLong ? kLong - at : at - Round::kSlot + kLong) / kLong;
  if (shut <= 0)
    return;
  for (int y = 0; y < kHeight / 8; y++)
    for (int x = 0; x < kWidth / 8; x++) {
      const float half = std::clamp(shut * 2.4f - float(x + y) * (1.4f / 31), 0.0f, 1.0f) * 4.2f;
      pen.rect(pen::round(float(x * 8 + 4) - half), pen::round(float(y * 8 + 4) - half), pen::round(half * 2),
               pen::round(half * 2), Rgb(6, 6, 14));
    }
}

// ---- the style dark ----

// A lamp at (cx, cy) that lights r pixels around; k: 256 for the whole of its colour at its middle.
void BombersEffect::lamp_(float cx, float cy, float r, Rgb c, int k) {
  const int x16 = pen::round(cx * 8), y16 = pen::round(cy * 8), reach = int(r * r * 64);  // in 16ths of a node
  const uint32_t inverse = (1u << 31) / uint32_t(reach);
  const int red = c.r * k / 255, green = c.g * k / 255, blue = c.b * k / 255;
  const int bottom = std::min(kNodeRows - 1, pen::floor((cy + r) * 0.5f));
  for (int y = std::max(0, pen::ceil((cy - r) * 0.5f)); y <= bottom; y++) {
    const int dy = y * 16 - y16, square = reach - dy * dy;
    if (square <= 0)
      continue;
    const int half = int(std::sqrt(float(square)));
    const int left = std::max(0, (x16 - half + 15) >> 4), right = std::min(kNodeColumns - 1, (x16 + half) >> 4);
    int dx = left * 16 - x16, q = dx * dx + dy * dy;
    uint16_t *p = &light_[size_t(y * kNodeColumns + left) * 3];
    for (int x = left; x <= right; x++, p += 3) {
      const int near = 1024 - int(uint32_t(q) * inverse >> 21), part = near * near >> 12;
      p[0] = uint16_t(p[0] + (red * part >> 8));
      p[1] = uint16_t(p[1] + (green * part >> 8));
      p[2] = uint16_t(p[2] + (blue * part >> 8));
      q += 32 * dx + 256;
      dx += 16;
    }
  }
}

// The light of the scene: what is left of the day, the lamps, the fuses, what the crates hid, then the flames.
void BombersEffect::light_up_() {
  const int at = round_.at();
  const float day = std::max(1 - rise(float(at - kDark) / 20) * 0.94f,
                             round_.over() ? rise(float(at - round_.over()) / 20) : 0.0f);
  const uint16_t red = uint16_t(float(kDaylight.r) * day), green = uint16_t(float(kDaylight.g) * day),
                 blue = uint16_t(float(kDaylight.b) * day);
  for (uint16_t *p = light_.data(), *end = p + light_.size(); p < end; p += 3) {
    p[0] = red;
    p[1] = green;
    p[2] = blue;
  }
  for (int i = 0; i < Round::kPlayers; i++) {  // around him, and in front of him
    const Round::Player &p = round_.player(i);
    if (p.dead)
      continue;
    constexpr int kAheadX[4] = {15, 0, -15, 0}, kAheadY[4] = {0, 11, 0, -11};
    const Round::Point place = Round::place(p);
    const float x = float(kMazeX + 4) + place.x * 8, y = float(kMazeY + 2) + place.y * 8;
    const Rgb c = between(kSuitInks[round_.suit(i)].of['C'], kWhite, kLampWhite);
    lamp_(x, y, 17, c, 192);
    lamp_(x + float(kAheadX[p.way]), y + float(kAheadY[p.way]), 17, c, 192);
  }
  for (int i = 0; i < round_.bomb_count(); i++) {
    const int c = round_.bomb(i).cell;
    lamp_(float(left_of(c) + 4), float(top_of(c) + 3), float(11 + (at * 7 + kGrid.column[c]) % 3), kFuseLight, 205);
  }
  const int glint = int(256 * (0.6f + 0.2f * fx::isin(at * 6)));
  bool lit = false;
  for (int c = 0; c < kCells; c++) {
    if (round_.item(c) != Item::NONE && round_.block(c) == Block::NONE)
      lamp_(float(left_of(c) + 4), float(top_of(c) + 4), 8, kItemLight, glint);
    const int left = round_.burning(c);
    if (left <= 0 || ((kGrid.column[c] + kGrid.row[c]) & 1))
      continue;
    if (!lit)
      std::fill(fire_.begin(), fire_.end(), uint16_t(0));
    lit = true;
    // One cell out of two is enough. They all stand on a node: the same light, moved
    const int k = 154 * left / Round::kFlame, cx = (left_of(c) + 4) / 2, cy = (top_of(c) + 4) / 2;
    const int first = std::max(0, cx - kGlowRadius), last = std::min(kNodeColumns - 1, cx + kGlowRadius);
    for (int y = std::max(0, cy - kGlowRadius); y <= std::min(kNodeRows - 1, cy + kGlowRadius); y++) {
      const uint8_t *glow = &glow_[size_t((y - cy + kGlowRadius) * kGlowWidth + first - cx + kGlowRadius)];
      uint16_t *p = &fire_[size_t(y * kNodeColumns + first)];
      for (int x = first; x <= last; x++, p++, glow++)
        *p = uint16_t(*p + (*glow * k >> 8));
    }
  }
  if (!lit)
    return;
  const uint16_t *fire = fire_.data();
  for (uint16_t *p = light_.data(), *end = p + light_.size(); p < end; p += 3, fire++)
    if (const int k = *fire) {
      p[0] = uint16_t(p[0] + (k * kFlameLight.r >> 8));
      p[1] = uint16_t(p[1] + (k * kFlameLight.g >> 8));
      p[2] = uint16_t(p[2] + (k * kFlameLight.b >> 8));
    }
}

// The picture in that light: even between the nodes, a quarter more than the plain colours at most.
void BombersEffect::shine_(Pen &pen) const {
  constexpr int kMost = 320;
  int line[kNodeColumns * 3];
  uint8_t *q = pen.row(0);
  for (int y = 0; y < kHeight; y++) {
    const uint16_t *above = &light_[size_t(y / 2 * kNodeColumns) * 3], *below = above + (y & 1 ? kNodeColumns * 3 : 0);
    for (int i = 0; i < kNodeColumns * 3; i++)
      line[i] = std::min(kMost, (above[i] + below[i]) >> 1);
    const int *p = line;
    for (int x = 0; x < kWidth; x += 2, q += 6, p += 3) {
      q[0] = uint8_t(std::min(255, (q[0] * p[0] + 128) >> 8));
      q[1] = uint8_t(std::min(255, (q[1] * p[1] + 128) >> 8));
      q[2] = uint8_t(std::min(255, (q[2] * p[2] + 128) >> 8));
      q[3] = uint8_t(std::min(255, (q[3] * (p[0] + p[3]) + 256) >> 9));
      q[4] = uint8_t(std::min(255, (q[4] * (p[1] + p[4]) + 256) >> 9));
      q[5] = uint8_t(std::min(255, (q[5] * (p[2] + p[5]) + 256) >> 9));
    }
  }
}

void BombersEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) / kStepMs;
  const uint32_t number = uint32_t(step / Round::kSlot);
  const int at = int(step % Round::kSlot) + 1;
  if (!begun_ || number != round_.number() || at < round_.at())
    begin_(number);
  while (round_.at() < at)  // one step, or the round so far for a mirror that joins
    round_.step();
  Pen pen(canvas.data());
  draw_maze_(pen);
  draw_bombs_(pen);
  draw_flames_(pen);
  draw_players_(pen);
  draw_blocks_(pen);
  for (int i = 0; i < round_.spark_count(); i++) {  // something picked up
    const Round::Spark &spark = round_.spark(i);
    const float age = float(at - spark.at);
    pen.ring(float(left_of(spark.cell) + 4), float(top_of(spark.cell) + 4), 2 + age * 0.8f, 1.6f, Rgb(255, 255, 200),
             1 - age / 14);
  }
  if (dark_) {
    light_up_();
    shine_(pen);
  }
  shake_rows_(pen);
  draw_winner_(pen);
  draw_ready_(pen);
  draw_curtain_(pen);
}

void register_bombers(Registry &registry) { registry.effects().add<BombersEffect>("bombers"); }

}  // namespace megazillo
