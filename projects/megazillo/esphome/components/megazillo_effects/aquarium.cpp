#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "aquarium.h"

#include <algorithm>
#include <cmath>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr int kFloor = 60;  // the sand's top row

struct Col {
  int r, g, b;
};
Col scaled(Col c, float k) { return {int(float(c.r) * k), int(float(c.g) * k), int(float(c.b) * k)}; }
Col mixed(Col a, Col b, float t) {
  return {fx::round_js(float(a.r) + float(b.r - a.r) * t), fx::round_js(float(a.g) + float(b.g - a.g) * t),
          fx::round_js(float(a.b) + float(b.b - a.b) * t)};
}

using fx::turn;  // the core's kit (fx.h), as the Zillominee's aquarium
using fx::units;
using fx::wrapf;

// Pixel writes on the canvas, clipped; alpha in 256ths.
struct Px {
  uint8_t *p;
  int w, h;
  uint8_t *at(int x, int y) const { return x < 0 || y < 0 || x >= w || y >= h ? nullptr : p + (y * w + x) * 3; }
  static uint8_t clip(int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }
  void set(int x, int y, Col c) {
    if (uint8_t *q = at(x, y))
      q[0] = clip(c.r), q[1] = clip(c.g), q[2] = clip(c.b);
  }
  void mix(int x, int y, Col c, float alpha) { mix256(x, y, c, int(alpha * 256 + 0.5f)); }
  void mix256(int x, int y, Col c, int a) {
    uint8_t *q = at(x, y);
    if (!q || a <= 0)
      return;
    const int r = clip(c.r), g = clip(c.g), b = clip(c.b);
    q[0] = uint8_t((q[0] * 256 + (r - q[0]) * a + 128) >> 8);
    q[1] = uint8_t((q[1] * 256 + (g - q[1]) * a + 128) >> 8);
    q[2] = uint8_t((q[2] * 256 + (b - q[2]) * a + 128) >> 8);
  }
  void add(int x, int y, Col c, float alpha) {
    uint8_t *q = at(x, y);
    if (!q || alpha <= 0)
      return;
    q[0] = clip(q[0] + int(float(c.r) * alpha + 0.5f));
    q[1] = clip(q[1] + int(float(c.g) * alpha + 0.5f));
    q[2] = clip(q[2] + int(float(c.b) * alpha + 0.5f));
  }
};

// Value noise, smoothed, on a lattice of cells `cw` x `ch` that repeats over w x h; 0..255.
void noise_tile(uint8_t *out, uint32_t seed, int w, int h, int cw, int ch) {
  const int gw = w / cw, gh = h / ch;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const int x0 = x / cw, y0 = y / ch;
      const float fx_ = float(x % cw) / float(cw), fy = float(y % ch) / float(ch);
      const float u = fx_ * fx_ * (3 - 2 * fx_), v = fy * fy * (3 - 2 * fy);
      const float a = unit(seed, uint32_t(x0 % gw), uint32_t(y0 % gh)),
                  b = unit(seed, uint32_t((x0 + 1) % gw), uint32_t(y0 % gh)),
                  c = unit(seed, uint32_t(x0 % gw), uint32_t((y0 + 1) % gh)),
                  d = unit(seed, uint32_t((x0 + 1) % gw), uint32_t((y0 + 1) % gh));
      out[y * w + x] = uint8_t(fx::round_js((a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v) * 255));
    }
}

// One pixel of water: its colour (above the far rocks or behind them), the caustics' light and the shaft's.
template<typename Screen>
inline __attribute__((always_inline)) void water_pixel(uint8_t *__restrict q, const Screen &s, const int32_t *row, int y,
                                                        int caustic, int ray_row, int shade, const uint16_t *shafts) {
  const bool far = y >= s.far_top;
  const int32_t *base = row + (far ? 3 : 0);
  const int light = (caustic * s.light) >> 16;
  const int shaft = shafts[(s.ray_phase + ray_row) & 255];
  const int ray = shaft ? (((shaft * s.shafts) >> 8) * shade) >> 16 : 0;
  if ((light | ray) == 0) {
    q[0] = uint8_t(base[0]), q[1] = uint8_t(base[1]), q[2] = uint8_t(base[2]);
    return;
  }
  int lr = (light >> 2) + ray, lg = ((light * 3) >> 2) + ((ray * 358) >> 8), lb = light + ((ray * 410) >> 8);
  if (far)  // the far rocks keep 0.3 of the light
    lr = (lr * 77) >> 8, lg = (lg * 77) >> 8, lb = (lb * 77) >> 8;
  const int r = base[0] + lr, g = base[1] + lg, b = base[2] + lb;
  q[0] = uint8_t(r > 255 ? 255 : r), q[1] = uint8_t(g > 255 ? 255 : g), q[2] = uint8_t(b > 255 ? 255 : b);
}

// ---- sprites ----

struct Key {
  char c;
  Col col;
};
template<size_t N>
void sprite(Px &px, const char *const (&rows)[N], std::initializer_list<Key> keys, int x, int y, bool left = false) {
  for (size_t ry = 0; ry < N; ry++) {
    const char *row = rows[ry];
    const int w = int(std::char_traits<char>::length(row));
    for (int rx = 0; rx < w; rx++)
      for (const Key &k : keys)
        if (row[rx] == k.c)
          px.set(left ? x + w - 1 - rx : x + rx, y + int(ry), k.col);
  }
}
const char *const kPink[] = {"p.....p....p", "p..p..p..p.p", ".p.p.p...p.p", ".p..pp..p.p.", "..p.p..p..p.",
                             "..pp...pp.p.", "...p..p.pp..", "...pp.p..p..", "....ppp.p...", ".....pppp...",
                             ".....ppp....", "......pp....", "......pp....", ".....pppp..."};
