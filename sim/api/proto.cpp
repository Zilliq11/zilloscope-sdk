#include "proto.h"

#include <cstring>

#include "zilloscope/bytes.h"

ProtoWriter::ProtoWriter(uint8_t* buffer, size_t capacity) : buffer_(buffer), capacity_(capacity) {}

void ProtoWriter::raw(const void* bytes, size_t length) {
  if (!ok_ || length > capacity_ - length_) {
    ok_ = false;
    return;
  }

  memcpy(buffer_ + length_, bytes, length);
  length_ += length;
}

void ProtoWriter::varint(uint64_t value) {
  uint8_t bytes[10];
  size_t count = 0;

  do {
    bytes[count] = static_cast<uint8_t>(value & 0x7F);
    value >>= 7;
    if (value != 0) {
      bytes[count] |= 0x80;
    }
    count++;
  } while (value != 0);

  raw(bytes, count);
}

void ProtoWriter::tag(uint32_t field, uint8_t wireType) {
  varint((static_cast<uint64_t>(field) << 3) | wireType);
}

void ProtoWriter::uint32Field(uint32_t field, uint32_t value) {
  if (value != 0) {
    tag(field, ProtoReader::Varint);
    varint(value);
  }
}

void ProtoWriter::int32Field(uint32_t field, int32_t value) {
  if (value != 0) {
    tag(field, ProtoReader::Varint);
    varint(static_cast<uint64_t>(static_cast<int64_t>(value)));
  }
}

void ProtoWriter::boolField(uint32_t field, bool value) {
  if (value) {
    tag(field, ProtoReader::Varint);
    varint(1);
  }
}

void ProtoWriter::fixed32Field(uint32_t field, uint32_t value) {
  uint8_t bytes[4];  // little endian on the wire, whatever the host
  zilloscope::store_le32(bytes, value);
  tag(field, ProtoReader::Fixed32);
  raw(bytes, sizeof(bytes));
}

void ProtoWriter::floatField(uint32_t field, float value) {
  if (value != 0.0f) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    fixed32Field(field, bits);
  }
}

void ProtoWriter::bytesField(uint32_t field, const uint8_t* bytes, size_t length) {
  if (length != 0) {
    tag(field, ProtoReader::LengthDelimited);
    varint(length);
    raw(bytes, length);
  }
}

void ProtoWriter::stringField(uint32_t field, const char* text) {
  if (text != nullptr) {
    bytesField(field, reinterpret_cast<const uint8_t*>(text), strlen(text));
  }
}

void ProtoWriter::messageField(uint32_t field, const ProtoWriter& message) {
  if (!message.ok()) {
    ok_ = false;
    return;
  }

  bytesField(field, message.data(), message.length());
}

ProtoReader::ProtoReader(const uint8_t* data, size_t length) : data_(data), length_(length) {}

bool ProtoReader::readVarint(uint64_t* value) {
  uint64_t result = 0;

  for (uint8_t shift = 0; shift < 64 && position_ < length_; shift += 7) {
    const uint8_t byte = data_[position_++];
    result |= static_cast<uint64_t>(byte & 0x7F) << shift;
    if ((byte & 0x80) == 0) {
      *value = result;
      return true;
    }
  }

  return false;
}

bool ProtoReader::next() {
  if (failed_ || position_ >= length_) {
    return false;
  }

  uint64_t key;
  if (!readVarint(&key) || (key >> 3) == 0 || (key >> 3) > 0xFFFFFFFFu) {
    failed_ = true;
    return false;
  }

  field_ = static_cast<uint32_t>(key >> 3);
  wireType_ = static_cast<uint8_t>(key & 0x07);
  bytes_ = nullptr;

  switch (wireType_) {
    case Varint:
      failed_ = !readVarint(&value_);
      break;
    case Fixed64:
    case Fixed32: {
      const size_t size = wireType_ == Fixed64 ? 8 : 4;
      if (length_ - position_ < size) {
        failed_ = true;
        break;
      }
      bytes_ = data_ + position_;
      value_ = zilloscope::load_le32(bytes_);
      if (size == 8)
        value_ |= static_cast<uint64_t>(zilloscope::load_le32(bytes_ + 4)) << 32;
      position_ += size;
      break;
    }
    case LengthDelimited:
      if (!readVarint(&value_) || value_ > length_ - position_) {
        failed_ = true;
        break;
      }
      bytes_ = data_ + position_;
      position_ += static_cast<size_t>(value_);
      break;
    default:
      // Groups are not used by api.proto.
      failed_ = true;
      break;
  }

  return !failed_;
}

float ProtoReader::float32() const {
  const uint32_t bits = static_cast<uint32_t>(value_);
  float value;
  memcpy(&value, &bits, sizeof(value));
  return value;
}

void ProtoReader::copyString(char* out, size_t capacity) const {
  if (capacity == 0) {
    return;
  }

  const size_t length = bytes_ == nullptr ? 0 : bytesLength() < capacity - 1 ? bytesLength() : capacity - 1;
  if (length > 0) {
    memcpy(out, bytes_, length);
  }
  out[length] = '\0';
}
