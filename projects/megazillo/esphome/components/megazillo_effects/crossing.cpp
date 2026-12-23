#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "crossing.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../zilloscope/types.h"
#include "crossing_art.h"
#include "crossing_draws.h"
#include "cycles.h"
#include "pen.h"
#include "tour.h"

namespace megazillo {

using namespace zilloscope;
using namespace crossing;
using Round = CrossingRound;
using Ground = Round::Ground;
static_assert(kPlaceCount == 4, "a place for each name of the option");

namespace {

constexpr int kWide = Round::kWide, kSpan = Round::kSpan, kLast = Round::kLanes - 1;
constexpr Rgb kBlack(0, 0, 0);

constexpr int part(float k) { return int(k * 256); }  // of a colour, in 256ths
constexpr int middle_of(int lane) { return lane * kWide + kWide / 2; }

// The steps of a round: the name of the place, black at both ends. The first ones are all black: a display that starts
// has its first ground to paint then.
constexpr int kTitleEnd = 48, kDark = 4, kFadeIn = 8, kFadeOut = 10;
constexpr int kAllHomeAfter = 26;  // the last one is home, then it is said
// The next ground is painted in the last steps of a round, a few columns a step.
constexpr int kColumnsAStep = 3, kPaint = Round::kSlot - Round::kLanes * kWide / kColumnsAStep;

// The light of a lamp by the squared distance, in 256ths: (1 - d^2 / r^2)^2.
constexpr int kLampReach = 18;  // pixels
struct Falloff {
  uint8_t at[kLampReach * kLampReach];
};
constexpr Falloff make_falloff() {
  constexpr int kSquare = kLampReach * kLampReach, kMiddle = part(0.6f);
  Falloff light{};
  for (int q = 0; q < kSquare; q++)
    light.at[q] = uint8_t((kSquare - q) * (kSquare - q) * kMiddle / (kSquare * kSquare));
  return light;
}
constexpr Falloff kLampLight = make_falloff();

// Distances in 16ths of a pixel, for the ripples.
constexpr int kRippleReach = 13;  // pixels
struct Distances {
  uint8_t at[kRippleReach + 1][kRippleReach + 1];
};
constexpr Distances make_distances() {
  Distances far{};
  for (int y = 0; y <= kRippleReach; y++)
    for (int x = 0; x <= kRippleReach; x++) {
      const int square = (x * x + y * y) * 256;
      int root = 0;
      while ((root + 1) * (root + 1) <= square)
        root++;
      far.at[y][x] = uint8_t(std::min(root, 255));
    }
  return far;
}
constexpr Distances kFar = make_distances();

void letters_with_edge(Pen &pen, const char *text, int y, Rgb c, int scale) {
  constexpr int kAround[5][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {1, 1}};
  const int x = (Pen::kWidth - Pen::text_width(text, scale)) / 2;
  for (const auto &by : kAround)
    pen.text(text, x + by[0], y + by[1], kWordEdge, scale);
  pen.text(text, x, y, c, scale);
}

// ======================= the ground: painted once a round =======================

// A draw in thousandths for a pixel of a lane.
int grain(uint32_t kind, int along, int across) {
  return int(hash32(60 + kind, uint32_t(along), uint32_t(across)) % 1000);
}
Rgb shaded(Rgb c, int thousandths) { return pen::scaled(c, float(thousandths) * 0.001f); }

// The colour of the ground at a pixel of a lane; across: 0 on the side of the next lane.
Rgb ground_color(const Round &round, int index, int along, int across) {
  const Place &place = kPlaces[round.place()];
  const Ground ground = round.lane(index).ground;
  switch (ground) {
    case Ground::SOIL: {
      if (index == kLast && across > kWide - 4)
        return kFinish[(along / 2 + across) >> 1 & 1];
      const Rgb soil = place.soil[(along / kWide + index) & 1];
      const int draw = grain(0, along, across * 7 + index * 31);
      if (place.paved)
        return shaded(soil, along % kWide == 0 || across == 0 ? 740 : 960 + draw * 80 / 1000);
      if (place.blooms && draw > 985)
        return place.bloom[hash32(uint32_t(along), uint32_t(across), uint32_t(index)) % uint32_t(place.blooms)];
      return draw < 140 ? shaded(soil, 860) : draw > 900 ? shaded(soil, 1100) : soil;
    }
    case Ground::ROAD: {
      const Rgb road = shaded(place.road, 950 + grain(1, along, across + index * 40) / 10);
      if (!place.lined)
        return across == 3 || across == 4 || across == 8 || across == 9 ? shaded(road, 820) : road;
      if (across == 0 && round.lane(index + 1).ground == Ground::ROAD)
        return along % 16 < 8 ? place.line : road;
      const bool edge = across == 0 || (across == kWide - 1 && round.lane(index - 1).ground != Ground::ROAD);
      return edge ? shaded(place.line, 620) : road;
    }
    case Ground::RAILS:
      if (across == 3 || across == 9)
        return kRail;
      if (across == 4 || across == 10)
        return kRailSide;
      if (along % 5 < 2 && across > 0 && across < kWide - 1)
        return kSleeper;
      return shaded(place.ballast, 860 + grain(2, along, across) * 260 / 1000);
    default:
      return kBlack;  // water: another one at each step
  }
}

// Some columns of the ground, and nothing outside them.
class Columns {
 public:
  Columns(uint8_t *pixels, int left, int right) : pixels_(pixels), left_(left), right_(right) {}

