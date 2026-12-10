#pragma once
// An icon read from an image's bytes (a download, a file of the display): decoded by the core's decoder
// (image_decoder.h) into the compiled icons' format (icon.h), by the same rules as components/zilloscope/icons.py:
// index 0 transparent, then the RGB565 colours in the order they first appear, 4 bits a pixel up to 16 entries,
// 8 bits beyond; each row starts a new byte. The same GIF gives the same arrays as when it is compiled in. Unlike a
// compiled icon, an image of another size is resized to the icon's; past 254 colours (255 entries with the
// transparent one, icon.h's palette_size), a colour takes the palette's nearest. Checked by
// tests/image-decoding/icons.txt (tests/contracts_test.cpp).
#include <cstdint>
#include <string>
#include <vector>

#include "icon.h"
#include "image_decoder.h"

namespace zilloscope {

constexpr uint16_t kMaxIconFrames = 64;           // as icons.py
constexpr uint32_t kMaxIconPixelBytes = 64 * 1024;  // every frame's pixels

// An icon and the arrays it points to. `icon` points into the vectors: moved or copied, rebind() it.
struct OwnedIcon {
  std::string name;
  std::vector<uint16_t> palette;
  std::vector<IconFrame> frames;
  std::vector<uint8_t> pixels;
  Icon icon{};

  // Points `icon` at the arrays (none: an icon of no frame, drawn as nothing).
  void rebind();
};

// Decodes `data` into `out` at `size` x `size` (out.name kept). Beyond kMaxIconFrames frames or kMaxIconPixelBytes
// bytes of pixels: TOO_LARGE. On failure `out` is left as it was.
ImageResult icon_from_image(const uint8_t *data, size_t size, uint16_t icon_size, OwnedIcon &out);

}  // namespace zilloscope
