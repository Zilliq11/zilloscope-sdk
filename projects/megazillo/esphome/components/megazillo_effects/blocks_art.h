#pragma once
// The drawings of the blocks effect (blocks.cpp) and its colours: the four animals that play, the looks of the blocks,
// the sceneries. No code of the game here. To change an animal, change its letters: one letter per pixel, '.'
// transparent; it may take another size (every row of a drawing has the same length), it stays on its feet, between the
// two wells. To change a colour, change it in the tables. The build stops, and names the drawing, when something does
// not fit. The eyes, the shapes of the blocks and the sceneries are drawn by the code (blocks.cpp,
// blocks_scenery.cpp). All drawn for this display.
#include "drawing.h"

namespace megazillo {
namespace blocks {

using zilloscope::Rgb;

// ======================= the animals =======================

struct AnimalInks {
  Ink table[12];
};
// The letters of an animal: its own fur, feathers or skin, from the darkest to the lightest, and those they all share.
constexpr AnimalInks with_fur(Rgb darkest, Rgb dark, Rgb light, Rgb lightest) {
  return {{
      {'a', darkest},
      {'b', dark},
      {'c', light},
      {'d', lightest},
      // the outline, and what is almost as dark
      {'K', {22, 16, 32}},
      {'k', {58, 50, 74}},
      // white, its shadow, its darkest shadow
      {'x', {255, 252, 244}},
      {'w', {232, 220, 206}},
      {'v', {196, 178, 160}},
      // a beak and claws: dark, light
      {'Y', {230, 140, 20}},
      {'Z', {255, 190, 60}},
      // cheeks
      {'R', {250, 130, 130}},
  }};
}

// Seen from the front, 28 x 28. The one on the right is turned over: the light then comes from the other side.
// The fox.
inline constexpr const char *const kFox[] = {
    "...K....................K...",
    "..KbK..................KcK..",
    "..KcbKK..............KKcbK..",
    "..KbbbbK............KbbbbK..",
    "..KbbKbbKKKKKKKKKKKKbbKbbK..",
    "..KbbKKbbddddddddccbbKKbbK..",
    "..KbbKKdddddddddcdccbKKbbK..",
    "...KbddddddddddddccccbbbK...",
    "...KcdddddddddddcdccbcbbK...",
    "...KdddddddddddcdccccbbaK...",
    "..KdddddddddddcdccccbbbbaK..",
    "..KcdddddddcdcdccccbbbbaaK..",
    "..KccdxxxxxdcccccxxxxxaaaK..",
    "..KccxxxxxxxcccbxxxxxxxaaK..",
    "..KcxxxxxxxxxKKxxxxxxxxxaK..",
    "...KxxxxxxxxxKKxxxxxxxxwK...",
    "...KxxxxxxxxxxxxxxxxxxwwK...",
    "...KxxxxxwxxxxxxxxxxxwwwK...",
    "....KxwxwwwxxxxxxxwxwwwK....",
    ".....KwwwwwaaaaaawwwwwK.....",
    ".....KcccccxxxxxwcbbaaK.....",
    ".....KccccxxxxxwwvbabaK.....",
    ".....KbcccxxxxxxwwabaaK.....",
    ".....KcbcbxxxxxwwvbaaaK.....",
    ".....KbbbcwxwxwwvvaaaaK.....",
    ".....KkkkkwwwwwvvvkkkkK.....",
    "....KkKKKKKwvwvvvkKKKKKK....",
    ".....KKKKKavvvvvvaKKKKK.....",
};
inline constexpr AnimalInks kFoxInks = with_fur({140, 50, 10}, {214, 92, 20}, {250, 138, 40}, {255, 176, 86});
DRAWING_CHECK(kFox, kFoxInks.table);

// The owl.
inline constexpr const char *const kOwl[] = {
    "...KbK................KcK...",
    "...KbbK..............KbbK...",
    "...KbbbKK..........KKbbbK...",
    "...KbbbbbK........KbbbbbK...",
    "...KbbbbbbK......KbbbbbbK...",
    "...KbbbxxxxKKKKKKxxxxbbbK...",
    "...KbxxxxxxxxddxxxxxxxxbK...",
    "...KbxxxxxxxxddxxxxxxxxbK...",
    "...KxxxxxxxxxxxxxxxxxxxxK...",
    "...KxxxxxxxxxwxxxxxxxxxwK...",
    "...KxxxxxxxxwwxxxxxxxxwwK...",
    "...KxxxxxxxwwwxxxxxxxwwwK...",
    "...KxxxxxxwwZZZZxxxxwwwwK...",
    "..KbbaxwxwwwZYZYxwxwwwbbbK..",
    ".KbbbbwwwwwwwZYZwwwwwwbbbbK.",
    ".KbbbadwwwwxxYZxxwwwwbbbbaK.",
    ".KbbbbadcbxxxYYxwbwbbbbbbbK.",
    ".KbbbaacxxbxxxbwxwbvbbbbbaK.",
    "KbbbabacxxxxxxxxwwwwabbbaaK.",
    ".KbbbaacxxxbxxxbwwwvbbbbbaK.",
    ".KabaaawxxxxbxwwbwvvvbabaaK.",
    ".KbaaacbxwxwxwwwwvvvaabaaaK.",
    ".KaaaabbwbwxwbwwvbvvaaaaaaK.",
    "..KaaabbwwbwwwbvvvbvaaaaaK..",
    "...KKKKbawwwvwvvvvvaaKKKK...",
    ".......KZZZYvvvbZZZYK.......",
    ".......KYYYYbvvvYYYYK.......",
    "........KKKKKKKKKKKK........",
};
inline constexpr AnimalInks kOwlInks = with_fur({50, 40, 110}, {86, 70, 170}, {120, 104, 214}, {170, 156, 246});
DRAWING_CHECK(kOwl, kOwlInks.table);

// The frog: its eyes are on top of its head.
inline constexpr const char *const kFrog[] = {
    "............................",
    ".......KK..........KK.......",
    ".....KKddKK......KKddKK.....",
    "....KddddddK....KddddddK....",
    "...KddxxxxccK..KddxxxxccK...",
    "..KddxxxxxxccKKddxxxxxxccK..",
    "..KdxxxxxxxxddddxxxxxxxxbK..",
    "..KdxxxxxxxxddddxxxxxxxxbK..",
    "..KdcxxxxxxdddddcxxxxxxbbK..",
    "..KcdxxxxxxddddddxxxxxxbbK..",
    "..KddddxxdddddcdcdcxxcbbaK..",
    ".KdddddddddddcdccccccbbbbaK.",
    ".KcdddddddcdcdccccccbbbbaaK.",
    ".KccdcdcdcdcdccccbcbbbbaaaK.",
    ".KcccRKdccccccccbcbbbKRaaaK.",
    ".KccRRRKcccccbcbbbbbKRRRaaK.",
    "..KcbRbcKKbcbbbbbbKKaaRaaK..",
    "...KbbbbbbKKKKKKKKaaaaaaK...",
    "....KbabbbababaaaaaaaaaK....",
    "....KccaaaaaaaaaaaaaaabK....",
    "...KccccxxaaaaaaaawwbbaaK...",
    "...KccccxxxxxxxwwwwvbaaaK...",
    "...KbcbwxxxxwxwwwwvvvaaaK...",
    "....KbbbxwxwxwwwwvvvaaaK....",
    "...KKbbbwwwwwwvwvvvvaaaKK...",
    "..KccccccvwvwvvvvvvccccccK..",
    ".KcbbbbbbaavvvvvvacbbbbbbaK.",
    "..KaaaaaaKKKKKKKKKKaaaaaaK..",
};
inline constexpr AnimalInks kFrogInks = with_fur({16, 92, 40}, {40, 150, 60}, {90, 204, 80}, {160, 240, 120});
DRAWING_CHECK(kFrog, kFrogInks.table);

// The panda: its eyes are in dark patches, the code puts a pale square under them.
inline constexpr const char *const kPanda[] = {
    "....KKK..............KKK....",
    "..KKkkkKK..........KKkkkKK..",
    ".KkkkkkkKKKKKKKKKKKkkkkkKKK.",
    ".KkkkkkKKxxxxxxxxxxkkkkKKKK.",
    ".KkkkkKxxxxxxxxxxxxxwkKkKKK.",
    ".KkKkKxxxxxxxxxxxxxxxwkKKKK.",
    ".KKKKxxxxxxxxxxxxxxxxxwKKKK.",
    ".KKKxxxxxxxxxxxxxxxxxwwwKKK.",
    "..KxxxkkkkxxxxxxxxkkkkwwvK..",
    "..KxxkkkkKKxxxxxxkkkkKKvvK..",
    "..KxxkkkkkKKxxxxkkkkKKKwvK..",
    "..KxxkkkkKKKxxxxkkkKkKKvvK..",
    "..KxxkKkKKKKxxxxKkKkKKKvvK..",
    "..KxxKKKKKKKxxxwKKKKKKKvvK..",
    "..KxwKKKKKKxwKKwwKKKKKKvvK..",
    "...KxwKKKKxwwKKwwvKKKKvvK...",
    "....KwwwwwwwwwwwvvvvvvvK....",
    ".....KwwwwwKwvwvKvvvvvK.....",
    "....KkkvvwvvKKKKvvvvvKKK....",
    "....KkkkxvvvvvvvvvvwKKKK....",
    "....KkkkxxxxxxxxxxxxKKKK....",
    "...KKKkkxxxxxxxxxxxwKKKKK...",
    "....KkKxxxxxxxxxxxwwwKKK....",
    "....KKkKxxxxxxxxxwwwKKKK....",
    "....KKKKxxxxxxxxwwwwKKKK....",
    ".....KkkkkxxxwxwwwkkkkK.....",
    "....KkKKKKKxwwwwwkKKKKKK....",
    ".....KKKKKwwwwwwwwKKKKK.....",
};
inline constexpr AnimalInks kPandaInks = with_fur({40, 40, 50}, {70, 70, 84}, {110, 110, 126}, {150, 150, 166});
DRAWING_CHECK(kPanda, kPandaInks.table);

// The name, as the title and the end of a game write it, in capitals; the drawing; the middle of each eye in it, the
// first column and the first row being 0; whether the eyes need a white square behind them, on dark fur.
struct Eye {
  int x, y;
};
struct Animal {
  const char *name;
  Drawing body;
  Inks inks;
  Eye eyes[2];
  bool dark_eyes;
};
inline constexpr Animal kAnimals[] = {
    {"FOX", drawing(kFox), make_inks(kFoxInks.table), {{8, 11}, {19, 11}}, false},
    {"OWL", drawing(kOwl), make_inks(kOwlInks.table), {{8, 10}, {18, 10}}, false},
    {"FROG", drawing(kFrog), make_inks(kFrogInks.table), {{7, 7}, {19, 7}}, false},
    {"PANDA", drawing(kPanda), make_inks(kPandaInks.table), {{8, 11}, {19, 11}}, true},
};

// The eyes; behind those of a dark animal, and once it has lost.
inline constexpr Rgb kEye(20, 14, 30), kGlint(255, 255, 255), kEyeWhite(255, 255, 255), kEyeDull(120, 120, 130);

// ======================= the blocks =======================

// The two sides, left and right: the frame of the well, the grey lines it sends, the winner's name.
inline constexpr Rgb kSideColors[2] = {{240, 60, 60}, {70, 140, 255}};
// The frame of a well: it blinks in this colour when the pile is high; once it has lost.
inline constexpr Rgb kDanger(255, 40, 40), kLost(70, 66, 80);
// The gauge at the foot of a well, that counts the grey lines to come: it blinks between the two.
inline constexpr Rgb kGauge[2] = {{255, 150, 60}, {255, 60, 50}};

// The looks, in the order of the option `blocks`: gems, neon, candy, wood. The inside of the well, one cell out of two
// (the others are lighter); then the colours of the pieces, ours: the bar, the square, the T, the two bent pieces that
// climb to the right then to the left, the two with a corner to the left then to the right, and last the grey lines.
struct Look {
  Rgb well;
  Rgb cells[8];
};
inline constexpr Look kLooks[] = {
    {{14, 8, 34},
     {{250, 70, 90}, {70, 220, 250}, {250, 220, 70}, {70, 110, 250}, {250, 150, 50}, {80, 220, 110}, {190, 90, 250},
      {120, 116, 140}}},
    {{4, 6, 18},
     {{255, 50, 90}, {0, 240, 255}, {255, 236, 60}, {60, 100, 255}, {255, 140, 30}, {60, 255, 110}, {220, 60, 255},
      {110, 120, 150}}},
    {{70, 34, 74},
     {{255, 120, 140}, {130, 226, 250}, {255, 230, 120}, {130, 160, 255}, {255, 180, 110}, {150, 236, 150},
      {214, 150, 250}, {196, 180, 196}}},
    {{44, 26, 16},
     {{196, 80, 60}, {90, 170, 180}, {230, 190, 90}, {80, 110, 160}, {220, 140, 70}, {130, 160, 80}, {150, 100, 150},
      {150, 130, 110}}},
};

// ======================= the sceneries =======================

// In the order of the option `scene`: gems, neon, candy, wood.

// gems: a cave; its rock, dark and light, and the crystals.
struct CaveColors {
  Rgb rock[2];
  Rgb crystals[3];
};
inline constexpr CaveColors kCave = {
    {{30, 12, 60}, {96, 40, 130}},
    {{90, 220, 250}, {220, 110, 250}, {120, 140, 255}},
};

// neon: a town at night; the sky at the top and at the foot, the houses far away and near, the light of the windows.
struct TownColors {
  Rgb sky[2];
  Rgb houses[2];
  Rgb windows[3];
};
inline constexpr TownColors kTown = {
    {{10, 6, 40}, {120, 20, 110}},
    {{26, 14, 66}, {12, 8, 34}},
    {{255, 210, 110}, {80, 220, 255}, {255, 90, 200}},
};

// candy: hills of cream; the sky at the top and at the foot, the clouds, the icing on the hills, the hills under it and
// deeper, the sticks, the white of the lollipops and their colours.
struct SweetsColors {
  Rgb sky[2];
  Rgb cloud, icing;
  Rgb hill[2];
  Rgb stick, white;
  Rgb lollipops[3];
};
inline constexpr SweetsColors kSweets = {
    {{150, 200, 250}, {255, 206, 230}},
    {255, 246, 252},
    {255, 255, 255},
    {{250, 150, 190}, {210, 90, 150}},
    {250, 250, 250},
    {255, 250, 250},
    {{250, 80, 110}, {100, 200, 250}, {255, 200, 70}},
};

// wood: a nursery; the wallpaper, one pixel out of two of each colour, its stripes, the heart of its flowers, their
// petals; the edge of the table, its wood, light and dark.
struct NurseryColors {
  Rgb paper[2];
  Rgb stripe, heart, petals;
  Rgb edge;
  Rgb table[2];
};
inline constexpr NurseryColors kNursery = {
    {{176, 204, 196}, {163, 194, 187}},
    {150, 176, 170},
    {226, 150, 110},
    {250, 226, 170},
    {240, 226, 200},
    {{170, 112, 60}, {120, 74, 38}},
};

// ======================= what is written, what shines =======================

inline constexpr Rgb kNight(8, 4, 20);      // behind the words, and over the scenery beside the wells
inline constexpr Rgb kWordEdge(16, 10, 24);  // around the letters
inline constexpr Rgb kShadow(6, 4, 16);      // under the animals
inline constexpr Rgb kTitle(255, 240, 200), kReady(255, 255, 255), kGo(130, 255, 120), kWins(255, 255, 255);
inline constexpr Rgb kWhite(255, 255, 255);  // the sparks, the lines that go
inline constexpr Rgb kBlow(255, 230, 120);   // the ring when grey lines arrive
inline constexpr Rgb kConfetti[] = {{240, 60, 60}, {70, 140, 255}, {80, 220, 100}, {255, 204, 50}, {255, 110, 200}};

}  // namespace blocks
}  // namespace megazillo
