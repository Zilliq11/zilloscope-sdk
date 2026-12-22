// Effects of the Zillominee (projects/zillominee/esphome/components/zillominee_effects/):
// - fire against the original (display_effect.h, DisplayFireEffect), copied below as it was: the same frames at every
//   step of the first minutes, through the two-hour swing and after days;
// - matrix's origin style against the original (DisplayMatrixEffect), copied below: the same frames for hours;
// - aquarium, sapin, snow, aliens, aurora, warp, sunset and the styles of matrix, plasma, bricks and life are stateless: a
//   frame drawn alone, at any time, is the one drawn after all the frames before it.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "../projects/zillominee/esphome/components/zillominee_effects/aliens.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/aquarium.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/aurora.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/bricks.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/fire.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/kit.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/life.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/matrix.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/plasma.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/sapin.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/snow.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/sunset.h"
#include "../projects/zillominee/esphome/components/zillominee_effects/warp.h"

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what.c_str());
  }
}

// The original (fire effect algorithm by Liemmerle, as the original firmware credits it), line for line, with its timer
// as a parameter (it read millis()) and two int overflows written out: the hash's, which wraps on the ESP32 and is
// kept; and periodic_time * 1000, which overflowed past 2 147 483 ms (36 min) and turned the intended two-hour swing
// into jumps: computed without overflow, as fire.cpp does.
class OriginalFire {
 public:
  int max_flame_height = 1000;
  int max_heat_spots = 1000;
  int min_x_attenuation = 500;
  int min_flame_height = 300;
  int min_heat_spots = 300;
  int max_x_attenuation = 500;
  int init_flame_height = 1;
  int init_heat_spots = 1000;
  int init_x_attenuation = 5000;
  int starting_speed = 1000;
  int periodicity = 7200000;

  int apow(int a, int b) { return 1000 + (a - 1000) * b / 1000; }
  int int_lerp(int a, int b, int c) {
    if (c <= 0)
      return a;
    if (c >= 1000)
      return b;
    return (a * (1000 - c) + b * c) / 1000;
  }
  unsigned int rnd(int x, int y) {
    int X = x ^ 64228;
    int Y = y ^ 61356;
    return ((int32_t(int64_t(X) * 71521 + int64_t(Y) * 13547) ^ 35135) % 1000 + 1000) % 1000;
  }
  int noise(int X, int Y, int T, int flame_height, int heat_spots, int x_attenuation) {
    int x = X;
    int n = 0;
    int attenuation = (height_ - Y) * 1000 / height_ * 1000 / flame_height +
                      (x_attenuation == 0 ? 0
                                          : std::max(0, apow(1000 - (X + 1) * (width_ - X) * 4000 /
                                                                        ((width_ + 2) * (width_ + 2)),
                                                             1000000 / x_attenuation)));
    int sum_coeff = 0;
    for (int i = 8; i > 0; i >>= 1) {
      int y = Y + T * 8 / i;
      int rnd_00 = rnd(x / i, y / i);
      int rnd_01 = rnd(x / i, y / i + 1);
      int rnd_10 = rnd(x / i + 1, y / i);
      int rnd_11 = rnd(x / i + 1, y / i + 1);
      int coeff = i;
      int dx = x % i;
      int dy = y % i;
      n += ((rnd_00 * (i - dx) + rnd_10 * dx) * (i - dy) + (rnd_01 * (i - dx) + rnd_11 * dx) * dy) * coeff / (i * i);
      sum_coeff += coeff;
    }
    return std::max(0, apow(n / sum_coeff, 1000000 / heat_spots * 1000 / (attenuation + 1000)) - attenuation);
  }
  uint32_t heat_color(int heat) {
    int r = std::min(255, (int)(heat * 255 / 333));
    int g = std::min(255, std::max(0, (int)((heat - 333) * 255 / 333)));
    int b = std::min(255, std::max(0, (int)((heat - 667) * 255 / 333)));
    return (r << 16) | (g << 8) | b;
  }
  void apply(zilloscope::Canvas &it, uint32_t timer) {
    int begin_time = timer > uint32_t(starting_speed) ? 1000 : (int)(timer * 1000 / starting_speed);
    int periodic_time = (int)(timer % periodicity);
    periodic_time = int(int64_t(periodic_time) * 1000 / periodicity);
    if (periodic_time > 500)
      periodic_time = 1000 - periodic_time;
    int flame_height = int_lerp(int_lerp(init_flame_height, max_flame_height, begin_time), min_flame_height, periodic_time);
    int heat_spots = int_lerp(int_lerp(init_heat_spots, max_heat_spots, begin_time), min_heat_spots, periodic_time);
    int x_attenuation = int_lerp(int_lerp(init_x_attenuation, min_x_attenuation, begin_time), max_x_attenuation, periodic_time);
    for (int x = 0; x < width_; x++) {
      for (int y = 0; y < height_; y++) {
        uint32_t heat = heat_color(noise(x, y, (int)(timer * speed_ / 1000), flame_height, heat_spots, x_attenuation));
        it.set(x, y, zilloscope::Rgb::hex(heat));
      }
    }
  }

