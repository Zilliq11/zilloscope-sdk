#include "tiles_view.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <string>
#include <vector>

#include "../zilloscope_fonts/fonts.h"
#include "style.h"

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr Rgb kGaugeEmpty = Rgb::hex(0x26301a);
constexpr Rgb kGreen = Rgb::hex(0x40d860);
constexpr Rgb kWhite = Rgb::hex(0xffffff);
constexpr int kIconSize = 48, kIconLeft = (64 - kIconSize) / 2, kIconTop = 6;
constexpr Rgb kConfetti[] = {Rgb::hex(0xff4040), Rgb::hex(0xffd000), Rgb::hex(0x40d860),
                             Rgb::hex(0x40a0ff), Rgb::hex(0xff60d0), Rgb::hex(0xffffff)};
constexpr int kConfettiCount = 40;

struct Fit {
  const Font *font;
  int scale;
};

// The largest font and scale a text fits in `width` with.
Fit fit(const std::string &text, int width) {
  static const Fit kCandidates[] = {{&fonts::PRESS_START_8, 3}, {&fonts::PRESS_START_8, 2}, {&fonts::PIXELMIX_8, 2},
                                    {&fonts::PRESS_START_8, 1}, {&fonts::PIXELMIX_8, 1}};
  for (const Fit &candidate : kCandidates)
    if (text_width(*candidate.font, text.c_str(), candidate.scale) <= width)
      return candidate;
  return {&fonts::PIXELMIX_8, 1};
}

std::string upper(std::string text) {
  for (char &c : text)
    c = char(std::toupper(static_cast<unsigned char>(c)));
  return text;
}

// The value, and its unit after a narrow space when `with_unit`; "--" when unavailable.
std::string value_text(const TileRow &row, bool with_unit) {
  if (!row.available)
    return "--";
  return with_unit && !row.unit.empty() ? row.text + kNarrowSpace + row.unit : row.text;
}

// From white back to `color` while the flash lasts.
Rgb flashed(Rgb color, uint64_t age) {
  const uint32_t white = uint32_t(TilesView::kFlashMs - age);
  auto channel = [&](uint8_t c) { return uint8_t(c + (255 - c) * white / TilesView::kFlashMs); };
  return Rgb(channel(color.r), channel(color.g), channel(color.b));
}

// A change the row animates: a value before it, and its age below `ms`.
bool animating(const TileRow &row, const char *on_change, uint32_t ms) {
  return row.available && !row.previous_text.empty() && row.change_age_ms < ms && row.on_change == on_change;
}

// How high the icon is while a row bounces: two hops, 6 then 2 pixels (parabolas), over kBounceMs.
int bounce_height(const TileItem &item) {
  for (const TileRow &row : item.rows) {
    if (!animating(row, "bounce", TilesView::kBounceMs))
      continue;
    const int64_t t = int64_t(row.change_age_ms);
    const int64_t first = 400, second = int64_t(TilesView::kBounceMs) - first;
    if (t < first)
      return int(6 * 4 * t * (first - t) / (first * first));
    return int(2 * 4 * (t - first) * (TilesView::kBounceMs - t) / (second * second));
  }
  return 0;
}

// Confetti burst from (cx, cy) when the row's change went up past its milestone: each piece thrown up and aside,
// then falling, its speed and colour from a hash of the time of the change (the same on the device and the
// mirrors); a piece in four twinkles.
void draw_confetti(Canvas &canvas, int cx, int cy, const TileRow &row, uint64_t now_ms) {
  if (!row.milestone_crossed || !animating(row, "celebrate", TilesView::kCelebrateMs))
    return;
  const int64_t age = int64_t(row.change_age_ms);
  const uint64_t changed = now_ms - row.change_age_ms;
  const uint32_t seed = transition_hash(uint32_t(changed) ^ transition_hash(uint32_t(changed >> 32)));
  for (int i = 0; i < kConfettiCount; i++) {
    const uint32_t h = transition_hash(seed ^ (uint32_t(i) * 0x9E3779B9u));
    const int64_t vx = (int64_t(h & 0xff) - 128) * 80 / 128;  // pixels per second
    const int64_t vy = -15 - int64_t((h >> 8) & 0x1f);
    const int x = cx + int(vx * age / 1000);
    const int y = cy + int(vy * age / 1000 + 25 * age * age / 1000000);  // gravity 50 px/s²: they fall on screen
    if (((age / 66) + i) % 4 == 0)
      continue;
    canvas.fill_rect(x, y, 1 + int((h >> 20) & 1), 1, kConfetti[(h >> 16) % 6]);
  }
}