  uint8_t *at(int x, int y) {
    return x < left_ || x >= right_ || y < 0 || y >= Pen::kHeight ? nullptr : pixels_ + (y * Pen::kWidth + x) * 3;
  }
  void put(float x, float y, Rgb c) {
    if (uint8_t *q = at(pen::floor(x), pen::floor(y)))
      Pen::write(q, c);
  }
  // Calls draw(pixel) for each pixel of a disc.
  template<typename Draw> void disc(float cx, float cy, float r, const Draw &draw) {
    const int left = std::max(left_, pen::ceil(cx - r)), right = std::min(right_ - 1, pen::floor(cx + r));
    const int bottom = std::min(Pen::kHeight - 1, pen::floor(cy + r));
    for (int y = std::max(0, pen::ceil(cy - r)); y <= bottom; y++)
      for (int x = left; x <= right; x++) {
        const float dx = float(x) - cx, dy = float(y) - cy;
        if (dx * dx + dy * dy <= r * r)
          draw(pixels_ + (y * Pen::kWidth + x) * 3);
      }
  }
  void disc(float cx, float cy, float r, Rgb c) {
    disc(cx, cy, r, [c](uint8_t *q) { Pen::write(q, c); });
  }

 private:
  uint8_t *pixels_;
  int left_, right_;
};

void paint_tree(Columns &columns, Tree tree, int across, int along) {
  constexpr float kRadius = kWide * 0.48f;
  const float x = float(across), y = float(along);
  if (tree == Tree::LAMP) {
    for (int i = 0; i < 4; i++)
      columns.put(float(across - 1 + (i & 1)), float(along - 1 + (i >> 1)), kLamp);
    return;
  }
  columns.disc(x + 1, y + 2, kRadius, [](uint8_t *q) { Pen::blend(q, kTreeShade, part(0.36f)); });
  switch (tree) {
    case Tree::FIR:
      for (int k = 0; k < 3; k++)
        columns.disc(x - float(k) * 0.4f, y - float(k) * 0.6f, kRadius * (1 - float(k) * 0.32f), kFir[k]);
      break;
    case Tree::PALM:  // seven leaves that bend, light on one side
      for (int k = 0; k < 7; k++)
        for (int z = 0; z < 8; z++) {
          const float far = float(z), turn = float(k) * 36.6f + fx::wave(y * 9) * 5 + far * 1.5f;
          const float dx = fx::wave(turn + 64) * far, dy = fx::wave(turn) * far;
          columns.put(x + dx, y + dy, pen::scaled(kPalm[k & 1], 1.1f - far * 0.05f));
          columns.put(x + dx + 0.7f, y + dy, pen::scaled(kPalm[k & 1], 0.8f));
        }
      break;
    default:
      columns.disc(x, y, kRadius, kRoundTree[0]);
      columns.disc(x - kRadius * 0.12f, y - kRadius * 0.16f, kRadius * 0.76f, kRoundTree[1]);
      columns.disc(x - kRadius * 0.26f, y - kRadius * 0.32f, kRadius * 0.4f, kRoundTree[2]);
  }
}

// The glow of a lamp on some columns, added to that of the others.
void paint_glow(uint8_t *light, int left, int right, int across, int along) {
  left = std::max(left, across - kLampReach + 1);
  right = std::min(right, across + kLampReach);
  for (int y = std::max(0, along - kLampReach + 1); y < std::min(kSpan, along + kLampReach); y++)
    for (int x = left; x < right; x++) {
      const int square = (x - across) * (x - across) + (y - along) * (y - along);
      if (square < kLampReach * kLampReach) {
        uint8_t *q = light + y * Pen::kWidth + x;
        *q = uint8_t(std::min(255, *q + kLampLight.at[square]));
      }
    }
}

// The columns `left` to `right` - 1 of the ground of a round, with its trees. light: the glow of the lamps, or null.
void paint_columns(const Round &round, int left, int right, uint8_t *pixels, uint8_t *light) {
  const Place &place = kPlaces[round.place()];
  for (int y = 0; y < kSpan; y++)
    for (int x = left; x < right; x++)
      Pen::write(pixels + (y * Pen::kWidth + x) * 3, ground_color(round, x / kWide, y, kWide - 1 - x % kWide));
  // Trees go a little over the next lane, light goes over two of them.
  const int first = std::max(0, left / kWide - 2), last = std::min(kLast, (right - 1) / kWide + 2);
  Columns columns(pixels, left, right);
  for (int i = first; i <= last; i++)
    for (int k = 0; k < round.lane(i).tree_count; k++)
      paint_tree(columns, place.tree, middle_of(i), round.lane(i).trees[k]);
  if (!light)
    return;
  for (int y = 0; y < kSpan; y++)
    std::fill_n(light + y * Pen::kWidth + left, right - left, uint8_t(0));
  for (int i = first; i <= last; i++)
    for (int k = 0; k < round.lane(i).tree_count; k++)
      paint_glow(light, left, right, middle_of(i), round.lane(i).trees[k]);
  for (int y = 0; y < kSpan; y++)
    for (int x = left; x < right; x++)
      Pen::light(pixels + (y * Pen::kWidth + x) * 3, kLampGlow, light[y * Pen::kWidth + x]);
}

}  // namespace

// ======================= the rounds in turn =======================

CrossingEffect::CrossingEffect(const Params &params)
    : stay_place_(place_of(params, "place", {"country", "city", "jungle", "winter"})),
      stay_animals_(int(std::clamp(param_int(params, "animals", 0), 0L, long(Round::kMost)))),
      hud_(param_bool(params, "hud", true)), pace_(params) {}

void CrossingEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  shown_ = 0;
  water_of_ = -1;
  for (Stage &stage : stages_) {
    stage.begun = false;
    stage.ground.assign(size_t(kWidth) * kHeight * 3, 0);
    stage.light.clear();
    if (stay_place_ == kTour || kPlaces[stay_place_].night)
      stage.light.assign(size_t(kWidth) * kHeight, 0);
  }
}

