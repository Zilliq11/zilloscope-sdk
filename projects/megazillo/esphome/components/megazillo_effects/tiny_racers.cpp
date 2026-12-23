#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "tiny_racers.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../zilloscope/types.h"
#include "cycles.h"
#include "pen.h"
#include "tiny_racers_art.h"
#include "tiny_racers_draws.h"

namespace megazillo {

using namespace zilloscope;
using namespace tiny_racers;

namespace {

constexpr Rgb kBlack(0, 0, 0), kWhite(255, 255, 255), kVeil(10, 6, 20), kOutline(16, 10, 24);
constexpr float kSize = 17;  // of a vehicle, the pixels of its whole width
constexpr int kTitle = 60;   // steps
constexpr int kFadeIn = 8, kFadeOut = 10;
constexpr int kCurtain = 34;  // steps from the last point to the winner's screen

// ---- what the drawings say ----

// The colours of a driver's vehicle by letter, packed so that several points add up at once: red and blue, then green
// and a count of one; nothing at all for a blank.
struct Paint {
  struct {
    uint32_t red_blue, green_one;
  } of[128];
};
constexpr Paint paint_of(const Driver &driver) {
  Paint paint{};
  const auto give = [&paint](char key, const Rgb &c) {
    paint.of[uint8_t(key)] = {uint32_t(c.r) << 16 | c.b, uint32_t(c.g) << 16 | 1};
  };
  for (const Ink &ink : kVehicleInks)
    give(ink.key, ink.color);
  give('P', driver.shade);
  give('Q', driver.body);
  give('R', driver.light);
  return paint;
}
constexpr Paint kPaints[Race::kDrivers] = {paint_of(kDrivers[0]), paint_of(kDrivers[1]), paint_of(kDrivers[2]),
                                           paint_of(kDrivers[3])};

// What they ride in each place.
enum class Ride : uint8_t { WHEELS, BOAT, AIRBOAT, GLIDER, PROPELLER };
struct Vehicle {
  Drawing body;
  Ride ride;
  bool floats() const { return ride == Ride::BOAT || ride == Ride::AIRBOAT; }
  bool flies() const { return ride == Ride::GLIDER || ride == Ride::PROPELLER; }
};
constexpr Vehicle kVehicles[] = {
    {drawing(kCoupe), Ride::WHEELS},       {drawing(kOpenWheels), Ride::WHEELS},
    {drawing(kBuggy), Ride::WHEELS},       {drawing(kCoupe), Ride::WHEELS},
    {drawing(kMotorboat), Ride::BOAT},     {drawing(kAirboat), Ride::AIRBOAT},
    {drawing(kPaperPlane), Ride::GLIDER},  {drawing(kPropellerPlane), Ride::PROPELLER},
};
const Vehicle &vehicle_on(const Table &table) { return kVehicles[table.place()]; }
static_assert(sizeof(kVehicles) / sizeof(kVehicles[0]) == kPlaceCount, "a vehicle for every place");
static_assert(sizeof(kPlaceColors) / sizeof(kPlaceColors[0]) == kPlaceCount, "the colours of every place");

int part(float k) { return int(std::clamp(k, 0.0f, 1.0f) * 256); }

// A drawing turned at any angle, `size` pixels for its whole width, its middle at (x, y): kGrain x kGrain points a
// pixel. Calls draw(x, y, colour, part of the pixel in 256ths), rows and columns within `bounds`.
template<int kGrain, typename Draw>
void turned(const Drawing &body, const Paint &paint, float x, float y, float angle, float size, const Area &bounds,
            const Draw &draw) {
  constexpr float kOne = 65536;  // fixed point: columns and rows of the drawing
  constexpr int kPoints = kGrain * kGrain;
  if (!(size > 1))
    return;
  const float per_pixel = float(body.w) / size, c = fx::wave(angle + 64), s = fx::wave(angle);
  const float wide = size / 2 + 0.8f, high = size * float(body.h) / float(body.w) / 2 + 0.8f;  // half of it, and more
  const float down = std::fabs(s) * wide + std::fabs(c) * high;
  const int step_u = int(c * per_pixel / kGrain * kOne), step_v = int(-s * per_pixel / kGrain * kOne);
  const int across_u = -step_v, across_v = step_u;  // a row of points below
  const int bottom = std::min(bounds.y1, pen::ceil(y + down));
  for (int j = std::max(bounds.y0, pen::floor(y - down)); j < bottom; j++) {
    // The columns between the four sides of the drawing.
    const float dy = float(j) + 0.5f - y;
    float left = -40, right = 40;
    const auto between = [&](float slope, float at, float most) {  // where |slope * x + at| < most
      if (std::fabs(slope) < 0.02f)
        return;
      const float middle = -at / slope, half = most / std::fabs(slope);
      left = std::max(left, middle - half);
      right = std::min(right, middle + half);
    };
    between(c, dy * s, wide);
    between(-s, dy * c, high);
    const int first = std::max(bounds.x0, pen::floor(x + left)), last = std::min(bounds.x1, pen::ceil(x + right));
    if (first >= last)
      continue;
    const float dx = float(first) + 0.5f / kGrain - x, top = float(j) + 0.5f / kGrain - y;
    int u = int(((dx * c + top * s) * per_pixel + float(body.w) / 2) * kOne);
    int v = int(((top * c - dx * s) * per_pixel + float(body.h) / 2) * kOne);
    for (int i = first; i < last; i++, u += step_u * kGrain, v += step_v * kGrain) {
      uint32_t red_blue = 0, green_points = 0;
      for (int n = 0, row_u = u, row_v = v; n < kGrain; n++, row_u += across_u, row_v += across_v)
        for (int m = 0, at_u = row_u, at_v = row_v; m < kGrain; m++, at_u += step_u, at_v += step_v) {
          const unsigned column = unsigned(at_u >> 16), row = unsigned(at_v >> 16);
          if (column >= unsigned(body.w) || row >= unsigned(body.h))
            continue;
          const auto &ink = paint.of[uint8_t(body.rows[row][column])];
          red_blue += ink.red_blue;
          green_points += ink.green_one;
        }
      if (const uint32_t points = green_points & 0xFFFF)
        draw(i, j,
             Rgb(uint8_t((red_blue >> 16) / points), uint8_t((green_points >> 16) / points),
                 uint8_t((red_blue & 0xFFFF) / points)),
             int(points) * 256 / kPoints);
    }
  }
}

void blend(Pen &pen, int x, int y, Rgb c, int k) {
  if (uint8_t *q = pen.at(x, y))
    Pen::blend(q, c, k);
}
void blend(Pen &pen, float x, float y, Rgb c, int k) { blend(pen, pen::round(x), pen::round(y), c, k); }

void blend_disc(Pen &pen, float cx, float cy, float r, Rgb c, int k) {
  if (k <= 0)
    return;
  Pen::rows_of_disc(cx, cy, r, [&](int y, int left, int right) {
    uint8_t *q = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, q += 3)
      Pen::blend(q, c, k);
  });
}

// Light at a place between pixels, shared by the four around it.
void add_between(Pen &pen, float x, float y, Rgb c, float k) {
  const int left = pen::floor(x), top = pen::floor(y);
  const float u = x - float(left), v = y - float(top);
  pen.add(left, top, c, part(k * (1 - u) * (1 - v)));
  pen.add(left + 1, top, c, part(k * u * (1 - v)));
  pen.add(left, top + 1, c, part(k * (1 - u) * v));
  pen.add(left + 1, top + 1, c, part(k * u * v));
}

// Letters with a dark outline. '+' is the only sign that the pen does not know.
void write_words(Pen &pen, const char *text, int x, int y, Rgb color, int scale) {
  const auto once = [&](int left, int top, Rgb c) {
    pen.text(text, left, top, c, scale);
    if (text[0] == '+') {
      pen.rect(left + scale, top + scale, scale, 3 * scale, c);
      pen.rect(left, top + 2 * scale, 3 * scale, scale, c);
    }
  };
  constexpr int kAround[][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {1, 1}};
  for (const auto &by : kAround)
    once(x + by[0], y + by[1], kOutline);
  once(x, y, color);
}
void write_middle(Pen &pen, const char *text, int y, Rgb color, int scale) {
  write_words(pen, text, (Pen::kWidth - Pen::text_width(text, scale)) >> 1, y, color, scale);
}

}  // namespace

