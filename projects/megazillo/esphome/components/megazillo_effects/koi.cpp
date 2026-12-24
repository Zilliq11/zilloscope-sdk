#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "koi.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include "../zilloscope/types.h"
#include "cycles.h"
#include "pen.h"
#include "tour.h"

namespace megazillo {

using namespace zilloscope;
using namespace koi;
static_assert(kStepMs == zilloscope::kStepMs, "the steps of the controller");
static_assert(kSeasonCount == 4, "a season for each name of the option");

namespace {

constexpr int part(float k) { return int(k * 256); }  // of a colour, in 256ths

// The three styles: 8 carps by day, 6 larger ones by night.
constexpr School kSchools[] = {
    {8, 1.0f, 32, 104, 27, 1.0f, 18},   // cycling
    {8, 1.0f, 32, 104, 27, 1.0f, 18},   // day
    {6, 1.25f, 40, 108, 27, 0.8f, 20},  // night
};

// The next round is painted in this one, two pieces a step, away from its mist, its shower and its meal.
constexpr int kPieces = kBedPieces + Shoal::kCoatPieces, kPiecesAStep = 2;
constexpr int kPaintLasts = (kPieces + kIcePieces) / kPiecesAStep + 1;
constexpr int paint_from(Style style) { return style == Style::CYCLING ? 2000 : 780; }
static_assert(paint_from(Style::CYCLING) + kPaintLasts < kMistComes.from && 780 + kPaintLasts < kRound - 40,
              "the next round is ready before the mist, or before this one fades out");

// How hard it rains, 0 to 1.
float shower(float t) { return turned(kShower, t) * (1 - turned(kShowerEnds, t)); }

constexpr int kFadeIn = 10, kFadeOut = 12;  // steps, of a round without a mist

// Distances from the middle of a square, in 16ths of a pixel: the rings on the water.
constexpr int kWidest = 25;  // pixels
struct Distances {
  uint16_t at[kWidest + 1][kWidest + 1];
};
constexpr Distances make_distances() {
  Distances far{};
  for (int y = 0; y <= kWidest; y++) {
    int root = 0;
    for (int x = 0; x <= kWidest; x++) {
      const int square = (x * x + y * y) * 256;
      while ((root + 1) * (root + 1) <= square)
        root++;
      far.at[y][x] = uint16_t(root);
    }
  }
  return far;
}
constexpr Distances kFar = make_distances();

// A ring on the water, light where it faces the sun, and the dark one inside it. A quarter of it is worked out, the
// others are the same but for their light.
void draw_ring(Pen &pen, int x, int y, float radius, float strength) {
  constexpr int kThick = 282;            // 1.1 pixels on each side of a ring, in 256ths
  constexpr int kInside = 32;            // from the light one to the dark one, in 16ths
  constexpr int kEdge = kThick / 16 + 1;  // the same thickness, in 16ths
  constexpr int kFaint = 12;              // 256ths: less is not seen
  const int k = pen::round(strength * 256), middle = int(radius * 16);
  if (k < 6 || middle < 0)
    return;
  const int slope = int(0.28f * 256 * 16 / (radius + 1));
  const int inner = middle - kInside - kEdge, outer = middle + kEdge;
  const int reach = std::min(kWidest, (outer >> 4) + 1);
  int first = reach;  // the ring is nearer and nearer to the middle column
  for (int v = 0; v <= reach; v++) {
    const uint16_t *far = kFar.at[v];
    while (first > 0 && far[first - 1] >= inner)
      first--;
    uint8_t *const below = y + v < kHeight && y + v >= 0 ? pen.row(y + v) : nullptr;
    uint8_t *const above = v && y - v >= 0 && y - v < kHeight ? pen.row(y - v) : nullptr;
    for (int u = first; u <= reach && far[u] <= outer; u++) {
      const int off = far[u] - middle, light = 256 - std::abs(off) * 65536 / (kThick * 16);
      const int dark = 256 - std::abs(off + kInside) * 65536 / (kThick * 16);
      const int strong = light > 0 ? light * k >> 8 : dark * k >> 9;
      if (strong < kFaint)
        continue;
      const auto draw = [&](uint8_t *row, int side_u, int side_v) {
        if (!row || uint32_t(x + side_u) >= uint32_t(kWidth))
          return;
        uint8_t *q = row + (x + side_u) * 3;
        if (light > 0)
          Pen::blend(q, kRipple, strong * (part(0.7f) - ((side_u + side_v) * slope >> 4)) >> 8);
        else
          Pen::blend(q, kRippleShade, strong);
      };
      draw(below, u, v);
      draw(above, u, -v);
      if (u) {
        draw(below, -u, v);
        draw(above, -u, -v);
      }
    }
  }
}

// Direction of (x, y) on the sine table, 0 to 256: an arctangent by a polynomial, within a quarter of a step.
float turn_of(float x, float y) {
  const float ax = std::fabs(x), ay = std::fabs(y), high = std::max(ax, ay), low = std::min(ax, ay);
  if (high == 0)
    return 0;
  const float t = low / high;
  float turn = 256 * t * (0.154763f - 0.030544f * t * t);
  if (ay > ax)
    turn = 64 - turn;
  if (x < 0)
    turn = 128 - turn;
  return y < 0 ? 256 - turn : turn;
}

// The parts of a pad, in its square: a sixteenth of the square is left on each side for the points that fall on its edge.
enum PadPart : uint8_t { NOTCH, LEAF, VEIN, EDGE };

}  // namespace

// ======================= the rounds in turn =======================

KoiEffect::KoiEffect(const Params &params)
    : stay_(place_of(params, "season", {"spring", "summer", "autumn", "winter"})),
      rain_(param_bool(params, "rain", true)), hud_(param_bool(params, "hud", true)), pace_(params) {
  const std::string style = param_text(params, "style", "cycling");
  style_ = style == "day" ? Style::DAY : style == "night" ? Style::NIGHT : Style::CYCLING;
}

const School &KoiEffect::school_of(Style style) { return kSchools[int(style)]; }

void KoiEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  first_ = int(rng.below(uint32_t(kSeasonCount)));
  waves_.start();
  paint_pad_();
  shown_ = 0;
  for (Stage &stage : stages_) {
    stage.begun = false;
    stage.bed.assign(size_t(kBedBytes), 0);
  }
  iced_ = 0;
  ice_.clear();
  if (stay_ == kTour || kSeasons[stay_].ice)
    ice_.assign(size_t(kIceBytes), 0);
}

