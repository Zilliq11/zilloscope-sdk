#pragma once
// The media mode's view (the mock-up "B" of projects/megazillo/docs/mockups/media/, chosen on 2026-12-11): on the left
// the cover, 48 x 48 where the tiles mode puts its icon (the media mode's option cover: true; until it is decoded, or
// without it, a box with a note), the page dots under it; on the right the player's name, the title (PRESS_START_8, amber), the artist and the album
// (PIXELMIX_8), each scrolling when it is too long; the progress row: the state (play, pause, buffering dots), the
// elapsed time (blinking while paused), the bar and the duration, or for a radio (no duration) a small equaliser;
// the volume in a box over the texts for MediaView::kVolumeMs after it changed; the colour line. Nothing playing: a
// large note and "NOTHING PLAYING", or the time above it with its option `clock: true`.
#include "../zilloscope/params.h"
#include "../zilloscope_gfx/scroll.h"
#include "../zilloscope_mode_media/media_mode.h"

namespace megazillo {

class MediaView : public zilloscope::MediaView {
 public:
  // A long text: held at its start, then scrolled to the left in a loop, from the time the player came on screen or
  // its title changed (MediaItem::text_ms).
  static constexpr zilloscope::Scroll kScroll{30, 1500, 20};

  explicit MediaView(const zilloscope::Params &params);
  uint16_t cover_size() const override;
  void render(zilloscope::Canvas &canvas, const zilloscope::MediaItem &item,
              const zilloscope::ViewContext &ctx) override;
  void render_idle(zilloscope::Canvas &canvas, const zilloscope::MediaIdle &idle,
                   const zilloscope::ViewContext &ctx) override;

 private:
  bool clock_;
  zilloscope::ScrolledText scrolled_;  // the title, the artist and the album
};

// Its own registration (its sources compiled only when the device's YAML has a media mode: screens' __init__.py).
void register_media_view(zilloscope::Registry &registry);

}  // namespace megazillo
