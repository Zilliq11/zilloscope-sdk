#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "meteors.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "../zilloscope_gfx/raster.h"
#include "cycles.h"
#include "meteors_art.h"

namespace megazillo {

using namespace zilloscope;
using namespace meteors;
using fx::RockGame;
using Kind = RockGame::Kind;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr int8_t kNoGround = -128;

//                                   world    view     ships rocks mass pace  bonus
constexpr RockGame::Rules kArcade = {kWidth, kHeight, 0, 0, 1, 4, 15, 1, false};
constexpr RockGame::Rules kScreen = {kWidth, kHeight, 0, 0, 1, 4, 15, 1, true};
constexpr RockGame::Rules kDeep = {288, 96, kWidth, kHeight, 1, 9, 46, 1.35f, true};
constexpr int kMassOfTwo = 22;  // with two ships on one screen

constexpr Rgb kWhite(255, 255, 255);
constexpr Rgb kBeam(150, 185, 235);                                                        // arcade
constexpr Rgb kArcadeShips[2] = {{215, 232, 255}, {255, 205, 120}};
constexpr Rgb kNeonShips[2] = {{40, 225, 255}, {110, 255, 90}}, kNeonSaucer(190, 40, 255);  // neon
constexpr Rgb kNeonRocks[3] = {{255, 214, 40}, {255, 110, 20}, {255, 30, 130}};
constexpr Rgb kGrid(8, 22, 92), kGridLit(70, 60, 235), kInside(0, 0, 6);
constexpr Rgb kReliefShips[2] = {{225, 232, 246}, {255, 206, 70}};                          // relief
constexpr Rgb kBolts[2] = {{120, 255, 130}, {120, 200, 255}};

Rgb dim(Rgb c, float k) { return Rgb(fx::channel(float(c.r) * k), fx::channel(float(c.g) * k), fx::channel(float(c.b) * k)); }
Rgb blend(Rgb a, Rgb b, float k) {
  return Rgb(fx::channel(float(a.r) + float(b.r - a.r) * k), fx::channel(float(a.g) + float(b.g - a.g) * k),
             fx::channel(float(a.b) + float(b.b - a.b) * k));
}

// ---- light added to the picture, coordinates rounded to the nearest pixel ----

void glow(uint8_t *q, Rgb c, int k) {  // k: 256 for the whole colour
  q[0] = uint8_t(std::min(255, q[0] + (c.r * k >> 8)));
  q[1] = uint8_t(std::min(255, q[1] + (c.g * k >> 8)));
  q[2] = uint8_t(std::min(255, q[2] + (c.b * k >> 8)));
}
uint8_t *pixel(fx::Fb &fb, int x, int y) {
  return x < 0 || y < 0 || x >= kWidth || y >= kHeight ? nullptr : fb.data() + (y * kWidth + x) * 3;
}
void spot(fx::Fb &fb, float x, float y, Rgb c, float k = 1) {
  if (uint8_t *q = pixel(fb, fx::round_js(x), fx::round_js(y)))
    glow(q, c, int(k * 256));
}
void put(fx::Fb &fb, int x, int y, Rgb c) {
  if (uint8_t *q = pixel(fb, x, y)) {
    q[0] = c.r;
    q[1] = c.g;
    q[2] = c.b;
  }
}
void thin_line(fx::Fb &fb, float x0, float y0, float x1, float y1, Rgb c) {
  for_line(fx::round_js(x0), fx::round_js(y0), fx::round_js(x1), fx::round_js(y1), [&](int x, int y) {
    if (uint8_t *q = pixel(fb, x, y))
      glow(q, c, 256);
  });
}

// A smoothed line shares its light between the four pixels across it: by the place of the line between the second and
// the third (32 steps), in 256ths, a faint halo included.
struct Beam {
  uint16_t share[32][4];
};
constexpr Beam make_beam() {
  Beam beam{};
  for (int i = 0; i < 32; i++)
    for (int k = 0; k < 4; k++) {
      const float d = float(k - 1) - (float(i) + 0.5f) / 32, away = d < 0 ? -d : d;
      float v = 1.25f - away * 1.15f;
      v = v < 0 ? 0 : v > 1 ? 1 : v;
      if (away < 2.1f)
        v += 0.17f * (1 - away / 2.1f);
      beam.share[i][k] = uint16_t(v * 256);
    }
  return beam;
}
constexpr Beam kShares = make_beam();

void line(fx::Fb &fb, float x0, float y0, float x1, float y1, Rgb c) {
  const bool steep = std::fabs(y1 - y0) > std::fabs(x1 - x0);
  if (steep) {
    std::swap(x0, y0);
    std::swap(x1, y1);
  }
  if (x0 > x1) {
    std::swap(x0, x1);
    std::swap(y0, y1);
  }
  const int across = steep ? kHeight : kWidth, down = steep ? kWidth : kHeight;
  const int first = std::max(0, fx::round_js(x0)), last = std::min(across - 1, fx::round_js(x1));
  const float slope = x1 - x0 < 0.01f ? 0.0f : (y1 - y0) / (x1 - x0);
  int y = int((y0 + slope * (float(first) - x0) + 64) * 65536) - (64 << 16);  // + 64: whole towards minus infinity
  const int rise = int(slope * 65536), stride = steep ? kWidth * 3 : 3;
  for (int x = first; x <= last; x++, y += rise) {
    const int row = (y >> 16) - 1;
    const uint16_t *share = kShares.share[(y >> 11) & 31];
    for (int k = 0; k < 4; k++)
      if (share[k] && row + k >= 0 && row + k < down)
        glow(fb.data() + (steep ? (row + k) * 3 : (row + k) * kWidth * 3) + x * stride, c, share[k]);
  }
}
// Points turned by `angle` around (x, y).
void shape(fx::Fb &fb, const Point *points, int count, float x, float y, float angle, Rgb c, bool open = false) {
  const float cs = fx::wave(angle + 64), sn = fx::wave(angle);
  const auto at = [&](int i) { return Point{x + points[i].x * cs - points[i].y * sn, y + points[i].x * sn + points[i].y * cs}; };
  Point from = at(open ? 0 : count - 1);
  for (int i = open ? 1 : 0; i < count; i++) {
    const Point to = at(i);
    line(fb, from.x, from.y, to.x, to.y, c);
    from = to;
  }
}
// A rock's outline; plain: without smoothing.
void outline(fx::Fb &fb, const Outline &rock, float x, float y, float angle, float radius, Rgb c, bool plain = false) {
  const auto at = [&](int i) {
    const Corner &corner = rock.corners[i];
    const float a = angle + float(corner.angle), r = corner.radius * radius;
    return Point{x + fx::wave(a + 64) * r, y + fx::wave(a) * r};
  };
  Point from = at(rock.count - 1);
  for (int i = 0; i < rock.count; i++) {
    const Point to = at(i);
    if (plain)
      thin_line(fb, from.x, from.y, to.x, to.y, c);
    else
      line(fb, from.x, from.y, to.x, to.y, c);
    from = to;
  }
}
void saucer_lines(fx::Fb &fb, float x, float y, Rgb c, Rgb belt) {
  shape(fb, kSaucerBody, 6, x, y, 0, c);
  shape(fb, kSaucerDome, 4, x, y, 0, c, true);
  shape(fb, kSaucerBelt, 2, x, y, 0, belt, true);
}
// A disc of one colour, k 256ths of it over what is there.
void disc(fx::Fb &fb, float cx, float cy, float r, Rgb c, int k = 256) {
  if (r <= 0)
    return;
  const int top = std::max(0, int(std::ceil(cy - r))), bottom = std::min(kHeight - 1, int(fx::floor(cy + r)));
  for (int y = top; y <= bottom; y++) {
    const float dy = float(y) - cy, square = r * r - dy * dy;
    if (square < 0)
      continue;
    const float half = std::sqrt(square);
    const int left = std::max(0, int(std::ceil(cx - half))), right = std::min(kWidth - 1, int(fx::floor(cx + half)));
    uint8_t *q = fb.data() + (y * kWidth + left) * 3;
    for (int x = left; x <= right; x++, q += 3) {
      q[0] = uint8_t((q[0] * (256 - k) + c.r * k) >> 8);
      q[1] = uint8_t((q[1] * (256 - k) + c.g * k) >> 8);
      q[2] = uint8_t((q[2] * (256 - k) + c.b * k) >> 8);
    }
  }
}
// A ring of light, `wide` pixels on each side of its radius.
void circle(fx::Fb &fb, float cx, float cy, float r, Rgb c, float wide) {
  const float outer = r + wide, inner = r - wide;
  if (outer <= 0)
    return;
  const int top = std::max(0, int(std::ceil(cy - outer))), bottom = std::min(kHeight - 1, int(fx::floor(cy + outer)));
  for (int y = top; y <= bottom; y++) {
    const float dy = float(y) - cy, half = std::sqrt(std::max(0.0f, outer * outer - dy * dy));
    const float hole = inner > 0 && inner * inner > dy * dy ? std::sqrt(inner * inner - dy * dy) : 0.0f;
    const int left = std::max(0, int(std::ceil(cx - half))), right = std::min(kWidth - 1, int(fx::floor(cx + half)));
    for (int x = left; x <= right; x++) {
      const float dx = float(x) - cx;
      if (dx > -hole && dx < hole) {
        x = std::max(x, int(fx::floor(cx + hole)));
        continue;
      }
      const float off = std::fabs(std::sqrt(dx * dx + dy * dy) - r);
      if (off < wide)
        glow(fb.data() + (y * kWidth + x) * 3, c, int((1 - off / wide) * 256));
    }
  }
}

// ---- texts ----

int glyph(fx::Fb &fb, uint16_t bits, int x, int y, Rgb c) {  // returns where the next one goes
  for (int i = 0; i < 15; i++)
    if (bits >> (14 - i) & 1)
      put(fb, x + i % 3, y + i / 3, c);
  return x + 4;
}
int digits_of(int v) {
  int n = 1;
  while (v >= 10) {
    v /= 10;
    n++;
  }
  return n;
}
void number(fx::Fb &fb, int v, int x, int y, Rgb c) {
  for (int n = digits_of(v) - 1; n >= 0; n--, v /= 10)
    glyph(fb, kDigits[v % 10], x + n * 4, y, c);
}

const Rgb *hull_color(const HullColors &colors, char key) {
  switch (key) {
    case 'w': return &colors.w;
    case 's': return &colors.s;
    case 'r': return &colors.r;
    case 'g': return &colors.g;
    case 'd': return &colors.d;
    case 'c': return &colors.c;
    case 'C': return &colors.glass;
    default: return nullptr;
  }
}

// The ship in relief: four samples per pixel in its drawing, a pixel kept when half of them are in it.
void hull(fx::Fb &fb, float x, float y, int angle, const HullColors &colors) {
  const float cs = fx::icos(angle), sn = fx::isin(angle);
  for (int py = int(std::ceil(y - 7)); float(py) <= y + 7; py++)
    for (int px = int(std::ceil(x - 7)); float(px) <= x + 7; px++) {
      int r = 0, g = 0, b = 0, n = 0;
      for (int k = 0; k < 4; k++) {
        const float dx = float(px) - x + (k & 1 ? 0.25f : -0.25f), dy = float(py) - y + (k & 2 ? 0.25f : -0.25f);
        const int u = int(fx::floor((dx * cs + dy * sn) * 2 + 9.5f)), v = int(fx::floor((dy * cs - dx * sn) * 2 + 7.5f));
        if (u < 0 || v < 0 || u >= kHullWidth || v >= kHullHeight)
          continue;
        if (const Rgb *c = hull_color(colors, kHull[v][u])) {
          r += c->r;
          g += c->g;
          b += c->b;
          n++;
        }
      }
      if (n >= 2)
        put(fb, px, py, Rgb(uint8_t(r / n), uint8_t(g / n), uint8_t(b / n)));
    }
}

void saucer_sprite(fx::Fb &fb, int x, int y, int step) {
  for (int j = 0; j < kSaucerHeight; j++)
    for (int i = 0; i < kSaucerWidth; i++) {
      Rgb c;
      switch (kSaucer[j][i]) {
        case 'c': c = Rgb(40, 160, 120); break;
        case 'C': c = Rgb(190, 255, 220); break;
        case 'g': c = Rgb(150, 156, 176); break;
        case 'w': c = Rgb(220, 224, 236); break;
        case 's': c = Rgb(130, 136, 158); break;
        case 'd': c = Rgb(70, 72, 92); break;
        case 'l': c = (step >> 2) % 3 == i / 3 % 3 ? Rgb(255, 70, 60) : Rgb(120, 30, 40); break;
        default: continue;
      }
      put(fb, x - 5 + i, y - 3 + j, c);
    }
}

}  // namespace