const Season &KoiEffect::season_of_(uint32_t number) const {
  return kSeasons[stay_ != kTour ? stay_ : int((number + uint32_t(first_)) % uint32_t(kSeasonCount))];
}

void KoiEffect::begin_(Stage &stage, uint32_t number) const {
  const Season &season = season_of_(number);
  const School &school = school_of(style_);
  stage.begun = true;
  stage.number = number;
  stage.season = &season;
  stage.painted = 0;
  stage.shoal.begin(school, seed_, number, style_ == Style::CYCLING, season);
  // Around the pond, out of the way of the meal
  constexpr int kSpots[kMostPads][2] = {{14, 10}, {176, 54}, {40, 60}, {180, 8}, {60, 4}, {136, 62}, {4, 44}, {108, 2}};
  Rng rng = rng_of(seed_, number, 41);
  for (int i = 0; i < season.pads; i++) {
    Pad &pad = stage.pads[i];
    pad.x = float(kSpots[i][0] + rng.range(-6, 6));
    pad.y = float(kSpots[i][1] + rng.range(-3, 3));
    pad.radius = fx::rangef(rng, 6.5f, 10.5f) * (0.6f + 0.4f * school.size);
    pad.phase = float(rng.below(256));
    pad.hue = int(rng.below(3));
    pad.lily = i < season.lilies;
  }
}

