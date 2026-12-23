#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "dungeon.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../zilloscope/types.h"
#include "../zilloscope_gfx/raster.h"
#include "dungeon_art.h"

namespace megazillo {

using namespace zilloscope;
using namespace dungeon;

namespace {

constexpr Rgb kBlack(0, 0, 0);
constexpr Inks kColors = make_inks(kInks);
constexpr float kMiddle = 96;  // the column where the monsters are

constexpr Drawing kFaces[kParty] = {drawing(kFighter), drawing(kMage), drawing(kArcher), drawing(kPriest)};
static_assert(kFaces[0].w == kFaces[1].w && kFaces[0].w == kFaces[2].w && kFaces[0].w == kFaces[3].w &&
                  kFaces[0].h == kFaces[1].h && kFaces[0].h == kFaces[2].h && kFaces[0].h == kFaces[3].h,
              "the four faces have the same size");

// The column of a text in the middle of the display.
int centred(const char *text, int scale = 1) { return (Pen::kWidth + 1 - Pen::text_width(text, scale)) / 2; }

int part(float k) { return std::clamp(int(k * 256), 0, 256); }

}  // namespace

DungeonEffect::DungeonEffect(const Params &params)
    : stay_(place_of(params, "place", {"crypt", "sewers", "temple", "forge"})), hud_(param_bool(params, "hud", true)),
      pace_(params) {}

void DungeonEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  first_ = fx::below(rng, kPlaceCount);
}

int DungeonEffect::place_of_level(uint32_t number) const {
  return stay_ != kTour ? stay_ : int((uint32_t(first_) + number % kPlaceCount) % kPlaceCount);
}

// The plan of this level: the one made ahead, if it is that one, and what is left of it if it is not ready.
void DungeonEffect::take_plan_(uint32_t number) {
  const int place = place_of_level(number);
  if (!plans_[current_].is(seed_, number, place)) {
    if (plans_[1 - current_].is(seed_, number, place))
      current_ = 1 - current_;
    else
      plans_[current_].begin(seed_, number, place);
  }
  while (!plans_[current_].ready())
    plans_[current_].work();
}

void DungeonEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) / kStepMs;
  const uint32_t number = uint32_t(step / kSlot);
  const int at = int(step % kSlot);
  take_plan_(number);
  Pen pen(canvas.data());
  view_.draw(pen, plan(), at);
  for (int i = 0; i < Plan::kFights; i++)
    draw_fight_(pen, plan().fight(i), at);
  draw_title_(pen, at);
  if (hud_) {
    draw_line_(pen, at);
    draw_faces_(pen, at);
    draw_map_(pen, at);
  }

  Plan &next = plans_[1 - current_];
  const int next_place = place_of_level(number + 1);
  if (!next.is(seed_, number + 1, next_place))
    next.begin(seed_, number + 1, next_place);
  else if (!next.ready())
    next.work();
  else
    view_.prepare(next_place, 1);
}

// ======================= the fights =======================

// What flies between the party and the monster, and its strength.
void DungeonEffect::draw_fight_(Pen &pen, const Plan::Fight &fight, int at) const {
  const float now = float(at);
  if (now < fight.at || now > fight.end)
    return;
  for (int i = 0; i < fight.blow_count; i++)
    draw_blow_(pen, fight.blows[i], i & 1, now - fight.blows[i].at);
  for (int i = 0; i < fight.strike_count; i++)
    draw_strike_(pen, now - fight.strikes[i].at - Plan::kStrikeLands);
  draw_strength_(pen, fight, now);
}

