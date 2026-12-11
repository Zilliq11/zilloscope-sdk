#include "image_decoder.h"

#include "jpeg_decoder.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace zilloscope {

const char *image_result_name(ImageResult result) {
  switch (result) {
    case ImageResult::OK:
      return "ok";
    case ImageResult::NOT_AN_IMAGE:
      return "not_an_image";
    case ImageResult::TRUNCATED:
      return "truncated";
    case ImageResult::CORRUPT:
      return "corrupt";
    case ImageResult::UNSUPPORTED:
      return "unsupported";
    case ImageResult::TOO_LARGE:
      return "too_large";
    case ImageResult::STOPPED:
      return "stopped";
  }
  return "?";
}

namespace {

const uint8_t kPngSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};

uint32_t be32(const uint8_t *p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint16_t le16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }

// The CRC-32 of PNG's chunks (zlib's polynomial), its table computed by the compiler (in flash, not in RAM).
struct CrcTable {
  uint32_t entries[256];
};
constexpr CrcTable crc_table() {
  CrcTable table{};
  for (uint32_t n = 0; n < 256; n++) {
    uint32_t c = n;
    for (int k = 0; k < 8; k++)
      c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    table.entries[n] = c;
  }
  return table;
}
constexpr CrcTable kCrcTable = crc_table();

uint32_t crc32(const uint8_t *data, size_t size) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < size; i++)
    c = kCrcTable.entries[(c ^ data[i]) & 0xFF] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

// ---------------------------------------------------------------------------------------------------------------------
// Resizing: a source picture given row by row (RGBA, 8 bits a channel) to the sink's rows. The source's pixel x spans
// [x * ow, (x + 1) * ow) and the output's pixel x' spans [x' * sw, (x' + 1) * sw), on a scale where both widths are
// sw * ow; the same for the rows. Each output pixel sums its sources' colours weighted by area and opacity. The source
// may be cropped first (ImageCrop): only its window is resized, the rows outside it skipped.
struct Window {
  uint32_t x, y, width, height;
};
Window window_of(uint32_t width, uint32_t height, ImageCrop crop) {
  if (crop != ImageCrop::CENTER_SQUARE)
    return {0, 0, width, height};
  const uint32_t side = width < height ? width : height;
  return {(width - side) / 2, (height - side) / 2, side, side};
}

class Resampler {
 public:
  void setup(const Window &window, uint32_t ow, uint32_t oh, ImageSink *sink) {
    x0_ = window.x, y0_ = window.y, sw_ = window.width, sh_ = window.height, ow_ = ow, oh_ = oh, sink_ = sink;
    across_.assign(size_t(ow) * 4, 0);
    sums_.assign(size_t(ow) * 4, 0);
    colors_.assign(ow, 0);
    opaque_.assign(ow, 0);
  }
  void start_frame() {
    oy_ = 0;
    sy_ = 0;
    row_ = 0;
    std::fill(sums_.begin(), sums_.end(), 0);
  }
  // The next source row; false when the sink stops.
  bool push(const uint8_t *rgba) {
    const uint32_t row = row_++;
    if (row < y0_ || row - y0_ >= sh_)
      return true;
    rgba += size_t(x0_) * 4;
    // Across: each output pixel's sum of the row's pixels it covers (colour x opacity x width, opacity x width).
    std::fill(across_.begin(), across_.end(), 0);
    uint32_t ox = 0;
    for (uint32_t sx = 0; sx < sw_ && ox < ow_; sx++) {
      const uint64_t a = uint64_t(sx) * ow_, b = a + ow_;
      const uint8_t *p = rgba + size_t(sx) * 4;
      const uint32_t alpha = p[3];
      while (ox < ow_) {
        const uint64_t start = uint64_t(ox) * sw_, end = start + sw_;
        const uint32_t overlap = uint32_t((end < b ? end : b) - (start > a ? start : a));
        uint32_t *s = &across_[size_t(ox) * 4];
        const uint32_t weight = alpha * overlap;
        s[0] += p[0] * weight;
        s[1] += p[1] * weight;
        s[2] += p[2] * weight;
        s[3] += weight;
        if (end > b)
          break;
        ox++;
        if (end == b)
          break;
      }
    }
    // Down: the rows of the output this source row covers.
    const uint64_t a = uint64_t(sy_) * oh_, b = a + oh_;
    sy_++;
    while (oy_ < oh_) {
      const uint64_t start = uint64_t(oy_) * sh_, end = start + sh_;
      const uint64_t overlap = (end < b ? end : b) - (start > a ? start : a);
      for (size_t i = 0; i < sums_.size(); i++)
        sums_[i] += uint64_t(across_[i]) * overlap;
      if (end > b)
        break;
      if (!emit_())
        return false;
      if (end == b)
        break;
    }
    return true;
  }

