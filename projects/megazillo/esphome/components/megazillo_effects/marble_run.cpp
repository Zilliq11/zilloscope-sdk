#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "marble_run.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "../zilloscope/types.h"
#include "../zilloscope_gfx/raster.h"
#include "cycles.h"
#include "marble_run_art.h"
#include "pen.h"

namespace megazillo {

using namespace zilloscope;
using namespace marble_run;
using Machine = MarbleMachine;
using Point = Machine::Point;

namespace {

constexpr int kWidth = Pen::kWidth, kRows = Pen::kHeight;

// ---- the pace of the marbles, in units per step ----

constexpr float kGravity = 0.034f, kDrag = 0.006f;
constexpr float kSlowest = 0.28f, kGutterSlowest = 0.55f;
constexpr float kLiftPace = 0.8f;

// ---- where things are, for the marbles and for the drawing ----

constexpr float kLiftX = 8, kLiftFoot = 62, kLiftTop = 7;
constexpr int kLiftCups = 2;  // on the way at once
constexpr Point kSeeSaw{82, 34};
constexpr Point kBars[Machine::kBars] = {{52, 53}, {60, 54}, {68, 55}, {76, 56}};
constexpr Point kGate{131, 37};
// The wheel turns by a cup a marble. A marble meets its cup at an angle of kMeet, leaves it at kLeave (256 per turn).
constexpr Point kHub{160, 25};
constexpr float kReach = 20, kMeet = 105.5f, kLeave = 278.4f;
constexpr int kCups = 8, kWheelTurn = kCups * Machine::kPeriod;
constexpr float kWheelPace = 256.0f / kWheelTurn;
constexpr Point kBowl{112, 46};
constexpr float kBowlWide = 15, kBowlDeep = 4.6f;  // the first turn of a marble in it
constexpr Point kRing{113, 23};
constexpr float gutter(float x) { return 56 + (170 - x) * 0.032f; }
// Steps a marble waits at the end of the rail under the wheel, and at the bottom of the bowl: the marbles that come to
// the gutter by the three ways then never touch (tests/marble_run_test.cpp).
constexpr int kWheelRest = 18, kBowlRest = 16;

// ---- times ----

constexpr uint64_t kBegun = 900;  // steps played before the first frame: marbles everywhere, and all the marks passed
constexpr int kLitFor = 16;       // what a marble touches
constexpr int kLean = 14, kLeaning = 9;  // the see-saw and the gate move so long before a marble, for so long
// The close up follows these marbles, out of every kRound; each has the time to do its whole way.
constexpr uint32_t kFollowed[] = {0, 21, 48, 71}, kRound = 92;
static_assert(kRound % 4 == 0, "the marbles followed would not take the same ways every round");

constexpr float kDegrees = 256 / 360.0f;  // steps of the sine table

Point around(Point middle, float rx, float ry, float angle) {
  return {middle.x + fx::wave(angle + 64) * rx, middle.y + fx::wave(angle) * ry};
}

}  // namespace

// ======================= the machine =======================

// Follows a marble along a way and writes its place at each step.
class Machine::Tracer {
 public:
  explicit Tracer(MarbleMachine &machine) : machine_(machine) {}

  struct Marble {
    float x, y, v;
  };
  const Marble &marble() const { return marble_; }
  int steps() const { return int(machine_.places_.size()) - machine_.first_[way_]; }

  void begin(Way way) {
    way_ = way;
    machine_.first_[way] = int(machine_.places_.size());
  }
  // The way starts as the first `steps` steps of another, where the marble was as given.
  void begin_as(Way way, Way other, int steps, const Marble &marble) {
    begin(way);
    for (int i = 0; i < steps; i++) {
      const Place place = machine_.places_[size_t(machine_.first_[other] + i)];
      machine_.places_.push_back(place);
    }
    marble_ = marble;
  }
  void end() {
    machine_.length_[way_] = steps();
    machine_.longest_ = std::max(machine_.longest_, steps());
  }

