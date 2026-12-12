#include "paint_mode.h"

#include <cstring>

#include "paint.h"

namespace zilloscope {

void PaintMode::render(Canvas &canvas, const ModeContext &ctx) {
  const Canvas *drawing = this->drawing_.get();
  if (drawing == nullptr || drawing->width() != canvas.width() || drawing->height() != canvas.height()) {
    canvas.clear();
    return;
  }
  std::memcpy(canvas.data(), drawing->data(), size_t(canvas.width()) * canvas.height() * 3);
}

bool PaintMode::draw(const uint8_t *ops, size_t length, uint16_t width, uint16_t height) {
  if (paint::measure(ops, length) < 0)
    return false;
  if (!this->drawing_ || this->drawing_->width() != width || this->drawing_->height() != height)
    this->drawing_.reset(new Canvas(width, height));
  return paint::apply(*this->drawing_, ops, length);
}

void PaintMode::load(const uint8_t *pixels, uint16_t width, uint16_t height) {
  this->clear(width, height);
  std::memcpy(this->drawing_->data(), pixels, size_t(width) * height * 3);
}

void PaintMode::clear(uint16_t width, uint16_t height) {
  if (!this->drawing_ || this->drawing_->width() != width || this->drawing_->height() != height)
    this->drawing_.reset(new Canvas(width, height));
  else
    this->drawing_->clear();
}

void zilloscope_mode_paint_register(Registry &registry) {
  registry.modes().add<PaintMode>("paint");
}

}  // namespace zilloscope