 private:
  bool emit_() {
    const uint64_t whole = uint64_t(sw_) * sh_;
    for (uint32_t x = 0; x < ow_; x++) {
      uint64_t *s = &sums_[size_t(x) * 4];
      const uint64_t weight = s[3];
      const uint64_t alpha = (weight + whole / 2) / whole;
      if (alpha >= 128) {
        const uint32_t r = uint32_t((s[0] + weight / 2) / weight), g = uint32_t((s[1] + weight / 2) / weight),
                       bl = uint32_t((s[2] + weight / 2) / weight);
        colors_[x] = uint16_t((r >> 3) << 11 | (g >> 2) << 5 | bl >> 3);
        opaque_[x] = 1;
      } else {
        colors_[x] = 0;
        opaque_[x] = 0;
      }
      s[0] = s[1] = s[2] = s[3] = 0;
    }
    return sink_->row(uint16_t(oy_++), colors_.data(), opaque_.data());
  }

  uint32_t x0_{0}, y0_{0}, sw_{0}, sh_{0}, ow_{0}, oh_{0}, oy_{0}, sy_{0}, row_{0};
  ImageSink *sink_{nullptr};
  std::vector<uint32_t> across_;
  std::vector<uint64_t> sums_;
  std::vector<uint16_t> colors_;
  std::vector<uint8_t> opaque_;
};

// ---------------------------------------------------------------------------------------------------------------------
// Bits, least significant first (zlib and GIF's LZW), read across pieces (PNG's IDAT chunks, GIF's sub-blocks).
struct Piece {
  const uint8_t *data;
  size_t size;
};

class BitReader {
 public:
  explicit BitReader(const std::vector<Piece> &pieces) : pieces_(pieces) {}
  // False past the end (then `ended` is set and the bits read are 0).
  bool byte(uint8_t &out) {
    while (piece_ < pieces_.size() && at_ >= pieces_[piece_].size) {
      piece_++;
      at_ = 0;
    }
    if (piece_ >= pieces_.size()) {
      ended = true;
      out = 0;
      return false;
    }
    out = pieces_[piece_].data[at_++];
    return true;
  }
  uint32_t bits(int count) {
    while (held_ < count) {
      uint8_t next;
      byte(next);
      buffer_ |= uint32_t(next) << held_;
      held_ += 8;
    }
    const uint32_t value = buffer_ & ((1u << count) - 1);
    buffer_ >>= count;
    held_ -= count;
    return value;
  }
  void align() { buffer_ = 0, held_ = 0; }
  bool ended{false};

 private:
  const std::vector<Piece> &pieces_;
  size_t piece_{0}, at_{0};
  uint32_t buffer_{0};
  int held_{0};
};

// ---------------------------------------------------------------------------------------------------------------------
// Inflate (RFC 1950 and 1951), as a stream: each byte out goes to Out::put, the last 32 KB kept for the copies.
// Canonical Huffman codes decoded a bit at a time (as zlib's puff.c does).
constexpr int kMaxBits = 15;

struct Huffman {
  int16_t count[kMaxBits + 1];
  int16_t symbol[288];
};

// 0: complete; > 0: incomplete; < 0: over-subscribed.
int build(Huffman &h, const uint8_t *lengths, int n) {
  for (int len = 0; len <= kMaxBits; len++)
    h.count[len] = 0;
  for (int s = 0; s < n; s++)
    h.count[lengths[s]]++;
  if (h.count[0] == n)
    return 0;
  int left = 1;
  for (int len = 1; len <= kMaxBits; len++) {
    left <<= 1;
    left -= h.count[len];
    if (left < 0)
      return left;
  }
  int16_t offsets[kMaxBits + 1];
  offsets[1] = 0;
  for (int len = 1; len < kMaxBits; len++)
    offsets[len + 1] = int16_t(offsets[len] + h.count[len]);
  for (int s = 0; s < n; s++)
    if (lengths[s] != 0)
      h.symbol[offsets[lengths[s]]++] = int16_t(s);
  return left;
}

