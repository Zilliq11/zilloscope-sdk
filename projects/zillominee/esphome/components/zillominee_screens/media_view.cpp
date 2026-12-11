#include "media_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "../zilloscope_fonts/fonts.h"
#include "../zilloscope_gfx/icon.h"
#include "../zillominee_effects/kit.h"
#include "style.h"

namespace zillominee {

using namespace zilloscope;
namespace fx = zilloscope::fx;

namespace {

constexpr Rgb kAmber = Rgb::hex(0xffb030), kKhaki = Rgb::hex(0x9fbf6f), kDimKhaki = Rgb::hex(0x4a5a32);
constexpr Rgb kGaugeEmpty = Rgb::hex(0x26301a), kRed = Rgb::hex(0xff2020);
constexpr Rgb kShine = Rgb::hex(0x9a9a90);
// The record: centre (17.5, 12) in screen units (pixel x covers x..x+1), radius 11, rows 1 to 22; its label's radius.
constexpr float kCx = 17.5f, kCy = 12.0f, kRadius = 11.0f, kLabel = 4.6f, kHole = 0.8f;
constexpr float kPausedDim = 0.45f;

constexpr const char *kNote[] = {"...########", "...########", "...#......#", "...#......#",
                                 "...#......#", "...#......#", "...#......#", ".###....###",
                                 "####...####", "####...####", ".##.....##."};  // 11 x 11
constexpr const char *kSpeaker[] = {"..#..", "###.#", "###.#", "###.#", "..#.."};

template <size_t N>
void sprite(Canvas &canvas, const char *const (&rows)[N], int x, int y, Rgb color, int scale = 1) {
  for (size_t j = 0; j < N; j++)
    for (int i = 0; rows[j][i] != '\0'; i++)
      if (rows[j][i] == '#')
        canvas.fill_rect(x + i * scale, y + int(j) * scale, scale, scale, color);
}

// The mock-up's colour arithmetic, each channel rounded once.
uint8_t channel(float v) { return uint8_t(std::min(255, std::max(0, fx::round_js(v)))); }
Rgb scaled(Rgb c, float f) { return Rgb(channel(c.r * f), channel(c.g * f), channel(c.b * f)); }
Rgb mixed(Rgb a, Rgb b, float f) {
  return Rgb(channel(a.r + (b.r - a.r) * f), channel(a.g + (b.g - a.g) * f), channel(a.b + (b.b - a.b) * f));
}

uint32_t mix32(uint32_t h) {
  h ^= h >> 16;
  h *= 0x85ebca6bu;
  h ^= h >> 13;
  h *= 0xc2b2ae35u;
  h ^= h >> 16;
  return h;
}
uint32_t hash(uint32_t a, uint32_t b) { return mix32(a * 0x9e3779b9u ^ mix32(b + 0x632be5abu)); }

// The label's colour, drawn from the title: the same for a track wherever it is drawn.
Rgb label_color(const std::string &title) {
  uint32_t h = 2166136261u;
  for (char c : title)
    h = (h ^ uint8_t(c)) * 16777619u;
  return style::kPalette[hash(h, 3) % style::kPaletteSize];
}

// With a cover, the light's colour: the cover's average, as bright as it goes (the same hue).
Rgb cover_accent(const Picture &cover) {
  float sum[3] = {0, 0, 0};
  for (uint16_t color : cover.colors) {
    const Rgb c = rgb565(color);
    sum[0] += c.r, sum[1] += c.g, sum[2] += c.b;
  }
  const float count = float(cover.colors.size());
  const float r = sum[0] / count, g = sum[1] / count, b = sum[2] / count;
  const float top = std::max(std::max(r, g), std::max(b, 1.0f));
  return Rgb(channel(r * 255.0f / top), channel(g * 255.0f / top), channel(b * 255.0f / top));
}

float dim_of(const MediaItem &item) { return item.state == MediaState::PAUSED ? kPausedDim : 1.0f; }

// The record turning with the position (18 turns a minute: still when paused), its shine twice a turn, its grooves,
// its label, its outer grooves lit with the sound.
void record(Canvas &canvas, const MediaItem &item, float rim, Rgb accent) {
  const Picture *label = item.cover != nullptr && item.cover->width == MediaView::kCoverSize &&
                                 item.cover->height == MediaView::kCoverSize
                             ? item.cover
                             : nullptr;
  const int64_t position = item.position_ms > 0 ? item.position_ms : 0;
  const float turn = float(position * 3 % 10000) / 10000.0f;  // 0.3 turn a second
  const float dim = dim_of(item);
  for (int y = int(fx::floor(kCy - kRadius)); y < int(std::ceil(kCy + kRadius)); y++)
    for (int x = int(fx::floor(kCx - kRadius)); x < int(std::ceil(kCx + kRadius)); x++) {
      const float dx = float(x) + 0.5f - kCx, dy = float(y) + 0.5f - kCy, d = std::sqrt(dx * dx + dy * dy);
      if (d > kRadius)
        continue;
      Rgb c;
      if (d < kLabel) {
        if (d < kHole) {
          c = Rgb();
        } else if (label != nullptr) {
          const int i = std::min(8, std::max(0, int(fx::floor(dx + 4.5f))));
          const int j = std::min(8, std::max(0, int(fx::floor(dy + 4.5f))));
          c = rgb565(label->colors[size_t(j) * MediaView::kCoverSize + size_t(i)]);
        } else {
          c = accent;
        }
      } else {
        const float a = kit::wrapf(kit::turn_of(dx, dy) - turn, 0.5f);
        const float shine = std::max(0.0f, 1.0f - std::min(a, 0.5f - a) / 0.06f);
        const uint8_t groove = fx::round_js(d) % 2 ? 0x22 : 0x2e;
        c = mixed(Rgb(groove, groove, groove), kShine, shine * 0.7f);
        if (rim > 0 && d > kRadius - 1.6f)
          c = mixed(c, accent, rim * std::min(1.0f, (d - (kRadius - 1.6f)) / 1.2f));
      }
      canvas.set(x, y, scaled(c, dim));
    }
}

// Buffering: a dot of light running round the rim, with two fading after it.
void rim_dot(Canvas &canvas, Rgb accent, uint64_t now_ms) {
  const float a = float(now_ms % 1200) / 1200.0f * 256.0f;  // the sine table's units
  for (int k = 0; k < 3; k++) {
    const float b = a - float(k) * 0.18f * kit::kUnits;
    const float r = kRadius - 0.7f;
    canvas.set(int(fx::floor(kCx + r * fx::wave(b + 64.0f))), int(fx::floor(kCy + r * fx::wave(b))),
               scaled(accent, 1.0f - float(k) * 0.35f));
  }
}

// The title crossing the screen once, from the right edge, on a black band, from `since_ms` ago.
void intro(Canvas &canvas, int y, const std::string &title, uint64_t since_ms) {
  if (title.empty())
    return;
  const uint64_t travelled = since_ms * MediaView::kIntroPixelsPerSecond / 1000;
  const int width = text_width(fonts::HUD_5, title.c_str());
  if (travelled > uint64_t(canvas.width() + width))
    return;
  const int x = canvas.width() - int(travelled);
  canvas.fill_rect(0, y - 1, canvas.width(), 9, Rgb());
  canvas.text(x, y, fonts::HUD_5, title.c_str(), kAmber);
}

void dots(Canvas &canvas, int x, int y, int count, int current) {
  if (count < 2)
    return;
  for (int i = 0; i < count; i++)
    canvas.set(x, y + i * 2, i == current ? kKhaki : kDimKhaki);
}

// The bottom row, always amber: the progress; a radio: a glint running along it while it plays; buffering: a dot
// sweeping it.
void bottom_row(Canvas &canvas, const MediaItem &item, uint64_t now_ms) {
  const int w = canvas.width(), y = canvas.height() - 1;
  if (item.state == MediaState::BUFFERING) {
    canvas.fill_rect(0, y, w, 1, kGaugeEmpty);
    canvas.fill_rect(int(now_ms / 30 % uint64_t(w + 4)) - 4, y, 4, 1, kAmber);
  } else if (item.duration_ms > 0) {
    canvas.fill_rect(0, y, w, 1, kGaugeEmpty);
    const int64_t position = std::min(std::max<int64_t>(item.position_ms, 0), item.duration_ms);
    const int fill = fx::round_js(float(w) * (float(position) / float(item.duration_ms)));
    canvas.fill_rect(0, y, fill, 1, scaled(kAmber, dim_of(item)));
  } else {
    const Rgb base = scaled(kAmber, 0.3f * dim_of(item));
    canvas.fill_rect(0, y, w, 1, base);
    if (item.state == MediaState::PLAYING) {
      const int head = int(now_ms / 90 % uint64_t(w + 10)) - 5;
      for (int k = -3; k <= 3; k++)
        canvas.set(head + k, y, mixed(scaled(kAmber, 0.3f), kAmber, 1.0f - float(std::abs(k)) / 4.0f));
    }
  }
}

// The volume over the bottom rows: the speaker (red when muted) and the gauge.
void volume(Canvas &canvas, const MediaItem &item) {
  canvas.fill_rect(0, 18, canvas.width(), 7, Rgb());
  sprite(canvas, kSpeaker, 1, 19, item.muted ? kRed : kKhaki);
  canvas.fill_rect(8, 20, 26, 3, kGaugeEmpty);
  if (item.volume_permille > 0)
    canvas.fill_rect(8, 20, fx::round_js(26.0f * float(item.volume_permille) / 1000.0f), 3,
                     item.muted ? kDimKhaki : kAmber);
}

}  // namespace

float MediaView::sound_level(const MediaItem &item, uint64_t now_ms) {
  if (item.state != MediaState::PLAYING || item.muted)
    return 0;
  const uint64_t knot = now_ms / kKnotMs;
  const float f = float(now_ms - knot * kKnotMs) / float(kKnotMs), e = f * f * (3 - 2 * f);
  auto at = [](uint32_t i) { return 0.3f + float(hash(i, 0) % 1000) / 1000.0f * 0.55f; };
  const float fall = std::max(0.0f, 1.0f - float(now_ms % kBeatMs) / 220.0f);
  const float beat = fall * fall * 0.2f;
  const float volume = item.volume_permille >= 0 ? float(item.volume_permille) / 1000.0f : 1.0f;
  return std::min(1.0f, (at(uint32_t(knot)) * (1 - e) + at(uint32_t(knot + 1)) * e + beat) * (0.6f + 0.4f * volume));
}

MediaView::MediaView(const Params &params) : clock_(param_bool(params, "clock", false)) {}

void MediaView::render(Canvas &canvas, const MediaItem &item, const ViewContext &ctx) {
  canvas.clear();
  const bool cover = item.cover != nullptr && !item.cover->colors.empty();
  const Rgb accent = cover ? cover_accent(*item.cover) : label_color(item.title);
  record(canvas, item, sound_level(item, ctx.now_ms), accent);
  if (item.state == MediaState::BUFFERING)
    rim_dot(canvas, accent, ctx.now_ms);
  dots(canvas, 33, 14, item.count, item.index);
  intro(canvas, 8, item.title, item.text_ms);
  bottom_row(canvas, item, ctx.now_ms);
  if (item.volume_age_ms < kVolumeMs)
    volume(canvas, item);
}

void MediaView::render_idle(Canvas &canvas, const MediaIdle &idle, const ViewContext &) {
  canvas.clear();
  if (clock_ && idle.clock.valid) {
    char time[16];
    std::snprintf(time, sizeof(time), "%d:%02d", int(idle.clock.hour) % 24, int(idle.clock.minute) % 60);
    canvas.text(canvas.width() / 2, 1, fonts::HUD_5, time, scaled(kAmber, 0.8f), 1, Align::CENTER);
    sprite(canvas, kNote, 12, 11, kDimKhaki);
  } else {
    sprite(canvas, kNote, 6, 1, kDimKhaki, 2);
  }
}

void register_media_view(Registry &registry) {
  registry.views<zilloscope::MediaView>().add("zillominee_media", [](const Params &params, Registry &) {
    return std::unique_ptr<zilloscope::MediaView>(new MediaView(params));
  });
}

}  // namespace zillominee
