#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "lightbikes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../zilloscope/types.h"
#include "cycles.h"
#include "lightbikes_art.h"
#include "lightbikes_draws.h"
#include "pen.h"

namespace megazillo {

using namespace zilloscope;
using namespace lightbikes;
using Round = BikeRound;

namespace {

constexpr int kWidth = Pen::kWidth, kRows = Pen::kHeight;
constexpr float kMiddle = float(kWidth - 1) / 2;  // the column the camera looks at
constexpr Rgb kWhite(255, 255, 255);
constexpr int kAlarm = Round::kClose - 60;  // the sides of the arena turn red
constexpr int kFade = 12;                   // steps, at both ends of a round

// ---- what the drawings say ----

constexpr Inks inks_of(Rgb color, Rgb shade) {
  const Ink own[] = {{'c', color}, {'d', shade}};
  return change_inks(make_inks(kInks), own);
}
constexpr Inks kBikes[Round::kRiders] = {
    inks_of(kTeams[0].color, kTeams[0].shade), inks_of(kTeams[1].color, kTeams[1].shade),
    inks_of(kTeams[2].color, kTeams[2].shade), inks_of(kTeams[3].color, kTeams[3].shade)};
constexpr Inks kCycles[Round::kRiders] = {
    inks_of(kTeams[0].bright, kTeams[0].dark), inks_of(kTeams[1].bright, kTeams[1].dark),
    inks_of(kTeams[2].bright, kTeams[2].dark), inks_of(kTeams[3].bright, kTeams[3].dark)};
constexpr Drawing kFromAbove = drawing(kAbove), kSideBody = drawing(kBikeSide), kBackBody = drawing(kBikeBack),
                  kFrontBody = drawing(kBikeFront), kCycleBackBody = drawing(kCycleBack),
                  kCycleSideBody = drawing(kCycleSide);

// ---- the views in depth ----

constexpr float kHigh = 1.15f, kRimHigh = 0.7f;  // a wall, a side of the arena, in cells
constexpr float kNear = 0.3f;                    // nothing nearer is seen
constexpr float kInverse = 19000;                // 1 / kNear times this fits in 16 bits
constexpr int kInverseBits = 13;                 // and that in fixed point, four times over, in 31
constexpr float kArenaReach = 90, kArenaWallReach = 150, kBehindReach = 30, kBehindWallReach = 62;
constexpr int kArenaTop = 13, kHorizon = 21;  // the first rows of the floor
constexpr float kThinnest = 0.045f;           // half a line of the floor, at least, in cells
constexpr float kLit = 14;                    // the square of how far a machine lights the floor, in cells
constexpr float kRibbonWide = 0.12f, kRibbonCore = 0.0576f;  // on each side of the middle of a wall

// The wall of the rider followed, `d` cells behind them: born low at the rear wheel, it rises behind the camera.
float rising(float d) { return std::min(kHigh, 0.18f + 0.11f * d + 0.3f * std::max(0.0f, d - 3)); }

// The camera that goes round the winner, 0 to 1 for a time from 0 to 1: at one pace, then slower and slower over the
// last third.
float around(float t) {
  const float left = 1 - std::min(1.0f, t);
  return left > 1.0f / 3 ? 1.2f * t : 1 - 1.8f * left * left;
}

float unit_part(float t) { return t < 0 ? 0.0f : t > 1 ? 1.0f : t; }
constexpr float kOne = 65536;  // fixed point

struct Span {  // columns, `to` excluded
  int from, to;
};
// The columns of `span` where low <= at + step * x <= high.
Span within(Span span, float at, float step, float low, float high) {
  if (std::fabs(step) < 1e-6f)
    return at >= low && at <= high ? span : Span{span.from, span.from};
  const float per_step = 1 / step;
  float a = (low - at) * per_step, b = (high - at) * per_step;
  if (a > b)
    std::swap(a, b);
  const int from = std::clamp(pen::ceil(std::clamp(a, -1.0f, 200.0f)), span.from, span.to);
  const int to = std::clamp(pen::floor(std::clamp(b, -1.0f, 200.0f)) + 1, from, span.to);
  return {from, to};
}

// Along a row of the floor, in 65536ths of a cell: the place at column 0, and what a column adds.
struct Track {
  int x, y, step_x, step_y;
};
constexpr int kLevels = 16;  // of the light of a line
// A row of the floor: each pixel takes the light of the nearest line of each direction, the brightest of the two, and
// its colour from it. Keeps that light, for the machines' own.
void draw_lines(const Track &track, const uint8_t *along_x, const uint8_t *along_y, const uint8_t *palette,
                uint8_t *row, uint8_t *light, Span span) {
  int x = track.x + track.step_x * span.from, y = track.y + track.step_y * span.from;
  uint8_t *q = row + span.from * 3;
  for (int i = span.from; i < span.to; i++, q += 3, x += track.step_x, y += track.step_y) {
    const uint8_t a = along_x[(x >> 10) & 255], b = along_y[(y >> 10) & 255], level = a > b ? a : b;
    const uint8_t *color = palette + level * 3;
    q[0] = color[0];
    q[1] = color[1];
    q[2] = color[2];
    light[i] = level;
  }
}

// A drawing at any scale, standing on (x, y), its top `lean` pixels to the right; k: the pixels of one of its letters.
void upright(Pen &pen, const Drawing &body, const Inks &inks, float x, float y, float k, bool mirrored,
             float lean = 0) {
  if (!(k > 0.01f))
    return;
  const float wide = float(body.w) * k, high = float(body.h) * k, per_pixel = 1 / k;
  const int step = int(per_pixel * 65536), bottom = std::min(kRows - 1, pen::floor(y - 0.5f));
  for (int b = std::max(0, pen::ceil(y - high - 0.5f)); b <= bottom; b++) {
    const char *keys = body.rows[std::clamp(pen::floor((float(b) + 0.5f - y + high) * per_pixel), 0, body.h - 1)];
    const float left = x + lean * (y - float(b)) / high - wide / 2;
    const int first = std::max(0, pen::ceil(left - 0.5f)), last = std::min(kWidth - 1, pen::floor(left + wide - 0.5f));
    if (first > last)
      continue;
    int at = int((float(first) + 0.5f - left) * per_pixel * 65536);
    uint8_t *q = pen.row(b) + first * 3;
    for (int a = first; a <= last; a++, q += 3, at += step) {
      const int column = std::clamp(at >> 16, 0, body.w - 1);
      const char key = keys[mirrored ? body.w - 1 - column : column];
      if (key != '.')
        Pen::write(q, inks.of[uint8_t(key)]);
    }
  }
}

// `count` pixels, one under the other, `k` 256ths of the way to a colour.
void blend_down(uint8_t *q, int count, Rgb color, int k) {
  const int red = color.r * k, green = color.g * k, blue = color.b * k, keep = 256 - k;
  for (; count > 0; count--, q += kWidth * 3) {
    q[0] = uint8_t((q[0] * keep + red) >> 8);
    q[1] = uint8_t((q[1] * keep + green) >> 8);
    q[2] = uint8_t((q[2] * keep + blue) >> 8);
  }
}

// A slice of a wall of glass, darker and thinner towards its foot: the rows `from` to `to`, excluded, of the `tall`
// ones under its top. dense: how much of the glass is seen at its top; light: of the light that runs there, 255 for
// all.
void draw_glass(uint8_t *q, int from, int to, int tall, Rgb body, int dense, int light, int fog) {
  const int step = 256 / tall, red = body.r, green = body.g, blue = body.b;
  const int white = light * 115 >> 8, plain = 256 - white;
  dense += light >> 2;
  for (int y = from, down = from * step; y < to; y++, q += kWidth * 3, down += step) {
    const int k = std::min(256, dense - (down * 51 >> 8)) * fog >> 8, keep = 256 - k;
    const int own = (((512 - down) * 118 >> 8) * k >> 8) * plain >> 8, added = white * k * 255 >> 8;
    q[0] = uint8_t((q[0] * keep + red * own + added) >> 8);
    q[1] = uint8_t((q[1] * keep + green * own + added) >> 8);
    q[2] = uint8_t((q[2] * keep + blue * own + added) >> 8);
  }
}

// Its reflection in the floor, under its foot, `left` rows from the edge of the display: 0.7 times as tall, it fades.
void draw_reflection(uint8_t *q, int left, int tall, Rgb color, int fog) {
  const int deep = std::max(1, tall) * 7;  // tenths of a row
  int k = 51 * fog;                        // 65536ths
  const int step = k * 10 / (deep + 10), step_red = color.r * step, step_green = color.g * step,
            step_blue = color.b * step;
  int red = color.r * k, green = color.g * k, blue = color.b * k;
  for (int count = std::min(left, (deep + 9) / 10); count > 0; count--, q += kWidth * 3) {
    red -= step_red;
    green -= step_green;
    blue -= step_blue;
    q[0] = uint8_t(std::min(255, q[0] + (red >> 16)));
    q[1] = uint8_t(std::min(255, q[1] + (green >> 16)));
    q[2] = uint8_t(std::min(255, q[2] + (blue >> 16)));
  }
}

// A small shape with four sides.
void fill_quad(Pen &pen, const float (&x)[4], const float (&y)[4], Rgb color) {
  const float top = std::min({y[0], y[1], y[2], y[3]}), low = std::max({y[0], y[1], y[2], y[3]});
  const int last = std::min(kRows - 1, pen::ceil(std::min(low, 100.0f)) - 1);
  for (int row = std::max(0, pen::floor(top)); row <= last; row++) {
    const float middle = std::clamp(float(row) + 0.5f, top, low);
    float left = 1e9f, right = -1e9f;
    for (int i = 0; i < 4; i++) {
      const int j = (i + 1) & 3;
      if ((y[i] > middle || y[j] < middle) && (y[j] > middle || y[i] < middle))
        continue;
      const float rise = y[j] - y[i];
      const float a = std::fabs(rise) < 1e-4f ? x[i] : x[i] + (x[j] - x[i]) * (middle - y[i]) / rise;
      const float b = std::fabs(rise) < 1e-4f ? x[j] : a;
      left = std::min({left, a, b});
      right = std::max({right, a, b});
    }
    if (left > right)
      continue;
    const int from = pen::round(std::clamp(left, -9.0f, 300.0f)), to = pen::round(std::clamp(right, -9.0f, 300.0f));
    pen.span(from, std::max(to, from + 1) - 1, row, color);
  }
}

// The light of a blast: white at first, then the rider's colour, and past it, a colour deeper than theirs.
void blast_glow(Pen &pen, float x, float y, float r, Rgb color, float turned, float k) {
  const auto channel = [&](int c) { return int((255 + float(c - 255) * turned) * k); };
  pen.glow(x, y, r, channel(color.r), channel(color.g), channel(color.b));
}

// Calls draw(dx, dy, light, hash) for each spark of a blast.
template<typename Draw> void sparks(const Round::Blast &blast, int age, const Draw &draw) {
  for (uint32_t i = 0; i < 30; i++) {
    const uint32_t hash = hash32(uint32_t(blast.x * 2 + 1), uint32_t(blast.y * 2 + 1), i);
    const float gone = (0.25f + float((hash >> 8) % 100) / 110) * (1 - float(age) * 0.008f) * float(age);
    draw(fx::icos(int(hash & 255)) * gone, fx::isin(int(hash & 255)) * gone, 1 - float(age) / 40, hash);
  }
}
constexpr int kBlast = 40;  // steps

// Lights that run along a wall, from the rider back to its start, 11 cells in 20 steps.
constexpr float kPulses = 26, kPulse = 5;  // cells from one to the next, cells of one
// How far a place, `behind` cells behind the rider, is from the head of a light, which goes back too.
float pulse_from(const Round &round, float behind) {
  return fx::wrapf(behind - float(round.at() * 11 % 520) / 20, kPulses);
}
// The light at a cell of the path, 0 to 1.
float pulse(const Round &round, const Round::Rider &rider, float cell) {
  const float from = pulse_from(round, float(rider.length) - cell);
  return from < kPulse ? 1 - from / kPulse : 0.0f;
}

}  // namespace

LightbikesEffect::LightbikesEffect(const Params &params) : style_(Style::ABOVE), pace_(params) {
  const std::string style = param_text(params, "style", "above");
  if (style == "arena")
    style_ = Style::ARENA;
  else if (style == "behind")
    style_ = Style::BEHIND;
}

void LightbikesEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  begun_ = false;
  if (style_ == Style::ABOVE)
    return;
  slices_.assign(size_t(kColumns) * kDeep, Slice{});
  weave_();
  const float reach = style_ == Style::ARENA ? kArenaWallReach : kBehindWallReach;
  for (int i = 0; i < kFogs; i++)
    fogs_[i] = uint16_t(unit_part(1.12f - kInverse / (float(i * 4 + 2) * reach)) * 256);
  for (int y = 0; y < kSky; y++) {
    const float t = float(y) / float(kSky);
    sky_[y] = style_ == Style::ARENA ? pen::mixed(Rgb(10, 6, 30), Rgb(30, 14, 62), float(y) / 18)
                                     : pen::mixed(Rgb(3, 2, 16), Rgb(70, 20, 110), t * std::sqrt(t * std::sqrt(t)));
  }
}