template <typename Out> class Inflater {
 public:
  Inflater(BitReader &in, Out &out) : in_(in), out_(out), window_(kWindow) {}

  ImageResult run() {
    const uint32_t cmf = in_.bits(8), flg = in_.bits(8);
    if (in_.ended)
      return ImageResult::TRUNCATED;
    if ((cmf & 0x0F) != 8 || (cmf >> 4) > 7 || (cmf * 256 + flg) % 31 != 0)
      return ImageResult::CORRUPT;
    if (flg & 0x20)
      return ImageResult::UNSUPPORTED;  // a preset dictionary
    bool last = false;
    while (!last) {
      last = in_.bits(1) != 0;
      const uint32_t type = in_.bits(2);
      ImageResult result = type == 0 ? stored_() : type == 1 ? fixed_() : type == 2 ? dynamic_() : ImageResult::CORRUPT;
      if (in_.ended)
        return ImageResult::TRUNCATED;
      if (result != ImageResult::OK)
        return result;
    }
    in_.align();
    uint32_t adler = 0;
    for (int i = 0; i < 4; i++)
      adler = adler << 8 | in_.bits(8);
    if (in_.ended)
      return ImageResult::TRUNCATED;
    return adler == (b_ << 16 | a_) ? ImageResult::OK : ImageResult::CORRUPT;
  }

 private:
  static constexpr uint32_t kWindow = 32768;

  bool put_(uint8_t byte) {
    window_[position_++ & (kWindow - 1)] = byte;
    if (written_ < kWindow)
      written_++;
    a_ = (a_ + byte) % 65521;
    b_ = (b_ + a_) % 65521;
    return out_.put(byte);
  }

  ImageResult stored_() {
    in_.align();
    const uint32_t len = in_.bits(16), nlen = in_.bits(16);
    if (in_.ended)
      return ImageResult::TRUNCATED;
    if (len != (~nlen & 0xFFFF))
      return ImageResult::CORRUPT;
    for (uint32_t i = 0; i < len; i++) {
      uint8_t byte;
      if (!in_.byte(byte))
        return ImageResult::TRUNCATED;
      if (!put_(byte))
        return out_.result();
    }
    return ImageResult::OK;
  }

  int decode_(const Huffman &h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= kMaxBits; len++) {
      code |= int(in_.bits(1));
      const int count = h.count[len];
      if (code - count < first)
        return h.symbol[index + (code - first)];
      index += count;
      first += count;
      first <<= 1;
      code <<= 1;
      if (in_.ended)
        return -1;
    }
    return -1;
  }

  ImageResult codes_(const Huffman &lengths, const Huffman &distances) {
    static const uint16_t kLengthBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                             31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                             2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t kDistanceBase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,
                                               33,  49,  65,  97,  129, 193,  257,  385,  513,  769,
                                               1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t kDistanceExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                               6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
      int symbol = decode_(lengths);
      if (in_.ended)
        return ImageResult::TRUNCATED;
      if (symbol < 0)
        return ImageResult::CORRUPT;
      if (symbol < 256) {
        if (!put_(uint8_t(symbol)))
          return out_.result();
        continue;
      }
      if (symbol == 256)
        return ImageResult::OK;
      symbol -= 257;
      if (symbol >= 29)
        return ImageResult::CORRUPT;
      const uint32_t length = kLengthBase[symbol] + in_.bits(kLengthExtra[symbol]);
      symbol = decode_(distances);
      if (in_.ended)
        return ImageResult::TRUNCATED;
      if (symbol < 0 || symbol >= 30)
        return ImageResult::CORRUPT;
      const uint32_t distance = kDistanceBase[symbol] + in_.bits(kDistanceExtra[symbol]);
      if (distance > written_)
        return ImageResult::CORRUPT;
      for (uint32_t i = 0; i < length; i++)
        if (!put_(window_[(position_ - distance) & (kWindow - 1)]))
          return out_.result();
    }
  }

  ImageResult fixed_() {
    uint8_t lengths[288];
    for (int s = 0; s < 144; s++)
      lengths[s] = 8;
    for (int s = 144; s < 256; s++)
      lengths[s] = 9;
    for (int s = 256; s < 280; s++)
      lengths[s] = 7;
    for (int s = 280; s < 288; s++)
      lengths[s] = 8;
    Huffman literal, distance;
    build(literal, lengths, 288);
    for (int s = 0; s < 30; s++)
      lengths[s] = 5;
    build(distance, lengths, 30);
    return codes_(literal, distance);
  }

  ImageResult dynamic_() {
    static const uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    const int nlen = int(in_.bits(5)) + 257, ndist = int(in_.bits(5)) + 1, ncode = int(in_.bits(4)) + 4;
    if (in_.ended)
      return ImageResult::TRUNCATED;
    if (nlen > 286 || ndist > 30)
      return ImageResult::CORRUPT;
    uint8_t lengths[320] = {0};
    for (int i = 0; i < ncode; i++)
      lengths[kOrder[i]] = uint8_t(in_.bits(3));
    Huffman literal, distance;
    if (build(literal, lengths, 19) != 0)
      return ImageResult::CORRUPT;
    int index = 0;
    while (index < nlen + ndist) {
      int symbol = decode_(literal);
      if (in_.ended)
        return ImageResult::TRUNCATED;
      if (symbol < 0)
        return ImageResult::CORRUPT;
      if (symbol < 16) {
        lengths[index++] = uint8_t(symbol);
        continue;
      }
      uint8_t value = 0;
      int repeat;
      if (symbol == 16) {
        if (index == 0)
          return ImageResult::CORRUPT;
        value = lengths[index - 1];
        repeat = 3 + int(in_.bits(2));
      } else if (symbol == 17) {
        repeat = 3 + int(in_.bits(3));
      } else {
        repeat = 11 + int(in_.bits(7));
      }
      if (index + repeat > nlen + ndist)
        return ImageResult::CORRUPT;
      while (repeat-- > 0)
        lengths[index++] = value;
    }
    if (lengths[256] == 0)
      return ImageResult::CORRUPT;
    int err = build(literal, lengths, nlen);
    if (err < 0 || (err > 0 && nlen - literal.count[0] != 1))
      return ImageResult::CORRUPT;
    err = build(distance, lengths + nlen, ndist);
    if (err < 0 || (err > 0 && ndist - distance.count[0] != 1))
      return ImageResult::CORRUPT;
    return codes_(literal, distance);
  }

  BitReader &in_;
  Out &out_;
  std::vector<uint8_t> window_;
  uint32_t position_{0}, written_{0};
  uint32_t a_{1}, b_{0};
};

