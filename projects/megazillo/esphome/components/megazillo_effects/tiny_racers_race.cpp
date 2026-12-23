#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "tiny_racers_race.h"

#include <algorithm>

#include "cycles.h"
#include "tiny_racers_art.h"

namespace megazillo {
namespace tiny_racers {

using namespace zilloscope;

namespace {

struct Road {
  const RoadPoint *points;
  int count;
};
template<size_t N> constexpr Road road(const RoadPoint (&points)[N]) { return {points, int(N)}; }
constexpr Road kRoads[] = {road(kBreakfastRoad), road(kDeskRoad), road(kWorkbenchRoad), road(kBilliardsRoad),
                           road(kBathRoad),      road(kPondRoad), road(kBedroomRoad),   road(kGardenRoad)};
static_assert(sizeof(kRoads) / sizeof(kRoads[0]) == kPlaceCount, "a road for every place");
static_assert(sizeof(kDrivers) / sizeof(kDrivers[0]) == Race::kDrivers, "the drivers of a race");

float hypotenuse(float x, float y) { return std::sqrt(x * x + y * y); }

// What is left of v once whole turns of n are taken away, 0 to n.
float around(float v, float n) { return v - n * fx::floor(v / n); }

}  // namespace

// ======================= the road =======================

void Circuit::begin(Place place, uint32_t draw, int part) {
  static_assert(kRows % kBands == 0, "whole bands");
  constexpr int kBand = kRows / kBands;
  if (part == 0) {
    rng_ = rng_of(draw, 0, 21);
    draw_road_(place);
    jump_ = straight_(fx::below(rng_, count_));
    draw_spills_();
  } else if (part <= kBands) {
    if (part == 1) {
      std::fill(nearest_, nearest_ + kColumns * kRows, kNone);
      for (int i = 0; i < count_; i++) {
        const int column = int(x_[i]) / kCell, row = int(y_[i]) / kCell;
        uint16_t &cell = nearest_[row * kColumns + column];
        if (cell == kNone || square_(i, middle(column), middle(row)) < square_(cell, middle(column), middle(row)))
          cell = uint16_t(i);
      }
    }
    for (int row = (part - 1) * kBand; row < part * kBand; row++)
      sweep_(row, 1);
  } else {
    for (int n = (part - 1 - kBands) * kBand; n < (part - kBands) * kBand; n++)
      sweep_(kRows - 1 - n, -1);
  }
}

// What is spilt on it, away from the ramp and from the start.
void Circuit::draw_spills_() {
  spill_count_ = 0;
  for (int i = 0; i < kSpills; i++) {
    const int s = fx::below(rng_, count_), from_jump = wrap(s - jump_ + count_ / 2) - count_ / 2;
    if (std::abs(from_jump) <= 26 || s <= 24 || s >= count_ - 14)
      continue;
    Spill &spill = spills_[spill_count_++];
    spill.s = s;
    const float side = rng_.below(2) ? 1.0f : -1.0f;
    spill.d = side * float(6 + rng_.below(6));
    spill.radius = float(6 + rng_.below(4));
    spill.shape = fx::below(rng_, 99);
  }
}

// A row of the map, after the one above (step 1) or below (-1): each cell takes the nearest of the marks that its
// neighbours know, along the row and back.
void Circuit::sweep_(int row, int step) {
  uint16_t *cells = nearest_ + row * kColumns;
  const uint16_t *before = row - step >= 0 && row - step < kRows ? cells - step * kColumns : nullptr;
  const float y = middle(row);
  const auto ask = [&](int column, uint16_t other, float &best) {
    if (other == kNone || other == cells[column])
      return;
    if (const float square = square_(other, middle(column), y); square < best) {
      best = square;
      cells[column] = other;
    }
  };
  for (const int way : {1, -1})
    for (int n = 0; n < kColumns; n++) {
      const int column = way > 0 ? n : kColumns - 1 - n;
      float best = cells[column] == kNone ? 1e9f : square_(cells[column], middle(column), y);
      if (n > 0)
        ask(column, cells[column - way], best);
      if (way > 0 && before)
        for (int i = std::max(column - 1, 0); i <= std::min(column + 1, kColumns - 1); i++)
          ask(column, before[i], best);
    }
}

// A smooth line through the points, then its marks, all as far from each other along it.
void Circuit::draw_road_(Place place) {
  constexpr int kPieces = 24;  // from a point to the next
  const bool mirrored = rng_.below(2), upside_down = rng_.below(2);
  const Road &road = kRoads[place];
  const auto corner = [&](int i) {
    const RoadPoint &p = road.points[(i + road.count) % road.count];
    return Point{float(mirrored ? kWide - p.x : p.x), float(upside_down ? kHigh - p.y : p.y)};
  };
  count_ = 0;
  const auto add = [&](Point p) {
    if (count_ < kMost) {
      x_[count_] = p.x;
      y_[count_++] = p.y;
    }
  };
  Point from = corner(0);
  add(from);
  float left = kApart;
  for (int i = 0; i < road.count; i++) {
    const Point a = corner(i - 1), b = corner(i), c = corner(i + 1), d = corner(i + 2);
    for (int k = 1; k <= kPieces; k++) {
      const float t = float(k) / kPieces, t2 = t * t, t3 = t2 * t;
      const auto along = [&](float p, float q, float r, float s) {
        return 0.5f * (2 * q + (r - p) * t + (2 * p - 5 * q + 4 * r - s) * t2 + (3 * q - p - 3 * r + s) * t3);
      };
      const Point to{along(a.x, b.x, c.x, d.x), along(a.y, b.y, c.y, d.y)};
      float length = hypotenuse(to.x - from.x, to.y - from.y);
      while (length >= left) {
        const float part = left / length;
        from = {from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part};
        length -= left;
        add(from);
        left = kApart;
      }
      left -= length;
      from = to;
    }
  }
  if (hypotenuse(x_[count_ - 1] - x_[0], y_[count_ - 1] - y_[0]) < 2.5f)
    count_--;
  for (int i = 0; i < count_; i++) {
    const int next = wrap(i + 1), before = wrap(i - 1);
    angle_[i] = direction(x_[next] - x_[before], y_[next] - y_[before]);
    ahead_x_[i] = fx::wave(angle_[i] + 64);
    ahead_y_[i] = fx::wave(angle_[i]);
  }
  for (int i = 0; i < count_; i++)
    bend_[i] = half_turn(angle_[wrap(i + 3)] - angle_[wrap(i - 3)]) / (6 * kApart * fx::kUnits);
}

// The straightest part of the road, away from the start: the first one after `from` when several are as straight.
int Circuit::straight_(int from) const {
  float least = 1e9f;
  int best = 0;
  for (int i = 20; i <= count_ - 30; i++) {
    float most = 0;
    for (int k = -4; k < 20; k++)
      most = std::max(most, std::fabs(bend_[wrap(i + k)]));
    const float score = most * 100 + float(wrap(i - from)) * 0.002f;
    if (score < least) {
      least = score;
      best = i;
    }
  }
  return best;
}

Point Circuit::at(float s, float d) const {
  const float whole = fx::floor(s), t = s - whole;
  const int i = wrap(int(whole)), j = i + 1 < count_ ? i + 1 : 0;
  // Across the road, it turns from a mark to the next: nobody jumps aside when they pass one.
  const float across_x = -(ahead_y_[i] + (ahead_y_[j] - ahead_y_[i]) * t);
  const float across_y = ahead_x_[i] + (ahead_x_[j] - ahead_x_[i]) * t;
  return {x_[i] + (x_[j] - x_[i]) * t + across_x * d, y_[i] + (y_[j] - y_[i]) * t + across_y * d};
}

float Circuit::turn(float s) const {
  const float whole = fx::floor(s);
  const int i = wrap(int(whole)), j = i + 1 < count_ ? i + 1 : 0;
  return angle_[i] + half_turn(angle_[j] - angle_[i]) * (s - whole);
}

// From a mark near the point, down to the nearest one, then along the road there.
Circuit::Off Circuit::off_from_(int i, float x, float y) const {
  float best = square_(i, x, y);
  for (const int step : {1, -1})
    for (;;) {
      const int next = wrap(i + step);
      const float square = square_(next, x, y);
      if (square >= best)
        break;
      best = square;
      i = next;
    }
  const float a = x - x_[i], b = y - y_[i], along = a * ahead_x_[i] + b * ahead_y_[i];
  if (std::fabs(along) > kApart)  // beyond a bend: the mark itself is the nearest
    return {std::sqrt(best), float(i) * kApart};
  return {std::fabs(b * ahead_x_[i] - a * ahead_y_[i]), float(i) * kApart + along};
}

Circuit::Off Circuit::off(float x, float y) const {
  const int column = std::clamp(int(x) / kCell, 0, kColumns - 1), row = std::clamp(int(y) / kCell, 0, kRows - 1);
  return off_from_(nearest_[row * kColumns + column], x, y);
}

void Circuit::row(int y, int x0, int x1, float edge, uint8_t *kinds, float *along) const {
  constexpr float kCorner = 3;  // a little more than from the middle of a cell to its corners
  const float py = float(y) + 0.5f, cell_y = float(y - y % kCell) + kCell / 2.0f;
  const float inside = kRoad - edge - kCorner, outside = kRoad + edge + kCorner;
  for (int x = x0; x < x1;) {
    const int column = x / kCell, end = std::min(x1, (column + 1) * kCell);
    const int near = nearest_[y / kCell * kColumns + column];
    const float square = square_(near, float(column * kCell) + kCell / 2.0f, cell_y);
    if (square < inside * inside || square > outside * outside) {
      std::fill(kinds, kinds + (end - x), square < inside * inside ? kOn : uint8_t(0));
      kinds += end - x;
      along += end - x;
      x = end;
      continue;
    }
    for (; x < end; x++) {
      const Off here = off_from_(near, float(x) + 0.5f, py);
      *kinds++ = uint8_t((here.away < kRoad ? kOn : 0) | (std::fabs(here.away - kRoad) < edge ? kEdge : 0));
      *along++ = here.along;
    }
  }
}

// ======================= the race =======================

void Race::begin(const Circuit &circuit, uint32_t draw) {
  circuit_ = &circuit;
  rng_ = rng_of(draw, 0, 31);
  at_ = over_ = winner_ = heat_ = since_ = rest_ = scored_ = 0;
  first_mark_ = mark_count_ = first_puff_ = puff_count_ = 0;
  eye_ = {};
  int order[kDrivers] = {0, 1, 2, 3};
  for (int i = kDrivers - 1; i > 0; i--)
    std::swap(order[i], order[rng_.below(uint32_t(i + 1))]);
  for (int i = 0; i < kDrivers; i++) {
    cars_[i] = Car{};
    cars_[i].place = order[i];
  }
  line_up_(4);
  wait_ = kStart;
  look_(cars_[leader()], 1);
}

// All four, two by two, behind a place of the road.
void Race::line_up_(float s) {
  for (Car &car : cars_) {
    car.s = s - 2 - float(car.place >> 1) * 5;
    car.d = car.lane = car.place & 1 ? 8 : -8;
    car.v = car.slide = car.steer = car.high = 0;
    car.spin = car.out = car.think = car.late = 0;
    car.form = 0.955f + float(rng_.below(90)) / 1000;
    place_(car);
  }
  wait_ = 40;
  since_ = 0;
}

void Race::place_(Car &car) {
  constexpr float kSpinning = 0.36f;  // radians a step
  const Point p = circuit_->at(car.s, car.d);
  car.x = p.x;
  car.y = p.y;
  car.angle = circuit_->turn(car.s) + (car.slide + car.steer + float(car.spin) * kSpinning) * fx::kUnits;
}

int Race::alive() const {
  int count = 0;
  for (const Car &car : cars_)
    count += !car.out;
  return count;
}

int Race::leader() const {
  int best = -1;
  for (int i = 0; i < kDrivers; i++)
    if (!cars_[i].out && (best < 0 || cars_[i].s > cars_[best].s))
      best = i;
  return best;
}

// Where to be across the road: inside the bend, beside who is just ahead, away from what is spilt.
void Race::think_(Car &car, float bend) {
  car.think = 14 + fx::below(rng_, 30);
  const float whim = float(fx::below(rng_, 17) - 8);
  car.lane = std::clamp((bend > 0 ? 7.0f : bend < 0 ? -7.0f : 0.0f) + whim, -13.0f, 13.0f);
  for (const Car &other : cars_)
    if (!other.out && &other != &car && other.s > car.s && other.s - car.s < 9 && std::fabs(other.d - car.lane) < 9)
      car.lane = other.d > 0 ? other.d - 13 : other.d + 13;
  const float n = float(circuit_->count());
  for (int i = 0; i < circuit_->spill_count(); i++) {
    const Circuit::Spill &spill = circuit_->spill(i);
    if (around(float(spill.s) - car.s, n) >= 16 || std::fabs(spill.d - car.lane) >= spill.radius + 4)
      continue;
    if (rng_.below(100) < 72)  // they do not always see it
      car.lane = spill.d > 0 ? spill.d - spill.radius - 8 : spill.d + spill.radius + 8;
  }
}

void Race::drive_(Car &car, const Car &lead, const Car &last) {
  const Circuit &road = *circuit_;
  const int mark = int(fx::floor(car.s));
  const float ahead = std::fabs(road.bend(int(fx::floor(car.s + 5)))), bend = road.bend(mark), gap = lead.s - car.s;
  float want = 2.72f * car.form * (1 - std::min(0.42f, ahead * 11));
  if (since_ < 50)
    want *= 1 + std::min(0.08f, gap * 0.006f);
  else  // who leads draws away, so that a heat ends
    want *= 1 + (&car == &lead ? 0.06f : &car == &last ? -0.24f : -0.05f) * std::min(1.0f, float(since_ - 50) / 50);
  if (wait_ > 0 || (rest_ && !over_))
    want = 0;
  if (over_)
    want *= 0.5f;
  if (car.spin > 0) {
    car.spin--;
    want *= 0.12f;
  }
  car.v += std::clamp(want - car.v, -0.09f, 0.055f);
  if (--car.think < 0)
    think_(car, bend);

  car.slide += (std::clamp(bend * car.v * car.v * 2.6f, -0.62f, 0.62f) - car.slide) * 0.12f;
  const float to = std::clamp(car.lane - bend * car.v * 26, -14.0f, 14.0f), was = car.d;
  car.d += std::clamp((to - car.d) * 0.07f, -0.75f, 0.75f) * std::min(1.0f, car.v);
  car.steer = (car.d - was) / std::max(0.6f, car.v);
  car.s += car.v / Circuit::kApart / (1 - std::clamp(bend * car.d, -0.5f, 0.5f));

  const float n = float(road.count()), from_jump = around(car.s - float(road.jump()), n);
  car.high = from_jump < 10 && car.v > 1.6f ? 4 * (from_jump / 10) * (1 - from_jump / 10) : 0;
  if (!(car.high > 0) && !car.spin && car.v > 1.2f)
    for (int i = 0; i < road.spill_count(); i++) {
      const Circuit::Spill &spill = road.spill(i);
      const float past = around(car.s - float(spill.s) + n / 2, n) - n / 2;
      if (std::fabs(past) < spill.radius / 5 && std::fabs(car.d - spill.d) < spill.radius - 1)
        car.spin = 35;
    }
  place_(car);

  const float ahead_x = fx::wave(car.angle + 64), ahead_y = fx::wave(car.angle);
  if (!(car.high > 0) && car.v > 1.4f && (std::fabs(car.slide) > 0.26f || car.spin) && at_ % 2 == 0) {
    if (mark_count_ == kMostMarks) {  // the oldest one goes
      first_mark_ = (first_mark_ + 1) % kMostMarks;
      mark_count_--;
    }
    marks_[(first_mark_ + mark_count_++) % kMostMarks] = {car.x - ahead_x * 5, car.y - ahead_y * 5, ahead_x, ahead_y,
                                                          at_};
  }
  if (car.v < 1.2f && want > 1.4f && at_ % 3 == 0)
    add_puff_(car.x - ahead_x * 8, car.y - ahead_y * 8, -1);
}

void Race::add_puff_(float x, float y, int driver) {
  if (puff_count_ == kMostPuffs) {
    first_puff_ = (first_puff_ + 1) % kMostPuffs;
    puff_count_--;
  }
  puffs_[(first_puff_ + puff_count_++) % kMostPuffs] = {x, y, at_, driver};
}

// Two who touch push each other aside, and who is behind slows down.
void Race::push_apart_() {
  for (int i = 0; i < kDrivers; i++)
    for (int j = i + 1; j < kDrivers; j++) {
      Car &a = cars_[i], &b = cars_[j];
      if (a.out || b.out || a.high > 0.3f || b.high > 0.3f)
        continue;
      const float along = (a.s - b.s) * Circuit::kApart, across = a.d - b.d;
      if (std::fabs(along) >= 13 || std::fabs(across) >= 8.5f)
        continue;
      const float push = (8.5f - std::fabs(across)) * (across < 0 ? -0.12f : 0.12f);
      a.d = std::clamp(a.d + push, -15.0f, 15.0f);
      b.d = std::clamp(b.d - push, -15.0f, 15.0f);
      if (std::fabs(along) > 7)
        (along > 0 ? b : a).v *= 0.96f;
    }
}

void Race::step() {
  Car *lead = nullptr, *last = nullptr;
  for (Car &car : cars_) {
    if (car.out)
      continue;
    if (!lead || car.s > lead->s)
      lead = &car;
    if (!last || car.s < last->s)
      last = &car;
  }
  if (wait_ > 0)
    wait_--;
  else if (!rest_)
    since_++;
  for (Car &car : cars_)
    if (!car.out)
      drive_(car, *lead, *last);
  push_apart_();
  look_(*lead, rest_ ? 0.05f : 0.09f);
  judge_(*lead, *last);
  while (puff_count_ && at_ - puffs_[first_puff_].at >= 26) {
    first_puff_ = (first_puff_ + 1) % kMostPuffs;
    puff_count_--;
  }
  at_++;
}

// The picture goes ahead of the first one, held back by the others.
void Race::look_(const Car &lead, float follow) {
  const Point ahead = circuit_->at(lead.s + 5);
  const float racing = float(alive());
  Point middle{};
  for (const Car &car : cars_)
    if (!car.out) {
      middle.x += car.x / racing;
      middle.y += car.y / racing;
    }
  eye_.x += (ahead.x * 0.64f + middle.x * 0.36f - eye_.x) * follow;
  eye_.y += (ahead.y * 0.64f + middle.y * 0.36f - eye_.y) * follow;
}

Point Race::view_() const {  // its middle, the picture inside the table
  return {std::clamp(eye_.x, float(kViewWide / 2), float(Circuit::kWide - kViewWide / 2)),
          std::clamp(eye_.y, float(kViewHigh / 2), float(Circuit::kHigh - kViewHigh / 2))};
}
int Race::view_x() const { return fx::round_js(view_().x) - kViewWide / 2; }
int Race::view_y() const { return fx::round_js(view_().y) - kViewHigh / 2; }

// Who is out, who scores, who wins.
void Race::judge_(Car &lead, Car &last) {
  if (over_)
    return;
  if (rest_) {
    if (--rest_ == 0) {
      const float s = lead.s;
      heat_++;
      line_up_(s + 6);
      const int kept = std::min(mark_count_, 20);
      first_mark_ = (first_mark_ + mark_count_ - kept) % kMostMarks;
      mark_count_ = kept;
    }
    return;
  }
  if (alive() > 1 && !wait_) {
    const Point view = view_();
    const bool away = std::fabs(last.x - view.x) > 101 || std::fabs(last.y - view.y) > 38 || lead.s - last.s > 27;
    last.late = away ? last.late + 1 : 0;
    if (last.late > 4 && &last != &lead) {
      last.out = at_;
      since_ = std::min(since_, 62);
      add_puff_(std::clamp(last.x, view.x - 92, view.x + 92), std::clamp(last.y, view.y - 28, view.y + 28),
                int(&last - cars_));
    }
  }
  if (alive() > 1 && at_ <= kStop)
    return;
  lead.points++;
  rest_ = kRest;
  scored_ = int(&lead - cars_);
  if (lead.points < kGoal && at_ <= kLast)
    return;
  over_ = at_;
  winner_ = scored_;
  for (int i = 0; i < kDrivers; i++)
    if (cars_[i].points > cars_[winner_].points)
      winner_ = i;
}

}  // namespace tiny_racers
}  // namespace megazillo