const char *const kStar[] = {"...s...", "..sss..", "sssssss", ".sssss.", "..sss..", ".ss.ss.", "ss...ss"};
const char *const kGreen[] = {"g...g..g..", "g..g..g..g", ".g.g.g..g.", ".gg..g.gg.", "..g.ggg...",
                              "..ggg.g...", "...ggg....", "....g.....", "....g.....", "...ggg...."};
const char *const kCrabA[] = {".e.....e.", "c.e...e.c", "cc.....cc", ".c.ccc.c.", "..ccccc..", "ccccccccc", ".c.c.c.c.",
                              "c.c...c.c"};
const char *const kCrabB[] = {".e.....e.", "c.e...e.c", "cc.....cc", ".c.ccc.c.", "..ccccc..", "ccccccccc", ".c.c.c.c.",
                              ".c.c...c."};

// ---- fish ----

enum class Kind : uint8_t { CLOWN, YELLOW, TANG, SILVER };

Col paint(Kind kind, int i, int dy, int half) {
  switch (kind) {
    case Kind::CLOWN: {
      if (std::abs(dy) == half && half > 1)
        return {200, 70, 0};
      const int s = i % 8;
      return s == 4 || s == 5 ? Col{255, 245, 235} : s == 3 || s == 6 ? Col{20, 20, 20} : Col{255, 110, 10};
    }
    case Kind::YELLOW:
      return dy < 0 ? Col{255, 240, 90} : Col{255, 210, 30};
    case Kind::TANG:
      return i < 3 ? Col{255, 215, 0} : dy == -1 && i > 4 && i < 11 ? Col{10, 10, 40} : dy < 0 ? Col{60, 110, 255} : Col{30, 80, 230};
    default:
      return dy < 0 ? Col{220, 230, 240} : Col{150, 165, 185};
  }
}

// A fish: a forked tail then a body of half height ht / 2, an eye; `wig` (-1..1) bends its tail.
void fish(Px &px, int x, int y, int len, int ht, Kind kind, bool left, float wig) {
  const int tl = std::max(2, fx::round_js(float(len) * 0.28f)), bl = len - tl;
  for (int i = 0; i < len; i++) {
    int half;
    if (i < tl) {
      half = fx::round_js((1 - float(i) / float(tl)) * float(ht) * 0.45f + 0.4f);
    } else {
      const float q = (float(i - tl) - float(bl) * 0.45f) / (float(bl) * 0.55f);
      half = fx::round_js(float(ht) / 2 * std::sqrt(std::max(0.0f, 1 - q * q)));
    }
    const int sx = left ? x + len - 1 - i : x + i;
    const int bend = i < tl + 2 ? fx::round_js(wig * float(tl + 2 - i) / float(tl + 2) * 1.6f) : 0;
    for (int dy = -half; dy <= half; dy++) {
      if (i < tl && std::abs(dy) < half - 1 && i > 0)
        continue;
      px.set(sx, y + dy + bend, paint(kind, i, dy, half));
    }
  }
  const int ex = left ? x + fx::round_js(float(bl) * 0.22f) : x + len - 1 - fx::round_js(float(bl) * 0.22f);
  px.set(ex, y - fx::round_js(float(ht) * 0.15f), {8, 8, 8});
}

// ---- bubbles: born on a timetable, so that each one is a function of the time ----

struct Rising {
  float x, y;
};
Rising rise(float x, float y, int r, uint64_t age_ms, int phase) {
  const float a = float(age_ms) / 1000.0f;
  const int sway = int(age_ms * 20372 / 100000) + phase;
  return {x + fx::isin(sway) * (1 + float(r) * 0.5f), y - (10 + float(r) * 5.5f) * a - 1.9f * a * a};
}
void bubble(Px &px, float fxp, float fyp, int r) {
  const int x = fx::round_js(fxp), y = fx::round_js(fyp);
  if (r == 0) {
    px.mix(x, y, {170, 235, 255}, 0.85f);
    return;
  }
  // The ring's points for R = 2, 3, 4 (R * R - R <= dx^2 + dy^2 <= R * R + R), listed once.
  struct Ring {
    int8_t n, p[48][2];
  };
  static const struct Rings {
    Ring r[5];
    Rings() : r{} {
      for (int R = 2; R <= 4; R++)
        for (int dy = -R; dy <= R; dy++)
          for (int dx = -R; dx <= R; dx++) {
            const int d2 = dx * dx + dy * dy;
            if (d2 <= R * R + R && d2 >= R * R - R) {
              r[R].p[r[R].n][0] = int8_t(dx), r[R].p[r[R].n][1] = int8_t(dy);
              r[R].n++;
            }
          }
    }
  } rings;
  const int R = r + 1;
  const Ring &ring = rings.r[R];
  for (int i = 0; i < ring.n; i++)
    px.mix256(x + ring.p[i][0], y + ring.p[i][1], {130, 210, 255}, 192);  // 0.75
  px.mix256(x - (R >> 1), y - (R >> 1), {255, 255, 255}, 230);          // 0.9
}

}  // namespace

AquariumEffect::AquariumEffect(const Params &params)
    : pace_(uint32_t(std::max(1L, std::lround(param_float(params, "speed", 1.0f) * 1000)))),
      depth_(param_bool(params, "depth", false)),
      inhabitants_(param_bool(params, "inhabitants", false)),
      life_(param_bool(params, "life", false)) {}

