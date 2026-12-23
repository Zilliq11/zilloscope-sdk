#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "plumber.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "cycles.h"
#include "plumber_art.h"
// A hero of this machine's own, out of git, takes the place of the repository's.
#if __has_include("plumber_hero.local.h")
#include "plumber_hero.local.h"
#else
#include "plumber_hero.h"
#endif

namespace megazillo {

using namespace zilloscope;
using Level = PlumberLevel;
using Move = Level::Move;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr int kTile = Level::kTile;
constexpr float kT = kTile;
constexpr int kGround = 56;           // the ground's row, the camera down
constexpr float kSpeed = 80;          // the hero's, in pixels per second
constexpr float kBlocks = 2.5f * kT;  // the bottom of the blocks
constexpr float kLast = 33;           // no new adventure after this time of the level

}  // namespace

// ======================= a level, planned =======================

int Level::hero_height(bool grown) const {
  const PlumberHero &hero = grown ? kTallHero : kSmallHero;
  return kPlumberFist ? hero.jump.h : hero.stand.h;
}

void Level::add_(Move move, float seconds, float dx, float y1) {
  segments.push_back({move, t_, t_ + seconds, x_, x_ + dx, y_, y1});
  t_ += seconds;
  x_ += dx;
  y_ = y1;
}

float Level::fall_(float height) const { return std::sqrt(2 * std::max(0.0f, height) / kGravity); }

void Level::run_(float dx) {
  if (dx > 0.01f)
    add_(Move::RUN, dx / speed_, dx, y_);
}

void Level::up_(float apex) {
  const float s = fall_(apex - y_);
  add_(Move::UP, s, s * speed_, apex);
}

void Level::down_(float to) {
  const float s = fall_(y_ - to);
  add_(Move::DOWN, s, s * speed_, to);
}

void Level::jump_(float apex, float to) {
  up_(apex);
  down_(to);
}

void Level::jump_to_(float x, float apex, float to) {
  run_to_(x - speed_ * (fall_(apex - y_) + fall_(apex - to)));
  jump_(apex, to);
}

void Level::free_(float tiles) { run_to_(std::max(clear_x_, x_ + tiles * kT)); }

void Level::coin_(float x, float y, float t) {
  coins.push_back({x, y, t});
  events.push_back(t);
}

void Level::foe_(Kind kind, End end, float x, float y) {
  const float speed = speed_ * (kind == Kind::BULLET ? 0.9f : 0.3f);
  foes.push_back({kind, end, x, y, t_, speed, 0, 0, 0});
  if (kind != Kind::BULLET)
    clear_x_ = std::max(clear_x_, x_ + speed * 2.4f + kT);
}

Level::Place Level::at(float t) const {
  size_t lo = 0, hi = segments.size() - 1;
  while (lo < hi) {
    const size_t middle = (lo + hi + 1) / 2;
    if (segments[middle].t0 <= t)
      lo = middle;
    else
      hi = middle - 1;
  }
  const Segment &s = segments[lo];
  const float u = s.t1 > s.t0 ? std::clamp((t - s.t0) / (s.t1 - s.t0), 0.0f, 1.0f) : 1.0f;
  float k = u;
  if (s.move == Move::UP)
    k = 1 - (1 - u) * (1 - u);
  else if (s.move == Move::DOWN)
    k = u * u;
  return {s.move, s.x0 + (s.x1 - s.x0) * u, s.y0 + (s.y1 - s.y0) * k};
}

// He bounces from one walker to the next.
void Level::stomps_(int n) {
  const float top = float(kWalkers[0].h - 2);
  free_();
  up_(2.2f * kT);
  for (int i = 0; i < n; i++) {
    down_(top);
    foe_(Kind::WALKER, End::SQUASHED, x_);
    up_(top + 1.3f * kT);
  }
  down_(0);
}

void Level::bullet_() {
  const float low = kT * 0.6f;
  free_();
  up_(2.2f * kT);
  down_(low + float(kBullet.h - 2));
  foe_(Kind::BULLET, End::FLIPPED, x_, low);
  up_(y_ + kT);
  down_(0);
}

// A row of blocks: he hits the question marks, and once tall breaks some of the others.
void Level::row_() {
  static constexpr const char *kRows[5] = {"b?bb?b", "?bb?", "b?b", "??b?", "b?bbb?b"};
  free_();
  const char *row = kRows[rng_.below(5)];
  const float rise = fall_(kBlocks - float(hero_height(tall(t_)))) * speed_, x0 = x_ + rise + 1.6f * kT;
  const size_t first = blocks.size();
  for (int i = 0; row[i]; i++)
    blocks.push_back({x0 + float(i * kTile), kBlocks, row[i] == '?', false, false, kNever});
  for (size_t i = first; i < blocks.size(); i++) {
    Block &b = blocks[i];
    const bool breaks = !b.question && t_ > tall_at && rng_.below(2) == 0;
    if ((!b.question && !breaks) || b.x - rise < x_)
      continue;
    run_to_(b.x - rise);
    up_(kBlocks - float(hero_height(tall(t_))));
    b.hit = t_;
    b.breaks = breaks;
    if (breaks)
      debris.push_back({b.x, kBlocks + kT / 2, t_});
    else
      events.push_back(t_);
    down_(0);
  }
  run_to_(blocks.back().x + kT);
}

// Up on a row of bricks, coins on it.
void Level::roof_() {
  const float top = 3 * kT;
  const int n = 6 + int(rng_.below(3));
  free_();
  const float x0 = x_ + speed_ * (fall_(top + 5) + fall_(5)) + 2;
  for (int i = 0; i < n; i++)
    blocks.push_back({x0 + float(i * kTile), top - kT, false, false, false, kNever});
  jump_to_(x0 + 2, top + 5, top);
  for (int i = 1; i < n; i++) {
    const float x = x0 + float(i * kTile);
    coin_(x, top + 3, t_ + (x - x_) / speed_);
  }
  run_to_(x0 + (float(n) - 0.4f) * kT);
  down_(0);
}

// A mushroom or a star comes out of a block, slides off it, falls, and reaches him as it lands.
void Level::gift_(bool star) {
  const float bottom = std::min(2.5f, 2 + (kPlumberFist && tall(t_) ? 0.3f : 0.0f)) * kT;
  const float apex = bottom - float(hero_height(tall(t_))), rise = fall_(apex) * speed_;
  free_();
  const float x = x_ + rise + kT;
  run_to_(x - rise);
  up_(apex);
  const float hit = t_;
  blocks.push_back({x, bottom, true, true, false, hit});
  down_(0);
  run_(kT * 1.1f);
  const float born = hit + 0.55f, way = x_ - 3 - x;
  const float taken = born + fall_(bottom + kT) / (1 - 0.8f * kT / way);
  items.push_back({star, x, bottom + kT, hit, born, taken, way / (taken - born)});
  wait_(taken - t_);
  if (!star) {
    tall_at = t_;
    wait_(0.6f);
    return;
  }
  star_from = t_;
  star_to = t_ + 7;
  speed_ = kSpeed * 1.35f;
  run_(2 * kT);
  const int n = 5 + int(rng_.below(3));
  for (int i = 0; i < n; i++) {  // he runs through everything
    run_((1.6f + float(rng_.below(12)) / 10) * kT);
    foe_(i % 3 == 2 ? Kind::TURTLE : Kind::WALKER, End::FLIPPED, x_ + kT * 0.7f);
  }
  star_to = t_ + 0.8f;
  run_(2 * kT);
  speed_ = kSpeed;
}

