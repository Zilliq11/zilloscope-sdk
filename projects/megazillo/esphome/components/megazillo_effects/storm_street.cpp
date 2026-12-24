#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "storm_street.h"

#include <algorithm>
#include <cstring>

#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace storm {

using namespace zilloscope;

namespace {

constexpr Rgb kBlack(0, 0, 0), kWhite(255, 255, 255);
constexpr Rgb kShopLights[3] = {{250, 200, 120}, {160, 220, 250}, {250, 150, 170}};
constexpr Rgb kAwning(200, 50, 60), kAwningStripe(230, 230, 230);
constexpr Rgb kPost(50, 48, 70), kArm(70, 66, 90), kBulb(255, 240, 200), kLampLight(255, 190, 100);
constexpr Rgb kRoofLight(255, 30, 30);
constexpr Rgb kPavement(84, 80, 100), kRoad(16, 16, 26), kRoadLit(170, 170, 240), kLane(150, 150, 160);
constexpr Rgb kBeam(255, 236, 180), kRearLamp(255, 60, 50), kRearLight(255, 40, 40);
constexpr Rgb kSpray(220, 230, 255), kSplash(200, 210, 240);

constexpr Glare::Look kGlow{0.25f, 0.5f, 130, false, 0.5f, 1.2f, 0};

constexpr Houses::Look kFar{true, 46, 40}, kNear{false, 46, 25};

// The painting of a round, piece by piece.
constexpr int kSkyRows = 4;  // of a piece
constexpr int kFarHouses = (kFar.ground + kSkyRows - 1) / kSkyRows, kNearHouses = kFarHouses + Houses::kFarPieces;
constexpr int kShops = kNearHouses + Houses::kNearPieces, kPieces = kShops + 1;

constexpr int kNearLane = 54, kFarLane = 47;  // the row of a car's roof line: it goes to the right near us

}  // namespace

// ======================= painted once a round =======================

Street::Street()
    : back_(size_t(kGround) * kWidth * 3), ripple_(size_t(kWetRows) * kWidth), wet_(size_t(kWetRows) * kWidth) {
  const NoiseColumns ripples(15), puddles(19);
  uint8_t row[kWidth];
  for (int j = 0; j < kWetRows; j++) {
    const float y = float(kGround + j);
    ripples.row(row, 12, y / 3);
    for (int x = 0; x < kWidth; x++)
      ripple_[size_t(j * kWidth + x)] = uint8_t((0.4f + float(row[x]) / 255) * 1.5f * 64);
    puddles.row(row, 14, y / 4);
    for (int x = 0; x < kWidth; x++)
      wet_[size_t(j * kWidth + x)] = uint8_t(part(0.42f + 0.3f * float(row[x]) / 255));
  }
}

int Street::pieces_() const { return kPieces; }

void Street::begin_() { houses_.begin(round_.seed, round_.number, 13); }

void Street::paint_(int piece) {
  const Mood &mood = kMoods[round_.mood];
  if (piece < kFarHouses)
    paint_sky(back_.data(), piece * kSkyRows, std::min((piece + 1) * kSkyRows, kGround), kGround, mood,
              round_.number);
  else if (piece < kNearHouses)
    houses_.paint(back_.data(), mood, kFar, piece - kFarHouses);
  else if (piece < kShops)
    houses_.paint(back_.data(), mood, kNear, piece - kNearHouses);
  else
    open_shops_();
}

// Shop windows under their awnings along the pavement, then what comes in this round: signs, cars, passers-by.
void Street::open_shops_() {
  Rng &rng = houses_.rng();
  Pen pen(back_.data());
  for (int x = 4; x < kWidth - 14;) {
    const Rgb color = kShopLights[rng.below(3)];
    pen.rect(x, 38, 11, 8, pen::scaled(color, 0.8f));
    pen.rect(x + 1, 39, 9, 5, color);
    pen.rect(x + 5, 39, 1, 7, pen::scaled(color, 0.4f));
    for (int i = 0; i < 13; i++)
      pen.rect(x - 1 + i, 36, 1, 2, i & 2 ? kAwningStripe : kAwning);
    x += 16 + fx::below(rng, 8);
  }
  hang_signs(signs_, rng, 4, 188, 8, 35);
  for (int i = 0; i < kCars; i++) {
    Car &car = cars_[i];
    car.from = int16_t(30 + i * 165 + fx::below(rng, 50));
    car.right = rng.below(2);
    car.bus = rng.below(4) == 0;
    car.paint = uint8_t(rng.below(uint32_t(kPaintCount)));
    car.speed = int8_t(15 + fx::below(rng, 9));
  }
  for (Walker &walker : walkers_) {
    walker.from = int16_t(rng.below(230));
    const int speed = 22 + fx::below(rng, 20);
    walker.speed = int8_t(rng.below(2) ? speed : -speed);
    walker.color = uint8_t(rng.below(uint32_t(kNeonCount)));
  }
}

// ======================= at each step =======================