// Paints a round up to this number of pieces: its bed, the coats of its carps, then the ice if it is the first winter.
void KoiEffect::paint_(Stage &stage, int pieces) {
  const uint32_t kind = 100 + (stage.number & 1);
  const float stone = 6.5f * (0.5f + 0.5f * school_of(style_).size);
  for (; stage.painted < std::min(pieces, kPieces); stage.painted++) {
    if (stage.painted < kBedPieces)
      paint_bed(stage.bed.data(), stage.painted, *stage.season, stone, kind);
    else
      stage.shoal.paint_coat(stage.painted - kBedPieces);
  }
  if (stage.season->ice)
    for (; iced_ < std::min(pieces - kPieces, kIcePieces); iced_++)
      paint_ice(ice_.data(), iced_);
}

// This round, whole; then the next one, as far as it is at this step.
void KoiEffect::play_(uint32_t number, float t) {
  const Stage &other = stages_[shown_ ^ 1];
  if (other.begun && other.number == number)
    shown_ ^= 1;
  Stage &now = stages_[shown_];
  if (!now.begun || now.number != number)
    begin_(now, number);
  paint_(now, kPieces + kIcePieces);
  const int since = int(t) - paint_from(style_);
  if (since < 0)
    return;
  Stage &next = stages_[shown_ ^ 1];
  if (!next.begun || next.number != number + 1)
    begin_(next, number + 1);
  paint_(next, (since + 1) * kPiecesAStep);
}

void KoiEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now = pace_.at(elapsed_ms);
  const uint32_t slot = uint32_t(slot_of(style_)) * kStepMs;
  const uint32_t number = uint32_t(now / slot), t_ms = uint32_t(now % slot);
  const float t = float(t_ms) / kStepMs;  // in steps: between two of them at another speed than 1
  play_(number, t);
  Stage &stage = stages_[shown_];
  const Season &season = *stage.season;
  const Light light = light_of(style_, t);
  Pen pen(canvas.data());

  // Under the water
  waves_.at(t, light.day);
  waves_.draw_bed(pen, stage.bed.data());
  for (int i = 0; i < season.pads; i++)
    draw_pad_shade_(pen, stage.pads[i], t, light.shade);
  stage.shoal.draw(pen, t, light.shade, waves_);

  // On the water
  draw_meal_(pen, t);
  for (int i = 0; i < season.pads; i++)
    draw_pad_(pen, stage.pads[i], t, light.open);
  if (season.pieces)
    draw_pieces_(pen, t);
  if (season.ice)
    draw_snow_(pen, t_ms);
  const float rain = season.rain && rain_ ? shower(t) : 0;
  if (season.rain && rain_)
    draw_rain_(pen, t_ms);
  if (season.dragonfly && style_ == Style::DAY)
    draw_dragonfly_(pen, t);
  else if (season.dragonfly && style_ == Style::CYCLING && t > kFlyTime.from && t < kFlyTime.to)
    draw_dragonfly_(pen, t - kFlyTime.from);

  // The light of the hour, and what shines in it
  Lantern lanterns[kLanterns];
  const int count = lanterns_of(style_, seed_, number, t, lanterns);
  draw_hour(pen, tables_, light, lanterns, count, rain * 0.16f);
  draw_orbs(pen, style_, number, t);
  draw_lanterns(pen, light, lanterns, count);
  draw_fireflies(pen, style_, t);
  draw_mist(pen, tables_, light.mist, t);
  if (hud_)
    draw_name_(pen, t);
  if (style_ == Style::CYCLING)
    return;
  const float fade = std::max(1 - t / kFadeIn, (t - (kRound - kFadeOut)) / kFadeOut);
  if (fade > 0)
    pen.veil(0, 0, kWidth, kHeight, Rgb(), pen::round(fade * 256));
}

// ======================= the water lilies =======================

// Drawn once: a pad is this square, turned.
void KoiEffect::paint_pad_() {
  for (int j = 0; j < kPadSize; j++)
    for (int i = 0; i < kPadSize; i++) {
      constexpr float kMiddle = (kPadSize - 1) / 2.0f, kRadius = kPadSize * 7 / 16.0f;
      const float x = (float(i) - kMiddle) / kRadius, y = (float(j) - kMiddle) / kRadius;
      const float far = std::sqrt(x * x + y * y), turn = turn_of(x, y);
      const float vein = std::fabs(fx::wrapf(turn, 23) - 11.5f);
      pad_[j][i] = turn < 13 && far > 0.12f                               ? NOTCH
                   : far > 0.88f                                          ? EDGE
                   : far < 0.86f && vein * (far + 0.15f) < 1.5f * 1.1f ? VEIN
                                                                          : LEAF;
    }
}

