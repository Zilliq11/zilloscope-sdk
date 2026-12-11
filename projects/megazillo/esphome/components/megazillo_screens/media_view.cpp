#include "media_view.h"

#include <cctype>
#include <cstdio>
#include <string>

#include "../zilloscope_fonts/fonts.h"
#include "../zilloscope_gfx/transition.h"
#include "style.h"

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr Rgb kGaugeEmpty = Rgb::hex(0x26301a);
constexpr Rgb kGreen = Rgb::hex(0x40d860);
constexpr Rgb kRed = Rgb::hex(0xff2020);
constexpr Rgb kHalfAmber = Rgb::hex(0x805800);
// The cover's place (where the tiles mode puts its icon), the texts' column, the progress row.
constexpr int kCoverLeft = 8, kCoverTop = 6, kCoverSize = 48;
constexpr int kTextLeft = 66, kTextRight = 190, kProgressTop = 46;

// Small sprites, '#' lit.
constexpr const char *kNote[] = {"...########", "...########", "...#......#", "...#......#",
                                 "...#......#", "...#......#", "...#......#", ".###....###",
                                 "####...####", "####...####", ".##.....##."};  // 11 x 11
constexpr const char *kPlay[] = {"#......", "###....", "#####..", "#######", "#####..", "###....", "#......"};
constexpr const char *kPause[] = {".##.##.", ".##.##.", ".##.##.", ".##.##.", ".##.##.", ".##.##.", ".##.##."};
constexpr const char *kSpeaker[] = {"...#...", "..##.#.", "####..#", "####..#", "####..#", "..##.#.", "...#..."};

template <size_t N>
void sprite(Canvas &canvas, const char *const (&rows)[N], int x, int y, Rgb color, int scale = 1) {
  for (size_t j = 0; j < N; j++)
    for (int i = 0; rows[j][i] != '\0'; i++)
      if (rows[j][i] == '#')
        canvas.fill_rect(x + i * scale, y + int(j) * scale, scale, scale, color);
}

std::string upper(std::string text) {
  for (char &c : text)
    c = char(std::toupper(static_cast<unsigned char>(c)));
  return text;
}

// m:ss, or h:mm:ss from an hour; "-:--" when unknown.
std::string time_text(int64_t ms) {
  if (ms < 0)
    return "-:--";
  const int64_t s = ms / 1000;
  char text[24];
  if (s >= 3600)
    std::snprintf(text, sizeof(text), "%d:%02d:%02d", int(s / 3600), int(s / 60 % 60), int(s % 60));
  else
    std::snprintf(text, sizeof(text), "%d:%02d", int(s / 60), int(s % 60));
  return text;
}

// A text at (x, y) in a column of `width`: as is when it fits; otherwise held at its start for kScrollHoldMs, then
// scrolled to the left in a loop (a gap, then the text again), from `since_ms` ago. Drawn whole: the caller clears
// what spills out of the column (render() draws the texts first).
void scrolled(Canvas &canvas, int x, int y, int width, const Font &font, const std::string &text, Rgb color,
              uint64_t since_ms) {
  const int text_w = text_width(font, text.c_str());
  if (text_w <= width) {
    canvas.text(x, y, font, text.c_str(), color);
    return;
  }
  const int travel = text_w + MediaView::kScrollGap;
  const uint64_t cycle = MediaView::kScrollHoldMs + uint64_t(travel) * 1000 / MediaView::kScrollPixelsPerSecond;
  const uint64_t t = since_ms % cycle;
  const int shift =
      t < MediaView::kScrollHoldMs ? 0 : int((t - MediaView::kScrollHoldMs) * MediaView::kScrollPixelsPerSecond / 1000);
  canvas.text(x - shift, y, font, text.c_str(), color);
  if (x - shift + travel < x + width)
    canvas.text(x - shift + travel, y, font, text.c_str(), color);
}

