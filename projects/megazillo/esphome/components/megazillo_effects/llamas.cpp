#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "llamas.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "cycles.h"

namespace megazillo {

using namespace zilloscope;
using namespace llamas;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;

// A place whose x goes to the right, or its mirror image.
inline float side_of(bool right, float x) { return right ? x : float(kWidth - 1) - x; }

void mix(Pen &pen, float x, float y, Rgb c, float k) {
  if (k > 0)
    pen.mix(fx::round_js(x), fx::round_js(y), c, std::min(256, int(k * 256)));
}

void shadow(Pen &pen, float x, float y, float wide, float k) {
  const int reach = pen::ceil(wide);
  const float ix = 1 / wide;
  for (int j = -2; j <= 2; j++)
    for (int i = -reach; i <= reach; i++) {
      const float d = float(i) * ix * float(i) * ix + float(j * j) * (1 / 4.84f);
      if (d < 1)
        mix(pen, x + float(i), y + float(j), Rgb(12, 44, 18), k * (1 - d * 0.5f));
    }
}

const Coat *coat_of(uint32_t seed, uint32_t who, float rare) {
  if (unit(seed, who, 901) < rare)
    return &kCoatList[kPlainCoats + int(hash32(seed, who, 902) % kRareCoats)];
  return &kCoatList[hash32(seed, who, 902) % kPlainCoats];
}

// ---- the run: straight across the front ----

// In the llama's own units (26 = its length), from the middle of the display.
constexpr float kHalf = 135, kWay = 2 * kHalf, kPace = 0.108f, kNear = 0.92f, kFront = 60;
// The fall: when, how long and how far it slides, when it gets up, when it goes (ms after the fall).
constexpr float kFallAt = 88 / kPace, kSlideMs = 1350, kSlide = 74, kUpAt = 1900, kFallMs = 3300;

struct Runner {
  float x, way;
  float dive;   // 0 to 1
  float since;  // ms since it fell
  bool fallen, gone;
};
Runner runner_at(bool falls, float t) {
  Runner r{0, t * kPace, 0, 0, false, false};
  if (falls && t > kFallAt) {
    r.since = t - kFallAt;
    const float rest = 1 - clamp01(r.since / kSlideMs), again = r.since - kFallMs;
    r.way = kFallAt * kPace + (1 - rest * rest) * kSlide;
    if (again > 0)
      r.way += again * kPace * fx::ease(again / 600);
    r.dive = fx::ease(r.since / 240) * (1 - fx::ease((r.since - kUpAt) / 550));
    r.fallen = again < 0;
  }
  r.x = 96 + (r.way - kHalf) * kNear;
  r.gone = r.way > kWay;
  return r;
}

// The smoke of the slide: puffs born under the nose, which grow, rise and fade; one in three is in front of the llama.
void smoke(Pen &pen, uint32_t seed, bool right, float since, bool front) {
  for (uint32_t i = front ? 0 : 1; i < 30; i += front ? 3 : (i % 3 == 1 ? 1 : 2)) {
    const float born = float(130 + i * 42), age = since - born, life = 800 + unit(seed, i, 121) * 700;
    if (age < 0 || age > life)
      continue;
    const float q = age / life, fast = 1 - born / 1500;
    const float x = side_of(right, runner_at(true, kFallAt + born).x + 4 + unit(seed, i, 122) * 12 - q * 5);
    const float y = kFront - 1 - (2 + unit(seed, i, 123) * 9) * q - q * 3;
    const float r = 1.6f + (2.6f + unit(seed, i, 124) * 3.2f) * fx::sqrt(q) * (0.6f + fast * 0.6f);
    const float k = 0.72f * (1 - q) * (0.55f + fast * 0.45f), inverse = 1 / (r * r);
    const int reach = pen::floor(r);
    for (int b = -reach; b <= reach; b++)
      for (int a = -reach; a <= reach; a++) {
        const float d = float(a * a + b * b) * inverse;
        if (d < 1)
          mix(pen, x + float(a), y + float(b), a + b < 0 ? Rgb(240, 238, 226) : Rgb(196, 192, 176), k * (1 - d * 0.5f));
      }
  }
}

// ---- the close-up ----

// ms: the head turns to us, the ears go back, the jet (or the gum) begins, how long the jet lasts and takes to the glass,
// the llama leaves, the wiper passes.
constexpr float kTurn = 3600, kWarn = 6000, kShot = 7200, kJet = 1250, kFly = 170, kLeave = 11300, kWipe = 13400, kWipeMs = 1500;
constexpr float kPop = kWarn + 3000;  // the bubble bursts
constexpr Rgb kBlue{58, 146, 240}, kPale{176, 226, 255}, kDeep{24, 78, 178}, kFoam{236, 249, 255}, kGumDrop{255, 130, 184};

// Where the jet meets the glass, along it (q from 0 to 1): it sweeps from one side to the other.
Point aim(float way, float q) {
  return {96 + way * lerp(-14, 58, fx::ease(q)), 30 - sine(q * kPi) * 9, 0};
}

// Even, but for a soft start and a soft end.
float steady(float t) {
  constexpr float r = 0.14f, v = 1 / (1 - r);
  t = clamp01(t);
  return t < r ? v * t * t / (2 * r) : t > 1 - r ? 1 - v * (1 - t) * (1 - t) / (2 * r) : v * (t - r / 2);
}

// How much it warns: ears back, cheeks full; how much its mouth is open; the radius of its bubble.
float warned(float t, bool spits) { return fx::ease((t - kWarn) / 700) * (1 - fx::ease((t - kShot) / (spits ? kJet : 160))); }
float mouth_of(float t) { return fx::ease((t - kShot + 60) / 90) * (1 - fx::ease((t - kShot - kJet) / 160)); }
float gum_of(float t) {
  const float g = (t - kWarn - 700) / 2300;
  return g > 0 && g < 1 ? 2 + fx::ease(g) * 14 + sine(t / 70) * 0.5f : 0;
}

constexpr uint64_t kStep = 33;  // ms
constexpr int kStride = kWidth + 2;  // of the water

}  // namespace

