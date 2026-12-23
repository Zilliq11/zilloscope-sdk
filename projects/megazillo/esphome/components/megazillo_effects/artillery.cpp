#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "artillery.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../zilloscope/types.h"
#include "artillery_art.h"
#include "artillery_draws.h"
#include "cycles.h"
#include "pen.h"
#include "tour.h"

namespace megazillo {

using namespace zilloscope;
using namespace artillery;
using Game = ArtilleryBattle;
using Weapon = Game::Weapon;
using Phase = Game::Phase;
using Kind = Game::Kind;

namespace {

constexpr Rgb kBlack(0, 0, 0);
constexpr int kFadeIn = 8, kFadeOut = 10;  // steps
constexpr int kNamed = Game::kReady;       // steps of the name of the place
constexpr int kWinner = 14;                // steps after the end, the winner's name comes
enum Place { MEADOW, CANYON, SNOW, MOON };
static_assert(sizeof(kPlaces) / sizeof(kPlaces[0]) == Game::kPlaces && MOON == Game::kMoon,
              "the colours of every place");

constexpr Inks kInks[2] = {make_inks(kRedInks.table), make_inks(kBlueInks.table)};

enum Pose { STAND, WALKS, HURT, JOY, GRAVE, KEG };
constexpr Drawing kFigures[2][6] = {
    {drawing(kSmallStand), drawing(kSmallWalk), drawing(kSmallHurt), drawing(kSmallJoy), drawing(kSmallGrave),
     drawing(kSmallBarrel)},
    {drawing(kLargeStand), drawing(kLargeWalk), drawing(kLargeHurt), drawing(kLargeJoy), drawing(kLargeGrave),
     drawing(kLargeBarrel)},
};
constexpr Drawing kPlane = drawing(kBomber);

// What the bytes of the ground say: a tone, then the same on an edge, darker, then all of them again for each blast
// that has burnt it, three at most. 0: nothing there.
constexpr int kLayers = 16, kTurfs = 6;
constexpr int kSpeck = kLayers, kUnder = kSpeck + 1, kTurf = kUnder + 1, kBlade = kTurf + kTurfs, kTones = kBlade + 1;
constexpr int kBurnt = 2 * kTones, kMostBurnt = 3;
static_assert(1 + (kMostBurnt + 1) * kBurnt <= 256, "a byte for each pixel of the ground");
constexpr float kScorch = 1.6f;  // pixels around a hole that a blast burns

constexpr int part(float k) { return int(k * 256); }  // of a colour, in 256ths
float smooth(float t) { return fx::smoothstep(std::clamp(t, 0.0f, 1.0f)); }

// A drawing at whole pixels, turned to the left or not.
void show(Pen &pen, const Drawing &body, int x, int y, const Inks &inks, bool left) {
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

// A disc over what is there, k 256ths of it.
void veil(Pen &pen, float x, float y, float r, Rgb c, int k) {
  Pen::rows_of_disc(x, y, r, [&](int row, int left, int right) { pen.veil(left, row, right - left + 1, 1, c, k); });
}
void dot(Pen &pen, float x, float y, Rgb c) { pen.put(pen::floor(x), pen::floor(y), c); }

// Letters with a dark edge, x their left; or in the middle of the display, twice as large.
void words(Pen &pen, const char *text, int x, int y, Rgb c, int scale) {
  constexpr int kAround[5][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {1, 1}};
  for (const auto &by : kAround)
    pen.text(text, x + by[0], y + by[1], kEdge, scale);
  pen.text(text, x, y, c, scale);
}
void title(Pen &pen, const char *text, int y, Rgb c) {
  words(pen, text, (Pen::kWidth - Pen::text_width(text, 2)) / 2, y, c, 2);
}

}  // namespace

ArtilleryEffect::ArtilleryEffect(const Params &params)
    : zoom_(param_bool(params, "close_up", false) ? 2 : 1),
      stay_(place_of(params, "place", {"meadow", "canyon", "snow", "moon"})), hud_(param_bool(params, "hud", true)),
      pace_(params) {}

void ArtilleryEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  begun_ = false;
  ground_.assign(size_t(kWidth * zoom_) * size_t(kHeight * zoom_), 0);
  for (int j = 0; j <= 2 * kPlanet; j++) {
    planet_[j] = 0;
    for (int i = 0; i <= 2 * kPlanet; i++) {  // a noise, a point every 5 x 4 pixels
      const int a = i / 5, b = j / 4;
      const float u = fx::smoothstep(float(i % 5) / 5), v = fx::smoothstep(float(j % 4) / 4);
      const auto row = [&](int at) {
        const float one = fx::unit(48, uint32_t(a), uint32_t(at)), other = fx::unit(48, uint32_t(a + 1), uint32_t(at));
        return one + (other - one) * u;
      };
      const float one = row(b), other = row(b + 1);
      if (one + (other - one) * v > 0.52f)
        planet_[j] |= 1u << i;
    }
  }
}

// ======================= the battles in turn =======================

// The battle of this step, as far as it has gone: one step more, or from its beginning for a mirror that joins.
void ArtilleryEffect::play_(uint64_t step) {
  const uint32_t number = uint32_t(step / Game::kSlot);
  const int at = int(step % Game::kSlot);
  if (!begun_ || number != number_ || battle_.at() > at)
    begin_(number);
  while (battle_.at() < at)
    advance_();
  look_();
  paint_shown_();
}

void ArtilleryEffect::begin_(uint32_t number) {
  begun_ = true;
  number_ = number;
  const Pick pick = battle_of(seed_, number, stay_);
  const artillery::Battle &chosen = kBattles[pick.place][pick.battle];
  place_ = pick.place;
  battle_.begin(place_, chosen.draw, chosen.shots, chosen.turns);
  mix_colors_();
  painted_ = 0;
  eye_x_ = float(kWidth * (zoom_ - 1)) / 2;
  eye_y_ = float(30 * zoom_ - kHeight / 2);
  breeze_ = drift_ = 0;
}

void ArtilleryEffect::advance_() {
  paint_rest_(battle_.at() < Game::kReady ? 1 : 64);
  battle_.step();
  for (int i = 0; i < battle_.event_count(); i++)
    if (battle_.event(i).at == battle_.at() && battle_.event(i).kind == Kind::BLAST)
      scorch_(battle_.event(i));
  breeze_ += (battle_.wind() - breeze_) * 0.04f;
  drift_ += breeze_;
  follow_();
}

// Close up, the picture goes to what flies, to what has just been hit, to the winner, to who plays; at first, it goes
// over the land.
void ArtilleryEffect::follow_() {
  if (zoom_ == 1)
    return;
  const int at = battle_.at();
  float x = 96 + 50 * fx::wave(float(at) * 2.4f), y = 30;
  const Game::Unit *unit = battle_.playing();
  const Game::Shell *shell = nullptr;
  for (int i = battle_.shell_count() - 1; i >= 0; i--)
    if (!shell || battle_.shell(i).weapon != Weapon::BOMBER || shell->weapon == Weapon::BOMBER)
      shell = &battle_.shell(i);
  const Game::Event *last = nullptr;
  for (int i = 0; i < battle_.event_count(); i++)
    if (battle_.event(i).kind != Kind::SPLASH)
      last = &battle_.event(i);
  if (shell) {
    x = shell->weapon == Weapon::BOMBER ? std::clamp(shell->x, 20.0f, float(kWidth - 20)) : shell->x;
    y = shell->y;
  } else if (last && at - last->at < 34) {
    x = last->x;
    y = last->y;
  } else if (battle_.over()) {
    for (int i = Game::kUnits - 1; i >= 0; i--)
      if (!battle_.unit(i).dead) {
        x = battle_.unit(i).x;
        y = battle_.unit(i).y - 14;  // under its name
      }
  } else if (unit) {
    x = unit->x + (battle_.phase() != Phase::AIM ? 0.0f : unit->left ? -22.0f : 22.0f);
    y = unit->y - 8;
  }
  eye_x_ += (x * float(zoom_) - float(kWidth / 2) - eye_x_) * 0.12f;
  eye_y_ += (y * float(zoom_) - float(kHeight / 2) - eye_y_) * 0.12f;
}

// The corner of the picture in this frame: a blast shakes it.
void ArtilleryEffect::look_() {
  left_ = top_ = 0;
  if (zoom_ > 1) {
    left_ = pen::round(std::clamp(eye_x_, 0.0f, float(kWidth * (zoom_ - 1))));
    top_ = pen::round(std::clamp(eye_y_, -46.0f, float(kHeight * (zoom_ - 1))));
  }
  const int at = battle_.at();
  for (int i = battle_.event_count() - 1; i >= 0; i--) {
    const Game::Event &event = battle_.event(i);
    if (event.kind != Kind::BLAST)
      continue;
    const int since = at - event.at;
    if (since < 12) {
      const float jolt = float(12 - since) * 0.02f * event.reach;
      left_ += pen::round(jolt * fx::isin(at * 90));
      top_ += pen::round(jolt * fx::isin(at * 71 + 30));
    }
    break;
  }
}

// ======================= the ground =======================

void ArtilleryEffect::mix_colors_() {
  const PlaceColors &colors = kPlaces[place_];
  Rgb tones[kTones];
  for (int i = 0; i < kLayers; i++)
    tones[i] = pen::mixed(colors.dirt[0], colors.dirt[1], float(i) / (kLayers - 1));
  tones[kSpeck] = colors.dirt[2];
  tones[kUnder] = pen::scaled(colors.dirt[0], 0.75f);
  for (int i = 0; i < kTurfs; i++)
    tones[kTurf + i] = pen::mixed(colors.turf[0], colors.turf[1], 0.5f * float(i) / (kTurfs - 1));
  tones[kBlade] = colors.turf[1];
  float light = 1;
  for (int burnt = 0; burnt <= kMostBurnt; burnt++, light *= 0.52f)
    for (int i = 0; i < kTones; i++) {
      palette_[1 + burnt * kBurnt + i] = pen::scaled(tones[i], light);
      palette_[1 + burnt * kBurnt + kTones + i] = pen::scaled(tones[i], 0.7f * light);
    }
  for (int hill = 0; hill < 2; hill++) {
    for (int i = 0; i < kRamp; i++)
      ramps_[hill][i] = pen::mixed(colors.hill[hill], colors.sky[1], float(i) / 60);
    ramps_[hill][0] = pen::mixed(colors.hill[hill], kWhite, 0.2f);
  }
}

// kStrip columns of the land as it is before any hole: earth in layers with specks in it, and on what sees the sky,
// something that grows, or snow.
void ArtilleryEffect::paint_strip_(int strip) {
  constexpr float kLayerHigh = 1 / 3.2f;  // the noise of the layers: a point every 16 x 3.2 pixels of the field
  painted_ |= uint64_t(1) << strip;
  const int z = zoom_, wide = kWidth * z, high = kHeight * z, cells = Game::kFine / z;
  const int first = strip * kStrip, across = 16 * z, a = first / across;
  float ease[kStrip], cap[kStrip];
  int deep[kStrip] = {};
  for (int i = 0; i < kStrip; i++) {
    const int x = first + i, tuft = x / (2 * z);
    ease[i] = fx::smoothstep(float(x % across) / float(across));
    const float one = fx::unit(46, uint32_t(tuft), 3), other = fx::unit(46, uint32_t(tuft + 1), 3);
    cap[i] = float(z) * (2.2f + 1.6f * (one + (other - one) * fx::smoothstep(float(x % (2 * z)) / float(2 * z))));
  }
  int layer = -1;
  float corner[2][2] = {};
  for (int y = 0; y < high; y++) {
    const float v = float(y) * kLayerHigh / float(z);
    if (const int b = int(v); b != layer) {
      layer = b;
      for (int i = 0; i < 4; i++)
        corner[i >> 1][i & 1] = fx::unit(45, uint32_t(a + (i & 1)), uint32_t(b + (i >> 1)));
    }
    const float down = fx::smoothstep(v - float(layer));
    const float left = corner[0][0] + (corner[1][0] - corner[0][0]) * down;
    const float right = corner[0][1] + (corner[1][1] - corner[0][1]) * down;
    uint8_t *q = &ground_[size_t(y * wide + first)];
    for (int i = 0; i < kStrip; i++) {
      const int column = (first + i) * cells, row = y * cells;
      if (!battle_.cell(column, row)) {
        deep[i] = 0;
        q[i] = 0;
        continue;
      }
      const float under = float(++deep[i]);
      const int grain = int(mix32(uint32_t(y * wide + first + i) + 0x9e3779b9u) & 1023);
      int tone;
      if (deep[i] <= z) {
        tone = kBlade;
      } else if (under <= cap[i]) {
        tone = kTurf + (grain * kTurfs >> 10);
      } else if (under < cap[i] + 1.2f * float(z)) {
        tone = kUnder;
      } else if (grain > 987) {
        tone = kSpeck;
      } else {
        const float light = (left + (right - left) * ease[i]) * 1.5f - 0.35f + float(grain) * (0.3f / 1023);
        tone = int(std::clamp(light, 0.0f, 1.0f) * (kLayers - 1) + 0.5f);
      }
      const bool edge = (y + 1 < high && !battle_.cell(column, row + cells)) ||
                        (first + i + 1 < wide && !battle_.cell(column + cells, row));
      q[i] = uint8_t(1 + tone + (edge ? kTones : 0));
    }
  }
}

void ArtilleryEffect::paint_shown_() {
  const int last = std::min(left_ + kWidth, kWidth * zoom_) - 1;
  for (int strip = std::max(left_, 0) / kStrip; strip <= last / kStrip; strip++)
    if (!(painted_ >> strip & 1))
      paint_strip_(strip);
}

// Some of the strips that nobody has seen yet.
void ArtilleryEffect::paint_rest_(int strips) {
  for (int strip = 0; strip < kWidth * zoom_ / kStrip && strips > 0; strip++)
    if (!(painted_ >> strip & 1)) {
      paint_strip_(strip);
      strips--;
    }
}

// The hole of a blast, dug already in the land, and what is burnt around it.
void ArtilleryEffect::scorch_(const Game::Event &blast) {
  const int z = zoom_, wide = kWidth * z, high = kHeight * z, cells = Game::kFine / z;
  const float reach = blast.reach + kScorch, edge = reach + 1, pixel = 1.0f / Game::kFine;
  const int left = std::max(0, int((blast.x - edge) * float(z)));
  const int right = std::min(wide - 1, int((blast.x + edge) * float(z)));
  const int bottom = std::min(high - 1, int((blast.y + edge) * float(z)));
  for (int y = std::max(0, int((blast.y - edge) * float(z))); y <= bottom; y++) {
    const float dy = (float(y * cells) + 0.5f) * pixel - blast.y;
    uint8_t *q = &ground_[size_t(y * wide)];
    for (int x = left; x <= right; x++) {
      if (!q[x])
        continue;
      if (!battle_.cell(x * cells, y * cells))
        q[x] = 0;
      else if (q[x] <= kMostBurnt * kBurnt &&
               Game::within(x * cells, y * cells, (float(x * cells) + 0.5f) * pixel - blast.x, dy, reach))
        q[x] = uint8_t(q[x] + kBurnt);
    }
  }
}

void ArtilleryEffect::draw_ground_(Pen &pen) const {
  const int wide = kWidth * zoom_, high = kHeight * zoom_;
  const int first = std::max(0, -left_), last = std::min(kWidth, wide - left_);
  for (int y = std::max(0, -top_); y < kHeight; y++) {
    const uint8_t *from = &ground_[size_t(std::min(y + top_, high - 1) * wide + left_ + first)];
    uint8_t *q = pen.row(y) + first * 3;
    for (int x = first; x < last; x++, q += 3)
      if (const uint8_t tone = *from++)
        Pen::write(q, palette_[tone]);
  }
}

// ======================= what is behind =======================

void ArtilleryEffect::draw_sky_(Pen &pen) const {
  const PlaceColors &colors = kPlaces[place_];
  const float far = float(left_) * 0.25f, up = float(top_) * 0.3f;  // it goes by more slowly than the land
  for (int y = 0; y < kHeight; y++)
    pen.span(0, kWidth - 1, y, pen::mixed(colors.sky[0], colors.sky[1], std::clamp((float(y) + up) / 58, 0.0f, 1.0f)));
  if (place_ == SNOW || place_ == MOON)
    for (uint32_t i = 0; i < 46; i++) {
      const uint32_t draw = hash32(i, 6);
      const float x = fx::wrapf(float(draw % 230) - far * 0.4f, 230) - 10, y = float((draw >> 9) % 50) - up * 0.4f;
      const float twinkle = fx::isin(battle_.at() * 2 + int(i) * 40);
      dot(pen, x, y, pen::scaled(kStar, 0.3f + 0.5f * twinkle * twinkle));
    }
  if (place_ == MOON) {
    const int x = pen::round(150 - far * 0.4f), y = pen::round(15 - up * 0.4f);
    Pen::rows_of_disc(float(x), float(y), float(kPlanet) - 0.4f, [&](int row, int left, int right) {
      const uint32_t lands = planet_[row - y + kPlanet];
      for (int i = left; i <= right; i++)
        pen.put(i, row, lands >> (i - x + kPlanet) & 1 ? kPlanetLand : kPlanetSea);
    });
  }
  if (place_ == CANYON) {
    pen.glow(140 - far * 0.4f, 30 - up * 0.4f, 26, kSunLight, 0.6f);
    pen.disc(140 - far * 0.4f, 30 - up * 0.4f, 8, kSun);
  }
}

void ArtilleryEffect::draw_hills_(Pen &pen) const {
  int8_t ridges[2][kWidth];
  int highest = kHeight;
  for (int hill = 0; hill < 2; hill++) {
    const float slow = hill ? 0.45f : 0.25f, foot = float(hill ? 43 : 36) - float(top_) * slow * 0.6f;
    for (int x = 0; x < kWidth; x++) {
      const float u = float(x) + float(left_) * slow;
      float high;
      if (place_ == CANYON) {  // flat tops, steep sides
        const float swell = fx::wave(u * (hill ? 3.1f : 2.0f)), side = swell + 0.3f * fx::wave(u * 7);
        high = side == 0 ? 0 : (side > 0 ? 7.0f : -7.0f) * smooth(std::fabs(swell) * 3);
      } else {
        high = (hill ? 5.0f : 7.0f) * fx::wave(u * (hill ? 2.7f : 1.9f) + 60) + 3 * fx::wave(u * 5.3f);
      }
      const int ridge = std::clamp(pen::round(foot + high), -kRamp, kHeight);
      ridges[hill][x] = int8_t(ridge);
      highest = std::min(highest, ridge);
    }
  }
  for (int y = std::max(0, highest); y < kHeight; y++) {
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3) {
      int hill = 1, under = y - ridges[1][x];
      if (under < 0) {
        hill = 0;
        under = y - ridges[0][x];
        if (under < 0)
          continue;
      }
      Pen::write(q, ramps_[hill][std::min(under, kRamp - 1)]);
    }
  }
}

