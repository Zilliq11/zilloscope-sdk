#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "trees.h"
#include "palette.h"
#include "pen.h"

#include <algorithm>
#include <cmath>
#include <cstring>


namespace megazillo {

using namespace zilloscope;

namespace {

// The star at the top of the tall tree: a letter per pixel, '.' transparent.
constexpr const char *const kStar[] = {
    "...Y...",
    "..YYY..",
    "YYYWYYY",
    ".YYWYY.",
    "..YYY..",
    ".YY.YY.",
    "Y.....Y",
};
constexpr Ink kStarInks[] = {{'Y', {255, 205, 50}}, {'W', {255, 255, 220}}};
DRAWING_CHECK(kStar, kStarInks);
constexpr Drawing kStarBody = drawing(kStar);
constexpr Inks kStarColors = make_inks(kStarInks);

struct TreesAssets {
  uint8_t halo[13 * 13];  // radial falloff of the star's glow
  TreesAssets() {
    for (int y = 0; y < 13; y++)
      for (int x = 0; x < 13; x++) {
        const float d = std::sqrt(float((x - 6) * (x - 6) + (y - 6) * (y - 6)));
        const float k = 1 - d / 6.5f;
        halo[y * 13 + x] = uint8_t(d < 6.5f ? fx::round_js(255 * k * k) : 0);
      }
  }
};

const TreesAssets &assets() {
  static const TreesAssets a;
  return a;
}

}  // namespace

int TreesEffect::tree_(Pen &bg, int cx, int h, int hw, int tiers, int trunk_h, float shade, Rng &rng) {
  const int top_y = 58 - trunk_h - h;
  const float tier_len = float(h) / float(tiers);
  auto width_at = [&](int ry) {
    const float t = std::floor(ry / tier_len), f = (ry - t * tier_len) / tier_len;
    return hw * (float(ry + 1) / float(h)) * (0.45f + 0.55f * f) + 0.3f;
  };
  bg.fill_rect(cx - 2, top_y + h, 4, trunk_h, int(70 * shade), int(40 * shade), int(22 * shade));
  for (int ry = 0; ry < h; ry++) {
    const float w = width_at(ry), t = std::floor(ry / tier_len), f = (ry - t * tier_len) / tier_len;
    const int y = top_y + ry, span = int(std::ceil(w));
    for (int dx = -span; dx <= span; dx++) {
      const int a = std::abs(dx);
      if (a > w)
        continue;
      const int n = fx::below(rng, 46);
      const float lit = dx < -w * 0.3f ? 1.2f : dx > w * 0.4f ? 0.72f : 1.0f, edge = a > w - 1.2f ? 0.7f : 1.0f,
                  k = lit * edge * shade;
      if (f > 0.78f && a > w - 2.6f)
        bg.set(cx + dx, y, int(190 * shade), int(205 * shade), int(228 * shade));
      else
        bg.set(cx + dx, y, int((8 + n * 0.2f) * k), int((52 + n) * k), int((22 + n * 0.3f) * k));
    }
  }
  // Swags: tinsel and bulbs.
  for (int t = 0; t < tiers; t++) {
    const int row0 = int(std::floor((t + 0.4f) * tier_len)), sag = tier_len > 10 ? 3 : 2;
    const float w0 = width_at(std::min(h - 1, row0 + 2));
    const int n_lights = std::max(2, fx::round_js(w0 / 3.5f));
    for (int j = 0; j < 45; j++) {  // the lab's u = -0.9; u <= 0.9; u += 0.04 (45 steps)
      const float u = -0.9f + 0.04f * j;
      const int ry = std::min(h - 1, row0 + fx::round_js((1 - u * u) * sag));
      const int x = cx + fx::round_js(u * (width_at(ry) - 1));
      if (tin_ < kTinsel) {
        tin_x_[tin_] = uint8_t(x);
        tin_y_[tin_] = uint8_t(top_y + ry);
        tin_++;
      }
      bg.set(x, top_y + ry, int(150 * shade), int(120 * shade), int(40 * shade));
    }
    for (int k = 0; k <= n_lights; k++) {
      const float u = -0.9f + 1.8f * k / n_lights;
      const int ry = std::min(h - 1, row0 + fx::round_js((1 - u * u) * sag) + 1);
      if (n_ >= kLights)
        break;
      lx_[n_] = uint8_t(cx + fx::round_js(u * (width_at(ry) - 1)));
      ly_[n_] = uint8_t(top_y + ry);
      lc_[n_] = uint8_t(fx::below(rng, 7));
      lp_[n_] = uint8_t(fx::below(rng, 256));
      n_++;
    }
  }
  return top_y;
}

TreesEffect::TreesEffect(const Params &params) : pace_(params) {}

void TreesEffect::start(Canvas &canvas, Rng &rng) {
  const int W = canvas.width(), H = canvas.height();
  assets();
  n_ = 0;
  tin_ = 0;
  bg_.assign(size_t(W) * H * 3, 0);
  Pen bg(bg_.data());
  const std::vector<uint8_t> sky = fx::gradient({{0, 2, 4, 16}, {0.65f, 10, 18, 44}, {1, 16, 24, 54}}, H);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
      std::memcpy(&bg_[(size_t(y) * W + x) * 3], &sky[y * 3], 3);
  for (int i = 0; i < 34; i++) {
    const int v = 60 + fx::below(rng, 120);
    const int x = fx::below(rng, W);
    const int y = fx::below(rng, 44);
    bg.set(x, y, v, v, int(v * 1.1f));
  }
  tree_(bg, 14, 24, 11, 3, 2, 0.7f, rng);
  tree_(bg, 178, 26, 12, 3, 2, 0.7f, rng);
  m_top1_ = tree_(bg, 50, 36, 17, 3, 3, 0.85f, rng);
  m_top2_ = tree_(bg, 144, 38, 18, 3, 3, 0.85f, rng);
  big_top_ = tree_(bg, 96, 48, 26, 4, 4, 1.0f, rng);
  // Snow ground.
  for (int x = 0; x < W; x++) {
    const int gy = fx::round_js(58 + fx::isin(x * 5) * 0.8f + fx::isin(x * 11 + 40) * 0.6f);
    for (int y = gy; y < H; y++) {
      const int k = (y - gy) * 5 + fx::below(rng, 8);
      bg.set(x, y, 205 - k, 215 - k, 236 - (k >> 1));
    }
  }
  // Presents {x, y, w, h, box colour, ribbon colour}.
  static const int kGifts[5][6] = {
      {74, 52, 9, 7, 0, 4}, {84, 54, 7, 5, 2, 1}, {101, 53, 8, 6, 1, 4}, {110, 55, 6, 4, 3, 0}, {64, 55, 6, 4, 4, 1}};
  for (const auto &gift : kGifts) {
    const int x = gift[0], y = gift[1], w = gift[2], h = gift[3];
    const uint8_t *a = kLegacy[gift[4]], *b = kLegacy[gift[5]];
    bg.fill_rect(x, y, w, h, int(a[0] * 0.8f), int(a[1] * 0.8f), int(a[2] * 0.8f));
    bg.fill_rect(x + (w >> 1), y, 1, h, b[0], b[1], b[2]);
    bg.fill_rect(x, y + (h >> 1), w, 1, b[0], b[1], b[2]);
    bg.set(x + (w >> 1) - 1, y - 1, b[0], b[1], b[2]);
    bg.set(x + (w >> 1) + 1, y - 1, b[0], b[1], b[2]);
  }
  for (int i = 0; i < kFlakes; i++) {
    fx_[i] = float(fx::below(rng, W));
    fy_[i] = float(fx::below(rng, H));
    fv_[i] = fx::rangef(rng, 4, 9);
  }
  seed_ = rng.next();
}

void TreesEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now_ms = pace_.at(elapsed_ms);  // the speed option
  Pen pen(canvas.data());
  const int W = pen.width(), H = pen.height();
  std::memcpy(pen.data(), bg_.data(), bg_.size());
  const uint32_t mode = (now_ms / 8000) % 3, chase = now_ms / 120, shift = now_ms / 400;
  const int tw = int(fx::tmul(now_ms, 12, 100));
  // Tinsel glints: three a frame, from the frame's number.
  const uint32_t frame_number = now_ms / kStepMs;
  for (int k = 0; k < 3; k++) {
    const int i = tin_ ? int(hash32(seed_, frame_number, k) % uint32_t(tin_)) : 0;
    pen.add(tin_x_[i], tin_y_[i], 120, 110, 70);
  }
  for (int i = 0; i < n_; i++) {
    float b;
    int ci = lc_[i];
    if (mode == 0) {
      const float s = fx::isin(lp_[i] + tw);
      b = 0.3f + 0.7f * (s > 0 ? s : 0);
    } else if (mode == 1) {
      b = ((uint32_t(i) + chase) & 3) == 0 ? 1.0f : 0.22f;
    } else {
      ci = int((uint32_t(ci) + shift) % 7);
      b = 0.75f + 0.25f * fx::isin(lp_[i] + (tw >> 2));
    }
    const uint8_t *c = kLegacy[ci];
    const int x = lx_[i], y = ly_[i];
    pen.set(x, y, int(c[0] * b), int(c[1] * b), int(c[2] * b));
    if (b > 0.6f) {
      const float g = (b - 0.6f) * 0.55f;
      const int r = int(c[0] * g), gg = int(c[1] * g), bb = int(c[2] * g);
      pen.add(x - 1, y, r, gg, bb);
      pen.add(x + 1, y, r, gg, bb);
      pen.add(x, y - 1, r, gg, bb);
      pen.add(x, y + 1, r, gg, bb);
    }
  }
  // Star with a pulsing halo on the big tree, small stars on the medium trees.
  const TreesAssets &as = assets();
  const float pulse = 0.55f + 0.45f * fx::isin(int(fx::tmul(now_ms, 9, 100)));
  const int cy = big_top_ - 1;
  for (int y = 0; y < 13; y++)
    for (int x = 0; x < 13; x++) {
      const int h = as.halo[y * 13 + x];
      if (!h)
        continue;
      const float k = h * pulse;
      pen.add(90 + x, cy - 6 + y, int(k * 0.45f), int(k * 0.36f), int(k * 0.1f));
    }
  pen.draw(kStarBody, 93, cy - 3, kStarColors);
  const int tops[2][2] = {{50, m_top1_ - 1}, {144, m_top2_ - 1}};
  for (const auto &top : tops) {
    const int sx = top[0], sy = top[1];
    pen.set(sx, sy, 255, 220, 90);
    const int v = int(90 * pulse), v8 = int(v * 0.8f);
    pen.add(sx - 1, sy, v, v8, 10);
    pen.add(sx + 1, sy, v, v8, 10);
    pen.add(sx, sy - 1, v, v8, 10);
  }
  // Flakes: from their place at the start, falling from the top again at another place each time.
  const int drift = int(fx::tmul(now_ms, 5, 100));
  for (int i = 0; i < kFlakes; i++) {
    const double fallen = fy_[i] + 1 + double(fv_[i]) * now_ms / 1000;
    const uint32_t fall = uint32_t(fallen / (H + 1));
    const float y = float(fallen - double(fall) * (H + 1)) - 1;
    const float x = fall == 0 ? fx_[i] : float(hash32(seed_, i, fall) % uint32_t(W));
    pen.max(x + fx::isin(i * 37 + drift) * 1.2f, y, 190, 200, 220);
  }
}

void register_trees(Registry &registry) {
  registry.effects().add<TreesEffect>("trees");
}

}  // namespace megazillo