// ======================= from above: 4 pixels a cell =======================

void LightbikesEffect::above_(Pen &pen) const {
  constexpr Rgb kFloor(2, 3, 12), kThin(5, 8, 26), kBold(12, 18, 54);
  constexpr size_t kRowBytes = size_t(kWidth) * 3;
  const int at = round_.at(), edge = round_.closed() * 4;
  // Three rows, a bold line, cells and a thin line, then their copies.
  pen.rect(0, 0, kWidth, 1, kBold);
  pen.rect(0, 1, kWidth, 1, kFloor);
  for (int x = 0; x < kWidth; x += 4)
    pen.put(x, 1, x & 15 ? kThin : kBold);
  pen.rect(0, 4, kWidth, 1, kThin);
  for (int y = 2; y < kRows; y++)
    if (y != 4)
      std::memcpy(pen.row(y), pen.row(y & 3 ? 1 : y & 15 ? 4 : 0), kRowBytes);

  for (int i = 0; i < Round::kRiders; i++) {
    if (round_.rider(i).dead)
      continue;
    const Round::Point head = round_.head(round_.rider(i));
    light_floor_(pen, head.x * 4, head.y * 4, kTeams[i].color);
  }
  if (edge) {  // the part that has closed
    const auto stripes = [&](int from, int to, int y) {
      for (int x = from; x < to; x++)
        pen.put(x, y, ((x + y + (at >> 1)) & 7) < 3 ? Rgb(96, 14, 44) : Rgb(26, 4, 18));
    };
    for (int y = 0; y < kRows; y++) {
      const bool whole = y < edge || y >= kRows - edge;
      stripes(0, whole ? kWidth : edge, y);
      if (!whole)
        stripes(kWidth - edge, kWidth, y);
    }
  }
  const bool alarm = at >= kAlarm;
  const Rgb side = pen::scaled(alarm ? Rgb(255, 70, 90) : Rgb(120, 70, 255),
                               alarm ? 0.6f + 0.4f * fx::isin(at * 16) : 0.55f);
  pen.rect(edge, edge, kWidth - 2 * edge, 1, side);
  pen.rect(edge, kRows - 1 - edge, kWidth - 2 * edge, 1, side);
  pen.rect(edge, edge, 1, kRows - 2 * edge, side);
  pen.rect(kWidth - 1 - edge, edge, 1, kRows - 2 * edge, side);

  walls_from_above_(pen);

  for (int i = 0; i < Round::kRiders; i++) {  // the machines
    const Round::Rider &rider = round_.rider(i);
    if (rider.dead)
      continue;
    const Round::Point head = round_.head(rider);
    const int x = pen::round(head.x * 4), y = pen::round(head.y * 4), a = rider.way_x(), b = rider.way_y();
    // The pixel `ahead` of the middle and `beside` it.
    const auto place = [&](int ahead, int beside, const auto &draw) {
      if (a)
        draw(x + (a > 0 ? ahead : -1 - ahead), y + beside);
      else
        draw(x + beside, y + (b > 0 ? ahead : -1 - ahead));
    };
    const Rgb beam = pen::mixed(kTeams[i].color, kWhite, 0.4f);
    for (int ahead = 4; ahead < 20; ahead++)
      for (int beside = -(ahead / 5) - 1; beside <= ahead / 5; beside++)
        place(ahead, beside, [&](int px, int py) { pen.add(px, py, beam, 77 * (20 - ahead) / 20); });
    pen.glow(float(x) - 0.5f, float(y) - 0.5f, 9, kTeams[i].color, 0.5f);
    for (int row = 0; row < kFromAbove.h; row++)
      for (int column = 0; column < kFromAbove.w; column++) {
        const char key = kFromAbove.rows[row][column];
        if (key != '.')
          place(column - kFromAbove.w / 2, row - kFromAbove.h / 2,
                [&](int px, int py) { pen.put(px, py, kBikes[i].of[uint8_t(key)]); });
      }
  }

  for (int i = 0; i < round_.blast_count(); i++) {
    const Round::Blast &blast = round_.blast(i);
    const int age = at - blast.at;
    if (age > kBlast)
      continue;
    const Rgb color = kTeams[blast.rider].color;
    const float x = float(blast.x * 4 + 2), y = float(blast.y * 4 + 2), t = float(age), left = 1 - t / kBlast;
    blast_glow(pen, x, y, 6 + t * 0.7f, color, t / 20, 0.95f * left);
    pen.ring(x, y, t * 1.2f, 1.7f, color, left);
    sparks(blast, age, [&](float dx, float dy, float light, uint32_t hash) {
      const int px = pen::round(x + dx), py = pen::round(y + dy);
      pen.add(px, py, hash & 1 ? color : kWhite, int(light * 256));
      if (hash & 2)
        pen.add(px + 1, py, color, int(light * 154));
    });
  }
}

