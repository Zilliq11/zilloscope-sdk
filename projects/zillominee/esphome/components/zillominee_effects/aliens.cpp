#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "aliens.h"

#include <algorithm>
#include <cmath>

#include "kit.h"

namespace zillominee {

using namespace zilloscope;
using namespace kit;

namespace {

constexpr int kColors = 6;  // the palette's first six colours (kit.h), as the original's

constexpr int kWorld = 160;  // world width; everything loops over it
constexpr int kCamY = 3;     // rows of world above the screen: the ground's surface, around row 24, shows at row 21

inline float ease(float f) { return f <= 0 ? 0 : f >= 1 ? 1 : f * f * (3 - 2 * f); }
// The shortest way round the world from a to b, and a point that far along it.
inline float wrap_delta(float d) { return wrapf(d + kWorld / 2, float(kWorld)) - kWorld / 2; }
inline float lerp_wrap(float a, float b, float f) { return a + wrap_delta(b - a) * f; }
// Seconds of a cycle of `cycle_ms`, and which cycle, from integer milliseconds.
inline float seconds_in(uint64_t now_ms, uint32_t cycle_ms) { return float(now_ms % cycle_ms) / 1000.0f; }

// ---- the inhabitants, after Megazillo's (aliens.cpp), redrawn small ----

using Rows = std::initializer_list<const char *>;
const Rows kBlorbStand = {".hhhh.", "hgwwgd", "hgwkgd", "gggggd", ".d..d."};
const Rows kBlorbBlink = {".hhhh.", "hggggd", "hgkkgd", "gggggd", ".d..d."};
const Rows kBlorbSquash = {".hhhhh.", "hggwkgd", "ggggggd", ".d...d."};
const std::initializer_list<Key> kBlorbGreen = {
    {'h', rgb(150, 255, 150)}, {'g', rgb(60, 200, 80)}, {'d', rgb(20, 110, 40)}, {'w', rgb(255, 255, 255)},
    {'k', rgb(10, 20, 10)}};
const std::initializer_list<Key> kBlorbGold = {
    {'h', rgb(255, 240, 150)}, {'g', rgb(235, 185, 30)}, {'d', rgb(150, 90, 10)}, {'w', rgb(255, 255, 255)},
    {'k', rgb(40, 20, 0)}};
const Rows kKrikStep = {"e..e..e", "o..o..o", "ooooooo", "oOOOOOo", "o.o.o.o"};
const Rows kKrikStand = {"e..e..e", "o..o..o", "ooooooo", "oOOOOOo", ".o.o.o."};
const std::initializer_list<Key> kKrik = {{'e', rgb(255, 255, 255)}, {'o', rgb(230, 110, 30)}, {'O', rgb(255, 170, 70)}};
const Rows kZibA = {".ppp.", "pPPPp", "PwPwP", "ppppp", "t.t.t", ".t.t."};
const Rows kZibB = {".ppp.", "pPPPp", "PwPwP", "ppppp", ".t.t.", "t.t.t"};
const std::initializer_list<Key> kZib = {
    {'p', rgb(130, 50, 200)}, {'P', rgb(190, 120, 255)}, {'w', rgb(255, 255, 255)}, {'t', rgb(255, 97, 178)}};
const Rows kSaucer = {"...cCaCc...", ".sSSSSSSSs.", "sS1S2S3S4Ss", "..ddddddd.."};

// Sprites land on whole pixels, rounded like everything else.
void draw(Frame &f, Rows rows, std::initializer_list<Key> keys, float x, float y, bool left = false) {
  sprite(f, rows, keys, float(fx::round_js(x)), float(fx::round_js(y)), left);
}

// The ground's surface row at a world column (periodic over the world).
int ground_y(int wx) {
  wx = wrapi(wx, kWorld);
  return 24 + fx::round_js(1.1f * sine(wx * 1024 / kWorld) + 0.8f * sine(wx * 1792 / kWorld + 41));
}
// The same on the screen, for a world position.
int ground_at(float wx) { return ground_y(fx::round_js(wx)) - kCamY; }

// ---- where everyone is, as a function of time ----

struct Blorb {
  int x0, step_mpx, range;  // home, thousandths of a pixel per hop, to-and-fro span
  bool gold;
};
constexpr Blorb kBlorbs[] = {{12, 3000, 46, false}, {70, 2600, 38, true}, {118, 3400, 52, false}};
struct BlorbAt {
  float x, phase;  // centre; where in its 1 s hop (0.7 s in the air, then landing)
  bool left;
};
BlorbAt blorb_at(int k, uint64_t now_ms) {
  const Blorb &b = kBlorbs[k];
  const uint64_t t = now_ms + uint32_t(k) * 370;
  const uint64_t hops = t / 1000;
  const uint32_t in_hop = uint32_t(t % 1000);
  // Distance hopped, exact in thousandths of a pixel, wrapped on its to-and-fro loop.
  const uint64_t loop = uint64_t(2 * b.range) * 1000;
  const uint64_t done = (uint64_t(hops) * b.step_mpx + uint64_t(std::min<uint32_t>(1000, in_hop * 10 / 7)) * b.step_mpx / 1000) % loop;
  const float m = wrapf(float(done) / 1000 + float(k * 13), float(2 * b.range));
  const bool out = m < b.range;
  return {wrapf(float(b.x0) + (out ? m : 2 * b.range - m), float(kWorld)) + 3, float(in_hop) / 1000, !out};
}

constexpr int kKriks[] = {35, 100};
struct KrikAt {
  float x;  // centre
  bool walking, left;
};
// Every 5 s a new spot within 22 px of home, walked to at 7 px/s, then a rest.
KrikAt krik_at(int k, uint64_t now_ms) {
  const uint64_t t = now_ms + uint32_t(k) * 2300;
  const int n = int(t / 5000);
  const float f = seconds_in(t, 5000);
  auto spot = [&](int i) { return float(kKriks[k]) + (hashf(k * 7919 + 4, i) - 0.5f) * 44; };
  const float d = spot(n + 1) - spot(n), walk = std::min(4.5f, std::fabs(d) / 7);
  const float x = spot(n) + d * (walk > 0 ? std::min(1.0f, f / walk) : 1.0f);
  return {wrapf(x, float(kWorld)) + 3, f < walk, d < 0};
}

struct Zib {
  int x0, y0, speed_mpx;  // thousandths of a pixel per second, signed
};
constexpr Zib kZibs[] = {{50, 8, 3000}, {140, 12, -2400}};
float zib_x(int k, uint64_t now_ms) {  // centre
  const Zib &z = kZibs[k];
  const int64_t m = (int64_t(z.x0) * 1000 + int64_t(now_ms) * z.speed_mpx / 1000) % (int64_t(kWorld) * 1000);
  return float(m < 0 ? m + kWorld * 1000 : m) / 1000 + 2.5f;
}
float zib_y(int k, uint64_t now_ms) { return float(kZibs[k].y0) + sine(turn(now_ms, 4488) + units(k * 2.0f)) * 2; }

// The saucer, every 20 s over a spot drawn at random: arrives (4 s), hovers with its beam (5 s), leaves (4 s).
struct SaucerAt {
  float x, y, f, beam, pull;  // left edge, top, seconds into its visit, beam strength, how much the camera is drawn
  bool visible;
};
SaucerAt saucer_at(uint64_t now_ms) {
  const int n = int(now_ms / 20000);
  const float f = seconds_in(now_ms, 20000);
  const float xc = hashf(n, 77) * kWorld, dir = hashf(n, 78) < 0.5f ? 1.0f : -1.0f;
  float x;
  if (f < 4)
    x = xc - dir * 50 * (1 - f / 4) * (1 - f / 4);
  else if (f < 9)
    x = xc + sine(units((f - 4) * 2)) * 0.6f;
  else
    x = xc + dir * 60 * ((f - 9) / 4) * ((f - 9) / 4);
  const float beam = f < 5 || f > 8.6f ? 0 : std::min({1.0f, (f - 5) / 0.3f, (8.6f - f) / 0.3f});
  const float pull = f < 2 ? 0 : f < 4 ? ease((f - 2) / 2) : f < 9.5f ? 1 : f < 11.5f ? 1 - ease((f - 9.5f) / 2) : 0;
  return {wrapf(x, float(kWorld)), 5 + sine(turn(now_ms, 2618)) * 0.7f, f, beam, pull, f < 13};
}

// The camera (world column at the screen's left): from one random spot to the next, back or on (a pause of 2.5 s,
// then 3.5 s on the way), drawn to the saucer while it is there.
float camera(uint64_t now_ms, const SaucerAt &u, int w) {
  const int n = int(now_ms / 6000);
  const float f = seconds_in(now_ms, 6000);
  const float from = float(uint64_t(n) * 17 % kWorld) + hashf(n, 3) * 50;
  const float step = 17 + 50 * (hashf(n + 1, 3) - hashf(n, 3));
  const float stroll = from + step * ease((f - 2.5f) / 3.5f);
  return lerp_wrap(stroll, u.x + 5.5f - float(w) / 2, u.pull);
}

// A layer moving by `share` of the camera: its offset, and the screen columns where world column wx shows in it.
struct Layer {
  int off, period;
  template<typename Fn> void at(float wx, int w, int margin, Fn fn) const {
    for (float x = wrapf(wx - float(off), float(period)) - float(period); x < float(w + margin); x += float(period))
      if (x > float(-margin))
        fn(x);
  }
};
Layer layer(float cam, int period) {
  return {fx::round_js(wrapf(cam, float(kWorld)) * float(period) / kWorld), period};
}

constexpr int kPlants[][2] = {{8, 4}, {40, 5}, {77, 3}, {112, 5}, {150, 4}};  // {x, height}
constexpr int kCraters[][2] = {{22, 3}, {58, 2}, {96, 4}, {133, 3}};          // {x, half width}
constexpr int kCrystals[] = {64, 125, 87};

constexpr Stop kSky[] = {{0, rgb(6, 2, 22)}, {0.6f, rgb(26, 10, 50)}, {0.85f, rgb(48, 18, 66)}, {1, rgb(60, 24, 70)}};

}  // namespace

AliensEffect::AliensEffect(const Params &params)
    : pace_(params) {}

void AliensEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  // The whole scene runs at `speed` times the mock-up's pace.
  const uint64_t now = pace_.at(elapsed_ms);  // 64 bits: `speed` times the time
  const int w = canvas.width(), h = canvas.height();
  light_.resize(size_t(w) * h * 3);
  Frame f(light_, w, h);

