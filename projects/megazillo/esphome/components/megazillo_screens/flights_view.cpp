#include "flights_view.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "../zilloscope/hash.h"
#include "../zilloscope/value_format.h"
#include "../zilloscope_fonts/fonts.h"
#include "../zilloscope_gfx/radar.h"
#include "../zilloscope_gfx/transition.h"
#include "style.h"

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr Rgb kGold = Rgb::hex(0xffcc33);
constexpr Rgb kWhite = Rgb::hex(0xffffff);
constexpr Rgb kRed = Rgb::hex(0xff2a2a);
constexpr Rgb kOrange = Rgb::hex(0xff8c1a);
constexpr Rgb kGrey = Rgb::hex(0x8a8a8a);
constexpr Rgb kClimb = Rgb::hex(0x40d860);
constexpr Rgb kDescend = Rgb::hex(0x40c8ff);
// The radar's colours.
constexpr Rgb kRing = Rgb::hex(0x1c4a26);
constexpr Rgb kRingDim = Rgb::hex(0x0f2a15);
constexpr Rgb kArm = Rgb::hex(0x40ff70);
constexpr Rgb kCross = Rgb::hex(0x10301a);
constexpr Rgb kNorth = Rgb::hex(0x2d763d);
constexpr int kTrailDeg = 60;
constexpr uint8_t kOff = 89;           // the radar's brightness while the integration does not read (0.35)
constexpr uint8_t kAfterglowLow = 102;  // an echo's brightness just before the arm comes again (0.4)
// The departure board's bands: one colour per airline, drawn from its name (no table of airlines in the firmware).
constexpr Rgb kBands[] = {Rgb::hex(0x1d4f9c), Rgb::hex(0x9c1d2a), Rgb::hex(0x1d7a4f), Rgb::hex(0x6a2a9c),
                          Rgb::hex(0xb35c00), Rgb::hex(0x00708a), Rgb::hex(0x7a6a00), Rgb::hex(0x8a1d6a)};

// Small sprites, '#' lit.
constexpr const char *kArrowUp[] = {"..#..", ".###.", "#####"};
constexpr const char *kArrowDown[] = {"#####", ".###.", "..#.."};
constexpr const char *kPauseIcon[] = {"##.##", "##.##", "##.##", "##.##", "##.##"};
constexpr const char *const kCompass[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};

// The colour of an aircraft: by its altitude, an emergency always red.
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

// The callsign, else the registration, else the address.
std::string name_of(const flights::Aircraft &a) {
  if (!a.callsign.empty())
    return a.callsign;
  if (!a.registration.empty())
    return a.registration;
  return upper_text(a.hex);
}

// The operator's short name, else what the category says (a glider, a light aircraft), else nothing.
std::string airline_of(const flights::Aircraft &a) {
  if (!a.operator_name.empty())
    return a.operator_name;
  if (a.category == "B1")
    return "Glider";
  if (a.category == "A1")
    return "Light aircraft";
  return std::string();
}

std::string route_of(const flights::Aircraft &a) {
  return a.from.empty() || a.to.empty() ? std::string() : a.from + " > " + a.to;
}

// "35 000 FT", "GROUND"; empty when unknown.
std::string altitude_text(const flights::Aircraft &a) {
  if (a.ground)
    return "GROUND";
  if (a.altitude_ft == flights::kNoAltitude)
    return std::string();
  const int32_t feet = a.altitude_ft < 0 ? -a.altitude_ft : a.altitude_ft;
  char text[24];
  if (feet >= 1000)
    std::snprintf(text, sizeof(text), "%s%d %03d FT", a.altitude_ft < 0 ? "-" : "", int(feet / 1000),
                  int(feet % 1000));
  else
    std::snprintf(text, sizeof(text), "%d FT", int(a.altitude_ft));
  return text;
}

