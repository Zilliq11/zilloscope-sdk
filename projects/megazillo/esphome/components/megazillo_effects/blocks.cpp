#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "blocks.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "../zilloscope/types.h"
#include "blocks_art.h"
#include "blocks_draws.h"
#include "blocks_scenery.h"
#include "cycles.h"
#include "pen.h"
#include "tour.h"

namespace megazillo {

using namespace zilloscope;
using namespace blocks;
using Game = BlocksGame;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr Rgb kBlack(0, 0, 0);

// Where everything is, by side.
constexpr int kWellLeft[2] = {8, 144}, kWellTop = 2;
constexpr int kNextLeft[2] = {53, 125}, kNextTop = 3, kNextWide = 14, kNextHigh = 11;
constexpr int kAnimalMiddle[2] = {80, 112}, kGround = 62;
constexpr int kBeside = 56;  // the columns on each side of the display where the scenery is darker, behind the wells

constexpr int kStyles = int(sizeof(kLooks) / sizeof(kLooks[0])), kZoo = int(sizeof(kAnimals) / sizeof(kAnimals[0]));
constexpr int kPairs = kZoo * (kZoo - 1) / 2;
static_assert(kStyles == 4 && kSceneryCount == 4 && kPairs >= 3, "a look and a scenery for each name of the options");

// The steps of a game: the title, the players get ready, they start; black at both ends.
constexpr int kTitleEnd = 44, kGoEnd = 80, kFadeIn = 8, kFadeOut = 10;
constexpr int kWinner = 16;  // after the end, the winner's name comes
// The next scenery is painted in the last steps of a game, where little moves: a row a step.
constexpr int kPaint = Game::kSlot - kHeight;

constexpr int part(float k) { return int(k * 256); }  // of a colour, in 256ths

// How the light falls on a block of size x size pixels, at column i and row j: how bright, and how much white in it.
struct Shine {
  float bright, white;
};
Shine shine(int look, int i, int j, int size) {
  const int last = size - 1;
  const bool large = size > 3, first_pixel = !i && !j;
  switch (look) {
    case 0: {  // gems: four facets and a glint
      const bool glint = large ? i == 1 && j == 1 : first_pixel;
      return {i + j < last ? (i > j ? 1.12f : 1.4f) : i > j ? 0.62f : 0.84f, glint ? 0.75f : 0.0f};
    }
    case 1:  // neon: a tube of light around a dark block
      if (!large)
        return {i == 1 && j == 1 ? 0.24f : (i + j) & 1 ? 1.0f : 0.8f, 0};
      if (!i || !j)
        return {1, 0.25f};
      return {i == last || j == last ? 1.0f : i == 1 || j == 1 ? 0.32f : 0.2f, 0};
    case 2: {  // candy: round, a white shine at the top
      if (large && (i == 0 || i == last) && (j == 0 || j == last))
        return {0.5f, 0};
      if (large ? j == 1 && i > 0 && i < last - 1 : first_pixel)
        return {1.08f - 0.34f * float(j) / float(last), 0.8f};
      return {j == last ? 0.66f : 1.08f - 0.34f * float(j) / float(last), 0};
    }
    default:  // wood: bevelled edges, a grain
      if (large && i > 0 && j > 0 && i < last && j < last && (j * 2 + i / 2) % 3 == 0)
        return {0.86f, 0};
      return {j == 0 ? 1.28f : j == last ? 0.6f : i == 0 ? 1.12f : i == last ? 0.76f : 1.0f, 0};
  }
}
void make_block(int look, Rgb c, int size, uint8_t *out) {
  for (int j = 0; j < size; j++)
    for (int i = 0; i < size; i++) {
      const Shine light = shine(look, i, j, size);
      for (const uint8_t channel : {c.r, c.g, c.b}) {
        const float v = float(channel) * light.bright;
        *out++ = fx::channel(v + (255 - v) * light.white);
      }
    }
}

// Letters with a dark edge, x their left; or in the middle of a column.
void words(Pen &pen, const char *text, int x, int y, Rgb c, int scale) {
  constexpr int kAround[5][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {1, 1}};
  for (const auto &by : kAround)
    pen.text(text, x + by[0], y + by[1], kWordEdge, scale);
  pen.text(text, x, y, c, scale);
}
void centred(Pen &pen, const char *text, int middle, int y, Rgb c, int scale) {
  words(pen, text, middle - Pen::text_width(text, scale) / 2, y, c, scale);
}

}  // namespace

BlocksEffect::BlocksEffect(const Params &params)
    : stay_look_(place_of(params, "blocks", {"gems", "neon", "candy", "wood"})),
      stay_scenery_(place_of(params, "scene", {"gems", "neon", "candy", "wood"})), pace_(params) {}

void BlocksEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  begun_ = false;
  shown_scenery_ = coming_scenery_ = made_look_ = -1;
  scenery_.assign(size_t(kWidth) * kHeight * 3, 0);
  coming_.assign(scenery_.size(), 0);
}

// ======================= the games in turn =======================

// The look, the scenery and the two animals: three draws of their own, never the same twice in a row.
BlocksEffect::Cast BlocksEffect::cast_of(uint32_t seed, uint32_t number) {
  Cast cast;
  cast.look = unlike_neighbours(seed, number, 21, kStyles);
  cast.scenery = unlike_neighbours(seed, number, 22, kStyles);
  int pair = unlike_neighbours(seed, number, 23, kPairs), first = 0;
  for (; pair >= kZoo - 1 - first; first++)
    pair -= kZoo - 1 - first;
  const int swapped = int(hash32(seed, number, 24) & 1);
  cast.animals[swapped] = first;
  cast.animals[swapped ^ 1] = first + 1 + pair;
  return cast;
}

BlocksEffect::Cast BlocksEffect::cast_(uint32_t number) const {
  Cast cast = cast_of(seed_, number);
  if (stay_look_ != kTour)
    cast.look = stay_look_;
  if (stay_scenery_ != kTour)
    cast.scenery = stay_scenery_;
  return cast;
}

// The game of this step, as far as it has gone: one step more, or from its beginning for a mirror that joins.
void BlocksEffect::play_(uint64_t step) {
  const uint32_t number = uint32_t(step / Game::kSlot);
  at_ = int(step % Game::kSlot);
  if (!begun_ || number != number_ || game_.at() > at_ + 1)
    begin_(number);
  while (game_.at() <= at_)
    game_.step();
}

void BlocksEffect::begin_(uint32_t number) {
  begun_ = true;
  number_ = number;
  now_ = cast_(number);
  game_.begin(draw_of(seed_, number));
  if (made_look_ != now_.look)
    make_blocks_();
  if (shown_scenery_ != now_.scenery) {
    paint_ahead_(now_.scenery, kHeight);
    std::swap(scenery_, coming_);
    shown_scenery_ = now_.scenery;
    coming_scenery_ = -1;
  }
}

void BlocksEffect::make_blocks_() {
  made_look_ = now_.look;
  const Look &look = kLooks[made_look_];
  for (int kind = 0; kind <= Game::kPieces; kind++)
    make_block(made_look_, look.cells[kind], kCell, blocks_[kind][0]);
  for (int kind = 0; kind < Game::kPieces; kind++)
    make_block(made_look_, look.cells[kind], kSmallCell, small_[kind][0]);
  const Rgb light = pen::scaled(look.well, 1.35f);
  for (int row = 0; row < 2; row++)
    for (int x = 0; x < kWellWide; x++)
      Pen::write(&inside_[row][x * 3], (x / kCell + row) & 1 ? look.well : light);
}

// The first `rows` rows of a scenery that will be shown, those not painted yet: darker behind the wells, with the
// shadow of the animals.
void BlocksEffect::paint_ahead_(int scenery, int rows) {
  if (coming_scenery_ != scenery) {
    coming_scenery_ = scenery;
    painted_ = 0;
  }
  Pen pen(coming_.data());
  for (; painted_ < rows; painted_++) {
    paint_scenery(scenery, painted_, pen.row(painted_));
    pen.veil(0, painted_, kBeside, 1, kNight, part(0.3f));
    pen.veil(kWidth - kBeside, painted_, kBeside, 1, kNight, part(0.3f));
    const int off = painted_ - kGround;
    if (off >= -1 && off <= 1)
      for (const int middle : kAnimalMiddle) {
        const int half = off ? 9 : 10;
        pen.veil(middle - half, painted_, 2 * half + 1, 1, kShadow, part(0.4f));
      }
  }
}

void BlocksEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  play_(pace_.at(elapsed_ms) / kStepMs);
  if (at_ >= kPaint) {
    const int next = cast_(number_ + 1).scenery;
    if (next != shown_scenery_)
      paint_ahead_(next, at_ - kPaint + 1);
  }
  Pen pen(canvas.data());
  std::memcpy(pen.row(0), scenery_.data(), scenery_.size());
  for (int side = 0; side < Game::kSides; side++) {
    draw_well_(pen, side);
    draw_next_(pen, side);
  }
  for (int side = 0; side < Game::kSides; side++)
    draw_animal_(pen, side);
  draw_events_(pen);
  draw_shots_(pen);
  draw_title_(pen);
  draw_winner_(pen);
  if (at_ < kFadeIn)
    pen.veil(0, 0, kWidth, kHeight, kBlack, 256 - at_ * 256 / kFadeIn);
  else if (at_ > Game::kSlot - kFadeOut)
    pen.veil(0, 0, kWidth, kHeight, kBlack, (at_ - (Game::kSlot - kFadeOut)) * 256 / kFadeOut);
}

