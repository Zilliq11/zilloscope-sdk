#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "orrery_journey.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "pen.h"
#include "tour.h"

namespace megazillo {
namespace orrery {

using namespace zilloscope;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr float kMiddleX = 96, kMiddleY = 32;
constexpr float kFlat = 0.3f;           // the orbits, seen from the side
constexpr float kLeft = 52, kRight = 140;  // where a body is looked at
// The steps of a stop: the zoom comes, the body is looked at, the zoom goes back
constexpr float kZoomFrom = 70, kZoomFor = 100, kBackFrom = 405, kBackFor = 95;
constexpr float kMarksFrom = 14, kMarksTo = 95, kTitleFrom = 165, kFiguresOut = 412, kOutFor = 14;
constexpr int kLetterWide = 4, kTitleWide = 88;
constexpr Rgb kFigures(214, 224, 240), kShade(2, 3, 10);

// How fast the planets go: their clock, from the step of a stop. Whole steps until the zoom is halfway, then slow.
constexpr float kSlowFrom = 115, kSlowTo = 455, kSlow = 52.0f / 340;  // 115 + 52 + 45: 212 steps in a stop
float clock_at(float at) {
  return std::min(at, kSlowFrom) + std::clamp(at - kSlowFrom, 0.0f, kSlowTo - kSlowFrom) * kSlow +
         std::max(at - kSlowTo, 0.0f);
}

// base to the power k, 0 to 1, by square roots: no logarithm, the same floats everywhere.
float power(float base, float k) {
  float result = 1;
  for (int i = 0; i < 20 && k > 0; i++) {
    base = std::sqrt(base);
    k *= 2;
    if (k >= 1) {
      result *= base;
      k -= 1;
    }
  }
  return result;
}

// Distances between two others, by their square, with a pixel more on both sides: what a rounding may change is seen.
struct Window {
  float least, most;
  bool has(float square) const { return square >= least && square <= most; }
  // Whether it has some of those of an orbit: from 0.287 of its half axis on (kTipPart, kFlatPart).
  bool meets(float axis_square) const { return least <= axis_square && most >= axis_square * 0.08f; }
};
Window window_of(float least, float most) {
  least = std::max(least - 1, 0.0f), most += 1;
  return {least * least, most > 0 ? most * most : -1.0f};
}

}  // namespace

float Journey::way(float at) {
  return at < kZoomFrom   ? 0
         : at < kBackFrom ? ease((at - kZoomFrom) / kZoomFor)
                          : 1 - ease((at - kBackFrom) / kBackFor);
}

float Journey::zoom(Body body, float at) {
  const float k = way(at), most = kBodies[body].near / kBodies[body].size;
  return k >= 1 ? most : power(most, k);
}

void Journey::start(Rng &rng) {
  for (uint8_t &angle : angles_)
    angle = uint8_t(rng.below(256));
  first_ = rng.below(kStops);
  for (Rock &rock : rocks_) {
    rock.far = 47 + 4 * (float(rng.next() >> 8) / 16777216);
    rock.angle = float(rng.below(2560)) / 10;
    rock.light = 0.3f + 0.7f * (float(rng.next() >> 8) / 16777216);
  }
  sky_.start();
  globes_.start();
}

Journey::Spot Journey::spot_(Body body, uint64_t stop, float clock) const {
  const BodyArt &art = kBodies[body];
  if (body == SUN)
    return {0, 0, 0};
  const float turned = float(uint32_t(stop * kClock % uint32_t(art.year))) + clock;
  const float angle = float(angles_[body]) + turned * 256 / float(art.year);
  Spot spot = {art.far * cosine(angle), art.far * sine(angle) * kFlat, angle};
  if (body == PLUTO) {  // an orbit of its own, askew
    spot.x -= 4;
    spot.y += 5 * sine(angle + 30);
  }
  return spot;
}

void Journey::draw(Pen &pen, uint64_t now_ms, int work) {
  Moment now;
  now.now_ms = now_ms;
  now.stop = now_ms / (kStop * kStepMs);
  now.at = steps_in(now_ms, kStop);
  now.clock = clock_at(now.at);
  now.body = body_of(now.stop);
  now.way = way(now.at);
  now.zoom = zoom(now.body, now.at);
  now.left = now.stop & 1;
  globes_.paint_ahead(now.body, work, now.way < 0.2f);  // nearer, the Sun may fill the display

  Spot spots[kStops];
  for (int i = 0; i < kStops; i++)
    spots[i] = spot_(Body(i), now.stop, now.clock);
  const Spot &target = spots[now.body];
  const float to_x = !hud_ ? kMiddleX : now.left ? kLeft : kRight;
  const float x = kMiddleX + target.x + (to_x - kMiddleX - target.x) * now.way, y = kMiddleY + target.y * (1 - now.way);
  const View view = {x - target.x * now.zoom, y - target.y * now.zoom, now.zoom};

  // From the farthest to the nearest
  Body order[kStops];
  for (int i = 0; i < kStops; i++) {
    int k = i;
    for (; k > 0 && spots[order[k - 1]].y > spots[i].y; k--)
      order[k] = order[k - 1];
    order[k] = Body(i);
  }

  // What the Sun and the body that is looked at cover for good is drawn only once: seen from near, one or the other
  // may fill the display
  Span sun[kHeight], globe[kHeight], both[kHeight];
  const float sun_x = view.to_x(spots[SUN].x), sun_y = view.to_y(spots[SUN].y);
  const float globe_x = view.to_x(target.x), globe_y = view.to_y(target.y);
  for (int j = 0; j < kHeight; j++) {
    sun[j] = solid_row(sun_x, sun_y, kBodies[SUN].size * now.zoom, j);
    globe[j] = now.body == SUN ? sun[j] : solid_row(globe_x, globe_y, kBodies[now.body].size * now.zoom, j);
    const Span &a = sun[j], &b = globe[j];
    if (a.left <= b.right + 1 && b.left <= a.right + 1)  // they touch: one span
      both[j] = {std::min(a.left, b.left), std::max(a.right, b.right)};
    else
      both[j] = a.right - a.left > b.right - b.left ? a : b;
  }

  // The stars move with the zoom, and are where they were when a stop ends
  sky_.draw(pen, now_ms, (kMiddleX + (to_x - kMiddleX - 3 * target.x) * now.way) * 0.1f,
            (kMiddleY - 3 * target.y * now.way) * 0.1f, true, both);
  draw_orbits_(pen, now, view, spots);
  draw_belt_(pen, now, view);

  bool behind = true, before = now.body != SUN;  // the Sun, and the body that is looked at, are still to be drawn
  for (const Body body : order) {
    if (body == now.body)
      before = false;
    const float bx = view.to_x(spots[body].x), by = view.to_y(spots[body].y), reach = kBodies[body].size * now.zoom * 4;
    if (body == SUN)
      behind = false;
    if (bx + reach < 0 || bx - reach > kWidth || by + reach < 0 || by - reach > kHeight)
      continue;
    if (body == SUN)
      globes_.draw_sun(pen, bx, by, kBodies[SUN].size * now.zoom, now_ms, before ? globe : nullptr);
    else
      draw_planet_(pen, now, view, body, spots[body], behind ? sun : nullptr);
  }
  if (!hud_)
    return;
  draw_marks_(pen, now, x, y);
  draw_figures_(pen, now);
}

// The orbits, with the light of a trail behind each planet: a dot per column where they are flat, a dot per row at
// their tips, each shared by the two pixels it is between.
void Journey::draw_orbits_(Pen &pen, const Moment &now, const View &view, const Spot (&spots)[kStops]) const {
  constexpr int kTrail = 150 * 256, kDim = 64, kBright = 192;  // its length, 65536 a turn; the light, in 256ths
  constexpr float kFlatPart = 0.95783f, kTipPart = 0.28735f;   // of the half axes, where the slope is 1
  static_assert(kFlat == 0.3f, "1 and kFlat, over the root of 1 + kFlat squared");
  const uint16_t *turns = globes_.sphere().turn;
  // The one of the body that is looked at is brighter
  const float chosen = 0.36f + 0.39f * std::clamp(std::min(now.at, float(kStop) - now.at) / 14, 0.0f, 1.0f);
  for (int i = MERCURY; i < kStops; i++) {
    const BodyArt &art = kBodies[i];
    const float cx = view.to_x(i == PLUTO ? -4 : 0), cy = view.y, wide = art.far * view.zoom, high = wide * kFlat;
    const float across = 1 / wide, down = 1 / high;
    const int near = int(256 * (i == now.body ? chosen : 0.36f)), far = near * 7 / 10;
    const int head = int(spots[i].angle * 256);
    const Rgb tint = art.tint;
    const auto light = [&](int turn, int strength) {  // at this angle, from the right then down
      const int trail = std::max(kTrail - ((head - turn) & 0xFFFF), 0) >> 6;
      return (kDim + kBright * trail / (kTrail >> 6)) * strength >> 8;
    };
    const auto turn_of = [&](float s) {  // the arcsine
      const int turn = turns[std::min(int(std::fabs(s) * Sphere::kParts), Sphere::kParts)];
      return s < 0 ? -turn : turn;
    };

    // Only the dots that are on the display: a dot is at a root, `off`, from the middle of the orbit, on both sides of
    // it; its square says first whether one of them may be seen.
    const float flat = wide * kFlatPart, highest = high * high;
    const Window above = window_of(cy - kHeight, cy + 1), below = window_of(-1 - cy, kHeight - cy);
    const int right = pen::floor(std::min(cx + flat, kWidth - 1.0f));
    if (above.meets(highest) || below.meets(highest))
      for (int x = pen::ceil(std::max(cx - flat, 0.0f)); x <= right; x++) {
        const float s = (float(x) - cx) * across, rest = 1 - s * s;
        if (!above.has(rest * highest) && !below.has(rest * highest))
          continue;
        const float off = std::sqrt(rest) * high;
        const int turn = 16384 - turn_of(s);
        const auto dot = [&](float y, int k) {
          if (y <= -1 || y >= kHeight)
            return;
          const int row = pen::floor(y), under = int((y - float(row)) * float(k));
          if (row >= 0)
            Pen::light(pen.row(row) + x * 3, tint, k - under);
          if (row + 1 < kHeight)
            Pen::light(pen.row(row + 1) + x * 3, tint, under);
        };
        dot(cy - off, light(-turn, far));
        dot(cy + off, light(turn, near));
      }

    const float tip = high * kTipPart, widest = wide * wide;
    const Window after = window_of(-1 - cx, kWidth - cx), before = window_of(cx - kWidth, cx + 1);
    const int bottom = pen::floor(std::min(cy + tip, kHeight - 1.0f));
    if (after.meets(widest) || before.meets(widest))
      for (int y = pen::ceil(std::max(cy - tip, 0.0f)); y <= bottom; y++) {
        const float s = (float(y) - cy) * down, rest = 1 - s * s;
        if (!after.has(rest * widest) && !before.has(rest * widest))
          continue;
        const float off = std::sqrt(rest) * wide;
        const int turn = turn_of(s), strength = s < 0 ? far : near;
        const auto dot = [&](float x, int k) {
          if (x <= -1 || x >= kWidth)
            return;
          const int column = pen::floor(x), next = int((x - float(column)) * float(k));
          pen.add(column, y, tint, k - next);
          pen.add(column + 1, y, tint, next);
        };
        dot(cx + off, light(turn, strength));
        dot(cx - off, light(32768 - turn, strength));
      }
  }
}

// The rocks between Mars and Jupiter.
void Journey::draw_belt_(Pen &pen, const Moment &now, const View &view) const {
  const float turned = (float(uint32_t(now.stop * kClock * 3 % 6400)) / 3 + now.clock) * 0.12f;
  const int near = int(std::clamp(view.zoom - 4, 0.0f, 1.0f) * 128);  // larger from near
  for (const Rock &rock : rocks_) {
    const float angle = rock.angle + turned;
    const int x = pen::round(view.to_x(rock.far * cosine(angle)));
    const int y = pen::round(view.to_y(rock.far * sine(angle) * kFlat));
    pen.add(x, y, Rgb(170, 150, 126), int(rock.light * 159));
    if (near)
      pen.add(x + 1, y, Rgb(120, 106, 90), int(rock.light * float(near)));
  }
}

void Journey::draw_moon_(Pen &pen, float cx, float cy, float r, Rgb color, const Light &light, float shown) const {
  Pen::rows_of_disc(cx, cy, r + 0.5f, [&](int y, int left, int right) {
    const float dy = float(y) - cy;
    uint8_t *o = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, o += 3) {
      const float dx = float(x) - cx, cover = std::min(r + 0.5f - std::sqrt(dx * dx + dy * dy), 1.0f);
      if (cover <= 0)
        continue;
      const float day = (dx * light.x + dy * light.y) / r + light.z * 0.6f;
      Pen::blend(o, pen::scaled(color, std::clamp(0.25f + 0.95f * day, 0.08f, 1.0f)), int(cover * shown * 256));
    }
  });
}

