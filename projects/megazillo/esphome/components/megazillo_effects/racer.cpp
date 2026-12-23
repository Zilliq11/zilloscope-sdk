#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "racer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

#include "../zilloscope/types.h"
#include "cycles.h"
#include "pen.h"
#include "racer_art.h"

namespace megazillo {

using namespace zilloscope;
using namespace racer;
using Stage = RacerStage;

namespace {

constexpr int kWidth = Pen::kWidth;

// ======================= what stands beside the road =======================

enum Trait : uint8_t {
  MIDDLE = 0,  // its middle is where it stands
  EDGE = 1,    // its side towards the road is: a wide thing, that must not come over the road
  BOARD = 3,   // the same, and never turned round: it can be read
  POST = 4,    // one every 7 slices on each side, whatever `often` says
  SAND = 8,    // may stand on the left of the coast, between the road and the sea
};
struct Roadside {
  Drawing drawing;
  float high;       // metres
  int often;        // in %, of the slices where it is drawn by lot
  float near, far;  // from the edge of the road, metres
  uint8_t traits;
};
constexpr Roadside kCoastSide[] = {
    {drawing(kPalm), 8, 62, 1.5f, 3, MIDDLE | SAND}, {drawing(kShade), 3, 12, 4, 10, MIDDLE | SAND},
    {drawing(kBush), 1.6f, 26, 2, 9, MIDDLE | SAND}, {drawing(kHouse), 7, 9, 9, 16, EDGE},
    {drawing(kSurfBoard), 5, 7, 3, 5, BOARD},
};
constexpr Roadside kDesertSide[] = {
    {drawing(kCactus), 4.4f, 40, 2, 14, MIDDLE}, {drawing(kRock), 3, 34, 2, 18, MIDDLE},
    {drawing(kBush), 1.2f, 18, 1, 8, MIDDLE},    {drawing(kMotelBoard), 5, 7, 3, 5, BOARD},
    {drawing(kGasBoard), 5, 5, 3, 5, BOARD},
};
constexpr Roadside kCitySide[] = {
    {drawing(kLamp), 8.5f, 100, 0.6f, 0.7f, POST}, {drawing(kTower), 22, 54, 6, 9, EDGE},
    {drawing(kTallTower), 30, 44, 7, 11, MIDDLE},  {drawing(kWideTower), 14, 44, 5, 8, EDGE},
    {drawing(kHotelBoard), 5.5f, 9, 2, 3, BOARD},  {drawing(kArcadeBoard), 5.5f, 7, 2, 3, BOARD},
};
constexpr Roadside kAlpsSide[] = {
    {drawing(kPine), 8, 90, 1.5f, 6, EDGE},     {drawing(kPine), 11, 66, 6, 18, EDGE},
    {drawing(kDrift), 1.5f, 34, 0.5f, 4, MIDDLE}, {drawing(kHouse), 6.5f, 8, 7, 12, EDGE},
    {drawing(kSkiBoard), 5, 6, 3, 5, BOARD},
};
constexpr Roadside kCircuitSide[] = {
    {drawing(kCrowd), 6.5f, 26, 7, 9, EDGE},         {drawing(kTyres), 1.5f, 44, 1.6f, 2.2f, MIDDLE},
    {drawing(kBush), 1.6f, 16, 6, 16, MIDDLE},       {drawing(kTree), 6, 18, 10, 20, MIDDLE},
    {drawing(kTurboBoard), 3.2f, 18, 2.4f, 3, BOARD}, {drawing(kZilloBoard), 3.2f, 18, 2.4f, 3, BOARD},
    {drawing(kFuelBoard), 3.2f, 14, 2.4f, 3, BOARD},
};
constexpr Roadside kSign = {drawing(kTurn), 2.6f, 0, 1.6f, 1.6f, MIDDLE};

struct Sides {
  const Roadside *things;
  int count;
};
constexpr Sides kSides[] = {  // in the order of RacerStage::Place
    {kCoastSide, int(std::size(kCoastSide))}, {kDesertSide, int(std::size(kDesertSide))},
    {kCitySide, int(std::size(kCitySide))},   {kAlpsSide, int(std::size(kAlpsSide))},
    {kCircuitSide, int(std::size(kCircuitSide))},
};
const Roadside &roadside(int place, int kind) { return kind == Stage::kBendSign ? kSign : kSides[place].things[kind]; }

// ======================= the vehicles =======================

struct Shape {
  Drawing drawing;
  float wide, along;  // metres
};
constexpr Shape kBodies[] = {  // in the order of RacerStage::Body
    {drawing(kCoupe), 2, 4.3f},
    {drawing(kVan), 2.1f, 4.8f},
    {drawing(kTruck), 2.7f, 9},
    {drawing(kFormula), 2.3f, 4.6f},
};
constexpr Drawing kCarBody = drawing(kCar), kHeads[2] = {drawing(kHeadsFirst), drawing(kHeadsNext)};
constexpr Drawing kBikeBody = drawing(kBike), kFormulaBody = drawing(kFormula);
constexpr Drawing kArches[2] = {drawing(kCheckpoint), drawing(kFinish)};
constexpr float kArchWide = 15.5f;

float unit_clamp(float v) { return std::clamp(v, 0.0f, 1.0f); }

}  // namespace

// ======================= a stage =======================

RacerStage::RacerStage(Vehicle vehicle) : vehicle_(vehicle) { lay_route_(); }

float RacerStage::width_of(Body body) { return kBodies[body].wide; }
float RacerStage::length_of(Body body) { return kBodies[body].along; }
float RacerStage::width() const { return vehicle_ == MOTORBIKE ? 1.1f : 2.2f; }
float RacerStage::length() const { return vehicle_ == MOTORBIKE ? 2.1f : vehicle_ == FORMULA ? 4.6f : 4.3f; }

int RacerStage::place_in(uint32_t seed, uint32_t number, int stay) const {
  return race() ? int(CIRCUIT) : stay != kTour ? stay : int((number + hash32(seed, 9) % kPlaces) % kPlaces);
}

void RacerStage::begin(uint32_t seed, uint32_t number, int stay) {
  place_ = place_in(seed, number, stay);
  seed_ = hash32(seed, number, 3);
  arch_ = int(route_[race() ? kFinish : kCheckpoint] / kSlice);
  other_count_ = change_count_ = 0;
  Rng rng = rng_of(seed_, 1);
  lay_road_(rng);
  lay_things_();
  if (race())
    lay_grid_(rng);
  else
    lay_traffic_(rng);
}

// Where the camera is at each step: a steady pace that breathes a little; the grand prix starts from rest. A stage is a
// multiple of 60 m long, so that the bands of the ground, the lines and the lamps of the tunnel go on into the next
// one.
void RacerStage::lay_route_() {
  constexpr float kPace = 1.95f, kRacePace = 2.15f;
  constexpr int kRound = 60;
  float z = 0;
  for (int t = 0; t <= kSlot; t++) {
    route_[t] = z;
    const float root = std::sqrt(unit_clamp(float(t - kLights) / 150));  // full throttle: strong, then less and less
    z += race() ? root * std::sqrt(root) * kRacePace : kPace;
    if (t > 100 && t < kSlot - 100)
      z += fx::wave(float(t) * 0.9f) * 0.1f;
  }
  const int whole = int(route_[kSlot] / kRound + 0.5f) * kRound;
  const float stretch = float(whole) / route_[kSlot];
  for (float &at : route_)
    at *= stretch;
  route_[kSlot] = float(whole);
  slices_ = whole / kSlice;
  cruise_ = kPace * stretch;
}

void RacerStage::lay_road_(Rng &rng) {
  const int all = slices_ + kSeen + 4, end = slices_ - 30;
  std::fill(bend_, bend_ + kSlices, 0.0f);
  std::fill(high_, high_ + kSlices, 0.0f);
  int i = race() ? 34 : 22;
  float high = 0;
  while (i < end) {  // a stretch: a bend or none, up, down or flat
    const int count = std::min(end - i, 26 + fx::below(rng, 34));
    float bend = 0, up = 0;
    if (rng.below(100) < 78) {
      const int sharp = fx::below(rng, 60);
      const bool right = rng.below(2) != 0;
      bend = (0.0035f + float(sharp) / 10000) * (right ? 1.0f : -1.0f);
    }
    if (rng.below(100) < 70) {
      const bool climbs = rng.below(2) != 0;
      const int much = 3 + fx::below(rng, 8);
      up = float(climbs ? much : -much);
    }
    const float next = end - i < 64 ? 0.0f : std::clamp(high + up, -9.0f, 12.0f);
    for (int j = 0; j < count; j++) {
      const float u = float(j) / float(count);
      bend_[i + j] = bend * std::min(1.0f, std::min(u, 1 - u) * 3.6f);
      high_[i + j] = high + (next - high) * fx::smoothstep(u);
    }
    high = next;
    i += count;
  }
  for (; i < all; i++)
    high_[i] = high;
  heading_[0] = 0;
  for (int j = 0; j < kSlices; j++)
    heading_[j + 1] = heading_[j] + bend_[j];
}

// At most one thing a side and a slice; in a sharp bend, its sign alone, on the outside.
void RacerStage::lay_things_() {
  const Sides &sides = kSides[place_];
  const int all = slices_ + kSeen + 4;
  for (int z = 0; z < kSlices; z++) {
    const bool open = race() || (z * kSlice >= kIn + 12 && z <= slices_ - kOut / kSlice - 4);
    for (int side = 0; side < 2; side++) {
      Thing &thing = things_[z][side];
      thing = {-1, 0};
      if (!open || z >= all)
        continue;
      const uint32_t draw = hash32(seed_, uint32_t(z), side ? 6 : 4);
      const int kind = int(draw % uint32_t(sides.count));
      const Roadside &what = sides.things[kind];
      if (place_ == COAST && side == 0 && !(what.traits & SAND))
        continue;
      if (what.traits & POST ? z % 7 != (side ? 0 : 3) : int((draw >> 8) % 100) * 100 >= what.often * 55)
        continue;
      thing = {int8_t(kind), uint8_t((draw >> 16) % 100)};
    }
  }
  for (int z = 5; z < all - 3; z += 5)
    if (std::fabs(bend_[z]) > 0.0062f && z * kSlice > kIn && z < slices_ - 26) {
      const int outside = bend_[z] > 0 ? 0 : 1;
      things_[z][outside] = {int8_t(kBendSign), 0};
      things_[z][1 - outside] = {-1, 0};
    }
}

void RacerStage::change_(float from, float steps, float x) {
  if (change_count_ < kChanges)
    changes_[change_count_++] = {from, steps, x};
}

float RacerStage::when_(const Other &other, float ahead) const {
  int step = other.meet;
  while (step < kSlot && gap(other, float(step)) > ahead)
    step++;
  while (step > 0 && gap(other, float(step - 1)) <= ahead)
    step--;
  return float(step);
}

// The traffic: vehicles caught up one or two at a time, in two of the three lanes at most: we are then in the free one.
void RacerStage::lay_traffic_(Rng &rng) {
  constexpr float kBefore = 0.77f, kAfter = 0.23f;  // of a change: we are clear of the lane that we go to, or left
  int last[3] = {-1, -1, -1};                       // the last vehicle of each lane
  float clear = 0;                                  // when we have passed the last ones
  for (int t = 108; t < kSlot - 110; t += 48 + fx::below(rng, 32)) {
    const bool two = rng.below(100) < 34;
    const int ours = fx::below(rng, 3) - 1;
    int lanes[2], n = 0;
    for (int lane = -1; lane <= 1; lane++)
      if (lane != ours)
        lanes[n++] = lane;
    if (rng.below(2))
      std::swap(lanes[0], lanes[1]);
    float reached = kSlot, passed = 0;
    for (int j = 0; j <= int(two) && other_count_ < kOthers; j++) {
      const int lane = lanes[j];
      Other &other = others_[other_count_];
      other.meet = t + j * 5;
      other.closing = (0.95f + float(rng.below(40)) / 100) * 0.62f;
      other.x = float(lane) * kLane;
      const int body = fx::below(rng, 5);
      other.body = body == 1 ? VAN : body == 2 ? TRUCK : COUPE;
      other.paint = uint8_t(rng.below(8));
      if (last[lane + 1] >= 0) {  // it stays behind the one before it in its lane, from when we see them
        const Other &before = others_[last[lane + 1]];
        const float since = std::max(0.0f, float(before.meet) - float(kSeen * kSlice) / before.closing);
        const float room = gap(before, since) + length_of(before.body) + 6 - gap(other, since);
        if (room > 0)
          other.closing += room / (float(other.meet) - since);
      }
      last[lane + 1] = other_count_++;
      reached = std::min(reached, when_(other, kAhead + length() + 0.8f));
      passed = std::max(passed, when_(other, kAhead - length_of(other.body) - 0.8f));
    }
    const float steps = std::clamp((reached - clear) / (kBefore - kAfter), 16.0f, 34.0f);
    change_(reached - kBefore * steps, steps, float(ours) * kLane);
    clear = passed;
  }
  change_(std::max(float(kSlot - 104), clear - kAfter * 34), 34, 0);
}

// The grand prix: seven cars on the grid, one on each side in turn, caught up one after the other. We follow each one
// and pull out before we reach it.
void RacerStage::lay_grid_(Rng &rng) {
  constexpr float kPullOut = 12;  // metres
  for (int i = 0; i < 7; i++) {
    const float x = i & 1 ? 0.85f * kLane : -0.85f * kLane;
    const int meet = 210 + i * 138 + fx::below(rng, 40);
    others_[other_count_++] = {RACING, uint8_t(i), x, meet, 0, 12.5f + float(i) * 7.5f};
    change_(std::max(when_(others_[i], kPullOut) - 34, float(kLights + 14)), 60, -x);
  }
  change_(kSlot - 86, 60, 0);
}

float RacerStage::distance(float t) const {
  const int i = std::clamp(int(t), 0, kSlot - 1);
  return route_[i] + (route_[i + 1] - route_[i]) * (t - float(i));
}

float RacerStage::x(float t) const {
  float x = 0;
  for (int i = 0; i < change_count_ && changes_[i].from < t; i++) {
    const Change &change = changes_[i];
    x += (change.x - x) * fx::smoothstep(std::min(1.0f, (t - change.from) / change.steps));
  }
  return x;
}

float RacerStage::drift(float t) const {
  return (x(std::min(float(kSlot), t + 3)) - x(std::max(0.0f, t - 3))) / 6;
}

float RacerStage::ours(float t) const { return x(t) + std::clamp(drift(t) * 1.56f, -0.3f, 0.3f); }

float RacerStage::high_at(float z) const {
  const float s = std::clamp(z / kSlice, 0.0f, float(kSlices - 2));
  const int i = int(s);
  return high_[i] + (high_[i + 1] - high_[i]) * (s - float(i));
}

float RacerStage::heading(float z) const {
  const float s = z / kSlice;
  const int i = int(s);
  return heading_[i] + (heading_[i + 1] - heading_[i]) * (s - float(i));
}

float RacerStage::gap(const Other &other, float t) const {
  const float left = float(other.meet) - t;  // steps
  if (!race())
    return distance(float(other.meet)) - distance(t) - left * (cruise_ - other.closing);
  if (left <= 0)
    return (distance(float(other.meet)) - distance(t)) * 0.1f;
  const float gone = t - kLights;  // steps since the start
  return other.lead * (1 - unit_clamp(gone / float(other.meet - kLights))) + unit_clamp(gone / 60) * left * 0.06f;
}

int RacerStage::rank(float t) const {
  int rank = 1;
  for (int i = 0; i < other_count_; i++)
    rank += gap(others_[i], t) > 2;
  return rank;
}

// ======================= the effect =======================

namespace {

constexpr float kFocal = 110, kEye = 2.3f, kCentre = 95.5f;
constexpr int kHorizon = 25;       // the row of the horizon on a flat road
constexpr int kSkyLine = kHorizon + 4;  // the same, in the strip of the distance
constexpr float kPlayerScale = kFocal / Stage::kAhead;  // pixels per metre, where our vehicle is
constexpr float kWall = Stage::kHalf + 1.6f;            // of a tunnel, from the middle of the road
constexpr Rgb kWhite(255, 255, 255), kGold(255, 220, 110), kShadow(10, 10, 20), kTail(255, 50, 40);

// What the strip of the distance is made of. The first three have a colour per row.
enum Far : uint8_t {
  SKY, CLOUD, UNDERSIDE, DISC, SEA, GLITTER, UPPER, LOWER, SAIL, SAIL_EDGE, HULL, BUILDING, WINDOW, STAR,
  FAR_TONES = STAR + 4  // four kinds of stars
};

// How much of the haze is over what is `away` metres from the camera.
float haze_at(float away) { return std::clamp((away - 60) / 260, 0.0f, 0.75f); }

}  // namespace

struct RacerEffect::Moment {
  float t;
  int step;
  float z, x;      // of the camera
  float eye;       // its height
  int base;        // the slice it is in, and how much of it is behind
  float part;
  int horizon;     // a row
  float end;       // where the tunnel that leads out begins
  const PlaceColors *place;
  bool night;
};

RacerEffect::RacerEffect(const Params &params)
    : stay_(place_of(params, "style", {"coast", "desert", "city", "alps"})),
      hud_on_(param_bool(params, "hud", true)),
      pace_(params),
      stage_([&params] {
        const std::string vehicle = param_text(params, "vehicle", "car");
        return vehicle == "motorbike" ? Stage::MOTORBIKE : vehicle == "formula" ? Stage::FORMULA : Stage::CAR;
      }()) {}

void RacerEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  strip_.resize(size_t(kLoop) * kBackRows);
  begun_ = false;
}