// "4.2 KM NE" under 10 km, "37 KM SW" from there.
std::string distance_text(const FlightsPlane &plane) {
  char text[24];
  const int32_t d = plane.distance_m;
  const char *towards = kCompass[flights::compass8(plane.position)];
  if (d < 9950) {
    const int tenths = int((d + 50) / 100);
    std::snprintf(text, sizeof(text), "%d.%d KM %s", tenths / 10, tenths % 10, towards);
  } else {
    std::snprintf(text, sizeof(text), "%d KM %s", int((d + 500) / 1000), towards);
  }
  return text;
}

// Under 2 km now, or passing within 2 km in the next 3 minutes: "OVERHEAD NOW", "OVERHEAD IN 40 S" (to 5 s); else
// empty.
std::string overhead_text(const FlightsPlane &plane) {
  if (plane.distance_m < 2000)
    return "OVERHEAD NOW";
  const flights::Approach &a = plane.approach;
  if (!a.known || a.time_ms <= 0 || a.time_ms > 180000 || a.miss_m >= 2000)
    return std::string();
  char text[24];
  std::snprintf(text, sizeof(text), "OVERHEAD IN %d S", int((a.time_ms + 2500) / 5000 * 5));
  return text;
}

// `from` copied at (x, y) of `to` (within it).
void blit(Canvas &to, const Canvas &from, int x, int y) {
  const size_t row = size_t(from.width()) * 3;
  for (int j = 0; j < from.height(); j++)
    std::memcpy(to.data() + (size_t(y + j) * to.width() + size_t(x)) * 3, from.data() + size_t(j) * row, row);
}

// A line of PIXELMIX_8 at (x, y) in a column of `width`: as is when it fits; otherwise held at its start, then
// scrolled to the left in a loop, from `since_ms` ago, drawn on `strip` (on `background`) and copied into its column:
// nothing spills out of it.
void scrolled(Canvas &canvas, std::unique_ptr<Canvas> &strip, int x, int y, int width, const std::string &text,
              Rgb color, Rgb background, uint64_t since_ms) {
  const Font &font = fonts::PIXELMIX_8;
  const int text_w = text_width(font, text.c_str());
  if (text_w <= width) {
    canvas.text(x, y, font, text.c_str(), color);
    return;
  }
  if (!strip || strip->width() != width)
    strip.reset(new Canvas(uint16_t(width), 9));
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
  blit(canvas, *strip, x, y);
}

// The altitude in amber and its trend (an arrow when climbing or descending over 300 ft/min); its width.
int altitude(Canvas &canvas, int x, int y, const flights::Aircraft &a) {
  const std::string text = altitude_text(a);
  if (text.empty())
    return 0;
  const int w = canvas.text(x, y, fonts::PIXELMIX_8, text.c_str(), kAmber);
  if (a.vertical_fpm != flights::kNoVertical && a.vertical_fpm > 300)
    draw_rows(canvas, kArrowUp, x + w + 3, y + 2, kClimb);
  else if (a.vertical_fpm != flights::kNoVertical && a.vertical_fpm < -300)
    draw_rows(canvas, kArrowDown, x + w + 3, y + 2, kDescend);
  return w + 9;
}

void dots(Canvas &canvas, int x, int y, int count, int current) {
  if (count < 2)
    return;
  for (int i = 0; i < count; i++)
    canvas.fill_rect(x + i * 4, y, 2, 2, i == current ? kKhaki : kDimKhaki);
}