LlamasEffect::LlamasEffect(const Params &params) : pace_(params) {
  const std::string style = param_text(params, "style", "pixel");
  style_ = style == "wool" ? Style::WOOL : style == "weaving" ? Style::WEAVING : Style::PIXEL;
}

int32_t LlamasEffect::length_of(Visit visit) {
  switch (visit) {
    case Visit::RUN: return int32_t(kWay / kPace);
    case Visit::FALL: return int32_t((kWay - kSlide) / kPace + kFallMs + 700);
    default: return int32_t(kWipe + kWipeMs);
  }
}

LlamasEffect::Event LlamasEffect::event_of(uint32_t seed, uint64_t now) {
  const CycleAt slot = cycle_at(now, kSlot, 0);
  const float kind = unit(seed, slot.index, 62);
  Event e;
  e.visit = kind < 0.32f ? Visit::RUN : kind < 0.62f ? Visit::FALL : kind < 0.88f ? Visit::SPIT : Visit::BUBBLE;
  e.slot = slot.index;
  e.start = 2000 + int32_t(hash32(seed, slot.index, 61) % 14000);
  e.t = int32_t(slot.at) - e.start;
  e.coat = coat_of(seed, slot.index + 100, 0.4f);
  e.right = unit(seed, slot.index, 63) < 0.5f;
  return e;
}

void LlamasEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  for (int i = 0; i < kHerd; i++)
    coats_[i] = coat_of(seed_, uint32_t(i), i == kMother ? 0 : 0.08f);
  coats_[kBaby] = coats_[kMother];
  scenery_.start(seed_, style_);
  painter_.start();
  constexpr int kGrazer = Sprite::room(56, 48), kRunner = Sprite::room(72, 60);
  pixels_.assign(size_t(kHerd * kGrazer + kRunner + Sprite::room(kHeadWide, kHeadHigh)), 0);
  uint8_t *pixels = pixels_.data();
  for (Sprite &sprite : herd_) {
    sprite.start(56, 48, pixels);
    pixels += kGrazer;
  }
  runner_.start(72, 60, pixels);
  head_.start(kHeadWide, kHeadHigh, pixels + kRunner);
  herd_at_ = head_at_ = kNever;
  for (Drawn &drawn : drawn_)
    drawn = {};
  for (int i = 0; i < 256; i++)
    fall_off_[i] = 256 / ((float(i) + 0.3f) * (float(i) + 0.3f));
  water_.assign(size_t(kWidth + 2) * (kHeight + 2), 0);
}