void ArtilleryEffect::draw_clouds_(Pen &pen) const {
  constexpr struct {
    int x, y, r;
  } kPuffs[] = {{0, 0, 4}, {6, -2, 5}, {13, 0, 4}, {6, 1, 5}};
  if (place_ == MOON)
    return;
  const Rgb c = kPlaces[place_].cloud;
  const float at = float(battle_.at()), up = float(top_) * 0.3f;
  for (int i = 0; i < 6; i++) {
    const uint32_t draw = hash32(uint32_t(i), 44);
    const float way = (at * 0.06f + drift_ * 6) * (0.6f + float(i % 3) * 0.3f) - float(left_) * 0.35f;
    const float x = fx::wrapf(float(draw % 260) + way, 260) - 34, y = float(7 + (draw >> 10) % 16) - up;
    for (const auto &puff : kPuffs)
      veil(pen, x + float(puff.x), y + float(puff.y), float(puff.r), c, part(0.32f));
  }
  if (place_ != SNOW)
    return;
  for (int k = 0; k < 42; k++) {
    const uint32_t draw = hash32(uint32_t(k), 12);
    const float x = float(draw % uint32_t(kWidth)) + at * 0.2f + drift_ * 30 - float(left_) +
                    4 * fx::isin(battle_.at() * 2 + k * 30);
    const float y = float((draw >> 9) % uint32_t(kHeight)) + at * 0.35f - float(top_);
    dot(pen, fx::wrapf(x, kWidth), fx::wrapf(y, kHeight), kFlake);
  }
}