MeteorsEffect::MeteorsEffect(const Params &params)
    : ships_(std::clamp(int(param_int(params, "ships", 1)), 1, 2)), hud_(param_bool(params, "hud", true)), pace_(params) {
  const std::string style = param_text(params, "style", "arcade");
  style_ = style == "neon" ? Style::NEON : style == "relief" ? Style::RELIEF : style == "deep" ? Style::DEEP : Style::ARCADE;
}

void MeteorsEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  begun_ = false;
  float gone = 0, speed = 1;
  for (float &v : flung_) {
    v = gone;
    gone += speed;
    speed *= 0.93f;
  }
  if (style_ != Style::RELIEF && style_ != Style::DEEP)
    return;
  for (int i = 0; i < kStars; i++)
    stars_[i] = {fx::unit(seed_, uint32_t(i), 7) * 256, fx::unit(seed_, uint32_t(i), 8) * 80};
  carve_rocks_();
}

void MeteorsEffect::begin_(uint32_t wave) {
  wave_ = wave;
  begun_ = true;
  RockGame::Rules rules = style_ == Style::DEEP ? kDeep : style_ == Style::ARCADE ? kArcade : kScreen;
  rules.ships = ships_;
  if (ships_ > 1 && style_ != Style::DEEP)
    rules.mass = kMassOfTwo;
  game_.reset(rules, hash32(seed_, wave) | 1);
  if (style_ == Style::RELIEF || style_ == Style::DEEP)
    paint_planet_();
}

