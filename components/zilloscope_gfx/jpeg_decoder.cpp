// The JPEG decoder (jpeg_decoder.h). Its arithmetic is libjpeg-turbo's, file by file: jidctint.c (the 8x8 inverse DCT),
// jidctred.c (4x4, 2x2, 1x1), jdmaster.c (each component's DCT size, the range limit), jdsample.c (upsampling),
// jdcolor.c (YCbCr to RGB), jdhuff.c and jutils.c (Huffman decoding, the zigzag order), jstdhuff.c (the standard
// tables). This software is based in part on the work of the Independent JPEG Group.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O2")
#endif
#include "jpeg_decoder.h"

#include <cstring>
#include <memory>
#include <new>
#include <vector>

namespace zilloscope {
namespace {

// ---------------------------------------------------------------------------------------------------------------------
// Arithmetic: unsigned 32 bits, which wrap. For a valid file no value leaves 32 signed bits (the IJG's design, and
// libjpeg-turbo's SIMD code computes in 32 bits too), so the results are libjpeg-turbo's; a corrupt one gives other
// pixels, the same everywhere, and no undefined behaviour.
using U = uint32_t;
// An arithmetic shift to the right (DESCALE), of a value read as signed.
inline U asr(U value, int shift) { return U(int32_t(value) >> shift); }

// jidctint.c and jidctred.c: FIX(x) = x * 2^13, rounded.
constexpr U kF0_211 = 1730, kF0_298 = 2446, kF0_390 = 3196, kF0_509 = 4176, kF0_541 = 4433, kF0_601 = 4926,
            kF0_720 = 5906, kF0_765 = 6270, kF0_850 = 6967, kF0_899 = 7373, kF1_061 = 8697, kF1_175 = 9633,
            kF1_272 = 10426, kF1_451 = 11893, kF1_501 = 12299, kF1_847 = 15137, kF1_961 = 16069, kF2_053 = 16819,
            kF2_172 = 17799, kF2_562 = 20995, kF3_072 = 25172, kF3_624 = 29692;

// The range limit after the inverse DCT (jdmaster.c's prepare_range_limit_table, from its post-IDCT start), indexed
// by the descaled value & 1023: the value plus 128, clamped to 0..255.
struct RangeLimit {
  uint8_t at[1024];
  constexpr RangeLimit() : at() {
    for (int i = 0; i < 1024; i++)
      at[i] = i < 128 ? uint8_t(i + 128) : i < 512 ? uint8_t(255) : i < 896 ? uint8_t(0) : uint8_t(i - 896);
  }
};
constexpr RangeLimit kLimit;
inline uint8_t limit(U value) { return kLimit.at[value & 1023]; }

// The zigzag order, and 16 more entries for a run that goes past the block (jutils.c's jpeg_natural_order).
constexpr uint8_t kNatural[80] = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13,
    6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31,
    39, 46, 53, 60, 61, 54, 47, 55, 62, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63};

// ---------------------------------------------------------------------------------------------------------------------
// Inverse DCTs: `in` the block's dequantized coefficients in natural order, `out` the samples (size x size), `stride`
// bytes between their rows. A column, then a row, with only a DC term take the short path (the same values).

void idct8(const U *in, uint8_t *out, size_t stride) {
  U ws[64];
  for (int c = 0; c < 8; c++) {
    const U *p = in + c;
    U *w = ws + c;
    if ((p[8] | p[16] | p[24] | p[32] | p[40] | p[48] | p[56]) == 0) {
      const U dc = p[0] << 2;
      w[0] = w[8] = w[16] = w[24] = w[32] = w[40] = w[48] = w[56] = dc;
      continue;
    }
    U z2 = p[16], z3 = p[48];
    U z1 = (z2 + z3) * kF0_541;
    U tmp2 = z1 - z3 * kF1_847;
    U tmp3 = z1 + z2 * kF0_765;
    z2 = p[0];
    z3 = p[32];
    U tmp0 = (z2 + z3) << 13, tmp1 = (z2 - z3) << 13;
    const U t10 = tmp0 + tmp3, t13 = tmp0 - tmp3, t11 = tmp1 + tmp2, t12 = tmp1 - tmp2;
    tmp0 = p[56];
    tmp1 = p[40];
    tmp2 = p[24];
    tmp3 = p[8];
    z1 = tmp0 + tmp3;
    z2 = tmp1 + tmp2;
    z3 = tmp0 + tmp2;
    U z4 = tmp1 + tmp3;
    const U z5 = (z3 + z4) * kF1_175;
    tmp0 *= kF0_298;
    tmp1 *= kF2_053;
    tmp2 *= kF3_072;
    tmp3 *= kF1_501;
    z1 = 0u - z1 * kF0_899;
    z2 = 0u - z2 * kF2_562;
    z3 = z5 - z3 * kF1_961;
    z4 = z5 - z4 * kF0_390;
    tmp0 += z1 + z3;
    tmp1 += z2 + z4;
    tmp2 += z2 + z3;
    tmp3 += z1 + z4;
    w[0] = asr(t10 + tmp3 + (1u << 10), 11);
    w[56] = asr(t10 - tmp3 + (1u << 10), 11);
    w[8] = asr(t11 + tmp2 + (1u << 10), 11);
    w[48] = asr(t11 - tmp2 + (1u << 10), 11);
    w[16] = asr(t12 + tmp1 + (1u << 10), 11);
    w[40] = asr(t12 - tmp1 + (1u << 10), 11);
    w[24] = asr(t13 + tmp0 + (1u << 10), 11);
    w[32] = asr(t13 - tmp0 + (1u << 10), 11);
  }
  for (int r = 0; r < 8; r++, out += stride) {
    const U *w = ws + r * 8;
    if ((w[1] | w[2] | w[3] | w[4] | w[5] | w[6] | w[7]) == 0) {
      std::memset(out, limit((w[0] + 16) >> 5), 8);
      continue;
    }
    U z2 = w[2], z3 = w[6];
    U z1 = (z2 + z3) * kF0_541;
    U tmp2 = z1 - z3 * kF1_847;
    U tmp3 = z1 + z2 * kF0_765;
    U tmp0 = (w[0] + w[4]) << 13, tmp1 = (w[0] - w[4]) << 13;
    const U t10 = tmp0 + tmp3, t13 = tmp0 - tmp3, t11 = tmp1 + tmp2, t12 = tmp1 - tmp2;
    tmp0 = w[7];
    tmp1 = w[5];
    tmp2 = w[3];
    tmp3 = w[1];
    z1 = tmp0 + tmp3;
    z2 = tmp1 + tmp2;
    z3 = tmp0 + tmp2;
    U z4 = tmp1 + tmp3;
    const U z5 = (z3 + z4) * kF1_175;
    tmp0 *= kF0_298;
    tmp1 *= kF2_053;
    tmp2 *= kF3_072;
    tmp3 *= kF1_501;
    z1 = 0u - z1 * kF0_899;
    z2 = 0u - z2 * kF2_562;
    z3 = z5 - z3 * kF1_961;
    z4 = z5 - z4 * kF0_390;
    tmp0 += z1 + z3;
    tmp1 += z2 + z4;
    tmp2 += z2 + z3;
    tmp3 += z1 + z4;
    constexpr U kHalf = 1u << 17;
    out[0] = limit((t10 + tmp3 + kHalf) >> 18);
    out[7] = limit((t10 - tmp3 + kHalf) >> 18);
    out[1] = limit((t11 + tmp2 + kHalf) >> 18);
    out[6] = limit((t11 - tmp2 + kHalf) >> 18);
    out[2] = limit((t12 + tmp1 + kHalf) >> 18);
    out[5] = limit((t12 - tmp1 + kHalf) >> 18);
    out[3] = limit((t13 + tmp0 + kHalf) >> 18);
    out[4] = limit((t13 - tmp0 + kHalf) >> 18);
  }
}

void idct4(const U *in, uint8_t *out, size_t stride) {
  U ws[8 * 4];
  for (int c = 0; c < 8; c++) {
    if (c == 4)
      continue;
    const U *p = in + c;
    U *w = ws + c;
    if ((p[8] | p[16] | p[24] | p[40] | p[48] | p[56]) == 0) {
      const U dc = p[0] << 2;
      w[0] = w[8] = w[16] = w[24] = dc;
      continue;
    }
    U tmp0 = p[0] << 14;
    U tmp2 = p[16] * kF1_847 - p[48] * kF0_765;
    const U t10 = tmp0 + tmp2, t12 = tmp0 - tmp2;
    const U z1 = p[56], z2 = p[40], z3 = p[24], z4 = p[8];
    tmp0 = z2 * kF1_451 + z4 * kF1_061 - z1 * kF0_211 - z3 * kF2_172;
    tmp2 = z3 * kF0_899 + z4 * kF2_562 - z1 * kF0_509 - z2 * kF0_601;
    w[0] = asr(t10 + tmp2 + (1u << 11), 12);
    w[24] = asr(t10 - tmp2 + (1u << 11), 12);
    w[8] = asr(t12 + tmp0 + (1u << 11), 12);
    w[16] = asr(t12 - tmp0 + (1u << 11), 12);
  }
  for (int r = 0; r < 4; r++, out += stride) {
    const U *w = ws + r * 8;
    if ((w[1] | w[2] | w[3] | w[5] | w[6] | w[7]) == 0) {
      std::memset(out, limit((w[0] + 16) >> 5), 4);
      continue;
    }
    U tmp0 = w[0] << 14;
    U tmp2 = w[2] * kF1_847 - w[6] * kF0_765;
    const U t10 = tmp0 + tmp2, t12 = tmp0 - tmp2;
    const U z1 = w[7], z2 = w[5], z3 = w[3], z4 = w[1];
    tmp0 = z2 * kF1_451 + z4 * kF1_061 - z1 * kF0_211 - z3 * kF2_172;
    tmp2 = z3 * kF0_899 + z4 * kF2_562 - z1 * kF0_509 - z2 * kF0_601;
    constexpr U kHalf = 1u << 18;
    out[0] = limit((t10 + tmp2 + kHalf) >> 19);
    out[3] = limit((t10 - tmp2 + kHalf) >> 19);
    out[1] = limit((t12 + tmp0 + kHalf) >> 19);
    out[2] = limit((t12 - tmp0 + kHalf) >> 19);
  }
}

void idct2(const U *in, uint8_t *out, size_t stride) {
  U ws[8 * 2];
  for (int c = 0; c < 8; c++) {
    if (c == 2 || c == 4 || c == 6)
      continue;
    const U *p = in + c;
    U *w = ws + c;
    if ((p[8] | p[24] | p[40] | p[56]) == 0) {
      w[0] = w[8] = p[0] << 2;
      continue;
    }
    const U t10 = p[0] << 15;
    const U tmp0 = p[40] * kF0_850 + p[8] * kF3_624 - p[56] * kF0_720 - p[24] * kF1_272;
    w[0] = asr(t10 + tmp0 + (1u << 12), 13);
    w[8] = asr(t10 - tmp0 + (1u << 12), 13);
  }
  for (int r = 0; r < 2; r++, out += stride) {
    const U *w = ws + r * 8;
    if ((w[1] | w[3] | w[5] | w[7]) == 0) {
      out[0] = out[1] = limit((w[0] + 16) >> 5);
      continue;
    }
    const U t10 = w[0] << 15;
    const U tmp0 = w[5] * kF0_850 + w[1] * kF3_624 - w[7] * kF0_720 - w[3] * kF1_272;
    constexpr U kHalf = 1u << 19;
    out[0] = limit((t10 + tmp0 + kHalf) >> 20);
    out[1] = limit((t10 - tmp0 + kHalf) >> 20);
  }
}

inline void idct1(const U *in, uint8_t *out) { out[0] = limit((in[0] + 4) >> 3); }

// ---------------------------------------------------------------------------------------------------------------------
// Huffman tables: codes of up to 9 bits found in one look, longer ones by their length (jdhuff.c's derived table).
constexpr int kLookBits = 9;

struct Huffman {
  uint16_t look[1 << kLookBits];  // length << 8 | symbol; 0 for a longer code
  int32_t maxcode[17];            // the largest code of each length, -1 for none
  int32_t offset[17];             // index of a code's symbol minus the code
  uint8_t values[256];
  int count{0};
};

// From the DHT's counts of codes of each length (16) and their symbols. False for a table that does not hold
// (jdhuff.c's jpeg_make_d_derived_tbl: too many codes for a length, a DC symbol above 15).
bool build_huffman(Huffman &h, const uint8_t *counts, const uint8_t *values, bool dc) {
  int total = 0;
  for (int i = 0; i < 16; i++)
    total += counts[i];
  if (total > 256)
    return false;
  for (int i = 0; i < total; i++)
    if (dc && values[i] > 15)
      return false;
  std::memcpy(h.values, values, size_t(total));
  h.count = total;
  std::memset(h.look, 0, sizeof(h.look));
  int32_t code = 0;
  int k = 0;
  h.maxcode[0] = -1;
  h.offset[0] = 0;
  for (int length = 1; length <= 16; length++) {
    const int n = counts[length - 1];
    if (code + n >= (int32_t(1) << length))
      return false;  // more codes than the length allows (an all-ones code included)
    h.offset[length] = k - code;
    for (int i = 0; i < n; i++, code++, k++) {
      if (length <= kLookBits) {
        const int shift = kLookBits - length;
        const uint16_t entry = uint16_t(length << 8 | h.values[k]);
        for (int j = 0; j < (1 << shift); j++)
          h.look[(code << shift) | j] = entry;
      }
    }
    h.maxcode[length] = n != 0 ? code - 1 : -1;
    code <<= 1;
  }
  return true;
}

// jstdhuff.c: the tables of the JPEG standard (K.3), for a scan whose tables 0 or 1 were never defined.
const uint8_t kStdDcCounts[2][16] = {{0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0},
                                     {0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0}};
const uint8_t kStdDcValues[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
const uint8_t kStdAcCounts[2][16] = {{0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d},
                                     {0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77}};
const uint8_t kStdAcValues[2][162] = {
    {0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71,
     0x14, 0x32, 0x81, 0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72,
     0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37,
     0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59,
     0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83,
     0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3,
     0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3,
     0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2,
     0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa},
    {0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22,
     0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1,
     0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36,
     0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
     0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a,
     0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a,
     0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba,
     0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda,
     0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa}};

// ---------------------------------------------------------------------------------------------------------------------
// The entropy-coded data's bits, most significant first: FF 00 is FF, a marker stops them and zeros follow (as
// libjpeg does). Using those zeros is an overrun: the data ended (TRUNCATED) or a marker came too soon (CORRUPT).
class Bits {
 public:
  explicit Bits(JpegSource &source) : src_(source) {}

  // Holds at least 25 bits.
  inline void fill() {
    while (held_ <= 24) {
      U byte = 0;
      if (!stopped_) {
        if (src_.at() < src_.end() || src_.fetch(1)) {
          byte = *src_.at();
          if (byte != 0xFF) {
            src_.advance(1);
          } else {
            size_t k = 1;
            int next;
            while ((next = src_.peek(k)) == 0xFF)
              k++;
            if (next < 0) {
              stopped_ = true, ended_ = true;
            } else if (next == 0) {
              src_.advance(k + 1);
            } else {
              src_.advance(k - 1);  // on the marker's FF
              stopped_ = true;
            }
            if (stopped_)
              byte = 0;
          }
        } else {
          stopped_ = true, ended_ = true;
        }
      }
      if (stopped_)
        fake_ += 8;
      bits_ |= byte << (24 - held_);
      held_ += 8;
    }
  }
  inline void skip(int count) {
    bits_ <<= count;
    held_ -= count;
    if (held_ < fake_) {
      overrun_ = true;
      fake_ = held_;
    }
  }
  // `count` bits, 1 to 16.
  inline U get(int count) {
    fill();
    const U value = bits_ >> (32 - count);
    skip(count);
    return value;
  }
  // A symbol, -1 for a code the table does not have.
  inline int decode(const Huffman &h) {
    fill();
    const uint16_t entry = h.look[bits_ >> (32 - kLookBits)];
    if (entry != 0) {
      skip(entry >> 8);
      return entry & 0xFF;
    }
    const U code16 = bits_ >> 16;
    for (int length = kLookBits + 1; length <= 16; length++) {
      const int32_t code = int32_t(code16 >> (16 - length));
      if (code <= h.maxcode[length]) {
        const int32_t index = code + h.offset[length];
        if (index < 0 || index >= h.count)
          return -1;
        skip(length);
        return h.values[index];
      }
    }
    return -1;
  }
  // At a restart: the bits left dropped, then the marker RSTn expected (the bytes before it skipped).
  ImageResult restart(int n) {
    bits_ = 0, held_ = 0, fake_ = 0;
    if (!stopped_) {
      for (;;) {
        const int second = src_.peek(1);
        if (second < 0)
          return ImageResult::TRUNCATED;
        if (src_.peek(0) == 0xFF && second != 0 && second != 0xFF)
          break;
        src_.advance(1);
      }
    } else if (ended_) {
      return ImageResult::TRUNCATED;
    }
    while (src_.peek(0) == 0xFF)
      src_.advance(1);
    const int marker = src_.peek(0);
    if (marker < 0)
      return ImageResult::TRUNCATED;
    if (marker != 0xD0 + n)
      return ImageResult::CORRUPT;
    src_.advance(1);
    stopped_ = false;
    return ImageResult::OK;
  }
  bool overrun() const { return overrun_; }
  bool ended() const { return ended_; }

 private:
  JpegSource &src_;
  U bits_{0};
  int held_{0}, fake_{0};
  bool stopped_{false}, ended_{false}, overrun_{false};
};

// ---------------------------------------------------------------------------------------------------------------------
// The decoder.
uint16_t be16(const uint8_t *p) { return uint16_t(p[0] << 8 | p[1]); }

enum class Upsample : uint8_t { FULL, BOX, H2V1, H1V2, H2V2 };

struct Component {
  uint8_t id{0}, h{1}, v{1}, quant{0};
  uint8_t dc_table{0}, ac_table{0};
  U dc{0};          // the DC predictor
  int size{8};      // its DCT's output, 1 to 8 samples a side
  uint32_t width{0}, height{0};  // its samples, after the DCT's scaling (downsampled_width, _height)
  uint32_t stride{0};            // bytes in a row of its plane (every block of an MCU row)
  uint32_t rows{0};              // rows of its plane for one MCU row
  Upsample upsample{Upsample::FULL};
  int h_expand{1}, v_expand{1};
  std::vector<uint8_t> plane;  // one or two MCU rows
  std::vector<uint8_t> above;  // the last row of the MCU row before the previous one (vertical smoothing)
  std::vector<uint8_t> line;   // a row upsampled
};

class Decoder {
 public:
  explicit Decoder(JpegSource &source) : src_(source) {}

  // The markers up to the first scan's header (`frame_only`: up to the frame's).
  ImageResult headers(bool frame_only);
  ImageResult decode(JpegRows &rows);
  uint16_t width() const { return width_; }
  uint16_t height() const { return height_; }

 private:
  ImageResult frame_(const uint8_t *body, size_t length);
  ImageResult quant_(const uint8_t *body, size_t length);
  ImageResult huffman_(const uint8_t *body, size_t length);
  ImageResult scan_(const uint8_t *body, size_t length);
  const Huffman *table_(bool dc, int index);
  bool block_(Bits &bits, Component &c, U *coefficients);
  const uint8_t *row_(const Component &c, uint32_t index, uint32_t decoded) const;
  const uint8_t *upsampled_(Component &c, uint32_t y, uint32_t decoded);
  bool emit_(uint32_t mcu_row, uint32_t decoded, JpegRows &rows);

  JpegSource &src_;
  bool frame_seen_{false}, jfif_{false}, adobe_{false};
  uint8_t adobe_transform_{0};
  uint16_t width_{0}, height_{0}, restart_interval_{0};
  int count_{0}, max_h_{1}, max_v_{1};
  Component comps_[3];
  int order_[3]{0, 1, 2};  // the scan's components, as indices in comps_
  uint16_t quant_tables_[4][64]{};
  bool quant_defined_[4]{};
  std::unique_ptr<Huffman> tables_[2][4];  // [0] DC, [1] AC
  std::unique_ptr<Huffman> standard_[2][2];
  // Decoding.
  uint32_t out_w_{0}, out_h_{0}, out_rows_{0}, mcus_x_{0}, mcus_y_{0};
  bool context_{false}, rgb_{false};
  std::vector<uint8_t> rgb_row_;
};

ImageResult Decoder::headers(bool frame_only) {
  {
    const int first = src_.peek(0), second = src_.peek(1), third = src_.peek(2);
    if (first != 0xFF || second != 0xD8 || third != 0xFF)
      return first == 0xFF && second == 0xD8 ? ImageResult::TRUNCATED : ImageResult::NOT_AN_IMAGE;
    src_.advance(2);
  }
  for (;;) {
    // The next marker (jdmarker.c's next_marker: bytes before it skipped, FF fill bytes too).
    int code = 0;
    for (;;) {
      int byte;
      while ((byte = src_.peek(0)) >= 0 && byte != 0xFF)
        src_.advance(1);
      while (src_.peek(0) == 0xFF)
        src_.advance(1);
      code = src_.peek(0);
      if (code < 0)
        return ImageResult::TRUNCATED;
      src_.advance(1);
      if (code != 0)
        break;
    }
    if (code == 0xD8)
      return ImageResult::CORRUPT;  // a second SOI
    if (code == 0xD9)
      return ImageResult::CORRUPT;  // the end before any scan
    if (code == 0x01 || (code >= 0xD0 && code <= 0xD7))
      continue;  // no length
    const int high = src_.peek(0), low = src_.peek(1);
    if (low < 0)
      return ImageResult::TRUNCATED;
    const size_t length = size_t(high << 8 | low);
    if (length < 2)
      return ImageResult::CORRUPT;
    src_.advance(2);
    const size_t n = length - 2;
    // The segments read are taken whole (a few hundred bytes); the others passed (an APP segment may be 64 KB).
    const uint8_t *body = nullptr;
    ImageResult result = ImageResult::OK;
    switch (code) {
      case 0xC0:
      case 0xC1:
        if ((body = src_.take(n)) == nullptr)
          return ImageResult::TRUNCATED;
        result = frame_(body, n);
        if (result == ImageResult::OK && frame_only)
          return ImageResult::OK;
        break;
      case 0xC2:
      case 0xC3:
      case 0xC5:
      case 0xC6:
      case 0xC7:
      case 0xC9:
      case 0xCA:
      case 0xCB:
      case 0xCD:
      case 0xCE:
      case 0xCF:
        if ((body = src_.take(n)) == nullptr)
          return ImageResult::TRUNCATED;
        if (frame_only && n >= 5) {
          // Its size still known.
          height_ = be16(body + 1);
          width_ = be16(body + 3);
          if (width_ == 0)
            return ImageResult::CORRUPT;
          if (height_ == 0)
            return ImageResult::UNSUPPORTED;
          if (width_ > kMaxImageSide || height_ > kMaxImageSide)
            return ImageResult::TOO_LARGE;
          return ImageResult::OK;
        }
        return ImageResult::UNSUPPORTED;
      case 0xC4:
        if ((body = src_.take(n)) == nullptr)
          return ImageResult::TRUNCATED;
        result = huffman_(body, n);
        break;
      case 0xDB:
        if ((body = src_.take(n)) == nullptr)
          return ImageResult::TRUNCATED;
        result = quant_(body, n);
        break;
      case 0xDD:
        if ((body = src_.take(n)) == nullptr)
          return ImageResult::TRUNCATED;
        if (n != 2)
          return ImageResult::CORRUPT;
        restart_interval_ = be16(body);
        break;
      case 0xDA:
        if ((body = src_.take(n)) == nullptr)
          return ImageResult::TRUNCATED;
        if (!frame_seen_)
          return ImageResult::CORRUPT;
        result = scan_(body, n);
        if (result == ImageResult::OK)
          return ImageResult::OK;  // the source on the scan's data
        break;
      case 0xE0:    // APP0: JFIF (jdmarker.c's examine_app0)
      case 0xEE: {  // APP14: Adobe, and its colour transform (examine_app14)
        const size_t head = n < 16 ? n : 16;
        if ((body = src_.take(head)) == nullptr)
          return ImageResult::TRUNCATED;
        if (code == 0xE0 && n >= 14 && std::memcmp(body, "JFIF", 5) == 0)
          jfif_ = true;
        if (code == 0xEE && n >= 12 && std::memcmp(body, "Adobe", 5) == 0) {
          adobe_ = true;
          adobe_transform_ = body[11];
        }
        if (!src_.skip(n - head))
          return ImageResult::TRUNCATED;
        break;
      }
      default:
        if (!src_.skip(n))
          return ImageResult::TRUNCATED;
        break;
    }
    if (result != ImageResult::OK)
      return result;
  }
}

ImageResult Decoder::frame_(const uint8_t *body, size_t n) {
  if (frame_seen_)
    return ImageResult::CORRUPT;
  frame_seen_ = true;
  if (n < 6)
    return ImageResult::CORRUPT;
  if (body[0] != 8)
    return ImageResult::UNSUPPORTED;  // 12 bits
  height_ = be16(body + 1);
  width_ = be16(body + 3);
  count_ = body[5];
  if (width_ == 0 || count_ == 0 || n < size_t(6 + 3 * count_))
    return ImageResult::CORRUPT;
  if (height_ == 0)
    return ImageResult::UNSUPPORTED;  // given by a DNL marker
  if (width_ > kMaxImageSide || height_ > kMaxImageSide)
    return ImageResult::TOO_LARGE;
  if (count_ != 1 && count_ != 3)
    return ImageResult::UNSUPPORTED;
  for (int i = 0; i < count_; i++) {
    Component &c = comps_[i];
    c.id = body[6 + 3 * i];
    c.h = body[7 + 3 * i] >> 4;
    c.v = body[7 + 3 * i] & 15;
    c.quant = body[8 + 3 * i];
    if (c.h < 1 || c.h > 4 || c.v < 1 || c.v > 4 || c.quant > 3)
      return ImageResult::CORRUPT;
    for (int j = 0; j < i; j++)
      if (comps_[j].id == c.id)
        return ImageResult::CORRUPT;
  }
  return ImageResult::OK;
}

ImageResult Decoder::quant_(const uint8_t *body, size_t n) {
  while (n > 0) {
    const int precision = body[0] >> 4, index = body[0] & 15;
    const size_t bytes = precision == 0 ? 64 : 128;
    if (precision > 1 || index > 3)
      return ImageResult::CORRUPT;
    if (n < 1 + bytes)
      return ImageResult::CORRUPT;
    for (int k = 0; k < 64; k++)
      quant_tables_[index][kNatural[k]] = precision == 0 ? body[1 + k] : be16(body + 1 + 2 * k);
    quant_defined_[index] = true;
    body += 1 + bytes;
    n -= 1 + bytes;
  }
  return ImageResult::OK;
}

ImageResult Decoder::huffman_(const uint8_t *body, size_t n) {
  while (n > 0) {
    if (n < 17)
      return ImageResult::CORRUPT;
    const int kind = body[0] >> 4, index = body[0] & 15;
    if (kind > 1 || index > 3)
      return ImageResult::CORRUPT;
    size_t total = 0;
    for (int i = 0; i < 16; i++)
      total += body[1 + i];
    if (total > 256 || n < 17 + total)
      return ImageResult::CORRUPT;
    std::unique_ptr<Huffman> &table = tables_[kind][index];
    if (!table)
      table.reset(new Huffman());
    if (!build_huffman(*table, body + 1, body + 17, kind == 0))
      return ImageResult::CORRUPT;
    body += 17 + total;
    n -= 17 + total;
  }
  return ImageResult::OK;
}

const Huffman *Decoder::table_(bool dc, int index) {
  const int kind = dc ? 0 : 1;
  if (tables_[kind][index])
    return tables_[kind][index].get();
  if (index > 1)
    return nullptr;
  std::unique_ptr<Huffman> &table = standard_[kind][index];
  if (!table) {
    table.reset(new Huffman());
    build_huffman(*table, dc ? kStdDcCounts[index] : kStdAcCounts[index], dc ? kStdDcValues : kStdAcValues[index],
                  dc);
  }
  return table.get();
}

ImageResult Decoder::scan_(const uint8_t *body, size_t n) {
  if (n < 1)
    return ImageResult::CORRUPT;
  const int count = body[0];
  if (count < 1 || count > 4 || n != size_t(1 + 2 * count + 3))
    return ImageResult::CORRUPT;
  if (count != count_)
    return ImageResult::UNSUPPORTED;  // the components over several scans
  bool seen[3] = {false, false, false};
  for (int i = 0; i < count; i++) {
    const uint8_t id = body[1 + 2 * i], tables = body[2 + 2 * i];
    int found = -1;
    for (int j = 0; j < count_; j++)
      if (comps_[j].id == id)
        found = j;
    if (found < 0 || seen[found])
      return ImageResult::CORRUPT;
    seen[found] = true;
    order_[i] = found;
    Component &c = comps_[found];
    c.dc_table = tables >> 4;
    c.ac_table = tables & 15;
    if (c.dc_table > 3 || c.ac_table > 3)
      return ImageResult::CORRUPT;
    if (table_(true, c.dc_table) == nullptr || table_(false, c.ac_table) == nullptr || !quant_defined_[c.quant])
      return ImageResult::CORRUPT;
  }
  return ImageResult::OK;
}

// A block's coefficients, dequantized, in natural order (all of them, or the DC alone for a DCT of size 1).
bool Decoder::block_(Bits &bits, Component &c, U *coefficients) {
  const Huffman &dc = *table_(true, c.dc_table);
  const Huffman &ac = *table_(false, c.ac_table);
  const uint16_t *quant = quant_tables_[c.quant];
  int s = bits.decode(dc);
  if (s < 0)
    return false;
  if (s != 0) {
    const U r = bits.get(s);
    c.dc += r < (1u << (s - 1)) ? r - (1u << s) + 1 : r;  // HUFF_EXTEND
  }
  const bool all = c.size > 1;
  if (all)
    std::memset(coefficients, 0, 64 * sizeof(U));
  coefficients[0] = U(int32_t(int16_t(c.dc)) * int32_t(quant[0]));  // a JCOEF, then dequantized
  for (int k = 1; k < 64; k++) {
    const int rs = bits.decode(ac);
    if (rs < 0)
      return false;
    const int r = rs >> 4;
    s = rs & 15;
    if (s != 0) {
      k += r;
      const U v = bits.get(s);
      if (all) {
        const int16_t value = int16_t(v < (1u << (s - 1)) ? int32_t(v) - (1 << s) + 1 : int32_t(v));
        const int at = kNatural[k];
        coefficients[at] = U(int32_t(value) * int32_t(quant[at]));
      }
    } else {
      if (r != 15)
        break;
      k += 15;
    }
  }
  return true;
}

// A row of a component's plane, `index` counted from the picture's top; `decoded` the last MCU row decoded.
const uint8_t *Decoder::row_(const Component &c, uint32_t index, uint32_t decoded) const {
  const uint32_t mcu_row = index / c.rows, local = index % c.rows;
  if (context_ && mcu_row + 2 <= decoded)
    return c.above.data();
  const uint32_t slot = context_ ? (mcu_row & 1) : 0;
  return c.plane.data() + (size_t(slot) * c.rows + local) * c.stride;
}

// The component's samples for the output row `y` (jdsample.c).
const uint8_t *Decoder::upsampled_(Component &c, uint32_t y, uint32_t decoded) {
  uint8_t *out = c.line.data();
  switch (c.upsample) {
    case Upsample::FULL:
      return row_(c, y, decoded);
    case Upsample::BOX: {
      const uint8_t *in = row_(c, y / uint32_t(c.v_expand), decoded);
      if (c.h_expand == 1)
        return in;
      for (uint32_t x = 0; x < out_w_; x++)
        out[x] = in[x / uint32_t(c.h_expand)];
      return out;
    }
    case Upsample::H2V1: {  // h2v1_fancy_upsample
      const uint8_t *in = row_(c, y, decoded);
      const uint32_t w = c.width;
      out[0] = in[0];
      out[1] = uint8_t((in[0] * 3 + in[1] + 2) >> 2);
      for (uint32_t j = 1; j + 1 < w; j++) {
        const int v = in[j] * 3;
        out[2 * j] = uint8_t((v + in[j - 1] + 1) >> 2);
        out[2 * j + 1] = uint8_t((v + in[j + 1] + 2) >> 2);
      }
      out[2 * w - 2] = uint8_t((in[w - 1] * 3 + in[w - 2] + 1) >> 2);
      out[2 * w - 1] = in[w - 1];
      return out;
    }
    case Upsample::H1V2: {  // h1v2_fancy_upsample: the nearer row, and the one above or below (the edges repeated)
      const uint32_t i = y >> 1;
      const bool below = (y & 1) != 0;
      const uint32_t other = below ? (i + 1 < c.height ? i + 1 : i) : (i > 0 ? i - 1 : 0);
      const uint8_t *in0 = row_(c, i, decoded), *in1 = row_(c, other, decoded);
      const int bias = below ? 2 : 1;
      for (uint32_t x = 0; x < c.width; x++)
        out[x] = uint8_t((in0[x] * 3 + in1[x] + bias) >> 2);
      return out;
    }
    case Upsample::H2V2: {  // h2v2_fancy_upsample
      const uint32_t i = y >> 1;
      const bool below = (y & 1) != 0;
      const uint32_t other = below ? (i + 1 < c.height ? i + 1 : i) : (i > 0 ? i - 1 : 0);
      const uint8_t *in0 = row_(c, i, decoded), *in1 = row_(c, other, decoded);
      const uint32_t w = c.width;
      int this_sum = in0[0] * 3 + in1[0], next_sum = in0[1] * 3 + in1[1], last_sum;
      out[0] = uint8_t((this_sum * 4 + 8) >> 4);
      out[1] = uint8_t((this_sum * 3 + next_sum + 7) >> 4);
      last_sum = this_sum;
      this_sum = next_sum;
      for (uint32_t j = 1; j + 1 < w; j++) {
        next_sum = in0[j + 1] * 3 + in1[j + 1];
        out[2 * j] = uint8_t((this_sum * 3 + last_sum + 8) >> 4);
        out[2 * j + 1] = uint8_t((this_sum * 3 + next_sum + 7) >> 4);
        last_sum = this_sum;
        this_sum = next_sum;
      }
      out[2 * w - 2] = uint8_t((this_sum * 3 + last_sum + 8) >> 4);
      out[2 * w - 1] = uint8_t((this_sum * 4 + 7) >> 4);
      return out;
    }
  }
  return out;
}

inline uint8_t clamp255(int32_t v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }

// The output rows of an MCU row, in RGB (jdcolor.c's ycc_rgb_convert, gray_rgb_convert, rgb_rgb_convert).
bool Decoder::emit_(uint32_t mcu_row, uint32_t decoded, JpegRows &rows) {
  const uint32_t first = mcu_row * out_rows_;
  const uint32_t last = first + out_rows_ < out_h_ ? first + out_rows_ : out_h_;
  uint8_t *rgb = rgb_row_.data();
  for (uint32_t y = first; y < last; y++) {
    if (count_ == 1) {
      const uint8_t *g = upsampled_(comps_[0], y, decoded);
      for (uint32_t x = 0; x < out_w_; x++)
        rgb[3 * x] = rgb[3 * x + 1] = rgb[3 * x + 2] = g[x];
    } else {
      const uint8_t *a = upsampled_(comps_[0], y, decoded);
      const uint8_t *b = upsampled_(comps_[1], y, decoded);
      const uint8_t *c = upsampled_(comps_[2], y, decoded);
      if (rgb_) {
        for (uint32_t x = 0; x < out_w_; x++) {
          rgb[3 * x] = a[x];
          rgb[3 * x + 1] = b[x];
          rgb[3 * x + 2] = c[x];
        }
      } else {
        for (uint32_t x = 0; x < out_w_; x++) {
          const int32_t luma = a[x], cb = int32_t(b[x]) - 128, cr = int32_t(c[x]) - 128;
          // FIX(1.40200), FIX(1.77200), FIX(0.71414), FIX(0.34414) at 16 bits; ONE_HALF = 32768.
          rgb[3 * x] = clamp255(luma + ((91881 * cr + 32768) >> 16));
          rgb[3 * x + 1] = clamp255(luma + ((-22554 * cb - 46802 * cr + 32768) >> 16));
          rgb[3 * x + 2] = clamp255(luma + ((116130 * cb + 32768) >> 16));
        }
      }
    }
    if (!rows.row(rgb))
      return false;
  }
  return true;
}

ImageResult Decoder::decode(JpegRows &rows) {
  ImageResult result = headers(false);
  if (result != ImageResult::OK)
    return result;
  const int scale = rows.scale(width_, height_);
  if (scale != 1 && scale != 2 && scale != 4 && scale != 8)
    return ImageResult::UNSUPPORTED;
  const int min_size = 8 / scale;  // _min_DCT_scaled_size
  // Sampling: one component is a block per MCU; three are each h x v blocks, in whole ratios (jdinput.c).
  if (count_ == 1) {
    comps_[0].h = comps_[0].v = 1;
  }
  max_h_ = max_v_ = 1;
  int blocks = 0;
  for (int i = 0; i < count_; i++) {
    max_h_ = comps_[i].h > max_h_ ? comps_[i].h : max_h_;
    max_v_ = comps_[i].v > max_v_ ? comps_[i].v : max_v_;
    blocks += comps_[i].h * comps_[i].v;
  }
  if (blocks > 10)
    return ImageResult::CORRUPT;
  for (int i = 0; i < count_; i++)
    if (max_h_ % comps_[i].h != 0 || max_v_ % comps_[i].v != 0)
      return ImageResult::UNSUPPORTED;
  // The colour space (jdapimin.c's default_decompress_parms).
  if (count_ == 3) {
    if (jfif_)
      rgb_ = false;
    else if (adobe_)
      rgb_ = adobe_transform_ == 0;
    else
      rgb_ = comps_[0].id == 'R' && comps_[1].id == 'G' && comps_[2].id == 'B';
  }
  out_w_ = (uint32_t(width_) * min_size + 7) / 8;
  out_h_ = (uint32_t(height_) * min_size + 7) / 8;
  out_rows_ = uint32_t(max_v_) * min_size;
  mcus_x_ = (width_ + 8u * max_h_ - 1) / (8u * max_h_);
  mcus_y_ = (height_ + 8u * max_v_ - 1) / (8u * max_v_);
  const bool fancy = min_size > 1;
  context_ = false;
  size_t memory = 0;
  for (int i = 0; i < count_; i++) {
    Component &c = comps_[i];
    // jdmaster.c: the chroma scaled up in the DCT rather than upsampled, where the ratios allow.
    int s = min_size;
    while (s < 8 && (max_h_ * min_size) % (c.h * s * 2) == 0 && (max_v_ * min_size) % (c.v * s * 2) == 0)
      s *= 2;
    c.size = s;
    c.width = (uint32_t(width_) * c.h * s + 8u * max_h_ - 1) / (8u * max_h_);
    c.height = (uint32_t(height_) * c.v * s + 8u * max_v_ - 1) / (8u * max_v_);
    c.stride = mcus_x_ * c.h * uint32_t(s);
    c.rows = uint32_t(c.v) * s;
    c.dc = 0;
    const int h_in = c.h * s / min_size, v_in = c.v * s / min_size;
    if (h_in == max_h_ && v_in == max_v_) {
      c.upsample = Upsample::FULL;
    } else if (h_in * 2 == max_h_ && v_in == max_v_ && fancy && c.width > 2) {
      c.upsample = Upsample::H2V1;
    } else if (h_in == max_h_ && v_in * 2 == max_v_ && fancy) {
      c.upsample = Upsample::H1V2;
    } else if (h_in * 2 == max_h_ && v_in * 2 == max_v_ && fancy && c.width > 2) {
      c.upsample = Upsample::H2V2;
    } else if (max_h_ % h_in == 0 && max_v_ % v_in == 0) {
      c.upsample = Upsample::BOX;
      c.h_expand = max_h_ / h_in;
      c.v_expand = max_v_ / v_in;
    } else {
      return ImageResult::UNSUPPORTED;
    }
    if (c.upsample == Upsample::H1V2 || c.upsample == Upsample::H2V2)
      context_ = true;
  }
  for (int i = 0; i < count_; i++) {
    Component &c = comps_[i];
    const size_t plane = size_t(context_ ? 2 : 1) * c.rows * c.stride;
    const size_t line = c.upsample == Upsample::FULL ? 0 : (out_w_ > 2 * c.width ? out_w_ : 2 * c.width);
    memory += plane + (context_ ? c.stride : 0) + line;
  }
  memory += 3 * size_t(out_w_);
  if (memory > (size_t(1) << 22))
    return ImageResult::TOO_LARGE;
  for (int i = 0; i < count_; i++) {
    Component &c = comps_[i];
    c.plane.assign(size_t(context_ ? 2 : 1) * c.rows * c.stride, 0);
    c.above.assign(context_ ? c.stride : 0, 0);
    c.line.assign(c.upsample == Upsample::FULL ? 0 : (out_w_ > 2 * c.width ? out_w_ : 2 * c.width), 0);
  }
  rgb_row_.assign(3 * size_t(out_w_), 0);
  if (!rows.begin(uint16_t(out_w_), uint16_t(out_h_)))
    return ImageResult::STOPPED;

  Bits bits(src_);
  U coefficients[64];
  uint32_t mcu = 0;
  int restarts = 0;
  for (uint32_t my = 0; my < mcus_y_; my++) {
    const uint32_t slot = context_ ? (my & 1) : 0;
    if (context_ && my >= 2)
      for (int i = 0; i < count_; i++) {
        Component &c = comps_[i];
        std::memcpy(c.above.data(), c.plane.data() + (size_t(slot) * c.rows + c.rows - 1) * c.stride, c.stride);
      }
    for (uint32_t mx = 0; mx < mcus_x_; mx++, mcu++) {
      if (restart_interval_ != 0 && mcu != 0 && mcu % restart_interval_ == 0) {
        result = bits.restart(restarts++ & 7);
        if (result != ImageResult::OK)
          return result;
        for (int i = 0; i < count_; i++)
          comps_[i].dc = 0;
      }
      for (int k = 0; k < count_; k++) {
        Component &c = comps_[order_[k]];
        const size_t s = size_t(c.size);
        for (int by = 0; by < c.v; by++)
          for (int bx = 0; bx < c.h; bx++) {
            if (!block_(bits, c, coefficients))
              return bits.overrun() && bits.ended() ? ImageResult::TRUNCATED : ImageResult::CORRUPT;
            uint8_t *out = c.plane.data() + (size_t(slot) * c.rows + by * s) * c.stride + (mx * c.h + bx) * s;
            switch (c.size) {
              case 8:
                idct8(coefficients, out, c.stride);
                break;
              case 4:
                idct4(coefficients, out, c.stride);
                break;
              case 2:
                idct2(coefficients, out, c.stride);
                break;
              default:
                idct1(coefficients, out);
                break;
            }
          }
      }
    }
    if (bits.overrun())
      return bits.ended() ? ImageResult::TRUNCATED : ImageResult::CORRUPT;
    if (!context_) {
      if (!emit_(my, my, rows))
        return ImageResult::STOPPED;
    } else if (my >= 1 && !emit_(my - 1, my, rows)) {
      return ImageResult::STOPPED;
    }
  }
  if (context_ && !emit_(mcus_y_ - 1, mcus_y_ - 1, rows))
    return ImageResult::STOPPED;
  return ImageResult::OK;
}

}  // namespace

bool is_jpeg(const uint8_t *data, size_t size) {
  return data != nullptr && size >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF;
}

bool JpegSource::skip(size_t n) {
  while (n > 0) {
    if (at_ == end_ && !fetch(1))
      return false;
    const size_t step = size_t(end_ - at_) < n ? size_t(end_ - at_) : n;
    at_ += step;
    n -= step;
  }
  return true;
}

bool JpegSource::fetch(size_t want) {
  size_t held = size_t(end_ - at_);
  if (held >= want)
    return true;
  if (reader_ == nullptr || done_)
    return false;
  // What is held moved to the buffer's start, the buffer grown to `want` if need be, then filled.
  const size_t capacity = want > chunk_ ? want : chunk_;
  if (held > 0 && at_ != buffer_.data())
    std::memmove(buffer_.data(), at_, held);
  if (buffer_.size() < capacity)
    buffer_.resize(capacity);
  while (held < want) {
    const size_t got = reader_->read(buffer_.data() + held, buffer_.size() - held);
    if (got == 0) {
      done_ = true;
      break;
    }
    held += got;
  }
  at_ = buffer_.data();
  end_ = at_ + held;
  return held >= want;
}

namespace {
// A scale given beforehand.
class FixedScale : public JpegRows {
 public:
  FixedScale(int scale, JpegRows &rows) : scale_(scale), rows_(rows) {}
  int scale(uint16_t, uint16_t) override { return scale_; }
  bool begin(uint16_t width, uint16_t height) override { return rows_.begin(width, height); }
  bool row(const uint8_t *rgb) override { return rows_.row(rgb); }