// ---------------------------------------------------------------------------------------------------------------------
// PNG: the inflated bytes, a row at a time (its filter byte first), unfiltered, then RGBA to the resampler.
struct PngHeader {
  uint32_t width{0}, height{0};
  uint8_t depth{0}, type{0}, interlace{0};
};

class PngRows {
 public:
  PngRows(const PngHeader &header, const uint8_t *palette, int palette_size, const uint8_t *alphas, int alphas_size,
          bool has_key, const uint16_t key[3], Resampler &resampler)
      : h_(header), palette_(palette), palette_size_(palette_size), alphas_(alphas), alphas_size_(alphas_size),
        has_key_(has_key), resampler_(resampler) {
    key_[0] = key[0], key_[1] = key[1], key_[2] = key[2];
    channels_ = h_.type == 0 ? 1 : h_.type == 2 ? 3 : h_.type == 3 ? 1 : h_.type == 4 ? 2 : 4;
    const uint32_t bits = channels_ * h_.depth;
    row_bytes_ = (h_.width * bits + 7) / 8;
    step_ = bits >= 8 ? bits / 8 : 1;
    current_.assign(row_bytes_ + 1, 0);
    previous_.assign(row_bytes_ + 1, 0);
    rgba_.assign(size_t(h_.width) * 4, 0);
  }

  bool put(uint8_t byte) {
    if (y_ >= h_.height) {
      result_ = ImageResult::CORRUPT;  // more data than rows
      return false;
    }
    current_[filled_++] = byte;
    if (filled_ < current_.size())
      return true;
    filled_ = 0;
    if (!unfilter_()) {
      result_ = ImageResult::CORRUPT;
      return false;
    }
    convert_();
    current_.swap(previous_);
    y_++;
    if (!resampler_.push(rgba_.data())) {
      result_ = ImageResult::STOPPED;
      return false;
    }
    return true;
  }
  ImageResult result() const { return result_; }
  bool complete() const { return y_ == h_.height && filled_ == 0; }

 private:
  bool unfilter_() {
    uint8_t *row = current_.data() + 1;
    const uint8_t *up = previous_.data() + 1;
    const uint8_t filter = current_[0];
    const uint32_t n = row_bytes_, bpp = step_;
    switch (filter) {
      case 0:
        break;
      case 1:
        for (uint32_t i = bpp; i < n; i++)
          row[i] = uint8_t(row[i] + row[i - bpp]);
        break;
      case 2:
        for (uint32_t i = 0; i < n; i++)
          row[i] = uint8_t(row[i] + up[i]);
        break;
      case 3:
        for (uint32_t i = 0; i < n; i++)
          row[i] = uint8_t(row[i] + ((i >= bpp ? row[i - bpp] : 0) + up[i]) / 2);
        break;
      case 4:
        for (uint32_t i = 0; i < n; i++) {
          const int a = i >= bpp ? row[i - bpp] : 0, b = up[i], c = i >= bpp ? up[i - bpp] : 0;
          const int p = a + b - c, pa = p > a ? p - a : a - p, pb = p > b ? p - b : b - p,
                    pc = p > c ? p - c : c - p;
          row[i] = uint8_t(row[i] + (pa <= pb && pa <= pc ? a : pb <= pc ? b : c));
        }
        break;
      default:
        return false;
    }
    return true;
  }

  // The `channel`th sample of pixel x, at the image's depth.
  uint16_t sample_(const uint8_t *row, uint32_t x, uint32_t channel) const {
    const uint32_t index = x * channels_ + channel;
    switch (h_.depth) {
      case 16:
        return uint16_t(row[index * 2] << 8 | row[index * 2 + 1]);
      case 8:
        return row[index];
      default: {
        const uint32_t bit = index * h_.depth;
        return uint16_t(row[bit / 8] >> (8 - h_.depth - bit % 8) & ((1u << h_.depth) - 1));
      }
    }
  }
  // A sample on 8 bits: 1, 2 and 4 bits stretched (x 255, 85, 17), 16 bits their high byte.
  uint8_t eight_(uint16_t v) const {
    switch (h_.depth) {
      case 1:
        return uint8_t(v * 255);
      case 2:
        return uint8_t(v * 85);
      case 4:
        return uint8_t(v * 17);
      case 16:
        return uint8_t(v >> 8);
      default:
        return uint8_t(v);
    }
  }