void RacerEffect::begin_(uint32_t number) {
  begun_ = true;
  number_ = number;
  stage_.begin(seed_, number, stay_);
  const PlaceColors &place = kPlaces[stage_.place()];
  glare_[0] = place.glare;
  glare_[1] = kPlaces[stage_.place_in(seed_, number + 1, stay_)].glare;
  for (int i = 0; i <= kHazes; i++)
    for (const Ink &ink : kInks)
      tones_[i].of[uint8_t(ink.key) & 63] = pen::mixed(ink.color, place.haze, 0.75f * float(i) / kHazes);
  paint_back_(number);
}

const RacerEffect::Tones &RacerEffect::hazed_(float away, float part) const {
  return tones_[pen::round(haze_at(away) * part * (float(kHazes) / 0.75f))];
}

// The distance, once a stage: the sky, its clouds or its stars, and what closes the view. It is `kLoop` pixels round.
void RacerEffect::paint_back_(uint32_t number) {
  const uint32_t seed = hash32(seed_, number);
  const auto put = [this](int x, int y, Far tone) {
    if (y >= 0 && y < kBackRows)
      strip_[size_t(y) * kLoop + size_t(x < 0 ? x + kLoop : x >= kLoop ? x - kLoop : x)] = tone;
  };
  const auto disc = [&put](int cx, int cy, int r) {
    for (int y = -r; y <= r; y++)
      for (int x = -r; x <= r; x++)
        if (x * x + y * y <= r * r + 1)
          put(cx + x, cy + y, DISC);
  };
  std::fill(strip_.begin(), strip_.end(), uint8_t(SKY));
  const int place = stage_.place();
  if (place == Stage::CITY) {
    for (uint32_t i = 0; i < 70; i++) {
      const uint32_t draw = hash32(seed, i, 61);
      put(int(draw % kLoop), int((draw >> 10) % 24), Far(STAR + (draw >> 20) % 4));
    }
    disc(150, 11, 5);
    for (int x = 0; x < kLoop; x++) {
      const int building = x / 8, column = x % 8;
      for (int y = kSkyLine - 4 - int(hash32(seed, uint32_t(building), 62) % 13); y < kBackRows; y++) {
        const bool lit = (column & 1) && (y & 1) && mix32(seed + uint32_t(x * 64 + y)) % 5 < 2;
        put(x, y, lit ? WINDOW : BUILDING);
      }
    }
    return;
  }
  for (uint32_t i = 0; i < 8; i++) {  // clouds, flat underneath
    const uint32_t draw = hash32(seed, i, 63);
    const int x = int(i * 65 + draw % 40), y = int(6 + (draw >> 10) % 10), half = int(9 + (draw >> 16) % 12);
    for (int j = 0; j < 4; j++)
      for (int a = -half; a <= half; a++) {
        const float rough = float(hash32(draw, uint32_t(a >> 2), uint32_t(j)) % 30) / 100;
        if (float(a * a) / float(half * half) + float((j - 3) * (j - 3)) / 11 < 1 - rough)
          put(x + a, y + j, j == 3 ? UNDERSIDE : CLOUD);
      }
  }
  if (place == Stage::COAST) {
    disc(60, 12, 5);
    for (int y = kSkyLine - 3; y < kBackRows; y++)
      for (int x = 0; x < kLoop; x++)
        put(x, y, (x * 7 + y * 31) % 29 < 2 ? GLITTER : SEA);
  }
  for (int x = 0; x < kLoop; x++) {
    float high;  // over the horizon
    if (place == Stage::DESERT) {  // table mountains
      const uint32_t draw = hash32(seed, uint32_t(x / 65), 64);
      const int at = x % 65, left = int(6 + draw % 14), right = left + 18 + int((draw >> 8) % 22);
      const float slope = float(std::min(at - left, right - at)) * 2.4f;
      high = slope > 0 ? std::min(float(6 + (draw >> 16) % 10), slope) : 1.0f;
    } else if (place == Stage::ALPS) {
      high = 6 + std::fabs(float(x % 65 - 32)) * 0.34f + std::fabs(float((x + 20) % 26 - 13)) * 0.3f;
    } else {  // hills; on the coast they leave half of the view to the sea
      constexpr float kTurn = 256.0f / kLoop;
      high = 3 + 3 * fx::wave(float(x) * 2 * kTurn) + 1.6f * fx::wave(float(x) * 8 * kTurn + 40);
      if (place == Stage::COAST && fx::wave(float(x) * kTurn) < 0)
        high = 0;
    }
    if (high <= 0)
      continue;
    const float top = kSkyLine - high;
    const float snow = 4 + float(hash32(seed, uint32_t(x >> 1), 65) % 4);
    for (int y = pen::ceil(top); y < kBackRows; y++) {
      const float under = float(y) - top;
      const bool upper = place == Stage::ALPS ? under < snow : place == Stage::DESERT ? (y & 3) != 0 : under < 2;
      put(x, y, upper ? UPPER : LOWER);
    }
  }
  for (int i = 0; place == Stage::COAST && i < 4; i++) {  // sails
    const int x = 290 + i * 57;
    for (int y = 0; y < 5; y++) {
      put(x, kSkyLine - 7 + y, SAIL);
      for (int a = 1; a <= std::min(2, y - 1); a++)
        put(x + a, kSkyLine - 7 + y, SAIL_EDGE);
    }
    for (int a = -1; a < 4; a++)
      put(x + a, kSkyLine - 2, HULL);
  }
}

