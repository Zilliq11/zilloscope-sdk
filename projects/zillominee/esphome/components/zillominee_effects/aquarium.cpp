#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "aquarium.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>

#include "../zilloscope_fx/fx.h"
#include "kit.h"

namespace zillominee {

using namespace zilloscope;
using namespace kit;

namespace {

constexpr int kWorld = 150;     // world width; the camera loops over it
constexpr int kFarPeriod = 75;  // the distant rocks repeat at half the world, as they scroll at half the speed

// A lattice offset growing with time, `per_ks` lattice cells per 1000 s, split into whole cells and a fraction so
// that the noise stays smooth however long the effect runs.
struct Drift {
  int whole;
  float part;
};
Drift drift(uint64_t now_ms, int per_ks) {
  const int64_t v = int64_t(now_ms) * per_ks;  // in millionths of a cell
  int64_t whole = v / 1000000;
  if (v % 1000000 < 0)
    whole--;
  return {int(whole), float(v - whole * 1000000) / 1000000.0f};
}

// Value noise, repeating every `period` cells along x; `y_cells` shifts the lattice along y.
float noise(float x, float y, int y_cells, int period) {
  const float x0 = fx::floor(x), y0 = fx::floor(y);
  const float fx = x - x0, fy = y - y0;
  const float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
  const int ix = wrapi(int(x0), period), ix1 = wrapi(int(x0) + 1, period), iy = int(y0) + y_cells;
  const float a = hashf(ix, iy), b = hashf(ix1, iy), c = hashf(ix, iy + 1), d = hashf(ix1, iy + 1);
  return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}

constexpr Color kOrange = rgb(255, 110, 10), kWhite = rgb(255, 245, 235), kEye = rgb(8, 8, 8);

// ---- bubbles: born on a timetable, so that each one is a function of time ----

// Radius 0: a dot; 1: a small ring; 2: a ring (squared distances 2, 4 and 5) with a highlight.
void bubble(Frame &f, float x, float y, int r) {
  if (r == 0) {
    f.mix(x, y, rgb(170, 235, 255), 0.85f);
  } else if (r == 1) {
    static constexpr int kRing[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto &o : kRing)
      f.mix(x + o[0], y + o[1], rgb(120, 200, 255), 0.7f);
    f.mix(x - 1, y - 1, rgb(230, 250, 255), 0.5f);
  } else {
    for (int dy = -2; dy <= 2; dy++)
      for (int dx = -2; dx <= 2; dx++) {
        const int d2 = dx * dx + dy * dy;
        if (d2 == 2 || d2 == 4 || d2 == 5)
          f.mix(x + dx, y + dy, rgb(130, 210, 255), 0.8f);
      }
    f.mix(x - 1, y - 1, rgb(255, 255, 255), 0.9f);
  }
}

// Where a bubble born at (x, y) is after `age_ms`: it rises faster and faster, bigger ones faster, and sways.
struct Rising {
  float x, y;
};
Rising rise(float x, float y, int r, uint32_t age_ms, int phase) {
  const float age = float(age_ms) / 1000.0f;
  const int sway = int(uint64_t(age_ms) * 20372 / 100000) + phase;  // 5 radians per second
  return {x + sine(sway) * (0.4f + r * 0.2f), y - (4 + r * 2.2f) * age - 0.75f * age * age};
}
constexpr uint32_t kBubbleLifeMs = 6000;  // longer than any climb to the surface

// A source of bubbles: one every `period_ms`, its place, size and phase drawn from a hash of its number.
struct Source {
  int id;
  float x, spread_x, y;
  uint32_t period_ms;
  int max_radius;  // 0: dots only; 2: 12 % rings, then 40 % small rings
};

int radius_of(float h, int max_radius) {
  if (max_radius == 0)
    return 0;
  return h < 0.12f ? 2 : h < 0.47f ? 1 : 0;
}

}  // namespace

AquariumEffect::AquariumEffect(const Params &params)
    : pace_(params) {}

void AquariumEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  // The whole scene runs at `speed` times the mock-up's pace.
  const uint64_t now_ms = pace_.at(elapsed_ms);  // 64 bits: `speed` times the time
  const int w = canvas.width(), h = canvas.height();
  light_.resize(size_t(w) * h * 3);
  Frame f(light_, w, h);

  constexpr uint32_t kCameraPxPerS = 2;
  const int cam = int(uint64_t(now_ms) * kCameraPxPerS / 1000 % kWorld);
  const int far_cam = int(uint64_t(now_ms) * kCameraPxPerS / 2000 % kFarPeriod);
  // Draws `draw(sx)` at the screen columns of world column `wx`, once on each side of the loop.
  auto at = [&](float wx, auto &&draw) {
    const float sx = wrapf(wx - float(cam), float(kWorld));
    draw(sx);
    draw(sx - kWorld);
  };
  // 0 on the reef (world x 0), 1 in the abyss (x 75).
  auto depth_at = [](int wx) { return 0.5f - 0.5f * cosine(wx * 256 / kWorld); };

