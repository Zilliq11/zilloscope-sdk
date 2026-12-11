#pragma once
// The core's JPEG decoder, used by image_decoder.h: a baseline JPEG (or an extended sequential one: Huffman coded, 8
// bits), one or three components, decoded row by row at its size or reduced in the DCT to 1/2, 1/4 or 1/8, into RGB
// rows.
//
// Written for a microcontroller: one row of MCUs held at a time (two when the chroma is smoothed vertically), never the
// whole picture (a 640 x 640 cover at 1/8: about 2 KB); Huffman codes read through a 9-bit table; 32-bit integer
// arithmetic only, wrapping (a corrupt file cannot overflow it); blocks without AC coefficients take a short path; at
// 1/8 a block is its DC coefficient alone.
//
// The same bytes give the same pixels everywhere, and the same as libjpeg-turbo's decoder at the same scale (so
// Pillow's, which makes the vectors: tests/image-decoding/make_vectors.py): its integer inverse DCT ("islow") and its
// reduced ones (4x4, 2x2, 1x1), its choice of each component's DCT size, its chroma upsampling (the triangle filter,
// "fancy", above 1/8; replication otherwise), its YCbCr to RGB conversion, with their rounding; its colour space guess
// (JFIF, Adobe, component ids); its standard Huffman tables for a scan that defines none (Motion JPEG). This software
// is based in part on the work of the Independent JPEG Group.
//
// Refused (UNSUPPORTED): progressive, arithmetic coded, lossless, hierarchical and 12-bit JPEGs, two or four
// components (CMYK), components spread over several scans, sampling ratios that are not whole, a height given by DNL.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "image_decoder.h"

namespace zilloscope {

// Receives the decoded picture: its size once, then its rows from the top, `width` RGB triplets each. Returning false
// stops the decoding (STOPPED).
class JpegRows {
 public:
  virtual ~JpegRows() = default;
  // The scale to decode at (1, 2, 4 or 8), once the picture's size is known: the decoding then goes on in one pass.
  virtual int scale(uint16_t width, uint16_t height) { return 1; }
  virtual bool begin(uint16_t width, uint16_t height) = 0;
  virtual bool row(const uint8_t *rgb) = 0;
};

// Bytes read as they come (a download): read() puts up to `max` bytes in `buffer` and returns how many, 0 at the end
// (or on an error).
class ByteStream {
 public:
  virtual ~ByteStream() = default;
  virtual size_t read(uint8_t *buffer, size_t max) = 0;
};

// A JPEG's bytes as the decoder reads them, each once, in order: all held (a file in memory), or read from a
// ByteStream as the decoding goes, a few kilobytes held (a download decoded as it arrives, on a microcontroller without
// the memory for the whole file). The same bytes give the same pixels and the same result either way.
class JpegSource {
 public:
  JpegSource(const uint8_t *data, size_t size) : at_(data), end_(data + (data != nullptr ? size : 0)) {}
  explicit JpegSource(ByteStream &reader, size_t chunk = 1024) : reader_(&reader), chunk_(chunk) {}
  JpegSource(const JpegSource &) = delete;
  JpegSource &operator=(const JpegSource &) = delete;

  // The byte `k` ahead, -1 past the end.
  int peek(size_t k) {
    if (size_t(end_ - at_) <= k && !fetch(k + 1))
      return -1;
    return at_[k];
  }
  // Passes `n` bytes; false if they end first.
  bool skip(size_t n);
  // `n` bytes held together, then passed (valid until the next read); nullptr if they end first.
  const uint8_t *take(size_t n) {
    if (size_t(end_ - at_) < n && !fetch(n))
      return nullptr;
    const uint8_t *p = at_;
    at_ += n;
    return p;
  }
  // The decoder's fast path: the bytes held, [at, end).
  const uint8_t *at() const { return at_; }
  const uint8_t *end() const { return end_; }
  void advance(size_t n) { at_ += n; }
  // At least `want` bytes held from at(), reading more; false if the bytes end first.
  bool fetch(size_t want);

 private:
  const uint8_t *at_{nullptr}, *end_{nullptr};
  ByteStream *reader_{nullptr};
  size_t chunk_{1024};
  std::vector<uint8_t> buffer_;
  bool done_{false};
};

// A JPEG's signature: FF D8 FF.
bool is_jpeg(const uint8_t *data, size_t size);
// The JPEG's size, from its frame header (OK); TRUNCATED, CORRUPT, UNSUPPORTED or TOO_LARGE otherwise.
ImageResult jpeg_size(const uint8_t *data, size_t size, uint16_t &width, uint16_t &height);
// Decodes `data` at 1/`scale` of its size (1, 2, 4 or 8): ceil(width / scale) x ceil(height / scale).
ImageResult decode_jpeg(const uint8_t *data, size_t size, int scale, JpegRows &rows);
// Decodes the JPEG of `source` in one pass, at the scale `rows` chooses once it knows the size.
ImageResult decode_jpeg(JpegSource &source, JpegRows &rows);

}  // namespace zilloscope
