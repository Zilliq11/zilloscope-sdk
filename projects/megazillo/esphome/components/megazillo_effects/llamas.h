#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "llamas_model.h"
#include "llamas_scenery.h"
#include "pen.h"

namespace megazillo {

// Llamas in a field under the Andes: five of them graze, look around and walk a few steps, and a baby follows its mother
// (three laps around her each time she turns round). Every 32 s, one more comes:
// - it gallops across the front, and may fall: nose to the ground, rump in the air, it slides in its own smoke, gets up,
//   shakes itself and goes (the herd watches it all);
// - or it comes right up to the glass, in profile, chews, turns its head to us, lays its ears back and spits a jet of
//   water that sweeps the glass and runs down it, until a wiper passes; or it blows a bubble of gum instead.
// Coats drawn at random: eight plain ones, and four rare ones (llamas_model.h).
// A frame depends on the seed and on the time alone: nothing is kept from one to the next.
// Options: style (pixel, wool or weaving: the same scene, three ways of drawing it), speed.
class LlamasEffect : public zilloscope::Effect {
 public:
  static constexpr uint32_t kSlot = 32000;  // ms: a visitor in each
  enum class Visit : uint8_t { RUN, FALL, SPIT, BUBBLE };
  struct Event {
    Visit visit;
    uint32_t slot;
    int32_t start;  // ms into the slot
    int32_t t;      // ms since the visitor came, negative before
    const llamas::Coat *coat;
    bool right;     // it goes to the right
  };
  static Event event_of(uint32_t seed, uint64_t now);
  static int32_t length_of(Visit visit);  // ms, from its coming to its last pixel

  // What a llama of the herd does at a time. The test reads it too.
  struct Grazer {
    float x, y, s, heading;
    float graze, stride, gait, run;
    float at;            // ms into its cycle
    bool was, is;        // it looked left before this cycle, it does now
  };
  static constexpr int kHerd = 6, kMother = 3, kBaby = 5;
  static constexpr float kLaps = 3, kLapWide = 19, kLapHigh = 5.5f, kLapsMs = 5800;
  static Grazer grazer_at(uint32_t seed, int who, uint64_t now);

  explicit LlamasEffect(const zilloscope::Params &params);
  const char *type() const override { return "llamas"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;
  uint32_t seed() const { return seed_; }

 private:
  struct Watch {     // what the herd looks at
    float amount;    // 0 to 1
    bool us;         // us, or the place that follows
    float x, y;
  };
  static Watch watch_(const Event &event);
  // The shapes of a llama of the herd, of the head, of the water on the glass, as they are at a time.
  void shape_(int who, uint64_t now);
  void shape_head_(const Event &event);
  void shape_water_(const Event &event);
  struct Face {  // where the head is, where its mouth is
    float x, y, heading, kick, mouth_x, mouth_y;
  };
  static Face face_(uint32_t seed, const Event &event);
  void run_(Pen &pen, const Event &event);
  void close_up_(Pen &pen, const Event &event, const Event &wet);
  void jet_(Pen &pen, const Event &event, float mouth_x, float mouth_y, float u) const;
  void glass_(Pen &pen, float wipe) const;

  zilloscope::fx::Pace pace_;
  llamas::Style style_;
  uint32_t seed_{0};
  const llamas::Coat *coats_[kHerd]{};
  llamas::Scenery scenery_;
  llamas::Painter painter_;
  llamas::Model model_;
  // What costs the most is the shape of a llama. Everything moves at each step, but the shapes of the herd (but for the
  // baby's) and the water are worked out at the odd steps only, that of the head at the even ones: never all together.
  // Each is kept with the time it was made for; a frame drawn alone makes them again, the same.
  llamas::Sprite herd_[kHerd], head_, runner_;
  // The pixels of all the sprites, in one block: it goes to the PSRAM. A llama of the herd takes 10.5 KB, and blocks of
  // less than 16 KB stay in the internal memory, which the Wi-Fi and the panels' driver need.
  std::vector<uint8_t> pixels_;
  static constexpr uint64_t kNever = ~uint64_t(0);
  uint64_t herd_at_{kNever}, head_at_{kNever};
  // What each llama of the herd was last drawn from. One that grazes keeps the same for seconds: its sprite, which
  // depends on nothing else, serves again.
  struct Drawn {
    llamas::Pose pose;
    float s, heading;  // s: its scale, 0 when nothing is drawn yet
  };
  Drawn drawn_[kHerd]{};
  float fall_off_[256];           // 256 / (d^2 + 0.3)^2, by the square d^2 of a distance: the water around a drop
  int wet_from_{0}, wet_to_{-1};  // the columns where there is water
  std::vector<uint16_t> water_;  // on the glass, a pixel wider than the display on each side: 256 and more is wet
};

// Adds the "llamas" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_llamas(zilloscope::Registry &registry);

}  // namespace megazillo