  // ---- water, light, far rocks, sand, plankton: column by column ----
  const Drift ripple1 = drift(now_ms, -600), ripple2 = drift(now_ms, 300);
  const int ray_turn = turn(now_ms, 8976), surface_turn = turn(now_ms, 2094), twinkle_turn = turn(now_ms, 3142);
  const int plankton_shift = int(uint64_t(now_ms) * 7 / 10000);
  for (int sx = 0; sx < w; sx++) {
    const int wx = (cam + sx) % kWorld;
    const float d = depth_at(wx), caustics = 1 - d * 0.75f;
    const Color top = mix(rgb(10, 80, 150), rgb(6, 22, 60), d), bottom = mix(rgb(3, 25, 60), rgb(0, 4, 14), d);
    const int far = 5 + fx::round_js(noise(float((sx + far_cam) % kFarPeriod) * 0.08f, 1, 0, 6) * 7);
    for (int y = 0; y < h; y++) {
      const float depth = float(y) / float(h - 1);
      const Color base = mix(top, bottom, depth);
      const float c = noise(wx * 0.32f, y * 0.32f + ripple1.part, ripple1.whole, 48) *
                      noise(wx * 0.2f, y * 0.5f + ripple2.part, ripple2.whole, 30);
      const float light = std::max(0.0f, c - 0.3f) * 160 * caustics * (1 - depth * 0.85f);
      const float ray = sine(wx * 2560 / kWorld + y * 9 - ray_turn) > 0.86f ? 20 * caustics * (1 - depth) : 0;
      Color col{base.r + light * 0.25f + ray, base.g + light * 0.75f + ray * 1.4f, base.b + light + ray * 1.6f};
      if (y >= h - 1 - far && y < h - 1)
        col = mix(col, Color{base.r * 0.5f + 8, base.g * 0.5f + 6, base.b * 0.6f + 10}, 0.7f);
      f.put(sx, y, col);
    }
    f.add(float(sx), 0, rgb(20, 60, 80), (0.6f + 0.4f * sine(wx * 4864 / kWorld + surface_turn)) * caustics);
    const Color sand_light = mix(rgb(150, 130, 70), rgb(60, 55, 40), d), sand_dark = mix(rgb(90, 75, 35), rgb(30, 26, 18), d);
    f.set(float(sx), 24, mix(sand_dark, sand_light, noise(wx * 0.7f, 3, 0, 105)));
    if (noise(wx * 0.36f, 9, 0, 54) > 0.58f)
      f.set(float(sx), 23, mix(sand_dark, sand_light, 0.4f));
    if (hashf(wx, plankton_shift + wx) < 0.07f * d)
      f.add(float(sx), fx::floor(hashf(wx, 7) * 22), rgb(120, 200, 255),
            0.5f * d * (0.5f + 0.5f * sine(twinkle_turn + wx * 41)));
  }