// The sea in front of the foot of the land.
void ArtilleryEffect::draw_sea_(Pen &pen) const {
  const PlaceColors &colors = kPlaces[place_];
  const int at = battle_.at();
  const float zoom = float(zoom_), pixel = 1 / zoom;
  Rgb tints[16];
  for (int i = 0; i < 16; i++)
    tints[i] = pen::mixed(colors.sea[0], colors.sea[1], 0.24f * float(i) / 15);
  for (int x = 0; x < kWidth; x++) {
    const float u = float(x + left_) * pixel;
    const float swell = 0.7f * fx::wave(u * 9 + float(at * 3)) + 0.5f * fx::wave(u * 5 - float(at * 2));
    const int edge = pen::round((60 + swell) * zoom) - top_;
    const int phase = pen::round(u * 14) + at * 4;
    for (int y = std::max(0, edge); y < kHeight; y++) {
      uint8_t *q = pen.at(x, y);
      if (y == edge)
        Pen::blend(q, colors.sea[1], part(0.95f));
      else
        Pen::blend(q, tints[int(fx::isin(phase + y * 30) * 7.5f + 7.5f)], part(0.86f));
    }
  }
}

// ======================= who stands there =======================

void ArtilleryEffect::draw_kegs_(Pen &pen) const {
  const Drawing &body = kFigures[zoom_ - 1][KEG];
  for (int i = 0; i < battle_.keg_count(); i++) {
    const Game::Keg &keg = battle_.keg(i);
    if (!keg.gone)
      show(pen, body, pen::round(across_(keg.x) - float(body.w) / 2), pen::round(down_(keg.y)) - body.h + zoom_ - 1,
           kInks[0], false);
  }
}

