#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "storm_window.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace storm {

using namespace zilloscope;

namespace {

constexpr Rgb kWhite(255, 255, 255);
constexpr Rgb kWetStreet(24, 22, 40);
constexpr Rgb kBoltBehind(230, 230, 255);  // the bolt, out of focus
constexpr Rgb kRoofLight(255, 40, 40), kStreetLamp(255, 180, 90), kRearLights(255, 60, 40), kHeadlights(255, 236, 190);
constexpr Rgb kDropRim(150, 170, 220);
constexpr Rgb kSill(58, 42, 40), kSillEdge(110, 82, 70), kSillLit(220, 220, 255);
constexpr Rgb kBar(30, 24, 34), kBarEdge(58, 48, 60), kBarLit(200, 200, 240);
constexpr Rgb kTail(16, 14, 24), kFur(112, 92, 140), kFurLit(235, 235, 255);
constexpr Rgb kMug(190, 60, 50), kMugEdge(236, 110, 80), kSteam(230, 230, 240);

constexpr Glare::Look kGlow{0.18f, 0.55f, 150, true, 0.45f, 1.2f, 110};

// The houses: far away, and near.
constexpr Houses::Look kFar{true, 56, 46}, kNear{false, 60, 30};
constexpr int kMirror = 56;  // the row from which the wet street mirrors the city

// The painting of a round, piece by piece.
constexpr int kSkyRows = 4, kBlurRows = 4, kBlurColumns = 12, kSmallRows = 4;  // of a piece
constexpr int kSky = 0, kFarHouses = kSky + kHeight / kSkyRows, kNearHouses = kFarHouses + Houses::kFarPieces;
constexpr int kBlurAcross = kNearHouses + Houses::kNearPieces, kBlurDown = kBlurAcross + kHeight / kBlurRows;
constexpr int kSharpen = kBlurDown + kWidth / kBlurColumns, kShrink = kSharpen + 1;
constexpr int kPieces = kShrink + kHeight / 4 / kSmallRows;

// ======================= out of focus =======================

// Each value becomes the sum of the five around it; past an end, the value there again. Three times over, it makes the
// soft edges of a lens out of focus.
template<int N> void sum_of_five(const uint16_t (&from)[N], uint16_t (&to)[N]) {
  int sum = from[0] * 3 + from[1] + from[2];
  for (int i = 0; i < N; i++) {
    to[i] = uint16_t(sum);
    sum += from[std::min(i + 3, N - 1)] - from[std::max(i - 2, 0)];
  }
}
// 125 times the values, blurred: 255 x 125 still fits.
template<int N> void blur(uint16_t (&line)[N]) {
  uint16_t other[N];
  sum_of_five(line, other);
  sum_of_five(other, line);
  sum_of_five(line, other);
  std::memcpy(line, other, sizeof(line));
}

// ======================= the shape of a drop =======================

// For each radius, by eighths of a pixel: how wide its rows are, and the row of the city that each of them holds.
constexpr int kEighths = 8, kLargest = 29, kReach = 5;  // up to 3.6 pixels; rows and columns on each side
struct DropShape {
  struct Row {
    int8_t half;      // columns on each side of the middle one, -1: none
    int8_t core;      // those that are not of the rim, -1: none
    uint8_t cell;     // the row of the small city
    uint8_t between;  // and how much of the next one, in 256ths
  };
  Row rows[2 * kReach + 1];
  int16_t across[2 * kReach + 1];  // where each column looks at the city: to the left of the drop, in 16ths of a pixel
};
struct DropShapes {
  DropShape of[kLargest + 1];
};
constexpr DropShapes make_shapes() {
  DropShapes shapes{};
  for (int size = 0; size <= kLargest; size++) {
    const float r = float(size) / kEighths;
    for (int v = -kReach; v <= kReach; v++) {
      DropShape::Row &row = shapes.of[size].rows[v + kReach];
      row.half = row.core = -1;
      for (int u = 0; u <= kReach; u++) {
        const float square = float(u * u) + float(v * v) * (v < 0 ? 0.62f : 0.95f);  // longer at the top
        if (square <= r * r)
          row.half = int8_t(u);
        if (square <= r * r * 0.6f)
          row.core = int8_t(u);
      }
      const float y = (33 - float(v) * 24 / (r > 1.2f ? r : 1.2f)) / 4;  // upside down
      const float cell = y < 0 ? 0 : y > 14 ? 14 : y;
      row.cell = uint8_t(cell);
      row.between = uint8_t((cell - float(int(cell))) * 256);
    }
    for (int u = -kReach; u <= kReach; u++)
      shapes.of[size].across[u + kReach] = int16_t(float(u) * 9 / (r > 1 / 0.6f ? r * 0.6f : 1) * 16);
  }
  return shapes;
}
constexpr DropShapes kShapes = make_shapes();
constexpr int kSmall = 11;  // eighths: up to this radius a drop is half clear

// A light far away and out of focus: a disc, brighter at its rim.
void draw_blot(Pen &pen, float cx, float cy, float r, Rgb color, float light) {
  const float core = (r - 1) * (r - 1);
  const int rim = part(light), middle = part(light * 0.72f);
  Pen::rows_of_disc(cx, cy, r, [&](int y, int left, int right) {
    const float dy = float(y) - cy;
    uint8_t *q = pen.row(y) + left * 3;
    for (int x = left; x <= right; x++, q += 3) {
      const float dx = float(x) - cx;
      Pen::light(q, color, dx * dx + dy * dy > core ? rim : middle);
    }
  });
}

}  // namespace

