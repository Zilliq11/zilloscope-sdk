// Frames of the API, in clear or encrypted.
// In clear: a zero byte, the payload length and the message type as varints, then the
// payload. Encrypted, with the Noise protocol: 0x01, the body length on two bytes,
// big-endian, then the body. During the handshake, the body is a message of the
// handshake. After it, the body is encrypted: the message type and the data length on
// two bytes each, big-endian, then the data, then the tag.
#pragma once

#include <cstddef>
#include <cstdint>

class NoiseCipher;

// The largest payload kept. Beyond it, the rest of the payload is read and dropped,
// and the connection goes on: the longest messages carry texts, the answer of a
// language model for example, that the device has no use for in full.
constexpr size_t kFramePayloadCapacity = 2048;

// Largest body of a handshake frame, as in ESPHome
constexpr size_t kNoiseHandshakeCapacity = 128;
constexpr size_t kNoiseFrameHeader = 3;
// Type and data length, before the data of an encrypted message
constexpr size_t kNoiseMessageHeader = 4;

class FrameReader {
public:
  enum class Status : uint8_t {
    NeedMore,
    Frame,
    Failed,
  };

  enum class Failure : uint8_t {
    None,
    // First byte of a frame that is not the expected one
    Indicator,
    // A varint longer than 5 bytes
    Varint,
    // A handshake frame longer than kNoiseHandshakeCapacity
    HandshakeLength,
    // An encrypted message too short for its header, or whose data length goes past it
    MessageLength,
    // The tag of an encrypted message does not match
    Tag,
  };

  // Takes bytes until one frame is complete or the input runs out, and returns how
  // many it took. On Status::Frame, the frame stays readable until the next call.
  size_t feed(const uint8_t* bytes, size_t length, Status* status);
  // Frames in clear
  void reset();
  // Frames of the handshake, whole: payload() is their body, type() is 0.
  void startHandshake();
  // Encrypted frames, decrypted as they arrive with `cipher`, on `slot` of the HAL.
  // A message is only handed over once its tag is checked.
  void startSession(NoiseCipher* cipher, int slot);

  uint32_t type() const { return type_; }
  const uint8_t* payload() const { return payload_; }
  // Full length of the payload, even when only its start was kept
  size_t payloadLength() const { return length_; }
  // The payload was longer than kFramePayloadCapacity: only its start was kept.
  bool truncated() const { return length_ > kFramePayloadCapacity; }
  size_t keptLength() const { return truncated() ? kFramePayloadCapacity : length_; }
  Failure failure() const { return failure_; }
  // First byte of a frame that was not the expected one

private:
  enum class Framing : uint8_t {
    Plain,
    Handshake,
    Session,
  };

  enum class Stage : uint8_t {
    Indicator,
    // In clear
    Length,
    Type,
    Payload,
    // Encrypted
    BodyLength,
    Body,
    // The previous frame was handed over
    Done,
  };

  // Adds one byte to the varint being read. False when it is too long.
  bool varintByte(uint8_t byte, bool* complete);
  void start(Framing framing);
  Status fail(Failure failure);
  // Takes bytes of an encrypted body. Returns how many.
  size_t sessionBody(const uint8_t* bytes, size_t length, Status* status);

  Framing framing_ = Framing::Plain;
  Stage stage_ = Stage::Indicator;
  Failure failure_ = Failure::None;
  uint32_t varint_ = 0;
  uint8_t shift_ = 0;
  uint32_t length_ = 0;
  uint32_t type_ = 0;
  uint32_t received_ = 0;
  // Encrypted frames
  NoiseCipher* cipher_ = nullptr;
  int slot_ = 0;
  uint32_t bodyLength_ = 0;
  uint32_t bodyReceived_ = 0;
  uint8_t header_[kNoiseMessageHeader] = {};
  uint8_t tag_[16] = {};
  uint8_t payload_[kFramePayloadCapacity] = {};
};

// Writes the header of a frame in clear into `out`, which needs 11 bytes. Returns its
// length.
size_t frameHeader(uint8_t* out, uint32_t type, size_t payloadLength);