CrossingEffect::Bill CrossingEffect::bill_of(uint32_t seed, uint32_t number, int place, int animals) {
  Bill bill;
  bill.place = place != kTour ? place : int((hash32(seed, 4) + number) % uint32_t(kPlaceCount));
  bill.animals = animals ? animals : animals_of(seed, number);
  bill.draw = draw_of(seed, bill.place, bill.animals, place != kTour ? number : number / uint32_t(kPlaceCount));
  return bill;
}

void CrossingEffect::prepare_(Stage &stage, uint32_t number) const {
  const Bill bill = bill_of(seed_, number, stay_place_, stay_animals_);
  stage.begun = true;
  stage.number = number;
  stage.painted = 0;
  stage.round.begin(bill.place, bill.animals, bill.draw);
}

// The round of this step, as far as it has gone: one step more, or from its beginning for a mirror that joins. Then the
// ground of the next one, a few columns of it.
void CrossingEffect::play_(uint64_t step) {
  const uint32_t number = uint32_t(step / Round::kSlot);
  at_ = int(step % Round::kSlot);
  const auto paint = [](Stage &stage, int columns) {
    if (columns <= stage.painted)
      return;
    uint8_t *light = kPlaces[stage.round.place()].night ? stage.light.data() : nullptr;
    paint_columns(stage.round, stage.painted, columns, stage.ground.data(), light);
    stage.painted = columns;
  };
  const Stage &other = stages_[shown_ ^ 1];
  if (other.begun && other.number == number && !(stages_[shown_].begun && stages_[shown_].number == number))
    shown_ ^= 1;
  Stage &now = stages_[shown_];
  if (!now.begun || now.number != number || now.round.at() > at_ + 1)
    prepare_(now, number);
  paint(now, at_ < kDark ? (at_ + 1) * kWidth / kDark : kWidth);
  while (now.round.at() <= at_)
    now.round.step();
  take_colors_();

  if (at_ < kPaint)
    return;
  Stage &next = stages_[shown_ ^ 1];
  if (!next.begun || next.number != number + 1)
    prepare_(next, number + 1);
  paint(next, std::min(kWidth, (at_ - kPaint + 1) * kColumnsAStep));
}

