#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "fretboard.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>

#include "../zilloscope_gfx/raster.h"
#include "cycles.h"
#include "fretboard_art.h"
#include "fretboard_neck.h"
#include "pen.h"
#include "tour.h"

namespace megazillo {

using namespace zilloscope;
using namespace fretboard;

namespace {

constexpr int kStepMs = 33, kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kTitleEnd = 70;  // steps
constexpr uint32_t kTitleCount = std::size(kTitles);

// A line of words in a thin shadow.
void write(Pen &pen, const char *line, int x, int y, Rgb color, int scale = 1) {
  static constexpr int kAround[][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {1, 1}};
  for (const auto &by : kAround)
    pen.text(line, x + by[0], y + by[1], kShadow, scale);
  pen.text(line, x, y, color, scale);
}
void write_middle(Pen &pen, const char *line, int y, Rgb color, int scale = 1) {
  write(pen, line, kWidth / 2 - Pen::text_width(line, scale) / 2, y, color, scale);
}

int whole(float share) { return pen::round(256 * share); }

}  // namespace

FretboardEffect::FretboardEffect(const Params &params)
    : hud_(param_bool(params, "hud", true)),
      stay_(place_of(params, "stage", {"club", "arena", "festival"})),
      pace_(params) {
  if (param_text(params, "orientation", "vertical") == "horizontal")
    long_ = std::make_unique<LongNeck>();
  else
    steep_ = std::make_unique<SteepNeck>();
}

FretboardEffect::~FretboardEffect() = default;

size_t FretboardEffect::bytes() const { return stage_.bytes() + (steep_ ? steep_->bytes() : long_->bytes()); }

void FretboardEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  first_ = fx::below(rng, kPlaces);
  begun_ = false;
  if (steep_)
    stage_.start(steep_->cover(), kHeight, stay_);
  else
    stage_.start(long_->cover(), LongNeck::kTop, stay_);
  // A star: inside at least four of the five lines that join its points
  for (int large = 0; large < 2; large++)
    for (int j = 0; j < 2 * kStarReach; j++) {
      star_[large][j] = 0;
      for (int i = 0; i < 2 * kStarReach; i++) {
        const float x = float(i - kStarReach), y = float(kStarReach - j), radius = large ? 10.5f : 7.0f;
        int inside = 0;
        for (int k = 0; k < 5; k++) {
          const float angle = float(k) * 51.2f - 64;
          inside += x * fx::wave(angle + 192) + y * fx::wave(angle + 128) < radius * 0.4f;
        }
        if (inside >= 4 && std::max(std::fabs(x), std::fabs(y)) <= radius + 0.5f)
          star_[large][j] |= 1u << i;
      }
    }
}

void FretboardEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t time = pace_.at(elapsed_ms);
  const uint32_t number = uint32_t(time / (Song::kSteps * kStepMs)), at = uint32_t(time % (Song::kSteps * kStepMs));
  if (!begun_ || number != number_) {
    begun_ = true;
    number_ = number;
    song_.write(seed_, number);
    place_ = stay_ == kTour ? int((uint32_t(first_) + number % kPlaces) % kPlaces) : stay_;
  }

  Now now;
  now.step = int(at / kStepMs);
  now.quarter = int(at * 4 / kStepMs);
  now.beat = (float(now.quarter) / 4 - Song::kFirst) / float(song_.beat());
  now.part = now.beat - fx::floor(now.beat);
  now.live = now.step >= Song::kFirst - 4 && now.step < song_.end() + song_.beat();
  now.pulse = now.live ? (1 - now.part) * (1 - now.part) : 0;
  now.power = song_.power(now.step);

  Pen pen(canvas.data());
  if (steep_)
    draw_vertical_(pen, now);
  else
    draw_horizontal_(pen, now);
  draw_result_(pen, now);
  draw_title_(pen, now);
  stage_.prepare();
}

