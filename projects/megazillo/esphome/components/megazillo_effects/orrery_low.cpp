#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "orrery_low.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

#include "cycles.h"
#include "pen.h"
#include "tour.h"

namespace megazillo {
namespace orrery {

using namespace zilloscope;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kMiddle = 96, kRadius = 122, kHorizon = 19;  // the globe: its middle is far under the display
constexpr int kLean = 12;                                  // its axis, in 256ths of a turn
constexpr int kInside = 9, kOutside = 7;                   // pixels that the air covers on both sides of the edge
constexpr int kEarthSouth = 10, kSouth = 40;               // the Earth is seen from the north, the others from above
constexpr int kEarthFirst = 18, kFirst = 74;               // the first parallel of their maps, of 256
constexpr float kFade = 12;                                // steps from black and to black
// The steps of a world that paint the next one: its second half, when the Sun has left and night falls, and a frame
// costs less than at sunrise.
constexpr float kPaintFrom = 200, kPaintFor = 200;
constexpr int kMostClouds = 63;

int first_of(Body body) { return body == EARTH ? kEarthFirst : kFirst; }

// Red and blue in a word, green in another: a product does both, and four points of a map add up.
struct Blend {
  uint32_t red_blue, green;
  void add(uint32_t c, uint32_t k) {
    red_blue += (c & kRedBlue) * k;
    green += (c >> 8 & 255) * k;
  }
};

// The whole display, k 256ths of it, four bytes at a time.
void dim(Pen &pen, int k) {
  constexpr uint32_t kHalf = 0x800080;
  uint8_t *o = pen.row(0);
  for (int i = 0; i < kWidth * kHeight * 3; i += 4) {
    const uint32_t c = fx::load4(o + i);
    fx::store4(o + i, (((c & kRedBlue) * uint32_t(k) + kHalf) >> 8 & kRedBlue) |
                          (((c >> 8 & kRedBlue) * uint32_t(k) + kHalf) & ~kRedBlue));
  }
}

}  // namespace

Body LowOrbit::body_of(uint64_t turn) const {
  return stay_ >= 0 ? Body(stay_) : kWorlds[(first_ + turn) % std::size(kWorlds)];
}

size_t LowOrbit::bytes() const {
  return stages_[0].ground.size() + stages_[1].ground.size() + clouds_.size() +
         (globes_[0].sights.size() + globes_[1].sights.size()) * sizeof(Sight);
}

void LowOrbit::start(Rng &rng) {
  first_ = rng.below(4);
  seed_ = rng.next();
  sky_.start();
  painter_ = std::make_unique<Painter>();
  shine_ = std::make_unique<Shine[]>(512);
  sphere_ = std::make_unique<Sphere>();
  if (stay_ < 0 || stay_ == EARTH)
    look_(EARTH, globes_[0]);
  if (stay_ != EARTH)
    look_(MARS, globes_[1]);
  constexpr size_t kMap = size_t(kRows) * Painter::kWide;
  stages_[0].ground.assign(kMap, 0);
  if (stay_ < 0)
    stages_[1].ground.assign(kMap, 0);
  if (stay_ < 0 || stay_ == EARTH)
    clouds_.assign(kMap, 0);
  for (Stage &stage : stages_) {
    stage.body = -1;
    stage.painted = 0;
  }
  shown_ = late_ = 0;
  lit_ = -1;
  for (int i = 0; i < 256; i++) {
    const float e = float(i) / 16 - kInside;  // pixels out of the edge
    const float in = std::clamp(1 + e / kInside, 0.0f, 1.0f), out = 1 - std::max(e, 0.0f) / kOutside;
    rim_[i] = uint8_t(in * in * 0.7f * 255);
    halo_[i] = uint8_t(e > -1 && out > 0 ? out * out * 0.85f * 255 : 0);
  }
}

// Paints the map of a world as far as `rows`; what is there already stays.
void LowOrbit::paint_(Stage &stage, Body body, int rows) {
  if (stage.body != body) {
    stage.body = body;
    stage.painted = 0;
    Painter::take_tones(body, true, stage.tones);
  }
  if (stage.painted >= rows)
    return;
  if (painter_->body() != body)
    painter_->begin(body, true);
  const bool clouds = body == EARTH;
  for (; stage.painted < rows; stage.painted++) {
    const size_t at = size_t(stage.painted) * Painter::kWide;
    painter_->paint(first_of(body) + stage.painted, stage.ground.data() + at, clouds ? clouds_.data() + at : nullptr);
  }
  if (clouds && stage.painted == kRows)
    Painter::light_cities(clouds_.data(), first_of(body), kRows);
}

// What the light does to the ground and to the air of a world.
void LowOrbit::light_(const BodyArt &art) {
  const bool air = has_air(art);
  const Rgb evening = pen::mixed(art.air, Rgb(255, 110, 50), 0.7f);
  for (int i = 0; i < 512; i++) {
    Shine &shine = shine_[i];
    const float q = float(i - 256) / 256, k = std::clamp(q * 1.5f + 0.12f, 0.0f, 1.0f);
    const float red = air ? 0.35f * std::max(1 - std::fabs(q - 0.05f) / 0.17f, 0.0f) : 0;
    shine.bright = uint16_t((0.025f + 1.05f * k) * (1 - red) * 1024);
    const Rgb glow = pen::scaled(evening, (k + 0.12f) * red);
    shine.glow[0] = glow.r, shine.glow[1] = glow.g, shine.glow[2] = glow.b;
    shine.night = uint8_t(std::max(1 - k / 0.35f, 0.0f) * 255);
    shine.rim = word(pen::scaled(art.air, std::clamp(q + 0.3f, 0.0f, 1.0f)));
    shine.halo = word(pen::scaled(art.air, std::clamp(q + 0.5f, 0.0f, 1.0f)));
  }
}

// What the display sees of a world.
void LowOrbit::look_(Body body, Globe &globe) const {
  const int south = body == EARTH ? kEarthSouth : kSouth;
  const float sa = fx::isin(south), ca = fx::icos(south), sl = fx::isin(kLean), cl = fx::icos(kLean);
  const auto span = [](int y, float r) {  // the pixels of a row in a disc of this radius
    const float dy = float(y - kHorizon - kRadius), square = r * r - dy * dy;
    if (square < 0)
      return Span{kWidth, -1};
    const float half = std::sqrt(square);
    return Span{int16_t(std::max(pen::ceil(kMiddle - half), 0)),
                int16_t(std::min(pen::floor(kMiddle + half), kWidth - 1))};
  };
  size_t count = 0;
  for (int y = 0; y < kHeight; y++)
    globe.hidden[y] = span(y, kRadius - 0.5f);
  for (int j = 0; j < kSeen; j++) {
    globe.seen[j] = span(j + kTop, kRadius + kOutside);
    count += size_t(std::max(globe.seen[j].right - globe.seen[j].left + 1, 0));
  }
  globe.sights.assign(count, Sight{});
  globe.covered = true;
  Sight *sight = globe.sights.data();
  for (int j = 0; j < kSeen; j++) {
    const int dy = j + kTop - kHorizon - kRadius;
    for (int x = globe.seen[j].left; x <= globe.seen[j].right; x++, sight++) {
      const int dx = x - kMiddle;
      const float far = std::sqrt(float(dx * dx + dy * dy)), out = far - kRadius;
      sight->edge = uint8_t(std::clamp((out + kInside) * 16, 0.0f, 255.0f));
      if (out >= 0.5f)
        continue;
      const float scale = 1 / std::max(far, kRadius + 0.05f), px = float(dx) * scale, py = float(dy) * scale;
      const float pz = std::sqrt(std::max(1 - px * px - py * py, 0.0f));
      // Turned towards the south, then around its axis
      const float ty = py * ca + pz * sa, tz = pz * ca - py * sa, across = px * cl + ty * sl, along = ty * cl - px * sl;
      const float lon = sphere_->arcsine(across / std::sqrt(across * across + tz * tz));
      const float row = (sphere_->arcsine(along) * 2 + 0.5f) * Painter::kHigh - 0.5f - float(first_of(body));
      globe.covered = globe.covered && tz > 0 && row >= 0 && row < kRows - 1;
      sight->lon = uint16_t(int(lon * 65536));
      sight->row = uint16_t(std::clamp(row, 0.0f, float(kRows) - 1.01f) * 256);
      sight->height = uint8_t(pz * 256);
    }
  }
}

void LowOrbit::draw(Pen &pen, uint64_t now_ms) {
  const uint64_t turn = now_ms / (kWorld * kStepMs);
  Moment now;
  now.at = steps_in(now_ms, kWorld);
  const Body body = body_of(turn), next = body_of(turn + 1);
  const BodyArt &art = kBodies[body];

  shown_ = stages_[1].body == body ? 1 : stages_[0].body == body ? 0 : 1 - shown_;
  if (stay_ >= 0)
    shown_ = 0;
  Stage &stage = stages_[shown_];
  late_ = kRows - (stage.body == body ? stage.painted : 0);
  paint_(stage, body, kRows);
  if (lit_ != body)
    light_(art);
  lit_ = body;
  if (next != body)
    paint_(stages_[1 - shown_], next, std::clamp(int((now.at - kPaintFrom) / kPaintFor * kRows), 0, kRows));
  const float dark = now.at < kFade ? 1 - now.at / kFade : std::max((now.at - kWorld + kFade) / kFade, 0.0f);
  if (dark >= 1) {
    std::memset(pen.row(0), 0, size_t(kWidth) * kHeight * 3);
    return;
  }

  now.side = turn & 1 ? 1 : -1;
  const float side = float(now.side), height = (now.at * 0.68f - 26) * 0.42f;
  now.light = light_from(side * (0.55f - now.at * 0.0009f), -cosine(height) * 0.8f, sine(height));
  now.up = std::clamp((now.at + 6) / 40, 0.0f, 1.0f);
  const uint32_t draw = hash32(seed_, uint32_t(turn)) % 100;
  const float spin = (body == EARTH ? 0.5f - side * 0.1f + float(draw) / 1000 : float(draw) / 100) +
                     side * now.at * 0.00062f;
  now.spin = uint32_t(int(spin * 65536));
  now.wind = uint32_t(int(spin * 1.2f * 65536));

  sky_.draw(pen, now_ms, -side * now.at * 0.12f, now.at * 0.03f, false, globes_[body != EARTH].hidden);
  draw_sun_(pen, now);
  if (body == SATURN)
    draw_rings_(pen, now);
  if (body == EARTH)
    draw_globe_<true>(pen, now);
  else
    draw_globe_<false>(pen, now);
  draw_probe_(pen, pen::round(kMiddle - side * 130 + side * now.at * 0.62f),
              pen::round(15 + 3 * sine(now.at * 0.5f)), now.side, steps_in(now_ms, 40) < 4);
  if (hud_)
    draw_name_(pen, now, art);
  if (dark > 0)
    dim(pen, int((1 - dark) * 256));
}

void LowOrbit::draw_sun_(Pen &pen, const Moment &now) const {
  const float x = kMiddle + float(now.side) * (62 - now.at * 0.12f), y = 34 - now.at * 0.2f;
  const float light = now.up * std::clamp((330 - now.at) / 50, 0.0f, 1.0f);  // out of sight, it fades
  if (light <= 0)
    return;
  pen.glow(x, y, 46, Rgb(255, 170, 90), 0.4f * light);
  if (y < -20)
    return;
  pen.glow(x, y, 20, Rgb(255, 230, 180), 0.7f * light);
  pen.disc(x, y, 4.4f, Rgb(255, 255, 244));
  const int middle = pen::round(x), row = pen::floor(y);
  for (int i = -40; i <= 40; i++) {
    const float far = 1 - std::fabs(float(i)) / 40, k = 128 * now.up * far * far, below = k * (y - float(row));
    pen.add(middle + i, row, Rgb(255, 220, 170), int(k - below));
    pen.add(middle + i, row + 1, Rgb(255, 220, 170), int(below));
  }
}

// The rings of Saturn, from below: a wide band across the sky.
void LowOrbit::draw_rings_(Pen &pen, const Moment &now) const {
  constexpr int kWide = 15 * 16;  // in 16ths of a pixel
  uint32_t color[kWide];
  uint8_t dense[kWide];
  for (int i = 0; i < kWide; i++) {
    const float f = float(i) / kWide;
    color[i] = word(pen::scaled(Rgb(240, 216, 172), (0.72f + 0.26f * sine(f * 640 + 30)) * (0.3f + 0.7f * now.up)));
    dense[i] = uint8_t((f > 0.42f && f < 0.5f ? 0.08f : 0.85f * std::min(1.0f, (1 - f) * 5)) * 255);
  }
  int below[kWidth];
  for (int x = 0; x < kWidth; x++) {
    const float dx = float(x - kMiddle);
    below[x] = int((-3 - dx * 0.07f * float(now.side) + 0.0009f * dx * dx) * 16);
  }
  for (int y = 0; y < 34; y++) {
    uint8_t *o = pen.row(y);
    for (int x = 0; x < kWidth; x++, o += 3) {
      const int at = below[x] + y * 16;
      if (uint32_t(at) < uint32_t(kWide))
        Pen::blend(o, color_of(color[at]), dense[at]);
    }
  }
}

template<bool kClouds> void LowOrbit::draw_globe_(Pen &pen, const Moment &now) const {
  const Stage &stage = stages_[shown_];
  const Globe &globe = globes_[kClouds ? 0 : 1];
  const Sight *sight = globe.sights.data();
  const uint32_t *tones = stage.tones;
  const bool air = has_air(kBodies[stage.body]);
  constexpr int kLast = Painter::kWide - 1;
  const int lz = int(now.light.z * 256);
  // The light: a sum of what depends on the column, on the row and on the height
  int across[kWidth];
  for (int x = 0; x < kWidth; x++)
    across[x] = int(float(x - kMiddle) / kRadius * now.light.x * 65536);
  const int glint = int(now.light.z * 256);

  for (int j = 0; j < kSeen; j++) {
    const Span span = globe.seen[j];
    const int down = int(float(j + kTop - kHorizon - kRadius) / kRadius * now.light.y * 65536);
    uint8_t *o = pen.row(j + kTop) + span.left * 3;
    for (int x = span.left; x <= span.right; x++, o += 3, sight++) {
      const int day = std::clamp((across[x] + down + sight->height * lz) >> 8, -256, 255), edge = sight->edge;
      const Shine &shine = shine_[day + 256];
      if (edge > (kInside - 1) * 16 && air) {  // the air around the globe, on what is behind
        const uint32_t k = halo_[edge];
        o[0] = uint8_t(fx::min(255u, o[0] + ((shine.halo & 255) * k >> 8)));
        o[1] = uint8_t(fx::min(255u, o[1] + ((shine.halo >> 8 & 255) * k >> 8)));
        o[2] = uint8_t(fx::min(255u, o[2] + ((shine.halo >> 16) * k >> 8)));
      }
      if (edge >= kInside * 16 + 8)
        continue;

      // The ground, between four points of the map
      const uint32_t lon = sight->lon + now.spin, row = sight->row;
      const uint32_t f = lon >> 3 & 15, g = row >> 4 & 15, both = f * g;
      const uint32_t left = lon >> 7 & kLast, right = (left + 1) & kLast;
      const uint8_t *above = stage.ground.data() + (row >> 8) * Painter::kWide, *below = above + Painter::kWide;
      Blend c = {0, 0};
      c.add(tones[above[left]], 256 - 16 * f - 16 * g + both);
      c.add(tones[above[right]], 16 * f - both);
      c.add(tones[below[left]], 16 * g - both);
      c.add(tones[below[right]], both);
      uint32_t red = c.red_blue >> 8 & 255, green = c.green >> 8, blue = c.red_blue >> 24;

      uint32_t cloud = 0;  // 0 to 256
      if (kClouds) {
        // Two points of the clouds wide, sliding over them; their shadow is a little further
        const uint8_t *sky = clouds_.data() + ((row + 128) >> 8) * Painter::kWide;
        const uint32_t w = sight->lon + now.wind, h = w >> 3 & 15, at = w >> 7;
        const uint32_t first = sky[at & kLast], second = sky[(at + 1) & kLast], third = sky[(at + 2) & kLast];
        const uint32_t shadow = sky[(at + uint32_t(now.side * 3)) & kLast];
        // Most of the Earth is under a clear sky, without the shadow of a cloud: the ground stays as it is there (what
        // follows would leave it so), and the sums are kept for where there are clouds
        if (__builtin_expect(((first | second | third | shadow) >> 2) != 0, 0)) {
          cloud = ((first >> 2) * (16 - h) + (second >> 2) * 16 + (third >> 2) * h) * 256 / (32 * kMostClouds);
          const uint32_t shade = 256 - (shadow >> 2) * 90 / kMostClouds;
          const uint32_t clear = (256 - cloud) * shade >> 8, white = cloud * 255 >> 8;
          red = (red * clear >> 8) + white;
          green = (green * clear >> 8) + white;
          blue = (blue * clear >> 8) + white;
        }
        // The Sun on the sea
        if (above[left] < 64 && cloud < 100) {
          const int mirror = (2 * day * sight->height >> 8) - glint - 205;  // over 0.8, in 256ths
          if (mirror > 0) {
            const uint32_t k = uint32_t(std::min(mirror * 5, 256)), much = k * k * 179 >> 16;
            red += (255 - red) * much >> 8;
            green += (240 - fx::min(green, 240u)) * much >> 8;
            blue += (210 - fx::min(blue, 210u)) * much >> 8;
          }
        }
      }

      const uint32_t bright = shine.bright;
      red = (red * bright >> 10) + shine.glow[0];
      green = (green * bright >> 10) + shine.glow[1];
      blue = (blue * bright >> 10) + shine.glow[2];
      if (kClouds && shine.night) {
        const int city = clouds_[((row + 128) >> 8) * Painter::kWide + left] & Painter::kCity;
        if (city) {
          const uint32_t k = uint32_t(shine.night) * uint32_t(64 + 64 * city) * (256 - cloud * 205 / 256) >> 16;
          red += kCityLight.r * k >> 8;
          green += kCityLight.g * k >> 8;
          blue += kCityLight.b * k >> 8;
        }
      }
      if (edge && air) {
        const uint32_t k = rim_[edge];
        red = (red * (256 - k) + (shine.rim & 255) * k) >> 8;
        green = (green * (256 - k) + (shine.rim >> 8 & 255) * k) >> 8;
        blue = (blue * (256 - k) + (shine.rim >> 16) * k) >> 8;
      }
      red = fx::min(red, 255u), green = fx::min(green, 255u), blue = fx::min(blue, 255u);
      if (edge > kInside * 16 - 8)
        Pen::blend(o, Rgb(uint8_t(red), uint8_t(green), uint8_t(blue)), (kInside * 16 + 8 - edge) * 16);
      else
        o[0] = uint8_t(red), o[1] = uint8_t(green), o[2] = uint8_t(blue);
    }
  }
}

void LowOrbit::draw_probe_(Pen &pen, int x, int y, int side, bool blinks) const {
  static constexpr Drawing kProbe = drawing(kProbeRows);
  static constexpr Inks kInks = make_inks(kProbeInks);
  for (int j = 0; j < kProbe.h; j++)
    for (int i = 0; i < kProbe.w; i++)
      if (const char key = kProbe.rows[j][i]; key != '.')
        pen.put(x + side * (i - kProbeColumn), y + j - kProbeRow, kInks.of[uint8_t(key)]);
  if (blinks) {
    pen.put(x, y + 3, Rgb(255, 60, 50));
    pen.glow(float(x), float(y + 3), 4, Rgb(255, 50, 40), 0.6f);
  }
}

// The name of the world, that comes letter by letter and goes the same way.
void LowOrbit::draw_name_(Pen &pen, const Moment &now, const BodyArt &art) const {
  const float since = std::min(now.at - 40, 220 - now.at);
  const int letters = std::min(int(since / 3), row_length(art.name));
  if (since <= 0)
    return;
  const int x = now.side > 0 ? 8 : kWidth - Pen::text_width(art.name, 2) - 8;
  pen.text(art.name, x + 1, 49, Rgb(0, 0, 0), 2, letters, 256);
  pen.veil(x - 3, 45, std::max(letters * 8 - 2, 0) + 6, 16, Rgb(4, 6, 14), int(115 * std::min(since / 14, 1.0f)));
  pen.text(art.name, x, 48, pen::mixed(art.tint, Rgb(255, 255, 255), 0.5f), 2, letters, 256);
}

}  // namespace orrery
}  // namespace megazillo