  void put(float x, float y) {
    marble_.x = x;
    marble_.y = y;
    machine_.places_.push_back({int16_t(fx::round_js(x * kFine)), int16_t(fx::round_js(y * kFine))});
  }
  void wait(int steps) {
    for (int i = 0; i < steps; i++)
      put(marble_.x, marble_.y);
  }
  void lift(float top) {
    while (marble_.y > top)
      put(marble_.x, std::max(top, marble_.y - kLiftPace));
    marble_.v = 0.3f;
  }

  // Rolls through these points.
  void roll(std::initializer_list<Point> way) {
    const int first = start_rail_();
    for (const Point &point : way)
      add_(point);
    follow_(first, kSlowest);
    keep_rail_(first, 0, true);
  }
  // The same without a rail: what it rolls on is drawn otherwise.
  void roll_bare(std::initializer_list<Point> way, float slowest = kSlowest) {
    const int first = start_rail_();
    for (const Point &point : way)
      add_(point);
    follow_(first, slowest);
    machine_.points_.resize(size_t(first));
  }
  // Rolls on an arc, angles in degrees, clockwise from the right.
  void roll_round(Point middle, float radius, float from, float to, int pieces, int side) {
    const int first = start_rail_();
    for (int i = 0; i <= pieces; i++)
      add_(around(middle, radius, radius, (from + (to - from) * float(i) / float(pieces)) * kDegrees));
    follow_(first, kSlowest);
    keep_rail_(first, side, false);
  }

  // An arc in the air to (x, y), its top `up` above the higher end.
  void fly(float x, float y, float up) {
    const float x0 = marble_.x, y0 = marble_.y, top = std::min(y0, y) - up;
    const float vy = -std::sqrt(2 * kGravity * std::max(0.0f, y0 - top));
    const int steps = std::max(1, fx::round_js((std::sqrt(2 * kGravity * (y - top)) - vy) / kGravity));
    const float n = float(steps);
    const float missed = y - y0 - vy * n - kGravity * n * n / 2;  // a whole number of steps: a little is shared out
    for (int i = 1; i <= steps; i++) {
      const float t = float(i);
      put(x0 + (x - x0) * t / n, y0 + vy * t + kGravity * t * t / 2 + missed * t / n);
    }
    marble_.v = std::fabs(x - x0) / n;
  }
  void ride() {  // in a cup of the wheel
    const int steps = int((kLeave - kMeet) / kWheelPace);
    for (int i = 0; i <= steps; i++) {
      const Point at = around(kHub, kReach, kReach, kMeet + float(i) * kWheelPace);
      put(at.x, at.y);
    }
  }
  void spin() {  // round the bowl, faster and faster, down to its bottom
    constexpr int kSteps = 138;
    float angle = 0;
    for (int i = 0; i < kSteps; i++) {
      const float gone = float(i) / kSteps, square = gone * gone, wide = 1 - gone * 0.86f;
      angle += (0.10f + square * 0.34f) * fx::kUnits;
      const Point at = around(kBowl, kBowlWide * wide, kBowlDeep * wide, angle);
      put(at.x, at.y + square * 5);
    }
  }
  void fall_out(float x, float up) {  // into the gutter, that takes it back to the box
    fly(x, gutter(x), up);
    marble_.v = 0.5f;
    roll_bare({{14, gutter(14)}}, kGutterSlowest);
    roll_bare({{kLiftX, 63}, {2, 70}});
    end();
  }

