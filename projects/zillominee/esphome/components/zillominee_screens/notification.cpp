#include "notification.h"

#include "../zillominee_effects/kit.h"
#include "style.h"
#include "../zilloscope_fonts/fonts.h"

namespace zillominee {

using namespace zilloscope;

namespace {

constexpr Rgb kWhite = Rgb::hex(0xffffff);
constexpr uint32_t kStillMs = 4000;  // a text that fits stays this long (no timeout given)

Rgb type_color(int type) {
  return type == 1 ? Rgb::hex(0xebd320) : type == 2 ? Rgb::hex(0xff7930) : Rgb::hex(0x61d3e3);
}

// 7 x 7 icons: info, warning, alert.
constexpr const char *kIcons[3][7] = {
    {"..###..", ".#...#.", "#..#..#", "#.....#", "#..#..#", ".#.#.#.", "..###.."},
    {"...#...", "..#.#..", "..#.#..", ".#.#.#.", ".#...#.", "#..#..#", "#######"},
    {".#####.", "##...##", "#..#..#", "#..#..#", "#.....#", "##.#.##", ".#####."},
};

// The text in white at row y: still and centred if it fits, else scrolling through once at `speed` px/s from the
// right edge. Returns whether it is still running.
bool body(Canvas &canvas, const Notification &n, uint64_t elapsed, int y, int scale, int speed, bool may_stand) {
  const char *text = n.text.c_str();
  const int width = text_width(fonts::HUD_5, text, scale);
  if (may_stand && width <= canvas.width() - 2) {
    canvas.text(canvas.width() / 2, y, fonts::HUD_5, text, kWhite, scale, Align::CENTER);
    return elapsed < (n.timeout_ms ? n.timeout_ms : kStillMs);
  }
  const int travel = canvas.width() + width;
  const int position = int(uint64_t(elapsed) * uint32_t(speed) / 1000);
  canvas.text(canvas.width() - position % travel, y, fonts::HUD_5, text, kWhite, scale);
  return n.timeout_ms ? elapsed < n.timeout_ms : position < travel;
}

}  // namespace

NotificationScreen::NotificationScreen(const Params &params)
    : style_(param_text(params, "style", "banner") == "icon"  ? Style::ICON
             : param_text(params, "style", "banner") == "big" ? Style::BIG
                                                               : Style::BANNER),
      scroller_(param_bool(params, "scroller", true)) {}

bool NotificationScreen::render(Canvas &canvas, const Notification &n, const ScreenContext &ctx) {
  canvas.clear();
  const uint64_t e = ctx.elapsed_ms;
  const int w = canvas.width(), h = canvas.height();
  const bool labelled = n.type != 4;
  const Rgb color = type_color(n.type);
  bool running = true;
  switch (style_) {
    case Style::BANNER:
      if (labelled) {
        if (n.type == 2) {  // hazard stripes, moving
          const int shift = int(e / 60);
          for (int y = 0; y < 8; y++)
            for (int x = 0; x < w; x++)
              if ((x + y + shift) / 4 % 2 == 0)
                canvas.set(x, y, color);
        } else {
          canvas.fill_rect(0, 0, w, 8, scale(color, 178));
        }
        const char *label = n.type == 1 ? "!" : n.type == 2 ? "!!" : "i";
        const int chip = text_width(fonts::HUD_5, label) + 6, cx = (w - chip) / 2;
        canvas.fill_rect(cx, 0, chip, 8, Rgb());
        canvas.rect(cx, 0, chip, 8, color);
        canvas.text(w / 2, 0, fonts::HUD_5, label, color, 1, Align::CENTER);
      }
      running = body(canvas, n, e, labelled ? 11 : 8, 1, 20, true);
      break;
    case Style::ICON:
      if (labelled && !(n.type == 2 && (e / 300) % 2 == 1)) {
        draw_rows(canvas, kIcons[n.type == 1 ? 1 : n.type == 2 ? 2 : 0], 14, 1, color);
      }
      running = body(canvas, n, e, labelled ? 11 : 8, 1, 20, true);
      break;
    case Style::BIG: {
      const int bottom = scroller_ ? h - 2 : h - 1;  // the frame stops above the colour line
      if (labelled && !(n.type == 2 && (e / 250) % 2 == 1)) {
        const float breath = 0.6f + 0.4f * kit::wave(float(e % 1885) * 256 / 1885);  // a breath every 1.9 s
        const Rgb frame = scale(color, uint8_t(fx::round_js(255 * breath)));
        canvas.rect(0, 0, w, bottom + 1, frame);
      }
      running = body(canvas, n, e, 5, 2, 30, false);
      break;
    }
  }
  if (scroller_)  // the legacy colour line, 1 px per 40 ms
    style::color_line(canvas, h - 1, e, 40);
  return running;
}

}  // namespace zillominee
