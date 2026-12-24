#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "rescue.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../zilloscope/types.h"
#include "../zilloscope_gfx/angle.h"
#include "cycles.h"
#include "pen.h"
#include "rescue_art.h"
#include "rescue_draws.h"
#include "tour.h"

namespace megazillo {

using namespace zilloscope;
using namespace rescue;
using Task = RescueCave::Task;
using Kind = RescueCave::Kind;

namespace {

enum Theme { MINE, GARDEN, ICE, WORKS };
static_assert(kPlaceCount == kPlacesDrawn && WORKS == kPlaceCount - 1, "the colours and the levels of every place");

constexpr Rgb kBlack(0, 0, 0);
constexpr int kNamed = 46;                 // steps of the name of the place
constexpr int kOpens = 48, kOpening = 20;  // when the trapdoor opens, how long it takes
constexpr int kSaid = 20;                  // steps after the last one is home, it is said
constexpr int kFadeIn = 8, kFadeOut = 10;  // steps
// The next picture is painted in the last steps of a level, a few columns a step.
constexpr int kColumnsAStep = 3, kPaint = RescueCave::kSlot - RescueCave::kWide / kColumnsAStep;

constexpr int part(float k) { return int(k * 256); }  // of a colour, in 256ths

// ---- the drawings ----

constexpr int kHatCount = sizeof(kHats) / sizeof(kHats[0]);
struct Wardrobe {
  Inks hats[kHatCount];
};
constexpr Wardrobe make_wardrobe() {
  Wardrobe wardrobe{};
  for (int i = 0; i < kHatCount; i++)
    wardrobe.hats[i] = make_inks(with_hat(kHats[i]).table);
  return wardrobe;
}
constexpr Wardrobe kWardrobe = make_wardrobe();
constexpr Inks kThings = make_inks(kThingInks);

enum Pose { WALK0, WALK1, STAND, WORK0, WORK1, FALL, JOY };
constexpr Drawing kGnome[] = {drawing(kWalk0), drawing(kWalk1), drawing(kStand), drawing(kWork0),
                              drawing(kWork1), drawing(kFall),  drawing(kJoy)};
constexpr Drawing kCanopy = drawing(kParachute), kHome = drawing(kHouse), kIcon = drawing(kSmallHouse),
                  kCharge = drawing(kBomb);
constexpr bool all_as_large() {
  for (const Drawing &pose : kGnome)
    if (pose.w != kGnome[0].w || pose.h != kGnome[0].h)
      return false;
  return true;
}
static_assert(all_as_large(), "every pose of a gnome has the same size");

// A drawing with its middle at x, the row under it at y; turned to the left or not.
void show(Pen &pen, const Drawing &body, int x, int y, const Inks &inks, bool left = false) {
  x -= body.w / 2;
  y -= body.h;
  const int first = std::max(0, -x), last = std::min(int(body.w), Pen::kWidth - x);
  const int bottom = std::min(int(body.h), Pen::kHeight - y);
  if (first >= last)
    return;
  for (int j = std::max(0, -y); j < bottom; j++) {
    const char *keys = body.rows[j];
    uint8_t *q = pen.row(y + j) + (x + first) * 3;
    for (int i = first; i < last; i++, q += 3) {
      const char key = keys[left ? body.w - 1 - i : i];
      if (key != '.')
        Pen::write(q, inks.of[uint8_t(key)]);
    }
  }
}

// Words with a dark edge, in the middle of the display, twice as large.
void title(Pen &pen, const char *text, int y) {
  constexpr int kAround[5][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {1, 1}};
  const int x = (Pen::kWidth - Pen::text_width(text, 2)) / 2;
  for (const auto &by : kAround)
    pen.text(text, x + by[0], y + by[1], kWordEdge, 2);
  pen.text(text, x, y, kTitle, 2);
}

// ---- what the bytes of a picture say ----

// Rock: a tone, then the same ones lighter on an edge under the air, darker under it, darker beside it. Then what lies
// on the rock, the planks, and the air: a tone, then the same ones in the shade of what is over them.
constexpr int kLayers = 16;
constexpr int kCracked = kLayers, kSpeck = 2 * kLayers, kGem = kSpeck + 1, kRockTones = kGem + 3;
constexpr int kLit = kRockTones, kUnder = 2 * kRockTones, kBeside = 3 * kRockTones;  // to add to a tone
constexpr int kTurf = 4 * kRockTones, kBlade = kTurf + 1, kBoard = kTurf + 2, kDarkBoard = kTurf + 3;
constexpr int kAir = kTurf + 4;
constexpr int kSkyRows = 24, kSkyTone = kLayers, kRootTone = kSkyTone + kSkyRows, kAirTones = kRootTone + 1;
constexpr int kTimberTone = kLayers, kTimbers = 4, kPaleTone = kLayers;  // in other places, instead of the sky
constexpr int kShaded = kAirTones;                                      // to add to a tone
static_assert(kAir + 2 * kAirTones <= 256, "a byte for each pixel of the picture");
// The rock of the clockworks: plates, a little uneven, their joints, their rivets.
constexpr int kPlates = 8, kJoint = kPlates, kRivet = kPlates + 1;

// ---- the noise that they are made of ----

template<int cell> struct Ease {
  uint16_t at[cell];
};
template<int cell> constexpr Ease<cell> make_ease() {
  Ease<cell> ease{};
  for (int i = 0; i < cell; i++)
    ease.at[i] = uint16_t(i * i * (3 * cell - 2 * i) * 256 / (cell * cell * cell));
  return ease;
}
// A smooth noise of 0 to 1023 with a point every wide x high pixels, read along a column.
template<int wide, int high> class Weave {
 public:
  Weave(uint32_t grain, int x) : grain_(grain), x_(x) {}
  int at(int y) {
    static constexpr Ease<high> kEase = make_ease<high>();
    const int row = y / high;
    if (row != row_) {
      above_ = row == row_ + 1 ? below_ : RescueCave::noise(grain_, x_, wide, row);
      below_ = RescueCave::noise(grain_, x_, wide, row + 1);
      row_ = row;
    }
    return above_ + ((below_ - above_) * kEase.at[y % high] >> 8);
  }

 private:
  uint32_t grain_;
  int x_, row_{-2}, above_{0}, below_{0};
};

// A column of the picture of a level: the tone of the rock at each row, and of what is behind.
class Column {
 public:
  Column(const RescueCave &cave, int place, int x)
      : place_(place), x_(x), grain_(cave.grain()), sky_(place == GARDEN ? cave.ground(0, x) + 2 : 0),
        rock_(74 + grain_, x), far_(75 + grain_, x), pale_(76 + grain_, x) {}

