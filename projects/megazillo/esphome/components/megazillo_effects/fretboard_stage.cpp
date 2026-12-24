#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "fretboard_stage.h"

#include <algorithm>
#include <cmath>

#include "../zilloscope_gfx/raster.h"
#include "cycles.h"

namespace megazillo {
namespace fretboard {

using namespace zilloscope;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kStageFloor = 49;   // the first row of the floor of a place
constexpr int kRowsAStep = 2;     // of the walls painted ahead
constexpr int kLampRow = 5;
constexpr int kNeonX = 33, kNeonY = 13;

// The sine of an angle in turns.
float wave(float turns) { return fx::wave((turns - fx::floor(turns)) * 256); }

uint32_t grain(int x, int y) { return mix32(uint32_t(x) * 374761393u + uint32_t(y) * 668265263u); }

// ======================= the tones of the walls =======================
// A byte of a wall: a tone x 4, and its grain, from a little darker to a little lighter.

enum ClubTone { BRICK = 0, MORTAR = 16, CLUB_FLOOR, CLUB_JOINT };  // 16 bricks, darker or lighter
enum ArenaTone { HALL, PANEL, ARENA_FLOOR, TRUSS };
enum FestivalTone { SKY = 0, HILL = kStageFloor, FIELD, SUN, STAR, MAST };  // a sky tone for each row

Rgb sky(int row) {
  const SkyStop *to = kSky + 1;
  while (row > to->row)
    to++;
  const SkyStop &from = to[-1];
  return pen::mixed(from.color, to->color, float(row - from.row) / float(to->row - from.row));
}

Rgb tone_color(Place place, int tone) {
  switch (place) {
    case CLUB:
      return tone < MORTAR ? pen::scaled(kBrick, 0.8f + 0.4f / 15 * float(tone))
                           : tone == MORTAR ? kMortar : tone == CLUB_FLOOR ? kClubFloor : kClubJoint;
    case ARENA:
      return tone == HALL ? kHall : tone == PANEL ? kPanel : tone == ARENA_FLOOR ? kArenaFloor : kTruss;
    default:
      return tone < HILL ? sky(tone) : tone == HILL ? kHill : tone == FIELD ? kField : tone == SUN ? kSun
                                     : tone == STAR ? kStar : kMastInks[0].color;
  }
}

int club_tone(int x, int y) {
  if (y >= kStageFloor)
    return y % 5 ? CLUB_FLOOR : CLUB_JOINT;
  const int row = y / 4, along = x + row % 2 * 4;
  return y % 4 == 3 || along % 8 == 7 ? int(MORTAR) : BRICK + int(grain(along / 8, row) >> 28);
}

int arena_tone(int x, int y) {
  const int zigzag = std::min(x % 6, 6 - x % 6);
  if (y == zigzag + 1)
    return TRUSS;
  return y >= kStageFloor ? ARENA_FLOOR : x % 48 == 0 || y == kLampRow ? PANEL : HALL;
}

int festival_tone(int x, int y) {
  constexpr int kSunX = 150, kSunY = 34, kSunRadius = 9, kSunFoot = 40;
  if (y < kStageFloor - 1)
    for (const int left : {2, 186})
      if (x >= left && x < left + 4 && kMast[y % 6][x - left] == '#')
        return MAST;
  const int dx = x - kSunX, dy = y - kSunY;
  if (y < kSunFoot && dx * dx + dy * dy <= kSunRadius * kSunRadius)
    return SUN;
  if (y >= kStageFloor)
    return FIELD;
  if (y < 33)  // above the hills
    return SKY + y;
  const float hill = 38 + 4 * wave(float(x) / 150) + 2 * wave(float(x) / 47 + 0.3f);
  return float(y) > hill ? int(HILL) : SKY + y;
}

}  // namespace

// ======================= spots of light =======================

template<int N> void Spot<N>::ring(float radius, float wide) {
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      const int dx = x - N / 2, dy = y - N / 2;
      at[y][x] = fx::channel(255 * (1 - std::fabs(std::sqrt(float(dx * dx + dy * dy)) - radius) / wide));
    }
}

template<int N> void Spot<N>::draw(Pen &pen, int cx, int cy, Rgb color, int k) const {
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++)
      if (at[y][x])
        pen.add(cx + x - N / 2, cy + y - N / 2, color, (at[y][x] + 1) * k >> 8);
}