void CrossingEffect::take_colors_() {
  const int place = stages_[shown_].round.place();
  if (water_of_ == place)
    return;
  water_of_ = place;
  for (int i = 0; i < 256; i++) {
    swell_[i] = uint8_t((fx::isin8(i) + 127) / 2);
    const float height = (float(i) - 127) / 63.5f;  // the sum of two waves
    const float foam = height > 1.35f ? 0.9f : height > 0.9f ? 0.4f : 0.06f + 0.1f * height;
    water_[i] = pen::mixed(kPlaces[place].water, kPlaces[place].foam, foam);
  }
}

void CrossingEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  play_(pace_.at(elapsed_ms) / kStepMs);
  Pen pen(canvas.data());
  if (at_ < kDark) {  // whatever is there: the steps that may have a ground to paint draw nothing else
    pen.rect(0, 0, kWidth, kHeight, kBlack);
    return;
  }
  const Round &round = stages_[shown_].round;
  draw_ground_(pen);
  for (int i = 0; i < round.event_count(); i++)
    if (round.event(i).kind == Round::Kind::RIPPLE || round.event(i).kind == Round::Kind::SPLASH)
      draw_ripple_(pen, round.event(i));
  for (int i = 0; i < Round::kLanes; i++)
    draw_lane_(pen, i);
  for (int i = 0; i < Round::kLanes; i++)
    if (round.lane(i).ground == Ground::RAILS)
      draw_signals_(pen, i);
  for (int i = 0; i < round.event_count(); i++)
    draw_event_(pen, round.event(i));
  draw_animals_(pen);
  draw_weather_(pen);
  if (hud_)
    draw_dots_(pen);
  draw_words_(pen);
  if (at_ < kDark + kFadeIn)
    pen.veil(0, 0, kWidth, kHeight, kBlack, 256 - (at_ - kDark + 1) * 256 / (kFadeIn + 1));
  else if (at_ > Round::kSlot - kFadeOut)
    pen.veil(0, 0, kWidth, kHeight, kBlack, (at_ - (Round::kSlot - kFadeOut)) * 256 / kFadeOut);
}

// ======================= the ground and the water =======================

// Row by row: what was painted, copied, and the water between.
void CrossingEffect::draw_ground_(Pen &pen) const {
  const Stage &stage = stages_[shown_];
  for (int y = 0; y < kHeight; y++) {
    const uint8_t *painted = stage.ground.data() + y * kWidth * 3;
    uint8_t *row = pen.row(y);
    for (int i = 0; i < Round::kLanes;) {
      if (stage.round.lane(i).ground == Ground::WATER) {
        draw_water_(pen, y, i++);
        continue;
      }
      const int from = i;
      while (i < Round::kLanes && stage.round.lane(i).ground != Ground::WATER)
        i++;
      std::memcpy(row + from * kWide * 3, painted + from * kWide * 3, size_t(i - from) * kWide * 3);
    }
  }
}

