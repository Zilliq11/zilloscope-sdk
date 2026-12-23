#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "screensavers_pipes.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr Rgb kColors[] = {{226, 60, 52},  {60, 130, 240}, {70, 200, 90},  {250, 190, 50},
                           {190, 90, 230}, {60, 210, 210}, {240, 130, 50}, {214, 218, 230}};
constexpr int kColorCount = int(sizeof(kColors) / sizeof(kColors[0]));
constexpr int kWays[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
constexpr float kThick = 0.24f, kElbow = 0.36f;  // radius of a pipe, and of the ball where it turns, in cells
constexpr int kFar = 65535;

}  // namespace

void PipesSaver::begin(uint32_t seed, int) {
  rng_ = rng_of(seed, 1);
  played_ = 0;
  std::fill(std::begin(used_), std::end(used_), uint8_t(0));
  image_.assign(size_t(Pen::kWidth) * Pen::kHeight * 3, 0);
  depth_.assign(size_t(Pen::kWidth) * Pen::kHeight, uint16_t(kFar));
  count_ = fx::below(rng_, kColorCount);
  for (Pipe &pipe : pipes_)
    start_(pipe);
}

bool PipesSaver::free_(int x, int y, int z) {
  return x >= 0 && y >= 0 && z >= 0 && x < kAcross && y < kUp && z < kDeep && !used_at_(x, y, z);
}

// A new pipe in a free cell; none when it finds no room.
void PipesSaver::start_(Pipe &pipe) {
  pipe.grows = false;
  for (int i = 0; i < 60; i++) {
    const int x = fx::below(rng_, kAcross);
    const int y = fx::below(rng_, kUp);
    const int z = fx::below(rng_, kDeep);
    if (!free_(x, y, z))
      continue;
    used_at_(x, y, z) = 1;
    pipe = {true, x, y, z, fx::below(rng_, 6), 0, 0, kColors[count_++ % kColorCount]};
    ball_(float(x), float(y), float(z), kElbow, pipe.color);
    pipe.grows = turn_(pipe);
    return;
  }
}

// Its next cell: straight on two times out of three. False when it is shut in.
bool PipesSaver::turn_(Pipe &pipe) {
  int open[6], count = 0;
  bool straight = false;
  for (int way = 0; way < 6; way++)
    if (free_(pipe.x + kWays[way][0], pipe.y + kWays[way][1], pipe.z + kWays[way][2])) {
      open[count++] = way;
      straight |= way == pipe.way;
    }
  if (count == 0)
    return false;
  if (!straight || rng_.below(100) >= 68) {
    const int way = open[fx::below(rng_, count)];
    if (way != pipe.way && pipe.cells > 0)
      ball_(float(pipe.x), float(pipe.y), float(pipe.z), kElbow, pipe.color);
    pipe.way = way;
  }
  pipe.step = 0;
  pipe.cells++;
  used_at_(pipe.x + kWays[pipe.way][0], pipe.y + kWays[pipe.way][1], pipe.z + kWays[pipe.way][2]) = 1;
  return true;
}

// A shaded ball in the box, its place and its size in cells, where it is in front of what is there.
void PipesSaver::ball_(float x, float y, float z, float size, Rgb c) {
  const float near = 1 / (0.86f + z * 0.13f);  // perspective
  const float cx = 96 + (x - 10.5f) * 9 * near, cy = 32 + (y - 3) * 9 * near, r = size * 9 * near, inverse = 1 / r;
  const float fade = 1.06f - z * 0.09f;
  const int left = std::max(0, pen::ceil(cx - r)), right = std::min(Pen::kWidth - 1, pen::floor(cx + r));
  const int bottom = std::min(Pen::kHeight - 1, pen::floor(cy + r));
  for (int b = std::max(0, pen::ceil(cy - r)); b <= bottom; b++) {
    const float v = (float(b) - cy) * inverse;
    for (int a = left; a <= right; a++) {
      const float u = (float(a) - cx) * inverse, q = 1 - u * u - v * v;
      if (q < 0)
        continue;
      const float n = std::sqrt(q);
      const size_t i = size_t(b) * Pen::kWidth + size_t(a);
      const int deep = int((z - n * size + 1) * 8192);
      if (deep >= depth_[i])
        continue;
      depth_[i] = uint16_t(deep);
      const float light = std::max(0.0f, -u * 0.45f - v * 0.62f + n * 0.64f), k = (0.24f + 0.86f * light) * fade;
      const float shine = light > 0.93f ? (light - 0.93f) * 2300 * near : 0.0f;
      Pen::write(&image_[i * 3], Rgb(fx::channel(float(c.r) * k + shine), fx::channel(float(c.g) * k + shine),
                                     fx::channel(float(c.b) * k + shine)));
    }
  }
}

void PipesSaver::grow_(Pipe &pipe, int number) {
  if (!pipe.grows) {  // the box is nearly full: another try now and then
    if (played_ % 20 == number)
      start_(pipe);
    return;
  }
  pipe.step++;
  const int *way = kWays[pipe.way];
  const float gone = float(pipe.step) / kSteps;
  for (const float back : {0.11f, 0.05f, 0.0f}) {
    const float e = gone - back;
    ball_(float(pipe.x) + float(way[0]) * e, float(pipe.y) + float(way[1]) * e, float(pipe.z) + float(way[2]) * e, kThick,
          pipe.color);
  }
  if (pipe.step < kSteps)
    return;
  pipe.x += way[0];
  pipe.y += way[1];
  pipe.z += way[2];
  if (pipe.cells <= kLongest && turn_(pipe))
    return;
  ball_(float(pipe.x), float(pipe.y), float(pipe.z), kElbow, pipe.color);  // its end
  start_(pipe);
}

void PipesSaver::draw(Pen &pen, int at) {
  for (; played_ <= at; played_++)
    for (int i = 0; i < kPipes; i++)
      grow_(pipes_[i], i);
  std::memcpy(pen.row(0), image_.data(), image_.size());
}

}  // namespace megazillo