  const SaucerAt u = saucer_at(now);
  const float cam = camera(now, u, w);

  for (int y = 0; y < h; y++) {
    const Color c = gradient(kSky, float(y) / float(h));
    for (int x = 0; x < w; x++)
      f.put(x, y, c);
  }

  // Stars, twinkling (a quarter of the camera's motion), and a shooting star some 7 s.
  const Layer stars = layer(cam, 40);
  const int twinkle = turn(now, 3142);
  for (int i = 0; i < 16; i++) {
    const float y = hashf(i * 7919 + 5, 2) * 15 - 0.75f;
    const float a = 0.25f + 0.35f * (0.5f + 0.5f * sine(twinkle + units(i * 1.7f)));
    stars.at(hashf(i * 7919 + 5, 1) * 40, w, 1, [&](float x) { f.add(x, y, rgb(255, 255, 235), a); });
  }
  {
    const int n = int(uint32_t(now / 7000) * 7919u + 9u);  // unsigned: wraps after months, as the hash allows
    const float sf = seconds_in(now, 7000);
    if (hashf(n, 9) < 0.55f && sf < 0.7f) {
      const float x0 = 8 + hashf(n, 10) * 26, y0 = 1 + hashf(n, 11) * 5;
      for (int j = 0; j < 4; j++)
        f.add(x0 - sf * 22 + j, y0 + sf * 8 - j * 0.4f, rgb(255, 250, 220), (1 - j / 4.0f) * (1 - sf / 0.7f));
    }
  }