void Journey::draw_planet_(Pen &pen, const Moment &now, const View &view, Body body, const Spot &spot,
                           const Span *hidden) {
  const BodyArt &art = kBodies[body];
  const float x = view.to_x(spot.x), y = view.to_y(spot.y);
  const bool chosen = body == now.body;
  // The others stay small: the distances are squeezed, they would hide everything
  const float r = chosen ? art.size * now.zoom : std::min(art.size * now.zoom, art.size * 3);
  const Light light = light_from(-spot.x / art.far, -0.22f, 0.42f - 0.35f * sine(spot.angle));
  const float turns = steps_in(now.now_ms, 40000) * float(art.day) / 10000;  // whole after 40000 steps, a quarter too

  const float shown = chosen ? std::clamp((now.way - 0.3f) * 2, 0.0f, 1.0f) : 0;
  const auto draw_moons = [&](bool before) {
    int i = 0;
    for (const Moonlet &moon : art.moons) {
      if (!(moon.size > 0) || shown <= 0)
        return;
      const uint32_t year = uint32_t(std::abs(int(moon.turn)));
      const float turned = steps_in(now.now_ms, year) * 256 / float(moon.turn), angle = turned + float(90 * i++);
      if ((sine(angle) >= 0) != before)
        continue;
      draw_moon_(pen, x + r * moon.far * cosine(angle), y + r * moon.far * sine(angle) * 0.24f,
                 std::max(0.8f, r * moon.size), moon.color, light, shown);
    }
  };
  const bool ringed = art.ring.outer > 0;
  draw_moons(false);
  if (ringed)
    globes_.draw_ring(pen, x, y, std::max(r, 2.2f), body, light, -1);
  globes_.draw(pen, x, y, r, body, 0.3f + turns, turns / 4 + 0.075f, light, hidden);
  if (ringed)
    globes_.draw_ring(pen, x, y, std::max(r, 2.2f), body, light, 1);
  draw_moons(true);
}