// The relief of four rocks: for each point of a map, the slope of the ground and its light. The sides fall away
// towards the nearest of ten faces, craters are dug in.
void MeteorsEffect::carve_rocks_() {
  struct Face {
    float x, y, out;
  };
  struct Crater {
    float x, y, r;
  };
  ground_.assign(size_t(4) * kRelief * kRelief, Ground{0, 0, kNoGround});
  for (int s = 0; s < 4; s++) {
    Rng rng(uint32_t(977 + s * 131));
    Face faces[10];
    Crater craters[6];
    for (int i = 0; i < 10; i++) {
      const int angle = i * 256 / 10 + fx::below(rng, 12);
      const float out = 0.8f + float(rng.below(20)) / 100;
      faces[i] = {fx::icos(angle), fx::isin(angle), out};
    }
    for (Crater &crater : craters) {
      const int angle = fx::below(rng, 256);
      const float d = float(rng.below(74)) / 100;
      const float r = 0.13f + float(rng.below(17)) / 100;
      crater = {fx::icos(angle) * d, fx::isin(angle) * d, r};
    }
    for (int j = 0; j < kRelief; j++)
      for (int i = 0; i < kRelief; i++) {
        const float u = (float(i) + 0.5f) / (kRelief / 2) - 1, v = (float(j) + 0.5f) / (kRelief / 2) - 1;
        float edge = 9, ex = 0, ey = 0;
        for (const Face &face : faces) {
          const float d = face.out - (u * face.x + v * face.y);
          if (d < edge) {
            edge = d;
            ex = face.x;
            ey = face.y;
          }
        }
        if (edge <= 0)
          continue;
        const float steep = std::max(0.0f, 1 - edge / 0.62f) * 0.62f;
        float x = u * 0.45f + ex * steep, y = v * 0.45f + ey * steep, light = 0;
        for (const Crater &crater : craters) {
          const float dx = (u - crater.x) / crater.r, dy = (v - crater.y) / crater.r, square = dx * dx + dy * dy;
          if (square > 1.7f)
            continue;
          if (square < 1) {
            x -= dx * 0.85f;
            y -= dy * 0.85f;
            light -= 0.5f * (1 - std::sqrt(square));
          } else {  // its rim
            x += dx * 0.35f;
            y += dy * 0.35f;
          }
        }
        ground_[size_t(s * kRelief + j) * kRelief + i] = {int8_t(std::clamp(fx::round_js(x * 64), -127, 127)),
                                                          int8_t(std::clamp(fx::round_js(y * 64), -127, 127)),
                                                          int8_t(fx::round_js((0.52f + light * 0.35f) * (kTones * 16)))};
      }
  }
}

// The wave's planet, once: four tones and a band, dithered along the night's edge, a ring for some.
void MeteorsEffect::paint_planet_() {
  const Planet &planet = kPlanets[hash32(seed_, wave_, 1) % 4];
  const int r = 19 + int(hash32(seed_, wave_, 2) % 9);
  const bool right = hash32(seed_, wave_, 3) % 2, high = hash32(seed_, wave_, 4) % 2;
  planet_x_ = kWidth * (right ? 0.8f : 0.2f);
  planet_y_ = high ? 14 : 50;
  const Rgb colors[8] = {{}, planet.band, planet.light, planet.middle, planet.dark, dim(planet.dark, 0.4f), planet.ring,
                         dim(planet.ring, 0.5f)};
  std::copy(colors, colors + 8, planet_colors_);
  planet_.assign(size_t(kPlanetWidth) * kPlanetHeight, 0);
  const float over = 1 / float(r), over_square = 1 / float(r * r);
  for (int dy = -r; dy <= r; dy++)
    for (int dx = -2 * r; dx <= 2 * r; dx++) {
      uint8_t &q = planet_[size_t(dy + kPlanetRadius) * kPlanetWidth + dx + 2 * kPlanetRadius];
      const int square = dx * dx + dy * dy;
      const bool inside = square < r * r;
      if (planet.ringed && (!inside || dy > 0)) {
        const float x = float(dx) + float(dy) * 0.5f, y = float(dy) * 3.4f, at = (x * x + y * y) * over_square;
        if (at > 1.7f && at < 3.2f && !(at > 2.3f && at < 2.45f)) {
          q = dx > 0 && dy < 6 && !inside && float(dx - dy) > float(r) * 1.1f ? 7 : 6;  // the planet's shadow
          continue;
        }
      }
      if (!inside)
        continue;
      const float light = (-float(dx) * 0.55f - float(dy) * 0.6f) * over + 0.35f * std::sqrt(1 - float(square) * over_square) +
                          ((dx + dy) & 1 ? 0.07f : -0.07f);
      const bool band = fx::isin(dy * 17 + fx::round_js(14 * fx::isin(dx * 3 + dy * 5))) > 0.45f;
      q = light > 0.32f ? (band ? 1 : 2) : light > -0.05f ? (band ? 2 : 3) : light > -0.42f ? 4 : 5;
    }
}

