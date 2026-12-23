#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "gold_runner.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../zilloscope/types.h"
#include "cycles.h"
#include "gold_runner_art.h"
#include "gold_runner_levels.h"
#include "pen.h"

namespace megazillo {

using namespace zilloscope;
using namespace gold_runner;
using Game = GoldRunnerGame;
using Way = Game::Way;
using Kind = Game::Kind;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kColumns = Game::kColumns, kRows = Game::kRows;

constexpr Rgb kBlack(0, 0, 0), kNight(0, 0, 8);  // kNight: under what is written
constexpr Rgb kCord(90, 80, 80);                 // of a lamp

constexpr Inks kRunnerColors = make_inks(kRunnerInks), kGuardColors = make_inks(kGuardInks),
               kGoldColors = make_inks(kGoldInks);
constexpr Rgb kGoldLight = kGoldColors.of['y'], kSparks = kRunnerColors.of['y'];
static_assert(sizeof(kWorlds) / sizeof(kWorlds[0]) == kWorldCount, "the colours of every world");
static_assert(kGameCount <= 255, "a place in kGames in a byte");

// The figures, for the whole level then close up.
enum Pose { RUN = 0, STANDS = 1, CLIMB = 4, HANG = 6, FALLS = 8, DIGS = 9 };
constexpr Drawing kFigures[2][10] = {
    {drawing(kSmallStride), drawing(kSmallPass), drawing(kSmallStrideBack), drawing(kSmallPassBack),
     drawing(kSmallClimbRight), drawing(kSmallClimbLeft), drawing(kSmallHangWide), drawing(kSmallHangClose),
     drawing(kSmallFall), drawing(kSmallDig)},
    {drawing(kLargeStride), drawing(kLargePass), drawing(kLargeStrideBack), drawing(kLargePassBack),
     drawing(kLargeClimbRight), drawing(kLargeClimbLeft), drawing(kLargeHangWide), drawing(kLargeHangClose),
     drawing(kLargeFall), drawing(kLargeDig)},
};
constexpr Drawing kPiles[2] = {drawing(kSmallGold), drawing(kLargeGold)};
constexpr Drawing kCounterPile = drawing(kCounterGold), kSlashSign = drawing(kSlash), kPlusSign = drawing(kPlus);

constexpr int kCrumbs = 26;  // a brick comes back in as many steps, from its foot

// The rows gone from the top of a brick, in pixels: all of them, but while it is dug and when it comes back.
float gone(const Game::Hole &hole, int at, int cell) {
  const int left = hole.shuts - at;
  return left < kCrumbs ? float(cell * left) / kCrumbs : float(cell);
}
float dug(int digging, int cell) { return float(cell * (Game::kDig - digging)) / Game::kDig; }

void show(Pen &pen, const Drawing &body, int x, int y, Rgb c) {
  pen.letters(body, x, y, false, [&](uint8_t *q, uint8_t, int, int) { Pen::write(q, c); });
}
void show(Pen &pen, const Drawing &body, int x, int y, const Inks &inks) {
  pen.letters(body, x, y, false, [&](uint8_t *q, uint8_t key, int, int) { Pen::write(q, inks.of[key]); });
}

// A row of a ladder, `row` pixels under the top of its cell: part(left, wide, right side or not).
template<typename Part> void ladder_row(int row, int unit, const Part &part) {
  part(unit, unit, false);
  part(6 * unit, unit, true);
  const int rung = row % (3 * unit) - unit;  // three rungs in a cell
  if (rung >= 0 && rung < unit)
    part(2 * unit, 4 * unit, rung > 0);
}

// The letter of a cell of a level; stone around it, nothing above.
char letter(const Level &level, int x, int y) {
  return y < 0 ? ' ' : x < 0 || x >= kColumns || y >= kRows ? '=' : level.rows[y][x];
}

// A row of the scenery: pixels of the level, those outside left out.
struct Row {
  uint8_t *pixels;
  int wide;
  void fill(int x, int w, Rgb c) {
    for (int i = std::max(x, 0); i < std::min(x + w, wide); i++)
      Pen::write(pixels + i * 3, c);
  }
  void tint(int x, int w, Rgb c, int k) {  // k: 256 for the whole colour
    for (int i = std::max(x, 0); i < std::min(x + w, wide); i++)
      Pen::blend(pixels + i * 3, c, k);
  }
};

// ---- what is painted on the wall behind; u: 1, or 2 close up ----

void paint_mine(Row &row, int y, int u, const WorldColors &colors) {
  for (int i = 0; i * 3 * u < row.wide; i++)
    if (const int lump = int(hash32(5, uint32_t(i), uint32_t(y / (2 * u))) % 9); lump < 3)
      row.tint(i * 3 * u, 3 * u, colors.back[0], 31 + lump * 13);
  for (int i = 0; i < 6; i++) {
    const int x = (14 + i * 32) * u;
    row.tint(x, 3 * u, colors.back[1], 141);
    row.tint(x, u, colors.back[2], 128);
  }
}

void paint_temple(Row &row, int y, int u, const WorldColors &colors) {
  for (int i = 0; i < 5; i++) {
    const int x = (10 + i * 40) * u;
    row.tint(x, 9 * u, colors.back[0], 141);
    for (int j = 1; j < 9; j += 2)
      row.tint(x + j * u, u, colors.back[1], 154);
  }
  for (int i = 0; i < 24; i++) {  // vines, a pair of leaves every 4 rows
    const uint32_t draw = hash32(9, uint32_t(i));
    const int x = int(draw % uint32_t(row.wide)), length = int(8 + (draw >> 9) % 34) * u, knot = y - y % (4 * u);
    const auto sway = [&](int at) {
      return pen::round(1.4f * float(u) * fx::wave(float(at * 9) / float(u) + float(draw & 255)));
    };
    if (y < length)
      row.tint(x + sway(y), 1, colors.back[2], 179);
    if (knot < length && y - knot < u)
      row.tint(x + sway(knot) - u, 3 * u, colors.back[3], 179);
  }
}

void paint_glacier(Row &row, int y, int u, const WorldColors &colors, const uint8_t *ridge) {
  for (uint32_t i = 0; i < 90; i++) {
    const uint32_t draw = hash32(11, i);
    if (int((draw >> 9) % uint32_t(kRows * 8 * u)) == y)
      row.tint(int(draw % uint32_t(row.wide)), 1, colors.back[0], 51 + int((draw >> 20) % 50) * 256 / 100);
  }
  for (int x = 0; x < row.wide; x++)
    if (y >= ridge[x])
      Pen::blend(row.pixels + x * 3, colors.back[y < ridge[x] + 3 * u ? 1 : 2], 141);
}

void paint_castle(Row &row, int y, int u, const WorldColors &colors) {
  const int course = y / (4 * u), shift = (course & 1) * 4 * u;
  if (y % (4 * u) < u) {
    row.tint(0, row.wide, colors.back[0], 102);
  } else {
    for (int stone = 0; stone * 8 * u - shift < row.wide; stone++) {
      const int x = stone * 8 * u - shift;
      row.tint(x, u, colors.back[0], 102);
      if (hash32(uint32_t(stone), uint32_t(course), 3) % 5 == 0)
        row.tint(x + u, 7 * u, colors.back[1], 77);
    }
  }
  const int down = y - 17 * u;  // four windows, round at the top
  if (down < 0 || down >= 7 * u)
    return;
  for (int i = 0; i < 4; i++)
    for (int a = 0; a < 7 * u; a++)
      if (down > 3 * u || (a - 3 * u) * (a - 3 * u) + (down - 3 * u) * (down - 3 * u) < 10 * u * u)
        row.tint((22 + i * 46) * u + a, 1, colors.back[a >= 3 * u && a < 4 * u ? 3 : 2], 154);
}

// A row of a cell full of bricks or stones: two courses, one of two bricks, the other shifted by half of one. bare: one
// can stand on it.
void paint_bricks(Row &row, int x, int y, int down, int cell, bool stone, bool bare, const WorldColors &colors) {
  const int u = cell / 8, left = x * cell;
  const Rgb *tones = stone ? colors.stone : colors.brick;  // light, body, dark
  if (bare && down < u) {
    row.fill(left, cell, colors.top);
    return;
  }
  if (bare && down == u && u > 1) {
    row.fill(left, cell, pen::mixed(colors.top, tones[1], 0.5f));
    return;
  }
  const int course = down / (4 * u), into = down % (4 * u);
  if (into >= 3 * u) {
    row.fill(left, cell, colors.gap);
    return;
  }
  const int wide = (stone ? 8 : 4) * u, shift = (course & 1) * wide / 2;
  for (int brick = 0; brick * wide - shift < cell; brick++) {
    const float shade =
        hash32(uint32_t(x * 8 + brick), uint32_t(y * 2 + course), 5) % 4 == 0 ? 0.84f : 1.0f;  // one in four is darker
    const int from = brick * wide - shift;
    const auto part = [&](int at, int w, Rgb c) {
      const int first = std::max(at, 0), last = std::min(at + w, cell);
      row.fill(left + first, last - first, c);
    };
    part(from, wide - u, pen::scaled(into == 0 ? tones[0] : tones[into >= 2 * u ? 2 : 1], shade));
    part(from, 1, pen::scaled(tones[0], shade));
    part(from + wide - u, u, colors.gap);
  }
}

}  // namespace

