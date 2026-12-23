#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "speedster.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../zilloscope/types.h"
#include "cycles.h"
#include "pen.h"
#include "speedster_art.h"

namespace megazillo {

using namespace zilloscope;
using namespace speedster;

namespace {

constexpr Rgb kWhite(255, 255, 255), kDark(0, 0, 20);
constexpr int kDecorEvery = 58;       // columns, for each thing beside the way
constexpr int kCardIn = 14, kCardOut = 56;  // steps of the title card: it has slid in, it goes
constexpr int kWait = 34;             // steps from the gate to the last card
constexpr int kWipeIn = 10, kWipeOut = 12;  // steps

constexpr Inks kColors = make_inks(kInks);

// The colours, `part` 256ths of the way to one.
constexpr Inks towards(Inks inks, Rgb to, int part) {
  for (Rgb &c : inks.of)
    c = Rgb(uint8_t(c.r + (to.r - c.r) * part / 256), uint8_t(c.g + (to.g - c.g) * part / 256),
            uint8_t(c.b + (to.b - c.b) * part / 256));
  return inks;
}
constexpr Inks kTrailInks = towards(kColors, kTrail, 192), kBallTrailInks = towards(kColors, kBallTrail, 128);

// v modulo n, from 0 to n - 1, below 0 too.
int modulo(int v, int n) {
  const int left = v % n;
  return left < 0 ? left + n : left;
}

// A drawing at whole pixels, its top left corner at (x, y).
void draw_at(Pen &pen, const Drawing &what, int x, int y, const Inks &inks = kColors) {
  pen.letters(what, x, y, false, [&inks](uint8_t *q, uint8_t key, int, int) { Pen::write(q, inks.of[key]); });
}

}  // namespace

// ======================= what the run and the pipe share =======================

namespace speedster {

const Inks &drawing_inks() { return kColors; }

void hills_of(int zone, int layer, int first, float *heights) {
  constexpr int kColumns = 192;
  const auto draw = [layer](int a) { return float(hash32(uint32_t(31 + layer), uint32_t(a)) % 1000) / 1000; };
  int i = 0;
  switch (zone) {
    case MEADOW:  // round hills
      for (; i < kColumns; i++) {
        const float turn = float(first + i) * 256;
        heights[i] = 9 * fx::wave(turn / 210 + float(layer * 70)) + 6 * fx::wave(turn / 97 + float(layer * 30)) +
                     2.5f * fx::wave(turn / 41);
      }
      break;
    case CANYON:  // tables of rock, a steep slope between two
      for (int block = first / 38, u = first % 38; i < kColumns; block++, u = 0) {
        const float here = draw(block) * 24 - 8, next = draw(block + 1) * 24 - 8;
        for (; u < 38 && i < kColumns; u++)
          heights[i++] = u > 30 ? here + (next - here) * float(u - 30) / 8 : here;
      }
      break;
    case NEON:  // towers, an aerial on some
      for (int block = first / 13, u = first % 13; i < kColumns; block++, u = 0) {
        const float roof = float(int(draw(block) * 24) - 6);
        const bool aerial = draw(block * 7) < 0.2f;
        for (; u < 13 && i < kColumns; u++)
          heights[i++] = aerial && u == 6 ? roof + 6 : roof;
      }
      break;
    default:  // peaks
      for (int block = first / 26, u = first % 26; i < kColumns; block++, u = 0) {
        const float a = draw(block * 2) * 22 - 6, b = draw(block * 2 + 2) * 22 - 6, low = draw(block * 2 + 1) * 10 - 14;
        for (; u < 26 && i < kColumns; u++)
          heights[i++] = u < 13 ? a + (low - a) * float(u) / 13 : low + (b - low) * float(u - 13) / 13;
      }
  }
}

void draw_ring(Pen &pen, float x, float y, int r, int at) {
  const float wide = std::fabs(fx::wave(float(at * 9))), half = wide * float(r);
  for (int j = -r; j <= r; j++) {
    const float edge = std::sqrt(float(r * r - j * j)) * wide;
    const int row = pen::round(y + float(j));
    const Rgb rim = kGold[float(j) < float(r) * -0.3f ? 0 : float(j) > float(r) * 0.4f ? 2 : 1];
    for (const int side : {-1, 1}) {
      pen.put(pen::round(x + float(side) * edge), row, rim);
      if (r > 3 && half > 2.4f)
        pen.put(pen::round(x + float(side) * (edge - 1)), row, kGold[j < 0 ? 0 : 1]);
    }
    if (half < 1)
      pen.put(pen::round(x), row, kGold[1]);
  }
}

void draw_turned(Pen &pen, const Drawing &what, float x, float y, float foot_x, float foot_y, float turn,
                 const Inks &inks, int part) {
  const float c = fx::wave(turn + 64), s = fx::wave(turn);
  const int left = pen::round(x), top = pen::round(y);
  const float w = float(what.w), h = float(what.h);
  // Where the pixel (i, j) from the foot is in the drawing: (u0 + i c + j s, v0 - i s + j c)
  const float u0 = foot_x + 0.5f, v0 = foot_y + 0.5f;
  float highest = 0, lowest = 0;
  for (const float u : {-u0, w - u0})
    for (const float v : {-v0, h - v0}) {
      highest = std::min(highest, u * s + v * c);
      lowest = std::max(lowest, u * s + v * c);
    }
  const int first = std::max(-top, pen::floor(highest)), last = std::min(Pen::kHeight - 1 - top, pen::ceil(lowest));
  // The columns of a row where 0 <= at + i step < size, and one more on each side
  const auto narrow = [](float at, float step, float inverse, float size, int &from, int &to) {
    if (inverse == 0) {
      if (at < -1 || at > size + 1)
        to = from - 1;
      return;
    }
    const float a = -at * inverse, b = (size - at) * inverse;
    from = std::max(from, pen::floor(std::min(a, b)));
    to = std::min(to, pen::ceil(std::max(a, b)));
  };
  const float across = std::fabs(c) < 0.005f ? 0 : 1 / c, along = std::fabs(s) < 0.005f ? 0 : -1 / s;
  constexpr float kFixed = 65536;
  const int step_u = int(c * kFixed), step_v = int(-s * kFixed);
  for (int j = first; j <= last; j++) {
    const float at_u = u0 + float(j) * s, at_v = v0 + float(j) * c;
    int from = -left, to = Pen::kWidth - 1 - left;
    narrow(at_u, c, across, w, from, to);
    narrow(at_v, -s, along, h, from, to);
    if (from > to)
      continue;
    int u = pen::floor(at_u * kFixed) + from * step_u, v = pen::floor(at_v * kFixed) + from * step_v;
    uint8_t *q = pen.row(top + j) + (left + from) * 3;
    for (int i = from; i <= to; i++, q += 3, u += step_u, v += step_v) {
      const int column = u >> 16, row = v >> 16;
      if (column < 0 || row < 0 || column >= what.w || row >= what.h)
        continue;
      const uint8_t key = uint8_t(what.rows[row][column]);
      if (key == '.')
        continue;
      if (part >= 256)
        Pen::write(q, inks.of[key]);
      else
        Pen::blend(q, inks.of[key], part);
    }
  }
}

void write_label(Pen &pen, const char *text, int x, int y, Rgb color) {
  pen.text(text, x, y, color);
  for (; *text; text++, x += 4) {
    if (*text == ':') {
      pen.put(x + 1, y + 1, color);
      pen.put(x + 1, y + 3, color);
    } else if (*text == '/') {
      constexpr int kSlash[] = {2, 2, 1, 0, 0};
      for (int j = 0; j < 5; j++)
        pen.put(x + kSlash[j], y + j, color);
    }
  }
}

}  // namespace speedster

// ======================= the effect =======================

struct SpeedsterEffect::View {
  Pen &pen;
  const Run &run;
  const Hare &hare;
  const Zone &zone;
  int at;
  int left, top;  // the corner of the display on the course
  float x, y;     // the feet of the hare on the display