template<typename Draw>
void MeteorsEffect::places_(float x, float y, float radius, bool wraps, const Draw &draw) const {
  const RockGame::Rules &rules = game_.rules();
  const float w = float(rules.width), h = float(rules.height);
  const auto shows = [&](float px, float py) {
    return px > -radius && px < kWidth + radius && py > -radius && py < kHeight + radius;
  };
  if (rules.view_width) {
    // A ship on its way out goes further than half the world: it does not come back by the other side.
    const float ahead = !wraps && game_.steps() >= RockGame::kOutro ? w / 2 - 40 : 0.0f;
    const float px = game_.across(fx::wrapf(x - game_.camera_x() - ahead, w)) + ahead + kWidth / 2;
    const float py = game_.down(fx::wrapf(y - game_.camera_y(), h)) + kHeight / 2;
    if (shows(px, py))
      draw(px, py);
    return;
  }
  if (!wraps) {
    if (shows(x, y))
      draw(x, y);
    return;
  }
  for (int j = -1; j <= 1; j++)
    for (int i = -1; i <= 1; i++)
      if (shows(x + float(i) * w, y + float(j) * h))
        draw(x + float(i) * w, y + float(j) * h);
}

// Away, or blinking just after its return.
bool MeteorsEffect::hidden_(const RockGame::Ship &ship) const {
  const int step = game_.steps();
  return !ship.alive || (step < ship.safe && step > RockGame::kIntro && step < RockGame::kOutro && step % 6 < 2);
}

void MeteorsEffect::draw_hud_(fx::Fb &fb, const Rgb (&colors)[2], int light) const {
  if (!hud_)
    return;
  for (int i = 0; i < ships_; i++) {
    const RockGame::Ship &ship = game_.ship(i);
    const Rgb c = scale(colors[i], uint8_t(light));
    number(fb, ship.score, i ? kWidth - 1 - digits_of(ship.score) * 4 : 2, 2, c);
    for (int k = 0; k < ship.lives; k++)
      glyph(fb, kLife, i ? kWidth - 5 - k * 5 : 2 + k * 5, 9, c);
  }
  const int step = game_.steps(), wave = int(wave_ % 99) + 1;
  if (step <= 8 || step >= 62 || (step <= 16 && step % 4 >= 2))
    return;
  const Rgb c = dim(colors[0], std::min(1.0f, float(62 - step) / 14));
  int x = (kWidth - 21 - digits_of(wave) * 4) / 2;
  for (int j = 0; j < 5; j++)
    for (int i = 0; i < 5; i++)
      if (kLetterW[j][i] == '#')
        put(fb, x + i, 14 + j, c);
  x = glyph(fb, kLetterA, x + 6, 14, c);
  x = glyph(fb, kLetterV, x, 14, c);
  x = glyph(fb, kLetterE, x, 14, c);
  number(fb, wave, x + 3, 14, c);
}

// ---- arcade: bare lines of light, as on the vector screens ----

