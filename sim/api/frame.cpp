#include "frame.h"

#include <algorithm>
#include <cstring>

#include "noise.h"

namespace {

size_t writeVarint(uint8_t* out, uint32_t value) {
  size_t count = 0;

  do {
    out[count] = static_cast<uint8_t>(value & 0x7F);
    value >>= 7;
    if (value != 0) {
      out[count] |= 0x80;
    }
    count++;
  } while (value != 0);

  return count;
}

}  // namespace

void FrameReader::start(Framing framing) {
  framing_ = framing;
  stage_ = Stage::Indicator;
  failure_ = Failure::None;
  varint_ = 0;
  shift_ = 0;
  length_ = 0;
  type_ = 0;
  received_ = 0;
  bodyLength_ = 0;
  bodyReceived_ = 0;
}

void FrameReader::reset() {
  start(Framing::Plain);
  cipher_ = nullptr;
}

void FrameReader::startHandshake() {
  start(Framing::Handshake);
}

void FrameReader::startSession(NoiseCipher* cipher, int slot) {
  start(Framing::Session);
  cipher_ = cipher;
  slot_ = slot;
}

FrameReader::Status FrameReader::fail(Failure failure) {
  failure_ = failure;
  return Status::Failed;
}

bool FrameReader::varintByte(uint8_t byte, bool* complete) {
  // 5 bytes hold a uint32
  if (shift_ > 28) {
    return false;
  }

  varint_ |= static_cast<uint32_t>(byte & 0x7F) << shift_;
  shift_ += 7;
  *complete = (byte & 0x80) == 0;
  return true;
}

size_t FrameReader::sessionBody(const uint8_t* bytes, size_t length, Status* status) {
  // What precedes the tag is encrypted: the header of the message, then its data.
  const uint32_t encrypted = bodyLength_ - kNoiseTagSize;
  size_t used = 0;

  while (used < length && bodyReceived_ < bodyLength_) {
    const uint8_t* in = bytes + used;
    size_t count = length - used;

    if (bodyReceived_ >= encrypted) {
      count = std::min<size_t>(count, bodyLength_ - bodyReceived_);
      memcpy(tag_ + (bodyReceived_ - encrypted), in, count);
    } else if (bodyReceived_ < kNoiseMessageHeader) {
      count = std::min<size_t>(count, kNoiseMessageHeader - bodyReceived_);
      cipher_->openUpdate(slot_, in, count, header_ + bodyReceived_);
      if (bodyReceived_ + count == kNoiseMessageHeader) {
        type_ = static_cast<uint32_t>(header_[0] << 8 | header_[1]);
        length_ = static_cast<uint32_t>(header_[2] << 8 | header_[3]);
        // Nothing decrypted is trusted yet, but a length past the body ends it all the same.
        if (length_ > encrypted - kNoiseMessageHeader) {
          *status = fail(Failure::MessageLength);
          return used + count;
        }
      }
    } else {
      // The start of the data is kept, the rest decrypted for the tag and dropped.
      const uint32_t offset = bodyReceived_ - kNoiseMessageHeader;
      count = std::min<size_t>(count, encrypted - bodyReceived_);
      if (offset < kFramePayloadCapacity) {
        count = std::min<size_t>(count, kFramePayloadCapacity - offset);
        cipher_->openUpdate(slot_, in, count, payload_ + offset);
      } else {
        uint8_t scratch[64];
        count = std::min(count, sizeof(scratch));
        cipher_->openUpdate(slot_, in, count, scratch);
      }
    }

    bodyReceived_ += static_cast<uint32_t>(count);
    used += count;
  }

  if (bodyReceived_ == bodyLength_) {
    if (!cipher_->openFinish(slot_, tag_)) {
      *status = fail(Failure::Tag);
      return used;
    }
    stage_ = Stage::Done;
    *status = Status::Frame;
  }

  return used;
}

size_t FrameReader::feed(const uint8_t* bytes, size_t length, Status* status) {
  size_t used = 0;
  *status = Status::NeedMore;

  // The previous frame was handed over: start the next one.
  if (stage_ == Stage::Done) {
    stage_ = Stage::Indicator;
  }

  while (used < length) {
    if (stage_ == Stage::Payload) {
      const size_t wanted = length_ - received_;
      const size_t count = wanted < length - used ? wanted : length - used;

      if (received_ < kFramePayloadCapacity) {
        const size_t room = kFramePayloadCapacity - received_;
        memcpy(payload_ + received_, bytes + used, count < room ? count : room);
      }
      received_ += static_cast<uint32_t>(count);
      used += count;

      if (received_ == length_) {
        stage_ = Stage::Done;
        *status = Status::Frame;
        return used;
      }
      continue;
    }

    if (stage_ == Stage::Body) {
      if (framing_ == Framing::Session) {
        used += sessionBody(bytes + used, length - used, status);
        if (*status != Status::NeedMore) {
          return used;
        }
        continue;
      }

      const size_t count = std::min<size_t>(bodyLength_ - bodyReceived_, length - used);
      memcpy(payload_ + bodyReceived_, bytes + used, count);
      bodyReceived_ += static_cast<uint32_t>(count);
      used += count;
      if (bodyReceived_ == bodyLength_) {
        stage_ = Stage::Done;
        *status = Status::Frame;
        return used;
      }
      continue;
    }

    const uint8_t byte = bytes[used++];

    if (stage_ == Stage::Indicator) {
      const uint8_t expected = framing_ == Framing::Plain ? 0x00 : 0x01;
      if (byte != expected) {
        *status = fail(Failure::Indicator);
        return used;
      }
      stage_ = framing_ == Framing::Plain ? Stage::Length : Stage::BodyLength;
      varint_ = 0;
      shift_ = 0;
      bodyLength_ = 0;
      received_ = 0;
      continue;
    }

    if (stage_ == Stage::BodyLength) {
      bodyLength_ = bodyLength_ << 8 | byte;
      if (++received_ < 2) {
        continue;
      }

      bodyReceived_ = 0;
      if (framing_ == Framing::Handshake) {
        if (bodyLength_ > kNoiseHandshakeCapacity) {
          *status = fail(Failure::HandshakeLength);
          return used;
        }
        // The client's hello, empty
        if (bodyLength_ == 0) {
          length_ = 0;
          type_ = 0;
          stage_ = Stage::Done;
          *status = Status::Frame;
          return used;
        }
        length_ = bodyLength_;
        type_ = 0;
      } else {
        if (bodyLength_ < kNoiseMessageHeader + kNoiseTagSize) {
          *status = fail(Failure::MessageLength);
          return used;
        }
        cipher_->openBegin(slot_);
      }
      stage_ = Stage::Body;
      continue;
    }

    bool complete = false;
    if (!varintByte(byte, &complete)) {
      *status = fail(Failure::Varint);
      return used;
    }
    if (!complete) {
      continue;
    }

    if (stage_ == Stage::Length) {
      length_ = varint_;
      stage_ = Stage::Type;
      varint_ = 0;
      shift_ = 0;
    } else {
      type_ = varint_;
      received_ = 0;
      stage_ = Stage::Payload;
      if (length_ == 0) {
        stage_ = Stage::Done;
        *status = Status::Frame;
        return used;
      }
    }
  }

  return used;
}

size_t frameHeader(uint8_t* out, uint32_t type, size_t payloadLength) {
  out[0] = 0x00;
  size_t length = 1;
  length += writeVarint(out + length, static_cast<uint32_t>(payloadLength));
  length += writeVarint(out + length, type);
  return length;
}