  bool sees(float where, int margin = 40) const {
    return where > float(left - margin) && where < float(left + kWidth + margin);
  }
};

SpeedsterEffect::SpeedsterEffect(const Params &params)
    : stay_(place_of(params, "zone", {"meadow", "canyon", "neon", "glacier"})), hud_(param_bool(params, "hud", true)),
      pace_(params) {
  const std::string style = param_text(params, "style", "run");
  piped_ = style == "pipe";
  large_ = style != "course";
}

void SpeedsterEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  first_ = fx::below(rng, kZoneCount);
  zone_ = -1;
  begun_ = false;
  worked_ = 0;
  if (piped_) {
    pipe_ = std::make_unique<Pipe>();
  } else {
    runs_.resize(2);
    cut_loop_();
  }
}

int SpeedsterEffect::zone_of(uint32_t number) const {
  return stay_ != kTour ? stay_ : int((uint32_t(first_) + number % kZoneCount) % kZoneCount);
}

// The run to draw, worked out as far as the picture shows. A few more steps are worked out for each picture, of this
// run to its end, then of the next one, so that no picture has a whole run to wait for: at the speed 1, four at first,
// then three, and there is nothing left to do well before the end of the run. Only a run that nothing announced takes
// more, for its first picture: the first run, or that of a mirror that joins. The steps come from the seed and the
// number alone: when they were worked out changes no picture.
const Run &SpeedsterEffect::run_of_(uint32_t number, int at) {
  const Build &build = large_ ? kLargeBuild : kSmallBuild;
  if (!begun_ || runs_[playing_].number() != number) {
    if (begun_ && runs_[1 - playing_].number() == number)
      playing_ = 1 - playing_;
    else
      runs_[playing_].begin(build, seed_, number);
    runs_[1 - playing_].begin(build, seed_, number + 1);
    begun_ = true;
    shown_ = at;
  }
  Run &run = runs_[playing_], &next = runs_[1 - playing_];
  const int before = run.worked_out() + next.worked_out(), left = 2 * Run::kSlot - before;
  if (left > 0 && run.shows(at))
    (run.ready() ? next : run).work(1 + 2 * std::max(1, at - shown_) * left / (Run::kSlot - at));
  while (!run.shows(at))
    run.work(8);
  shown_ = at;
  worked_ = run.worked_out() + next.worked_out() - before;
  return run;
}