  int rock(int y, int speckle) {
    if (place_ == WORKS) {
      const int across = x_ % 14, down = y % 8;
      if (!across || !down)
        return kJoint;
      return (across == 2 || across == 12) && (down == 2 || down == 6) ? kRivet : speckle * kPlates >> 10;
    }
    const int gems = kPlaces[place_].gem_count;
    if (gems && ((x_ + 1) & 2) && ((y + 1) & 2)) {
      const uint32_t draw = hash32(grain_, uint32_t(x_ >> 2), uint32_t(y >> 2));
      if (draw % 90 == 0)
        return kGem + int((draw >> 8) % uint32_t(gems));
    }
    const int light = std::clamp(rock_.at(y) * 3 / 2 - 307 + ((speckle - 512) * 358 >> 10), 0, 1023);
    const int tone = (light * (kLayers - 1) + 512) >> 10;
    if (place_ == ICE && (x_ * 10 + y * 6) / 10 % 19 == 0)
      return kCracked + tone;
    return speckle > 998 ? kSpeck : tone;
  }

  int air(int y, int speckle) {
    if (y < sky_)
      return kSkyTone + std::min(y, kSkyRows - 1);
    const int light = std::min(far_.at(y) * 9 / 10 + y * 1024 / 220, 1023);
    const int tone = (light * (kLayers - 1) + 512) >> 10;
    switch (place_) {
      case MINE:
        return x_ % 48 < 3 || (x_ % 48 < 8 && y % 19 == 0) ? kTimberTone + (speckle * kTimbers >> 10) : tone;
      case GARDEN: {
        const int away = x_ % 37 - 14;
        const bool root = std::abs(away) < 4 && std::abs(away * 128 - 3 * fx::isin8(y * 6 + x_ / 37 * 90)) < 102;
        return root ? kRootTone : tone;
      }
      case ICE:
        return pale_.at(y) > 676 ? kPaleTone + tone : tone;
      default:
        return tone;
    }
  }

