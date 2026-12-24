#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "war_room.h"

#include <cstdio>
#include <string>

#include "cycles.h"
#include "war_room_art.h"

namespace megazillo {

using namespace zilloscope;
using namespace war_room;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kMapRows = int(sizeof(kMap) / sizeof(kMap[0]));
constexpr int kGround = 58;  // the row where the cloud stands

// The cloud's heat (0 cold, 1 white) as the phosphor shows it.
Rgb phosphor(float heat) {
  static constexpr struct {
    float at, light;  // of the orange cloud, as a grey
  } kStops[] = {{0, 33}, {0.18f, 59}, {0.35f, 98}, {0.55f, 164}, {0.78f, 213}, {1, 250}};
  int i = 1;
  while (i < 5 && heat > kStops[i].at)
    i++;
  const float part = unit01((heat - kStops[i - 1].at) / (kStops[i].at - kStops[i - 1].at));
  const float v = kStops[i - 1].light + (kStops[i].light - kStops[i - 1].light) * part;
  return Rgb(fx::channel(v * 0.16f + std::max(0.0f, v - 190) * 2), fx::channel(v * 1.05f),
             fx::channel(v * 0.5f + std::max(0.0f, v - 200)));
}

}  // namespace

bool WarRoomEffect::land(int x, int y) {
  return x >= 0 && x < kWidth && y >= 0 && y < kMapRows && kMap[y][x] != '.';
}

WarRoomEffect::Missile WarRoomEffect::missile_of(uint32_t seed, int index) {
  Rng rng = rng_of(seed, 1, uint32_t(index));
  const auto spot = [&rng](int &x, int &y) {
    x = 40, y = 20;  // on the land, should the draws all fall in the sea
    for (int i = 0; i < 40; i++) {
      const int column = fx::below(rng, kWidth);
      const int row = 6 + fx::below(rng, 44);
      if (land(column, row)) {
        x = column, y = row;
        return;
      }
    }
  };
  Missile missile{};
  // One alone, then the answer: more and more of them.
  missile.leaves = index == 0 ? 600 : 2200 + uint32_t(9200 * std::sqrt(float(index) / kMissiles));
  spot(missile.from_x, missile.from_y);
  int far = -1;
  for (int i = 0; i < 3; i++) {  // the farthest of three targets
    int x, y;
    spot(x, y);
    const int away = std::abs(x - missile.from_x) + std::abs(y - missile.from_y);
    if (away > far)
      far = away, missile.to_x = x, missile.to_y = y;
  }
  // The highest way whose summit is on the row 3: the two ends are lower (row 6 at least).
  const float root = std::sqrt(float(missile.from_y - 3)) + std::sqrt(float(missile.to_y - 3));
  missile.top = std::min(8 + float(std::abs(missile.to_x - missile.from_x)) * 0.22f, root * root / 4);
  return missile;
}

WarRoomEffect::WarRoomEffect(const Params &params) : pace_(params) {
  const std::string style = param_text(params, "style", "phosphor");
  if (style == "cinema" || style == "archive")
    film_ = std::make_unique<Film>(style == "archive");
}

void WarRoomEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  if (film_) {
    film_->start(seed_);
    return;
  }
  angles_.assign(kSide * kSide, 0);
  kinds_.assign(kSide * kSide, 0);
  for (int y = -kRadar; y <= kRadar; y++)
    for (int x = -kRadar; x <= kRadar; x++) {
      const int at = (y + kRadar) * kSide + x + kRadar, square = x * x + y * y;
      if (square > kRadar * kRadar)
        continue;
      angles_[at] = uint8_t(fx::round_js(fx::angle_of(float(x), float(y))) & 255);
      const float away = std::sqrt(float(square));
      const bool line = x == 0 || y == 0 || std::fabs(away - 27.5f) < 0.6f || std::fabs(away - 14) < 0.5f;
      kinds_[at] = line ? 2 : 1;
    }
  for (int i = 0; i < 256; i++)
    heat_[i] = phosphor(float(i) / 255);
}