// ======================= what is written =======================

// Four corners that close on the next body, and its name.
void Journey::draw_marks_(Pen &pen, const Moment &now, float x, float y) const {
  if (now.at <= kMarksFrom || now.at >= kMarksTo)
    return;
  const BodyArt &art = kBodies[now.body];
  const float r = art.size * now.zoom + 3 + 14 * (1 - ease((now.at - kMarksFrom) / 18));
  const float shown = std::clamp((kMarksTo - now.at) / 20, 0.0f, 1.0f);
  const int k = int(shown * 256);
  const Rgb color = pen::scaled(pen::mixed(art.tint, Rgb(255, 255, 255), 0.4f), shown);
  const auto mark = [&](int px, int py) {
    if (uint8_t *q = pen.at(px, py))
      Pen::blend(q, color, k);
  };
  for (const int i : {-1, 1})
    for (const int j : {-1, 1})
      for (int q = 0; q < 3; q++) {
        const int px = pen::round(x + float(i) * r), py = pen::round(y + float(j) * r);
        mark(px - i * q, py);
        mark(px, py - j * q);
      }
  if (now.at <= 30 || now.at >= 90)
    return;
  const int wide = Pen::text_width(art.name), left = std::clamp(pen::round(x - float(wide) / 2), 1, kWidth - wide - 1);
  // Over a body that is low, under one that is high, as it was when the name came: it does not jump
  const bool over = spot_(now.body, now.stop, clock_at(30)).y > 0;
  const int top = over ? pen::round(y - r) - 8 : pen::round(y + r) + 4;
  pen.veil(left - 1, top - 1, wide + 2, 7, kShade, int(shown * 154));
  write_text(pen, art.name, 64, left, top, color, 1, k);
}