// The twelve pixels of a row of water: two waves that cross, and go with the lane.
void CrossingEffect::draw_water_(Pen &pen, int y, int index) const {
  const Stage &stage = stages_[shown_];
  const Round::Lane &lane = stage.round.lane(index);
  const int along = y * Round::kOne - lane.speed * at_;
  uint32_t one = uint32_t((along * 9 >> 8) + 40 * (kWide - 1) + index * 70 + at_);
  uint32_t two = uint32_t((along * 5 >> 8) - 26 * (kWide - 1) + index * 31 - at_ * 7 / 5);
  uint8_t *q = pen.row(y) + index * kWide * 3;
  const bool bank = stage.round.lane(index - 1).ground != Ground::WATER;
  for (int i = 0; i < kWide; i++, q += 3, one -= 40, two += 26)
    Pen::write(q, water_[swell_[one & 255] + swell_[two & 255]]);
  if (bank) {  // the shadow of the ground beside it
    q -= kWide * 3;
    for (int c = 0; c < 3; c++)
      q[c] = uint8_t(q[c] * part(0.55f) >> 8);
  }
  if (!kPlaces[stage.round.place()].night)
    return;
  const uint8_t *light = stage.light.data() + y * kWidth + index * kWide;
  q = pen.row(y) + index * kWide * 3;
  for (int i = 0; i < kWide; i++, q += 3)
    if (light[i])
      Pen::light(q, kLampGlow, light[i]);
}

// A ring that grows, on the water alone. A quarter of it is worked out, the others are the same.
void CrossingEffect::draw_ripple_(Pen &pen, const Round::Event &event) const {
  const Round &round = stages_[shown_].round;
  constexpr int kThick = 22;  // on each side, in 16ths of a pixel
  const int age = at_ - event.at, radius = 32 + age * 96 / 25;
  const int strength = part(0.7f) * (Round::kRecent - age) / Round::kRecent;
  const int x = middle_of(event.lane), y = pen::round(float(event.along) / Round::kOne);
  const int reach = std::min(kRippleReach, (radius + kThick) >> 4);
  for (int side = 0; side < 2; side++)
    for (int dx = side; dx <= reach; dx++) {  // the middle column once
      const int column = side ? x + dx : x - dx;
      if (column < 0 || column >= kWidth || round.lane(column / kWide).ground != Ground::WATER)
        continue;
      for (int dy = 0; dy <= reach; dy++) {
        const int light = kThick - std::abs(int(kFar.at[dy][dx]) - radius);
        if (light <= 0)
          continue;
        pen.add(column, y - dy, kRipple, light * strength / kThick);
        if (dy)
          pen.add(column, y + dy, kRipple, light * strength / kThick);
      }
    }
}

// ======================= what moves on the lanes =======================

void CrossingEffect::draw_lane_(Pen &pen, int index) const {
  const Round::Lane &lane = stages_[shown_].round.lane(index);
  const bool night = kPlaces[stages_[shown_].round.place()].night;
  for (int i = 0; i < lane.thing_count; i++) {
    const Round::Thing &thing = lane.things[i];
    const int top = Round::where(lane, thing, at_);
    if (night && lane.ground == Ground::ROAD) {
      const bool down = lane.speed > 0;
      draw_headlights_(pen, middle_of(index), down ? top + thing.length : top - 1, down ? 1 : -1);
    }
    draw_thing_(pen, lane, thing, index * kWide + (kWide - kRides[thing.ride].h) / 2, top);
  }
}

// Two lanes long, wider as it goes.
void CrossingEffect::draw_headlights_(Pen &pen, int middle, int from, int toward) const {
  constexpr int kFarthest = kWide * 2;
  for (int i = 0; i < kFarthest; i++) {
    const int y = from + i * toward, half = kWide / 4 + i / 8;
    if (y < 0 || y >= kHeight)
      continue;
    uint8_t *q = pen.row(y) + (middle - half) * 3;
    for (int x = -half; x <= half; x++, q += 3)
      Pen::light(q, kHeadlights, 256 - i * 256 / kFarthest);
  }
}