// ======================= the wells =======================

// A cell of this kind (a piece + 1, or grey), its corner at (x, y) of the display, always inside. white, bright: in
// 256ths.
void BlocksEffect::draw_cell_(Pen &pen, int kind, int x, int y, int white, int bright) const {
  const uint8_t *from = blocks_[kind - 1][0];
  for (int j = 0; j < kCell; j++) {
    uint8_t *to = pen.row(y + j) + x * 3;
    if (!white && bright == 256) {
      for (int i = 0; i < kCell * 3; i++)
        *to++ = *from++;
      continue;
    }
    for (int i = 0; i < kCell * 3; i++) {
      const int v = *from++ * bright >> 8;
      *to++ = uint8_t(v + ((255 - v) * white >> 8));
    }
  }
}

void BlocksEffect::draw_well_(Pen &pen, int side) const {
  constexpr int kDangerous = Game::kRows * 72 / 100;  // rows, a pile higher than that
  const Game::Well &well = game_.well(side);
  const int left = kWellLeft[side] + (well.shake ? (at_ & 1 ? 1 : -1) : 0);
  Rgb frame = kSideColors[side];
  if (well.dead)
    frame = kLost;
  else if (well.height > kDangerous && !game_.over())
    frame = pen::mixed(frame, kDanger, 0.5f + 0.5f * fx::isin(at_ * 16));
  pen.rect(left - 1, kWellTop - 1, kWellWide + 2, 1, frame);
  pen.rect(left - 1, kWellTop + kWellHigh, kWellWide + 2, 1, frame);
  pen.rect(left - 1, kWellTop, 1, kWellHigh, frame);
  pen.rect(left + kWellWide, kWellTop, 1, kWellHigh, frame);
  for (int y = 0; y < kWellHigh; y++)
    std::memcpy(pen.row(kWellTop + y) + left * 3, inside_[y / kCell & 1], sizeof(inside_[0]));

  const int grey = well.dead ? (at_ - well.dead) * 7 / 10 : 0;  // the rows that have lost their colours, from the foot
  for (int y = Game::kRows - well.height; y < Game::kRows; y++) {
    const bool full = well.full >> y & 1;  // it goes from its two ends, white hot at first
    const int white = !full ? 0 : well.flash > 5 ? 256 : well.flash * 256 / 5;
    for (int x = 0; x < Game::kColumns; x++) {
      if (!well.cells[y][x] || (full && std::abs(2 * x - (Game::kColumns - 1)) * 50 > well.flash * 62))
        continue;
      const int kind = Game::kRows - y < grey ? Game::kGrey : well.cells[y][x];
      draw_cell_(pen, kind, left + x * kCell, kWellTop + y * kCell, white, well.dead ? part(0.55f) : 256);
    }
  }
  if (game_.falling(well))
    draw_piece_(pen, well, left);
  if (well.due && !well.dead) {
    const int high = std::min(Game::kRows, well.due) * kCell;
    pen.rect(left + kWellWide + 1, kWellTop + kWellHigh - high, 2, high, kGauge[at_ >> 2 & 1]);
  }
  if (well.four && !well.dead)
    centred(pen, "FOUR!", kWellLeft[side] + kWellWide / 2, 14, at_ >> 2 & 1 ? kWhite : kSideColors[side], 2);
}

// The piece that falls, a mark where it lands, and a trail once it is above its place.
void BlocksEffect::draw_piece_(Pen &pen, const Game::Well &well, int left) const {
  constexpr int kTrail = 9;  // pixels
  const Game::Shape &body = Game::body(well);
  const Rgb c = kLooks[made_look_].cells[well.piece];
  const int landing = Game::landing(well);
  const auto each = [&](int row, const auto &draw) {
    for (int j = std::max(0, -row); j < body.h; j++)
      for (int i = 0; i < body.w; i++)
        if (body.has(i, j))
          draw(left + (well.x + i) * kCell, kWellTop + (row + j) * kCell);
  };
  each(landing, [&](int x, int y) { pen.veil(x, y, kCell, kCell, c, part(0.22f)); });
  if (Game::aimed(well))
    for (int i = 0; i < body.w; i++) {
      const int x = left + (well.x + i) * kCell, top = kWellTop + (well.y + body.top[i]) * kCell;
      for (int k = 1; k < kTrail && top - k >= kWellTop; k++)
        pen.veil(x, top - k, kCell, 1, c, part(0.34f) * (kTrail - k) / kTrail);
    }
  each(well.y, [&](int x, int y) { draw_cell_(pen, well.piece + 1, x, y, part(0.12f)); });
}

