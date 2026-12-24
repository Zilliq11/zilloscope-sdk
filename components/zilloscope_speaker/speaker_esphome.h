#pragma once
// Binding of the speaker capability (__init__.py): the core's SOUND events played by a speaker media player. The
// chimes' volume its setup assistant sets (speaker_setup.h) is the player's announcement volume while a chime plays
// (used by ESPHome when nothing else plays: over music, a chime keeps the music's volume), the YAML's given back after.
#include <cmath>
#include <string>
#include <vector>

#include "esphome/components/audio/audio.h"
#include "esphome/components/speaker/media_player/speaker_media_player.h"
#include "esphome/core/log.h"

#include "../zilloscope/capability_esphome.h"
#include "../zilloscope/zilloscope_esphome.h"
#include "speaker_extension.h"

namespace esphome::zilloscope_esphome {

class SpeakerBinding : public CapabilityBinding {
 public:
  SpeakerBinding() : CapabilityBinding(::zilloscope::Capability::SPEAKER) {}
  void set_player(speaker::SpeakerMediaPlayer *player) { this->player_ = player; }
  void add_file(const char *name, const audio::AudioFile *file) { this->sounds_.push_back({name, file, ""}); }
  void add_url(const char *name, const char *url) { this->sounds_.push_back({name, nullptr, url}); }
  // The player's announcement_volume in the YAML (NaN: none), given back after a chime
  void set_announcement_volume(float volume) { this->announcement_volume_ = volume; }

  // Present from the start: the player is in the firmware (whether a speaker is plugged in, nothing tells).
  void setup() override {
    this->set_present_(true);
    // A chime played at its own volume: the YAML's announcement volume again once the announcement is over
    this->player_->add_on_state_callback([this](media_player::MediaPlayerState state) {
      const bool announcing = state == media_player::MEDIA_PLAYER_STATE_ANNOUNCING;
      if (announcing) {
        this->announced_ = true;
      } else if (this->restore_ && this->announced_) {
        this->restore_ = this->announced_ = false;
        this->player_->set_announcement_volume(this->announcement_volume_);
      }
    });
  }
  // The controller is made by the display component's setup, after this one's: its events are followed from then on
  void loop() override {
    if (this->listening_)
      return;
    ::zilloscope::Controller *controller = this->parent_->controller();
    if (controller == nullptr)
      return;
    this->listening_ = true;
    // The binding registers it: always a SpeakerExtension
    this->extension_ = static_cast<::zilloscope::SpeakerExtension *>(controller->extension("speaker"));
    controller->add_event_listener([this](const ::zilloscope::Event &event) {
      if (event.kind == ::zilloscope::EventKind::SOUND)
        this->play_(event.name);
    });
  }
  void dump_config() override {
    ESP_LOGCONFIG(TAG, "Capability speaker: %u sound(s) on a speaker media player", unsigned(this->sounds_.size()));
  }

 protected:
  static constexpr const char *TAG = "zilloscope.speaker";
  struct Sound {
    std::string name;
    const audio::AudioFile *file;
    std::string url;
  };

  // An announcement. On a player of one pipeline it takes the place of the music, which does not come back;
  // with a media_pipeline too the music goes on, and ducks only if the YAML's mixer is told to
  void play_(const std::string &name) {
    for (const Sound &sound : this->sounds_) {
      if (sound.name != name)
        continue;
      const float volume = this->extension_ != nullptr ? this->extension_->chime_volume() : NAN;
      ESP_LOGD(TAG, "Sound of %s, volume %.0f %%", name.c_str(), std::isfinite(volume) ? volume : -1.0f);
      if (std::isfinite(volume)) {
        this->player_->set_announcement_volume(volume / 100.0f);
        this->restore_ = true;
        this->announced_ = false;
      }
      if (sound.file != nullptr)
        this->player_->play_file(sound.file, true, false);
      else
        this->player_->make_call().set_media_url(sound.url).set_announcement(true).perform();
      return;
    }
  }

  speaker::SpeakerMediaPlayer *player_{nullptr};
  std::vector<Sound> sounds_;
  bool listening_{false};
  ::zilloscope::SpeakerExtension *extension_{nullptr};
  float announcement_volume_{NAN};
  bool restore_{false}, announced_{false};
};

}  // namespace esphome::zilloscope_esphome