  // ---- the scenery ----
  static constexpr int kRocks[][2] = {{31, 4}, {50, 6}, {57, 4}, {106, 5}, {116, 6}, {145, 4}};
  for (const auto &rock : kRocks) {
    const int wx = rock[0], rw = rock[1];
    const float shade = 1 - depth_at(wx) * 0.6f;
    at(float(wx), [&](float x) {
      for (int k = 0; k < rw; k++)
        for (int y = 21; y < 24; y++)
          if (std::abs(k - rw / 2.0f) - (y - 21) * 0.6f < rw / 2.0f + 0.5f - (y == 21 ? 1 : 0))
            f.set(x + k, float(y), mix(rgb(50, 45, 70), rgb(110, 95, 130), hashf(wx + k, y) * shade));
    });
  }
  struct Kelp {
    int x, height;
    Color color;
  };
  static const Kelp kKelp[] = {{40, 13, rgb(30, 120, 60)}, {44, 16, rgb(24, 100, 50)}, {47, 9, rgb(30, 120, 60)},
                               {100, 14, rgb(10, 50, 30)}, {103, 9, rgb(8, 40, 24)},   {111, 12, rgb(20, 80, 40)}};
  const int kelp_turn = turn(now_ms, 6981);
  for (const Kelp &kelp : kKelp)
    at(float(kelp.x), [&](float x) {
      for (int j = 0; j < kelp.height; j++)
        f.set(x + sine(kelp_turn + units(float(kelp.x)) + j * 16) * j * 0.13f, float(23 - j),
              j % 2 ? kelp.color : mix(kelp.color, rgb(0, 0, 0), 0.2f));
    });
  at(3, [&](float x) {
    sprite(f, {"p..p..", "p.pp.p", ".pp.pp", "..ppp.", "..pp..", "..pp.."}, {{'p', rgb(255, 80, 140)}}, x, 15);
  });
  at(140, [&](float x) { sprite(f, {"g.g..", "g.g.g", ".ggg.", "..g..", "..g.."}, {{'g', rgb(120, 230, 120)}}, x, 17); });
  at(128, [&](float x) {
    sprite(f, {".y.y.y.", "y.yyy.y", ".yyyyy.", "..yyy..", "...y..."}, {{'y', rgb(255, 190, 40)}}, x, 16);
  });
  at(14, [&](float x) {  // brain coral
    for (int dx = -3; dx <= 3; dx++)
      for (int dy = -3; dy <= 0; dy++)
        if (dx * dx + dy * dy <= 10)
          f.set(x + dx, float(21 + dy), (dx + dy) % 2 ? rgb(200, 150, 60) : rgb(160, 110, 40));
  });
  at(9, [&](float x) { sprite(f, {".s.", "sss", "s.s"}, {{'s', rgb(255, 120, 40)}}, x, 22); });
  at(135, [&](float x) {  // air stone
    f.set(x, 23, rgb(90, 92, 100));
    f.set(x + 1, 23, rgb(70, 72, 80));
  });
  const int anemone_turn = turn(now_ms, 3491);
  at(21, [&](float x) {
    for (int k = 0; k < 7; k++) {
      const int top = 3 + k % 3;
      for (int j = 0; j <= top; j++)
        f.set(x + k + sine(anemone_turn + k * 37 + j * 20) * j * 0.3f, float(22 - j),
              j == top ? rgb(220, 140, 255) : rgb(140, 70, 180));
    }
  });

  // ---- the fish ----
  const int orbit = turn(now_ms, 8976);  // the clownfish circles its anemone
  at(24 + cosine(orbit) * 6, [&](float x) {
    sprite(f, {"o..oWo.", "oooWooe", "o..oWo."}, {{'o', kOrange}, {'W', kWhite}, {'e', kEye}}, x - 3,
           14 + sine(2 * orbit) * 2, sine(orbit) > 0);
  });
  // The yellow school swims to and fro over the reef, 3 px/s between x -18 and 26.
  const uint32_t lap = uint32_t((uint64_t(now_ms) * 3 + 28000) % 88000);
  const bool school_left = lap >= 44000;
  const float school_x = -18 + float(school_left ? 88000 - lap : lap) / 1000.0f;
  const int swim_turn = turn(now_ms, 2094);
  for (int k = 0; k < 3; k++)
    at(school_x + k * 4 - (k == 1 ? 2 : 0), [&](float x) {
      sprite(f, {".yy.", "yyye", ".yy."}, {{'y', rgb(255, 230, 40)}, {'e', kEye}}, x,
             6 + k * 2 + sine(swim_turn + k * 41) * 0.6f, school_left);
    });
  // The blue fish goes round the whole world, 6 px/s.
  at(float((120000 + uint64_t(now_ms) * 6) % 150000) / 1000.0f, [&](float x) {
    sprite(f, {"y.bbbb.", "yybbbbe", "y.bbbb."}, {{'y', rgb(255, 215, 0)}, {'b', rgb(30, 80, 255)}, {'e', kEye}}, x,
           4 + float(fx::round_js(sine(swim_turn) * 0.6f)));
  });