void Level::pit_() {
  free_();
  const float x0 = x_, t0 = t_;
  jump_(2.1f * kT, 0);
  pits.push_back({x0 + kT * 0.45f, x_ - kT * 0.55f});
  if (world == World::CASTLE) {
    embers.push_back({(x0 + x_) / 2, 0, t0 - 0.75f});
  } else {
    for (const float u : {0.28f, 0.5f, 0.72f}) {
      const float t = t0 + (t_ - t0) * u;
      const Place p = at(t);
      coin_(p.x, p.y + float(hero_height(tall(t_))) * 0.35f, t);
    }
  }
  run_(kT * 0.6f);
}

void Level::raft_() {
  constexpr float kApex = 1.6f * kT, kRide = 1.3f;
  free_();
  const float x0 = x_ + kT * 0.4f, speed = speed_ * 0.45f;
  jump_(kApex, 0);
  rafts.push_back({x_, t_, speed, kRide});
  add_(Move::RIDE, kRide, speed * kRide, 0);
  jump_(kApex, 0);
  pits.push_back({x0, x_ - kT * 0.6f});
  run_(kT * 0.6f);
}

void Level::pipe_over_(float x, float h) {
  const bool plant = rng_.below(3) > 0;
  jump_to_(x, h + kT, h);
  pipes.push_back({x, h, plant, t_});
  run_to_(x + kT + 3);
  down_(0);
}

void Level::pipes_(int n) {
  free_();
  for (int i = 0; i < n; i++) {
    const float h = kT * (1.1f + float(rng_.below(3)) * 0.2f);
    pipe_over_(x_ + speed_ * (fall_(h + kT) + fall_(kT)) + kT * 0.3f, h);
    run_(kT * 0.8f);
  }
}

// He jumps on a turtle, bounces back, then kicks its shell, which knocks down the walkers behind it up to a pipe.
void Level::shell_() {
  const float top = float(kTurtles[0].h - 3);
  free_();
  jump_(2.2f * kT, top);
  const size_t turtle = foes.size();
  const float x = x_, shell_speed = speed_ * 2.1f;
  foe_(Kind::TURTLE, End::SHELL, x);
  add_(Move::UP, fall_(kT * 0.7f), -kT * 0.9f, top + kT * 0.7f);
  add_(Move::DOWN, fall_(y_), -kT * 0.8f, 0);
  wait_(0.12f);
  run_(kT * 0.9f);
  const float kick = t_;
  const int n = 2 + int(rng_.below(2));
  float s = 0.28f;
  for (int i = 0; i < n; i++, s += 0.24f)
    foes.push_back({Kind::WALKER, End::FLIPPED, x + shell_speed * s + 6, 0, kick + s, speed_ * 0.3f, 0, 0, 0});
  s += 0.35f;
  foes[turtle].kick = kick;
  foes[turtle].shell_speed = shell_speed;
  foes[turtle].stop = kick + s;
  clear_x_ = 0;
  pipe_over_(x + shell_speed * s + 1.5f * kT, 1.3f * kT);
  run_(kT * 0.6f);
}

// Up a flight of stones, then over a hole.
void Level::stairs_(int steps) {
  free_();
  const float step = speed_ * (fall_(kT + 6) + fall_(6)), x = x_ + step, x0 = x - kT * 0.5f;
  for (int i = 0; i < steps; i++) {
    stones.push_back({x0 + float(i * 2 * kTile), float(i * kTile), (steps - i) * 2});
    const float y = float((i + 1) * kTile);
    jump_to_(std::max(x + float(i * 2 * kTile), x_ + step), y + 6, y);
  }
  const float right = x0 + float(steps * 2 * kTile);
  run_to_(right - 4);
  jump_(y_ + 6, 0);
  pits.push_back({right, x_ - kT * 0.6f});
  run_(kT * 0.6f);
}

void Level::bar_() {
  free_(2.6f);
  bars.push_back({x_, kBlocks, t_, rng_.below(2) ? 1 : -1});
  run_(2.6f * kT);
}

// The gate and its tape.
void Level::gate_() {
  constexpr float kApex = 1.7f * kT;
  goal.on = true;
  goal.x = x_ + 5 * kT;
  run_to_(goal.x - fall_(kApex) * speed_);
  up_(kApex);
  goal.t = t_;
  goal.y = kApex + float(hero_height(tall(t_))) * 0.4f;
  events.push_back(t_);
  down_(0);
  speed_ *= 0.6f;
  run_(3 * kT);
  wait_(0.3f);
  end_x = x_ + kWidth * 0.62f;
}

// The boss on his bridge: over him, then the axe.
void Level::castle_end_() {
  constexpr int kPlanks = 12;
  const float x0 = x_ + kT;
  bridge = {true, x0, 0, x0 + (kPlanks + 0.6f) * kT, kPlanks};
  pits.push_back({x0, x0 + kPlanks * kT});
  run_to_(x0 + kT);
  speed_ = kSpeed * 0.8f;
  run_to_(x0 + kPlanks * 0.6f * kT);
  boss = {true, x_, t_};
  speed_ = kSpeed;
  run_to_(bridge.axe - 5);
  bridge.cut = t_;
  run_(2 * kT);
  wait_(1.7f);
  end_x = x_ + 4 * kT;
}

