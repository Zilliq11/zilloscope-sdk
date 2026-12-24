#pragma once
// A frame of the getaway (getaway.h): a step of its chase (getaway_chase.h), drawn in the order in which things hide
// one another. The ground, who walks and what drives on it; the city that stands over them (getaway_scenery.h); the
// hour and the lamps; then what is above the roofs, and what is written.
#include <cstdint>
#include <memory>

#include "getaway_chase.h"
#include "getaway_garage.h"
#include "getaway_scenery.h"
#include "getaway_view.h"
#include "pen.h"

namespace megazillo {
namespace getaway {

class Picture {
 public:
  // hud: the stars, the money, the pager.
  explicit Picture(bool hud);
  // The last step that the chase has played. dark: from 0 (day) to 1 (night).
  void draw(uint8_t *pixels, const Chase &chase, float dark);

  size_t bytes() const;

 private:
  void draw_marks_();
  void draw_signals_();
  void draw_people_();
  void draw_person_(float x, float y, float zoom, Rgb coat, Rgb skin, int legs, bool down);
  void draw_block_();
  void draw_traffic_();
  void draw_police_();
  void draw_hero_(bool above);
  void draw_driver_();
  void draw_hits_();
  void light_street_();
  void draw_copter_();
  void draw_arrow_();
  void draw_hud_();
  void draw_pager_();
  void draw_titles_();

  // On the ground: a place, an angle; air: how high it is.
  void drive_(VehicleKind kind, int paint, float x, float y, float angle, int light = 256, float air = 0);
  void light_beams_(float x, float y, float angle);
  void light_beacon_(float x, float y, float angle, int number);
  void add_light_(const Light::Lamp &lamp, float x, float y) { light_->add(lamp, eye_.across(x), eye_.along(y)); }
  // The pixel that has this place of the ground.
  uint8_t *pixel_(float x, float y);
  void blend_disc_(float x, float y, float radius, Rgb c, float part);
  void write_(const char *text, int x, int y, Rgb c, int scale = 1);
  void write_middle_(const char *text, int y, Rgb c, int scale = 1);

  bool hud_;
  std::unique_ptr<Scenery> scenery_;
  std::unique_ptr<Light> light_;
  std::unique_ptr<Garage> garage_;
  Mask shining_;

  // The frame that is drawn
  Pen pen_{nullptr};
  const Chase *chase_{nullptr};
  const Plan *plan_{nullptr};
  int at_{0};
  float dark_{0};
  Eye eye_;
  bool beams_on_{false};
  Light::Lamp beams_[4], tail_, beacons_[2];
};

}  // namespace getaway
}  // namespace megazillo