// ---- the herd ----

LlamasEffect::Grazer LlamasEffect::grazer_at(uint32_t seed, int who, uint64_t now) {
  static constexpr struct {
    float y, s, home;
  } kLanes[] = {{31, 0.4f, 54}, {35, 0.46f, 130}, {39, 0.54f, 16}, {44, 0.62f, 92}, {48, 0.7f, 168}};
  constexpr float kTurnMs = 600;
  const uint32_t key = uint32_t(who == kBaby ? kMother : who);
  const auto &lane = kLanes[key];
  // Its cycle: it turns, walks to its next place, grazes, and often looks up before the end.
  const uint32_t period = 7000 + hash32(seed, key, 111) % 4000;
  const uint64_t t = now + hash32(seed, key, 112) % period + period;
  const uint32_t k = uint32_t(t / period);
  const float at = float(uint32_t(t % period)), length = float(period);
  const float home = lane.home + unit(seed, key, 101) * 16;
  const auto place = [&](uint32_t n) { return home + (unit(seed, key, n, 113) - 0.5f) * 26; };
  const float a = place(k), b = place(k + 1), walk = std::max(1.0f, std::fabs(b - a) * 170);
  const bool was = a < place(k - 1), is = b < a;
  const auto x_at = [&](float ms) { return lerp(a, b, clamp01((ms - kTurnMs) / walk)); };

  Grazer g{};
  const float go = at - kTurnMs;
  g.x = x_at(at), g.y = lane.y, g.s = lane.s;
  g.was = was, g.is = is, g.at = at;
  g.heading = lerp(was ? kPi : 0, is ? kPi : 0, fx::ease(at / kTurnMs));
  g.graze = go < walk ? 0.2f * fx::ease(at / 400) : 0.2f + 0.8f * fx::ease((go - walk) / 700);
  if (unit(seed, uint32_t(who), k, 114) < 0.6f)
    g.graze *= 1 - fx::ease((at - length * 0.62f) / 500);
  g.graze *= 1 - fx::ease((at - length + 500) / 500);
  g.stride = go > 0 && go < walk ? 0.7f : 0;
  g.gait = go / 900;
  g.run = -1;
  if (who != kBaby)
    return g;

  // The baby stands behind its mother. When she turns round it gallops around her, in front and behind, and half a lap
  // more, which brings it behind her again.
  constexpr float kWait = 250, kStrides = 5;  // strides a lap
  const bool turned = was != is;
  const float from = was ? 0 : kPi, mother_y = lane.y + 1, u = at - kWait;
  const auto laps = [&](float ms) { return turned ? steady((ms - kWait) / kLapsMs) * (kLaps + 0.5f) : 0; };
  const auto around = [&](float ms) {
    const float turn = from + laps(ms) * 2 * kPi;
    return Point{x_at(ms) + cosine(turn) * kLapWide, mother_y + sine(turn) * kLapHigh, 0};
  };
  const Point p = around(at);
  g.x = p.x, g.y = p.y;
  g.s = 0.38f * (1 + (p.y - mother_y) * 0.016f);
  if (!turned || u <= 0 || u >= kLapsMs) {
    g.heading = (u <= 0 ? was : is) ? kPi : 0;
    if (turned)
      g.graze *= fx::ease((u - kLapsMs) / 500);
    return g;
  }
  const Point before = around(at - 20), after = around(at + 20);
  const float along = fx::angle_of(after.x - before.x, (before.y - after.y) * (kLapWide / kLapHigh)) / fx::kUnits;
  // It leaves from the way it was looking, and ends looking the way its mother does.
  const bool late = u > kLapsMs / 2;
  const float rest = (late ? is : was) ? kPi : 0;
  const float w = late ? 1 - fx::ease((u - kLapsMs + 450) / 450) : fx::ease(u / 450);
  g.heading = rest + (fx::wrapf(along - rest + kPi, 2 * kPi) - kPi) * w;
  g.graze = 0.12f * w;
  g.stride = 0;
  g.run = fx::wrapf(laps(at) * kStrides, 1);
  return g;
}