RacerEffect::Moment RacerEffect::look_(float t) const {
  Moment now;
  now.t = t;
  now.step = int(t);
  now.z = stage_.distance(t);
  now.x = stage_.x(t);
  now.eye = stage_.high_at(now.z + Stage::kAhead) + kEye;
  now.base = int(now.z / Stage::kSlice);
  now.part = now.z / Stage::kSlice - float(now.base);
  const float climb = stage_.high_at(now.z + 60) - stage_.high_at(now.z);
  now.horizon = kHorizon + std::clamp(pen::round(climb * 0.35f), -4, 4);
  now.end = float(stage_.slices() * Stage::kSlice - Stage::kOut);
  now.place = &kPlaces[stage_.place()];
  now.night = stage_.place() == Stage::CITY;
  return now;
}

// The slices of road ahead, from near to far, and which row of the display shows what distance. Returns the first row
// that shows the road.
int RacerEffect::lay_out_(const Moment &now) {
  const auto edge = [&now](float away, float x, float high) {
    const float scale = kFocal / std::max(1.2f, away);
    return Edge{kCentre + (x - now.x) * scale, kHorizon + (now.eye - high) * scale, scale};
  };
  constexpr float kSquare = float(Stage::kSlice * Stage::kSlice);
  float x = 0, turn = -stage_.bend(now.base) * now.part * kSquare;
  int top = kHeight;
  Edge near = edge(-now.part * Stage::kSlice, x, stage_.high(now.base));
  for (int i = 0; i < Stage::kSeen; i++) {
    const int number = now.base + i;
    const float away = (float(i) - now.part) * Stage::kSlice, next = x + turn;
    const Edge far = edge(away + Stage::kSlice, next, stage_.high(number + 1));
    slices_[i] = {number, away, near, far, x, next, top};
    if (away + Stage::kSlice > 1.2f && far.y < float(top)) {
      const int first = std::max(0, pen::ceil(far.y));
      const float long_ = near.y - far.y;
      for (int y = top - 1; y >= first; y--) {
        const float u = long_ < 0.01f ? 1.0f : unit_clamp((near.y - float(y)) / long_);
        const float scale = near.scale + (far.scale - near.scale) * u;
        rows_[y] = {kFocal / scale, near.x + (far.x - near.x) * u, scale};
      }
      top = std::min(top, first);
    }
    x = next;
    turn += stage_.bend(number) * kSquare;
    near = far;
  }
  return top;
}