// The floor lit around a machine, its lines more than the rest.
void LightbikesEffect::light_floor_(Pen &pen, float cx, float cy, Rgb color) const {
  constexpr int kRadius = 21, kReach = kRadius * kRadius * 256;
  constexpr uint32_t kPer = (1u << 31) / uint32_t(kReach);
  constexpr int kOnLine = 67, kOffLine = 19;  // 256ths
  const int x16 = pen::round(cx * 16), y16 = pen::round(cy * 16);
  Pen::rows_of_disc(cx, cy, float(kRadius) - 0.1f, [&](int y, int left, int right) {
    const int dy = y * 16 - y16;
    int dx = left * 16 - x16, square = dx * dx + dy * dy;
    uint8_t *q = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, q += 3) {
      const int fall = pen::kFall.at[uint32_t(square) * kPer >> 24];
      Pen::light(q, color, fall * (x & 3 && y & 3 ? kOffLine : kOnLine) >> 8);
      square += 32 * dx + 256;
      dx += 16;
    }
  });
}

// The walls: a halo around each piece, then the pieces, 2 pixels wide.
void LightbikesEffect::walls_from_above_(Pen &pen) const {
  struct Box {
    int left, top, right, bottom;  // the last two excluded
    void hold(int x, int y) {      // the 2 x 2 pixels at (x, y)
      left = std::min(left, x);
      top = std::min(top, y);
      right = std::max(right, x + 2);
      bottom = std::max(bottom, y + 2);
    }
  };
  // Calls draw(box, light, cell) for each cell of a wall: up to the next one, or to the machine.
  const auto pieces = [&](const Round::Rider &rider, const auto &draw) {
    const int last = round_.standing(rider) - (rider.dead ? 0 : 1);
    const Round::Point head = round_.head(rider);
    for (int j = 0; j < last; j++) {
      const int x = rider.path[j].x * 4 + 1, y = rider.path[j].y * 4 + 1;
      Box box{x, y, x + 2, y + 2};
      if (j + 1 < last)
        box.hold(rider.path[j + 1].x * 4 + 1, rider.path[j + 1].y * 4 + 1);
      else if (!rider.dead)
        box.hold(pen::round(head.x * 4) - 1, pen::round(head.y * 4) - 1);
      draw(box, pulse(round_, rider, float(j)), j);
    }
  };
  for (int i = 0; i < Round::kRiders; i++)
    pieces(round_.rider(i), [&](const Box &box, float light, int) {
      const int wide = box.right - box.left, high = box.bottom - box.top, k = 51 + int(light * 51);
      const Rgb color = kTeams[i].color;
      pen.veil(box.left - 1, box.top - 1, wide + 2, 1, color, k);
      pen.veil(box.left - 1, box.bottom, wide + 2, 1, color, k);
      pen.veil(box.left - 1, box.top, 1, high, color, k);
      pen.veil(box.right, box.top, 1, high, color, k);
    });
  for (int i = 0; i < Round::kRiders; i++) {
    const Round::Rider &rider = round_.rider(i);
    const Rgb color = kTeams[i].color, far = pen::scaled(color, 0.8f);
    pieces(rider, [&](const Box &box, float light, int j) {
      const int behind = rider.length - j;
      Rgb c = behind < 14 ? pen::scaled(color, 0.8f + 0.2f * float(14 - behind) / 14) : far;
      if (light > 0)
        c = pen::mixed(c, kWhite, light * 0.75f);
      pen.rect(box.left, box.top, box.right - box.left, box.bottom - box.top, c);
    });
    const int left = round_.standing(rider);
    if (!rider.dead || !left)
      continue;
    const int x = rider.path[left - 1].x * 4, y = rider.path[left - 1].y * 4;  // where it burns
    pen.glow(float(x + 2), float(y + 2), 6, kWhite, 0.8f);
    for (uint32_t n = 0; n < 6; n++) {
      const uint32_t hash = hash32(uint32_t(round_.at()), n, uint32_t(i));
      pen.add(x + int(hash % 13) - 5, y + int((hash >> 5) % 13) - 5, n & 1 ? color : kWhite, 230);
    }
  }
}

// ======================= the camera of the two views in depth =======================

void LightbikesEffect::aim_(float x, float y, float z, float angle, float focal, float horizon) {
  camera_ = {x, y, z, fx::wave(angle + 64), fx::wave(angle), focal, horizon};
  thick_ = int(26 / focal * kInverse);
}

// The light of the floor's lines across four cells, for each width a line can have there: 0 to kLevels. The lines are a
// cell apart, one of four brighter than the others; behind a rider, inside the arena, two cells apart, all the same.
void LightbikesEffect::weave_() {
  constexpr float kLine = 0.045f;  // half of a line two cells apart, before it is smoothed
  const bool behind = style_ == Style::BEHIND;
  lines_.assign(size_t(kWeaves) * kWeave * (behind ? 2 : 1), 0);
  float half = kThinnest;
  for (int k = 0; k < kWeaves; k++, half *= 1.15f) {
    half_[k] = half;
    uint8_t *single = &lines_[size_t(k) * kWeave], *twice = behind ? single + kWeaves * kWeave : nullptr;
    for (int i = 0; i < kWeave; i++) {
      const float place = (float(i) + 0.5f) / 64;  // of four cells
      const int line = pen::round(place);
      const float light = unit_part(1.5f - std::fabs(place - float(line)) / half) * (line & 3 ? 0.32f : 1.0f);
      single[i] = uint8_t(pen::round(light * kLevels));
      if (!twice)
        continue;
      const float off = std::fabs(place - float(pen::round(place / 2) * 2));
      twice[i] = uint8_t(pen::round(unit_part(1 + (kLine - off) / half) * kLevels));
    }
  }
}