// The value at (x, y) as Canvas::text would draw it, animated by its change: roll (the characters that differ,
// aligned on the right with the previous text, roll up in their line, easing out; celebrate too) or flash. A count
// is the mode's: its text already counts.
void draw_value(Canvas &canvas, int x, int y, const Font &font, int scale, Align align, const TileRow &row,
                const std::string &text, Rgb color) {
  const bool changing = row.available && !row.previous_text.empty() && row.change_age_ms != TileRow::kNoChange;
  if (changing && row.on_change == "flash" && row.change_age_ms < TilesView::kFlashMs) {
    canvas.text(x, y, font, text.c_str(), flashed(color, row.change_age_ms), scale, align);
    return;
  }
  if (!changing || (row.on_change != "roll" && row.on_change != "celebrate") ||
      row.change_age_ms >= TilesView::kRollMs) {
    canvas.text(x, y, font, text.c_str(), color, scale, align);
    return;
  }
  const std::vector<TextGlyph> now = text_glyphs(font, text.c_str());
  const std::vector<TextGlyph> before = text_glyphs(font, row.previous_text.c_str());
  const int width = text_width(font, text.c_str(), scale);
  int pen = align == Align::CENTER ? x - width / 2 : align == Align::RIGHT ? x - width : x;
  const int line = font.line_height * scale;
  // Ease out: 1 - (1 - p)^2 of the line, p the share of the roll done.
  const int64_t left = int64_t(TilesView::kRollMs - row.change_age_ms), whole = int64_t(TilesView::kRollMs);
  const int shift = line - int((line * left * left + whole * whole / 2) / (whole * whole));
  for (size_t i = 0; i < now.size(); i++) {
    const long j = long(before.size()) - long(now.size() - i);
    if (j >= 0 && before[size_t(j)].code == now[i].code) {
      draw_glyph(canvas, font, now[i].code, pen, y, color, scale, INT_MIN, INT_MAX);
    } else {
      if (j >= 0)
        draw_glyph(canvas, font, before[size_t(j)].code, pen, y - shift, color, scale, y, y + line);
      draw_glyph(canvas, font, now[i].code, pen, y + line - shift, color, scale, y, y + line);
    }
    pen += now[i].advance * scale;
  }
}

void draw_gauge(Canvas &canvas, int x, int y, int w, int h, int permille, Rgb color) {
  canvas.fill_rect(x, y, w, h, kGaugeEmpty);
  if (permille > 0)
    canvas.fill_rect(x, y, (w * permille + 500) / 1000, h, color);
}

void draw_dots(Canvas &canvas, int cx, int y, int count, int current) {
  if (count < 2)
    return;
  const int x0 = cx - (count * 4 - 2) / 2;
  for (int i = 0; i < count; i++)
    canvas.fill_rect(x0 + i * 4, y, 2, 2, i == current ? kKhaki : kDimKhaki);
}

}  // namespace

void TilesView::render(Canvas &canvas, const TileItem &item, const ViewContext &ctx) {
  if (item.icon != nullptr)
    draw_icon(canvas, kIconLeft, kIconTop - bounce_height(item), *item.icon, item.shown_ms);
  draw_dots(canvas, 32, std::min(59, kIconTop + kIconSize + 2), item.count, item.index);
  if (item.rows.size() == 1) {
    // One row: the value as large as it fits, centred on the right; its label (or its unit), the item's label.
    const TileRow &row = item.rows[0];
    const bool unit_below = row.label.empty();
    const std::string text = value_text(row, !unit_below);
    const Fit size = fit(text, 124);
    const Rgb color = !row.available ? kDimKhaki : row.has_color ? row.color : kAmber;
    const int y = size.scale == 3 ? 6 : size.scale == 2 ? 10 : 14;
    draw_value(canvas, 128, y, *size.font, size.scale, Align::CENTER, row, text, color);
    const std::string below = unit_below ? row.unit : row.label;
    canvas.text(128, 36, fonts::PIXELMIX_8, upper(below).c_str(), kKhaki, 1, Align::CENTER);
    canvas.text(128, 48, fonts::PIXELMIX_8, upper(item.label).c_str(), kDimKhaki, 1, Align::CENTER);
    draw_confetti(canvas, 128, y + size.font->line_height * size.scale / 2, row, ctx.now_ms);
  } else {
    // Rows: columns sized on the content, the longest label, then the values (at least "100%"), then the gauge to
    // the edge; the detail under the gauge.
    canvas.text(128, 4, fonts::PIXELMIX_8, upper(item.label).c_str(), kKhaki, 1, Align::CENTER);
    int label_width = 0, value_width = text_width(fonts::PRESS_START_8, "100%");
    for (const TileRow &row : item.rows) {
      label_width = std::max(label_width, text_width(fonts::PIXELMIX_8, row.label.c_str()));
      value_width = std::max(value_width, text_width(fonts::PRESS_START_8, value_text(row, true).c_str()));
    }
    const int value_right = std::min(66 + label_width + 4 + value_width, 190);
    for (size_t i = 0; i < item.rows.size() && i < 2; i++) {
      const TileRow &row = item.rows[i];
      const int y = 16 + int(i) * 20;
      canvas.text(66, y, fonts::PIXELMIX_8, row.label.c_str(), kKhaki);
      const bool gauge = row.style == "gauge";
      const Rgb color = !row.available ? kDimKhaki : row.has_color && !gauge ? row.color : kAmber;
      const std::string text = value_text(row, true);
      draw_value(canvas, value_right, y, fonts::PRESS_START_8, 1, Align::RIGHT, row, text, color);
      if (gauge && value_right + 4 < 190)
        draw_gauge(canvas, value_right + 4, y + 1, 190 - value_right - 4, 6, row.fraction_permille,
                   row.has_color ? row.color : kGreen);
      if (!row.detail.empty())
        canvas.text(190, y + 9, fonts::HUD_5, row.detail.c_str(), kDimKhaki, 1, Align::RIGHT);
      draw_confetti(canvas, value_right - text_width(fonts::PRESS_START_8, text.c_str()) / 2, y + 4, row, ctx.now_ms);
    }
  }
  draw_color_line(canvas, canvas.height() - 2, 2, ctx.now_ms);
}

void register_tiles_view(Registry &registry) {
  registry.views<zilloscope::TilesView>().add("megazillo_tiles", [](const Params &, Registry &) {
    return std::unique_ptr<zilloscope::TilesView>(new TilesView());
  });
}

}  // namespace megazillo