 private:
  int place_, x_;
  uint32_t grain_;
  int sky_;  // the rows above that one are under the sky
  Weave<9, 5> rock_;
  Weave<13, 8> far_;
  Weave<4, 30> pale_;
};

}  // namespace

RescueEffect::RescueEffect(const Params &params)
    : stay_(place_of(params, "place", {"mine", "garden", "ice", "works"})), hud_(param_bool(params, "hud", true)),
      pace_(params) {}

void RescueEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  shown_ = 0;
  for (Stage &stage : stages_) {
    stage.begun = false;
    stage.picture.assign(size_t(kWidth) * kHeight, 0);
  }
  for (int v = -kWheelReach; v <= kWheelReach; v++)
    for (int u = -kWheelReach; u <= kWheelReach; u++) {
      const int square = u * u + v * v;  // a rim from 5 to 7 pixels, four spokes from 2 on, teeth up to 9
      const Part in = square > 81 || square < 5 ? NOTHING : square > 49 ? TEETH : square > 25 ? RIM : SPOKES;
      wheel_part_[v + kWheelReach][u + kWheelReach] = in;
      wheel_angle_[v + kWheelReach][u + kWheelReach] = uint8_t(bearing_deg(v, u) * 256 / 360);
    }
}

// ======================= the levels in turn =======================

void RescueEffect::prepare_(Stage &stage, uint32_t number) const {
  const Pick pick = level_of(seed_, number, stay_);
  stage.begun = true;
  stage.number = number;
  stage.place = pick.place;
  stage.painted = 0;
  stage.cave.begin(pick.draw);
  stage.aim_x = 30 * 256;
  stage.aim_y = 10 * 256;
  mix_colors_(stage);
}

// The level of this step, as far as it has gone: one step more, or from its beginning for a mirror that joins.
void RescueEffect::play_(uint64_t step) {
  const uint32_t number = uint32_t(step / Cave::kSlot);
  at_ = int(step % Cave::kSlot);
  const auto fits = [&](const Stage &stage) {
    return stage.begun && stage.number == number && stage.cave.at() <= at_ + 1;
  };
  if (!fits(stages_[shown_])) {
    shown_ ^= 1;
    if (!fits(stages_[shown_]))
      prepare_(stages_[shown_], number);
  }
  Stage &stage = stages_[shown_], &next = stages_[shown_ ^ 1];
  while (stage.cave.at() <= at_)
    advance_(stage);
  if (stage.painted < kWidth) {
    paint_(stage, stage.painted, 0, kWidth - 1, kHeight - 1);
    stage.painted = kWidth;
  }
  if (at_ < kPaint)
    return;
  if (!next.begun || next.number != number + 1 || next.cave.at())
    prepare_(next, number + 1);
  const int due = std::min((at_ - kPaint + 1) * kColumnsAStep, kWidth);  // also when the steps go by faster
  if (next.painted < due) {
    paint_(next, next.painted, 0, due - 1, kHeight - 1);
    next.painted = due;
  }
}

void RescueEffect::advance_(Stage &stage) {
  stage.cave.step();
  follow_(stage);
  if (!stage.painted)
    return;  // all of it at once, later
  for (int i = 0; i < stage.cave.dug_count(); i++) {
    const Cave::Box &dug = stage.cave.dug(i);  // a pixel depends on those around it, and on the second one above
    paint_(stage, dug.left - 1, dug.top - 1, dug.right + 1, dug.bottom + 2);
  }
}

// The brackets go to who works, to a bomb that burns, to who is ahead; to the door in the end.
void RescueEffect::follow_(Stage &stage) {
  const Cave &cave = stage.cave;
  int x = cave.door_x(), y = cave.door_y() - 2;
  if (cave.busy() >= 0) {
    x = cave.gnome(cave.busy()).x;
    y = cave.gnome(cave.busy()).y;
  } else {
    int best = -1;
    for (int i = 0; i < cave.gnome_count(); i++) {
      const Cave::Gnome &gnome = cave.gnome(i);
      if (gnome.home)
        continue;
      const bool back = gnome.floor & 1;  // that floor is walked to the left
      const int ahead = gnome.dir == (back ? -1 : 1) ? 30 : 0;
      const int so_far = gnome.floor * 1000 + (back ? kWidth - gnome.x : gnome.x) + ahead;
      if (so_far > best) {
        best = so_far;
        x = gnome.x;
        y = gnome.y;
      }
    }
    for (int i = cave.bomb_count() - 1; i >= 0; i--)
      if (!cave.bomb(i).blown) {
        x = cave.bomb(i).x;
        y = cave.bomb(i).y;
      }
  }
  constexpr int kMost = 5 * 256;  // a step
  stage.aim_x += std::clamp((x * 256 - stage.aim_x) * 31 / 256, -kMost, kMost);
  stage.aim_y += std::clamp(((y - 4) * 256 - stage.aim_y) * 31 / 256, -kMost, kMost);
}