GoldRunnerEffect::GoldRunnerEffect(const Params &params)
    : retro_(param_text(params, "style", "modern") == "retro"),
      cell_(param_bool(params, "close_up", false) ? Game::kCloseCell : 8), unit_(cell_ / 8),
      stay_(place_of(params, "world", {"mine", "temple", "ice", "castle"})), hud_(param_bool(params, "hud", true)),
      pace_(params) {
  for (int i = 0; i < kGameCount; i++)
    if (stay_ == kTour || kLevels[kGames[i].level].world == stay_)
      turns_.push_back(uint8_t(i));
  for (int turn = 0; turn < int(turns_.size()); turn++)
    round_ += uint32_t(slot_(turn));
}

void GoldRunnerEffect::start(Canvas &, Rng &rng) {
  const uint32_t seed = rng.next();
  first_ = turns_.empty() ? 0 : int(hash32(seed, 5) % turns_.size());
  turn_ = painted_level_ = -1;
  if (!retro_)
    scenery_.assign(size_t(kColumns * cell_) * size_t(kRows * cell_) * 3, 0);
}

// ======================= the games in turn =======================

int GoldRunnerEffect::slot_(int turn) const { return kIntro + kGames[turns_[size_t(turn)]].steps + kOutro; }

// The game of this step, as far as it has gone: one step more, or from its beginning for a mirror that joins.
void GoldRunnerEffect::play_(uint64_t step) {
  int turn = first_;
  at_ = int(step % round_);
  while (at_ >= slot_(turn)) {
    at_ -= slot_(turn);
    turn = (turn + 1) % int(turns_.size());
  }
  const ChosenGame &chosen = kGames[turns_[size_t(turn)]];
  const int wanted = std::clamp(at_ - kIntro, 0, int(chosen.steps));
  end_ = at_ - kIntro - chosen.steps;
  if (turn != turn_ || game_.at() > wanted) {
    game_.begin(chosen.level, chosen.seed);
    turn_ = turn;
  }
  while (game_.at() < wanted)
    game_.step();
}

void GoldRunnerEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  Pen pen(canvas.data());
  if (turns_.empty()) {  // no game in this world
    canvas.clear();
    return;
  }
  play_(pace_.at(elapsed_ms) / kStepMs);
  left_ = unit_ > 1 ? pen::round(game_.eye_x()) : 0;
  top_ = unit_ > 1 ? pen::round(game_.eye_y()) : 0;
  if (retro_)
    draw_retro_(pen);
  else
    draw_modern_(pen);
}

// ======================= the scenery =======================

void GoldRunnerEffect::begin_scenery_() {
  painted_level_ = game_.level();
  std::fill(painted_, painted_ + kHigh, false);
  const Level &level = kLevels[painted_level_];
  if (level.world == ICE)
    for (int x = 0; x < kColumns * cell_; x++) {
      const float at = float(x) / float(unit_);
      const float high = 20 + 8 * fx::wave(at * (256.0f / 90)) + 5 * fx::wave(at * (256.0f / 37) + 60);
      ridge_[x] = uint8_t(pen::round(float(kRows * cell_) - high * float(unit_)));
    }
  lamp_count_ = 0;  // here and there under a floor, not too near
  for (int x = 1; x < kColumns; x++)
    for (int y = 0; y < kRows - 1 && lamp_count_ < kLamps; y++) {
      if (letter(level, x, y) != ' ' || !Game::solid(letter(level, x, y - 1)) ||
          hash32(uint32_t(painted_level_), uint32_t(x), uint32_t(y), 4) % 7 != 0)
        continue;
      bool near = false;
      for (int i = 0; i < lamp_count_; i++)
        near |= x - lamps_[i].x < 4;
      if (!near)
        lamps_[lamp_count_++] = {x, y};
    }
}