void ArtilleryEffect::draw_unit_(Pen &pen, int number) const {
  const Game::Unit &unit = battle_.unit(number);
  if (unit.sunk)
    return;
  const int at = battle_.at();
  const bool plays = &unit == battle_.playing() && !battle_.over(), won = battle_.over() && !unit.dead;
  const float x = across_(unit.x), y = down_(unit.y);
  const Pose pose = unit.dead                                    ? GRAVE
                    : unit.air || at - unit.hit < 16             ? HURT
                    : won && ((at + number * 7) >> 3 & 1)        ? JOY
                    : unit.walk && (unit.walk >> 2 & 1)          ? WALKS
                                                                 : STAND;
  const Drawing &body = kFigures[zoom_ - 1][pose];
  const int hop = won ? pen::round(float(3 * zoom_) * std::fabs(fx::isin(at * 9 + number * 40))) : 0;
  const int foot = pen::round(y);
  show(pen, body, pen::round(x - float(body.w) / 2), foot - body.h + zoom_ - 1 - hop, kInks[unit.team], unit.left);
  const Phase phase = battle_.phase();
  if (plays && (phase == Phase::AIM || (phase == Phase::FLY && battle_.since() < 12)))
    draw_weapon_(pen, unit, x, y);
  if (plays && phase == Phase::AIM && battle_.shot().weapon != Weapon::BOMBER)
    draw_aim_(pen, unit, x, y);
  if (plays && (phase == Phase::LOOK || phase == Phase::WALK || phase == Phase::THINK)) {  // an arrow over its head
    const int top = pen::round(y - float(13 * zoom_ + (hud_ ? 7 : 1)) - 2 * std::fabs(fx::isin(at * 6))) - 3;
    for (int i = 0; i < 4; i++)
      pen.rect(pen::round(x) - 3 + i, top + i, 7 - 2 * i, 1, i ? kTeams[unit.team].light : kWhite);
  }
  if (hud_ && !unit.dead && !battle_.over()) {
    char points[12];
    std::snprintf(points, sizeof(points), "%d", unit.shown);
    words(pen, points, pen::round(x - float(Pen::text_width(points)) / 2), foot - body.h - 6, kTeams[unit.team].light,
          1);
  }
}

