#include "e131.h"

#include "bytes.h"

#include <cstring>

namespace zilloscope {

namespace {
const uint8_t kAcnId[12] = {0x41, 0x53, 0x43, 0x2d, 0x45, 0x31, 0x2e, 0x31, 0x37, 0x00, 0x00, 0x00};
// Offsets in the packet (E1.31-2016 and 2025, as ESPHome's E131RawPacket).
constexpr size_t kAcnIdAt = 4, kRootVectorAt = 18, kCidAt = 22, kFrameVectorAt = 40, kSourceNameAt = 44,
                 kPriorityAt = 108, kSequenceAt = 111, kOptionsAt = 112, kUniverseAt = 113, kDmpVectorAt = 117,
                 kCountAt = 123, kValuesAt = 125;
constexpr int kMaxValues = 513;  // start code included

}  // namespace

bool parse_e131(const uint8_t *packet, size_t length, E131Data &out) {
  if (length < kValuesAt + 2)  // at least the start code and one value
    return false;
  if (std::memcmp(packet + kAcnIdAt, kAcnId, sizeof(kAcnId)) != 0 || load_be32(packet + kRootVectorAt) != 4 ||
      load_be32(packet + kFrameVectorAt) != 2 || packet[kDmpVectorAt] != 2 || packet[kValuesAt] != 0)
    return false;
  const int count = load_be16(packet + kCountAt);  // start code included
  if (count < 1 || count > kMaxValues || size_t(kValuesAt + count) > length)
    return false;
  out.universe = load_be16(packet + kUniverseAt);
  out.values = packet + kValuesAt + 1;
  out.count = uint16_t(count - 1);
  out.cid = packet + kCidAt;
  out.source_name = packet + kSourceNameAt;
  out.priority = packet[kPriorityAt];
  out.sequence = packet[kSequenceAt];
  out.options = packet[kOptionsAt];
  return true;
}

int e131_universe_count(int lights) { return (lights + kE131LightsPerUniverse - 1) / kE131LightsPerUniverse; }

bool apply_e131_rgb(const E131Data &data, uint16_t first_universe, uint8_t *rgb, int lights, bool blank_rest) {
  const int last = first_universe + e131_universe_count(lights) - 1;
  if (data.universe < first_universe || data.universe > last)
    return false;
  const int offset = (data.universe - first_universe) * kE131LightsPerUniverse;
  int universe_end = offset + kE131LightsPerUniverse;
  if (universe_end > lights)
    universe_end = lights;
  int end = universe_end;
  if (end > offset + data.count / 3)
    end = offset + data.count / 3;
  if (end > offset)
    std::memcpy(rgb + size_t(offset) * 3, data.values, size_t(end - offset) * 3);
  else
    end = offset;
  if (blank_rest && universe_end > end)
    std::memset(rgb + size_t(end) * 3, 0, size_t(universe_end - end) * 3);
  return true;
}

}  // namespace zilloscope
