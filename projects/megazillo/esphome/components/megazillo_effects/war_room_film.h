#pragma once
// The film of the war room (its styles cinema and archive): an opening, the launch of a missile by night, then its fall
// on a city, the flash and the cloud. In cinema the opening is a red alert and its countdown; in archive, the leader of an
// old reel, and everything after it is a worn brown print. The colours and the drawings are in war_room_art.h.
#include <cstdint>
#include <vector>

#include "../zilloscope_fx/fx.h"
#include "pen.h"
#include "war_room_kit.h"

namespace megazillo {
namespace war_room {

class Film {
 public:
  // The acts, in ms.
  static constexpr uint32_t kAlert = 15000, kLeader = 6000, kLaunch = 7500, kCity = 21000;
  static constexpr uint32_t kFall = 3300;  // into the last act: the blast

  explicit Film(bool archive) : archive_(archive) {}
  uint32_t opening() const { return archive_ ? kLeader : kAlert; }
  uint32_t length() const { return opening() + kLaunch + kCity; }
  // Once: the tables.
  void start(uint32_t seed);
  // The picture `t` ms after the beginning of a showing, whose stars, smoke and city follow from `seed`.
  void draw(Pen &pen, zilloscope::fx::Fb &fb, uint32_t t, uint32_t seed);

 private:
  void alert_(Pen &pen, zilloscope::fx::Fb &fb, uint32_t t) const;
  void leader_(Pen &pen, zilloscope::fx::Fb &fb, uint32_t t) const;
  void launch_(Pen &pen, uint32_t t, uint32_t seed) const;
  void city_(Pen &pen, uint32_t t, uint32_t seed);
  void buildings_(Pen &pen, float s, float lit, uint32_t t, uint32_t seed) const;
  void print_(Pen &pen, uint32_t t, uint32_t seed) const;

  bool archive_;
  zilloscope::Rgb heat_[256];  // fire and smoke, from cold to hot
  uint8_t hills_[Pen::kWidth];  // their height by column
  std::vector<uint8_t> angles_;  // cinema: of each pixel, seen from the beacon, 256 half a turn
  std::vector<int8_t> grain_;    // archive
  Cloud cloud_;
};

}  // namespace war_room
}  // namespace megazillo
