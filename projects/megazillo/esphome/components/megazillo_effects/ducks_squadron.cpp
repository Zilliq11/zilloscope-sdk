#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "ducks_scenes.h"

#include <cmath>

namespace megazillo {
namespace ducks {

using namespace zilloscope;
using fx::wave;

namespace {

constexpr int kHorizon = 54;
constexpr int kNear = 26, kFar = 12;  // pixels a second, of the fields and of the hills
// The clouds: that drift behind, that pass in front, that swallow the ducks.
constexpr int kSky = 5, kPassing = 2, kBank = 5, kPassingWide = 46;
constexpr struct {
  int x, y, wide;
} kBankOf[kBank] = {{20, 24, 70}, {50, 34, 90}, {10, 46, 80}, {60, 56, 90}, {45, 16, 60}};
enum Gag { ROLL_CALL, LOOPS, TIRED, CLOUD };

}  // namespace

struct Squadron::Moment {
  uint64_t now;
  Hour hour;
  int gag;    // -1: none
  float t;    // seconds into the slot
  int count, scale;
  float lead, apart;  // the column of the first one, the columns between two ranks
  float bank;         // the column of the cloud that swallows them
};

void Squadron::start(uint32_t seed) {
  seed_ = seed;
  int more = kSky * Clouds::cells(44) + kPassing * Clouds::cells(kPassingWide);
  for (const auto &cloud : kBankOf)
    more += Clouds::cells(cloud.wide);
  flock_.start(options_.ducks, 82, more);
  clouds_ = Clouds();
  clouds_.scatter(flock_, seed, kSky, 18, 44);
  for (uint32_t i = 0; i < kPassing; i++)
    clouds_.add(flock_, i + 9, kPassingWide);
  for (uint32_t i = 0; i < kBank; i++)
    clouds_.add(flock_, i + 1, kBankOf[i].wide);
}

// The hills, and the fields like a patchwork, with their farms and their trees.
void Squadron::land_(Pen &pen, const Moment &m) const {
  static constexpr Rgb kHill[3] = {{110, 180, 200}, {150, 60, 120}, {22, 36, 84}};
  static constexpr Rgb kField[4][3] = {{{96, 200, 80}, {180, 84, 90}, {20, 54, 74}},
                                       {{232, 206, 70}, {240, 130, 60}, {48, 60, 86}},
                                       {{60, 160, 70}, {130, 50, 90}, {14, 42, 62}},
                                       {{160, 220, 90}, {214, 104, 76}, {32, 66, 80}}};
  const Rgb hill = m.hour.of(kHill);
  Rgb fields[4][3];  // plain, in a furrow, along the edge
  for (int i = 0; i < 4; i++) {
    fields[i][0] = m.hour.of(kField[i]);
    fields[i][1] = pen::scaled(fields[i][0], 0.84f);
    fields[i][2] = pen::scaled(fields[i][0], 0.7f);
  }
  const auto ridge = [&](float x) { return whole(56 - 2.6f * wave(x * 2.1f + angle(m.now, 54600) + 50)); };
  const float hills = angle(m.now, 20400);
  // The fields lean: a row further down shows what is 1.5 pixel further on. From the ground's own column of the display's
  // first one, a cell of 22 columns has one crop.
  const uint64_t gone = m.now * kNear;
  const uint32_t first = uint32_t(gone / 1000);
  const float part = float(gone % 1000) / 1000;
  uint8_t crops[kWidth + 20], furrows[kWidth + 20];
  for (int i = 0; i < kWidth + 20; i++) {
    crops[i] = uint8_t(hash_xy((first + uint32_t(i)) / 22, 90) & 3);
    furrows[i] = ((first + uint32_t(i)) & 3) == 0;
  }
  for (int x = 0; x < kWidth; x++) {
    const int far = whole(50 - 3 * wave(float(x) * 1.7f + hills)), near = ridge(float(x));
    uint8_t *q = pen.row(far) + x * 3;
    for (int y = far; y < near; y++, q += kWidth * 3)
      Pen::write(q, hill);
    for (int y = near; y < kHeight; y++, q += kWidth * 3) {
      const int at = x + int(part + float(y - near) * 1.5f);
      Pen::write(q, fields[crops[at]][y == near ? 2 : furrows[at]]);
    }
  }
  static constexpr Rgb kWall[3] = {{250, 240, 220}, {230, 150, 130}, {60, 60, 100}};
  static constexpr Rgb kRoof[3] = {{230, 70, 50}, {160, 40, 70}, {60, 34, 74}};
  static constexpr Rgb kTree[3] = {{40, 140, 60}, {110, 40, 80}, {12, 40, 56}};
  const Rgb wall = m.hour.of(kWall), roof = m.hour.of(kRoof), tree = m.hour.of(kTree);
  const float by = travel(m.now, kNear * 1000, 308);
  for (int i = 0; i < 7; i++) {
    const float at = fx::wrapf(float(i * 44 + int(hash_xy(uint32_t(i), 91) % 24)) - by, 308) - 20;
    const int x = whole(at), y = ridge(at);
    if (i % 3 == 0) {
      pen.rect(x, y - 4, 7, 5, wall);
      for (int j = 0; j < 3; j++)
        pen.rect(x - 1 + j, y - 5 - j, 9 - 2 * j, 1, roof);
      pen.rect(x + 2, y - 3, 2, 2, m.hour.night > 0.4f ? Rgb(255, 220, 90) : Rgb(80, 120, 170));
    } else {
      pen.disc(float(x), float(y - 4), 3.2f, tree);
      pen.rect(x, y - 2, 1, 3, Rgb(90, 50, 30));
    }
  }
}

Squadron::Line Squadron::bird_(Pen &pen, const Moment &m, int i) {
  const float t = m.t, s = float(m.scale) / 100, sway = angle(m.now, 60000) + float(i * 50);
  const int rank = (i + 1) >> 1;
  float x = m.lead - float(rank) * m.apart, y = 31 + 1.8f * wave(sway);
  if (i)
    y += (i & 1 ? -1 : 1) * std::min(18.0f, 5 + float(rank) * 4.5f);
  Pose pose;
  pose.scale = int16_t(m.scale);
  pose.flies = 1;
  pose.plumage = int16_t(options_.plumage_of(seed_, i));
  pose.hat = int16_t(options_.hat_of(seed_, i));
  pose.tilt = int16_t(whole(1.2f * wave(sway + 64)) * 3);
  pose.wing = int16_t(1 + (m.now * 13 / 100 + uint32_t(i * 26)) / 10 % 8);
  pose.frame = int16_t(beat(m.now, 16, 4));
  pose.eye = blinks(m.now, uint32_t(i) * 877, 4100, 130) ? SHUT : OPEN;
  pose.extra = i == 0 ? SCARF : NOTHING;
  const char *text = nullptr;
  bool hangs = false;
  float lift = 0;  // of the balloons, once let go
  if (m.gag == ROLL_CALL && pop(t, 1.5f + float(i) * 0.9f, 2.6f + float(i) * 0.9f) > 0 && options_.word != nullptr) {
    text = options_.word;
    pose.beak = 2;
  } else if (m.gag == LOOPS) {
    const float a = (t - 1.2f - float(i) * 0.55f) / 1.7f;
    if (a > 0 && a < 1) {  // up or down, where there is room
      const float turned = fx::ease(a) * 256;
      const int down = y < 34 ? 1 : -1;
      x += 13 * wave(turned);
      y += float(down) * (13 - 13 * wave(turned + 64));
      pose.tilt = int16_t(down * whole(turned / 16) * 16);
      pose.eye = WIDE;
      pose.beak = 1;
    }
  } else if (m.gag == TIRED && i == m.count - 1) {
    if (t > 1.5f && t < 3) {
      text = "PFF";
      pose.wing = int16_t(1 + beat(m.now, 5, 8));
      y += (t - 1.5f) * 4;
    } else if (t >= 3 && t < 4.4f) {  // it falls
      y += 6 + (t - 3) * (t - 3) * 40;
      pose.tilt = 24;
      pose.wing = 2;
      pose.eye = WIDE;
      pose.beak = 3;
    } else if (t >= 4.4f && t < 11.2f) {  // it comes back under three balloons, and lets them go
      const float place = std::max(y, 45.0f), low = t > 10.6f ? place + (y - place) * fx::ease((t - 10.6f) / 0.6f) : place;
      y = 84 + (low - 84) * fx::ease((t - 5) / 3.2f);
      pose.tilt = 0;
      pose.wing = int16_t(t > 10.6f ? 1 + beat(m.now, 13, 8) : 0);
      hangs = true;
      lift = t < 10.6f ? 0 : (t - 10.6f) * 60;
      if (t > 8.4f && t < 10)
        text = "HI!";
    }
  } else if (m.gag == CLOUD && m.bank + 62 < x && t < 11.5f) {
    pose.extra = WOOL;
  }
  if (hangs) {
    static constexpr struct {
      int x, y;
      Rgb color;
    } kBalloons[3] = {{-9, -27, {255, 60, 90}}, {0, -31, {60, 200, 255}}, {9, -27, {255, 220, 50}}};
    for (int j = 0; j < 3; j++) {
      const float to_x = x + float(kBalloons[j].x) * 0.8f + 1.5f * wave(angle(m.now, 70000) + float(j * 60));
      const float to_y = y + float(kBalloons[j].y) - lift;
      const auto thread = [&](int px, int py) { pen.put(px, py, Rgb(230, 230, 240)); };
      if (lift <= 0)
        for_line(whole(to_x), whole(to_y + 4), whole(x - 2), whole(y - 1), thread);
      pen.disc(to_x, to_y, 5, kInk);
      pen.disc(to_x, to_y, 4, kBalloons[j].color);
      pen.rect(whole(to_x) - 2, whole(to_y) - 2, 1, 2, kWhite);
    }
  }
  stamp(pen, flock_.pose(i, pose), x, y + 6);
  if (m.gag == TIRED && i == m.count - 1 && t > 1 && t < 3)
    for (int j = 0; j < 2; j++) {  // drops of sweat
      const float a = fx::wrapf(t * 1.5f + float(j) / 2, 1);
      pen.rect(whole(x + 4 - a * 8), whole(y - 12 - 4 * wave(a * 122)), 1, 2, Rgb(150, 230, 255));
    }
  return {options_.word != nullptr ? text : nullptr, x + 12 * s, y - 13 * s};
}

void Squadron::draw(Pen &pen, uint64_t now) {
  Moment m;
  m.now = now;
  m.hour = Hour::at(options_.time, now);
  m.gag = options_.gags ? int((now / kSlot + hash32(seed_, 1) % kGags) % kGags) : -1;
  m.t = float(now % kSlot) / 1000;
  m.count = options_.ducks;
  m.scale = m.count > 7 ? 62 : m.count > 5 ? 70 : 82;
  const int ranks = std::max(1, m.count / 2);
  m.apart = std::min(38.0f, 128 / float(ranks));
  m.lead = 92 + float(ranks) * m.apart / 2;
  m.bank = m.gag == CLOUD ? 230 - (m.t - 1) * 40 : 999;

  sky(pen, m.hour, kHorizon, now, 28, 13);
  clouds_.drift(pen, m.hour, seed_, now, kSky, 9000, 14, 40);
  land_(pen, m);
  Line lines[kMostDucks];
  for (int i = m.count - 1; i >= 0; i--)
    lines[i] = bird_(pen, m, i);
  for (int i = m.count - 1; i >= 0; i--)
    if (lines[i].text != nullptr)
      say(pen, lines[i].text, lines[i].x, lines[i].y);
  if (m.gag == CLOUD && m.bank > -110)
    for (int i = 0; i < kBank; i++)
      clouds_.draw(pen, m.hour, kSky + kPassing + i, m.bank + float(kBankOf[i].x), float(kBankOf[i].y));
  const float by = travel(now, 52000, 380);
  for (int i = 0; i < kPassing; i++)
    clouds_.draw(pen, m.hour, kSky + i, fx::wrapf(float(i * 190) - by, 380) - 60, 63);
}

}  // namespace ducks
}  // namespace megazillo