KoiEffect::Afloat KoiEffect::afloat_(const Pad &pad, float t) {
  return {pad.x + 1.6f * fx::wave(t * 0.6f + pad.phase), pad.y + 1.2f * fx::wave(t * 0.5f + pad.phase * 2),
          pad.phase + 7 * fx::wave(t * 0.3f + pad.phase)};
}

void KoiEffect::draw_pad_shade_(Pen &pen, const Pad &pad, float t, const Shade &shade) const {
  const int dark = pen::round(shade.depth * 0.42f * 256);
  if (dark <= 0)
    return;
  const Afloat at = afloat_(pad, t);
  const Rgb color = under_water(kUnderShade, *stages_[shown_].season);
  Pen::rows_of_disc(at.x + shade.x, at.y + shade.y, pad.radius, [&](int y, int left, int right) {
    uint8_t *q = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, q += 3)
      Pen::blend(q, color, dark);
  });
}

void KoiEffect::draw_pad_(Pen &pen, const Pad &pad, float t, float open) const {
  const Afloat at = afloat_(pad, t);
  const Rgb leaf = kPads[pad.hue];
  const Rgb colors[] = {Rgb(), leaf, pen::mixed(leaf, kPadVein, 0.42f), pen::mixed(leaf, kPadEdge, 0.5f)};
  // From a pixel to a place of its square, in 65536ths
  const float scale = kPadSize * 7 / 16.0f / pad.radius * 65536;
  const int along = int(fx::wave(at.turn + 64) * scale), across = int(fx::wave(at.turn) * scale);
  // The light comes from the left and from above
  const float slope = 0.168f / pad.radius;
  const int fall = int(slope * 65536);
  Pen::rows_of_disc(at.x, at.y, pad.radius, [&](int y, int left, int right) {
    const float dx = float(left) - at.x, dy = float(y) - at.y;
    int u = int(dx * float(along) + dy * float(across)) + kPadSize * 32768;
    int v = int(dy * float(along) - dx * float(across)) + kPadSize * 32768;
    int light = int((0.86f - (dx + dy) * slope) * 65536);
    uint8_t *q = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, q += 3, u += along, v -= across, light -= fall) {
      const uint8_t place = pad_[v >> 16 & (kPadSize - 1)][u >> 16 & (kPadSize - 1)];
      if (place == NOTCH)
        continue;
      const Rgb c = colors[place];
      const int k = light >> 8;
      q[0] = uint8_t(c.r * k >> 8);
      q[1] = uint8_t(c.g * k >> 8);
      q[2] = uint8_t(c.b * k >> 8);
    }
  });
  if (pad.lily)
    draw_lily_(pen, at.x + pad.radius * 0.35f, at.y - pad.radius * 0.2f, pad.radius * 0.62f * (0.42f + 0.58f * open));
}

// Three rings of petals, each one a row of small discs, from the outer ring to the heart.
void KoiEffect::draw_lily_(Pen &pen, float x, float y, float size) const {
  // The same pixels as Pen::disc, for a disc of a few of them
  const auto dab = [&](float cx, float cy, float radius, Rgb c) {
    const int right = pen::floor(cx + radius), bottom = pen::floor(cy + radius);
    for (int j = pen::ceil(cy - radius); j <= bottom; j++)
      for (int i = pen::ceil(cx - radius); i <= right; i++) {
        const float dx = float(i) - cx, dy = float(j) - cy;
        if (dx * dx + dy * dy <= radius * radius)
          pen.put(i, j, c);
      }
  };
  for (const Petals &petals : kLily)
    for (int i = 0; i < petals.count; i++) {
      const float turn = float(i) * 256 / float(petals.count) + float(petals.count) * 9;
      const float along = size * petals.length * fx::wave(turn + 64), down = size * petals.length * fx::wave(turn);
      for (int k = 0; k < 5; k++) {
        const float s = float(k) * 0.24f, wide = size * 0.3f * fx::wave(128 * std::min(1.0f, s * 0.9f + 0.12f));
        dab(x + along * s, y + down * s, std::max(0.6f, wide), pen::scaled(petals.color, 0.78f + 0.26f * s));
      }
    }
  dab(x, y, size * 0.2f, kLilyHeart);
}