void Street::draw(Pen &pen, int at) {
  const Flash flash(lightning_, at);
  draw_sky_(pen, flash);
  draw_lights_(pen, at);
  draw_walkers_(pen, at);
  draw_wet_ground_(pen, at, flash);
  for (const bool right : {false, true})  // the far lane, then the near one
    for (const Car &car : cars_)
      if (car.right == right)
        draw_car_(pen, car, at);
  draw_splashes_(pen, at);
  draw_rain(pen, at, 1, 0.42f + 0.5f * flash.light);
}

// What was painted, copied; a flash lights the sky in the same pass, and its bolt falls behind the houses.
void Street::draw_sky_(Pen &pen, const Flash &flash) const {
  std::memcpy(pen.row(0), back_.data(), back_.size());
  if (!(flash.light > 0))
    return;
  const uint8_t *tops = houses_.tops();
  const int lowest = std::min(int(*std::max_element(tops, tops + kWidth)), kGround);
  const Glare glare(flash, kGlow, 0);
  uint8_t light[kWidth];
  for (int y = 0; y < lowest; y++) {
    glare.row(light, y);
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3)
      if (y < tops[x])
        Pen::light(q, Glare::kColor, light[x]);
  }
  if (flash.bolt())
    draw_bolt(pen, flash, kGround, tops);
}

// The signs, the red lights of the roofs, the street lamps.
void Street::draw_lights_(Pen &pen, int at) const {
  for (const Sign &sign : signs_) {
    const float light = light_of(sign, at);
    pen.glow(float(sign.x) + float(sign.w) / 2, float(sign.y) + float(sign.h) / 2,
             float(std::max(sign.w, sign.h)) * 0.5f + 9, sign.color, 0.34f * light);
    draw_sign(pen, sign, light);
  }
  for (const Houses::Mast *mast = houses_.begin_masts(); mast != houses_.end_masts(); mast++) {
    const float light = std::max(0.0f, fx::isin(at * 4 + mast->x));
    pen.put(mast->x, mast->y, Rgb(uint8_t(255 * light), 30, 30));
    pen.glow(mast->x, mast->y, 4, kRoofLight, 0.6f * light);
  }
  for (int i = 0; i < 5; i++) {
    const int x = 18 + i * 39;
    pen.rect(x, 26, 1, 21, kPost);
    pen.rect(x - 3, 25, 7, 1, kArm);
    for (const int side : {-3, 3}) {
      pen.put(x + side, 26, kBulb);
      pen.glow(float(x + side), 27, 9, kLampLight, 0.4f);
    }
  }
}

void Street::draw_walkers_(Pen &pen, int at) const {
  static constexpr Drawing kSteps[2] = {drawing(kWalkerApart), drawing(kWalkerTogether)};
  constexpr int kAround = 230 * 100;
  const Drawing &art = kSteps[at >> 3 & 1];
  Inks inks = make_inks(kWalkerInks);
  for (const Walker &walker : walkers_) {
    const int way = ((walker.from * 100 + walker.speed * at) % kAround + kAround) % kAround;
    const int left = (way + 50) / 100 - 20, top = 34;
    inks.of[uint8_t('U')] = pen::scaled(kNeons[walker.color], 0.75f);
    inks.of[uint8_t('V')] = pen::mixed(kNeons[walker.color], kWhite, 0.4f);
    for (int j = 0; j < art.h; j++)
      for (int i = 0; i < art.w; i++) {
        const char letter = art.rows[j][walker.speed < 0 ? art.w - 1 - i : i];
        if (letter != '.')
          pen.put(left + i, top + j, inks.of[uint8_t(letter)]);
      }
  }
}