// A quarter of the ring of a loop, its middle in the first pixel: two bright lines inside, then blocks of two tones,
// 24 around, the outer half shifted by one, and a dark edge.
void SpeedsterEffect::cut_loop_() {
  const int inner = (large_ ? kLargeBuild : kSmallBuild).loop, wide = large_ ? 9 : 7, side = inner + wide + 1;
  loop_.assign(size_t(kLoopReach + 1) * (kLoopReach + 1), 0);
  for (int y = 0; y <= kLoopReach; y++) {
    loop_from_[y] = 1;  // nothing in this row
    loop_to_[y] = 0;
    for (int x = 0; x < side && y < side; x++) {
      const float away = std::sqrt(float(x * x + y * y)) - float(inner);
      if (away < 0 || away > float(wide))
        continue;
      int block = away > float(wide) * 0.5f + 1;
      for (int i = 1; i < 6; i++)  // the blocks of 15 degrees between the axis and this pixel
        block += float(y) * fx::wave(float(i) * 256 / 24 + 64) >= float(x) * fx::wave(float(i) * 256 / 24);
      loop_[size_t(y) * (kLoopReach + 1) + size_t(x)] =
          uint8_t(away < 1 ? 0 : away < 3 ? 1 : away > float(wide) - 1.2f ? 2 : 4 + (block & 1));
      if (loop_from_[y] > loop_to_[y])
        loop_from_[y] = uint8_t(x);
      loop_to_[y] = uint8_t(x);
    }
  }
}

// The colours of a zone, and the pattern of its ground.
void SpeedsterEffect::paint_(int zone) {
  const Zone &z = kZones[zone];
  zone_ = zone;
  for (int y = 0; y < kHeight; y++)
    sky_rows_[y] = pen::mixed(z.sky[0], z.sky[1], std::min(1.0f, float(y) / 46));
  for (int depth = 0; depth < kFade; depth++)
    for (const int layer : {kFar, kNear}) {
      const Rgb *c = layer == kFar ? z.far : z.near;
      hill_tones_[layer][0][depth] = pen::mixed(c[1], c[0], float(depth) / (kFade - 1));
      hill_tones_[layer][1][depth] = pen::scaled(hill_tones_[layer][0][depth], 0.9f);
    }
  for (int depth = 0; depth <= kDeepest; depth++) {
    const float shade = std::clamp(float(depth - 8) / 34, 0.0f, 0.8f);
    soil_[0][depth] = pen::mixed(z.soil[0], z.deep, shade);
    soil_[1][depth] = pen::mixed(zone == NEON ? kWire : z.soil[1], z.deep, shade);
  }
  constexpr int kPeriods[] = {16, 9, 8, 32};
  period_ = kPeriods[zone];
  for (int x = 0; x < kStrata; x++) {
    strata_[x] = 0;
    const int bend = pen::round(3 * fx::wave(float(x * 2)));  // of the canyon's layers
    for (int y = 0; y < period_; y++) {
      const bool second = zone == MEADOW   ? ((x + y) >> 3 ^ (x - y) >> 3) & 1
                          : zone == CANYON ? modulo(y + bend, 9) < 4
                          : zone == NEON   ? x % 16 == 0 || y == 0
                                           : ((x + (y >> 1)) >> 3 ^ y >> 3) & 1;
      strata_[x] |= uint32_t(second) << y;
    }
  }
}

void SpeedsterEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) / kStepMs;
  const uint32_t number = uint32_t(step / Run::kSlot);
  const int at = int(step % Run::kSlot), zone = zone_of(number);
  Pen pen(canvas.data());
  if (piped_) {
    pipe_->draw(pen, seed_, number, zone, at, hud_);
    return;
  }
  if (zone != zone_)
    paint_(zone);
  const Run &run = run_of_(number, at);
  const Run::Step &now = run.step(at);
  draw_run_({pen, run, large_ ? kLargeHare : kSmallHare, kZones[zone], at, now.camera_x, now.camera_y,
             float(now.x) / 64, float(now.y) / 64});
}

