#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "ducks_figure.h"

#include <algorithm>
#include <cstring>

#include "../zilloscope_fx/fx.h"

namespace megazillo {
namespace ducks {

using namespace zilloscope;
using toon::kOutline;
using toon::Tones;
using toon::Toon;

namespace {

constexpr Rgb kWhite{255, 255, 255}, kPupil{16, 10, 30}, kThroat{170, 10, 40}, kSteel{24, 24, 46}, kGlint{130, 200, 255};
constexpr Tones kOrange{{255, 130, 10}, {255, 176, 50}, {206, 80, 6}};

struct Feathers {
  Tones body;
  Rgb belly;
  Tones beak;
  Rgb cheek;
};
constexpr Rgb kBlush{255, 140, 110};
constexpr Feathers print(Tones body, Tones beak) { return {body, body.light, beak, body.dark}; }
constexpr Feathers kFeathers[kPlumages + kPrints] = {
    {{{255, 204, 20}, {255, 236, 100}, {226, 146, 6}}, {255, 238, 130}, kOrange, kBlush},
    {{{226, 232, 244}, {255, 255, 255}, {150, 168, 210}}, {255, 255, 255}, kOrange, kBlush},
    {{{164, 150, 146}, {204, 192, 184}, {112, 94, 98}}, {222, 212, 200}, kOrange, kBlush},
    {{{255, 120, 176}, {255, 176, 210}, {206, 62, 136}}, {255, 200, 224}, kOrange, kBlush},
    {{{60, 164, 250}, {140, 212, 255}, {30, 100, 206}}, {180, 228, 255}, kOrange, kBlush},
    // the prints: a duck in one ink, its beak in another
    print({{255, 224, 30}, {255, 246, 130}, {246, 160, 0}}, {{30, 200, 240}, {130, 236, 255}, {0, 130, 210}}),
    print({{255, 80, 150}, {255, 160, 200}, {206, 20, 120}}, {{255, 230, 40}, {255, 246, 150}, {240, 160, 0}}),
    print({{110, 70, 230}, {170, 140, 255}, {66, 30, 170}}, {{255, 90, 40}, {255, 160, 90}, {206, 40, 20}}),
    print({{90, 230, 110}, {180, 255, 160}, {20, 170, 100}}, {{255, 110, 170}, {255, 180, 210}, {220, 40, 120}}),
    print({{240, 244, 255}, {255, 255, 255}, {160, 190, 240}}, {{60, 90, 240}, {130, 160, 255}, {30, 50, 180}}),
    print({{255, 140, 30}, {255, 200, 100}, {220, 80, 10}}, {{250, 40, 90}, {255, 130, 150}, {180, 10, 70}}),
};
// The mallard, the only one of several colours.
constexpr Tones kGreenHead{{12, 146, 84}, {60, 206, 120}, {6, 92, 72}};
constexpr Tones kBrownChest{{150, 76, 36}, {184, 104, 54}, {108, 48, 28}};

// A hat; (0, 0) is the top of the head, that looks to the right or, front, at us.
void wear(Toon &t, int hat, bool front, int frame) {
  constexpr Tones kGold{{255, 196, 20}, {255, 236, 120}, {214, 130, 0}}, kRed{{230, 30, 40}, {255, 90, 80}, {150, 10, 40}};
  switch (hat) {
    case PARTY: {
      constexpr Rgb kStripe{80, 230, 240};
      t.group().polygon({{-4.5f, 1.5f}, {0, -11}, {4.5f, 1.5f}}, Rgb(240, 50, 150));
      t.group(0).stroke(-3, -2, 3, -3.5f, 0.9f, 0.9f, kStripe).stroke(-1.6f, -6, 1.6f, -7, 0.8f, 0.8f, kStripe);
      t.group().ellipse(0, -11.5f, 2.2f, 2.2f, Rgb(255, 240, 80));
      break;
    }
    case CROWN:
      t.group().polygon({{-5.5f, 1.5f}, {-7, -6}, {-3.4f, -2.8f}, {0, -8}, {3.4f, -2.8f}, {7, -6}, {5.5f, 1.5f}}, kGold.base);
      t.group(0).stroke(-5, 0.7f, 5, 0.7f, 0.9f, 0.9f, kGold.dark).ellipse(0, -2.6f, 1.3f, 1.3f, Rgb(255, 40, 70));
      break;
    case TOP_HAT:
      t.group()
          .polygon({{-5, 0}, {-5.6f, -10}, {5.6f, -10}, {5, 0}}, Rgb(74, 58, 110))
          .ellipse(0, 0.4f, 8.6f, 1.7f, Rgb(92, 74, 134));
      t.group(0).stroke(-4.6f, -2, 4.6f, -2, 1, 1, Rgb(250, 50, 80));
      break;
    case PIRATE:
      t.group().polygon({{-10, 1}, {-8, -4}, {-4, -5.5f}, {0, -9}, {4, -5.5f}, {8, -4}, {10, 1}, {0, -1}}, Rgb(60, 52, 84));
      t.group(0).ellipse(0, -4.6f, 1.9f, 1.7f, kWhite).stroke(-2.6f, -1.9f, 2.6f, -1.9f, 0.6f, 0.6f, kWhite);
      break;
    case CAP:
      t.group().ellipse(0, 0.5f, 6.6f, 5.4f, kRed);
      if (front)
        t.ellipse(0, 2.4f, 6.6f, 1.6f, kRed.dark);
      else
        t.stroke(4, 1.4f, 11, 2, 1.4f, 1, kRed.dark);
      t.group(0).ellipse(0, -4.8f, 1, 0.8f, kWhite);
      break;
    case PROPELLER: {
      constexpr Rgb kStem{255, 220, 40};
      constexpr float kBlade[4] = {8, 5, 1.6f, 5};
      const float w = kBlade[frame & 3];
      t.group().ellipse(0, 0.6f, 6, 4.8f, Rgb(40, 110, 240));
      t.group(0).ellipse(0, 0.4f, 2.2f, 4.6f, kStem);
      t.group().stroke(0, -4, 0, -7, 0.6f, 0.6f, kStem);
      t.group().ellipse(-w / 2 - 0.5f, -7.6f, w / 2 + 0.4f, 1.3f, Rgb(250, 50, 60));
      t.ellipse(w / 2 + 0.5f, -7.6f, w / 2 + 0.4f, 1.3f, Rgb(60, 220, 120));
      break;
    }
    case VIKING: {
      constexpr Rgb kHorn{240, 232, 206};
      t.group();
      for (const float side : {-1.0f, 1.0f})
        t.stroke(5 * side, -1.5f, 9 * side, -4, 1.9f, 1.5f, kHorn).stroke(9 * side, -4, 9.6f * side, -9, 1.5f, 0.4f, kHorn);
      t.group().ellipse(0, 0.6f, 6.6f, 5.6f, {{150, 160, 184}, {214, 224, 240}, {100, 108, 140}});
      t.group(0).stroke(-6, 0.6f, 6, 0.6f, 1, 1, kGold.base);
      break;
    }
    case SANTA:
      t.group().polygon({{-6, 0}, {-4, -8}, {-9.5f, -9}, {-1, -11.5f}, {6, 0}}, kRed.base);
      t.group().ellipse(-9.8f, -7.6f, 2.2f, 2.2f, kWhite);
      t.group().stroke(-6, 0.4f, 6, 0.4f, 1.7f, 1.7f, kWhite);
      break;
    case BOW: {
      constexpr Rgb kRibbon{255, 70, 130};
      t.group().polygon({{0, -2}, {-6.5f, -6}, {-6.5f, 2}}, kRibbon).polygon({{0, -2}, {6.5f, -6}, {6.5f, 2}}, kRibbon);
      t.group().ellipse(0, -2, 1.9f, 1.9f, Rgb(255, 150, 190));
      break;
    }
    default:
      break;
  }
}

bool sits_low(int hat) { return hat == CAP || hat == PROPELLER || hat == VIKING; }
bool is_hat(int hat) { return hat != BARE && hat != SHADES; }

// Only its tail end out of the water, its feet paddling.
void diver(Toon &t, const Pose &pose, const Feathers &f) {
  const float k = pose.frame & 1 ? 2.5f : -2.5f;
  t.group().stroke(-2, -8, -5 + k, -15, 1, 1, f.beak.base).ellipse(-6.5f + k, -16, 2.8f, 1.5f, f.beak.base);
  t.stroke(3, -8, 5 - k, -14, 1, 1, f.beak.base).ellipse(6.5f - k, -15, 2.8f, 1.5f, f.beak.base);
  t.group().ellipse(0, -2, 7.5f, 11, f.body).stroke(0, -10, 0, -17, 4, 0.8f, f.body);
}

// The eye, in the head's own place.
void side_eye(Toon &t, const Pose &pose, const Feathers &f, bool dark_head, bool large) {
  const bool huge = pose.scale > 160;
  if (pose.hat == SHADES) {
    t.group().polygon({{-0.5f, -4}, {6.8f, -4}, {6, 0.6f}, {1, 0.6f}}, kSteel).stroke(-6, -3, 0, -3.2f, 0.5f, 0.5f, kOutline);
    t.group(0).stroke(2.4f, -2.8f, 3.6f, -2.8f, 0.6f, 0.6f, kGlint);
  } else if (pose.eye == SHUT) {
    if (large)
      t.group(0).stroke(0.8f, -1.4f, 4, -1.4f, 0.65f, 0.65f, kOutline);
    else
      t.dot(2.6f, -1.4f, 3, 1, kOutline);
  } else if (large) {
    const bool wide = pose.eye == WIDE;
    const float w = wide ? 3.5f : 2.9f, x = pose.eye == UP ? 0 : pose.eye == BACK ? -1.2f : 0.8f;
    const float y = pose.eye == UP ? -1.1f : pose.eye == BACK ? 0 : 0.2f;
    t.group(huge ? 1 : dark_head ? 0 : 0.7f).ellipse(2.5f, -1.9f, w * 0.88f, w, kWhite);
    t.group(0).ellipse(2.5f + x, -1.9f + y, wide ? 1.1f : 1.45f, wide ? 1.2f : 1.75f, kPupil);
    if (huge)
      t.ellipse(2.1f + x, -2.7f + y, 0.55f, 0.6f, kWhite);
  } else {
    const bool tiny = pose.scale < 50;
    t.dot(2.6f, -1.4f, tiny ? 1 : 2, tiny ? 2 : 3, dark_head ? kWhite : kPupil);
    if (!tiny && !dark_head)
      t.dot(2.9f, -2.6f, 1, 1, kWhite);
  }
}

void side(Toon &t, const Pose &pose) {
  const Feathers &f = kFeathers[pose.plumage];
  const bool mallard = pose.plumage == MALLARD, large = pose.scale > 85;
  const Tones &body = f.body, &head = mallard ? kGreenHead : body;
  t.push(0, 0, 0, 1 + float(pose.squash) * 0.06f, 1 - float(pose.squash) * 0.07f).push(0, -7, float(pose.tilt)).push(0, 7);
  if (pose.dives) {
    diver(t, pose, f);
    return;
  }
  const float beat = pose.wing ? fx::isin(pose.wing * 32) : 0, round = pose.baby ? 7.4f : 6.9f;
  const float neck_x = pose.flies ? 14 : 6, neck_y = pose.flies ? -12 : pose.baby ? -18 : -20;
  const Rgb throat = mallard ? kBrownChest.base : body.base;
  if (pose.legs)
    for (const float x : {-2.0f, 4.0f})
      t.group().stroke(x, -1, x, 3, 1, 1, kOrange.dark).ellipse(x + 1.4f, 4.2f, 3.4f, 1.3f, kOrange);
  if (pose.wing)  // the far one
    t.group().stroke(1, -10, -4, -10 - beat * 13, 3.4f, 1.6f, body.dark);
  t.group();
  if (pose.flies) {
    t.stroke(-8, -7, -16, -8, 4, 1, body).ellipse(0, -7, 11, 6, body).stroke(6, -8, neck_x, neck_y, 4.6f, 4.2f, throat);
  } else {
    t.stroke(-7, -8, -13, -14, 4.6f, 0.9f, body).ellipse(0, -7, 11, 7.2f, body);
    if (mallard)
      t.ellipse(6, -8, 5.4f, 6, kBrownChest);
    t.stroke(5.5f, -11, neck_x, neck_y + 1, 5, 4.6f, throat);
  }
  if (pose.wing)
    t.group().stroke(0, -9, -5, -9 - beat * 14, 4.2f, 1.6f, body).stroke(-2, -9, -9, -8 - beat * 10, 3, 1.2f, body.dark);
  else
    t.group(large ? 0.9f : 0.8f).ellipse(-3, -8, 5.6f, 3.8f, f.belly).stroke(-5, -8.5f, -10, -10.5f, 2.6f, 0.8f, f.belly);

  t.push(neck_x, neck_y);
  if (mallard)
    t.group(0).stroke(-3.6f, 6.4f, 3.4f, 6.8f, 1.2f, 1.2f, kWhite);
  // The beak, behind the edge of the head.
  t.group();
  if (pose.beak)
    t.push(5, 1.6f, float(pose.beak * 13)).stroke(0, 0, 6, 0.4f, 1.5f, 1, f.beak.dark).pop();
  t.push(5, 0.8f, float(-pose.beak * 7)).stroke(0, 0, 7, -0.4f, 2.3f, 1.4f, f.beak).pop();
  if (pose.beak > 1)
    t.group(0).stroke(6, 1.5f, 9, 1.4f, 0.7f, 0.9f, kThroat);
  t.group().ellipse(0, 0, round, round * 0.95f, head);
  if (pose.hat == BARE && !mallard) {  // a tuft
    t.stroke(-1, -round, -4, -round - 3.4f, 1.2f, 0.5f, head.base);
    t.stroke(0, -round, -0.6f, -round - 4.2f, 1.2f, 0.5f, head.base);
  }
  if (large && !mallard)
    t.group(0).ellipse(1.4f, 3.1f, 1.8f, 1.2f, f.cheek);
  side_eye(t, pose, f, mallard, large);
  if (is_hat(pose.hat)) {
    const float size = pose.baby ? 0.95f : 0.88f;
    t.push(-1.2f, -round + (sits_low(pose.hat) ? -0.6f : 0.6f), -8, size, size);
    wear(t, pose.hat, false, pose.frame);
    t.pop();
  }
  switch (pose.extra) {
    case SCARF: {
      constexpr Rgb kScarf{240, 40, 60};
      t.group().stroke(-3.8f, 6.8f, 3.6f, 7.2f, 1.7f, 1.7f, kScarf);
      t.stroke(-4, 7, -10, float(5 + (pose.wing & 2)), 1.6f, 1.2f, kScarf);
      break;
    }
    case WOOL:  // left by a cloud
      t.group(0).ellipse(-2, 5, 4, 3.2f, kWhite).ellipse(3, 5.4f, 4, 3.4f, kWhite).ellipse(-3.5f, -5, 4, 3.4f, kWhite);
      t.ellipse(1, -7, 4.4f, 3.4f, kWhite).ellipse(-6, 0, 3, 3.6f, Rgb(214, 226, 246));
      break;
    case FISH:
      t.group().polygon({{15, 3.4f}, {20, 0}, {20, 7}}, Rgb(40, 130, 220));
      t.ellipse(12.6f, 3.4f, 4.6f, 2.7f, {{90, 200, 240}, {190, 240, 255}, {40, 130, 220}}).dot(10.4f, 2.8f, 1, 1, kOutline);
      break;
    default:
      break;
  }
}

void front(Toon &t, const Pose &pose) {
  const Feathers &f = kFeathers[pose.plumage];
  const bool mallard = pose.plumage == MALLARD;
  const Tones &body = f.body, &head = mallard ? kGreenHead : body;
  for (const int side : {-1, 1}) {
    const float d = float(side), lift = pose.leg == side ? 4 : 0;
    t.group().stroke(d * 3.6f, -5, d * 4.4f, -1.6f - lift, 1, 1, kOrange.dark);
    t.ellipse(d * 5.2f, -1 - lift, 3.6f, 1.5f, kOrange);
  }
  t.push(0, 0, float(pose.tilt), 1 + float(pose.squash) * 0.05f, 1 - float(pose.squash) * 0.06f);
  const auto wing = [&](float d, int angle) {
    const float x = d * 7.4f, y = -14.5f;
    t.group().stroke(x, y, x + fx::isin(angle) * 11 * d, y + fx::icos(angle) * 11, 3.2f, 1.9f, body);
  };
  // A hanging wing is behind the body, a raised one before it.
  if (pose.left_wing < 90)
    wing(-1, pose.left_wing);
  if (pose.right_wing < 90)
    wing(1, pose.right_wing);
  t.group().ellipse(0, -10.5f, 9, 8.6f, mallard ? kBrownChest : body);
  if (pose.back)
    t.group(0.9f).stroke(0, -8, 0, -12, 3, 1, body);
  else if (!mallard)
    t.group(0).ellipse(0, -9, 5.8f, 6, f.belly);
  if (pose.left_wing >= 90)
    wing(-1, pose.left_wing);
  if (pose.right_wing >= 90)
    wing(1, pose.right_wing);
  if (mallard)
    t.group().stroke(-4.6f, -17.6f, 4.6f, -17.6f, 1.4f, 1.4f, kWhite);
  const float look = float(pose.look);
  t.push(look * 0.8f, -25, float(pose.tilt) / 2).group().ellipse(0, 0, 8.6f, 7.8f, head);
  if (pose.hat == BARE && !mallard)
    t.stroke(-0.6f, -7, -2.6f, -11, 1.2f, 0.5f, head.base).stroke(0.6f, -7, 1.8f, -11.6f, 1.2f, 0.5f, head.base);
  if (!pose.back) {
    if (!mallard)
      t.group(0).ellipse(-6, 2, 1.7f, 1.2f, kBlush).ellipse(6, 2, 1.7f, 1.2f, kBlush);
    for (const float d : {-1.0f, 1.0f}) {
      if (pose.hat == SHADES) {
        t.group().polygon({{d * 0.6f, -4.4f}, {d * 7.6f, -4.4f}, {d * 6.6f, 0.4f}, {d * 1.6f, 0.4f}}, kSteel);
        t.group(0).stroke(d * 3.4f - 1, -2.8f, d * 3.4f + 0.2f, -2.8f, 0.6f, 0.6f, kGlint);
      } else if (pose.eye == SHUT) {
        t.group(0).stroke(d * 3.4f - 1.6f, -1.6f, d * 3.4f + 1.6f, -1.6f, 0.65f, 0.65f, kOutline);
      } else {
        t.group(0).ellipse(d * 3.5f, -1.9f, 2.6f, 3.1f, kWhite).ellipse(d * 3.2f + look, -1.6f, 1.35f, 1.8f, kPupil);
      }
    }
    t.group();
    if (pose.beak) {
      const float open = float(pose.beak);
      t.ellipse(0, 3.4f + open, 3.6f, 1.6f + open * 0.6f, kThroat).ellipse(0, 4.6f + open * 1.3f, 3.2f, 1.3f, kOrange.dark);
    }
    t.ellipse(look * 0.6f, 2.6f, 4.8f, 1.9f, kOrange);
  }
  if (is_hat(pose.hat)) {
    t.push(0, sits_low(pose.hat) ? -8.6f : -7.2f);
    wear(t, pose.hat, true, pose.frame);
    t.pop();
  }
}

}  // namespace

const Paper kPapers[kPrints] = {{{255, 60, 130}, {255, 130, 180}}, {{20, 190, 230}, {110, 226, 250}},
                                {{255, 200, 0}, {255, 236, 110}},  {{120, 60, 220}, {170, 120, 250}},
                                {{250, 100, 30}, {255, 166, 90}},  {{30, 200, 130}, {130, 240, 180}}};

bool Pose::operator==(const Pose &other) const {
  static_assert(sizeof(Pose) % sizeof(int16_t) == 0, "Pose: whole numbers of 16 bits only");
  return std::memcmp(this, &other, sizeof(Pose)) == 0;
}

void Flock::start(int count, int scale, int more) {
  // A duck turned any way, with a hat and a fish, fits in 58 x 58 pixels at 100; its outline does not grow.
  const int side = 58 * scale / 100 + 4, room = side * side;
  ducks_.assign(size_t(count), Duck{});
  cells_.assign(size_t(count) * size_t(room) + size_t(more), 0);
  for (int i = 0; i < count; i++) {
    ducks_[size_t(i)].picture.cells = &cells_[size_t(i) * size_t(room)];
    ducks_[size_t(i)].picture.room = room;
  }
  kept_ = size_t(count) * size_t(room);
  whole_ = true;
}

const toon::Picture &Flock::pose(int index, const Pose &wanted) {
  Duck &duck = ducks_[size_t(index)];
  Pose pose = wanted;
  if (pose.hat != PROPELLER && !pose.dives)
    pose.frame = 0;  // nothing else moves by itself
  if (duck.drawn && duck.pose == pose)
    return duck.picture;
  duck.pose = pose;
  duck.drawn = true;
  toon_.start(float(pose.scale) / 100);
  if (pose.front)
    front(toon_, pose);
  else
    side(toon_, pose);
  toon_.bake(duck.picture);
  whole_ = whole_ && duck.picture.whole && !toon_.overflowed();
  return duck.picture;
}

toon::Picture Flock::keep() {
  toon::Picture picture;
  if (kept_ < cells_.size()) {
    picture.cells = &cells_[kept_];
    picture.room = int32_t(cells_.size() - kept_);
  }
  toon_.bake(picture);
  whole_ = whole_ && picture.whole && !toon_.overflowed();
  kept_ += size_t(picture.w) * size_t(picture.h);
  return picture;
}

}  // namespace ducks
}  // namespace megazillo