// The piece to come, in a box beside the well.
void BlocksEffect::draw_next_(Pen &pen, int side) const {
  const Game::Well &well = game_.well(side);
  pen.veil(kNextLeft[side], kNextTop, kNextWide, kNextHigh, kLooks[made_look_].well, part(0.85f));
  if (well.dead)
    return;
  const Game::Shape &body = Game::shape(well.next, 0);
  const int left = kNextLeft[side] + (kNextWide - body.w * kSmallCell + 1) / 2;
  const int top = kNextTop + (kNextHigh + 1 - body.h * kSmallCell + 1) / 2;
  for (int j = 0; j < body.h * kSmallCell; j++) {
    uint8_t *to = pen.row(top + j) + left * 3;
    for (int i = 0; i < body.w; i++, to += kSmallCell * 3)
      if (body.has(i, j / kSmallCell))
        std::copy_n(small_[well.next][j % kSmallCell], kSmallCell * 3, to);
  }
}

// ======================= the animals =======================

BlocksEffect::Mood BlocksEffect::mood_(int side) const {
  constexpr int kPain = 20, kJoy = 34, kAfraid = 11;  // steps, steps, rows
  if (game_.over())
    return side == game_.winner() ? Mood::GLAD : Mood::OUT;
  bool glad = false;
  for (int i = 0; i < game_.event_count(); i++) {
    const Game::Event &event = game_.event(i);
    if (event.side != side)
      continue;
    if (event.kind == Game::Kind::HIT && at_ - event.at < kPain)
      return Mood::HURT;
    glad |= event.kind == Game::Kind::LINES && event.lines > 1 && at_ - event.at < kJoy;
  }
  return glad ? Mood::GLAD : game_.well(side).height > kAfraid ? Mood::HURT : Mood::CALM;
}

void BlocksEffect::draw_animal_(Pen &pen, int side) const {
  const Animal &animal = kAnimals[now_.animals[side]];
  const Drawing &body = animal.body;
  const Mood mood = mood_(side);
  const bool turned = side == 1, out = mood == Mood::OUT, hurt = mood == Mood::HURT;
  const int shiver = hurt ? (at_ & 2) * 2 - 2 : 0;
  const int hop = mood == Mood::GLAD ? pen::round(5 * std::fabs(fx::isin(at_ * 9)))
                  : hurt             ? 0
                                     : pen::round(0.5f + 0.5f * fx::isin(at_ * 5 + side * 90));
  const int left = kAnimalMiddle[side] - body.w / 2 + shiver, top = kGround - body.h - hop;
  for (int j = std::max(0, -top); j < body.h; j++)
    for (int i = 0; i < body.w; i++) {
      const char key = body.rows[j][turned ? body.w - 1 - i : i];
      if (key == '.')
        continue;
      Rgb c = animal.inks.of[uint8_t(key)];
      if (out) {  // all its colours are gone
        const int grey = (c.r + c.g + c.b) * 51 >> 8;
        c = Rgb(uint8_t(grey), uint8_t(grey), uint8_t(grey * 11 / 10));
      }
      pen.put(left + i, top + j, c);
    }
  for (const Eye &eye : animal.eyes) {
    const int x = left + (turned ? body.w - 1 - eye.x : eye.x), y = top + eye.y;
    if (animal.dark_eyes)
      pen.rect(x - 2, y - 2, 5, 5, out ? kEyeDull : kEyeWhite);
    if (out || hurt) {  // a cross
      for (int k = -1; k <= 1; k++) {
        pen.put(x + k, y + k, kEye);
        pen.put(x + k, y - k, kEye);
      }
    } else if (mood == Mood::GLAD) {
      pen.put(x - 1, y + 1, kEye);
      pen.rect(x, y, 2, 1, kEye);
      pen.put(x + 2, y + 1, kEye);
    } else if ((at_ + side * 37) % 90 < 4) {  // it blinks
      pen.rect(x - 1, y + 1, 3, 1, kEye);
    } else {
      pen.rect(x - 1, y - 1, 3, 3, kEye);
      pen.put(x - 1, y - 1, kGlint);
    }
  }
}

// ======================= what flies =======================

