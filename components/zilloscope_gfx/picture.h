#pragma once
// A picture downloaded for a mode (a media player's cover): the first frame of an image, its centred square, decoded
// by the core's decoder (image_decoder.h) at a size of the view's, kept in RGB565 with an opacity for each pixel
// (unlike an icon, no palette: a photo keeps its colours). The same bytes give the same pixels everywhere; drawn
// without state, its colours widened as an icon's (icon.h, rgb565).
#include <cstddef>
#include <cstdint>
#include <vector>

#include "canvas.h"
#include "image_decoder.h"

namespace zilloscope {

struct Picture {
  uint16_t width{0}, height{0};
  std::vector<uint16_t> colors;  // RGB565, row by row
  std::vector<uint8_t> opaque;   // 1 opaque, 0 transparent
};

// Decodes `data`'s centred square at `side` x `side` (its first frame only) into `out`. On failure `out` is left as it
// was.
ImageResult picture_from_image(const uint8_t *data, size_t size, uint16_t side, Picture &out);

class JpegSource;
// The same from a JPEG read as it comes (a download decoded as it arrives: jpeg_decoder.h), the same pixels.
ImageResult picture_from_jpeg(JpegSource &source, uint16_t side, Picture &out);

// Draws `picture` with its top left corner at (x, y), its transparent pixels left as they are.
void draw_picture(Canvas &canvas, int x, int y, const Picture &picture);

}  // namespace zilloscope
