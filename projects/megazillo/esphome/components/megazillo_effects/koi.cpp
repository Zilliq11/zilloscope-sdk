#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "koi.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include "../zilloscope/types.h"
#include "cycles.h"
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

// What is painted in advance: the bed, the coats, the ice. A piece of the bed is as much work as four of the others.
constexpr int kPieces = kBedPieces + Shoal::kCoatPieces, kBedWork = 4 * kBedPieces;
constexpr int kAllWork = kBedWork + Shoal::kCoatPieces + kIcePieces;
constexpr int pieces_for(int work) { return work < kBedWork ? work / 4 : work - kBedWork + kBedPieces; }

// The next round is painted in this one, a little at each step, away from its mist and its shower.
constexpr int kWorkAStep = 5, kPaintLasts = kAllWork / kWorkAStep + 1;
constexpr int paint_from(Style style) { return style == Style::CYCLING ? 2000 : 780; }
static_assert(paint_from(Style::CYCLING) + kPaintLasts < kMistComes.from && 780 + kPaintLasts < kRound - 40,
              "the next round is ready before the mist, or before this one fades out");

// How hard it rains, 0 to 1.
float shower(float t) { return turned(kShower, t) * (1 - turned(kShowerEnds, t)); }

constexpr int kFadeIn = 10, kFadeOut = 12;  // steps, of a round without a mist

// The first round of all is painted while nothing is seen of it: in the dark, or behind the mist of the dawn. A share of
// it at each of these steps, less at the first one, which has start() too; whole at once for a mirror that joins later.
constexpr int kFirstSteps = 3, kStartWork = 140;
constexpr int first_work(int step) {
  return step + 1 >= kFirstSteps ? kAllWork : (kAllWork + kStartWork) * (step + 1) / kFirstSteps - kStartWork;
}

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

// How strong a circle is by the distance from it, in 16ths of a pixel, on each side: 256 on it, nothing at 1.1 pixels.
constexpr int kThick = 282;             // that is, in 256ths of a pixel
constexpr int kEdge = kThick / 16;      // the last distance where there is something
struct Strengths {
  int16_t at[2 * kEdge + 1];
};
constexpr Strengths make_strengths() {
  Strengths strengths{};
  for (int off = -kEdge; off <= kEdge; off++)
    strengths.at[off + kEdge] = int16_t(256 - (off < 0 ? -off : off) * 65536 / (kThick * 16));
  return strengths;
}
constexpr Strengths kStrengths = make_strengths();
// How far from a circle it is still that strong, -1 for nowhere.
constexpr int seen_until(int strength) {
  return strength > 256 ? -1 : ((257 - strength) * (kThick * 16) - 1) / 65536;
}
static_assert(seen_until(256) == 0 && seen_until(1) == kEdge && kStrengths.at[0] > 0, "the same thickness");