// The table of the lines `period` cells apart, 1 or 2, for the width nearest to this one.
const uint8_t *LightbikesEffect::lines_of_(int period, float half) const {
  int low = 0, high = kWeaves - 1;
  while (low < high) {
    const int middle = (low + high) / 2;
    if (half_[middle] * 1.07f < half)
      low = middle + 1;
    else
      high = middle;
  }
  return &lines_[(size_t(period - 1) * kWeaves + size_t(low)) * kWeave];
}

// The floor from row `top`, a row at a time: its lines, a cell and four cells apart, or two cells apart behind a rider;
// the part that has closed; the light of the machines.
void LightbikesEffect::draw_floor_(Pen &pen, int top, float reach) const {
  const bool behind = style_ == Style::BEHIND;
  const Camera &camera = camera_;
  const float edge = float(round_.closed());
  Spot lights[Round::kRiders];
  int lit[Round::kRiders], light_count = 0;
  for (int i = 0; i < Round::kRiders; i++)
    if (!round_.rider(i).dead) {
      const Round::Point head = round_.head(round_.rider(i));
      lights[light_count] = camera.see(head.x, head.y);
      lit[light_count++] = i;
    }
  uint8_t levels[kColumns];
  for (int y = top; y < kRows; y++) {
    uint8_t *row = pen.row(y);
    const float down = float(y) + 0.5f - camera.horizon, depth = camera.z * camera.focal / down;
    const float far = depth / reach, fog = std::min(1.0f, 1.15f - far);
    if (fog <= 0) {
      std::memset(row, 0, size_t(kWidth) * 3);
      continue;
    }
    // In cells: a column, the place at column 0, what a column adds to it.
    const float cell = depth / camera.focal, side = -kMiddle * cell;
    const float x0 = camera.x + camera.ahead * depth - camera.across * side, dx = -camera.across * cell;
    const float y0 = camera.y + camera.across * depth + camera.ahead * side, dy = camera.ahead * cell;
    const Track track{int(x0 * kOne), int(y0 * kOne), int(dx * kOne), int(dy * kOne)};
    // Half a line there, for those that go away and those that lie across.
    const float away = cell * 0.55f, lying = depth / down * 0.55f;
    const bool turned = std::fabs(camera.across) > 0.7f;
    const float half_x = turned ? away : lying, half_y = turned ? lying : away;

    const Span all{0, kWidth};
    const Span inside = within(within(all, x0, dx, 0, Round::kWidth), y0, dy, 0, Round::kHeight);
    const Span open = edge > 0 ? within(within(inside, x0, dx, edge, Round::kWidth - edge), y0, dy, edge,
                                        Round::kHeight - edge)
                               : inside;
    // The colour for each light of the lines.
    uint8_t palette[(kLevels + 1) * 3];
    const auto mix = [&](Rgb floor, Rgb line, float strength) {
      const int from[3] = {floor.r, floor.g, floor.b}, add[3] = {line.r, line.g, line.b};
      for (int c = 0; c < 3; c++) {
        int value = int((float(from[c]) * fog + 0.5f) * kOne);
        const int step = int(float(add[c]) * fog * strength * (kOne / kLevels));
        for (int level = 0; level <= kLevels; level++, value += step)
          palette[level * 3 + c] = uint8_t(value >> 16);
      }
    };
    const float fade = std::clamp(1.6f - far * 1.7f, 0.15f, 1.0f);
    const float inner = behind ? std::clamp(1.5f - far * 1.4f, 0.1f, 1.0f) : fade;
    const uint8_t *along_x = lines_of_(1, half_x), *along_y = lines_of_(1, half_y);
    if (inside.from > 0 || inside.to < kWidth) {
      mix(Rgb(9, 5, 22), Rgb(26, 10, 44), fade);
      draw_lines(track, along_x, along_y, palette, row, levels, {0, inside.from});
      draw_lines(track, along_x, along_y, palette, row, levels, {inside.to, kWidth});
    }
    if (open.from < open.to) {
      if (behind) {
        along_x = lines_of_(2, half_x);
        along_y = lines_of_(2, half_y);
      }
      mix(Rgb(5, 7, 24), behind ? Rgb(34, 52, 146) : Rgb(26, 46, 128), inner);
      draw_lines(track, along_x, along_y, palette, row, levels, open);
    }
    if (open.from > inside.from || open.to < inside.to) {  // the part that has closed: stripes that run
      const Rgb stripe = pen::scaled(Rgb(120, 16, 54), fog), gap = pen::scaled(Rgb(34, 4, 22), fog);
      const int run = int(float(round_.at() % 100) * 0.06f * kOne);  // three pairs of stripes in 100 steps
      const auto stripes = [&](int from, int to) {
        int sum = track.x + track.y + run + (track.step_x + track.step_y) * from;
        for (int x = from; x < to; x++, sum += track.step_x + track.step_y) {
          Pen::write(row + x * 3, (sum & 0x1FFFF) < 52429 ? stripe : gap);
          levels[x] = 0;
        }
      };
      stripes(inside.from, open.from);
      stripes(open.to, inside.to);
    }

    // The machines' light: more on the lines than between them.
    const int fog256 = int(fog * 256), more = int(inner * (128.0f / kLevels) * 16);
    for (int i = 0; i < light_count; i++) {
      const float off = lights[i].depth - depth, square = kLit - off * off;
      if (square <= 0)
        continue;
      const float middle = kMiddle + lights[i].side / cell, half = std::sqrt(square) / cell;
      const int from = std::max(0, pen::ceil(middle - half)), to = std::min(kWidth - 1, pen::floor(middle + half));
      if (from > to)
        continue;
      // What is left of the light, x 2^24, a column after the other.
      constexpr float kFine = 16777216;
      const float bend = cell * cell / kLit, first = float(from) - middle;
      int left = int((square / kLit - bend * first * first) * kFine);
      int step = -int(bend * (2 * first + 1) * kFine);
      const int turn = -int(2 * bend * kFine);
      const Rgb color = kTeams[lit[i]].color;
      const int red = color.r * fog256, green = color.g * fog256, blue = color.b * fog256;
      uint8_t *q = row + from * 3;
      for (int x = from; x <= to; x++, q += 3, left += step, step += turn) {
        const int level = left >> 16;
        if (level < 24)  // too little to be seen
          continue;
        const int k = (level * level >> 8) * (41 + (levels[x] * more >> 4)) >> 8;
        q[0] = uint8_t(std::min(255, q[0] + (red * k >> 16)));
        q[1] = uint8_t(std::min(255, q[1] + (green * k >> 16)));
        q[2] = uint8_t(std::min(255, q[2] + (blue * k >> 16)));
      }
    }
  }
}

// ---- the walls ----

