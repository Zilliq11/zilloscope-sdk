#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "getaway_picture.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {
namespace getaway {

namespace fx = zilloscope::fx;

namespace {

constexpr Rgb kOutline(8, 8, 14), kMoney(130, 255, 120), kGreenLight(60, 255, 110), kRedLight(255, 50, 40);
constexpr Rgb kRubber(20, 20, 24), kShade(10, 10, 16), kTrousers(40, 44, 70);
constexpr Rgb kBeacon[2] = {{70, 120, 255}, {255, 60, 50}};
constexpr int kShadowPart = 107;  // of a vehicle, in 256ths

float cosine(float angle) { return fx::wave(angle + 64); }
float sine(float angle) { return fx::wave(angle); }
float bounded(float v) { return std::clamp(v, 0.0f, 1.0f); }
float eased(float v) { return fx::smoothstep(bounded(v)); }
int part(float k) { return int(bounded(k) * 256); }

}  // namespace

Picture::Picture(bool hud)
    : hud_(hud), scenery_(std::make_unique<Scenery>()), light_(std::make_unique<Light>()),
      garage_(std::make_unique<Garage>()) {
  static_assert(sizeof(Scenery) < 16384 && sizeof(Light) < 16384, "small enough for the internal memory");
  shining_.clear();
}

size_t Picture::bytes() const {
  return sizeof(*this) + sizeof(Scenery) + sizeof(Light) + garage_->bytes();
}

uint8_t *Picture::pixel_(float x, float y) { return pen_.at(down(eye_.across(x)), down(eye_.along(y))); }

void Picture::blend_disc_(float x, float y, float radius, Rgb c, float part_of) {
  const int k = part(part_of);
  Pen::rows_of_disc(eye_.across(x), eye_.along(y), std::max(radius * eye_.zoom, 0.6f), [&](int j, int left, int right) {
    uint8_t *q = pen_.row(j) + left * 3;
    for (int i = left; i <= right; i++, q += 3)
      Pen::blend(q, c, k);
  });
}

// Letters with a dark outline.
void Picture::write_(const char *text, int x, int y, Rgb c, int scale) {
  constexpr int kAround[][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {1, 1}};
  for (const auto &by : kAround)
    pen_.text(text, x + by[0], y + by[1], kOutline, scale);
  pen_.text(text, x, y, c, scale);
}
void Picture::write_middle_(const char *text, int y, Rgb c, int scale) {
  write_(text, (kWidth - Pen::text_width(text, scale)) >> 1, y, c, scale);
}

void Picture::draw(uint8_t *pixels, const Chase &chase, float dark) {
  constexpr int kFadeIn = 8, kFadeOut = 10;
  pen_ = Pen(pixels);
  chase_ = &chase;
  plan_ = &chase.plan();
  at_ = chase.at() - 1;
  dark_ = dark;
  if (at_ == 0) {
    std::memset(pixels, 0, size_t(kWidth) * kHeight * 3);
    return;
  }
  const float bump = chase.shake() * 0.12f;
  eye_.look(chase.eye_x() + (at_ & 1 ? bump : -bump), chase.eye_y(), chase.zoom());

  // The light that the hour leaves: day, dusk, night
  constexpr float kHours[3][3] = {{1, 1, 1}, {0.92f, 0.66f, 0.62f}, {0.25f, 0.28f, 0.48f}};
  const int hour = dark < 0.5f ? 0 : 1;
  float ambient[3];
  for (int i = 0; i < 3; i++)
    ambient[i] = kHours[hour][i] + (kHours[hour + 1][i] - kHours[hour][i]) * (dark * 2 - float(hour));
  shining_.clear();
  light_->begin(ambient[0], ambient[1], ambient[2]);
  scenery_->look(plan_->city(), eye_, dark, ambient);
  const float beams = eased(dark * 4 - 0.8f), zoom = eye_.zoom;
  beams_on_ = beams > 0;
  if (beams_on_) {
    for (int i = 0; i < 4; i++) {
      const float k = (0.71f - 0.14f * float(i)) * beams;
      beams_[i] = Light::lamp((7.6f + 2.6f * float(i)) * zoom, k, 0.94f * k, 0.72f * k);
    }
    tail_ = Light::lamp(6 * zoom, 0.5f * beams, 0.05f * beams, 0.04f * beams);
  }
  for (int i = 0; i < 2; i++) {
    const float k = (0.25f + 0.85f * dark) / 255;
    beacons_[i] = Light::lamp(30 * zoom, float(kBeacon[i].r) * k, float(kBeacon[i].g) * k, float(kBeacon[i].b) * k);
  }

  scenery_->draw_ground(pixels);
  draw_marks_();
  draw_signals_();
  draw_people_();
  draw_block_();
  draw_traffic_();
  draw_police_();
  draw_hero_(false);
  draw_driver_();
  draw_hits_();
  light_street_();
  const int inside = at_ - plan_->parked();
  scenery_->draw_buildings(pixels, shining_, inside > -2 && inside < kShutAfter);
  draw_hero_(true);
  light_->apply(pixels, shining_);
  draw_copter_();
  for (int i = 0; i < chase.pop_count(); i++) {
    const Chase::Pop &pop = chase.pops()[i];
    const int x = down(eye_.across(pop.x)) - 6;
    const int y = down(eye_.along(pop.y) - 8 - float(at_ - pop.step) * Chase::kPopRise);
    char what[5] = "+50";
    if (pop.money >= 100) {
      what[1] = char('0' + pop.money / 100 % 10);
      what[2] = char('0' + pop.money / 10 % 10);
      what[3] = '0';
    }
    write_(what, x, y, kMoney);
  }
  draw_arrow_();
  if (hud_)
    draw_hud_();
  draw_titles_();
  const int left = kJob - at_;
  const int fade = at_ < kFadeIn ? 256 - at_ * 256 / kFadeIn : left < kFadeOut ? 256 - left * 256 / kFadeOut : 0;
  if (fade > 0)
    pen_.veil(0, 0, kWidth, kHeight, Rgb(0, 0, 0), fade);
}

// ======================= on the ground =======================

void Picture::draw_marks_() {
  const Chase::Mark *marks = chase_->marks();
  for (int i = 0, k = chase_->first_mark(); i < chase_->mark_count(); i++, k = k + 1 == Chase::kMarks ? 0 : k + 1)
    if (uint8_t *q = pixel_(float(marks[k].x) / 8, float(marks[k].y) / 8))
      Pen::blend(q, kRubber, 128 - (at_ - marks[k].step) * 128 / Chase::kMarkAge);
}

// The lights at the crossings: two for each street.
void Picture::draw_signals_() {
  constexpr struct {
    int8_t x, y;
    bool across;
  } kSignals[4] = {{-kEdge + 2, kEdge - 3, true}, {kEdge - 2, -kEdge + 3, true},
                   {-kEdge + 3, -kEdge + 2, false}, {kEdge - 3, kEdge - 2, false}};
  const Streets &streets = plan_->city().streets();
  Light::Lamp lamps[2];
  if (dark_ > 0)
    for (int i = 0; i < 2; i++) {
      const Rgb c = i ? kGreenLight : kRedLight;
      const float k = 0.5f * dark_ / 255;
      lamps[i] = Light::lamp(6 * eye_.zoom, float(c.r) * k, float(c.g) * k, float(c.b) * k);
    }
  for (int column = 0; column < kStreetsX; column++)
    for (int row = 0; row < kStreetsY; row++) {
      if (!eye_.sees(streets.x[column], streets.y[row], kEdge + 6))
        continue;
      const bool green[2] = {chase_->green(column, row, false, at_), chase_->green(column, row, true, at_)};
      for (const auto &signal : kSignals) {
        const bool go = green[signal.across];
        const float x = float(streets.x[column] + signal.x) + 0.5f, y = float(streets.y[row] + signal.y) + 0.5f;
        const int i = down(eye_.across(x)), j = down(eye_.along(y));
        if (uint8_t *q = pen_.at(i, j)) {
          Pen::write(q, go ? kGreenLight : kRedLight);
          shining_.set(i, j);
        }
        if (dark_ > 0)
          add_light_(lamps[go], x, y);
      }
    }
}

void Picture::draw_people_() {
  for (int i = 0; i < scenery_->seen_count(); i++) {
    const City::Block &block = scenery_->seen(i);
    for (int k = 0; k < Chase::kWalkers; k++) {
      const Chase::Walker walker = chase_->walker(block, k);
      if (walker.hidden || !eye_.sees(walker.x, walker.y, 3))
        continue;
      const int legs = int((uint32_t(at_) + (walker.draw & 63)) / 5);
      draw_person_(walker.x, walker.y, eye_.zoom, kCoats[walker.draw % std::size(kCoats)],
                   kSkins[(walker.draw >> 6) % std::size(kSkins)], legs, walker.down);
    }
  }
}

// Somebody seen from above: a head, shoulders, a foot ahead. down: on the way up or down the display.
void Picture::draw_person_(float at_x, float at_y, float zoom, Rgb coat, Rgb skin, int legs, bool goes_down) {
  const int x = down(eye_.across(at_x)), y = down(eye_.along(at_y));
  const auto shade = [&](int i, int j) {
    if (uint8_t *q = pen_.at(i, j))
      Pen::blend(q, kShade, 102);
  };
  if (zoom < 0.8f) {
    shade(x + 1, y + 1);
    pen_.put(x, y, coat);
    return;
  }
  const int foot = legs & 1 ? 1 : -1;
  shade(x + 2, y + 1);
  shade(x + 1, y + 2);
  const int along = goes_down ? 1 : 0, across = 1 - along;
  pen_.put(x - along, y - across, coat);
  pen_.put(x + along, y + across, coat);
  pen_.put(x + foot, y + (goes_down ? -foot : foot), kTrousers);
  pen_.put(x, y, skin);
}

// Two police cars across the street, cones, and a ramp in front of them, in the lane.
void Picture::draw_block_() {
  constexpr Rgb kCone(255, 130, 30), kEnd(250, 250, 244), kBand(250, 200, 40), kGap(40, 40, 46);
  constexpr float kLong = 13, kHalf = 5.5f;
  if (!plan_->block())
    return;
  const Way &way = plan_->way();
  const Place middle = way.at(float(plan_->block()));
  if (!eye_.sees(middle.x, middle.y, 50))
    return;
  const float toward = float(plan_->block_toward());  // its street goes across
  const float start = middle.x - toward * (Plan::kRampEnds + kLong), lane = middle.y + toward * kLane;
  const float x0 = std::min(start, start + toward * kLong), x1 = x0 + kLong;
  const int left = first(eye_.across(x0), 0, kWidth), right = first(eye_.across(x1), 0, kWidth);
  const int bottom = first(eye_.along(lane + kHalf), 0, kHeight);
  for (int y = first(eye_.along(lane - kHalf), 0, kHeight); y < bottom; y++) {
    const float v = std::fabs(eye_.y + (float(y) + 0.5f - kHeight / 2) * eye_.per_pixel - lane);
    uint8_t *q = pen_.row(y) + left * 3;
    for (int x = left; x < right; x++, q += 3) {
      const float u = (eye_.x + (float(x) + 0.5f - kWidth / 2) * eye_.per_pixel - start) * toward;
      Pen::write(q, u > 11 ? kEnd : (int(u) + int(v)) % 6 < 3 ? kBand : kGap);
    }
  }
  const int cone = std::max(1, pen::round(1.6f * eye_.zoom));
  for (int i = -2; i <= 2; i++)
    pen_.rect(first(eye_.across(middle.x - toward * 9)) - cone / 2,
              first(eye_.along(middle.y + float(i) * 4.5f)) - cone / 2, cone, cone, kCone);
  for (int i = 0; i < 2; i++) {
    const Place place = way.at(float(plan_->block()), i ? 6.5f : -6.5f);
    drive_(POLICE, 0, place.x, place.y, middle.angle + 64 + (i ? 7 : 122));
    light_beacon_(place.x, place.y, middle.angle + 64, i);
  }
}

// ======================= what drives =======================

void Picture::drive_(VehicleKind kind, int paint, float x, float y, float angle, int light, float air) {
  const float length = kVehicles[kind].length, zoom = eye_.zoom;
  if (!eye_.sees(x, y, length / 2 + 4 + air))
    return;
  const float size = length * (1 + air * 0.035f) * zoom * Eye::kHigh / (Eye::kHigh - air * 3);
  const Garage::Shadow shadow{std::max(1, pen::round((1.5f + air) * zoom)),
                              std::max(1, pen::round((1.2f + air * 0.8f) * zoom)), kShadowPart};
  garage_->draw(pen_.row(0), kind, paint, {eye_.across(x), eye_.along(y), angle, size}, shadow, light);
}

void Picture::light_beams_(float x, float y, float angle) {
  if (!beams_on_ || !eye_.sees(x, y, 50))
    return;
  const float c = cosine(angle), s = sine(angle);
  const Shop &shop = plan_->city().shop();
  for (int i = 0; i < 4; i++) {
    const float far = float(12 + 7 * i), at_x = x + c * far, at_y = y + s * far;
    const bool under_the_roof =
        at_y < float(shop.y - kEdge) && at_y > float(shop.y - 48) && std::fabs(at_x - shop.x) < 15;
    if (!under_the_roof)
      add_light_(beams_[i], at_x, at_y);
  }
  add_light_(tail_, x - c * 9, y - s * 9);
}

// One side, then the other.
void Picture::light_beacon_(float x, float y, float angle, int number) {
  if (!eye_.sees(x, y, 42))
    return;
  const int red = (at_ + number * 5) % 12 < 6 ? 1 : 0;
  const float side = red ? 1 : -1, c = cosine(angle + 64) * side, s = sine(angle + 64) * side;
  pen_.glow(eye_.across(x + c * 2.6f), eye_.along(y + s * 2.6f), 2.4f * std::max(eye_.zoom, 0.8f), kBeacon[red], 0.75f);
  add_light_(beacons_[red], x + c * 10, y + s * 10);
}

void Picture::draw_traffic_() {
  for (const Chase::Car &car : chase_->cars()) {
    drive_(car.kind, car.kind == TAXI ? int(Garage::kTaxiPaints) : int(car.paint), car.x, car.y, car.angle,
           car.bumped ? 205 : 256);
    if (!car.bumped)
      light_beams_(car.x, car.y, car.angle);
  }
}

void Picture::draw_police_() {
  constexpr Rgb kSpray(214, 240, 255), kSmoke(70, 70, 76);
  for (int i = 0; i < Chase::kPolice; i++) {
    const Chase::Cruiser &car = chase_->cruiser(i);
    if (!car.here || car.air > 0)
      continue;
    drive_(POLICE, 0, car.x, car.y, car.angle, car.wreck ? 192 : 256);
    if (!car.wreck) {
      light_beacon_(car.x, car.y, car.angle, i);
      light_beams_(car.x, car.y, car.angle);
      continue;
    }
    // It has opened a hydrant
    const float swell = 1 + 0.2f * fx::wave(float(at_ * 9 & 255));
    for (int k = 0; k < 26; k++) {
      const uint32_t draw = hash32(uint32_t(k), uint32_t(at_ >> 1));
      const float r = 2 + float(draw & 15) * 0.7f;
      if (uint8_t *q = pixel_(car.x + 9 + cosine(float(draw >> 8 & 255)) * r * swell,
                           car.y - 4 + sine(float(draw >> 8 & 255)) * r))
        Pen::blend(q, kSpray, 192);
    }
    if (car.since < 160)
      for (int k = 0; k < 4; k++) {
        const float age = float((at_ + k * 10) % 40);
        blend_disc_(car.x - age * 0.25f, car.y - age * 0.3f, 2 + age * 0.12f, kSmoke, 0.45f * (1 - age / 40));
      }
  }
}

// The car on the run. above: over the roofs, when it leaps; the police that follows it too.
void Picture::draw_hero_(bool above) {
  if (above)
    for (int i = 0; i < Chase::kPolice; i++) {
      const Chase::Cruiser &car = chase_->cruiser(i);
      if (!car.here || car.air <= 0)
        continue;
      drive_(POLICE, 0, car.x, car.y, car.angle, 256, car.air);
      light_beacon_(car.x, car.y, car.angle, i);
    }
  if (chase_->inside() || (chase_->air() > 0) != above)
    return;
  const Place &hero = chase_->hero();
  const int paint = at_ > plan_->parked() + kPaintedAfter ? plan_->next_paint() : plan_->paint();
  drive_(SPORTS, paint, hero.x, hero.y, hero.angle, 256, chase_->air());
  light_beams_(hero.x, hero.y, hero.angle);
}

// Somebody comes along the pavement, and gets in.
void Picture::draw_driver_() {
  if (at_ >= kSetOff - 14)
    return;
  const float gone = bounded(float(at_ - 34) / 60);
  const Place car = plan_->way().at(0, kLane + 2.4f);
  const float x = car.x - 30 + 28 * gone, y = car.y + 11 - 5 * eased((gone - 0.7f) / 0.3f);
  draw_person_(x, y, eye_.zoom * 1.15f, kDriverCoat, kSkins[0], gone > 0 && gone < 1 ? at_ * 2 / 5 : 0, false);
}

// Sparks where a car was bumped, then some smoke behind it.
void Picture::draw_hits_() {
  constexpr Rgb kSpark(255, 210, 110), kSmoke(170, 170, 174);
  constexpr int kSparks = 7, kSparkAge = 14, kPuffEach = 5, kPuffAge = 40, kSmokes = 200;
  for (const Chase::Car &car : chase_->cars()) {
    if (!car.bumped)
      continue;
    const int since = at_ - car.bumped;
    if (since < kSparkAge)
      for (int i = 0; i < kSparks; i++) {
        const uint32_t draw = hash32(car.sparks, uint32_t(i));
        const float x = float(int(draw & 31) - 16) / 10, y = float(int(draw >> 8 & 31) - 16) / 10;
        if (uint8_t *q = pixel_(car.spark_x + x * float(since), car.spark_y + y * float(since)))
          Pen::light(q, kSpark, 256 - since * 256 / kSparkAge);
      }
    if (!eye_.sees(car.x, car.y, 14))
      continue;
    for (int age = since % kPuffEach; age < std::min(since, kPuffAge); age += kPuffEach)
      if (since - age < kSmokes)
        blend_disc_(car.x - float(age) * 0.2f, car.y - float(age) * 0.25f, 1.2f + float(age) * 0.08f, kSmoke,
                    0.3f * (1 - float(age) / kPuffAge));
  }
}

// The street lamps: six around a block, none around a park nor the paint shop. Each lights up at its own hour.
void Picture::light_street_() {
  if (dark_ <= 0.3f)
    return;
  const float k = 0.95f * eased(dark_ * 1.6f - 0.3f);
  const Light::Lamp lamp = Light::lamp(21 * eye_.zoom, k, 0.8f * k, 0.46f * k);
  for (int i = 0; i < scenery_->seen_count(); i++) {
    const City::Block &block = scenery_->seen(i);
    if (block.kind != City::Block::BUILT)
      continue;
    const float x0 = block.x0, y0 = block.y0, x1 = block.x1, y1 = block.y1;
    const float lamps[6][2] = {{x0 + 14, y0 - 3}, {x1 - 14, y0 - 3}, {x0 + 14, y1 + 3}, {x1 - 14, y1 + 3},
                               {x0 - 3, (y0 + y1) / 2}, {x1 + 3, (y0 + y1) / 2}};
    for (int n = 0; n < 6; n++)
      if (dark_ > 0.3f + float(block.draw >> (n * 4) & 15) * 0.02f && eye_.sees(lamps[n][0], lamps[n][1], 21))
        add_light_(lamp, lamps[n][0], lamps[n][1]);
  }
}

// ======================= above =======================

// The helicopter comes from the right, turns around the car, and goes once it has lost it. Its light follows the car.
void Picture::draw_copter_() {
  constexpr int kGoes = 40;  // after the car is in the shop
  constexpr Rgb kLamp(255, 60, 50);
  const int since = at_ - kCopterAt, gone = at_ - plan_->parked() - kGoes;
  if (since <= 0 || gone > 90)
    return;
  const float near = eased(float(since) / 70) * (1 - eased(float(gone) / 90)), a = float(since) * 0.7f;
  const Place &hero = chase_->hero();
  const float x = eye_.across(hero.x), y = eye_.along(hero.y), size = std::max(0.8f, eye_.zoom);
  const float hub_x = x + 26 * fx::wave(a) + (1 - near) * 170;
  const float hub_y = y - 12 + 9 * fx::wave(a * 1.3f + 40) - (1 - near) * 50;
  const float angle = 100 + 14 * fx::wave(a + 60), c = cosine(angle), s = sine(angle);

  if (near > 0.6f) {
    const float r = 13 * size, light_x = x + 5 * fx::wave(a * 2), light_y = y + 3 * fx::wave(a * 1.7f);
    const float per = 65536 / (r * r);
    const int more = int(384 * dark_), white = int(52 - 18 * dark_);
    Pen::rows_of_disc(light_x, light_y, r, [&](int j, int left, int right) {
      const float dy = float(j) - light_y, dx = float(left) - light_x;
      int fall = 65536 - int((dx * dx + dy * dy) * per), less = int((2 * dx + 1) * per);
      const int again = int(2 * per);
      uint8_t *q = pen_.row(j) + left * 3;
      for (int i = left; i <= right; i++, q += 3, fall -= less, less += again) {
        const int f = std::max(fall, 0) >> 8, k = 256 + (more * f >> 8), add = white * f >> 8;
        q[0] = uint8_t(std::min((q[0] * k >> 8) + add, 255));
        q[1] = uint8_t(std::min((q[1] * k >> 8) + add, 255));
        q[2] = uint8_t(std::min((q[2] * k >> 8) + add, 255));
      }
    });
  }
  const Garage::Shadow shadow{pen::round(14 * size), pen::round(12 * size), 97};
  garage_->draw_copter(pen_.row(0),
                       {hub_x - c * kCopterHub * size, hub_y - s * kCopterHub * size, angle, kCopterLength * size},
                       shadow);
  for (int blade = 0; blade < 4; blade++) {
    const float turn = float((since * 21 + blade * 64) & 255), dx = cosine(turn) * size, dy = sine(turn) * size;
    for (float r = 1; r < 13; r += 0.5f)
      if (uint8_t *q = pen_.at(down(hub_x + dx * r), down(hub_y + dy * r)))
        Pen::blend(q, kCopterBlade, 141);
  }
  if (near > 0.6f && at_ % 20 < 4)
    pen_.glow(hub_x, hub_y, 4, kLamp, 1);
}

// Which way the paint shop is.
void Picture::draw_arrow_() {
  constexpr Rgb kInk(255, 226, 40), kEdgeInk(150, 96, 0);
  if (at_ <= kSetOff || at_ >= plan_->parked() - 30)
    return;
  const Place &hero = chase_->hero();
  const Shop &shop = plan_->city().shop();
  float u = float(shop.x) - hero.x, v = float(shop.y - 10) - hero.y;
  const float per = 1 / std::sqrt(std::max(u * u + v * v, 1.0f));
  u *= per;
  v *= per;
  const float far = 14 * std::max(eye_.zoom, 0.75f) + (at_ % 20 < 10 ? 1 : 0);
  const float x = eye_.across(hero.x) + u * far, y = eye_.along(hero.y) + v * far;
  for (int k = 0; k < 5; k++)
    for (int e = -k; e <= k; e++)
      pen_.put(pen::round(x - u * float(k) * 0.9f - v * float(e) * 0.6f),
               pen::round(y - v * float(k) * 0.9f + u * float(e) * 0.6f),
               k == 4 || e == k || e == -k ? kEdgeInk : kInk);
}

// ======================= what is written =======================

void Picture::draw_hud_() {
  const int parked = plan_->parked();
  if (at_ < parked + kDoneAfter) {
    char cash[7] = "$00000";
    for (int i = 5, money = chase_->money(); i > 0 && money; i--, money /= 10)
      cash[i] = char('0' + money % 10);
    write_(cash, kWidth - 26, 2, kMoney);
  }
  // The stars: the last one blinks when it comes, all of them once the police has lost the car
  const int lost = at_ - parked - 40;
  if (lost < 60) {
    int count = 0;
    while (count < kStars && at_ >= kStarAt[count])
      count++;
    const int last = count ? at_ - kStarAt[count - 1] : 0;
    for (int k = 0; k < kStars; k++) {
      const bool on = k < count && (lost > 0 ? at_ % 10 < 5 : k < count - 1 || last > 40 || at_ % 10 < 6);
      for (size_t j = 0; j < std::size(kStarRows); j++)
        for (int i = 0; kStarRows[j][i]; i++) {
          if (kStarRows[j][i] != 'S')
            continue;
          uint8_t *q = pen_.at(kWidth - 63 + k * 8 + i, 2 + int(j));
          if (on)
            Pen::write(q, kStarInk);
          else
            Pen::blend(q, kShade, 141);
        }
    }
  }
  draw_pager_();
}

// It slides in from below; the words go by.
void Picture::draw_pager_() {
  constexpr int kFrom = 46, kTo = kAlarm, kWide = 84;
  if (at_ <= kFrom || at_ >= kTo)
    return;
  const float shown = std::min({float(at_ - kFrom) / 10, float(kTo - at_) / 10, 1.0f});
  const int y = kHeight - 11 + pen::round(12 * (1 - shown));
  pen_.rect(2, y, kWide, 10, kPagerCase);
  pen_.rect(3, y + 1, kWide - 2, 8, kPagerScreen);
  int x = kWide - down(float(at_ - 52) * 0.95f);
  for (const char *text = plan_->words(); *text; text++, x += 4) {
    const int cells = pen::letter(*text);
    for (int i = 0; i < 15 && cells; i++) {
      const int column = x + i % 3;
      if ((cells >> (14 - i) & 1) && column > 3 && column < kWide)
        pen_.put(column, y + 2 + i / 3, kPagerInk);
    }
  }
}

void Picture::draw_titles_() {
  const District &place = kDistricts[plan_->district()];
  if (at_ - plan_->parked() > kDoneAfter + 2) {
    write_middle_("JOB DONE", 4, place.ink, 2);
    write_middle_("+$4000", 52, kMoney);
  }
  constexpr int kGone = 44;
  if (at_ >= kGone)
    return;
  const float shown = bounded(float(kGone - at_) / 8);
  pen_.veil(0, 21, kWidth, 22, kOutline, part(0.7f * shown));
  if (shown <= 0.4f)
    return;
  write_middle_(place.name, 24, place.ink, 2);
  char job[7] = "JOB ";
  const int number = int(plan_->number() % 99) + 1;
  int end = 4;
  if (number > 9)
    job[end++] = char('0' + number / 10);
  job[end] = char('0' + number % 10);
  write_middle_(job, 37, Rgb(240, 240, 236));
}

}  // namespace getaway
}  // namespace megazillo
