#include "transition.h"

#include <cstring>

namespace zilloscope {

namespace {

const struct {
  const char *name;
  Transition transition;
} kNames[] = {
    {"cut", Transition::CUT},   {"slide_left", Transition::SLIDE_LEFT}, {"slide_up", Transition::SLIDE_UP},
    {"fade", Transition::FADE}, {"wipe", Transition::WIPE},             {"dissolve", Transition::DISSOLVE},
};

// The share of the transition done, out of `scale`: 0 at the start, `scale` at its end.
uint32_t progress(uint32_t elapsed_ms, uint32_t duration_ms, uint32_t scale) {
  if (duration_ms == 0 || elapsed_ms >= duration_ms)
    return scale;
  return uint32_t(uint64_t(elapsed_ms) * scale / duration_ms);
}

}  // namespace

bool transition_from_name(const std::string &name, Transition &transition) {
  for (const auto &entry : kNames)
    if (name == entry.name) {
      transition = entry.transition;
      return true;
    }
  return false;
}

const char *transition_name(Transition transition) {
  for (const auto &entry : kNames)
    if (entry.transition == transition)
      return entry.name;
  return "cut";
}

void compose_transition(Canvas &out, const Canvas &from, const Canvas &to, Transition transition, uint32_t elapsed_ms,
                        uint32_t duration_ms, uint32_t seed) {
  const int width = out.width(), height = out.height();
  const size_t row = size_t(width) * 3, bytes = row * size_t(height);
  uint8_t *dst = out.data();
  const uint8_t *a = from.data(), *b = to.data();
  if (transition == Transition::CUT || elapsed_ms >= duration_ms) {
    std::memcpy(dst, b, bytes);
    return;
  }
  switch (transition) {
    case Transition::SLIDE_LEFT: {
      // Column x shows the column x + offset of the two pictures side by side.
      const int offset = int(progress(elapsed_ms, duration_ms, uint32_t(width)));
      for (int y = 0; y < height; y++) {
        const size_t line = size_t(y) * row;
        const size_t kept = size_t(width - offset) * 3;
        std::memcpy(dst + line, a + line + size_t(offset) * 3, kept);
        std::memcpy(dst + line + kept, b + line, size_t(offset) * 3);
      }
      break;
    }
    case Transition::SLIDE_UP: {
      const int offset = int(progress(elapsed_ms, duration_ms, uint32_t(height)));
      std::memcpy(dst, a + size_t(offset) * row, size_t(height - offset) * row);
      std::memcpy(dst + size_t(height - offset) * row, b, size_t(offset) * row);
      break;
    }
    case Transition::FADE: {
      const uint32_t k = progress(elapsed_ms, duration_ms, 256);
      for (size_t i = 0; i < bytes; i++)
        dst[i] = uint8_t((uint32_t(a[i]) * (256 - k) + uint32_t(b[i]) * k) >> 8);
      break;
    }
    case Transition::WIPE: {
      const int edge = int(progress(elapsed_ms, duration_ms, uint32_t(width)));
      for (int y = 0; y < height; y++) {
        const size_t line = size_t(y) * row, done = size_t(edge) * 3;
        std::memcpy(dst + line, b + line, done);
        std::memcpy(dst + line + done, a + line + done, row - done);
      }
      break;
    }
    case Transition::DISSOLVE: {
      // A pixel switches when its rank, drawn from the seed, is below the share done.
      const uint32_t done = progress(elapsed_ms, duration_ms, 65536);
      const uint32_t pixels = uint32_t(width) * uint32_t(height);
      for (uint32_t i = 0; i < pixels; i++) {
        const uint8_t *source = (transition_hash(seed ^ (i * 0x9E3779B9U)) >> 16) < done ? b : a;
        std::memcpy(dst + size_t(i) * 3, source + size_t(i) * 3, 3);
      }
      break;
    }
    case Transition::CUT:
      break;
  }
}

}  // namespace zilloscope