// ======================= painted once a round =======================

Window::Window(bool cat) : cat_(cat), sharp_(size_t(kWidth) * kHeight * 3), soft_(size_t(kWidth) * kHeight * 3) {}

int Window::pieces_() const { return kPieces; }

void Window::begin_() { houses_.begin(round_.seed, round_.number, 11); }

void Window::paint_(int piece) {
  const Mood &mood = kMoods[round_.mood];
  if (piece < kFarHouses) {
    paint_sky(sharp_.data(), piece * kSkyRows, (piece + 1) * kSkyRows, kHeight, mood, round_.number);
  } else if (piece < kNearHouses) {
    houses_.paint(sharp_.data(), mood, kFar, piece - kFarHouses);
  } else if (piece < kBlurAcross) {
    houses_.paint(sharp_.data(), mood, kNear, piece - kNearHouses);
  } else if (piece < kBlurDown) {  // the signs come after: their light out of focus is drawn at each step
    blur_rows_((piece - kBlurAcross) * kBlurRows, (piece - kBlurAcross + 1) * kBlurRows);
  } else if (piece < kSharpen) {
    blur_columns_((piece - kBlurDown) * kBlurColumns, (piece - kBlurDown + 1) * kBlurColumns);
  } else if (piece == kSharpen) {
    Pen pen(sharp_.data());
    hang_signs(signs_, houses_.rng(), 6, 186, 14, 52);
    for (const Sign &sign : signs_)
      draw_sign(pen, sign, 1);
    for (int y = kMirror; y < kHeight; y++) {
      const uint8_t *above = pen.row(2 * kMirror - 1 - y);
      uint8_t *q = pen.row(y);
      for (int x = 0; x < kWidth; x++, q += 3, above += 3) {
        Pen::write(q, kWetStreet);
        Pen::blend(q, Rgb(above[0], above[1], above[2]), part(0.4f));
      }
    }
  } else {
    shrink_rows_((piece - kShrink) * kSmallRows, (piece - kShrink + 1) * kSmallRows);
  }
}

void Window::blur_rows_(int from, int to) {
  uint16_t line[kWidth];
  for (int y = from; y < to; y++)
    for (int k = 0; k < 3; k++) {
      const uint8_t *sharp = sharp_.data() + y * kWidth * 3 + k;
      uint8_t *soft = soft_.data() + y * kWidth * 3 + k;
      for (int x = 0; x < kWidth; x++)
        line[x] = sharp[x * 3];
      blur(line);
      for (int x = 0; x < kWidth; x++)
        soft[x * 3] = uint8_t((line[x] * 8389u + (1u << 19)) >> 20);  // over 125
    }
}