// ======================= the scenery of a run =======================

void SpeedsterEffect::draw_run_(const View &view) {
  survey_(view);
  sky_(view);
  hills_(view);
  loops_(view);
  decor_(view);
  ground_(view);
  devices_(view);
  gate_(view);
  rings_(view);
  machines_(view);
  puffs_(view);
  hare_(view);
  if (hud_)
    board_(view);
  cards_(view);
}

// Where the hills and the ground begin in each column of this picture.
void SpeedsterEffect::survey_(const View &view) {
  const float lift = std::clamp(float(view.top) * -0.05f, -9.0f, 9.0f);
  float heights[kWidth];
  hills_of(zone_, kFar, pen::floor(float(view.left) * 0.14f), heights);
  for (int x = 0; x < kWidth; x++)
    hill_top_[kFar][x] = int16_t(pen::round(38 - heights[x] + lift));
  hills_of(zone_, kNear, pen::floor(float(view.left) * 0.34f), heights);
  for (int x = 0; x < kWidth; x++)
    hill_top_[kNear][x] = int16_t(pen::round(50 - heights[x] * 0.8f + lift * 2));
  for (int x = 0; x < kWidth; x++)
    ground_top_[x] = int16_t(view.run.hole(view.left + x) ? kHeight : view.run.ground(view.left + x) - view.top);
}

void SpeedsterEffect::sky_(const View &view) const {
  Pen &pen = view.pen;
  int bottom = 0;
  for (int x = 0; x < kWidth; x++)
    bottom = std::max(bottom, int(std::min({hill_top_[kFar][x], hill_top_[kNear][x], ground_top_[x]})));
  bottom = std::min(bottom, kHeight);
  for (int y = 0; y < bottom; y++)
    pen.span(0, kWidth - 1, y, sky_rows_[y]);
  switch (zone_) {
    case CANYON:
      pen.glow(150, 26, 30, Rgb(255, 240, 160), 0.7f);
      pen.disc(150, 26, 9, Rgb(255, 250, 210));
      break;
    case NEON:
      for (uint32_t i = 0; i < 46; i++) {
        const uint32_t h = hash32(6, i);
        pen.put(int(h % kWidth), int((h >> 9) % 36),
                pen::scaled(kWhite, 0.35f + 0.4f * std::fabs(fx::wave(float(view.at * 2 + int(i) * 31)))));
      }
      pen.glow(40, 14, 22, Rgb(255, 120, 200), 0.5f);
      pen.disc(40, 14, 7, Rgb(255, 214, 236));
      break;
    default:  // clouds, three discs each, flat below
      for (uint32_t i = 0; i < 6; i++) {
        const uint32_t h = hash32(8, i);
        const float drift = float(view.left + view.at) * 0.05f, wide = float(9 + h % 9);
        const float x = fx::wrapf(float(i * 47 + (h >> 6) % 20) - drift, kWidth + 60) - 30;
        const int low = 5 + int((h >> 12) % 16);
        const auto puff = [&](float dx, int dy, float size) {
          Pen::rows_of_disc(x + dx, float(low + dy), wide * size, [&](int y, int left, int right) {
            if (y > low + 2)
              return;
            uint8_t *q = pen.row(y) + left * 3;
            for (int column = left; column <= right; column++, q += 3)
              Pen::blend(q, kWhite, 205);
          });
        };
        puff(wide * -0.6f, 1, 0.341f);
        puff(0, -1, 0.496f);
        puff(wide * 0.65f, 1, 0.31f);
      }
  }
}