// A ring on the water, light where it faces the sun, and a dark one inside it. The two sides of a row go together, from
// the middle outward: they are the same but for the light.
void draw_ring(Band &pen, int x, int y, float radius, float strength) {
  constexpr int kFaint = 12;    // 256ths: less is not seen
  constexpr int kInside = 32;   // from the light circle to the dark one, in 16ths
  const int k = pen::round(strength * 256), middle = int(radius * 16);
  if (k < kFaint || middle < 0)
    return;
  const int light_until = std::min(seen_until((kFaint * 256 + k - 1) / k), kEdge), outer = middle + light_until;
  const int reach = (outer >> 4) + 1;
  if (reach > kWidest)
    return;  // no ring is so large
  const int top = std::max(y - reach, pen.top()), bottom = std::min(y + reach + 1, pen.bottom());
  if (top >= bottom)
    return;
  // The dark one is half as strong, and it stops where the light one starts, seen or not
  const int dark_until = seen_until((kFaint * 512 + k - 1) / k);
  const int light_inner = middle - light_until, dark_outer = std::min(middle - kInside + dark_until, middle - kEdge - 1);
  const int inner = dark_until < 0 ? light_inner : middle - kInside - dark_until;
  const int16_t *const lights = kStrengths.at + kEdge - middle, *const darks = lights + kInside;
  const int slope = int(0.28f * 256 * 16 / (radius + 1));
  static_assert(kRippleShade.r == 0 && kRipple.b == 255, "left out below");
  int first = 0;
  uint8_t *line = pen.row(top) + x * 3;
  for (int v = top - y; v < bottom - y; v++, line += 3 * kWidth) {
    const uint16_t *const far = kFar.at[std::abs(v)];
    while (first > 0 && far[first - 1] >= inner)
      first--;
    while (far[first] < inner)
      first++;
    int away = first;
    for (; far[away] <= dark_outer; away++) {
      const int strong = darks[far[away]] * k >> 9, keep = 256 - strong;
      const int green = kRippleShade.g * strong, blue = kRippleShade.b * strong;
      const auto shade = [=](uint8_t *q) {  // as Pen::blend()
        q[0] = uint8_t(q[0] * keep >> 8);
        q[1] = uint8_t((q[1] * keep + green) >> 8);
        q[2] = uint8_t((q[2] * keep + blue) >> 8);
      };
      if (uint32_t(x + away) < uint32_t(kWidth))
        shade(line + away * 3);
      if (uint32_t(x - away) < uint32_t(x))  // not twice the middle
        shade(line - away * 3);
    }
    while (far[away] < light_inner)
      away++;
    int right = (away + v) * slope, left = (v - away) * slope;
    for (; far[away] <= outer; away++, right += slope, left -= slope) {
      const int strong = lights[far[away]] * k >> 8;
      const auto shine = [=](uint8_t *q, int fall) {  // the same
        const int part_of = strong * (part(0.7f) - (fall >> 4)) >> 8, keep = 256 - part_of, whole = part_of * 255;
        q[0] = uint8_t((q[0] * keep + whole - part_of * (255 - kRipple.r)) >> 8);
        q[1] = uint8_t((q[1] * keep + whole - part_of * (255 - kRipple.g)) >> 8);
        q[2] = uint8_t((q[2] * keep + whole) >> 8);
      };
      if (uint32_t(x + away) < uint32_t(kWidth))
        shine(line + away * 3, right);
      if (uint32_t(x - away) < uint32_t(x))
        shine(line - away * 3, left);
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
  if (!quick_) {
    static_assert(sizeof(Quick) < 16384 && sizeof(Swim) < 16384, "too large for the fast memory of the display");
    quick_.reset(new Quick);
    swim_.reset(new Swim);
  }
  quick_->waves.start();
  paint_pad_();
  paint_lily_();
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

// This round, whole unless it is hidden; then the next one, as far as it is at this step.
void KoiEffect::play_(uint32_t number, float t, bool hidden) {
  const Stage &other = stages_[shown_ ^ 1];
  if (other.begun && other.number == number)
    shown_ ^= 1;
  Stage &now = stages_[shown_];
  if (!now.begun || now.number != number)
    begin_(now, number);
  paint_(now, pieces_for(hidden ? first_work(int(t)) : kAllWork));
  const int since = int(t) - paint_from(style_);
  if (since < 0)
    return;
  Stage &next = stages_[shown_ ^ 1];
  if (!next.begun || next.number != number + 1)
    begin_(next, number + 1);
  paint_(next, pieces_for((since + 1) * kWorkAStep));
}

void KoiEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t time = pace_.at(elapsed_ms);
  const uint32_t slot = uint32_t(slot_of(style_)) * kStepMs;
  const uint32_t t_ms = uint32_t(time % slot);
  Moment now;
  now.number = uint32_t(time / slot);
  now.t = float(t_ms) / kStepMs;  // in steps: between two of them at another speed than 1
  now.light = light_of(style_, now.t);
  Tables &tables = quick_->tables;
  Mist mist(tables, now.light.mist, now.t);
  // The end of a round fades out, the next one fades in. The very first one waits in the dark, for its painting
  int fade = 0;
  if (style_ != Style::CYCLING) {
    const float since = now.number ? now.t : now.t - (kFirstSteps - 1);
    fade = std::min(pen::round(std::max(1 - since / kFadeIn, (now.t - (kRound - kFadeOut)) / kFadeOut) * 256), 256);
  }
  const bool hidden = mist.whole() || fade == 256;
  play_(now.number, now.t, hidden);

  const Stage &stage = stages_[shown_];
  const Season &season = *stage.season;
  now.rain = season.rain && rain_ ? shower(now.t) : 0;
  now.lantern_count = lanterns_of(style_, seed_, now.number, now.t, now.lanterns);
  const Sky sky(tables, now.light, now.lanterns, now.lantern_count, now.rain * 0.16f);
  if (!hidden) {
    quick_->waves.at(now.t, now.light.day);
    swim_->take(stage.shoal, now.t);
    for (int i = 0; i < season.pads; i++)
      now.pads[i] = afloat_(stage.pads[i], now.t);
    if (season.pieces)
      take_pieces_(now);
    if (season.ice)
      take_snow_(now, t_ms);
    if (season.rain && rain_)
      take_rain_(now, t_ms);
  }
  for (int top = 0; top < kHeight; top += kBandRows) {
    Band pen(canvas.data(), top, top + kBandRows);
    if (!hidden) {
      draw_pond_(pen, now);
      sky.draw(pen);
      draw_orbs(pen, style_, now.number, now.t);
      draw_lanterns(pen, now.light, now.lanterns, now.lantern_count);
      draw_fireflies(pen, style_, now.t);
    }
    mist.draw(pen);
    if (hud_)
      draw_name_(pen, now.t);
    if (fade > 0)
      pen.veil(0, 0, kWidth, kHeight, Rgb(), fade);
  }
}

// What the light of the hour falls on.
void KoiEffect::draw_pond_(Band &pen, const Moment &now) const {
  const Stage &stage = stages_[shown_];
  const Season &season = *stage.season;
  // Under the water
  quick_->waves.draw_bed(pen, stage.bed.data());
  draw_pad_shades_(pen, now);
  swim_->draw(pen, now.light.shade, quick_->waves);
  // On the water
  draw_meal_(pen, now.t);
  for (int i = 0; i < season.pads; i++)
    draw_pad_(pen, stage.pads[i], now.pads[i], now.light.open);
  if (season.pieces)
    draw_pieces_(pen, now);
  if (season.ice)
    draw_snow_(pen, now);
  if (season.rain && rain_)
    draw_rain_(pen, now);
  if (season.dragonfly && style_ == Style::DAY)
    draw_dragonfly_(pen, now.t);
  else if (season.dragonfly && style_ == Style::CYCLING && now.t > kFlyTime.from && now.t < kFlyTime.to)
    draw_dragonfly_(pen, now.t - kFlyTime.from);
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
      quick_->pad[j][i] = turn < 13 && far > 0.12f                               ? NOTCH
                   : far > 0.88f                                          ? EDGE
                   : far < 0.86f && vein * (far + 0.15f) < 1.5f * 1.1f ? VEIN
                                                                          : LEAF;
    }
}

KoiEffect::Afloat KoiEffect::afloat_(const Pad &pad, float t) {
  return {pad.x + 1.6f * fx::wave(t * 0.6f + pad.phase), pad.y + 1.2f * fx::wave(t * 0.5f + pad.phase * 2),
          pad.phase + 7 * fx::wave(t * 0.3f + pad.phase)};
}

void KoiEffect::draw_pad_shades_(Band &pen, const Moment &now) const {
  const Shade &shade = now.light.shade;
  const int dark = pen::round(shade.depth * 0.42f * 256);
  if (dark <= 0)
    return;
  const Stage &stage = stages_[shown_];
  const Rgb color = stage.shoal.shade();
  const auto darken = [&](int y, int left, int right) {
    uint8_t *q = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, q += 3)
      Band::blend(q, color, dark);
  };
  for (int i = 0; i < stage.season->pads; i++)
    pen.rows_of_disc(now.pads[i].x + shade.x, now.pads[i].y + shade.y, stage.pads[i].radius, darken);
}