void RacerEffect::back_(Pen &pen, const Moment &now, int rows) const {
  const PlaceColors &place = *now.place;
  const int kind = stage_.place();
  Rgb tones[FAR_TONES] = {};
  tones[DISC] = kind == Stage::CITY ? Rgb(246, 238, 206) : Rgb(255, 252, 220);
  tones[SEA] = Rgb(44, 132, 206);
  tones[GLITTER] = Rgb(230, 246, 255);
  constexpr Rgb kHills[2] = {{104, 168, 120}, {84, 146, 108}}, kMesas[2] = {{206, 120, 78}, {176, 94, 66}},
                kPeaks[2] = {{246, 250, 255}, {130, 158, 204}};
  const Rgb *hills = kind == Stage::DESERT ? kMesas : kind == Stage::ALPS ? kPeaks : kHills;
  tones[UPPER] = pen::mixed(hills[0], place.haze, 0.25f);
  tones[LOWER] = pen::mixed(hills[1], place.haze, 0.25f);
  tones[SAIL] = kWhite;
  tones[SAIL_EDGE] = Rgb(240, 240, 250);
  tones[HULL] = Rgb(200, 60, 60);
  tones[BUILDING] = Rgb(22, 18, 46);
  tones[WINDOW] = Rgb(236, 190, 110);
  for (int i = 0; i < 4; i++)
    tones[STAR + i] = pen::scaled(Rgb(200, 210, 255), 0.35f + 0.14f * float(i));

  constexpr float kPixels = 118 * float(Stage::kSlice);  // for a turn of 1
  const int first = int(fx::wrapf(fx::floor(stage_.heading(now.z) * kPixels), kLoop));
  for (int y = 0; y < rows; y++) {
    const int row = std::clamp(y - now.horizon + kSkyLine, 0, kBackRows - 1);
    const float down = unit_clamp(float(row - 4) / kHorizon);
    tones[SKY] = down < 0.55f ? pen::mixed(place.sky[0], place.sky[1], down / 0.55f)
                              : pen::mixed(place.sky[1], place.sky[2], (down - 0.55f) / 0.45f);
    tones[CLOUD] = pen::mixed(tones[SKY], kWhite, 0.8f);
    tones[UNDERSIDE] = pen::mixed(tones[SKY], place.haze, 0.8f);
    const uint8_t *strip = strip_.data() + size_t(row) * kLoop, *from = strip + first, *end = strip + kLoop;
    uint8_t *q = pen.row(y);
    for (int left = kWidth; left > 0; from = strip) {  // twice where the strip comes round
      const int count = std::min(left, int(end - from));
      for (const uint8_t *stop = from + count; from < stop; from++, q += 3)
        Pen::write(q, tones[*from]);
      left -= count;
    }
  }
}

