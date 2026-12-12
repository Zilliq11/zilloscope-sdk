#include "noise.h"

#include <cstring>

#include "hal/hal.h"
#include "zilloscope/bytes.h"

namespace {

constexpr char kProtocolName[] = "Noise_NNpsk0_25519_ChaChaPoly_SHA256";
constexpr char kPrologue[] = "NoiseAPIInit";
constexpr size_t kHashSize = 32;
constexpr size_t kBlockSize = 64;
constexpr size_t kNonceSize = 12;

// A memset the compiler cannot drop
void wipe(void* data, size_t length) {
  volatile uint8_t* bytes = static_cast<volatile uint8_t*>(data);
  while (length-- > 0) {
    *bytes++ = 0;
  }
}

// HMAC-SHA256 of RFC 2104 over `a` then `b`, with a key of kHashSize bytes
void hmac(const uint8_t* key, const uint8_t* a, size_t aLength, const uint8_t* b, size_t bLength, uint8_t* out) {
  uint8_t pad[kBlockSize];
  uint8_t inner[kHashSize];

  memset(pad, 0x36, sizeof(pad));
  for (size_t i = 0; i < kHashSize; i++) {
    pad[i] ^= key[i];
  }
  hal::sha256Begin();
  hal::sha256Update(pad, sizeof(pad));
  hal::sha256Update(a, aLength);
  hal::sha256Update(b, bLength);
  hal::sha256Finish(inner);

  memset(pad, 0x5C, sizeof(pad));
  for (size_t i = 0; i < kHashSize; i++) {
    pad[i] ^= key[i];
  }
  hal::sha256Begin();
  hal::sha256Update(pad, sizeof(pad));
  hal::sha256Update(inner, sizeof(inner));
  hal::sha256Finish(out);

  wipe(pad, sizeof(pad));
  wipe(inner, sizeof(inner));
}

// HKDF of the specification, section 4.3: two outputs, or three when `third` is given.
// The outputs may be `chainingKey`.
void hkdf(const uint8_t* chainingKey, const uint8_t* input, size_t inputLength, uint8_t* first, uint8_t* second,
          uint8_t* third = nullptr) {
  uint8_t tempKey[kHashSize];
  uint8_t outputs[3][kHashSize];
  const uint8_t one = 0x01;
  const uint8_t two = 0x02;
  const uint8_t three = 0x03;

  hmac(chainingKey, input, inputLength, nullptr, 0, tempKey);
  hmac(tempKey, &one, 1, nullptr, 0, outputs[0]);
  hmac(tempKey, outputs[0], kHashSize, &two, 1, outputs[1]);
  if (third != nullptr) {
    hmac(tempKey, outputs[1], kHashSize, &three, 1, outputs[2]);
  }

  memcpy(first, outputs[0], kHashSize);
  memcpy(second, outputs[1], kHashSize);
  if (third != nullptr) {
    memcpy(third, outputs[2], kHashSize);
  }

  wipe(tempKey, sizeof(tempKey));
  wipe(outputs, sizeof(outputs));
}

bool allZero(const uint8_t* bytes, size_t length) {
  uint8_t any = 0;
  for (size_t i = 0; i < length; i++) {
    any |= bytes[i];
  }
  return any == 0;
}

int base64Value(uint8_t c) {
  if (c >= 'A' && c <= 'Z') {
    return c - 'A';
  }
  if (c >= 'a' && c <= 'z') {
    return c - 'a' + 26;
  }
  if (c >= '0' && c <= '9') {
    return c - '0' + 52;
  }
  if (c == '+') {
    return 62;
  }
  if (c == '/') {
    return 63;
  }
  return -1;
}

}  // namespace

void NoiseCipher::init(const uint8_t* key) {
  memcpy(key_, key, kNoiseKeySize);
  counter_ = 0;
}

void NoiseCipher::clear() {
  wipe(key_, sizeof(key_));
  counter_ = 0;
}

void NoiseCipher::nonce(uint8_t* out) const {
  // 32 bits of zeros, then the counter in little-endian (section 12.3)
  memset(out, 0, 4);
  for (size_t i = 0; i < 8; i++) {
    out[4 + i] = static_cast<uint8_t>(counter_ >> (8 * i));
  }
}

void NoiseCipher::seal(uint8_t* data, size_t length) {
  uint8_t n[kNonceSize];
  nonce(n);
  hal::aeadSeal(key_, n, nullptr, 0, data, length, data);
  counter_++;
}

void NoiseCipher::openBegin(int slot) {
  uint8_t n[kNonceSize];
  nonce(n);
  hal::aeadOpenBegin(slot, key_, n, nullptr, 0);
}

void NoiseCipher::openUpdate(int slot, const uint8_t* in, size_t length, uint8_t* out) {
  hal::aeadOpenUpdate(slot, in, length, out);
}

bool NoiseCipher::openFinish(int slot, const uint8_t* tag) {
  counter_++;
  return hal::aeadOpenFinish(slot, tag);
}