 private:
  // The points of a rail are kept with those of the machine, at least while the marble follows them.
  int start_rail_() {
    machine_.points_.push_back({marble_.x, marble_.y});
    return int(machine_.points_.size()) - 1;
  }
  void add_(Point point) {
    const Point &last = machine_.points_.back();
    const float dx = point.x - last.x, dy = point.y - last.y;
    if (dx * dx + dy * dy > 0.0001f)
      machine_.points_.push_back(point);
  }
  void keep_rail_(int first, int side, bool posts) {
    machine_.rails_.push_back({first, int(machine_.points_.size()) - first, side, posts});
  }
  void follow_(int first, float slowest) {
    const Point *points = machine_.points_.data();
    const int last = int(machine_.points_.size()) - 1;
    float gone = 0;  // on the piece from points[i] to the next
    bool moved = false;
    for (int i = first; i < last;) {
      const Point from = points[i];
      const float dx = points[i + 1].x - from.x, dy = points[i + 1].y - from.y, length = std::sqrt(dx * dx + dy * dy);
      while (gone < length) {
        if (moved)
          put(from.x + dx * gone / length, from.y + dy * gone / length);
        moved = true;
        marble_.v = std::max(slowest, marble_.v * (1 - kDrag) + kGravity * dy / length);
        gone += marble_.v;
      }
      gone -= length;
      i++;
    }
    put(points[last].x, points[last].y);
  }

  MarbleMachine &machine_;
  Way way_{BARS};
  Marble marble_{};
};

void Machine::build() {
  places_.clear();
  points_.clear();
  rails_.clear();
  places_.reserve(2700);
  points_.reserve(100);
  rails_.reserve(16);
  longest_ = 0;
  Tracer m(*this);
  using Marble = Tracer::Marble;

  // The lift, the loop, the see-saw.
  m.begin(BARS);
  m.put(kLiftX, kLiftFoot);
  m.lift(kLiftTop);
  m.roll({{13, 8}, {30, 10}, {44, 20}, {52, 25.5f}, {58, 27}});
  m.roll_round({60, 19}, 8, 88, -268, 36, 1);
  m.roll({{62, 27}, {74, 28.5f}, {82, 30}});
  marks_.share = m.steps();
  const Marble shared = m.marble();

  // To the left: a zigzag, the bars.
  m.wait(5);
  m.roll_bare({{76, 34}});
  m.fly(70, 37, 0);
  m.roll({{52, 38.5f}, {30, 42}, {24, 43}});
  m.roll_round({24, 47}, 4, -90, -270, 10, -1);
  m.roll({{30, 51.4f}, {44, 52.6f}});
  for (int i = 0; i < kBars; i++) {
    m.fly(megazillo::kBars[i].x, megazillo::kBars[i].y - 1, float(7 - i));
    marks_.bars[i] = m.steps();
  }
  m.fall_out(84, 4);

  // To the right: a jump from the drum through the ring, to the gate.
  m.begin_as(WHEEL, BARS, marks_.share, shared);
  m.wait(5);
  m.roll_bare({{88, 34}});
  m.roll({{96, 36}, {102, 35}});
  marks_.drum = m.steps();
  m.fly(124, 31, 9);
  m.roll({{130, 32.4f}});
  marks_.gate = m.steps();
  const Marble sent = m.marble();

  m.roll({{138, 34}, around(kHub, kReach, kReach, kMeet)});
  marks_.wheel = m.steps();
  m.ride();
  marks_.bell = m.steps();
  m.fly(183, 40, 0);
  m.roll({{186, 41.5f}});
  m.roll_round({185, 46}, 4.5f, -80, 90, 10, 1);
  m.roll({{176, 51.6f}, {156, 53.4f}});
  m.wait(kWheelRest);
  m.fall_out(148, 0);

  m.begin_as(BOWL, WHEEL, marks_.gate, sent);
  m.roll_bare({{128, 36}});
  m.fly(kBowl.x + kBowlWide, kBowl.y, 0);
  m.spin();
  m.wait(kBowlRest);
  m.fall_out(kBowl.x, 0);

  rails_.push_back({int(points_.size()), 2, -1, false});  // the gutter
  points_.push_back({172, gutter(172)});
  points_.push_back({13, gutter(13)});
}

Point Machine::place(Way way, int step, float part) const {
  const Place *at = places_.data() + first_[way] + step;
  float x = at->x, y = at->y;
  if (part > 0 && step + 1 < length_[way]) {
    x += float(at[1].x - at->x) * part;
    y += float(at[1].y - at->y) * part;
  }
  return {x * (1 / kFine), y * (1 / kFine)};
}

Machine::Followed Machine::followed(uint64_t step) {
  const uint32_t at = uint32_t(step % (kRound * kPeriod));
  uint32_t marble = 0;
  for (const uint32_t next : kFollowed)
    if (next * kPeriod <= at)
      marble = next;
  return {way_of(marble), int(at - marble * kPeriod)};
}

// A little ahead of the marble followed, without its jolts: the mean of a few places around it, inside the machine.
Point Machine::eye(uint64_t step, float part) const {
  const Followed marble = followed(step);
  float x = 0, y = 0;
  for (int i = -7; i <= 17; i += 3) {
    const Point at = place(marble.way, std::clamp(marble.step + i, 0, length_[marble.way] - 1), part);
    x += at.x;
    y += at.y;
  }
  return {std::clamp(x / 9, kWidth / 4.0f, kWidth * 3 / 4.0f), std::clamp(y / 9, kRows / 4.0f, kRows * 3 / 4.0f)};
}

// ======================= the drawing =======================

namespace {

// The machine on something that has pixels, `scale` of them per unit, its pixel (left, top) in the corner.
// An Ink is whatever the surface writes: a colour on the display, a letter on the picture.
template<typename Surface> struct Scaled {
  Surface &on;
  int scale, left, top;

  float x(float v) const { return v * float(scale) - float(left); }
  float y(float v) const { return v * float(scale) - float(top); }
  Point at(Point p) const { return {x(p.x), y(p.y)}; }

  template<typename Ink> void box(float bx, float by, int w, int h, Ink ink) const {
    on.rect(pen::round(x(bx)), pen::round(y(by)), w * scale, h * scale, ink);
  }
  template<typename Ink> void line(Point from, Point to, Ink ink, float wide = 1) const {
    const int thick = std::max(1, pen::round(wide * float(scale))), half = thick >> 1;
    for_line(pen::round(x(from.x)), pen::round(y(from.y)), pen::round(x(to.x)), pen::round(y(to.y)),
             [&](int px, int py) { on.rect(px - half, py - half, thick, thick, ink); });
  }
  // color(letter): its colour. The top left corner of the drawing at (bx, by).
  template<typename Color> void drawing(const Drawing &drawing, float bx, float by, const Color &color) const {
    const int px = pen::round(x(bx)), py = pen::round(y(by));
    for (int j = 0; j < drawing.h; j++)
      for (int i = 0; i < drawing.w; i++)
        if (drawing.rows[j][i] != '.')
          on.rect(px + i * scale, py + j * scale, scale, scale, color(drawing.rows[j][i]));
  }
};

// What never moves: letters in place of colours.
struct Picture {
  uint8_t *cells;
  int width, height;