// The ground, the road and its lines, a row at a time.
void RacerEffect::ground_(Pen &pen, const Moment &now, int top) const {
  const PlaceColors &place = *now.place;
  const bool race = stage_.race(), coast = stage_.place() == Stage::COAST;
  const float gate = race ? float(stage_.arch() * Stage::kSlice) : -99.0f;
  for (int y = top; y < kHeight; y++) {
    const Row &row = rows_[y];
    const float z = now.z + row.away, m = row.middle, scale = row.scale, haze = haze_at(row.away);
    const int band = int(z / 6) & 1;
    const float half = Stage::kHalf * scale;
    const auto run = [&pen, y](float from, float to, Rgb c) { pen.span(pen::ceil(from), pen::ceil(to) - 1, y, c); };
    pen.span(0, kWidth - 1, y, pen::mixed(place.ground[band], place.haze, haze));
    const auto lines = [&](Rgb c) {
      if (int(z / 5) % 2 != 0)
        return;
      const float thin = std::max(0.5f, scale * 0.09f);
      for (const float at : {-0.5f, 0.5f})
        run(m + at * Stage::kLane * scale - thin, m + at * Stage::kLane * scale + thin, c);
    };
    if (stage_.in_tunnel(z)) {
      const float lamps = 0.62f + 0.38f * std::max(0.0f, fx::wave(z * (256.0f / 12)));
      const auto lit = [lamps](Rgb c) {
        c = pen::scaled(c, lamps);
        return Rgb(c.r, c.g, fx::channel(float(c.b) * 0.86f));
      };
      const float kerb = half + std::max(1.0f, scale * 0.55f);
      run(m - kWall * scale, m + kWall * scale, lit(kTunnelFloor));
      run(m - kerb, m + kerb, lit(kTunnelKerb[band]));
      run(m - half, m + half, lit(kTunnelRoad[band]));
      lines(lit(kTunnelLine));
      continue;
    }
    const auto far = [&](Rgb c) { return pen::mixed(c, place.haze, haze); };
    if (coast) {  // the sand, the foam, the sea
      run(0, m - 9.5f * scale, far(band ? Rgb(240, 218, 160) : Rgb(232, 208, 148)));
      run(0, m - (21 + fx::wave(z * 3) * 1.5f) * scale, far(Rgb(236, 248, 250)));
      run(0, m - (23 + fx::wave(z * 3 + now.t * 2)) * scale, far(Rgb(40, band ? 156 : 150, 210)));
    }
    const float kerb = half + std::max(1.0f, scale * (race ? 0.9f : 0.55f));
    run(m - kerb, m + kerb, far(place.kerb[band]));
    run(m - half, m + half, far(place.road[band]));
    if (!race)
      lines(far(place.line));
    else if (std::fabs(z - gate) < 3) {  // the squares of the finish
      const int right = std::min(kWidth - 1, pen::ceil(m + half) - 1);
      for (int x = std::max(0, pen::ceil(m - half)); x <= right; x++) {
        const int square = pen::floor((float(x) - m) / (scale * 0.8f)) + int(z);
        pen.put(x, y, square & 1 ? Rgb(250, 250, 250) : Rgb(20, 20, 26));
      }
    }
    if (!now.night)
      continue;
    const float beam = (1 - std::fabs(row.away - 17) / 22) * 0.4f;  // of our headlights
    if (beam <= 0)
      continue;
    const float wide = (1.6f + row.away * 0.13f) * scale, middle = m + now.x * scale;
    const int left = std::max(0, pen::ceil(middle - wide)), right = std::min(kWidth - 1, pen::floor(middle + wide));
    const int each = int(65536 / wide), strength = int(beam * 256);
    int v = int((float(left) - middle) * float(each));  // from one side to the other, -65536 to 65536
    uint8_t *q = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, q += 3, v += each) {
      const int near = v >> 8;
      Pen::light(q, Rgb(255, 236, 170), (65536 - near * near) * strength >> 16);
    }
  }
}

// A drawing that stands on the road: its middle at column x, its foot at row y, `scale` pixels for one of its own. It
// does not show from row `cut` down.
void RacerEffect::stand_(Pen &pen, const Drawing &drawing, const Tones &tones, float x, float y, float scale, int cut,
                         bool mirrored) const {
  const float w = float(drawing.w) * scale, h = float(drawing.h) * scale;
  if (!(h >= 1))
    return;
  const float left = x - w * 0.5f, top = y - h, each = 1 / scale;
  const int x0 = std::max(0, pen::ceil(left - 0.5f)), x1 = std::min(kWidth - 1, pen::floor(left + w - 0.5f));
  const int y0 = std::max(0, pen::ceil(top - 0.5f)), y1 = std::min(std::min(kHeight, cut) - 1, pen::floor(y - 0.5f));
  if (x0 > x1 || y0 > y1)
    return;
  const int last = drawing.w * 65536 - 1, count = x1 - x0;
  int step = int(each * 65536), from = std::max(0, int((float(x0) + 0.5f - left) * each * 65536));
  from = std::max(0, std::min(from, last - step * count));  // it never reads past a row, whatever the rounding
  if (mirrored) {
    from = last - from;
    step = -step;
  }
  uint8_t *row = pen.row(y0) + x0 * 3;
  for (int j = y0; j <= y1; j++, row += kWidth * 3) {
    const char *keys = drawing.rows[std::clamp(int((float(j) + 0.5f - top) * each), 0, drawing.h - 1)];
    uint8_t *q = row;
    int at = from;
    for (int i = 0; i <= count; i++, q += 3, at += step) {
      const uint8_t key = uint8_t(keys[at >> 16]);
      if (key != '.')
        Pen::write(q, tones.of[key & 63]);
    }
  }
}