  void convert_() {
    const uint8_t *row = current_.data() + 1;
    for (uint32_t x = 0; x < h_.width; x++) {
      uint8_t *out = &rgba_[size_t(x) * 4];
      switch (h_.type) {
        case 0: {
          const uint16_t g = sample_(row, x, 0);
          out[0] = out[1] = out[2] = eight_(g);
          out[3] = has_key_ && g == key_[0] ? 0 : 255;
          break;
        }
        case 2: {
          const uint16_t r = sample_(row, x, 0), g = sample_(row, x, 1), b = sample_(row, x, 2);
          out[0] = eight_(r), out[1] = eight_(g), out[2] = eight_(b);
          out[3] = has_key_ && r == key_[0] && g == key_[1] && b == key_[2] ? 0 : 255;
          break;
        }
        case 3: {
          const uint16_t i = sample_(row, x, 0);
          if (int(i) < palette_size_) {
            out[0] = palette_[i * 3], out[1] = palette_[i * 3 + 1], out[2] = palette_[i * 3 + 2];
          } else {
            out[0] = out[1] = out[2] = 0;  // beyond the palette: black
          }
          out[3] = int(i) < alphas_size_ ? alphas_[i] : 255;
          break;
        }
        case 4:
          out[0] = out[1] = out[2] = eight_(sample_(row, x, 0));
          out[3] = eight_(sample_(row, x, 1));
          break;
        default:
          out[0] = eight_(sample_(row, x, 0)), out[1] = eight_(sample_(row, x, 1));
          out[2] = eight_(sample_(row, x, 2)), out[3] = eight_(sample_(row, x, 3));
          break;
      }
    }
  }

  const PngHeader &h_;
  const uint8_t *palette_;
  int palette_size_;
  const uint8_t *alphas_;
  int alphas_size_;
  bool has_key_;
  uint16_t key_[3];
  Resampler &resampler_;
  uint32_t channels_{1}, row_bytes_{0}, step_{1}, y_{0};
  size_t filled_{0};
  std::vector<uint8_t> current_, previous_, rgba_;
  ImageResult result_{ImageResult::OK};
};

bool png_header(const uint8_t *data, size_t size, PngHeader &h) {
  if (size < 33 || std::memcmp(data, kPngSignature, 8) != 0 || std::memcmp(data + 12, "IHDR", 4) != 0)
    return false;
  h.width = be32(data + 16);
  h.height = be32(data + 20);
  h.depth = data[24];
  h.type = data[25];
  h.interlace = data[28];
  return true;
}

uint16_t output_side(uint16_t asked, uint32_t source) { return asked != 0 ? asked : uint16_t(source); }

ImageResult decode_png(const uint8_t *data, size_t size, uint16_t width, uint16_t height, ImageCrop crop,
                       ImageSink &sink) {
  PngHeader h;
  if (!png_header(data, size, h))
    return size >= 8 && std::memcmp(data, kPngSignature, 8) == 0 ? ImageResult::TRUNCATED : ImageResult::NOT_AN_IMAGE;
  // The chunks: IHDR, PLTE, tRNS, the IDATs; the others skipped (a critical one refused).
  const uint8_t *palette = nullptr, *alphas = nullptr;
  int palette_size = 0, alphas_size = 0;
  bool has_key = false, ended = false;
  uint16_t key[3] = {0, 0, 0};
  std::vector<Piece> idat;
  size_t at = 8;
  bool first = true;
  while (!ended) {
    if (size - at < 12)
      return ImageResult::TRUNCATED;
    const uint32_t length = be32(data + at);
    const uint8_t *type = data + at + 4, *body = data + at + 8;
    if (length > size - at - 12)
      return ImageResult::TRUNCATED;
    if (crc32(type, length + 4) != be32(body + length))
      return ImageResult::CORRUPT;
    if (first != (std::memcmp(type, "IHDR", 4) == 0))
      return ImageResult::CORRUPT;
    first = false;
    if (std::memcmp(type, "IHDR", 4) == 0) {
      if (length != 13)
        return ImageResult::CORRUPT;
    } else if (std::memcmp(type, "PLTE", 4) == 0) {
      if (length % 3 != 0 || length > 768 || length == 0)
        return ImageResult::CORRUPT;
      palette = body;
      palette_size = int(length / 3);
    } else if (std::memcmp(type, "tRNS", 4) == 0) {
      if (h.type == 3) {
        alphas = body;
        alphas_size = int(length > 256 ? 256 : length);
      } else if (h.type == 0 && length >= 2) {
        has_key = true;
        key[0] = uint16_t(body[0] << 8 | body[1]);
      } else if (h.type == 2 && length >= 6) {
        has_key = true;
        for (int i = 0; i < 3; i++)
          key[i] = uint16_t(body[i * 2] << 8 | body[i * 2 + 1]);
      }
    } else if (std::memcmp(type, "IDAT", 4) == 0) {
      idat.push_back({body, length});
    } else if (std::memcmp(type, "IEND", 4) == 0) {
      ended = true;
    } else if (!(type[0] & 0x20)) {
      return ImageResult::UNSUPPORTED;  // an unknown critical chunk
    }
    at += size_t(length) + 12;
  }
  // The header.
  if (h.width == 0 || h.height == 0)
    return ImageResult::CORRUPT;
  if (h.width > kMaxImageSide || h.height > kMaxImageSide)
    return ImageResult::TOO_LARGE;
  const bool depth_ok = h.type == 0   ? (h.depth == 1 || h.depth == 2 || h.depth == 4 || h.depth == 8 || h.depth == 16)
                        : h.type == 3 ? (h.depth == 1 || h.depth == 2 || h.depth == 4 || h.depth == 8)
                        : (h.type == 2 || h.type == 4 || h.type == 6) ? (h.depth == 8 || h.depth == 16)
                                                                       : false;
  if (!depth_ok || data[26] != 0 || data[27] != 0 || h.interlace > 1)
    return ImageResult::CORRUPT;
  if (h.interlace == 1)
    return ImageResult::UNSUPPORTED;
  if (h.type == 3 && palette == nullptr)
    return ImageResult::CORRUPT;
  if (idat.empty())
    return ImageResult::CORRUPT;

  const Window window = window_of(h.width, h.height, crop);
  const uint16_t ow = output_side(width, window.width), oh = output_side(height, window.height);
  if (!sink.begin(ow, oh) || !sink.frame(0))
    return ImageResult::STOPPED;
  Resampler resampler;
  resampler.setup(window, ow, oh, &sink);
  resampler.start_frame();
  PngRows rows(h, palette, palette_size, alphas, alphas_size, has_key, key, resampler);
  BitReader bits(idat);
  Inflater<PngRows> inflater(bits, rows);
  const ImageResult result = inflater.run();
  if (result != ImageResult::OK)
    return result;
  return rows.complete() ? ImageResult::OK : ImageResult::TRUNCATED;
}

