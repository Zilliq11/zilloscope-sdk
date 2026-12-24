#pragma once
// The drawings of the storm effect (storm.cpp) and its colours: the cat at the window, cars, a bus, somebody under an
// umbrella, a boat, the neon signs, the moods. No code of the effect here. To change a drawing, change its letters: one
// letter per pixel, '.' transparent, every row of a drawing of the same length. To change a colour, change it in the
// tables. The build stops, and names the drawing, when something does not fit. All drawn for this display.
#include "drawing.h"

namespace megazillo {
namespace storm {

using zilloscope::Rgb;

// ======================= the moods: a round each, in turn =======================

// The city, at the window and in the street.
struct Mood {
  Rgb high, low;            // the sky, at the top and over the roofs
  Rgb far_wall, near_wall;  // the houses
};
inline constexpr Mood kMoods[] = {
    {{10, 10, 34}, {70, 40, 86}, {24, 24, 46}, {16, 16, 32}},    // violet
    {{6, 16, 34}, {30, 72, 96}, {18, 30, 48}, {10, 18, 32}},     // blue green
    {{16, 10, 26}, {104, 52, 56}, {34, 24, 42}, {22, 16, 30}},   // rust
};

// The sea.
struct SeaMood {
  Rgb high, low;  // the sky, at the top and over the waves
  Rgb sea;
};
inline constexpr SeaMood kSeaMoods[] = {
    {{10, 12, 30}, {44, 58, 92}, {18, 40, 66}},   // blue
    {{14, 10, 28}, {84, 56, 92}, {30, 30, 66}},   // violet
    {{6, 18, 24}, {40, 88, 92}, {10, 52, 60}},    // green
};

constexpr int kMoodCount = int(sizeof(kMoods) / sizeof(kMoods[0]));
static_assert(kMoodCount == int(sizeof(kSeaMoods) / sizeof(kSeaMoods[0])), "as many moods at sea as in the city");

// ======================= the neon signs =======================

// What they say: 3 to 7 capitals or digits (the letters of pen.h). Six of them hang at once, every fifth one of this
// list from any of them on: a list whose length is a multiple of 5, or under 6, would hang the same one twice.
inline constexpr const char *kSigns[] = {"HOTEL", "BAR",  "NOODLES", "24H",  "RADIO", "PIZZA",
                                         "CINEMA", "JAZZ", "TEA",     "OPEN", "DISCO", "BOOKS"};
// Their colours; the umbrellas take them too.
inline constexpr Rgb kNeons[] = {
    {255, 60, 130},   // pink
    {70, 210, 255},   // blue
    {255, 170, 50},   // orange
    {130, 255, 120},  // green
    {190, 110, 255},  // violet
    {255, 80, 60},    // red
};

constexpr int kSignCount = int(sizeof(kSigns) / sizeof(kSigns[0]));
constexpr int kNeonCount = int(sizeof(kNeons) / sizeof(kNeons[0]));
static_assert(kSignCount > 5 && kSignCount % 5 != 0, "two signs of a street would say the same");

// ======================= at the window: the cat =======================

inline constexpr Ink kCatInks[] = {
    // its coat, dark to light: lit from the left
    {'a', {10, 9, 16}},
    {'b', {20, 18, 30}},
    {'c', {34, 32, 50}},
    // its collar, and the bell
    {'r', {190, 40, 50}},
    {'y', {250, 200, 70}},
};

// Its head, from behind: it turns one or two pixels to follow a drop, apart from the body. The light of the city runs
// along the edges, left and above: drawn by the effect, over the letters there.
inline constexpr const char *kCatHead[] = {
    "........................",
    "......c...........c.....",
    "......bb.........bb.....",
    "......bbb.......bbb.....",
    "......bbbb..b..bbbb.....",
    "......bababacababab.....",
    "......ababccccbbaba.....",
    ".....abacccccccbbaba....",
    "......ccccccccbbbba.....",
    "......cccccccbbbbaa.....",
    "......bcbcbcbbbbaaa.....",
    "......bbcbbbbbbaaaa.....",
    ".......bbbbbabaaaa......",
    ".......cbabaaaaaaa......",
};
DRAWING_CHECK(kCatHead, kCatInks);

// Its body, sitting on the sill. The tail is drawn by the effect: it moves.
inline constexpr const char *kCatBody[] = {
    "......cccrrrrrrabba.....",
    "......ccccccybcbbaa.....",
    "......bcccccbcbbaaa.....",
    ".....ccbcbcbbbbabaaa....",
    ".....cbbbbbbbbabaaab....",
    "....cccbbbbbbaaaaabaa...",
    "....ccccababaaaaabbba...",
    "....cccccaaaaaaabbbaa...",
    "...bbcccccbcacbbbbaaaa..",
    "....cbcbcbcbcbbbbabaa...",
    "....bcbcbcbbbbbbabaaa...",
    "....bbbbbbbbbbbabaaaa...",
    ".....bbbbbbbabaaaaaa....",
    ".....ababababaaaaaaa....",
    "......ababaaaaaaaaa.....",
    "........aaaaaaaaa.......",
};
DRAWING_CHECK(kCatBody, kCatInks);

// ======================= in the street =======================

inline constexpr Ink kCarInks[] = {
    // the paint, dark to light: another one for each vehicle (kPaints, and lighter); the first one here
    {'P', {150, 20, 30}},
    {'Q', {210, 28, 42}},
    {'R', {224, 96, 106}},
    // tyres, their metal and the line along the bus
    {'K', {14, 12, 20}},
    {'w', {170, 176, 190}},
    // the windows of the car, dark and light; those of the bus, lit
    {'g', {60, 90, 130}},
    {'h', {140, 180, 220}},
    {'z', {255, 224, 150}},
    // lamps: in front, at the back
    {'y', {255, 250, 200}},
    {'e', {255, 50, 40}},
};
// The darkest of the paint, for P; Q and R are made from it.
inline constexpr Rgb kPaints[] = {
    {150, 20, 30},   // red
    {30, 60, 160},   // blue
    {180, 130, 20},  // yellow
    {60, 64, 80},    // grey
    {20, 110, 90},   // green
};
constexpr int kPaintCount = int(sizeof(kPaints) / sizeof(kPaints[0]));

// A car, its nose to the right.
inline constexpr const char *kCar[] = {
    "..........................",
    "........RQRQRQRQRQ........",
    ".......QQhghghghgQQ.......",
    "......QQggggggggggQQ......",
    ".....QQQQQQQQQQQQQQQQ.....",
    "ePQPQPQPQPQPQPQPQPQPQPQPyy",
    "eQPQPQKQPQPQPQPQPQPQKQPQyy",
    ".PQPQKKKQPQPQPQPQPQKKKQPQP",
    "....KKwKK.........KKwKK...",
    ".....KKK...........KKK....",
};
DRAWING_CHECK(kCar, kCarInks);

// A bus, its nose to the right.
inline constexpr const char *kBus[] = {
    "............................................",
    ".RRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRR.",
    "RQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQ",
    "RQzzzzzQQzzzzzQQzzzzzQQzzzzzQQzzzzzQQzzzzzQP",
    "RQzzzzzQQzzzzzQQzzzzzQQzzzzzQQzzzzzQQzzzzzQP",
    "RQzzzzzQQzzzzzQQzzzzzQQzzzzzQQzzzzzQQzzzzzQP",
    "RQzzzzzQQzzzzzQQzzzzzQQzzzzzQQzzzzzQQzzzzzQP",
    "RwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwP",
    "RQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQP",
    "RQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQyy",
    "eQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQyy",
    "eQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQP",
    "QQQQQQQQKKKQQQQQQQQQQQQQQQQQQQQQQKKKQQQQQQQP",
    ".PPPPPPKKKKKPPPPPPPPPPPPPPPPPPPPKKKKKPPPPPP.",
    ".......KKwKK....................KKwKK.......",
    ".......KKKKK....................KKKKK.......",
    "........KKK......................KKK........",
};
DRAWING_CHECK(kBus, kCarInks);

inline constexpr Ink kWalkerInks[] = {
    // the umbrella and its top: another colour for each passer-by (kNeons); the first one here
    {'U', {191, 45, 98}},
    {'V', {255, 138, 180}},
    // its stick
    {'s', {150, 150, 170}},
    // face, coat, legs, shoes
    {'h', {240, 190, 150}},
    {'c', {60, 64, 96}},
    {'l', {40, 40, 66}},
    {'k', {20, 18, 30}},
};

// Somebody under an umbrella who walks to the right, the feet apart.
inline constexpr const char *kWalkerApart[] = {
    "...UUU...",
    ".UUUUUUU.",
    "UUUVUUUUU",
    "U...s...U",
    "...hhs...",
    "...hhs...",
    "..cccs...",
    "..ccccc..",
    "..ccc....",
    "..ccc....",
    "..l.l....",
    ".l...l...",
    ".k...k...",
};
DRAWING_CHECK(kWalkerApart, kWalkerInks);

// The same, the feet together.
inline constexpr const char *kWalkerTogether[] = {
    "...UUU...",
    ".UUUUUUU.",
    "UUUVUUUUU",
    "U...s...U",
    "...hhs...",
    "...hhs...",
    "..cccs...",
    "..ccccc..",
    "..ccc....",
    "..ccc....",
    "...ll....",
    "...ll....",
    "...kk....",
};
DRAWING_CHECK(kWalkerTogether, kWalkerInks);

// ======================= at sea: the boat =======================

inline constexpr Ink kBoatInks[] = {
    // outlines
    {'K', {12, 10, 20}},
    // the hull, dark to light: under the water line, and above it
    {'p', {90, 20, 26}},
    {'q', {160, 40, 40}},
    // the rail, the wheelhouse
    {'w', {240, 236, 226}},
    {'x', {220, 222, 230}},
    {'y', {250, 250, 255}},
    // the lamps, the funnel
    {'L', {255, 226, 130}},
    {'e', {230, 120, 40}},
};

// A fishing boat, its bow to the right. The sea pitches it.
inline constexpr const char *kBoat[] = {
    "............KKKK........K.........",
    "...........KeeeeK......KLK........",
    "...........KKKKKK......KKK........",
    "...........KeeeeK......KKK........",
    "...........KeeeeK......KKK........",
    "........KKKKeeeeKKK....KKK........",
    ".......KyyyyyyyyyyxK...KKK........",
    ".......KyxyxyxyxyxxK...KKK........",
    ".......KyyLLLyxLLLxK...KKK........",
    ".......KyxLLLxyLLLxK...KKK........",
    ".......KyyxyxyxyxyxK...KKK.......K",
    ".......KyxyxyxyxyxxKKKKKKKKKKKKKKq",
    ".KKKKKKKxxxxxxxxxxxqqqqqqqqqqqqqqq",
    "KqwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwK",
    ".KqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqK",
    ".KqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqK.",
    "..KqqqqqqqqqqqqqqqqqqqqqqqqqqqqqK.",
    "...KqqqqqqqqqqqqqqqqqqqqqqqqqqqK..",
    "....KqqqqqqqqqqqqqqqqqqqqqqqqqqK..",
    "....KpqpqpqpqpqpqpqpqpqpqpqpqpK...",
    ".....KKKKKKKKKKKKKKKKKKKKKKKKK....",
    "..................................",
};
DRAWING_CHECK(kBoat, kBoatInks);

}  // namespace storm
}  // namespace megazillo
