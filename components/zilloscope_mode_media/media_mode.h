#pragma once
// The "media" mode: what Home Assistant's media players play (title, artist, album, state, progress, the volume when
// it changes), drawn by a view of the project (MediaView), one player at a time. The players that play (or buffer)
// are shown in turn; none: those paused; none paused either: the view's "nothing playing" screen. The rotation, Home
// Assistant's choice and the transition from one player to the next are the core's (item_rotation.h). Its
// configuration and its options: media_config.py.
//
// Without state: what is shown is a function of the time, of the players' values and of the inputs' history (the
// step the volume changed at, inputs.h); the position is computed at each step (media_position.h).
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../zilloscope/item_rotation.h"
#include "../zilloscope/mode.h"
#include "../zilloscope/registry.h"
#include "media_position.h"

namespace zilloscope {

// A player's state as the view draws it: IDLE for idle, off, on, standby, unavailable or anything else.
enum class MediaState : uint8_t { PLAYING, PAUSED, BUFFERING, IDLE };
// Home Assistant's state of a media_player.
MediaState media_state_from_name(const std::string &state);

// The player the view draws.
struct MediaItem {
  static constexpr uint64_t kNoChange = UINT64_MAX;

  std::string name;  // the player's name: its name: option, else its friendly_name, else its entity id
  MediaState state{MediaState::IDLE};
  std::string title, artist, album;  // empty when Home Assistant gives none
  int64_t position_ms{-1};           // -1: unknown
  int64_t duration_ms{-1};           // -1: none (a radio, a stream)
  int volume_permille{-1};           // 0 to 1000; -1: unknown
  bool muted{false};
  // Since the volume or the mute last changed (the gauge the view shows for MediaView::kVolumeMs), kNoChange when it
  // never changed since the first value received, or when the mode's show_volume is off.
  uint64_t volume_age_ms{kNoChange};
  uint64_t shown_ms{0};  // since the player came on screen
  uint64_t text_ms{0};   // since it came on screen or its title changed, the later: where a scrolling text starts
  uint8_t index{0};      // among the players shown, and their count (for page dots)
  uint8_t count{1};
  // Its cover at the view's cover_size() (the mode's cover option), its centred square; nullptr until one is decoded,
  // and when the player gives none.
  const Picture *cover{nullptr};
};

// What the "nothing playing" screen gets.
struct MediaIdle {
  WallClock clock;  // the step's wall clock (valid false before the time is known)
};

class MediaView {
 public:
  static constexpr const char *kViewKind = "media";
  // How long the view shows the volume after it changed (decision 7 of the media study).
  static constexpr uint32_t kVolumeMs = 2000;
  virtual ~MediaView() = default;
  // The side of the cover it draws (0: none): the size the mode's cover option downloads it at.
  virtual uint16_t cover_size() const { return 0; }
  virtual void render(Canvas &canvas, const MediaItem &item, const ViewContext &ctx) = 0;
  // Nothing to show: no player plays nor is paused, or the player chosen from Home Assistant plays nothing.
  virtual void render_idle(Canvas &canvas, const MediaIdle &idle, const ViewContext &ctx) = 0;
};

class MediaMode : public Mode {
 public:
  MediaMode(std::unique_ptr<MediaView> view, const Params &params);
  const char *type() const override { return "media"; }
  void render(Canvas &canvas, const ModeContext &ctx) override;
  std::vector<InputSpec> inputs() const override;
  void pictures(const Inputs &inputs, std::vector<PictureWant> &out) const override;
  std::vector<std::string> item_names() const override { return rotation_.names(); }
  int shown_item(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice) override;
  int step_item(int from, int step, const Inputs &inputs) override;

  // The players shown in turn at this step (indexes in the YAML's list): those that play or buffer, else those
  // paused, else none (decision 1). For the tests.
  const std::vector<int> &showable(const Inputs &inputs);
  // What render() shows at `now_ms` (ItemRotation::shown). For the tests.
  RotationShown shown(uint64_t now_ms, const Inputs &inputs, const ItemChoice &choice = ItemChoice());
  // The player `index` as the view gets it at `now_ms`. For the tests.
  MediaItem item(int index, uint64_t since_ms, uint64_t now_ms, const WallClock &clock, const Inputs &inputs,
                 const RemoteIcons *images = nullptr);
  // The name of player `index`'s cover among the pictures (remote_icons.h). For the tests.
  std::string cover_name(int index) const;

 private:
  // A player's inputs, "<name>.i<k>.<field>".
  enum Field {
    STATE,
    TITLE,
    ARTIST,
    ALBUM,
    DURATION,
    POSITION,
    POSITION_AT,
    VOLUME,
    MUTED,
    FRIENDLY_NAME,
    PICTURE,        // the cover option's
    PICTURE_LOCAL,  // the same, on Home Assistant's origin (Music Assistant's players)
    FIELDS
  };
  struct Player {
    std::string entity;
    std::string label;  // its name: option; empty: its friendly_name
    mutable std::string keys[FIELDS];
  };

  // Each player's name for Home Assistant's choice when the options give none: its entity id.
  static std::vector<std::string> default_names_(const Params &params);
  void build_keys_() const;
  void fill_(MediaItem &out, int index, uint64_t since_ms, uint8_t position, uint8_t count, uint64_t now_ms,
             int64_t epoch_ms, const Inputs &inputs, const RemoteIcons *images) const;
  bool covers_() const { return cover_ && view_->cover_size() > 0; }

  std::unique_ptr<MediaView> view_;
  std::vector<Player> players_;
  ItemRotation rotation_;
  bool show_volume_{true};
  bool cover_{false};
  mutable std::string keys_name_;
  std::vector<int> showable_;  // reused at every step
  MediaItem item_;
};

void zilloscope_mode_media_register(Registry &registry);

}  // namespace zilloscope