template struct Spot<9>;
template struct Spot<21>;

// ======================= the walls =======================

void Stage::start(const Cover &cover, int rows, int place) {
  cover_ = cover;
  rows_ = rows;
  stay_ = place;
  walls_.assign(size_t(kWidth) * size_t(rows) * (place == kTour ? kPlaces : 1), 0);
  std::fill(std::begin(painted_), std::end(painted_), 0);
  colors_of_ = -1;
  neon_.ring(9, 1.3f);
}

void Stage::prepare() {
  if (stay_ != kTour)
    return;
  for (int place = 0; place < kPlaces; place++)
    if (painted_[place] < rows_)
      return paint_(place, kRowsAStep);
}

void Stage::paint_(int place, int rows) {
  uint8_t *wall = walls_.data() + (stay_ == kTour ? size_t(place) * size_t(rows_) * kWidth : 0);
  for (int &y = painted_[place]; rows > 0 && y < rows_; rows--, y++)
    paint_row_(Place(place), y, wall + y * kWidth);
}

void Stage::paint_row_(Place place, int y, uint8_t *row) const {
  for (int x = 0; x < kWidth; x++) {
    const int tone = place == CLUB ? club_tone(x, y) : place == ARENA ? arena_tone(x, y) : festival_tone(x, y);
    row[x] = uint8_t(tone * 4 + int(grain(x, y + kHeight) >> 30));
  }
  if (place != FESTIVAL)
    return;
  for (uint32_t k = 0; k < 24; k++)
    if (const uint32_t h = hash32(k, 5); int((h >> 9) % 14) == y && row[h % kWidth] < HILL * 4)
      row[h % kWidth] = STAR * 4 + 1;
}

void Stage::take_colors_(Place place) {
  const int last = place == CLUB ? int(CLUB_JOINT) : place == ARENA ? int(TRUSS) : int(MAST);
  for (int i = 0; i < 256; i++) {
    const Rgb c = pen::scaled(tone_color(place, std::min(i / 4, last)), 0.94f + 0.04f * float(i % 4));
    colors_[i] = c.r | uint32_t(c.g) << 8 | uint32_t(c.b) << 16;
  }
  colors_of_ = place;
}

// Four pixels at a time, three words: the bytes of a word go from its lowest one on, on the three machines.
void Stage::draw_wall_(Pen &pen, Place place) {
  if (painted_[place] < rows_)
    paint_(place, rows_);
  if (colors_of_ != place)
    take_colors_(place);
  const uint8_t *wall = walls_.data() + (stay_ == kTour ? size_t(place) * size_t(rows_) * kWidth : 0);
  const auto copy = [&](int y, int from, int to) {
    const uint8_t *in = wall + y * kWidth + from;
    uint8_t *out = pen.row(y) + from * 3;
    for (int x = from; x < to; x += 4, in += 4, out += 12) {
      const uint32_t a = colors_[in[0]], b = colors_[in[1]], c = colors_[in[2]], d = colors_[in[3]];
      fx::store4(out, a | b << 24);
      fx::store4(out + 4, b >> 8 | c << 16);
      fx::store4(out + 8, c >> 16 | d << 8);
    }
  };
  for (int y = 0; y < rows_; y++) {
    copy(y, 0, cover_.from[y]);
    copy(y, cover_.to[y], kWidth);
  }
}

// ======================= the lights =======================

// The bars of the arena: how loud it is, from the low notes to the high ones, if one is to believe them.
void Stage::draw_bars_(Pen &pen, const Now &now) const {
  constexpr int kBars = kWidth / 4, kFoot = 46;
  uint8_t height[kBars];
  const float bar = fx::floor(now.beat / 4), loud = 26 * (0.55f + 0.45f * now.pulse);
  for (int k = 0; k < kBars; k++)
    height[k] = !now.live ? 2 : uint8_t(pen::ceil(3 + loud * std::fabs(wave(float(k) * 0.137f + bar * 0.31f) *
                                                                       wave(float(k) * 0.041f + now.beat * 0.25f))));
  for (int up = 0; up < 30; up += 2) {
    const int y = kFoot - up;
    if (y >= rows_)
      continue;
    const Rgb color = pen::mixed(kBarLow, now.power ? kBarPower : kBarHigh, float(up) / 28);
    uint8_t *q = pen.row(y);
    for (int k = 0; k < kBars; k++, q += 12)
      if (height[k] > up && !cover_.hides(k * 4, y))
        for (int i = 0; i < 9; i += 3)
          Pen::write(q + i, color);
  }
}