void MeteorsEffect::draw_arcade_(fx::Fb &fb) const {
  const int step = game_.steps();
  const Rgb rocks = dim(kBeam, 0.72f);
  for (int i = 0; i < game_.rock_count(); i++) {
    const RockGame::Rock &rock = game_.rock(i);
    const Outline &lines = (rock.size ? kOutlines : kPebbles)[rock.shape];
    places_(rock.x, rock.y, 13, !rock.entering,
            [&](float x, float y) { outline(fb, lines, x, y, 0, RockGame::kRadius[rock.size], rocks); });
  }
  const bool wraps = step > RockGame::kIntro && step < RockGame::kOutro;
  for (int i = 0; i < ships_; i++) {
    const RockGame::Ship &ship = game_.ship(i);
    if (hidden_(ship))
      continue;
    places_(ship.x, ship.y, 9, wraps, [&](float x, float y) {
      shape(fb, kShip, 4, x, y, float(ship.angle), kArcadeShips[i]);
      if (ship.burning && step % 3) {
        const Point flame[3] = {{-3, 1.6f}, {step % 2 ? -8.5f : -6.5f, 0}, {-3, -1.6f}};
        shape(fb, flame, 3, x, y, float(ship.angle), dim(kArcadeShips[i], 0.7f), true);
      }
    });
  }
  if (game_.saucer().here)
    places_(game_.saucer().x, game_.saucer().y, 9, false,
            [&](float x, float y) { saucer_lines(fb, x, y, dim(kBeam, 0.9f), dim(kBeam, 0.9f)); });
  for (int i = 0; i < game_.shot_count(); i++) {  // a bright point, and the phosphor's memory of it
    const RockGame::Shot &shot = game_.shot(i);
    places_(shot.x, shot.y, 3, true, [&](float x, float y) {
      spot(fb, x, y, kWhite);
      for (int k = 1; k < 4; k++)
        spot(fb, x - shot.vx * float(k) * 0.6f, y - shot.vy * float(k) * 0.6f, kBeam, 0.5f - float(k) * 0.13f);
    });
  }
  for (int n = 0; n < game_.burst_count(); n++) {
    const RockGame::Burst &burst = game_.burst(n);
    const int age = step - burst.step;
    if (burst.kind == Kind::SHIP) {  // its lines drift apart
      if (age >= 45)
        continue;
      const float cs = fx::icos(burst.size), sn = fx::isin(burst.size), away = float(age) * 0.16f;
      const Rgb c = dim(kArcadeShips[burst.tint], 1 - float(age) / 45);
      places_(burst.x, burst.y, 24, true, [&](float x, float y) {
        for (int i = 0; i < 4; i++) {
          const Point p = kShip[i], q = kShip[(i + 1) % 4], middle = {(p.x + q.x) / 2, (p.y + q.y) / 2};
          const Point half[2] = {{p.x - middle.x, p.y - middle.y}, {q.x - middle.x, q.y - middle.y}};
          const int angle = int(hash32(burst.seed, uint32_t(i)) & 255);
          shape(fb, half, 2, x + middle.x * cs - middle.y * sn + fx::icos(angle) * away,
                y + middle.x * sn + middle.y * cs + fx::isin(angle) * away,
                float(burst.size) + float(age) * (i % 2 ? 0.7f : -0.6f), c, true);
        }
      });
      continue;
    }
    if (age >= 26)
      continue;
    const int dots = burst.kind == Kind::ROCK ? 7 + burst.size * 3 : 10;
    const bool gathers = burst.kind == Kind::JUMP && burst.size == 0;
    places_(burst.x, burst.y, 26, true, [&](float x, float y) {
      for (int i = 0; i < dots; i++) {
        const int angle = int(hash32(burst.seed, uint32_t(i)) & 255);
        const float away = gathers ? 9 - float(age) * 0.35f : flung_at_(age) * (0.35f + 0.75f * fx::unit(burst.seed, uint32_t(i), 1));
        spot(fb, x + fx::icos(angle) * away, y + fx::isin(angle) * away, kBeam, 1 - float(age) / 26);
      }
    });
  }
  if (game_.ring().step >= 0 && game_.ring_radius() < 150)
    circle(fb, game_.ring().x, game_.ring().y, game_.ring_radius(), dim(kBeam, 1 - game_.ring_radius() / 150), 1.5f);
  draw_hud_(fb, kArcadeShips, 153);
}

// ---- neon: coloured tubes over a grid that every blast bends ----

void MeteorsEffect::draw_grid_(fx::Fb &fb) {
  for (int j = 0; j < kRows; j++)
    for (int i = 0; i < kColumns; i++) {
      const int k = j * kColumns + i;
      grid_x_[k] = float(i * kGridStep);
      grid_y_[k] = float(j * kGridStep);
      grid_push_[k] = 0;
    }
  // The knots around a circle of light move away from its middle (towards it for a negative power).
  const auto push = [&](float x, float y, float radius, float power, float wide) {
    const float reach = radius + wide;
    const int left = std::max(0, int((x - reach) / kGridStep)), right = std::min(kColumns - 1, int((x + reach) / kGridStep) + 1);
    const int top = std::max(0, int((y - reach) / kGridStep)), bottom = std::min(kRows - 1, int((y + reach) / kGridStep) + 1);
    const float inner = std::max(0.0f, radius - wide);
    for (int j = top; j <= bottom; j++)
      for (int i = left; i <= right; i++) {
        const float dx = float(i * kGridStep) - x, dy = float(j * kGridStep) - y, square = dx * dx + dy * dy;
        if (square >= reach * reach || square < inner * inner || square < 0.25f)
          continue;
        const float d = std::sqrt(square), p = power * (1 - std::fabs(d - radius) / wide), over = p / d;
        const int k = j * kColumns + i;
        grid_x_[k] += dx * over;
        grid_y_[k] += dy * over;
        grid_push_[k] += std::fabs(p);
      }
  };
  const int step = game_.steps();
  for (int n = 0; n < game_.burst_count(); n++) {
    const RockGame::Burst &burst = game_.burst(n);
    const int age = step - burst.step;
    if (age < 34 && burst.kind != Kind::JUMP)
      push(burst.x, burst.y, 3 + float(age) * 1.5f,
           (burst.kind == Kind::ROCK ? 2.2f + float(burst.size) * 1.5f : 7.0f) * (1 - float(age) / 34), 9);
  }
  if (game_.ring().step >= 0 && game_.ring_radius() < 230)
    push(game_.ring().x, game_.ring().y, game_.ring_radius(), 7, 13);
  for (int i = 0; i < ships_; i++)
    if (game_.ship(i).alive)
      push(game_.ship(i).x, game_.ship(i).y, 0, -2.6f, 16);

  const auto thread = [&](int a, int b) {
    const float lit = grid_push_[a] + grid_push_[b];
    if (lit > 0) {
      thin_line(fb, grid_x_[a], grid_y_[a], grid_x_[b], grid_y_[b], blend(kGrid, kGridLit, std::min(1.0f, lit / 9)));
      return;
    }
    const int x = a % kColumns * kGridStep, y = a / kColumns * kGridStep;  // at rest: straight, its two knots included
    const bool along = b == a + 1;
    if (along ? y >= kHeight : x >= kWidth)
      return;
    const int count = std::min(kGridStep + 1, along ? kWidth - x : kHeight - y), stride = along ? 3 : kWidth * 3;
    uint8_t *q = fb.data() + (y * kWidth + x) * 3;
    for (int i = 0; i < count; i++, q += stride)
      glow(q, kGrid, 256);
  };
  for (int j = 0; j < kRows; j++)
    for (int i = 0; i < kColumns; i++) {
      const int k = j * kColumns + i;
      if (i + 1 < kColumns)
        thread(k, k + 1);
      if (j + 1 < kRows)
        thread(k, k + kColumns);
    }
}