// Every sheet of the frame: the sides of the arena, then each wall, a sheet from a turn to the next.
void LightbikesEffect::raise_walls_() {
  std::memset(kept_, 0, sizeof(kept_));
  sheet_count_ = 0;
  const bool behind = style_ == Style::BEHIND;
  const float low = float(round_.closed()), right = float(Round::kWidth) - low, bottom = float(Round::kHeight) - low;
  Sheet rim{};
  const Rgb rim_color = round_.at() >= kAlarm ? Rgb(255, 60, 90) : Rgb(130, 70, 255);
  rim.rider = kRim;
  rim.high = kRimHigh;
  rim.color = rim_color;
  rim.body = behind ? pen::scaled(rim_color, 0.36f) : rim_color;
  rim.edge = pen::mixed(rim_color, kWhite, 0.4f);
  add_sheet_({low, low}, {right, low}, 0, 0, rim);
  add_sheet_({right, low}, {right, bottom}, 0, 0, rim);
  add_sheet_({right, bottom}, {low, bottom}, 0, 0, rim);
  add_sheet_({low, bottom}, {low, low}, 0, 0, rim);

  for (int i = 0; i < Round::kRiders; i++) {
    const Round::Rider &rider = round_.rider(i);
    const int last = round_.standing(rider) - (rider.dead ? 0 : 1);
    if (last < 1)
      continue;
    const Rgb color = kTeams[i].color;
    Sheet wall{};
    wall.rider = int8_t(i);
    wall.high = kHigh;
    wall.grows = i == leader_;
    wall.color = color;
    wall.edge = pen::mixed(color, kWhite, 0.4f);
    // Behind a rider, the walls that go one way are darker than the others.
    const Rgb bodies[2] = {behind ? pen::scaled(color, 0.6f) : color, behind ? pen::scaled(color, 0.44f) : color};
    const auto middle = [&](int j) {
      return Round::Point{float(rider.path[j].x) + 0.5f, float(rider.path[j].y) + 0.5f};
    };
    const auto raise = [&](int from, Round::Point to, int cell) {
      wall.body = bodies[to.x == float(rider.path[from].x) + 0.5f];
      add_sheet_(middle(from), to, float(from), float(cell), wall);
    };
    int from = 0;
    for (int j = 1; j < last; j++) {
      const Round::Cell *cell = rider.path + j;
      if (j < last - 1 && cell[1].x - cell[0].x == cell[0].x - cell[-1].x &&
          cell[1].y - cell[0].y == cell[0].y - cell[-1].y)
        continue;
      raise(from, middle(j), j);
      from = j;
    }
    if (!rider.dead) {  // up to the rear wheel
      const Round::Point head = round_.head(rider);
      raise(from, {head.x - float(rider.way_x()) * 0.35f, head.y - float(rider.way_y()) * 0.35f}, rider.length - 1);
    }
  }
  hide_slices_();
}

// A sheet from a point of the floor to another, `from` and `to` its cells of the path there.
void LightbikesEffect::add_sheet_(Round::Point a, Round::Point b, float from, float to, Sheet sheet) {
  Spot start = camera_.see(a.x, a.y), end = camera_.see(b.x, b.y);
  if ((start.depth < kNear && end.depth < kNear) || sheet_count_ == kSheets)
    return;
  if (start.depth < kNear) {  // what is behind the camera is cut off
    const float cut = (kNear - start.depth) / (end.depth - start.depth);
    start = {kNear, start.side + (end.side - start.side) * cut};
    from += (to - from) * cut;
  } else if (end.depth < kNear) {
    const float cut = (kNear - start.depth) / (end.depth - start.depth);
    end = {kNear, start.side + (end.side - start.side) * cut};
    to = from + (to - from) * cut;
  }
  float inverse = 1 / start.depth, end_inverse = 1 / end.depth;
  float left = kMiddle + start.side * inverse * camera_.focal, right = kMiddle + end.side * end_inverse * camera_.focal;
  if (left > right) {
    std::swap(left, right);
    std::swap(inverse, end_inverse);
    std::swap(from, to);
  }
  const int first = pen::round(left), last = std::max(first, pen::round(right) - 1);
  const float wide = std::max(0.001f, right - left);
  if (last < 0 || first >= kWidth || (sheet.grows && wide < 2))
    return;
  sheet.first = std::max(0, first);
  sheet.left = left;
  sheet.per_column = 1 / wide;
  sheet.inverse = inverse;
  sheet.inverse_gain = end_inverse - inverse;
  sheet.place = from * inverse;
  sheet.place_gain = to * end_inverse - from * inverse;
  // The first column may begin a little before the sheet: what is out of it is cut in each column.
  const float start_part = std::clamp((float(sheet.first) - left) * sheet.per_column, -1.0f, 1.0f);
  const auto line = [&](float a_end, float b_end, float one) {
    const float range = b_end - a_end, most = std::fabs(range) * 2;
    Line out;
    out.at = int((a_end + range * start_part) * one);
    out.step = int(std::clamp(range * sheet.per_column, -most, most) * one);
    out.least = int(std::min(a_end, b_end) * one);
    out.most = int(std::max(a_end, b_end) * one);
    return out;
  };
  const auto edge = [&](float high) {
    const float below = (camera_.z - high) * camera_.focal;
    return line(camera_.horizon + below * inverse, camera_.horizon + below * end_inverse, kOne);
  };
  sheet.top = edge(sheet.high);
  sheet.foot = edge(0);
  bool lit = false;  // does a light run there?
  if (style_ == Style::ARENA && sheet.rider != kRim) {
    const float behind = pulse_from(round_, float(round_.rider(sheet.rider).length) - std::max(from, to));
    lit = behind < kPulse || behind + std::fabs(to - from) > kPulses;
  }
  const Line near = line(inverse * kInverse, end_inverse * kInverse, float(1 << kInverseBits));
  Slice slice{0, uint8_t(sheet_count_), uint8_t(style_ == Style::ARENA ? 0 : kRows)};
  int at = near.at;
  for (int x = sheet.first, end_column = std::min(kWidth - 1, last); x <= end_column; x++, at += near.step) {
    slice.inverse = uint16_t(std::clamp(at, near.least, near.most) >> kInverseBits);
    if (lit) {
      const float part = unit_part((float(x) - left) * sheet.per_column);
      const float cell = (sheet.place + sheet.place_gain * part) / (inverse + sheet.inverse_gain * part);
      slice.mark = uint8_t(pulse(round_, round_.rider(sheet.rider), cell) * 255);
    }
    keep_slice_(x, slice);
  }
  sheets_[sheet_count_++] = sheet;
}

// The slices of a column stay sorted, the farthest first; when it is full, the farthest makes room.
void LightbikesEffect::keep_slice_(int x, Slice slice) {
  Slice *slices = &slices_[size_t(x) * kDeep];
  int i = kept_[x];
  if (i < kDeep) {
    for (kept_[x]++; i > 0 && slices[i - 1].inverse > slice.inverse; i--)
      slices[i] = slices[i - 1];
    slices[i] = slice;
    return;
  }
  if (slice.inverse <= slices[0].inverse)
    return;
  for (i = 1; i < kDeep && slices[i].inverse <= slice.inverse; i++)
    slices[i - 1] = slices[i];
  slices[i - 1] = slice;
}

LightbikesEffect::Rows LightbikesEffect::rows_of_(const Line &edge, int column) {
  const int at = edge.at + edge.step * column, half = std::abs(edge.step) >> 1;
  return {std::max(at - half, edge.least), std::min(at + half, edge.most)};
}

LightbikesEffect::Rows LightbikesEffect::top_of_(int x, const Sheet &sheet) const {
  if (!sheet.grows)
    return rows_of_(sheet.top, x - sheet.first);
  // The wall of the rider followed has no straight top.
  const float part = unit_part((float(x) - sheet.left) * sheet.per_column);
  const float inverse = sheet.inverse + sheet.inverse_gain * part;
  const float cell = (sheet.place + sheet.place_gain * part) / inverse;
  const float high = rising(float(round_.rider(sheet.rider).length - 1) - cell + behind_leader_);
  const float below = (camera_.z - high) * camera_.focal, half = std::fabs(sheet.inverse_gain) * sheet.per_column / 2;
  const float least = std::max(inverse - half, std::min(sheet.inverse, sheet.inverse + sheet.inverse_gain));
  const float most = std::min(inverse + half, std::max(sheet.inverse, sheet.inverse + sheet.inverse_gain));
  return {int((camera_.horizon + below * least) * kOne), int((camera_.horizon + below * most) * kOne)};
}