// ---------------------------------------------------------------------------------------------------------------------
// GIF: each frame drawn on the screen (RGBA), with the disposal of the one before, then the whole screen resized.
class GifDecoder {
 public:
  GifDecoder(const uint8_t *data, size_t size) : data_(data), size_(size) {}

  ImageResult run(uint16_t width, uint16_t height, ImageCrop crop, ImageSink &sink) {
    if (size_ < 13)
      return ImageResult::TRUNCATED;
    screen_w_ = le16(data_ + 6);
    screen_h_ = le16(data_ + 8);
    const uint8_t packed = data_[10];
    at_ = 13;
    if (screen_w_ == 0 || screen_h_ == 0)
      return ImageResult::CORRUPT;
    if (uint32_t(screen_w_) * screen_h_ > kMaxGifPixels)
      return ImageResult::TOO_LARGE;
    if (packed & 0x80) {
      global_size_ = 2 << (packed & 7);
      if (size_ - at_ < size_t(global_size_) * 3)
        return ImageResult::TRUNCATED;
      global_ = data_ + at_;
      at_ += size_t(global_size_) * 3;
    }
    screen_.assign(size_t(screen_w_) * screen_h_ * 4, 0);
    prefix_.assign(4096, 0);
    suffix_.assign(4096, 0);
    stack_.assign(4097, 0);
    const Window window = window_of(screen_w_, screen_h_, crop);
    const uint16_t ow = output_side(width, window.width), oh = output_side(height, window.height);
    if (!sink.begin(ow, oh))
      return ImageResult::STOPPED;
    resampler_.setup(window, ow, oh, &sink);
    uint32_t frames = 0;
    for (;;) {
      if (at_ >= size_)
        return frames > 0 ? ImageResult::OK : ImageResult::TRUNCATED;  // no trailer: the frames read
      const uint8_t block = data_[at_++];
      if (block == 0x3B)
        return frames > 0 ? ImageResult::OK : ImageResult::CORRUPT;
      if (block == 0x21) {
        const ImageResult result = extension_();
        if (result != ImageResult::OK)
          return result;
      } else if (block == 0x2C) {
        if (++frames > kMaxGifFrames)
          return ImageResult::TOO_LARGE;
        ImageResult result = image_();
        if (result != ImageResult::OK)
          return result;
        if (!sink.frame(duration_()))
          return ImageResult::STOPPED;
        resampler_.start_frame();
        for (uint32_t y = 0; y < screen_h_; y++)
          if (!resampler_.push(&screen_[size_t(y) * screen_w_ * 4]))
            return ImageResult::STOPPED;
        delay_ = 0, transparent_ = -1, disposal_ = 0;  // a control extension holds for one image
      } else {
        return ImageResult::CORRUPT;
      }
    }
  }

 private:
  uint16_t duration_() const {
    const uint32_t ms = delay_ == 0 ? 100 : uint32_t(delay_) * 10;
    return uint16_t(ms < 10 ? 10 : ms > 65535 ? 65535 : ms);
  }

  // Sub-blocks from at_: their pieces, at_ past their terminator.
  ImageResult sub_blocks_(std::vector<Piece> *pieces) {
    for (;;) {
      if (at_ >= size_)
        return ImageResult::TRUNCATED;
      const uint8_t length = data_[at_++];
      if (length == 0)
        return ImageResult::OK;
      if (size_ - at_ < length)
        return ImageResult::TRUNCATED;
      if (pieces != nullptr)
        pieces->push_back({data_ + at_, length});
      at_ += length;
    }
  }

  ImageResult extension_() {
    if (at_ >= size_)
      return ImageResult::TRUNCATED;
    const uint8_t label = data_[at_++];
    if (label == 0xF9) {
      std::vector<Piece> pieces;
      const ImageResult result = sub_blocks_(&pieces);
      if (result != ImageResult::OK)
        return result;
      if (!pieces.empty() && pieces[0].size >= 4) {
        const uint8_t *p = pieces[0].data;
        disposal_ = uint8_t(p[0] >> 2 & 7);
        delay_ = le16(p + 1);
        transparent_ = p[0] & 1 ? p[3] : -1;
      }
      return ImageResult::OK;
    }
    return sub_blocks_(nullptr);
  }