void dots(Canvas &canvas, int cx, int y, int count, int current) {
  if (count < 2)
    return;
  const int x0 = cx - (count * 4 - 2) / 2;
  for (int i = 0; i < count; i++)
    canvas.fill_rect(x0 + i * 4, y, 2, 2, i == current ? kKhaki : kDimKhaki);
}

// Buffering: three dots, lit one after the other.
void buffering_dots(Canvas &canvas, int x, int y, uint64_t now_ms) {
  const int lit = int(now_ms / 250 % 3);
  for (int i = 0; i < 3; i++)
    canvas.fill_rect(x + i * 3, y, 2, 2, i == lit ? kKhaki : Rgb::hex(0x30392a));
}

// The progress row: the state, the elapsed time, then the bar and the duration, or a radio's equaliser.
void progress(Canvas &canvas, const MediaItem &item, int x0, int x1, int y, uint64_t now_ms) {
  if (item.state == MediaState::PLAYING)
    sprite(canvas, kPlay, x0, y + 1, kGreen);
  else if (item.state == MediaState::PAUSED)
    sprite(canvas, kPause, x0, y + 1, kAmber);
  else
    buffering_dots(canvas, x0, y + 4, now_ms);
  const std::string elapsed = time_text(item.position_ms);
  const int tx = x0 + 11;
  const int elapsed_w = text_width(fonts::PIXELMIX_8, elapsed.c_str());
  if (item.state != MediaState::PAUSED || now_ms % 1200 < 800)
    canvas.text(tx, y, fonts::PIXELMIX_8, elapsed.c_str(), kAmber);
  if (item.duration_ms > 0) {
    const std::string total = time_text(item.duration_ms);
    const int total_w = canvas.text(x1, y, fonts::PIXELMIX_8, total.c_str(), kKhaki, 1, Align::RIGHT);
    const int bx = tx + elapsed_w + 5, bw = x1 - total_w - 5 - bx;
    if (bw <= 0)
      return;
    canvas.fill_rect(bx, y + 3, bw, 3, kGaugeEmpty);
    if (item.position_ms > 0) {
      const int64_t position = item.position_ms < item.duration_ms ? item.position_ms : item.duration_ms;
      const int fill = int((int64_t(bw) * position * 2 + item.duration_ms) / (item.duration_ms * 2));
      canvas.fill_rect(bx, y + 3, fill, 3, item.state == MediaState::PLAYING ? kAmber : kHalfAmber);
    }
  } else {
    // No duration (a radio, a stream): seven bars of the palette, jumping while it plays.
    const int ex = tx + elapsed_w + 6;
    const uint32_t beat = uint32_t(now_ms / 132);
    for (int i = 0; i < 7; i++) {
      const int h = item.state == MediaState::PLAYING ? 1 + int(transition_hash(beat * 8 + uint32_t(i)) % 7) : 1;
      canvas.fill_rect(ex + i * 3, y + 8 - h, 2, h, kPalette[i % kPaletteSize]);
    }
  }
}

// The volume over the texts: a box, the speaker (crossed when muted), the gauge and the level.
void volume(Canvas &canvas, const MediaItem &item) {
  const int w = 100, h = 22, x = (64 + 192) / 2 - w / 2, y = 21;
  canvas.fill_rect(x, y, w, h, Rgb());
  canvas.rect(x, y, w, h, kKhaki);
  sprite(canvas, kSpeaker, x + 6, y + 7, item.muted ? kRed : kKhaki);
  if (item.muted)
    for (int i = 0; i < 5; i++) {
      canvas.set(x + 15 + i, y + 8 + i, kRed);
      canvas.set(x + 19 - i, y + 8 + i, kRed);
    }
  const int gx = x + 24, gw = 44;
  canvas.fill_rect(gx, y + 9, gw, 4, kGaugeEmpty);
  if (item.volume_permille > 0)
    canvas.fill_rect(gx, y + 9, (gw * item.volume_permille + 500) / 1000, 4, item.muted ? kDimKhaki : kAmber);
  char level[16];
  if (item.muted)
    std::snprintf(level, sizeof(level), "MUTE");
  else if (item.volume_permille >= 0)
    std::snprintf(level, sizeof(level), "%d%%", (item.volume_permille + 5) / 10);
  else
    std::snprintf(level, sizeof(level), "--");
  canvas.text(x + w - 5, y + 7, fonts::PIXELMIX_8, level, item.muted ? kRed : kAmber, 1, Align::RIGHT);
}

}  // namespace