// ======================= on the water =======================

// The crumbs, and the rings that they make as they fall, then as they are eaten.
void KoiEffect::draw_meal_(Pen &pen, float t) const {
  constexpr int kRing = 26;  // steps
  const Stage &stage = stages_[shown_];
  const Place plate = stage.shoal.meal(t);
  if (t >= kRound)
    t -= kRound;
  if (t < float(crumb_falls(0)) || t > float(crumb_eaten(kCrumbs - 1) + kRing))
    return;
  for (int i = 0; i < kCrumbs; i++) {
    const uint32_t draw = hash32(seed_, stage.number, uint32_t(i), 7);
    const int x = int(plate.x) + int(draw % 29) - 14, y = int(plate.y) + int((draw >> 8) % 17) - 8;
    const float falls = float(crumb_falls(i)), eaten = float(crumb_eaten(i));
    if (t >= falls && t < eaten)
      pen.put(x, y, kCrumb);
    for (const float at : {falls, eaten})
      if (t >= at && t < at + kRing)
        draw_ring(pen, x, y, (t - at) * 0.36f, 0.55f * (1 - (t - at) / kRing));
  }
}

// Petals or leaves that drift, each at its own pace, and their shadows.
void KoiEffect::draw_pieces_(Pen &pen, float t) const {
  const Season &season = *stages_[shown_].season;
  for (int i = 0; i < season.pieces; i++) {
    const uint32_t draw = hash32(seed_, uint32_t(i), 61);
    const float n = float(i), pace = 0.05f + float((draw >> 20) % 9) / 130;
    const int x = pen::round(fx::wrapf(float(draw % 208) + t * pace + 3 * fx::wave(t * 0.8f + n * 40), kWidth + 16)) - 8;
    const int y = pen::round(fx::wrapf(float((draw >> 8) % 72) + 2 * fx::wave(t * 0.7f + n * 70) + t * 0.012f,
                                       kHeight + 8)) - 4;
    const Rgb ink = season.inks[(draw >> 14) % uint32_t(season.ink_count)];
    const Drawing &art = season.drawings[i & 1];
    const bool turned = draw >> 17 & 1;
    const auto each = [&](int left, int top, const auto &put) {
      for (int j = 0; j < art.h; j++)
        for (int k = 0; k < art.w; k++)
          if (const char letter = art.rows[j][turned ? art.w - 1 - k : k]; letter != '.')
            if (uint8_t *q = pen.at(left + k, top + j))
              put(q, letter);
    };
    each(x + 1, y + 2, [](uint8_t *q, char) { Pen::blend(q, kPieceShade, part(0.3f)); });
    each(x, y, [&](uint8_t *q, char letter) {
      constexpr Inks kLights = make_inks(kPieceInks);
      const Rgb k = kLights.of[uint8_t(letter)];
      Pen::write(q, Rgb(pen::byte(ink.r * k.r >> 7), pen::byte(ink.g * k.g >> 7), pen::byte(ink.b * k.b >> 7)));
    });
  }
}