// Behind a rider, the walls near by are solid: what is under the top of one of them is not drawn at all.
void LightbikesEffect::hide_slices_() {
  if (style_ != Style::BEHIND)
    return;
  for (int x = 0; x < kWidth; x++) {
    Slice *slices = &slices_[size_t(x) * kDeep];
    int cover = kRows;
    for (int i = kept_[x] - 1; i >= 0; i--) {
      slices[i].mark = uint8_t(cover);
      const Sheet &sheet = sheets_[slices[i].sheet];
      if (sheet.rider != kRim && fog_(x, slices[i].inverse) == 256)
        cover = std::clamp((top_of_(x, sheet).least >> 16) + 1, 0, cover);
    }
  }
}

// How much of a wall is seen, 256ths: less with the distance, and less in front of the rider followed, who stays in
// view.
int LightbikesEffect::fog_(int x, int inverse) const {
  const int fog = fogs_[std::min(inverse >> 2, kFogs - 1)];
  if (inverse <= opens_)
    return fog;
  const float depth = kInverse / float(inverse), aside = std::fabs(float(x) - kMiddle);
  float seen = unit_part((depth - kNear) / 0.5f);
  if (aside < 21)
    seen *= 1 - 0.8f * (1 - fx::smoothstep(open_ - 0.4f, open_ + 0.4f, depth)) * (1 - fx::smoothstep(12, 21, aside));
  return int(float(fog) * seen);
}

// A slice of a wall: its body, its upper edge, its foot, and in the arena its reflection.
void LightbikesEffect::draw_slice_(Pen &pen, int x, const Slice &slice) const {
  constexpr int kStride = kWidth * 3;
  const Sheet &sheet = sheets_[slice.sheet];
  const bool rim = sheet.rider == kRim, behind = style_ == Style::BEHIND;
  const int light = behind ? 0 : slice.mark, cover = behind ? slice.mark : kRows;
  const Rows upper = top_of_(x, sheet);
  const int top = upper.least >> 16, first = std::max(0, top + 1);
  if (top >= cover)
    return;
  const Rows lower = rows_of_(sheet.foot, x - sheet.first);
  const int foot = (lower.most + 32768) >> 16, bottom = std::min(cover, foot), fog = fog_(x, slice.inverse);
  uint8_t *const column = pen.row(0) + x * 3;

  uint8_t *q = column + first * kStride;
  if (!behind) {
    if (first < bottom)
      draw_glass(q, first - top, bottom - top, foot - top, sheet.body, rim ? 107 : 210, light, fog);
  } else if (fog == 256 && !rim) {
    const Rgb body = sheet.body;
    for (int y = first; y < bottom; y++, q += kStride)
      Pen::write(q, body);
  } else {
    blend_down(q, bottom - first, sheet.body, fog * (rim ? 154 : 248) >> 8);
  }

  const Rgb edge = light ? pen::mixed(sheet.color, kWhite, 0.4f + float(light) * (0.6f / 255)) : sheet.edge;
  const int part = 256 - ((upper.least >> 8) & 255);  // of the row of its top that the wall takes
  if (top >= 0)
    blend_down(column + top * kStride, 1, edge, part * fog >> 8);
  const bool thick = slice.inverse > thick_;
  const int last = std::min(cover - 1, std::max(top + (thick ? 2 : 1), (upper.most + 32768) >> 16));
  int y = first;
  if (y == top + 1 && y <= last && !thick && upper.most - upper.least < 65536) {
    blend_down(column + y * kStride, 1, edge, (256 - (part * 154 >> 8)) * fog >> 8);
    y++;
  }
  blend_down(column + y * kStride, last + 1 - y, edge, 230 * fog >> 8);
  y = std::max(0, (lower.least + 32768) >> 16);
  blend_down(column + y * kStride, std::min(cover - 1, foot) + 1 - y, sheet.color, 115 * fog >> 8);
  if (!rim && !behind && foot >= 0)
    draw_reflection(column + (foot + 1) * kStride, kRows - 1 - foot, foot - top, sheet.color, fog);
}

// The slices of a column farther than `nearer`, those that are not drawn yet.
void LightbikesEffect::draw_slices_(Pen &pen, int x, int nearer) {
  const Slice *slices = &slices_[size_t(x) * kDeep];
  for (; drawn_[x] < kept_[x] && slices[drawn_[x]].inverse < nearer; drawn_[x]++)
    draw_slice_(pen, x, slices[drawn_[x]]);
}

// ---- what stands between the walls ----

// `nearer`: a little nearer than where it is, so that its own wall does not hide it.
void LightbikesEffect::add_thing_(Kind kind, int index, Spot spot, float nearer, float wide) {
  if (thing_count_ < kThings)
    things_[thing_count_++] = {kind, uint8_t(index), spot.depth - nearer, spot.side, wide};
}

void LightbikesEffect::add_things_(int but) {
  const bool behind = style_ == Style::BEHIND;
  thing_count_ = piece_count_ = 0;
  for (int i = 0; i < Round::kRiders; i++) {
    const Round::Rider &rider = round_.rider(i);
    if (rider.dead || i == but)
      continue;
    const Round::Point head = round_.head(rider);
    const Spot spot = camera_.see(head.x, head.y);
    if (spot.depth >= 0.8f)
      add_thing_(Kind::MACHINE, i, spot, 0.05f, behind ? 1.2f : 1.4f);
  }
  for (int i = 0; i < round_.blast_count(); i++) {
    const Round::Blast &blast = round_.blast(i);
    const Spot spot = camera_.see(float(blast.x) + 0.5f, float(blast.y) + 0.5f);
    if (round_.at() - blast.at <= kBlast && spot.depth >= 0.6f)
      add_thing_(Kind::BLAST, i, spot, 0.1f, 2);
  }
}

// The top of the wall of the rider followed, which has a thickness: from the rear wheel to under the camera, a piece
// for each cell, cut where the wall begins to rise. From the side, the wall itself shows its edge.
void LightbikesEffect::add_ribbon_(int leader) {
  constexpr float kNearest = 0.5f, kRise = 3;
  const Round::Rider &rider = round_.rider(leader);
  const Round::Point head = round_.head(rider);
  const float way_x = float(rider.way_x()), way_y = float(rider.way_y());
  Round::Point from{head.x - way_x * 0.42f, head.y - way_y * 0.42f};
  float behind = behind_leader_;  // cells from the rear wheel to `from`
  bool begun = false;
  for (int j = rider.length - 1; j >= std::max(0, rider.length - 10); j--) {
    const Round::Point to{float(rider.path[j].x) + 0.5f, float(rider.path[j].y) + 0.5f};
    if (!begun && (to.x - from.x) * way_x + (to.y - from.y) * way_y > -0.05f)
      continue;  // still in front of the wheel
    begun = true;
    const Round::Point start = from;
    from = to;
    const float dx = to.x - start.x, dy = to.y - start.y, length = std::fabs(dx) + std::fabs(dy);
    if (length < 0.01f)
      continue;
    const float ux = dx / length, uy = dy / length, passed = behind;
    behind += length;
    if (std::fabs(ux * camera_.ahead + uy * camera_.across) <= 0.86f)
      continue;
    const float near_depth = camera_.see(start.x, start.y).depth, far_depth = camera_.see(to.x, to.y).depth;
    if (near_depth < kNearest)
      continue;
    const float seen = far_depth < kNearest ? length * (near_depth - kNearest) / (near_depth - far_depth) : length;
    for (const bool rises : {false, true}) {
      const float t0 = rises ? std::clamp(kRise - passed, 0.0f, length) : 0.0f;
      const float t1 = std::min(seen, rises ? length : std::clamp(kRise - passed, 0.0f, length));
      if (t1 - t0 < 0.02f || piece_count_ == kRibbon)
        continue;
      Piece &piece = pieces_[piece_count_];
      piece.rider = uint8_t(leader);
      const auto corner = [&](Quad &quad, int i, float t, float aside) {
        const Spot spot = camera_.see(start.x + ux * t - uy * aside, start.y + uy * t + ux * aside);
        const float k = camera_.focal / std::max(kNear, spot.depth);
        quad.x[i] = kMiddle + spot.side * k;
        quad.y[i] = camera_.horizon + (camera_.z - rising(passed + t)) * k;
      };
      const auto lay = [&](Quad &quad, float aside) {
        corner(quad, 0, t0, -aside);
        corner(quad, 1, t0, aside);
        corner(quad, 2, t1, aside);
        corner(quad, 3, t1, -aside);
      };
      lay(piece.outer, kRibbonWide);
      lay(piece.inner, kRibbonCore);
      add_thing_(Kind::RIBBON, piece_count_++, camera_.see(start.x + ux * t0, start.y + uy * t0), 0.1f, 0.4f);
    }
  }
}

