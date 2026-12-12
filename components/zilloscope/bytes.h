#pragma once
// Bytes read and written in order, the one way the core does it: the web channel's messages, a live effect's
// snapshot and its sensed values, the pictures the decoders read (held whole, or read as they download), the
// operations of paint, the packets of E1.31. Numbers in little-endian order unless their name says big endian
// (load_be16, load_be32: the formats that are, PNG, JPEG, E1.31, the native API's frames); floats bit for bit. No byte
// is read nor written by hand elsewhere in the core, nor in the simulator (sim/).
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace zilloscope {

// Numbers read in place, from bytes known to be there.
inline uint16_t load_le16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }
inline uint16_t load_be16(const uint8_t *p) { return uint16_t(p[0] << 8 | p[1]); }
inline uint32_t load_le32(const uint8_t *p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
inline uint32_t load_be32(const uint8_t *p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]);
}

// Numbers written in place, into bytes known to be there (a header filled after its body: the simulator's native API).
inline void store_be16(uint8_t *p, uint16_t value) {
  p[0] = uint8_t(value >> 8);
  p[1] = uint8_t(value);
}
inline void store_le32(uint8_t *p, uint32_t value) {
  p[0] = uint8_t(value);
  p[1] = uint8_t(value >> 8);
  p[2] = uint8_t(value >> 16);
  p[3] = uint8_t(value >> 24);
}

// Bytes read as they come (a download): read() puts up to `max` bytes in `buffer` and returns how many, 0 at the end
// (or on an error).
class ByteStream {
 public:
  virtual ~ByteStream() = default;
  virtual size_t read(uint8_t *buffer, size_t max) = 0;
};

// Reads bytes in order: all held (a message, a file in memory), or read from a ByteStream as the reading goes, a few
// kilobytes held (a picture decoded as it downloads, on a microcontroller without the memory for the whole file). The
// same bytes read the same either way.
//
// The fields (u8 to long_text, bytes, skip) fail once and for all past the end: they give 0, an empty text or
// nullptr, and ok() is false from then on, so that a reader reads every field and checks once. peek() only looks.
// The decoders' inner loops read the held bytes directly: at(), end(), advance(), fetch().
class ByteReader {
 public:
  ByteReader(const uint8_t *data, size_t size) : at_(data), end_(data + (data != nullptr ? size : 0)) {}
  explicit ByteReader(ByteStream &stream, size_t chunk = 1024) : stream_(&stream), chunk_(chunk) {}
  ByteReader(const ByteReader &) = delete;
  ByteReader &operator=(const ByteReader &) = delete;

  uint8_t u8() {
    const uint8_t *p = this->bytes(1);
    return p != nullptr ? p[0] : 0;
  }
  uint16_t u16() {
    const uint8_t *p = this->bytes(2);
    return p != nullptr ? load_le16(p) : 0;
  }
  uint32_t u32() {
    const uint8_t *p = this->bytes(4);
    return p != nullptr ? load_le32(p) : 0;
  }
  int16_t i16() { return int16_t(this->u16()); }
  float f32() {
    const uint32_t bits = this->u32();
    float value;
    std::memcpy(&value, &bits, sizeof value);
    return value;
  }
  std::string text() { return this->text_(this->u8()); }       // length u8
  std::string long_text() { return this->text_(this->u16()); }  // length u16
  // `count` bytes held together, then passed (valid until the next read); nullptr past the end.
  const uint8_t *bytes(size_t count) {
    if (!this->ok_ || (size_t(this->end_ - this->at_) < count && !this->fetch(count))) {
      this->ok_ = false;
      return nullptr;
    }
    const uint8_t *p = this->at_;
    this->at_ += count;
    return p;
  }
  // Passes `count` bytes; false past the end.
  bool skip(size_t count);
  // The byte `k` ahead, -1 past the end; the reading does not fail.
  int peek(size_t k = 0) {
    if (size_t(this->end_ - this->at_) <= k && !this->fetch(k + 1))
      return -1;
    return this->at_[k];
  }

  // The bytes held, not read yet (all that is left, when they are all held).
  const uint8_t *rest() const { return this->at_; }
  size_t left() const { return size_t(this->end_ - this->at_); }
  bool ok() const { return this->ok_; }
  // Every byte read, none past the end.
  bool done() { return this->ok_ && this->at_ == this->end_ && !this->fetch(1); }

  // The decoders' fast path: the bytes held, [at, end).
  const uint8_t *at() const { return this->at_; }
  const uint8_t *end() const { return this->end_; }
  void advance(size_t count) { this->at_ += count; }
  // At least `want` bytes held from at(), reading more from the stream; false if the bytes end first.
  bool fetch(size_t want);

 private:
  std::string text_(size_t length) {
    const uint8_t *p = this->bytes(length);
    return p != nullptr ? std::string(reinterpret_cast<const char *>(p), length) : std::string();
  }

  const uint8_t *at_{nullptr}, *end_{nullptr};
  bool ok_{true};
  ByteStream *stream_{nullptr};
  size_t chunk_{1024};
  std::vector<uint8_t> buffer_;
  bool ended_{false};
};

// Appends values to a byte buffer, as ByteReader reads them.
class ByteWriter {
 public:
  explicit ByteWriter(std::vector<uint8_t> &out) : out_(out) {}
  ByteWriter &u8(uint8_t value) {
    this->out_.push_back(value);
    return *this;
  }
  ByteWriter &u16(uint16_t value) { return this->u8(uint8_t(value)).u8(uint8_t(value >> 8)); }
  ByteWriter &u32(uint32_t value) { return this->u16(uint16_t(value)).u16(uint16_t(value >> 16)); }
  ByteWriter &i16(int16_t value) { return this->u16(uint16_t(value)); }
  ByteWriter &f32(float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof bits);
    return this->u32(bits);
  }
  // Its first 255 bytes (long_text: 65535), after their length.
  ByteWriter &text(const std::string &value) {
    const size_t length = value.size() < 0xFF ? value.size() : 0xFF;
    return this->u8(uint8_t(length)).bytes(value.data(), length);
  }
  ByteWriter &long_text(const std::string &value) {
    const size_t length = value.size() < 0xFFFF ? value.size() : 0xFFFF;
    return this->u16(uint16_t(length)).bytes(value.data(), length);
  }
  ByteWriter &bytes(const void *data, size_t length) {
    const auto *p = static_cast<const uint8_t *>(data);
    this->out_.insert(this->out_.end(), p, p + length);
    return *this;
  }

 private:
  std::vector<uint8_t> &out_;
};

}  // namespace zilloscope