// The alert: the radar at the left, the five levels at the right.
void WarRoomEffect::alert_(Pen &pen, fx::Fb &fb, uint32_t t, uint32_t seed) const {
  constexpr int kTurn = 2600, kEach = 1900;  // ms: a turn of the beam, a level
  constexpr int kMiddle = 32, kLeft = 70;
  const int beam = fx::turn(t, kTurn);
  Rgb colors[2][256];  // by the angle behind the beam: inside, on a line
  for (int i = 0; i < 256; i++) {
    const float glow = std::max(0.0f, 1 - float(i) / 256 * 2.2f);
    for (int line = 0; line < 2; line++)
      colors[line][i] = Rgb(fx::channel(10 * glow), fx::channel(20 + 150 * glow + float(line * 60)),
                            fx::channel(14 + 50 * glow + float(line * 24)));
  }
  for (int y = 0; y < kSide; y++) {
    uint8_t *q = pen.at(kMiddle - kRadar, kMiddle - kRadar + y);
    const uint8_t *kind = &kinds_[size_t(y * kSide)], *angle = &angles_[size_t(y * kSide)];
    for (int x = 0; x < kSide; x++, q += 3)
      if (kind[x])
        Pen::write(q, colors[kind[x] - 1][(beam - angle[x]) & 255]);
  }
  for (int i = 0; i < 9; i++) {  // what comes nearer
    const uint32_t seen = 1500 + uint32_t(i) * 900;
    if (t <= seen)
      break;
    const float turn = unit(seed, 2, uint32_t(i)) * 256, away = 24 - float(t - seen + 1500) * 0.0009f;
    const float behind = fx::wrapf(float(beam) - turn, 256) / 256;
    pen.glow(kMiddle + away * fx::wave(turn + 64), kMiddle + away * fx::wave(turn), 3.5f, kAlarm,
             unit01(1.2f - behind));
  }

  const int level = std::max(1, 5 - int(t / kEach));
  write(fb, kLeft, 5, "DEFCON", kPhosphor, 2);
  for (int n = 5; n >= 1; n--) {
    const int x = kLeft + (5 - n) * 24;
    const bool on = n == level;
    Rgb c = n == 1 && !on ? kLevelOne : kLevels[n - 1];
    if (n == 1 && on && t % 500 >= 300)
      c = pen::scaled(c, 0.45f);
    pen.rect(x, 24, 21, 25, on ? c : pen::scaled(c, 0.2f));
    const char digit[2] = {char('0' + n), 0};
    write(fb, x + 6, 30, digit, on ? Rgb(0, 0, 0) : pen::scaled(c, 0.5f), 2);
  }
  if (level > 1)
    write(fb, kLeft, 54, "TRACKING...", kDim);
  else if (t % 660 < 430)
    write(fb, 76, 54, "MISSILES INCOMING", kAlarm);
}

// The launches: the ways of the missiles over the world, the impacts that stay red.
void WarRoomEffect::launches_(Pen &pen, fx::Fb &fb, uint32_t t, uint32_t seed) const {
  constexpr Inks kColors = make_inks(kMapInks);
  for (int y = 0; y < kMapRows; y++) {
    uint8_t *q = pen.row(y);
    for (const char *key = kMap[y]; *key; key++, q += 3)
      if (*key != '.')
        Pen::write(q, kColors.of[uint8_t(*key)]);
  }
  int impacts = 0;
  Missile missiles[kMissiles];
  int out = 0;
  for (; out < kMissiles; out++) {
    missiles[out] = missile_of(seed, out);
    if (missiles[out].leaves > t)
      break;  // they leave in their order
  }
  for (int i = 0; i < out; i++) {  // the impacts, under the ways
    const Missile &m = missiles[i];
    if (t < m.leaves + kFlight)
      continue;
    impacts++;
    const float since = float(t - m.leaves - kFlight) / kFlight;
    const float hot = decay(since * 2);
    pen.glow(float(m.to_x), float(m.to_y), 5 + 9 * ease(since, 0.5f), pen::mixed(Rgb(255, 60, 10), Rgb(255, 250, 220), hot),
             0.25f + decay(since * 1.6f));
  }
  for (int i = 0; i < out; i++) {
    const Missile &m = missiles[i];
    const float along = float(t - m.leaves) / kFlight, head = std::min(1.0f, along);
    if (along >= 1.9f)
      continue;
    const float shown = along > 1 ? 1.9f - along : 1;
    const float dx = float(m.to_x - m.from_x), dy = float(m.to_y - m.from_y);
    const auto y_at = [&](float k) { return float(m.from_y) + dy * k - m.top * 4 * k * (1 - k); };
    const int points = std::max(24, int(std::fabs(dx) + std::fabs(dy) * 0.5f + m.top * 2));
    int before_x = -1, before_y = -1;
    for (int j = 0; float(j) < float(points) * head; j++) {
      const float k = float(j) / float(points);
      const int x = pen::round(float(m.from_x) + dx * k), y = pen::round(y_at(k));
      if (x == before_x && y == before_y)
        continue;
      before_x = x, before_y = y;
      if (uint8_t *q = pen.at(x, y))
        Pen::blend(q, kTrail, int(256 * shown * (0.25f + 0.75f * unit01(1 - (head - k) * 3))));
    }
    if (along < 1)
      pen.glow(float(m.from_x) + dx * head, y_at(head), 3, Rgb(255, 255, 200), 1);
  }

  pen.rect(0, 56, kWidth, 8, Rgb(0, 0, 0));
  char text[24];
  std::snprintf(text, sizeof(text), "IMPACTS %02d", impacts);
  write(fb, 2, 57, text, kAlarm);
  std::snprintf(text, sizeof(text), "T-%02d", int((kLaunches - t + 999) / 1000));
  write(fb, kWidth - 26, 57, text, kPhosphor);
  const float flash = fx::smoothstep(float(kLaunches - 900), float(kLaunches), float(t));
  if (flash > 0)
    pen.veil(0, 0, kWidth, kHeight, kFlash, int(256 * flash));
}