void MeteorsEffect::draw_neon_(fx::Fb &fb) {
  const int step = game_.steps();
  draw_grid_(fb);
  for (int i = 0; i < game_.rock_count(); i++) {
    const RockGame::Rock &rock = game_.rock(i);
    const float r = RockGame::kRadius[rock.size];
    places_(rock.x, rock.y, 14, !rock.entering, [&](float x, float y) {
      disc(fb, x, y, r * 0.8f, kInside, 218);
      outline(fb, (rock.size ? kOutlines : kPebbles)[rock.shape], x, y, rock.angle, r, kNeonRocks[rock.size]);
      if (rock.size == 2)
        outline(fb, kOutlines[(rock.shape + 1) % 4], x, y, -rock.angle * 0.7f, 5, dim(kNeonRocks[2], 0.34f), true);
    });
  }
  if (game_.saucer().here)
    places_(game_.saucer().x, game_.saucer().y, 9, false, [&](float x, float y) {
      disc(fb, x, y, 5, kInside, 218);
      saucer_lines(fb, x, y, kNeonSaucer, blend(kNeonSaucer, kWhite, float(step % 8) / 10));
    });
  for (int i = 0; i < game_.shot_count(); i++) {
    const RockGame::Shot &shot = game_.shot(i);
    const Rgb c = dim(shot.owner < 0 ? Rgb(225, 60, 255) : kNeonShips[shot.owner], 0.55f);
    const float tail = float(std::min(step - shot.born, 3)) * 0.7f;
    places_(shot.x, shot.y, 7, true, [&](float x, float y) {
      line(fb, x - shot.vx * tail, y - shot.vy * tail, x, y, c);
      spot(fb, x, y, kWhite);
    });
  }
  const bool wraps = step > RockGame::kIntro && step < RockGame::kOutro;
  for (int i = 0; i < ships_; i++) {
    const RockGame::Ship &ship = game_.ship(i);
    if (hidden_(ship))
      continue;
    const Rgb c = step < ship.triple && step % 10 < 5 ? blend(kNeonShips[i], kWhite, 0.6f) : kNeonShips[i];
    places_(ship.x, ship.y, 9, wraps, [&](float x, float y) {
      disc(fb, x, y, 3, kInside, 230);
      shape(fb, kShip, 4, x, y, float(ship.angle), c);
      for (int k = 0; ship.burning && k < 7; k++) {  // sparks behind it
        const uint32_t draw = hash32(seed_, uint32_t(step), uint32_t(k));
        const int angle = ship.angle + 115 + int(draw % 27);
        const float u = float(draw >> 16) / 65536, away = 4 + u * 9;
        spot(fb, x + fx::icos(angle) * away, y + fx::isin(angle) * away, blend(Rgb(255, 240, 160), Rgb(255, 60, 10), u),
             1.1f - away / 15);
      }
    });
  }
  for (int n = 0; n < game_.burst_count(); n++) {
    const RockGame::Burst &burst = game_.burst(n);
    const bool rock = burst.kind == Kind::ROCK;
    const int age = step - burst.step, life = rock ? 22 + burst.size * 6 : 42;
    if (age >= life)
      continue;
    const Rgb c = rock ? kNeonRocks[burst.size] : burst.kind == Kind::SAUCER ? kNeonSaucer : kNeonShips[burst.tint];
    const int sparks = rock ? 10 + burst.size * 8 : 34;
    const float left = 1 - float(age) / float(life), quick = rock ? 0.8f + float(burst.size) * 0.25f : 1.6f;
    const Rgb spark = dim(blend(c, kWhite, left * left * 0.8f), left * 0.8f);
    places_(burst.x + burst.vx * float(age) * 0.4f, burst.y + burst.vy * float(age) * 0.4f, 40, true, [&](float x, float y) {
      if (burst.kind == Kind::JUMP) {
        circle(fb, x, y, burst.size ? 14 - float(age) * 0.6f : float(age) * 0.8f, dim(c, left), 1.4f);
        return;
      }
      for (int i = 0; i < sparks; i++) {
        const uint32_t draw = hash32(burst.seed, uint32_t(i));
        const float v = (0.35f + 1.25f * float(draw >> 16) / 65536) * quick, cs = fx::icos(int(draw & 255)), sn = fx::isin(int(draw & 255));
        const float to = flung_at_(age) * v, from = flung_at_(std::max(0, age - 2)) * v;
        thin_line(fb, x + cs * from, y + sn * from, x + cs * to, y + sn * to, spark);
      }
      if (age < 5)  // a flash that shrinks
        disc(fb, x, y, (rock || burst.kind == Kind::SAUCER ? float(burst.size + 2) : 4.0f) * (1.7f - float(age) * 0.33f),
             blend(c, kWhite, 1 - float(age) * 0.2f));
    });
  }
  if (game_.ring().step >= 0 && game_.ring_radius() < 230)
    circle(fb, game_.ring().x, game_.ring().y, game_.ring_radius(), dim(Rgb(120, 230, 255), 1 - game_.ring_radius() / 230), 3.2f);
  draw_hud_(fb, kNeonShips, 158);
}

// ---- relief and deep: rocks in relief under one light, a planet behind ----