// A row of the level: the wall behind, then the bricks, the stones, the ladders, the bars and the lamps.
void GoldRunnerEffect::paint_row_(int y) {
  const Level &level = kLevels[painted_level_];
  const WorldColors &colors = kWorlds[level.world];
  const int u = unit_;
  Row row{&scenery_[size_t(y) * size_t(kColumns * cell_) * 3], kColumns * cell_};
  row.fill(0, row.wide, pen::mixed(colors.sky[0], colors.sky[1], float(y) / float(kRows * cell_)));
  switch (level.world) {
    case MINE:
      paint_mine(row, y, u, colors);
      break;
    case TEMPLE:
      paint_temple(row, y, u, colors);
      break;
    case ICE:
      paint_glacier(row, y, u, colors, ridge_);
      break;
    case CASTLE:
      paint_castle(row, y, u, colors);
      break;
  }
  const int cy = y / cell_, down = y % cell_;
  for (int x = 0; x < kColumns; x++) {
    const char key = letter(level, x, cy);
    const int left = x * cell_;
    if (Game::solid(key)) {
      paint_bricks(row, x, cy, down, cell_, key == '=', !Game::solid(letter(level, x, cy - 1)), colors);
    } else if (key == 'H') {
      ladder_row(down, u, [&](int at, int w, bool right) { row.fill(left + at, w, colors.ladder[right]); });
    } else if (key == '-') {
      if (down < u && x % 2 == 0)
        row.fill(left + 3 * u, u, pen::scaled(colors.bar, 0.7f));
      else if (down >= u && down < 2 * u)
        row.fill(left, cell_, colors.bar);
      else if (down == 2 * u)
        row.fill(left, cell_, pen::scaled(colors.bar, 0.45f));
    }
  }
  for (int i = 0; i < lamp_count_; i++) {
    const int middle = lamps_[i].x * cell_ + cell_ / 2;
    if (cy != lamps_[i].y || down >= 4 * u)
      continue;
    if (down < 2 * u)
      row.fill(middle, 1, kCord);
    else
      row.fill(middle - u, 2 * u + 1, colors.lamp);
  }
}

// The rows `top` to `bottom` of the display, both included; those of the level never shown yet are painted first.
void GoldRunnerEffect::show_scenery_(Pen &pen, int top, int bottom) {
  if (painted_level_ != game_.level())
    begin_scenery_();
  for (int y = std::max(top, 0); y <= std::min(bottom, kHeight - 1); y++) {
    const int row = y + top_;
    if (!painted_[row]) {
      paint_row_(row);
      painted_[row] = true;
    }
    std::memcpy(pen.row(y), &scenery_[(size_t(row) * size_t(kColumns * cell_) + size_t(left_)) * 3], kWidth * 3);
  }
}

// ======================= the style modern =======================

void GoldRunnerEffect::draw_lamps_(Pen &pen) const {
  const Rgb light = kWorlds[kLevels[game_.level()].world].lamp;
  for (int i = 0; i < lamp_count_; i++) {
    const int x = lamps_[i].x, y = lamps_[i].y;
    const float flicker = 0.24f + 0.05f * fx::isin(at_ * 11 + x * 40) + 0.03f * fx::isin(at_ * 29 + x);
    pen.glow(float(x * cell_ + cell_ / 2 - left_), float(y * cell_ + 3 * unit_ - top_), float(13 * unit_), light, flicker);
  }
}