TinyRacersEffect::TinyRacersEffect(const Params &params)
    : stay_(place_of(params, "place",
                     {"breakfast", "desk", "workbench", "billiards", "bath", "pond", "bedroom", "garden"})),
      hud_(param_bool(params, "hud", true)), pace_(params) {
  for (int i = 0; i < kGlints; i++)
    glints_[i] = int16_t(pen::round(fx::wave(float(i) * (256.0f / kGlints)) * 1024));
}

void TinyRacersEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  first_ = int(hash32(seed_, 5) % uint32_t(kPlaceCount));
  begun_ = false;
  for (Stage &stage : stages_)
    stage.picture.assign(size_t(kWidth) * kHeight * 3, 0);
  shelf_.begin();
}

// ======================= the races in turn =======================

Place TinyRacersEffect::place_of_(uint32_t number) const {
  return Place(stay_ == kTour ? (uint32_t(first_) + number) % kPlaceCount : uint32_t(stay_));
}

void TinyRacersEffect::begin_(int stage, uint32_t number) {
  const Place place = place_of_(number);
  stages_[stage].draw = draw_of(seed_, place, stay_ == kTour ? number / kPlaceCount : number);
  stages_[stage].table.begin(place, stages_[stage].draw, shelf_, stage);
  stages_[stage].rows = 0;
}