// What stands on both sides of a slice, and the arch.
void RacerEffect::beside_(Pen &pen, const Moment &now, const Slice &slice) const {
  const Edge &edge = slice.near;
  for (int side = 0; side < 2; side++) {
    const Stage::Thing thing = stage_.thing(slice.number, side);
    if (thing.kind < 0)
      continue;
    const Roadside &what = roadside(stage_.place(), thing.kind);
    const float out = side ? 1.0f : -1.0f, scale = edge.scale * what.high / float(what.drawing.h);
    const float half = float(what.drawing.w) * scale * 0.5f;
    const float from = Stage::kHalf + what.near + float(thing.away) / 100 * (what.far - what.near);
    const float x = edge.x + out * (from * edge.scale + (what.traits & EDGE ? half : 0));
    if (x + half < 0 || x - half > kWidth)
      continue;
    const bool board = (what.traits & BOARD) == BOARD;
    stand_(pen, what.drawing, hazed_(slice.away), x, edge.y + 0.5f, scale, slice.cut, !board && side == 0);
    const float lamp = edge.y - what.high * edge.scale * 0.9f;
    if (what.traits & POST && lamp < float(slice.cut))
      pen.glow(x - out * half * 0.64f, lamp, std::max(2.0f, edge.scale * 1.5f), Rgb(255, 220, 140), 0.7f);
  }
  if (slice.number == stage_.arch()) {
    const Drawing &arch = kArches[stage_.race()];
    stand_(pen, arch, hazed_(slice.away), edge.x, edge.y + 0.5f, edge.scale * kArchWide / float(arch.w), slice.cut);
  }
}

void RacerEffect::other_(Pen &pen, const Moment &now, const Slice &slice, const Stage::Other &other, float gap) const {
  const Shape &body = kBodies[other.body];
  const float scale = kFocal / gap, u = (gap - slice.away) / Stage::kSlice, wide = body.wide * scale;
  const float x = kCentre + (slice.x + (slice.x_far - slice.x) * u - now.x + other.x) * scale;
  const float y = kHorizon + (now.eye - stage_.high_at(now.z + gap)) * scale;
  if (x + wide < 0 || x - wide > kWidth)
    return;
  Tones tones = hazed_(gap, 0.7f);
  const float haze = haze_at(gap) * 0.7f;
  const Paint &paint = kPaints[other.paint];
  tones.of['R' & 63] = pen::mixed(paint.light, now.place->haze, haze);
  tones.of['r' & 63] = pen::mixed(paint.middle, now.place->haze, haze);
  tones.of['D' & 63] = pen::mixed(paint.dark, now.place->haze, haze);
  if (pen::round(y) - 1 < slice.cut)
    pen.veil(pen::round(x - wide / 2), pen::round(y) - 1, pen::round(wide), 1, Rgb(0, 0, 0), 102);
  stand_(pen, body.drawing, tones, x, y + 0.5f, wide / float(body.drawing.w), slice.cut);
  const float lamps = y - wide * 0.24f;
  if ((now.night || stage_.in_tunnel(now.z + gap)) && lamps < float(slice.cut))
    for (const float side : {-0.36f, 0.36f})
      pen.glow(x + side * wide, lamps, std::max(1.5f, scale * 0.5f), Rgb(255, 40, 30), 0.6f);
}

// The rock around the mouth of a tunnel, seen from outside, and the frame of the mouth.
void RacerEffect::mouth_(Pen &pen, const Slice &slice) const {
  const Edge &edge = slice.near;
  const float scale = edge.scale, stone_w = std::max(1.0f, scale * 0.9f), stone_h = std::max(1.0f, scale * 0.7f);
  const float left = edge.x - kWall * scale, right = edge.x + kWall * scale, roof = edge.y - 6 * scale;
  int16_t top[kWidth], stone[kWidth];
  int first = kHeight;
  for (int x = 0; x < kWidth; x++) {
    const float away = float(x) - edge.x, u = away / (scale * 34);
    const float jag = float(hash32(7, uint32_t(pen::floor(away / std::max(1.0f, scale * 0.8f)))) & 63) / 64;
    top[x] = u * u > 1 ? int16_t(kHeight)
                       : int16_t(std::max(0, pen::ceil(edge.y - scale * 15 * (1 - u * u) - jag * scale * 0.8f)));
    stone[x] = int16_t(pen::floor(away / stone_w));
    first = std::min(first, int(top[x]));
  }
  Rgb tones[16];
  for (int i = 0; i < 16; i++)
    tones[i] = pen::scaled(kPlaces[stage_.place()].rock, 0.72f + 0.28f * float(i) / 16);
  const int bottom = std::min(std::min(kHeight, slice.cut), pen::ceil(edge.y));
  const float border = std::max(1.0f, scale * 0.5f);
  for (int y = first; y < bottom; y++) {
    const uint32_t course = uint32_t(pen::floor((float(y) - edge.y) / stone_h)) * 668265263u;
    // The columns of the frame, then those of the mouth inside it, both left out
    const bool framed = float(y) >= roof - border, open = float(y) >= roof;
    const int frame_l = framed ? pen::ceil(left - border) : kWidth, frame_r = framed ? pen::floor(right + border) : -1;
    const int mouth_l = open ? pen::ceil(left) : kWidth, mouth_r = open ? pen::floor(right) : -1;
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3) {
      if (y < top[x] || (x >= mouth_l && x <= mouth_r))
        continue;
      if (x >= frame_l && x <= frame_r)
        Pen::write(q, kTunnelFrame);
      else
        Pen::write(q, tones[mix32(course + uint32_t(int(stone[x])) * 374761393u) >> 28]);
    }
  }
}