// Sparks where lines go, a ring around the animal that grey lines reach.
void BlocksEffect::draw_events_(Pen &pen) const {
  constexpr int kSparks = 22, kRing = 12;  // steps
  for (int i = 0; i < game_.event_count(); i++) {
    const Game::Event &event = game_.event(i);
    const int age = at_ - event.at, side = event.side;
    if (event.kind == Game::Kind::HIT) {
      if (age < kRing)
        pen.ring(float(kAnimalMiddle[side]), 46, float(4 + age * 2), 2, kBlow, 1 - float(age) / kRing);
      continue;
    }
    if (age >= kSparks)
      continue;
    const float t = float(age), top = float(kWellTop + event.row * kCell);
    for (int k = 0; k < 7 * event.lines; k++) {
      const uint32_t draw = hash32(uint32_t(event.at * 5 + side), uint32_t(k), 3);
      const float across = float(draw % 100) * 0.03f - 1.5f, up = float((draw >> 8) % 100) / 60.0f;
      const float x = float(kWellLeft[side]) + float((draw >> 16) % 100) * 0.01f * kWellWide + across * t;
      pen.put(pen::floor(x), pen::floor(top - up * t + t * t * 0.05f),
              pen::mixed(kSideColors[side], kWhite, float(k & 3) * 0.25f));
    }
  }
}

// Grey lines on their way: a stream of lights along an arc, from the top of a pile to the other animal.
void BlocksEffect::draw_shots_(Pen &pen) const {
  constexpr int kFrom[2] = {50, 142};
  constexpr float kArc = 14;
  for (int n = 0; n < game_.shot_count(); n++) {
    const Game::Shot &shot = game_.shot(n);
    const float x0 = float(kFrom[shot.from]), y0 = float(kWellTop + (Game::kRows - shot.height) * kCell);
    const float x1 = float(kAnimalMiddle[shot.from ^ 1]), y1 = 44;
    for (int i = 0; i < 4 + shot.lines * 3; i++) {
      const float q = (float(at_ - shot.at) - float(i) * 0.7f) / 14.0f;
      if (q < 0 || q > 1)
        continue;
      const float x = x0 + (x1 - x0) * q, y = y0 + (y1 - y0) * q - kArc * 4 * q * (1 - q);
      const Rgb c = pen::mixed(kSideColors[shot.from], kWhite, i ? 0.2f : 0.8f);
      const int size = i ? 2 : 3;
      pen.rect(pen::round(x) - (i ? 0 : 1), pen::round(y) - (i ? 0 : 1), size, size, c);
      pen.glow(x, y, 5, c, 0.3f);
    }
  }
}

// ======================= what is written =======================

void BlocksEffect::draw_title_(Pen &pen) const {
  if (at_ < kTitleEnd) {
    char names[32];
    std::snprintf(names, sizeof(names), "%s VS %s", kAnimals[now_.animals[0]].name, kAnimals[now_.animals[1]].name);
    pen.veil(0, 20, kWidth, 24, kNight, part(0.7f) * std::min(at_, 8) / 8);
    centred(pen, names, kWidth / 2, 27, kTitle, 2);
  } else if (at_ < Game::kStart) {
    centred(pen, "READY", kWidth / 2, 27, kReady, 2);
  } else if (at_ < kGoEnd) {
    centred(pen, "GO!", kWidth / 2, 24, kGo, 3);
  }
}

void BlocksEffect::draw_winner_(Pen &pen) const {
  const int since = at_ - game_.over() - kWinner;
  if (!game_.over() || since <= 0)
    return;
  const int shown = std::min(since, 10), side = game_.winner();
  pen.veil(52, 0, 88, 32, kNight, part(0.6f) * shown / 10);
  centred(pen, kAnimals[now_.animals[side]].name, kWidth / 2, 8, kSideColors[side], 2);
  centred(pen, "WINS", kWidth / 2, 22, kWins, 1);
  for (int i = 0; i < 44; i++) {  // confetti
    const uint32_t draw = hash32(uint32_t(i), 41);
    if (int((draw >> 5) % 100) >= shown * 10)
      continue;
    const float speed = 0.5f + float((draw >> 17) % 50) / 80.0f;
    const float x = float(int(draw % 230) - 20) + 6 * fx::isin(since * 3 + i * 40);
    const float y = fx::wrapf(float((draw >> 9) % 90) + float(since) * speed, 90) - 14;
    pen.rect(pen::round(x), pen::round(y), 2, 1 + ((since + i) >> 2 & 1), kConfetti[i % 5]);
  }
}

void register_blocks(Registry &registry) { registry.effects().add<BlocksEffect>("blocks"); }

}  // namespace megazillo
