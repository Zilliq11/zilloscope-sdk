#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "llamas_model.h"

#include <algorithm>
#include <cmath>

namespace megazillo {
namespace llamas {

using namespace zilloscope;

// wool, face, legs, muzzle, kind, spotted, fronted, extra, puff
const Coat kCoatList[kCoats] = {
    {{236, 230, 216}, {222, 208, 188}, {226, 216, 200}, {232, 216, 196}, Kind::PLAIN, false, false, {}, {236, 230, 216}},
    {{226, 196, 146}, {204, 166, 116}, {216, 182, 130}, {219, 187, 146}, Kind::PLAIN, false, false, {}, {226, 196, 146}},
    {{134, 82, 44}, {92, 54, 30}, {106, 64, 34}, {141, 108, 86}, Kind::PLAIN, false, false, {}, {134, 82, 44}},
    {{192, 98, 42}, {226, 184, 140}, {214, 164, 116}, {235, 199, 163}, Kind::PLAIN, false, false, {}, {192, 98, 42}},
    {{146, 146, 154}, {96, 96, 106}, {112, 112, 122}, {144, 138, 139}, Kind::PLAIN, false, false, {}, {146, 146, 154}},
    {{62, 54, 56}, {44, 38, 42}, {46, 40, 44}, {104, 90, 86}, Kind::PLAIN, false, false, {}, {62, 54, 56}},
    {{232, 224, 208}, {150, 92, 52}, {222, 210, 192}, {182, 135, 101}, Kind::PLAIN, true, false, {142, 84, 44}, {232, 224, 208}},
    {{228, 216, 194}, {74, 52, 42}, {82, 58, 46}, {128, 107, 94}, Kind::PLAIN, false, true, {104, 68, 46}, {104, 68, 46}},
    {{222, 192, 146}, {190, 146, 100}, {206, 172, 124}, {210, 173, 135}, Kind::INCA, false, false, {}, {222, 192, 146}},
    {{240, 90, 50}, {250, 214, 120}, {240, 150, 40}, {252, 232, 178}, Kind::PAPER, false, false, {}, {240, 90, 50}},
    {{224, 184, 156}, {206, 160, 130}, {236, 226, 210}, {221, 183, 156}, Kind::SHORN, false, false, {}, {240, 232, 218}},
    {{208, 168, 112}, {232, 208, 170}, {196, 152, 98}, {239, 216, 184}, Kind::FRINGE, false, false, {}, {168, 116, 62}},
};
const Rgb kThreads[5] = {{206, 44, 52}, {244, 178, 40}, {28, 128, 132}, {240, 226, 196}, {122, 40, 104}};
const Rgb kFringes[5] = {{232, 62, 44}, {250, 142, 32}, {252, 214, 60}, {92, 184, 70}, {32, 170, 170}};

namespace {

constexpr Rgb kDark{26, 18, 22}, kOutline{34, 22, 30}, kSeam{52, 22, 34};

// The floor of a place of a model, which is never beyond 4096.
inline int whole(float v) { return int(v + 4096) - 4096; }

inline int modulo5(int v) {
  v %= 5;
  return v < 0 ? v + 5 : v;
}

// The zigzags of what is woven.
Rgb woven(float x, float y, float k) {
  const float zigzag = std::fabs(fx::wrapf(x / k, 4) - 2) * k * 0.9f;
  return kThreads[modulo5(whole(((y + zigzag) / (k * 1.5f))))];
}

Rgb colour_of(Role role, const Coat &coat, float x, float y, bool near) {
  const float k = near ? 2.3f : 1;
  if (coat.kind == Kind::PAPER && (role == Role::WOOL || role == Role::LEG || role == Role::PUFF)) {
    const float jag = whole((x / k * 1.1f)) & 1 ? 0.8f : 0;
    return kFringes[modulo5(whole(((y / k + jag) / 2.1f)))];
  }
  switch (role) {
    case Role::WOOL:
      if (coat.spotted && sine(x / k * 0.62f + 1) + sine(y / k * 0.75f + x / k * 0.3f + 2) > 0.7f)
        return coat.extra;
      if (coat.fronted && (near || x > 3 + sine(y) * 0.8f))
        return coat.extra;
      return coat.wool;
    case Role::FACE: return coat.face;
    case Role::LEG: return coat.leg;
    case Role::MUZZLE: return coat.muzzle;
    case Role::PUFF: return coat.puff;
    case Role::WOVEN: return woven(x, y, k);
    case Role::HAT: return woven(x + 1, y * 1.15f + 1, k);
    case Role::POMPOM: return kThreads[1];
    case Role::SHINE: return Rgb(255, 255, 255);
    case Role::PINK: return Rgb(226, 138, 132);
    case Role::GUM: return Rgb(255, 112, 172);
    default: return kDark;
  }
}

// Whether its colour depends on the place.
bool patterned(Role role, const Coat &coat, bool near) {
  if (role == Role::WOVEN || role == Role::HAT)
    return true;
  if (coat.kind == Kind::PAPER)
    return role == Role::WOOL || role == Role::LEG || role == Role::PUFF;
  return role == Role::WOOL && (coat.spotted || (coat.fronted && !near));
}

// k in 256ths.
inline Rgb lit(Rgb c, int k) {
  const auto channel = [k](int v) { return uint8_t(std::min(255, (v * k + 128) >> 8)); };
  return Rgb(channel(c.r), channel(c.g), channel(c.b));
}

}  // namespace

void Model::sweep(Point a, Point b, float r, Role role, float r1) {
  if (count < kMost)
    shapes[count++] = {a, b, r, r1 < 0 ? r : r1, role, false};
}
void Model::ball(Point at, Point radii, Role role) {
  if (count < kMost)
    shapes[count++] = {at, radii, 0, 0, role, true};
}

void body(Model &m, const Coat &coat, const Pose &pose) {
  const bool paper = coat.kind == Kind::PAPER, shorn = coat.kind == Kind::SHORN, inca = coat.kind == Kind::INCA;
  const bool fringe = coat.kind == Kind::FRINGE, runs = pose.run >= 0;
  const float dive = pose.dive;
  m.count = 0;
  const auto leg = [&](float x, float z, float phase, bool fore) {
    float foot, foot_y = 12.2f, knee = 0;
    if (runs) {  // gathered on the ground, stretched in the air
      const float c = -cosine((pose.run + phase) * 2 * kPi), air = sine(pose.run * kPi), way = fore ? 1 : -1;
      foot = x + way * (1.5f + c * 6);
      foot_y -= 1 + air * 2.6f;
      knee = way * (0.8f - c * 0.8f);
    } else {
      const float a = (pose.gait + phase) * 2 * kPi;
      foot = x + sine(a) * pose.stride * 4;
      foot_y -= std::max(0.0f, cosine(a)) * pose.stride * 2.5f;
    }
    foot += dive * (fore ? 5 : sine(pose.kick + z) * 4);
    foot_y -= dive * (fore ? 4 : 1);
    const float knee_x = (x + foot) / 2 + 0.4f + knee, knee_y = 7.5f - dive * (fore ? 1.5f : 0), wide = z * (1 + dive * 0.4f);
    if (paper) {
      m.sweep({x, 3, z}, {foot, foot_y - 0.6f, wide}, 1.5f, Role::LEG, 2.6f);
      return;
    }
    m.sweep({x, 2.5f, z}, {knee_x, knee_y, z}, 2.2f, Role::WOOL, 1.5f);
    m.sweep({knee_x, knee_y, z}, {foot, foot_y, wide}, 1.3f, Role::LEG);
    if (shorn)
      m.ball({foot, foot_y - 2, wide}, {2, 1.9f, 2}, Role::PUFF);
  };
  leg(-6.6f, -2.7f, runs ? 0.05f : 0.55f, false);
  leg(5, -2.7f, 0.04f, true);
  leg(-6.6f, 2.7f, 0, false);
  leg(5, 2.7f, runs ? 0 : 0.5f, true);
  m.sweep({-10, -3, 0}, {-13, -3.2f + pose.graze * 2 - pose.ear * 2, 0}, 2, shorn ? Role::PUFF : Role::WOOL, 1.6f);
  m.sweep({-6, -0.5f, 0}, {4.8f, -0.5f, 0}, paper ? 6.6f : shorn ? 4 : 5.4f, Role::WOOL);
  if (!shorn && !paper)
    m.ball({-6, -2, 0}, {5.8f, 5, 5.2f}, Role::WOOL);
  if (inca)
    m.ball({-1.5f, -1.4f, 0}, {6.2f, 6, 6.2f}, Role::WOVEN);

  const float a = lerp(-1.32f, 0.86f, pose.graze), length = paper ? 9.5f : 12;
  const float hx = 7 + cosine(a) * length, hy = -2 + sine(a) * length;
  m.sweep({6, -1.5f, 0}, {hx, hy, 0}, paper ? 3.5f : shorn ? 2 : 3.4f, Role::WOOL, paper ? 3 : shorn ? 1.7f : 2.6f);
  // the head's own axes: d = towards its nose, u = up, w = its side
  const float b = lerp(lerp(0.14f, 1.22f, pose.graze), -0.55f, dive);
  const float cb = cosine(b), sb = sine(b), cl = cosine(pose.look), sl = sine(pose.look);
  const auto at = [&](float d, float u, float w) {
    const float ahead = cb * d + sb * u;
    return Point{hx + ahead * cl - sl * w, hy + sb * d - cb * u, ahead * sl + cl * w};
  };
  m.sweep(at(0, 0.4f, 0), at(3, 0, 0), 2.6f, Role::FACE, 2.1f);
  m.sweep(at(3.6f, -0.5f - pose.chew * 0.5f, 0), at(5.2f, -0.7f - pose.chew * 0.5f, 0), 1.7f, Role::MUZZLE, 1.4f);
  for (const float w : {-1.7f, 1.7f})
    m.sweep(at(-0.6f, 1.8f, w), at(-1 - pose.ear * 2.4f, 6.6f - pose.ear * 2.4f, w * 1.35f), 1.1f,
            paper ? Role::WOOL : Role::FACE, 0.7f);
  if (inca) {
    m.sweep(at(-1.2f, 1.7f, 0), at(1.6f, 2.2f, 0), 2.5f, Role::HAT);
    for (const float w : {-2.3f, 2.3f}) {
      m.sweep(at(-0.4f, 1.4f, w), at(-0.5f, -2.2f, w), 1, Role::HAT);
      m.ball(at(-0.5f, -4, w), {1.1f, 1.1f, 1.1f}, Role::POMPOM);
    }
    m.ball(at(0.2f, 5.4f, 0), {1.4f, 1.4f, 1.4f}, Role::POMPOM);
  } else {
    m.ball(at(0.2f, 2, 0), {2.1f, 2.1f, 2.1f}, shorn || fringe ? Role::PUFF : Role::WOOL);
    if (fringe)
      m.sweep(at(1, 2, 0), at(3.2f, 1, 0), 1.7f, Role::PUFF);
  }
  m.eye_count = fringe ? 0 : 2;
  m.eyes[0] = at(2, 1, 2.2f);
  m.eyes[1] = at(2, 1, -2.2f);
  m.eye_centre = at(2, 1, 0);
  if (pose.pitch != 0) {
    const float c = cosine(pose.pitch), n = sine(pose.pitch);
    const auto turn = [c, n](Point &p) { p = {p.x * c + p.y * n, p.y * c - p.x * n, p.z}; };
    for (int i = 0; i < m.count; i++) {
      turn(m.shapes[i].a);
      if (!m.shapes[i].ellipsoid)
        turn(m.shapes[i].b);
    }
    turn(m.eyes[0]);
    turn(m.eyes[1]);
    turn(m.eye_centre);
  }
}

void head(Model &m, const Coat &coat, float heading, const Mood &mood) {
  const bool paper = coat.kind == Kind::PAPER, shorn = coat.kind == Kind::SHORN, inca = coat.kind == Kind::INCA;
  const bool fringe = coat.kind == Kind::FRINGE;
  const float puff = mood.puff, back = mood.back, open = mood.open, mouth = mood.mouth;
  const float ch = cosine(heading), sh = sine(heading);
  const float jaw_z = sine(mood.jaw * 2 * kPi) * 3.4f * mood.chewing;
  const float jaw_y = (1 - cosine(mood.jaw * 4 * kPi)) * 0.9f * mood.chewing + mouth * 2.6f;
  m.count = 0;
  m.eye_count = 0;
  m.sweep({-6, 12, 0}, {-14, 66, 0}, shorn ? 8 : 12, Role::WOOL, shorn ? 10 : 17);
  if (inca)
    m.ball({-14, 42, 0}, {31, 15, 32}, Role::WOVEN);
  m.ball({-2, -2, 0}, {shorn ? 11.5f : 14, 16, shorn ? 12.5f : 15}, Role::WOOL);
  m.ball({5, 1.5f, 0}, {10, 13, 11}, Role::FACE);
  m.sweep({9, 7, 0}, {19, 9, 0}, 8.2f + puff, Role::MUZZLE, 6.6f);
  m.ball({13, 14.5f + jaw_y, jaw_z}, {8.6f, 4.8f, 6.6f}, Role::MUZZLE);
  if (mouth > 0.05f)
    m.ball({21, 13.6f, 0}, {3.4f, 1 + mouth * 2.4f, 3 + mouth}, Role::DARK);
  for (const float w : {-1.0f, 1.0f}) {
    // an ear and its pink side, a cheek, a nostril, the corner of the mouth
    const float base_z = w * (inca ? 12 : 8), tip_z = w * lerp(inca ? 16 : 11, 21, back);
    const float tip_x = lerp(-4, -14, back), tip_y = lerp(-29, -13, back);
    m.sweep({-4, -11, base_z}, {tip_x, tip_y, tip_z}, 4, paper ? Role::WOOL : Role::FACE, 1.7f);
    m.sweep({lerp(-4, tip_x, 0.3f) + 2.4f, lerp(-11, tip_y, 0.3f), lerp(base_z, tip_z, 0.3f)},
            {lerp(-4, tip_x, 0.85f) + 1.2f, lerp(-11, tip_y, 0.85f), lerp(base_z, tip_z, 0.85f)}, 2, Role::PINK, 0.8f);
    m.ball({2, 8, w * (8 + puff * 2)}, {8 + puff * 3, 7 + puff * 3.5f, 5.5f + puff * 5.5f}, Role::WOOL);
    m.ball({23.4f, 6.4f, w * 3.2f}, {1.5f, 1.1f, 1.6f}, Role::DARK);
    m.sweep({24.4f, 12.4f, 0}, {12, 13.6f, w * 6.6f}, 0.6f, Role::DARK);
    // an eye, its glint (always on our side), its upper lid and its lashes
    constexpr float ex = 8, ey = -3.5f;
    const float ez = w * 9.6f;
    if (paper)
      m.ball({ex - 1.6f, ey, ez - w * 0.6f}, {4.6f, 5.2f, 4.8f}, Role::SHINE);
    if (open > 0.15f) {
      m.ball({ex, ey, ez}, {3.8f, 3.9f * open, 4.2f}, Role::DARK);
      constexpr float gx = -1.1f, gz = 4;
      m.ball({ex + gx * ch - gz * sh, ey - 1.4f * open, ez + gx * sh + gz * ch},
             {1.1f, 1.1f * std::min(1.0f, open * 1.3f), 1.1f}, Role::SHINE);
    } else {
      m.sweep({ex + 3, ey, ez - w * 2}, {ex - 3, ey + 0.6f, ez + w * 2.6f}, 0.8f, Role::DARK);
    }
    const float lid = ey - 3.7f * open;
    m.sweep({ex + 3.4f, lid + 0.5f, ez - w * 1.5f}, {ex - 1, lid, ez + w * 3.6f}, 0.8f, Role::DARK);
    m.sweep({ex + 1, lid, ez + w * 3.4f}, {ex + 2.5f, lid - 1.8f, ez + w * 6}, 0.6f, Role::DARK);
  }
  m.sweep({25.2f, 8.6f, 0}, {24.6f, 12.4f, 0}, 0.6f, Role::DARK);
  if (inca) {
    m.ball({-2, -13, 0}, {16, 7, 16.5f}, Role::HAT);
    m.ball({-2, -17, 0}, {13, 9, 13}, Role::HAT);
    m.ball({-3, -23, 0}, {7, 5.5f, 7}, Role::HAT);
    m.ball({-3, -29, 0}, {3.3f, 3.2f, 3.3f}, Role::POMPOM);
    for (const float w : {-1.0f, 1.0f}) {
      m.sweep({-1, -11, w * 14.5f}, {-1, 3, w * 16}, 4, Role::HAT, 2.2f);
      m.sweep({-1, 4, w * 16}, {-1, 14, w * 16.5f}, 0.7f, Role::POMPOM);
      m.ball({-1, 16, w * 16.5f}, {2.8f, 2.8f, 2.8f}, Role::POMPOM);
    }
  } else {
    const Role role = shorn || fringe ? Role::PUFF : Role::WOOL;
    m.ball({-1, -14.5f, -5.5f}, {8, 5.5f, 7}, role);
    m.ball({-1, -14.5f, 5.5f}, {8, 5.5f, 7}, role);
    m.ball({3, -16, 0}, {8, 6.5f, 8}, role);
    if (fringe)
      for (int i = -3; i <= 3; i++) {
        const float side = float(i), away = float(std::abs(i));
        m.sweep({7, -15, side * 3.4f}, {13 - away * 0.8f, -1 - away * 0.5f, side * 3.9f}, 2.8f, Role::PUFF, 1.3f);
      }
  }
  if (mood.gum > 0)
    m.ball({23 + mood.gum * 0.9f, 13.5f, 0}, {mood.gum, mood.gum, mood.gum}, Role::GUM);
  if (mood.stuck) {
    m.ball({22, 8, 4}, {4, 2.4f, 3.4f}, Role::GUM);
    m.ball({20, 13, -4}, {4, 2.6f, 4}, Role::GUM);
  }
}

void Sprite::start(int most_wide, int most_high, uint8_t *pixels) {
  most_wide_ = most_wide, most_high_ = most_high;
  wide_ = high_ = 0;
  pixels_ = pixels;
}

void Sprite::stamp(Pen &pen, float cx, float cy) const {
  const int x = left_ + (step_ == 2 ? fx::round_js(cx / 2) * 2 : fx::round_js(cx));
  const int y = top_ + (step_ == 2 ? fx::round_js(cy / 2) * 2 : fx::round_js(cy));
  const int from = std::max(0, -x), to = std::min(wide_, Pen::kWidth - x);
  for (int j = std::max(0, -y), end = std::min(high_, Pen::kHeight - y); j < end; j++) {
    const uint8_t *p = pixels_ + (j * wide_ + from) * 4;
    uint8_t *q = pen.row(y + j) + (x + from) * 3;
    for (int i = from; i < to; i++, p += 4, q += 3) {
      if (p[3] == 255)
        q[0] = p[0], q[1] = p[1], q[2] = p[2];
      else if (p[3])
        Pen::blend(q, Rgb(p[0], p[1], p[2]), p[3]);
    }
  }
}

void Painter::start() {
  cells_.resize(size_t(3 * kHeadWide));
  seen_.resize(size_t(Model::kMost));
}

void Painter::draw(Sprite &sprite, const Model &model, const Coat &coat, Style style, float s, float heading, bool near,
                   int lowest) {
  sprite.wide_ = sprite.high_ = 0;
  if (model.count == 0)
    return;
  const float ch = cosine(heading), sh = sine(heading), inverse = 1 / s;
  // A llama from near is woven in stitches of 2 x 2 pixels.
  const int step = style == Style::WEAVING && s > 0.8f ? 2 : 1;
  const float middle = step == 2 ? 0.5f : 0;
  const auto across = [ch, sh](Point p) { return p.x * ch + p.z * sh; };
  const auto depth = [ch, sh](Point p) { return p.z * ch - p.x * sh; };

  // The box of the model on the display, in cells.
  float left = 1e9f, right = -1e9f, top = 1e9f, bottom = -1e9f;
  float wide[Model::kMost], front[Model::kMost];  // of each shape: half its width, its nearest depth
  uint8_t order[Model::kMost];                    // from the nearest to the farthest
  for (int i = 0; i < model.count; i++) {
    const Shape &q = model.shapes[i];
    const float u0 = across(q.a), u1 = q.ellipsoid ? u0 : across(q.b), v1 = q.ellipsoid ? q.a.y : q.b.y;
    wide[i] = q.ellipsoid ? fx::sqrt(q.b.x * ch * q.b.x * ch + q.b.z * sh * q.b.z * sh) : std::max(q.r, q.r1);
    const float high = q.ellipsoid ? q.b.y : wide[i];
    front[i] = q.ellipsoid ? depth(q.a) + fx::sqrt(q.b.x * sh * q.b.x * sh + q.b.z * ch * q.b.z * ch)
                           : std::max(depth(q.a) + q.r, depth(q.b) + q.r1);
    int j = i;
    for (; j > 0 && front[order[j - 1]] < front[i]; j--)
      order[j] = order[j - 1];
    order[j] = uint8_t(i);
    left = std::min(left, std::min(u0, u1) - wide[i]);
    right = std::max(right, std::max(u0, u1) + wide[i]);
    top = std::min(top, std::min(q.a.y, v1) - high);
    bottom = std::max(bottom, std::max(q.a.y, v1) + high);
  }
  const int first_x = pen::floor((left * s - 2) / float(step)), first_y = pen::floor((top * s - 2) / float(step));
  const int columns = std::min(pen::ceil((right * s + 2) / float(step)) - first_x + 1, sprite.most_wide_ / step);
  const int rows = std::min(std::min(pen::ceil(bottom * s + 2), lowest) / step - first_y + 1, sprite.most_high_ / step);
  if (columns <= 0 || rows <= 0)
    return;
  sprite.step_ = step;
  sprite.left_ = first_x * step, sprite.top_ = first_y * step;
  sprite.wide_ = columns * step, sprite.high_ = rows * step;
  const auto u_of = [&](int x) { return (float((first_x + x) * step) + middle) * inverse; };
  const auto v_of = [&](int y) { return (float((first_y + y) * step) + middle) * inverse; };
  const float du = float(step) * inverse, reach = 1.7f * inverse, to_edge = 64 * s;
  const auto cell_of = [&](float at, int first) {  // the cell where a place of the model is
    return (at * s - middle) / float(step) - float(first);
  };
  int count = 0;
  for (int n = 0; n < model.count; n++) {
    const int i = order[n];
    const Shape &q = model.shapes[i];
    const float ua = across(q.a), va = q.a.y, za = depth(q.a);
    const float ub = q.ellipsoid ? ua : across(q.b), vb = q.ellipsoid ? va : q.b.y, zb = q.ellipsoid ? za : depth(q.b);
    const float w = wide[i], h = q.ellipsoid ? q.b.y : w;
    const int x0 = std::max(0, pen::ceil(cell_of(std::min(ua, ub) - w - reach, first_x)));
    const int x1 = std::min(columns - 1, pen::floor(cell_of(std::max(ua, ub) + w + reach, first_x)));
    const int y0 = std::max(0, pen::ceil(cell_of(std::min(va, vb) - h - reach, first_y)));
    const int y1 = std::min(rows - 1, pen::floor(cell_of(std::max(va, vb) + h + reach, first_y)));
    if (x0 > x1 || y0 > y1)
      continue;
    Seen &p = seen_[size_t(count++)];
    p.u = ua, p.v = va, p.z = za, p.first = u_of(x0) - ua, p.front = front[i];
    p.x0 = uint8_t(x0), p.x1 = uint8_t(x1), p.y0 = uint8_t(y0), p.y1 = uint8_t(y1);
    p.shape = uint8_t(i), p.ellipsoid = q.ellipsoid, p.deep = false;
    if (q.ellipsoid) {
      // Along a row, the depth of its surface is z + sqrt(row + bend u^2) - lean u: u from its middle.
      const float ix = 1 / q.b.x, iz = 1 / q.b.z, iw = 1 / w, least = std::min(w, h);
      const float kx = -sh * ix, kz = ch * iz, ia = 1 / (kx * kx + kz * kz);
      p.ball = {w, iw, 1 / q.b.y, least, ia, (ch * ix * kx + sh * iz * kz) * ia, -(iw * iw) * ia,
                (1 + reach / least) * (1 + reach / least)};
    } else {
      const float dx = ub - ua, dy = vb - va, square = dx * dx + dy * dy;
      p.sweep = {dx, dy, zb - za, q.r, q.r1 - q.r, square > 0 ? 1 / square : 0, 127 / q.r};
      p.deep = std::fabs(zb - za) > 0.5f;
    }
  }

  // The surfaces of a row, each shape in its own box: the nearest wins; outside, how far the nearest edge is.
  const auto beside = [to_edge](Cell &cell, float away) {
    const int edge = int(away * to_edge);
    if (edge < cell.edge)
      cell.edge = uint8_t(edge);
  };
  const auto ball = [&](const Seen &p, Cell *line, float v) {
    const auto &q = p.ball;
    const int x0 = p.x0, x1 = p.x1;
    const float oy = v * q.iv, high = 1 - oy * oy, row = high * q.ia, front = p.front;
    int in0 = x1 + 1, in1 = x1;  // the cells inside
    if (high > 0) {
      const float half = fx::sqrt(high) * q.w;
      in0 = std::max(x0, pen::ceil(cell_of(p.u - half, first_x)));
      in1 = std::min(x1, pen::floor(cell_of(p.u + half, first_x)));
      if (in0 > in1)
        in0 = x1 + 1, in1 = x1;
    }
    const auto outside = [&](int from, int to) {
      for (int x = from; x <= to; x++) {
        if (line[x].shape != kNothing)
          continue;
        const float ox = (p.first + float(x - x0) * du) * q.iw, m2 = ox * ox + oy * oy;
        if (m2 < q.far)
          beside(line[x], (fx::sqrt(std::max(1.0f, m2)) - 1) * q.least);
      }
    };
    outside(x0, in0 - 1);
    outside(in1 + 1, x1);
    const float bend = q.bend, lean = q.lean, middle_z = p.z;
    const uint8_t shape = p.shape;
    float u = p.first + float(in0 - x0) * du;
    for (Cell *cell = line + in0, *end = line + in1; cell <= end; cell++, u += du) {
      if (cell->z >= front)
        continue;
      const float inside = row + bend * u * u, z = middle_z + (inside > 0 ? fx::sqrt(inside) : 0) - lean * u;
      if (z > cell->z)
        cell->z = z, cell->shape = shape;
    }
  };
  const auto sweep = [&](const Seen &p, Cell *line, float v) {
    const auto q = p.sweep;
    const float front = p.front, first_z = p.z;
    const uint8_t shape = p.shape;
    float u = p.first;
    for (Cell *cell = line + p.x0, *end = line + p.x1; cell <= end; cell++, u += du) {
      if (cell->z >= front)
        continue;
      const auto look = [&](float where, bool edges) {
        const float r = q.r + q.dr * where, px = u - q.du * where, py = v - q.dv * where, d2 = px * px + py * py;
        if (d2 >= r * r) {
          if (edges && cell->shape == kNothing && d2 < (r + reach) * (r + reach))
            beside(*cell, fx::sqrt(d2) - r);
          return;
        }
        const float z = first_z + q.dz * where + fx::sqrt(r * r - d2);
        if (z <= cell->z)
          return;
        const float k = q.dr == 0 ? q.even : fx::divide(127, r);
        *cell = {z, int8_t(px * k), int8_t(py * k), shape, 0};
      };
      look(clamp01((u * q.du + v * q.dv) * q.along), true);
      if (p.deep) {
        look(0, false);
        look(1, false);
      }
    }
  };
  const auto row_of = [&](int y) { return cells_.data() + y % 3 * columns; };
  const auto surfaces = [&](int y) {
    Cell *const line = row_of(y);
    std::fill(line, line + columns, Cell{-1e9f, 0, 0, kNothing, 255});
    const float v = v_of(y);
    for (const Seen *p = seen_.data(), *end = p + count; p < end; p++) {
      if (y < p->y0 || y > p->y1)
        continue;
      if (p->ellipsoid)
        ball(*p, line, v - p->v);
      else
        sweep(*p, line, v - p->v);
    }
  };

  // The colours.
  Point inverse_square[Model::kMost];  // of the radii of an ellipsoid
  Rgb plain[Model::kMost];             // the colour of a shape, when it is the same all over
  bool varied[Model::kMost];
  for (int i = 0; i < model.count; i++) {
    const Shape &q = model.shapes[i];
    if (q.ellipsoid)
      inverse_square[i] = {1 / (q.b.x * q.b.x), 1 / (q.b.y * q.b.y), 1 / (q.b.z * q.b.z)};
    varied[i] = patterned(q.role, coat, near);
    if (!varied[i])
      plain[i] = colour_of(q.role, coat, 0, 0, near);
  }
  const float w = near ? 1.05f : 1.9f, curls = near ? 0.5f : 1;
  float bent = 0, curled = 0;  // the curls of the wool along a row
  const auto shade = [&](const Cell &cell, float u, float v) {
    const float mx = u * ch - cell.z * sh, mz = u * sh + cell.z * ch;
    const Shape &q = model.shapes[cell.shape];
    const Rgb c = varied[cell.shape] ? colour_of(q.role, coat, mx + mz, v, near) : plain[cell.shape];
    if (q.role == Role::DARK || q.role == Role::SHINE)
      return c;
    float light;
    if (q.ellipsoid) {
      const Point &by = inverse_square[cell.shape];
      const float nx = (mx - q.a.x) * by.x, ny = (v - q.a.y) * by.y, nz = (mz - q.a.z) * by.z;
      light = fx::divide(-0.42f * (nx * ch + nz * sh) - 0.72f * ny, fx::sqrt(nx * nx + ny * ny + nz * nz));
    } else {
      light = (-0.42f / 127) * float(cell.nx) - (0.72f / 127) * float(cell.ny);
    }
    const float a = mx + mz * 0.8f;
    const bool fuzzy = q.role == Role::WOOL || q.role == Role::PUFF;
    int k;
    if (style == Style::PIXEL) {
      const float curl = fuzzy ? (unit_xy(whole((a * curls)), whole((v * curls))) - 0.5f) * 0.5f : 0;
      const float q = light + curl;  // three tones
      k = q > 0.38f ? 287 : q > -0.28f ? 236 : 169;
    } else if (style == Style::WOOL) {
      k = int(215 + light * 107.5f);
      if (fuzzy)
        k += int(sine(a * w + bent) * curled);
    } else {
      k = light < -0.45f ? 195 : 256;
    }
    if (!near && cell.z < -1.5f)
      k = k * 200 >> 8;  // the legs of the far side
    return lit(c, k);
  };
  // The edge: an outline, or, for the wool, the colour of the nearest cell that fades.
  const int outline = style == Style::WOOL ? 64 : style == Style::WEAVING ? (step == 2 ? 102 : 51) : s < 0.62f ? 32 : 61;
  const Rgb line = style == Style::WEAVING ? kSeam : kOutline;
  const int line_k = style == Style::WEAVING ? 218 : s < 0.62f ? 140 : 230;
  uint8_t *const pixels = sprite.pixels_;
  const auto write = [&](int x, int y, Rgb c, int cover) {  // a cell: a pixel, or a stitch of four
    uint8_t *q = pixels + (y * sprite.wide_ + x) * step * 4;
    for (int j = 0; j < step; j++, q += sprite.wide_ * 4)
      for (int i = 0; i < step; i++)
        q[i * 4] = c.r, q[i * 4 + 1] = c.g, q[i * 4 + 2] = c.b, q[i * 4 + 3] = uint8_t(cover);
  };
  surfaces(0);
  for (int y = 0; y < rows; y++) {
    if (y + 1 < rows)
      surfaces(y + 1);
    const Cell *cell = row_of(y);
    const float v = v_of(y);
    if (style == Style::WOOL) {
      bent = sine(v * w * 1.1f) * 1.6f;
      curled = sine(v * w * 1.05f + 1) * 33;
    }
    for (int x = 0; x < columns; x++, cell++) {
      Rgb c;
      int cover = 255;
      if (cell->shape != kNothing) {
        c = shade(*cell, u_of(x), v);
      } else if (cell->edge >= outline) {
        write(x, y, Rgb(0, 0, 0), 0);
        continue;
      } else if (style == Style::WOOL) {
        const Cell *from = nullptr;
        float u = u_of(x), v_from = v;
        if (x > 0 && cell[-1].shape != kNothing)
          from = cell - 1, u -= du;
        else if (x < columns - 1 && cell[1].shape != kNothing)
          from = cell + 1, u += du;
        else if (y > 0 && row_of(y - 1)[x].shape != kNothing)
          from = row_of(y - 1) + x, v_from -= du;
        else if (y < rows - 1 && row_of(y + 1)[x].shape != kNothing)
          from = row_of(y + 1) + x, v_from += du;
        if (!from) {
          write(x, y, Rgb(0, 0, 0), 0);
          continue;
        }
        c = shade(*from, u, v_from);
        cover = (64 - cell->edge) * 5 / 2;
      } else {
        c = line;
        cover = line_k;
      }
      write(x, y, c, cover);
    }
  }

  // The eyes of a whole llama, a pixel each: the one on our side, or both when its head looks towards us.
  for (int i = 0; i < model.eye_count; i++) {
    const Point &e = model.eyes[i];
    const Point aside{e.x - model.eye_centre.x, 0, e.z - model.eye_centre.z};
    const float towards_us = (i == 0 ? -1.0f : 1.0f) * across(aside);  // the nose is a quarter turn from the side
    if (depth(aside) < 0.6f && towards_us < 1)
      continue;
    const int x = fx::round_js(across(e) * s) - sprite.left_, y = fx::round_js(e.y * s) - sprite.top_;
    if (x < 0 || y < 0 || x >= sprite.wide_ || y >= sprite.high_)
      continue;
    uint8_t *q = pixels + (y * sprite.wide_ + x) * 4;
    Pen::blend(q, Rgb(16, 10, 14), s < 0.5f ? 180 : 256);
    q[3] = 255;
  }
}

}  // namespace llamas
}  // namespace megazillo