void KoiEffect::draw_pad_(Band &pen, const Pad &pad, const Afloat &at, float open) const {
  if (!pen.near(at.y, pad.radius + 2))
    return;
  const Rgb leaf = kPads[pad.hue];
  const Rgb colors[] = {Rgb(), leaf, pen::mixed(leaf, kPadVein, 0.42f), pen::mixed(leaf, kPadEdge, 0.5f)};
  // From a pixel to a place of its square, in 65536ths
  const float scale = kPadSize * 7 / 16.0f / pad.radius * 65536;
  const int along = int(fx::wave(at.turn + 64) * scale), across = int(fx::wave(at.turn) * scale);
  // The light comes from the left and from above
  const float slope = 0.168f / pad.radius;
  const int fall = int(slope * 65536);
  const auto &parts = quick_->pad;
  pen.rows_of_disc(at.x, at.y, pad.radius, [&](int y, int left, int right) {
    const float dx = float(left) - at.x, dy = float(y) - at.y;
    int u = int(dx * float(along) + dy * float(across)) + kPadSize * 32768;
    int v = int(dy * float(along) - dx * float(across)) + kPadSize * 32768;
    int light = int((0.86f - (dx + dy) * slope) * 65536);
    uint8_t *q = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, q += 3, u += along, v -= across, light -= fall) {
      const uint8_t place = parts[v >> 16 & (kPadSize - 1)][u >> 16 & (kPadSize - 1)];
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

// What the lilies have in common, whatever their size and their hour.
void KoiEffect::paint_lily_() {
  Lily &lily = quick_->lily;
  int petal = 0;
  for (int ring = 0; ring < kLilyRings; ring++) {
    const Petals &petals = kLily[ring];
    for (int i = 0; i < petals.count; i++, petal++) {
      const float turn = float(i) * 256 / float(petals.count) + float(petals.count) * 9;
      lily.across[petal] = fx::wave(turn + 64);
      lily.down[petal] = fx::wave(turn);
    }
    for (int k = 0; k < kDabs; k++)
      lily.colors[ring][k] = pen::scaled(petals.color, 0.78f + 0.26f * (float(k) * 0.24f));
  }
  for (int k = 0; k < kDabs; k++)
    lily.wide[k] = fx::wave(128 * std::min(1.0f, float(k) * 0.24f * 0.9f + 0.12f));
}

// Three rings of petals, each one a row of small discs, from the outer ring to the heart.
void KoiEffect::draw_lily_(Band &pen, float x, float y, float size) const {
  if (!pen.near(y, size * 1.4f + 2))
    return;
  // The same pixels as Pen::disc(), for a disc of a few of them
  const float top = float(pen.top()), bottom = float(pen.bottom() - 1);
  const auto dab = [&](float cx, float cy, float radius, Rgb c) {
    if (cy + radius < top || cy - radius > bottom)
      return;
    const int first = std::max(pen::ceil(cy - radius), pen.top());
    const int last = std::min(pen::floor(cy + radius), pen.bottom() - 1);
    const int left = std::max(pen::ceil(cx - radius), 0), right = std::min(pen::floor(cx + radius), kWidth - 1);
    const float square = radius * radius;
    for (int i = left; i <= right; i++) {
      const float dx = float(i) - cx, across = dx * dx;
      uint8_t *q = pen.row(first) + i * 3;
      for (int j = first; j <= last; j++, q += 3 * kWidth) {
        const float dy = float(j) - cy;
        if (across + dy * dy <= square)
          Band::write(q, c);
      }
    }
  };
  const Lily &lily = quick_->lily;
  float radius[kDabs];
  for (int k = 0; k < kDabs; k++)
    radius[k] = std::max(0.6f, size * 0.3f * lily.wide[k]);
  int petal = 0;
  for (int ring = 0; ring < kLilyRings; ring++) {
    const float length = size * kLily[ring].length;
    for (int i = 0; i < kLily[ring].count; i++, petal++) {
      const float along = length * lily.across[petal], down = length * lily.down[petal];
      for (int k = 0; k < kDabs; k++) {
        const float s = float(k) * 0.24f;
        dab(x + along * s, y + down * s, radius[k], lily.colors[ring][k]);
      }
    }
  }
  dab(x, y, size * 0.2f, kLilyHeart);
}

// ======================= on the water =======================

// The crumbs, and the rings that they make as they fall, then as they are eaten.
void KoiEffect::draw_meal_(Band &pen, float t) const {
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
void KoiEffect::take_pieces_(Moment &now) const {
  const float t = now.t;
  now.spot_count = stages_[shown_].season->pieces;
  for (int i = 0; i < now.spot_count; i++) {
    const uint32_t draw = hash32(seed_, uint32_t(i), 61);
    const float n = float(i), pace = 0.05f + float((draw >> 20) % 9) / 130;
    now.spots[i].x = pen::round(fx::wrapf(float(draw % 208) + t * pace + 3 * fx::wave(t * 0.8f + n * 40), kWidth + 16)) - 8;
    now.spots[i].y = pen::round(fx::wrapf(float((draw >> 8) % 72) + 2 * fx::wave(t * 0.7f + n * 70) + t * 0.012f,
                                          kHeight + 8)) - 4;
  }
}

void KoiEffect::draw_pieces_(Band &pen, const Moment &now) const {
  const Season &season = *stages_[shown_].season;
  for (int i = 0; i < now.spot_count; i++) {
    const int x = int(now.spots[i].x), y = int(now.spots[i].y);
    const Drawing &art = season.drawings[i & 1];
    if (y >= pen.bottom() || y + art.h + 2 <= pen.top())
      continue;
    const uint32_t draw = hash32(seed_, uint32_t(i), 61);
    const Rgb ink = season.inks[(draw >> 14) % uint32_t(season.ink_count)];
    const bool turned = draw >> 17 & 1;
    const auto each = [&](int left, int top, const auto &put) {
      for (int j = 0; j < art.h; j++)
        for (int k = 0; k < art.w; k++)
          if (const char letter = art.rows[j][turned ? art.w - 1 - k : k]; letter != '.')
            if (uint8_t *q = pen.at(left + k, top + j))
              put(q, letter);
    };
    each(x + 1, y + 2, [](uint8_t *q, char) { Band::blend(q, kPieceShade, part(0.3f)); });
    each(x, y, [&](uint8_t *q, char letter) {
      constexpr Inks kLights = make_inks(kPieceInks);
      const Rgb k = kLights.of[uint8_t(letter)];
      Band::write(q, Rgb(pen::byte(ink.r * k.r >> 7), pen::byte(ink.g * k.g >> 7), pen::byte(ink.b * k.b >> 7)));
    });
  }
}

// The ice of the banks, and flakes that come down, larger rings where they melt.
void KoiEffect::take_snow_(Moment &now, uint32_t t_ms) const {
  constexpr int kFlakes = 34;
  static_assert(kFlakes <= kMostSpots, "a place for each flake");
  for (int i = 0; i < kFlakes; i++) {
    const uint32_t draw = hash32(uint32_t(i), 81), period = (90 + draw % 50) * kStepMs;
    const CycleAt cycle = cycle_at(t_ms, period, (draw >> 8) * kStepMs);
    const uint32_t place = hash32(cycle.index, uint32_t(i), 82);
    const float x = float(place % kWidth), y = float((place >> 9) % kHeight);
    const float at = float(cycle.at) / float(period);
    if (at >= 0.95f)
      continue;
    Spot &spot = now.spots[now.spot_count++];
    if (at < 0.7f) {
      const float high = 1 - at / 0.7f;
      spot = {x + 26 * high + 4 * fx::wave(now.t * 3 + float(i) * 30), y - 30 * high, -1, 0};
    } else {
      spot = {x, y, at - 0.7f, 0};
    }
  }
}

void KoiEffect::draw_snow_(Band &pen, const Moment &now) const {
  draw_ice(pen, ice_.data());
  for (int i = 0; i < now.spot_count; i++) {
    const Spot &spot = now.spots[i];
    if (spot.age < 0)
      draw_dot(pen, spot.x, spot.y, kFlake, 1);
    else
      draw_ring(pen, int(spot.x), int(spot.y), spot.age * 16, 0.35f * (1 - spot.age * 4));
  }
}

// Drops, and the two rings of each. As many as the shower was strong when they fell: a ring always ends.
void KoiEffect::take_rain_(Moment &now, uint32_t t_ms) const {
  constexpr int kDrops = 26;
  static_assert(kDrops <= kMostSpots, "a place for each drop");
  if (now.t < kShower.from || now.t > kShowerEnds.to + 75)
    return;
  for (int i = 0; i < kDrops; i++) {
    const uint32_t draw = hash32(uint32_t(i), 91), period = 52 + draw % 23;
    const CycleAt cycle = cycle_at(t_ms, period * kStepMs, (draw >> 7) * kStepMs);
    const uint32_t place = hash32(cycle.index, uint32_t(i), 92, now.number);
    const float age = float(cycle.at) / kStepMs;
    if (float((place >> 20) % 100) < shower(now.t - age) * 100)
      now.spots[now.spot_count++] = {float(place % kWidth), float((place >> 9) % kHeight), age, 1 - age / float(period)};
  }
}

void KoiEffect::draw_rain_(Band &pen, const Moment &now) const {
  for (int i = 0; i < now.spot_count; i++) {
    const Spot &spot = now.spots[i];
    const int x = int(spot.x), y = int(spot.y);
    if (spot.age < 3)
      pen.put(x, y, kDrop);
    draw_ring(pen, x, y, spot.age * 0.3f, 0.62f * spot.left);
    if (spot.age > 9)
      draw_ring(pen, x, y, (spot.age - 9) * 0.3f, 0.34f * spot.left);
  }
}

// It crosses the pond every 14 s.
void KoiEffect::draw_dragonfly_(Band &pen, float t) const {
  constexpr float kEvery = 420, kFlight = 260;
  const float at = fx::wrapf(t, kEvery);
  if (at > kFlight)
    return;
  const float k = at / kFlight;
  const float x = -10 + 220 * fx::smoothstep(std::min(1.0f, k * 1.1f)) + 6 * fx::wave(t * 4);
  const float y = 20 + 16 * fx::wave(k * 300 + 30) + 2 * fx::wave(t * 9);
  if (!pen.near(y, 8))
    return;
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
          Band::blend(q, kDragonflyWing, clear);
}

// ======================= over all =======================

void KoiEffect::draw_name_(Band &pen, float t) const {
  const float from = style_ == Style::CYCLING ? 40 : 0, to = style_ == Style::CYCLING ? 100 : 46;
  const float shown = std::min({(t - from) / 8, (to - t) / 8, 1.0f});
  if (shown <= 0 || pen.top() >= 41 || pen.bottom() <= 23)
    return;
  pen.veil(0, 23, kWidth, 18, kTitleShade, int(part(0.6f) * shown));
  const char *name = stages_[shown_].season->name;
  int x = (kWidth - Band::text_width(name, 2)) / 2;
  for (; *name; name++, x += 8)
    for (int i = 0; i < 15; i++)
      if (pen::letter(*name) >> (14 - i) & 1)
        pen.veil(x + i % 3 * 2, 27 + i / 3 * 2, 2, 2, kTitle, int(256 * shown));
}

void register_koi(Registry &registry) { registry.effects().add<KoiEffect>("koi"); }

}  // namespace megazillo