LlamasEffect::Watch LlamasEffect::watch_(const Event &e) {
  const float t = float(e.t);
  if (e.t < 0)
    return {0, false, 0, 0};
  if (e.visit == Visit::RUN || e.visit == Visit::FALL) {
    const bool falls = e.visit == Visit::FALL;
    const float end = float(length_of(e.visit)) - 500;
    return {fx::ease((t - 250) / 450) * (1 - fx::ease((t - end) / 700)), false, side_of(e.right, runner_at(falls, t).x), kFront};
  }
  return {fx::ease((t - kShot + 100) / 300) * (1 - fx::ease((t - kShot - 2600) / 700)), true, 0, 0};
}

void LlamasEffect::shape_(int who, uint64_t now) {
  const Grazer g = grazer_at(seed_, who, now);
  const Watch watch = watch_(event_of(seed_, now));
  Pose pose;
  pose.graze = g.graze * (1 - watch.amount);
  if (watch.amount > 0) {
    const float x = watch.us ? 0 : watch.x - g.x, z = watch.us ? 40 : (watch.y - g.y) * 1.8f;
    const float c = cosine(g.heading), s = sine(g.heading);
    const float turn = fx::angle_of(x * c - z * s, x * s + z * c) / fx::kUnits;
    pose.look = std::clamp(turn, -2.2f, 2.2f) * watch.amount * (g.run < 0 ? 1 : 0.3f);
  }
  pose.stride = g.stride;
  pose.gait = g.stride > 0 ? g.gait : 0;  // the phase of legs that do not move changes nothing
  pose.run = g.run;
  pose.pitch = g.run < 0 ? 0 : sine(g.run * 2 * kPi) * 0.14f;
  pose.chew = pose.graze > 0.8f && now / 260 % 2 ? 1 : 0;
  pose.ear = (now / 200 + uint64_t(who) * 7) % 23 == 0 ? 0.6f : 0;
  const float s = g.s * (style_ == Style::WEAVING ? 1.1f : 1);
  Drawn &drawn = drawn_[who];
  if (drawn.s == s && drawn.heading == g.heading && drawn.pose == pose)
    return;
  drawn = {pose, s, g.heading};
  body(model_, *coats_[who], pose);
  painter_.draw(herd_[who], model_, *coats_[who], style_, s, g.heading);
}

// ---- the visitors ----

