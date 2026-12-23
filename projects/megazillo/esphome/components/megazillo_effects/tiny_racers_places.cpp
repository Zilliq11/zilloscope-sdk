#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "tiny_racers_places.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "cycles.h"
#include "pen.h"
#include "tiny_racers_art.h"

namespace megazillo {
namespace tiny_racers {

using namespace zilloscope;

namespace {

// ======================= colours and noise =======================

// A colour that is still being worked out, 0 to 255 or beyond.
struct Tone {
  float r, g, b;
  constexpr Tone(float red, float green, float blue) : r(red), g(green), b(blue) {}
  constexpr Tone(Rgb c) : r(c.r), g(c.g), b(c.b) {}
};
constexpr Tone kNothing(-1, 0, 0);
bool there(const Tone &c) { return c.r >= 0; }

Tone lit(Tone c, float k) { return {c.r * k, c.g * k, c.b * k}; }
Tone blend(Tone a, Tone b, float k) { return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; }
void write(uint8_t *q, Tone c) {
  q[0] = fx::channel(c.r);
  q[1] = fx::channel(c.g);
  q[2] = fx::channel(c.b);
}
// k: 0 to 1.
void cover(uint8_t *q, Tone c, float k) { write(q, blend(Tone(q[0], q[1], q[2]), c, k)); }

float unit(float v) { return v < 0 ? 0.0f : v > 1 ? 1.0f : v; }
float square(float v) { return v * v; }
float length(float u, float v) { return std::sqrt(u * u + v * v); }
float sine(float radians) { return fx::wave(radians * fx::kUnits); }

// A draw for each pixel or cell, 0 to 1; `sort`: another one for the same place.
float noise(int x, int y, uint32_t sort = 0) {
  return float(hash32(77 + sort, uint32_t(x), uint32_t(y)) % 1000) * 0.001f;
}

// Noise that goes smoothly from a cell to the next, along a row: the cells it is between are kept from a pixel to the
// next.
class Field {
 public:
  Field(float y, uint32_t sort) : sort_(sort), row_(pen::floor(y)), down_(fx::smoothstep(y - float(row_))) {}
  float at(float x) {
    const int cell = pen::floor(x);
    if (cell != cell_ || !begun_) {
      left_ = begun_ && cell == cell_ + 1 ? right_ : corner_(cell);
      right_ = corner_(cell + 1);
      cell_ = cell;
      begun_ = true;
    }
    return left_ + (right_ - left_) * fx::smoothstep(x - float(cell));
  }

 private:
  float corner_(int cell) const {
    const float top = noise(cell, row_, sort_);
    return top + (noise(cell, row_ + 1, sort_) - top) * down_;
  }
  uint32_t sort_;
  int row_, cell_{0};
  bool begun_{false};
  float down_, left_{0}, right_{0};
};
float soft(float x, float y, uint32_t sort) { return Field(y, sort).at(x); }

// The grain of wood along a row.
class Wood {
 public:
  Wood(int y, Rgb wood, Rgb grain)
      : wide_(float(y) * (1 / 2.6f), 3), fine_(float(y) * (1 / 1.3f), 4), wood_(wood), grain_(grain) {}
  Tone at(int x) {
    const float along = float(x);
    return blend(wood_, grain_, unit(wide_.at(along * (1 / 34.0f)) * 0.75f + fine_.at(along * (1 / 9.0f)) * 0.35f));
  }

 private:
  Field wide_, fine_;
  Tone wood_, grain_;
};

// Water along a row: patches of light that bend each other. The sizes are in pixels.
class Water {
 public:
  Water(int y, float wide, float high, float bend, Rgb deep, Rgb light)
      : bend_(float(y) / bend, 6), light_(float(y) / high, 7), per_wide_(1 / wide), per_bend_(1 / bend),
        deep_tone_(deep), light_tone_(light) {}
  Tone at(int x) {
    const float along = float(x);
    const float glow = light_.at(along * per_wide_ + bend_.at(along * per_bend_) * 2);
    return blend(deep_tone_, light_tone_, unit(glow * 1.1f));
  }