// A brick goes from its top, and comes back from its foot.
void GoldRunnerEffect::draw_holes_(Pen &pen) const {
  const WorldColors &colors = kWorlds[kLevels[game_.level()].world];
  const auto empty = [&](int x, int y, float rows) {
    for (int j = 0; float(j) < rows; j++) {
      const Rgb wall = pen::mixed(colors.sky[0], colors.sky[1], float(y * cell_ + j) / float(kRows * cell_));
      pen.span(x * cell_ - left_, (x + 1) * cell_ - 1 - left_, y * cell_ + j - top_, pen::scaled(wall, 0.55f));
    }
  };
  for (int i = 0; i < game_.hole_count(); i++) {
    const Game::Hole &hole = game_.hole(i);
    const float rows = gone(hole, game_.at(), cell_);
    empty(hole.x, hole.y, rows);
    if (rows < float(cell_))
      pen.veil(hole.x * cell_ - left_, hole.y * cell_ + pen::floor(rows) - top_, cell_, 1, kWhiteHot, 179);
  }
  if (!game_.digging())
    return;
  const int x = game_.dig_column(), y = game_.runner().y + 1;
  const float rows = dug(game_.digging(), cell_);
  empty(x, y, rows);
  for (uint32_t k = 0; k < 9; k++) {
    const uint32_t draw = hash32(uint32_t(at_), k, uint32_t(y * kColumns + x));
    const int up = int((draw >> 5) % uint32_t(cell_ + 2));
    pen.put(x * cell_ + int(draw % uint32_t(cell_)) - left_, y * cell_ + pen::floor(rows) - up - top_,
            k & 1 ? colors.brick[0] : kSparks);
  }
}

// The ladder of the way out grows from its foot, and blinks at first.
void GoldRunnerEffect::draw_way_out_(Pen &pen) const {
  if (!game_.opened())
    return;
  const WorldColors &colors = kWorlds[kLevels[game_.level()].world];
  const int age = game_.at() - game_.opened(), left = game_.exit_column() * cell_ - left_;
  const bool blinks = age < 40 && (age >> 2 & 1);
  for (int j = std::max(0, cell_ - age * unit_); j < cell_; j++)
    ladder_row(j, unit_, [&](int at, int w, bool right) {
      pen.span(left + at, left + at + w - 1, j - top_, blinks ? kWhiteHot : colors.ladder[right]);
    });
  for (int j = 0; j < cell_; j++) {
    const int sway = pen::round(float(3 * unit_) * fx::isin(at_ * 9 + j * 20));
    pen.veil(left + cell_ / 2 + sway, j - top_, 1, 1, kWhiteHot, 90);
  }
}

void GoldRunnerEffect::draw_gold_(Pen &pen) const {
  for (int i = 0; i < game_.gold_count(); i++) {
    const Game::Gold &gold = game_.gold(i);
    if (gold.taken)
      continue;
    const int left = gold.x * cell_ - left_, top = gold.y * cell_ - top_;
    show(pen, kPiles[unit_ - 1], left, top, kGoldColors);
    const uint32_t cell = uint32_t(gold.y * kColumns + gold.x);
    const int twinkle = (at_ + int(hash32(cell, 3) % 90)) % 90;
    if (twinkle >= 8)
      continue;
    const int x = left + int(hash32(cell, 7) % 5 + 1) * unit_, y = top + 4 * unit_;
    const int arm = std::min(twinkle, 8 - twinkle);
    for (int k = -arm; k <= arm; k++) {
      pen.add(x + k, y, kWhiteHot, 179);
      pen.add(x, y + k, kWhiteHot, 179);
    }
  }
}

// tint(letter, row of the drawing): its colour.
template<typename Tint>
void GoldRunnerEffect::draw_figure_(Pen &pen, const Game::Actor &actor, bool runner, const Tint &tint) const {
  const int stride = actor.strides * 2 + (actor.pace && actor.walked * 2 >= actor.pace);  // two a cell
  bool mirrored = actor.face < 0;
  int pose;
  if (actor.held) {  // he struggles
    pose = FALLS;
    mirrored = actor.held >> 2 & 1;
  } else if (runner && game_.digging()) {
    pose = DIGS;
  } else if (actor.way == Way::FALL) {
    pose = FALLS;
  } else if (actor.way == Way::UP || actor.way == Way::DOWN) {
    pose = CLIMB + (stride & 1);
    mirrored = false;
  } else if (game_.tile(actor.x, actor.y) == '-' &&
             (actor.walked * 10 <= actor.pace * 6 || game_.tile(actor.to_x, actor.to_y) == '-')) {
    pose = HANG + (stride & 1);
  } else if (runner && !actor.pace && game_.tile(actor.x, actor.y) == 'H') {
    pose = CLIMB;
    mirrored = false;
  } else {
    pose = actor.pace ? RUN + (stride & 3) : STANDS;
  }
  const Drawing &body = kFigures[unit_ - 1][pose];
  const Game::Spot spot = Game::spot(actor);
  const float scale = float(cell_) / Game::kParts;
  const int x = pen::round(float(spot.x) * scale + float(cell_ - body.w) * 0.5f) - left_;
  const int y = pen::round(float(spot.y) * scale) + (actor.held ? 1 : 0) - top_;
  for (int j = std::max(0, -y); j < std::min(int(body.h), kHeight - y); j++)
    for (int i = 0; i < body.w; i++) {
      const char key = body.rows[j][mirrored ? body.w - 1 - i : i];
      if (key != '.')
        pen.put(x + i, y + j, tint(uint8_t(key), j));
    }
}