// The corner of the picture in this frame: a blast shakes it.
void RescueEffect::shake_() {
  constexpr int kShakes = 12;  // steps
  const Cave &cave = stages_[shown_].cave;
  left_ = top_ = 0;
  for (int i = 0; i < cave.bomb_count(); i++) {
    const int since = at_ - cave.bomb(i).blown;
    if (!cave.bomb(i).blown || since >= kShakes)
      continue;
    const float jolt = float(kShakes - since) * 0.2f;
    left_ = pen::round(jolt * fx::isin(at_ * 90));
    top_ = pen::round(jolt * fx::isin(at_ * 71 + 30));
  }
}

// ======================= the picture =======================

void RescueEffect::mix_colors_(Stage &stage) {
  const Place &place = kPlaces[stage.place];
  Rgb rock[kRockTones] = {}, air[kAirTones] = {};
  for (int i = 0; i < kLayers; i++) {
    const float light = float(i) / (kLayers - 1);
    rock[i] = pen::mixed(place.rock[0], place.rock[1], light);
    rock[kCracked + i] = pen::mixed(rock[i], kCrack, 0.35f);
    air[i] = pen::mixed(place.back[0], place.back[1], light);
  }
  rock[kSpeck] = place.rock[2];
  for (int i = 0; i < place.gem_count; i++)
    rock[kGem + i] = place.gems[i];
  if (stage.place == WORKS) {
    for (int i = 0; i < kPlates; i++)
      rock[i] = pen::scaled(place.rock[1], 0.92f + 0.1f * (float(i) + 0.5f) / kPlates);
    rock[kJoint] = pen::scaled(place.rock[1], 0.62f);
    rock[kRivet] = pen::scaled(place.rock[1], 1.45f);
  }
  if (stage.place == MINE)
    for (int i = 0; i < kTimbers; i++)
      air[kTimberTone + i] = pen::scaled(kTimber, 0.55f + 0.25f * (float(i) + 0.5f) / kTimbers);
  if (stage.place == GARDEN) {
    for (int y = 0; y < kSkyRows; y++)
      air[kSkyTone + y] = pen::mixed(kSky[0], kSky[1], std::min(1.0f, float(y) / 20));
    air[kRootTone] = kRoot;
  }
  if (stage.place == ICE)
    for (int i = 0; i < kLayers; i++)
      air[kPaleTone + i] = pen::mixed(air[i], kPaleIce, 0.3f);

  Rgb *palette = stage.palette;
  for (int i = 0; i < kRockTones; i++) {
    palette[i] = rock[i];
    palette[kLit + i] = pen::mixed(rock[i], place.rock[2], 0.7f);
    palette[kUnder + i] = pen::scaled(rock[i], 0.55f);
    palette[kBeside + i] = pen::scaled(rock[i], 0.75f);
  }
  palette[kTurf] = place.top[0];
  palette[kBlade] = place.top[1];
  palette[kBoard] = kPlank;
  palette[kDarkBoard] = kPlankDark;
  for (int i = 0; i < kAirTones; i++) {
    palette[kAir + i] = air[i];
    palette[kAir + kShaded + i] = pen::scaled(air[i], 0.62f);
  }
}

// Some pixels of the picture, both ends included: they follow from the cave as it is now, and as it was at the start.
void RescueEffect::paint_(Stage &stage, int left, int top, int right, int bottom) {
  const Cave &cave = stage.cave;
  left = std::max(left, 0);
  top = std::max(top, 0);
  right = std::min(right, kWidth - 1);
  bottom = std::min(bottom, kHeight - 1);
  for (int x = left; x <= right; x++) {
    Column column(cave, stage.place, x);
    uint8_t *q = &stage.picture[size_t(top * kWidth + x)];
    for (int y = top; y <= bottom; y++, q += kWidth) {
      const int speckle = int(mix32(uint32_t(y << 8 | x) + 0x9e3779b9u) & 1023);
      if (!cave.solid(x, y)) {
        const bool shade = cave.solid(x, y - 1) || (x > 0 && cave.solid(x - 1, y - 1));
        *q = uint8_t(kAir + column.air(y, speckle) + (shade ? kShaded : 0));
        continue;
      }
      if (!cave.was_solid(x, y)) {
        *q = x % 4 ? kBoard : kDarkBoard;
        continue;
      }
      // Something lies on the rock where the air was over it from the start, not where somebody has dug.
      if (!cave.solid(x, y - 1)) {
        *q = uint8_t(y > 1 && !cave.was_solid(x, y - 1) ? kBlade : kLit + column.rock(y, speckle));
        continue;
      }
      if (y > 2 && !cave.solid(x, y - 2) && !cave.was_solid(x, y - 2) && speckle < 563) {
        *q = kTurf;
        continue;
      }
      const int edge = !cave.solid(x, y + 1)                                ? kUnder
                       : !cave.solid(x - 1, y) || !cave.solid(x + 1, y)     ? kBeside
                                                                            : 0;
      *q = uint8_t(column.rock(y, speckle) + edge);
    }
  }
}

