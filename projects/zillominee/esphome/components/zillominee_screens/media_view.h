#pragma once
// The media mode's view (the mock-up "F2" of projects/zillominee/docs/mockups/media/, chosen on 2026-12-11): a record
// in the middle, 22 pixels across, an empty row above and below it, turning with the track's position (still when
// paused, dimmed then), its label a colour drawn from the title, its outer grooves lit with the sound in that colour
// (a level made up from the time: Home Assistant publishes none); the title crossing the screen once when the player
// comes on screen or its title changes; page dots on the right; the bottom row always amber: the progress, a glint
// running along it for a radio, a dot sweeping it while buffering, a dot running round the rim too; the volume over
// the bottom rows for MediaView::kVolumeMs after it changed. Nothing playing: a note, or the time above a smaller one
// with its option `clock: true`. With the mode's `cover: true`, the record's label is the player's cover (9 x 9), and
// the light on the grooves its colour (its average, as bright as it goes).
#include "../zilloscope/params.h"
#include "../zilloscope_mode_media/media_mode.h"

namespace zillominee {

class MediaView : public zilloscope::MediaView {
 public:
  static constexpr int kIntroPixelsPerSecond = 24;  // the title crossing the screen once
  static constexpr uint32_t kKnotMs = 160;          // the made-up sound level's knots
  static constexpr uint32_t kBeatMs = 469;          // and its soft beat (128 bpm)

  static constexpr uint16_t kCoverSize = 9;  // the label's

  explicit MediaView(const zilloscope::Params &params);
  uint16_t cover_size() const override { return kCoverSize; }
  void render(zilloscope::Canvas &canvas, const zilloscope::MediaItem &item,
              const zilloscope::ViewContext &ctx) override;
  void render_idle(zilloscope::Canvas &canvas, const zilloscope::MediaIdle &idle,
                   const zilloscope::ViewContext &ctx) override;

  // The made-up sound level, 0 to 1 (0 unless playing and not muted): a function of the step's time. For the tests.
  static float sound_level(const zilloscope::MediaItem &item, uint64_t now_ms);

 private:
  bool clock_;
};

// Its own registration (its sources compiled only when the device's YAML has a media mode: screens' __init__.py).
void register_media_view(zilloscope::Registry &registry);

}  // namespace zillominee