// The name in large letters, then three figures, that come letter by letter and fade out together.
void Journey::draw_figures_(Pen &pen, const Moment &now) const {
  const float since = now.at - kTitleFrom;
  const int k = int(std::clamp((kFiguresOut - now.at) / kOutFor, 0.0f, 1.0f) * 256);
  if (since <= 0 || k <= 0)
    return;
  const BodyArt &art = kBodies[now.body];
  const int x = now.left ? 96 : 8, scale = Pen::text_width(art.name, 3) <= kTitleWide ? 3 : 2;
  write_text(pen, art.name, int(since / 3), x, 12, art.tint, scale, k);
  const int line = 12 + scale * 5 + 4;
  const int drawn = std::min(kTitleWide, int((since - 20) * 4));
  for (int i = 0; i < drawn; i++)
    if (uint8_t *q = pen.at(x + i, line))
      Pen::blend(q, art.tint, k * 6 / 10 * (100 - i) / 100);
  int row = 0;
  for (const char *figure : art.figures) {
    const float typed = (since - 34 - float(row * 26)) / 1.2f;
    if (typed >= 1)
      write_text(pen, figure, int(typed), x, line + 5 + row * 8, kFigures, 1, k);
    row++;
  }
}

}  // namespace orrery
}  // namespace megazillo