void Level::plan(uint32_t effect_seed, uint32_t level, int stay) {
  index = level;
  seed = hash32(effect_seed, level, 7);
  rng_ = rng_of(effect_seed, level);
  world = World(stay != kTour ? stay : int(level % 4));
  segments.clear();
  pits.clear();
  blocks.clear();
  coins.clear();
  pipes.clear();
  foes.clear();
  items.clear();
  stones.clear();
  bars.clear();
  rafts.clear();
  embers.clear();
  debris.clear();
  events.clear();
  goal = {};
  bridge = {};
  boss = {};
  tall_at = star_from = star_to = kNever;
  x_ = 2.5f * kT;
  y_ = 0;
  t_ = kCard;
  clear_x_ = 0;
  speed_ = kSpeed;

  wait_(0.7f);
  run_(3 * kT);
  // The adventures of each world, a letter each, drawn from a bag that is filled again once empty.
  static constexpr const char *kAdventures[4] = {"rwpsote", "rpsowfe", "oftbwsr", "oifiotb"};
  char bag[8] = "";
  int left = 0;
  char last = 0;
  for (int n = 0; t_ < kLast; n++) {
    if (n == 1 || n == 4) {
      gift_(n == 4);
      continue;
    }
    if (!left)
      for (const char *a = kAdventures[int(world)]; *a; a++)
        bag[left++] = *a;
    int k = int(rng_.below(uint32_t(left)));
    if (bag[k] == last && left > 1)
      k = (k + 1) % left;
    last = bag[k];
    for (left--; k < left; k++)
      bag[k] = bag[k + 1];
    switch (last) {
      case 'r': row_(); break;
      case 'w': stomps_(1 + int(rng_.below(3))); break;
      case 'p': pipes_(1 + int(rng_.below(2))); break;
      case 's': shell_(); break;
      case 'o': pit_(); break;
      case 't': stairs_(3); break;
      case 'e': roof_(); break;
      case 'f': raft_(); break;
      case 'b': bullet_(); break;
      default: bar_(); break;  // 'i'
    }
  }
  free_(1);
  while (t_ < kLast + 2.6f) {  // coins on the way, until it is time
    run_(kT * 1.25f);
    coin_(x_, 2, t_);
  }
  if (world == World::CASTLE)
    castle_end_();
  else
    gate_();
  done = t_;
  add_(Move::WIN, 60, 0, 0);
}

// ======================= the drawing =======================

