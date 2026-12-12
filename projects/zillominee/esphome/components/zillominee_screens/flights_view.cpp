#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "flights_view.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "../zilloscope/hash.h"
#include "../zilloscope/value_format.h"
#include "../zilloscope_fonts/fonts.h"
#include "../zilloscope_gfx/angle.h"
#include "../zilloscope_gfx/radar.h"
#include "../zilloscope_gfx/transition.h"

namespace zillominee {

using namespace zilloscope;

namespace {

constexpr int kW = 35, kH = 25;
constexpr Rgb kAmber = Rgb::hex(0xffb000);
constexpr Rgb kGold = Rgb::hex(0xffcc33);
constexpr Rgb kKhaki = Rgb::hex(0x9fbf6f);
constexpr Rgb kDimKhaki = Rgb::hex(0x4a5a32);
constexpr Rgb kWhite = Rgb::hex(0xffffff);
constexpr Rgb kRed = Rgb::hex(0xff2a2a);
constexpr Rgb kOrange = Rgb::hex(0xff8c1a);
constexpr Rgb kGrey = Rgb::hex(0x8a8a8a);
// The scope's.
constexpr Rgb kArm = Rgb::hex(0x40ff70);
constexpr Rgb kRing = Rgb::hex(0x1f5a2c);
constexpr Rgb kRingDim = Rgb::hex(0x0f2a15);
// The flyover's: the night sky, the ground, the aircraft's parts.
constexpr Rgb kSkyTop = Rgb::hex(0x020414);
constexpr Rgb kSkyLow = Rgb::hex(0x0a1430);
constexpr Rgb kStar = Rgb::hex(0x9fb0ff);
constexpr Rgb kGround = Rgb::hex(0x203818);
constexpr Rgb kSkin = Rgb::hex(0xdfe6ee);
constexpr Rgb kBelly = Rgb::hex(0xa9b3bf);
constexpr Rgb kWing = Rgb::hex(0x8f99a8);
constexpr Rgb kEngine = Rgb::hex(0x5c6472);
constexpr Rgb kGlass = Rgb::hex(0x203048);
// The departure board's bands: one colour per airline, drawn from its name (as Megazillo's).
constexpr Rgb kBands[] = {Rgb::hex(0x1d4f9c), Rgb::hex(0x9c1d2a), Rgb::hex(0x1d7a4f), Rgb::hex(0x6a2a9c),
                          Rgb::hex(0xb35c00), Rgb::hex(0x00708a), Rgb::hex(0x7a6a00), Rgb::hex(0x8a1d6a)};

constexpr int kCx2 = kW, kCy2 = kH;  // the scope's centre (17.5, 12.5), in half pixels
constexpr int kRadius = 12;          // its ring, pixels
constexpr int kGroundRow = 17;       // the flyover's ground

// Small sprites, '#' lit.
constexpr const char *kPause[] = {"##.##", "##.##", "##.##", "##.##", "##.##"};
constexpr const char *kCross[] = {"#...#", ".#.#.", "..#..", ".#.#.", "#...#"};
constexpr const char *kBang[] = {"..#..", "..#..", "..#..", ".....", "..#.."};
constexpr const char *kZero[] = {"###", "#.#", "#.#", "#.#", "###"};
constexpr const char *kTo[] = {"#..", "##.", "###", "##.", "#.."};

// a / b rounded down, b > 0.
int64_t floor_div(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

Rgb plane_color(const flights::Aircraft &a) {
  if (a.emergency)
    return kRed;
  if (a.ground)
    return kGrey;
  if (a.altitude_ft == flights::kNoAltitude)
    return kKhaki;
  if (a.altitude_ft < 3000)
    return Rgb::hex(0x40e060);
  if (a.altitude_ft < 10000)
    return Rgb::hex(0xc8e040);
  if (a.altitude_ft < 25000)
    return Rgb::hex(0xffb020);
  return Rgb::hex(0xff5040);
}

std::string name_of(const flights::Aircraft &a) {
  if (!a.callsign.empty())
    return a.callsign;
  if (!a.registration.empty())
    return a.registration;
  return upper_text(a.hex);
}

Rgb band_of(const std::string &airline) {
  return kBands[mix32(fnv1a(airline)) % (sizeof(kBands) / sizeof(kBands[0]))];
}

bool light_aircraft(const flights::Aircraft &a) { return a.category == "A1" || a.category == "B1"; }

// A line of `font` at (x, y) in a column of `width`: as is when it fits; otherwise held at its start, then scrolled
// to the left in a loop from `since_ms` ago, on `strip` (35 x 8, on `background`) copied into its column.
void scrolled(Canvas &canvas, std::unique_ptr<Canvas> &strip, int x, int y, int width, const Font &font,
              const std::string &text, Rgb color, Rgb background, uint64_t since_ms) {
  const int text_w = text_width(font, text.c_str());
  if (text_w <= width) {
    canvas.text(x, y, font, text.c_str(), color);
    return;
  }
  if (!strip)
    strip.reset(new Canvas(kW, 8));
  strip->clear(background);
  const int travel = text_w + FlightsView::kScrollGap;
  const uint64_t cycle = FlightsView::kScrollHoldMs + uint64_t(travel) * 1000 / FlightsView::kScrollPixelsPerSecond;
  const uint64_t t = since_ms % cycle;
  const int shift = t < FlightsView::kScrollHoldMs
                        ? 0
                        : int((t - FlightsView::kScrollHoldMs) * FlightsView::kScrollPixelsPerSecond / 1000);
  strip->text(-shift, 0, font, text.c_str(), color);
  if (travel - shift < width)
    strip->text(travel - shift, 0, font, text.c_str(), color);
  for (int j = 0; j < strip->height(); j++)
    for (int i = 0; i < width; i++)
      canvas.set(x + i, y + j, strip->get(i, j));
}

// Whether the state is told by an icon: no aircraft to show.
bool has_icon(const FlightsSky &sky) {
  return sky.state == FlightsState::WAITING || sky.state == FlightsState::OFF || sky.state == FlightsState::STALE ||
         sky.planes.empty();
}

// A state without aircraft as an icon, 5 x 5 at (x, y); false when aircraft are shown.
bool state_icon(Canvas &canvas, const FlightsSky &sky, int x, int y, uint64_t now_ms) {
  if (!has_icon(sky))
    return false;
  switch (sky.state) {
    case FlightsState::WAITING: {
      const int lit = int(now_ms / 300 % 3);
      for (int i = 0; i < 3; i++)
        canvas.set(x + i * 2, y + 4, i == lit ? kKhaki : kDimKhaki);
      return true;
    }
    case FlightsState::OFF:
      draw_rows(canvas, kPause, x, y, kDimKhaki);
      return true;
    case FlightsState::STALE:
      draw_rows(canvas, kBang, x, y, kOrange);
      return true;
    default:
      break;
  }
  if (sky.state == FlightsState::ERROR)
    draw_rows(canvas, kCross, x, y, kRed);
  else if (sky.state == FlightsState::LIMIT)
    draw_rows(canvas, kPause, x, y, kOrange);
  else
    draw_rows(canvas, kZero, x + 1, y, kDimKhaki);
  return true;
}

bool live(const FlightsSky &sky) {
  return sky.state == FlightsState::OK || sky.state == FlightsState::ERROR || sky.state == FlightsState::LIMIT;
}

// The tracked aircraft (an index in sky.planes), else the closest, else -1.
int tracked_of(const FlightsSky &sky) { return sky.tracked >= 0 ? sky.tracked : (sky.planes.empty() ? -1 : 0); }

// A card of the small departure board, 35 x 25 from (x, y) of a canvas black there: the airline's band with the
// origin (or the airline scrolling), the destination in large letters, the callsign below; without a destination,
// the callsign in large letters and the altitude.
void board(Canvas &canvas, std::unique_ptr<Canvas> &strip, int x, int y, const FlightsPlane &plane,
           uint64_t since_ms) {
  const flights::Aircraft &a = *plane.aircraft;
  const std::string name = name_of(a);
  std::string airline = a.operator_name;
  if (airline.empty())
    airline = a.category == "B1" ? "Glider" : (a.category == "A1" ? "Light" : name);
  const Rgb band = scale(band_of(airline), 230);
  canvas.fill_rect(x, y, kW, 8, band);
  if (!a.from.empty()) {
    canvas.text(x + 1, y, fonts::HUD_5, a.from.c_str(), kWhite);
    draw_rows(canvas, kTo, x + 31, y + 1, kWhite);
  } else {
    scrolled(canvas, strip, x + 1, y, kW - 2, fonts::HUD_5, upper_text(airline), kWhite, band, since_ms);
  }
  const Rgb color = plane_color(a);
  if (!a.to.empty()) {
    canvas.text(x + 17, y + 9, fonts::PRESS_START_8, a.to.c_str(), kGold, 1, Align::CENTER);
    scrolled(canvas, strip, x, y + 17, kW, fonts::HUD_5, name, color, Rgb(), since_ms);
  } else {
    scrolled(canvas, strip, x, y + 9, kW, fonts::PRESS_START_8, name, color, Rgb(), since_ms);
    char altitude[16] = "";
    if (a.ground)
      std::snprintf(altitude, sizeof(altitude), "GND");
    else if (a.altitude_ft != flights::kNoAltitude)
      std::snprintf(altitude, sizeof(altitude), "%d", int(a.altitude_ft));
    canvas.text(x + 1, y + 17, fonts::HUD_5, altitude, color);
  }
}

// ---- the flyover: shapes in sixteenths of a pixel, the nose towards +x, y down, drawn with 4 x 4 samples per pixel

struct Point {
  int16_t x, y;
};
struct Shape {
  uint8_t first, count;
  Rgb color;  // black: the airline's colour
};

// An airliner from the side, about 31 x 11 pixels (the mock-up's, in sixteenths).
constexpr Point kAirlinerPoints[] = {
    {240, 5},     {216, -22},   {160, -32},   {-144, -32},  {-232, -19},  {-240, 0},    {-192, 16},  {-144, 30},
    {160, 30},    {216, 22},    {216, 22},    {160, 30},    {-144, 30},   {-192, 16},   {-176, 10},  {160, 10},
    {230, 11},    {-144, -32},  {-216, -120}, {-256, -120}, {-232, -19},  {-192, -3},   {-264, 6},   {-264, 16},
    {-192, 10},   {48, 19},     {-80, 42},    {-104, 42},   {0, 19},      {56, 32},     {56, 61},    {-24, 61},
    {-24, 32},    {230, -14},   {208, -24},   {192, -11},   {221, -5},    {-128, -14},  {-114, -14}, {-114, -2},
    {-128, -2},   {-96, -14},   {-82, -14},   {-82, -2},    {-96, -2},    {-64, -14},   {-50, -14},  {-50, -2},
    {-64, -2},    {-32, -14},   {-18, -14},   {-18, -2},    {-32, -2},    {0, -14},     {14, -14},   {14, -2},
    {0, -2},      {32, -14},    {46, -14},    {46, -2},     {32, -2},     {64, -14},    {78, -14},   {78, -2},
    {64, -2},     {96, -14},    {110, -14},   {110, -2},    {96, -2},     {128, -14},   {142, -14},  {142, -2},
    {128, -2}};
constexpr Shape kAirliner[] = {{0, 10, kSkin},   {10, 7, kBelly},  {17, 4, Rgb()},   {21, 4, kWing},
                               {25, 4, kWing},   {29, 4, kEngine}, {33, 4, kGlass},  {37, 4, kGlass},
                               {41, 4, kGlass},  {45, 4, kGlass},  {49, 4, kGlass},  {53, 4, kGlass},
                               {57, 4, kGlass},  {61, 4, kGlass},  {65, 4, kGlass},  {69, 4, kGlass}};
// A light aircraft with a high wing, a cabin and a propeller, about 23 x 7 pixels (the mock-up's x 1.1).
constexpr Point kLightPoints[] = {{158, 0},   {123, -28},  {-35, -32},  {-158, -11}, {-158, 11},  {-35, 25},
                                  {123, 25},  {-106, -14}, {-167, -88}, {-194, -88}, {-167, -7},  {70, -35},
                                  {70, -49},  {-53, -49},  {-53, -35},  {62, -28},   {18, -28},   {18, -4},
                                  {79, -4},   {169, -53},  {183, -53},  {183, 53},   {169, 53}};
constexpr Shape kLight[] = {{0, 7, kSkin}, {7, 4, Rgb()}, {11, 4, kWing}, {15, 4, kGlass}, {19, 4, kEngine}};

// The polygon's spans on the row `ly` (sixteenths), sorted, into `spans`; their number. The local x inside are those
// with spans[i] < x <= spans[i + 1], i even: even-odd, a point inside when an odd number of edges cross its row
// beyond it (each edge's crossing the last x before it, so that the test stays in integers).
int row_spans(const Point *points, int count, int ly, int *spans) {
  int n = 0;
  for (int i = 0, j = count - 1; i < count; j = i++) {
    const int xi = points[i].x, yi = points[i].y, xj = points[j].x, yj = points[j].y;
    if ((yi > ly) == (yj > ly))
      continue;
    int num = (xj - xi) * (ly - yi), den = yj - yi;
    if (den < 0)
      num = -num, den = -den;
    // x < xi + num / den  <=>  x <= xi + ceil(num / den) - 1
    const int t = xi - int(floor_div(-num, den)) - 1;
    int k = n++;
    for (; k > 0 && spans[k - 1] > t; k--)
      spans[k] = spans[k - 1];
    spans[k] = t;
  }
  return n;
}

struct Box {
  int x0, y0, x1, y1;  // sixteenths, inclusive
};

// The aircraft at (cx, cy) (sixteenths), nose to the right (or the left), each pixel of rows 0 to `rows` - 1 the
// average of its 4 x 4 samples over what was there; a sample takes the colour of the last shape that holds it. Each
// row of samples is filled by spans, shape after shape (the ESP32 could not afford a test per sample and shape).
void draw_shapes(Canvas &canvas, const Point *points, const Shape *shapes, int count, Rgb band, int cx, int cy,
                 bool right, int rows) {
  Box boxes[16];
  Box all{INT16_MAX, INT16_MAX, INT16_MIN, INT16_MIN};
  for (int k = 0; k < count; k++) {
    Box b{INT16_MAX, INT16_MAX, INT16_MIN, INT16_MIN};
    for (int i = 0; i < shapes[k].count; i++) {
      const Point &p = points[shapes[k].first + i];
      b.x0 = p.x < b.x0 ? p.x : b.x0, b.x1 = p.x > b.x1 ? p.x : b.x1;
      b.y0 = p.y < b.y0 ? p.y : b.y0, b.y1 = p.y > b.y1 ? p.y : b.y1;
    }
    boxes[k] = b;
    all.x0 = b.x0 < all.x0 ? b.x0 : all.x0, all.x1 = b.x1 > all.x1 ? b.x1 : all.x1;
    all.y0 = b.y0 < all.y0 ? b.y0 : all.y0, all.y1 = b.y1 > all.y1 ? b.y1 : all.y1;
  }
  // The pixels the shapes may reach.
  const int sx0 = right ? cx + all.x0 : cx - all.x1, sx1 = right ? cx + all.x1 : cx - all.x0;
  int px0 = int(floor_div(sx0, 16)), px1 = int(floor_div(sx1, 16)), py0 = int(floor_div(cy + all.y0, 16)),
      py1 = int(floor_div(cy + all.y1, 16));
  px0 = px0 < 0 ? 0 : px0, px1 = px1 >= kW ? kW - 1 : px1;
  py0 = py0 < 0 ? 0 : py0, py1 = py1 >= rows ? rows - 1 : py1;
  if (px0 > px1 || py0 > py1)
    return;
  const int columns = (px1 - px0 + 1) * 4;  // the samples of a row: x = (px0 * 4 + c) * 4 + 2
  int8_t shape_at[kW * 4];
  int r[kW], g[kW], b[kW], hit[kW];
  int spans[16];
  for (int y = py0; y <= py1; y++) {
    for (int x = px0; x <= px1; x++)
      r[x] = g[x] = b[x] = hit[x] = 0;
    for (int sy = 0; sy < 4; sy++) {
      const int ly = y * 16 + sy * 4 + 2 - cy;
      std::memset(shape_at, -1, size_t(columns));
      for (int k = 0; k < count; k++) {
        if (ly < boxes[k].y0 || ly > boxes[k].y1)
          continue;
        const int n = row_spans(points + shapes[k].first, shapes[k].count, ly, spans);
        for (int i = 0; i + 1 < n; i += 2) {
          // The screen's x of the span (inclusive): a < x - cx <= b to the right, a < cx - x <= b to the left.
          const int lo = right ? cx + spans[i] + 1 : cx - spans[i + 1];
          const int hi = right ? cx + spans[i + 1] : cx - spans[i] - 1;
          int c0 = int(-floor_div(-(lo - 2), 4)) - px0 * 4, c1 = int(floor_div(hi - 2, 4)) - px0 * 4;
          c0 = c0 < 0 ? 0 : c0, c1 = c1 >= columns ? columns - 1 : c1;
          for (int c = c0; c <= c1; c++)
            shape_at[c] = int8_t(k);
        }
      }
      for (int c = 0; c < columns; c++) {
        if (shape_at[c] < 0)
          continue;
        const Rgb color = shapes[shape_at[c]].color == Rgb() ? band : shapes[shape_at[c]].color;
        const int x = px0 + c / 4;
        r[x] += color.r, g[x] += color.g, b[x] += color.b, hit[x]++;
      }
    }
    for (int x = px0; x <= px1; x++) {
      if (hit[x] == 0)
        continue;
      const Rgb under = canvas.get(x, y);
      canvas.set(x, y, Rgb(uint8_t((under.r * (16 - hit[x]) + r[x]) / 16), uint8_t((under.g * (16 - hit[x]) + g[x]) / 16),
                           uint8_t((under.b * (16 - hit[x]) + b[x]) / 16)));
    }
  }
}

// The night sky above the ground: a dark gradient and five faint stars (placed by a hash, the same at every step).
void night_sky(Canvas &canvas, int rows) {
  for (int y = 0; y < rows; y++)
    canvas.fill_rect(0, y, kW, 1, mix(kSkyTop, kSkyLow, uint8_t(y * 255 / rows)));
  for (uint32_t k = 0; k < 5; k++) {
    const uint32_t h = mix32(k * 7919 + 13);
    canvas.set(int(h % kW), int((h >> 8) % uint32_t(rows - 3)), scale(kStar, uint8_t(31 + 15 * ((h >> 16) % 3))));
  }
}

// The aircraft flying over the home: the tracked one first, then the closest to that point along its path; -1: none.
int flyover_of(const FlightsSky &sky) {
  if (sky.state != FlightsState::OK && sky.state != FlightsState::ERROR)
    return -1;
  int best = -1;
  for (int i = 0; i < int(sky.planes.size()); i++) {
    const flights::Approach &p = sky.planes[size_t(i)].approach;
    if (!p.known || p.miss_m >= FlightsView::kOverheadM || p.along_m <= -FlightsView::kFlyoverM ||
        p.along_m >= FlightsView::kFlyoverM)
      continue;
    if (best < 0) {
      best = i;
      continue;
    }
    const bool tracked = sky.planes[size_t(i)].tracked, best_tracked = sky.planes[size_t(best)].tracked;
    const int32_t along = p.along_m < 0 ? -p.along_m : p.along_m;
    const int32_t best_along = sky.planes[size_t(best)].approach.along_m < 0 ? -sky.planes[size_t(best)].approach.along_m
                                                                            : sky.planes[size_t(best)].approach.along_m;
    if (tracked > best_tracked || (tracked == best_tracked && along < best_along))
      best = i;
  }
  return best;
}

}  // namespace

FlightsView::FlightsView(const Params &params)
    : radar_(param_bool(params, "radar", false) && !param_bool(params, "card", false)) {
  for (int y = 0; y < kH; y++)
    for (int x = 0; x < kW; x++) {
      const int dx = 2 * x + 1 - kCx2, dy = 2 * y + 1 - kCy2;
      bearing_[y][x] = int16_t(bearing_deg(dx, -dy));
      distance2_[y][x] = int16_t(dx * dx + dy * dy);
    }
}

void FlightsView::render(Canvas &canvas, const FlightsSky &sky, const ViewContext &ctx) {
  // The controller clears the canvas before every step.
  if (!radar_) {
    render_card_(canvas, sky, ctx.now_ms);
    return;
  }
  const int flyover = flyover_of(sky);
  if (flyover >= 0)
    render_flyover_(canvas, sky, sky.planes[size_t(flyover)], ctx.now_ms);
  else
    render_radar_(canvas, sky, ctx.now_ms);
}

void FlightsView::render_card_(Canvas &canvas, const FlightsSky &sky, uint64_t now_ms) {
  if (sky.card < 0) {
    state_icon(canvas, sky, 15, 10, now_ms);
    return;
  }
  // A scrolling text counts from the time its card came on screen; a lone card's, from the epoch (it never leaves).
  const uint64_t shown_ms = sky.cards.size() < 2 ? now_ms : sky.card_shown_ms;
  const FlightsPlane &shown = sky.planes[size_t(sky.cards[size_t(sky.card)])];
  if (sky.previous_card < 0) {
    board(canvas, strip_, 0, 0, shown, shown_ms);
    return;
  }
  if (!to_) {
    from_.reset(new Canvas(kW, kH));
    to_.reset(new Canvas(kW, kH));
  }
  to_->clear();
  board(*to_, strip_, 0, 0, shown, shown_ms);
  from_->clear();
  board(*from_, strip_, 0, 0, sky.planes[size_t(sky.cards[size_t(sky.previous_card)])], shown_ms + sky.dwell_ms);
  compose_transition(canvas, *from_, *to_, sky.transition, sky.card_elapsed_ms, sky.transition_ms, 7);
}

void FlightsView::render_radar_(Canvas &canvas, const FlightsSky &sky, uint64_t now_ms) {
  const bool on = sky.state != FlightsState::OFF;
  const int arm16 = radar_arm(now_ms, kTurnMs);
  // The sweep's wide trail (90 degrees, fading as a square) within the ring, then the ring.
  constexpr int kInside = (2 * kRadius) * (2 * kRadius);  // 576: r <= 12
  for (int y = 0; y < kH; y++)
    for (int x = 0; x < kW; x++) {
      const int d2 = distance2_[y][x];
      if (on && d2 <= kInside) {
        const int behind16 = ((arm16 - bearing_[y][x] * 16) % 5760 + 5760) % 5760;
        if (behind16 < 90 * 16) {
          const int left = 90 * 16 - behind16;
          canvas.set(x, y, scale(kArm, uint8_t(71 * left * left / (1440 * 1440))));
        }
      }
      if (d2 >= 525 && d2 <= 630)  // |r - 12| < 0.55
        canvas.set(x, y, on ? kRing : kRingDim);
    }
  if (on)
    for (int k = 2; k < 2 * kRadius; k++) {  // r = 1 to 11.5
      const int px = int(floor_div(int64_t(kCx2) * 16384 + int64_t(k) * sin_q14_fine(arm16), 2 * 16384));
      const int py = int(floor_div(int64_t(kCy2) * 16384 - int64_t(k) * cos_q14_fine(arm16), 2 * 16384));
      canvas.set(px, py, scale(kArm, 204));
    }
  canvas.set(kCx2 / 2, kCy2 / 2, kAmber);  // the home
  if (live(sky) && sky.radius_km > 0) {
    // The echoes, frozen where the arm saw them; the tracked aircraft last.
    const int64_t radius_m = int64_t(sky.radius_km) * 1000;
    const int tracked = tracked_of(sky);
    for (int pass = 0; pass < 2; pass++)
      for (int i = 0; i < int(sky.planes.size()); i++) {
        if ((i == tracked) != (pass == 1))
          continue;
        const FlightsPlane &plane = sky.planes[size_t(i)];
        const uint32_t since = radar_since_pass(now_ms, kTurnMs, plane.bearing_deg);
        flights::Position at = flights::position_at(*plane.aircraft, sky.reading_ms, sky.epoch_ms - int64_t(since));
        const int64_t d = flights::distance_m(at);
        if (d > radius_m) {  // beyond the ring: on it
          at.east_m = int32_t(int64_t(at.east_m) * radius_m / d);
          at.north_m = int32_t(int64_t(at.north_m) * radius_m / d);
        }
        const int x = int(floor_div(kCx2 * radius_m + 2 * kRadius * int64_t(at.east_m), 2 * radius_m));
        const int y = int(floor_div(kCy2 * radius_m - 2 * kRadius * int64_t(at.north_m), 2 * radius_m));
        Rgb base = scale(plane_color(*plane.aircraft), uint8_t(255 - 179 * since / kTurnMs));
        if (sky.state != FlightsState::OK)
          base = scale(base, 128);
        const bool fresh = since * 360 < 20 * kTurnMs;  // the arm passed it less than 20 degrees ago
        canvas.set(x, y, fresh ? mix(base, kWhite, 128) : base);
        const Rgb arms = scale(base, 140);
        canvas.set(x - 1, y, arms);
        canvas.set(x + 1, y, arms);
        canvas.set(x, y - 1, arms);
        canvas.set(x, y + 1, arms);
        if (i == tracked) {
          const Rgb corner = now_ms % 800 < 400 ? kGold : scale(kGold, 77);
          canvas.set(x - 1, y - 1, corner);
          canvas.set(x + 1, y - 1, corner);
          canvas.set(x - 1, y + 1, corner);
          canvas.set(x + 1, y + 1, corner);
        }
      }
  }
  if (has_icon(sky)) {  // the state, in the corner
    canvas.fill_rect(kW - 7, kH - 7, 7, 7, Rgb());
    state_icon(canvas, sky, kW - 6, kH - 6, now_ms);
  }
}

void FlightsView::render_flyover_(Canvas &canvas, const FlightsSky &sky, const FlightsPlane &plane,
                                  uint64_t now_ms) {
  const flights::Aircraft &a = *plane.aircraft;
  night_sky(canvas, kGroundRow);
  canvas.fill_rect(0, kGroundRow, kW, 1, kGround);
  canvas.set(17, kGroundRow - 1, kAmber);  // the home
  const bool right = sin_q14(a.track) >= 0, light = light_aircraft(a);
  const int dir = right ? 1 : -1;
  // Its place along its path, the closest point over the home in the middle; the screen is 2 x kFlyoverM.
  const int half = light ? 194 : 264;  // sixteenths
  const int cx = 280 + int(div_round(int64_t(dir) * plane.approach.along_m * (280 + half), kFlyoverM));
  const int cy = light ? 160 : 128;
  auto at = [&](int lx, int ly, int &x, int &y) {
    x = int(floor_div(cx + dir * lx, 16));
    y = int(floor_div(cy + ly, 16));
  };
  int x, y;
  if (!light && !a.ground && a.altitude_ft != flights::kNoAltitude && a.altitude_ft > 20000)
    for (int i = 0; i < 16; i++) {  // a contrail
      at((-17 - i) * 16, 0, x, y);
      canvas.set(x, y, scale(kWhite, uint8_t(89 * (16 - i) / 16)));
    }
  std::string airline = a.operator_name.empty() ? name_of(a) : a.operator_name;
  const Rgb band = band_of(airline);
  if (light)
    draw_shapes(canvas, kLightPoints, kLight, int(sizeof(kLight) / sizeof(kLight[0])), band, cx, cy, right,
                kGroundRow);
  else
    draw_shapes(canvas, kAirlinerPoints, kAirliner, int(sizeof(kAirliner) / sizeof(kAirliner[0])), band, cx, cy,
                right, kGroundRow);
  // The beacon on top, the strobe on the fin.
  if (now_ms % 1300 < 250) {
    at(0, light ? -39 : -35, x, y);
    canvas.set(x, y, kRed);
  }
  if (now_ms % 1200 < 100) {
    at(light ? -158 : -240, light ? -79 : -112, x, y);
    canvas.set(x, y, kWhite);
  }
  // Its callsign, route and level below.
  std::string line = name_of(a);
  if (!a.from.empty() && !a.to.empty())
    line += "  " + a.from + " > " + a.to;
  char level[16] = "";
  if (!a.ground && a.altitude_ft != flights::kNoAltitude) {
    if (a.altitude_ft >= 10000)
      std::snprintf(level, sizeof(level), "FL%d", int((a.altitude_ft + 50) / 100));
    else
      std::snprintf(level, sizeof(level), "%d FT", int(a.altitude_ft));
    line += std::string("  ") + level;
  }
  scrolled(canvas, strip_, 0, 18, kW, fonts::HUD_5, line, kGold, Rgb(), now_ms);
}

void register_flights_view(Registry &registry) {
  registry.views<zilloscope::FlightsView>().add("zillominee_flights", [](const Params &params, Registry &) {
    return std::unique_ptr<zilloscope::FlightsView>(new FlightsView(params));
  });
}

}  // namespace zillominee