void LlamasEffect::run_(Pen &pen, const Event &e) {
  const bool falls = e.visit == Visit::FALL, paper = e.coat->kind == Kind::PAPER;
  const float t = float(e.t);
  const Runner r = runner_at(falls, t);
  if (r.gone)
    return;
  const uint32_t seed = hash32(seed_, e.slot, 70);
  const float strides = r.way / 47, whole = fx::floor(strides), q = strides - whole;
  const bool leaps = int(whole) % 3 == 2;  // one stride in three is a leap
  const float lift = r.fallen ? 0 : 4 * q * (1 - q) * (leaps ? 7.5f : 2.6f);
  // The dust of its feet, the grass torn up by the slide, the sweets of the paper llama.
  const int last = e.t / 90;
  for (int i = std::max(0, last - 9); i <= last; i++) {
    const float born = float(i * 90), age = t - born;
    const Runner o = runner_at(falls, born);
    if (o.fallen && o.since > kSlideMs * 0.8f)
      continue;
    const bool thrown = paper || o.fallen;
    for (uint32_t j = 0; j < (thrown ? 3u : 2u); j++) {
      const float up = unit(seed, uint32_t(i), j, 72), aside = unit(seed, uint32_t(i), j, 73) - 0.5f;
      const float drift = unit(seed, uint32_t(i), j, 71) - (o.fallen ? 0.2f : 0.5f);
      const float x = side_of(e.right, o.x + (o.fallen ? 12 : 0) + aside * 11 + drift * 0.03f * age);
      const float y = thrown ? std::min(kFront, kFront - ((o.fallen ? 1 : 11) + (0.02f + up * 0.03f) * age - 0.00009f * age * age))
                             : kFront - up * age * 0.008f;
      const Rgb sweet = kFringes[(uint32_t(i) + j) % 5];
      mix(pen, x, y, paper ? sweet : o.fallen ? Rgb(104, 168, 52) : Rgb(206, 214, 150), (1 - age / 900) * (thrown ? 1 : 0.45f));
      if (paper)
        mix(pen, x + 1, y, pen::scaled(sweet, 0.8f), 1 - age / 900);
    }
  }
  const float x = side_of(e.right, r.x);
  shadow(pen, x + (e.right ? 4 : -4) * r.dive, kFront, 12, 0.5f - lift * 0.02f);
  if (r.since > 0)
    smoke(pen, seed, e.right, r.since, false);
  Pose pose;
  float bump = 0;
  if (r.fallen) {
    if (r.dive < 0.02f && r.since > kUpAt)  // up again, it shakes itself
      pose.look = sine(r.since / 38) * 0.55f * clamp01((kFallMs - r.since) / 600);
    bump = r.dive * std::fabs(sine(r.since / 70)) * clamp01(1 - r.since / kSlideMs) * 1.2f;
    pose.pitch = r.dive * -0.7f;
    pose.graze = 0.6f * r.dive;
    pose.ear = 0.3f + r.dive * 0.5f;
  } else {
    pose.run = q;
    pose.pitch = sine(q * 2 * kPi) * (leaps ? 0.2f : 0.11f);
    pose.graze = 0.2f + sine(q * 2 * kPi) * 0.05f;
    pose.ear = 0.75f;
  }
  pose.dive = r.dive;
  pose.kick = r.since / 85;
  body(model_, *e.coat, pose);
  painter_.draw(runner_, model_, *e.coat, style_, kNear, e.right ? 0 : kPi);
  runner_.stamp(pen, x, kFront - (12.8f + lift + bump) * kNear);
  if (r.since > 0)
    smoke(pen, seed, e.right, r.since, true);
}

LlamasEffect::Face LlamasEffect::face_(uint32_t seed, const Event &e) {
  const float t = float(e.t), way = e.right ? 1 : -1;
  // It walks in from the side, turns its head, turns it back and goes on.
  const float rest = 1 - clamp01(t / 1700), gone = clamp01((t - kLeave - 500) / 1600), leaves = gone * fx::sqrt(gone);
  const float turned = fx::ease((t - kTurn) / 1100) * (1 - fx::ease((t - kLeave) / 700));
  Face face;
  face.heading = lerp(e.right ? 0 : -kPi, -kPi / 2, turned * 0.93f);
  face.x = 96 - way * (8 + float(hash32(seed, e.slot, 81) % 22) + rest * rest * 130 - leaves * 150);
  face.y = 36 + sine(t / 620) * 0.7f + (t < 1700 || t > kLeave + 500 ? std::fabs(sine(t / 190)) * 2.2f : 0);
  face.kick = 0;  // of the whole head, by the jet
  if (e.visit == Visit::SPIT) {
    const float mouth = mouth_of(t);
    face.kick = mouth * 3 - warned(t, true) * (1 - mouth) * 3 + mouth * sine(t / 24) * 0.4f;
  }
  face.mouth_x = face.x + 25 * cosine(face.heading);
  face.mouth_y = face.y + face.kick + 14;
  return face;
}

void LlamasEffect::shape_head_(const Event &e) {
  const float t = float(e.t);
  const bool spits = e.visit == Visit::SPIT, popped = !spits && t > kPop;
  Mood mood;
  const float warns = warned(t, spits);
  mood.jaw = t / 900;
  mood.chewing = clamp01((t - 500) / 300) * (1 - clamp01((t - kWarn) / 250)) + clamp01((t - kShot - kJet - 700) / 400);
  mood.back = mood.puff = warns;
  if (warns > 0.3f)
    mood.open = 0.42f;
  else if (e.t % 2700 > 1800 && e.t % 2700 < 1970)
    mood.open = 0.05f;
  if (spits) {
    mood.mouth = mouth_of(t);
    if (t > kShot + kJet + 300 && t < kLeave)
      mood.open = 0.38f;  // proud of it
  } else {
    const float g = (t - kWarn - 700) / 2300;
    mood.puff *= 1 - clamp01(g * 4);
    mood.back = warns * 0.8f * (1 - clamp01(g * 3));
    if (g > 0 && g < 1) {
      mood.gum = gum_of(t);
      mood.open = 0.7f + g * 0.4f;
    } else if (g >= 1 && g < 1.5f) {
      mood.open = 1.15f;
    }
    if (mood.gum > 0 || (popped && t < kPop + 1000))
      mood.chewing = 0;
    mood.stuck = popped;
  }
  const float heading = face_(seed_, e).heading;
  head(model_, *e.coat, heading, mood);
  painter_.draw(head_, model_, *e.coat, style_, 1.04f, heading, true, 34);
}