// The ice of the banks, and flakes that come down, larger rings where they melt.
void KoiEffect::draw_snow_(Pen &pen, uint32_t t_ms) const {
  draw_ice(pen, ice_.data());
  const float t = float(t_ms) / kStepMs;
  for (int i = 0; i < 34; i++) {
    const uint32_t draw = hash32(uint32_t(i), 81), period = (90 + draw % 50) * kStepMs;
    const CycleAt cycle = cycle_at(t_ms, period, (draw >> 8) * kStepMs);
    const uint32_t spot = hash32(cycle.index, uint32_t(i), 82);
    const int x = int(spot % kWidth), y = int((spot >> 9) % kHeight);
    const float at = float(cycle.at) / float(period);
    if (at < 0.7f) {
      const float high = 1 - at / 0.7f;
      draw_dot(pen, float(x) + 26 * high + 4 * fx::wave(t * 3 + float(i) * 30), float(y) - 30 * high, kFlake, 1);
    } else if (at < 0.95f) {
      draw_ring(pen, x, y, (at - 0.7f) * 16, 0.35f * (1 - (at - 0.7f) * 4));
    }
  }
}

// Drops, and the two rings of each. As many as the shower was strong when they fell: a ring always ends.
void KoiEffect::draw_rain_(Pen &pen, uint32_t t_ms) const {
  const float t = float(t_ms) / kStepMs;
  if (t < kShower.from || t > kShowerEnds.to + 75)
    return;
  for (int i = 0; i < 26; i++) {
    const uint32_t draw = hash32(uint32_t(i), 91), period = 52 + draw % 23;
    const CycleAt cycle = cycle_at(t_ms, period * kStepMs, (draw >> 7) * kStepMs);
    const uint32_t spot = hash32(cycle.index, uint32_t(i), 92, stages_[shown_].number);
    const float age = float(cycle.at) / kStepMs, left = 1 - age / float(period);
    if (float((spot >> 20) % 100) >= shower(t - age) * 100)
      continue;
    const int x = int(spot % kWidth), y = int((spot >> 9) % kHeight);
    if (age < 3)
      pen.put(x, y, kDrop);
    draw_ring(pen, x, y, age * 0.3f, 0.62f * left);
    if (age > 9)
      draw_ring(pen, x, y, (age - 9) * 0.3f, 0.34f * left);
  }
}

// It crosses the pond every 14 s.
void KoiEffect::draw_dragonfly_(Pen &pen, float t) const {
  constexpr float kEvery = 420, kFlight = 260;
  const float at = fx::wrapf(t, kEvery);
  if (at > kFlight)
    return;
  const float k = at / kFlight;
  const float x = -10 + 220 * fx::smoothstep(std::min(1.0f, k * 1.1f)) + 6 * fx::wave(t * 4);
  const float y = 20 + 16 * fx::wave(k * 300 + 30) + 2 * fx::wave(t * 9);
  const int head = pen::round(x), row = pen::round(y);
  pen.veil(head, row + 5, 9, 1, kPieceShade, part(0.3f));
  for (int i = 0; i < 9; i++)
    pen.put(head - i, row, i < 2 ? kDragonflyHead : kDragonflyBody[i & 1]);
  const int clear = int(t) >> 1 & 1 ? part(0.7f) : part(0.4f);  // the wings beat
  for (const int side : {-1, 1})
    for (const bool back : {false, true})
      for (int i = 1; i < 6; i++)
        if (uint8_t *q = pen.at(pen::round(x - (back ? 3 + float(i) * 0.35f : 1 - float(i) * 0.1f)),
                                pen::round(y + float(side * i))))
          Pen::blend(q, kDragonflyWing, clear);
}

// ======================= over all =======================

void KoiEffect::draw_name_(Pen &pen, float t) const {
  const float from = style_ == Style::CYCLING ? 40 : 0, to = style_ == Style::CYCLING ? 100 : 46;
  const float shown = std::min({(t - from) / 8, (to - t) / 8, 1.0f});
  if (shown <= 0)
    return;
  pen.veil(0, 23, kWidth, 18, kTitleShade, int(part(0.6f) * shown));
  const char *name = stages_[shown_].season->name;
  int x = (kWidth - Pen::text_width(name, 2)) / 2;
  for (; *name; name++, x += 8)
    for (int i = 0; i < 15; i++)
      if (pen::letter(*name) >> (14 - i) & 1)
        pen.veil(x + i % 3 * 2, 27 + i / 3 * 2, 2, 2, kTitle, int(256 * shown));
}

void register_koi(Registry &registry) { registry.effects().add<KoiEffect>("koi"); }

}  // namespace megazillo