// A blade or a mace that crosses the view, a ball of fire, an arrow; then what it takes, in figures.
void DungeonEffect::draw_blow_(Pen &pen, const Plan::Blow &blow, bool from_right, float since) const {
  constexpr float kLands = Plan::kLands, kFigures = 30;
  if (since < 0 || since >= kFigures)
    return;
  const float side = from_right ? 1 : -1, landed = since - kLands;
  if (blow.who == MAGE && landed < 0) {
    const float u = since / kLands, x = kMiddle - 40 * side * (1 - u), y = 62 - 32 * u;
    pen.glow(x, y, 9, kFireball, 0.9f);
    pen.disc(x, y, 2.4f, kFireballHeart);
    for (int i = 1; i < 5; i++)
      pen.glow(x - float(3 * i) * side, y + float(3 * i), float(5 - i), kFireballTail, 0.6f);
  } else if (blow.who == MAGE && landed < 8) {
    const float left = 1 - landed / 8;
    pen.glow(kMiddle, 30, 10 + landed * 3, kFireBurst, left);
    pen.ring(kMiddle, 30, landed * 3, 2, kFireRing, left);
  } else if (blow.who == ARCHER && since >= 2 && since < 7) {
    const float left = 1 - (since - 2) / 4, x = kMiddle + 46 * side * left, y = 30 + 28 * left;
    for_line(pen::round(x), pen::round(y), pen::round(x + 12 * side * (left + 0.2f)),
             pen::round(y + 7 * (left + 0.2f)), [&](int u, int v) { pen.put(u, v, kArrow); });
    pen.put(pen::floor(x), pen::floor(y), kArrowHead);
  } else if ((blow.who == FIGHTER || blow.who == PRIEST) && since >= 4 && since < 10) {
    constexpr int kPoints = 40;
    const bool mace = blow.who == PRIEST;
    const float front = (since - 4) / 5 * 1.6f;
    for (int i = 0; i < kPoints; i++) {
      const float v = float(i) / kPoints;
      if (v > front || v < front - 0.8f)
        continue;
      const float bend = fx::wave(v * 3.1f * fx::kUnits), thick = mace ? 3 : 2 * bend + 0.6f;
      const int x = pen::floor(kMiddle + side * (26 - 52 * v)), y = pen::floor(12 + 38 * v - 12 * bend);
      for (int j = 0; float(j) < thick; j++)
        pen.add(x, y + j, mace ? kMace : kBlade, part(0.95f));
    }
    if (mace && landed >= 0)
      pen.ring(kMiddle, 32, landed * 4, 1.6f, kMaceRing, 0.9f - landed * 0.2f);
  }
  if (landed < 0)
    return;
  char figures[4];
  std::snprintf(figures, sizeof(figures), "%d", int(blow.strength));
  const int x = pen::round(kMiddle + side * (13 + landed * 0.35f)) - 4;
  const int y = pen::round(18 - landed * 0.9f + landed * landed * 0.03f);
  constexpr int kAround[][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {2, 0}, {0, 2}};
  for (const auto &off : kAround)
    pen.text(figures, x + off[0], y + off[1], kUnderFigure, 2);
  pen.text(figures, x, y, landed < 3 ? kStruck : blow.who == MAGE ? kLossInk : kHitInk, 2);
}

// Claws across the view, and red all around it.
void DungeonEffect::draw_strike_(Pen &pen, float since) const {
  constexpr float kLasts = 8;
  if (since < 0 || since >= kLasts)
    return;
  const float left = 1 - since / kLasts;
  for (int claw = 0; claw < 3; claw++)
    for (int i = 0; i < 26 && float(i) <= since * 9; i++) {
      const int x = pen::floor(kMiddle + float(claw * 14 - 22) + float(i) * 0.7f), y = pen::floor(18 + float(i) * 1.1f);
      if (uint8_t *q = pen.at(x, y))
        Pen::blend(q, kClaw, part(left));
      if (uint8_t *q = pen.at(x + 1, y))
        Pen::blend(q, kClawEdge, part(left - 0.2f));
    }
  // By the distance to the nearest edge: a column counts for 2, a row for 3, nothing from 28 on
  constexpr int kDeep = 28, kColumns = kDeep / 2;
  int parts[kDeep];
  for (int i = 0; i < kDeep; i++)
    parts[i] = part((1 - float(i) / kDeep) * 0.6f * left);
  for (int y = 0; y < Pen::kHeight; y++) {
    const int row = 3 * std::min(y, Pen::kHeight - 1 - y);
    uint8_t *q = pen.row(y), *mirror = q + (Pen::kWidth - 1) * 3;
    for (int x = 0; x < kColumns; x++, q += 3, mirror -= 3) {
      const int k = parts[std::min(2 * x, row)];
      Pen::blend(q, kPain, k);
      Pen::blend(mirror, kPain, k);
    }
    if (row < kDeep)
      pen.veil(kColumns, y, Pen::kWidth - 2 * kColumns, 1, kPain, parts[row]);
  }
}