// The two layers of hills, only where nothing hides them.
void SpeedsterEffect::hills_(const View &view) const {
  constexpr int kStride = kWidth * 3;
  const int first[2] = {pen::floor(float(view.left) * 0.14f), pen::floor(float(view.left) * 0.34f)};
  const float lift = std::clamp(float(view.top) * -0.05f, -9.0f, 9.0f);
  uint8_t layered[kHeight] = {};  // the canyon's rows of darker rock
  if (zone_ == CANYON)
    for (int y = 0; y < kHeight; y++)
      layered[y] = int(float(y) - lift) % 7 < 2;
  // Calls ink(depth, y) for each row of a column, from the top of the hill or of the display.
  const auto column = [&view](int x, int top, int bottom, const auto &ink) {
    int y = std::max(0, top);
    uint8_t *q = view.pen.row(y) + x * 3;
    for (; y < bottom; y++, q += kStride)
      Pen::write(q, ink(y - top, y));
  };
  for (int x = 0; x < kWidth; x++) {
    const int tops[2] = {hill_top_[kFar][x], hill_top_[kNear][x]}, ground = std::min(int(ground_top_[x]), kHeight);
    const int bottoms[2] = {std::min(tops[kNear], ground), ground};
    for (const int layer : {kFar, kNear}) {
      const int top = tops[layer], bottom = bottoms[layer], place = first[layer] + x;
      const Rgb(&tones)[2][kFade] = hill_tones_[layer];
      const Rgb *plain = tones[0];
      const auto fade = [](int depth) { return std::min(depth, kFade - 1); };
      if (top >= bottom)
        continue;
      if (zone_ == MEADOW && layer == kNear) {  // slanted stripes
        const int phase = place % 24;
        column(x, top, bottom, [&](int depth, int y) {
          const int at = phase + (y >> 1);
          return tones[(at < 24 ? at : at < 48 ? at - 24 : at - 48) < 3][fade(depth)];
        });
      } else if (zone_ == CANYON) {
        column(x, top, bottom, [&](int depth, int y) { return tones[layered[y]][fade(depth)]; });
      } else if (zone_ == GLACIER && layer == kFar) {  // snow on the tops
        const int snow = 5 - place % 3;
        column(x, top, bottom, [&](int depth, int) { return depth < snow ? Rgb(246, 252, 255) : plain[fade(depth)]; });
      } else {
        column(x, top, bottom, [&](int depth, int) { return plain[fade(depth)]; });
      }
      if (zone_ == NEON && place % 3 == 0 && place % 13 > 1 && place % 13 < 11)  // windows, lit or not
        for (int depth = 2; top + depth < bottom; depth += 4)
          if (hash32(uint32_t(place), uint32_t(depth), uint32_t(layer)) % 5 < 2)
            view.pen.put(x, top + depth,
                         hash32(uint32_t(place), uint32_t(depth)) % 3 ? Rgb(255, 214, 120) : Rgb(120, 240, 255));
    }
  }
}

void SpeedsterEffect::loops_(const View &view) const {
  const int radius = view.run.build().loop;
  const Rgb tones[6] = {view.zone.top[0], view.zone.top[1], view.zone.deep, view.zone.deep, view.zone.soil[0],
                        view.zone.soil[1]};
  for (int i = 0; i < view.run.loop_count(); i++) {
    const Run::Loop &loop = view.run.loop(i);
    if (!view.sees(float(loop.x), 60))
      continue;
    const int cx = loop.x - view.left, cy = loop.y - radius - view.top;
    for (int y = std::max(0, cy - kLoopReach); y <= std::min(kHeight - 1, cy + kLoopReach); y++) {
      const int dy = std::abs(y - cy), from = loop_from_[dy], to = loop_to_[dy];
      const uint8_t *quarter = &loop_[size_t(dy) * (kLoopReach + 1)];
      for (const int side : {-1, 1}) {
        const uint8_t shift = (side < 0) != (y < cy) ? 1 : 0;  // the blocks go on from a quarter to the next
        for (int dx = side < 0 ? from : std::max(from, 1); dx <= to; dx++)
          if (uint8_t *q = view.pen.at(cx + side * dx, y))
            Pen::write(q, tones[quarter[dx] < 4 ? quarter[dx] : quarter[dx] ^ shift]);
      }
    }
  }
}

// What stands beside the way, each at a place of its own along it, never near a hole, a loop, a spring or the gate.
void SpeedsterEffect::decor_(const View &view) const {
  const Run &run = view.run;
  const auto free = [&run](int x) {
    if (x < 8 || x > run.length() - 9 || run.hole(x) || run.hole(x - 8) || run.hole(x + 8) ||
        std::abs(x - run.gate()) < 30)
      return false;
    for (int i = 0; i < run.loop_count(); i++)
      if (std::abs(run.loop(i).x - x) < run.build().loop + 22)
        return false;
    for (int i = 0; i < run.spring_count(); i++)
      if (std::abs(run.spring(i).x - x) < 26)
        return false;
    return true;
  };
  for (int i = pen::floor(float(view.left - 40) / kDecorEvery); i * kDecorEvery < view.left + kWidth + 40; i++) {
    const uint32_t h = hash32(run.number(), uint32_t(i), 77);
    const int x = i * kDecorEvery + int(h % 40);
    if (h % 5 == 0 || !free(x))
      continue;
    const Drawing &what = view.zone.decor[(h >> 8) % 3];
    const float low = std::max({run.height(x), run.height(x - 5), run.height(x + 5)});
    draw_at(view.pen, what, x - what.w / 2 - view.left, pen::round(low) - what.h + 2 - view.top);
  }
}