// Down the columns, and lighter: what is out of focus shows its lights.
void Window::blur_columns_(int from, int to) {
  constexpr uint32_t kLighter = 14680;  // 1.75 / 125, in 2^20ths
  uint16_t line[kHeight];
  for (int i = from * 3; i < to * 3; i++) {
    uint8_t *soft = soft_.data() + i;
    for (int y = 0; y < kHeight; y++)
      line[y] = soft[y * kWidth * 3];
    blur(line);
    for (int y = 0; y < kHeight; y++)
      soft[y * kWidth * 3] = uint8_t(fx::min(255u, line[y] * kLighter >> 20));
  }
}

void Window::shrink_rows_(int from, int to) {
  for (int y = from; y < to; y++) {
    uint16_t sums[kCellsWide * 3] = {};
    const uint8_t *sharp = sharp_.data() + y * 4 * kWidth * 3;
    for (int i = 0; i < 4; i++)
      for (int x = 0; x < kWidth; x++, sharp += 3) {
        uint16_t *sum = sums + (x >> 2) * 3;
        sum[0] = uint16_t(sum[0] + sharp[0]);
        sum[1] = uint16_t(sum[1] + sharp[1]);
        sum[2] = uint16_t(sum[2] + sharp[2]);
      }
    for (int i = 0; i < kCellsWide * 3; i++)
      small_[y][i] = uint8_t(sums[i] >> 4);
  }
}

// ======================= at each step =======================

// A drop that runs down: it sticks, then goes, faster and faster.
struct Window::Runner {
  float x0, y, r;
  uint32_t hash;
  // Its way is not straight.
  float x(float at) const { return x0 + 4.8f * (float(lattice_noise(8, at / 8, float(hash % 97))) / 255 - 0.5f); }
};

Window::Runner Window::runner_(int index, int at) const {
  const uint32_t period = 210 + hash32(uint32_t(index), 3) % 150;
  const CycleAt now = cycle_at(uint64_t(at), period, hash32(uint32_t(index), 4) % period);
  Runner runner;
  runner.hash = hash32(round_.seed + round_.number, uint32_t(index), now.index, 21);
  runner.x0 = float(4 + runner.hash % 184);
  runner.r = 1.7f + float((runner.hash >> 9) % 10) / 9;
  const float way = float(now.at) / float(period) * 1.35f, stops = way * 5, stop = fx::floor(stops);
  runner.y = -4 + 78 * (stop + fx::smoothstep(0.35f, 1, stops - stop)) / 5 * (0.9f + 0.1f * way);
  return runner;
}

void Window::draw(Pen &pen, int at) {
  const Flash flash(lightning_, at);
  draw_city_(pen, flash);
  draw_far_lights_(pen, at);

  constexpr int kDrops = 84, kRunners = 13;
  for (uint32_t i = 0; i < kDrops; i++) {  // those that stay: they grow, then are gone
    const uint32_t period = 240 + hash32(i, 41) % 260;
    const CycleAt now = cycle_at(uint64_t(at), period, hash32(i, 42) % period);
    const float age = float(now.at) / float(period);
    if (age > 0.96f)
      continue;
    const uint32_t hash = hash32(round_.seed + round_.number, i, now.index, 43);
    const float size = i % 5 == 0 ? 2.2f + float((hash >> 24) % 9) / 7 : 0.8f + float((hash >> 20) % 9) / 10;
    draw_drop_(pen, float(hash % kWidth), float((hash >> 9) % kGlass), std::max(0.7f, size * std::min(1.0f, age * 4)),
               flash, 256);
  }
  for (int i = 0; i < kRunners; i++) {
    const Runner runner = runner_(i, at);
    if (runner.y >= -3)
      draw_runner_(pen, runner, flash);
  }

  draw_frame_(pen, flash);
  if (cat_) {
    draw_cat_(pen, at, flash);
    draw_mug_(pen, at);
  }
}