void NoiseResponder::begin(const uint8_t* hello, size_t helloLength, const uint8_t* psk) {
  // The name is longer than a hash: the hash of the name (section 5.2)
  hal::sha256Begin();
  hal::sha256Update(reinterpret_cast<const uint8_t*>(kProtocolName), sizeof(kProtocolName) - 1);
  hal::sha256Finish(hash_);
  memcpy(chainingKey_, hash_, kHashSize);

  // MixHash(prologue)
  uint8_t length[2];
  zilloscope::store_be16(length, static_cast<uint16_t>(helloLength));
  hal::sha256Begin();
  hal::sha256Update(hash_, kHashSize);
  hal::sha256Update(reinterpret_cast<const uint8_t*>(kPrologue), sizeof(kPrologue) - 1);
  hal::sha256Update(length, sizeof(length));
  hal::sha256Update(hello, helloLength);
  hal::sha256Finish(hash_);

  memcpy(psk_, psk, kNoiseKeySize);
}

void NoiseResponder::mixHash(const uint8_t* data, size_t length) {
  hal::sha256Begin();
  hal::sha256Update(hash_, kHashSize);
  hal::sha256Update(data, length);
  hal::sha256Finish(hash_);
}

void NoiseResponder::mixKey(const uint8_t* input, size_t length) {
  hkdf(chainingKey_, input, length, chainingKey_, key_);
}

bool NoiseResponder::read(int slot, const uint8_t* message, size_t length) {
  if (length < kNoiseHandshakeMessage) {
    return false;
  }

  // psk: MixKeyAndHash
  uint8_t tempHash[kHashSize];
  hkdf(chainingKey_, psk_, kNoiseKeySize, chainingKey_, tempHash, key_);
  mixHash(tempHash, kHashSize);
  wipe(tempHash, sizeof(tempHash));

  // e: with a psk in the pattern, the ephemeral key is mixed into the key too
  memcpy(remoteEphemeral_, message, kNoiseKeySize);
  mixHash(remoteEphemeral_, kNoiseKeySize);
  mixKey(remoteEphemeral_, kNoiseKeySize);

  // DecryptAndHash of the payload, with the first nonce of the new key. Its content,
  // empty from aioesphomeapi, is not used.
  const uint8_t* ciphertext = message + kNoiseKeySize;
  const size_t ciphertextLength = length - kNoiseKeySize;
  const size_t payloadLength = ciphertextLength - kNoiseTagSize;
  const uint8_t nonce[kNonceSize] = {};
  uint8_t scratch[32];

  hal::aeadOpenBegin(slot, key_, nonce, hash_, kHashSize);
  for (size_t done = 0; done < payloadLength;) {
    const size_t count = payloadLength - done < sizeof(scratch) ? payloadLength - done : sizeof(scratch);
    hal::aeadOpenUpdate(slot, ciphertext + done, count, scratch);
    done += count;
  }
  wipe(scratch, sizeof(scratch));

  if (!hal::aeadOpenFinish(slot, ciphertext + payloadLength)) {
    return false;
  }

  mixHash(ciphertext, ciphertextLength);
  return true;
}

bool NoiseResponder::write(uint8_t* out, NoiseCipher* receive, NoiseCipher* send) {
  uint8_t secret[kNoiseKeySize];
  uint8_t shared[kNoiseKeySize];
  bool ok = false;

  hal::cryptoRandom(secret, sizeof(secret));
  // e, mixed into the key as well, as in read()
  if (hal::x25519(secret, nullptr, out)) {
    mixHash(out, kNoiseKeySize);
    mixKey(out, kNoiseKeySize);

    // ee. All zeros would mean a key of low order from the initiator.
    if (hal::x25519(secret, remoteEphemeral_, shared) && !allZero(shared, sizeof(shared))) {
      mixKey(shared, sizeof(shared));

      // EncryptAndHash of an empty payload: the tag alone
      const uint8_t nonce[kNonceSize] = {};
      uint8_t* tag = out + kNoiseKeySize;
      hal::aeadSeal(key_, nonce, hash_, kHashSize, nullptr, 0, tag);
      mixHash(tag, kNoiseTagSize);

      // Split: the initiator sends with the first key, the responder with the second.
      uint8_t first[kNoiseKeySize];
      uint8_t second[kNoiseKeySize];
      hkdf(chainingKey_, nullptr, 0, first, second);
      receive->init(first);
      send->init(second);
      wipe(first, sizeof(first));
      wipe(second, sizeof(second));
      ok = true;
    }
  }

  wipe(secret, sizeof(secret));
  wipe(shared, sizeof(shared));
  clear();
  return ok;
}

void NoiseResponder::clear() {
  wipe(chainingKey_, sizeof(chainingKey_));
  wipe(hash_, sizeof(hash_));
  wipe(key_, sizeof(key_));
  wipe(psk_, sizeof(psk_));
  wipe(remoteEphemeral_, sizeof(remoteEphemeral_));
}

bool noiseDecodeKey(const uint8_t* text, size_t length, uint8_t* key) {
  while (length > 0 && text[length - 1] == '=') {
    length--;
  }
  // 32 bytes make 43 characters, the last with 2 bits to spare
  if (length != 43) {
    return false;
  }

  uint32_t bits = 0;
  int count = 0;
  size_t written = 0;

  for (size_t i = 0; i < length; i++) {
    const int value = base64Value(text[i]);
    if (value < 0) {
      return false;
    }
    bits = (bits << 6) | static_cast<uint32_t>(value);
    count += 6;
    if (count >= 8) {
      count -= 8;
      key[written++] = static_cast<uint8_t>(bits >> count);
    }
  }

  return written == kNoiseKeySize;
}