  // The ringed giant and a small moon (0.35 of the camera's motion).
  const Layer far = layer(cam, 56);
  far.at(20, w, 12, [&](float cx) {
    const float cy = 8 - 1.05f;
    auto ring = [&](bool front) {
      for (int a = 0; a < 256; a += 4) {
        const float sy = sine(a);
        if ((sy >= 0) == front)
          f.set(cx + cosine(a) * 7, cy + sy * 1.5f, front ? rgb(210, 180, 130) : rgb(110, 90, 72));
      }
    };
    static constexpr Color kBands[3] = {rgb(200, 120, 90), rgb(230, 160, 110), rgb(170, 90, 80)};
    ring(false);
    for (int dy = -4; dy <= 4; dy++)
      for (int dx = -4; dx <= 4; dx++)
        if (dx * dx + dy * dy <= 18) {
          const Color &c = kBands[((dy + 5) / 2) % 3];
          const float shade = dx < 2 ? 1.0f : 0.6f;
          f.set(cx + dx, cy + dy, {c.r * shade, c.g * shade, c.b * shade});
        }
    ring(true);
  });
  far.at(46, w, 3, [&](float mx) {
    const float my = 3 - 1.05f;
    f.set(mx, my, rgb(97, 211, 227));
    f.set(mx + 1, my, rgb(50, 140, 160));
    f.set(mx, my + 1, rgb(50, 140, 160));
    f.set(mx - 1, my, rgb(160, 240, 250));
    f.set(mx, my - 1, rgb(160, 240, 250));
  });