  ImageResult image_() {
    if (size_ - at_ < 10)
      return ImageResult::TRUNCATED;
    const uint32_t left = le16(data_ + at_), top = le16(data_ + at_ + 2), w = le16(data_ + at_ + 4),
                   h = le16(data_ + at_ + 6);
    const uint8_t packed = data_[at_ + 8];
    at_ += 9;
    const uint8_t *table = global_;
    int table_size = global_size_;
    if (packed & 0x80) {
      table_size = 2 << (packed & 7);
      if (size_ - at_ < size_t(table_size) * 3)
        return ImageResult::TRUNCATED;
      table = data_ + at_;
      at_ += size_t(table_size) * 3;
    }
    const bool interlaced = (packed & 0x40) != 0;
    if (at_ >= size_)
      return ImageResult::TRUNCATED;
    const int min_size = data_[at_++];
    if (min_size < 2 || min_size > 8)
      return ImageResult::CORRUPT;
    std::vector<Piece> pieces;
    ImageResult result = sub_blocks_(&pieces);
    if (result != ImageResult::OK)
      return result;
    // The previous frame's disposal, then this one's backup if it asks to be undone.
    if (previous_disposal_ == 2) {
      clear_(previous_rect_[0], previous_rect_[1], previous_rect_[2], previous_rect_[3]);
    } else if (previous_disposal_ == 3 && !saved_.empty()) {
      screen_ = saved_;
    }
    if (disposal_ == 3)
      saved_ = screen_;
    previous_disposal_ = disposal_;
    previous_rect_[0] = left, previous_rect_[1] = top, previous_rect_[2] = w, previous_rect_[3] = h;
    return lzw_(pieces, min_size, left, top, w, h, interlaced, table, table_size);
  }

  void clear_(uint32_t left, uint32_t top, uint32_t w, uint32_t h) {
    for (uint32_t y = top; y < top + h && y < screen_h_; y++)
      for (uint32_t x = left; x < left + w && x < screen_w_; x++)
        std::memset(&screen_[(size_t(y) * screen_w_ + x) * 4], 0, 4);
  }

  ImageResult lzw_(const std::vector<Piece> &pieces, int min_size, uint32_t left, uint32_t top, uint32_t w, uint32_t h,
                   bool interlaced, const uint8_t *table, int table_size) {
    BitReader bits(pieces);
    const int clear = 1 << min_size, end = clear + 1;
    for (int i = 0; i < clear; i++) {
      prefix_[size_t(i)] = 0;
      suffix_[size_t(i)] = uint8_t(i);
    }
    int code_size = min_size + 1, next = clear + 2, previous = -1;
    uint8_t first = 0;
    uint64_t pixel = 0;
    const uint64_t pixels = uint64_t(w) * h;
    // Interlaced rows: every 8th from 0, every 8th from 4, every 4th from 2, every 2nd from 1.
    auto row_of = [&](uint32_t n) -> uint32_t {
      if (!interlaced)
        return n;
      const uint32_t pass1 = (h + 7) / 8, pass2 = (h + 3) / 8, pass3 = (h + 1) / 4;
      if (n < pass1)
        return n * 8;
      n -= pass1;
      if (n < pass2)
        return 4 + n * 8;
      n -= pass2;
      if (n < pass3)
        return 2 + n * 4;
      n -= pass3;
      return 1 + n * 2;
    };
    auto put = [&](uint8_t index) {
      if (pixel >= pixels)
        return;
      const uint32_t x = left + uint32_t(pixel % w), y = top + row_of(uint32_t(pixel / w));
      pixel++;
      if (int(index) == transparent_ || x >= screen_w_ || y >= screen_h_)
        return;
      uint8_t *out = &screen_[(size_t(y) * screen_w_ + x) * 4];
      if (table != nullptr && int(index) < table_size) {
        out[0] = table[index * 3], out[1] = table[index * 3 + 1], out[2] = table[index * 3 + 2];
      } else {
        out[0] = out[1] = out[2] = 0;  // beyond the palette: black
      }
      out[3] = 255;
    };
    while (pixel < pixels) {
      const int code = int(bits.bits(code_size));
      if (bits.ended)
        return ImageResult::TRUNCATED;
      if (code == clear) {
        code_size = min_size + 1;
        next = clear + 2;
        previous = -1;
        continue;
      }
      if (code == end)
        break;
      if (previous < 0) {
        if (code > clear)
          return ImageResult::CORRUPT;
        first = uint8_t(code);
        put(first);
        previous = code;
        continue;
      }
      int current = code;
      size_t depth = 0;
      if (code > next)
        return ImageResult::CORRUPT;
      if (code == next) {
        stack_[depth++] = first;
        current = previous;
      }
      while (current >= clear) {
        stack_[depth++] = suffix_[size_t(current)];
        current = prefix_[size_t(current)];
        if (depth >= 4096)
          return ImageResult::CORRUPT;
      }
      first = uint8_t(current);
      stack_[depth++] = first;
      while (depth > 0)
        put(stack_[--depth]);
      if (next < 4096) {
        prefix_[size_t(next)] = uint16_t(previous);
        suffix_[size_t(next)] = first;
        next++;
        if (next == (1 << code_size) && code_size < 12)
          code_size++;
      }
      previous = code;
    }
    return ImageResult::OK;  // pixels missing stay as they were
  }

