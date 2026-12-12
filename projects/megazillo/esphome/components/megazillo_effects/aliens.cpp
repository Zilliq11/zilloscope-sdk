#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "aliens.h"
#include "palette.h"

#include <algorithm>
#include <cmath>
#include <cstring>


namespace megazillo {

using namespace zilloscope;

namespace {

constexpr int kPlants[5][2] = {{8, 7}, {58, 10}, {100, 6}, {140, 9}, {186, 8}};  // {x, height}

struct AlienSprites {
  fx::Sprite blorb, blorb_blink, krik_a, krik_b, zib_a, zib_b, saucer;
  std::vector<uint8_t> blorb_gold;
  AlienSprites() {
    const std::initializer_list<fx::Key> blorb_colors = {{'h', 150, 255, 150}, {'g', 60, 200, 80}, {'d', 20, 110, 40},
                                                         {'w', 255, 255, 255}, {'k', 10, 20, 10},  {'m', 10, 60, 20}};
    blorb = fx::make_sprite({"....hhhh....", "..hhggggdd..", ".hggwwwwggd.", ".hgwwwwwwgd.", "hggwwkkwwggd",
                             "hggwwkkwwggd", "hgggwwwwgggd", ".gggggggggd.", ".gggmmmmggd.", "..dd....dd.."},
                            blorb_colors);
    blorb_blink = fx::make_sprite({"....hhhh....", "..hhggggdd..", ".hggggggggd.", ".hggggggggd.", "hggkkkkkkggd",
                                   "hgggggggggdd", "hgggggggggdd", ".gggggggggd.", ".gggmmmmggd.", "..dd....dd.."},
                                  blorb_colors);
    blorb_gold = fx::make_palette(blorb, {{'h', 255, 240, 150}, {'g', 235, 185, 30}, {'d', 150, 90, 10}, {'m', 90, 50, 0}});
    const std::initializer_list<fx::Key> krik_colors = {
        {'w', 255, 255, 255}, {'k', 0, 0, 0}, {'o', 230, 110, 30}, {'O', 255, 170, 70}};
    krik_a = fx::make_sprite({"..wk..wwk...wk.", "...o...o....o..", "...o...o....o..", "..ooooooooooo..",
                              ".oOOOOOOOOOOOo.", "ooOOOOOOOOOOOoo", "ooooooooooooooo", ".o..o.....o..o.",
                              "o..o.......o..o"},
                             krik_colors);
    krik_b = fx::make_sprite({"..wk..wwk...wk.", "...o...o....o..", "...o...o....o..", "..ooooooooooo..",
                              ".oOOOOOOOOOOOo.", "ooOOOOOOOOOOOoo", "ooooooooooooooo", "..o..o...o..o..",
                              "..o..o...o..o.."},
                             krik_colors);
    const std::initializer_list<fx::Key> zib_colors = {{'p', 130, 50, 200}, {'P', 190, 120, 255}, {'w', 255, 255, 255},
                                                       {'k', 0, 0, 0},      {'m', 70, 20, 110},   {'t', 255, 97, 178}};
    zib_a = fx::make_sprite({"...ppppp...", ".pPPPPPPPp.", "pPPwkPwkPPp", "pPPPPPPPPPp", "pPPPmmmPPPp", ".ppppppppp.",
                             ".t.t.t.t.t.", "t.t.t.t.t.t", ".t.t.t.t.t.", "t...t.t...t"},
                            zib_colors);
    zib_b = fx::make_sprite({"...ppppp...", ".pPPPPPPPp.", "pPPwkPwkPPp", "pPPPPPPPPPp", "pPPPmmmPPPp", ".ppppppppp.",
                             ".t.t.t.t.t.", ".t.t.t.t.t.", "t.t.t.t.t.t", ".t...t...t."},
                            zib_colors);
    // Lights '1'..'7' are palette entries 6..12, recoloured every frame.
    saucer = fx::make_sprite({".........cccccc.........", ".......ccCCCCCCcc.......", "......cCCCaCCaCCCc......",
                              "...ssssssssssssssssss...", ".sSSSSSSSSSSSSSSSSSSSSs.", "sSS1SS2SS3SS4SS5SS6SS7Ss",
                              ".ssssssssssssssssssssss.", ".....dddddddddddddd....."},
                             {{'c', 120, 220, 255},
                              {'C', 50, 120, 190},
                              {'a', 120, 255, 120},
                              {'s', 150, 150, 165},
                              {'S', 205, 205, 220},
                              {'d', 70, 70, 85},
                              {'1', 0, 0, 0},
                              {'2', 0, 0, 0},
                              {'3', 0, 0, 0},
                              {'4', 0, 0, 0},
                              {'5', 0, 0, 0},
                              {'6', 0, 0, 0},
                              {'7', 0, 0, 0}});
  }
};

const AlienSprites &sprites() {
  static const AlienSprites s;
  return s;
}

// x moved into [low, high): a creature leaving one side comes back from the other.
float wrap(double x, int low, int high) {
  const double span = high - low;
  double r = std::fmod(x - low, span);
  if (r < 0)
    r += span;
  return float(r + low);
}

}  // namespace

AliensEffect::AliensEffect(const Params &params) : pace_(params) {}

void AliensEffect::start(Canvas &canvas, Rng &rng) {
  const int W = canvas.width(), H = canvas.height();
  const AlienSprites &sp = sprites();
  saucer_pal_ = sp.saucer.palette;
  bg_.assign(size_t(W) * H * 3, 0);
  gy_.assign(W, 0);
  fx::Fb bg(bg_.data(), W, H);
  const std::vector<uint8_t> sky =
      fx::gradient({{0, 6, 2, 22}, {0.6f, 26, 10, 50}, {0.85f, 48, 18, 66}, {1, 60, 24, 70}}, 56);
  for (int y = 0; y < H; y++) {
    const int r = y < 56 ? y : 55;
    for (int x = 0; x < W; x++)
      std::memcpy(&bg_[(size_t(y) * W + x) * 3], &sky[r * 3], 3);
  }
  for (int i = 0; i < kStars; i++) {
    stars_[i * 3] = uint8_t(fx::below(rng, W));
    stars_[i * 3 + 1] = uint8_t(fx::below(rng, 46));
    stars_[i * 3 + 2] = uint8_t(fx::below(rng, 256));
  }
  // Ringed planet: back half of the ring, body with bands, front half of the ring.
  const int pcx = 34, pcy = 15, pr = 10;
  auto ring = [&](bool front) {
    for (int a = 0; a < 256; a++) {
      const float s = fx::isin(a);
      if ((s >= 0) != front)
        continue;
      for (int rr = 17; rr <= 18; rr++)
        bg.set(pcx + fx::icos(a) * rr + 0.5f, pcy + s * 3.2f + 0.5f, front ? 210 : 120, front ? 180 : 100,
               front ? 130 : 80);
    }
  };
  ring(false);
  static const uint8_t kBands[3][3] = {{200, 120, 90}, {230, 160, 110}, {170, 90, 80}};
  for (int dy = -pr; dy <= pr; dy++)
    for (int dx = -pr; dx <= pr; dx++) {
      if (dx * dx + dy * dy > pr * pr + pr)
        continue;
      const uint8_t *c = kBands[((dy + 12) >> 2) % 3];
      const float shade = dx < 3 ? 1.0f : 0.6f;
      bg.set(pcx + dx, pcy + dy, int(c[0] * shade), int(c[1] * shade), int(c[2] * shade));
    }
  ring(true);
  bg.fill_circle(152, 9, 3, 97, 211, 227, fx::Blend::SET);
  bg.set(153, 10, 50, 140, 160);
  bg.set(151, 8, 160, 240, 250);
  // Ground.
  for (int x = 0; x < W; x++) {
    gy_[x] = uint8_t(fx::round_js(53 + 1.5f * fx::isin(x * 4) + fx::isin(x * 9 + 50)));
    for (int y = gy_[x]; y < H; y++) {
      const int k = (y - gy_[x]) * 4 + fx::below(rng, 10);
      bg.set(x, y, std::max(0, 76 - k), std::max(0, 48 - k), std::max(0, 96 - k));
    }
    bg.set(x, gy_[x], 130, 90, 150);
  }
  static const int kCraters[4][3] = {{20, 59, 6}, {70, 61, 4}, {120, 58, 7}, {172, 60, 5}};
  for (const auto &crater : kCraters) {
    const int cx = crater[0], cy = crater[1], rx = crater[2];
    for (int dx = -rx; dx <= rx; dx++) {
      bg.set(cx + dx, cy, 30, 16, 44);
      if (std::abs(dx) < rx - 1)
        bg.set(cx + dx, cy + 1, 40, 22, 56);
    }
    for (int dx = -rx + 1; dx < rx; dx++)
      bg.set(cx + dx, cy - 1, 110, 80, 130);
  }
  for (const auto &plant : kPlants)
    for (int j = 1; j < plant[1]; j++)
      bg.set(plant[0] + ((j >> 2) & 1), gy_[plant[0]] - j, 40, 110, 90);
  for (int i = 0; i < 3; i++) {
    bx_[i] = float(20 + i * 62 + fx::below(rng, 20));
    bd_[i] = int8_t(fx::below(rng, 2) ? 1 : -1);
    bph_[i] = uint32_t(fx::below(rng, 1000));
    bs_[i] = fx::rangef(rng, 14, 20);
  }
  for (int i = 0; i < 2; i++) {
    zx_[i] = float(60 + i * 70);
    zy_[i] = float(14 + i * 10);
    zp_[i] = uint8_t(fx::below(rng, 256));
    zd_[i] = int8_t(i ? -1 : 1);
  }
  seed_ = rng.next();
}

// Krik 0 keeps to the left of the screen, Krik 1 to the right: at most 70 px from one spot to the next (6 s).
float AliensEffect::krik_spot_(int i, uint32_t cycle) const {
  return float(10 + i * 90 + int(hash32(seed_, 10 + i, cycle) % 71));
}

void AliensEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now_ms = pace_.at(elapsed_ms);  // the speed option
  fx::Fb fb(canvas);
  const int W = fb.width(), H = fb.height();
  const AlienSprites &sp = sprites();
  const uint8_t *gy = gy_.data();
  std::memcpy(fb.data(), bg_.data(), bg_.size());
  const int twinkle = int(fx::tmul(now_ms, 7, 100));
  for (int i = 0; i < kStars; i++) {
    const float v = 100 + 90 * fx::isin(stars_[i * 3 + 2] + twinkle);
    fb.max(stars_[i * 3], stars_[i * 3 + 1], int(v), int(v), int(v * 0.9f));
  }
  const int glow = int(fx::tmul(now_ms, 1, 10));
  for (int p = 0; p < 5; p++) {
    const int x = kPlants[p][0], h = kPlants[p][1];
    const float v = 0.5f + 0.5f * fx::isin(p * 50 + glow);
    const int y = gy[x] - h;
    fb.set(x + 1, y, int(97 * v + 40), int(211 * v + 40), int(227 * v + 28));
    const int r = int(40 * v), g = int(90 * v), b = int(100 * v);
    fb.add(x, y, r, g, b);
    fb.add(x + 2, y, r, g, b);
    fb.add(x + 1, y - 1, r, g, b);
  }
  // Zibs.
  const int bob = int(fx::tmul(now_ms, 8, 100));
  for (int i = 0; i < 2; i++) {
    const float x = wrap(double(zx_[i]) + zd_[i] * 6.0 * now_ms / 1000, -12, W + 12);
    const float y = zy_[i] + fx::isin(zp_[i] + bob) * 4;
    fb.blit(((now_ms / 300 + i) & 1) ? sp.zib_a : sp.zib_b, x, y);
  }
  // Kriks: in each cycle, a pause, then a walk (12 px/s) to the next spot, then a pause until the cycle's end.
  for (int i = 0; i < 2; i++) {
    const uint32_t cycle = now_ms / kKrikCycle, at = now_ms % kKrikCycle;
    auto facing = [&](uint32_t c) {
      const float d = krik_spot_(i, c + 1) - krik_spot_(i, c);
      return d > 0 ? 1 : d < 0 ? -1 : (i ? -1 : 1);
    };
    const float from = krik_spot_(i, cycle), to = krik_spot_(i, cycle + 1);
    const uint32_t walk = uint32_t(std::fabs(to - from) * 1000 / 12);
    const uint32_t pause = 1000 + hash32(seed_, 20 + i, cycle) % (kKrikCycle - 2000 - walk + 1);
    const bool walking = at >= pause && at < pause + walk;
    const float x = at < pause ? from : walking ? from + facing(cycle) * 12.0f * float(at - pause) / 1000 : to;
    const int dir = at < pause && cycle > 0 ? facing(cycle - 1) : facing(cycle);
    const int cx = std::min(W - 1, std::max(0, int(x + 7)));
    const fx::Sprite &frame = walking && ((now_ms / 120) & 1) ? sp.krik_a : sp.krik_b;
    fb.blit(frame, x, float(gy[cx] - 8), dir < 0);
  }
  // Blorbs.
  // Blorbs: a hop of 700 ms (moving) then 300 ms on the ground, again and again; a blink once per cycle.
  for (int i = 0; i < 3; i++) {
    const uint64_t hop_time = uint64_t(bph_[i]) + now_ms;
    auto moving = [](uint64_t t) { return t / 1000 * 700 + std::min<uint64_t>(t % 1000, 700); };
    const float ph = float(hop_time % 1000);
    const float bx = wrap(double(bx_[i]) + bd_[i] * double(bs_[i]) * double(moving(hop_time) - moving(bph_[i])) / 1000,
                          -16, W + 6);
    const CycleAt blink = cycle_at(now_ms, kBlinkCycle, hash32(seed_, 30 + i) % kBlinkCycle);
    const uint32_t blink_at = hash32(seed_, 40 + i, blink.index) % (kBlinkCycle - 130);
    const fx::Sprite &spr = blink.at >= blink_at && blink.at < blink_at + 130 ? sp.blorb_blink : sp.blorb;
    const uint8_t *pal = i == 1 ? sp.blorb_gold.data() : nullptr;
    const int cx = std::min(W - 1, std::max(0, int(bx + 6)));
    const int ground = gy[cx] - 10 + 1;
    const bool flip = bd_[i] < 0;
    if (ph < 700) {
      const float u = ph / 700, hop = 9 * 4 * u * (1 - u);
      if (u < 0.5f)
        fb.blit_scaled(spr, bx + 1, ground - hop - 1, 10, 11, flip, pal);
      else
        fb.blit(spr, bx, ground - hop, flip, pal);
    } else if (ph < 850) {
      fb.blit_scaled(spr, bx - 1, float(ground + 2), 14, 8, flip, pal);
    } else {
      fb.blit(spr, bx, float(ground), flip, pal);
    }
  }
  // Saucer.
  // Saucer: once per cycle (the first at 4 s), from a side drawn for the cycle, at 30 px/s.
  const uint32_t ufo_cycle = now_ms / kUfoCycle, ufo_in = now_ms % kUfoCycle;
  Rng ufo = rng_of(seed_, 50, ufo_cycle);
  const uint32_t ufo_start = ufo_cycle == 0 ? 4000 : uint32_t(fx::below(ufo, int(kUfoCycle - 8500)));
  const int ufo_dir = fx::below(ufo, 2) ? 1 : -1;
  const float ux = (ufo_dir > 0 ? -26.0f : float(W + 2)) + ufo_dir * 30.0f * float(ufo_in - ufo_start) / 1000;
  if (ufo_in >= ufo_start && ux <= W + 30 && ux >= -30) {
    const float uy = 5 + fx::isin(int(fx::tmul(now_ms, 12, 100))) * 1.5f;
    const uint32_t li = now_ms / 90;
    for (int k = 0; k < 7; k++) {
      const uint8_t *c = kLegacy[(k + li) % 7];
      std::memcpy(&saucer_pal_[(6 + k) * 3], c, 3);
    }
    if (ux > 50 && ux < 120) {
      const float flick = 0.75f + 0.25f * fx::isin(int(now_ms / 2));
      const int top = int(uy + 8);
      const uint32_t scroll = now_ms / 40;
      const int beam_x = int(ux + 12);
      for (int y = top; y < H; y++) {
        const float half = 4 + (y - top) * 0.32f, stripe = ((uint32_t(y) - scroll) & 3) == 0 ? 1.7f : 1.0f;
        const float k = flick * stripe * (y < gy[beam_x] + 2 ? 1.0f : 0.4f);
        const int r = int(14 * k), g = int(60 * k), b = int(52 * k);
        for (int x = int(std::ceil(ux + 12 - half)); x <= ux + 12 + half; x++)
          fb.add(x, y, r, g, b);
      }
    }
    fb.blit(sp.saucer, ux, uy, false, saucer_pal_.data());
  }
}

void register_aliens(Registry &registry) {
  registry.effects().add("aliens", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new AliensEffect(params));
  });
}

}  // namespace megazillo