void MeteorsEffect::draw_sky_(fx::Fb &fb) const {
  const int step = game_.steps();
  const bool deep = style_ == Style::DEEP;
  const float far_x = deep ? game_.camera_x() : float(step) * 0.1f, far_y = deep ? game_.camera_y() : 0.0f;
  // Drawn out when the ship leaves and when it arrives.
  const float leave = float(std::max(0, step - RockGame::kOutro - 14)), arrive = float(std::max(0, RockGame::kIntro - step));
  const float shift = arrive * arrive * 0.05f - leave * leave * 0.09f;
  constexpr Rgb kStarColors[3] = {{44, 50, 84}, {92, 98, 130}, {190, 196, 220}};
  constexpr float kDepths[3] = {0.12f, 0.25f, 0.5f};
  for (int i = 0; i < kStars; i++) {
    const int near = i % 3;
    const float slide = kDepths[near] * (deep ? 1.0f : float(1 + near));
    const float x = fx::wrapf(stars_[i].x - far_x * slide + shift * float(1 + near), 256) - 32;
    const float y = fx::wrapf(stars_[i].y - far_y * slide, 80) - 8;
    const float tail = std::min(26.0f, (leave * 0.18f + arrive * 0.1f) * float(1 + near));
    if (tail < 1)
      spot(fb, x, y, kStarColors[near], near == 2 && (step + i * 11) % 90 < 5 ? 0.4f : 1.0f);
    else
      thin_line(fb, x, y, x + tail, y, dim(kStarColors[near], 0.8f));
  }
  const RockGame::Rules &rules = game_.rules();
  const float px = planet_x_ - (deep ? (far_x - float(rules.width) / 2) * 0.1f : float(step - RockGame::kSlot / 2) * 0.006f);
  const float py = planet_y_ - (deep ? (far_y - float(rules.height) / 2) * 0.1f : 0.0f);
  const int left = fx::round_js(px) - 2 * kPlanetRadius, top = fx::round_js(py) - kPlanetRadius;
  const int first = std::max(0, -left), last = std::min(kPlanetWidth, kWidth - left);
  for (int j = std::max(0, -top); j < std::min(kPlanetHeight, kHeight - top); j++) {
    if (first >= last)
      break;
    const uint8_t *from = &planet_[size_t(j) * kPlanetWidth];
    uint8_t *q = fb.data() + ((top + j) * kWidth + left + first) * 3;
    for (int i = first; i < last; i++, q += 3)
      if (from[i]) {
        const Rgb c = planet_colors_[from[i]];
        q[0] = c.r;
        q[1] = c.g;
        q[2] = c.b;
      }
  }
}

// Its map turned with it; the light stays at the top left.
void MeteorsEffect::draw_rock_(fx::Fb &fb, const RockGame::Rock &rock, float x, float y) const {
  constexpr Rgb kShade(22, 34, 66);  // the night's side, against the black of the sky
  const float r = RockGame::kRadius[rock.size] + 0.4f, scale = float(kRelief / 2) / r;
  const float cs = fx::wave(rock.angle + 64), sn = fx::wave(rock.angle);
  const int light_x = fx::round_js((cs * 0.62f + sn * 0.7f) * 256), light_y = fx::round_js((cs * 0.7f - sn * 0.62f) * 256);
  const Ground *map = &ground_[size_t(rock.shape) * kRelief * kRelief];
  const Rgb *tones = kRockTones[rock.tint];
  const int left = std::max(0, int(std::ceil(x - r))), right = std::min(kWidth - 1, int(fx::floor(x + r)));
  const int top = std::max(0, int(std::ceil(y - r))), bottom = std::min(kHeight - 1, int(fx::floor(y + r)));
  const int du = int(cs * scale * 65536), dv = int(-sn * scale * 65536);
  for (int py = top; py <= bottom; py++) {
    const float dx = float(left) - x, dy = float(py) - y;
    int u = int(((dx * cs + dy * sn) * scale + kRelief / 2 + 64) * 65536) - (64 << 16);
    int v = int(((dy * cs - dx * sn) * scale + kRelief / 2 + 64) * 65536) - (64 << 16);
    uint8_t *q = fb.data() + (py * kWidth + left) * 3;
    for (int px = left; px <= right; px++, u += du, v += dv, q += 3) {
      const int i = u >> 16, j = v >> 16;
      if (unsigned(i) >= unsigned(kRelief) || unsigned(j) >= unsigned(kRelief))
        continue;
      const Ground &ground = map[j * kRelief + i];
      if (ground.light == kNoGround)
        continue;
      const int slope = ground.x * light_x + ground.y * light_y;  // x 16384
      const int tone = (ground.light * 16 - (slope * kTones >> 6) + ((px + py) & 1 ? 64 : -64)) >> 8;
      const Rgb c = tone <= 0 && slope > 13000 ? kShade : tones[std::clamp(tone, 0, kTones - 1)];
      q[0] = c.r;
      q[1] = c.g;
      q[2] = c.b;
    }
  }
}

// Chips of the rock, then puffs of fire over them, each with its own start.
void MeteorsEffect::draw_blast_(fx::Fb &fb, const RockGame::Burst &burst) const {
  const bool rock = burst.kind == Kind::ROCK;
  const int age = game_.steps() - burst.step;
  const float t = float(age), big = rock ? float(burst.size) : 2.4f, life = 13 + big * 5;
  if (age >= 34)
    return;
  places_(burst.x + burst.vx * t * 0.5f, burst.y + burst.vy * t * 0.5f, 34, true, [&](float x, float y) {
    if (burst.kind == Kind::JUMP) {
      if (age < 16)
        circle(fb, x, y, burst.size ? 13 - t * 0.8f : t * 0.8f, dim(kBolts[burst.tint], 1 - t / 16), 1.6f);
      return;
    }
    const Rgb *tones = kRockTones[rock ? burst.tint : 1];
    const int chips = 6 + int(big * 5);
    for (int i = 0; i < chips; i++) {
      const uint32_t draw = hash32(burst.seed, uint32_t(i));
      const float away = flung_at_(age) * (0.4f + 1.1f * float(draw >> 16) / 65536) * (0.8f + big * 0.2f);
      const int px = fx::round_js(x + fx::icos(int(draw & 255)) * away), py = fx::round_js(y + fx::isin(int(draw & 255)) * away);
      const Rgb c = tones[std::max(1, 6 - (age >> 3) - i % 2)];
      put(fb, px, py, c);
      if (i % 3 == 0 && age < 22) {  // the nearer ones, two pixels wide
        put(fb, px + 1, py, c);
        put(fb, px, py + 1, tones[2]);
        put(fb, px + 1, py + 1, tones[1]);
      }
    }
    const int puffs = 3 + int(big * 2);
    for (int i = 0; i < puffs; i++) {
      const float late = float(i) * 1.1f, u = (t - late) / (life - late);
      if (u < 0 || u >= 1)
        continue;
      const uint32_t draw = hash32(burst.seed, uint32_t(i), 1);
      const float away = big * 2.3f * float(draw >> 16) / 65536 + u * 2;
      const float r = (1.6f + big * 1.5f) * (u < 0.25f ? 0.5f + u * 2 : 1.33f * (1 - u) + 0.05f);
      const float px = x + fx::icos(int(draw & 255)) * away, py = y + fx::isin(int(draw & 255)) * away;
      const int tone = std::min(5, int(u * 6.4f));
      disc(fb, px, py, r, kFire[tone]);
      if (tone < 4 && r > 1.6f)
        disc(fb, px - 0.4f, py - 0.4f, r * 0.55f, kFire[std::max(0, tone - 1)]);
    }
  });
}