  const uint8_t *data_;
  size_t size_, at_{0};
  uint32_t screen_w_{0}, screen_h_{0};
  const uint8_t *global_{nullptr};
  int global_size_{0};
  std::vector<uint8_t> screen_, saved_;
  std::vector<uint16_t> prefix_;
  std::vector<uint8_t> suffix_, stack_;
  uint16_t delay_{0};
  int transparent_{-1};
  uint8_t disposal_{0}, previous_disposal_{0};
  uint32_t previous_rect_[4] = {0, 0, 0, 0};
  Resampler resampler_;
};

bool is_gif(const uint8_t *data, size_t size) {
  return size >= 6 && (std::memcmp(data, "GIF87a", 6) == 0 || std::memcmp(data, "GIF89a", 6) == 0);
}

// ---------------------------------------------------------------------------------------------------------------------
// JPEG (jpeg_decoder.h): decoded at the smallest scale (1/8, 1/4, 1/2 or 1) whose picture, cropped, still has at least
// the output's size, then resized as the others.
class JpegToResampler : public JpegRows {
 public:
  JpegToResampler(uint16_t width, uint16_t height, ImageCrop crop, ImageSink &sink)
      : width_(width), height_(height), crop_(crop), sink_(sink) {}
  // The DCT's reduction: the largest that keeps the (cropped) picture at least the output's size.
  int scale(uint16_t sw, uint16_t sh) override {
    const Window whole = window_of(sw, sh, crop_);
    const uint32_t ow = output_side(width_, whole.width), oh = output_side(height_, whole.height);
    for (int s = 8; s > 1; s /= 2) {
      const Window scaled = window_of((sw + s - 1) / s, (sh + s - 1) / s, crop_);
      if (scaled.width >= ow && scaled.height >= oh)
        return s;
    }
    return 1;
  }
  bool begin(uint16_t width, uint16_t height) override {
    const Window window = window_of(width, height, crop_);
    if (!sink_.begin(output_side(width_, window.width), output_side(height_, window.height)) || !sink_.frame(0))
      return false;
    resampler_.setup(window, output_side(width_, window.width), output_side(height_, window.height), &sink_);
    resampler_.start_frame();
    rgba_.assign(size_t(width) * 4, 255);
    source_width_ = width;
    return true;
  }
  bool row(const uint8_t *rgb) override {
    for (uint32_t x = 0; x < source_width_; x++) {
      rgba_[4 * x] = rgb[3 * x];
      rgba_[4 * x + 1] = rgb[3 * x + 1];
      rgba_[4 * x + 2] = rgb[3 * x + 2];
    }
    return resampler_.push(rgba_.data());
  }

 private:
  uint16_t width_, height_;
  ImageCrop crop_;
  ImageSink &sink_;
  Resampler resampler_;
  std::vector<uint8_t> rgba_;
  uint32_t source_width_{0};
};

ImageResult decode_jpeg_bytes(const uint8_t *data, size_t size, uint16_t width, uint16_t height, ImageCrop crop,
                              ImageSink &sink) {
  JpegSource source(data, size);
  return decode_jpeg_image(source, width, height, sink, crop);
}

}  // namespace

ImageResult decode_jpeg_image(JpegSource &source, uint16_t width, uint16_t height, ImageSink &sink, ImageCrop crop) {
  JpegToResampler rows(width, height, crop, sink);
  return decode_jpeg(source, rows);
}

ImageResult decode_image(const uint8_t *data, size_t size, uint16_t width, uint16_t height, ImageSink &sink,
                         ImageCrop crop) {
  if (data == nullptr || size == 0)
    return ImageResult::NOT_AN_IMAGE;
  if (size >= 8 && std::memcmp(data, kPngSignature, 8) == 0)
    return decode_png(data, size, width, height, crop, sink);
  if (is_gif(data, size)) {
    GifDecoder gif(data, size);
    return gif.run(width, height, crop, sink);
  }
  if (is_jpeg(data, size))
    return decode_jpeg_bytes(data, size, width, height, crop, sink);
  return ImageResult::NOT_AN_IMAGE;
}

bool image_size(const uint8_t *data, size_t size, uint16_t &width, uint16_t &height) {
  if (is_jpeg(data, size))
    return jpeg_size(data, size, width, height) == ImageResult::OK;
  PngHeader h;
  if (data != nullptr && png_header(data, size, h)) {
    width = uint16_t(h.width > 65535 ? 65535 : h.width);
    height = uint16_t(h.height > 65535 ? 65535 : h.height);
    return true;
  }
  if (data != nullptr && is_gif(data, size) && size >= 10) {
    width = le16(data + 6);
    height = le16(data + 8);
    return true;
  }
  return false;
}

}  // namespace zilloscope