// A part of what a race needs before its first step.
void TinyRacersEffect::prepare_(Stage &stage) {
  stage.table.prepare();
  if (stage.table.ready())
    stage.race.begin(stage.table.circuit(), stage.draw);
}

// A little of the work to do before a race is shown: its table, the things in its first picture, that picture. False
// when it is all done.
bool TinyRacersEffect::make_ready_(Stage &stage) {
  if (!stage.table.ready()) {
    prepare_(stage);
    return true;
  }
  const int x = stage.race.view_x(), y = stage.race.view_y();
  if (stage.table.brush({x, y, x + kWidth, y + kHeight}, 0, 0))
    return true;
  if (stage.rows == kHeight)
    return false;
  stage.left = x;
  stage.top = y;
  stage.table.paint({x, y + stage.rows, x + kWidth, y + stage.rows + 1}, stage.picture.data());
  stage.rows++;
  return true;
}

// The race of this number, up to a step of it: one step more, or from its start for a mirror that joins.
void TinyRacersEffect::play_(uint32_t number, int at) {
  if (!begun_ || number != number_) {
    if (begun_ && number == number_ + 1)
      shown_ ^= 1;
    else
      begin_(shown_, number);
    begin_(shown_ ^ 1, number + 1);
    number_ = number;
    begun_ = true;
  }
  if (opening_(at))
    return;
  Stage &stage = stages_[shown_];
  while (!stage.table.ready())
    prepare_(stage);
  if (stage.race.at() > at + 1)
    stage.race.begin(stage.table.circuit(), stage.draw);
  while (stage.race.at() <= at)
    stage.race.step();
}

