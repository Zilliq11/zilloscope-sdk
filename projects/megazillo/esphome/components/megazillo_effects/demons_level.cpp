#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "demons_level.h"

#include <algorithm>
#include <utility>

#include "../zilloscope_fx/fx.h"

namespace megazillo {
namespace demons {

using namespace zilloscope;

namespace {

constexpr int kWays[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};

}  // namespace

int Level::add_floor_(float height, float light, Ground ground, int room) {
  floors_[floor_count_] = {height, light, ground, false, uint8_t(room)};
  return floor_count_++;
}
int Level::add_ceiling_(float height, float light, bool sky, int room) {
  ceilings_[ceiling_count_] = {height, light, Ground::STONE, sky, uint8_t(room)};
  return ceiling_count_++;
}

// Room after room in the direction of the walk. In a room, `a` counts the cells ahead from where one enters, `b` those
// to the side, from -left to wide - left - 1.
bool Level::build(Rng rng) {
  std::fill(cells_, cells_ + kCells, Cell{kSolid, 0, false});
  std::fill(free_, free_ + kCells, false);
  floor_count_ = ceiling_count_ = foe_count_ = find_count_ = keg_count_ = 0;

  int way = fx::below(rng, 4);
  int x = 10 + fx::below(rng, kSide - 20);
  int y = 10 + fx::below(rng, kSide - 20);
  float height = 0;
  Room kinds[] = {Room::PILLARS, Room::POOL, Room::CRATES, Room::COURT, Room::LEDGE};
  for (int i = kRooms - 1; i > 0; i--)
    std::swap(kinds[i], kinds[fx::below(rng, i + 1)]);

  for (int room = 0;; room++) {
    const bool last = room == kRooms - 1;
    const int deep = room ? 7 + fx::below(rng, 3) : 4;
    const int wide = room ? 7 + fx::below(rng, 3) : 3;
    const int left = 1 + fx::below(rng, wide - 2), right = wide - left;
    const int ahead_x = kWays[way][0], ahead_y = kWays[way][1];
    const int side_x = kWays[(way + 1) & 3][0], side_y = kWays[(way + 1) & 3][1];
    const auto at = [&](int a, int b) {
      return std::pair<int, int>(x + ahead_x * a + side_x * b, y + ahead_y * a + side_y * b);
    };
    const auto cell_at = [&](int a, int b) { return cell(x + ahead_x * a + side_x * b, y + ahead_y * a + side_y * b); };
    for (int a = -1; a <= deep; a++)  // a wall around it, and nothing there yet
      for (int b = -left - 1; b <= right; b++) {
        const auto [u, v] = at(a, b);
        if (u < 1 || v < 1 || u >= kSide - 1 || v >= kSide - 1 || (a >= 0 && !solid(cell(u, v))))
          return false;
      }

    const Room kind = room == 0 ? Room::START : last ? Room::COURT : kinds[room - 1];
    const bool court = kind == Room::COURT;
    const float high = court ? 2.6f : kind == Room::START ? 1.1f : 1.3f + float(fx::below(rng, 5)) * 0.15f;
    const float light = court ? 0.95f : 0.55f + float(fx::below(rng, 4)) * 0.1f;
    const int main = add_floor_(height, light, Ground::STONE, room);
    const int above = add_ceiling_(height + high, light, court, room);
    int above_apart = above;
    const Cell plain{uint16_t(main | above << 8), uint8_t(room), false};
    for (int a = 0; a < deep; a++)
      for (int b = -left; b < right; b++)
        cells_[cell_at(a, b)] = plain;

    // The way through it, three cells wide: to its middle, then to where one leaves
    const int middle_a = deep >> 1, middle_b = (wide >> 1) - left;
    const auto leg = [&](int a0, int b0, int a1, int b1) {
      for (int a = std::max(std::min(a0, a1) - 1, 0); a <= std::min(std::max(a0, a1) + 1, deep - 1); a++)
        for (int b = std::max(std::min(b0, b1) - 1, -left); b <= std::min(std::max(b0, b1) + 1, right - 1); b++)
          free_[cell_at(a, b)] = true;
    };
    leg(0, 0, middle_a, 0);
    leg(middle_a, 0, middle_a, middle_b);
    constexpr int kTurns[] = {0, 1, 3};
    const int turn = last ? 0 : kTurns[fx::below(rng, 3)];
    const int out_a = turn ? 1 + fx::below(rng, deep - 2) : deep - 1;
    const int out_b = turn == 0 ? 1 - left + fx::below(rng, wide - 2) : turn == 1 ? right - 1 : -left;
    leg(middle_a, middle_b, out_a, middle_b);
    leg(out_a, middle_b, out_a, out_b);
    const auto stop = [&](int i, int a, int b) {
      const auto [u, v] = at(a, b);
      way_[room * 4 + i] = {uint8_t(u), uint8_t(v), uint8_t(room)};
    };
    stop(0, 0, 0);
    stop(1, middle_a, middle_b);
    stop(2, out_a, turn ? middle_b : out_b);
    stop(3, out_a, out_b);

    // Beside the way, what makes the room
    const Ground ground = kind == Room::POOL ? Ground::POOL : kind == Room::CRATES ? Ground::CRATE : Ground::STONE;
    int apart = main;
    if (kind == Room::POOL) {  // it lights the ceiling over it
      apart = add_floor_(height - 0.18f, std::min(1.0f, light + 0.3f), ground, room);
      above_apart = add_ceiling_(height + high, std::min(1.0f, light + 0.3f), court, room);
    } else if (kind == Room::CRATES || kind == Room::LEDGE) {
      apart = add_floor_(height + (kind == Room::CRATES ? 0.45f : 0.36f), light, ground, room);
    }
    for (int a = 0; a < deep; a++)
      for (int b = -left; b < right; b++) {
        Cell &c = cells_[cell_at(a, b)];
        if (free_[cell_at(a, b)])
          continue;
        if (kind == Room::PILLARS ? (a & 1) && ((b + left) & 1) : court && fx::below(rng, 9) == 0)
          c.flats = kSolid;
        else if (kind == Room::POOL || kind == Room::LEDGE || (kind == Room::CRATES && fx::below(rng, 3) == 0))
          c.flats = uint16_t(apart | above_apart << 8);
      }

    // Who waits here, not too near the door
    struct Spot {
      int8_t a, b;
    } spots[kWidest * kWidest];
    int spot_count = 0;
    for (int a = 2; a < deep; a++)
      for (int b = -left; b < right; b++)
        if (const int c = cell_at(a, b); !solid(c) && floor(c).ground != Ground::CRATE && a * a + b * b >= 7)
          spots[spot_count++] = {int8_t(a), int8_t(b)};
    const int many = room == 0 ? 0 : last ? 3 : 2 + fx::below(rng, 2) + (room > 1 ? 1 : 0);
    for (int i = 0; i < many && spot_count > 0; i++) {
      const int taken = fx::below(rng, spot_count);
      const Spot spot = spots[taken];
      std::copy(spots + taken + 1, spots + spot_count, spots + taken);
      spot_count--;
      const int draw = fx::below(rng, 10), wait = 20 + fx::below(rng, 60);
      Kind who = draw < 5 ? FIEND : draw < 8 ? BRUTE : SKULL;
      if (last)
        who = i == 0 ? LORD : draw < 5 ? SKULL : FIEND;
      else if (floor(cell_at(spot.a, spot.b)).ground == Ground::POOL)
        who = SKULL;
      const auto [u, v] = at(spot.a, spot.b);
      foes_[foe_count_++] = {float(u) + 0.5f, float(v) + 0.5f, who, uint8_t(room), wait};
    }
    if (room > 0 && !last) {
      const auto [u, v] = at(middle_a, middle_b);
      finds_[find_count_++] = {float(u) + 0.5f, float(v) + 0.5f, uint8_t(room)};
    }
    if (room > 0 && spot_count > 0 && kind != Room::POOL) {
      const Spot spot = spots[fx::below(rng, spot_count)];
      const auto [u, v] = at(spot.a, spot.b);
      if (!free_[cell(u, v)])
        kegs_[keg_count_++] = {float(u) + 0.5f, float(v) + 0.5f, uint8_t(room)};
    }
    if (last)
      return true;

    // The passage to the next room, a step at a time
    const auto [out_x, out_y] = at(out_a, out_b);
    way = (way + turn) & 3;
    const int go_x = kWays[way][0], go_y = kWays[way][1];
    const int length = 2 + fx::below(rng, kPassage - 1);
    const int rise = fx::below(rng, 3) - 1;
    Cell step{};
    for (int i = 1; i <= length; i++) {
      const int u = out_x + go_x * i, v = out_y + go_y * i;
      if (u < 1 || v < 1 || u >= kSide - 1 || v >= kSide - 1 || !solid(cell(u, v)))
        return false;
      if (i == 1 || rise != 0) {
        height += float(rise) * 0.16f;
        step = {uint16_t(add_floor_(height, 0.42f, Ground::STONE, room) |
                         add_ceiling_(height + 1.05f, 0.42f, false, room) << 8),
                uint8_t(room), true};
      }
      cells_[cell(u, v)] = step;
      free_[cell(u, v)] = true;
    }
    x = out_x + go_x * (length + 1);
    y = out_y + go_y * (length + 1);
  }
}

}  // namespace demons
}  // namespace megazillo