// What it holds: a tube on its shoulder, a grenade, a radio.
void ArtilleryEffect::draw_weapon_(Pen &pen, const Game::Unit &unit, float x, float y) const {
  const int z = zoom_, side = unit.left ? -1 : 1;
  const float zoom = float(z), across = fx::wave(unit.angle + 64) * float(side), up = -fx::wave(unit.angle);
  const float px = x + across * 2 * zoom, py = y - 4.6f * zoom + up;
  if (battle_.shot().weapon == Weapon::BOMBER) {
    const int left = pen::round(px + float((unit.left ? -3 : 1) * z)), top = pen::round(py - 2 * zoom);
    pen.rect(left, top, 2 * z, 3 * z, kRadio);
    pen.rect(pen::round(px) + 2 * z * side, top - 5 * z, 1, 5 * z + 1, kAerial);
    return;
  }
  if (battle_.shot().weapon == Weapon::GRENADE) {
    if (battle_.phase() == Phase::AIM)
      draw_grenade_(pen, px + across * 3 * zoom, py + up * 3 * zoom, false);
    return;
  }
  const float flat = std::fabs(across);
  for (int i = -2 * z; i < 5 * z; i++)
    for (int j = 0; j < (z > 1 ? 4 : 2); j++) {
      const float off = float(j) - 0.5f, along = float(i);
      dot(pen, px + across * along - up * off * float(side), py + up * along + flat * off,
          j ? kTubeDark : i > 3 * z ? kMouth : kTube);
    }
}

