#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "beach_kit.h"

#include "beach_art.h"

namespace megazillo {
namespace beach {

using namespace zilloscope;
using fx::wave;
using toon::Toon;
using toon::Tones;

const Tones kSkin{{70, 182, 124}, {136, 226, 150}, {34, 122, 104}};
const Tones kWool{{244, 228, 198}, {255, 250, 232}, {208, 180, 150}};
const Tones kFace{{232, 190, 148}, {250, 216, 176}, {190, 146, 116}};
const Tones kStraw{{240, 196, 84}, {255, 226, 120}, {196, 146, 60}};
const Rgb kSkinEdge{10, 48, 54}, kWoolEdge{66, 40, 40};

namespace {

constexpr Tones kBelly{{226, 226, 150}, {236, 240, 178}, {180, 190, 120}};
constexpr Tones kFarSkin{{46, 128, 96}, {86, 155, 112}, {24, 92, 84}};  // the flippers of the other side
constexpr Rgb kDark{8, 24, 32}, kSpots{38, 132, 108}, kCheek{255, 140, 140};
constexpr Rgb kGlass{24, 20, 34};

}  // namespace

// ======================= Nessie's visits =======================

Visit Visit::at(uint32_t seed, uint64_t now) {
  Visit visit;
  visit.index = uint32_t(now / kSlot);
  const int32_t at = int32_t(now % kSlot) - int32_t(start_of(seed, visit.index));
  if (at < 0 || at >= int32_t(kLength))
    return visit;
  visit.there = true;
  visit.u = float(at) / float(kLength);
  visit.way = visit.u - 0.13f * wave(visit.u * 256 + 128);
  visit.looks = visit.u > 0.415f && visit.u < 0.615f;
  visit.right = hash32(seed, visit.index, 78) & 1;
  visit.outfit = Outfit((visit.index % 4 + hash32(seed, 5) % 4) % 4);
  return visit;
}

// ======================= figures =======================

void Figure::start(Toon &toon, uint8_t *cells) {
  toon_ = &toon;
  baked_ = false;
  picture_.cells = cells;
  picture_.room = kRoom;
  fits_ = true;
}

bool Figure::due(uint64_t then, uint32_t look) {
  if (baked_ && then == then_ && look == look_)
    return false;
  then_ = then;
  look_ = look;
  return baked_ = true;
}

Toon &Figure::describe(float scale) { return toon_->start(scale); }

void Figure::bake() {
  toon_->bake(picture_);
  fits_ = fits_ && picture_.whole && !toon_->overflowed();
}

void Figure::stamp(Pen &pen, int x, int y, bool left, const Rgb *palette, int k, const Water &water) const {
  const toon::Picture &p = picture_;
  const int from = left ? x - p.left - p.w + 1 : x + p.left, top = y + p.top;
  const int first = std::max(from, 0), last = std::min(from + p.w, kWidth);
  for (int row = std::max(top, 0); row < std::min(top + p.h, kHeight); row++) {
    const uint8_t *cells = p.cells + (row - top) * p.w;
    const uint8_t *cell = left ? cells + (p.w - 1 - (first - from)) : cells + (first - from);
    const int step = left ? -1 : 1;
    uint8_t *q = pen.row(row) + first * 3;
    for (int column = first; column < last; column++, cell += step, q += 3) {
      if (!*cell)
        continue;
      const int seen = std::min(k, water.over(column, row));
      if (seen >= 256)
        Pen::write(q, palette[*cell]);
      else if (seen > 0)
        Pen::blend(q, palette[*cell], seen);
    }
  }
}

void Figure::stamp(Pen &pen, int x, int y, bool left, const Light &light, Rgb edge, const Water &water) const {
  Rgb palette[toon::kColors];
  for (int i = 2; i < picture_.colors; i++)
    palette[i] = light.of(picture_.palette[i]);
  palette[1] = light.of(edge);
  stamp(pen, x, y, left, palette, 256, water);
}

// Units of a pixel at scale 1: x forward, y down, the level of the water at y = -4.5.
void draw(Pen &pen, const Family &family, const Nessie &o, const Light &light, const Water &water) {
  const bool tiny = o.outfit == Outfit::TINY;
  Figure &figure = tiny ? family.baby : family.her;
  const uint64_t now = tiny ? family.baby_then * 8 / 5 : family.then;  // of the pose: all of her keeps to it
  const float s = o.scale;
  const float nod = swing(now, 3400), tail = swing(now, 2200);
  const float hump1 = 0.9f * swing(now, 2600), hump2 = 0.9f * swing(now, 2600, 70);
  const float hx = 17 + nod * 1.2f, hy = -20 + 0.6f * swing(now, 3400, 64);  // the middle of her head
  const float way = o.right ? s : -s;

  if (o.outfit == Outfit::BABY) {  // on her back, so behind her humps
    const Nessie baby{o.x - 4 * way, o.y + (-5 + 0.5f * (hump1 + hump2)) * s, o.right, s * 0.44f, o.looks, Outfit::TINY, false};
    draw(pen, family, baby, light, water);
  }

  if (figure.due(now, o.looks)) {
    Toon &t = figure.describe(s);
    const auto flipper = [&](float x, float shift, const Tones &tones) {
      const float a = swing(now, 2200, shift);
      t.group().stroke(x, 10.5f, x - 5 - 3 * a, 16.5f + 2 * a, 2.6f, 1.5f, tones);
    };
    if (o.flippers) {
      flipper(8, 100, kFarSkin);
      flipper(-7, 0, kFarSkin);
    }
    t.push(0, 4.5f);
    t.group();
    t.stroke(-26, -2 + tail, -28, -9 + tail * 1.5f, 2, 1.2f, kSkin).stroke(-20, 3 + tail, -26, -2 + tail, 3, 2, kSkin);
    t.stroke(-12, 2, -20, 3 + tail, 5, 3, kSkin);
    t.stroke(-10, -3.5f + hump1, -10, -3.5f + hump1, 5.6f, 5.6f, kSkin);
    t.stroke(2, -4 + hump2, 2, -4 + hump2, 6.2f, 6.2f, kSkin);
    t.stroke(-9, 2, 7, 2, 6.5f, 6.8f, kSkin);
    if (o.flippers)
      t.stroke(-6, 5.5f, 5, 5.5f, 3, 3, kBelly);
    t.stroke(8, 0, 13 + nod * 0.3f, -7, 5, 3.4f, kSkin);
    t.stroke(13 + nod * 0.3f, -7, 14.5f + nod * 0.7f, -13, 3.4f, 2.8f, kSkin);
    t.stroke(14.5f + nod * 0.7f, -13, hx - 0.5f, hy + 1, 2.8f, 2.8f, kSkin);
    t.stroke(hx - 2, hy - 3, hx - 3, hy - 6, 0.9f, 0.9f, kSkin);  // her little horns
    t.stroke(hx + (o.looks ? 2.0f : 0.8f), hy - 3, hx + (o.looks ? 3.0f : 0.2f), hy - 6, 0.9f, 0.9f, kSkin);
    if (o.looks)
      t.stroke(hx, hy, hx, hy, 4.4f, 4.4f, kSkin).stroke(hx - 1.6f, hy + 2, hx + 1.6f, hy + 2, 2.8f, 2.8f, kSkin.base);
    else
      t.stroke(hx, hy, hx + 5, hy + 1.2f, 3.8f, 2.7f, kSkin);
    t.pop();
    if (o.flippers) {
      flipper(5, 30, kSkin);
      flipper(-10, 190, kSkin);
    }
    figure.bake();
  }
  figure.stamp(pen, whole(o.x), whole(o.y), !o.right, light, kSkinEdge, water);

  const float x0 = float(whole(o.x)), y0 = float(whole(o.y));
  const auto dot = [&](float a, float b, Rgb c, int k = 256) {
    const int x = whole(x0 + a * way), y = whole(y0 + (b + 4.5f) * s);
    pen.mix(x, y, light.of(c), std::min(k, water.over(x, y)));
  };
  if (tiny) {
    dot(hx + 2, hy, kDark);
    return;
  }
  static constexpr int8_t kSpotsAt[7][2] = {{-12, -7}, {-9, -6}, {0, -8}, {4, -7}, {2, -5}, {13, -9}, {14, -13}};
  for (const auto &at : kSpotsAt)
    dot(at[0], float(at[1]) + (at[0] < -5 ? hump1 : at[0] < 6 ? hump2 : 0), kSpots, 170);
  const bool blinks = now % 4300 < 140;
  const int eyes = o.looks ? 2 : 1;
  if (o.outfit == Outfit::HOLIDAY) {  // sunglasses, a rubber ring around her neck
    for (int e = 0; e < eyes; e++)
      for (int i = -1; i <= 1; i++)
        for (int j = 0; j < 2; j++)
          dot(hx + (e ? -2.0f : 2.0f) + float(i), hy - 1 + float(j), i == -1 && j == 0 ? Rgb(150, 200, 255) : kDark);
    for (int i = -3; i < 4; i++)
      dot(hx + (o.looks ? float(i) : float(i) - 0.5f), hy - 1, kDark);
    for (int i = -6; i <= 6; i++)
      for (int j = -2; j <= 2; j++)
        if (i * i * 5 + j * j * 38 <= 190)
          dot(float(10 + i), -5.5f + float(j) + std::fabs(float(i)) * 0.12f,
              (i + 20) % 4 < 2 ? Rgb(255, 104, 146) : j < 0 ? kWhite : Rgb(226, 214, 226));
  } else {
    for (int e = 0; e < eyes; e++)
      for (int i = 0; i < 2; i++)
        for (int j = -1; j < 2; j++)
          dot(hx + (e ? -2.0f : 2.0f) + float(i) - 0.5f, hy - 0.5f + float(j),
              blinks ? (j ? kSkin.base : kDark) : i == (o.looks ? 0 : 1) && j >= 0 ? kDark : kWhite);
  }
  if (o.looks) {
    for (int i = -2; i <= 2; i++)
      dot(hx + float(i), hy + (i == -2 || i == 2 ? 2.0f : 3.0f), kDark);
    dot(hx - 4, hy + 2, kCheek, 200);
    dot(hx + 4, hy + 2, kCheek, 200);
  } else {
    dot(hx + 6.5f, hy + 0.3f, kDark);
    for (int i = 3; i <= 6; i++)
      dot(hx + float(i), hy + (i == 3 ? 1.6f : 2.6f), kDark);
  }
  if (o.outfit == Outfit::BERET) {  // in tartan, with its pompom
    for (int j = 0; j < 3; j++) {
      const int half = j == 0 ? 3 : j == 1 ? 5 : 4;
      for (int i = -half; i <= half; i++)
        dot(hx + float(i), hy - 6 + float(j), i % 3 == 0 ? Rgb(28, 92, 60) : j == 1 ? Rgb(255, 190, 60) : Rgb(214, 36, 52));
    }
    dot(hx, hy - 7, kWhite);
    dot(hx + 1, hy - 7, kWhite);
    dot(hx, hy - 8, kWhite);
  }
}

void add_head(Toon &t, float x, float y, float toward, bool wow, uint64_t now) {
  const float ear = (wow ? 1.5f : 0.0f) + (now % 5100 < 200 ? 1.0f : 0.0f);
  t.push(x, y, 0, toward, 1);
  t.group().stroke(-2.4f, -2, -3.6f, -5 - ear, 1, 0.7f, kWool).stroke(0, 0, 0, 0, 3.4f, 3.4f, kWool);
  t.stroke(1, 0.6f, 5, 1.6f, 2.4f, 1.9f, kFace);
  t.group().stroke(0, -4.6f, 0.6f, -4.6f, 2, 2, kStraw).stroke(-3.5f, -3.4f, 4, -3.4f, 0.7f, 0.7f, kStraw);
  t.pop();
}

void draw_glasses(Pen &pen, float x, float y, int toward, bool wow, const Light &light) {
  const int x0 = whole(x), y0 = whole(y), up = wow ? -2 : 0;
  const auto dot = [&](int a, int b, Rgb c) { pen.put(x0 + toward * a, y0 + b, light.of(c)); };
  if (wow) {
    dot(1, 0, kWhite);
    dot(2, 0, Rgb(20, 16, 24));
    dot(1, -1, kWhite);
    dot(2, -1, kWhite);
  }
  for (int i = -1; i <= 3; i++)
    dot(i, up - 1, kGlass);
  for (int i = 1; i <= 3; i++)
    dot(i, up, i == 2 ? Rgb(90, 150, 220) : kGlass);
  dot(6, 1, kWoolEdge);  // the nose, the mouth
  dot(4, 3, kWoolEdge);
  dot(5, 3, kWoolEdge);
}

// ======================= around them =======================

namespace {

// An arching leaf, its leaflets hanging.
void leaf(Pen &pen, float x, float y, float angle, int length, uint64_t now, float shift, Rgb top, Rgb below) {
  angle += 3 * swing(now, 5200, shift) + swing(now, 2300, shift * 2);
  const float ux = wave(angle + 64), uy = wave(angle), inverse = 1 / float(length);
  for (int k = 0; k <= length; k++) {
    const float q = float(k) * inverse;
    const int px = whole(x + ux * float(k)), py = whole(y + uy * float(k) + q * q * float(length) * 0.55f);
    const int hang = whole(1 + 3.4f * wave((q * 0.9f + 0.1f) * 128));
    pen.put(px, py, top);
    for (int j = 1; j <= hang; j++)
      if (j < 2 || k % 2 == 0)
        pen.put(px, py + j, below);
  }
}

}  // namespace

void palm(Pen &pen, float x0, int y0, float x1, int y1, int length, uint64_t now, float shift, const Light &light) {
  const float sway = 1.2f * swing(now, 5200, shift), high = 1 / float(y0 - y1);
  const Rgb trunk = light.of({150, 104, 74}), ring = light.of({104, 66, 56}), shine = light.of({190, 142, 98});
  for (int y = y1; y < y0; y++) {
    const float q = float(y0 - y) * high;
    const int x = whole(lerp(x0, x1, q * (q * 0.6f + 0.4f)) + sway * q * q), wide = q < 0.12f ? 3 : 2;
    pen.span(x - 1, x - 1 + wide, y, y % 3 == 0 ? ring : trunk);
    if (y % 3)
      pen.put(x - 1, y, shine);
  }
  const float cx = x1 + sway, cy = float(y1);
  const Rgb lit = light.of({126, 206, 92}), mid = light.of({60, 158, 82}), dark = light.of({26, 98, 72});
  for (const float angle : {-104.0f, -24.0f, 8.0f, 118.0f})
    leaf(pen, cx, cy, angle, length * 4 / 5, now, shift + angle, mid, dark);
  leaf(pen, cx, cy, -122, length, now, shift - 122, lit, mid);
  leaf(pen, cx, cy, -84, length * 17 / 20, now, shift - 84, lit, mid);
  leaf(pen, cx, cy, -44, length * 17 / 20, now, shift - 44, lit, mid);
  leaf(pen, cx, cy, -8, length, now, shift - 8, lit, mid);
  static constexpr int8_t kNuts[3][2] = {{-1, 1}, {1, 2}, {0, 3}};
  for (const auto &nut : kNuts) {
    const int x = whole(cx) + nut[0];
    pen.put(x, y1 + nut[1], light.of({140, 84, 48}));
    pen.put(x + 1, y1 + nut[1], light.of({96, 56, 40}));
  }
}

void gull(Pen &pen, float fx, float fy, uint64_t now, Rgb c, bool large) {
  const int up = now % 1500 < 750 ? 1 : 0, x = whole(fx), y = whole(fy);
  pen.put(x, y, c);
  for (const int side : {-1, 1}) {
    pen.put(x + side, y - up, c);
    pen.put(x + side * 2, y + (up ? -1 : 1), c);
    if (large)
      pen.put(x + side * 3, y + 1 - up * 2, c);
  }
  if (large)
    pen.put(x, y + 1, c);
}

void sail(Pen &pen, float fx, int y, int toward, const Light &light, float lamp) {
  const int x = whole(fx);
  const Rgb white = light.of({255, 250, 238}), jib = light.of({250, 130, 90});
  for (int j = 0; j < 7; j++) {
    for (int i = 0; i <= j * 4 / 6; i++)
      pen.put(x + toward * (1 + i), y - 9 + j, white);
    for (int i = 0; i < j - 2; i++)
      pen.put(x - toward * (1 + i), y - 9 + j, jib);
  }
  pen.rect(x, y - 10, 1, 9, light.of({96, 60, 50}));
  pen.span(x - 5, x + 5, y - 1, light.of({190, 60, 60}));
  pen.span(x - 4, x + 4, y, light.of({140, 40, 52}));
  if (lamp > 0) {
    pen.glow(float(x), float(y - 3), 8, Rgb(255, 190, 90), lamp * 0.6f);
    pen.put(x, y - 3, Rgb(255, 226, 150));
  }
}

void clouds(Pen &pen, uint32_t seed, uint64_t now, uint32_t pace, Rgb top, Rgb under, int k, int bottom) {
  struct Puff {
    float x, r, up;
  };
  static constexpr Puff kPuffs[5] = {{0, 3, 0}, {5, 4.4f, 0.6f}, {10, 3.4f, 0}, {15, 2.2f, -0.6f}, {-4, 1.8f, -0.6f}};
  for (uint32_t i = 0; i < 4; i++) {
    const float x = drift(now, pace + i * 160, 260, float(hash32(seed, i, 31) % 260)) - 34;
    const int y = 7 + int(i * 5 + hash32(seed, i, 32) % 3) % 12;
    for (const Puff &puff : kPuffs)
      Pen::rows_of_disc(x + puff.x, float(y) - puff.up, puff.r, [&](int row, int left, int right) {
        uint8_t *q = pen.row(row) + left * 3;
        for (int column = left; column <= right; column++, q += 3)
          Pen::blend(q, row >= y ? under : top, k);
      }, 0, std::min(bottom, y + 2));
  }
}

void crab(Pen &pen, int x, int y, uint64_t now, bool stands, const Light &light) {
  pen.letters(art::kCrab[stands ? 0 : now / 130 % 2], x, y, false,
              [&](uint8_t *q, uint8_t key, int, int) { Pen::write(q, light.of(art::kInks.of[key])); });
}

void castle(Pen &pen, int x, int y, const Light &light) {
  pen.letters(art::kCastle, x, y, false,
              [&](uint8_t *q, uint8_t key, int, int) { Pen::write(q, light.of(art::kInks.of[key])); });
}

}  // namespace beach
}  // namespace megazillo