// ======================= the two pictures =======================

namespace {

Song::Note played(const Song &song, const Now &now) {
  const int last = song.last(now.quarter);
  if (last >= 0)
    return song.note(last);
  Song::Note none{};
  none.times = 1;
  return none;
}

bool shows_score(const Song &song, const Now &now) { return now.step > kTitleEnd && now.step < song.end() + 40; }

bool wild(const Song &song, const Now &now) { return now.power || played(song, now).streak > 20; }

void draw_score(Pen &pen, const Song::Note &note, int x, int y) {
  char line[12];
  std::snprintf(line, sizeof(line), "%06ld", long(note.score));
  write(pen, line, x, y, kInk);
}

void draw_times(Pen &pen, const Song::Note &note, const Now &now, int x, int y) {
  const char line[] = {'X', char('0' + note.times), 0};
  if (note.times > 1)
    write(pen, line, x, y, now.power ? kPower : kLit, 2);
}

}  // namespace

// The neck in the middle, the band on both sides, the crowd in front.
void FretboardEffect::draw_vertical_(Pen &pen, const Now &now) {
  stage_.draw_back(pen, Place(place_), now, 48);
  stage_.draw_musician(pen, kGuitar, 24, 50, now);
  stage_.draw_musician(pen, kVoice, 2, 48, now);
  stage_.draw_drums(pen, 142, 47, now);
  stage_.draw_musician(pen, kBass, 172, 50, now);
  if (now.power)
    for (const int x : {6, 48, 143, 186})
      stage_.draw_jet(pen, x, 47, now, song_.beat());
  stage_.draw_crowd(pen, 53, now, wild(song_, now));
  steep_->draw(pen, song_, now);
  if (!hud_)
    return;
  if (shows_score(song_, now)) {
    const Song::Note note = played(song_, now);
    draw_score(pen, note, 3, 57);
    draw_times(pen, note, now, 33, 52);
    const int lit = note.times >= 4 ? 8 : note.streak % 8;
    for (int k = 0; k < 8; k++)
      pen.rect(3 + k * 3, 53, 2, 2, k < lit ? kLit : kUnlit);
    draw_needle_(pen, 173, 62, now);
  }
  draw_call_(pen, now);
}

// The neck at the bottom, the whole band above it.
void FretboardEffect::draw_horizontal_(Pen &pen, const Now &now) {
  stage_.draw_back(pen, Place(place_), now, 30);
  stage_.draw_musician(pen, kVoice, 56, 28, now);
  stage_.draw_musician(pen, kGuitar, 82, 32, now);
  stage_.draw_drums(pen, 110, 28, now);
  stage_.draw_musician(pen, kBass, 143, 30, now);
  stage_.draw_crowd(pen, 26, now, wild(song_, now));
  long_->draw(pen, song_, now);
  if (!hud_)
    return;
  if (shows_score(song_, now)) {
    const Song::Note note = played(song_, now);
    draw_score(pen, note, 3, 3);
    draw_times(pen, note, now, 3, 11);
    draw_needle_(pen, 176, 16, now);
  }
  draw_call_(pen, now);
}

// ======================= what is written =======================

// How the crowd likes it: a dial from red to green.
void FretboardEffect::draw_needle_(Pen &pen, int x, int y, const Now &now) const {
  constexpr int kTicks = 32;
  const float mood = song_.mood(song_.last(now.quarter));
  for (int i = 0; i <= kTicks; i++) {
    const float share = float(i) / kTicks;
    const Rgb color = pen::scaled(kDial[share < 0.33f ? 0 : share < 0.66f ? 1 : 2],
                                  std::fabs(share - mood) < 0.06f ? 1.2f : 0.6f);
    for (int away = 9; away < 12; away++)
      pen.put(x + pen::round(-float(away) * fx::icos(i * 4)), y + pen::round(-float(away) * fx::isin(i * 4)), color);
  }
  for_line(x, y, x + pen::round(-10 * fx::wave(64 + mood * 128)), y + pen::round(-10 * fx::wave(mood * 128)),
           [&](int px, int py) { pen.put(px, py, kInk); });
}

