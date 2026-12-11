#pragma once
// The core's image decoder: a PNG, a GIF (animated or not) or a JPEG decoded to the size asked, in RGB565 with an
// opacity for each pixel, frame by frame and row by row (a sink receives them). The same bytes give the same pixels on the device,
// in the simulator and in the mirrors: integer arithmetic only, written here rather than borrowed from the platform
// (the tiles mode's study, decision 17: remote icons, and the media mode's cover art). Checked by
// tests/image-decoding/vectors.txt (tests/contracts_test.cpp), natively and in WebAssembly.
//
// PNG: every colour type and bit depth, the palette's and tRNS's transparency; not interlaced (UNSUPPORTED); the chunks'
// CRCs and the zlib stream's Adler-32 checked; colour management (gAMA, iCCP...) ignored: the bytes are the colours.
// GIF: global and local palettes, transparency, interlaced frames, frames smaller than the screen and their disposal
// (2: back to transparent, as browsers do; 3: back to the previous picture); a frame lasts its delay, 100 ms for a
// delay of 0, 10 ms at least (as the compiled icons, icons.py).
// JPEG (jpeg_decoder.h): baseline and extended sequential, gray or YCbCr (or RGB), libjpeg-turbo's pixels; decoded
// reduced in its DCT (1/8, 1/4 or 1/2) when the picture stays at least as large as the output, then resized as the
// others; opaque.
//
// Resizing: each pixel of the output is the average of the source's area it covers, weighted by that area and by
// the source's opacity (an exact box filter, upscaling included); it is opaque from an average opacity of 128. Then
// RGB565 by truncation (icons.py's rgb565). At the source's size, the pixels are the source's. Cropped first if asked
// (ImageCrop): a cover that is not square, a YouTube thumbnail in 4:3 or 16:9, keeps its centred square.
//
// Memory: a PNG is inflated as a stream (a window of 32 KB, two rows of the source, one of the output); a GIF needs its
// screen twice (RGBA) and 16 KB for its codes; a JPEG one row of MCUs at its scale (two with chroma smoothed vertically)
// and its Huffman tables (1.4 KB each). Allocated during the call, freed after it.
#include <cstddef>
#include <cstdint>

namespace zilloscope {

enum class ImageResult : uint8_t {
  OK,
  NOT_AN_IMAGE,  // neither a PNG, a GIF nor a JPEG
  TRUNCATED,     // the data ends too soon
  CORRUPT,       // a CRC, a checksum, a code or a size that does not hold
  UNSUPPORTED,   // an interlaced PNG, an unknown critical chunk, a progressive or arithmetic coded JPEG...
  TOO_LARGE,     // beyond kMaxImageSide, kMaxGifPixels or kMaxGifFrames
  STOPPED,       // the sink asked to stop
};
const char *image_result_name(ImageResult result);  // "ok", "not_an_image", "truncated"...

constexpr uint32_t kMaxImageSide = 4096;      // a source's width and height
constexpr uint32_t kMaxGifPixels = 512 * 512;  // a GIF's screen
constexpr uint32_t kMaxGifFrames = 1000;

// Receives the decoded image. Returning false stops the decoding (STOPPED).
class ImageSink {
 public:
  virtual ~ImageSink() = default;
  // The output's size, once, before the first frame.
  virtual bool begin(uint16_t width, uint16_t height) = 0;
  // A frame begins, shown for `duration_ms` (0 for a PNG); its rows follow, from the top.
  virtual bool frame(uint16_t duration_ms) = 0;
  // A row of the frame: `width` colours (RGB565) and as many opacities (1 opaque, 0 transparent, its colour then 0).
  virtual bool row(uint16_t y, const uint16_t *colors, const uint8_t *opaque) = 0;
};

// What of the source is resized.
enum class ImageCrop : uint8_t {
  NONE,           // all of it
  CENTER_SQUARE,  // its centred square, as wide as its shorter side (the margins' halves rounded down)
};

// Decodes `data` at `width` x `height` (0 for either: the image's own, cropped).
ImageResult decode_image(const uint8_t *data, size_t size, uint16_t width, uint16_t height, ImageSink &sink,
                         ImageCrop crop = ImageCrop::NONE);
class ByteReader;
// Decodes a JPEG from `source` in one pass, as decode_image would the same bytes: a download decoded as it arrives
// (jpeg_decoder.h), on a microcontroller without the memory to hold it whole.
ImageResult decode_jpeg_image(ByteReader &source, uint16_t width, uint16_t height, ImageSink &sink,
                              ImageCrop crop = ImageCrop::NONE);
// The image's size, from its header; false if it is neither a PNG, a GIF nor a JPEG.
bool image_size(const uint8_t *data, size_t size, uint16_t &width, uint16_t &height);

}  // namespace zilloscope
