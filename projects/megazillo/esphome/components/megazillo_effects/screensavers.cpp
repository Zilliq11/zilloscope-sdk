#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "screensavers.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include "../zilloscope/types.h"
#include "cycles.h"
#include "screensavers_flying.h"
#include "screensavers_lines.h"
#include "screensavers_logo.h"
#include "screensavers_maze.h"
#include "screensavers_pipes.h"
#include "screensavers_skyline.h"

namespace megazillo {

using namespace zilloscope;

namespace {

template<typename Saver> std::unique_ptr<ScreenSaver> make() { return std::make_unique<Saver>(); }

// The savers: their names in the options, in the order of a tour that is not shuffled.
struct Entry {
  const char *name;
  std::unique_ptr<ScreenSaver> (*make)();
};
constexpr Entry kSavers[ScreensaversEffect::kCount] = {
    {"pipes", make<PipesSaver>}, {"flying", make<FlyingSaver>}, {"lines", make<LinesSaver>},
    {"logo", make<LogoSaver>},   {"maze", make<MazeSaver>},     {"skyline", make<SkylineSaver>},
};

constexpr int kShutting = ScreenSaver::kShutting, kOpening = 13;  // steps of the tube: the last ones, the first ones

}  // namespace

ScreensaversEffect::ScreensaversEffect(const Params &params)
    : shuffle_(param_bool(params, "shuffle", true)), tube_(param_bool(params, "tube", true)),
      length_(int(std::clamp(param_int(params, "duration", 45), 20L, 55L) * 1000 / long(kStepMs))), pace_(params) {
  const int stay = place_of(params, "style", {"pipes", "flying", "lines", "logo", "maze", "skyline"});  // as in kSavers
  for (int i = 0; i < kCount; i++)
    if (stay == kTour ? param_bool(params, kSavers[i].name, true) : stay == i)
      playing_[count_++] = i;
  if (count_ == 0)  // every one left out: the schema refuses it, the test bench does not
    for (; count_ < kCount; count_++)
      playing_[count_] = count_;
}

void ScreensaversEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  saver_.reset();
}

// The order of a round, before its first saver is compared with the last one of the round before.
void ScreensaversEffect::deal_(uint32_t round, int *order) const {
  std::copy(playing_, playing_ + count_, order);
  Rng draw = rng_of(seed_, round, 3);
  for (int i = count_ - 1; i > 0; i--)
    std::swap(order[i], order[fx::below(draw, i + 1)]);
}

int ScreensaversEffect::saver_of(uint32_t chapter) const {
  const uint32_t round = chapter / uint32_t(count_);
  const int place = int(chapter % uint32_t(count_));
  if (!shuffle_ || count_ == 1)
    return playing_[place];
  int order[kCount], before[kCount];
  if (count_ == 2) {  // they can only alternate
    deal_(0, order);
    return order[place];
  }
  deal_(round, order);
  if (round > 0) {
    deal_(round - 1, before);
    if (order[0] == before[count_ - 1])  // not twice in a row; this never moves the last of a round
      std::swap(order[0], order[1]);
  }
  return order[place];
}

// The picture of an old tube between two chapters: it shrinks to a line, then to a point, and opens again. The rows are
// taken from the picture in place, from the middle outwards: each one comes from itself or from farther out.
void ScreensaversEffect::shut_(Pen &pen, int at) const {
  const int left = length_ - 1 - at;
  const float open = at < kOpening ? float(at) / kOpening : left < kShutting ? float(left) / kShutting : 1.0f;
  if (open >= 1)
    return;
  const float high = std::max(0.5f, 32 * fx::smoothstep(0.35f, 1.0f, open)), wide = 96 * fx::smoothstep(0.0f, 0.4f, open);
  const int light = int((1 - fx::smoothstep(0.35f, 0.85f, open)) * 256);
  const int first = std::max(0, pen::ceil(95.5f - wide)), last = std::min(Pen::kWidth - 1, pen::floor(95.5f + wide));
  const auto shape = [&](int y, int from) {
    uint8_t *row = pen.row(y);
    if (from < 0 || first > last) {
      std::memset(row, 0, Pen::kWidth * 3);
      return;
    }
    const uint8_t *source = pen.row(from) + first * 3;
    std::memset(row, 0, size_t(first) * 3);
    for (uint8_t *q = row + first * 3, *end = row + (last + 1) * 3; q < end; q++, source++)
      *q = uint8_t(*source + ((255 - *source) * light >> 8));
    std::memset(row + (last + 1) * 3, 0, size_t(Pen::kWidth - 1 - last) * 3);
  };
  const float stretch = 32 / high;
  for (int i = 0; i < Pen::kHeight / 2; i++) {
    const float away = float(i) + 0.5f;
    const bool lit = away <= high;
    shape(32 + i, lit ? std::min(pen::floor(32 + away * stretch), Pen::kHeight - 1) : -1);
    shape(31 - i, lit ? std::max(pen::floor(32 - away * stretch), 0) : -1);
  }
}

void ScreensaversEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) / kStepMs;
  const uint32_t chapter = uint32_t(step / uint32_t(length_));
  const int at = int(step % uint32_t(length_));
  if (!saver_ || chapter != chapter_ || at < at_) {
    saver_.reset();  // before the next one is made: one at a time in memory
    saver_ = kSavers[saver_of(chapter)].make();
    saver_->begin(hash32(seed_, chapter, 1), length_);
    chapter_ = chapter;
  }
  at_ = at;
  Pen pen(canvas.data());
  saver_->draw(pen, at);
  if (tube_)
    shut_(pen, at);
}

void register_screensavers(Registry &registry) { registry.effects().add<ScreensaversEffect>("screensavers"); }

}  // namespace megazillo