void AquariumEffect::start(Canvas &canvas, Rng &rng) {
  const int H = canvas.height();
  seed_ = rng.next();
  noise_tile(caustics_a_, seed_ ^ 1, kTile, kTileRows, 8, 8);
  noise_tile(caustics_b_, seed_ ^ 2, kTile, kTileRows, 16, 8);
  noise_tile(far_, seed_ ^ 3, kFar, 1, 32, 1);
  uint8_t sand[kWorld];
  noise_tile(sand, seed_ ^ 4, kWorld, 1, 8, 1);
  for (int wx = 0; wx < kWorld; wx++) {
    Column &c = columns_[wx];
    const float d = 0.5f - 0.5f * fx::icos(wx * 256 / kWorld), caustics = 1 - d * 0.75f;
    const Col top = mixed({10, 80, 150}, {6, 22, 60}, d), bottom = mixed({3, 25, 60}, {0, 4, 14}, d);
    const Col sl = mixed({150, 130, 70}, {60, 55, 40}, d), sd = mixed({90, 75, 35}, {30, 26, 18}, d);
    const Col cols[4] = {top, bottom, sl, sd};
    uint8_t *dst[4] = {c.top, c.bottom, c.sand_light, c.sand_dark};
    for (int k = 0; k < 4; k++)
      dst[k][0] = uint8_t(cols[k].r), dst[k][1] = uint8_t(cols[k].g), dst[k][2] = uint8_t(cols[k].b);
    c.caustics = uint16_t(fx::round_js(caustics * 256));
    c.light = uint16_t(fx::round_js(caustics * 160 * 65536 / 65025));
    c.ray = uint8_t(fx::round_js(20 * caustics));
    c.sand_top = uint8_t(kFloor - fx::round_js(float(sand[wx]) / 255 * 3));
    c.depth = uint8_t(fx::round_js(d * 255));
  }
  for (int y = 0; y < H && y < 64; y++) {
    const float depth = float(y) / float(H - 1);
    fade_[y] = uint16_t(fx::round_js((1 - depth * 0.85f) * 256));
    shade_[y] = uint16_t(fx::round_js((1 - depth) * 256));
    weight_[y] = uint32_t(y * 65536 / (H - 1));
  }
  for (int a = 0; a < 256; a++) {  // hard bands, or soft shafts with the depth option
    const float s = fx::isin(a);
    shaft_[a] = uint16_t(depth_ ? fx::round_js(std::max(0.0f, s - 0.55f) / 0.45f * 30 * 256) : s > 0.86f ? 256 : 0);
  }
  for (int k = 0; k < 56; k++)  // the wreck's holes
    for (int r = 0; r < 16; r++)
      if (unit(77, uint32_t(k >> 1), uint32_t(r)) < 0.08f)
        rot_[k][r >> 3] |= uint8_t(1 << (r & 7));
  for (int wx = 0; wx < kWorld; wx++)
    for (int r = 0; r < 7; r++) {  // the sand starts at row 57 at the highest
      const int y = 57 + r;
      sand_[wx][r] = uint8_t((int(hash32(7, uint32_t(wx), uint32_t(y)) >> 24) * 154 / 256 + (y == columns_[wx].sand_top ? 102 : 0)) / 2);
    }
}