void SpeedsterEffect::ground_(const View &view) const {
  constexpr int kStride = kWidth * 3;
  const Zone &zone = view.zone;
  for (int x = 0; x < kWidth; x++) {
    const int place = view.left + x, top = ground_top_[x];
    if (top >= kHeight)
      continue;
    const int tooth = 4 + int(hash32(uint32_t(place >> 1), 5) % 3) - (zone_ == NEON ? 3 : 0);
    int y = std::max(0, top), depth = y - top;
    uint8_t *q = view.pen.row(y) + x * 3;
    for (; y < kHeight && depth < tooth; y++, depth++, q += kStride)
      Pen::write(q, zone.top[depth < 1 ? 0 : depth < tooth - 1 ? 1 : 2]);
    if (view.run.hole(place - 1) || view.run.hole(place + 1)) {  // the wall of a hole
      for (; y < kHeight; y++, q += kStride)
        Pen::write(q, zone.deep);
      continue;
    }
    const uint32_t strata = strata_[place & (kStrata - 1)];
    int row = modulo(y + view.top, period_);
    for (; y < kHeight; y++, depth++, q += kStride) {
      Pen::write(q, soil_[strata >> row & 1][std::min(depth, kDeepest)]);
      if (++row == period_)
        row = 0;
    }
  }
}

// ======================= what is on the way =======================

// The strips that throw the hare forward, the springs.
void SpeedsterEffect::devices_(const View &view) const {
  const Run &run = view.run;
  for (int i = 0; i < run.strip_count(); i++) {
    const int from = run.strip(i);
    if (!view.sees(float(from)))
      continue;
    for (int j = 0; j < 20; j++) {
      const Rgb c = kStrip[modulo(j - view.at * 2, 8) < 4 ? 0 : 1];
      const int y = run.ground(from + j) - view.top;
      for (int row = -1; row <= 1; row++)
        view.pen.put(from + j - view.left, y + row, c);
    }
  }
  for (int i = 0; i < run.spring_count(); i++) {
    const Run::Spring &spring = run.spring(i);
    const int since = view.at - spring.at;
    if (view.sees(float(spring.x)))
      draw_at(view.pen, kSpring[since >= 0 && since < 9 ? 1 : 0], spring.x - 8 - view.left, spring.y - 9 - view.top);
  }
}

void SpeedsterEffect::gate_(const View &view) const {
  if (!view.sees(float(view.run.gate()), 60))
    return;
  constexpr int kHigh = 40;
  Pen &pen = view.pen;
  const int x = view.run.gate() - view.left, y = view.run.ground(view.run.gate()) - view.top;
  for (const int side : {-24, 24}) {
    for (int j = 0; j < kHigh; j++)
      pen.span(x + side - 1, x + side + 1, y - j, j >> 2 & 1 ? kWhite : view.zone.top[2]);
    pen.disc(float(x + side), float(y - kHigh - 2), 3, view.zone.ink);
  }
  for (int i = -22; i < 22; i++) {  // the flag, that waves
    const int high = y - kHigh + pen::round(1.2f * fx::wave(float(i * 7 + view.at * 9)));
    for (int j = 0; j < 10; j++)
      pen.put(x + i, high + j, ((i + 40) >> 2 ^ j >> 2) & 1 ? kWhite : Rgb(20, 20, 34));
  }
  const int since = view.at - view.run.gate_at();
  for (uint32_t i = 0; since >= 0 && i < 26; i++) {  // confetti
    const uint32_t h = hash32(i, 3);
    const int age = since - int((h >> 20) % 20);
    if (age < 0 || age > 40)
      continue;
    const float t = float(age), angle = float(h % 256), speed = 0.7f + float((h >> 8) % 100) / 80;
    pen.put(pen::floor(float(x) + fx::wave(angle + 64) * speed * t),
            pen::floor(float(y - 34) + fx::wave(angle) * speed * t * 0.7f + t * t * 0.018f),
            hsv(uint8_t((h >> 14) % 60 * 256 / 60), 178, 255));
  }
}

void SpeedsterEffect::rings_(const View &view) const {
  for (int i = 0; i < view.run.ring_count(); i++) {
    const Run::Ring &ring = view.run.ring(i);
    const int since = view.at - ring.at;
    if (since >= 9 || !view.sees(ring.x, 10))
      continue;
    const float x = ring.x - float(view.left), y = ring.y - float(view.top);
    if (since < 0) {
      draw_ring(view.pen, x, y, large_ ? 4 : 3, view.at + (ring.at & 15));
      continue;
    }
    for (int spark = 0; spark < 5; spark++) {  // taken
      const float angle = float(spark * 51 + ring.at * 17), away = float(since) * 0.9f;
      view.pen.add(pen::floor(x + fx::wave(angle + 64) * away), pen::floor(y + fx::wave(angle) * away), kGold[0],
                   256 - since * 256 / 9);
    }
  }
}