// A slice of tunnel: the ring between its near edge and its far one, which hides everything outside.
void RacerEffect::tunnel_(Pen &pen, const Moment &now, const Slice &slice) const {
  struct Box {
    float left, top, right, bottom;
  };
  const auto box = [](const Edge &edge) {
    const float scale = std::min(edge.scale, 90.0f);
    return Box{edge.x - scale * kWall, edge.y - scale * 6, edge.x + scale * kWall, edge.y};
  };
  const Box a = box(slice.near), b = box(slice.far);
  const float z = float(slice.number * Stage::kSlice), dark = 1 - unit_clamp(slice.away / 90) * 0.55f;
  const bool lamp = slice.number % 3 == 0;
  const Rgb wall = pen::scaled(lamp ? kTunnelLitWall : kTunnelWall, dark), upper = pen::scaled(wall, 0.86f);
  const Rgb roof = pen::scaled(lamp ? kTunnelLitRoof : kTunnelRoof, dark);
  if (z > now.end && z - Stage::kSlice <= now.end)
    mouth_(pen, slice);

  const int x0 = std::max(0, pen::ceil(a.left)), x1 = std::min(kWidth, pen::ceil(a.right)) - 1;
  const int bottom = std::min(std::min(kHeight, slice.cut), pen::ceil(a.bottom));
  const float shoulder = b.top + 0.45f * std::max(1.0f, b.bottom - b.top);
  for (int y = std::max(0, pen::ceil(a.top)); y < bottom; y++) {
    // In a row, a wall goes from the near edge to the far one, or to its foot, or to the roof.
    const float at = float(y);
    const float u = at < b.top      ? (b.top - at) / std::max(0.01f, b.top - a.top)
                    : at > b.bottom ? (at - b.bottom) / std::max(0.01f, a.bottom - b.bottom)
                                    : 0.0f;
    const float k = std::min(1.0f, u);
    const int l = pen::ceil(b.left + (a.left - b.left) * k), r = pen::ceil(b.right + (a.right - b.right) * k);
    const Rgb c = at > shoulder ? wall : upper;
    if (at < b.top)
      pen.span(l, r - 1, y, roof);
    pen.span(x0, l - 1, y, c);
    pen.span(r, x1, y, c);
  }
  const int far_top = pen::ceil(b.top);
  if (lamp && far_top > 0) {
    const float scale = slice.far.scale;
    const int thick = std::max(1, pen::round(scale * 0.12f)), left = pen::ceil(slice.far.x - scale * 0.9f);
    pen.rect(left, std::max(0, far_top - thick), std::max(1, pen::round(scale * 1.8f)), thick, kTunnelLamp);
  }
  // The end of the tunnel is a light, that goes out as the eye gets used to it.
  const int hole_x = std::max(0, pen::ceil(b.left)), hole_w = std::min(kWidth, pen::ceil(b.right)) - hole_x;
  const int hole_y = std::max(0, far_top), hole_h = std::min(bottom, pen::ceil(b.bottom)) - hole_y;
  const float way_out = float(stage_.slices() * Stage::kSlice + Stage::kIn);
  if (z < Stage::kIn && z + Stage::kSlice >= Stage::kIn && now.t < 26)
    pen.veil(hole_x, hole_y, hole_w, hole_h, glare_[0], int(256 * (1 - now.t / 26)));
  if (z < way_out && z + Stage::kSlice >= way_out)
    pen.rect(hole_x, hole_y, hole_w, hole_h, glare_[1]);
}

// From far to near: what stands beside the road, the tunnels, the others.
void RacerEffect::scene_(Pen &pen, const Moment &now) const {
  struct Seen {
    const Stage::Other *other;
    float gap;
  };
  Seen seen[24];
  int count = 0;
  for (int i = 0; i < stage_.other_count(); i++) {
    const float gap = stage_.gap(stage_.other(i), now.t);
    if (!(gap > 3.2f && gap < (Stage::kSeen - 2) * Stage::kSlice) || count == int(std::size(seen)))
      continue;
    int at = count++;
    for (; at > 0 && seen[at - 1].gap < gap; at--)
      seen[at] = seen[at - 1];
    seen[at] = {&stage_.other(i), gap};
  }
  const Seen *next = seen, *end = seen + count;
  for (int i = Stage::kSeen - 1; i >= 0; i--) {
    const Slice &slice = slices_[i];
    if (stage_.in_tunnel(float(slice.number * Stage::kSlice)))
      tunnel_(pen, now, slice);
    else if (slice.away > 2.4f)
      beside_(pen, now, slice);
    for (; next < end && next->gap >= slice.away; next++)
      other_(pen, now, slice, *next->other, next->gap);
  }
}

// ======================= our vehicle =======================

// The smoke of the tyres.
void RacerEffect::smoke_(Pen &pen, float x, int step) const {
  for (const int side : {-14, 14})
    for (int i = 0; i < 5; i++) {
      const uint32_t draw = hash32(uint32_t(step - i), uint32_t(side & 7), 8);
      const float cx = x + float(side) + float(int(draw % 5) - 2), cy = 62 - float(i) * 1.1f;
      const int k = 102 - i * 18;
      Pen::rows_of_disc(cx, cy, 1 + float(i) * 0.5f, [&](int y, int left, int right) {
        uint8_t *q = pen.row(y) + left * 3;
        for (int a = left; a <= right; a++, q += 3)
          Pen::blend(q, Rgb(226, 226, 236), k);
      });
    }
}

void RacerEffect::open_car_(Pen &pen, int x, int shake, float steer, int step) const {
  constexpr int kGlass = 4, kDeck = 9, kWheels = kCarBody.h - 4;  // the first row under each
  const int lean = pen::round(steer * 0.8f), y = kHeight - kCarBody.h - shake, left = x - kCarBody.w / 2;
  const auto paint = [&](uint8_t *q, uint8_t key, int, int) { Pen::write(q, tones_[0].of[key & 63]); };
  const auto part = [&](int first, int end, int dx, int dy) {
    pen.letters({kCarBody.w, int16_t(end - first), kCarBody.rows + first}, left + dx, y + first + dy, false, paint);
  };
  part(0, kGlass, lean * 2, 0);
  const Drawing &heads = kHeads[step >> 2 & 1];
  pen.letters(heads, x - heads.w / 2 - 1 + lean * 2, y - 2, false, paint);
  part(kGlass, kDeck, lean, 0);
  part(kDeck, kWheels, 0, 0);
  part(kWheels, kCarBody.h, 0, shake);
}

// lean: in steps of the sine table, to the right when positive.
void RacerEffect::motorbike_(Pen &pen, float x, int shake, float lean) const {
  constexpr int kReach = 30, kTop = 26;
  const int c = int(fx::wave(lean + 64) * 65536), s = int(fx::wave(lean) * 65536);
  const int first = std::max(0, pen::round(x) - kReach), last = std::min(kWidth - 1, pen::round(x) + kReach);
  const float from_x = float(first) + 0.5f - x;
  constexpr int kRight = kBikeBody.w * 65536, kBottom = kBikeBody.h * 65536;
  for (int y = kTop; y < kHeight; y++) {
    const float from_y = float(y + shake) + 0.5f - 62.5f;
    int u = int(from_x * float(c) + from_y * float(s)) + kRight / 2;
    int v = int(from_y * float(c) - from_x * float(s)) + kBottom;
    uint8_t *q = pen.row(y) + first * 3;
    for (int i = first; i <= last; i++, q += 3, u += c, v -= s) {
      if (u < 0 || v < 0 || u >= kRight || v >= kBottom)
        continue;
      const uint8_t key = uint8_t(kBikeBody.rows[v >> 16][u >> 16]);
      if (key != '.')
        Pen::write(q, tones_[0].of[key & 63]);
    }
  }
}