void GoldRunnerEffect::draw_events_(Pen &pen) const {
  for (int i = 0; i < game_.event_count(); i++) {
    const Game::Event &event = game_.event(i);
    const int age = game_.at() - event.at + std::max(0, end_);
    if (age >= Game::kRecent)
      continue;
    const int x = event.x * cell_ + cell_ / 2 - left_, y = event.y * cell_ + cell_ / 2 - top_;
    const float fade = 1 - float(age) / Game::kRecent, spread = float(age * unit_);
    const auto spark = [&](uint32_t draw, float far, float flat, float up, Rgb c) {
      const int angle = int(draw & 255);
      pen.add(x + pen::round(fx::icos(angle) * far), y + pen::round(fx::isin(angle) * far * flat - up), c,
              int(fade * 256));
    };
    switch (event.kind) {
      case Kind::GOLD: {
        for (uint32_t k = 0; k < 10; k++) {
          const uint32_t draw = hash32(uint32_t(event.at), k);
          spark(draw, spread * (0.4f + float((draw >> 8) % 60) * 0.01f), 1, float(age) * 0.2f, kGoldLight);
        }
        char count[8];
        std::snprintf(count, sizeof(count), "%d", event.count);
        const int top = std::max(0, y - 5 - pen::ceil(float(age) * 0.3f));
        show(pen, kPlusSign, x - 3, top, kWhiteHot);
        pen.text(count, x + 1, top, kWhiteHot);
        break;
      }
      case Kind::CAUGHT:
      case Kind::BACK:
        pen.ring(float(x), float(y), spread * 0.6f, 1.5f, event.kind == Kind::BACK ? kGuardColors.of['w'] : kWhiteHot,
                 fade);
        break;
      case Kind::LOST:
        for (uint32_t k = 0; k < 14; k++) {
          const uint32_t draw = hash32(uint32_t(event.at), k, 2);
          spark(draw, spread * (0.5f + float((draw >> 8) % 70) * 0.01f), 0.7f, 0,
                k & 1 ? kGuardColors.of['w'] : kGuardColors.of['h']);
        }
        break;
    }
  }
}

// The name of the level and the gold taken; the gold alone close up.
void GoldRunnerEffect::draw_board_(Pen &pen) const {
  char taken[8], all[8];
  std::snprintf(taken, sizeof(taken), "%d", game_.taken());
  std::snprintf(all, sizeof(all), "%d", game_.gold_count());
  const int wide = Pen::text_width(taken) + 5 + Pen::text_width(all);  // a slash between the two
  int left = 1, top = 1;
  if (unit_ > 1) {
    pen.veil(left, top, wide + 19, 8, kNight, 154);
  } else {
    const Level &level = kLevels[game_.level()];
    pen.veil(2, 57, Pen::text_width(level.name) + 4, 6, kNight, 141);
    pen.text(level.name, 4, 58, pen::mixed(kWorlds[level.world].top, kWhiteHot, 0.4f));
    left = kWidth - 18 - wide;
    top = 57;
    pen.veil(left - 1, top, wide + 17, 6, kNight, 141);
  }
  show(pen, kCounterPile, left + 1, top + (unit_ > 1), kGoldColors);
  const int x = left + 11, y = top + unit_, slash = x + Pen::text_width(taken) + 1;
  pen.text(taken, x, y, kWhiteHot);
  show(pen, kSlashSign, slash, y, kWhiteHot);
  pen.text(all, slash + 4, y, kWhiteHot);
}

