#include "picture.h"

#include <utility>

#include "icon.h"

namespace zilloscope {

namespace {

// Keeps the first frame's rows.
class PictureSink : public ImageSink {
 public:
  explicit PictureSink(Picture &out) : out_(out) {}
  bool begin(uint16_t width, uint16_t height) override {
    out_.width = width, out_.height = height;
    out_.colors.assign(size_t(width) * height, 0);
    out_.opaque.assign(size_t(width) * height, 0);
    return true;
  }
  bool frame(uint16_t) override { return frames_++ == 0; }
  bool row(uint16_t y, const uint16_t *colors, const uint8_t *opaque) override {
    const size_t at = size_t(y) * out_.width;
    for (uint16_t x = 0; x < out_.width; x++) {
      out_.colors[at + x] = colors[x];
      out_.opaque[at + x] = opaque[x];
    }
    return true;
  }
  int frames() const { return frames_; }

 private:
  Picture &out_;
  int frames_{0};
};

}  // namespace

ImageResult picture_from_image(const uint8_t *data, size_t size, uint16_t side, Picture &out) {
  Picture decoded;
  PictureSink sink(decoded);
  ImageResult result = decode_image(data, size, side, side, sink, ImageCrop::CENTER_SQUARE);
  if (result == ImageResult::STOPPED && sink.frames() > 1)
    result = ImageResult::OK;  // an animated GIF: its first frame
  if (result == ImageResult::OK)
    out = std::move(decoded);
  return result;
}

ImageResult picture_from_jpeg(ByteReader &source, uint16_t side, Picture &out) {
  Picture decoded;
  PictureSink sink(decoded);
  const ImageResult result = decode_jpeg_image(source, side, side, sink, ImageCrop::CENTER_SQUARE);
  if (result == ImageResult::OK)
    out = std::move(decoded);
  return result;
}

void draw_picture(Canvas &canvas, int x, int y, const Picture &picture) {
  for (int row = 0; row < picture.height; row++) {
    const int py = y + row;
    if (py < 0 || py >= canvas.height())
      continue;
    const size_t at = size_t(row) * picture.width;
    for (int col = 0; col < picture.width; col++)
      if (picture.opaque[at + col])
        canvas.set(x + col, py, rgb565(picture.colors[at + col]));
  }
}

}  // namespace zilloscope