// Paints what has come into the picture.
void TinyRacersEffect::scroll_(Stage &stage) {
  const int x = stage.race.view_x(), y = stage.race.view_y(), dx = x - stage.left, dy = y - stage.top;
  uint8_t *picture = stage.picture.data();
  if (std::abs(dx) >= kWidth || std::abs(dy) >= kHeight || (stage.rows < kHeight && (dx || dy))) {
    stage.rows = 0;
  } else if (stage.rows == kHeight) {
    if (dx)
      stage.table.paint({dx > 0 ? stage.left + kWidth : x, y, dx > 0 ? x + kWidth : stage.left, y + kHeight}, picture);
    if (dy)
      stage.table.paint({std::max(x, stage.left), dy > 0 ? stage.top + kHeight : y, std::min(x, stage.left) + kWidth,
                         dy > 0 ? y + kHeight : stage.top},
                        picture);
  }
  stage.table.paint({x, y + stage.rows, x + kWidth, y + kHeight}, picture);  // what is missing of a first picture
  stage.rows = kHeight;
  stage.left = x;
  stage.top = y;
}

// What is shown first, if it is not ready yet, the things that the picture will come to, then the next race.
void TinyRacersEffect::work_ahead_(int most) {
  Stage &stage = stages_[shown_], &next = stages_[shown_ ^ 1];
  const int until = work().spent + most;
  while (work().spent < until) {
    if (make_ready_(stage))
      continue;
    const Area seen{stage.left, stage.top, stage.left + kWidth, stage.top + kHeight};
    if (!stage.table.brush(seen, stage.race.car(stage.race.leader()).s, stage.table.circuit().count()) &&
        !make_ready_(next))
      return;
  }
}

Table::Work TinyRacersEffect::work() const {
  const Table::Work &one = stages_[0].table.work(), &other = stages_[1].table.work();
  return {one.brushed + other.brushed, one.laid + other.laid, one.spent + other.spent};
}

void TinyRacersEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  Pen pen(canvas.data());
  const uint64_t step = pace_.at(elapsed_ms) / kStepMs;
  const int at = int(step % Race::kSlot);
  const int played = int(std::clamp<int64_t>(int64_t(step - step_), 1, 4));  // more than one at a higher speed
  const int before = work().spent;
  step_ = step;
  play_(uint32_t(step / Race::kSlot), at);
  if (opening_(at)) {
    canvas.clear();
    draw_words_(pen, at);
    work_ahead_(kOpeningWork * played);
    return;
  }
  Stage &stage = stages_[shown_];
  scroll_(stage);
  const Vehicle &vehicle = vehicle_on(stage.table);
  draw_table_(pen);
  if (vehicle.floats())
    draw_glints_(pen, at);
  draw_tracks_(pen, at);
  if (vehicle.floats())
    draw_wakes_(pen);
  draw_dust_(pen, at);
  draw_vehicles_(pen, at);
  if (vehicle.flies())
    draw_clouds_(pen, at);
  draw_events_(pen, at);
  if (hud_)
    draw_points_(pen);
  draw_winner_(pen, at);
  const int since = number_ ? at : at - kOpening, left = Race::kSlot - at;
  const float dark = since < kFadeIn  ? 1 - float(since) / kFadeIn
                     : left < kFadeOut ? 1 - float(left) / kFadeOut
                                       : 0.0f;
  if (dark > 0)
    pen.veil(0, 0, kWidth, kHeight, kBlack, part(dark));
  draw_words_(pen, at);
  int jumping = 0;  // who jumps is drawn larger, and apart from their shadow
  for (int i = 0; i < Race::kDrivers; i++)
    jumping += !stage.race.car(i).out && stage.race.car(i).high > 0;
  work_ahead_(kWork * played - (work().spent - before) - 100 * jumping);
}

// ======================= the table =======================

void TinyRacersEffect::draw_table_(Pen &pen) const {
  const Stage &stage = stages_[shown_];
  const int column = stage.left % kWidth;
  for (int y = 0; y < kHeight; y++) {
    const uint8_t *row = &stage.picture[size_t((y + stage.top) % kHeight) * kWidth * 3];
    std::memcpy(pen.row(y), row + column * 3, size_t(kWidth - column) * 3);
    std::memcpy(pen.row(y) + (kWidth - column) * 3, row, size_t(column) * 3);
  }
}