void RescueEffect::draw_ground_(Pen &pen) const {
  const Stage &stage = stages_[shown_];
  const int first = std::max(0, -left_), last = std::min(kWidth, kWidth - left_);
  for (int y = 0; y < kHeight; y++) {
    const uint8_t *row = &stage.picture[size_t(std::clamp(y + top_, 0, kHeight - 1) * kWidth)];
    const uint8_t *from = row + first + left_;
    uint8_t *q = pen.row(y) + first * 3;
    for (int x = first; x < last; x++, q += 3)
      Pen::write(q, stage.palette[*from++]);
    if (first > 0)
      pen.span(0, first - 1, y, stage.palette[row[0]]);
    if (last < kWidth)
      pen.span(last, kWidth - 1, y, stage.palette[row[kWidth - 1]]);
  }
}

// ======================= what is behind =======================

template<typename Draw> void RescueEffect::behind_(Pen &pen, int x, int y, int reach, const Draw &draw) const {
  const std::vector<uint8_t> &picture = stages_[shown_].picture;
  const int left = std::max({x - reach, 0, left_}), right = std::min({x + reach, kWidth - 1, kWidth - 1 + left_});
  const int bottom = std::min({y + reach, kHeight - 1, kHeight - 1 + top_});
  for (int j = std::max({y - reach, 0, top_}); j <= bottom; j++) {
    const uint8_t *tone = &picture[size_t(j * kWidth + left)];
    uint8_t *q = pen.row(j - top_) + (left - left_) * 3;
    for (int i = left; i <= right; i++, q += 3)
      if (*tone++ >= kAir)
        draw(q, i - x, j - y);
  }
}

// The lamps of the mine, that flicker: (1 - d^2 / r^2)^2 of their light, by the squared distance.
constexpr int kLampReach = 13;
struct Falloff {
  uint8_t at[kLampReach * kLampReach];
};
constexpr Falloff make_falloff() {
  constexpr int kSquare = kLampReach * kLampReach, kMiddle = part(0.45f);
  Falloff light{};
  for (int i = 0; i < kSquare; i++)
    light.at[i] = uint8_t((kSquare - i) * (kSquare - i) * kMiddle / (kSquare * kSquare));
  return light;
}
constexpr Falloff kLampFall = make_falloff();

void RescueEffect::draw_lamps_(Pen &pen) const {
  const Stage &stage = stages_[shown_];
  for (int floor = 0; floor < Cave::kFloors; floor++)
    for (int x = 26 + floor * 17; x < kWidth - 10; x += 48) {
      const int y = floor ? stage.cave.ground(floor - 1, x) + 9 : 5;
      if (stage.picture[size_t(y * kWidth + x)] < kAir)
        continue;
      const int light = part(0.85f) + pen::round(38.4f * fx::isin(at_ * 9 + x * 30));
      behind_(pen, x, y, kLampReach - 1, [light](uint8_t *q, int u, int v) {
        const int square = u * u + v * v;
        if (square < kLampReach * kLampReach)
          Pen::light(q, kLampLight, kLampFall.at[square] * light >> 8);
      });
      pen.rect(x - left_ - 1, y - top_ - 1, 2, 2, kLamp);
    }
}

void RescueEffect::draw_clouds_(Pen &pen) const {
  constexpr struct {
    int x, y;
    float r;
  } kPuffs[] = {{0, 0, 3}, {4, -1, 3.6f}, {9, 0, 3}};
  const Stage &stage = stages_[shown_];
  for (int i = 0; i < 4; i++) {
    const float x = fx::wrapf(float(i * 71) + float(at_) * 0.09f, float(kWidth + 40)) - 20 - float(left_);
    const float y = float(4 + i * 5 % 8 - top_);
    for (const auto &puff : kPuffs)
      Pen::rows_of_disc(x + float(puff.x), y + float(puff.y), puff.r, [&](int row, int left, int right) {
        const uint8_t *tones = &stage.picture[size_t(std::clamp(row + top_, 0, kHeight - 1) * kWidth)];
        for (int column = left; column <= right; column++)
          if (tones[std::clamp(column + left_, 0, kWidth - 1)] >= kAir)
            Pen::blend(pen.at(column, row), kCloud, part(0.6f));
      });
  }
}