// The machines come towards the hare; when it bounces on one, it bursts and lets a bird go.
void SpeedsterEffect::machines_(const View &view) const {
  Pen &pen = view.pen;
  for (int i = 0; i < view.run.machine_count(); i++) {
    const Run::Machine &machine = view.run.machine(i);
    const int since = view.at - machine.at;
    if (since >= 34 || !view.sees(machine.x))
      continue;
    const float x = machine.x - float(view.left), y = machine.y - float(view.top);
    if (since < 0) {
      const int bob = machine.flies ? pen::round(1.6f * fx::wave(float(view.at * 8))) : 0;
      draw_at(pen, (machine.flies ? kDrone : kCrawler)[view.at >> 2 & 1], pen::round(x - float(since) * 0.35f - 10),
              pen::round(y - 13) + bob);
      continue;
    }
    const float t = float(since);
    if (since < 12) {
      const float light = 1 - t / 12;
      pen.ring(x, y - 7, 2 + t * 1.3f, 2, Rgb(255, 240, 200), light);
      pen.glow(x, y - 7, 12, Rgb(255, 190, 90), 0.9f * light);
      for (int piece = 0; piece < 7; piece++) {
        const float angle = float(piece * 37);
        pen.rect(pen::ceil(x + fx::wave(angle + 64) * t * 1.6f),
                 pen::ceil(y - 7 + fx::wave(angle) * t * 1.2f + t * t * 0.05f), 2, 2,
                 kColors.of[uint8_t("msl"[piece % 3])]);
      }
    }
    const int bird_x = pen::round(x + t * 1.4f), bird_y = pen::round(y - 8 - t * 1.5f);
    pen.rect(bird_x, bird_y, 3, 2, Rgb(255, 240, 120));
    pen.put(bird_x + 3, bird_y, Rgb(255, 140, 40));
    pen.put(bird_x + 2, bird_y, kColors.of[uint8_t('K')]);
    pen.rect(bird_x - 1, bird_y + (view.at >> 1 & 1 ? -2 : 1), 2, 2, kWhite);
  }
}

void SpeedsterEffect::puffs_(const View &view) const {
  for (int i = 0; i < view.run.puff_count(); i++) {
    const Run::Puff &puff = view.run.puff(i);
    const int since = view.at - puff.at;
    if (since < 0 || since >= 10 || !view.sees(puff.x))
      continue;
    const float t = float(since);
    for (const float side : {-1.0f, 1.0f})
      Pen::rows_of_disc(puff.x - float(view.left) + side * (3 + t), puff.y - float(view.top) - 1 - t * 0.3f,
                        2.6f * (1 - t / 10), [&view](int y, int left, int right) {
                          uint8_t *q = view.pen.row(y) + left * 3;
                          for (int x = left; x <= right; x++, q += 3)
                            Pen::blend(q, kWhite, 179);
                        });
  }
}

// ======================= the hare =======================

void SpeedsterEffect::hare_(const View &view) const {
  using Pose = Run::Pose;
  const Hare &hare = view.hare;
  const Run::Step &now = view.run.step(view.at);
  // The hare as it was at a step, where it was then.
  const auto draw = [&](int at, const Inks &inks, int part) {
    const Run::Step &step = view.run.step(at);
    const float x = float(step.camera_x - view.left) + float(step.x) / 64;
    const float y = float(step.camera_y - view.top) + float(step.y) / 64;
    if (step.pose == Pose::BALL) {
      const Drawing &ball = hare.ball[at >> 1 & 3];
      const float half = float(ball.h) / 2;
      draw_turned(view.pen, ball, x, y - half, float(ball.w) / 2, half, 0, inks, part);
      return;
    }
    const Drawing &body = step.pose == Pose::DASH   ? hare.dash[at % 3]
                          : step.pose == Pose::RUN  ? hare.run[step.stride]
                          : step.pose == Pose::LEAP ? hare.leap
                          : step.pose == Pose::DONE ? hare.win
                                                    : hare.idle[at >> 3 & 1];
    draw_turned(view.pen, body, x, y, float(hare.foot_x), float(hare.foot_y), float(step.turn) / 64, inks, part);
  };

  if (now.fast && now.pose != Pose::DONE)  // what it leaves behind it at full speed
    for (const int ago : {6, 4, 2})
      if (view.at > ago)
        draw(view.at - ago, kTrailInks, 87 - ago * 9);
  if (now.pose == Pose::BALL) {
    if (!now.slow)
      for (const int ago : {3, 1})
        if (view.at > ago)
          draw(view.at - ago, kBallTrailInks, 77);
    draw(view.at, kColors, 256);
    return;
  }

  // The scarf goes from the neck of the hare to where it was at the last steps, or hangs when it is still.
  constexpr int kPast = 6;
  float neck_x[kPast], neck_y[kPast];
  const float size = float(view.run.build().tall) / 27;
  const float turn = float(now.turn) / 64;
  for (int ago = 0; ago < kPast; ago++) {
    const Run::Step &step = view.run.step(std::max(0, view.at - ago));
    const float angle = float(step.turn) / 64, c = fx::wave(angle + 64), s = fx::wave(angle);
    neck_x[ago] = float(step.camera_x - view.left) + float(step.x) / 64 + size * (1.5f * c + 15.6f * s);
    neck_y[ago] = float(step.camera_y - view.top) + float(step.y) / 64 + size * (1.5f * s - 15.6f * c);
  }
  const float x = neck_x[0], y = neck_y[0];
  const int length = large_ ? 15 : 9;
  for (int i = 0; i < length; i++) {
    const int ago = (i + 2) / 3;
    const float along = float(i), pull = 0.2f + along / float(length) * 0.5f;
    const float dx = (neck_x[ago] - x) * pull - (now.slow ? along * 0.35f : 0);
    const float dy = (neck_y[ago] - y) * pull + (now.slow ? along * 0.7f : 0) +
                     fx::wave(float(view.at * 26 - i * 22)) * along * 0.13f;
    const int column = pen::round(x + dx), row = pen::round(y + dy), wide = !large_ || i > length - 4 ? 2 : 3;
    for (int j = 0; j < wide; j++)
      view.pen.put(column, row + j, j ? kScarfShade : kScarf);
  }
  draw(view.at, kColors, 256);
  if (large_) {
    const float c = fx::wave(turn + 64), s = fx::wave(turn);
    for (int i = -2; i <= 2; i++)
      view.pen.put(pen::round(x + float(i) * c), pen::round(y + float(i) * s) + 1, kScarfKnot);
  }
}