// A drawing turned along its lane, its front where it goes, and its shadow where nothing covers it.
void CrossingEffect::draw_thing_(Pen &pen, const Round::Lane &lane, const Round::Thing &thing, int left,
                                 int top) const {
  const Stage &stage = stages_[shown_];
  const Drawing &drawing = kRides[thing.ride];
  const Inks &inks = kRideColors[thing.paint];
  const bool afloat = lane.ground == Ground::WATER, night = kPlaces[stage.round.place()].night;
  const int off = thing.ride == PAD ? 0 : afloat ? 1 : 2, dark = afloat ? part(0.3f) : part(0.4f);
  // The letters across the lane, those of this row and of the two before: what throws a shadow here. Blanks around.
  char lines[4][kWide + 4];
  std::memset(lines, '.', sizeof(lines));
  const int first = std::max(0, -top), last = std::min(int(drawing.w) + off, kHeight - top), across = drawing.h + off;
  for (int along = std::max(0, first - off); along < last; along++) {
    char *line = lines[along & 3] + 2;
    if (along < drawing.w) {
      const int column = lane.speed > 0 ? along : drawing.w - 1 - along;
      for (int i = 0; i < drawing.h; i++)
        line[i] = drawing.rows[i][column];
    } else {
      std::fill_n(line, int(drawing.h), '.');
    }
    if (along < first)
      continue;
    const char *over = lines[(along - off) & 3] + 2 - off;
    uint8_t *q = pen.row(top + along) + left * 3;
    const uint8_t *light = night ? stage.light.data() + (top + along) * kWidth + left : nullptr;
    for (int i = 0; i < across; i++, q += 3) {
      if (line[i] != '.') {
        Pen::write(q, inks.of[uint8_t(line[i])]);
        if (light && light[i])
          Pen::light(q, kLampGlow, light[i]);
      } else if (over[i] != '.') {
        Pen::blend(q, kShade, dark);
      }
    }
  }
}

// Two lights beside the rails, which blink before a train and while it goes by.
void CrossingEffect::draw_signals_(Pen &pen, int index) const {
  constexpr int kWarning = 50;  // steps
  const bool on = Round::train_comes_in(stages_[shown_].round.lane(index), at_) < kWarning, lit = on && at_ >> 3 & 1;
  const int x = index * kWide;
  for (const int y : {4, kSpan - 5}) {
    pen.rect(x, y - 1, 2, 3, kPost);
    pen.put(x, y, !on ? kSignalOff : lit ? kSignalOn : kSignalDark);
    if (lit)
      pen.glow(float(x), float(y), 7, kSignalGlow, 0.7f);
  }
}

// ======================= what happens to the animals =======================

void CrossingEffect::draw_event_(Pen &pen, const Round::Event &event) const {
  constexpr int kDustLasts = 9, kDropsLast = 26, kSparksLast = 24;  // steps
  const int age = at_ - event.at;
  const float x = float(middle_of(event.lane)), y = float(event.along) / Round::kOne, t = float(age);
  switch (event.kind) {
    case Round::Kind::DUST:
      if (age >= kDustLasts)
        return;
      for (const int side : {-1, 1})
        if (uint8_t *q = pen.at(pen::round(x + float(side) * (2 + t * 0.4f)), pen::round(y + kWide * 0.36f)))
          Pen::blend(q, kDust, part(0.5f) * (kDustLasts - age) / kDustLasts);
      return;
    case Round::Kind::SPLASH: {
      if (age >= kDropsLast)
        return;
      const float up = 7 * fx::wave(t * 128 / kDropsLast);
      for (int k = 0; k < 14; k++) {
        const float turn = float(k) * 18.3f, far = t * 0.6f;
        pen.put(pen::floor(x + fx::wave(turn + 64) * far), pen::floor(y + fx::wave(turn) * far * 0.7f - up), kDrop);
      }
      return;
    }
    case Round::Kind::BUMP:
      if (age >= kSparksLast)
        return;
      for (int k = 0; k < 6; k++) {
        const float turn = float(k) * 42.7f + t * 3, far = 3 + t * 0.5f;
        pen.rect(pen::ceil(x + fx::wave(turn + 64) * far), pen::ceil(y + fx::wave(turn) * far), 2, 2, kSparks[k & 1]);
      }
      return;
    case Round::Kind::HOME: {
      const int fades = Round::kRecent - 12;
      const int k = age > fades ? 256 * (Round::kRecent - age) / (Round::kRecent - fades) : 256;
      pen.letters(drawing(kHeart), pen::round(x) - 2, pen::round(y - t * 0.35f - kWide * 0.7f), false,
                  [&](uint8_t *q, uint8_t, int, int) { Pen::blend(q, kHeartInks[0].color, k); });
      return;
    }
    default:
      return;
  }
}