  void rect(int x, int y, int w, int h, uint8_t letter) {
    const int left = std::max(x, 0), right = std::min(x + w, width), bottom = std::min(y + h, height);
    for (int j = std::max(y, 0); j < bottom; j++)
      for (int i = left; i < right; i++)
        cells[j * width + i] = letter;
  }
};

constexpr int kBowlRows = 6;  // of the bowl, from light to dark metal: the letters '0' to '5'

// The rail under a piece of the way of a marble.
struct Piece {
  Point from, to;
};
Piece rail_under(Point from, Point to, int side) {
  const float dx = to.x - from.x, dy = to.y - from.y;
  const float away = Machine::kUnder * float(side ? side : dx >= 0 ? 1 : -1) / std::sqrt(dx * dx + dy * dy);
  const float u = -dy * away, v = dx * away;
  return {{from.x + u, from.y + v}, {to.x + u, to.y + v}};
}

// A marble, lit from the top left.
void ball(Pen &pen, Point at, float radius, Rgb c) {
  const float over = 1 / radius;
  Pen::rows_of_disc(at.x, at.y, radius, [&](int y, int left, int right) {
    const float v = (float(y) - at.y) * over, row = 1 - v * v;
    uint8_t *q = pen.at(left, y);
    for (int x = left; x <= right; x++, q += 3) {
      const float u = (float(x) - at.x) * over, square = row - u * u;
      const float light = (square > 0 ? std::sqrt(square) * 0.62f : 0.0f) - u * 0.5f - v * 0.6f;
      const int k = light > 0 ? int((0.34f + 0.8f * light) * 256) : 87;
      const int shine = light > 0.92f ? int((light - 0.92f) * 2400) : 0;
      q[0] = pen::byte((c.r * k >> 8) + shine);
      q[1] = pen::byte((c.g * k >> 8) + shine);
      q[2] = pen::byte((c.b * k >> 8) + shine);
    }
  });
}

// A point of light between pixels, shared by its four neighbours; k: 256 for the whole colour.
void dot(Pen &pen, Point at, Rgb c, float k) {
  const int x = pen::floor(at.x), y = pen::floor(at.y);
  const float right = (at.x - float(x)) * k, left = k - right, low = at.y - float(y), high = 1 - low;
  pen.add(x, y, c, int(left * high));
  pen.add(x + 1, y, c, int(right * high));
  pen.add(x, y + 1, c, int(left * low));
  pen.add(x + 1, y + 1, c, int(right * low));
}

}  // namespace

struct MarbleRunEffect::Stage : Scaled<Pen> {
  const Rgb *palette;
  Rgb ink(char letter) const { return palette[uint8_t(letter)]; }
  void stamp(const Drawing &body, float bx, float by) const {
    drawing(body, bx, by, [&](char letter) { return ink(letter); });
  }
};

MarbleRunEffect::MarbleRunEffect(const Params &params)
    : close_up_(param_text(params, "style", "workshop") == "close_up"),
      neon_(param_bool(params, "neon", false)),
      pace_(params),
      scale_(close_up_ ? 2 : 1) {}

void MarbleRunEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  machine_.build();
  mix_palette_();
  paint_();
}