// From far to near: each thing once the walls behind it are drawn, then the walls in front of them all.
void LightbikesEffect::draw_things_(Pen &pen) {
  std::memset(drawn_, 0, sizeof(drawn_));
  for (int i = 1; i < thing_count_; i++) {
    const Thing thing = things_[i];
    int j = i;
    for (; j > 0 && things_[j - 1].depth < thing.depth; j--)
      things_[j] = things_[j - 1];
    things_[j] = thing;
  }
  for (int i = 0; i < thing_count_; i++) {
    const Thing &thing = things_[i];
    const float scale = camera_.focal / thing.depth;
    const int reach = pen::ceil(thing.wide * scale) + 1, middle = pen::round(kMiddle + thing.side * scale);
    const int nearer = int(std::min(65535.0f, kInverse / thing.depth));
    for (int x = std::max(0, middle - reach); x <= std::min(kWidth - 1, middle + reach); x++)
      draw_slices_(pen, x, nearer);
    draw_thing_(pen, thing);
  }
  for (int x = 0; x < kWidth; x++)
    draw_slices_(pen, x, 65536);
}

void LightbikesEffect::draw_thing_(Pen &pen, const Thing &thing) const {
  const float k = camera_.focal / thing.depth;  // pixels a cell
  const float x = kMiddle + thing.side * k, y = camera_.horizon + camera_.z * k;
  const auto glow = [&](float cy, float r, Rgb color, float strength) {
    if (x > -r && x < float(kWidth) + r)
      pen.glow(x, cy, r, color, strength);
  };
  if (thing.kind == Kind::RIBBON) {
    const Piece &piece = pieces_[thing.index];
    const Rgb color = kTeams[piece.rider].color;
    fill_quad(pen, piece.outer.x, piece.outer.y, pen::mixed(color, kWhite, 0.45f));
    fill_quad(pen, piece.inner.x, piece.inner.y, pen::scaled(color, 0.8f));
    return;
  }
  if (thing.kind == Kind::BLAST) {
    const Round::Blast &blast = round_.blast(thing.index);
    const int age = round_.at() - blast.at;
    const float t = float(age), r = std::min(24.0f, k * (0.8f + t * 0.07f));
    const Rgb color = kTeams[blast.rider].color;
    if (x > -r && x < float(kWidth) + r)
      blast_glow(pen, x, y - k * 0.5f, r, color, t / 16, 0.95f * (1 - t / kBlast));
    const int size = std::clamp(pen::round(k * 0.09f), 1, 3);
    sparks(blast, age, [&](float dx, float dy, float light, uint32_t hash) {
      const int px = pen::round(x + dx * k * 0.24f);
      const int py = pen::round(y - k * 0.3f - std::fabs(dy) * k * 0.26f + t * t * k * 0.0009f);
      for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++)
          pen.add(px + i, py + j, hash & 1 ? color : kWhite, int(light * 256));
    });
    return;
  }
  const Round::Rider &rider = round_.rider(thing.index);
  const Rgb color = kTeams[thing.index].color;
  const float way_x = float(rider.way_x()), way_y = float(rider.way_y());
  if (thing.kind == Kind::LEADER) {
    // Leans into its turns: the camera looks where it went a moment ago.
    const float turn = (fx::wrapf(float(rider.way * 64) - rider.look + 128, 256) - 128) / 40;
    glow(y - 6, 17, color, 0.42f);
    upright(pen, kCycleBackBody, kCycles[thing.index], x, y + 1, 1, false, std::clamp(turn, -1.0f, 1.0f) * 6);
    return;
  }
  const float across = way_y * camera_.ahead - way_x * camera_.across;
  const float along = way_x * camera_.ahead + way_y * camera_.across;
  const bool side = std::fabs(across) > 0.55f;
  if (style_ == Style::ARENA) {
    const Drawing &body = side ? kSideBody : along > 0 ? kBackBody : kFrontBody;
    glow(y - k * 0.4f, std::max(3.0f, k * 1.3f), color, 0.55f);
    upright(pen, body, kBikes[thing.index], x, y + 0.5f, (side ? 2.975f : 1.7f) * k / float(body.w), across < 0);
    return;
  }
  glow(y - k * 0.35f, 4 + k * 0.75f, color, k < 9 ? 0.85f : 0.5f);
  if (k < 7) {  // far away, a spark
    const int size = k < 4 ? 1 : 2;
    pen.rect(pen::round(x - float(size) / 2), pen::round(y - float(size) - k * 0.12f), size, size, kWhite);
    return;
  }
  const Drawing &body = side ? kCycleSideBody : kCycleBackBody;
  upright(pen, body, kCycles[thing.index], x, y + 0.5f, (side ? 1.5f : 1.05f) * k / float(body.w), false);
}

// ======================= the arena, from the stands =======================

void LightbikesEffect::arena_(Pen &pen) {
  constexpr float kSway = 495;  // steps
  const float turn = float(round_.at() * 256) / kSway + float(number_ * 90 % 256);
  const float sway = fx::wave(turn) * 3.4f;
  for (int y = 0; y < kArenaTop; y++)
    pen.rect(0, y, kWidth, 1, sky_[y]);
  crowd_(pen, sway);
  aim_(float(Round::kWidth) / 2 + sway, float(Round::kHeight) / 2 + 34, 28.5f, 192 - sway * 1.2f, 102, -51);
  opens_ = 65536;
  leader_ = kRim;
  draw_floor_(pen, kArenaTop, kArenaReach);
  raise_walls_();
  add_things_(kRim);
  draw_things_(pen);
  for (int i = 0; i < Round::kRiders; i++)  // who still rides
    pen.rect(3 + i * 7, 2, 5, 3, round_.rider(i).dead ? pen::scaled(kTeams[i].color, 0.18f) : kTeams[i].color);
}

// The public: its lamps, each in the colour of a rider, and those that flash.
void LightbikesEffect::crowd_(Pen &pen, float sway) const {
  Rgb lamps[Round::kRiders][2];
  const float cheer = round_.over() ? 0.36f : 0.16f;
  for (int i = 0; i < Round::kRiders; i++) {
    lamps[i][0] = pen::scaled(kTeams[i].color, cheer + 0.05f);
    lamps[i][1] = pen::scaled(kTeams[i].color, cheer + 0.7f);
  }
  const uint32_t beat = uint32_t(round_.at() >> 3);
  for (int row = 0; row < 4; row++) {
    const int y = 2 + row * 3, shift = pen::floor(sway * (1.2f - float(y) * 0.03f));
    for (int x = 0; x < kWidth; x += 2) {
      const uint32_t seat = uint32_t((x + shift) >> 1), hash = hash32(seat, uint32_t(y));
      if (hash % 4)
        pen.put(x + (row & 1), y, lamps[(hash >> 4) & 3][hash32(seat, uint32_t(y), beat) % 23 == 0]);
    }
  }
}