 private:
  uint32_t speed_{10};
  uint16_t width_{35};
  uint16_t height_{25};
};

// The original matrix effect (display_effect.h, DisplayMatrixEffect), its noise() and colours line for line; its
// background, speed and line sizes are its defaults. Its hash's products wrap, as on the ESP32: written with unsigned
// products here, where a signed overflow would be undefined.
class OriginalMatrix {
 public:
  int rnd(int x, int y, int z) {
    int X = x ^ 1273419445;
    int Y = y ^ 897982756;
    int Z = z ^ 165135135;
    int tmp = int((unsigned(X) * 315132157u + unsigned(Y) * 1325782542u + unsigned(Z) * 315132189u) ^ 351356521u);
    if (tmp < 0)
      tmp = int(0u - unsigned(tmp));
    return tmp ^ (tmp >> 8) ^ int(unsigned(tmp) << 8);
  }

  int apow(int a, int b) { return 1000 + (a - 1000) * b / 1000; }

  int noise(int X, int Y, int T) {
    int n = background_;
    Y *= -1;
    for (int i = smallest_line_; i <= biggest_line_; i += line_iterator_) {
      if (i == 0)
        i = 1;
      int ny = 0;
      bool bkg = true;
      int y = Y + T * i / 1000;
      int x = X;
      int yi = y - (y % i);
      for (int y0 = yi; y0 <= yi + i * 2; y0 += i) {
        int yp = (rnd(x, y0, 0) % i) + y0;
        int random = rnd(x, y0, 1) & (64 | 2048 | 4096);
        if (random == 0 && yp >= y && yp - y < i) {
          ny = yp;
          bkg = false;
          break;
        }
      }
      if (!bkg)
        n = color_line(y, ny, i);
    }
    return n;
  }

  uint32_t color_line(int y, int ny, int size) {
    int dist = ny - y;
    int r = std::max(0, std::min(255, 200 * apow(2716, (dist - size) * 1000 / size) / 1000));
    int g = std::max(0, std::min(255, 255 * apow(2716, (dist - size) * 500 / size) / 1000));
    int b = std::max(0, std::min(255, 200 * apow(2716, (dist - size) * 1000 / size) / 1000));
    return (r << 16) + (g << 8) + b;
  }

  uint32_t background_{0x011902};
  uint8_t smallest_line_{8};
  uint8_t biggest_line_{32};
  uint8_t line_iterator_{8};
};

}  // namespace

