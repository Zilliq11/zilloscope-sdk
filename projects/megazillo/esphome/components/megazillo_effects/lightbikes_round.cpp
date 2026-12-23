#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "lightbikes_round.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {

using namespace zilloscope;

void BikeRound::begin(uint32_t draw) {
  constexpr struct {
    int x, y, way;
  } kSpots[kRiders] = {{6, 4, 0}, {41, 11, 2}, {41, 4, 2}, {6, 11, 0}};
  rng_ = rng_of(draw, 5);
  at_ = closed_ = over_ = winner_ = blast_count_ = 0;
  std::memset(board_, kOut, sizeof(board_));
  for (int y = 0; y < kHeight; y++)
    std::memset(board_ + cell_(0, y), 0, kWidth);
  std::memset(seen_, 0, sizeof(seen_));
  search_ = 0;
  for (int i = 0; i < kRiders; i++) {
    Rider &rider = riders_[i];
    rider.x = kSpots[i].x + fx::below(rng_, 5) - 2;
    rider.y = kSpots[i].y + fx::below(rng_, 3) - 1;
    rider.way = kSpots[i].way;
    rider.bold = fx::below(rng_, 100);
    rider.whim = 3 + fx::below(rng_, 5);
    rider.from_x = rider.x;
    rider.from_y = rider.y;
    rider.moved = rider.dead = 0;
    rider.look = float(rider.way * 64);
    rider.length = 1;
    rider.path[0] = {uint8_t(rider.x), uint8_t(rider.y)};
    board_[cell_(rider.x, rider.y)] = uint8_t(i + 1);
  }
}

BikeRound::Point BikeRound::head(const Rider &rider) const {
  const float part = rider.dead || over_ ? 1.0f : std::min(1.0f, float(at_ - rider.moved) / float(kPace));
  return {float(rider.from_x) + float(rider.x - rider.from_x) * part + 0.5f,
          float(rider.from_y) + float(rider.y - rider.from_y) * part + 0.5f};
}

int BikeRound::standing(const Rider &rider) const {
  if (!rider.dead)
    return rider.length;
  const int left = std::max(0, kGone - (at_ - rider.dead));
  return (rider.length * left + kGone - 1) / kGone;
}

// How many cells can be reached from this one, kRoom at most: the search stops there, which bounds what a step costs.
int BikeRound::room_(int cell) {
  if (board_[cell])
    return 0;
  const uint16_t search = ++search_;  // a round has fewer than 65536 of them
  int first = 0, last = 0;
  queue_[last++] = uint16_t(cell);
  seen_[cell] = search;
  while (first < last && last < kRoom) {
    const int from = queue_[first++];
    for (const int step : kSteps) {
      const int to = from + step;
      if (board_[to] || seen_[to] == search)
        continue;
      seen_[to] = search;
      queue_[last++] = uint16_t(to);
    }
  }
  return std::min(last, kRoom);
}

// Free cells straight ahead, 20 at most.
int BikeRound::ahead_(int cell, int way) const {
  int n = 0;
  while (n < 20 && !board_[cell += kSteps[way]])
    n++;
  return n;
}

// Goes on, or turns: for the room there is, for the cells ahead, towards where the nearest rival will be, and a little
// by chance.
void BikeRound::think_(Rider &rider) {
  const int here = cell_(rider.x, rider.y);
  if (--rider.whim > 0 && ahead_(here, rider.way) > 2)
    return;
  rider.whim = 3 + fx::below(rng_, 9);
  const Rider *rival = nullptr;
  int nearest = 1 << 20;
  for (const Rider &other : riders_) {
    if (&other == &rider || other.dead)
      continue;
    const int far = std::abs(other.x - rider.x) + std::abs(other.y - rider.y);
    if (far < nearest) {
      nearest = far;
      rival = &other;
    }
  }
  int best = -(1 << 20), go = rider.way;
  for (const int turn : {0, 1, 3}) {
    const int way = (rider.way + turn) & 3, x = rider.x + kWayX[way], y = rider.y + kWayY[way];
    if (board_[cell_(x, y)])
      continue;
    int worth = room_(cell_(x, y)) * 3 + std::min(9, ahead_(here, way)) * 4 + (turn ? 0 : 8);
    worth += fx::below(rng_, 22);
    if (rival) {
      const int goal_x = rival->x + rival->way_x() * 4, goal_y = rival->y + rival->way_y() * 4;
      const int nearer = std::abs(goal_x - rider.x) + std::abs(goal_y - rider.y) - std::abs(goal_x - x) -
                         std::abs(goal_y - y);
      worth += nearer * (rider.bold > 40 ? 16 : 5);
      if (std::abs(rival->x - x) + std::abs(rival->y - y) < 2)
        worth -= 40;
    }
    if (worth > best) {
      best = worth;
      go = way;
    }
  }
  rider.way = go;
}