namespace {

constexpr Rgb kInk(26, 6, 10), kBlack(0, 0, 0), kWhite(250, 250, 250), kGold(255, 214, 48);

constexpr float kLight = 0.6f;                   // the scenery's, under the game's own
constexpr float kDim = 0.25f + kLight * 0.75f;

struct Theme {
  Rgb sky, soil, pebble, line, top, light, stone;
};
constexpr Theme kThemes[4] = {
    {Rgb(96, 176, 255), Rgb(206, 144, 72), Rgb(150, 88, 36), Rgb(40, 20, 8), Rgb(40, 200, 56), Rgb(150, 250, 110),
     Rgb(176, 160, 136)},
    {Rgb(20, 16, 62), Rgb(108, 92, 176), Rgb(70, 54, 128), Rgb(16, 8, 40), Rgb(150, 140, 220), Rgb(210, 204, 255),
     Rgb(120, 130, 160)},
    {Rgb(6, 26, 48), Rgb(150, 100, 56), Rgb(100, 60, 30), Rgb(20, 10, 8), Rgb(16, 130, 80), Rgb(90, 210, 120),
     Rgb(150, 130, 110)},
    {Rgb(22, 16, 30), Rgb(112, 112, 128), Rgb(76, 76, 92), Rgb(22, 20, 30), Rgb(150, 150, 166), Rgb(210, 210, 220),
     Rgb(136, 136, 150)}};

// The star's colours: the hero's red, dark red, blue and dark blue.
constexpr Rgb kStarSuits[3][4] = {
    {Rgb(40, 200, 60), Rgb(16, 120, 40), Rgb(250, 250, 250), Rgb(170, 170, 190)},
    {Rgb(255, 200, 40), Rgb(200, 120, 10), Rgb(230, 50, 40), Rgb(150, 20, 20)},
    {Rgb(250, 250, 250), Rgb(170, 170, 190), Rgb(230, 60, 200), Rgb(140, 20, 120)}};
constexpr char kSuitKeys[] = "rRuU";
// The hero's rim, a digit for what it surrounds ("rRuU" first: 1 to 4, darker of their own under the star), and the
// brown of his shoes.
constexpr PlumberColor kRims[] = {
    {'1', Rgb(120, 4, 30)}, {'2', Rgb(120, 4, 30)},  {'3', Rgb(18, 40, 100)}, {'4', Rgb(18, 40, 100)},
    {'5', Rgb(120, 56, 24)}, {'6', Rgb(120, 56, 24)}, {'7', Rgb(54, 22, 6)},   {'8', Rgb(54, 22, 6)},
    {'9', Rgb(96, 98, 120)}, {'0', Rgb(18, 40, 100)}, {'n', Rgb(150, 78, 26)}};

Rgb shade(Rgb c, float k) {
  return Rgb(uint8_t(std::min(255.0f, float(c.r) * k)), uint8_t(std::min(255.0f, float(c.g) * k)),
             uint8_t(std::min(255.0f, float(c.b) * k)));
}
Rgb dim(Rgb c, float k = 1) { return shade(c, kDim * k); }

int iround(float v) { return fx::round_js(v); }
int ifloor(float v) { return int(fx::floor(v)); }

void disc(Canvas &canvas, int cx, int cy, int r, Rgb c) {
  int dx = r;
  for (int dy = 0; dy <= r; dy++) {
    while (dx > 0 && 5 * (dx * dx + dy * dy) > 5 * r * r + 3 * r)
      dx--;
    canvas.fill_rect(cx - dx, cy - dy, 2 * dx + 1, 1, c);
    canvas.fill_rect(cx - dx, cy + dy, 2 * dx + 1, 1, c);
  }
}

// A drawing, its top left corner at (x, y); `bottom`: the first row it does not reach.
struct Turned {
  bool left_right{false}, upside_down{false};
};
void blit(Canvas &canvas, const PlumberPicture &p, const Rgb *palette, float fx_, float fy_, Turned turned = {},
          int bottom = kHeight) {
  const int x = iround(fx_), y = iround(fy_);
  const int i0 = std::max(0, -x), i1 = std::min(int(p.w), kWidth - x);
  const int j0 = std::max(0, -y), j1 = std::min(int(p.h), std::min(bottom, kHeight) - y);
  for (int j = j0; j < j1; j++) {
    const char *row = p.keys + (turned.upside_down ? p.h - 1 - j : j) * p.w;
    uint8_t *o = canvas.data() + ((y + j) * kWidth + x + i0) * 3;
    for (int i = i0; i < i1; i++, o += 3) {
      const char key = row[turned.left_right ? p.w - 1 - i : i];
      if (key == '.')
        continue;
      const Rgb c = palette[uint8_t(key)];
      o[0] = c.r;
      o[1] = c.g;
      o[2] = c.b;
    }
  }
}

// Letters of 3 x 5 cells, a digit (of three bits) per row.
struct Letter {
  char c;
  uint16_t rows;
};
constexpr Letter kLetters[] = {
    {'0', 075557}, {'1', 026227}, {'2', 071747}, {'3', 071317}, {'4', 055711}, {'5', 074717}, {'6', 074757},
    {'7', 071222}, {'8', 075757}, {'9', 075717}, {'-', 000700}, {'x', 005250}, {'W', 055575}, {'O', 075557},
    {'R', 065655}, {'L', 044447}, {'D', 065556}, {'C', 074447}, {'U', 055557}, {'S', 074717}, {'E', 074647},
    {'A', 075755}, {'!', 022202}};

// The first `count` characters of a text.
void text(Canvas &canvas, const char *str, int x, int y, Rgb color, int scale = 1, int count = 99) {
  for (; *str && count > 0; str++, count--, x += 4 * scale)
    for (const Letter &letter : kLetters)
      if (letter.c == *str)
        for (int cell = 0; cell < 15; cell++)
          if (letter.rows >> (14 - cell) & 1)
            canvas.fill_rect(x + cell % 3 * scale, y + cell / 3 * scale, scale, scale, color);
}

// Things repeated along a layer that scrolls at `rate` of the camera: draw(their number, their column).
template<typename Draw> void layer(float cam, float rate, int period, Draw draw) {
  const float off = cam * rate;
  const int last = ifloor((off + kWidth) / float(period)) + 1;
  for (int i = ifloor(off / float(period)) - 1; i <= last; i++)
    draw(i, iround(float(i * period) - off));
}

// A round hill, `squash` times as high as wide.
void hill(Canvas &canvas, int cx, int base, int r, float squash, Rgb c, const Rgb *light = nullptr) {
  for (int dx = std::max(-r, -cx); dx <= r && cx + dx < kWidth; dx++) {
    const int h = iround(std::sqrt(float(r * r - dx * dx)) * squash);
    canvas.fill_rect(cx + dx, base - h, 1, h, c);
    if (light)
      canvas.fill_rect(cx + dx, base - h, 1, dx < 0 ? 2 : 1, *light);
  }
}

// ---- the four sceneries, behind the game ----

struct View {
  float cam;
  int up;     // how far the camera has climbed
  float t;
  uint32_t seed;
  int rise(float rate) const { return iround(float(up) * rate); }
  int foot(float rate) const { return kGround + rise(rate); }  // of a layer
};

void day(Canvas &canvas, const View &v) {
  layer(v.cam, 0.15f, 64, [&](int i, int x) {
    const Rgb far(120, 200, 220), light = dim(far, 0.95f);
    hill(canvas, x, v.foot(0.15f), 24 + int(hash32(v.seed, uint32_t(i), 1) % 12), 1.1f, dim(far, 0.75f), &light);
  });
  layer(v.cam, 0.4f, 5 * kTile + 26, [&](int i, int x) {  // tall round hills with their stripes
    const Rgb line(30, 120, 70), light = dim(Rgb(190, 250, 190), 0.9f), stripe = dim(line, 0.95f);
    const uint32_t h = hash32(v.seed, uint32_t(i), 3);
    const int r = 14 + int(h % 7), base = v.foot(0.4f), cx = x + int(h % 24);
    const float tall = 1.5f + float((h >> 5) % 3) * 0.35f;
    hill(canvas, cx, base, r + 1, tall, dim(line));
    hill(canvas, cx, base, r, tall, dim(Rgb(84, 200, 120), 0.8f), &light);
    for (int j = 0; j < 3; j++) {
      const int y = base - iround(float(r) * tall * (0.75f - float(j) * 0.22f)), w = 2 + j * 2;
      canvas.fill_rect(cx - w - 1, y, w, 2, stripe);
      canvas.fill_rect(cx + 2, y + 1, w, 2, stripe);
    }
  });
  layer(v.cam, 0.2f, 122, [&](int i, int x0) {  // clouds
    const uint32_t h = hash32(v.seed, uint32_t(i), 2);
    const int x = x0 + int(h % 20), y = 9 + int((h >> 6) % 9) + v.rise(0.2f);
    const Rgb white(240, 248, 255), c = dim(white, 0.85f);
    disc(canvas, x, y, 5, c);
    disc(canvas, x + 8, y - 3, 6, c);
    disc(canvas, x + 15, y, 5, c);
    canvas.fill_rect(x - 5, y + 5, 26, 1, dim(white, 0.6f));
  });
}

// A crystal of the cave, `tall` rows high.
void crystal(Canvas &canvas, int x, int base, int tall, Rgb c) {
  for (int j = 0; j < tall; j++) {
    const int q = std::min(2, tall - 1 - j);
    canvas.fill_rect(x - q, base - 1 - j, 2 * q + 1, 1, dim(c, 0.7f));
    canvas.set(x - q, base - 1 - j, dim(Rgb(220, 240, 255), 0.8f));
  }
}

void cave(Canvas &canvas, const View &v) {
  layer(v.cam, 0.4f, 38, [&](int i, int x) {
    const uint32_t h = hash32(v.seed, uint32_t(i), 4);
    const Rgb rock(44, 36, 104), c = dim(rock), edge = dim(rock, 1.7f);
    const int r = 6 + int(h % 5), tall = 16 + int(h % 16), up = v.rise(0.4f);
    for (int j = 0; j < tall; j++) {  // a stalactite
      const int q = iround(float(r) * (1 - float(j) / float(tall)));
      canvas.fill_rect(x - q, j + up, 2 * q + 1, 1, c);
      canvas.set(x - q, j + up, edge);
    }
    const int crystals = 6 + int(h % 9);
    crystal(canvas, x + 14, v.foot(0.4f), crystals, Rgb(70, 150, 220));
    crystal(canvas, x + 18, v.foot(0.4f), crystals - 4, Rgb(170, 90, 220));
  });
}

void forest(Canvas &canvas, const View &v) {
  const int twinkle = ifloor(v.t * 40);
  for (uint32_t i = 0; i < 26; i++) {  // fireflies
    const uint32_t h = hash32(v.seed, i, 5);
    const float a = 50 + 90 * std::fabs(fx::isin(int(h >> 3 & 255) + twinkle));
    canvas.set(int(h % kWidth), int((h >> 12) % 40), Rgb(uint8_t(a), uint8_t(a), uint8_t(a * 0.8f)));
  }
  layer(v.cam, 0.35f, 3 * kTile + 20, [&](int i, int x) {
    const Rgb trunk(30, 62, 74);
    const uint32_t h = hash32(v.seed, uint32_t(i), 4);
    const int w = 7 + int(h % 7);
    canvas.fill_rect(x, 0, w, kHeight, dim(trunk));
    canvas.fill_rect(x + 1, 0, 2, kHeight, dim(Rgb(48, 92, 100)));
    canvas.fill_rect(x + w - 2, 0, 2, kHeight, dim(trunk, 0.55f));
    for (int j = 0; j < 4; j++)
      canvas.fill_rect(x + 3, int((h >> (j * 3)) % 60), w - 6, 1, dim(trunk, 0.5f));
  });
  layer(v.cam, 0.35f, 22, [&](int i, int x) {
    disc(canvas, x + 8, -3, 11 + int(hash32(v.seed, uint32_t(i), 8) % 4), dim(Rgb(10, 92, 66)));
  });
}

void castle(Canvas &canvas, const View &v) {
  const int up = v.rise(0.4f);
  const Rgb joint = dim(Rgb(44, 36, 56)), frame = dim(Rgb(70, 60, 84));
  for (int y = -16; y < kHeight; y += 8)
    canvas.fill_rect(0, y + up % 16, kWidth, 1, joint);
  layer(v.cam, 0.4f, 16, [&](int, int x) {
    for (int y = -16; y < kHeight; y += 8)
      canvas.fill_rect(x + (y & 8), y + up % 16, 1, 8, joint);
  });
  layer(v.cam, 0.4f, 56, [&](int i, int x) {  // windows on the fire
    const float glow = (0.75f + 0.25f * fx::isin(ifloor(v.t * 60) + i * 70)) * kDim;
    const int y = 12 + up;
    disc(canvas, x + 5, y + 3, 5, frame);
    canvas.fill_rect(x, y + 3, 11, 20, frame);
    disc(canvas, x + 5, y + 4, 3, shade(Rgb(230, 96, 20), glow));
    canvas.fill_rect(x + 2, y + 4, 7, 17, shade(Rgb(200, 60, 14), glow));
    canvas.fill_rect(x + 5, y, 1, 22, frame);
  });
}

// ---- the blocks ----

// A square block with its corners cut, lit from the top left; (x, y): its top left corner.
void slab(Canvas &canvas, int x, int y, Rgb c, Rgb light, Rgb dark, Rgb line) {
  canvas.fill_rect(x + 1, y, kTile - 2, kTile, line);
  canvas.fill_rect(x, y + 1, kTile, kTile - 2, line);
  canvas.fill_rect(x + 1, y + 1, kTile - 2, kTile - 2, c);
  canvas.fill_rect(x + 1, y + 1, kTile - 2, 1, light);
  canvas.fill_rect(x + 1, y + 1, 1, kTile - 2, light);
  canvas.fill_rect(x + 2, y + kTile - 2, kTile - 3, 1, dark);
  canvas.fill_rect(x + kTile - 2, y + 2, 1, kTile - 3, dark);
}

// A block with two eyes.
void brick(Canvas &canvas, int x, int y) {
  slab(canvas, x, y, Rgb(250, 180, 40), Rgb(255, 240, 150), Rgb(190, 100, 10), kInk);
  canvas.fill_rect(x + 5, y + 5, 2, 5, kInk);
  canvas.fill_rect(x + 9, y + 5, 2, 5, kInk);
}

// A question block; once used, plain.
void question(Canvas &canvas, int x, int y, float t, bool used) {
  if (used)
    slab(canvas, x, y, Rgb(150, 88, 40), Rgb(200, 140, 80), Rgb(96, 50, 16), kInk);
  else
    slab(canvas, x, y, Rgb(255, 200, 32), Rgb(255, 246, 170), Rgb(220, 130, 10), kInk);
  for (const int i : {2, 13})
    for (const int j : {2, 13})
      canvas.set(x + i, y + j, kInk);
  if (used || ifloor(t * 9) % 9 == 6)  // the mark goes away and comes back
    return;
  static constexpr const char *kMark[] = {" #### ", "##  ##", "##  ##", "   ## ", "  ##  ", "      ", "  ##  "};
  draw_rows(canvas, kMark, x + 6, y + 5, kInk);
  draw_rows(canvas, kMark, x + 5, y + 4, Rgb(255, 255, 255));
}

// One of the gate's two posts.
void post(Canvas &canvas, int x, int ground) {
  constexpr int kTall = 46;
  canvas.fill_rect(x - 1, ground - kTall, 5, kTall, kInk);
  for (int j = 0; j < kTall; j++) {
    const bool white = j >> 2 & 1;
    canvas.fill_rect(x, ground - kTall + j, 3, 1, white ? kWhite : Rgb(255, 200, 40));
    canvas.set(x + 2, ground - kTall + j, white ? Rgb(170, 170, 190) : Rgb(200, 120, 10));
  }
  disc(canvas, x + 1, ground - kTall - 1, 2, Rgb(255, 220, 70));
}

// ---- a frame of a level ----

class Scene {
 public:
  Scene(Canvas &canvas, const Level &level, const Rgb (*palettes)[128], float t);
  void draw(bool hud);