// The water, row by row: the colour from the top to the bottom, the caustics (two tiles scrolling, their product over a
// threshold), the light shafts, the far rocks, the sand; then per column the surface's glints and the plankton of the
// abyss. What depends only on the column is computed first, once per frame.
void AquariumEffect::water_(Canvas &canvas, uint64_t now, int cam) {
  const int W = std::min(int(canvas.width()), 256), H = std::min(int(canvas.height()), 64);
  uint8_t *p = canvas.data();
  const int far_cam = int(now * 3 / 1000 % kFar);
  const int t1 = int(now * 4 / 1000 % kTile), t2 = int(now * 3 / 1000 % kTileRows), t3 = int(now * 2 / 1000 % kTileRows);
  const int ray_turn = turn(now, 8976), surface = turn(now, 2094), twinkle = turn(now, 3142), breath = turn(now, 5000);
  for (int sx = 0; sx < W; sx++) {
    Screen &s = screen_[sx];
    const int wx = (cam + sx) % kWorld;
    const Column &c = columns_[wx];
    s.wx = uint16_t(wx);
    if ((sx & 3) == 0) {
      int32_t *e = ends_[sx >> 2];
      static constexpr int kFarAdd[3] = {1434, 1075, 1792};  // 0.7 x (8, 6, 10) x 256
      static constexpr int kFarMul[3] = {166, 166, 184};      // 0.3 + 0.7 x (0.5, 0.5, 0.6), x 256
      for (int ch = 0; ch < 3; ch++) {
        e[ch] = c.top[ch], e[3 + ch] = c.bottom[ch];
        e[6 + ch] = (c.top[ch] * kFarMul[ch] + kFarAdd[ch]) >> 8;
        e[9 + ch] = (c.bottom[ch] * kFarMul[ch] + kFarAdd[ch]) >> 8;
      }
    }
    s.light = c.light;
    s.shafts = depth_ ? (c.caustics * (179 + 77 * fx::isin8(breath + (wx >> 2)) / 127)) >> 8 : c.ray << 8;
    s.ray_phase = uint8_t(((depth_ ? wx * 3 : wx * 5) - ray_turn) & 255);
    s.ca = uint8_t((wx - t1) & (kTile - 1));
    s.cb = uint8_t(wx & (kTile - 1));
    s.far_top = uint8_t(H - 1 - (13 + fx::round_js(float(far_[(sx + far_cam) % kFar]) / 255 * 18)));
    s.sand_top = c.sand_top;
  }
  for (int y = 0; y < H; y++) {
    uint8_t *__restrict q = p + size_t(y) * canvas.width() * 3;  // no reload of the tables after each store
    const uint8_t *ra = caustics_a_ + ((y + t2) & (kTileRows - 1)) * kTile;
    const uint8_t *rb = caustics_b_ + ((((y * 3) >> 1) - t3) & (kTileRows - 1)) * kTile;
    const uint32_t wy = weight_[y], wt = 65536 - wy;
    const int fade = fade_[y], shade = shade_[y], ray_row = depth_ ? y * 2 : (y * 7) >> 1;
    int caustic = 0;
    for (int b = 0; b < (W + 3) >> 2; b++) {
      const int32_t *e = ends_[b];
      int32_t *o = row_[b];
      for (int ch = 0; ch < 3; ch++) {
        o[ch] = int32_t((uint32_t(e[ch]) * wt + uint32_t(e[3 + ch]) * wy) >> 16);
        o[3 + ch] = int32_t((uint32_t(e[6 + ch]) * wt + uint32_t(e[9 + ch]) * wy) >> 16);
      }
    }
    auto caustic_of = [&](const Screen &s) {  // once per pair of columns (the tiles are smooth over 8 to 16 pixels)
      const int v = ra[s.ca] * rb[s.cb];
      return v > 19508 ? ((v - 19508) * fade) >> 8 : 0;
    };
    if (y < kFloor - 3 && (W & 3) == 0) {  // above the sand: by blocks of 4 columns, which share their water's colour
      for (int sx = 0; sx < W; sx += 4, q += 12) {
        const Screen *s = &screen_[sx];
        const int32_t *row = row_[sx >> 2];
        const int c0 = caustic_of(s[0]), c2 = caustic_of(s[2]);
        water_pixel(q, s[0], row, y, c0, ray_row, shade, shaft_);
        water_pixel(q + 3, s[1], row, y, c0, ray_row, shade, shaft_);
        water_pixel(q + 6, s[2], row, y, c2, ray_row, shade, shaft_);
        water_pixel(q + 9, s[3], row, y, c2, ray_row, shade, shaft_);
      }
      continue;
    }
    for (int sx = 0; sx < W; sx++, q += 3) {
      const Screen &s = screen_[sx];
      if (y >= s.sand_top) {  // the sand
        const Column &c = columns_[s.wx];
        const int k = sand_[s.wx][y - 57] * 2;
        for (int ch = 0; ch < 3; ch++)
          q[ch] = uint8_t(c.sand_dark[ch] + (c.sand_light[ch] - c.sand_dark[ch]) * k / 256);
        continue;
      }
      if ((sx & 1) == 0)
        caustic = caustic_of(s);
      water_pixel(q, s, row_[sx >> 2], y, caustic, ray_row, shade, shaft_);
    }
  }
  Px px{p, canvas.width(), canvas.height()};
  const uint32_t plankton = uint32_t(now / 700);
  for (int sx = 0; sx < W; sx++) {
    const int wx = screen_[sx].wx;
    const Column &c = columns_[wx];
    px.add(sx, 0, {20, 60, 80}, (0.6f + 0.4f * fx::isin(wx * 4864 / kWorld + surface)) * float(c.caustics) / 256);
    const float d = float(c.depth) / 255;
    if (c.depth > 0 && unit(seed_, uint32_t(wx), plankton + uint32_t(wx)) < 0.05f * d)
      px.add(sx, int(unit(seed_, uint32_t(wx), 7) * 56), {120, 200, 255},
             0.5f * d * (0.5f + 0.5f * fx::isin(twinkle + wx * 41)));
  }
}

void AquariumEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now = elapsed_ms * pace_ / 1000;
  const int W = canvas.width(), H = canvas.height();
  const int cam = int(now * 6 / 1000 % kWorld);
  water_(canvas, now, cam);
  Px px{canvas.data(), W, H};
  // Draws `draw(x)` at the screen columns of world column wx, once on each side of the loop, when it may show (nothing
  // reaches farther than 64 pixels from its place).
  auto visible = [&](float sx) { return sx > -64 && sx < float(W + 64); };
  auto at = [&](float wx, auto &&draw) {
    const float sx = wrapf(wx - float(cam), float(kWorld));
    if (visible(sx))
      draw(sx);
    if (visible(sx - kWorld))
      draw(sx - kWorld);
  };
  auto depth_at = [&](int wx) { return float(columns_[((wx % kWorld) + kWorld) % kWorld].depth) / 255; };
  auto wiggle = [&](int phase, uint32_t ms) { return depth_ ? fx::isin(turn(now, ms) + phase) : 0.0f; };

  // ---- rocks and kelp ----
  static constexpr int kRocks[][3] = {{106, 12, 8}, {171, 16, 11}, {194, 11, 7}, {362, 14, 9}, {396, 16, 12}, {495, 11, 7}};
  for (const auto &rock : kRocks) {
    const int wx = rock[0], rw = rock[1], rh = rock[2];
    const float shade = 1 - depth_at(wx) * 0.6f;
    at(float(wx), [&](float fx_) {
      const int x = fx::round_js(fx_);
      for (int k = 0; k < rw; k++) {
        const float q = (float(k) - float(rw) / 2 + 0.5f) / (float(rw) / 2);
        const int top = fx::round_js(float(kFloor + 1) - float(rh) * std::sqrt(std::max(0.0f, 1 - q * q)));
        for (int y = top; y <= kFloor + 1; y++) {
          const float t = (unit(9, uint32_t((wx + k) >> 1), uint32_t(y >> 1)) * 0.6f + (float(k) < float(rw) / 2 ? 0.4f : 0)) * shade;
          px.set(x + k, y, mixed({50, 45, 70}, {110, 95, 130}, t));
        }
      }
    });
  }
  struct Kelp {
    int x, height;
    Col col;
  };
  static const Kelp kKelp[] = {{136, 34, {30, 120, 60}}, {146, 41, {24, 100, 50}}, {158, 24, {30, 120, 60}},
                               {341, 36, {10, 50, 30}},  {351, 24, {8, 40, 24}},   {379, 31, {20, 80, 40}}};
  const int kelp_turn = turn(now, 6981);
  for (const Kelp &kelp : kKelp)
    at(float(kelp.x), [&](float x) {
      for (int j = 0; j < kelp.height; j++) {
        const int sx = fx::round_js(x + fx::isin(kelp_turn + units(float(kelp.x)) + j * 6) * float(j) * 0.08f);
        const Col c = j % 4 < 2 ? kelp.col : scaled(kelp.col, 0.8f);
        px.set(sx, kFloor - j, c);
        px.set(sx + 1, kFloor - j, scaled(c, 0.7f));
        if (j % 6 == 3) {
          px.set(sx - 1, kFloor - j, c);
          px.set(sx + 2, kFloor - j - 1, c);
        }
      }
    });

  // ---- inhabitants: the wreck, the anglerfish, the garden eels, sponges and urchins ----
  if (inhabitants_) {
    const float wreck_shade = 1 - depth_at(300) * 0.5f;
    auto shaded = [&](Col c) { return scaled(c, wreck_shade); };
    at(286, [&](float fx_) {  // a sunken ship, tilted, its bow to the right, half buried
      const int x = fx::round_js(fx_);
      for (int k = 0; k < 56; k++) {
        const int bow = k > 42 ? k - 42 : 0, top = kFloor - 13 + k * 4 / 56 - bow * 6 / 10;
        const int bottom = kFloor + 1 - (bow > 0 ? bow * bow / 14 : 0) - (k < 4 ? 4 - k : 0);
        for (int y = top; y <= bottom; y++) {
          const int r = y - top;
          const bool plank = r % 3 == 0, rot = r < 16 && (rot_[k][r >> 3] >> (r & 7)) & 1;
          px.set(x + k, y, shaded(y == top ? Col{95, 70, 45} : rot ? Col{20, 14, 12} : plank ? Col{44, 30, 22} : Col{62, 42, 30}));
        }
        if (k % 2 == 0 && k < 50)
          px.set(x + k, top - 2, shaded({80, 60, 40}));  // the rail
      }
      const float glow = 0.6f + 0.4f * fx::isin(turn(now, 1700)) * fx::isin(turn(now, 610));
      static constexpr int kPorts[3] = {12, 24, 36};
      for (const int k : kPorts) {
        const bool lit = k == 24;
        const int py = kFloor - 8 + k * 4 / 56;
        for (int dy = -1; dy <= 1; dy++)
          for (int dx = -1; dx <= 1; dx++)
            px.set(x + k + dx, py + dy,
                   std::abs(dx) + std::abs(dy) == 2 ? Col{110, 90, 55}
                   : lit ? Col{int(255 * glow), int(190 * glow), int(80 * glow)}
                         : Col{8, 16, 26});
        if (lit)
          for (int dy = -3; dy <= 3; dy++)
            for (int dx = -3; dx <= 3; dx++) {
              const int q = dx * dx + dy * dy;
              if (q > 2 && q <= 10)
                px.add(x + k + dx, py + dy, {60, 40, 10}, glow * 0.6f);
            }
      }
      for (int j = 0; j < 22; j++)  // the broken mast
        px.set(x + 27 + j / 5, kFloor - 12 - j, shaded({70, 50, 35}));
      const int rag = turn(now, 3000);
      for (int j = 0; j < 6; j++)  // a torn rag
        for (int k = 0; k < 4 - (j >> 1); k++)
          px.mix(x + 31 + k + fx::round_js(fx::isin(rag + j * 30) * 1.2f), kFloor - 30 + j, {150, 140, 110}, 0.6f);
    });
    at(262 + fx::isin(turn(now, 15000)) * 6, [&](float fx_) {  // an anglerfish and its lure
      const int x = fx::round_js(fx_), y = fx::round_js(36 + fx::isin(turn(now, 9000)) * 3);
      for (int dx = -6; dx <= 6; dx++)
        for (int dy = -5; dy <= 5; dy++)
          if (dx * dx * 25 + dy * dy * 36 <= 900)
            px.set(x + dx, y + dy, dy > 1 ? Col{85, 62, 80} : Col{60, 45, 66});
      for (int k = 0; k < 4; k++) {
        px.set(x - 7 - k, y - (k >> 1), {38, 28, 42});
        px.set(x - 7 - k, y + (k >> 1), {38, 28, 42});
      }
      for (int k = 0; k < 5; k++)  // teeth
        px.set(x + 2 + k, y + 2, k % 2 ? Col{230, 230, 220} : Col{20, 10, 15});
      px.set(x + 3, y - 2, {200, 220, 120});
      const float pulse = 0.6f + 0.4f * fx::isin(turn(now, 1300));
      for (int k = 0; k < 6; k++)
        px.set(x + 1 + fx::round_js(float(k) * 0.9f), y - 5 - fx::round_js(fx::isin(k * 25) * 4), {70, 55, 70});
      const int lx = x + 7, ly = y - 7;
      for (int dy = -3; dy <= 3; dy++)
        for (int dx = -3; dx <= 3; dx++) {
          const int q = dx * dx + dy * dy;
          if (q <= 10)
            px.add(lx + dx, ly + dy, {80, 255, 200}, pulse * (1 - float(q) / 11));
        }
      px.set(lx, ly, {int(200 * pulse), int(255 * pulse), int(230 * pulse)});
    });
    const int eel_turn = turn(now, 2500);
    for (int e = 0; e < 5; e++) {  // garden eels, ducking into the sand now and then
      const int out = fx::isin(turn(now, 7000 + e * 900) + e * 50) < -0.55f ? 2 : 9 + (e * 3) % 4;
      at(float(120 + e * 3 + e % 2), [&](float fx_) {
        const int x = fx::round_js(fx_);
        for (int j = 0; j < out; j++) {
          const int bx = x + fx::round_js(fx::isin(eel_turn + j * 18 + e * 40) * float(j) * 0.12f);
          const bool spot = (j + e) % 3 == 0;
          px.set(bx, kFloor - j, spot ? Col{90, 80, 70} : Col{235, 225, 205});
          px.set(bx + 1, kFloor - j, spot ? Col{70, 60, 50} : Col{180, 170, 150});
          if (j == out - 1 && out > 2) {
            px.set(bx + 2, kFloor - j, {200, 190, 170});
            px.set(bx + 1, kFloor - j, {20, 20, 20});
          }
        }
      });
    }
    struct Sponge {
      int x, height;
      Col col;
    };
    static const Sponge kSponges[] = {{408, 9, {170, 70, 200}}, {412, 14, {200, 90, 220}}, {417, 11, {255, 140, 60}},
                                      {422, 7, {170, 70, 200}}};
    for (const Sponge &s : kSponges)
      at(float(s.x), [&](float fx_) {
        const int x = fx::round_js(fx_);
        for (int j = 0; j < s.height; j++)
          for (int k = 0; k < 3; k++)
            px.set(x + k, kFloor - j, j == s.height - 1 && k == 1 ? Col{40, 15, 40} : k == 0 ? s.col : scaled(s.col, 0.75f));
      });
    static constexpr int kUrchins[3] = {100, 455, 470};
    for (const int ux : kUrchins)
      at(float(ux), [&](float fx_) {
        const int x = fx::round_js(fx_);
        for (int a = 0; a < 256; a += 21)
          for (int r = 2; r <= 5; r++)
            if (fx::isin(a) > -0.3f)
              px.set(x + fx::round_js(fx::icos(a) * float(r)), kFloor - 1 - fx::round_js(fx::isin(a) * float(r)), {50, 25, 70});
        for (int dx = -2; dx <= 2; dx++)
          for (int dy = -2; dy <= 0; dy++)
            px.set(x + dx, kFloor + dy, {30, 15, 45});
      });
  }

  // ---- the reef ----
  at(4, [&](float x) { sprite(px, kPink, {{'p', {255, 80, 140}}}, fx::round_js(x), kFloor - 13); });
  at(478, [&](float x) { sprite(px, kGreen, {{'g', {120, 230, 120}}}, fx::round_js(x), kFloor - 9); });
  at(437, [&](float fx_) {  // a fan coral
    const int x = fx::round_js(fx_);
    for (int a = -6; a <= 6; a++)
      for (int r = 2; r <= 11; r++) {
        const int angle = 64 + a * 7;
        px.set(x + fx::round_js(fx::icos(angle) * float(r)), kFloor - fx::round_js(fx::isin(angle) * float(r)),
               r % 3 == 0 ? Col{255, 220, 90} : Col{255, 180, 30});
      }
    px.set(x, kFloor, {200, 140, 30});
    px.set(x, kFloor - 1, {200, 140, 30});
  });
  at(48, [&](float fx_) {  // a brain coral
    const int x = fx::round_js(fx_);
    for (int dx = -9; dx <= 9; dx++)
      for (int dy = -8; dy <= 0; dy++)
        if (float(dx * dx) + float(dy * dy) * 1.4f <= 85)
          px.set(x + dx, kFloor + 1 + dy,
                 fx::isin(int(float(dx * 40 + dy * 30) + fx::isin(dy * 50) * 30)) > 0 ? Col{205, 155, 65} : Col{150, 100, 40});
  });
  at(30, [&](float x) { sprite(px, kStar, {{'s', {255, 120, 40}}}, fx::round_js(x), kFloor - 5); });
  at(461, [&](float fx_) {  // the air stone
    const int x = fx::round_js(fx_);
    for (int k = 0; k < 4; k++) {
      px.set(x + k, kFloor, {90, 92, 100});
      px.set(x + k, kFloor - 1, {70, 72, 80});
    }
  });
  const int anemone = turn(now, 3491);
  at(66, [&](float x) {
    for (int k = 0; k < 16; k++) {
      const int top = 7 + (k * 5) % 6;
      for (int j = 0; j <= top; j++)
        px.set(fx::round_js(x + float(k) + fx::isin(anemone + k * 23 + j * 10) * float(j) * 0.18f), kFloor - j,
               j >= top - 1 ? Col{230, 150, 255} : Col{140, 70, 180});
    }
  });

  // ---- the fish ----
  const int orbit = turn(now, 8976);  // the clownfish circles its anemone
  at(74 + fx::icos(orbit) * 15, [&](float x) {
    fish(px, fx::round_js(x - 6), fx::round_js(kFloor - 22 + fx::isin(2 * orbit) * 5), 13, 7, Kind::CLOWN, fx::isin(orbit) > 0, wiggle(0, 450));
  });
  if (life_)
    at(74 + fx::icos(orbit + 100) * 11, [&](float x) {
      fish(px, fx::round_js(x - 5), fx::round_js(kFloor - 17 + fx::isin(2 * orbit + 60) * 4), 10, 5, Kind::CLOWN, fx::isin(orbit + 100) > 0,
           wiggle(90, 450));
    });
  // The yellow school swims to and fro over the reef, 8 px/s between x -61 and 89.
  const uint32_t lap = uint32_t((now * 8 + 70000) % 300000);
  const bool school_left = lap >= 150000;
  const float school_x = -61 + float(school_left ? 300000 - lap : lap) / 1000;
  const int swim = turn(now, 2094);
  static constexpr int kSchool[4] = {0, 11, 5, 16};
  for (int k = 0; k < 4; k++)
    at(school_x + float(kSchool[k]), [&](float x) {
      fish(px, fx::round_js(x), fx::round_js(float(12 + k * 5) + fx::isin(swim + k * 41) * 1.5f), 9, 5, Kind::YELLOW, school_left,
           wiggle(k * 60, 350));
    });
  // The blue tang goes round the whole world, 16 px/s.
  at(float((400000 + now * 16) % (kWorld * 1000)) / 1000, [&](float x) {
    fish(px, fx::round_js(x), fx::round_js(10 + fx::isin(swim) * 1.5f), 15, 8, Kind::TANG, false, wiggle(30, 600));
  });
  if (life_) {
    // A shoal of silver fish, a sinuous ribbon going round the other way, 10 px/s.
    const float shoal = float(kWorld * 1000 - now * 10 % (kWorld * 1000)) / 1000;
    const int ribbon = turn(now, 3000);
    for (int k = 0; k < 14; k++) {
      const float wave = fx::isin(ribbon + k * 18);
      at(shoal + float(k * 6 + (k % 3) * 2), [&](float x) {
        fish(px, fx::round_js(x), fx::round_js(30 + wave * 5 + float((k % 3) * 3 - 3)), 6, 3, Kind::SILVER, true, wiggle(k * 40, 300));
      });
    }
    // A sea turtle gliding across the screen every 45 s.
    const uint32_t tl = uint32_t(now % 45000);
    if (tl < 40000) {
      const int x = fx::round_js(-30 + float(tl) * 6 / 1000), y = fx::round_js(22 + fx::isin(turn(now, 9000)) * 4);
      const float flap = fx::isin(turn(now, 1500));
      for (int dx = -10; dx <= 10; dx++)
        for (int dy = -5; dy <= 5; dy++)
          if (dx * dx + dy * dy * 4 <= 100)
            px.set(x + dx, y + dy,
                   (std::abs(dx) + std::abs(dy)) % 5 == 0 ? Col{70, 60, 30} : dy < 0 ? Col{120, 110, 50} : Col{95, 85, 40});
      for (int k = 0; k < 4; k++)
        px.set(x + 11 + (k >> 1), y - 1 + (k & 1), {130, 150, 90});
      px.set(x + 13, y - 1, {10, 10, 10});
      for (int k = 0; k < 6; k++) {
        px.set(x + 6 - k, y - 5 - fx::round_js(flap * float(k) * 0.6f), {110, 140, 80});
        px.set(x + 6 - k, y + 5 + fx::round_js(flap * float(k) * 0.6f), {110, 140, 80});
      }
    }
  }

  // ---- the abyss: jellyfish, chest, crab ----
  struct Jelly {
    int x, y;
    Col col;
    uint32_t beat_offset, bob_ms;
    int phase;
  };
  static const Jelly kJellies[] = {{232, 22, {255, 90, 200}, 0, 7692, 0}, {307, 30, {80, 220, 255}, 200, 11111, 90}};
  const int wander = turn(now, 20944), tentacles = turn(now, 3142);
  for (const Jelly &j : kJellies) {
    // Each beat (1.25 s) squeezes the bell quickly, then it opens slowly.
    const float beat = float((now * 8 / 10 + j.beat_offset) % 1000) / 1000;
    const float squeeze = beat < 0.25f ? beat / 0.25f : 1 - (beat - 0.25f) / 0.75f;
    const int y = fx::round_js(float(j.y) + fx::isin(turn(now, j.bob_ms) + j.phase) * 10);
    const float rx = 8 - squeeze * 2, ry = 5 + squeeze * 1.5f, irx = 1 / (rx * rx), iry = 1 / (ry * ry);
    at(float(j.x) + fx::isin(wander + j.phase) * 8, [&](float fx_) {
      const int x = fx::round_js(fx_);
      for (int k = -6; k <= 6; k += 3)
        for (int m = 1; m <= 13; m++)
          px.mix(fx::round_js(float(x) + float(k) * (1 - squeeze * 0.3f) + fx::isin(tentacles + m * 12 + k * 14) * float(m) * 0.12f),
                 y + m, j.col, 0.55f - float(m) * 0.035f);
      for (int dy = -7; dy <= 0; dy++)
        for (int dx = -9; dx <= 9; dx++) {
          const float e = float(dx * dx) * irx + float(dy * dy) * iry;
          if (e <= 1)
            px.mix(x + dx, y + dy, j.col, dy == 0 ? 0.55f : e > 0.6f ? 0.9f : 0.7f);
        }
      px.add(x - 2, y - fx::round_js(ry) + 2, {255, 255, 255}, 0.5f);
    });
  }
  // The chest opens for 2 s every 9 s (first at 2 s) and lets out a burst of bubbles.
  constexpr int kChest = 268;
  const bool open = (now + 7000) % 9000 < 2000;
  const int glint = int(now * 8 / 1000 % 3);
  at(float(kChest), [&](float fx_) {
    const int x = fx::round_js(fx_), lid = open ? 4 : 0;
    for (int k = 0; k < 16; k++) {
      for (int y = kFloor - 7; y <= kFloor + 1; y++)
        px.set(x + k, y, k == 0 || k == 15 || y == kFloor - 7 || y == kFloor - 2 ? Col{200, 150, 40} : Col{100, 55, 20});
      for (int r = 0; r < 3; r++)
        px.set(x + k, kFloor - 10 - r - lid, k == 7 || k == 8 ? Col{255, 220, 80} : r == 2 ? Col{150, 90, 30} : Col{120, 70, 25});
      if (open) {
        px.set(x + k, kFloor - 8, (k + glint) % 3 ? Col{255, 210, 60} : Col{255, 255, 190});
        if (k % 2)
          px.set(x + k, kFloor - 9, {255, 230, 120});
      }
    }
    px.set(x + 7, kFloor - 5, {255, 220, 80});
    px.set(x + 8, kFloor - 5, {255, 220, 80});
  });
  // The crab walks sideways between x 208 and 252 (8 px/s), resting 2 s at each end.
  constexpr uint32_t kWalk = 5500, kRest = 2000, kCrabCycle = 2 * (kWalk + kRest);
  const uint32_t cc = uint32_t((now + 1000) % kCrabCycle);
  const float crab_x = cc < kWalk                 ? 208 + float(cc) * 8 / 1000
                       : cc < kWalk + kRest       ? 252
                       : cc < 2 * kWalk + kRest   ? 252 - float(cc - kWalk - kRest) * 8 / 1000
                                                  : 208;
  const bool step = (now / 200) % 2 != 0;
  at(crab_x, [&](float x) {
    if (step)
      sprite(px, kCrabA, {{'c', {230, 50, 30}}, {'e', {20, 20, 20}}}, fx::round_js(x), kFloor - 7);
    else
      sprite(px, kCrabB, {{'c', {230, 50, 30}}, {'e', {20, 20, 20}}}, fx::round_js(x), kFloor - 7);
  });

  // ---- bubbles ----
  struct Source {
    uint32_t id;
    float x, spread, y;
    uint32_t period;
    int max_radius;
  };
  static const Source kSources[] = {{1, 462, 2, kFloor - 2, 120, 3},  // the air stone
                                    {2, 74, 8, kFloor - 12, 1100, 0},  // now and then from the anemone
                                    {3, 276, 4, kFloor - 8, 800, 0}};  // from the chest, even closed
  constexpr uint64_t kLife = 6000;
  for (const Source &s : kSources) {
    const float sx = wrapf(s.x - float(cam), float(kWorld));
    if (!visible(sx) && !visible(sx - kWorld))
      continue;
    const uint64_t last = now / s.period, first = now >= kLife ? (now - kLife) / s.period : 0;
    for (uint64_t n = first; n <= last; n++) {
      const float h = unit(s.id, uint32_t(n), 1);
      const int r = s.max_radius == 0 ? 0 : h < 0.12f ? 3 : h < 0.3f ? 2 : h < 0.5f ? 1 : 0;
      const Rising b = rise(s.x + unit(s.id, uint32_t(n), 2) * s.spread, s.y, r, now - n * s.period,
                            int(hash32(s.id, uint32_t(n), 3) & 255));
      if (b.y > -5)
        at(b.x, [&](float x) { bubble(px, x, b.y, r); });
    }
  }
  const float chest_sx = wrapf(float(kChest - cam), float(kWorld));
  if (now >= 2000 && (visible(chest_sx) || visible(chest_sx - kWorld))) {  // the burst of the chest: 18 bubbles each time it opens
    const uint64_t opened = (now - 2000) / 9000;
    for (uint64_t n = opened > 0 ? opened - 1 : 0; n <= opened; n++)
      for (int k = 0; k < 18; k++) {
        const uint32_t key = uint32_t(n * 32 + k);
        const float h = unit(4001, key, 0);
        const int r = h < 0.2f ? 3 : h < 0.4f ? 2 : h < 0.65f ? 1 : 0;
        const Rising b = rise(float(kChest + 2) + unit(4002, key, 0) * 12, float(kFloor - 10) - unit(4003, key, 0) * 4, r,
                              now - 2000 - n * 9000, int(hash32(4004, key, 0) & 255));
        if (b.y > -5)
          at(b.x, [&](float x) { bubble(px, x, b.y, r); });
      }
  }

  // ---- depth: the near plane, dark, passing in front at 10 px/s ----
  if (depth_) {
    const int near = int(now * 10 / 1000 % 640), sway = turn(now, 5200);
    struct Near {
      int x;
      bool kelp;
      int size;
    };
    static const Near kNear[] = {{40, true, 50}, {52, true, 36}, {230, false, 16}, {400, true, 44}, {418, false, 11}, {560, true, 30}};
    for (const Near &n : kNear) {
      const float sx0 = wrapf(float(n.x - near), 640);
      for (const float sx : {sx0, sx0 - 640}) {
        if (sx < -30 || sx > float(W + 30))
          continue;
        if (n.kelp) {
          for (int j = 0; j < n.size; j++) {
            const int x = fx::round_js(sx + fx::isin(sway + j * 5 + n.x) * float(j) * 0.12f);
            for (int k = 0; k < 3; k++)
              px.mix(x + k, H - 1 - j, {2, 12, 14}, 0.92f);
            if (j % 7 == 4) {
              px.mix(x - 1, H - 1 - j, {2, 12, 14}, 0.92f);
              px.mix(x + 3, H - 2 - j, {2, 12, 14}, 0.92f);
            }
          }
        } else {
          for (int dx = -n.size; dx <= n.size; dx++) {
            const float q = float(dx) / float(n.size);
            const int h = fx::round_js(float(n.size) * 0.7f * std::sqrt(1 - q * q));
            for (int j = 0; j <= h; j++)
              px.mix(fx::round_js(sx + float(dx)), H + 1 - j, {3, 8, 14}, 0.95f);
          }
        }
      }
    }
  }
}

void register_aquarium(Registry &registry) {
  registry.effects().add("aquarium", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new AquariumEffect(params));
  });
}

}  // namespace megazillo