void RescueEffect::draw_glitter_(Pen &pen) const {
  for (int i = 0; i < 14; i++) {
    const float light = fx::isin(at_ * 3 + i * 50);
    if (light <= 0.8f)
      continue;
    const uint32_t draw = hash32(uint32_t(i), 31);
    const int x = int(draw % uint32_t(kWidth)) - left_, y = int((draw >> 9) % 60) - top_, k = part(light);
    pen.add(x, y, kGlitter, k);
    pen.add(x + 1, y, kGlitterLight, k / 2);
    pen.add(x - 1, y, kGlitterLight, k / 2);
    pen.add(x, y + 1, kGlitterLight, k / 2);
    pen.add(x, y - 1, kGlitterLight, k / 2);
  }
}

void RescueEffect::draw_wheels_(Pen &pen) const {
  constexpr int kTurn = 2560;  // tenths of a step of the table: ten teeth
  for (int i = 0; i < 5; i++) {
    const int turned = (i & 1 ? at_ * 12 : 200 * kTurn - at_ * 12) % kTurn;
    behind_(pen, 30 + i * 44, 12 + i * 23 % 44, kWheelReach, [&](uint8_t *q, int u, int v) {
      const Part in = Part(wheel_part_[v + kWheelReach][u + kWheelReach]);
      if (in == NOTHING)
        return;
      const int angle = wheel_angle_[v + kWheelReach][u + kWheelReach] * 10 + turned;
      if (in == RIM || (in == TEETH ? angle % 256 < 130 : angle % 640 <= 140))
        Pen::blend(q, kWheel, part(0.36f));
    });
  }
}

void RescueEffect::draw_water_(Pen &pen) const {
  const Stage &stage = stages_[shown_];
  const Place &place = kPlaces[stage.place];
  Rgb tints[16];
  for (int i = 0; i < 16; i++)
    tints[i] = pen::mixed(place.water[0], place.water[1], 0.04f + 0.28f * float(i) / 15);
  for (int i = 0; i < stage.cave.pool_count(); i++) {
    const Cave::Pool &pool = stage.cave.pool(i);
    for (int x = pool.x; x < pool.x + pool.w; x++) {
      const int top = pool.y + (fx::isin(x * 9 + at_ * 4) > 0.3f);
      pen.put(x - left_, top - top_, place.water[1]);
      for (int y = top + 1; y < pool.y + pool.h; y++)
        pen.put(x - left_, y - top_, tints[int(fx::isin(x * 14 + y * 30 + at_ * 3) * 7.5f + 7.5f)]);
      if (stage.place == WORKS && hash32(uint32_t(x), uint32_t(at_ >> 3)) % 40 == 0)  // it boils
        pen.put(x - left_, top - 2 - (at_ >> 1 & 3) - top_, place.water[1]);
    }
  }
}

// ======================= what stands there =======================

void RescueEffect::draw_trapdoor_(Pen &pen) const {
  constexpr int kHalf = 8, kLong = 7;
  const int x = Cave::kHatch - left_, y = -top_;
  pen.rect(x - kHalf, y, 2 * kHalf, 1, kFrame);
  pen.rect(x - kHalf, y + 1, 2 * kHalf, 1, kFrameDark);
  const float open = 64 * fx::smoothstep(std::clamp(float(at_ - kOpens) / kOpening, 0.0f, 1.0f));
  const float across = fx::wave(64 - open), down = fx::wave(open);
  for (const int side : {-1, 1})
    for (int i = 0; i < kLong; i++) {
      const float away = float(side) * (float(kLong) - float(i) * across);
      pen.put(x + pen::round(away), y + 2 + pen::round(float(i) * down), kLeaf);
    }
}

void RescueEffect::draw_house_(Pen &pen) const {
  const Cave &cave = stages_[shown_].cave;
  const int x = cave.door_x() - left_, y = cave.door_y() - top_;
  show(pen, kHome, x, y, kThings);
  pen.glow(float(x), float(y - 4), 11, kHouseLight, 0.35f + 0.1f * fx::isin(at_ * 8));
  bool welcome = false;
  for (int i = 0; i < cave.gnome_count(); i++)
    welcome |= cave.gnome(i).home && at_ - cave.gnome(i).home < 6;
  if (welcome)
    pen.glow(float(x), float(y - 4), 14, kWelcome, 0.5f);
}

void RescueEffect::draw_bomb_(Pen &pen, const Cave::Bomb &bomb) const {
  const int x = bomb.x - left_, y = bomb.y - top_, top = y - kCharge.h;
  const float left = 2 * (1 - float(at_ - bomb.at) / Cave::kFuse);  // pixels of the fuse
  show(pen, kCharge, x, y, kThings);
  const int high = 1 + pen::round(left);
  pen.rect(x, top - high, 1, high, kFuse);
  pen.glow(float(x), float(top) - 1 - left, 3.4f, kSpark[at_ >> 1 & 1], 0.9f);
}