  // Far hills (0.6 of the camera's motion).
  const Layer hills = layer(cam, 96);
  for (int x = 0; x < w; x++) {
    const int wx = x + hills.off;
    const int top = fx::round_js(17 + 2 * sine(wx * 512 / 96) + 1.4f * sine(wx * 768 / 96 + 41) - 1.8f);
    for (int y = std::max(0, top); y < h; y++)
      f.put(x, y, y == top ? rgb(58, 28, 78) : rgb(34, 14, 50));
  }

  // The ground, its craters, pink crystals and spore plants.
  const Layer near = layer(cam, kWorld);
  for (int x = 0; x < w; x++) {
    const int wx = wrapi(x + near.off, kWorld), top = ground_y(wx) - kCamY;
    for (int y = std::max(0, top); y < h; y++) {
      const float k = float((y - top) * 10) + hashf(wx * 7919 + 3, y) * 10;
      f.put(x, y, y == top ? rgb(130, 90, 150)
                           : Color{std::max(0.0f, 76 - k), std::max(0.0f, 48 - k), std::max(0.0f, 96 - k)});
    }
  }
  auto ground_screen = [&](float sx) { return ground_at(sx + float(near.off)); };
  for (const auto &crater : kCraters)
    near.at(float(crater[0]), w, 14, [&](float x) {
      const int r = crater[1];
      for (int dx = -r; dx <= r; dx++) {
        const int g = ground_screen(x + dx);
        f.set(x + dx, float(g), rgb(36, 18, 50));
        if (std::abs(dx) < r)
          f.set(x + dx, float(g + 1), rgb(44, 24, 60));
      }
      f.set(x - r - 1, float(ground_screen(x - r - 1) - 1), rgb(110, 80, 130));
      f.set(x + r + 1, float(ground_screen(x + r + 1) - 1), rgb(110, 80, 130));
    });
  const int crystal_turn = turn(now, 3696);
  for (const int cx : kCrystals)
    near.at(float(cx), w, 14, [&](float x) {
      const float g = float(ground_screen(x)), v = 0.6f + 0.4f * sine(crystal_turn + units(float(cx)));
      f.set(x, g - 1, {255 * v, 97 * v, 178 * v});
      f.set(x + 1, g - 1, {170 * v, 60 * v, 120 * v});
      f.set(x, g - 2, {255 * v, 140 * v, 210 * v});
    });
  const int spore_turn = turn(now, 2856);
  for (int p = 0; p < 5; p++)
    near.at(float(kPlants[p][0]), w, 14, [&](float x) {
      const int g = ground_screen(x), ht = kPlants[p][1];
      for (int j = 1; j < ht; j++)
        f.set(x + float((j >> 1) & 1), float(g - j), rgb(40, 110, 90));
      const float v = 0.5f + 0.5f * sine(spore_turn + units(p * 1.9f));
      const float tx = x + float(((ht - 1) >> 1) & 1), ty = float(g - ht);
      f.set(tx, ty, {97 * v + 40, 211 * v + 40, 227 * v + 28});
      f.add(tx - 1, ty, rgb(40, 90, 100), v);
      f.add(tx + 1, ty, rgb(40, 90, 100), v);
      f.add(tx, ty - 1, rgb(40, 90, 100), v);
    });