// ======================= over the picture =======================

// The rings taken, the time of the run.
void SpeedsterEffect::board_(const View &view) const {
  int taken = 0;
  while (taken < view.run.ring_count() && view.run.ring(taken).at <= view.at)
    taken++;
  char text[12];
  view.pen.veil(1, 1, 30, 9, kDark, 115);
  draw_ring(view.pen, 6, 5, 3, view.at);
  std::snprintf(text, sizeof(text), "%d", taken);
  write_label(view.pen, text, 12, 3, kWhite);
  const int seconds = std::min(view.at, view.run.gate_at()) * int(kStepMs) / 1000;
  view.pen.veil(166, 1, 25, 9, kDark, 115);
  std::snprintf(text, sizeof(text), "%d:%02d", seconds / 60 % 10, seconds % 60);
  write_label(view.pen, text, 172, 3, kWhite);
}

// The title of the run, its end, and the slanted bars between two runs.
void SpeedsterEffect::cards_(const View &view) const {
  Pen &pen = view.pen;
  const Rgb ink = view.zone.ink;
  // A card that slides in from the right: in, from 0 to 1.
  const auto card = [&](float in, const char *title, const char *line) {
    const int wide = Pen::text_width(title, 2) + 30;
    const int x = pen::round(float(kWidth + 12) - float(wide + 8) * fx::smoothstep(std::min(in, 1.0f)));
    const Rgb paper = pen::mixed(view.zone.top[2], Rgb(10, 10, 40), 0.55f);
    for (int y = 0; y < 24; y++)
      pen.span(x + 10 - (y >> 1), x + 9 - (y >> 1) + wide, 20 + y, y < 2 || y > 21 ? ink : paper);
    pen.text(title, x + 17, 25, Rgb(), 2);
    pen.text(title, x + 16, 24, ink, 2);
    pen.text(line, x + 15, 36, kWhite);
  };
  char text[16];
  const int since = view.at - view.run.gate_at() - kWait;
  if (view.at < kCardOut) {
    std::snprintf(text, sizeof(text), "RUN %d", int(view.run.number() % 9) + 1);
    card(float(view.at) / kCardIn, view.zone.name, text);
  } else if (since > 0) {
    std::snprintf(text, sizeof(text), "%d RINGS", view.run.ring_count());
    card(float(since) / 12, "RUN DONE!", text);
  }
  const int left = view.at - Run::kSlot + kWipeOut;
  const float shut = view.at < kWipeIn ? 1 - float(view.at) / kWipeIn : float(left) / kWipeOut;
  if (shut <= 0)
    return;
  bool barred[24];
  for (int i = 0; i < 24; i++)
    barred[i] = float(i) / 24 < shut * 1.05f;
  for (int y = 0; y < kHeight; y++) {
    uint8_t *q = pen.row(y);
    for (int x = 0, bar = y % 24; x < kWidth; x++, q += 3) {
      if (barred[bar])
        Pen::write(q, view.zone.top[2]);
      if (++bar == 24)
        bar = 0;
    }
  }
}

void register_speedster(Registry &registry) { registry.effects().add<SpeedsterEffect>("speedster"); }

}  // namespace megazillo