// The city out of focus, copied; a flash lights the clouds in the same pass.
void Window::draw_city_(Pen &pen, const Flash &flash) const {
  constexpr int kLit = 50;  // rows
  const uint8_t *soft = soft_.data();
  if (!(flash.light > 0)) {
    std::memcpy(pen.row(0), soft, size_t(kGlass) * kWidth * 3);
    return;
  }
  const Glare glare(flash, kGlow, float(flash.strike.id % 50));
  uint8_t light[kWidth];
  for (int y = 0; y < kLit; y++) {
    glare.row(light, y);
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3, soft += 3) {
      const int k = light[x];
      q[0] = uint8_t(std::min(255, soft[0] + (Glare::kColor.r * k >> 8)));
      q[1] = uint8_t(std::min(255, soft[1] + (Glare::kColor.g * k >> 8)));
      q[2] = uint8_t(std::min(255, soft[2] + (Glare::kColor.b * k >> 8)));
    }
  }
  std::memcpy(pen.row(kLit), soft, size_t(kGlass - kLit) * kWidth * 3);

  constexpr int kSeen = 9, kTall = 44, kHalf = 6;  // steps, rows, columns on each side
  if (!flash.bolt() || flash.age >= kSeen)
    return;
  for (int y = 0; y < kTall; y++) {
    const float bend = float(lattice_noise(9, float(y) / 7, float(flash.strike.id % 90))) / 255;
    const int x = pen::round(float(flash.strike.x) + 5 * bend - 2 + float(y) * 0.1f);
    for (int u = -kHalf; u <= kHalf; u++)
      pen.add(x + u, y, kBoltBehind, part(flash.light * (1 - float(std::abs(u)) / (kHalf + 1)) * 0.8f));
  }
}

// The neon signs, the red lights of the roofs, the cars and the street lamps, all out of focus.
void Window::draw_far_lights_(Pen &pen, int at) const {
  constexpr float kEdge = 8, kSoft = 11;  // around a sign, in pixels
  constexpr int kMostHalf = 24;           // the half of a side, with its edge
  for (const Sign &sign : signs_) {
    const float light = light_of(sign, at), half_w = float(sign.w) / 2 + kEdge, half_h = float(sign.h) / 2 + kEdge;
    const int left = sign.x + (sign.w + 1) / 2, top = sign.y + (sign.h + 1) / 2;
    const int reach_x = std::min(pen::ceil(half_w), kMostHalf), reach_y = std::min(pen::ceil(half_h), kMostHalf);
    // The letters are lost, a wave stands for them along the sign.
    const auto shape = [&](int i, float half, bool along, float k) {
      const float edge = fx::smoothstep(0, kSoft, half - float(std::abs(i)));
      return int(256 * k * edge * (along ? 0.72f + 0.16f * fx::isin(i * (sign.down ? 42 : 62)) : 1.0f));
    };
    int across[2 * kMostHalf + 1];
    for (int u = -reach_x; u <= reach_x; u++)
      across[u + reach_x] = shape(u, half_w, !sign.down, 1);
    const int first = std::max(-reach_x, -left), last = std::min(reach_x, kWidth - 1 - left);
    for (int v = std::max(-reach_y, -top); v <= reach_y && top + v < kGlass; v++) {
      const int row = shape(v, half_h, sign.down, light);
      if (row <= 0)
        continue;
      const Rgb color(uint8_t(sign.color.r * row >> 8), uint8_t(sign.color.g * row >> 8),
                      uint8_t(sign.color.b * row >> 8));
      uint8_t *q = pen.row(top + v) + (left + first) * 3;
      for (int u = first; u <= last; u++, q += 3)
        Pen::light(q, color, across[u + reach_x]);
    }
  }

  for (const Houses::Mast *mast = houses_.begin_masts(); mast != houses_.end_masts(); mast++)
    pen.glow(mast->x, mast->y, 4, kRoofLight, 0.5f + 0.4f * fx::isin(at * 4 + mast->x));

  constexpr int kCars = 9, kLamps = 5, kAway = 260;
  for (int i = 0; i < kCars; i++) {
    const bool right = i & 1;
    const float far = float(at) * (0.5f + float(i % 4) * 0.13f);
    const float x = fx::wrapf(float(hash32(uint32_t(i), 31) % kAway) + (right ? far : -far), kAway) - 34;
    for (int lamp = 0; lamp < 2; lamp++)
      draw_blot(pen, x + float(lamp * 6), float(55 + i % 3 * 2), 3.6f, right ? kRearLights : kHeadlights, 0.42f);
  }
  for (int i = 0; i < kLamps; i++)
    draw_blot(pen, float(18 + i * 39), 45, 4.4f, kStreetLamp, 0.36f);
}