void RacerEffect::ours_(Pen &pen, const Moment &now) const {
  const float drift = stage_.drift(now.t), bend = stage_.bend(now.base + 3);
  const float x = 96 + (stage_.ours(now.t) - now.x) * kPlayerScale;
  const int step = now.step, column = pen::round(x);
  const bool moving = !stage_.race() || step > 100;
  const int shake = moving && hash32(uint32_t(step >> 1), 3) % 4 == 0;
  const bool lamps = now.night || stage_.in_tunnel(now.z + Stage::kAhead);
  switch (stage_.vehicle()) {
    case Stage::FORMULA:
      pen.veil(column - 19, 62, 38, 2, Rgb(0, 0, 0), 90);
      stand_(pen, kFormulaBody, tones_[0], x, float(63 - shake), 0.92f, kHeight);
      if (step > Stage::kLights && step < Stage::kLights + 34)
        smoke_(pen, x, step);
      break;
    case Stage::MOTORBIKE: {
      const float lean = std::clamp(drift * 46 + bend * 2600, -22.0f, 22.0f);
      pen.veil(column - 7, 62, 14, 2, Rgb(0, 0, 0), 102);
      motorbike_(pen, x, shake, lean);
      if (lamps)
        pen.glow(x + fx::wave(lean) * 10, 52, 7, kTail, 0.5f);
      break;
    }
    case Stage::CAR:
      pen.veil(column - 17, 62, 35, 2, Rgb(0, 0, 0), 102);
      open_car_(pen, column, shake, std::clamp(drift * 9 + bend * 160, -2.0f, 2.0f), step);
      if (lamps)
        for (const float side : {-12.0f, 12.0f})
          pen.glow(x + side, 56, 6, kTail, 0.55f);
      if (std::fabs(bend) > 0.0068f)
        smoke_(pen, bend > 0 ? x - 4 : x + 4, step);
      break;
  }
}

// ======================= in front of everything =======================

// Snow that comes at us from the middle of the view.
void RacerEffect::snow_(Pen &pen, const Moment &now) const {
  for (uint32_t i = 0; i < 46; i++) {
    const uint32_t draw = hash32(stage_.seed(), i, 71), life = 26 + draw % 20;
    const uint32_t time = uint32_t(now.step) + (draw >> 8);
    const float u = (float(time % life) + now.t - float(now.step)) / float(life);
    const int way = int(hash32(draw, time / life) & 255);
    const float c = fx::icos(way), s = fx::isin(way), far = u * u * 110;
    const float x = 96 + c * far * 1.4f, y = 24 + s * far * 0.7f;
    const auto flake = [&pen](float px, float py, float k) {  // shared by the four pixels around it
      const int left = pen::floor(px), top = pen::floor(py), part = int(k * 256);
      const int a = int((px - float(left)) * 256), b = int((py - float(top)) * 256);
      pen.add(left, top, kWhite, part * (256 - a) * (256 - b) >> 16);
      pen.add(left + 1, top, kWhite, part * a * (256 - b) >> 16);
      pen.add(left, top + 1, kWhite, part * (256 - a) * b >> 16);
      pen.add(left + 1, top + 1, kWhite, part * a * b >> 16);
    };
    flake(x, y, 0.35f + u * 0.6f);
    if (u > 0.6f)
      flake(x - c * 2, y - s * 1.2f, 0.4f);
  }
}

void RacerEffect::hud_(Pen &pen, const Moment &now) const {
  const auto ink = [&pen](const char *str, int x, int y, Rgb c, int scale = 1) {
    pen.text(str, x + 1, y + 1, kShadow, scale);
    pen.text(str, x, y, c, scale);
  };
  const auto slash = [&pen](int x, int y, Rgb c) {
    for (int i = 1; i >= 0; i--) {  // its shadow, then itself
      pen.rect(x + i + 2, y + i, 1, 2, i ? kShadow : c);
      pen.put(x + i + 1, y + i + 2, i ? kShadow : c);
      pen.rect(x + i, y + i + 3, 1, 2, i ? kShadow : c);
    }
  };
  const float t = now.t;
  const int step = now.step;
  char text[16];
  const bool rolling = !stage_.race() || step > 110;
  const float pace = (stage_.distance(t + 1) - stage_.distance(t)) * 130 + (rolling ? fx::wave(t * 3) * 3 : 0.0f);
  std::snprintf(text, sizeof(text), "%d", std::clamp(pen::round(pace), 0, 999));
  ink(text, 170 - Pen::text_width(text, 2), 2, kWhite, 2);
  ink("KM", 173, 7, kGold);
  slash(181, 7, kGold);
  ink("H", 185, 7, kGold);

  if (!stage_.race()) {
    ink("TIME", 3, 2, kGold);
    std::snprintf(text, sizeof(text), "%d", pen::ceil((float(Stage::kSlot) - t) * (float(kStepMs) / 1000)));
    ink(text, 21, 2, kWhite, 2);
    if (t > 34 && t < 92) {  // the name of the stage crosses its number
      const float out = t < 42 ? (42 - t) * 14 : t > 84 ? (84 - t) * 14 : 0.0f;
      const char *name = now.place->name;
      std::snprintf(text, sizeof(text), "STAGE %d", int(number_ % 9) + 1);
      ink(text, int(96 - float(Pen::text_width(text)) / 2 + out), 8, kGold);
      ink(name, int(96 - float(Pen::text_width(name, 2)) / 2 - out), 15, kWhite, 2);
    }
    return;
  }
  ink("POS", 3, 2, kGold);
  std::snprintf(text, sizeof(text), "%d", stage_.rank(t));
  ink(text, 17, 2, kWhite, 2);
  slash(26, 7, Rgb(220, 220, 230));
  std::snprintf(text, sizeof(text), "%d", stage_.other_count() + 1);
  ink(text, 30, 7, Rgb(220, 220, 230));
  if (step < Stage::kLights) {
    pen.rect(75, 8, 43, 13, Rgb(16, 16, 24));
    for (int i = 0; i < 5; i++)
      pen.disc(float(81 + i * 8), 14, 3, step > 18 + i * 14 ? Rgb(250, 40, 36) : Rgb(60, 20, 26));
  } else if (step < Stage::kLights + 30 && (step >> 2) % 3) {
    ink("GO!", 85, 8, Rgb(120, 255, 130), 2);
  }
  if (step > Stage::kFinish && step < Stage::kSlot - 16)
    ink("WINNER!", 69, 14, step >> 2 & 1 ? Rgb(255, 230, 90) : kWhite, 2);
}

void RacerEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t time = pace_.at(elapsed_ms) * 256 / kStepMs;  // in 256ths of a step
  constexpr uint32_t kLong = Stage::kSlot * 256;
  const uint32_t number = uint32_t(time / kLong);
  if (!begun_ || number != number_)
    begin_(number);
  Pen pen(canvas.data());
  const Moment now = look_(float(uint32_t(time % kLong)) / 256);
  const int top = lay_out_(now);
  back_(pen, now, top);
  ground_(pen, now, top);
  scene_(pen, now);
  ours_(pen, now);
  if (stage_.place() == Stage::ALPS && !stage_.in_tunnel(now.z + 8))
    snow_(pen, now);
  if (hud_on_)
    hud_(pen, now);
  // From one grand prix to the next, through the dark.
  const int light = stage_.race() ? int(std::min(now.t, float(Stage::kSlot - 1) - now.t) * 256 / 14) : 256;
  if (light < 256)
    for (uint8_t *q = pen.row(0), *end = q + kWidth * kHeight * 3; q < end; q++)
      *q = uint8_t(*q * std::max(0, light) >> 8);
}

void register_racer(Registry &registry) { registry.effects().add<RacerEffect>("racer"); }

}  // namespace megazillo
