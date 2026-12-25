#include "hot.h"  // first: -O2 in a -Os firmware
#include "life.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "fx.h"

namespace zilloscope {
namespace fx {

namespace {

constexpr uint32_t kAlive = 0x01010101;  // the living bit of four cells
constexpr uint32_t kPair = 0x00FF00FF;   // two of four bytes, each with room for 16 bits
// The halo's blurred rows, word by word of a row: 8 rows, each written twice, so that any 7 in a row follow each
// other. A row has two words there, its even cells and its odd ones; its twin is 8 rows further.
constexpr int kSlots = 16, kTwin = kSlots / 2 * 2;

inline int wrap(int v, int n) {
  v %= n;
  return v < 0 ? v + n : v;
}

}  // namespace

void Life::reset(int width, int height, bool wrap, bool colonies) {
  width_ = width;
  height_ = height;
  wrap_ = wrap;
  colonies_ = colonies;
  cells_.assign(size_t(width * height), 0);
  next_.assign(size_t(width * height), 0);
  sums_.assign(size_t(width + 3) / 4 + 2, 0);
}

void Life::put(int x, int y, int kind) {
  if (wrap_) {
    x = wrap(x, width_);
    y = wrap(y, height_);
  } else if (x < 0 || y < 0 || x >= width_ || y >= height_) {
    return;
  }
  cells_[size_t(y * width_ + x)] = uint8_t(1 | (kind & 15) << 4);
}

void Life::stamp(const Pattern &pattern, int x, int y, bool flip_x, bool flip_y, int kind) {
  for (int j = 0; j < pattern.count; j++) {
    const char *row = pattern.rows[j];
    const int length = int(std::strlen(row));
    for (int i = 0; i < length; i++)
      if (row[i] == '#')
        put(x + (flip_x ? length - 1 - i : i), y + (flip_y ? pattern.count - 1 - j : j), kind);
  }
}

void Life::soup(Rng &rng, int x, int y, int width, int height, uint32_t percent, int kind) {
  for (int j = 0; j < height; j++)
    for (int i = 0; i < width; i++)
      if (rng.below(100) < percent)
        put(x + i, y + j, kind);
}

bool Life::empty(int x, int y, int width, int height) const {
  for (int j = 0; j < height; j++)
    for (int i = 0; i < width; i++)
      if (alive(wrap(x + i, width_), wrap(y + j, height_)))
        return false;
  return true;
}

// The cell x of the next generation, `total` being the living cells of the 3 x 3 square around it, itself included.
inline uint8_t Life::next_cell_(const uint8_t *up, const uint8_t *row, const uint8_t *down, int x, int y,
                                int total) const {
  const uint8_t cell = row[x];
  if (cell & 1) {
    if (total == 3 || total == 4)
      return (cell & 6) == 6 ? cell : uint8_t(cell + 2);
    return cell & 0xF0;
  }
  if (total != 3)
    return cell;
  if (!colonies_)
    return 1;
  const int left = x ? x - 1 : width_ - 1, right = x + 1 < width_ ? x + 1 : 0;
  const uint8_t around[8] = {up[left], up[x], up[right], row[left], row[right], down[left], down[x], down[right]};
  uint8_t parents[3] = {0, 0, 0};
  int n = 0;
  for (uint8_t a : around)
    if (a & 1)
      parents[n++] = a & 0xF0;
  if (parents[0] == parents[1] || parents[0] == parents[2])
    return parents[0] | 1;
  if (parents[1] == parents[2])
    return parents[1] | 1;
  return parents[(x + y) % 3] | 1;
}

void Life::step() {
  const int w = width_, h = height_;
  uint8_t *const sums = reinterpret_cast<uint8_t *>(sums_.data() + 1);  // sums[-1] and sums[w]: beyond the edges
  const int first = wrap_ ? 0 : 1, last = w - first;
  const bool aligned = w % 4 == 0;  // each row then starts at a multiple of 4
  if (!wrap_)
    std::fill(next_.begin(), next_.end(), 0);
  for (int y = first; y < h - first; y++) {
    const uint8_t *row = cells_.data() + y * w;
    const uint8_t *up = cells_.data() + (y ? y - 1 : h - 1) * w;
    const uint8_t *down = cells_.data() + (y + 1 < h ? y + 1 : 0) * w;
    uint8_t *out = next_.data() + y * w;
    int x = 0;
    if (aligned)
      for (; x < w; x += 4)  // four columns at once
        store4(sums + x, (load4(up + x) & kAlive) + (load4(row + x) & kAlive) + (load4(down + x) & kAlive));
    for (; x < w; x++)
      sums[x] = uint8_t((up[x] & 1) + (row[x] & 1) + (down[x] & 1));
    sums[-1] = sums[w - 1];
    sums[w] = sums[0];
    for (x = first; x < last;) {
      if (aligned && !(x & 3) && x + 4 <= last && !load4(sums + x) && !sums[x - 1] && !sums[x + 4]) {
        store4(out + x, load4(row + x));  // nothing lives here nor around
        x += 4;
        continue;
      }
      for (const int end = std::min((x | 3) + 1, last); x < end; x++)
        out[x] = next_cell_(up, row, down, x, y, sums[x - 1] + sums[x] + sums[x + 1]);
    }
  }
  cells_.swap(next_);
}

// The cells of a row nearer than the radius are a run around the middle (dx * dx only grows with the distance): its two
// ends are found from a root, then set right by the very test of each cell, and the run is cleared four cells at once.
void Life::clear(float radius) {
  const float cx = float(width_) / 2 - 0.5f, cy = float(height_) / 2 - 0.5f;
  const bool aligned = width_ % 4 == 0;  // each row then starts at a multiple of 4
  for (int y = 0; y < height_; y++) {
    const float dy = float(y) - cy, square = radius * radius - dy * dy;
    if (!(square > 0))  // nothing in this row, or a radius that is not a number
      continue;
    const auto inside = [cx, square](int x) {
      const float dx = float(x) - cx;
      return dx * dx < square;
    };
    const float half = std::sqrt(square);
    int left = int(std::clamp(cx - half, 0.0f, float(width_ - 1)));
    int right = int(std::clamp(cx + half, 0.0f, float(width_ - 1)));
    while (left > 0 && inside(left - 1))
      left--;
    while (left < width_ && !inside(left))
      left++;
    while (right < width_ - 1 && inside(right + 1))
      right++;
    while (right >= left && !inside(right))
      right--;
    uint8_t *row = cells_.data() + y * width_;
    int x = left;
    if (aligned) {
      for (; x <= right && (x & 3); x++)
        row[x] &= 0xF0;
      for (; x + 3 <= right; x += 4)
        store4(row + x, load4(row + x) & 0xF0F0F0F0);
    }
    for (; x <= right; x++)
      row[x] &= 0xF0;
  }
}

void Life::clear(int x, int y, int width, int height) {
  const int right = std::min(x + width, width_), bottom = std::min(y + height, height_);
  for (int j = std::max(y, 0); j < bottom; j++)
    for (int i = std::max(x, 0); i < right; i++)
      cells_[size_t(j * width_ + i)] &= 0xF0;
}

void LifeLight::reset(int width, int height, float trail, float softness) {
  width_ = width;
  height_ = height;
  light_.assign(size_t(width * height), 0);
  const size_t words = size_t(width + 3) / 4;
  soft_.assign(words, 0);
  rows_.assign(words * kSlots * 2, 0);
  line_.assign(words + 3, 0);
  pairs_.assign((words + 2) * 2, 0);
  begin_halo();
  next_.assign(8 * 256, 0);
  const float hard = 1 - softness;
  const float highest = 82 * hard + 255 * softness, rise = hard + 0.45f * softness, cooling = 14 * hard + 2.5f * softness;
  for (int v = 0; v < 256; v++) {
    const float light = float(v);
    // A trail: at once below the light of a living cell, then slowly, and out before it is a mere stain.
    const float q = std::min(highest, light);
    const float dead = q > 70 ? q * trail : q * trail * hard + (q - 0.5f) * softness;
    fade_[v] = uint8_t(round_js(std::max(0.0f, light * 0.84f - 1)));
    for (int cell = 0; cell < 8; cell++) {
      float next = dead < 16 * hard ? 0 : dead;
      if (cell & 1)
        next = float(cell >> 1) < 1 + softness ? light + (255 - light) * rise : std::max(float(kRest), light - cooling);
      next_[size_t(cell * 256 + v)] = uint8_t(round_js(next));
    }
  }
}

void LifeLight::tick(const Life &life, bool fading) {
  const uint8_t *cells = life.cells();
  uint8_t *light = light_.data();
  const uint8_t *next = next_.data();
  const int count = width_ * height_;
  int i = 0;
  while (i < count) {
    if (i + 4 <= count && !load4(light + i) && !(load4(cells + i) & kAlive)) {  // four dark cells
      i += 4;
      continue;
    }
    for (const int end = std::min(i + 4, count); i < end; i++) {
      const int cell = cells[i] & 7;
      light[i] = fading && !(cell & 1) ? fade_[light[i]] : next[cell << 8 | light[i]];
    }
  }
}

// The ring is the same in the four quarters of the board (dx * dx and dy * dy are those of the cell across the middle):
// a quarter is worked out, row by row, and written four times. In a row, the cells of the ring are a run between two
// circles; its ends are found from a root, then set right by the very test of each cell, and only the cells of the run
// take a root.
void LifeLight::ring(float radius) {
  const float cx = float(width_) / 2 - 0.5f, cy = float(height_) / 2 - 0.5f;
  const float inner = std::max(0.0f, radius - 2.5f), outer = radius + 2.5f;
  const int middle = (width_ - 1) / 2;  // the last column of the left half
  for (int y = 0; y <= (height_ - 1) / 2; y++) {
    const float dy = float(y) - cy, rest = outer * outer - dy * dy;
    if (!(rest > 0))  // nothing in this row, or a radius that is not a number
      continue;
    // The first column of the left half nearer than `limit` (a squared distance); middle + 1 when none is.
    const auto first_within = [cx, dy, middle](float limit) {
      const auto within = [cx, dy, limit](int x) {
        const float dx = float(x) - cx;
        return dx * dx + dy * dy < limit;
      };
      int x = int(std::clamp(cx - std::sqrt(std::max(limit - dy * dy, 0.0f)), 0.0f, float(middle + 1)));
      while (x > 0 && within(x - 1))
        x--;
      while (x <= middle && !within(x))
        x++;
      return x;
    };
    const int from = first_within(outer * outer), to = first_within(inner * inner);
    uint8_t *top = light_.data() + y * width_, *bottom = light_.data() + (height_ - 1 - y) * width_;
    for (int x = from; x < to; x++) {
      const float dx = float(x) - cx, square = dx * dx + dy * dy;
      const int v = int(250 - std::fabs(std::sqrt(square) - radius) * 50);
      for (uint8_t *cell : {top + x, top + width_ - 1 - x, bottom + x, bottom + width_ - 1 - x})
        if (v > *cell)
          *cell = uint8_t(v);
    }
  }
}

// The halo is seven cells wide, one direction after the other, its weights summing to 256: a cell's sum fits in 16
// bits, so that two cells are summed in one 32-bit word. The four cells of a word are kept as two such words, the even
// cells and the odd ones (little-endian: the first cell is the lowest byte): the neighbours of a cell, one to three
// cells away, are then those words moved by 16 bits, and no byte has to be masked again along the way.
namespace {

constexpr uint32_t k0 = 56, k1 = 46, k2 = 31, k3 = 23;

// The weighted sum of two cells: n0 themselves, n1 to n3 the sums of their two neighbours, nearest first.
inline uint32_t blur2(uint32_t n0, uint32_t n1, uint32_t n2, uint32_t n3) {
  return (n0 * k0 + n1 * k1 + n2 * k2 + n3 * k3) >> 8 & kPair;
}

}  // namespace

void LifeLight::begin_halo() {
  for (int &row : row_at_)
    row = -100;
}

// Blurs the row y (from -3 to height + 2, the edges touching) along x, into its slot of rows_; whether it has light.
// Two loops: the row is first cut into its even and its odd cells, a word of cells before it and one after (the cells
// across the edge); the sums then read them at fixed places, and keep nothing from a word to the next.
bool LifeLight::blurred_row_(int y) {
  const int slot = y & 7, words = (width_ + 3) / 4;
  if (row_at_[slot] == y)
    return !row_dark_[slot];
  row_at_[slot] = y;
  const uint8_t *row = light_.data() + wrap(y, height_) * width_;
  uint32_t *pair = pairs_.data();
  const auto cut = [&pair](uint32_t cells) {
    pair[0] = cells & kPair;
    pair[1] = cells >> 8 & kPair;
    pair += 2;
  };
  if (width_ % 4 == 0) {  // each row starts at a multiple of 4: its words are read where they are
    cut(load4(row + width_ - 4));
    for (int i = 0; i < words; i++)
      cut(load4(row + i * 4));
    cut(load4(row));
  } else {
    uint8_t *line = reinterpret_cast<uint8_t *>(line_.data() + 1);
    std::memcpy(line, row, size_t(width_));
    for (int k = 1; k <= 3; k++) {
      line[-k] = row[width_ - k];
      line[width_ + k - 1] = row[k - 1];
    }
    for (int i = 0; i < words + 2; i++)
      cut(line_[size_t(i)]);
  }
  uint32_t any = 0;
  pair = pairs_.data();
  uint32_t *out = rows_.data() + slot * 2;
  for (int i = 0; i < words; i++, pair += 2, out += kSlots * 2) {
    // The even and the odd cells of the word before, of this one and of the next
    const uint32_t e0 = pair[0], o0 = pair[1], e1 = pair[2], o1 = pair[3], e2 = pair[4], o2 = pair[5];
    const uint32_t all = e0 | o0 | e1 | o1 | e2 | o2;
    uint32_t even = 0, odd = 0;
    if (__builtin_expect(all != 0, 0)) {
      // The cells two to the left and two to the right of these, of the same kind
      const uint32_t el = e1 << 16 | e0 >> 16, er = e1 >> 16 | e2 << 16;
      const uint32_t ol = o1 << 16 | o0 >> 16, orr = o1 >> 16 | o2 << 16;
      even = blur2(e1, ol + o1, el + er, o0 + orr);
      odd = blur2(o1, e1 + er, ol + orr, el + e2);
      any = all;
    }
    out[0] = out[kTwin] = even;
    out[1] = out[kTwin + 1] = odd;
  }
  row_dark_[slot] = !any;
  return any != 0;
}

const uint8_t *LifeLight::halo(int y) {
  const int words = (width_ + 3) / 4;
  bool lit = false;
  for (int d = -3; d <= 3; d++)
    lit = blurred_row_(y + d) || lit;  // a dark row holds zeros
  if (!lit) {
    std::fill(soft_.begin(), soft_.end(), 0);
  } else {
    // The seven rows follow each other in every word of rows_: even cells, odd cells, from the row y - 3
    const uint32_t *rows = rows_.data() + ((y - 3) & 7) * 2;
    uint32_t *soft = soft_.data();
    for (int i = 0; i < words; i++, rows += kSlots * 2) {
      const uint32_t even = blur2(rows[6], rows[4] + rows[8], rows[2] + rows[10], rows[0] + rows[12]);
      const uint32_t odd = blur2(rows[7], rows[5] + rows[9], rows[3] + rows[11], rows[1] + rows[13]);
      soft[i] = even | odd << 8;
    }
  }
  return reinterpret_cast<const uint8_t *>(soft_.data());
}

std::vector<uint8_t> life_palette(int n) {
  switch (n) {
    case 0:
      return gradient({{0, 0, 0, 0}, {0.11f, 18, 3, 58}, {0.31f, 96, 8, 140}, {0.59f, 230, 16, 90},
                           {0.8f, 255, 130, 10}, {1, 255, 246, 215}}, 256);
    case 1:
      return gradient({{0, 0, 0, 0}, {0.11f, 0, 8, 44}, {0.31f, 0, 46, 140}, {0.59f, 0, 150, 215},
                           {0.8f, 60, 240, 190}, {1, 240, 255, 250}}, 256);
    case 2:
      return gradient({{0, 0, 0, 0}, {0.11f, 22, 0, 40}, {0.31f, 20, 50, 110}, {0.59f, 10, 185, 110},
                           {0.8f, 190, 245, 60}, {1, 255, 255, 225}}, 256);
    default:
      return gradient({{0, 0, 0, 0}, {0.11f, 8, 6, 50}, {0.31f, 60, 20, 150}, {0.59f, 235, 40, 90},
                           {0.8f, 255, 150, 70}, {1, 255, 240, 210}}, 256);
  }
}

}  // namespace fx
}  // namespace zilloscope