// The name of the monster and what is left of its strength.
void DungeonEffect::draw_strength_(Pen &pen, const Plan::Fight &fight, float at) const {
  constexpr int kWide = 44, kLeft = int(kMiddle) - kWide / 2;
  constexpr float kComes = 10;
  if (at >= fight.dead + 10)
    return;
  const float shown = std::min((at - fight.at) / kComes, 1.0f);
  pen.veil(kLeft - 1, 0, kWide + 2, 10, kBlack, part(0.55f * shown));
  if (shown < 1)
    return;
  int left = fight.strength;
  for (int i = 0; i < fight.blow_count; i++)
    if (at >= fight.blows[i].at + Plan::kLands)
      left -= fight.blows[i].strength;
  const char *name = kMonsterNames[fight.kind];
  pen.text(name, centred(name), 1, kNameInk);
  pen.rect(kLeft, 7, kWide, 2, kStrengthBack);
  pen.rect(kLeft, 7, (kWide * left + fight.strength - 1) / fight.strength, 2, kStrength);
}

// ======================= over the view =======================

// The dark at the start and at the end of a level, its name.
void DungeonEffect::draw_title_(Pen &pen, int at) const {
  constexpr float kOpens = 26;
  constexpr int kFrom = 5, kTo = 56;  // the steps when the name is there
  const float leaving = plan().pose(at).leaving;
  const float dark = std::max(1 - float(at) / kOpens, float(at) > plan().end() ? 1.0f : (leaving - 0.35f) / 0.6f);
  if (dark > 0)
    pen.veil(0, 0, Pen::kWidth, Pen::kHeight, kBlack, part(dark));
  if (at < kFrom || at >= kTo)
    return;
  const PlaceColors &place = kPlaces[plan().place()];
  char level[12];
  std::snprintf(level, sizeof(level), "LEVEL %d", int(plan().number() % 9) + 1);
  const int x = centred(place.name, 2);
  pen.veil(x - 5, 19, Pen::text_width(place.name, 2) + 10, 26, kBlack, part(0.6f));
  pen.text(level, centred(level), 22, kLevelInk);
  pen.text(place.name, x, 31, pen::mixed(place.torch, Rgb(255, 255, 255), 0.25f), 2);
}

// What has just happened, in words.
void DungeonEffect::draw_line_(Pen &pen, int at) const {
  const Plan::Saying saying = plan().saying(at);
  char line[28] = "";
  Rgb ink;
  const auto say = [&](Rgb color, const char *format, const char *name = "", int amount = 0) {
    std::snprintf(line, sizeof(line), format, name, amount);
    ink = color;
  };
  switch (saying.what) {
    case Plan::Event::MEETS:
      say(kLossInk, "A %s!", kMonsterNames[saying.who]);
      break;
    case Plan::Event::HITS:
      say(kHitInk, "%s HITS %d", kPartyNames[saying.who], saying.amount);
      break;
    case Plan::Event::LOSES:
      say(kLossInk, "%s LOSES %d", kPartyNames[saying.who], saying.amount);
      break;
    case Plan::Event::FALLS:
      say(kGoodInk, "THE %s FALLS", kMonsterNames[saying.who]);
      break;
    case Plan::Event::DOOR:
      say(kDoorInk, "A DOOR OPENS");
      break;
    case Plan::Event::GOLD:
      say(kHitInk, "GOLD! +35");
      break;
    case Plan::Event::POTION:
      say(kGoodInk, "A POTION");
      break;
    case Plan::Event::CHEST:
      say(kHitInk, "A CHEST: GOLD +120");
      break;
    case Plan::Event::STAIRS:
      say(kStairsInk, "STAIRS GOING DOWN");
      break;
    default:
      return;
  }
  const int x = centred(line);
  pen.veil(x - 2, 56, Pen::text_width(line) + 4, 7, kBlack, part(0.6f));
  pen.text(line, x, 57, ink);
}