  // ---- the abyss: jellyfish, chest, crab ----
  struct Jelly {
    float x, y;
    Color color;
    uint32_t beat_offset_ms, bob_ms;
    int phase;
  };
  static const Jelly kJellies[] = {{68, 9, rgb(255, 90, 200), 0, 7692, 0}, {90, 12, rgb(80, 220, 255), 200, 11111, 90}};
  const int wander_turn = turn(now_ms, 20944), tentacle_turn = turn(now_ms, 3142);
  for (const Jelly &j : kJellies) {
    // Each beat (1.25 s) squeezes the bell quickly, then it opens slowly.
    const float beat = float((uint64_t(now_ms) * 8 / 10 + j.beat_offset_ms) % 1000) / 1000.0f;
    const float squeeze = beat < 0.25f ? beat / 0.25f : 1 - (beat - 0.25f) / 0.75f;
    const float y = j.y + sine(turn(now_ms, j.bob_ms) + j.phase) * 4;
    const float rx = 3 - squeeze * 0.8f, ry = 2 + squeeze * 0.6f;
    at(j.x + sine(wander_turn + j.phase) * 3, [&](float x) {
      for (int dy = -3; dy <= 0; dy++)
        for (int dx = -4; dx <= 4; dx++)
          if ((dx / rx) * (dx / rx) + (dy / ry) * (dy / ry) <= 1)
            f.mix(x + dx, y + dy, j.color, dy == 0 ? 0.6f : 0.85f);
      for (int k = -2; k <= 2; k += 2)
        for (int m = 1; m <= 5; m++)
          f.mix(x + k + sine(tentacle_turn + m * 29 + k * 41) * m * 0.2f, y + m, j.color, 0.55f - m * 0.08f);
    });
  }
  // The chest opens for 2 s every 9 s (first at 2 s) and lets out a burst of bubbles.
  constexpr uint32_t kChestCycleMs = 9000, kChestOpenMs = 2000, kChestFirstMs = 2000;
  const bool chest_open = (now_ms + kChestCycleMs - kChestFirstMs) % kChestCycleMs < kChestOpenMs;
  const int glint = int(uint64_t(now_ms) * 8 / 1000);
  at(80, [&](float x) {
    const int lid = chest_open ? 2 : 0;
    for (int k = 0; k <= 6; k++) {
      for (int y = 21; y <= 23; y++)
        f.set(x + k, float(y), k == 0 || k == 6 || y == 21 ? rgb(200, 150, 40) : rgb(100, 55, 20));
      f.set(x + k, float(20 - lid), k == 3 ? rgb(255, 220, 80) : rgb(120, 70, 25));
      if (chest_open)
        f.set(x + k, 20, (k + glint) % 3 ? rgb(255, 210, 60) : rgb(255, 255, 190));
    }
  });
  // The crab walks sideways between x 61 and 74 (3 px/s), resting 2 s at each end.
  constexpr uint32_t kWalkMs = 4333, kRestMs = 2000, kCrabCycleMs = 2 * (kWalkMs + kRestMs);
  const uint32_t c = (now_ms + 1000) % kCrabCycleMs;
  const float crab_x = c < kWalkMs                       ? 61 + float(c) * 3 / 1000
                       : c < kWalkMs + kRestMs           ? 74
                       : c < 2 * kWalkMs + kRestMs       ? 74 - float(c - kWalkMs - kRestMs) * 3 / 1000
                                                         : 61;
  at(crab_x, [&](float x) {
    sprite(f, {"c...c", "cc.cc", ".ccc.", "c.c.c"}, {{'c', rgb(230, 50, 30)}}, x, 20);
  });

  // ---- bubbles ----
  static const Source kSources[] = {
      {1, 135.5f, 1, 20, 120, 2},  // the air stone
      {2, 24, 3, 18, 1100, 0},     // now and then from the anemone
      {3, 83, 2, 19, 800, 0},      // from the chest, even closed
  };
  for (const Source &src : kSources) {
    const uint64_t last = now_ms / src.period_ms;
    const uint64_t first = now_ms >= kBubbleLifeMs ? (now_ms - kBubbleLifeMs) / src.period_ms : 0;
    for (uint64_t n = first; n <= last; n++) {
      const uint64_t born = n * src.period_ms;
      const int r = radius_of(hashf(src.id * 7919 + 1, int(n)), src.max_radius);
      const Rising b = rise(src.x + hashf(src.id * 7919 + 2, int(n)) * src.spread_x, src.y, r, uint32_t(now_ms - born),
                            int(hash(src.id * 7919 + 3, int(n)) & 255));
      if (b.y > -3)
        at(b.x, [&](float x) { bubble(f, x, b.y, r); });
    }
  }
  // The burst of the chest: 14 bubbles each time it opens.
  if (now_ms >= kChestFirstMs) {
    const uint64_t opened = (now_ms - kChestFirstMs) / kChestCycleMs;
    for (uint64_t n = opened > 0 ? opened - 1 : 0; n <= opened; n++) {
      const uint64_t born = kChestFirstMs + n * kChestCycleMs;
      for (int k = 0; k < 14; k++) {
        const int key = int(n) * 16 + k;
        const float hr = hashf(4001, key);
        const int r = hr < 0.3f ? 2 : hr < 0.6f ? 1 : 0;
        const Rising b = rise(81 + hashf(4002, key) * 4, 19 - hashf(4003, key) * 2, r, uint32_t(now_ms - born),
                              int(hash(4004, key) & 255));
        if (b.y > -3)
          at(b.x, [&](float x) { bubble(f, x, b.y, r); });
      }
    }
  }

  f.out(canvas);
}

void register_aquarium(zilloscope::Registry &registry) {
  registry.effects().add("aquarium", [](const zilloscope::Params &params, zilloscope::Registry &) {
    return std::unique_ptr<zilloscope::Effect>(new AquariumEffect(params));
  });
}

}  // namespace zillominee