// The highest ones over the others.
void CrossingEffect::draw_animals_(Pen &pen) const {
  constexpr int kComesIn = 24;  // steps before it starts
  const Round &round = stages_[shown_].round;
  int order[Round::kMost], count = 0;
  const auto height = [&](int i) {  // in the middle of a hop, the highest
    const Round::Animal &animal = round.animal(i);
    const int since = animal.hopped ? at_ - animal.hopped : 0;
    return since * (Round::kHop - since);
  };
  for (int i = 0; i < round.animal_count(); i++) {
    if (at_ < round.animal(i).starts - kComesIn)
      continue;
    int k = count++;
    for (; k > 0 && height(order[k - 1]) > height(i); k--)
      order[k] = order[k - 1];
    order[k] = i;
  }
  for (int k = 0; k < count; k++) {
    const Round::Animal &animal = round.animal(order[k]);
    if (animal.bumped)
      draw_flight_(pen, animal);
    else
      draw_walker_(pen, animal);
  }
}

void CrossingEffect::draw_walker_(Pen &pen, const Round::Animal &animal) const {
  constexpr int kDances = 90;  // steps, once it is home
  const Round::Lane &lane = stages_[shown_].round.lane(animal.lane);
  const Animal &art = kAnimals[animal.kind];
  int x = middle_of(animal.lane), y;
  float high = 0;  // 0 to 1
  if (animal.hopped) {
    const int since = at_ - animal.hopped;
    x += pen::round(float((animal.to - animal.lane) * kWide * since) / Round::kHop);
    y = pen::round(float(animal.at) / Round::kOne + float(animal.aside * since) / Round::kHop);
    high = fx::wave(float(since) * 128 / Round::kHop);
  } else {  // what carries it moves by whole pixels: so does the animal, at the same steps
    y = Round::moved(lane, at_) + ((animal.at - lane.speed * at_ + Round::kOne / 2) >> 8);
  }
  float up = high * kWide * 0.5f;
  if (animal.home && at_ - animal.home < kDances)
    up += std::fabs(fx::isin((at_ - animal.home) * 8)) * 2;

  constexpr int kHalves[3] = {4, 4, 3};  // of the rows of its shadow, from the middle one
  const int away = pen::round(high * 2), under = y + pen::round(kWide * 0.32f + high * 2);
  for (int j = -2; j <= 2; j++) {
    const int half = kHalves[std::abs(j)];
    pen.veil(x + away - half, under + j, 2 * half + 1, 1, kShade, part(0.42f));
  }
  const Drawing &body = animal.hopped ? art.jumping : art.sitting;
  const int left = x - body.w / 2, top = pen::round(float(y - body.h / 2) - up);
  for (int j = std::max(0, -top); j < body.h && top + j < kHeight; j++)
    for (int i = 0; i < body.w; i++) {
      const char letter = body.rows[j][animal.turned ? body.w - 1 - i : i];
      if (letter != '.')
        pen.put(left + i, top + j, art.inks.of[uint8_t(letter)]);
    }
}

// Whoever is bumped flies off, larger as it comes near, and turns; out of the water it comes a moment later.
void CrossingEffect::draw_flight_(Pen &pen, const Round::Animal &animal) const {
  const Animal &art = kAnimals[animal.kind];
  const Drawing &body = art.jumping;
  const int since = at_ - animal.bumped;
  if (animal.wet && since < Round::kFlight / 4)
    return;
  const float gone = float(std::min(since, Round::kFlight)) / Round::kFlight;
  const float size = 1 + 1.1f * fx::wave(128 * std::min(1.0f, gone * 1.3f));
  const float up = 16 * fx::wave(128 * std::min(1.0f, gone * 1.2f)), turn = float(since) * 20.37f;
  const int solid = gone > 0.8f ? std::max(0, int((1 - gone) * 5 * 256)) : 256;
  const int x = middle_of(animal.lane), y = pen::round(float(animal.at) / Round::kOne - up);
  const int reach = int(float(body.w) * size * 0.75f);
  // From a pixel of the display to a letter of the drawing, in 65536ths.
  const int along = int(fx::wave(turn + 64) / size * 65536), across = int(fx::wave(turn) / size * 65536);
  const int left = std::max(-reach, -x), right = std::min(reach, kWidth - 1 - x);
  for (int j = std::max(-reach, -y); j <= reach && y + j < kHeight; j++) {
    int u = left * along + j * across + body.w * 32768, v = -left * across + j * along + body.h * 32768;
    uint8_t *q = pen.row(y + j) + (x + left) * 3;
    for (int i = left; i <= right; i++, q += 3, u += along, v -= across) {
      const int column = u >> 16, row = v >> 16;
      if (column < 0 || row < 0 || column >= body.w || row >= body.h || body.rows[row][column] == '.')
        continue;
      Pen::blend(q, art.inks.of[uint8_t(body.rows[row][column])], solid);
    }
  }
}