// `wet`: the event at the time the water was worked out.
void LlamasEffect::close_up_(Pen &pen, const Event &e, const Event &wet) {
  const float t = float(e.t);
  const bool spits = e.visit == Visit::SPIT;
  const Face face = face_(seed_, e);
  if (t < kLeave + 2100) {
    head_.stamp(pen, face.x, face.y + face.kick);
    const float gum = spits ? 0 : gum_of(t);
    if (gum > 4)
      for (int i = 0; i < 3; i++)
        mix(pen, face.mouth_x - gum * 0.4f + float(i & 1), face.mouth_y - gum * 0.45f + float(i >> 1), Rgb(255, 235, 245), 0.9f);
    if (!spits && t > kPop && t < kPop + 400)
      for (uint32_t i = 0; i < 22; i++) {
        const float turn = float(i) * 0.72f, age = t - kPop, r = 14 + age * 0.05f * (0.6f + unit(seed_, i, 83));
        mix(pen, face.mouth_x + cosine(turn) * r, face.mouth_y + sine(turn) * r, kGumDrop, 1 - age / 400);
      }
  }
  if (!spits)
    return;
  if (float(wet.t) > kShot + kFly)
    glass_(pen, t - kWipe);
  if (t > kShot && t < kShot + kJet + kFly)
    jet_(pen, e, face.mouth_x, face.mouth_y, t - kShot);
}

// The jet, u ms after it began: thin at the mouth, wide at the glass. What left the mouth goes where it was aimed then.
void LlamasEffect::jet_(Pen &pen, const Event &e, float mouth_x, float mouth_y, float u) const {
  constexpr int kPoints = 64;
  const float way = e.right ? 1 : -1;
  const int flicker = int(u / 40);
  for (int i = 0; i <= kPoints; i++) {
    const float q = float(i) / kPoints, left = u - q * kFly;
    if (left < 0 || left > kJet)
      continue;
    const Point to = aim(way, left / kJet);
    const float near = q * q * 0.55f + q * 0.45f, burst = clamp01((q - 0.72f) / 0.28f);
    const float x = lerp(mouth_x, to.x, near), y = lerp(mouth_y, to.y, near) - sine(q * kPi) * 5;
    const float r = (1.3f + q * q * 5.6f) * (1 + 0.22f * sine(left / 21)), inverse = 1 / (r * r);
    const int reach = pen::floor(r), wave = int(left / 9), middle_x = fx::round_js(x), middle_y = fx::round_js(y);
    for (int b = -reach; b <= reach; b++)
      for (int a = -reach; a <= reach; a++) {
        const float d = float(a * a + b * b) * inverse;
        if (d > 1)
          continue;
        const int px = middle_x + a, py = middle_y + b;
        // Near the glass it breaks up: torn edges, foam, no outline.
        if (burst > 0 && unit_xy(px + flicker * 7, py) < d * burst * 1.25f)
          continue;
        Rgb c = kBlue;
        if (burst > 0.2f && unit_xy(px, py + flicker * 5) < burst * 0.6f)
          c = kFoam;
        else if (d > 0.68f && burst < 0.3f)
          c = kDeep;
        else if (float(a + b) < -r * 0.5f || unit_xy(wave, (a - b + 64) * 5 / 8) > 0.66f)
          c = kPale;
        pen.mix(px, py, c, 230);
      }
    if (i % 5 == 0) {  // a drop that leaves it
      const uint32_t drop = uint32_t(left / 14);
      const float aside = (unit(seed_, drop, 84) - 0.5f) * 2, over = unit(seed_, drop, 85) - 0.5f;
      mix(pen, x + aside * r * 2.4f, y + over * r * 4, kPale, 0.9f);
    }
  }
  const float q = (u - kFly) / kJet;
  if (q <= 0 || q >= 1)
    return;
  const Point to = aim(way, q);
  for (uint32_t i = 0; i < 60; i++) {  // the crown, where it meets the glass
    const float at = u / 170 + float(i) / 60, born = fx::floor(at), age = at - born;
    const float turn = unit(seed_, i, uint32_t(born), 86) * 2 * kPi, away = 3 + age * (12 + unit(seed_, i, uint32_t(born), 87) * 14);
    const float x = to.x + cosine(turn) * away * 1.2f, y = to.y + sine(turn) * away * 0.9f + age * age * 5;
    mix(pen, x, y, age < 0.5f ? kFoam : kPale, 1 - age * 0.6f);
    if (i % 3 == 0)
      mix(pen, x + 1, y, kBlue, 0.8f);
  }
}