// The whole world at the bottom right, a pixel for eight.
void MeteorsEffect::draw_radar_(fx::Fb &fb) const {
  const RockGame::Rules &rules = game_.rules();
  const int w = rules.width / 8 + 2, h = rules.height / 8 + 2, left = kWidth - w - 2, top = kHeight - h - 2;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      put(fb, left + x, top + y, x == 0 || y == 0 || x == w - 1 || y == h - 1 ? Rgb(26, 58, 50) : Rgb(2, 10, 9));
  const auto dot = [&](float x, float y, Rgb c, bool wide) {
    const int px = left + 1 + int(fx::wrapf(x, float(rules.width)) / 8), py = top + 1 + int(fx::wrapf(y, float(rules.height)) / 8);
    put(fb, std::min(px, left + w - 2), std::min(py, top + h - 2), c);
    if (wide)
      put(fb, std::min(px + 1, left + w - 2), std::min(py, top + h - 2), c);
  };
  for (int i = 0; i < game_.rock_count(); i++) {
    const RockGame::Rock &rock = game_.rock(i);
    dot(rock.x, rock.y, dim(kRockTones[rock.tint][5], 0.35f + float(rock.size) * 0.25f), rock.size == 2);
  }
  if (game_.saucer().here)
    dot(game_.saucer().x, game_.saucer().y, game_.steps() % 8 < 4 ? Rgb(255, 60, 60) : Rgb(90, 20, 20), true);
  for (int i = 0; i < ships_; i++)
    if (game_.ship(i).alive && game_.steps() < RockGame::kOutro)
      dot(game_.ship(i).x, game_.ship(i).y, kBolts[i], false);
}

void MeteorsEffect::draw_relief_(fx::Fb &fb) const {
  const int step = game_.steps();
  draw_sky_(fb);
  for (int i = 0; i < game_.rock_count(); i++) {
    const RockGame::Rock &rock = game_.rock(i);
    places_(rock.x, rock.y, 13, !rock.entering, [&](float x, float y) { draw_rock_(fb, rock, x, y); });
  }
  if (game_.saucer().here)
    places_(game_.saucer().x, game_.saucer().y, 9, false,
            [&](float x, float y) { saucer_sprite(fb, fx::round_js(x), fx::round_js(y), step); });
  for (int i = 0; i < game_.shot_count(); i++) {
    const RockGame::Shot &shot = game_.shot(i);
    places_(shot.x, shot.y, 5, true, [&](float x, float y) {
      if (shot.owner < 0) {
        disc(fb, x, y, 1.5f, step % 4 < 2 ? Rgb(255, 70, 90) : Rgb(255, 200, 190));
        return;
      }
      const Rgb c = kBolts[shot.owner];
      for (int k = std::min(5, (step - shot.born) * 3) - 1; k >= 0; k--)
        put(fb, fx::round_js(x - shot.vx * 0.33f * float(k)), fx::round_js(y - shot.vy * 0.33f * float(k)),
            k < 2 ? blend(c, kWhite, 0.65f) : dim(c, 1 - float(k) * 0.15f));
    });
  }
  const bool wraps = step > RockGame::kIntro && step < RockGame::kOutro;
  for (int i = 0; i < ships_; i++) {
    const RockGame::Ship &ship = game_.ship(i);
    if (hidden_(ship))
      continue;
    places_(ship.x, ship.y, 9, wraps, [&](float x, float y) {
      const float cs = fx::icos(ship.angle), sn = fx::isin(ship.angle);
      const bool upright = std::fabs(sn) > 0.7f;
      const int flame = ship.burning ? 9 + step % 3 + (step > RockGame::kOutro ? 5 : 0) : 0;
      for (int k = 4; k < flame; k++) {
        const int px = fx::round_js(x - cs * float(k)), py = fx::round_js(y - sn * float(k));
        put(fb, px, py, kFire[k < 6 ? 1 : k < 9 ? 2 : 3]);
        if (k < 7)
          put(fb, px + (upright ? 1 : 0), py + (upright ? 0 : 1), kFire[2]);
      }
      hull(fb, x, y, ship.angle, kHullColors[i]);
      if (step < ship.safe && step > RockGame::kIntro)
        circle(fb, x, y, 8, dim(kReliefShips[i], 0.4f), 1);
    });
  }
  for (int n = 0; n < game_.burst_count(); n++)
    draw_blast_(fb, game_.burst(n));
  if (game_.ring().step >= 0 && game_.ring_radius() < 230) {
    const float r = game_.ring_radius(), left = 1 - r / 230;
    places_(game_.ring().x, game_.ring().y, 400, false, [&](float x, float y) {
      circle(fb, x, y, r, dim(Rgb(150, 210, 255), left), 2.4f);
      circle(fb, x, y, r * 0.86f, dim(Rgb(60, 90, 220), left), 2);
    });
  }
  if (style_ == Style::DEEP && hud_)
    draw_radar_(fb);
  draw_hud_(fb, kReliefShips, 184);
}

void MeteorsEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) / RockGame::kStepMs;
  const uint32_t wave = uint32_t(step / RockGame::kSlot);
  const int at = int(step % RockGame::kSlot) + 1;
  if (!begun_ || wave != wave_ || at < game_.steps())
    begin_(wave);
  while (game_.steps() < at)  // one step, or the wave so far for a mirror that joins
    game_.step();
  fx::Fb fb(canvas);
  fb.fill(0);
  if (style_ == Style::ARCADE)
    draw_arcade_(fb);
  else if (style_ == Style::NEON)
    draw_neon_(fb);
  else
    draw_relief_(fb);
}

void register_meteors(Registry &registry) { registry.effects().add<MeteorsEffect>("meteors"); }

}  // namespace megazillo