void Stage::draw_neon_(Pen &pen, const Now &now) const {
  const float on = now.step % 97 > 3 ? 1.0f : 0.3f;  // it flickers
  neon_.draw(pen, kNeonX, kNeonY, kNeon, int(256 * on));
  const Rgb sign = pen::scaled(kNeonInks[0].color, on);
  constexpr Drawing kSign = drawing(kNeonSign);
  pen.letters(kSign, kNeonX - 2, kNeonY - 3, false, [&](uint8_t *q, uint8_t, int, int) { Pen::write(q, sign); });
  pen.glow(kNeonX, kNeonY, 18, kNeonHaze, 0.35f * on);
}

// Six beams that swing, wider and weaker as they go down; every other one is stronger on the beat.
void Stage::draw_beams_(Pen &pen, const PlaceArt &art, const Now &now, int floor) const {
  const int beat = pen::floor(now.beat), bar = pen::floor(now.beat / 4), bottom = std::min(floor + 4, rows_);
  float narrow[kHeight];  // the slope of a beam's side, for a peak of 1
  for (int y = kLampRow; y < bottom; y++)
    narrow[y] = 1 / (2.5f + float(y - kLampRow) * 0.13f);
  for (int k = 0; k < 6; k++) {
    const int lamp = 16 + k * 32;
    const Rgb color = now.power ? kPower : art.lamps[(k + bar + 300) % 3];
    const float lean = 0.7f * wave(now.beat / 8 + float(k) * 0.21f);
    const float force = now.live ? 0.16f + 0.34f * ((k + beat) & 1 ? now.pulse : 0.3f) : 0.1f;
    for (int y = kLampRow; y < bottom; y++) {
      const float down = float(y - kLampRow), middle = float(lamp) + down * lean, half = 1.5f + down * 0.13f;
      // The light in 65536ths, along the row in 256ths of a pixel
      const float peak = force * (1 - float(y) / 90) * 65536;
      const int most = int(peak), slope = int(peak * narrow[y]), at = pen::round(middle * 256);
      const auto shine = [&](int left, int right) {
        uint8_t *q = pen.row(y) + left * 3;
        for (int x = left, away = left * 256 - at; x <= right; x++, away += 256, q += 3)
          Pen::light(q, color, (most - (slope * std::abs(away) >> 8)) >> 8);
      };
      const int left = std::max(pen::ceil(middle - half), 0), right = std::min(pen::floor(middle + half), kWidth - 1);
      if (cover_.from[y] == cover_.to[y]) {
        shine(left, right);
      } else {
        shine(left, std::min(right, cover_.from[y] - 1));
        shine(std::max(left, int(cover_.to[y])), right);
      }
    }
    pen.rect(lamp - 2, 3, 4, 3, kLampHood);
    pen.rect(lamp - 1, kLampRow, 2, 1, color);
  }
}

void Stage::draw_back(Pen &pen, Place place, const Now &now, int floor) {
  draw_wall_(pen, place);
  if (place == ARENA)
    draw_bars_(pen, now);
  if (place == CLUB)
    draw_neon_(pen, now);
  draw_beams_(pen, kPlaceArt[place], now, floor);
}

// A jet of fire at the edge of the stage, every other beat, for as long as the power is on.
void Stage::draw_jet(Pen &pen, int x, int foot, const Now &now, int beat) const {
  constexpr int kPuffs = 26;
  const float since = (now.part + float(pen::floor(now.beat) & 1)) * float(beat), left = 1 - since / 28;
  if (left <= 0)
    return;
  const float high = 34 * (1 - since / 30) / kPuffs;
  for (int k = 0; k < kPuffs; k++) {
    const uint32_t h = hash32(uint32_t(k), uint32_t(x), uint32_t(now.step / 2));
    const float up = float(k) / kPuffs;
    pen.glow(float(x) + (float(h & 7) - 3.5f) * up * 0.8f, float(foot) - float(k) * high, 2.4f - up,
             up < 0.4f ? kJetFoot : kJetTip, 0.35f * left);
  }
}