 private:
  Field bend_, light_;
  float per_wide_, per_bend_;
  Tone deep_tone_, light_tone_;
};

// ======================= the things =======================

// A point of a thing, from its middle: turned with it, and as the table is, for the light, that comes from the top left
// of the picture. A thing looks to the right.
struct Spot {
  float u, v, x, y;
};
using Shape = Tone (*)(const Spot &);

// How far out of a rounded box, less than 0 inside; half its sizes, the radius of its corners.
float box(float u, float v, float wide, float high, float corner) {
  return length(std::max(std::fabs(u) - wide + corner, 0.0f), std::max(std::fabs(v) - high + corner, 0.0f)) - corner;
}
// A ball in the light, and its glint.
Tone ball(Tone c, float x, float y, float r, float shine = 1) {
  const float q = (x * x + y * y) / (r * r);
  if (q > 1)
    return kNothing;
  const float light = 0.45f + 0.62f * std::max(0.0f, (-x * 0.5f - y * 0.6f) / r + std::sqrt(1 - q) * 0.62f);
  const float glint = std::max(0.0f, 1 - length(x + r * 0.36f, y + r * 0.42f) / (r * 0.34f)) * shine;
  return blend(lit(c, light), Tone(255, 255, 255), glint * 0.9f);
}
// Metal: light and dark in turn as `turn` grows, in radians.
Tone silver(float turn) { return blend(Tone(110, 116, 132), Tone(236, 240, 250), 0.5f + 0.5f * sine(turn)); }
// A letter or a digit of 3 x 5 cells: whether the cell is inked.
bool inked(int cells, int column, int row) {
  return column >= 0 && column < 3 && row >= 0 && row < 5 && (cells >> (14 - row * 3 - column) & 1);
}

// ---- the breakfast ----

Tone plate(const Spot &p) {  // an egg and a slice of bacon
  const float q = length(p.u, p.v);
  if (q > 38)
    return kNothing;
  if (q > 26)
    return lit(std::fabs(q - 33) < 1.2f ? Tone(70, 120, 200) : Tone(238, 238, 234),
               1 - (p.x + p.y) / 54 * (q > 35 ? 0.12f : -0.14f));
  if (const Tone yolk = ball(Tone(255, 178, 20), p.x + 5, p.y - 1, 7.5f); there(yolk))
    return yolk;
  const float a = direction(p.u, p.v), egg = length(p.u + 5 + 2 * fx::wave(a * 3), p.v - 1),
              rim = 15 + 2 * fx::wave(a * 5);
  if (egg < rim)
    return egg > 13.6f ? Tone(240, 226, 190) : Tone(255, 255, 252);
  if (box(p.u - 15, p.v + 2, 4, 15, 2) < 0)
    return (pen::floor(p.u + 2 * sine(p.v / 3)) & 3) < 2 ? Tone(190, 60, 44) : Tone(250, 196, 170);
  return lit(Tone(246, 246, 242), q > 24 ? 0.82f : 0.96f);
}

Tone cup(const Spot &p) {  // on its saucer, with a swirl of milk
  const float q = length(p.u, p.v);
  if (q < 15.5f) {
    if (q > 13)
      return {250, 246, 236};
    if (q > 12)
      return {60, 30, 16};
    const float swirl = fx::wave(q * 0.9f * fx::kUnits + direction(p.u, p.v) * 2);
    return blend(Tone(112, 62, 30), Tone(222, 180, 130), unit(0.5f + swirl * 0.6f));
  }
  if (const float handle = length(p.u - 21, p.v); handle < 7.5f && handle > 4.4f)
    return {236, 230, 216};
  if (q > 30)
    return kNothing;
  return lit(Tone(232, 90, 70), (q > 27 ? 1.12f : q > 19 ? 0.92f : 0.78f) - (p.x + p.y) / 400);
}

Tone toast(const Spot &p) {  // with jam
  const float out = std::min(box(p.u, p.v + 3, 18, 15, 5), box(p.u, p.v - 8, 14, 11, 4));
  if (out > 0)
    return kNothing;
  if (out > -2.6f)
    return {150, 84, 34};
  const int column = int(p.u) >> 1, row = int(p.v) >> 1;
  if (length(p.u - 2, p.v + 1) + 3 * fx::wave(direction(p.u, p.v) * 4) < 10)
    return blend(Tone(190, 20, 50), Tone(240, 70, 80), noise(column, row));
  return blend(Tone(232, 178, 104), Tone(204, 140, 70), noise(column, row, 1));
}

Tone croissant(const Spot &p) {
  const float a = direction(p.u, p.v - 12);
  if (a > 8 && a < 120)
    return kNothing;
  const float out = std::fabs(length(p.u, p.v - 12) - 17), wide = 8.5f * fx::wave((a + 64) * 0.8f + 64);
  if (out > wide)
    return kNothing;
  const float fold = fx::wave(a * 11) > 0.7f ? 0.45f : 0.0f;
  return blend(Tone(240, 176, 84), Tone(168, 92, 32), unit(out / wide * 0.8f + fold));
}

Tone knife(const Spot &p) {
  if (p.u > 4)
    return p.u < 46 && std::fabs(p.v) < 4.4f - std::max(0.0f, p.u - 34) * 0.32f ? silver(p.v * 0.8f + 1) : kNothing;
  return p.u > -46 && std::fabs(p.v) < 2.8f ? silver(p.v * 0.9f + p.u * 0.02f) : kNothing;
}

Tone fork(const Spot &p) {
  const float v = std::fabs(p.v);
  if (p.u > 22)
    return p.u < 42 && v < 6 && pen::floor(p.v + 6.5f) % 4 < 2 ? silver(p.v + 1) : kNothing;
  if (p.u > 14)
    return v < 6 ? silver(p.v * 0.6f) : kNothing;
  return p.u > -42 && v < 2.4f ? silver(p.v * 0.9f) : kNothing;
}

Tone orange(const Spot &p) {  // half of one
  const float q = length(p.u, p.v);
  if (q > 13.5f)
    return kNothing;
  if (q > 11.6f)
    return {246, 130, 10};
  if (q > 10.4f || std::fabs(fx::wave(direction(p.u, p.v) * 4)) < 1.5f / (q + 1))
    return {255, 236, 190};
  return blend(Tone(255, 158, 30), Tone(255, 190, 70), noise(pen::floor(p.u), pen::floor(p.v)));
}

Tone bowl(const Spot &p) {  // milk and rings of cereals
  const float q = length(p.u, p.v);
  if (q > 32)
    return kNothing;
  if (q > 28)
    return lit(Tone(90, 170, 210), 1.1f - (p.x + p.y) / 130);
  if (q > 26)
    return {60, 120, 160};
  constexpr Rgb kRings[] = {{240, 80, 70}, {250, 180, 40}, {110, 200, 90}, {240, 150, 200}};
  const int column = pen::floor(p.u / 8), row = pen::floor(p.v / 8);
  const float draw = noise(column, row);
  const float ring = length(p.u - float(column * 8 + 4), p.v - float(row * 8 + 4));
  return draw < 0.6f && ring < 3.8f && ring > 1.4f && q < 24 ? Tone(kRings[int(draw * 40) & 3]) : Tone(250, 248, 240);
}

// ---- the desk ----

Tone pencil(const Spot &p) {
  const float v = std::fabs(p.v);
  if (v > 3.6f || std::fabs(p.u) > 50)
    return kNothing;
  if (p.u > 40)
    return v > 3.6f * (50 - p.u) / 10 ? kNothing : p.u > 46.5f ? Tone(40, 40, 46) : Tone(236, 200, 150);
  if (p.u < -44)
    return {240, 130, 140};
  if (p.u < -39)
    return silver(p.u * 2);
  return p.v < -1.4f ? Tone(255, 214, 70) : p.v < 1.4f ? Tone(246, 180, 30) : Tone(190, 126, 10);
}

Tone ruler(const Spot &p) {
  if (std::fabs(p.u) > 62 || std::fabs(p.v) > 7.5f)
    return kNothing;
  const int mark = pen::floor(p.u + 62), deep = mark % 10 == 0 ? 7 : mark % 5 == 0 ? 5 : 3;
  return p.v < -7.5f + float(deep) && mark % 2 == 0 ? Tone(40, 60, 70) : Tone(190, 226, 120);
}

Tone eraser(const Spot &p) {
  if (box(p.u, p.v, 14, 8, 2) > 0)
    return kNothing;
  if (p.u < -1)
    return {240, 240, 236};
  return std::fabs(p.v) < 2 && p.u > 3 && p.u < 11 ? Tone(250, 250, 255) : Tone(40, 80, 180);
}

Tone calculator(const Spot &p) {
  if (box(p.u, p.v, 20, 28, 3) > 0)
    return kNothing;
  if (box(p.u, p.v + 19, 16, 5.5f, 1) < 0)
    return p.v > -21.4f && p.v < -16 && p.u > -2 && pen::floor(p.u) % 4 < 3 ? Tone(30, 44, 34) : Tone(160, 190, 150);
  const int column = pen::floor((p.u + 18) / 9), row = pen::floor((p.v + 11) / 7.6f);
  const float u = p.u + 18 - float(column * 9), v = p.v + 11 - float(row) * 7.6f;
  if (p.v > -11 && column >= 0 && column < 4 && row < 5 && u > 1 && u < 8 && v > 1 && v < 6.6f)
    return lit(column == 3 ? Tone(250, 130, 40) : Tone(220, 220, 226), v > 5.4f ? 0.7f : 1);
  return {54, 56, 70};
}

Tone coin(const Spot &p) {
  const float q = length(p.u, p.v);
  if (q > 8.5f)
    return kNothing;
  const bool struck = std::fabs(p.u) < 1.6f && std::fabs(p.v) < 4;
  return lit(q > 7 ? Tone(250, 206, 90) : struck ? Tone(255, 230, 140) : Tone(206, 150, 50), 1 - (p.x + p.y) / 40);
}

Tone note(const Spot &p) {  // a sticky note, a few lines on it
  if (box(p.u, p.v, 19, 19, 1) > 0)
    return kNothing;
  if (p.v > -11 && p.v < 13 && pen::floor(p.v + 11) % 6 == 0 &&
      std::fabs(p.u) < (p.v > 8 ? 5.0f : 14.0f) - 4 * noise(pen::floor(p.v), 1))
    return {90, 80, 60};
  return {255, 236, 110};
}

Tone clip(const Spot &p) {
  return std::fabs(box(p.u, p.v, 10, 4.5f, 4.4f)) < 0.8f || std::fabs(box(p.u + 2, p.v, 6, 2, 2)) < 0.8f
             ? Tone(214, 60, 90)
             : kNothing;
}

// ---- the workbench ----

Tone saw(const Spot &p) {  // a round blade
  const float q = length(p.u, p.v);
  if (q > 36 || q < 4)
    return kNothing;
  const float a = direction(p.u, p.v);
  if (q > 31 && q > 31 + 5 * (1 - fx::wrapf(a * (18 / 128.0f), 1)))
    return kNothing;
  if (q < 12)
    return {190, 50, 40};
  const float groove = 1 - 0.3f * float(int(q) & 1);
  return blend(Tone(130, 136, 150), Tone(230, 234, 244),
               0.5f + 0.5f * fx::wave(a * 2 + q * 0.03f * fx::kUnits) * groove);
}

Tone wrench(const Spot &p) {
  const float u = std::fabs(p.u), v = std::fabs(p.v), jaw = length(p.u - 34, p.v), eye = length(p.u + 34, p.v);
  if (!((jaw < 11 && !(p.u > 34 && v < 4.6f)) || (eye < 9 && eye > 4.4f) || (u < 28 && v < 4)))
    return kNothing;
  return v < 1.6f && u < 22 ? Tone(120, 126, 140) : silver(p.v * 0.5f + 1);
}

Tone screwdriver(const Spot &p) {
  if (p.u < -8) {
    if (p.u <= -44 || box(p.u + 26, p.v, 18, 6.4f, 3) >= 0)
      return kNothing;
    return pen::floor(p.v + 10) % 4 < 2 ? Tone(240, 110, 20) : Tone(190, 60, 10);
  }
  return p.u < 44 && std::fabs(p.v) < (p.u > 39 ? 3.0f : 1.9f) ? silver(p.v + 0.8f) : kNothing;
}

Tone nut(const Spot &p) {
  constexpr float kSide = 256 / 6.0f;
  const float q = length(p.u, p.v);
  if (q > 9.4f || q < 4.4f)
    return kNothing;
  const float a = direction(p.u, p.v);
  if (q * fx::wave(fx::wrapf(a, kSide) - kSide / 2 + 64) > 9.4f * 0.8660254f)
    return kNothing;
  return q < 5.8f ? Tone(90, 94, 106) : silver(a * 2 / fx::kUnits);
}

Tone paint_pot(const Spot &p) {
  const float q = length(p.u, p.v);
  if (q > 26)
    return kNothing;
  if (q > 22)
    return lit(Tone(190, 196, 206), 1.1f - (p.x + p.y) / 120);
  if (q > 20.5f)
    return {100, 104, 116};
  const float swirl = 0.5f + 0.5f * fx::wave(q * 0.6f * fx::kUnits + direction(p.u, p.v) * 2);
  return blend(Tone(30, 130, 200), Tone(110, 200, 250), swirl * 0.6f);
}

Tone hammer(const Spot &p) {
  if (p.u > 30) {
    if (p.u >= 44 || std::fabs(p.v) >= 16)
      return kNothing;
    return p.v > 8 ? silver(p.u * 0.4f) : lit(Tone(92, 98, 114), p.v < -6 ? 1.3f : 1);
  }
  if (p.u <= -46 || std::fabs(p.v) >= (p.u < -26 ? 4.6f : 3.6f))
    return kNothing;
  return p.u < -20 ? Tone(200, 40, 40)
                   : blend(Tone(200, 146, 84), Tone(160, 106, 56), noise(int(p.u) >> 2, int(p.v)));
}

// ---- the billiards ----

Tone pool_ball(const Spot &p, Tone c, int number, bool striped) {
  const Tone body = ball(striped && std::fabs(p.v) > 6.4f ? Tone(250, 248, 236) : c, p.x, p.y, 12.5f);
  if (!there(body) || p.u * p.u + p.v * p.v >= 25)
    return body;
  return inked(pen::kDigits[number], pen::floor(p.u + 1.5f), pen::floor(p.v + 2.5f)) ? Tone(20, 20, 25)
                                                                                     : Tone(245, 243, 235);
}
Tone ball_one(const Spot &p) { return pool_ball(p, {236, 190, 20}, 1, false); }
Tone ball_two(const Spot &p) { return pool_ball(p, {30, 60, 190}, 2, false); }
Tone ball_three(const Spot &p) { return pool_ball(p, {214, 30, 30}, 3, false); }
Tone ball_four(const Spot &p) { return pool_ball(p, {110, 40, 150}, 4, true); }
Tone ball_five(const Spot &p) { return pool_ball(p, {240, 110, 20}, 5, true); }
Tone ball_eight(const Spot &p) { return pool_ball(p, {24, 24, 30}, 8, false); }
Tone cue_ball(const Spot &p) { return ball({250, 248, 236}, p.x, p.y, 12.5f); }

Tone cue(const Spot &p) {
  if (std::fabs(p.u) > 76 || std::fabs(p.v) > 2 + (76 - p.u) / 76 * 1.4f)
    return kNothing;
  if (p.u > 73)
    return {70, 140, 200};
  if (p.u > 69)
    return {250, 246, 230};
  if (p.u < -30)
    return pen::floor(p.u / 6) & 1 ? Tone(40, 20, 20) : Tone(80, 30, 26);
  return p.v < 0 ? Tone(236, 190, 120) : Tone(200, 144, 76);
}

Tone chalk(const Spot &p) {
  if (box(p.u, p.v, 7.5f, 7.5f, 1) > 0)
    return kNothing;
  return p.u * p.u + p.v * p.v < 4.5f * 4.5f ? Tone(70, 130, 190) : Tone(120, 190, 236);
}

Tone rack(const Spot &p) {  // the wooden triangle
  const float out = std::max(p.v, -p.v * 0.5f + std::fabs(p.u) * 0.866f);
  return out > 18 || out < 18 * 0.82f ? kNothing : Tone(150, 82, 34);
}

// ---- the bath ----

Tone duck(const Spot &p) {
  const float v = std::fabs(p.v);
  if (square(p.u - 16) + square(v - 4.4f) < 1.7f * 1.7f)
    return {20, 16, 20};
  if (p.u > 18 && v < 3.6f && p.u < 26)
    return {255, 130, 20};
  if (const Tone head = ball(Tone(255, 220, 40), p.u - 12, p.v, 8.6f, 0); there(head))
    return head;
  const float q = length((p.u + 6) / 19, p.v / 14);
  if (q > 1 && !(p.u < -18 && p.u > -27 && v < 5 + (p.u + 18) * 0.4f))
    return kNothing;
  if (square((p.u + 6) / 10) + square((v - 7.5f) / 4) < 1)
    return {240, 180, 10};
  return lit(Tone(255, 222, 50), 1.08f - q * 0.25f);
}

Tone soap(const Spot &p) {
  if (box(p.u, p.v, 19, 12, 7) > 0)
    return kNothing;
  const float hollow = box(p.u, p.v, 13, 7, 4);
  if (hollow >= 0)
    return {250, 170, 200};
  return hollow > -1.8f && hollow < -0.2f ? Tone(230, 130, 170) : Tone(255, 190, 215);
}

Tone sponge(const Spot &p) {
  if (box(p.u, p.v, 23, 15, 4) > 0)
    return kNothing;
  if (noise(int(p.u) >> 1, int(p.v) >> 1, 5) < 0.2f)
    return {190, 140, 20};
  return p.v > 9 ? Tone(40, 150, 90) : Tone(250, 212, 70);
}

Tone foam(const Spot &p) {
  constexpr struct {
    float x, y, r, tint;
  } kBubbles[] = {{0, 0, 5.55f, 0.36f},           {-4.13f, 3.78f, 4.51f, 0.16f},  {0.69f, -7.89f, 9.23f, 0.37f},
                  {5.9f, 7.7f, 5.87f, 0.97f},     {-11.03f, -1.95f, 7.18f, 0.96f}, {10.57f, -6.72f, 8.35f, 0.02f},
                  {-3.56f, 13.25f, 7.72f, 0.85f}, {-6.83f, -13.15f, 5.96f, 0.87f}, {14.88f, 5.44f, 4.76f, 0.38f},
                  {-15.53f, 6.41f, 7.74f, 0.15f}, {7.51f, -16.04f, 8.24f, 0.45f},  {5.55f, 17.72f, 8.85f, 0.45f}};
  for (const auto &bubble : kBubbles) {
    const float x = p.x - bubble.x, y = p.y - bubble.y, q = x * x + y * y, r = bubble.r;
    if (q >= r * r)
      continue;
    const bool glint = x < -r * 0.2f && y < -r * 0.2f && q > square(r * 0.4f) && q < square(r * 0.75f);
    return glint || q > square(r - 1.2f) ? Tone(255, 255, 255)
                                         : blend(Tone(206, 236, 250), Tone(250, 226, 250), bubble.tint);
  }
  return kNothing;
}

Tone bottle(const Spot &p) {
  if (p.u > 24)
    return p.u < 36 && std::fabs(p.v) < 5 ? Tone(250, 250, 250) : kNothing;
  if (box(p.u + 6, p.v, 30, 13, 8) > 0)
    return kNothing;
  if (std::fabs(p.u + 8) < 14 && std::fabs(p.v) < 9)
    return square(p.u + 8) + p.v * p.v < 36 ? Tone(255, 210, 60) : Tone(240, 250, 255);
  return lit(Tone(150, 90, 210), 1.1f - p.v / 40);
}

// ---- the pond ----

Tone lily(const Spot &p) {
  const float q = length(p.u, p.v);
  if (q > 21)
    return kNothing;
  const float a = direction(p.u, p.v);
  if (std::fabs(a) < 9.8f && q > 3)
    return kNothing;
  if (q > 19.6f)
    return {120, 190, 80};
  if (std::fabs(fx::wave(a * 4.5f)) < 1.1f / (q * 0.4f + 1))
    return {36, 110, 56};
  return blend(Tone(50, 150, 70), Tone(84, 180, 84), noise(int(p.u) >> 1, int(p.v) >> 1));
}

Tone lotus(const Spot &p) {  // a flower on its leaf
  const float q = length(p.u, p.v);
  if (q > 19)
    return kNothing;
  if (q < 3)
    return {255, 220, 90};
  const float a = direction(p.u, p.v);
  if (q < 12) {
    const float petals = fx::wave(a * 7 + 64), outer = 8.5f + 3.5f * petals;
    if (q < 6 - 3 * petals)
      return {255, 226, 238};
    if (q < outer)
      return blend(Tone(250, 150, 190), Tone(255, 200, 220), q / outer);
  }
  if (std::fabs(a - 40.7f) < 8.1f && q > 8)
    return kNothing;
  return lit(Tone(54, 150, 70), 1 - (p.x + p.y) / 160);
}

Tone frog(const Spot &p) {
  const float v = std::fabs(p.v), eye = square(p.u - 9) + square(v - 4.6f);
  if (eye < 9)
    return eye < 1.5f * 1.5f ? Tone(20, 20, 20) : Tone(250, 230, 90);
  if (square(p.u / 12) + square(p.v / 8) < 1)
    return v < 1.2f ? Tone(140, 220, 90) : ball(Tone(84, 190, 70), p.x, p.y, 13, 0.3f);
  const bool leg = square((p.u + 8) / 6.5f) + square((v - 9) / 3.4f) < 1 ||
                   square((p.u - 6) / 3) + square((v - 9.5f) / 4) < 1;
  return leg ? Tone(50, 140, 56) : kNothing;
}

Tone rock(const Spot &p) {  // with moss
  const float q = length(p.u, p.v);
  if (q > 20)
    return kNothing;
  const float a = direction(p.u, p.v);
  if (q > 16 + 2.4f * fx::wave(a * 3 + fx::kUnits) + 1.6f * fx::wave(a * 5))
    return kNothing;
  const Tone stone = lit(Tone(140, 146, 150), 1.12f - (p.x + p.y) / 40 +
                                                  0.12f * (noise(int(p.u) >> 1, int(p.v) >> 1) - 0.5f));
  return soft(p.u / 5, p.v / 5, 8) > 0.6f ? blend(stone, Tone(80, 150, 60), 0.75f) : stone;
}

struct Stem {  // from the middle to its end
  float x, y, per_square;
};
constexpr Stem stem(float x, float y) { return {x, y, 1 / (x * x + y * y)}; }
Tone reeds(const Spot &p) {
  constexpr Stem kStems[] = {stem(9.2f, 0),        stem(-12.33f, 11.3f),  stem(1.1f, -12.52f), stem(9.51f, 12.41f),
                             stem(-19.25f, -3.41f), stem(8.48f, -5.39f),   stem(-5.16f, 19.16f), stem(-7.51f, -14.47f),
                             stem(11.04f, 4.03f),  stem(-9.64f, 3.98f),   stem(3.9f, -8.33f)};
  int i = 0;
  for (const Stem &stem : kStems) {
    const float along = unit((p.u * stem.x + p.v * stem.y) * stem.per_square);
    const float q = square(p.u - stem.x * along) + square(p.v - stem.y * along);
    if (i % 3 == 0 && along > 0.62f && q < 2.4f * 2.4f)  // the ripe ones
      return {120, 70, 34};
    if (q < square(1.5f * (1.2f - along)))
      return i & 1 ? Tone(90, 170, 60) : Tone(50, 130, 50);
    i++;
  }
  return kNothing;
}

Tone leaf(const Spot &p) {
  const float v = std::fabs(p.v);
  if (p.u >= 9)
    return p.u < 12 && v < 0.8f ? Tone(150, 60, 20) : kNothing;
  if (p.u <= -10 || v >= 5.4f * fx::wave(unit((p.u + 10) / 19) * 128))
    return kNothing;
  return v < 0.8f ? Tone(150, 60, 20) : Tone(240, 140, 40);
}

Tone branch(const Spot &p) {
  if (std::fabs(p.u) > 50 || std::fabs(p.v) > 5)
    return p.u > 6 && p.u < 22 && std::fabs(p.v + 5 + (p.u - 6) * 0.6f) < 1.8f ? Tone(130, 84, 46) : kNothing;
  if (p.u > 47)
    return {220, 176, 120};
  const float bark = noise(int(p.u) >> 2, int(p.v)) - 0.5f;
  return blend(Tone(150, 100, 58), Tone(96, 60, 34), unit((p.v + 5) / 10 + bark * 0.6f));
}

Tone dragonfly(const Spot &p) {
  const float v = std::fabs(p.v);
  if (v < 1.3f && p.u > -12 && p.u < 7)
    return (int(p.u) >> 1) & 1 ? Tone(40, 190, 230) : Tone(20, 110, 190);
  if (square(p.u - 7) + p.v * p.v < 2.4f * 2.4f)
    return {200, 40, 60};
  const float long_way = square((v - 7) / 6);
  const float wing = std::min(square((p.u - 3 - v * 0.2f) / 2.2f), square((p.u + 2 + v * 0.2f) / 2.2f)) + long_way;
  return wing < 1 ? Tone(220, 244, 255) : kNothing;
}

// ---- the bedroom ----

Tone teddy(const Spot &p) {
  constexpr Rgb kFur(186, 124, 70), kPale(236, 200, 150);
  const float v = std::fabs(p.v);
  if (square(p.u - 24) + p.v * p.v < 4)
    return {40, 24, 20};
  if (square(p.u - 16) + square(v - 4.4f) < 1.5f * 1.5f)
    return {30, 20, 20};
  struct Part {
    float u, v, r;
    Rgb c;
  };
  constexpr Part kHead[] = {{23, 0, 5, kPale}, {15, 0, 12, kFur}, {8, 11, 5, kFur}};
  constexpr Part kBody[] = {{-9, 0, 15, kFur}, {-2, 17, 6.5f, kFur}, {-24, 9, 7.5f, kFur}};
  const auto part_at = [&](const Part &part) {  // on both sides, each lit from the same one
    return ball(part.c, p.u - part.u, p.v - (p.v < 0 ? -part.v : part.v), part.r, 0.25f);
  };
  for (const Part &part : kHead)
    if (const Tone c = part_at(part); there(c))
      return c;
  if (square((p.u + 9) / 7) + square(p.v / 8) < 1)
    return {232, 196, 146};
  for (const Part &part : kBody)
    if (const Tone c = part_at(part); there(c))
      return c;
  return kNothing;
}

Tone cube(const Spot &p, int letter, Tone light, Tone dark, Tone ink) {
  const float out = std::max(std::fabs(p.u), std::fabs(p.v)) - 10;
  if (out > 0)
    return kNothing;
  if (out > -2.4f)
    return p.u + p.v < 0 ? light : dark;
  return inked(letter, pen::floor((p.u + 4.5f) / 3), pen::floor((p.v + 6) / 2.4f)) ? ink : Tone(255, 244, 214);
}
Tone red_cube(const Spot &p) { return cube(p, pen::kLetters[0], {255, 120, 110}, {200, 40, 50}, {220, 60, 60}); }
Tone blue_cube(const Spot &p) { return cube(p, pen::kLetters[1], {130, 180, 255}, {40, 80, 190}, {50, 90, 210}); }

Tone beach_ball(const Spot &p) {
  constexpr Rgb kPanels[] = {{240, 60, 60}, {250, 250, 250}, {50, 120, 230}, {250, 250, 250}, {250, 200, 40},
                             {250, 250, 250}};
  const float q = length(p.u, p.v);
  if (q > 17.5f)
    return kNothing;
  const int panel = pen::floor((direction(p.u, p.v) + 128 + q * 0.03f * fx::kUnits) * (6 / 256.0f)) % 6;
  return ball(q < 3 ? Tone(250, 250, 250) : Tone(kPanels[panel]), p.x, p.y, 17.5f);
}

Tone book(const Spot &p) {  // a moon and a title
  if (box(p.u, p.v, 23, 16, 1) > 0)
    return kNothing;
  if (p.v > 13)
    return {246, 240, 224};
  if (p.u < -19)
    return {120, 30, 90};
  const float moon = square(p.u - 3) + square(p.v + 3);
  if (moon < 49)
    return moon < 25 && square(p.u - 5.5f) + square(p.v + 4.5f) > 16 ? Tone(255, 226, 110) : Tone(150, 50, 120);
  return p.v > 6 && p.v < 9 && std::fabs(p.u - 3) < 11 ? Tone(255, 210, 230) : Tone(176, 60, 140);
}

Tone slipper(const Spot &p) {
  const float u = std::fabs(p.u), v = std::fabs(p.v), wide = 7.4f + 1.6f * sine((p.u + 18) / 11);
  if (u > 19 || v > wide)
    return kNothing;
  if (u > 12 && v * v > wide * wide * (1 - square((u - 12) / 7.4f)))  // round at both ends
    return kNothing;
  if (p.u > 1)
    return square(p.u - 11) + p.v * p.v < 3.2f * 3.2f ? Tone(255, 255, 255) : lit(Tone(90, 170, 230), 1.1f - p.v / 22);
  return v > wide - 2 ? Tone(70, 140, 200) : Tone(236, 220, 200);
}

Tone toy_train(const Spot &p) {  // two cars and an engine
  const float v = std::fabs(p.v);
  if (std::fabs(p.u) > 54 || v > 8)
    return kNothing;
  const int car = pen::floor((p.u + 54) / 36);
  const float u = p.u + 54 - float(car * 36);
  if (u > 32)
    return v < 1.4f ? Tone(60, 60, 70) : kNothing;
  if (car == 2) {
    if (square(u - 24) + p.v * p.v < 3.4f * 3.4f)
      return {40, 40, 50};
    return u < 10 ? Tone(40, 90, 190) : v < 6 ? lit(Tone(230, 60, 50), 1.15f - p.v / 18) : kNothing;
  }
  const Tone paint = car ? Tone(250, 200, 50) : Tone(70, 180, 90);
  if (v > 6 || u < 2 || u > 30)
    return lit(paint, 0.8f);
  if (!car)
    return lit(paint, 1.15f);
  return noise(int(p.u) >> 2, int(p.v) >> 2) < 0.5f ? Tone(90, 60, 40) : Tone(120, 84, 56);
}

// ---- the garden ----

Tone flower_bed(const Spot &p) {
  const float q = length(p.u, p.v);
  if (q > 29.5f)
    return kNothing;
  if (q > 26)
    return pen::floor(direction(p.u, p.v) * (7 / fx::kUnits)) & 1 ? Tone(200, 196, 186) : Tone(166, 160, 152);
  constexpr Rgb kFlowers[] = {{250, 80, 110}, {255, 200, 50}, {190, 110, 240}, {255, 250, 250}};
  const int column = pen::round(p.u / 8), row = pen::round(p.v / 8);
  const float x = p.u - float(column * 8) - (noise(column, row) - 0.5f) * 3;
  const float y = p.v - float(row * 8) - (noise(row, column) - 0.5f) * 3, away = x * x + y * y;
  if (away < 1.4f * 1.4f)
    return {120, 70, 20};
  if (away < 3.6f * 3.6f && column * column + row * row < 12 &&
      away < square(2.6f + fx::wave(direction(x, y) * 5 + 64)))
    return kFlowers[hash32(uint32_t(column + 50), uint32_t(row + 50)) & 3];
  return noise(int(p.u) >> 1, int(p.v) >> 1, 3) < 0.6f ? Tone(50, 120, 46) : Tone(84, 56, 38);
}

Tone gnome(const Spot &p) {
  if (p.u * p.u + p.v * p.v < 7.4f * 7.4f)
    return lit(Tone(230, 40, 40), 1.25f - length(p.u + 3, p.v) * 0.075f);
  if (square((p.u - 7) / 7) + square(p.v / 6.4f) < 1)
    return {246, 246, 246};
  return square(p.u / 9) + square(p.v / 12.5f) < 1 ? Tone(50, 90, 190) : kNothing;
}

Tone watering_can(const Spot &p) {
  const float q = length(p.u + 6, p.v), v = std::fabs(p.v);
  if (q < 13.5f) {
    if (q > 11.5f)
      return {90, 200, 160};
    if (q > 10.4f)
      return {20, 100, 80};
    return blend(Tone(40, 110, 170), Tone(100, 180, 220), noise(int(p.u) >> 2, int(p.v) >> 1));
  }
  if (p.u > 6 && p.u < 26 && v < 2.2f)
    return {60, 170, 130};
  if (square((p.u - 27) / 3) + square(p.v / 6.4f) < 1)
    return pen::floor(p.v) & 1 ? Tone(30, 120, 90) : Tone(110, 220, 180);
  const float handle = length(p.u + 18, p.v);
  return handle < 10 && handle > 7.4f ? Tone(50, 150, 116) : kNothing;
}

Tone hose(const Spot &p) {  // rolled up, one end loose
  const float q = length(p.u, p.v);
  if (q < 7 || q > 27)
    return p.u > 0 && p.u < 29 && std::fabs(p.v - 26) < 1.8f ? Tone(60, 180, 60) : kNothing;
  const float across = fx::wrapf((q - 7 + direction(p.u, p.v) * (5 / 256.0f)) / 5, 1);
  return across < 0.72f ? lit(Tone(70, 190, 70), 1.25f - std::fabs(across - 0.3f) * 1.2f) : kNothing;
}

Tone bush(const Spot &p) {
  const float q = length(p.u, p.v);
  if (q > 25.6f)
    return kNothing;
  if (q > 18.4f) {
    const float a = direction(p.u, p.v);
    if (q > 22 + 2.2f * fx::wave(a * 7) + 1.4f * fx::wave(a * 11 + fx::kUnits))
      return kNothing;
  }
  const float leaves = soft(p.u / 3, p.v / 3, 6);
  if (leaves > 0.84f)
    return {255, 130, 170};
  return blend(Tone(20, 80, 36), Tone(120, 200, 80), unit(0.72f - (p.x + p.y) / 70 + (leaves - 0.5f) * 0.7f));
}

Tone picnic(const Spot &p) {  // a cloth, a basket, a plate
  if (box(p.u, p.v, 34, 24, 1) > 0)
    return kNothing;
  if (const float basket = box(p.u - 14, p.v + 6, 10, 7, 2); basket < 0)
    return basket > -1.6f                                              ? Tone(120, 74, 34)
           : (pen::floor(p.u / 2) + pen::floor(p.v / 2)) & 1 ? Tone(206, 150, 84)
                                                                       : Tone(170, 114, 58);
  if (const float dish = square(p.u + 14) + square(p.v - 6); dish < 64)
    return dish < 4.6f * 4.6f ? Tone(120, 200, 70) : Tone(250, 250, 250);
  constexpr Rgb kChecks[] = {{250, 250, 246}, {150, 190, 240}, {60, 110, 210}};
  return kChecks[(pen::floor(p.u / 5) & 1) + (pen::floor(p.v / 5) & 1)];
}

Tone mushroom(const Spot &p) {
  if (p.u * p.u + p.v * p.v > 9.5f * 9.5f)
    return kNothing;
  constexpr Point kDots[] = {{-3, -3}, {4, 1}, {-1, 6}, {2, -7}};
  for (const Point &dot : kDots)
    if (square(p.u - dot.x) + square(p.v - dot.y) < 1.8f * 1.8f)
      return {255, 255, 250};
  return ball(Tone(226, 50, 40), p.x, p.y, 9.5f, 0.3f);
}

// ---- what lies where ----

enum Kind : uint8_t {
  PLATE, CUP, TOAST, CROISSANT, KNIFE, FORK, ORANGE, BOWL,
  PENCIL, RULER, ERASER, CALCULATOR, COIN, NOTE, CLIP,
  SAW, WRENCH, SCREWDRIVER, NUT, PAINT_POT, HAMMER,
  BALL_ONE, BALL_TWO, BALL_THREE, BALL_FOUR, BALL_FIVE, BALL_EIGHT, CUE_BALL, CUE, CHALK, RACK,
  DUCK, SOAP, SPONGE, FOAM, BOTTLE,
  LILY, LOTUS, FROG, ROCK, REEDS, LEAF, BRANCH, DRAGONFLY,
  TEDDY, RED_CUBE, BLUE_CUBE, BEACH_BALL, BOOK, SLIPPER, TOY_TRAIN,
  FLOWER_BED, GNOME, WATERING_CAN, HOSE, BUSH, PICNIC, MUSHROOM,
  kKindCount
};
struct ThingKind {
  Shape shape;
  float wide, high;  // from its middle to its farthest point, along it and across it
  float reach;       // and in any direction
  int above;         // the length of its shadow, in pixels
  int work;          // to paint a pixel of it, in pixels of the table (Table::Work)
};
constexpr int kLongestShadow = 11;
constexpr ThingKind kKinds[] = {
    {plate, 38, 38, 38, 5, 5}, {cup, 30, 30, 30, 4, 3}, {toast, 18, 19, 23.4f, 4, 5},
    {croissant, 20.6f, 15.8f, 23.8f, 5, 5}, {knife, 46, 4.4f, 46.2f, 2, 3}, {fork, 42, 6, 42.4f, 2, 2},
    {orange, 13.5f, 13.5f, 13.5f, 3, 4}, {bowl, 32, 32, 32, 6, 4},
    {pencil, 50, 3.6f, 50.2f, 3, 2}, {ruler, 62, 7.5f, 62.5f, 2, 2}, {eraser, 14, 8, 15.5f, 5, 2},
    {calculator, 20, 28, 33.3f, 5, 4}, {coin, 8.5f, 8.5f, 8.5f, 2, 3}, {note, 19, 19, 26.5f, 1, 3},
    {clip, 10.8f, 5.3f, 10.9f, 1, 3},
    {saw, 36, 36, 36, 4, 4}, {wrench, 44, 11, 44.2f, 4, 2}, {screwdriver, 44, 6.4f, 44.2f, 4, 2},
    {nut, 9.4f, 8.2f, 9.5f, 4, 4}, {paint_pot, 26, 26, 26, 7, 3}, {hammer, 46, 16, 46.9f, 5, 2},
    {ball_one, 12.5f, 12.5f, 12.5f, 5, 3}, {ball_two, 12.5f, 12.5f, 12.5f, 5, 3},
    {ball_three, 12.5f, 12.5f, 12.5f, 5, 3}, {ball_four, 12.5f, 12.5f, 12.5f, 5, 3},
    {ball_five, 12.5f, 12.5f, 12.5f, 5, 3}, {ball_eight, 12.5f, 12.5f, 12.5f, 5, 4},
    {cue_ball, 12.5f, 12.5f, 12.5f, 5, 3}, {cue, 76, 4.9f, 76.2f, 3, 2}, {chalk, 7.5f, 7.5f, 10.3f, 5, 2},
    {rack, 31.2f, 36, 36.1f, 5, 2},
    {duck, 27, 14, 27, 7, 3}, {soap, 19, 12, 20.1f, 5, 3}, {sponge, 23, 15, 26, 6, 4},
    {foam, 26.6f, 26.6f, 27.5f, 3, 4}, {bottle, 36, 13, 36.5f, 7, 2},
    {lily, 21, 21, 21, 2, 5}, {lotus, 19, 19, 19, 4, 4}, {frog, 14.6f, 13.6f, 17.5f, 5, 2},
    {rock, 19.4f, 17.6f, 20, 7, 8}, {reeds, 19.6f, 21.6f, 22.3f, 9, 6}, {leaf, 12, 5.4f, 12.1f, 1, 2},
    {branch, 50, 16.4f, 50.3f, 4, 2}, {dragonfly, 12, 13, 14.3f, 6, 2},
    {teddy, 31.6f, 23.6f, 33.2f, 9, 7}, {red_cube, 10, 10, 14.2f, 8, 3}, {blue_cube, 10, 10, 14.2f, 8, 3},
    {beach_ball, 17.5f, 17.5f, 17.5f, 10, 5}, {book, 23, 16, 27.7f, 4, 2}, {slipper, 19, 9, 19.2f, 6, 3},
    {toy_train, 54, 8, 54.6f, 6, 3},
    {flower_bed, 29.5f, 29.5f, 29.5f, 4, 8}, {gnome, 14, 12.5f, 14.1f, 10, 2}, {watering_can, 30, 13.5f, 30.1f, 9, 2},
    {hose, 29, 27.8f, 40.3f, 3, 3}, {bush, 25.6f, 25.6f, 25.6f, 11, 7}, {picnic, 34, 24, 41.3f, 1, 4},
    {mushroom, 9.5f, 9.5f, 9.5f, 6, 3},
};
static_assert(sizeof(kKinds) / sizeof(kKinds[0]) == kKindCount, "a line for every kind of thing");

// The room that a thing takes: what is within `round` of a segment along it, `half` on each side of its middle, and for
// some a part that sticks out, a disc.
struct Room {
  float half, round;
  float u, v, r;
};
Room room_of(int index) {
  const ThingKind &kind = kKinds[index];
  switch (index) {
    case WRENCH:
      return {34, 11.2f, 0, 0, 0};
    case HAMMER:
      return {41, 5, 37, 0, 17.6f};
    case BRANCH:
      return {45, 7.2f, 15, -10, 9};
    default:
      if (kind.wide > 1.6f * kind.high)
        return {kind.wide - 0.6f * kind.high, 1.17f * kind.high, 0, 0, 0};  // its corners too
      return {0, kind.reach, 0, 0, 0};
  }
}

// The things of a table: the large ones first, then the small ones, twice when there is room.
struct Lot {
  const uint8_t *kinds;
  int count;
};
template<size_t N> constexpr Lot lot(const uint8_t (&kinds)[N]) { return {kinds, int(N)}; }
constexpr uint8_t kLargeBreakfast[] = {PLATE, BOWL, CUP, PLATE, CUP};
constexpr uint8_t kSmallBreakfast[] = {TOAST, CROISSANT, ORANGE, KNIFE, FORK, ORANGE, TOAST, CROISSANT, ORANGE, ORANGE};
constexpr uint8_t kLargeDesk[] = {CALCULATOR, NOTE, CUP, NOTE, CALCULATOR};
constexpr uint8_t kSmallDesk[] = {PENCIL, RULER, ERASER, COIN, CLIP, COIN, PENCIL, CLIP, ERASER, COIN, CLIP};
constexpr uint8_t kLargeWorkbench[] = {SAW, PAINT_POT, SAW, PAINT_POT};
constexpr uint8_t kSmallWorkbench[] = {WRENCH, HAMMER, SCREWDRIVER, NUT, NUT, SCREWDRIVER, WRENCH, NUT, NUT, NUT};
constexpr uint8_t kLargeBilliards[] = {RACK, BALL_ONE, BALL_TWO, BALL_THREE, BALL_EIGHT, CUE_BALL};
constexpr uint8_t kSmallBilliards[] = {BALL_FOUR, BALL_FIVE, CUE,        CHALK,     BALL_TWO,
                                       CHALK,     BALL_ONE,  BALL_THREE, BALL_FOUR, BALL_FIVE};
constexpr uint8_t kLargeBath[] = {DUCK, BOTTLE, DUCK, SPONGE, FOAM};
constexpr uint8_t kSmallBath[] = {SOAP, FOAM, FOAM, SOAP, FOAM, FOAM, FOAM};
constexpr uint8_t kLargePond[] = {LILY, ROCK, LOTUS, REEDS, LILY, ROCK};
constexpr uint8_t kSmallPond[] = {BRANCH, FROG, LOTUS, LEAF, DRAGONFLY, REEDS, LEAF, FROG, LEAF, LILY};
constexpr uint8_t kLargeBedroom[] = {TEDDY, BEACH_BALL, BOOK, TEDDY, BEACH_BALL};
constexpr uint8_t kSmallBedroom[] = {TOY_TRAIN, RED_CUBE, SLIPPER, BLUE_CUBE, PENCIL,
                                     SLIPPER,   RED_CUBE, BOOK,    BLUE_CUBE, RED_CUBE};
constexpr uint8_t kLargeGarden[] = {BUSH, FLOWER_BED, PICNIC, WATERING_CAN, BUSH, HOSE};
constexpr uint8_t kSmallGarden[] = {GNOME, MUSHROOM, FLOWER_BED, MUSHROOM, GNOME, BUSH, MUSHROOM, LEAF, LEAF};
struct Lots {
  Lot large, small;
};
constexpr Lots kLots[] = {
    {lot(kLargeBreakfast), lot(kSmallBreakfast)}, {lot(kLargeDesk), lot(kSmallDesk)},
    {lot(kLargeWorkbench), lot(kSmallWorkbench)}, {lot(kLargeBilliards), lot(kSmallBilliards)},
    {lot(kLargeBath), lot(kSmallBath)},           {lot(kLargePond), lot(kSmallPond)},
    {lot(kLargeBedroom), lot(kSmallBedroom)},     {lot(kLargeGarden), lot(kSmallGarden)},
};
static_assert(sizeof(kLots) / sizeof(kLots[0]) == kPlaceCount, "the things of every place");
constexpr bool lots_fit() {
  for (const Lots &lots : kLots)
    if (lots.large.count + 2 * lots.small.count > Table::kMostThings)
      return false;
  return true;
}
static_assert(lots_fit(), "a table has room for all its things");

// ---- beside the road ----

// What marks its sides in some places: small rings of cereal, buoys, balloons.
struct FleckKind {
  float apart;   // pixels along the road from one to the next
  float radius;  // of a ring, a buoy or a balloon
  int above;     // how far its shadow falls, in pixels
  float dark;    // that shadow
};
constexpr FleckKind kCereal{9, 3.5f, 1, 0.42f}, kBuoy{15, 3.2f, 1, 0.42f}, kBalloon{22, 3.9f, 7, 0.26f};
constexpr const FleckKind *kFlecks[] = {&kCereal, nullptr, nullptr, nullptr, &kBuoy, &kBuoy, &kBalloon, &kBalloon};
static_assert(sizeof(kFlecks) / sizeof(kFlecks[0]) == kPlaceCount, "the sides of the road of every place");

Tone fleck(const FleckKind &kind, Tone c, float x, float y) {
  if (&kind != &kCereal)
    return ball(c, x, y, kind.radius, &kind == &kBuoy ? 0.6f : 0.9f);
  const float q = x * x + y * y;
  return q < 3.5f * 3.5f && q > 1.1f * 1.1f ? lit(c, 1.1f - (x + y) * 0.07f) : kNothing;
}

constexpr Rgb kShadow(8, 6, 20);

int floor_third(int v) { return v >= 0 ? v / 3 : -((2 - v) / 3); }

// A pixel of a thing in three bytes: 7, 7 and 6 bits of colour, and in the low bits left, how many of its nine points
// the thing covers.
void pack(uint8_t *q, Tone c, int points) {
  q[0] = uint8_t((std::min(254, fx::channel(c.r) + 1) & 0xFE) | points >> 3);
  q[1] = uint8_t((std::min(254, fx::channel(c.g) + 1) & 0xFE) | (points >> 2 & 1));
  q[2] = uint8_t((std::min(252, fx::channel(c.b) + 2) & 0xFC) | (points & 3));
}
int points_of(const uint8_t *q) { return (q[0] & 1) << 3 | (q[1] & 1) << 2 | (q[2] & 3); }

constexpr int kNinths[] = {0, 28, 57, 85, 114, 142, 171, 199, 228, 256};  // in 256ths

}  // namespace

// ======================= a table made ready =======================

void Table::begin(Place place, uint32_t draw, Shelf &shelf, int end) {
  place_ = place;
  draw_ = draw;
  shelf_ = &shelf;
  end_ = end;
  shelf.clear(end);
  part_ = thing_count_ = row_count_ = fleck_count_ = 0;
  brushed_thing_ = -1;
}

void Table::prepare() {
  if (ready())
    return;
  const int part = part_++;
  work_.spent += part < kThingsPart ? 350 : 100;
  if (part < Circuit::kParts) {
    circuit_.begin(place_, draw_, part);
    if (part == Circuit::kParts - 1)
      rng_ = circuit_.draws();
    return;
  }
  if (part < kThingsPart) {
    lay_flecks_(part - Circuit::kParts);
    return;
  }
  const Lots &lots = kLots[place_];
  int i = part - kThingsPart;
  if (i < lots.large.count) {
    lay_thing_(lots.large.kinds[i], 160);
    return;
  }
  i -= lots.large.count;
  if (i < 2 * lots.small.count)
    lay_thing_(lots.small.kinds[i % lots.small.count], i < lots.small.count ? 120 : 90);
}

// Where there is room for it, if there is.
void Table::lay_thing_(int index, int tries) {
  const ThingKind &kind = kKinds[index];
  const Room room = room_of(index);
  Thing &thing = things_[thing_count_];
  thing.kind = uint8_t(index);
  thing.half = room.half;
  thing.round = room.round;
  thing.knob = room.r;
  if (room.half > 0)
    tries *= 3;  // a long one finds its room less often
  for (; tries > 0; tries--) {
    thing.x = float(rng_.below(Circuit::kWide));
    thing.y = float(rng_.below(Circuit::kHigh));
    const float angle = float(rng_.below(628)) * (0.01f * fx::kUnits), c = fx::wave(angle + 64), s = fx::wave(angle);
    thing.ahead_x = c;
    thing.ahead_y = s;
    thing.knob_x = thing.x + room.u * c - room.v * s;
    thing.knob_y = thing.y + room.u * s + room.v * c;
    if (!fits_(thing))
      continue;
    const float across = std::min(kind.reach, std::fabs(c) * kind.wide + std::fabs(s) * kind.high);
    const float down = std::min(kind.reach, std::fabs(s) * kind.wide + std::fabs(c) * kind.high);
    thing.box = {pen::floor(thing.x - across), pen::floor(thing.y - down), pen::ceil(thing.x + across),
                 pen::ceil(thing.y + down)};
    if (row_count_ + thing.rows() > kMostRows)
      return;
    thing.first_row = row_count_;
    thing.painted = 0;
    row_count_ += thing.rows();
    thing_count_++;
    return;
  }
}

// Away from the road and from the other things; a long one, all of it on the table.
bool Table::fits_(const Thing &thing) const {
  constexpr float kStep = 9, kBeside = 3, kBetween = 2;  // pixels
  const auto free_at = [&](float x, float y, float round) {
    if (circuit_.off(x, y).away < Circuit::kRoad + kBeside + round)
      return false;
    for (int i = 0; i < thing_count_; i++) {
      const Thing &other = things_[i];
      const float dx = x - other.x, dy = y - other.y;
      const float along = std::clamp(dx * other.ahead_x + dy * other.ahead_y, -other.half, other.half);
      if (square(dx - other.ahead_x * along) + square(dy - other.ahead_y * along) <
          square(other.round + round + kBetween))
        return false;
      if (other.knob > 0 &&
          square(x - other.knob_x) + square(y - other.knob_y) < square(other.knob + round + kBetween))
        return false;
    }
    return true;
  };
  if (thing.half > 0) {
    const float x = std::fabs(thing.ahead_x) * thing.half + 4, y = std::fabs(thing.ahead_y) * thing.half + 4;
    if (thing.x < x || thing.y < y || thing.x > Circuit::kWide - x || thing.y > Circuit::kHigh - y)
      return false;
  }
  if (thing.knob > 0 && !free_at(thing.knob_x, thing.knob_y, thing.knob))
    return false;
  const int last = thing.half > 0 ? int(2 * thing.half / kStep) + 1 : 0;
  for (int i = 0; i <= last; i++) {
    const float along = last ? thing.half * (2 * float(i) / float(last) - 1) : 0;
    if (!free_at(thing.x + thing.ahead_x * along, thing.y + thing.ahead_y * along, thing.round))
      return false;
  }
  return true;
}

// Along one side of the road, 0 or 1.
void Table::lay_flecks_(int side) {
  const FleckKind *kind = kFlecks[place_];
  if (!kind)
    return;
  const PlaceColors &colors = kPlaceColors[place_];
  if (side == 0) {
    std::memset(stamps_, 0, sizeof(stamps_));
    for (int stamp = 0; stamp < colors.mark_count; stamp++)
      for (int j = 0; j < kStamp; j++)
        for (int i = 0; i < kStamp; i++) {
          const float x = (float(i) + 0.5f) / kGrain - 4, y = (float(j) + 0.5f) / kGrain - 4;
          if (const Tone c = fleck(*kind, colors.marks[stamp], x, y); there(c))
            write(stamps_[stamp][j][i], c);
        }
  }
  const int n = pen::round(float(circuit_.count()) * Circuit::kApart / kind->apart);
  Point last{-99, -99};
  for (int k = 0; k < n && fleck_count_ < kMostFlecks; k++) {
    const Point p = circuit_.at(float(k * circuit_.count()) / float(n), side ? Circuit::kRoad : -Circuit::kRoad);
    // Inside a bend they come closer, or fall on the road: those are left out.
    if (length(p.x - last.x, p.y - last.y) < kind->apart * 0.62f || p.x < 0 || p.y < 0 || p.x > Circuit::kWide ||
        p.y > Circuit::kHigh || circuit_.off(p.x, p.y).away < Circuit::kRoad - 1.4f)
      continue;
    last = p;
    flecks_[fleck_count_++] = {int16_t(pen::round(p.x * kGrain)), int16_t(pen::round(p.y * kGrain)),
                               uint8_t((k + side) % colors.mark_count)};
  }
}

// ======================= the things, painted once =======================

bool Table::brush(const Area &picture, float from, int most_ahead) {
  while (brushed_thing_ < 0 || things_[brushed_thing_].painted == things_[brushed_thing_].rows()) {
    brushed_thing_ = next_thing_(picture, from, most_ahead);
    if (brushed_thing_ < 0)
      return false;
  }
  brush_row_(things_[brushed_thing_]);
  return true;
}

// The first one to come into the picture as it follows the road, among those that are not painted; -1 when none does.
int Table::next_thing_(const Area &picture, float from, int most_ahead) const {
  int left[kMostThings], left_count = 0;
  for (int i = 0; i < thing_count_; i++)
    if (things_[i].painted < things_[i].rows())
      left[left_count++] = i;
  const auto seen = [&](const Area &area) {
    for (int i = 0; i < left_count; i++) {
      const Area &box = things_[left[i]].box;
      if (box.x0 < area.x1 && box.y0 < area.y1 && box.x1 + kLongestShadow > area.x0 &&
          box.y1 + kLongestShadow > area.y0)
        return left[i];
    }
    return -1;
  };
  if (!left_count)
    return -1;
  if (const int thing = seen(picture); thing >= 0)
    return thing;
  for (int ahead = 4; ahead <= most_ahead; ahead += 4) {
    const Point eye = circuit_.at(from + float(ahead));
    const int x = std::clamp(int(eye.x) - kPictureWide / 2, 0, Circuit::kWide - kPictureWide);
    const int y = std::clamp(int(eye.y) - kPictureHigh / 2, 0, Circuit::kHigh - kPictureHigh);
    if (const int thing = seen({x, y, x + kPictureWide, y + kPictureHigh}); thing >= 0)
      return thing;
  }
  return most_ahead < circuit_.count() ? -1 : left[0];  // the picture does not go near that one
}

void Table::finish_(Thing &thing) {
  while (thing.painted < thing.rows())
    brush_row_(thing);
}

// The next row of a thing: nine points a pixel, those that the thing covers give the pixel its colour.
void Table::brush_row_(Thing &thing) {
  const ThingKind &kind = kKinds[thing.kind];
  const int y = thing.box.y0 + thing.painted;
  Row &row = rows_[thing.first_row + thing.painted++];
  row = {};
  // The columns that it may cover: those of its circle, and between its four sides.
  const float down = float(y) + 0.5f - thing.y, c = thing.ahead_x, s = thing.ahead_y;
  const float nearest = std::max(0.0f, std::fabs(down) - 0.5f), circle = kind.reach * kind.reach - nearest * nearest;
  if (circle <= 0)
    return;
  float left = -std::sqrt(circle) - 0.5f, right = -left;
  const auto between = [&](float slope, float at, float most) {  // where |slope * x + at| < most
    if (std::fabs(slope) < 0.02f)
      return;
    const float middle = -at / slope, half = most / std::fabs(slope);
    left = std::max(left, middle - half);
    right = std::min(right, middle + half);
  };
  between(c, down * s, kind.wide + 0.7f);
  between(-s, down * c, kind.high + 0.7f);
  const int first = std::max(pen::floor(thing.x + left), thing.box.x0);
  const int last = std::min(pen::ceil(thing.x + right), thing.box.x1);

  constexpr int kWidest = 160;
  uint8_t pixels[kWidest * 3];
  int from = -1, to = 0;
  for (int x = first; x < last && x - first < kWidest; x++) {
    Tone sum(0, 0, 0);
    int points = 0;
    for (int j = 0; j < kGrain; j++)
      for (int i = 0; i < kGrain; i++) {
        const float dx = float(x) + (float(i) + 0.5f) / kGrain - thing.x;
        const float dy = float(y) + (float(j) + 0.5f) / kGrain - thing.y;
        const Tone tone = kind.shape({dx * c + dy * s, dy * c - dx * s, dx, dy});
        if (!there(tone))
          continue;
        sum = {sum.r + tone.r, sum.g + tone.g, sum.b + tone.b};
        points++;
      }
    uint8_t *q = pixels + (x - first) * 3;
    q[0] = q[1] = q[2] = 0;
    if (!points)
      continue;
    pack(q, lit(sum, 1 / float(points)), points);
    if (from < 0)
      from = x;
    to = x + 1;
  }
  if (last > first) {
    work_.brushed += last - first;
    work_.spent += (last - first) * kind.work;
  }
  if (from < 0)
    return;
  const int place = shelf_->take(end_, (to - from) * 3);
  if (place < 0)
    return;
  std::memcpy(shelf_->at(place), pixels + (from - first) * 3, size_t(to - from) * 3);
  row = {int16_t(from), int16_t(to - from), place};
}

// ======================= an area of the picture =======================

void Table::paint(const Area &area, uint8_t *picture) {
  if (area.x0 >= area.x1 || area.y0 >= area.y1)
    return;
  uint8_t near[kMostThings];
  int near_count = 0;
  for (int i = 0; i < thing_count_; i++) {
    Thing &thing = things_[i];
    const int above = kKinds[thing.kind].above;
    if (thing.box.x0 >= area.x1 || thing.box.y0 >= area.y1 || thing.box.x1 + above <= area.x0 ||
        thing.box.y1 + above <= area.y0)
      continue;
    finish_(thing);
    near[near_count++] = uint8_t(i);
  }
  uint16_t flecks[kMostFlecks];
  int fleck_count = 0;
  const FleckKind *kind = kFlecks[place_];
  for (int i = 0; i < fleck_count_; i++) {
    constexpr int kReach = 5;
    const int x = flecks_[i].x / kGrain, y = flecks_[i].y / kGrain;
    if (x + kReach + kind->above >= area.x0 && x - kReach < area.x1 && y + kReach + kind->above >= area.y0 &&
        y - kReach < area.y1)
      flecks[fleck_count++] = uint16_t(i);
  }

  uint8_t line[kPictureWide * 3];
  for (int y = area.y0; y < area.y1; y++) {
    draw_surface_(y, area.x0, area.x1, line);
    draw_spills_(y, area.x0, area.x1, line);
    draw_start_(y, area.x0, area.x1, line);
    draw_ramp_(y, area.x0, area.x1, line);
    for (int i = 0; i < near_count; i++)
      draw_thing_(things_[near[i]], y, area.x0, area.x1, line);
    for (const bool shadow : {true, false})
      for (int i = 0; i < fleck_count; i++)
        draw_fleck_(flecks_[flecks[i]], shadow, y, area.x0, area.x1, line);
    uint8_t *row = picture + y % kPictureHigh * kPictureWide * 3;
    const int column = area.x0 % kPictureWide, wide = area.x1 - area.x0, first = std::min(wide, kPictureWide - column);
    std::memcpy(row + column * 3, line, size_t(first) * 3);
    std::memcpy(row, line + first * 3, size_t(wide - first) * 3);
  }
  const int pixels = (area.x1 - area.x0) * (area.y1 - area.y0);
  work_.laid += pixels;
  work_.spent += pixels;
}

// ---- the surfaces ----

void Table::draw_surface_(int y, int x0, int x1, uint8_t *line) const {
  uint8_t road[kPictureWide];     // Circuit::kOn, Circuit::kEdge
  float along[kPictureWide];
  uint8_t *q = line;
  const int from_side = std::min(y, Circuit::kHigh - 1 - y);  // of the table
  const auto side_of = [&](int x) { return std::min({x, Circuit::kWide - 1 - x, from_side}); };
  switch (place_) {
    case BREAKFAST: {
      const auto &colors = kBreakfastColors;
      circuit_.row(y, x0, x1, 0, road, along);
      Rgb tones[2][3][2];
      const Rgb checks[] = {colors.white, colors.stripe, colors.cross};
      for (int check = 0; check < 3; check++)
        for (int thread = 0; thread < 2; thread++) {
          const Rgb cloth = pen::scaled(checks[check], 0.95f + 0.08f * float(thread));
          tones[0][check][thread] = cloth;
          tones[1][check][thread] = pen::mixed(cloth, colors.road, 0.66f);
        }
      for (int x = x0; x < x1; x++, q += 3)
        Pen::write(q, tones[road[x - x0] & Circuit::kOn][(x / 10 & 1) + (y / 10 & 1)][(x ^ y) & 1]);
      break;
    }
    case DESK: {
      const auto &colors = kDeskColors;
      circuit_.row(y, x0, x1, 2, road, along);
      Wood wood(y, colors.wood, colors.grain);
      for (int x = x0; x < x1; x++, q += 3) {
        const uint8_t kind = road[x - x0];
        if (!(kind & Circuit::kOn))
          write(q, wood.at(x));
        else if (kind & Circuit::kEdge)
          Pen::write(q, pen::floor(along[x - x0] / 8) & 1 ? colors.kerb : colors.kerb_white);
        else
          Pen::write(q, x % 8 == 0 || y % 8 == 0 ? colors.squares : colors.paper);
      }
      break;
    }
    case WORKBENCH: {
      constexpr int kPlank = 34;
      const auto &colors = kWorkbenchColors;
      const int plank = y / kPlank, down = y % kPlank;
      circuit_.row(y, x0, x1, 1.6f, road, along);
      Wood wood(y, colors.wood, colors.grain);
      for (int x = x0; x < x1; x++, q += 3) {
        const int nail = (x + plank * 47) % 120 - 8;
        const uint8_t kind = road[x - x0];
        if (nail * nail + (down - 6) * (down - 6) < 4)
          Pen::write(q, colors.nail);
        else if (kind & Circuit::kEdge && noise(x >> 1, y >> 1) < 0.86f && fx::wrapf(along[x - x0], 26) < 18)
          Pen::write(q, colors.paint);
        else {
          const Tone c = down < 2 ? Tone(colors.gap) : wood.at(x + plank * 90);
          write(q, kind & Circuit::kOn ? lit(c, 0.8f + 0.1f * noise(x, y, 2)) : c);
        }
      }
      break;
    }
    case BILLIARDS: {
      const auto &colors = kBilliardsColors;
      circuit_.row(y, x0, x1, 1.1f, road, along);
      Field worn(float(y) / 40, 0);
      Wood wood(y, colors.wood, colors.grain);
      for (int x = x0; x < x1; x++, q += 3) {
        const int side = side_of(x);
        const uint8_t kind = road[x - x0];
        if (side < 5) {
          if (side == 4)
            Pen::write(q, colors.cushion);
          else
            write(q, wood.at(x));
        } else if (kind & Circuit::kEdge && noise(x >> 1, y >> 1) < 0.9f) {
          Pen::write(q, colors.chalk);
        } else {
          const float light = 0.92f + 0.14f * noise(x, y) + 0.08f * worn.at(float(x) / 40);
          write(q, lit(colors.cloth, kind & Circuit::kOn ? light * 1.16f : light));
        }
      }
      break;
    }
    case BATH: {
      const auto &colors = kBathColors;
      circuit_.row(y, x0, x1, 0, road, along);
      Water water(y, 13, 9, 20, colors.deep, colors.light);
      for (int x = x0; x < x1; x++, q += 3) {
        const int side = side_of(x);
        if (side < 5) {
          Pen::write(q, side == 4 ? pen::scaled(colors.enamel, 0.75f) : colors.enamel);
          continue;
        }
        const Tone c = water.at(x);
        write(q, road[x - x0] & Circuit::kOn ? blend(c, colors.road, 0.25f) : c);
      }
      break;
    }
    case POND: {
      const auto &colors = kPondColors;
      circuit_.row(y, x0, x1, 0, road, along);
      Water water(y, 15, 10, 22, colors.deep, colors.light);
      Field shore(float(y) / 9, 9);
      for (int x = x0; x < x1; x++, q += 3) {
        if (const int side = side_of(x); side < 7) {
          const float ashore = float(side - 3) - 4 * shore.at(float(x) / 9);
          if (ashore < 0) {
            write(q, ashore > -1.4f ? Tone(colors.sand) : blend(colors.grass, colors.grass_light, noise(x, y)));
            continue;
          }
        }
        const Tone c = water.at(x);
        write(q, road[x - x0] & Circuit::kOn ? blend(c, colors.road, 0.24f) : c);
      }
      break;
    }
    case BEDROOM: {
      constexpr int kBoard = 12, kStars = 30;
      const auto &colors = kBedroomColors;
      const int board = y / kBoard, down = y % kBoard, star_row = (y + kStars / 2) / kStars;
      const float high = square(float(y - 100) / 78);
      Wood wood(y, colors.wood, colors.grain);
      int star_column = -1;
      float star_x = 0, star_y = 0;
      for (int x = x0; x < x1; x++, q += 3) {
        const float out = square(float(x - 300) * (1 / 215.0f)) + high;  // of the rug: an ellipse, 1 at its side
        if (out >= 1) {
          if (down < 1 || (x + board * 53) % 70 < 1)
            Pen::write(q, colors.gap);
          else
            write(q, wood.at(x + board * 90));
          continue;
        }
        if (out > 0.88f * 0.88f) {
          Pen::write(q, out > 0.94f * 0.94f ? colors.border : colors.inner_border);
          continue;
        }
        if (const int column = (x + kStars / 2) / kStars; column != star_column) {
          star_column = column;
          star_x = float(column * kStars) + (noise(column, star_row) - 0.5f) * 12;
          star_y = float(star_row * kStars) + (noise(star_row, column) - 0.5f) * 12;
        }
        const float dx = float(x) - star_x, dy = float(y) - star_y, away = dx * dx + dy * dy;
        const bool star = away < 25 && away < square(3 + 2 * fx::wave(direction(dx, dy) * 5 + 64));
        write(q, lit(star ? colors.star : colors.rug, 0.94f + 0.12f * noise(x, y)));
      }
      break;
    }
    case GARDEN:
    default: {
      constexpr int kCell = 7;
      const auto &colors = kGardenColors;
      const int row = y / kCell, down = y - row * kCell - 3;
      int cell = -1;
      bool daisy = false;
      for (int x = x0; x < x1; x++, q += 3) {
        const int column = x / kCell, across = x - column * kCell - 3;
        if (column != cell) {
          cell = column;
          daisy = noise(column, row, 4) < 0.05f;
        }
        if (daisy && across * across <= 1 && down * down <= 1) {
          Pen::write(q, across || down ? colors.petal : colors.heart);
          continue;
        }
        const bool mown = !(pen::floor((float(x) + float(y) * 0.3f) * (1 / 26.0f)) & 1);
        write(q, lit(mown ? colors.mown : colors.grass, 0.9f + 0.2f * noise(x, y)));
      }
      break;
    }
  }
}

// ---- on the road ----

void Table::draw_spills_(int y, int x0, int x1, uint8_t *line) const {
  constexpr float kReach = 13;  // the largest one
  const Tone white(255, 255, 255), spilt(kPlaceColors[place_].spill);
  for (int i = 0; i < circuit_.spill_count(); i++) {
    const Circuit::Spill &spill = circuit_.spill(i);
    const Point middle = circuit_.at(float(spill.s), spill.d);
    const float down = float(y) + 0.5f - middle.y;
    if (std::fabs(down) > kReach)
      continue;
    const float turned = float(spill.shape) * fx::kUnits;
    const int last = std::min(x1, pen::ceil(middle.x + kReach));
    for (int x = std::max(x0, pen::floor(middle.x - kReach)); x < last; x++) {
      const float across = float(x) + 0.5f - middle.x, a = direction(across, down);
      const float out = length(across, down) - spill.radius - 2 * fx::wave(a * 3 + turned) -
                        1.2f * fx::wave(a * 5 + turned * 2);
      if (out >= 0)
        continue;
      const float slant = across + down;
      const bool shine = slant < -spill.radius * 0.5f && slant > -spill.radius * 0.95f;
      cover(line + (x - x0) * 3, blend(spilt, white, out > -1.6f ? 0.35f : shine ? 0.7f : 0.0f), 0.88f);
    }
  }
}

void Table::draw_start_(int y, int x0, int x1, uint8_t *line) const {
  const Point middle = circuit_.at(0);
  const float down = float(y) + 0.5f - middle.y;
  if (std::fabs(down) > 22)
    return;
  const float angle = circuit_.turn(0), c = fx::wave(angle + 64), s = fx::wave(angle);
  const int last = std::min(x1, pen::ceil(middle.x + 22));
  for (int x = std::max(x0, pen::floor(middle.x - 22)); x < last; x++) {
    const float across = float(x) + 0.5f - middle.x, u = across * c + down * s, v = down * c - across * s;
    if (std::fabs(u) >= 5 || std::fabs(v) >= Circuit::kRoad - 1)
      continue;
    const bool white = (pen::floor((u + 40) / 5) + pen::floor((v + 40) / 5)) & 1;
    Pen::write(line + (x - x0) * 3, white ? Rgb(250, 250, 250) : Rgb(24, 24, 30));
  }
}

// A ramp across the road; for those who fly, a ribbon above it.
void Table::draw_ramp_(int y, int x0, int x1, uint8_t *line) const {
  const bool flown = place_ == BEDROOM || place_ == GARDEN;
  const float jump = float(circuit_.jump()), angle = circuit_.turn(jump), c = fx::wave(angle + 64), s = fx::wave(angle);
  const Point foot = circuit_.at(flown ? jump + 1 : jump - 2);
  constexpr float kReach = 28;
  if (std::fabs(float(y) + 0.5f - foot.y) > kReach)
    return;
  const int last = std::min(x1, pen::ceil(foot.x + kReach));
  constexpr Tone kYellow(255, 210, 60), kRed(250, 70, 60), kDark(60, 50, 60);
  for (int x = std::max(x0, pen::floor(foot.x - kReach)); x < last; x++) {
    const float dx = float(x) + 0.5f - foot.x, dy = float(y) + 0.5f - foot.y;
    const float u = dx * c + dy * s, v = dy * c - dx * s;
    uint8_t *q = line + (x - x0) * 3;
    if (!flown) {
      if (u < 0 || u >= 13 || std::fabs(v) > 17.2f)
        continue;
      const float up = std::min(fx::floor(u), 11.0f), light = 0.75f + up * 0.045f + (up > 10 ? 0.4f : 0.0f);
      write(q, lit(pen::floor((v + 40) / 5 + up / 3) & 1 ? kYellow : kDark, light));
    } else if (std::fabs(u) < 1.8f && std::fabs(v) < 21.2f) {
      write(q, lit(pen::floor((v + 42) / 5) & 1 ? kYellow : kRed, u < -0.4f ? 1.15f : 0.8f));
    } else if (std::fabs(u - 3 * (c + s)) < 1.8f && std::fabs(v - 3 * (c - s)) < 21.2f) {  // its shadow, 3 pixels away
      cover(q, kShadow, 0.6f);
    }
  }
}

// ---- the things ----

inline int Table::cover_(const Row &row, int x) const {
  const unsigned i = unsigned(x - row.left);
  return i < unsigned(row.count) ? points_of(shelf_->at(row.at) + i * 3) : 0;
}

bool Table::covers(const Thing &thing, int x, int y) const {
  return y >= thing.box.y0 && y < thing.box.y1 && cover_(rows_[thing.first_row + y - thing.box.y0], x) > 0;
}

// Its shadow, to the bottom right, then the thing, lighter along the sides that the light comes from.
void Table::draw_thing_(const Thing &thing, int y, int x0, int x1, uint8_t *line) const {
  const int above = kKinds[thing.kind].above, high = thing.box.y1 - thing.box.y0, down = y - thing.box.y0;
  if (down < 0 || down >= high + above)
    return;
  static constexpr Row kNoRow{};
  const Row *rows = rows_ + thing.first_row;
  const auto row_at = [&](int j) -> const Row & { return j >= 0 && j < high ? rows[j] : kNoRow; };

  const Row *over[kLongestShadow + 1];  // the rows whose shadow falls here, by how far they are
  int left = 1 << 20, right = -1;
  for (int k = 1; k <= above; k++) {
    over[k] = &row_at(down - k);
    if (over[k]->count) {
      left = std::min(left, over[k]->left + k);
      right = std::max(right, over[k]->left + over[k]->count + k);
    }
  }
  const Row &own = row_at(down);
  for (int x = std::max(x0, left), last = std::min(x1, right); x < last; x++) {
    if (cover_(own, x) == 9)
      continue;
    int most = 0;  // in 90ths
    for (int k = 1; k < above && most < 90; k++)
      most = std::max(most, cover_(*over[k], x - k) * 10);
    if (most < 54)
      most = std::max(most, cover_(*over[above], x - above) * 6);
    if (most)
      Pen::blend(line + (x - x0) * 3, kShadow, most * 118 / 90);
  }

  if (!own.count)
    return;
  const Row &row_above = row_at(down - 1), &row_below = row_at(down + 1);
  const int first = std::max(x0, int(own.left)), last = std::min(x1, own.left + own.count);
  const uint8_t *p = shelf_->at(own.at) + (first - own.left) * 3;
  for (int x = first; x < last; x++, p += 3) {
    const int points = points_of(p);
    if (!points)
      continue;
    const int light = cover_(row_above, x - 1) < 5 ? 312 : cover_(row_below, x + 1) < 5 ? 169 : 256;
    const auto shine = [&](int c) { return uint8_t(std::min(255, c * light >> 8)); };
    const Rgb c(shine((p[0] & 0xFE) | p[0] >> 7), shine((p[1] & 0xFE) | p[1] >> 7), shine((p[2] & 0xFC) | p[2] >> 6));
    uint8_t *q = line + (x - x0) * 3;
    if (points == 9)
      Pen::write(q, c);
    else
      Pen::blend(q, c, kNinths[points]);
  }
}

// A row of a fleck, or of its shadow, from its stamp: the nine points of each pixel.
void Table::draw_fleck_(const Fleck &fleck, bool shadow, int y, int x0, int x1, uint8_t *line) const {
  const FleckKind &kind = *kFlecks[place_];
  const int away = shadow ? kind.above * kGrain : 0;
  const int top = y * kGrain - (fleck.y + away) + kStamp / 2;  // of the pixel, in the stamp
  if (top <= -kGrain || top >= kStamp)
    return;
  const int corner = fleck.x + away - kStamp / 2;
  const int last = std::min(x1, floor_third(corner + kStamp - 1) + 1);
  for (int x = std::max(x0, floor_third(corner)); x < last; x++) {
    const int left = x * kGrain - corner;
    int points = 0, red = 0, green = 0, blue = 0;
    for (int j = std::max(top, 0); j < std::min(top + kGrain, kStamp); j++)
      for (int i = std::max(left, 0); i < std::min(left + kGrain, kStamp); i++) {
        const uint8_t *p = stamps_[fleck.stamp][j][i];
        if (!(p[0] | p[1] | p[2]))
          continue;
        points++;
        red += p[0];
        green += p[1];
        blue += p[2];
      }
    if (!points)
      continue;
    uint8_t *q = line + (x - x0) * 3;
    if (shadow)
      Pen::blend(q, Rgb(6, 6, 20), int(float(kNinths[points]) * kind.dark));
    else
      Pen::blend(q, Rgb(uint8_t(red / points), uint8_t(green / points), uint8_t(blue / points)), kNinths[points]);
  }
}

}  // namespace tiny_racers
}  // namespace megazillo