// The message of a state without aircraft (nothing when aircraft are shown).
struct Message {
  bool shown{false};
  std::string first, second;
  Rgb color;
};
Message message(const FlightsSky &sky) {
  Message m;
  m.shown = true;
  char text[32];
  switch (sky.state) {
    case FlightsState::WAITING:
      m.first = "LOOKING FOR", m.second = "PLANES...", m.color = kKhaki;
      return m;
    case FlightsState::OFF:
      m.first = "FLIGHTS", m.second = "PAUSED", m.color = kDimKhaki;
      return m;
    case FlightsState::STALE: {
      const int64_t minutes = (sky.age_ms + 30000) / 60000;
      std::snprintf(text, sizeof(text), "SINCE %d MIN", int(minutes < 1 ? 1 : minutes));
      m.first = "NO FRESH DATA", m.second = text, m.color = kOrange;
      return m;
    }
    default:
      break;
  }
  if (!sky.planes.empty()) {
    m.shown = false;
    return m;
  }
  if (sky.state == FlightsState::ERROR) {
    m.first = "CAN'T REACH", m.second = "FLIGHT DATA", m.color = kRed;
  } else if (sky.state == FlightsState::LIMIT) {
    if (sky.resume_minute >= 0)
      std::snprintf(text, sizeof(text), "UNTIL %d:%02d", sky.resume_minute / 60, sky.resume_minute % 60);
    else
      std::snprintf(text, sizeof(text), "FOR A WHILE");
    m.first = "DATA PAUSED", m.second = text, m.color = kOrange;
  } else {
    std::snprintf(text, sizeof(text), "WITHIN %d KM", sky.radius_km);
    m.first = "NO PLANES", m.second = text, m.color = kDimKhaki;
  }
  return m;
}

// The message on two lines centred on cx (a pause sign above it while off); false when aircraft are shown.
bool message_box(Canvas &canvas, const FlightsSky &sky, int cx, int y) {
  const Message m = message(sky);
  if (!m.shown)
    return false;
  if (sky.state == FlightsState::OFF)
    draw_rows(canvas, kPauseIcon, cx - 2, y - 9, m.color);
  canvas.text(cx, y, fonts::PRESS_START_8, m.first.c_str(), m.color, 1, Align::CENTER);
  canvas.text(cx, y + 13, fonts::PIXELMIX_8, m.second.c_str(), scale(m.color, 204), 1, Align::CENTER);
  return true;
}

// The source's trouble while its last aircraft are still shown: a word and its colour, or nullptr.
const char *trouble(const FlightsSky &sky, Rgb &color) {
  if (sky.planes.empty())
    return nullptr;
  if (sky.state == FlightsState::ERROR) {
    color = kRed;
    return "NO LINK";
  }
  if (sky.state == FlightsState::LIMIT) {
    color = kOrange;
    return "PAUSED";
  }
  return nullptr;
}

bool live(const FlightsSky &sky) {
  return sky.state == FlightsState::OK || sky.state == FlightsState::ERROR || sky.state == FlightsState::LIMIT;
}

// The radar: centred on (cx, cy), `radius` pixels for the readings' radius, `rings` circles of it (more around it
// on a wide radar, whose aircraft beyond the circle are drawn where they are; with one, on its edge). `mark`: the
// aircraft ringed (an index in sky.planes, -1: none); `label`: the tracked aircraft's name beside it.
void radar(Canvas &canvas, const FlightsSky &sky, uint64_t now_ms, int cx, int cy, int radius, int rings, int mark,
           bool label) {
  const bool sweeping = sky.state != FlightsState::OFF;
  const uint8_t dim = sweeping ? 255 : kOff;
  const int reach = radius * rings;
  const int arm = radar_arm(now_ms, FlightsView::kTurnMs);
  if (sweeping)
    radar_trail(canvas, cx, cy, reach, arm, kTrailDeg, scale(kArm, 56));
  radar_rings(canvas, cx, cy, reach, rings * 2, scale(kRingDim, dim), scale(kRing, dim));
  for (int i = -reach; i <= reach; i += 2) {
    canvas.set(cx + i, cy, kCross);
    canvas.set(cx, cy + i, kCross);
  }
  canvas.text(cx, cy - radius + 2, fonts::HUD_5, "N", scale(kNorth, dim), 1, Align::CENTER);
  if (sweeping)
    radar_arm_line(canvas, cx, cy, reach, arm, scale(kArm, 191));
  canvas.set(cx, cy, kKhaki);  // the home
  if (!live(sky) || sky.radius_km <= 0)
    return;
  const int64_t radius_m = int64_t(sky.radius_km) * 1000;
  // The tracked aircraft last, on top of the others.
  for (int pass = 0; pass < 2; pass++)
    for (size_t i = 0; i < sky.planes.size(); i++) {
      const FlightsPlane &plane = sky.planes[i];
      if (plane.tracked != (pass == 1))
        continue;
      const flights::Aircraft &a = *plane.aircraft;
      const Rgb color = plane_color(a);
      const RadarPoint at = radar_point(cx, cy, radius, radius_m, plane.position.east_m, plane.position.north_m);
      if (rings == 1) {
        const RadarPoint edge = radar_edge(cx, cy, radius, at);
        if (edge.x != at.x || edge.y != at.y) {  // beyond the circle: a dot on its edge
          const RadarPoint dot = radar_edge(cx, cy, radius + 1, at);
          canvas.set(dot.x, dot.y, scale(color, 153));
          continue;
        }
      }
      const uint8_t glow = radar_afterglow(arm, plane.bearing_deg, kAfterglowLow);
      if (a.track >= 0)
        radar_wake(canvas, at.x, at.y, a.track, 3, 9, scale(color, uint8_t(glow / 2)));
      const Rgb lit = scale(scale(color, glow), sky.state == FlightsState::OK ? 255 : 128);
      radar_plane(canvas, at.x, at.y, flights::heading8(a.track < 0 ? 0 : a.track), lit);
      if (int(i) == mark)
        canvas.circle(at.x, at.y, 6, scale(kGold, 179));
      if (label && plane.tracked)
        canvas.text(at.x + 6, at.y - 8, fonts::HUD_5, name_of(a).c_str(), scale(color, 230));
    }
}

