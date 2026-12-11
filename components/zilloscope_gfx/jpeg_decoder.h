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

#include "../zilloscope/bytes.h"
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

// A JPEG's signature: FF D8 FF.
bool is_jpeg(const uint8_t *data, size_t size);
// The JPEG's size, from its frame header (OK); TRUNCATED, CORRUPT, UNSUPPORTED or TOO_LARGE otherwise.
ImageResult jpeg_size(const uint8_t *data, size_t size, uint16_t &width, uint16_t &height);
// Decodes `data` at 1/`scale` of its size (1, 2, 4 or 8): ceil(width / scale) x ceil(height / scale).
ImageResult decode_jpeg(const uint8_t *data, size_t size, int scale, JpegRows &rows);
// Decodes the JPEG of `source` in one pass, at the scale `rows` chooses once it knows the size.
ImageResult decode_jpeg(ByteReader &source, JpegRows &rows);

}  // namespace zilloscope