// ======================= over all =======================

// The shadows of three clouds, or snow.
void CrossingEffect::draw_weather_(Pen &pen) const {
  const Place &place = kPlaces[stages_[shown_].round.place()];
  if (place.clouds) {
    constexpr int kHalves[9] = {15, 15, 15, 15, 14, 13, 11, 9, 7};  // of the rows, from the middle one
    constexpr int kAround = kWidth + 80;
    for (int k = 0; k < 3; k++) {
      const int x = (k * 90 + at_ * 7 / 20) % kAround - 40, y = 12 + k * 20;
      for (int j = -8; j <= 8; j++) {
        const int half = kHalves[std::abs(j)];
        pen.veil(x - half, y + j, 2 * half + 1, 1, kCloudShade, part(0.12f));
      }
    }
  }
  if (place.snow)
    for (int k = 0; k < 46; k++) {
      const uint32_t draw = hash32(uint32_t(k), 77);
      const int swing = pen::round(5 * fx::isin(at_ + k * 30) + float(at_) * 0.2f);
      const int x = (int(draw % kWidth) + swing + kWidth) % kWidth;
      const int y = (int((draw >> 8) % kHeight) + at_ * (25 + int((draw >> 16) % 40)) / 100) % kHeight;
      Pen::blend(pen.at(x, y), kFlake, part(0.9f));
    }
}

// A dot for each crossing to make, which takes the colour of the animal once it is made.
void CrossingEffect::draw_dots_(Pen &pen) const {
  const Round &round = stages_[shown_].round;
  const int count = round.animal_count() * round.trips(), left = kWidth - count * 5 - 2;
  pen.veil(left - 2, 1, count * 5 + 3, 7, kNight, part(0.6f));
  for (int i = 0; i < count; i++) {
    const Round::Animal &animal = round.animal(i % round.animal_count());
    const bool made = animal.homes > i / round.animal_count();
    pen.rect(left + i * 5, 3, 3, 3, made ? kAnimals[animal.kind].dot : kDotOff);
  }
}

// The name of the place, then ALL HOME!
void CrossingEffect::draw_words_(Pen &pen) const {
  const Round &round = stages_[shown_].round;
  if (at_ < kTitleEnd) {
    const int shown = std::min({at_ - kDark + 1, kTitleEnd - at_, 8});
    pen.veil(0, 21, kWidth, 21, kNight, part(0.66f) * shown / 8);
    if (shown > 4)
      letters_with_edge(pen, kPlaces[round.place()].name, 27, kTitle, 2);
  }
  const int since = at_ - round.end() - kAllHomeAfter, count = round.animal_count();
  if (!round.end() || since <= 0)
    return;
  const int shown = std::min(since, 12);
  pen.veil(0, 17, kWidth, 30, kNight, part(0.72f) * shown / 12);
  if (shown <= 6)
    return;
  letters_with_edge(pen, count > 1 ? "ALL HOME!" : "HOME AGAIN!", 21, kAllHome, 3);
  for (int i = 0; i < count; i++) {
    const int hop = pen::round(2 * std::fabs(fx::isin(at_ * 8 + i * 30)));
    pen.rect(kWidth / 2 - count * 4 + i * 8, 40 - hop, 5, 4, kAnimals[round.animal(i).kind].dot);
  }
}

void register_crossing(Registry &registry) { registry.effects().add<CrossingEffect>("crossing"); }

}  // namespace megazillo
