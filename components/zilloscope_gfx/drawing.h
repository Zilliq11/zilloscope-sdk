#pragma once
// A drawing written in the code, for pixel art that a project keeps in headers of its own (an effect's <type>_art.h):
// rows of letters, one letter per pixel, '.' transparent, and a table that gives each letter its colour. To change a
// drawing, change its letters: its size is the size of its rows, never written elsewhere. DRAWING_CHECK, under the
// drawings, stops the build at rows of different lengths or at a letter without a colour, and names the drawing.
// Everything is constexpr: a drawing and its colours stay in flash. draw_rows (canvas.h) is its sibling in one colour.
#include <cstddef>
#include <cstdint>

#include "color.h"

namespace zilloscope {

// The letter and its colour.
struct Ink {
  char key;
  Rgb color;
};

// The colour of every letter, ready to be read for each pixel.
struct Inks {
  Rgb of[128];
};

// A drawing, kept in flash.
struct Drawing {
  int16_t w, h;
  const char *const *rows;
};

constexpr int row_length(const char *row) {
  int n = 0;
  while (row[n])
    n++;
  return n;
}

template<size_t H> constexpr Drawing drawing(const char *const (&rows)[H]) {
  return {int16_t(row_length(rows[0])), int16_t(H), rows};
}

// Some letters of a table given another colour.
template<size_t N> constexpr Inks change_inks(Inks inks, const Ink (&table)[N]) {
  for (size_t i = 0; i < N; i++)
    inks.of[uint8_t(table[i].key) & 127] = table[i].color;
  return inks;
}

template<size_t N> constexpr Inks make_inks(const Ink (&table)[N]) { return change_inks(Inks{}, table); }

// ---- what DRAWING_CHECK asks ----

template<size_t H> constexpr bool rows_even(const char *const (&rows)[H]) {
  for (size_t y = 1; y < H; y++)
    if (row_length(rows[y]) != row_length(rows[0]))
      return false;
  return true;
}

template<size_t H, size_t N> constexpr bool rows_inked(const char *const (&rows)[H], const Ink (&table)[N]) {
  bool known[128] = {};
  known[uint8_t('.')] = true;
  for (size_t i = 0; i < N; i++)
    known[uint8_t(table[i].key) & 127] = true;
  for (size_t y = 0; y < H; y++)
    for (const char *key = rows[y]; *key; key++)
      if (!known[uint8_t(*key) & 127])
        return false;
  return true;
}

// From any namespace.
#define DRAWING_CHECK(rows, inks) \
  static_assert(::zilloscope::rows_even(rows), #rows ": its rows do not all have the same length"); \
  static_assert(::zilloscope::rows_inked(rows, inks), #rows ": a letter that has no colour in " #inks)

}  // namespace zilloscope