// A card of R1, 122 x 54 from (x, y) of a canvas black there: callsign and type, airline, route (or registration),
// altitude and speed, then the distance, or "OVERHEAD IN 40 S" blinking. Nothing drawn outside of it.
void small_card(Canvas &canvas, std::unique_ptr<Canvas> &strip, int x, int y, const FlightsPlane &plane,
                uint64_t since_ms, uint64_t now_ms) {
  const flights::Aircraft &a = *plane.aircraft;
  const int w = 122;
  const std::string name = name_of(a);
  canvas.text(x, y + 2, fonts::PRESS_START_8, name.c_str(), plane_color(a));
  if (!a.type.empty())
    canvas.text(x + w, y + 2, fonts::PIXELMIX_8, a.type.c_str(), kKhaki, 1, Align::RIGHT);
  const std::string airline = airline_of(a);
  if (!airline.empty())
    scrolled(canvas, strip, x, y + 13, w, airline, kKhaki, Rgb(), since_ms);
  const std::string route = route_of(a);
  if (!route.empty())
    canvas.text(x, y + 23, fonts::PRESS_START_8, route.c_str(), kGold);
  else if (!a.registration.empty() && a.registration != name)
    canvas.text(x, y + 24, fonts::PIXELMIX_8, a.registration.c_str(), kDimKhaki);
  altitude(canvas, x, y + 34, a);
  char speed[16];
  if (a.speed_kt >= 0) {
    std::snprintf(speed, sizeof(speed), "%d KT", a.speed_kt);
    canvas.text(x + w, y + 34, fonts::PIXELMIX_8, speed, kAmber, 1, Align::RIGHT);
  }
  const std::string over = overhead_text(plane);
  if (over.empty())
    canvas.text(x, y + 44, fonts::PIXELMIX_8, distance_text(plane).c_str(), kKhaki);
  else if (now_ms % 1000 < 750)
    canvas.text(x, y + 44, fonts::PIXELMIX_8, over.c_str(), kGold);
}