 private:
  int scale_;
  JpegRows &rows_;
};
}  // namespace

// On the heap: its tables are some 6 KB, too much for a microcontroller's task stack (ESPHome's loop has 8 KB).
ImageResult jpeg_size(const uint8_t *data, size_t size, uint16_t &width, uint16_t &height) {
  JpegSource source(data, size);
  std::unique_ptr<Decoder> decoder(new (std::nothrow) Decoder(source));
  if (!decoder)
    return ImageResult::TOO_LARGE;
  const ImageResult result = decoder->headers(true);
  if (result == ImageResult::OK || result == ImageResult::UNSUPPORTED || result == ImageResult::TOO_LARGE) {
    width = decoder->width();
    height = decoder->height();
  }
  return result;
}

ImageResult decode_jpeg(JpegSource &source, JpegRows &rows) {
  std::unique_ptr<Decoder> decoder(new (std::nothrow) Decoder(source));
  if (!decoder)
    return ImageResult::TOO_LARGE;
  return decoder->decode(rows);
}

ImageResult decode_jpeg(const uint8_t *data, size_t size, int scale, JpegRows &rows) {
  JpegSource source(data, size);
  FixedScale fixed(scale, rows);
  return decode_jpeg(source, fixed);
}

}  // namespace zilloscope