void RescueEffect::draw_gnome_(Pen &pen, int number) const {
  constexpr int kInside = 10;  // steps to go in at the door
  const Cave &cave = stages_[shown_].cave;
  const Cave::Gnome &gnome = cave.gnome(number);
  const int x = gnome.x - left_, high = kGnome[0].h;
  int y = gnome.y - top_;
  Pose pose = gnome.walked >> 2 & 1 ? WALK1 : WALK0;
  const bool holds = gnome.job >= 0 && cave.job(gnome.job).task == Task::HOLD;
  if (gnome.home) {
    const int since = at_ - gnome.home;
    if (since > kInside)
      return;
    y -= pen::round(3 * fx::wave(float(since) * 128 / kInside));
    pose = JOY;
  } else if (gnome.falls) {
    pose = FALL;
  } else if (gnome.job >= 0) {
    pose = holds ? STAND : (at_ - gnome.since) >> 2 & 1 ? WORK1 : WORK0;
  }
  if (gnome.falls && gnome.fallen > Cave::kGlide)
    show(pen, kCanopy, x, y - high + 1, kWardrobe.hats[(number + 2) % kHatCount]);
  show(pen, kGnome[pose], x, y, kWardrobe.hats[number % kHatCount], gnome.dir < 0);
  if (holds && at_ >> 3 & 1)
    pen.rect(x, y - high - 4, 1, 3, kStop);
}

// ======================= what happens =======================

void RescueEffect::draw_event_(Pen &pen, const Cave::Event &event) const {
  const int age = at_ - event.at, x = event.x - left_, y = event.y - top_;
  const float t = float(age);
  if (event.kind == Kind::BLAST)
    draw_blast_(pen, event, age);
  if (event.kind == Kind::CRUMBS && age < 22)
    for (int i = 0; i < event.size; i++) {
      const uint32_t draw = hash32(uint32_t(i), uint32_t(event.at), uint32_t(event.x));
      const float side = float(draw % 100) * 0.01f - 0.5f, up = 0.35f + float((draw >> 8) % 60) * 0.007f;
      pen.put(x + pen::round(side * t * 0.9f), y - pen::round(up * t - 0.05f * t * t),
              kPlaces[stages_[shown_].place].rock[(draw >> 16) % 3]);
    }
  if (event.kind == Kind::LANDING && age < 9)
    for (const int side : {-1, 1})
      if (uint8_t *q = pen.at(x + side * (3 + age / 2), y - 1))
        Pen::blend(q, kDust, part(0.6f) * (9 - age) / 9);
}

void RescueEffect::draw_blast_(Pen &pen, const Cave::Event &blast, int age) const {
  constexpr int kBurns = 27, kDebris = 48;  // steps
  const float x = float(blast.x - left_), y = float(blast.y - top_), r = float(blast.size), t = float(age);
  const uint32_t at = uint32_t(blast.at);
  if (age < 4)
    pen.disc(x, y, r * (0.7f + t * 0.12f), kFlash[age >> 1]);
  if (age >= 3 && age < 3 + kBurns) {
    const float heat = 1 - float(age - 3) / kBurns;
    pen.glow(x, y, r * 2, kBlastLight, 0.7f * heat);
    const int thick = std::min(256, part(heat * 1.8f));
    for (uint32_t i = 0; i < 12; i++) {
      constexpr float kSizes[3] = {1, 0.72f, 0.38f};
      const uint32_t draw = hash32(i, at);
      const float away = r * (0.2f + float(draw % 80) * 0.01f) * (0.7f + t * 0.02f);
      const int angle = int(draw & 255);
      const float cx = x + fx::icos(angle) * away, cy = y + fx::isin(angle) * away * 0.7f - t * 0.1f;
      const float size = r * 0.36f * (0.4f + heat * 0.8f);
      const int cooled = age + int(i % 5);
      const Rgb(&smoke)[3] = kSmoke[cooled < 8 ? 0 : cooled < 14 ? 1 : cooled < 21 ? 2 : 3];
      for (int k = 0; k < 3; k++)
        Pen::rows_of_disc(cx - size * (1 - kSizes[k]) * 0.4f, cy - size * (1 - kSizes[k]) * 0.5f, size * kSizes[k],
                          [&](int row, int left, int right) {
                            pen.veil(left, row, right - left + 1, 1, smoke[k], thick);
                          });
    }
  }
  if (age >= kDebris)
    return;
  for (uint32_t i = 0; i < 26; i++) {
    const uint32_t draw = hash32(i, at, 5);
    const float side = float(draw % 100) * 0.01f - 0.5f, up = 0.8f + float((draw >> 8) % 100) * 0.0125f;
    pen.put(pen::round(x + side * 3 * t), pen::round(y - (up * t - 0.036f * t * t)),
            kPlaces[stages_[shown_].place].rock[(draw >> 16) % 3]);
  }
}

