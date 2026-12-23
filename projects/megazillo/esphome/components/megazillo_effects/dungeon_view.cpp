#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "dungeon_view.h"

#include <algorithm>
#include <cmath>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "dungeon_art.h"
#include "pen.h"

namespace megazillo {
namespace dungeon {

using namespace zilloscope;

namespace {

static_assert(View::kColumns == Pen::kWidth && View::kRows == Pen::kHeight, "the display");

constexpr float kFocal = 70, kPerFocal = 1 / kFocal, kCentre = 95.5f;
constexpr float kBack = 0.25f;     // the eye is that far behind the party
constexpr float kFigure = 56;      // rows of a drawing to a cell
constexpr int kDown = Pen::kWidth * 3;  // bytes, from a pixel to the one under it
constexpr int kSide = Stones::kSide;

// Fixed point: a place on a wall in 2^-16 of a pixel of its pattern, a place on the floor in 2^-20 of a cell, the light
// in 2^-12 of the whole colour.
constexpr float kTexelOne = 65536;
constexpr int kSlack = 64;  // at the first row: what the steps lose over the display, as they are rounded down
constexpr int kCellBits = 20, kTexelBits = kCellBits - 5;  // 32 pixels to a cell
constexpr float kCellOne = 1 << kCellBits;
constexpr int kLightBits = 12;
constexpr float kLight = 1 << kLightBits;

// The lamp of the party is warm.
constexpr float kLampRed = 1, kLampGreen = 0.9f, kLampBlue = 0.74f;
constexpr float kTorchlight = 1.0f / (Plan::kLightOne * 256);  // torches_()'s unit

constexpr Inks kColors = make_inks(kInks);
constexpr Drawing kBracket = drawing(kTorch);
constexpr int kTorchTop = 9, kFlameRows = 5;  // on the wall, in pixels of its pattern
constexpr Drawing kBodies[kMonsterKinds][2] = {{drawing(kSlime), drawing(kSlimeStrikes)},
                                               {drawing(kWraith), drawing(kWraithStrikes)},
                                               {drawing(kGolem), drawing(kGolemStrikes)},
                                               {drawing(kWatcher), drawing(kWatcherStrikes)},
                                               {drawing(kMummy), drawing(kMummyStrikes)}};
constexpr Drawing kFinds[] = {drawing(kGold), drawing(kPotion), drawing(kChest)};  // GOLD, POTION, CHEST
constexpr int kLid = 5;  // the rows of the lid of the chest

constexpr int largest_body() {
  int most = 0;
  for (const auto &pair : kBodies)
    for (const Drawing &body : pair)
      most = std::max({most, int(body.w), int(body.h)});
  return most;
}

constexpr uint32_t packed(int r, int g, int b) { return uint32_t(r) | uint32_t(g) << 8 | uint32_t(b) << 16; }
void write(uint8_t *q, uint32_t color) {
  q[0] = uint8_t(color);
  q[1] = uint8_t(color >> 8);
  q[2] = uint8_t(color >> 16);
}

// The fog of a place, in the unit of the light, with half a colour to round.
struct Fog {
  int r, g, b;
  explicit Fog(Rgb c) : r(of(c.r)), g(of(c.g)), b(of(c.b)) {}
  static int of(int channel) { return (channel << kLightBits) + (1 << (kLightBits - 1)); }
};
inline int lit(int channel, int light, int fog) { return std::min((channel * light + fog) >> kLightBits, 255); }

}  // namespace

static_assert(largest_body() <= View::kDecay, "View::kDecay: the rows and the columns of the largest monster");

View::View() : stones_(new Stones), columns_(new Columns) {
  for (int y = 0; y < kDecay; y++)
    for (int x = 0; x < kDecay; x++)
      columns_->decay[y][x] = uint8_t(hash32(uint32_t(x), uint32_t(y), 4) % 100);
}

void View::prepare(int place, int rows) {
  if (place == stones_->place())
    return;
  if (next_stones_.place() != place)
    next_stones_.begin(place);
  next_stones_.paint(rows);
}

void View::draw(Pen &pen, const Plan &plan, int at) {
  if (stones_->place() != plan.place()) {
    prepare(plan.place(), Stones::kRows);
    *stones_ = next_stones_;
  }
  look_(plan, at);
  draw_walls_(pen);
  draw_flats_(pen);
  draw_things_(pen);
}

// ======================= what holds for a whole picture =======================

void View::look_(const Plan &plan, int at) {
  plan_ = &plan;
  at_ = at;
  const Plan::Pose pose = plan.pose(at);
  cos_ = fx::wave(pose.angle + 64);
  sin_ = fx::wave(pose.angle);
  x_ = pose.x - cos_ * kBack;
  y_ = pose.y - sin_ * kBack;
  float shake = 0;  // when a strike lands
  constexpr float kShakes = 9;
  for (int i = 0; i < Plan::kFights; i++) {
    const Plan::Fight &fight = plan.fight(i);
    for (int k = 0; k < fight.strike_count; k++) {
      const float since = float(at) - fight.strikes[k].at - Plan::kStrikeLands;
      if (since >= 0 && since < kShakes)
        shake = (kShakes - since) * (int(since) & 1 ? 0.35f : -0.35f);
    }
  }
  middle_ = 31.5f + 0.9f * fx::wave(pose.stride * 256) + shake;
  aside_ = shake * 0.8f;
  flicker_ = 0.94f + 0.05f * fx::isin(at * 13) + 0.04f * fx::isin(at * 31 + 90);
}

// The light of the party's lamp at a distance.
float View::lamp_(float far) const { return std::clamp((1.12f - far * 0.24f) * flicker_, 0.05f, 1.05f); }

// What the torches give at a place, in fixed point: between the middles of the four cells around it.
int View::torches_(int x, int y) const {
  constexpr int kHalf = 1 << (kCellBits - 1);
  x -= kHalf;
  y -= kHalf;
  const int left = x >> kCellBits, top = y >> kCellBits;
  const int u = x >> (kCellBits - 8) & 255, v = y >> (kCellBits - 8) & 255;
  const int above = plan_->light(left, top) * (256 - u) + plan_->light(left + 1, top) * u;
  const int under = plan_->light(left, top + 1) * (256 - u) + plan_->light(left + 1, top + 1) * u;
  return (above * (256 - v) + under * v) >> 8;
}

View::Light View::light_(float lamp, float torches) const {
  const Rgb torch = kPlaces[plan_->place()].torch;
  const float gain = torches * (kLight / 255);
  lamp *= kLight;
  return {int(lamp * kLampRed + gain * float(torch.r)), int(lamp * kLampGreen + gain * float(torch.g)),
          int(lamp * kLampBlue + gain * float(torch.b))};
}

// ======================= the walls =======================

// One ray for each column, from cell to cell to the first wall; then the column of that wall.
void View::draw_walls_(Pen &pen) {
  Columns &columns = *columns_;
  const uint8_t *walls = plan_->walls();
  const int start_x = int(x_), start_y = int(y_);
  const float in_x = x_ - float(start_x), in_y = y_ - float(start_y);
  const Plan::Door &door = plan_->door();
  const float door_x = float(door.cell % Plan::kSide), door_y = float(door.cell / Plan::kSide);
  std::fill(std::begin(columns.roof_ends), std::end(columns.roof_ends), uint8_t(0));
  std::fill(std::begin(columns.floor_begins), std::end(columns.floor_begins), uint8_t(kRows));
  for (int column = 0; column < kColumns; column++) {
    const float side = (float(column) - kCentre + aside_) * kPerFocal;
    const float ray_x = cos_ - sin_ * side, ray_y = sin_ + cos_ * side;
    const float per_x = 1 / (ray_x != 0 ? ray_x : 1e-6f), per_y = 1 / (ray_y != 0 ? ray_y : 1e-6f);
    const float step_x = std::fabs(per_x), step_y = std::fabs(per_y);
    float next_x = (ray_x < 0 ? in_x : 1 - in_x) * step_x, next_y = (ray_y < 0 ? in_y : 1 - in_y) * step_y;
    const int go_x = ray_x < 0 ? -1 : 1, go_y = ray_y < 0 ? -Plan::kSide : Plan::kSide;
    int cell = Plan::cell(start_x, start_y);
    float far;
    bool along;  // the wall is along x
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
    } while (!walls[cell]);  // the maze is closed
    far = std::max(0.08f, far);

    // The door, if the ray goes through it on its way: it is in the middle of its cell
    const float gate = door.across_y ? (door_y + 0.5f - y_) * per_y : (door_x + 0.5f - x_) * per_x;
    columns.door[column] = 0;
    if (gate > 0.05f && gate < far) {
      const float across = door.across_y ? x_ + ray_x * gate - door_x : y_ + ray_y * gate - door_y;
      if (across >= 0 && across < 1) {
        columns.door[column] = gate;
        columns.door_texel[column] = uint8_t(across * kSide);
      }
    }

    const float high = kFocal / far, top = middle_ - high / 2;
    const int first = std::max(0, pen::ceil(top)), end = std::min(kRows, pen::ceil(top + high));
    columns.far[column] = far;
    columns.first[column] = uint8_t(first);
    columns.tall[column] = uint8_t(std::max(0, end - first));
    uint8_t &roof = columns.roof_ends[column / kBlock], &floor = columns.floor_begins[column / kBlock];
    roof = std::max(roof, uint8_t(first));
    floor = std::min(floor, uint8_t(end));
    if (end > first)
      draw_wall_(pen, column, cell, along ? (ray_y > 0 ? 1 : 3) : (ray_x > 0 ? 0 : 2), far, top,
                 fx::wrapf(along ? x_ + ray_x * far : y_ + ray_y * far, 1));
  }
}

// A column of a wall, seen in this direction: the pixels of its pattern in the light, once each, then the rows.
void View::draw_wall_(Pen &pen, int column, int cell, int way, float far, float top, float across) {
  const Plan::Face face = plan_->face(cell, way);
  // The torches, a little in front of the wall
  const float beside = across - 0.5f;
  const int *ahead = kDirections[way];
  const float x = float(cell % Plan::kSide) + 0.5f - float(ahead[0]) * 0.6f + (way & 1 ? beside : 0);
  const float y = float(cell / Plan::kSide) + 0.5f - float(ahead[1]) * 0.6f + (way & 1 ? 0 : beside);
  const float torches =
      float(torches_(int(x * kCellOne), int(y * kCellOne))) * (kTorchlight * 0.62f) * flicker_;
  const float lamp = lamp_(far) * (way & 1 ? 0.82f : 1.0f);
  const Light light = light_(lamp, torches);

  const Fog fog(kPlaces[plan_->place()].fog);
  const int pattern = face == Plan::Face::STAIRS ? Stones::STAIRS
                      : face == Plan::Face::HUNG ? Stones::HUNG
                                                 : Stones::WALL;
  const uint8_t *texels = stones_->texels(pattern) + int(across * kSide);
  const uint32_t *colors = stones_->colors();
  const int first = columns_->first[column], tall = columns_->tall[column];
  const float scale = far * (kSide * kTexelOne * kPerFocal);
  const int step = int(scale);
  int v = int((float(first) - top) * scale) + kSlack;
  const int from = std::min(v >> 16, kSide - 1), to = std::min((v + step * (tall - 1)) >> 16, kSide - 1);
  uint32_t shown[kSide + 1];
  for (int i = from; i <= to; i++) {
    const uint32_t c = colors[texels[i * kSide]];
    shown[i] = packed(lit(int(c & 255), light.r, fog.r), lit(int(c >> 8 & 255), light.g, fog.g),
                      lit(int(c >> 16), light.b, fog.b));
  }
  if (face == Plan::Face::TORCH)
    if (const int torch = pen::floor(beside * kSide + 3.5f); torch >= 0 && torch < kBracket.w)
      light_torch_(shown, torch, cell, light_(lamp + 0.5f, torches));
  shown[to + 1] = shown[to];  // for a row that a rounding takes one pixel too far
  uint8_t *q = pen.row(first) + column * 3;
  for (int rows = tall; rows > 0; rows--, q += kDown, v += step)
    write(q, shown[v >> 16]);
  if (face == Plan::Face::TORCH)
    draw_glow_(pen, column, top, kFocal / far, across);
}

// A column of a torch over the ones of its wall: the bracket, and the flame, which gives its own light.
void View::light_torch_(uint32_t *shown, int column, int cell, const Light &light) const {
  const PlaceColors &place = kPlaces[plan_->place()];
  const Fog fog(place.fog);
  for (int row = 0; row < kBracket.h; row++) {
    const char key = kBracket.rows[row][column];
    if (key != '.') {
      const Rgb c = kColors.of[uint8_t(key)];
      shown[kTorchTop + row] = packed(lit(c.r, light.r, fog.r), lit(c.g, light.g, fog.g), lit(c.b, light.b, fog.b));
      continue;
    }
    if (row >= kFlameRows)
      continue;
    const float edge = std::fabs(float(column - 3) - 0.8f * fx::isin(at_ * 17 + row * 40 + cell));
    const float tip = 5 - 4.6f * (1 - edge * 0.42f) + 0.9f * fx::isin(at_ * 23 + column * 50 + cell * 9);
    if (float(row) >= tip) {
      const float cool = std::min(1.0f, edge * 0.6f + float(kFlameRows - 1 - row) * 0.12f);
      const Rgb c = pen::mixed(kFlame, place.torch, cool);
      shown[kTorchTop + row] = packed(c.r, c.g, c.b);
    }
  }
}

// The light of a torch on its own wall, around its flame: (1 - q)^2, where q is the squared distance over the squared
// reach. From a row to the next one, q grows by a little more each time.
void View::draw_glow_(Pen &pen, int column, float top, float high, float across) const {
  const float reach = high * 0.42f, inverse = 1 / (reach * reach);
  const float aside = (across - 0.5f) * high, beside = aside * aside * inverse;
  if (beside >= 1)
    return;
  const Rgb torch = kPlaces[plan_->place()].torch;
  const float strength = 0.42f * flicker_;
  const int red = int(float(torch.r) * strength), green = int(float(torch.g) * strength),
            blue = int(float(torch.b) * strength);
  constexpr int kBits = 17;                  // the 128ths of pen::kFall, in fixed point
  constexpr float kOne = float(128 << kBits);
  const int first = columns_->first[column], end = first + columns_->tall[column];
  const float flame = top + high * 0.36f;
  const int row = std::max(first, pen::ceil(flame - reach)), last = std::min(end, pen::ceil(flame + reach));
  const float off = float(row) - flame;
  int q = int((beside + off * off * inverse) * kOne), more = int((2 * off + 1) * inverse * kOne);
  const int bend = int(2 * inverse * kOne);
  uint8_t *p = pen.row(row) + column * 3;
  for (int rows = last - row; rows > 0; rows--, p += kDown, q += more, more += bend) {
    if (q >= 128 << kBits)
      continue;
    const int fall = pen::kFall.at[std::max(q, 0) >> kBits];
    p[0] = uint8_t(std::min(p[0] + (red * fall >> 8), 255));
    p[1] = uint8_t(std::min(p[1] + (green * fall >> 8), 255));
    p[2] = uint8_t(std::min(p[2] + (blue * fall >> 8), 255));
  }
}

// ======================= the floor and the ceiling =======================

// Row by row: a row is all at one distance, and goes straight over the slabs. The light of the torches is worked out at
// the edges of each block of columns, and goes evenly from one to the other.
void View::draw_flats_(Pen &pen) {
  const Columns &columns = *columns_;
  const PlaceColors &place = kPlaces[plan_->place()];
  const Fog fog(place.fog);
  const uint32_t *colors = stones_->colors();
  const float left = (aside_ - kCentre) * kPerFocal;
  const float ray_x = cos_ - sin_ * left, ray_y = sin_ + cos_ * left;
  const Light torch = light_(0, 65536 * kTorchlight * 0.5f * flicker_);  // for one unit of torches_(), in 2^-16
  for (int row = 0; row < kRows; row++) {
    const float off = float(row) - middle_;
    const bool floor = off > 0;
    const float far = 0.5f * kFocal / std::max(0.6f, std::fabs(off));
    const float scale = far * kCellOne;
    int x = int((x_ + ray_x * far) * kCellOne), y = int((y_ + ray_y * far) * kCellOne);
    const int go_x = int(-sin_ * scale * kPerFocal), go_y = int(cos_ * scale * kPerFocal);
    const uint8_t *texels = stones_->texels(floor ? Stones::FLOOR : Stones::ROOF);
    const Light lamp = light_(lamp_(far) * (floor ? 1.0f : 0.8f), 0);
    const auto light_at = [&](int u, int v) {
      const int torches = torches_(u, v);
      return Light{lamp.r + (torches * torch.r >> 16), lamp.g + (torches * torch.g >> 16),
                   lamp.b + (torches * torch.b >> 16)};
    };
    Light here{};
    bool known = false;  // `here`, from the block before
    uint8_t *q = pen.row(row);
    for (int block = 0; block < kBlocks; block++, q += 3 * kBlock) {
      if (floor ? row < columns.floor_begins[block] : row >= columns.roof_ends[block]) {
        x += go_x * kBlock;
        y += go_y * kBlock;
        known = false;
        continue;
      }
      if (!known)
        here = light_at(x, y);
      const Light next = light_at(x + go_x * kBlock, y + go_y * kBlock);
      int r = here.r, g = here.g, b = here.b;
      const int more_r = (next.r - r) / kBlock, more_g = (next.g - g) / kBlock, more_b = (next.b - b) / kBlock;
      const uint8_t *first = &columns.first[block * kBlock], *tall = &columns.tall[block * kBlock];
      uint8_t *p = q;
      for (int i = 0; i < kBlock; i++, p += 3, x += go_x, y += go_y, r += more_r, g += more_g, b += more_b) {
        if (uint8_t(row - first[i]) < tall[i])
          continue;
        const uint32_t c = colors[texels[(y >> (kTexelBits - 5) & 0x3e0) | (x >> kTexelBits & 31)]];
        p[0] = uint8_t(lit(int(c & 255), r, fog.r));
        p[1] = uint8_t(lit(int(c >> 8 & 255), g, fog.g));
        p[2] = uint8_t(lit(int(c >> 16), b, fog.b));
      }
      here = next;
      known = true;
    }
  }
}

// ======================= what stands on the way =======================

void View::draw_things_(Pen &pen) {
  constexpr float kNearest = 0.3f, kFarthest = 9;
  struct Item {
    float far, side;
    int index;
  };
  Item items[Plan::kThings];
  int count = 0;
  for (int index = 0; index < Plan::kThings; index++) {
    const Plan::Thing &thing = plan_->thing(index);
    const float dx = thing.x - x_, dy = thing.y - y_;
    const float far = dx * cos_ + dy * sin_, side = dy * cos_ - dx * sin_;
    if (!(far > kNearest && far < kFarthest) || float(at_) >= thing.gone)
      continue;
    int i = count++;  // the farthest first
    for (; i > 0 && items[i - 1].far < far; i--)
      items[i] = items[i - 1];
    items[i] = {far, side, index};
  }
  const int cell = plan_->door().cell;
  const float door = (float(cell % Plan::kSide) + 0.5f - x_) * cos_ + (float(cell / Plan::kSide) + 0.5f - y_) * sin_;
  int i = 0;
  for (; i < count && items[i].far >= door; i++)
    draw_thing_(pen, items[i].index, items[i].far, items[i].side);
  draw_door_(pen);
  for (; i < count; i++)
    draw_thing_(pen, items[i].index, items[i].far, items[i].side);
}

// The door goes up into its frame, which stays.
void View::draw_door_(Pen &pen) {
  constexpr int kFrame = 3, kRise = 26;  // pixels of the pattern
  const Columns &columns = *columns_;
  const Fog fog(kPlaces[plan_->place()].fog);
  const uint32_t *colors = stones_->colors();
  const int up = int(plan_->door_up(at_) * (kRise * kTexelOne));
  for (int column = 0; column < kColumns; column++) {
    const float far = columns.door[column];
    if (!(far > 0) || far > columns.far[column])
      continue;
    const int across = columns.door_texel[column];
    const bool frame = across < kFrame || across >= kSide - kFrame;
    const Light light = light_(lamp_(far), 0.12f);
    const float high = kFocal / far, top = middle_ - high / 2;
    const float scale = far * (kSide * kTexelOne * kPerFocal);
    const int first = std::max(0, pen::ceil(top)), end = std::min(kRows, pen::ceil(top + high)), step = int(scale);
    int v = int((float(first) - top) * scale) + kSlack;
    const uint8_t *texels = stones_->texels(Stones::DOOR) + across;
    uint8_t *q = pen.row(first) + column * 3;
    int last = -1;
    uint32_t color = 0;
    for (int row = first; row < end; row++, q += kDown, v += step) {
      int down = std::min(v >> 16, kSide - 1);
      if (!frame && down >= kFrame) {
        down = (v + up) >> 16;
        if (down >= kSide) {
          if (up > 0)
            break;
          down = kSide - 1;
        }
      }
      if (down != last) {
        last = down;
        const uint32_t c = colors[texels[down * kSide]];
        color = packed(lit(int(c & 255), light.r, fog.r), lit(int(c >> 8 & 255), light.g, fog.g),
                       lit(int(c >> 16), light.b, fog.b));
      }
      write(q, color);
    }
  }
}

// A monster, or what there is to find: a drawing that faces the eye, cut by the walls.
void View::draw_thing_(Pen &pen, int index, float far, float side) {
  constexpr float kStrikes = 12, kBacks = 8, kFlash = 5, kFalls = 24;  // steps
  const Plan::Thing &thing = plan_->thing(index);
  const bool beast = index >= Plan::BEASTS;
  const float now = float(at_);
  const Drawing *body;
  float zoom = 1.1f, over = 0, white = 0, fallen = 0;
  if (beast) {
    const Plan::Fight &fight = plan_->fight(index - Plan::BEASTS);
    bool strikes = false;
    float close = 0;  // it draws back, then leaps
    for (int i = 0; i < fight.strike_count; i++) {
      const float since = now - fight.strikes[i].at;
      if (since < -kBacks || since >= kStrikes)
        continue;
      strikes = since >= 0;
      close = strikes ? 0.24f * (1 - since / kStrikes) : -0.05f * (kBacks + since) / kBacks;
    }
    for (int i = 0; i < fight.blow_count; i++)
      if (const float since = now - fight.blows[i].at - Plan::kLands; since >= 0 && since < kFlash)
        white = 0.75f - since * 0.14f;
    body = &kBodies[thing.kind][strikes];
    far -= close;
    fallen = std::clamp((now - fight.dead) / kFalls, 0.0f, 1.0f);
    over = thing.kind == WATCHER || thing.kind == WRAITH ? 3 + 1.6f * fx::isin(at_ * 6) : 0;
    zoom = 1 + 0.012f * fx::isin(at_ * 7);
  } else {
    body = &kFinds[thing.kind - GOLD];
  }
  const bool open = thing.kind == CHEST && now > plan_->box_opens();
  const float size = kFocal / (far * kFigure) * zoom;
  const float wide = float(body->w) * size, tall = float(body->h) * size;
  const float x = kCentre + 0.5f + side / far * kFocal - aside_;
  const float ground = middle_ + kFocal * 0.5f / far, foot = ground - over * size - (beast ? 0 : 1);
  const float left = x - wide / 2, top = foot - tall;
  const float *walls = columns_->far;

  if (beast && fallen == 0) {  // its shadow
    const float half = wide * 0.45f, fall = 128 / (wide * 0.46f);
    const int row = pen::round(ground);
    for (int i = pen::floor(-half); float(i) < half; i++) {
      const int column = pen::round(x + float(i));
      if (column < 0 || column >= kColumns || far >= walls[column])
        continue;
      const int part = int(128 - std::fabs(float(i)) * fall);
      for (int j = -1; j <= 1 && part > 0; j++)
        if (uint8_t *q = pen.at(column, row + j))
          Pen::blend(q, Rgb(), part);
    }
  }

  // Its colours in this light, then white when it is hit, then those of a fire when it falls
  uint32_t inks[128];
  const int light = int(std::min(lamp_(far) + 0.12f, 1.1f) * 256);
  const int hit = int(white * 256), burns = int(fallen * 0.8f * 256);
  for (const Ink &ink : kInks) {
    const auto channel = [&](int c, int struck, int falling) {
      c = std::min(c * light >> 8, 255);
      c += (struck - c) * hit >> 8;
      return c + ((falling - c) * burns >> 8);
    };
    inks[uint8_t(ink.key)] =
        packed(channel(ink.color.r, kStruck.r, kFalling.r), channel(ink.color.g, kStruck.g, kFalling.g),
               channel(ink.color.b, kStruck.b, kFalling.b));
  }
  // When it falls, its pixels go one after the other, those at the top first
  uint8_t gone[kDecay] = {};
  for (int row = 0; row < body->h && fallen > 0; row++)
    gone[row] = uint8_t(std::min(pen::ceil(fallen * (118 + float(body->h - row) * 0.6f)), 255));
  uint32_t lid[kLid];
  for (int row = 0; row < kLid; row++) {
    const Rgb c = pen::mixed(kOpenLid[0], kOpenLid[1], float(row) / 7);
    lid[row] = packed(c.r, c.g, c.b);
  }

  const float per_pixel = kTexelOne / size;
  const int go = int(per_pixel);
  const int first_column = std::max(0, pen::ceil(left)), end_column = std::min(kColumns, pen::ceil(left + wide));
  const int first = std::max(0, pen::ceil(top)), end = std::min(kRows, pen::ceil(foot));
  int u = int((float(first_column) - left) * per_pixel) + kSlack;
  const int from = int((float(first) - top) * per_pixel) + kSlack;
  for (int column = first_column; column < end_column; column++, u += go) {
    if (far > walls[column])
      continue;
    const int across = std::min(u >> 16, body->w - 1);
    int v = from;
    uint8_t *q = pen.row(first) + column * 3;
    for (int row = first; row < end; row++, q += kDown, v += go) {
      const int down = std::min(v >> 16, body->h - 1);
      const uint8_t key = uint8_t(body->rows[down][across]);
      if (key == '.' || columns_->decay[down][across] < gone[down])
        continue;
      write(q, open && down < kLid ? lid[down] : inks[key]);
    }
  }
  if (fallen > 0)
    draw_smoke_(pen, x, foot, wide, tall, fallen);
  if (open)
    draw_riches_(pen, x, top, tall);
}

// What is left of a monster goes up.
void View::draw_smoke_(Pen &pen, float x, float foot, float wide, float tall, float fallen) const {
  const int part = int(0.6f * 256 * (1 - fallen));
  for (uint32_t i = 0; i < 26; i++) {
    const uint32_t draw = hash32(i, 9);
    const float aside = float(draw % 100) / 100 - 0.5f, high = float((draw >> 8) % 100) / 100;
    if (uint8_t *q = pen.at(pen::floor(x + aside * wide), pen::floor(foot - high * tall * 0.8f - fallen * 16.8f)))
      Pen::blend(q, kSmoke, part);
  }
}

// The light that comes out of the chest, and the gold that flies.
void View::draw_riches_(Pen &pen, float x, float top, float tall) const {
  pen.glow(x, top, 16, kHitInk, 0.6f);
  constexpr float kFlies = 40;
  for (uint32_t i = 0; i < 12; i++) {
    const uint32_t draw = hash32(i, 5);
    const float since = fx::wrapf(float(at_) - plan_->box_opens() + float(i * 4), kFlies);
    pen.add(pen::floor(x + (float(draw % 100) / 50 - 1) * since * 0.5f),
            pen::floor(top + tall * 0.4f - since * 0.9f + since * since * 0.02f), kHitInk,
            int(256 * (1 - since / kFlies)));
  }
}

}  // namespace dungeon
}  // namespace megazillo