// The light that plays on the water: where two waves that bend each other are both high.
void TinyRacersEffect::draw_glints_(Pen &pen, int at) const {
  constexpr int kPer = kGlints / 256, kLow = 1280;  // 1024ths
  constexpr Rgb kLight(70, 90, 90);
  const Stage &stage = stages_[shown_];
  int16_t bend[kWidth];  // of the second wave, in each column
  for (int x = 0; x < kWidth; x++)
    bend[x] = int16_t(pen::round(24 * kPer * fx::isin((x + stage.left) * 3)));
  const float t = float(at);
  for (int y = 0; y < kHeight; y++) {
    const int v = y + stage.top;
    int first = pen::round((t * 1.3f + 30 * fx::isin(v * 4 + at)) * kPer) + stage.left * 5 * kPer;
    const int second = pen::round((float(v * 9) - t * 1.7f) * kPer);
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3, first += 5 * kPer) {
      const int light = glints_[first & (kGlints - 1)] + glints_[(second + bend[x]) & (kGlints - 1)];
      if (light > kLow && q[2] > q[0] + 70)  // on the water only
        Pen::light(q, kLight, (light - kLow) * 282 >> 10);
    }
  }
}

// ======================= who races =======================

// Where they slid: rubber on the table, foam on the water, two threads of air behind the wings.
void TinyRacersEffect::draw_tracks_(Pen &pen, int at) const {
  const Race &race = stages_[shown_].race;
  const Vehicle &vehicle = vehicle_on(table());
  for (int i = 0; i < race.mark_count(); i++) {
    const Race::Mark &mark = race.mark(i);
    const auto [x, y] = seen_(mark.x, mark.y);
    const float age = float(at - mark.at);
    if (vehicle.floats()) {
      if (age < 40)
        blend_disc(pen, x, y, 1 + age * 0.08f, Rgb(230, 250, 255), part(0.3f * (1 - age / 40)));
    } else if (vehicle.flies()) {
      if (age < 26)
        for (const float side : {-6.0f, 6.0f})
          add_between(pen, x - mark.ahead_y * side, y + mark.ahead_x * side, Rgb(130, 136, 150), 0.7f * (1 - age / 26));
    } else if (age < 200) {
      for (const float side : {-3.0f, 3.0f})
        for (const float ahead : {0.0f, 1.4f})
          blend(pen, x - mark.ahead_y * side + mark.ahead_x * ahead, y + mark.ahead_x * side + mark.ahead_y * ahead,
                Rgb(30, 20, 26), part(0.4f * (1 - age / 200)));
    }
  }
}

// Two lines of foam behind each boat.
void TinyRacersEffect::draw_wakes_(Pen &pen) const {
  constexpr int kLong = 12;
  const Race &race = stages_[shown_].race;
  const Circuit &road = table().circuit();
  for (int driver = 0; driver < Race::kDrivers; driver++) {
    const Race::Car &car = race.car(driver);
    if (car.out || car.v <= 0.5f)
      continue;
    for (int i = 1; i < kLong; i++) {
      const Point place = road.at(car.s - float(i) * 0.9f, car.d), p = seen_(place.x, place.y);
      const float angle = road.turn(car.s - float(i)), away = 1.5f + float(i) * 0.7f;
      const float across = fx::wave(angle) * away, down = fx::wave(angle + 64) * away;
      for (const float side : {-1.0f, 1.0f})
        blend(pen, p.x - across * side, p.y + down * side, Rgb(240, 252, 255), part(0.75f * (1 - float(i) / kLong)));
    }
  }
}

void TinyRacersEffect::draw_dust_(Pen &pen, int at) const {
  const Race &race = stages_[shown_].race;
  const float light = vehicle_on(table()).flies() ? 0.2f : 0.34f;
  for (int i = 0; i < race.puff_count(); i++) {
    const Race::Puff &puff = race.puff(i);
    if (puff.driver >= 0)
      continue;
    const Point p = seen_(puff.x, puff.y);
    const float age = float(at - puff.at);
    blend_disc(pen, p.x, p.y, 1.6f + age * 0.12f, Rgb(236, 232, 226), part(light * (1 - age / 26)));
  }
}