void MarbleRunEffect::mix_palette_() {
  const Inks inks = neon_ ? make_inks(kNeon) : close_up_ ? make_inks(kToy) : make_inks(kWorkshop);
  std::copy(inks.of, inks.of + 128, palette_);
  const auto ink = [&](char letter) { return inks.of[uint8_t(letter)]; };
  for (int i = 0; i < kBowlRows; i++)
    palette_['0' + i] = pen::mixed(ink('s'), ink('d'), float(i) / (kBowlRows - 1));
  const Rgb lamp = ink('l');
  Rgb *lit = palette_ + kLit;
  for (const char piece : {'a', 'b', 'j'})
    for (int i = 0; i < kLights; i++) {
      const Rgb wall = ink(piece);
      const float k = kLamps * float(i) / (kLights - 1);
      *lit++ = Rgb(fx::channel(float(wall.r) + float(lamp.r) * k), fx::channel(float(wall.g) + float(lamp.g) * k),
                   fx::channel(float(wall.b) + float(lamp.b) * k));
    }
}

void MarbleRunEffect::paint_() {
  const int width = kWidth * scale_, height = kRows * scale_;
  picture_.resize(size_t(width) * size_t(height));
  Picture picture{picture_.data(), width, height};
  const Scaled<Picture> stage{picture, scale_, 0, 0};

  // The wall: bricks of 46 x 9, each row shifted by half of one; in neon, a grid. Three lamps above the display light
  // it, apart enough for a sum under kLights. Then the floor.
  uint8_t *cell = picture.cells;
  for (int v = 0; v < kRows; v++) {
    uint8_t row[kWidth];
    const int course = v / 9;
    for (int u = 0; u < kWidth; u++) {
      const int along = u + (course & 1) * 23;
      int piece;  // 0 and 1: two bricks, 2: a joint
      if (neon_)
        piece = u % 12 == 0 || v % 12 == 0 ? 2 : 0;
      else
        piece = v % 9 == 0 || along % 46 == 0 ? 2 : (course + along / 46) & 1;
      row[u] = v == kRows - 1 ? uint8_t('f') : uint8_t(kLit + piece * kLights);
    }
    constexpr int kLampReach = 50, kAbove = 6;
    if (!neon_ && v < kLampReach - kAbove)
      for (const int lamp : {36, 104, 172})
        for (int u = std::max(0, lamp - kLampReach); u < std::min(kWidth, lamp + kLampReach); u++) {
          const int square = (u - lamp) * (u - lamp) + (v + kAbove) * (v + kAbove);
          const float fall = 1 - float(square) * (1.0f / (kLampReach * kLampReach));
          if (fall > 0)
            row[u] += uint8_t(fall * fall * (kLights - 1) + 0.5f);
        }
    for (int j = 0; j < scale_; j++)
      for (const uint8_t letter : row)
        for (int i = 0; i < scale_; i++)
          *cell++ = letter;
  }

  // The posts, the legs of the wheel, the rails.
  const std::vector<Point> &points = machine_.points();
  for (const Machine::Rail &rail : machine_.rails())
    for (int i = rail.first; rail.posts && i + 1 < rail.first + rail.count; i++) {
      const Point from = points[size_t(i)], to = points[size_t(i) + 1];
      for (int x = pen::ceil(std::min(from.x, to.x) / 14) * 14; float(x) < std::max(from.x, to.x); x += 14) {
        const float y = from.y + (to.y - from.y) * (float(x) - from.x) / (to.x - from.x);
        stage.box(float(x), y + 4, 1, kRows, uint8_t('p'));
      }
    }
  for (const float foot : {-9.0f, 9.0f})
    stage.line(kHub, {kHub.x + foot, kRows}, uint8_t('p'), 1.5f);
  for (const Machine::Rail &rail : machine_.rails())
    for (int i = rail.first; i + 1 < rail.first + rail.count; i++) {
      const Piece piece = rail_under(points[size_t(i)], points[size_t(i) + 1], rail.side);
      stage.line({piece.from.x, piece.from.y + 1}, {piece.to.x, piece.to.y + 1}, uint8_t('u'));
      stage.line(piece.from, piece.to, uint8_t('r'));
    }

  // The cage of the lift, the bowl, the rim of the wheel, the ring of the jump.
  stage.box(3, 4, 1, 60, uint8_t('d'));
  stage.box(12, 12, 1, 46, uint8_t('d'));
  stage.box(3, 3, 10, 1, uint8_t('s'));
  for (int i = 0; i < kBowlRows; i++) {
    const float half = 18 * (1 - float(i) / kBowlRows * 0.86f), y = kBowl.y + 1 + float(i) * 1.2f;
    stage.line({kBowl.x - half, y}, {kBowl.x + half, y}, uint8_t('0' + i));
  }
  stage.box(kBowl.x - 2, 54, 5, 1, uint8_t('d'));
  const auto dots = [&](Point middle, float rx, float ry, int count, auto letter) {
    for (int i = 0; i < count; i++) {
      const Point at = around(middle, rx, ry, float(i) * 256 / float(count));
      stage.box(at.x, at.y, 1, 1, uint8_t(letter(i)));
    }
  };
  dots({kBowl.x, kBowl.y + 0.5f}, 18, 5.6f, 40, [](int) { return 's'; });
  dots(kHub, kReach - 5, kReach - 5, 48, [](int) { return 's'; });
  dots(kRing, 2.5f, 7, 32, [](int i) { return i & 4 ? 'o' : 'y'; });
}

void MarbleRunEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now = pace_.at(elapsed_ms);
  const Moment at{now / kStepMs + kBegun, float(now % kStepMs) / kStepMs};
  Pen pen(canvas.data());
  Stage stage{{pen, scale_, 0, 0}, palette_};
  if (close_up_) {
    const Point eye = machine_.eye(at.step, at.part);
    stage.left = -pen::round(kWidth / 2 - eye.x * float(scale_));
    stage.top = -pen::round(kRows / 2 - eye.y * float(scale_));
  }
  uint8_t *q = canvas.data();
  for (int y = 0; y < kRows; y++) {
    const uint8_t *cell = picture_.data() + (y + stage.top) * kWidth * scale_ + stage.left;
    for (const uint8_t *end = cell + kWidth; cell < end; cell++, q += 3)
      Pen::write(q, palette_[*cell]);
  }
  lift_(stage, at);
  switches_(stage, at);
  wheel_(stage, at);
  instruments_(stage, at);
  marbles_(stage, at);
  stage.stamp(drawing(kBox), 1, Machine::kBoxTop);
}

void MarbleRunEffect::lift_(const Stage &stage, const Moment &at) const {
  // The chain, a link of 2 every 4 units, back to the same place every 5 steps.
  const float up = (float(at.step % 5) + at.part) * kLiftPace;
  for (float y = 60 - up; y > 6; y -= 4)
    stage.box(kLiftX, y, 1, 2, stage.ink('d'));
  const float gone = float(at.step % Machine::kPeriod) + at.part;
  for (int i = 0; i < kLiftCups; i++) {
    const float y = kLiftFoot + 3 - (gone + float(i * Machine::kPeriod)) * kLiftPace;
    if (y > 8)
      stage.stamp(drawing(kLiftCup), kLiftX - 3, y - 1);
  }
}