// The four faces in the lower corners: one goes up when it strikes, goes red when it is hurt; its life under it.
void DungeonEffect::draw_faces_(Pen &pen, int at) const {
  constexpr int kColumns[kParty] = {1, 18, 159, 176}, kTop = 46, kWide = 15, kLifeTop = 61;
  constexpr float kActs = 10, kHurts = 14;
  const float now = float(at);
  for (int member = 0; member < kParty; member++) {
    float acts = 0, hurt = 0;  // 1, then less and less
    for (int i = 0; i < Plan::kFights; i++) {
      const Plan::Fight &fight = plan().fight(i);
      for (int k = 0; k < fight.blow_count; k++)
        if (const float since = now - fight.blows[k].at; fight.blows[k].who == member && since >= 0 && since < kActs)
          acts = 1 - since / kActs;
      for (int k = 0; k < fight.strike_count; k++)
        if (const float since = now - fight.strikes[k].at - Plan::kStrikeLands;
            fight.strikes[k].who == member && since >= 0 && since < kHurts)
          hurt = 1 - since / kHurts;
    }
    const int x = kColumns[member], y = kTop - pen::round(acts * 3);
    if (hurt > 0)
      pen.veil(x, y, kWide, 14, kHurtBack, part(0.4f + hurt * 0.5f));
    else if (acts > 0)
      pen.veil(x, y, kWide, 14, kActsBack, part(0.2f + acts * 0.8f));
    else
      pen.veil(x, y, kWide, 14, kBlack, part(0.55f));
    const int red = part(hurt * 0.6f), shakes = hurt > 0.5f ? (at & 1) * 2 - 1 : 0;
    pen.letters(kFaces[member], x + shakes, y + 1, false, [&](uint8_t *q, uint8_t key, int, int) {
      Pen::write(q, kColors.of[key]);
      if (red)
        Pen::blend(q, kHurtFace, red);
    });
    const int life = plan().life(member, at);
    pen.rect(x, kLifeTop, kWide, 2, kLostLife);
    pen.rect(x, kLifeTop, (kWide * life + 99) / 100, 2, life > 60 ? kWell : life > 30 ? kWounded : kDying);
  }
}

// The map in the upper corner, around the party: the cells that it has seen.
void DungeonEffect::draw_map_(Pen &pen, int at) const {
  constexpr int kLeft = 176, kTop = 1, kReach = 7, kWide = 2 * kReach + 1;
  const Plan::Pose pose = plan().pose(at);
  const int x = pen::floor(pose.x), y = pen::floor(pose.y);
  const Rgb wall = kPlaces[plan().place()].wall[0];
  pen.veil(kLeft - 1, kTop - 1, kWide + 2, kWide + 2, kBlack, part(0.6f));
  const int first_x = std::max(0, x - kReach), last_x = std::min(Plan::kSide - 1, x + kReach);
  const int first_y = std::max(0, y - kReach), last_y = std::min(Plan::kSide - 1, y + kReach);
  for (int v = first_y; v <= last_y; v++) {
    uint8_t *q = pen.row(kTop + v - y + kReach) + (kLeft + first_x - x + kReach) * 3;
    for (int u = first_x; u <= last_x; u++, q += 3) {
      const int cell = Plan::cell(u, v);
      if (!plan().seen(cell, at))
        continue;
      if (plan().wall(cell))
        Pen::write(q, wall);
      else
        Pen::blend(q, kMapFloor, part(0.8f));
    }
  }
  pen.put(kLeft + kReach, kTop + kReach, at & 8 ? kArrowHead : kHitInk);
}

void register_dungeon(Registry &registry) { registry.effects().add<DungeonEffect>("dungeon"); }

}  // namespace megazillo