// The one who jumps last, over the others.
void TinyRacersEffect::draw_vehicles_(Pen &pen, int at) {
  const Race &race = stages_[shown_].race;
  int order[Race::kDrivers], count = 0;
  for (int i = 0; i < Race::kDrivers; i++) {
    if (race.car(i).out)
      continue;
    int j = count++;
    for (; j > 0 && race.car(order[j - 1]).high > race.car(i).high; j--)
      order[j] = order[j - 1];
    order[j] = i;
  }
  for (int i = 0; i < count; i++)
    draw_vehicle_(pen, race.car(order[i]), order[i], at);
}

// A driver's vehicle in shot_, its middle at (x, y) of the display.
template<int kGrain>
void TinyRacersEffect::shoot_(const Race::Car &car, int driver, float x, float y, float size) {
  const int left = pen::floor(x) - kShot / 2, top = pen::floor(y) - kShot / 2;
  const int reach = std::min(int(size * 0.72f) + 2, kShot / 2);  // from its middle to a corner
  const int first = kShot / 2 - reach, last = kShot / 2 + reach;
  for (int j = first; j < last; j++)
    std::fill(shot_.pixels + j * kShot + first, shot_.pixels + j * kShot + last, Shot::Pixel{});
  shot_.left = shot_.top = 1 << 20;
  shot_.right = shot_.bottom = -(1 << 20);
  turned<kGrain>(vehicle_on(table()).body, kPaints[driver], x, y, car.angle, size,
                 {left + first, top + first, left + last, top + last}, [&](int i, int j, Rgb c, int k) {
                   shot_.pixels[(j - top) * kShot + i - left] = {c, uint8_t(std::min(k, 255))};
                   shot_.left = std::min(shot_.left, i);
                   shot_.right = std::max(shot_.right, i + 1);
                   shot_.top = std::min(shot_.top, j);
                   shot_.bottom = std::max(shot_.bottom, j + 1);
                 });
}

void TinyRacersEffect::draw_vehicle_(Pen &pen, const Race::Car &car, int driver, int at) {
  const Vehicle &vehicle = vehicle_on(table());
  const Point middle = seen_(car.x, car.y);
  const float x = middle.x, y = middle.y;
  if (x < -40 || y < -40 || x > float(kWidth + 40) || y > float(kHeight + 40))
    return;
  // Calls draw(pixel, colour, part) for what is seen of the shot, moved by so many pixels.
  const auto show = [&](int by, const auto &draw) {
    const int corner_x = pen::floor(x) - kShot / 2, corner_y = pen::floor(y) - kShot / 2;
    const int left = std::max(shot_.left, -by), right = std::min(shot_.right, kWidth - by);
    for (int j = std::max(shot_.top, -by); j < std::min(shot_.bottom, kHeight - by); j++) {
      if (left >= right)
        return;
      const Shot::Pixel *p = &shot_.pixels[(j - corner_y) * kShot + left - corner_x];
      uint8_t *q = pen.row(j + by) + (left + by) * 3;
      for (int i = left; i < right; i++, p++, q += 3)
        if (p->part)
          draw(q, p->color, p->part);
    }
  };
  constexpr Rgb kShade(6, 4, 16);
  const int dark = vehicle.flies() ? 87 : 118;  // 256ths
  const float above = vehicle.flies() ? 9 : 2;  // what its shadow is away from it, in pixels, when it does not jump
  if (car.high > 0) {  // the vehicle grows and its shadow goes away, softer
    shoot_<2>(car, driver, x, y, kSize);
    show(pen::round(above + car.high * 10), [&](uint8_t *q, Rgb, int k) { Pen::blend(q, kShade, k * dark >> 8); });
    shoot_<3>(car, driver, x, y, kSize * (1 + car.high * 0.34f));
  } else {
    shoot_<3>(car, driver, x, y, kSize);
    show(int(above), [&](uint8_t *q, Rgb, int k) { Pen::blend(q, kShade, k * dark >> 8); });
  }
  show(0, [&](uint8_t *q, Rgb c, int k) {
    if (k == 255)
      Pen::write(q, c);
    else
      Pen::blend(q, c, k);
  });

  const float size = kSize * (1 + car.high * 0.34f), c = fx::wave(car.angle + 64), s = fx::wave(car.angle);
  if (vehicle.ride == Ride::PROPELLER) {  // a bright blade that turns, in a pale disc seen from the side
    const float half = size * 0.3f, blade = half * std::fabs(fx::isin(at * 53 + driver * 60));
    const float nose_x = x + c * size * 0.5f, nose_y = y + s * size * 0.5f;
    for (float across = -half; across <= half; across += 1)
      blend(pen, nose_x - s * across, nose_y + c * across, Rgb(250, 250, 240),
            std::fabs(across) < blade ? 230 : 77);
  } else if (vehicle.ride == Ride::AIRBOAT) {
    const float fan_x = x - c * size * 0.46f, fan_y = y - s * size * 0.46f;
    for (int across = -4; across <= 4; across++)
      if ((across + 4 + at) % 3)
        blend(pen, fan_x - s * float(across), fan_y + c * float(across), Rgb(230, 240, 240), 154);
  }
}