// ======================= the band and the crowd =======================

void Stage::draw_musician(Pen &pen, const Musician &who, int x, int feet, const Now &now) const {
  const Drawing &all = who.drawing;
  const int top = feet - all.h - (now.live && now.part < 0.4f), nod = now.live && now.part < 0.5f;
  const auto paint = [&](uint8_t *q, uint8_t key, int, int) { Pen::write(q, who.inks.of[key]); };
  const Drawing head = {all.w, int16_t(who.head), all.rows};
  const Drawing body = {all.w, int16_t(all.h - who.head), all.rows + who.head};
  pen.letters(head, x + nod * who.nods, top + nod, false, paint);
  pen.letters(body, x, top + who.head, false, paint);
}

void Stage::draw_drums(Pen &pen, int x, int feet, const Now &now) const {
  const Drawing &all = kDrummer.drawing;
  const int y = feet - all.h, middle = x + 16;
  pen.letters(all, x, y, false, [&](uint8_t *q, uint8_t key, int, int) { Pen::write(q, kDrummer.inks.of[key]); });
  const float halves = now.beat * 2, half = fx::floor(halves);
  for (const int side : {-1, 1}) {  // the arms strike in turn, twice a beat
    const bool down = now.live && (int(half) & 1) == (side > 0) && halves - half < 0.5f;
    const int shoulder = side > 0 ? middle + 6 : middle - 4;
    const int hand = shoulder + side * (down ? 5 : 4), at = y + (down ? 9 : 3);
    for_line(shoulder, y + 7, hand, at + 1, [&](int px, int py) { pen.put(px, py, kDrummerArm); });
    for_line(hand, at, hand + side * (down ? 2 : -2), at + (down ? 1 : -5),
             [&](int px, int py) { pen.put(px, py, kStick); });
    if (down && side > 0)
      pen.glow(float(x + 28), float(y + 5), 6, kCrash, 0.7f);
  }
}

// What the neck leaves of a row.
void Stage::span_(Pen &pen, int left, int right, int y, Rgb color) const {
  if (y >= rows_)
    return;
  if (cover_.from[y] == cover_.to[y])
    return pen.span(left, right, y, color);
  pen.span(left, std::min(right, cover_.from[y] - 1), y, color);
  pen.span(std::max(left, int(cover_.to[y])), right, y, color);
}

// Two rows of heads, that hop on the beat, some with an arm up.
void Stage::draw_crowd(Pen &pen, int top, const Now &now, bool wild) const {
  const float lit = now.live ? 0.8f + 0.5f * now.pulse : 0.7f;
  for (int row = 0; row < 2; row++) {
    const Rgb plain = row ? kCrowdNear : kCrowdFar;
    const Rgb color = pen::scaled(plain, lit);
    const Rgb rim = pen::scaled(pen::mixed(plain, now.power ? kPower : kCrowdLight, 0.5f), lit);
    int hops[8];
    for (int i = 0; i < 8; i++)
      hops[i] = now.live ? pen::round(2 * std::fabs(wave(now.beat / 2 + float(i) / 40))) : 0;
    for (int k = -1; k * 7 < kWidth; k++) {
      const uint32_t h = hash32(uint32_t(k), uint32_t(row), 61);
      const int x = k * 7 + int(h & 3) + row * 3, y = top + row * 5 + int(h >> 3 & 1) - hops[h >> 6 & 7];
      span_(pen, x + 1, x + 2, y, rim);
      span_(pen, x, x + 3, y + 1, color);
      span_(pen, x, x + 3, y + 2, color);
      span_(pen, x + 1, x + 2, y + 3, color);
      const int foot = std::min(y + 16, rows_);
      for (int j = y + 4; j < foot; j++)
        span_(pen, x - 1, x + 4, j, color);
      if (!now.live || int(h >> 9 & 3) >= (wild ? 3 : 1))
        continue;
      for (int j = y - 1; j < y + 4; j++) {
        span_(pen, x - 1, x - 1, j, color);
        if (h >> 11 & 1)
          span_(pen, x + 5, x + 5, j, color);
      }
    }
  }
}

}  // namespace fretboard
}  // namespace megazillo
