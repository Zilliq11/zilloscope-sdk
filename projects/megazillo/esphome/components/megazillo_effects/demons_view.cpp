#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "demons_view.h"

#include <algorithm>
#include <cmath>
#include <type_traits>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "demons_art.h"
#include "pen.h"

namespace megazillo {
namespace demons {

using namespace zilloscope;

namespace {

static_assert(View::kColumns == Pen::kWidth && View::kRows == Pen::kHeight, "the display");

constexpr float kFocal = 100, kPerFocal = 1 / kFocal, kCentre = 95.5f;
constexpr float kFigure = 40;         // rows of a drawing to a cell
constexpr int kDown = Pen::kWidth * 3;  // bytes, from a pixel to the one under it

// Fixed point. A place on a pattern is a fraction of a cell in 2^-32: it goes round by itself. For a floor it is a
// product: what depends on the column and the floor (2^-12) by what depends on the row (2^-20).
constexpr float kPerCell = 4294967040.0f;  // the largest float under 2^32
constexpr float kInverseOne = 1 << 20, kRayOne = 1 << 12;
constexpr int kReachOne = 1024;
constexpr int kLight = 128;  // the whole colour

constexpr float kNearest = 0.2f, kFarthest = 24;  // cells, for what stands in the world

constexpr Drawing kBodies[4][3] = {
    {drawing(kFiendStep), drawing(kFiendPass), drawing(kFiendStrike)},
    {drawing(kBruteStep), drawing(kBrutePass), drawing(kBruteStrike)},
    {drawing(kSkullStep), drawing(kSkullPass), drawing(kSkullStrike)},
    {drawing(kLordStep), drawing(kLordPass), drawing(kLordStrike)},
};
constexpr int kStrikes = 2;  // the last one of each
constexpr Drawing kFindBodies[] = {drawing(kMedkit), drawing(kShells), drawing(kArmor)};  // of rooms 1 to 3
constexpr Drawing kKegBody = drawing(kBarrel);

enum What : uint8_t { FOE, FIND, KEG, SHOT, EVENT, GATE };

uint32_t fraction(float v) { return uint32_t(fx::wrapf(v, 1) * kPerCell); }
constexpr uint32_t packed(int r, int g, int b) { return uint32_t(r) | uint32_t(g) << 8 | uint32_t(b) << 16; }
void write(uint8_t *q, uint32_t color) {
  q[0] = uint8_t(color);
  q[1] = uint8_t(color >> 8);
  q[2] = uint8_t(color >> 16);
}

// The fog of a place, ready for its colours: red and blue in one word, green in the other, with half a unit to round.
struct Fog {
  uint32_t ends, middle;
};
// A colour of the stones in the light, `light` 128ths of it, and the fog over it: red and blue are worked out together.
// kSafe: no channel goes past 255.
template<bool kSafe> inline void shine(uint8_t *q, uint32_t color, uint32_t light, const Fog &fog) {
  const uint32_t ends = (color & 0xff00ff) * light + fog.ends, middle = (color >> 8 & 0xff) * light + fog.middle;
  if (kSafe) {
    q[0] = uint8_t(ends >> 7);
    q[1] = uint8_t(middle >> 7);
    q[2] = uint8_t(ends >> 23);
  } else {
    q[0] = uint8_t(std::min<uint32_t>((ends & 0xffff) >> 7, 255));
    q[1] = uint8_t(std::min<uint32_t>(middle >> 7, 255));
    q[2] = uint8_t(std::min<uint32_t>(ends >> 23, 255));
  }
}

// The colours of the drawings in a light (256: as they are), then `part` 256ths of the way to one.
void light_inks(uint32_t *inks, float light, Rgb to = Rgb(), int part = 0) {
  const int k = int(light * 256);
  const auto channel = [&](int c, int end) {
    const int lit = c * k >> 8;
    return std::min(255, lit + ((end - lit) * part >> 8));
  };
  for (const Ink &ink : kInks)
    inks[uint8_t(ink.key)] = packed(channel(ink.color.r, to.r), channel(ink.color.g, to.g), channel(ink.color.b, to.b));
}

// A disc over what is there, k 256ths of it.
void veil_disc(float cx, float cy, float r, Pen &pen, Rgb c, int k) {
  Pen::rows_of_disc(cx, cy, r, [&](int y, int left, int right) { pen.veil(left, y, right - left + 1, 1, c, k); });
}

// The balls of fire of an explosion, each one over the others, k 256ths of it. They may all cover the whole view: the
// balls over each pixel are counted, and it is drawn once.
constexpr int kBalls = 9;
struct Ball {
  float x, y, r;
};
void veil_balls(const Ball (&balls)[kBalls], Pen &pen, Rgb c, int k) {
  int parts[kBalls + 1] = {};  // of the colour, by the number of balls
  for (int i = 1, rest = 256; i <= kBalls; i++) {
    rest = rest * (256 - k) >> 8;
    parts[i] = 256 - rest;
  }
  for (int y = 0; y < Pen::kHeight; y++) {
    int8_t edges[Pen::kWidth + 1] = {};  // the balls that begin at a pixel, less those that end before it
    int first = Pen::kWidth, last = -1;
    for (const Ball &ball : balls) {
      const float dy = float(y) - ball.y, square = ball.r * ball.r - dy * dy;
      if (square < 0)
        continue;
      const float half = std::sqrt(square);
      const int left = std::max(0, pen::ceil(ball.x - half));
      const int right = std::min(Pen::kWidth - 1, pen::floor(ball.x + half));
      if (left > right)
        continue;
      edges[left]++;
      edges[right + 1]--;
      first = std::min(first, left);
      last = std::max(last, right);
    }
    uint8_t *q = pen.row(y) + first * 3;
    for (int x = first, over = 0; x <= last; x++, q += 3) {
      over += edges[x];
      if (over)
        Pen::blend(q, c, parts[over]);
    }
  }
}

}  // namespace

View::View() : stones_(new Stones), windows_(new Windows), tables_(new Tables) {
  for (int i = 0; i < 256; i++)
    tables_->sine[i] = int8_t(fx::round_js(127 * fx::isin(i)));
  for (int column = 0; column < kColumns; column++)
    bearings_[column] = uint16_t(int(direction(kFocal, float(column) - kCentre) * 256));
  for (int i = 0; i < 32 * 32; i++)
    ashes_[i] = uint8_t(hash32(uint32_t(i & 31), uint32_t(i >> 5), 3) % 16);
  std::fill(leds_at_, leds_at_ + Stones::kSide, -1);
}

void View::prepare(int place, int rows) {
  if (place == stones_->place())
    return;
  if (next_stones_.place() != place)
    next_stones_.begin(place);
  next_stones_.paint(rows);
}

void View::draw(Pen &pen, const Game &game, int place, int high) {
  if (stones_->place() != place) {
    prepare(place, Stones::kRows);
    *stones_ = next_stones_;
  }
  look_(game, place, high);
  draw_columns_(pen);
  draw_things_(pen);
}

// ======================= what holds for a whole picture =======================

void View::look_(const Game &game, int place, int high) {
  game_ = &game;
  place_ = place;
  high_ = high;
  at_ = game.at();
  float shake = 0;
  glow_ = 0;
  for (int i = 0; i < game.event_count(); i++) {
    const Game::Event &event = game.event(i);
    const int age = at_ - event.at;
    if (event.what != Game::What::BLAST || age >= 9)
      continue;
    shake += float(9 - age) * 0.16f * event.size;
    if (age < 8 && glow_ == 0)
      glow_ = 0.3f * (1 - float(age) / 8);
  }
  const int since = at_ - game.fired();
  flash_ = since < 2 ? 0.35f : 0;
  middle_ = float(high >> 1) - 0.5f + (at_ & 1 ? shake : -shake) + (since < 5 && game.gun() != CHAINGUN ? 1.4f : 0);
  eye_ = game.eye() + 0.014f * fx::wave(game.walked() * 300);
  here_x_ = fraction(game.x());
  here_y_ = fraction(game.y());
  for (int y = 0; y < high; y++)
    tables_->inverse[y] = uint32_t(kInverseOne / std::max(0.3f, std::fabs(float(y) - middle_)));

  const Level &level = game.level();
  constexpr int kDim = 2;  // the room where the lamps flicker
  const float flicker = hash32(uint32_t(at_ >> 2), 5) % 7 == 0 ? 0.6f : 1.0f;
  const auto survey = [&](const Level::Flat &from, Flat &to, float drop) {
    to.drop = drop * kFocal;
    to.light = from.light * (from.room == kDim ? flicker : 1.0f);
    to.lit = false;
  };
  for (int i = 0; i < level.floor_count(); i++)
    survey(level.floor_at(i), tables_->floors[i], eye_ - level.floor_at(i).height);
  for (int i = 0; i < level.ceiling_count(); i++)
    survey(level.ceiling_at(i), tables_->ceilings[i], level.ceiling_at(i).height - eye_);

  const Rgb fog = kPlaces[place].fog;
  constexpr uint32_t kHalf = kLight / 2;
  fog_ends_ = (uint32_t(fog.r) * kLight + kHalf) | (uint32_t(fog.b) * kLight + kHalf) << 16;
  fog_middle_ = uint32_t(fog.g) * kLight + kHalf;
  const int room = 256 * kLight - 1 - (std::max({fog.r, fog.g, fog.b}) * kLight + int(kHalf));
  for (int i = 0; i < Stones::kPatterns; i++)
    safe_[i] = room / std::max(1, stones_->brightest(i));
  sky_ready_ = false;
}

// The light that reaches the eye, from a place in this light: less from afar.
float View::light_(float light, float far) const {
  float all = light * (1.25f - far * 0.075f) + glow_;
  if (flash_ > 0)
    all += flash_ / (0.6f + far * 0.3f);
  return std::clamp(all, 0.06f, 1.35f);
}

// The light of each row of a floor or a ceiling: a row of it is all at one distance.
void View::shade_(Flat &flat) {
  flat.lit = true;
  flat.brightest = 0;
  for (int y = 0; y < high_; y++) {
    const float far = flat.drop * float(tables_->inverse[y]) * (1 / kInverseOne);
    flat.shades[y] = uint8_t(light_(flat.light, far) * kLight);
    flat.brightest = std::max(flat.brightest, flat.shades[y]);
  }
}

// ======================= the walls, the floors, the ceilings =======================

// Column after column. Between two changes of the floor or of the ceiling, the ray crosses cells that are all the same:
// nothing is worked out there.
void View::draw_columns_(Pen &pen) {
  const Level::Cell *cells = game_->level().cells();
  Tables &tables = *tables_;
  Windows &windows = *windows_;
  const float cos = game_->cos(), sin = game_->sin(), x = game_->x(), y = game_->y();
  const int start_x = int(x), start_y = int(y);
  const float in_x = x - float(start_x), in_y = y - float(start_y);
  const bool blinks = place_ == BASE && (at_ >> 3 & 1);
  int seen = -1, pattern_seen = 0;  // the last wall met
  most_windows_ = 0;

  for (int column = 0; column < kColumns; column++) {
    const float side = (float(column) - kCentre) * kPerFocal;
    const float ray_x = cos - sin * side, ray_y = sin + cos * side;
    const float step_x = std::fabs(1 / (ray_x != 0 ? ray_x : 1e-6f));
    const float step_y = std::fabs(1 / (ray_y != 0 ? ray_y : 1e-6f));
    float next_x = (ray_x < 0 ? in_x : 1 - in_x) * step_x, next_y = (ray_y < 0 ? in_y : 1 - in_y) * step_y;
    const int go_x = ray_x < 0 ? -1 : 1, go_y = ray_y < 0 ? -Level::kSide : Level::kSide;
    int cell = Level::cell(start_x, start_y), top = 0, bottom = high_ - 1, count = 0;
    uint8_t *const pixels = pen.row(0) + column * 3;
    float far;
    for (;;) {
      const Level::Cell here = cells[cell];
      uint16_t next;
      bool along;  // the next cell is entered through a side along x
      do {
        along = !(next_x < next_y);
        if (along) {
          far = next_y;
          next_y += step_y;
          cell += go_y;
        } else {
          far = next_x;
          next_x += step_x;
          cell += go_x;
        }
        next = cells[cell].flats;
      } while (next == here.flats);
      far = std::max(0.02f, far);
      if (count < window_limit_) {
        windows.top[column][count] = uint8_t(top);
        windows.bottom[column][count] = uint8_t(bottom);
        count++;
      }
      windows.reach[column][count - 1] = uint16_t(std::min(far, 60.0f) * kReachOne);

      Flat &floor = tables.floors[here.flats & 255], &ceiling = tables.ceilings[here.flats >> 8];
      const float near = 1 / far;
      if (const int first = std::max(top, pen::ceil(middle_ + floor.drop * near)); first <= bottom) {
        const Level::Ground ground = game_->level().floor_at(here.flats & 255).ground;
        uint8_t *q = pixels + first * kDown;
        if (ground == Level::Ground::POOL)
          draw_pool_(q, first, bottom, floor, ray_x, ray_y);
        else
          draw_flat_(q, first, bottom, floor, ground == Level::Ground::CRATE ? Stones::CRATE : Stones::FLOOR, ray_x,
                     ray_y);
        bottom = first - 1;
      }
      if (const int last = std::min(bottom, pen::floor(middle_ - ceiling.drop * near)); last >= top) {
        if (game_->level().ceiling_at(here.flats >> 8).sky)
          draw_sky_(pixels + top * kDown, column, top, last);
        else
          draw_flat_(pixels + top * kDown, top, last, ceiling, Stones::ROOF, ray_x, ray_y);
        top = last + 1;
      }
      if (top > bottom)
        break;

      const float across = along ? x + ray_x * far : y + ray_y * far;  // on the side that is met
      const int shade = int(light_(floor.light, far) * (along ? 0.8f : 1.0f) * kLight);
      const float step = far * kPerFocal;  // from a row to the next one, in cells
      // Rows `first` to `last` of the side that is met, whose pattern begins `high` cells over the eye
      const auto wall = [&](int first, int last, int pattern, float high) {
        const float from = high + (float(first) - middle_) * step;
        draw_wall_(pixels + first * kDown, first, last, pattern, across, from, step, shade);
      };
      if (next == Level::kSolid) {
        if (here.passage) {
          pattern_seen = Stones::PASSAGE;
          seen = -1;
        } else if (cell != seen) {
          seen = cell;
          pattern_seen = hash32(uint32_t(cell), 7) % 4 == 0 ? Stones::OTHER_WALL : Stones::WALL;
        }
        wall(top, bottom, pattern_seen, float(pen::ceil(game_->level().ceiling_at(here.flats >> 8).height)) - eye_);
        if (blinks && pattern_seen == Stones::OTHER_WALL)
          draw_leds_(pixels, top, bottom, int(fx::wrapf(across, 1) * Stones::kSide) & (Stones::kSide - 1));
        break;
      }
      if (const Flat &higher = tables.floors[next & 255]; higher.drop < floor.drop) {  // a step up
        const int first = std::max(top, pen::ceil(middle_ + higher.drop * near));
        const bool crate = game_->level().floor_at(next & 255).ground == Level::Ground::CRATE;
        if (first <= bottom)
          wall(first, bottom, crate ? Stones::CRATE : Stones::STEP, -higher.drop * kPerFocal);
        bottom = std::min(bottom, first - 1);
      }
      if (const Flat &lower = tables.ceilings[next >> 8]; lower.drop < ceiling.drop) {  // the wall over a passage
        const int last = std::min(bottom, pen::floor(middle_ - lower.drop * near));
        if (last >= top)
          wall(top, last, Stones::WALL, ceiling.drop * kPerFocal);
        top = std::max(top, last + 1);
      }
      if (top > bottom)
        break;
    }
    windows.count[column] = uint8_t(count);
    windows.wall[column] = uint16_t(std::min(far, 60.0f) * kReachOne);
    most_windows_ = std::max(most_windows_, count);
  }
}

// The rows `top` to `bottom` of a floor or a ceiling, q the first one.
void View::draw_flat_(uint8_t *q, int top, int bottom, Flat &flat, int pattern, float ray_x, float ray_y) {
  if (!flat.lit)
    shade_(flat);
  const uint8_t *texels = stones_->texels(pattern);
  const uint32_t *colors = stones_->colors(), *inverse = &tables_->inverse[top];
  const uint8_t *shades = &flat.shades[top];
  const uint32_t go_x = uint32_t(int32_t(ray_x * flat.drop * kRayOne));
  const uint32_t go_y = uint32_t(int32_t(ray_y * flat.drop * kRayOne));
  const uint32_t from_x = here_x_, from_y = here_y_;
  const Fog fog{fog_ends_, fog_middle_};
  const auto walk = [&](auto safe) {
    for (int count = bottom - top; count >= 0; count--, q += kDown) {
      const uint32_t away = *inverse++, u = from_x + go_x * away, v = from_y + go_y * away;
      shine<decltype(safe)::value>(q, colors[texels[(v >> 22 & 0x3e0) | u >> 27]], *shades++, fog);
    }
  };
  if (flat.brightest <= safe_[pattern])
    walk(std::true_type());
  else
    walk(std::false_type());
}

// The same for a pool, which shines by itself and sways: over four cells, for the waves are long.
void View::draw_pool_(uint8_t *q, int top, int bottom, const Flat &flat, float ray_x, float ray_y) {
  const uint8_t *texels = stones_->texels(Stones::POOL);
  const uint32_t *colors = stones_->colors(), *inverse = &tables_->inverse[top];
  const uint32_t go_x = uint32_t(int32_t(ray_x * flat.drop * kRayOne));
  const uint32_t go_y = uint32_t(int32_t(ray_y * flat.drop * (kRayOne / 4)));
  const uint32_t from_x = here_x_, from_y = (here_y_ >> 2) + (uint32_t(game_->y()) << 30);
  const uint32_t slide = uint32_t(at_ / 3);
  const int8_t *sine = tables_->sine;
  const Fog fog{fog_ends_, fog_middle_};
  for (int count = bottom - top; count >= 0; count--, q += kDown) {
    const uint32_t away = *inverse++, u = from_x + go_x * away, v = from_y + go_y * away;
    const int sway = (sine[(uint32_t(at_ * 3) + (v >> 24)) & 255] + 32) >> 6;  // two pixels
    const uint32_t row = ((v >> 25) + slide) & 31, across = ((u >> 27) + uint32_t(sway)) & 31;
    shine<false>(q, colors[texels[row << 5 | across]], kLight, fog);
  }
}

// The rows of a wall or a step. from: under the start of its pattern, in cells, at the first of these rows; step: to
// the next row.
void View::draw_wall_(uint8_t *q, int top, int bottom, int pattern, float across, float from, float step, int shade) {
  const uint8_t *texels = stones_->texels(pattern) + (int(fx::wrapf(across, 1) * Stones::kSide) & (Stones::kSide - 1));
  const uint32_t *colors = stones_->colors();
  uint32_t v = fraction(from);
  const uint32_t go = uint32_t(step * kPerCell), light = uint32_t(shade);
  const Fog fog{fog_ends_, fog_middle_};
  const auto walk = [&](auto safe) {
    for (int count = bottom - top; count >= 0; count--, q += kDown, v += go)
      shine<decltype(safe)::value>(q, colors[texels[v >> 22 & 0x3e0]], light, fog);
  };
  if (shade <= safe_[pattern])
    walk(std::true_type());
  else
    walk(std::false_type());
}

// The lamps of a computer that blink, on the rows of the display; pixels: the first row of the column.
void View::draw_leds_(uint8_t *pixels, int top, int bottom, int across) {
  uint32_t *leds = leds_[across];
  const int now = at_ >> 3;
  if (leds_at_[across] != now) {
    leds_at_[across] = now;
    leds[0] = leds[1] = 0;
    for (int y = 0; y < kRows; y++)
      if (hash32(uint32_t(across), uint32_t(y), uint32_t(now)) % 23 == 0)
        leds[y >> 5] |= 1u << (y & 31);
  }
  for (int y = top; y <= bottom; y++)
    if (leds[y >> 5] >> (y & 31) & 1)
      Pen::write(pixels + y * kDown, kLedBlink);
}

// ======================= the sky =======================

// A column of the sky: its colour goes from low to high, clouds bring the low one higher; hills in front of it. All of
// it turns with the eye: whole waves in a turn.
void View::draw_sky_(uint8_t *q, int column, int top, int bottom) {
  const PlaceColors &place = kPlaces[place_];
  Tables &tables = *tables_;
  if (sky_place_ != place_) {
    sky_place_ = place_;
    for (int i = 0; i <= 64; i++) {
      const Rgb c = pen::mixed(place.sky[1], place.sky[0], float(i) / 64);
      sky_colors_[i] = packed(c.r, c.g, c.b);
    }
  }
  if (!sky_ready_) {
    sky_ready_ = true;
    for (int y = 0; y < high_; y++)
      tables.sky[y] = uint8_t(std::clamp((middle_ - float(y) - 6) * (64.0f / 26), 0.0f, 64.0f));
  }
  const uint32_t bearing = uint16_t(int(game_->angle() * 256) + bearings_[column]);  // 65536 a turn
  const auto wave = [&](uint32_t times, int from) {  // so many waves in a turn
    return fx::wave(float((bearing * times) & 0xffff) / 256 + float(from));
  };
  const float ridge = 9 + 5 * wave(5, 0) + 4 * wave(11, 90) + 2 * wave(25, 0);
  const int hill = std::max(top, pen::floor(middle_ - ridge) + 1);  // the first row of the hills

  // Two waves that cross, in 256ths of a step of the sine table: five steps and nine steps a row
  const float high = middle_ - float(top);
  uint32_t one = bearing * 3 + uint32_t(int((high * 5 + float(at_ % 640) * 0.4f) * 256));
  uint32_t two = bearing * 7 - uint32_t(int((high * 9 + float(at_ % 2560) * 0.3f) * 256));
  const int8_t *sine = tables.sine;
  uint8_t *p = q;
  const int last = std::min(bottom, hill - 1);
  for (int y = top; y <= last; y++, p += kDown, one -= 5 * 256, two += 9 * 256) {
    const int cloud = std::max(0, sine[one >> 8 & 255] + sine[two >> 8 & 255] - 89);
    write(p, sky_colors_[tables.sky[y] * (256 - cloud) >> 8]);
  }
  if (place.stars) {  // one at most in a column of the sky
    const int star = int(hash32(bearing * 603 >> 16, 1) % 90);
    if (star >= top && star <= last)
      Pen::write(q + (star - top) * kDown, kStar);
  }
  if (hill > bottom)
    return;
  p = q + (hill - top) * kDown;
  const int slope = int(0.5f * 256 / ridge);  // darker at the foot
  int light = int((0.7f + 0.5f * (middle_ - float(hill)) / ridge) * 256);
  for (int y = hill; y <= bottom; y++, p += kDown, light -= slope) {
    p[0] = uint8_t(place.hill.r * light >> 8);
    p[1] = uint8_t(place.hill.g * light >> 8);
    p[2] = uint8_t(place.hill.b * light >> 8);
  }
}

// ======================= what stands in the world =======================

float View::light_at_(float x, float y, float far) const {
  const Level &level = game_->level();
  const int cell = Level::cell(int(x), int(y));
  return light_(level.solid(cell) ? 0.6f : level.floor(cell).light, far);
}

// Where a place is on the display; false behind the eye, or behind a wall.
bool View::spot_(float x, float y, float height, Spot &spot) const {
  const float dx = x - game_->x(), dy = y - game_->y();
  const float far = dx * game_->cos() + dy * game_->sin(), side = dy * game_->cos() - dx * game_->sin();
  if (far < kNearest)
    return false;
  const float scale = kFocal / far;
  spot = {96 + side * scale, middle_ + (eye_ - height) * scale, scale};
  if (!(spot.x > -1000 && spot.x < 1000))
    return false;
  const int column = pen::round(spot.x);
  return column < 0 || column >= kColumns || int(windows_->wall[column]) >= int((far - 0.3f) * kReachOne);
}

// A drawing that stands in the world on `height`, cut by the walls and by the floors in front of it. flat: how much of
// its height is left. burnt: the pixels gone, in 16ths.
void View::stand_(Pen &pen, const Drawing &body, float x, float y, float height, float size, float flat,
                  const uint32_t *inks, int burnt) {
  const float dx = x - game_->x(), dy = y - game_->y();
  const float far = dx * game_->cos() + dy * game_->sin(), side = dy * game_->cos() - dx * game_->sin();
  if (far < 0.25f)
    return;
  const float scale = kFocal / far, zoom = scale / kFigure * size;
  const float left = 96 + side * scale - float(body.w) * zoom / 2, wide = float(body.w) * zoom;
  const float foot = middle_ + (eye_ - height) * scale, tall = float(body.h) * zoom * flat;
  if (left >= kColumns || left + wide <= 0 || foot <= 0 || foot - tall >= float(high_))
    return;
  constexpr float kOne = 65536;
  const float per_column = kOne / zoom, per_row = per_column / flat;
  const int first_column = std::max(0, pen::ceil(left)), last_column = std::min(kColumns, pen::ceil(left + wide)) - 1;
  const int first = std::max(0, pen::ceil(foot - tall)), last = std::min(high_, pen::ceil(foot)) - 1;
  const int go_u = int(per_column), go_v = int(per_row);
  int u = int((float(first_column) - left) * per_column);
  const int first_v = std::max(0, int((float(first) - foot + tall) * per_row));
  const int near = int((far - 0.02f) * kReachOne), hidden = int((far - 0.35f) * kReachOne);
  const Windows &windows = *windows_;
  for (int column = first_column; column <= last_column; column++, u += go_u) {
    const uint16_t *reach = windows.reach[column];
    const int count = windows.count[column] - 1;
    int i = 0;
    while (i < count && reach[i] < near)
      i++;
    if (reach[i] < hidden)
      continue;
    const int top = std::max(first, int(windows.top[column][i]));
    const int bottom = std::min(last, int(windows.bottom[column][i]));
    const int across = std::min(u >> 16, body.w - 1);
    int v = first_v + (top - first) * go_v;
    uint8_t *q = pen.row(top) + column * 3;
    for (int row = top; row <= bottom; row++, q += kDown, v += go_v) {
      const int down = std::min(v >> 16, body.h - 1);
      const uint8_t key = uint8_t(body.rows[down][across]);
      if (key != '.' && (burnt <= 0 || ashes_[(down & 31) << 5 | (across & 31)] >= burnt))
        write(q, inks[key]);
    }
  }
}

void View::draw_things_(Pen &pen) {
  const Game &game = *game_;
  constexpr int kMost =
      Level::kMostFoes + Level::kMostFinds + Level::kMostKegs + Game::kMostShots + Game::kMostEvents + 1;
  Item items[kMost];
  int count = 0;
  const Level::Stop &gate = game.level().stop(Level::kStops - 1);
  // The farthest first; at the same distance, as they come
  const auto add = [&](What what, int index, float x, float y) {
    const float far = (x - game.x()) * game.cos() + (y - game.y()) * game.sin();
    if (!(far >= kNearest && far <= kFarthest))
      return;
    int i = count++;
    for (; i > 0 && items[i - 1].far < far; i--)
      items[i] = items[i - 1];
    items[i] = {far, what, uint8_t(index)};
  };
  for (int i = 0; i < game.foe_count(); i++)
    add(FOE, i, game.foe(i).x, game.foe(i).y);
  for (int i = 0; i < game.find_count(); i++)
    if (!game.find(i).taken)
      add(FIND, i, game.find(i).x, game.find(i).y);
  for (int i = 0; i < game.keg_count(); i++)
    if (!game.keg(i).gone)
      add(KEG, i, game.keg(i).x, game.keg(i).y);
  for (int i = 0; i < game.shot_count(); i++)
    add(SHOT, i, game.shot(i).x, game.shot(i).y);
  for (int i = 0; i < game.event_count(); i++)
    add(EVENT, i, game.event(i).x, game.event(i).y);
  add(GATE, 0, float(gate.x) + 0.5f, float(gate.y) + 0.5f);

  uint32_t inks[128];
  for (int i = 0; i < count; i++) {
    const int index = items[i].index;
    const float far = items[i].far;
    switch (items[i].what) {
      case FOE:
        draw_foe_(pen, game.foe(index), far);
        break;
      case FIND: {
        const Game::Find &find = game.find(index);
        light_inks(inks, 1.05f);
        stand_(pen, kFindBodies[find.room - 1], find.x, find.y,
               game.ground(find.x, find.y) + 0.02f + 0.02f * fx::isin(at_ * 6), 0.8f, 1, inks, 0);
        break;
      }
      case KEG: {
        const Game::Keg &keg = game.keg(index);
        light_inks(inks, light_at_(keg.x, keg.y, far));
        stand_(pen, kKegBody, keg.x, keg.y, game.ground(keg.x, keg.y), 0.9f, 1, inks, 0);
        break;
      }
      case SHOT:
        draw_shot_(pen, game.shot(index));
        break;
      case EVENT:
        draw_event_(pen, game.event(index));
        break;
      default:
        draw_gate_(pen, far);
    }
  }
}

void View::draw_foe_(Pen &pen, const Game::Foe &foe, float far) {
  if (foe.dead) {
    draw_remains_(pen, foe, far);
    return;
  }
  const Nature &nature = kNatures[foe.kind];
  const float ground = game_->ground(foe.x, foe.y);
  const float over = nature.height * (1 + 0.3f * fx::wave(float(at_ * 7) + foe.x * 50));
  const int striking = at_ - foe.struck;
  const bool hit = game_->gun() != CHAINGUN && at_ - foe.hit < 4;  // it would never stop under the chaingun
  const bool strikes = striking >= 0 && striking < Game::kStrike;
  // Those that walk are a little brighter than what is around them; the one in flames shines
  const float light = nature.height > 0 ? 1.1f : std::clamp(light_at_(foe.x, foe.y, far) + 0.2f, 0.3f, 1.25f);
  uint32_t inks[128];
  light_inks(inks, light, kStruck, hit ? 141 : 0);
  stand_(pen, kBodies[foe.kind][strikes ? kStrikes : foe.walked >> 3 & 1], foe.x, foe.y, ground + over, 1, 1, inks, 0);
  if (Spot spot; nature.fires && striking >= 3 && striking < 10 && spot_(foe.x, foe.y, ground + 0.85f, spot))
    pen.glow(spot.x, spot.y, spot.scale * 0.2f, kHandFire, 1);
}

// A demon that is dead sinks and burns, throws embers, and leaves ashes.
void View::draw_remains_(Pen &pen, const Game::Foe &foe, float far) {
  constexpr int kBurns = 16, kEmbers = 26, kGlows = 200;
  const int age = at_ - foe.dead;
  const float ground = game_->ground(foe.x, foe.y);
  if (age < kBurns) {
    const float left = 1 - float(age) / kBurns;
    uint32_t inks[128];
    light_inks(inks, light_at_(foe.x, foe.y, far), kBurning, age * 256 / kBurns);
    stand_(pen, kBodies[foe.kind][kStrikes], foe.x, foe.y, ground + kNatures[foe.kind].height * left,
           1 + float(age) * 0.012f, 1 - float(age) / 20, inks, age - 4);
  }
  Spot spot;
  if (!spot_(foe.x, foe.y, ground, spot))
    return;
  if (age < kEmbers) {
    const float e = float(age);
    for (uint32_t i = 0; i < 16; i++) {
      const uint32_t draw = hash32(i, uint32_t(foe.dead));
      const float aside = float(draw % 100) / 50 - 1, rise = 0.4f + float((draw >> 8) % 100) / 100;
      pen.add(pen::floor(spot.x + aside * e * spot.scale * 0.02f),
              pen::floor(spot.y - spot.scale * (0.35f + rise * e * 0.05f - e * e * 0.0016f)),
              i & 1 ? kEmberLight : kEmber, 256 - age * 256 / kEmbers);
    }
  }
  if (age <= 8 || far >= 10)
    return;
  const float half = spot.scale * 0.26f, inverse = 1 / half;
  const int part = 230 * std::min(age, 14) / 14;
  const int centre = pen::floor(spot.x), foot = pen::floor(spot.y);
  const int first = std::max(-pen::floor(half), -centre), last = std::min(pen::floor(half), kColumns - 1 - centre);
  for (int i = first; i <= last; i++) {
    const float off = float(i) * inverse, high = std::max(1.0f, half * 0.3f * (1 - off * off));
    for (int j = std::max(0, foot - high_ + 1); float(j) < high && j <= foot; j++) {
      const bool glows = age < kGlows && hash32(uint32_t(i), uint32_t(j), uint32_t(at_ >> 3)) % 9 == 0;
      Pen::blend(pen.row(foot - j) + (centre + i) * 3, glows ? kGlowingAsh : kAshes, part);
    }
  }
}

// The gate: a ring of lights on the ground, sparks that go up from it.
void View::draw_gate_(Pen &pen, float far) {
  const Level::Stop &gate = game_->level().stop(Level::kStops - 1);
  const float x = float(gate.x) + 0.5f, y = float(gate.y) + 0.5f;
  Spot spot;
  if (far >= 14 || !spot_(x, y, game_->ground(x, y), spot))
    return;
  for (uint32_t i = 0; i < 40; i++) {
    const uint32_t draw = hash32(i, 77);
    const float rise = fx::wrapf(float((draw >> 8) % 100) / 100 + float(at_) * 0.012f, 1);
    const float aside = float(draw % 200) / 100 - 1;
    const float wide = spot.scale * 0.36f * std::sqrt(1 - std::min(1.0f, aside * aside) * 0.5f);
    pen.add(pen::floor(spot.x + aside * wide), pen::floor(spot.y - rise * spot.scale * 1.05f), kPlaces[place_].ink,
            int(230 * (1 - rise)));
    if (i < 24)
      pen.add(pen::floor(spot.x + fx::icos(int(i) * 11) * spot.scale * 0.4f),
              pen::floor(spot.y + fx::isin(int(i) * 11) * spot.scale * 0.09f), kGateSpark, 205);
  }
}

void View::draw_shot_(Pen &pen, const Game::Shot &shot) {
  Spot spot;
  if (!spot_(shot.x, shot.y, shot.z, spot))
    return;
  const float r = std::clamp(spot.scale * 0.07f, 1.0f, 7.0f);
  if (shot.ours) {
    pen.glow(spot.x, spot.y, r * 3, kRocketGlow, 0.8f);
    pen.disc(spot.x, spot.y, r * 0.8f, kRocketBody);
    return;
  }
  pen.glow(spot.x, spot.y, r * 2.8f, kBallGlow, 0.9f);
  Pen::rows_of_disc(spot.x, spot.y, r, [&](int y, int left, int right) {
    const float dy = float(y) - spot.y;
    for (int x = left; x <= right; x++) {
      const float dx = float(x) - spot.x;
      pen.put(x, y, pen::mixed(kBallHeart, kBallEdge, std::min(1.0f, (dx * dx + dy * dy) / (r * r))));
    }
  });
}

void View::draw_event_(Pen &pen, const Game::Event &event) {
  constexpr int kPuff = 9, kSpark = 12, kBlast = 22, kHeart = 13;
  const int age = at_ - event.at;
  Spot spot;
  if (age >= (event.what == Game::What::PUFF ? kPuff : event.what == Game::What::SPARK ? kSpark : kBlast) ||
      !spot_(event.x, event.y, event.z, spot))
    return;
  const float e = float(age);
  if (event.what == Game::What::PUFF) {
    veil_disc(spot.x, spot.y - e * spot.scale * 0.012f, std::max(1.0f, spot.scale * 0.045f), pen,
              age < 3 ? kPuffHot : kPuffSmoke, 256 - age * 256 / kPuff);
    return;
  }
  if (event.what == Game::What::SPARK) {
    pen.glow(spot.x, spot.y, spot.scale * (0.1f + e * 0.02f), kSparkFire, 1 - e / kSpark);
    return;
  }
  // Nine balls of fire that cool, around a heart that is gone before them
  const float r = spot.scale * 0.09f * event.size * std::sqrt(e + 1), left = 1 - e / kBlast;
  pen.glow(spot.x, spot.y, r * 2.4f, kBlastGlow, left);
  Ball balls[kBalls];
  for (int i = 0; i < kBalls; i++) {
    const int angle = i * 28 + event.at * 31;
    const float away = r * (0.35f + float(hash32(uint32_t(i), uint32_t(event.at)) % 60) / 100);
    balls[i] = {spot.x + fx::icos(angle) * away, spot.y + fx::isin(angle) * away * 0.9f - e * 0.2f,
                r * 0.55f * (0.5f + left * 0.6f)};
  }
  veil_balls(balls, pen, kBlastFire[age < 4 ? 0 : age < 11 ? 1 : age < 16 ? 2 : 3],
             int(std::min(1.0f, left * 1.5f) * 256));
  if (age >= kHeart)
    return;
  // From its middle, 1.4 less a square: from a pixel to the next one, the square grows by a little more each time
  constexpr float kOne = 65536;
  const float strength = 256 * (1 - e / kHeart), fall = strength / (r * r * 0.38f);
  const int most = int(strength * kOne), bend = int(2 * fall * kOne);
  Pen::rows_of_disc(spot.x, spot.y, r * 0.62f, [&](int y, int from, int to) {
    const float dx = float(from) - spot.x, dy = float(y) - spot.y;
    int part = int((1.4f * strength - (dx * dx + dy * dy) * fall) * kOne), change = int(-(2 * dx + 1) * fall * kOne);
    uint8_t *q = pen.row(y) + from * 3;
    for (int x = from; x <= to; x++, q += 3, part += change, change -= bend)
      Pen::blend(q, kBlastHeart, std::clamp(part, 0, most) >> 16);
  });
}

}  // namespace demons
}  // namespace megazillo