// A drop holds the city upside down, brighter, with a dark edge above and a light one below. solid: in 256ths.
void Window::draw_drop_(Pen &pen, float x, float y, float r, const Flash &flash, int solid) const {
  const int size = std::min(pen::round(r * kEighths), kLargest);
  const DropShape &shape = kShapes.of[size];
  const int left = pen::round(x), middle = pen::round(y);
  const float light = 1.9f * (1.08f + flash.light * 1.2f);
  const int core = part(light), dark = part(light * 0.6f), bright = part(light * 1.2f);
  const int rim = part(0.38f + 0.4f * flash.light);
  for (int v = -kReach; v <= kReach; v++) {
    const DropShape::Row &row = shape.rows[v + kReach];
    if (row.half < 0 || middle + v < 0 || middle + v >= kHeight)
      continue;
    const uint8_t *above = small_[row.cell], *below = small_[row.cell + 1];
    const bool foot = v * 20 > size;  // under 0.4 of the radius
    const int first = std::max(-row.half, -left), last = std::min(int(row.half), kWidth - 1 - left);
    uint8_t *q = pen.row(middle + v) + (left + first) * 3;
    for (int u = first; u <= last; u++, q += 3) {
      const int cell = std::clamp((left * 16 - shape.across[u + kReach]) >> 6, 0, kCellsWide - 1) * 3;
      const int k = std::abs(u) <= row.core ? core : v < 0 ? dark : bright;
      for (int i = 0; i < 3; i++) {
        const int held = above[cell + i] + ((below[cell + i] - above[cell + i]) * row.between >> 8);
        int color = std::min(255, held * k >> 8);
        if (size <= kSmall)
          color = (color + q[i]) >> 1;
        if (foot)
          color += ((i == 0 ? kDropRim.r : i == 1 ? kDropRim.g : kDropRim.b) - color) * rim >> 8;
        q[i] = uint8_t(q[i] + ((color - q[i]) * solid >> 8));
      }
    }
  }
  const float exact = float(size) / kEighths;
  if (uint8_t *q = pen.at(left - pen::round(exact * 0.4f), middle - pen::round(exact * 0.5f)))
    Pen::blend(q, kWhite, (size > kSmall ? part(0.85f) : part(0.42f)) * solid >> 8);
}

// Its trail, wiped clean: the sharp city, for a while, and small drops left behind.
void Window::draw_runner_(Pen &pen, const Runner &runner, const Flash &flash) const {
  constexpr int kTrail = 48;  // rows
  const int half = runner.r > 2.2f ? 1 : 0;
  for (int y = std::max(0, pen::ceil(runner.y) - kTrail); y < kGlass && float(y) < runner.y; y++) {
    const float solid = 0.75f - (runner.y - float(y)) / 64;
    if (solid <= 0)
      continue;
    const int x = pen::round(runner.x(float(y)));
    const uint8_t *sharp = sharp_.data() + (y * kWidth + x) * 3;
    for (int u = -half; u <= half; u++)
      if (uint8_t *q = pen.at(x + u, y)) {
        const uint8_t *from = sharp + u * 3;
        const Rgb color(uint8_t(std::min(255, from[0] * 6 / 5)), uint8_t(std::min(255, from[1] * 6 / 5)),
                        uint8_t(std::min(255, from[2] * 5 / 4)));
        Pen::blend(q, color, part(solid * (u ? 0.45f : 0.8f)));
      }
    if ((uint32_t(y) + runner.hash % 9) % 9 == 0)
      draw_drop_(pen, float(x), float(y), 1, flash, part(solid + 0.2f));
  }
  draw_drop_(pen, runner.x(runner.y), runner.y, runner.r + 0.8f, flash, 256);
}