 private:
  int sx_(float x) const { return iround(x) - left_; }  // a column of the level on the screen
  bool seen_(float x, int margin = 40) const {
    return x > float(left_ - margin) && x < float(left_ + kWidth + margin);
  }
  float above_(float y) const { return float(ground_) - y; }
  // A drawing by the middle of its foot, y above the ground.
  void put_(const PlumberPicture &p, int x, float y, Turned turned = {}, int bottom = kHeight) {
    blit(canvas_, p, colors_, float(x - p.w / 2), above_(y) - float(p.h), turned, bottom);
  }
  void behind_();
  void ground_line_();
  void solids_();
  void blocks_();
  void pickups_();
  void fire_bars_();
  void goal_();
  void foe_(const Level::Foe &foe);
  void boss_();
  void hero_(bool gate_in_front);
  void counters_();
  void iris_();

  Canvas &canvas_;
  const Level &level_;
  const Rgb (*palettes_)[128];
  const Rgb *colors_;
  const Theme &theme_;
  float t_;
  float cam_{0};
  int up_{0}, ground_{kGround}, left_{0};
};

Scene::Scene(Canvas &canvas, const Level &level, const Rgb (*palettes)[128], float t)
    : canvas_(canvas), level_(level), palettes_(palettes), colors_(palettes[0]), theme_(kThemes[int(level.world)]),
      t_(t) {
  // The hero's place averaged over a second, so that his stops and his speed show on the screen.
  float along = 0, high = 0;
  for (int i = -4; i <= 4; i++)
    along += level.at(t + float(i) * 0.13f).x;
  for (int i = -5; i <= 5; i++)
    high += level.at(t + float(i) * 0.11f).y;
  cam_ = std::max(0.0f, std::min(along / 9 - kWidth * 0.33f, level.end_x - kWidth));
  up_ = std::max(0, iround(high / 11 * 1.05f - 21));  // the camera climbs with him
  ground_ = kGround + up_;
  left_ = ifloor(cam_);
}

// What comes out from behind the blocks, the pipes and the lava.
void Scene::behind_() {
  for (const Level::Pipe &p : level_.pipes) {
    const float away = p.t - 0.75f - t_;
    if (!p.plant || away <= 0 || !seen_(p.x))
      continue;
    const float out = std::min({1.0f, away * 2.5f, 0.9f + 1.6f * fx::wave(t_ * 110 + p.x)});
    const PlumberPicture &plant = kPlants[ifloor(t_ * 5) & 1];
    if (out > 0)
      put_(plant, sx_(p.x), p.h - (1 - out) * float(plant.h));
  }
  for (const Level::Item &i : level_.items) {
    if (t_ <= i.hit || t_ >= i.taken || !seen_(i.x))
      continue;
    const float off = i.born + kT * 0.8f / i.speed, fall = t_ - off;
    const float y = fall < 0 ? i.y - kT + std::min(1.0f, (t_ - i.hit) / 0.55f) * kT
                             : std::max(0.0f, i.y - 0.5f * Level::kGravity * fall * fall);
    put_(i.star ? kStar : kMushroom, sx_(i.x + std::max(0.0f, t_ - i.born) * i.speed), y);
  }
  for (const Level::Spot &e : level_.embers) {
    if (t_ <= e.t - 1.6f || t_ >= e.t + 0.35f || !seen_(e.x))
      continue;
    const float u = fx::wrapf(t_ - e.t + 1.6f, 1.6f) / 1.1f;
    if (u >= 1)
      continue;
    const int y = ground_ + 4 - iround(4 * u * (1 - u) * 2.6f * kT);
    disc(canvas_, sx_(e.x), y, 4, Rgb(230, 60, 10));
    disc(canvas_, sx_(e.x), y, 2, Rgb(255, 210, 60));
  }
}

// The ground, its holes, the lava.
void Scene::ground_line_() {
  static constexpr uint8_t kWave[8] = {0, 1, 1, 2, 2, 1, 1, 0};
  for (int x = 0; x < kWidth; x++) {
    const int along = x + left_;
    bool hole = false;
    for (const Level::Pit &p : level_.pits)
      hole = hole || (float(along) >= p.x0 && float(along) < p.x1);
    if (hole) {
      if (level_.world == Level::World::CASTLE) {
        const int top = ground_ + 3 + iround(1.2f * fx::wave(float(along * 9) + t_ * 90));
        canvas_.fill_rect(x, top, 1, kHeight - top, Rgb(214, 52, 8));
        canvas_.set(x, top, Rgb(255, 190, 50));
      }
      continue;
    }
    const uint32_t h = hash32(level_.seed, uint32_t(along >> 2), 9);
    const int grass = 2 + kWave[along & 7];
    canvas_.fill_rect(x, ground_, 1, kHeight - ground_, theme_.soil);
    if (h % 3)
      canvas_.fill_rect(x, ground_ + 5 + int((h >> 4) % 2), 1, 1 + int(h >> 6 & 1), theme_.pebble);
    canvas_.fill_rect(x, ground_, 1, grass, theme_.top);
    canvas_.set(x, ground_ + grass, theme_.line);
    canvas_.set(x, ground_, theme_.light);
  }
}

// A pipe's tube, lit on its left.
void tube(Canvas &canvas, int x, int y, int w, int h) {
  for (int i = 0; i < w; i++) {
    const float u = float(i) / float(w - 1);
    const Rgb c = u < 0.08f || u > 0.93f    ? Rgb(4, 50, 10)
                  : u > 0.18f && u < 0.32f ? Rgb(170, 250, 130)
                  : u > 0.72f              ? Rgb(10, 100, 24)
                                           : Rgb(28, 172, 44);
    canvas.fill_rect(x + i, y, 1, h, c);
  }
}

// The stones, the pipes, the rafts, the bridge.
void Scene::solids_() {
  const Rgb light(uint8_t(theme_.stone.r + (255 - theme_.stone.r) * 0.55f),
                  uint8_t(theme_.stone.g + (255 - theme_.stone.g) * 0.55f),
                  uint8_t(theme_.stone.b + (255 - theme_.stone.b) * 0.55f));
  for (const Level::Stone &s : level_.stones)
    for (int i = 0; i < s.tiles; i++) {
      const float x = s.x + float(i * kTile);
      if (seen_(x))
        slab(canvas_, sx_(x), ground_ - int(s.y) - kTile, theme_.stone, light, shade(theme_.stone, 0.55f), theme_.line);
    }
  for (const Level::Pipe &p : level_.pipes) {
    if (!seen_(p.x))
      continue;
    const int x = sx_(p.x), top = iround(above_(p.h));
    tube(canvas_, x - kTile + 2, top, 2 * kTile - 4, ground_ - top);
    tube(canvas_, x - kTile, top, 2 * kTile, 7);
    canvas_.hline(x - kTile, top, 2 * kTile, Rgb(4, 50, 10));
    canvas_.hline(x - kTile, top + 7, 2 * kTile, Rgb(4, 50, 10));
  }
  for (const Level::Raft &r : level_.rafts) {
    if (!seen_(r.x, 120))
      continue;
    constexpr int kLong = 38;
    const int x = sx_(r.x + r.speed * std::clamp(t_ - r.t, -0.5f, r.ride + 0.1f) - 1.2f * kT);
    canvas_.fill_rect(x, ground_, kLong, 4, Rgb(220, 130, 40));
    canvas_.hline(x, ground_, kLong, Rgb(255, 220, 150));
    canvas_.hline(x, ground_ + 3, kLong, Rgb(100, 44, 8));
  }
  const Level::Bridge &bridge = level_.bridge;
  for (int i = 0; bridge.on && i < bridge.tiles; i++) {
    if (t_ > bridge.cut + 0.25f + float(bridge.tiles - 1 - i) * 0.07f)
      continue;
    const int x = sx_(bridge.x0 + float(i * kTile));
    canvas_.fill_rect(x, ground_, kTile, 4, Rgb(170, 90, 40));
    canvas_.hline(x, ground_, kTile, Rgb(240, 190, 120));
    canvas_.vline(x + kTile - 1, ground_, 4, Rgb(70, 30, 10));
  }
}

// The blocks, the coin that jumps out of one, the pieces of a broken one.
void Scene::blocks_() {
  for (const Level::Block &b : level_.blocks) {
    const float dt = t_ - b.hit;
    if (!seen_(b.x) || (b.breaks && dt >= 0))
      continue;
    const int bump = dt > 0 && dt < 0.2f ? iround(kT * 0.35f * fx::wave(dt / 0.2f * 128)) : 0;
    const int x = sx_(b.x - kT / 2), y = ground_ - int(b.y) - kTile - bump;
    if (!b.question) {
      brick(canvas_, x, y);
      continue;
    }
    question(canvas_, x, y, t_, dt >= 0);
    if (!b.gift && dt > 0 && dt < 0.6f) {
      const float u = dt / 0.6f;
      put_(kCoins[ifloor(t_ * 16) & 3], sx_(b.x), b.y + kT + 4 * u * (1 - u) * kT * 1.2f);
    }
  }
  for (const Level::Spot &d : level_.debris) {
    const float dt = t_ - d.t;
    if (dt <= 0 || dt >= 1)
      continue;
    static constexpr int8_t kThrown[4][2] = {{-26, 80}, {26, 80}, {-18, 120}, {18, 120}};
    for (const auto &v : kThrown)
      canvas_.fill_rect(sx_(d.x + float(v[0]) * dt) - 1,
                        iround(above_(d.y) - float(v[1]) * dt + 0.5f * Level::kGravity * dt * dt), 3, 3,
                        ifloor(dt * 14) & 1 ? Rgb(250, 180, 40) : Rgb(130, 60, 10));
  }
}

void Scene::pickups_() {
  static constexpr uint8_t kTurn[6] = {0, 0, 0, 1, 2, 3};
  const PlumberPicture &coin = kCoins[kTurn[ifloor(t_ * 9) % 6]];
  for (const Level::Coin &c : level_.coins) {
    if (t_ >= c.t + 0.25f || !seen_(c.x))
      continue;
    if (t_ < c.t) {
      put_(coin, sx_(c.x), c.y);
      continue;
    }
    const int r = iround(2 + (t_ - c.t) * 16), x = sx_(c.x), y = iround(above_(c.y) - 4);
    for (const int side : {-r, r}) {
      canvas_.set(x + side, y, Rgb(255, 230, 120));
      canvas_.set(x, y + side, Rgb(255, 230, 120));
    }
  }
}

// A bar of fire that turns around a block.
void Scene::fire_bars_() {
  for (const Level::Bar &b : level_.bars) {
    if (!seen_(b.x, 60))
      continue;
    question(canvas_, sx_(b.x) - kTile / 2, ground_ - int(b.y) - kTile, 0, true);
    const float angle = (t_ - b.t) * 100 * float(b.turn) + 192;
    for (int i = 1; i <= 5; i++) {
      const float r = float(i) * kT * 0.42f;
      const int x = sx_(b.x) + iround(fx::wave(angle + 64) * r);
      const int y = iround(above_(b.y) - kT / 2 + fx::wave(angle) * r);
      disc(canvas_, x, y, 2, Rgb(240, 90, 16));
      canvas_.set(x, y, Rgb(255, 230, 120));
    }
  }
}

// The gate, its tape going up and down until the hero takes it; the axe of the bridge.
void Scene::goal_() {
  if (level_.bridge.on && t_ < level_.bridge.cut)
    put_(kAxe, sx_(level_.bridge.axe), float(1 + iround(1.5f + 1.5f * fx::wave(t_ * 300))));
  const Level::Goal &goal = level_.goal;
  if (!goal.on || !seen_(goal.x))
    return;
  const int x = sx_(goal.x);
  const float dt = t_ - goal.t;
  post(canvas_, x - kTile, ground_);
  if (dt < 0) {
    const float y = goal.y + 15.2f * fx::wave(dt * 110) * std::min(1.0f, -dt * 2);
    const int row = ground_ - iround(std::clamp(y, 4.0f, 42.0f));
    canvas_.fill_rect(x - kTile + 3, row - 1, 2 * kTile - 2, 4, kInk);
    for (int i = 0; i < 2 * kTile - 2; i++)
      canvas_.fill_rect(x - kTile + 3 + i, row, 1, 2, i % 6 < 3 ? Rgb(250, 60, 60) : kWhite);
  } else if (dt > 0 && dt < 0.9f) {
    for (uint32_t i = 0; i < 14; i++) {
      const uint32_t h = hash32(level_.seed, i, 31);
      const int angle = int(h & 255);
      const float r = dt * float(24 + (h >> 8) % 26);
      canvas_.set(iround(float(x) + fx::icos(angle) * r), iround(above_(goal.y) + fx::isin(angle) * r * 0.8f),
                  hsv(uint8_t(h >> 14), 153, uint8_t(255 * (1 - dt))));
    }
  }
}

void Scene::foe_(const Level::Foe &f) {
  const float dt = t_ - f.t;
  const int step = ifloor(t_ * 6) & 1;
  const PlumberPicture &p = f.kind == Level::Kind::WALKER   ? kWalkers[step]
                            : f.kind == Level::Kind::TURTLE ? kTurtles[step]
                                                            : kBullet;
  if (dt < 0) {  // on his way
    const float x = f.x - f.speed * dt;
    if (!seen_(x, 20))
      return;
    put_(p, sx_(x), f.y);
    if (f.kind == Level::Kind::BULLET)
      for (int i = 0; i < 3; i++)
        canvas_.fill_rect(sx_(x) + p.w / 2 + 2 + i * 4 + (ifloor(t_ * 20) & 1),
                          iround(above_(f.y) - float(p.h) / 2) - 1 + (i & 1), 2, 2,
                          shade(Rgb(190, 190, 200), 0.8f - float(i) * 0.22f));
    return;
  }
  const auto thrown = [&](float seconds, float up) {  // the height of a fall that starts upwards
    return up * seconds - 0.5f * Level::kGravity * seconds * seconds;
  };
  const Turned upside{false, true};
  if (f.end == Level::End::SQUASHED) {
    const int x = sx_(f.x);
    if (dt < 0.9f) {  // on his back, his legs in the air
      put_(p, x, 0, upside);
    } else if (dt < 1.2f) {
      const float away = dt - 0.8f;
      for (const int i : {-1, 1})
        for (const int j : {-1, 1})
          disc(canvas_, x + iround(float(i) * away * 22), ground_ - (p.h + 1) / 2 + iround(float(j) * away * 16), 2,
               Rgb(230, 230, 240));
    }
    if (dt < 0.2f)
      for (int a = 0; a < 256; a += 32)
        canvas_.set(iround(float(x) + fx::icos(a) * (4 + dt * 60)),
                    iround(above_(float(p.h)) + fx::isin(a) * (3 + dt * 40)), Rgb(255, 250, 160));
  } else if (f.end == Level::End::FLIPPED) {
    if (dt < 1.2f)
      put_(f.kind == Level::Kind::TURTLE ? kShell : p, sx_(f.x + 40 * dt), f.y + thrown(dt, 90), upside);
  } else if (t_ < f.kick) {
    put_(kShell, sx_(f.x), 0);
  } else if (t_ < f.stop) {
    put_(kShell, sx_(f.x + f.shell_speed * (t_ - f.kick)), 0, {(ifloor(t_ * 16) & 1) == 1, false});
  } else if (t_ < f.stop + 1) {
    const float after = t_ - f.stop;
    put_(kShell, sx_(f.x + f.shell_speed * (f.stop - f.kick) - 50 * after), thrown(after, 100), upside);
  }
}

// The boss jumps as the hero runs under him, then falls with the bridge; his flames pass above the hero's head.
void Scene::boss_() {
  const Level::Boss &boss = level_.boss;
  if (!boss.on || t_ < boss.t - 6)
    return;
  const PlumberPicture &p = kBosses[ifloor(t_ * 4) & 1];
  const float d = (t_ - boss.t) / 0.55f, fall = t_ - level_.bridge.cut - 0.55f;
  const int head = level_.hero_height(level_.tall(t_));
  float y = d > -1 && d < 1 ? float(head + 8) * (1 - d * d) : 0;
  if (fall > 0)
    y = -0.25f * Level::kGravity * fall * fall;
  if (y > float(-p.h - 10))
    put_(p, sx_(boss.x), y, {}, fall > 0 ? ground_ + 4 : kHeight);
  for (int k = 1; k < 4; k++) {
    const float dt = t_ - (boss.t - 0.7f - float(k) * 0.95f), x = boss.x - float(p.w / 2) - dt * kSpeed * 1.1f;
    if (dt < 0 || t_ > boss.t + 1 || !seen_(x, 20))
      continue;
    const int row = ground_ - head - 9;
    for (int i = 0; i < 12; i++) {
      const int half = iround((1 - float(i) / 12) * 2 + float(ifloor(t_ * 20 + float(i)) & 1));
      canvas_.fill_rect(sx_(x) + i, row - half, 1, half * 2 + 1, i < 4 ? Rgb(255, 230, 120) : Rgb(240, 90, 16));
    }
  }
}

void Scene::hero_(bool gate_in_front) {
  const Level::Place p = level_.at(t_);
  const float grown = t_ - level_.tall_at;
  const PlumberHero &hero = grown >= 0 && (grown > 0.6f || ifloor(grown * 14) & 1) ? kTallHero : kSmallHero;
  const bool star = t_ >= level_.star_from && t_ < level_.star_to;
  const PlumberPicture *pose = &hero.stand;
  if (p.move == Move::RUN)
    pose = &hero.run[ifloor(p.x / 9) % hero.runs];
  else if (p.move == Move::UP || p.move == Move::DOWN)
    pose = &hero.jump;
  else if (p.move == Move::WIN)
    pose = &hero.win;
  blit(canvas_, *pose, palettes_[star ? ifloor(t_ * 14) & 3 : 0], float(sx_(p.x) - pose->w / 2),
       float(ground_ - iround(p.y) - pose->h));
  if (gate_in_front && seen_(level_.goal.x))
    post(canvas_, sx_(level_.goal.x) + kTile, ground_);
}

// The coins and the time left.
void Scene::counters_() {
  int taken = 0;
  for (const float event : level_.events)
    taken += event <= t_;
  const int left = std::max(0, 400 - ifloor((std::min(t_, level_.done) - Level::kCard) * 9));
  const auto label = [&](const char *str, int x) {
    text(canvas_, str, x + 1, 2, kBlack);
    text(canvas_, str, x, 3, kBlack);
    text(canvas_, str, x + 1, 3, kBlack);
    text(canvas_, str, x, 2, Rgb(255, 255, 255));
  };
  char str[16];
  canvas_.fill_rect(3, 2, 2, 5, kGold);
  std::snprintf(str, sizeof(str), "x%02d", taken);
  label(str, 7);
  std::snprintf(str, sizeof(str), "%03d", left);
  label(str, kWidth - 14);
}

// It opens on the hero, and closes on the last place seen.
void Scene::iris_() {
  const float open = std::min((t_ - Level::kCard) / 0.5f, (Level::kMs / 1000.0f - 0.15f - t_) / 0.7f);
  if (open >= 1)
    return;
  const float r = open > 0 ? open * open * 200 : 0.0f;
  const int cx = sx_(level_.at(t_).x), cy = ground_ - 10;
  for (int y = 0; y < kHeight; y++) {
    const float square = r * r - float((y - cy) * (y - cy));
    const int half = square < 0 ? -1 : int(std::sqrt(square));
    if (half < 0) {
      canvas_.hline(0, y, kWidth, kBlack);
      continue;
    }
    canvas_.hline(0, y, cx - half, kBlack);
    canvas_.hline(cx + half + 1, y, kWidth, kBlack);
  }
}

void Scene::draw(bool hud) {
  const View view{cam_, up_, t_, level_.seed};
  canvas_.clear(shade(theme_.sky, level_.world == Level::World::DAY ? kLight : kDim));
  switch (level_.world) {
    case Level::World::DAY: day(canvas_, view); break;
    case Level::World::CAVE:
      cave(canvas_, view);
      canvas_.fill_rect(0, 0, kWidth, ground_ - 6 * kTile, theme_.soil);  // its roof, seen from high up
      canvas_.hline(0, ground_ - 6 * kTile - 1, kWidth, theme_.line);
      break;
    case Level::World::FOREST: forest(canvas_, view); break;
    default: castle(canvas_, view); break;
  }
  behind_();
  ground_line_();
  solids_();
  blocks_();
  pickups_();
  fire_bars_();
  goal_();
  for (const Level::Foe &f : level_.foes)
    foe_(f);
  boss_();
  const float since = t_ - level_.done + (level_.goal.on ? 1.2f : 0.0f);
  if (since > 0) {  // the scene goes dark around him
    const int keep = int(256 * (1 - std::min(1.0f, since) * 0.8f));
    uint8_t *o = canvas_.data();
    for (int i = 0; i < kWidth * kHeight * 3; i++)
      o[i] = uint8_t(o[i] * keep >> 8);
  }
  hero_(level_.goal.on && t_ < level_.goal.t + 1.2f && since <= 0);
  if (t_ > level_.done + 0.3f) {
    const int count = ifloor((t_ - level_.done - 0.3f) * 14);
    text(canvas_, "COURSE CLEAR!", 45, 9, kBlack, 2, count);
    text(canvas_, "COURSE CLEAR!", 44, 8, Rgb(255, 240, 120), 2, count);
  }
  if (hud)
    counters_();
  iris_();
}

// The card before a level: its number, the hero and his lives.
void draw_card(Canvas &canvas, uint32_t index, const Rgb *palette) {
  char str[16];
  std::snprintf(str, sizeof(str), "WORLD %d-%d", int(1 + index / 4 % 8), int(1 + index % 4));
  canvas.clear();
  text(canvas, str, 60, 14, kWhite, 2);
  blit(canvas, kSmallHero.stand, palette, 76, float(52 - kSmallHero.stand.h));
  text(canvas, "x", 97, 42, kWhite);
  text(canvas, "3", 106, 39, kWhite, 2);
}

}  // namespace