int main() {
  zilloscope::Canvas ours(35, 25), theirs(35, 25);
  zillominee::FireEffect fire({});
  OriginalFire original;
  zilloscope::Rng rng;
  int compared = 0, different = 0;
  auto compare = [&](uint64_t now_ms) {
    fire.render(ours, now_ms, 33, rng);
    original.apply(theirs, now_ms);
    compared++;
    if (!std::equal(ours.data(), ours.data() + 35 * 25 * 3, theirs.data()))
      different++;
  };
  for (uint32_t step = 0; step < 30 * 120; step++)  // two minutes, start-up ramp included, at 30 frames/s
    compare(step * 1000 / 30);
  for (uint32_t base : {1800000u, 3600000u, 5400000u, 7199000u, 7200000u, 86400000u, 259200000u})
    for (uint32_t step = 0; step < 60; step++)  // through the two-hour swing, after a day and three days
      compare(base + step * 33);
  // At its fastest, after 35 days: its noise's offset passed 2^31 (a signed overflow until it was unsigned)
  {
    zillominee::FireEffect fast({{"speed", "100"}});
    int lit = 0;
    for (uint32_t step = 0; step < 30; step++)
      fast.render(ours, 3000000000u + step * 33, 33, rng);
    for (int i = 0; i < 35 * 25 * 3; i++)
      lit += ours.data()[i] > 0;
    check(lit > 35 * 3, "fire at speed 100: still burning after 35 days (" + std::to_string(lit) + " lit channels)");
  }
  check(compared > 3900 && different == 0,
        "fire: the same frames as the original (" + std::to_string(different) + " / " + std::to_string(compared) +
            " different)");
  std::printf("zillominee fire: %d frames compared\n", compared);

  // The kit's float frame: a coordinate that is not finite draws nothing, where int() of it differs between the
  // ESP32, the PC and WebAssembly (its mirrors); rounded as round_js, -0.5 is the first pixel and width - 0.5 outside.
  {
    std::vector<float> light(35 * 25 * 3, 0.0f);
    zillominee::kit::Frame frame(light, 35, 25);
    const auto white = zillominee::kit::rgb(255, 255, 255);
    const float bad[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                         -std::numeric_limits<float>::infinity()};
    for (float v : bad) {
      frame.set(v, 3, white);
      frame.set(3, v, white);
      frame.add(v, v, white, 1);
    }
    frame.set(34.5f, 0, white);
    frame.set(0, -0.51f, white);
    check(std::all_of(light.begin(), light.end(), [](float v) { return v == 0; }),
          "kit frame: nothing drawn for NaN, infinities and the edges");
    frame.set(-0.5f, -0.5f, white);
    frame.set(34.49f, 24.49f, white);
    check(light[0] == 255 && light[(24 * 35 + 34) * 3] == 255, "kit frame: the first and last pixels, rounded");
  }

  // Stateless effects: one instance runs every step for three minutes (more than the aquarium's 75 s loop and three
  // laps of the sleigh); at chosen steps, a fresh instance draws that frame alone. Then single frames after hours,
  // against a fresh instance again.
  auto stateless = [&](const char *name, auto make, int min_lit = 35 * 25) {
    auto running = make(), alone = make();
    zilloscope::Canvas a(35, 25), b(35, 25);
    int frames = 0, different = 0, lit = 0;
    for (uint32_t step = 0; step < 30 * 180; step++) {
      const uint64_t now_ms = step * 1000 / 30;
      running.render(a, now_ms, 33, rng);
      if (step % 97 == 0) {
        auto fresh = make();
        fresh.render(b, now_ms, 33, rng);
        frames++;
        if (!std::equal(a.data(), a.data() + 35 * 25 * 3, b.data()))
          different++;
      }
    }
    for (uint64_t now_ms : {3600000u, 36000000u, 360000000u, 2592000000u}) {  // up to 30 days
      running.render(a, now_ms, 33, rng);
      alone.render(b, now_ms, 33, rng);
      frames++;
      if (!std::equal(a.data(), a.data() + 35 * 25 * 3, b.data()))
        different++;
      if (now_ms == 360000000u)  // the frame after 100 hours (others light more or fewer LEDs, as they come)
        for (int i = 0; i < 35 * 25 * 3; i++)
          lit += a.data()[i] > 0;
    }
    check(different == 0, std::string(name) + ": a frame drawn alone is the same (" + std::to_string(different) +
                              " / " + std::to_string(frames) + " different)");
    check(lit > min_lit, std::string(name) + ": still drawing after 100 hours (" + std::to_string(lit) +
                             " lit channels)");
    std::printf("zillominee %s: %d frames compared\n", name, frames);
  };
  stateless("aquarium", [] { return zillominee::AquariumEffect({}); });
  stateless("sapin", [] { return zillominee::SapinEffect({}); });
  stateless("snow", [] { return zillominee::SnowEffect({}); });
  stateless("aliens", [] { return zillominee::AliensEffect({}); });
  // Sped up: their time times `speed` passes 2^32 ms within the 30 days (in 64 bits since; the shooting star's hash
  // was a signed overflow)
  stateless("aliens speed 4", [] { return zillominee::AliensEffect({{"speed", "4"}}); });
  stateless("aquarium speed 1.5", [] { return zillominee::AquariumEffect({{"speed", "1.5"}}); });
  stateless("aurora", [] { return zillominee::AuroraEffect({}); });
  stateless("matrix rain", [] { return zillominee::MatrixEffect({}); });
  stateless("matrix glyphs", [] { return zillominee::MatrixEffect({{"style", "glyphs"}}); }, 35 * 3);
  stateless("matrix origin", [] { return zillominee::MatrixEffect({{"style", "origin"}}); });
  stateless("plasma megazillo", [] { return zillominee::PlasmaEffect({}); });
  stateless("plasma rainbow", [] { return zillominee::PlasmaEffect({{"style", "rainbow"}}); });
  stateless("plasma lava", [] { return zillominee::PlasmaEffect({{"style", "lava"}}); });
  stateless("plasma neon", [] { return zillominee::PlasmaEffect({{"style", "neon"}}); }, 35 * 3);
  stateless("warp", [] { return zillominee::WarpEffect({}); }, 35);
  stateless("warp tunnel colors", [] {
    return zillominee::WarpEffect({{"hud", "false"}, {"tunnel", "true"}, {"colors", "true"}});
  }, 35);
  stateless("sunset", [] { return zillominee::SunsetEffect({}); });
  stateless("sunset cycle city sea", [] {
    return zillominee::SunsetEffect({{"cycle", "true"}, {"background", "city"}, {"foreground", "sea"}});
  });

  stateless("life", [] { return zillominee::LifeEffect({}); }, 35);
  stateless("life mandala", [] { return zillominee::LifeEffect({{"style", "mandala"}}); }, 35);
  stateless("life machines", [] { return zillominee::LifeEffect({{"style", "machines"}}); }, 35);
  stateless("life speed 4", [] { return zillominee::LifeEffect({{"speed", "4"}}); }, 35);
  stateless("bricks", [] { return zillominee::BricksEffect({}); }, 35);
  stateless("bricks duel", [] { return zillominee::BricksEffect({{"style", "duel"}}); }, 35);
  stateless("bricks pictures", [] { return zillominee::BricksEffect({{"style", "pictures"}}); }, 35);
  stateless("bricks pictures speed 4", [] {
    return zillominee::BricksEffect({{"style", "pictures"}, {"speed", "4"}});
  }, 35);

  // matrix's origin style: the original's colour for every LED, its timer being millis() * 15 / 10.
  {
    zillominee::MatrixEffect matrix({{"style", "origin"}});
    OriginalMatrix original;
    zilloscope::Canvas ours(35, 25);
    int compared = 0, different = 0;
    auto compare = [&](uint64_t now_ms) {
      matrix.render(ours, now_ms, 33, rng);
      for (int y = 0; y < 25; y++)
        for (int x = 0; x < 35; x++) {
          const uint32_t c = original.noise(x, y, int(now_ms * 15 / 10));
          const uint8_t *p = ours.data() + (y * 35 + x) * 3;
          if (p[0] != (c >> 16 & 255) || p[1] != (c >> 8 & 255) || p[2] != (c & 255))
            different++;
        }
      compared++;
    };
    for (uint32_t step = 0; step < 30 * 60; step++)
      compare(step * 1000 / 30);
    for (uint32_t base : {3600000u, 36000000u})  // after an hour and ten hours (its int product held until ~12 h)
      for (uint32_t step = 0; step < 60; step++)
        compare(base + step * 33);
    check(different == 0, "matrix origin: the same LEDs as the original (" + std::to_string(different) +
                              " different, " + std::to_string(compared) + " frames)");
    std::printf("zillominee matrix origin: %d frames compared\n", compared);
  }
  std::printf("zillominee effects: %d failure(s)\n", failures);
  return failures ? 1 : 0;
}