// What stays on the glass: blobs along the sweep, drops around them, runs that go down.
void LlamasEffect::shape_water_(const Event &e) {
  const uint32_t seed = hash32(seed_, e.slot, 90);
  const float way = e.right ? 1 : -1, age = float(e.t) - kShot - kFly;
  std::fill(water_.begin(), water_.end(), uint16_t(0));
  int first_x = kWidth, last_x = 0;
  // Adds (r^2 / distance^2)^2, as far as it counts, around a pixel, or along a column down to the row `low`.
  const auto wet = [&](float at_x, float at_y, float at_low, float r) {
    const int x = fx::round_js(at_x), y = fx::round_js(at_y), low = std::max(y, fx::round_js(at_low));
    const int reach = std::min(11, pen::ceil(2 * r)), farthest = std::min(255, reach * reach);
    const int x0 = std::max(-1, x - reach), x1 = std::min(kWidth, x + reach);
    const int y0 = std::max(-1, y - reach), y1 = std::min(kHeight, low + reach);
    const float square = r * r * r * r;
    first_x = std::min(first_x, x0), last_x = std::max(last_x, x1);
    for (int j = y0; j <= y1; j++) {
      const int dy = j - std::clamp(j, y, low);
      uint16_t *cell = &water_[size_t((j + 1) * kStride + x0 + 1)];
      for (int i = x0; i <= x1; i++, cell++) {
        const int away = (i - x) * (i - x) + dy * dy;
        if (away <= farthest && *cell < 256)
          *cell = uint16_t(std::min(256, *cell + int(square * fall_off_[away])));
      }
    }
  };
  for (uint32_t i = 0; i < 44; i++) {
    const uint32_t ring = i / 15;  // along the sweep, then around it, then farther
    const float q = float(i % 15) / 14, since = age - q * kJet;
    if (since < 0)
      continue;
    const Point to = aim(way, q);
    const float turn = unit(seed, i, 91) * 2 * kPi, grown = fx::ease(since / 140), size = unit(seed, i, 93);
    const float away = ring == 0 ? 2 : 7 + unit(seed, i, 92) * (ring == 1 ? 6 : 17);
    const float r = ring == 0 ? 5.2f : ring == 1 ? 2.2f + size * 1.6f : 1 + size * 1.1f;
    const float x = to.x + cosine(turn) * away * 1.25f * grown, y = to.y + sine(turn) * away * 0.85f * grown;
    wet(x, y, y, r * (0.5f + 0.5f * grown));
  }
  for (uint32_t i = 0; i < 9; i++) {
    const float q = (float(i) + 0.5f) / 9, since = age - q * kJet - 150 - unit(seed, i, 95) * 1300;
    if (since <= 0)
      continue;
    const Point to = aim(way, q);
    const float x = to.x + (unit(seed, i, 94) - 0.5f) * 5, y = to.y + 3, r = 0.9f + unit(seed, i, 97) * 0.7f;
    const float low = y + std::min(9 + unit(seed, i, 98) * 24, since * (0.007f + unit(seed, i, 96) * 0.012f));
    wet(x, y, std::max(y, low - 2), r * 0.75f);
    wet(x, std::max(y, low - 2), low, r + 0.9f);  // the drop at its end
  }
  wet_from_ = first_x, wet_to_ = last_x;
}

