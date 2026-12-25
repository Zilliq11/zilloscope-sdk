#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "beach.h"

#include <iterator>
#include <string>

namespace megazillo {

using namespace zilloscope;

namespace {

std::unique_ptr<beach::Scene> scene_of(const Params &params) {
  const std::string scene = param_text(params, "scene", "cove");
  if (scene == "sky")
    return std::make_unique<beach::Sky>();
  if (scene == "waterline")
    return std::make_unique<beach::Waterline>();
  return std::make_unique<beach::Cove>();
}

}  // namespace

namespace beach {

void Scene::start_(uint32_t seed) {
  seed_ = seed;
  Figure *const figures[] = {&her_, &baby_, &llama_, &turtle_, &legs_, &still_, &passing_};
  cells_.assign(std::size(figures) * Figure::kRoom, 0);
  for (size_t i = 0; i < std::size(figures); i++)
    figures[i]->start(toon_, &cells_[i * Figure::kRoom]);
  grain_.resize(size_t(kWidth) * kHeight);
  for (size_t i = 0; i < grain_.size(); i++)
    grain_[i] = uint8_t(hash32(seed, uint32_t(i), 3));
  for (int i = 0; i < 256; i++)
    sine_[i] = int16_t(fx::round_js(fx::isin(i) * 256));
}

bool Scene::fits() const {
  bool all = true;
  for (const Figure *figure : {&her_, &baby_, &llama_, &turtle_, &legs_, &still_, &passing_})
    all = all && figure->fits();
  return all;
}

}  // namespace beach

BeachEffect::BeachEffect(const Params &params) : pace_(params), scene_(scene_of(params)) {}

void BeachEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  scene_->start(seed_);
}

void BeachEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  Pen pen(canvas.data());
  for (uint32_t turn = 0; turn < beach::Scene::kTurns; turn++)
    scene_->pose(turn, pace_.at(beach::pose_of(elapsed_ms, turn)));
  scene_->draw(pen, pace_.at(elapsed_ms));
}

void register_beach(Registry &registry) { registry.effects().add<BeachEffect>("beach"); }

}  // namespace megazillo