MediaView::MediaView(const Params &params) : clock_(param_bool(params, "clock", false)) {}

uint16_t MediaView::cover_size() const { return kCoverSize; }

void MediaView::render(Canvas &canvas, const MediaItem &item, const ViewContext &ctx) {
  canvas.clear();
  // The texts first, whole; then what spilled out of their column is cleared.
  const int width = kTextRight - kTextLeft;
  scrolled(canvas, kTextLeft, 12, width, fonts::PRESS_START_8, item.title, kAmber, item.text_ms);
  if (!item.artist.empty())
    scrolled(canvas, kTextLeft, 23, width, fonts::PIXELMIX_8, item.artist, kKhaki, item.text_ms);
  if (!item.album.empty())
    scrolled(canvas, kTextLeft, 33, width, fonts::PIXELMIX_8, item.album, kDimKhaki, item.text_ms);
  canvas.fill_rect(0, 12, kTextLeft, 32, Rgb());
  canvas.fill_rect(kTextRight, 12, canvas.width() - kTextRight, 32, Rgb());
  canvas.text(kTextLeft, 1, fonts::PIXELMIX_8, upper(item.name).c_str(), kDimKhaki);
  // The cover (the mode's cover option), else its place with a note.
  if (item.cover != nullptr) {
    zilloscope::draw_picture(canvas, kCoverLeft, kCoverTop, *item.cover);
  } else {
    canvas.rect(kCoverLeft, kCoverTop, kCoverSize, kCoverSize, kDimKhaki);
    sprite(canvas, kNote, kCoverLeft + (kCoverSize - 33) / 2, kCoverTop + (kCoverSize - 33) / 2, kKhaki, 3);
  }
  dots(canvas, kCoverLeft + kCoverSize / 2, 56, item.count, item.index);
  progress(canvas, item, kTextLeft, kTextRight, kProgressTop, ctx.now_ms);
  draw_color_line(canvas, canvas.height() - 2, 2, ctx.now_ms);
  if (item.volume_age_ms < kVolumeMs)
    volume(canvas, item);
}

void MediaView::render_idle(Canvas &canvas, const MediaIdle &idle, const ViewContext &ctx) {
  canvas.clear();
  sprite(canvas, kNote, 16, 11, kDimKhaki, 3);
  if (clock_ && idle.clock.valid) {
    char time[16];
    std::snprintf(time, sizeof(time), "%d:%02d", int(idle.clock.hour) % 24, int(idle.clock.minute) % 60);
    canvas.text(128, 8, fonts::PRESS_START_8, time, Rgb::hex(0xcc8d00), 3, Align::CENTER);
    canvas.text(128, 42, fonts::PIXELMIX_8, "NOTHING PLAYING", kDimKhaki, 1, Align::CENTER);
  } else {
    canvas.text(128, 27, fonts::PIXELMIX_8, "NOTHING PLAYING", kKhaki, 1, Align::CENTER);
  }
  draw_color_line(canvas, canvas.height() - 2, 2, ctx.now_ms);
}

void register_media_view(Registry &registry) {
  registry.views<zilloscope::MediaView>().add("megazillo_media", [](const Params &params, Registry &) {
    return std::unique_ptr<zilloscope::MediaView>(new MediaView(params));
  });
}

}  // namespace megazillo