// A card of the departure board, 192 x 58 from (x, y) of a canvas black there: the airline's band and the type, the
// route in large letters (the callsign without a route), the callsign (or the registration) and the registration or
// "OVERHEAD IN", the altitude, the speed and the distance.
void board_card(Canvas &canvas, std::unique_ptr<Canvas> &strip, int x, int y, const FlightsPlane &plane,
                uint64_t since_ms, uint64_t now_ms) {
  const flights::Aircraft &a = *plane.aircraft;
  const int w = 192;
  const std::string name = name_of(a);
  std::string airline = airline_of(a);
  if (airline.empty())
    airline = name;
  const Rgb band = scale(kBands[mix32(fnv1a(airline)) % (sizeof(kBands) / sizeof(kBands[0]))], 230);
  canvas.fill_rect(x, y, w, 11, band);
  scrolled(canvas, strip, x + 3, y + 2, 150, upper_text(airline), kWhite, band, since_ms);
  if (!a.type.empty())
    canvas.text(x + w - 3, y + 2, fonts::PIXELMIX_8, a.type.c_str(), kWhite, 1, Align::RIGHT);
  const Rgb color = plane_color(a);
  const std::string route = route_of(a);
  canvas.text(x + w / 2, y + 15, fonts::PRESS_START_8, route.empty() ? name.c_str() : route.c_str(),
              route.empty() ? color : kGold, 2, Align::CENTER);
  canvas.text(x + 3, y + 35, fonts::PRESS_START_8, route.empty() ? a.registration.c_str() : name.c_str(), color);
  const std::string over = overhead_text(plane);
  if (!over.empty()) {
    if (now_ms % 1000 < 750)
      canvas.text(x + w - 3, y + 35, fonts::PIXELMIX_8, over.c_str(), kGold, 1, Align::RIGHT);
  } else if (!route.empty() && !a.registration.empty() && a.registration != name) {
    canvas.text(x + w - 3, y + 35, fonts::PIXELMIX_8, a.registration.c_str(), kDimKhaki, 1, Align::RIGHT);
  }
  const int aw = altitude(canvas, x + 3, y + 47, a);
  if (a.speed_kt >= 0) {
    char speed[16];
    std::snprintf(speed, sizeof(speed), "%d KT", a.speed_kt);
    canvas.text(x + 3 + aw + (aw > 0 ? 6 : 0), y + 47, fonts::PIXELMIX_8, speed, kAmber);
  }
  canvas.text(x + w - 3, y + 47, fonts::PIXELMIX_8, distance_text(plane).c_str(), kKhaki, 1, Align::RIGHT);
}

}  // namespace

FlightsView::FlightsView(const Params &params)
    : radar_(param_bool(params, "radar", true)), card_(param_bool(params, "card", true)) {
  if (!radar_ && !card_)
    radar_ = card_ = true;  // refused by the configuration; both, as by default
}

template <typename Draw>
void FlightsView::cards_(Canvas &canvas, const FlightsSky &sky, uint64_t now_ms, int x, int y, int w, int h,
                         Draw draw) {
  if (sky.card < 0)
    return;
  if (sky.previous_card >= 0 && (!to_ || to_->width() != w || to_->height() != h)) {
    from_.reset(new Canvas(uint16_t(w), uint16_t(h)));
    to_.reset(new Canvas(uint16_t(w), uint16_t(h)));
    out_.reset(new Canvas(uint16_t(w), uint16_t(h)));
  }
  // A scrolling text counts from the time its card came on screen; a lone card's, from the epoch (it never leaves).
  const uint64_t shown_ms = sky.cards.size() < 2 ? now_ms : sky.card_shown_ms;
  const FlightsPlane &shown = sky.planes[size_t(sky.cards[size_t(sky.card)])];
  if (sky.previous_card < 0) {  // most steps: on the screen itself
    draw(canvas, x, y, shown, shown_ms);
    return;
  }
  to_->clear();
  draw(*to_, 0, 0, shown, shown_ms);
  from_->clear();
  draw(*from_, 0, 0, sky.planes[size_t(sky.cards[size_t(sky.previous_card)])], shown_ms + sky.dwell_ms);
  compose_transition(*out_, *from_, *to_, sky.transition, sky.card_elapsed_ms, sky.transition_ms, 7);
  blit(canvas, *out_, x, y);
}