// The pavement and the road give back the picture above, upside down and shrunk, moved by the ripples; row by row: a row
// mirrors two others, copied with their ends drawn out, so that a ripple may read past them.
void Street::draw_wet_ground_(Pen &pen, int at, const Flash &flash) const {
  constexpr int kPavementRows = 2, kPast = 3;  // pixels a ripple may read past an end
  const int lit = part(0.22f * flash.light), kept = 256 - lit;
  const int base[3] = {(kRoad.r * kept + kRoadLit.r * lit) >> 8, (kRoad.g * kept + kRoadLit.g * lit) >> 8,
                       (kRoad.b * kept + kRoadLit.b * lit) >> 8};
  uint8_t first[(kWidth + 2 * kPast) * 3], second[(kWidth + 2 * kPast) * 3];
  const auto take = [&](uint8_t *line, int y) {
    const uint8_t *row = pen.row(y);
    std::memcpy(line + kPast * 3, row, size_t(kWidth) * 3);
    for (int i = 0; i < kPast; i++) {
      std::memcpy(line + i * 3, row, 3);
      std::memcpy(line + (kPast + kWidth + i) * 3, row + (kWidth - 1) * 3, 3);
    }
  };
  for (int j = 0; j < kWetRows; j++) {
    const int above = kGround - 1 - (j * 22 + 5) / 10;
    take(first, above);
    take(second, std::max(0, above - 2));
    const int wave = pen::round(256 * fx::isin((kGround + j) * 31 + at * 5));
    const uint8_t *ripple = ripple_.data() + j * kWidth, *wet = wet_.data() + j * kWidth;
    const uint8_t *a = first + kPast * 3, *b = second + kPast * 3;
    uint8_t *q = pen.row(kGround + j);
    const auto moved = [&](int x) { return ((ripple[x] * wave + 8192) >> 14) * 3; };
    if (j < kPavementRows) {
      for (int x = 0; x < kWidth; x++, q += 3, a += 3) {
        const uint8_t *one = a + moved(x);
        Pen::write(q, kPavement);
        Pen::blend(q, Rgb(one[0], one[1], one[2]), part(0.3f));
      }
      continue;
    }
    for (int x = 0; x < kWidth; x++, q += 3, a += 3, b += 3) {
      const int by = moved(x), share = wet[x] * kept >> 8;  // of the two together
      const uint8_t *one = a + by, *other = b - by;
      q[0] = uint8_t(std::min(255, base[0] + ((one[0] + other[0]) * share >> 9)));
      q[1] = uint8_t(std::min(255, base[1] + ((one[1] + other[1]) * share >> 9)));
      q[2] = uint8_t(std::min(255, base[2] + ((one[2] + other[2]) * share >> 9)));
    }
  }
  for (int x = 0; x < kWidth; x += 24)
    pen.rect(x, 57, 11, 1, kLane);
}

void Street::draw_car_(Pen &pen, const Car &car, int at) const {
  static constexpr Drawing kCarArt = drawing(kCar), kBusArt = drawing(kBus);
  const Drawing &art = car.bus ? kBusArt : kCarArt;
  const float way = float((at - car.from) * car.speed) / 10 - 50;
  const int left = pen::round(car.right ? way : float(kWidth - art.w) - way);
  constexpr int kBeamLong = 40, kGlowWide = 6;
  const int nose = car.right ? left + art.w : left - 1, tail = car.right ? left - 1 : left + art.w;
  const int toward = car.right ? 1 : -1, farthest = nose + toward * kBeamLong, last = tail - toward * kGlowWide;
  if (std::max(farthest, last) < 0 || std::min(farthest, last) >= kWidth)
    return;
  const int line = car.right ? kNearLane : kFarLane, top = line + 9 - art.h;

  for (int i = 0; i < kBeamLong; i++) {  // the light of its lamps in the rain, wider and wider
    const float half = 1 + float(i) * 0.16f;
    const int from = pen::round(float(line + 6) - half + float(i) * 0.05f), rows = int(2 * half) + 1;
    const int light = part(0.34f * (1 - float(i) / kBeamLong));
    for (int j = 0; j < rows; j++)
      pen.add(nose + toward * i, from + j, kBeam, light);
  }
  pen.veil(left, line + 9, art.w, 1, kBlack, part(0.6f));

  Inks inks = make_inks(kCarInks);
  const Rgb paint = kPaints[car.paint], light = pen::scaled(paint, 1.4f);
  inks.of[uint8_t('P')] = paint;
  inks.of[uint8_t('Q')] = light;
  inks.of[uint8_t('R')] = pen::mixed(light, kWhite, 0.3f);
  for (int j = 0; j < art.h && top + j < kHeight; j++)
    for (int i = 0; i < art.w; i++) {
      const char letter = art.rows[j][car.right ? i : art.w - 1 - i];
      if (letter != '.')
        pen.put(left + i, top + j, inks.of[uint8_t(letter)]);
    }

  for (uint32_t i = 0; i < 16; i++) {  // what its wheels throw up
    const uint32_t hash = hash32(i, uint32_t(at >> 1), uint32_t(car.from));
    const int wheel = i & 1 ? 5 : art.w - 7, x = car.right ? left + wheel : left + art.w - 1 - wheel;
    if (uint8_t *q = pen.at(x - toward * int(hash % 13), line + 8 - int((hash >> 5) % 5)))
      Pen::blend(q, kSpray, part(0.5f));
  }
  pen.rect(tail, line + 5, 1, 2, kRearLamp);
  pen.glow(float(tail), float(line + 6), kGlowWide, kRearLight, 0.5f);
}

// The drops that hit the ground: a point, then two that part.
void Street::draw_splashes_(Pen &pen, int at) const {
  const int age = at & 3;
  for (uint32_t i = 0; i < 40; i++) {
    const uint32_t hash = hash32(i, uint32_t(at >> 2));
    const int x = int(hash % kWidth), y = 48 + int((hash >> 9) % 16);
    Pen::blend(pen.at(x, y), kSpray, part(0.6f - float(age) * 0.12f));
    if (age)
      for (const int side : {-age, age})
        if (uint8_t *q = pen.at(x + side, y))
          Pen::blend(q, kSplash, part(0.4f - float(age) * 0.08f));
  }
}

}  // namespace storm
}  // namespace megazillo