// Where it aims, and how hard it will fire.
void ArtilleryEffect::draw_aim_(Pen &pen, const Game::Unit &unit, float x, float y) const {
  const float zoom = float(zoom_), across = fx::wave(unit.angle + 64) * (unit.left ? -1.0f : 1.0f);
  const float up = -fx::wave(unit.angle), from = y - 5 * zoom;
  const int cx = pen::floor(x + across * 17 * zoom), cy = pen::floor(from + up * 17 * zoom);
  for (const int i : {-3, -2, 2, 3}) {
    pen.put(cx + i, cy, kCross);
    pen.put(cx, cy + i, kCross);
  }
  pen.put(cx, cy, kCrossMiddle);
  const float most = 11 * zoom;
  for (int i = 0; float(i) < battle_.pull() * most; i++) {
    const float along = 6 * zoom + float(i);
    veil(pen, x + across * along, from + up * along, 0.6f + float(i) * 0.13f,
         pen::mixed(kForce[0], kForce[1], float(i) / most), part(0.85f));
  }
}

// ======================= what flies =======================

void ArtilleryEffect::draw_grenade_(Pen &pen, float x, float y, bool lit) const {
  const float zoom = float(zoom_);
  pen.disc(x, y, 1.1f * zoom, kGrenade);
  dot(pen, x - zoom * 0.4f, y - zoom * 0.5f, kGrenadeGlint);
  dot(pen, x, y - 1.4f * zoom, kGrenadeCap);
  if (lit)
    dot(pen, x + zoom * 0.4f, y - 1.6f * zoom, kFuse);
}

