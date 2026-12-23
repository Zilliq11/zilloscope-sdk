#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "screensavers_maze.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "screensavers_maze_art.h"

namespace megazillo {

using namespace zilloscope;
using namespace maze;

namespace {

constexpr int kDirections[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
constexpr int kStride = 26, kTurn = 11;  // steps from a crossing to the next one, steps to turn at one
constexpr int kDoor = 4, kLook = 40;     // steps from the last crossing towards the door, steps in front of it
constexpr int kStretch = 6;              // percent: how much the pace may change without a look at another maze
constexpr int kMazes = 24;               // at most
constexpr float kFocal = 56, kPerFocal = 1 / kFocal, kCentre = 95.5f;
constexpr float kBack = 0.35f;  // the eye is that far behind the walker: the walls on both sides stay in sight

constexpr int kOne = 65536;  // fixed point: of a row of bricks on the walls, of a tile on the floor and the ceiling
constexpr int fixed(float v) { return int(v * kOne); }
// On a wall, in rows of bricks from its top: the frame of a picture and what is inside it; the joint above each row.
constexpr int kRows = 8;
constexpr int kFrameTop = fixed(0.24f * kRows), kFrameBottom = fixed(0.72f * kRows);
constexpr int kPictureTop = fixed(0.28f * kRows), kPictureBottom = fixed(0.68f * kRows);
constexpr int kJoint = fixed(0.16f);
constexpr int kSlabJoint = fixed(0.08f);
constexpr Inks kPaints = make_inks(kInks);
constexpr int kPictureCount = int(sizeof(kPictures) / sizeof(kPictures[0]));
constexpr int kMostRows = 16;  // of a picture

constexpr bool pictures_fit() {
  for (const Drawing &picture : kPictures)
    if (picture.h > kMostRows)
      return false;
  return true;
}
static_assert(pictures_fit(), "a picture of screensavers_maze_art.h has more than 16 rows");
constexpr bool bricks_fit() {
  for (const char *row : kWall)
    for (const char *brick = row; *brick; brick++)
      if (*brick < '0' || *brick >= '0' + int(sizeof(kBricks) / sizeof(kBricks[0])))
        return false;
  return sizeof(kWall) / sizeof(kWall[0]) == kRows && row_length(kWall[0]) == 4 && rows_even(kWall);
}
static_assert(bricks_fit(), "kWall: 8 rows of 4 bricks, each one the number of a colour of kBricks");

// The light at a distance from the eye.
float light_at(float distance) { return std::clamp(1.25f - distance * 0.13f, 0.08f, 1.0f); }

// 256: the whole colour.
Rgb lit(Rgb c, int light) {
  return Rgb(uint8_t((c.r * light + 128) >> 8), uint8_t((c.g * light + 128) >> 8), uint8_t((c.b * light + 128) >> 8));
}

}  // namespace

void MazeSaver::begin(uint32_t seed, int length) {
  arrival_ = length - kShutting - kLook;
  // The first of the mazes of the seed whose way out is as far as the chapter is long, or nearly: the pace does the rest.
  // Two or three of them on average, seven for the shortest chapter.
  int best = 0, closest = dig_(seed, 0), last = 0;
  while (closest * 100 > arrival_ * kStretch && last + 1 < kMazes) {
    const int off = dig_(seed, ++last);
    if (off < closest) {
      closest = off;
      best = last;
    }
  }
  if (best != last)
    dig_(seed, best);
  for (int i = 0; i < kHues; i++)
    hues_[i] = hsv(uint8_t(i), 153, 255);
}

// A maze: from a corner, always on to a crossing not seen yet, drawn at random, and back when there is none. The door is
// in the outer wall, straight ahead at the end of a corridor: of all such places, the one whose walk is the closest to
// the steps there are, and the way to it is the path from the start when it is found. How many steps it is off.
int MazeSaver::dig_(uint32_t seed, int number) {
  Rng rng = rng_of(seed, 5, uint32_t(number));
  std::fill(std::begin(walls_), std::end(walls_), uint8_t(1));
  uint8_t path[kNodes];  // the direction taken at each crossing, from the start
  int length = 0, x = 1, y = 1, walk = kDoor, closest = 1 << 20;
  const auto stretch = [&] { return kStride + (length > 1 && path[length - 1] != path[length - 2] ? kTurn : 0); };
  walls_[kSide + 1] = 0;
  for (;;) {
    int open[4], count = 0;
    for (int way = 0; way < 4; way++) {
      const int u = x + kDirections[way][0] * 2, v = y + kDirections[way][1] * 2;
      if (u > 0 && v > 0 && u < kSide && v < kSide && walls_[v * kSide + u])
        open[count++] = way;
    }
    if (count == 0) {
      if (length == 0)
        return closest;
      walk -= stretch();
      const int *back = kDirections[path[--length]];
      x -= back[0] * 2;
      y -= back[1] * 2;
      continue;
    }
    const int way = open[fx::below(rng, count)];
    const int go_x = kDirections[way][0], go_y = kDirections[way][1];
    path[length++] = uint8_t(way);
    walk += stretch();
    for (int i = 0; i < 2; i++) {
      x += go_x;
      y += go_y;
      walls_[y * kSide + x] = 0;
    }
    const int ahead_x = x + go_x, ahead_y = y + go_y, off = std::abs(walk - arrival_);
    const bool outer = ahead_x == 0 || ahead_y == 0 || ahead_x == kSide - 1 || ahead_y == kSide - 1;
    if (outer && off < closest) {
      closest = off;
      std::copy(path, path + length, way_);
      way_length_ = length;
      walk_ = walk;
      door_ = ahead_y * kSide + ahead_x;
    }
  }
}

// How far the walker is on the way, in steps at the natural pace: a little faster or slower, to be there in time.
float MazeSaver::walked_(int at) const {
  return at >= arrival_ ? float(walk_) : float(at) * float(walk_) / float(arrival_);
}

MazeSaver::Eye MazeSaver::eye(int at) const {
  float left = walked_(at);
  int x = 1, y = 1;
  for (int i = 0;; i++) {
    const int way = way_[i], before = i ? way_[i - 1] : way;
    float angle = float(way * 64);
    if (way != before) {
      if (left < kTurn) {
        const int turn = ((way - before + 5) & 3) - 1;  // the shorter way round
        angle = (float(before) + float(turn) * fx::smoothstep(left / kTurn)) * 64;
        left = 0;
      } else {
        left -= kTurn;
      }
    }
    if (left < kStride || i == way_length_ - 1) {  // the last stride goes on to the door
      const float gone = left * 2 / kStride;
      return {float(x) + 0.5f + float(kDirections[way][0]) * gone, float(y) + 0.5f + float(kDirections[way][1]) * gone,
              fx::wave(angle + 64), fx::wave(angle)};
    }
    left -= kStride;
    x += kDirections[way][0] * 2;
    y += kDirections[way][1] * 2;
  }
}

// One ray for each column, from cell to cell to the first wall; then the column of that wall, from its top down.
void MazeSaver::draw_walls_(Pen &pen, const Eye &eye, float middle, int at) {
  int seen = -1;                      // the cell of the last wall met
  const Drawing *hung = nullptr;      // the picture on it
  const int start_x = pen::floor(eye.x), start_y = pen::floor(eye.y);
  const int slide = at * 256 / 60;
  for (int column = 0; column < Pen::kWidth; column++) {
    const float side = (float(column) - kCentre) * kPerFocal;
    const float rx = eye.cos - eye.sin * side, ry = eye.sin + eye.cos * side;
    const float step_x = std::fabs(1 / (rx != 0 ? rx : 1e-6f)), step_y = std::fabs(1 / (ry != 0 ? ry : 1e-6f));
    float next_x = (rx < 0 ? eye.x - float(start_x) : float(start_x + 1) - eye.x) * step_x;
    float next_y = (ry < 0 ? eye.y - float(start_y) : float(start_y + 1) - eye.y) * step_y;
    const int go_x = rx < 0 ? -1 : 1, go_y = ry < 0 ? -kSide : kSide;
    int cell = start_y * kSide + start_x;
    float distance;
    bool along;  // the wall is along x
    do {
      along = !(next_x < next_y);
      if (along) {
        distance = next_y;
        next_y += step_y;
        cell += go_y;
      } else {
        distance = next_x;
        next_x += step_x;
        cell += go_x;
      }
    } while (!walls_[cell]);  // the maze is closed
    distance = std::max(0.05f, distance);

    const float high = kFocal / distance, top = middle - high / 2;
    const int first = std::max(0, pen::ceil(top)), last = std::min(Pen::kHeight, pen::ceil(top + high));
    top_[column] = uint8_t(first);
    tall_[column] = uint8_t(std::max(0, last - first));
    const int light = int(light_at(distance) * (along ? 0.78f : 1.0f) * 256);
    const float across = fx::wrapf(along ? eye.x + rx * distance : eye.y + ry * distance, 1);  // on the wall, 0 to 1
    const float scale = distance * (kRows * kOne / kFocal);
    const int step = int(scale);
    int row = int((float(first) - top) * scale);  // of bricks, in fixed point
    uint8_t *q = pen.row(first) + column * 3;
    constexpr int kDown = Pen::kWidth * 3;

    if (cell == door_) {  // the way out
      for (int y = first; y < last; y++, q += kDown, row += step)
        Pen::write(q, lit(hues_[(row / (kOne * kRows / 128) + slide) & (kHues - 1)], light));
      continue;
    }
    if (cell != seen) {
      seen = cell;
      const uint32_t draw = hash32(uint32_t(cell % kSide), uint32_t(cell / kSide), 3);
      hung = draw % 7 == 0 ? &kPictures[(draw >> 4) % kPictureCount] : nullptr;
    }
    // The colours of this column: of its bricks, of the mortar, of the picture
    const bool joints = high > 14;  // too small farther away
    const Rgb mortar = lit(kMortar, light);
    const float even = across * 4, odd = even + 0.5f;
    const int even_brick = int(even), odd_brick = int(odd);
    const bool even_joint = joints && even - float(even_brick) < 0.09f, odd_joint = joints && odd - float(odd_brick) < 0.09f;
    Rgb bricks[kRows];
    for (int i = 0; i < kRows; i++) {
      const int brick = (i & 1 ? odd_brick : even_brick) & 3;
      bricks[i] = (i & 1 ? odd_joint : even_joint) ? mortar : lit(kBricks[kWall[i][brick] - '0'], light);
    }
    const int joint = joints ? kJoint : 0;
    const auto wall_at = [&](int at_row) {
      return (at_row & (kOne - 1)) < joint ? mortar : bricks[(at_row >> 16) & (kRows - 1)];
    };
    const bool framed = hung && across > 0.22f && across < 0.78f;
    if (!framed) {
      for (int y = first; y < last; y++, q += kDown, row += step)
        Pen::write(q, wall_at(row));
      continue;
    }
    const Rgb frame = lit(kFrame, light);
    const bool beside = across < 0.26f || across > 0.74f;
    Rgb cells[kMostRows];
    if (!beside) {
      const int u = std::min(int((across - 0.26f) / 0.48f * float(hung->w)), hung->w - 1);
      for (int i = 0; i < hung->h; i++)
        cells[i] = lit(kPaints.of[uint8_t(hung->rows[i][u])], light);
    }
    for (int y = first; y < last; y++, q += kDown, row += step) {
      if (row <= kFrameTop || row >= kFrameBottom)
        Pen::write(q, wall_at(row));
      else if (beside || row < kPictureTop || row >= kPictureBottom)
        Pen::write(q, frame);
      else
        Pen::write(q, cells[(row - kPictureTop) * hung->h / (kPictureBottom - kPictureTop)]);
    }
  }
}

// The floor and the ceiling, row by row: a row is all at one distance, and goes straight over the tiles.
void MazeSaver::draw_flats_(Pen &pen, const Eye &eye, float middle) const {
  for (int y = 0; y < Pen::kHeight; y++) {
    const bool floor = float(y) > middle;
    const float distance = 0.5f * kFocal / std::max(0.5f, std::fabs(float(y) - middle));
    const float light = light_at(distance);
    const float scale = distance * 2 * kOne;  // two tiles to a cell
    int u = int((eye.x * 2) * kOne + (eye.cos + eye.sin * (kCentre * kPerFocal)) * scale);
    int v = int((eye.y * 2) * kOne + (eye.sin - eye.cos * (kCentre * kPerFocal)) * scale);
    const int du = int(-eye.sin * scale * kPerFocal), dv = int(eye.cos * scale * kPerFocal);
    const Rgb *pair = floor ? kFloors : kCeilings;
    const Rgb colors[2] = {lit(pair[0], int(light * 256)), lit(pair[1], int(light * 256))};
    uint8_t *q = pen.row(y);
    const auto walk = [&](auto kind) {
      for (int x = 0; x < Pen::kWidth; x++, q += 3, u += du, v += dv)
        if (uint8_t(y - top_[x]) >= tall_[x])
          Pen::write(q, colors[kind(u, v)]);
    };
    if (floor)
      walk([](int a, int b) { return ((a ^ b) >> 16) & 1; });
    else
      walk([](int a, int b) { return int((a & (kOne - 1)) < kSlabJoint || (b & (kOne - 1)) < kSlabJoint); });
  }
}

void MazeSaver::draw(Pen &pen, int at) {
  Eye from = eye(at);
  from.x -= from.cos * kBack;
  from.y -= from.sin * kBack;
  const float middle = 31.5f + fx::wave(walked_(at) * 20) * 0.5f;  // up and down at each pace
  draw_walls_(pen, from, middle, at);
  draw_flats_(pen, from, middle);
}

}  // namespace megazillo
