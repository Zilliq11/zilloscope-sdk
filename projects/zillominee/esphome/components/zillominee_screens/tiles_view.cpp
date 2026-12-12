#include "tiles_view.h"

#include <string>
#include <vector>

#include "../zilloscope/value_format.h"
#include "../zilloscope_fonts/fonts.h"
#include "style.h"

namespace zillominee {

using namespace zilloscope;
using style::kAmber, style::kDimKhaki, style::kKhaki, style::kWhite;

namespace {

constexpr int kWidth = 33;             // the texts' column: the dots take the right edge
constexpr int kCenter = kWidth / 2;    // 16
constexpr int kIconLeft = kCenter - 4, kIconTop = 1;
constexpr int kValueTop = 9;           // HUD_5's line, its ink on rows 10 to 15
constexpr int kGaugeLeft = 3, kGaugeWidth = 27, kGaugeTop = 17;
constexpr Rgb kGaugeEmpty = Rgb::hex(0x26301a), kGreen = Rgb::hex(0x40d860);
const Scroll kScroll{20, 1500, 12};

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

// The value centred on `x` at `y` as Canvas::text draws it, animated by its change: roll (the characters that differ,
// aligned on the right with the previous text, roll up in their line, easing out) or flash. A count is the mode's: its
// text already counts.
void draw_value(Canvas &canvas, int x, int y, const Font &font, const TileRow &row, const std::string &text,
                Rgb color) {
  const bool changing = row.available && !row.previous_text.empty() && row.change_age_ms != TileRow::kNoChange;
  if (changing && row.on_change == "flash" && row.change_age_ms < TilesView::kFlashMs) {
    canvas.text(x, y, font, text.c_str(), flashed(color, row.change_age_ms), 1, Align::CENTER);
    return;
  }
  if (!changing || row.on_change != "roll" || row.change_age_ms >= TilesView::kRollMs) {
    canvas.text(x, y, font, text.c_str(), color, 1, Align::CENTER);
    return;
  }
  const std::vector<TextGlyph> now = text_glyphs(font, text.c_str());
  const std::vector<TextGlyph> before = text_glyphs(font, row.previous_text.c_str());
  int pen = x - text_width(font, text.c_str()) / 2;
  const int line = font.line_height;
  const int64_t left = int64_t(TilesView::kRollMs - row.change_age_ms), whole = int64_t(TilesView::kRollMs);
  const int shift = line - int((line * left * left + whole * whole / 2) / (whole * whole));
  for (size_t i = 0; i < now.size(); i++) {
    const long j = long(before.size()) - long(now.size() - i);
    if (j >= 0 && before[size_t(j)].code == now[i].code) {
      draw_glyph(canvas, font, now[i].code, pen, y, color, 1, y, y + line);
    } else {
      if (j >= 0)
        draw_glyph(canvas, font, before[size_t(j)].code, pen, y - shift, color, 1, y, y + line);
      draw_glyph(canvas, font, now[i].code, pen, y + line - shift, color, 1, y, y + line);
    }
    pen += now[i].advance;
  }
}

// The line under the value: the row's label (its unit when it has none) and its detail; the label cut to four
// letters when both do not fit the width.
std::string below_text(const TileRow &row, bool unit_in_value) {
  std::string name = row.label.empty() && !unit_in_value ? row.unit : row.label;
  if (row.detail.empty())
    return name;
  if (name.empty())
    return row.detail;
  const std::string both = name + " " + row.detail;
  if (text_width(fonts::TINY_5, both.c_str()) <= kWidth || name.size() <= 4)
    return both;
  return name.substr(0, 4) + " " + row.detail;
}

}  // namespace

size_t TilesView::row_shown(uint64_t shown_ms, size_t rows) {
  return rows <= 1 ? 0 : size_t(shown_ms / kRowMs % rows);
}

void TilesView::render(Canvas &canvas, const TileItem &item, const ViewContext & /*ctx*/) {
  if (item.icon != nullptr)
    draw_icon(canvas, kIconLeft, kIconTop, *item.icon, item.shown_ms);
  for (int i = 0; i < item.count && i < 12; i++)
    canvas.set(canvas.width() - 1, 1 + 2 * i, i == item.index ? kKhaki : kDimKhaki);
  if (!item.rows.empty()) {
    const size_t shown = row_shown(item.shown_ms, item.rows.size());
    const TileRow &row = item.rows[shown];
    const uint64_t since = item.rows.size() > 1 ? item.shown_ms % kRowMs : item.shown_ms;
    // The value: its unit with it when the row has a label (the label goes under it), else the unit under it.
    const bool unit_in_value = !row.label.empty();
    const std::string text = value_text(row, unit_in_value);
    const bool gauge = row.style == "gauge";
    const Rgb color = !row.available ? kDimKhaki : row.has_color && !gauge ? row.color : kAmber;
    if (text_width(fonts::HUD_5, text.c_str()) <= kWidth)
      draw_value(canvas, kCenter, kValueTop, fonts::HUD_5, row, text, color);
    else if (text_width(fonts::TINY_5, text.c_str()) <= kWidth)
      draw_value(canvas, kCenter, kValueTop + 2, fonts::TINY_5, row, text, color);
    else
      value_.draw(canvas, 0, kValueTop + 2, kWidth, fonts::TINY_5.line_height, fonts::TINY_5, text, color, Rgb(),
                  since, kScroll);
    if (gauge) {
      canvas.fill_rect(kGaugeLeft, kGaugeTop, kGaugeWidth, 1, kGaugeEmpty);
      if (row.fraction_permille > 0)
        canvas.fill_rect(kGaugeLeft, kGaugeTop, (kGaugeWidth * row.fraction_permille + 500) / 1000, 1,
                         row.has_color ? row.color : kGreen);
    }
    const std::string below = below_text(row, unit_in_value);
    const int y = gauge ? kGaugeTop + 2 : kGaugeTop + 1;
    if (text_width(fonts::TINY_5, below.c_str()) <= kWidth)
      canvas.text(kCenter, y, fonts::TINY_5, below.c_str(), kKhaki, 1, Align::CENTER);
    else
      below_.draw(canvas, 0, y, kWidth, fonts::TINY_5.line_height, fonts::TINY_5, below, kKhaki, Rgb(), since,
                  kScroll);
  }
}

void register_tiles_view(Registry &registry) {
  registry.views<zilloscope::TilesView>().add<TilesView>("zillominee_tiles");
}

}  // namespace zillominee