// ======================= above them =======================

// Four light clouds, nearer than the planes: the picture goes a little faster under them.
void TinyRacersEffect::draw_clouds_(Pen &pen, int at) const {
  constexpr float kNearer = 1.15f, kRound = 1100;
  const Stage &stage = stages_[shown_];
  for (uint32_t i = 0; i < 4; i++) {
    const uint32_t hash = hash32(i, 63);
    const float drift = 0.25f + float((hash >> 12) % 20) / 60;
    const float x = fx::wrapf(float(hash % 900) + float(at) * drift - float(stage.left) * kNearer, kRound) - 150;
    const float y = fx::wrapf(float((hash >> 8) % 260) - float(stage.top) * kNearer, 260) - 60;
    for (uint32_t j = 0; j < 5; j++) {
      const float r = float(6 + (hash >> (j * 3)) % 6), per = 1 / (r * r);
      const float cx = x + float(j * 7), cy = y + float((hash >> j) & 3) - (j == 2 ? 4 : 0);
      // 51 256ths in the middle, nothing at the side: a parabola, by its differences, in 65536ths of those.
      constexpr float kMost = 51 * 65536;
      const int bend = int(2 * kMost * per);
      Pen::rows_of_disc(cx, cy, r, [&](int row, int left, int right) {
        const float dx = float(left) - cx, dy = float(row) - cy;
        int light = int((1 - (dx * dx + dy * dy) * per) * kMost), change = -int((2 * dx + 1) * per * kMost);
        uint8_t *q = pen.row(row) + left * 3;
        for (int column = left; column <= right; column++, q += 3, light += change, change -= bend) {
          const int k = std::max(light, 0) >> 16;
          q[0] = uint8_t(q[0] + ((255 - q[0]) * k >> 8));
          q[1] = uint8_t(q[1] + ((255 - q[1]) * k >> 8));
          q[2] = uint8_t(q[2] + ((255 - q[2]) * k >> 8));
        }
      });
    }
  }
}

// Who is out, in a ring of their colour; who scores.
void TinyRacersEffect::draw_events_(Pen &pen, int at) const {
  const Race &race = stages_[shown_].race;
  for (int i = 0; i < race.puff_count(); i++) {
    const Race::Puff &puff = race.puff(i);
    if (puff.driver < 0)
      continue;
    const auto [x, y] = seen_(puff.x, puff.y);
    const float age = float(at - puff.at);
    const Rgb light = kDrivers[puff.driver].light;
    pen.ring(x, y, 2 + age * 0.7f, 2, light, 1 - age / 26);
    for (int spark = 0; spark < 256; spark += 32)
      pen.put(pen::floor(x + fx::icos(spark) * age * 0.9f), pen::floor(y + fx::isin(spark) * age * 0.9f), light);
  }
  if (!race.rest() || race.over())
    return;
  const Race::Car &car = race.car(race.scored());
  const Rgb light = kDrivers[race.scored()].light;
  const int since = Race::kRest - race.rest(), beat = since % 20;
  const auto [x, y] = seen_(car.x, car.y);
  pen.ring(x, y, kSize * 0.7f + float(beat) * 0.5f, 1.5f, light, 0.9f * (1 - float(beat) / 20));
  if (since > 4)
    write_words(pen, "+1", std::clamp(pen::round(x) - 7, 2, kWidth - 16),
                std::clamp(pen::round(y) - 24 - std::min(4, since >> 2), 2, kHeight - 12), light, 2);
}