// The explosion, then the last line.
void WarRoomEffect::blast_(Pen &pen, fx::Fb &fb, uint32_t t, uint32_t seed) {
  constexpr uint32_t kDark = 10500, kType = 10600;  // ms: the cloud is gone, the line is typed
  if (t < kDark) {
    constexpr Rgb kGrid{6, 66, 32};
    for (int i = 0; i < 8; i++)
      pen.span(0, kWidth - 1, kGround - 1 + i * i / 8, kGrid);
    for (int i = -12; i <= 12; i++)
      fb.line(float(96 + i * 9), kGround - 1, float(96 + i * 26), kHeight - 1, kGrid.r, kGrid.g, kGrid.b, fx::Blend::SET);
    cloud_.draw(pen, float(t) / 1000, kGround, seed, heat_);
    if (t > kDark - 1000)
      pen.veil(0, 0, kWidth, kHeight, Rgb(0, 0, 0), int((t - (kDark - 1000)) * 256 / 1000));
  } else if (t >= kType) {
    static constexpr char kLast[] = "GAME OVER";
    const int typed = std::min(int((t - kType) / 130), int(sizeof(kLast)) - 1);
    char text[sizeof(kLast) + 1];
    std::memcpy(text, kLast, size_t(typed));
    text[typed] = t % 600 < 300 ? '_' : ' ';
    text[typed + 1] = 0;
    write(fb, 7, 21, text, kPhosphor, 3);
  }
  const int flash = int(256 * decay(float(t) / 600));
  if (flash > 0)
    pen.veil(0, 0, kWidth, kHeight, kFlash, flash);
}

void WarRoomEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const CycleAt round = cycle_at(pace_.at(elapsed_ms), film_ ? film_->length() : kRound, 0);
  const uint32_t seed = hash32(seed_, round.index);
  Pen pen(canvas.data());
  fx::Fb fb(canvas);
  if (film_) {
    film_->draw(pen, fb, round.at, seed);
    return;
  }
  pen.rect(0, 0, kWidth, kHeight, kScreen);
  if (round.at < kAlert)
    alert_(pen, fb, round.at, seed);
  else if (round.at < kAlert + kLaunches)
    launches_(pen, fb, round.at - kAlert, seed);
  else
    blast_(pen, fb, round.at - kAlert - kLaunches, seed);
  for (int y = 0; y < kHeight; y += 2) {  // the lines of the screen
    uint8_t *q = pen.row(y);
    for (int i = 0; i < kWidth * 3; i++)
      q[i] = uint8_t(q[i] * 205 >> 8);
  }
}

void register_war_room(Registry &registry) { registry.effects().add<WarRoomEffect>("war_room"); }

}  // namespace megazillo
