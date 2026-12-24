#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "demo.h"

#include "../zilloscope/types.h"
#include "demo_home.h"
#include "demo_pc.h"
#include "tour.h"

namespace megazillo {

using namespace zilloscope;
using demo::HomeStyle;
using demo::kSteps;
using demo::Moment;
using demo::PcStyle;

namespace {

constexpr int kFlash = 9, kFade = 10;  // steps: the white a chapter begins with, the black it ends in
// The looks of the chapters all come again after so many: they count in hundredths of the circle of hues, by threes and
// fours, and, for the place over the land, in 256ths.
constexpr uint64_t kLooks = 19200;

}  // namespace

DemoEffect::DemoEffect(const Params &params)
    : pc_(param_text(params, "style", "home") == "pc"), count_(pc_ ? int(PcStyle::kCount) : int(HomeStyle::kCount)),
      // In the order of the chapters: those of the other style are not there, and leave the tour
      stay_(pc_ ? place_of(params, "chapter", {"tunnel", "land", "knot", "bump", "dots"})
                : place_of(params, "chapter",
                           {"copper", "scroller", "rotozoom", "solids", "ball", "beads", "twister", "circles"})),
      words_(demo::words_of(param_text(params, "text", demo::kWords))), pace_(params) {}

void DemoEffect::start(Canvas &, Rng &rng) {
  look_ = fx::below(rng, 60);
  first_ = fx::below(rng, count_);
  if (pc_)
    style_ = std::make_unique<PcStyle>();
  else
    style_ = std::make_unique<HomeStyle>();
}

Moment DemoEffect::moment_of_(uint64_t step) const {
  const uint64_t number = step / uint64_t(kSteps), count = uint64_t(count_);
  const int at = int(step % uint64_t(kSteps));
  if (stay_ != kTour)
    return {stay_, at, int((number + uint64_t(look_)) % kLooks), number * uint64_t(kSteps), words_};
  const uint64_t place = number + uint64_t(first_), turn = place / count;
  const int chapter = int(place % count);
  const uint64_t times = turn - (chapter < first_ ? 1 : 0);  // that it has been there since the start
  return {chapter, at, int((turn + uint64_t(look_)) % kLooks), times * uint64_t(kSteps), words_};
}

void DemoEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const Moment moment = moment_of_(pace_.at(elapsed_ms) / kStepMs);
  Pen pen(canvas.data());
  style_->draw(pen, moment);
  if (stay_ == kTour)
    style_->prepare((moment.chapter + 1) % count_, moment.step);
  if (moment.step < kFlash) {
    const float left = 1 - float(moment.step) / kFlash;
    pen.veil(0, 0, Pen::kWidth, Pen::kHeight, Rgb(255, 255, 255), pen::round(left * left * 256));
  }
  if (moment.step > kSteps - kFade)
    pen.veil(0, 0, Pen::kWidth, Pen::kHeight, Rgb(), (moment.step - kSteps + kFade) * 256 / kFade);
}

void register_demo(Registry &registry) { registry.effects().add<DemoEffect>("demo"); }

}  // namespace megazillo