void ArtilleryEffect::draw_shell_(Pen &pen, const Game::Shell &shell) const {
  const float x = across_(shell.x), y = down_(shell.y), zoom = float(zoom_);
  if (shell.weapon == Weapon::BOMBER) {
    show(pen, kPlane, pen::round(x) - kPlane.w / 2, pen::round(y) - 5, kInks[shell.team], shell.vx < 0);
    return;
  }
  if (y < 2) {  // above the display
    const int middle = pen::floor(x);
    pen.put(middle, 1, kAbove);
    pen.rect(middle - 1, 2, 3, 1, kAbove);
    pen.rect(middle - 2, 3, 5, 1, kAboveFoot);
    return;
  }
  if (shell.weapon == Weapon::GRENADE) {
    draw_grenade_(pen, x, y, battle_.at() >> (shell.age > 50 ? 1 : 3) & 1);
    return;
  }
  if (shell.weapon != Weapon::BOMB)
    for (int i = 1; i < 9 && i < shell.age; i++) {
      const float behind = float(i) * 1.4f * zoom;
      veil(pen, x - shell.vx * behind, y - shell.vy * behind, (0.5f + float(i) * 0.13f) * zoom,
           i < 3 ? kTrailFire : kTrailSmoke, 128 * (9 - i) / 9);
    }
  const float speed = std::sqrt(shell.vx * shell.vx + shell.vy * shell.vy);
  const float across = speed > 0 ? shell.vx / speed : 0, down = speed > 0 ? shell.vy / speed : 1;
  const float half = (shell.weapon == Weapon::BIT ? 1.4f : 2.6f) * zoom;
  const Rgb body = shell.weapon == Weapon::CLUSTER ? kClusterShell : kShell;
  for (float i = -half; i <= half; i += 0.5f)
    for (float j = -0.6f * zoom; j <= 0.6f * zoom; j += 0.5f)
      dot(pen, x + across * i - down * j, y + down * i + across * j, i > half * 0.4f ? kTip : body);
}

void ArtilleryEffect::draw_event_(Pen &pen, const Game::Event &event) const {
  const int age = battle_.at() - event.at;
  if (event.kind == Kind::BLAST) {
    draw_blast_(pen, event, age);
    return;
  }
  const float x = across_(event.x), y = down_(event.y), zoom = float(zoom_), t = float(age);
  if (event.kind == Kind::PUFF && age < 40)
    for (uint32_t i = 0; i < 9; i++) {
      const int turn = int(hash32(i, uint32_t(event.at)) & 255);
      veil(pen, x + fx::icos(turn) * t * 0.24f * zoom, y + (fx::isin(turn) * 0.2f - 0.1f) * t * zoom,
           (3 - t * 0.05f) * zoom, kPuff, 179 * (40 - age) / 40);
    }
  if (event.kind == Kind::SPLASH && age < 30)
    for (uint32_t i = 0; i < 14; i++) {
      const uint32_t draw = hash32(i, uint32_t(event.at));
      const float side = float(draw % 100) * 0.01f - 0.5f, up = 0.7f + float((draw >> 8) % 100) / 90;
      pen.rect(pen::round(x + side * 1.4f * t * zoom), pen::round(y - (up * t - 0.05f * t * t) * zoom), zoom_, zoom_,
               kPlaces[place_].sea[1]);
    }
}

void ArtilleryEffect::draw_blast_(Pen &pen, const Game::Event &blast, int age) const {
  constexpr int kGlows = 26, kRing = 12, kDebris = 44;  // steps
  const float zoom = float(zoom_), x = across_(blast.x), y = down_(blast.y), r = blast.reach * zoom, t = float(age);
  const uint32_t at = uint32_t(blast.at);
  if (age < 4)
    pen.disc(x, y, r * (0.8f + t * 0.12f), kFlash[age >> 1]);
  if (age >= 3 && age < kGlows) {
    const float heat = 1 - float(age - 3) / (kGlows - 3);
    pen.glow(x, y, r * 1.8f, kBlastLight, 0.7f * heat);
    const Rgb smoke = kSmoke[age < 7 ? 0 : age < 13 ? 1 : age < 18 ? 2 : 3];
    const int thick = std::min(256, int(heat * 1.7f * 256));
    for (uint32_t i = 0; i < 11; i++) {
      const uint32_t draw = hash32(i, at);
      const int turn = int(draw & 255);
      const float away = r * (0.25f + float(draw % 70) * 0.01f) * (0.7f + t * 0.022f);
      veil(pen, x + fx::icos(turn) * away, y + fx::isin(turn) * away - t * 0.12f * zoom,
           r * 0.42f * (0.4f + heat * 0.8f), smoke, thick);
    }
  }
  if (age < kRing)
    pen.ring(x, y, r * (0.9f + t * 0.09f), 1.2f, kWhite, 0.7f * (1 - t / kRing));
  if (age >= kDebris)
    return;
  for (uint32_t i = 0; i < 22; i++) {
    const uint32_t draw = hash32(i, at, 5);
    const float side = float(draw % 100) * 0.01f - 0.5f, up = 0.9f + float((draw >> 8) % 100) / 80;
    pen.rect(pen::round(x + side * 2.6f * t * zoom), pen::round(y - (up * t - 0.032f * t * t) * zoom), zoom_, zoom_,
             kPlaces[place_].dirt[(draw >> 16) % 3]);
  }
}