void FretboardEffect::draw_call_(Pen &pen, const Now &now) const {
  for (int i = 0; i < Song::kCalls; i++) {
    const int call = song_.call(i);
    if (call < 0)
      continue;
    const int since = now.quarter - song_.note(call).at;
    if (since < 0 || since >= 32 * 4)
      continue;
    char line[20];
    std::snprintf(line, sizeof(line), "%d%s", int(song_.note(call).streak), kStreak);
    write_middle(pen, line, 3, kCall);
    return;
  }
}

void FretboardEffect::draw_result_(Pen &pen, const Now &now) const {
  const int since = now.step - song_.result();
  if (since <= 0)
    return;
  pen.veil(0, 0, kWidth, kHeight, kShadow, whole(0.62f * float(std::min(since, 12)) / 12));
  if (since > 4)
    write_middle(pen, kCheer, 5, kPlaceArt[place_].ink, 2);
  for (int k = 0; k < 5; k++) {
    const int lit = since - 12 - k * 7;  // the stars light up one by one, large at first
    const bool on = k < song_.stars() && lit > 0;
    draw_star_(pen, 60 + k * 18, 30, on && lit < 6, on ? kStarOn : kStarOff);
  }
  if (since <= 50)
    return;
  char line[32];
  std::snprintf(line, sizeof(line), "%d%s%d", song_.percent(), kBest, song_.best());
  write_middle(pen, line, 42, kLine);
  std::snprintf(line, sizeof(line), "%ld", long(song_.score()));
  write_middle(pen, line, 51, kScore);
}

void FretboardEffect::draw_star_(Pen &pen, int cx, int cy, bool large, Rgb color) const {
  const float radius = large ? 10.5f : 7.0f;
  for (int j = 0; j < 2 * kStarReach; j++) {
    const uint32_t row = star_[large][j];
    if (!row)
      continue;
    const Rgb tone = pen::scaled(color, 0.72f + 0.16f * (float(kStarReach - j) + radius) / radius);
    for (int i = 0; i < 2 * kStarReach; i++)
      if (row >> i & 1)
        pen.put(cx + i - kStarReach, cy + j - kStarReach, tone);
  }
}

// The title, the count, and the dark between two songs.
void FretboardEffect::draw_title_(Pen &pen, const Now &now) const {
  const int t = now.step;
  if (t < kTitleEnd) {
    const float shown = t < 8 ? float(t) / 8 : t > kTitleEnd - 12 ? float(kTitleEnd - t) / 12 : 1.0f;
    pen.veil(0, 18, kWidth, 28, kShadow, whole(0.72f * shown));
    if (shown > 0.4f) {
      const Title &title = kTitles[(hash32(seed_, 3) % kTitleCount + number_ % kTitleCount) % kTitleCount];
      write_middle(pen, title.song, 21, kPlaceArt[place_].ink, 2);
      char line[48];
      std::snprintf(line, sizeof(line), "%s%s", kPlayedBy, title.band);
      write_middle(pen, line, 36, kLine);
    }
  }
  if (t > Song::kFirst - 30 && t < Song::kFirst) {
    const char count[] = {char('3' - (t - Song::kFirst + 30) / 10), 0};
    write_middle(pen, count, 22, kInk, 3);
  }
  const float dark = t < 6 ? 1 - float(t) / 6 : t > Song::kSteps - 10 ? float(t - Song::kSteps + 10) / 10 : 0.0f;
  if (dark > 0)
    pen.veil(0, 0, kWidth, kHeight, Rgb(), whole(dark));
}

void register_fretboard(Registry &registry) { registry.effects().add<FretboardEffect>("fretboard"); }

}  // namespace megazillo