// Large words on a band across the display, that opens.
void GoldRunnerEffect::draw_banner_(Pen &pen, const char *text, Rgb c, float open) const {
  const int high = pen::round(18 * open), top = kHeight / 2 - (high >> 1);
  pen.veil(0, top, kWidth, high, kNight, 184);
  pen.span(0, kWidth - 1, top - 1, c);
  pen.span(0, kWidth - 1, top + high, c);
  if (open < 0.9f)
    return;
  const int x = (kWidth - Pen::text_width(text, 2)) / 2;
  pen.text(text, x + 1, 28, kBlack, 2);
  pen.text(text, x, 27, c, 2);
}

// Black out of a circle, with an edge of light.
void GoldRunnerEffect::draw_iris_(Pen &pen, float cx, float cy, int radius) const {
  const Rgb edge = kWorlds[kLevels[game_.level()].world].top;
  const float outer = float((radius + 3) * (radius + 3)), inner = float(radius * radius);
  for (int y = 0; y < kHeight; y++) {
    const float dy = float(y) - cy, square = dy * dy;
    if (square >= outer) {
      pen.span(0, kWidth - 1, y, kBlack);
      continue;
    }
    const float half = std::sqrt(outer - square);
    const int left = pen::ceil(cx - half), right = pen::floor(cx + half);
    pen.span(0, left - 1, y, kBlack);
    pen.span(right + 1, kWidth - 1, y, kBlack);
    if (square > inner) {
      pen.span(left, right, y, edge);
    } else {
      const float hole = std::sqrt(inner - square);
      pen.span(left, pen::ceil(cx - hole) - 1, y, edge);
      pen.span(pen::floor(cx + hole) + 1, right, y, edge);
    }
  }
}

void GoldRunnerEffect::draw_modern_(Pen &pen) {
  constexpr int kOpens = 24, kFaster = 8;  // the circle of light around the runner: for as long, by as much a step
  const Game::Spot spot = Game::spot(game_.runner());
  const float cx = float(spot.x * cell_) / Game::kParts + float(cell_ / 2 - left_);
  const float cy = float(spot.y * cell_) / Game::kParts + float(cell_ / 2 - top_);
  const bool circle = at_ < kOpens || end_ > kOutro - kOpens;
  const int radius = (at_ < kOpens ? at_ : kOutro - end_) * kFaster;
  // Out of the circle, nothing to show: a new level is painted a few rows a step as it opens
  if (circle)
    show_scenery_(pen, pen::floor(cy) - radius, pen::ceil(cy) + radius);
  else
    show_scenery_(pen, 0, kHeight - 1);
  draw_lamps_(pen);
  draw_holes_(pen);
  draw_way_out_(pen);
  draw_gold_(pen);
  for (int i = 0; i < game_.guard_count(); i++)
    if (!game_.guard(i).away)
      draw_figure_(pen, game_.guard(i), false, [](uint8_t key, int) { return kGuardColors.of[key]; });
  draw_figure_(pen, game_.runner(), true, [](uint8_t key, int) { return kRunnerColors.of[key]; });
  draw_events_(pen);
  if (hud_)
    draw_board_(pen);
  if (at_ < kIntro - 2)
    draw_banner_(pen, kLevels[game_.level()].name, kWorlds[kLevels[game_.level()].world].top,
                 std::min(1.0f, float(std::min(at_, kIntro - at_)) / 8));
  if (end_ > 12)
    draw_banner_(pen, "ALL THE GOLD!", kGoldLight, std::min(1.0f, float(end_ - 12) / 8));
  if (circle)
    draw_iris_(pen, cx, cy, radius);
}

// ======================= the style retro =======================