// ======================= what is written =======================

// The points of the two teams, and the wind between them.
void ArtilleryEffect::draw_hud_(Pen &pen) const {
  constexpr int kBar = 56, kMargin = 3, kMiddle = kWidth / 2, kWindBar = 17;
  constexpr int kFull = Game::kPoints * Game::kUnits / Game::kTeams;
  for (int team = 0; team < Game::kTeams; team++) {
    int points = 0;
    for (int i = 0; i < Game::kUnits; i++)
      points += battle_.unit(i).team == team ? battle_.unit(i).shown : 0;
    const int left = team ? kWidth - kMargin - kBar : kMargin, w = (kBar * points + kFull / 2) / kFull;
    pen.rect(left - 1, 1, kBar + 2, 5, kEdge);
    const int from = team ? left + kBar - w : left;
    pen.rect(from, 2, w, 1, kTeams[team].light);
    pen.rect(from, 3, w, 2, kTeams[team].dark);
  }
  pen.rect(kMiddle - kWindBar, 1, 2 * kWindBar, 5, kEdge);
  pen.rect(kMiddle, 1, 1, 5, kWindMiddle);
  const float wind = battle_.wind() * (15 / Game::kStrongest);
  const int way = wind < 0 ? -1 : 1, strength = pen::round(std::fabs(wind));
  for (int i = 1; i <= strength; i++)  // lines that run with it
    if ((i - (battle_.at() >> 2) + 600) % 4 < 3)
      pen.rect(kMiddle + way * i, 2, 1, 3, kWind);
}

// The name of the place, then that of the winner.
void ArtilleryEffect::draw_words_(Pen &pen) const {
  const int at = battle_.at();
  if (at < kNamed) {
    const int shown = std::min(256, at < 8 ? at * 32 : (kNamed - at) * 256 / 10);
    pen.veil(0, 20, kWidth, 23, kBand, part(0.7f) * shown >> 8);
    if (shown > 128)
      title(pen, kPlaces[place_].name, 27, kTitle);
  }
  if (!battle_.over() || at <= battle_.over() + kWinner || battle_.winner() < 0)
    return;
  char winner[16];
  std::snprintf(winner, sizeof(winner), "%s WINS", kTeamNames[battle_.winner()]);
  pen.veil(0, 5, kWidth, 20, kBand, part(0.7f));
  title(pen, winner, 10, kTeams[battle_.winner()].light);
}

void ArtilleryEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  play_(pace_.at(elapsed_ms) / kStepMs);
  const int at = battle_.at();
  if (at == 0) {  // all black: the time to raise the land
    canvas.clear();
    return;
  }
  Pen pen(canvas.data());
  draw_sky_(pen);
  draw_hills_(pen);
  draw_clouds_(pen);
  draw_ground_(pen);
  draw_kegs_(pen);
  for (int i = 0; i < Game::kUnits; i++)
    draw_unit_(pen, i);
  for (int i = 0; i < battle_.shell_count(); i++)
    draw_shell_(pen, battle_.shell(i));
  for (int i = 0; i < battle_.event_count(); i++)
    draw_event_(pen, battle_.event(i));
  draw_sea_(pen);
  if (hud_ && !battle_.over() && at > kNamed)
    draw_hud_(pen);
  draw_words_(pen);
  if (at < kFadeIn)
    pen.veil(0, 0, kWidth, kHeight, kBlack, 256 - at * 256 / kFadeIn);
  else if (at > Game::kSlot - kFadeOut)
    pen.veil(0, 0, kWidth, kHeight, kBlack, (at - (Game::kSlot - kFadeOut)) * 256 / kFadeOut);
}

void register_artillery(Registry &registry) { registry.effects().add<ArtilleryEffect>("artillery"); }

}  // namespace megazillo
