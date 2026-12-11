// Native test of the image decoder's robustness (components/zilloscope_gfx/image_decoder.h): every file of
// tests/image-decoding/files/ cut at every length, and with bytes changed (a seeded choice), must give a result
// without reading or writing out of bounds (tools/run_tests.py --sanitize builds it with AddressSanitizer), and a sink
// that stops must stop it. Its pixels are the contracts' (tests/image-decoding/vectors.txt, tests/contracts_test.cpp).
// It also prints the memory a decoding allocates at its peak (operator new counted), for an icon and a picture.
//
//   zs_image_decoder_test <tests folder>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "../components/zilloscope_gfx/image_decoder.h"
#include "../components/zilloscope_gfx/jpeg_decoder.h"

using namespace zilloscope;

// Every allocation counted: the bytes held, and their peak.
static size_t g_held = 0, g_peak = 0;

void *operator new(size_t size) {
  size_t *block = static_cast<size_t *>(std::malloc(size + sizeof(max_align_t)));
  if (block == nullptr)
    std::abort();
  *block = size;
  g_held += size;
  if (g_held > g_peak)
    g_peak = g_held;
  return reinterpret_cast<char *>(block) + sizeof(max_align_t);
}
// The decoders' own allocations (new (std::nothrow)) counted too, and freed by the delete below: the sanitizers
// would otherwise give them their own allocator.
void *operator new(size_t size, const std::nothrow_t &) noexcept { return operator new(size); }
void operator delete(void *pointer) noexcept {
  if (pointer == nullptr)
    return;
  size_t *block = reinterpret_cast<size_t *>(static_cast<char *>(pointer) - sizeof(max_align_t));
  g_held -= *block;
  std::free(block);
}
void operator delete(void *pointer, size_t) noexcept { operator delete(pointer); }

namespace {

int g_failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

// Counts what it gets, checks its order, and stops after `stop_after` rows when asked to.
class Sink : public ImageSink {
 public:
  explicit Sink(int stop_after = -1) : stop_after_(stop_after) {}
  bool begin(uint16_t width, uint16_t height) override {
    width_ = width, height_ = height;
    return true;
  }
  bool frame(uint16_t) override {
    next_ = 0;
    return true;
  }
  bool row(uint16_t y, const uint16_t *colors, const uint8_t *opaque) override {
    ordered = ordered && y == next_++ && y < height_;
    for (uint16_t x = 0; x < width_; x++)
      sum += colors[x] + opaque[x];
    return ++rows != stop_after_;
  }
  bool ordered{true};
  int rows{0};
  uint32_t sum{0};

 private:
  int stop_after_;
  uint16_t width_{0}, height_{0}, next_{0};
};

const char *const kFiles[] = {"gray1.png", "gray16_key.png", "rgb8_key.png", "palette4.png", "rgba16.png",
                              "fixed.png", "split.png", "photo.png", "still.gif", "disposal.gif",
                              "interlaced.gif", "two_colors.gif", "pillow.gif", "enc_420.jpg", "enc_440.jpg",
                              "enc_mixed.jpg", "enc_restart.jpg", "enc_gray22.jpg", "enc_no_tables.jpg",
                              "pillow_420.jpg", "pillow_444_optimized.jpg"};

// Gives the bytes `step` at a time, as a download would.
class ChunkReader : public ByteStream {
 public:
  ChunkReader(const uint8_t *data, size_t size, size_t step) : data_(data), size_(size), step_(step) {}
  size_t read(uint8_t *buffer, size_t max) override {
    size_t n = size_ - at_ < step_ ? size_ - at_ : step_;
    n = n < max ? n : max;
    for (size_t i = 0; i < n; i++)
      buffer[i] = data_[at_ + i];
    at_ += n;
    return n;
  }