  // Zibs, floating.
  for (int k = 0; k < 2; k++) {
    const float y = zib_y(k, now) - kCamY;
    const bool a = ((now / 300 + uint32_t(k)) & 1) == 0;
    near.at(zib_x(k, now) - 2.5f, w, 14, [&](float x) { draw(f, a ? kZibA : kZibB, kZib, x, y); });
  }

  // The saucer's beam: stripes running up, dust rising.
  if (u.visible && u.beam > 0)
    near.at(u.x, w, 14, [&](float sx) {
      const int top = fx::round_js(u.y + 4 - kCamY);
      const float cx = sx + 5;
      const int g = ground_screen(cx);
      const float flick = u.beam * (0.8f + 0.2f * sine(turn(now, 13)));
      const int stripe = int(uint64_t(now) * 3 / 250 % 3);
      for (int y = top; y <= g; y++) {
        const float half = 1 + float(y - top) * 0.3f, k = flick * ((y + stripe) % 3 == 0 ? 1.8f : 1.0f);
        for (int x = int(std::ceil(cx - half)); float(x) <= cx + half; x++)
          f.add(float(x), float(y), rgb(10, 44, 40), k);
      }
      const int dust_turn = turn(now, 2094);
      for (int k = 0; k < 5; k++) {
        const float py = float(g) - wrapf((u.f - 5) * 5 + k * 2.3f, float(g - top));
        const float px = cx + sine(dust_turn + units(k * 2.0f)) * (1 + (py - float(top)) * 0.15f);
        f.add(px, py, rgb(200, 255, 230), 0.8f * u.beam);
      }
    });

  // Kriks, walking then resting.
  const bool step = (now / 140) & 1;
  for (int k = 0; k < 2; k++) {
    const KrikAt r = krik_at(k, now);
    const float y = float(ground_at(r.x) - 5);
    near.at(r.x - 3, w, 14, [&](float x) { draw(f, r.walking && step ? kKrikStep : kKrikStand, kKrik, x, y, r.left); });
  }

  // Blorbs, hopping and blinking.
  for (int k = 0; k < 3; k++) {
    const BlorbAt r = blorb_at(k, now);
    const auto &keys = kBlorbs[k].gold ? kBlorbGold : kBlorbGreen;
    const float g = float(ground_at(r.x));
    const bool blink = (now + uint32_t(k) * 1300) % 3300 < 140;
    near.at(r.x - 3, w, 14, [&](float x) {
      if (r.phase < 0.7f) {
        const float a = r.phase / 0.7f;
        draw(f, blink ? kBlorbBlink : kBlorbStand, keys, x, g - 5 - 3.2f * 4 * a * (1 - a), r.left);
      } else if (r.phase < 0.85f) {
        draw(f, kBlorbSquash, keys, x - 0.5f, g - 4, r.left);
      } else {
        draw(f, blink ? kBlorbBlink : kBlorbStand, keys, x, g - 5, r.left);
      }
    });
  }

  // The saucer, its lights chasing in the Zillominee's colours.
  if (u.visible) {
    const uint64_t li = now / 110;
    const std::initializer_list<Key> keys = {
        {'c', rgb(120, 220, 255)}, {'C', rgb(50, 120, 190)}, {'a', rgb(120, 255, 120)}, {'s', rgb(150, 150, 165)},
        {'S', rgb(205, 205, 220)}, {'d', rgb(70, 70, 85)},
        {'1', kPalette[li % kColors]}, {'2', kPalette[(li + 1) % kColors]},
        {'3', kPalette[(li + 2) % kColors]}, {'4', kPalette[(li + 3) % kColors]}};
    near.at(u.x, w, 14, [&](float sx) { draw(f, kSaucer, keys, sx, u.y - kCamY); });
  }

  f.out(canvas);
}

void register_aliens(zilloscope::Registry &registry) {
  registry.effects().add("aliens", [](const zilloscope::Params &params, zilloscope::Registry &) {
    return std::unique_ptr<zilloscope::Effect>(new AliensEffect(params));
  });
}

}  // namespace zillominee
