#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "fretboard_neck.h"

#include <algorithm>
#include <cmath>

#include "cycles.h"

namespace megazillo {
namespace fretboard {

using namespace zilloscope;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kBefore = 8;       // beats added before the first one, two bars: no time is below 0 any more
constexpr int kPassing = 8;      // notes behind the last one begun that may still be seen
constexpr int kBurst = 9 * 4;    // how long a note that is struck burns, in quarters of a step

uint32_t grain(int x, int y) { return mix32(uint32_t(x) * 374761393u + uint32_t(y) * 668265263u); }

// k 256ths of b over a.
Rgb over(Rgb a, Rgb b, int k) {
  return Rgb(uint8_t(a.r + ((b.r - a.r) * k >> 8)), uint8_t(a.g + ((b.g - a.g) * k >> 8)),
             uint8_t(a.b + ((b.b - a.b) * k >> 8)));
}

// Calls draw(note) for each note that may be seen, from the first one or from the last one: those that begin before
// `until`, in quarters of a step.
template<typename Draw> void for_notes(const Song &song, int quarter, int until, bool backwards, const Draw &draw) {
  const int first = std::max(0, song.last(quarter) - kPassing), last = song.last(until);
  for (int i = first; i <= last; i++)
    draw(song.note(backwards ? first + last - i : i));
}

template<typename Draw> void for_lanes(int lanes, const Draw &draw) {
  for (int lane = 0; lane < kLanes; lane++)
    if (lanes >> lane & 1)
      draw(lane);
}

}  // namespace

// ======================= in perspective =======================

namespace {

constexpr float kMiddle = 96, kHalf = 43;       // the neck where a note is struck: its middle, half its width
constexpr float kVanish = 1, kStrike = 55;      // the row where it would end, the row of the buttons
constexpr float kDeep = 3.1f, kAhead = 46;      // how much smaller at the far end, how many steps are seen ahead
constexpr float kLane = kHalf * 0.385f;         // from a lane to the next one
constexpr float kButton = kHalf * 0.165f;       // the radius of a button and of a note, across

// The size of what is struck in `ahead` steps, 1 for now.
float size_of(float ahead) { return 1 / (1 + kDeep / kAhead * ahead); }
float row_of(float size) { return kVanish + (kStrike - kVanish) * size; }
float middle_of(int lane, float size) { return kMiddle + float(lane - 2) * kLane * size; }

}  // namespace

SteepNeck::SteepNeck() {
  for (int i = 0; i < kRoots; i++)
    root_[i] = uint16_t(std::sqrt(float(i) / kRootSteps) * 1024);
  for (int i = 0; i < kGrains; i++)
    board_[i] = pen::scaled(kBoard, 0.8f + 0.4f / (kGrains - 1) * float(i));
  for (int y = 0; y < kGrainRows; y++)
    for (int cell = 0; cell < kCells; cell++)
      grain_[y][cell] = uint8_t(grain(cell, y) % kGrains);
  for (int cell = 0; cell < kCells; cell++)
    cell_phase_[cell] = uint8_t(pen::round(((float(cell) + 0.5f) * (2.0f / kCells) - 1) * 0.3f * 256));
  for (int i = 0; i < 256; i++)
    wave_[i] = uint8_t(pen::round((0.45f + 0.25f * fx::isin(i)) * 256));
  for (int i = 0; i <= kRows; i++) {
    Row &row = rows_[i];
    const float size = (float(kTop + i) + 0.5f - kVanish) / (kStrike - kVanish), half = kHalf * size;
    const float ahead = (1 / size - 1) / kDeep * kAhead;
    row.ahead = pen::round(ahead * 256);
    const int fade = pen::round(256 * fx::smoothstep(0, 1, (kAhead - ahead) / (kAhead * 0.28f)));
    row.fade = uint16_t(fade > 250 ? 256 : fade);
    row.long_fade = uint16_t(pen::round(256 * fx::smoothstep(0, 1, (size - 0.25f) * 6)));
    row.left = int16_t(pen::ceil(kMiddle - half - 2.5f));
    row.right = int16_t(pen::floor(kMiddle + half + 1.5f));
    row.cells = uint16_t(cells_.size());
    row.half = int16_t(pen::round(256 * std::max(0.6f, 1.9f * size * (kHalf / 42))));
    for (int lane = 0; lane < kLanes; lane++) {
      const float middle = middle_of(lane, size), thin = 0.5f + 0.25f * size;
      row.lane[lane] = pen::round(middle * 256);
      row.string[lane] = int16_t(pen::ceil(middle - thin - 0.5f));
      row.wide[lane] = uint8_t(pen::floor(middle + thin - 0.5f) - row.string[lane] + 1);
    }
    if (i < kRows)
      for (int x = row.left + 3; x <= row.right - 3; x++) {
        const float across = (float(x) + 0.5f - kMiddle) / half;
        cells_.push_back(uint8_t(std::clamp(pen::floor((across + 1) * (kCells / 2)), 0, kCells - 1)));
      }
  }
}

Cover SteepNeck::cover() const {
  Cover out;
  for (int i = 0; i < kRows; i++)
    if (rows_[i].fade == 256) {
      out.from[kTop + i] = uint8_t((rows_[i].left + 3) & ~3);
      out.to[kTop + i] = uint8_t((rows_[i].right + 1) & ~3);
    }
  return out;
}

void SteepNeck::draw(Pen &pen, const Song &song, const Now &now) const {
  draw_board_(pen, song, now);
  const int until = now.quarter + int(kAhead * 4);
  for_notes(song, now.quarter, until, false, [&](const Song::Note &note) {
    if (note.lasts)
      draw_long_(pen, note, now);
  });
  Song::Button buttons[kLanes];
  song.buttons(now.quarter, buttons);
  for (int lane = 0; lane < kLanes; lane++)
    draw_button_(pen, lane, buttons[lane]);
  for_notes(song, now.quarter, until, true, [&](const Song::Note &note) { draw_note_(pen, note, now); });

  // The flames, over everything
  for (int lane = 0; lane < kLanes; lane++) {
    const Song::Button &button = buttons[lane];
    if (button.since >= kBurst && !button.held)
      continue;
    const float left = 1 - (button.held ? float(2 + (now.step & 1)) / 9 : float(button.since) / kBurst);
    const float x = middle_of(lane, 1);
    pen.glow(x, kStrike - 2, kHalf * 0.3f, kLaneColors[lane], 0.9f * left);
    const Rgb tip = now.power ? kPower : kFlameTip;
    for (uint32_t k = 0; k < 9; k++) {
      const uint32_t h = hash32(k, uint32_t(now.step / 2), uint32_t(lane));
      const float side = float(h % 100) / 50 - 1;
      const float high = (1 - side * side) * kHalf * (0.2f + 0.32f / 7 * float(h >> 8 & 7)) * left + 1;
      const int foot = pen::ceil(high * 0.4f), top = pen::ceil(high);
      // They bend towards their middle as they go up; in 256ths of a pixel
      const float reach = side * kHalf * 0.13f * 256;
      int at = pen::round(x * 256 + reach) + 128;
      const int bend = int(reach * 0.6f / high);
      for (int j = 0; j < top; j++, at -= bend)
        pen.add(at >> 8, int(kStrike) - j, j < foot ? kFlameFoot : tip, int(192 * left));
    }
  }
}

// The board, row by row: the colours of its cells, then its pixels.
void SteepNeck::draw_board_(Pen &pen, const Song &song, const Now &now) const {
  const int beat = song.beat() * 256;
  const int time = now.quarter * 64 + (kBefore * song.beat() - Song::kFirst) * 256;  // in 256ths of a step
  const Rgb edge = now.power ? pen::mixed(kPower, kWhite, 0.4f * now.pulse) : kEdge;
  Rgb colors[kCells];
  for (int i = 0; i < kRows; i++) {
    const Row &row = rows_[i];
    const int at = time + row.ahead, line = at / beat;
    const uint8_t *grains = grain_[at * 3 / beat % kGrainRows];
    if (now.power) {
      const int phase = at * 128 / beat;
      for (int cell = 0; cell < kCells; cell++)
        colors[cell] = over(board_[grains[cell]], kPowerNeck, wave_[(phase + cell_phase_[cell]) & 255]);
    } else {
      for (int cell = 0; cell < kCells; cell++)
        colors[cell] = board_[grains[cell]];
    }
    if (line != (time + rows_[i + 1].ahead) / beat)
      for (Rgb &color : colors)
        color = over(color, kBeatLine, line % 4 ? 87 : 205);

    const int y = kTop + i, from = row.left + 3, to = row.right - 3;
    const uint8_t *cell = cells_.data() + row.cells;
    uint8_t *q = pen.row(y) + from * 3;
    if (row.fade == 256) {
      for (int x = from; x <= to; x++, q += 3)
        Pen::write(q, colors[*cell++]);
    } else {
      for (int x = from; x <= to; x++, q += 3)
        Pen::blend(q, colors[*cell++], row.fade);
    }
    pen.veil(row.left, y, 3, 1, edge, row.fade);
    pen.veil(to + 1, y, 3, 1, edge, row.fade);
    for (int lane = 0; lane < kLanes; lane++)
      pen.veil(row.string[lane], y, row.wide[lane], 1, kLaneString, 154 * row.fade >> 8);
  }
}

// What a long note leaves behind it, down to the button while it is held; it wavers then.
void SteepNeck::draw_long_(Pen &pen, const Song::Note &note, const Now &now) const {
  const int left = note.at + note.lasts - now.quarter;
  const bool held = !note.missed && now.quarter >= note.at;
  if (left <= 0)
    return;
  const float near = held ? 0.0f : float(std::max(note.at - now.quarter, -20)) / 4;
  const int top = std::max(pen::ceil(row_of(size_of(std::min(kAhead, float(left) / 4)))), kTop);
  const int bottom = std::min(pen::ceil(row_of(size_of(near))), kHeight);
  for_lanes(note.lanes, [&](int lane) {
    const Rgb color = note.missed ? kMissedLong
                      : held      ? pen::mixed(kLaneColors[lane], kWhite, 0.35f)
                                  : kLaneColors[lane];
    for (int y = top; y < bottom; y++) {
      const Row &row = rows_[y - kTop];
      int middle = row.lane[lane];
      if (held)
        middle += fx::isin8(now.quarter * 64 / 7 + y * 256 / 9) * 205 >> 7;
      const int last = std::min((middle + row.half) >> 8, kWidth - 1);
      uint8_t *q = pen.row(y) + ((middle - row.half) >> 8) * 3;
      for (int x = (middle - row.half) >> 8; x <= last; x++, q += 3) {
        const int k = std::min(row.half + 128 - std::abs(x * 256 + 128 - middle), 256);
        if (k > 0)
          Pen::blend(q, color, k * row.long_fade >> 8);
      }
    }
  });
}

template<typename Paint>
void SteepNeck::oval_(Pen &pen, float x, float y, float across, float down, float soft, const Paint &paint) const {
  // Distances from the middle in 4096ths of the radius, their squares in 4096ths too
  const float reach = 1 + soft / across, step_x = 4096 / across, step_y = 4096 / down;
  const int step = int(step_x), slope = int(across * 256), more = int(soft * 256);
  const int left = std::max(pen::ceil(x - across * reach - 0.5f), 0);
  const int right = std::min(pen::floor(x + across * reach - 0.5f), kWidth - 1);
  const int bottom = std::min(pen::floor(y + down * reach - 0.5f), kHeight - 1);
  const int first = int((float(left) + 0.5f - x) * step_x);
  for (int j = std::max(pen::ceil(y - down * reach - 0.5f), 0); j <= bottom; j++) {
    const int v = int((float(j) + 0.5f - y) * step_y), square = v * v >> 12;
    uint8_t *q = pen.row(j) + left * 3;
    for (int i = left, u = first; i <= right; i++, u += step, q += 3) {
      const int index = ((u * u >> 12) + square) >> 4;
      if (index >= kRoots)
        continue;
      const int root = root_[index], k = ((1024 - root) * slope >> 10) + more;
      if (k > 0)
        paint(q, root, v < 0, std::min(k, 256));
    }
  }
}

void SteepNeck::draw_button_(Pen &pen, int lane, const Song::Button &button) const {
  const Rgb ring = kLaneColors[lane], inside = button.pressed ? pen::mixed(ring, kWhite, 0.6f) : kButtonHole;
  oval_(pen, middle_of(lane, 1), kStrike, kButton, kButton * 0.56f, 0.6f,
        [&](uint8_t *q, int root, bool, int k) { Pen::blend(q, root > 717 ? ring : inside, k); });
}

// A note, in relief: a dark rim, its colour, a white heart. Struck, it is gone; missed, it goes by.
void SteepNeck::draw_note_(Pen &pen, const Song::Note &note, const Now &now) const {
  const int left = note.at - now.quarter;
  if (left > int(kAhead * 0.97f * 4) || (left <= 0 && !note.missed) || left < -24)
    return;
  const float ahead = float(left) / 4, size = size_of(ahead), radius = kButton * size;
  const int fade = pen::round(256 * fx::smoothstep(0, 1, (kAhead - ahead) / (kAhead * 0.2f)));
  const float shine = 0.35f + 0.3f * fx::wave(float(now.quarter % 64) * 4);
  for_lanes(note.lanes, [&](int lane) {
    const Rgb color = note.missed && left < 0 ? kMissed
                      : now.power             ? pen::mixed(kLaneColors[lane], kPower, 0.35f)
                                              : kLaneColors[lane];
    const Rgb rim = pen::scaled(color, 0.35f);
    Rgb plain[2] = {pen::scaled(color, 0.82f), pen::scaled(color, 1.15f)};  // below its middle, above
    Rgb heart[2] = {pen::mixed(color, kWhite, 0.6f), kWhite};
    if (note.star)
      for (Rgb *tone : {&plain[0], &plain[1], &heart[0], &heart[1]})
        *tone = pen::mixed(*tone, kPower, shine);
    const float x = middle_of(lane, size), y = row_of(size) - 0.6f * size;
    oval_(pen, x, y, radius, radius * 0.52f, 0.5f, [&](uint8_t *q, int root, bool above, int k) {
      Pen::blend(q, root > 819 ? rim : root > 369 ? plain[above] : heart[above], k * fade >> 8);
    });
    if (note.star && radius > 3) {
      static constexpr int kGlints[] = {-2, 2, 0, 1};
      pen.add(pen::round(x) + kGlints[now.step / 2 % 4], pen::round(y - 2), kWhite, fade);
    }
  });
}

// ======================= along the display =======================

namespace {

constexpr int kHit = 30;                                  // the column of the buttons
constexpr int kStrings[kLanes] = {36, 42, 48, 54, 60};    // their rows
constexpr int kInlayRow = 45;
constexpr int kOnString = 141;                            // how much of a string covers what is under it, in 256ths

bool on_string(int y) { return std::find(std::begin(kStrings), std::end(kStrings), y) != std::end(kStrings); }

// Two pixels a step, for everything together: the column of a time, `origin` being the one of the first beat.
int column_of(int origin, int quarter) { return origin + ((quarter - Song::kFirst * 4) >> 1); }

}  // namespace

LongNeck::LongNeck() { ring_.ring(3, 1.1f); }

Cover LongNeck::cover() const {
  Cover out;
  std::fill(out.to + kTop, out.to + kHeight, uint8_t(kWidth));
  return out;
}

void LongNeck::draw(Pen &pen, const Song &song, const Now &now) {
  const int origin = kHit + ((Song::kFirst * 4 - now.quarter) >> 1);
  const int until = now.quarter + (kWidth + 4 - kHit) * 2;
  draw_wood_(pen, song, now, origin);
  for_notes(song, now.quarter, until, false, [&](const Song::Note &note) {
    if (note.lasts)
      draw_long_(pen, note, now, origin);
  });
  Song::Button buttons[kLanes];
  song.buttons(now.quarter, buttons);
  for (int lane = 0; lane < kLanes; lane++)
    draw_button_(pen, lane, buttons[lane], now);
  for_notes(song, now.quarter, until, false, [&](const Song::Note &note) { draw_note_(pen, note, now, origin); });
}

// A wave along the neck, a turn every two beats.
void LongNeck::take_light_(int plank, int origin) {
  constexpr int kRest = 256 - kOnString;
  const Rgb string = pen::scaled(kString, float(kOnString) / 256);
  const int step = 64 * 256 / plank;
  int phase = -origin * step;
  for (int x = 0; x < kWidth; x++, phase += step) {
    const int k = 128 + (fx::isin8(phase >> 8) * 51 >> 7);
    const Rgb blue(uint8_t(kPowerNeck.r * k >> 8), uint8_t(kPowerNeck.g * k >> 8), uint8_t(kPowerNeck.b * k >> 8));
    keep_[0][x] = uint16_t(256 - k);
    more_[0][x] = blue;
    keep_[1][x] = uint16_t((256 - k) * kRest >> 8);
    more_[1][x] = Rgb(uint8_t(string.r + (blue.r * kRest >> 8)), uint8_t(string.g + (blue.g * kRest >> 8)),
                      uint8_t(string.b + (blue.b * kRest >> 8)));
  }
}

// Planks half a beat long, each row of its own colour; then the frets, the strings over them, the inlays.
void LongNeck::draw_wood_(Pen &pen, const Song &song, const Now &now, int origin) {
  const int plank = song.beat();  // pixels: half a beat
  const int first = (kBefore * 4 * plank - origin) / plank - kBefore * 4;  // the one at the left edge
  if (now.power)
    take_light_(plank, origin);
  for (int y = kTop + 1; y < kHeight - 1; y++) {
    const bool string = on_string(y);
    uint8_t *q = pen.row(y);
    const uint16_t *kept = keep_[string];
    const Rgb *added = more_[string];
    for (int x = 0, k = first; x < kWidth; k++) {
      const int end = std::min(origin + (k + 1) * plank, kWidth), shade = 218 + int((grain(k, y) >> 26) * 77 >> 6);
      Rgb wood(uint8_t(kWood.r * shade >> 8), uint8_t(kWood.g * shade >> 8), uint8_t(kWood.b * shade >> 8));
      if (now.power) {
        for (; x < end; x++, q += 3) {
          const int left = *kept++;
          q[0] = uint8_t((wood.r * left >> 8) + added->r);
          q[1] = uint8_t((wood.g * left >> 8) + added->g);
          q[2] = uint8_t((wood.b * left >> 8) + added->b);
          added++;
        }
      } else {
        if (string)
          wood = over(wood, kString, kOnString);
        for (; x < end; x++, q += 3)
          Pen::write(q, wood);
      }
    }
  }
  const Rgb edge = now.power ? kPower : kWoodEdge;
  pen.span(0, kWidth - 1, kTop, edge);
  pen.span(0, kWidth - 1, kHeight - 1, edge);

  const int fret = 2 * plank;  // pixels: a beat
  for (int beat = first / 2 - 1; origin + beat * fret < kWidth; beat++) {
    const int x = origin + beat * fret, bar = beat & 3;
    const Rgb metal = bar ? kFret : kBarFret;
    pen.rect(x, kTop + 1, 2, kHeight - kTop - 2, metal);
    for (const int y : kStrings)
      pen.rect(x, y, 2, 1, over(metal, kString, kOnString));
    if (bar == 2)
      pen.rect(x + plank - 1, kInlayRow - 1, 3, 3, kInlay);
  }
}

void LongNeck::draw_long_(Pen &pen, const Song::Note &note, const Now &now, int origin) const {
  const bool held = !note.missed && now.quarter >= note.at;
  const int from = std::max(held ? kHit : column_of(origin, note.at), 0);
  const int to = std::min(column_of(origin, note.at + note.lasts), kWidth);
  if (from >= to)
    return;
  for_lanes(note.lanes, [&](int lane) {
    const bool lost = note.missed && now.quarter > note.at;
    const Rgb color = lost ? kMissed : kLaneColors[lane];
    const Rgb side = lost ? color : pen::scaled(color, 0.7f);
    const Rgb core = lost ? color : pen::mixed(color, kWhite, held ? 0.7f : 0.2f);
    const int y = kStrings[lane];
    if (!held) {
      for (int j = -1; j <= 1; j++)
        pen.span(from, to - 1, y + j, j ? side : core);
      return;
    }
    // It wavers, by a pixel up and down
    for (int x = from; x < to; x++) {
      const int wave = fx::isin8(now.quarter * 64 / 7 + (x * 372 >> 4)), at = y + (wave > 70) - (wave < -70);
      pen.put(x, at - 1, side);
      pen.put(x, at, core);
      pen.put(x, at + 1, side);
    }
  });
}

void LongNeck::draw_button_(Pen &pen, int lane, const Song::Button &button, const Now &now) const {
  const int y = kStrings[lane];
  const Rgb color = kLaneColors[lane];
  ring_.draw(pen, kHit, y, color);
  if (button.since < 16 || button.held) {
    const Rgb white = pen::mixed(color, kWhite, 0.6f);
    for (int j = -2; j <= 2; j++)
      pen.span(kHit - (std::abs(j) == 2 ? 1 : 2), kHit + (std::abs(j) == 2 ? 1 : 2), y + j, white);
  }
  if (button.since >= kBurst && !button.held)
    return;
  const float since = float(button.since) / 4, left = button.held ? 0.8f : 1 - since / 9;
  pen.glow(kHit, float(y), 10, now.power ? kPower : color, left);
  // The sparks fly away together, or come at random under a long note
  const uint32_t draw = uint32_t(button.since < kBurst ? (now.quarter - button.since) / 4 : now.step);
  for (uint32_t k = 0; k < 6; k++) {
    const uint32_t h = hash32(k, uint32_t(lane), draw);
    const float away = button.held ? float(3 + (h >> 8 & 7)) : since * 1.3f + 2;
    pen.add(pen::round(kHit + fx::isin(int(h & 255)) * away), pen::round(float(y) + fx::icos(int(h & 255)) * away),
            kSpark, int(256 * left));
  }
}

void LongNeck::draw_note_(Pen &pen, const Song::Note &note, const Now &now, int origin) const {
  const int left = note.at - now.quarter;
  if (left <= 0 && !note.missed)
    return;
  constexpr Drawing kNote = drawing(kBead);
  const int x = column_of(origin, note.at);
  for_lanes(note.lanes, [&](int lane) {
    const Rgb color = note.missed && left < 0 ? kMissed
                      : now.power             ? pen::mixed(kLaneColors[lane], kPower, 0.25f)
                                              : kLaneColors[lane];
    const Rgb dark = pen::scaled(color, 0.45f);
    const int y = kStrings[lane];
    pen.letters(kNote, x - kNote.w / 2, y - kNote.h / 2, false, [&](uint8_t *q, uint8_t key, int, int) {
      if (key == 'c')
        Pen::write(q, color);
      else if (key == 'w')
        Pen::write(q, kWhite);
      else
        Pen::blend(q, dark, key == 'd' ? 152 : 82);
    });
    if (note.star)
      pen.add(x, y - 2 + now.step / 4 % 4, kPower);
  });
}

}  // namespace fretboard
}  // namespace megazillo