void TinyRacersEffect::draw_points_(Pen &pen) const {
  const Race &race = stages_[shown_].race;
  for (int i = 0; i < Race::kDrivers; i++) {
    const Driver &driver = kDrivers[i];
    const Race::Car &car = race.car(i);
    const Rgb empty = pen::scaled(driver.shade, car.out ? 0.19f : 0.55f);
    for (int k = 0; k < Race::kGoal; k++) {
      pen.rect(2 + k * 5, 2 + i * 6, 5, 5, kOutline);
      pen.rect(3 + k * 5, 3 + i * 6, 3, 3, k < car.points ? driver.light : empty);
    }
  }
}

// The place and the number of the race, then "GO!".
void TinyRacersEffect::draw_words_(Pen &pen, int at) const {
  const PlaceColors &place = kPlaceColors[table().place()];
  if (at < kTitle) {
    const float open = at < 8 ? float(at) / 8 : at > kTitle - 10 ? float(kTitle - at) / 10 : 1.0f;
    pen.veil(0, 20, kWidth, 24, kVeil, part(0.6f * open));
    if (open > 0.5f) {
      char text[8];
      std::snprintf(text, sizeof(text), "RACE %d", int(number_ % 9) + 1);
      write_middle(pen, place.name, 24, place.ink, 2);
      write_middle(pen, text, 37, kWhite, 1);
    }
  } else if (at < kTitle + 32 && !race().waiting()) {
    write_middle(pen, "GO!", 26, Rgb(130, 255, 120), 2);
  }
}

// The table goes dark, and the winner's vehicle turns, large, under confetti.
void TinyRacersEffect::draw_winner_(Pen &pen, int at) const {
  const Race &race = stages_[shown_].race;
  const int since = at - race.over() - kCurtain;
  if (!race.over() || since <= 0)
    return;
  const Driver &driver = kDrivers[race.winner()];
  pen.veil(0, 0, kWidth, kHeight, kVeil, part(0.72f * std::min(1.0f, float(since) / 14)));
  if (since <= 6)
    return;
  turned<2>(vehicle_on(table()).body, kPaints[race.winner()], 42, 32,
            fx::wrapf(float(at) * 0.035f * fx::kUnits, 256), 52 * fx::smoothstep(0, 16, float(since - 6)),
            {0, 0, kWidth, kHeight}, [&](int x, int y, Rgb c, int k) { Pen::blend(pen.at(x, y), c, k); });
  for (int i = 0; i < 40; i++) {
    const uint32_t hash = hash32(uint32_t(i), 41);
    const float x = float(int(hash % 230) - 20) + 6 * fx::isin(at * 3 + i * 40);
    const float fall = 0.5f + float((hash >> 17) % 50) / 80;
    const float y = fx::wrapf(float((hash >> 9) % 90) + float(since) * fall, 90) - 14;
    pen.rect(pen::round(x), pen::round(y), 2, 1 + ((at + i) >> 2 & 1), kDrivers[i & 3].light);
  }
  write_words(pen, driver.name, 82, 18, driver.light, 2);
  write_words(pen, "WINS THE RACE", 82, 36, kWhite, 1);
}

void register_tiny_racers(Registry &registry) { registry.effects().add<TinyRacersEffect>("tiny_racers"); }

}  // namespace megazillo