void FlightsView::render(Canvas &canvas, const FlightsSky &sky, const ViewContext &ctx) {
  // The controller clears the canvas before every step.
  if (radar_ && card_)
    render_both_(canvas, sky, ctx.now_ms);
  else if (radar_)
    render_radar_(canvas, sky, ctx.now_ms);
  else
    render_board_(canvas, sky, ctx.now_ms);
}

void FlightsView::render_both_(Canvas &canvas, const FlightsSky &sky, uint64_t now_ms) {
  const int mark = sky.cards.size() > 1 && sky.card >= 0 ? sky.cards[size_t(sky.card)] : -1;
  radar(canvas, sky, now_ms, 32, 32, 30, 1, mark, false);
  canvas.fill_rect(64, 0, canvas.width() - 64, canvas.height(), Rgb());  // the radar's box: what spilled out of it
  if (!message_box(canvas, sky, 129, 18)) {
    cards_(canvas, sky, now_ms, 68, 0, 122, 54,
           [&](Canvas &target, int x, int y, const FlightsPlane &plane, uint64_t since_ms) {
             small_card(target, strip_, x, y, plane, since_ms, now_ms);
           });
    dots(canvas, 68, 56, int(sky.cards.size()), sky.card);
    Rgb color;
    if (const char *word = trouble(sky, color))
      canvas.text(190, 54, fonts::HUD_5, word, color, 1, Align::RIGHT);
  }
  draw_color_line(canvas, 66, canvas.height() - 2, canvas.width() - 66, 2, now_ms);
}

void FlightsView::render_radar_(Canvas &canvas, const FlightsSky &sky, uint64_t now_ms) {
  const int w = canvas.width(), h = canvas.height();
  radar(canvas, sky, now_ms, w / 2, h / 2, 30, 3, -1, true);
  char text[48];
  if (sky.radius_km > 0) {
    std::snprintf(text, sizeof(text), "%d KM", sky.radius_km);
    canvas.text(2, 1, fonts::HUD_5, text, kDimKhaki);
  }
  if (live(sky)) {
    std::snprintf(text, sizeof(text), "%d AC", int(sky.planes.size()));
    canvas.text(w - 2, 1, fonts::HUD_5, text, kDimKhaki, 1, Align::RIGHT);
    Rgb color;
    if (const char *word = trouble(sky, color))
      canvas.text(w - 2, h - 8, fonts::HUD_5, word, color, 1, Align::RIGHT);
  }
  const Message m = message(sky);
  if (m.shown) {
    std::snprintf(text, sizeof(text), "%s %s", m.first.c_str(), m.second.c_str());
    const int tw = text_width(fonts::HUD_5, text);
    canvas.fill_rect(w / 2 - tw / 2 - 3, h - 12, tw + 6, 10, Rgb());  // over the rings: on black
    canvas.text(w / 2, h - 10, fonts::HUD_5, text, m.color, 1, Align::CENTER);
  }
}

void FlightsView::render_board_(Canvas &canvas, const FlightsSky &sky, uint64_t now_ms) {
  const int w = canvas.width(), h = canvas.height();
  if (message_box(canvas, sky, w / 2, 22)) {
    draw_color_line(canvas, h - 2, 2, now_ms);
    return;
  }
  cards_(canvas, sky, now_ms, 0, 0, w, 58, [&](Canvas &target, int x, int y, const FlightsPlane &plane,
                                                uint64_t since_ms) {
    board_card(target, strip_, x, y, plane, since_ms, now_ms);
  });
  dots(canvas, 3, 59, int(sky.cards.size()), sky.card);
  Rgb color;
  if (const char *word = trouble(sky, color))
    canvas.text(w - 3, 57, fonts::HUD_5, word, color, 1, Align::RIGHT);
  if (sky.cards.size() < 2)
    draw_color_line(canvas, h - 2, 2, now_ms);
}

void register_flights_view(Registry &registry) {
  registry.views<zilloscope::FlightsView>().add("megazillo_flights", [](const Params &params, Registry &) {
    return std::unique_ptr<zilloscope::FlightsView>(new FlightsView(params));
  });
}

}  // namespace megazillo
