#include "remote_icon.h"

#include <map>

namespace zilloscope {

void OwnedIcon::rebind() {
  icon.name = name.c_str();
  icon.palette = palette.empty() ? nullptr : palette.data();
  icon.palette_size = uint8_t(palette.size() > 255 ? 255 : palette.size());
  icon.frames = frames.empty() ? nullptr : frames.data();
  icon.frame_count = uint16_t(frames.size());
  icon.pixels = pixels.empty() ? nullptr : pixels.data();
}

namespace {

// Collects the frames as palette indices (one byte a pixel), the palette growing as the colours appear.
class IndexingSink : public ImageSink {
 public:
  bool begin(uint16_t width, uint16_t height) override {
    width_ = width, height_ = height;
    return true;
  }
  bool frame(uint16_t duration_ms) override {
    if (durations.size() >= kMaxIconFrames) {
      too_large = true;
      return false;
    }
    durations.push_back(duration_ms < 10 ? 10 : duration_ms);
    indices.resize(indices.size() + size_t(width_) * height_, 0);
    return true;
  }
  bool row(uint16_t y, const uint16_t *colors, const uint8_t *opaque) override {
    uint8_t *out = &indices[indices.size() - size_t(width_) * height_ + size_t(y) * width_];
    for (uint16_t x = 0; x < width_; x++)
      out[x] = opaque[x] ? index_of_(colors[x]) : 0;
    return true;
  }

  std::vector<uint16_t> palette{0};  // index 0: transparent
  std::vector<uint16_t> durations;
  std::vector<uint8_t> indices;
  bool too_large{false};

 private:
  uint8_t index_of_(uint16_t color) {
    auto found = known_.find(color);
    if (found != known_.end())
      return found->second;
    if (palette.size() < 255) {  // icon.h's palette_size: 255 entries, the transparent one among them
      const uint8_t index = uint8_t(palette.size());
      palette.push_back(color);
      known_.emplace(color, index);
      return index;
    }
    // A full palette: the nearest of its colours (RGB888 distance, the first of equals).
    const Rgb want = rgb565(color);
    uint32_t best = UINT32_MAX;
    uint8_t index = 1;
    for (size_t i = 1; i < palette.size(); i++) {
      const Rgb have = rgb565(palette[i]);
      const int dr = int(want.r) - have.r, dg = int(want.g) - have.g, db = int(want.b) - have.b;
      const uint32_t distance = uint32_t(dr * dr + dg * dg + db * db);
      if (distance < best) {
        best = distance;
        index = uint8_t(i);
      }
    }
    known_.emplace(color, index);
    return index;
  }

  uint16_t width_{0}, height_{0};
  std::map<uint16_t, uint8_t> known_;
};

}  // namespace

ImageResult icon_from_image(const uint8_t *data, size_t size, uint16_t icon_size, OwnedIcon &out) {
  IndexingSink sink;
  const ImageResult result = decode_image(data, size, icon_size, icon_size, sink);
  if (sink.too_large)
    return ImageResult::TOO_LARGE;
  if (result != ImageResult::OK)
    return result;
  const uint8_t bits = sink.palette.size() <= 16 ? 4 : 8;
  const uint32_t row_bytes = bits == 4 ? (uint32_t(icon_size) + 1) / 2 : icon_size;
  const uint32_t frame_bytes = row_bytes * icon_size;
  if (uint64_t(frame_bytes) * sink.durations.size() > kMaxIconPixelBytes)
    return ImageResult::TOO_LARGE;
  OwnedIcon icon;
  icon.name = out.name;
  icon.palette = sink.palette;
  icon.pixels.assign(size_t(frame_bytes) * sink.durations.size(), 0);
  for (size_t f = 0; f < sink.durations.size(); f++) {
    icon.frames.push_back({uint32_t(f * frame_bytes), sink.durations[f]});
    const uint8_t *from = &sink.indices[f * size_t(icon_size) * icon_size];
    uint8_t *to = &icon.pixels[f * frame_bytes];
    for (uint32_t y = 0; y < icon_size; y++)
      for (uint32_t x = 0; x < icon_size; x++) {
        const uint8_t index = from[y * icon_size + x];
        if (bits == 8)
          to[y * row_bytes + x] = index;
        else
          to[y * row_bytes + x / 2] |= uint8_t(x % 2 == 0 ? index << 4 : index);
      }
  }
  icon.icon.width = icon.icon.height = icon_size;
  icon.icon.bits = bits;
  out.palette.swap(icon.palette);
  out.frames.swap(icon.frames);
  out.pixels.swap(icon.pixels);
  out.icon.width = out.icon.height = icon_size;
  out.icon.bits = bits;
  out.rebind();
  return ImageResult::OK;
}

}  // namespace zilloscope