// The see-saw and the gate lean to the side of the next marble, a little before it comes.
void MarbleRunEffect::switches_(const Stage &stage, const Moment &at) const {
  const auto lean = [&](int mark, auto side) {
    const uint64_t since = at.step + kLean - uint64_t(mark);
    const uint32_t marble = uint32_t(since / Machine::kPeriod);
    const float t = std::min(1.0f, (float(since % Machine::kPeriod) + at.part) / kLeaning);
    const float from = side(marble - 1), to = side(marble);
    return from + (to - from) * fx::smoothstep(t);
  };
  const float saw = 2.6f * lean(machine_.marks().share, [](uint32_t marble) {
    return Machine::way_of(marble) == Machine::BARS ? -1.0f : 1.0f;
  });
  const float gate = lean(machine_.marks().gate, [](uint32_t marble) {
    return Machine::way_of(marble | 1) == Machine::WHEEL ? 1.0f : -1.0f;  // | 1: those for the bars do not come here
  });
  const Rgb light = stage.ink('s'), dark = stage.ink('d'), axle = stage.ink('l');
  const float x = kSeeSaw.x, y = kSeeSaw.y;
  stage.line({x - 7, y - saw}, {x + 7, y + saw}, light);
  stage.line({x - 7, y + 1 - saw}, {x + 7, y + 1 + saw}, dark);
  stage.line({x, y + 2}, {x - 2, y + 6}, dark);
  stage.line({x, y + 2}, {x + 2, y + 6}, dark);
  stage.box(x - 1, y, 3, 2, axle);
  stage.line(kGate, {kGate.x + gate * 5, kGate.y - 1 - gate * 2}, light);
  stage.box(kGate.x - 1, kGate.y - 1, 2, 2, axle);
}

void MarbleRunEffect::wheel_(const Stage &stage, const Moment &at) const {
  // A cup is under each marble when it comes, and stays under it.
  const uint32_t turned = uint32_t((at.step - uint64_t(machine_.marks().wheel)) % kWheelTurn);
  const float angle = kMeet + (float(turned) + at.part) * kWheelPace;
  for (int i = 0; i < kCups; i++) {
    const float a = angle + float(i * 256 / kCups);
    stage.line(kHub, around(kHub, kReach - 4, kReach - 4, a), stage.ink('d'));
    const Point cup = around(kHub, kReach, kReach, a);
    const Rgb paint = kPaints[i % 6];
    stage.drawing(drawing(kWheelCup), cup.x - 3, cup.y + 1, [&](char) { return paint; });
  }
  stage.box(kHub.x - 1, kHub.y - 1, 3, 3, stage.ink('l'));
}