 private:
  const uint8_t *data_;
  size_t size_, at_{0}, step_;
};

// A JPEG decoded as it arrives (ByteReader over a reader, a small buffer) gives what the whole bytes give.
bool same_streamed(const uint8_t *data, size_t size, uint16_t width, uint16_t height, ImageCrop crop, size_t step) {
  if (!is_jpeg(data, size))
    return true;  // decode_image would not take it for a JPEG; a download is streamed once its signature is seen
  Sink whole, streamed;
  const ImageResult expected = decode_image(data, size, width, height, whole, crop);
  ChunkReader reader(data, size, step);
  ByteReader source(reader, 64);
  const ImageResult result = decode_jpeg_image(source, width, height, streamed, crop);
  const bool same = result == expected && streamed.rows == whole.rows && streamed.sum == whole.sum && streamed.ordered;
  if (!same)
    std::printf("  streamed %s (%d rows), whole %s (%d rows)\n", image_result_name(result), streamed.rows,
                image_result_name(expected), whole.rows);
  return same;
}

std::vector<uint8_t> read(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

}  // namespace

int main(int argc, char **argv) {
  if (argc != 2) {
    std::printf("usage: zs_image_decoder_test <tests folder>\n");
    return 2;
  }
  const std::string folder = std::string(argv[1]) + "/image-decoding/files/";
  uint32_t seed = 12345;
  auto random = [&]() {
    seed = seed * 1103515245u + 12345u;
    return seed >> 8;
  };
  int decodings = 0;
  for (const char *name : kFiles) {
    const std::vector<uint8_t> whole = read(folder + name);
    check(!whole.empty(), std::string(name) + " read");
    Sink full;
    check(decode_image(whole.data(), whole.size(), 0, 0, full) == ImageResult::OK && full.ordered,
          std::string(name) + ": decoded whole");
    const bool jpeg = std::string(name).find(".jpg") != std::string::npos;
    if (jpeg)
      for (size_t step : {size_t(1), size_t(7), size_t(300)})
        for (ImageCrop crop : {ImageCrop::NONE, ImageCrop::CENTER_SQUARE}) {
          check(same_streamed(whole.data(), whole.size(), 0, 0, crop, step) &&
                    same_streamed(whole.data(), whole.size(), 9, 9, crop, step),
                std::string(name) + ": streamed " + std::to_string(step) + " bytes at a time");
          decodings += 2;
        }
    // Cut at every length: never OK before the end of a PNG, nor before a JPEG's EOI; a result always (streamed: the
    // same).
    for (size_t length = 0; length < whole.size(); length++) {
      if (jpeg) {
        check(same_streamed(whole.data(), length, 7, 5, ImageCrop::NONE, 1 + length % 13),
              std::string(name) + ": streamed, cut at " + std::to_string(length));
        decodings++;
      }
      Sink sink;
      const ImageResult result = decode_image(whole.data(), length, 7, 5, sink);
      decodings++;
      check(sink.ordered, std::string(name) + ": rows in order, cut at " + std::to_string(length));
      if (std::string(name).find(".png") != std::string::npos ||
          (std::string(name).find(".jpg") != std::string::npos && length + 2 < whole.size()))
        check(result != ImageResult::OK, std::string(name) + ": cut at " + std::to_string(length) + " is not OK");
    }
    // Bytes changed: 300 tries of 1 to 4 bytes, at three sizes (a JPEG at 1/8, and with its centred square).
    for (int attempt = 0; attempt < 300; attempt++) {
      std::vector<uint8_t> data = whole;
      const int changes = 1 + int(random() % 4);
      for (int c = 0; c < changes; c++)
        data[random() % data.size()] = uint8_t(random());
      Sink sink;
      const int kind = attempt % 3;
      const uint16_t w = kind == 0 ? 9 : kind == 1 ? 0 : 3, h = kind == 0 ? 4 : kind == 1 ? 0 : 3;
      const ImageCrop crop = kind == 2 ? ImageCrop::CENTER_SQUARE : ImageCrop::NONE;
      decode_image(data.data(), data.size(), w, h, sink, crop);
      decodings++;
      if (jpeg) {
        check(same_streamed(data.data(), data.size(), w, h, crop, 1 + random() % 500),
              std::string(name) + ": streamed, changed bytes, try " + std::to_string(attempt));
        decodings++;
      }
      check(sink.ordered, std::string(name) + ": rows in order, changed bytes, try " + std::to_string(attempt));
    }
    // A sink that stops.
    Sink stopping(2);
    check(decode_image(whole.data(), whole.size(), 0, 0, stopping) == ImageResult::STOPPED && stopping.rows == 2,
          std::string(name) + ": stopped by its sink");
  }
  // The memory a decoding takes at its peak.
  struct Measure {
    const char *file;
    uint16_t width, height;
    ImageCrop crop = ImageCrop::NONE;
  };
  const Measure kMeasures[] = {{"../../../projects/megazillo/assets/icons/youtube_views_48.gif", 0, 0},
                               {"photo.png", 0, 0},
                               {"photo.png", 48, 48},
                               {"window.png", 64, 64},
                               {"enc_thumbnail.jpg", 0, 0},
                               {"enc_thumbnail.jpg", 48, 48, ImageCrop::CENTER_SQUARE},
                               {"pillow_420.jpg", 0, 0}};
  for (const Measure &m : kMeasures) {
    const std::vector<uint8_t> data = read(folder + m.file);
    Sink sink;
    const size_t before = g_held;
    g_peak = g_held;
    const ImageResult result = decode_image(data.data(), data.size(), m.width, m.height, sink, m.crop);
    check(result == ImageResult::OK, std::string("measure ") + m.file);
    std::printf("memory: %s at %ux%u, %zu bytes at the peak\n", m.file, unsigned(m.width), unsigned(m.height),
                g_peak - before);
  }
  check(std::string(image_result_name(ImageResult::TOO_LARGE)) == "too_large", "result names");
  std::printf("image decoder: %d decodings, %d failure(s)\n", decodings, g_failures);
  return g_failures == 0 ? 0 : 1;
}