// ======================= the effect =======================

PlumberEffect::PlumberEffect(const Params &params)
    : stay_(place_of(params, "world", {"day", "cave", "forest", "castle"})), hud_(param_bool(params, "hud", true)),
      pace_(params) {}

void PlumberEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  planned_ = false;
  for (int suit = 0; suit < 4; suit++) {
    Rgb *palette = palettes_[suit];
    std::fill(palette, palette + kKeys, Rgb());
    for (const PlumberColor &c : kPlumberColors)
      palette[uint8_t(c.key)] = c.color;
    for (const PlumberColor &c : kRims)
      palette[uint8_t(c.key)] = c.color;
    for (int i = 0; suit && i < 4; i++) {
      const Rgb c = kStarSuits[suit - 1][i];
      palette[uint8_t(kSuitKeys[i])] = c;
      palette[uint8_t(kRims[i].key)] = shade(c, 0.45f);
    }
  }
}

void PlumberEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const CycleAt now = cycle_at(pace_.at(elapsed_ms), Level::kMs, 0);
  if (!planned_ || level_.index != now.index) {
    level_.plan(seed_, now.index, stay_);
    planned_ = true;
  }
  const float t = float(now.at) / 1000;
  if (t < Level::kCard)
    draw_card(canvas, now.index, palettes_[0]);
  else
    Scene(canvas, level_, palettes_, t).draw(hud_);
}

void register_plumber(Registry &registry) { registry.effects().add<PlumberEffect>("plumber"); }

}  // namespace megazillo