// The drum, the bars, the bell: lit when a marble touches them.
void MarbleRunEffect::instruments_(const Stage &stage, const Moment &at) const {
  const Machine::Marks &marks = machine_.marks();
  // From 1 when a marble touches something at the step `mark` of its way, down to 0.
  const auto struck = [&](int mark, auto plays) {
    const uint64_t since = at.step - uint64_t(mark);
    const float age = float(since % Machine::kPeriod) + at.part;
    return age < kLitFor && plays(Machine::way_of(uint32_t(since / Machine::kPeriod))) ? 1 - age / kLitFor : 0.0f;
  };

  const float beat = struck(marks.drum, [](Machine::Way way) { return way != Machine::BARS; });
  const Rgb skin = pen::mixed(stage.ink('D'), kStruck, beat);
  stage.drawing(drawing(kDrum), 100, 38 + beat * 1.4f,
                [&](char letter) { return letter == 'D' ? skin : stage.ink(letter); });

  for (int i = 0; i < Machine::kBars; i++) {
    const float note = struck(marks.bars[i], [](Machine::Way way) { return way == Machine::BARS; });
    const Point bar = kBars[i];
    const Rgb paint = kPaints[i];
    stage.box(bar.x - 3, bar.y + 2 + (note > 0.7f ? 1.0f : 0.0f), 7, 2, pen::mixed(paint, kStruck, note));
    if (note <= 0)
      continue;
    const Point lit = stage.at({bar.x, bar.y + 2});
    stage.on.glow(lit.x, lit.y, float(10 * stage.scale), paint, note * 0.8f);
    const int k = int(note * 256);
    stage.on.letters(drawing(kNote), pen::round(lit.x) - 1, pen::round(stage.y(bar.y - 8 - (1 - note) * 6)) + 1, false,
                     [&](uint8_t *q, uint8_t, int, int) { Pen::blend(q, paint, k); });
  }

  const float ring = struck(marks.bell, [](Machine::Way way) { return way == Machine::WHEEL; });
  const float swing = ring * 1.5f * fx::wave((float(at.step % 32) + at.part) * 24);
  stage.box(183, 22, 1, 3, stage.ink('d'));
  stage.stamp(drawing(kBell), 180 + swing, 25);
  if (ring > 0) {
    const Point lit = stage.at({183, 27});
    stage.on.glow(lit.x, lit.y, float(12 * stage.scale), kRinging, ring * 0.8f);
  }
}

void MarbleRunEffect::marbles_(const Stage &stage, const Moment &at) const {
  constexpr int kTrail = 14;    // steps
  constexpr float kFar = 24;    // units from the display: neither a marble nor its trail reach it
  const float far = kFar * float(stage.scale);
  const uint32_t last = uint32_t(at.step / Machine::kPeriod);
  const int since = int(at.step % Machine::kPeriod);
  for (int i = machine_.longest() / Machine::kPeriod; i >= 0; i--) {  // the oldest first
    const uint32_t marble = last - uint32_t(i);
    const Machine::Way way = Machine::way_of(marble);
    const int step = since + i * Machine::kPeriod;
    if (step >= machine_.length(way))
      continue;
    const Point middle = stage.at(machine_.place(way, step, at.part));
    if (middle.x < -far || middle.x > kWidth + far || middle.y < -far || middle.y > kRows + far)
      continue;
    const Rgb color = kMarbles[hash32(seed_, marble, 1) % 8];
    if (neon_) {
      for (int back = std::min(kTrail, step); back > 0; back--) {
        const Point there = stage.at(machine_.place(way, step - back, at.part));
        dot(stage.on, there, color, 128 * (1 - float(back) / (kTrail + 1)));
      }
      stage.on.glow(middle.x, middle.y, float(7 * stage.scale), color, 0.5f);
    }
    ball(stage.on, middle, Machine::kRadius * float(stage.scale), color);
  }
}

void register_marble_run(Registry &registry) { registry.effects().add<MarbleRunEffect>("marble_run"); }

}  // namespace megazillo