// ======================= behind a rider =======================

void LightbikesEffect::behind_(Pen &pen) {
  constexpr int kStay = 32;  // steps with a rider who has lost
  constexpr float kFocal = 84, kEye = 1.72f, kBack = 4.4f;
  const int at = round_.at(), first = int(number_ % uint32_t(Round::kRiders));
  const auto here = [&](int i) { return !round_.rider(i).dead || at - round_.rider(i).dead < kStay; };
  // The one of this round, then the first who still rides, then the winner.
  int followed = first;
  if (round_.over() && (!here(first) || at - round_.over() > kStay)) {
    followed = round_.winner();
  } else if (!here(first)) {
    followed = 0;
    while (round_.rider(followed).dead)
      followed++;
  }
  const Round::Rider &rider = round_.rider(followed);
  const Round::Point head = round_.head(rider);
  const float lost = rider.dead ? float(at - rider.dead) : 0.0f;
  const float won = round_.over() && followed == round_.winner() ? float(at - round_.over()) : 0.0f;
  // Half a turn around the winner: it ends in front of them as the round does, whatever time is left.
  const float turn = won > 0 ? 128 * around(won / float(Round::kSlot - kFade - round_.over())) : 0.0f;
  const float angle = rider.look + turn, back = kBack + lost * 0.05f + std::min(1.6f, won * 0.03f);
  town_(pen, angle);
  aim_(head.x, head.y, kEye + lost * 0.03f, angle, kFocal, float(kHorizon));
  camera_.x -= camera_.ahead * back;
  camera_.y -= camera_.across * back;
  open_ = back - 0.2f;
  opens_ = int(kInverse / (open_ + 0.4f));
  leader_ = followed;
  behind_leader_ = won * 0.12f;
  draw_floor_(pen, kHorizon, kBehindReach);
  uint8_t *q = pen.row(kHorizon);
  for (int x = 0; x < kWidth; x++, q += 3)
    Pen::light(q, Rgb(150, 70, 255), 128);
  raise_walls_();
  add_things_(won > 0 ? kRim : followed);
  if (!rider.dead) {
    if (!(won > 0))
      add_thing_(Kind::LEADER, followed, camera_.see(head.x, head.y), 0, 1);
    add_ribbon_(followed);
  }
  draw_things_(pen);
  map_(pen, followed);
}

// The town around, turned with the camera: 63 towers of 13 columns, their windows, a red lamp on the highest.
void LightbikesEffect::town_(Pen &pen, float angle) const {
  constexpr int kTowers = 63, kTower = 13;
  for (int y = 0; y < kHorizon; y++)
    pen.rect(0, y, kWidth, 1, sky_[y]);
  const int turn = pen::floor(fx::wrapf(angle * 3.2f, kTowers * kTower));
  const bool blink = (round_.at() >> 4) & 1;
  int tower = turn / kTower;
  for (int x = -(turn % kTower); x < kWidth; x += kTower, tower = (tower + 1) % kTowers) {
    const uint32_t hash = hash32(uint32_t(tower), 5);
    const bool highest = hash % 7 == 0;
    const int tall = 3 + int(hash % 9) + (highest ? 5 : 0), top = kHorizon - tall;
    pen.rect(x, top, kTower - 2, tall, Rgb(13, 8, 34));
    const Rgb window = hash & 16 ? Rgb(96, 170, 230) : Rgb(190, 100, 220);
    for (int column = 2; column < 9; column += 2)
      for (int y = 2; y < tall - 1; y += 2)
        if (hash32(uint32_t(tower), uint32_t(column), uint32_t(y)) % 5 < 2)
          pen.put(x + column, top + y, window);
    if (highest && blink)
      pen.put(x + 5, top - 1, Rgb(255, 80, 80));
  }
}

// The whole arena, small, in the corner.
void LightbikesEffect::map_(Pen &pen, int followed) const {
  pen.veil(159, 1, 31, 12, Rgb(0, 0, 10), 192);
  const auto dot = [&](int x, int y, Rgb color) {
    pen.put(160 + x * 29 / Round::kWidth, 2 + y * 10 / Round::kHeight, color);
  };
  for (int i = 0; i < Round::kRiders; i++) {
    const Round::Rider &rider = round_.rider(i);
    const Rgb wall = pen::scaled(kTeams[i].color, 0.75f);
    for (int j = 0, count = round_.standing(rider); j < count; j++)
      dot(rider.path[j].x, rider.path[j].y, wall);
    if (!rider.dead)
      dot(rider.x, rider.y, i == followed && (round_.at() >> 2) & 1 ? kTeams[i].color : kWhite);
  }
}

// ======================= the frame =======================

// The countdown, then the name of the winner, their top at row y.
void LightbikesEffect::words_(Pen &pen, Canvas &canvas, int y) const {
  fx::Fb fb(canvas);
  const auto write = [&](const char *text, float middle, int top, Rgb c, int scale) {
    const float left = middle - float(fx::text_width(text, scale)) / 2;
    fb.text(float(pen::round(left)), float(top), text, c.r, c.g, c.b, scale);
  };
  const int at = round_.at();
  if (at < Round::kStart) {
    constexpr const char *kCount[] = {"3", "2", "1", "GO!"};
    const int n = at / 12;
    write(kCount[n], 97, y - 4, Rgb(0, 0, 8), 3);
    write(kCount[n], 96, y - 5, n < 3 ? kWhite : Rgb(130, 255, 150), 3);
  }
  const int since = at - round_.over() - 26;
  if (!round_.over() || since <= 0)
    return;
  const Team &team = kTeams[round_.winner()];
  char text[24];
  std::snprintf(text, sizeof(text), "%s WINS!", team.name);
  const float open = fx::smoothstep(0, 10, float(since));
  const float wide = float(int(std::strlen(text)) * 12 + 8) * open;
  const int left = pen::round(96 - wide / 2), columns = pen::round(wide);
  pen.veil(left, y - 3, columns, 20, Rgb(0, 0, 10), 210);
  pen.veil(left, y - 4, columns, 1, team.color, 230);
  pen.veil(left, y + 17, columns, 1, team.color, 230);
  if (since >= 10)
    write(text, 96, y, (at >> 3) & 1 ? team.color : pen::mixed(team.color, kWhite, 0.5f), 2);
}

void LightbikesEffect::fade_(Pen &pen) const {
  const int light = std::min(round_.at(), Round::kSlot - round_.at()) * 256 / kFade;
  if (light < 256)
    for (uint8_t *q = pen.row(0), *end = q + kWidth * kRows * 3; q < end; q++)
      *q = uint8_t(*q * light >> 8);
}

void LightbikesEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) / kStepMs;
  const uint32_t number = uint32_t(step / Round::kSlot);
  const int at = int(step % Round::kSlot) + 1;
  if (!begun_ || number != number_ || at < round_.at()) {
    round_.begin(draw_of(seed_, number));
    number_ = number;
    begun_ = true;
  }
  while (round_.at() < at)  // one step, or the round so far for a mirror that joins
    round_.step();
  Pen pen(canvas.data());
  int words = 25;
  if (style_ == Style::ABOVE) {
    above_(pen);
  } else if (style_ == Style::ARENA) {
    arena_(pen);
  } else {
    behind_(pen);
    words = round_.over() ? 5 : 24;  // above the winner
  }
  words_(pen, canvas, words);
  fade_(pen);
}

void register_lightbikes(Registry &registry) { registry.effects().add<LightbikesEffect>("lightbikes"); }

}  // namespace megazillo