int BikeRound::riding_() const {
  int count = 0;
  for (const Rider &rider : riders_)
    count += !rider.dead;
  return count;
}

void BikeRound::lose_(Rider &rider) {
  rider.dead = at_;
  blasts_[blast_count_++] = {rider.x, rider.y, at_, int(&rider - riders_)};
}

void BikeRound::move_(Rider &rider) {
  think_(rider);
  const int x = rider.x + rider.way_x(), y = rider.y + rider.way_y(), cell = cell_(x, y);
  if (board_[cell]) {
    if (riding_() > 1)
      lose_(rider);
    return;
  }
  rider.from_x = rider.x;
  rider.from_y = rider.y;
  rider.x = x;
  rider.y = y;
  rider.moved = at_;
  board_[cell] = uint8_t(&rider - riders_ + 1);
  rider.path[rider.length++] = {uint8_t(x), uint8_t(y)};
}

// The arena loses a ring of cells, and those who ride there have lost. When it would take all who are left at once,
// chance spares one of them, who wins: nobody else is there.
void BikeRound::close_ring_() {
  const int ring = closed_++, right = kWidth - 1 - ring, bottom = kHeight - 1 - ring;
  std::memset(board_ + cell_(ring, ring), kOut, size_t(right - ring + 1));
  std::memset(board_ + cell_(ring, bottom), kOut, size_t(right - ring + 1));
  for (int y = ring; y <= bottom; y++)
    board_[cell_(ring, y)] = board_[cell_(right, y)] = kOut;
  int caught[kRiders], count = 0;
  for (int i = 0; i < kRiders; i++)
    if (!riders_[i].dead && board_[cell_(riders_[i].x, riders_[i].y)] == kOut)
      caught[count++] = i;
  const int spared = count > 0 && count == riding_() ? caught[fx::below(rng_, count)] : -1;
  for (int i = 0; i < count; i++)
    if (caught[i] != spared)
      lose_(riders_[caught[i]]);
}

void BikeRound::play_() {
  if (at_ >= kClose && (at_ - kClose) % kRing == 0 && closed_ < kMostClosed)
    close_ring_();
  if (at_ % kPace == 0) {
    // Those who ride now, the last first every other move: nobody is always the first to choose.
    Rider *order[kRiders];
    int count = 0;
    for (Rider &rider : riders_)
      if (!rider.dead)
        order[count++] = &rider;
    if ((at_ / kPace) & 1)
      std::reverse(order, order + count);
    for (int i = 0; i < count; i++)
      move_(*order[i]);
  }
  if (riding_() > 1)
    return;
  over_ = at_;
  for (int i = 0; i < kRiders; i++)
    if (!riders_[i].dead)
      winner_ = i;
}

void BikeRound::step() {
  for (Rider &rider : riders_)
    rider.look += (fx::wrapf(float(rider.way * 64) - rider.look + 128, 256) - 128) * 0.17f;
  if (at_ >= kStart && !over_)
    play_();
  for (int i = 0; i < kRiders; i++)  // the wall of one who lost has burnt
    if (riders_[i].dead && at_ - riders_[i].dead == kGone)
      std::replace(board_, board_ + kCells, uint8_t(i + 1), uint8_t(0));
  at_++;
}

}  // namespace megazillo