void Window::draw_frame_(Pen &pen, const Flash &flash) const {
  pen.rect(0, kGlass, kWidth, kHeight - kGlass, kSill);
  pen.rect(0, kGlass, kWidth, 1, pen::mixed(kSillEdge, kSillLit, flash.light * 0.8f));
  for (const int x : {0, 95, 190}) {
    pen.rect(x, 0, 2, kGlass, kBar);
    pen.rect(x, 0, 1, kGlass, pen::mixed(kBarEdge, kBarLit, flash.light * 0.7f));
  }
}

// The cat follows one of the drops with its head, and starts at the lightning.
void Window::draw_cat_(Pen &pen, int at, const Flash &flash) const {
  static constexpr Inks kInks = make_inks(kCatInks);
  static constexpr Drawing kHead = drawing(kCatHead), kBody = drawing(kCatBody);
  constexpr int kX = 150, kY = 31, kWatched = 3, kJump = 10;
  const Runner watched = runner_(kWatched, at);
  const bool starts = flash.light > 0.5f && flash.age < kJump;
  const int turned = pen::round(std::clamp((watched.x(watched.y) - kX) / 40, -2.0f, 2.0f));
  const Rgb rim = pen::mixed(kFur, kFurLit, flash.light);

  for (int i = 0; i < 26; i++) {  // its tail, ruffled when it starts
    const float along = float(i) / 26, x = kX + 20 + float(i) * 0.75f;
    const float y = 59 - (starts ? 5 : 2.6f) * along * along * 3 * (0.6f + 0.4f * fx::isin(at * 2 - i * 8));
    pen.disc(x, y, starts ? 2.1f : 1.6f, kTail);
    pen.put(pen::round(x), pen::round(y - (starts ? 2 : 1)), rim);
  }
  // The edge of a drawing, on the left and above, takes the light.
  const auto put = [&](const Drawing &art, int x, int y) {
    pen.letters(art, x, y, false, [&](uint8_t *q, uint8_t letter, int px, int py) {
      const int i = px - x, j = py - y;
      const bool edge = i == 0 || art.rows[j][i - 1] == '.' || j == 0 || art.rows[j - 1][i] == '.';
      Pen::write(q, edge ? rim : kInks.of[letter]);
    });
  };
  put(kBody, kX, kY + kHead.h - (starts ? 1 : 0));
  put(kHead, kX + turned, kY - (starts ? 2 : 0));
}

void Window::draw_mug_(Pen &pen, int at) const {
  const int x = round_.number & 1 ? 114 : 24, y = kGlass - 7;
  pen.rect(x, y, 8, 8, kMug);
  pen.rect(x, y, 1, 8, kMugEdge);
  pen.rect(x + 8, y + 2, 2, 1, kMug);  // its handle
  pen.rect(x + 9, y + 2, 1, 4, kMug);
  pen.rect(x + 8, y + 5, 2, 1, kMug);
  for (int i = 0; i < 14; i++)
    if (uint8_t *q = pen.at(pen::round(float(x + 4) + (1 + float(i) * 0.15f) * fx::isin(i * 16 - at * 4)), y - 1 - i))
      Pen::blend(q, kSteam, part(0.34f * (1 - float(i) / 14)));
}

}  // namespace storm
}  // namespace megazillo