// Four flat colours on black, a line of score, the lines of the tube.
void GoldRunnerEffect::draw_retro_(Pen &pen) {
  constexpr int kLine = 56;  // the first row of the score
  const int u = unit_, floor = hud_ ? kLine : kHeight, ground = (kRows - 1) * cell_;
  if (u > 1) {  // the ground is a line: the view stops there
    const float most = float(kRows * Game::kCloseCell - kHeight), low = float(ground + (hud_ ? 0 : u) - floor);
    top_ = pen::round(game_.eye_y() * low / most);
  }
  std::memset(pen.row(0), 0, size_t(kWidth) * kHeight * 3);
  const auto box = [&](int x, int y, int w, int h, Rgb c) {
    pen.rect(x - left_, y - top_, w, std::min(h, floor - (y - top_)), c);
  };

  uint8_t rows_gone[kRows][kColumns] = {};  // of the bricks, in pixels
  for (int i = 0; i < game_.hole_count(); i++)
    rows_gone[game_.hole(i).y][game_.hole(i).x] = uint8_t(pen::ceil(gone(game_.hole(i), game_.at(), cell_)));
  if (game_.digging())
    rows_gone[game_.runner().y + 1][game_.dig_column()] = uint8_t(pen::ceil(dug(game_.digging(), cell_)));
  const Level &level = kLevels[game_.level()];
  const auto shown = [&](int x, int y) { return x * 8 + y * 3 <= at_ * 9; };  // the level comes from the left
  for (int y = 0; y < kRows - 1; y++) {
    const int top = y * cell_;
    if (top + cell_ <= top_ || top - top_ >= floor)
      continue;
    for (int x = 0; x < kColumns && shown(x, y); x++) {
      const int left = x * cell_;
      if (left + cell_ <= left_ || left - left_ >= kWidth)
        continue;
      const char tile = game_.tile(x, y);
      if (letter(level, x, y) == '#') {
        for (int j = rows_gone[y][x]; j < 7 * u; j++) {
          if (j / u == 3)
            continue;
          if (j / u < 3) {
            box(left, top + j, 7 * u, 1, kRetroBrick);
          } else {
            box(left, top + j, 3 * u, 1, kRetroBrick);
            box(left + 4 * u, top + j, 4 * u, 1, kRetroBrick);
          }
        }
      } else if (tile == 'H') {
        box(left + u, top, u, cell_, kRetroWhite);
        box(left + 6 * u, top, u, cell_, kRetroWhite);
        box(left + 2 * u, top + 2 * u, 4 * u, u, kRetroWhite);
        box(left + 2 * u, top + 6 * u, 4 * u, u, kRetroWhite);
      } else if (tile == '-') {
        box(left, top + u, cell_, u, kRetroWhite);
      }
    }
  }
  for (int i = 0; i < game_.gold_count(); i++) {
    const Game::Gold &gold = game_.gold(i);
    if (gold.taken || !shown(gold.x, gold.y))
      continue;
    box(gold.x * cell_ + 2 * u, gold.y * cell_ + 4 * u, 5 * u, 3 * u, kRetroOrange);
    box(gold.x * cell_ + 3 * u, gold.y * cell_ + 5 * u, 3 * u, u, kRetroWhite);
  }
  const auto flat = [&](uint8_t key, Rgb c) { return key == 'k' && u > 1 ? kBlack : c; };  // the eye and the shoes
  for (int i = 0; i < game_.guard_count(); i++)
    if (!game_.guard(i).away)
      draw_figure_(pen, game_.guard(i), false,
                   [&](uint8_t key, int row) { return flat(key, row < 3 * u ? kRetroWhite : kRetroOrange); });
  draw_figure_(pen, game_.runner(), true, [&](uint8_t key, int) { return flat(key, kRetroWhite); });
  box(left_, ground, kWidth, u, kRetroOrange);

  if (hud_) {
    pen.rect(0, kLine, kWidth, 1, kRetroOrange);
    pen.rect(0, kLine + 1, kWidth, kHeight - kLine - 1, kBlack);
    char text[24];
    const int score = game_.taken() * 250 + (game_.caught() + game_.lost()) * 75 + (end_ > 0 ? 1500 : 0);
    std::snprintf(text, sizeof(text), "SCORE %07d", score);
    pen.text(text, 1, 58, kRetroWhite);
    pen.text("MEN 005", 90, 58, kRetroWhite);
    std::snprintf(text, sizeof(text), "LEVEL %03d", game_.level() + 1);
    pen.text(text, 155, 58, kRetroWhite);
  }
  if (end_ > 24) {  // two curtains
    const int open = int(float(kOutro - end_) * 3.2f);
    pen.rect(0, 0, kWidth / 2 - open, kHeight, kBlack);
    pen.rect(kWidth / 2 + open + 1, 0, kWidth / 2 - open - 1, kHeight, kBlack);
  }
  for (int y = 1; y < kHeight; y += 2)
    pen.veil(0, y, kWidth, 1, kBlack, 72);
}

void register_gold_runner(Registry &registry) { registry.effects().add<GoldRunnerEffect>("gold_runner"); }

}  // namespace megazillo