// The water on the glass, then the wiper.
void LlamasEffect::glass_(Pen &pen, float wipe) const {
  if (wipe > kWipeMs)
    return;
  constexpr float kPivotX = 96, kPivotY = 82;  // of the wiper, under the display
  const float wiper = lerp(-1.75f, 1.75f, fx::ease(wipe / kWipeMs)), c = cosine(wiper), s = sine(wiper);
  // Wiped: what is before the blade, a half plane through its pivot.
  for (int y = 0; y < kHeight; y++) {
    const int from = std::max(0, wet_from_), to = std::min(kWidth - 1, wet_to_);
    const uint16_t *cell = &water_[size_t((y + 1) * kStride + from + 1)];
    for (int x = from; x <= to; x++, cell++) {
      if (*cell < 256 || (wipe >= 0 && (float(x) - kPivotX) * c - (kPivotY - float(y)) * s < 0))
        continue;
      const bool rim = cell[-kStride - 1] < 256, under = cell[kStride + 1] < 256;
      pen.mix(x, y, rim ? Rgb(226, 246, 255) : under ? kDeep : kBlue, rim || under ? 218 : 128);
    }
  }
  if (wipe < 0)
    return;
  for (float r = 12; r < 130; r += 0.5f) {
    const int x = fx::round_js(kPivotX + s * r), y = fx::round_js(kPivotY - c * r);
    pen.put(x, y, Rgb(22, 22, 28));
    pen.mix(x + 1, y, Rgb(92, 96, 108), 205);
  }
}

void LlamasEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  // The time of this step, that of the last odd one and that of the last even one.
  const uint64_t step = elapsed_ms / kStep;
  const uint64_t now = pace_.at(elapsed_ms), odd = pace_.at((step - (step > 0 && step % 2 == 0)) * kStep);
  const uint64_t even = pace_.at((step - step % 2) * kStep);
  const Event event = event_of(seed_, now), wet = event_of(seed_, odd), seen = event_of(seed_, even);
  if (herd_at_ != odd) {
    herd_at_ = odd;
    for (int i = 0; i < kHerd; i++)
      if (i != kBaby)
        shape_(i, odd);
    if (wet.visit == Visit::SPIT && float(wet.t) > kShot + kFly && float(wet.t) < kWipe + kWipeMs)
      shape_water_(wet);
  }
  shape_(kBaby, now);
  const bool runs = event.visit == Visit::RUN || event.visit == Visit::FALL;
  const bool comes = event.t >= 0 && event.t < length_of(event.visit);
  if (comes && !runs && head_at_ != even) {
    head_at_ = even;
    if (float(event.t) < kLeave + 2100)
      shape_head_(seen);
  }

  Pen pen(canvas.data());
  scenery_.behind(pen, now);
  // The herd, from the farthest to the nearest; who runs is in front of them all.
  Grazer herd[kHerd];
  int order[kHerd];
  for (int i = 0; i < kHerd; i++) {
    herd[i] = grazer_at(seed_, i, now);
    int j = i;
    for (; j > 0 && herd[order[j - 1]].y > herd[i].y; j--)
      order[j] = order[j - 1];
    order[j] = i;
  }
  for (const int who : order) {
    const Grazer &g = herd[who];
    const float s = g.s * (style_ == Style::WEAVING ? 1.1f : 1), lift = g.run < 0 ? 0 : 16 * g.run * (1 - g.run);
    shadow(pen, g.x, g.y + 0.5f, (5 + 6 * std::fabs(cosine(g.heading))) * s, 0.42f);
    herd_[who].stamp(pen, g.x, g.y - (12.5f + lift) * s);
  }
  if (comes && runs)
    run_(pen, event);
  scenery_.in_front(pen, now);
  if (comes && !runs)
    close_up_(pen, event, wet);
}

void register_llamas(Registry &registry) { registry.effects().add<LlamasEffect>("llamas"); }

}  // namespace megazillo