// ======================= what is written =======================

// How many are home, and the brackets around who works or is ahead.
void RescueEffect::draw_hud_(Pen &pen) const {
  constexpr int kLeft = kWidth - 41;
  const Stage &stage = stages_[shown_];
  const Cave &cave = stage.cave;
  pen.veil(kLeft, 1, 40, 8, kBand, part(0.66f));
  show(pen, kIcon, kLeft + 6, 8, kThings);
  char home[12];
  std::snprintf(home, sizeof(home), "%d/%d", cave.home(), int(Cave::kCrowd));
  pen.text(home, kLeft + 38 - Pen::text_width(home), 2, cave.end() ? kCountAll : kCount);
  if (!cave.gnome_count() || cave.end())
    return;
  const bool works = cave.busy() >= 0;
  const int since = works ? at_ - cave.gnome(cave.busy()).since : 14;
  const int x = ((stage.aim_x + 128) >> 8) - left_, y = ((stage.aim_y + 128) >> 8) - top_;
  const int away = 6 + (since < 14 ? (14 - since) / 2 : 0);  // they close on who has just been given a job
  for (const int side : {-1, 1})
    for (const int end : {-1, 1})
      for (int i = 0; i < 5; i++) {  // three pixels each way from the corner
        const int across = i < 3 ? away - i : away, along = i < 3 ? away : away - i + 2;
        if (uint8_t *q = pen.at(x + side * across, y + end * along))
          Pen::blend(q, works ? kBracketBusy : kBracket, part(0.85f));
      }
}

// The name of the place, then that they are all home.
void RescueEffect::draw_words_(Pen &pen) const {
  if (at_ < kNamed) {
    const int shown = std::min({at_, kNamed - at_, 8});
    pen.veil(0, 20, kWidth, 23, kBand, part(0.72f) * shown / 8);
    if (shown > 4)
      title(pen, kPlaces[stages_[shown_].place].name, 27);
  }
  const int end = stages_[shown_].cave.end(), since = at_ - end - kSaid;
  if (!end || since <= 0)
    return;
  const int shown = std::min(since, 10);
  pen.veil(0, 15, kWidth, 34, kBand, part(0.74f) * shown / 10);
  if (shown <= 5)
    return;
  title(pen, "EVERYBODY HOME!", 19);
  for (int i = 0; i < Cave::kCrowd; i++) {
    const int hop = pen::round(3 * std::fabs(fx::isin(at_ * 7 + i * 24)));
    show(pen, kGnome[(at_ + i * 5) >> 2 & 1 ? JOY : STAND], kWidth / 2 - Cave::kCrowd * 4 + i * 8 + 4, 45 - hop,
         kWardrobe.hats[i % kHatCount]);
  }
}

void RescueEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  play_(pace_.at(elapsed_ms) / kStepMs);
  if (at_ == 0) {  // all black: the time to raise a cave, for a display that starts
    canvas.clear();
    return;
  }
  const Stage &stage = stages_[shown_];
  const Cave &cave = stage.cave;
  Pen pen(canvas.data());
  shake_();
  draw_ground_(pen);
  if (stage.place == MINE)
    draw_lamps_(pen);
  else if (stage.place == GARDEN)
    draw_clouds_(pen);
  else if (stage.place == ICE)
    draw_glitter_(pen);
  else
    draw_wheels_(pen);
  draw_water_(pen);
  draw_trapdoor_(pen);
  draw_house_(pen);
  for (int i = 0; i < cave.bomb_count(); i++)
    if (!cave.bomb(i).blown)
      draw_bomb_(pen, cave.bomb(i));
  for (int i = 0; i < cave.gnome_count(); i++)
    draw_gnome_(pen, i);
  for (int i = 0; i < cave.event_count(); i++)
    draw_event_(pen, cave.event(i));
  if (hud_)
    draw_hud_(pen);
  draw_words_(pen);
  if (at_ < kFadeIn)
    pen.veil(0, 0, kWidth, kHeight, kBlack, 256 - at_ * 256 / kFadeIn);
  else if (at_ > Cave::kSlot - kFadeOut)
    pen.veil(0, 0, kWidth, kHeight, kBlack, (at_ - (Cave::kSlot - kFadeOut)) * 256 / kFadeOut);
}

void register_rescue(Registry &registry) { registry.effects().add<RescueEffect>("rescue"); }

}  // namespace megazillo
