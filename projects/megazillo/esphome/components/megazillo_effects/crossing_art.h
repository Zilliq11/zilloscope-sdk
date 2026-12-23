#pragma once
// The drawings of the crossing effect (crossing.cpp) and the colours of its places: vehicles, what floats, the
// animals. No code of the game here. To change a drawing, change its letters: one letter per pixel, '.' transparent,
// every row of a drawing of the same length. To change a colour, change it in the tables. The build stops, and names
// the drawing, when something does not fit. All drawn for this display.
//
// The LENGTH of a vehicle or of what floats counts in the game, and so do the lists of a place (what drives and what
// floats there): after a change of those, the rounds are to be chosen again (crossing_draws.h says how, and
// tools/run_tests.py says when). Colours, letters and animals change nothing there.
#include "drawing.h"

namespace megazillo {
namespace crossing {

using zilloscope::Rgb;

// ======================= vehicles and what floats: their colours =======================

inline constexpr Ink kRideInks[] = {
    // the paint, dark to light: another one for each vehicle (kPaints); these stand for all of them here
    {'P', {150, 20, 30}},
    {'Q', {226, 50, 50}},
    {'R', {255, 120, 100}},
    // tyres, what is dark in an engine, its metal
    {'T', {24, 22, 30}},
    {'U', {80, 82, 96}},
    {'V', {150, 156, 170}},
    {'W', {250, 250, 250}},
    // windows, dark to light
    {'G', {24, 38, 66}},
    {'H', {60, 100, 150}},
    {'I', {150, 206, 240}},
    // lamps: in front, at the back
    {'Y', {255, 240, 150}},
    {'e', {255, 40, 30}},
    // trailers and roofs, dark to light
    {'v', {150, 152, 164}},
    {'w', {196, 198, 208}},
    {'x', {236, 236, 240}},
    // wood, dark to light; u: a deck
    {'l', {70, 40, 22}},
    {'m', {112, 68, 36}},
    {'n', {152, 98, 54}},
    {'o', {196, 140, 86}},
    {'u', {90, 64, 44}},
    // leaves, dark to light, and a flower
    {'j', {20, 100, 50}},
    {'k', {40, 150, 70}},
    {'h', {110, 200, 90}},
    {'f', {250, 150, 190}},
    {'F', {255, 220, 236}},
    // the crocodile's hide (its light is h), its eye
    {'c', {40, 86, 40}},
    {'d', {78, 134, 58}},
    {'K', {16, 12, 24}},
    // ice: a crack, its edge in the water
    {'S', {180, 214, 236}},
    {'B', {110, 160, 200}},
};

struct Paint {
  Rgb dark, plain, light;
};
inline constexpr Paint kPaints[] = {
    {{150, 20, 30}, {226, 50, 50}, {255, 120, 100}},     // red
    {{20, 60, 150}, {50, 110, 230}, {120, 176, 255}},    // blue
    {{170, 110, 0}, {250, 190, 30}, {255, 232, 110}},    // yellow: every taxi, every plough
    {{20, 100, 60}, {50, 170, 100}, {130, 230, 150}},    // green
    {{120, 124, 140}, {200, 204, 216}, {246, 248, 252}}, // white
    {{110, 40, 130}, {180, 80, 200}, {230, 150, 246}},   // purple
};
inline constexpr int kPaintCount = int(sizeof(kPaints) / sizeof(kPaints[0]));
inline constexpr int kYellow = 2;

constexpr Inks painted(const Paint &paint) {
  const Ink own[] = {{'P', paint.dark}, {'Q', paint.plain}, {'R', paint.light}};
  return change_inks(make_inks(kRideInks), own);
}
inline constexpr Inks kRideColors[kPaintCount] = {painted(kPaints[0]), painted(kPaints[1]), painted(kPaints[2]),
                                                  painted(kPaints[3]), painted(kPaints[4]), painted(kPaints[5])};

// ======================= vehicles and what floats: seen from above, their front to the right =======================
// A lane is 12 pixels wide: ten for the drawing, one on each side.

// A car.
inline constexpr const char *const kCar[] = {
    "...TTTT.....TTTT..",
    "eRRRRRGGGGGGRRRRRY",
    "eRRIHRRRRRRRIHRRRY",
    "RRRIHRRRRRRRIGRRRR",
    "QRQIGRRRRRRRIGQRQR",
    "QQQIGRRRRRRRIGQQQQ",
    "PQPIGRRRRRRRHGPQPQ",
    "ePPGGPQQQQQQHGPPPY",
    "ePPPPPGGGGGGPPPPPY",
    "...TTTT.....TTTT..",
};
DRAWING_CHECK(kCar, kRideInks);

// A taxi, a sign on its roof.
inline constexpr const char *const kTaxi[] = {
    "...TTTT.....TTTT..",
    "eRRRRRGGGGGGRRRRRY",
    "eRRIHRRRRRRRIHRRRY",
    "RRRIHRRRWWWWIGRRRR",
    "QRQIGRRRWTTWIGQRQR",
    "QQQIGRRRWTTWIGQQQQ",
    "PQPIGRRRWWWWHGPQPQ",
    "ePPGGPQQQQQQHGPPPY",
    "ePPPPPGGGGGGPPPPPY",
    "...TTTT.....TTTT..",
};
DRAWING_CHECK(kTaxi, kRideInks);

// A truck: its trailer keeps one colour, its cab takes the paint.
inline constexpr const char *const kTruck[] = {
    "xxxxxxxxxxxxxxxxxxxxxxw...TTTT..",
    "ewwwwwwwwwwwwwwwwwwwwww..RRRRRRY",
    "ewwwwwwwwwwwwwwwwwwwwwv.RQQQIHQY",
    "xwwwwwwwwwwwwwwwwwwwwwv.RQQQIGQP",
    "xwwwwwwwwwwwwwwwwwwwwwv.RQQQIGQP",
    "xwwwwwwwwwwwwwwwwwwwwwv.RQQQIGQP",
    "xwwwwwwwwwwwwwwwwwwwwwv.QQQQHGQP",
    "ewwwwwwwwwwwwwwwwwwwwwv.RQQQHGQY",
    "ewwwwwwwwwwwwwwwwwwwwwv..PPPPPPY",
    "wvvvvvvvvvvvvvvvvvvvvvv...TTTT..",
};
DRAWING_CHECK(kTruck, kRideInks);

// A bus.
inline constexpr const char *const kBus[] = {
    ".RRRRRRRRRRRRRRRRRRRRRRRRRRRR.",
    "eRRRRRRRRRRRRRRRRRRRRRRRRRRRRY",
    "eRRRRRRRRRRRRRRRRRRRRRRRRRRRHY",
    "RRRxxxxxxxxxxxxxxxxxxxxxxxxRHR",
    "QRRxxxwxxxxxxwxxxxxxwxxxxxRRHR",
    "QQRxwvvxxxxwvvxxxxwvvxxxxxRQHQ",
    "QQxxxxxxxxxxxxxxxxxxxxxxxxRQHQ",
    "ePQRRRRRRRRRRRRRRRRRRRRRRRQPHY",
    "ePPPPPPPPPPPPPPPPPPPPPPPPPPPPY",
    ".PPPPPPPPPPPPPPPPPPPPPPPPPPPP.",
};
DRAWING_CHECK(kBus, kRideInks);

// A tractor, its engine in front.
inline constexpr const char *const kTractor[] = {
    ".UUUUUUUT..........",
    ".UUTUTUTT.....TTTT.",
    ".UTRRRRRRR.........",
    "..RRIIIIHRRRRRRRRRY",
    "..RRIHHHGRQRRRRRRRR",
    "..RRIHHHGRQQRQRQRQR",
    "..RRGGGGGRQQPQPQPQP",
    ".URRRRRRRRQPPPPPPPY",
    ".UTQQQQQQQ....TTTT.",
    ".TTTTTTTT..........",
};
DRAWING_CHECK(kTractor, kRideInks);

// A snow plough, its blade in front.
inline constexpr const char *const kPlough[] = {
    "...TTTT......TTTT..WWV",
    "eRRRRRRRRRRRRRRRRY.WVU",
    "eRUUUUUUUURRRRIHRY.WVV",
    "RRUTUTUTUTRRRRIGRR.WVU",
    "QRUUTUTUTTQRQRIGQR.WVU",
    "QQUTUTUTUTQQQQIGQQ.WVU",
    "PQUUTUTUTTPQPQHGPQ.WVU",
    "ePTTTTTTTTPPPPHGPY.VVU",
    "ePPPPPPPPPPPPPPPPY.WVU",
    "...TTTT......TTTT..UUU",
};
DRAWING_CHECK(kPlough, kRideInks);

// The engine of a train.
inline constexpr const char *const kEngine[] = {
    "..........................",
    "..RRRRRRRRRRRRRRRRRRRRRR..",
    ".RRRRRRRUUTRRRRRRRRRRIHRR.",
    "RRRRRRRRUTTRRRRRRRRRRIHRRR",
    "QRQxxxxxUUTxxxxxxxxxQIGRQY",
    "QQQxxxxxUTTxxxxxxxxxQIGQQY",
    "PQPQPQPQUUTQPQPQPQPQPIGQPQ",
    ".PPPPPPPTTTPPPPPPPPPPGGPP.",
    "..PPPPPPPPPPPPPPPPPPPPPP..",
    "..........................",
};
DRAWING_CHECK(kEngine, kRideInks);

// A wagon, and its coupling: the next one is right behind.
inline constexpr const char *const kWagon[] = {
    "..........................",
    "RRRRRRRRRRRRRRRRRRRRRRRRR.",
    "RRRRRRRRRRRRRRRRRRRRRRRRR.",
    "RRxxwRRRxxwRRRxxwRRRxxwRR.",
    "QRxwvRQRxwvRQRxwvRQRxwvRQ.",
    "QQxwvQQQxwvQQQxwvQQQxwvQQT",
    "PQvvvQPQvvvQPQvvvQPQvvvQP.",
    "PPPPPPPPPPPPPPPPPPPPPPPPP.",
    "PPPPPPPPPPPPPPPPPPPPPPPPP.",
    "..........................",
};
DRAWING_CHECK(kWagon, kRideInks);

// A short log.
inline constexpr const char *const kLog2[] = {
    "........................",
    ".oooommmooooooooooooooo.",
    "ooooooooollloooooooooooo",
    "ooonoooooooooooooooooooo",
    "ooonnnnnnnnnnnnnnnnmmmmm",
    "ooonnmlllllmnmnmnmnmnmnm",
    "nonnmmmmmmmmllllmmmmmmmm",
    "mnnlmlmlmlmlmlmlmmmmmlml",
    ".llllllllllllllllllllll.",
    "........................",
};
DRAWING_CHECK(kLog2, kRideInks);

// A log.
inline constexpr const char *const kLog3[] = {
    "....................................",
    ".ooooommmooooooooooooooooollllooooo.",
    "ooooooooooooooooooooooooooollloooooo",
    "ooonooooooooooooooommmoooooooooooooo",
    "ooonnnnnnnnnnnnnnnnnmmmmmnnnnnnnnnnn",
    "ooonnmnmnmnmlllllmnmnmnmnmnmnmnmnmnm",
    "nonnmmmmmmmmmllllmmmmmmmmmmmmmmmmmmm",
    "mnnlmmmmmlmlmlmlmlmlmlmlmlmlmlmlmlml",
    ".llllllllllllllllllllllllllllllllll.",
    "....................................",
};
DRAWING_CHECK(kLog3, kRideInks);

// A long log.
inline constexpr const char *const kLog4[] = {
    "................................................",
    ".oooooommmooooolllloooooooooooooooooooooooooooo.",
    "oooooooooooooooooooooooooooolllooooommmmoooooooo",
    "ooonoooommmooooooooooooooooooooooooooooooooooooo",
    "ooonnnnnnnnnnnnnnnnnnmmmmmnnnlllnnnnnnnnnnnnnnnn",
    "ooonnmnmnmnmnmnmnmnmnmnmnmnmnmnmnmnmnmnmnmlllllm",
    "nonnmmmmmmmmmmllllmmmmmmmmmmmmmmmmmmmmmmmmmmmmmm",
    "mnnlmlmlmlmlmlmlmlmlmlmlmlmlmlmlmlmmmmmlmlmlllll",
    ".llllllllllllllllllllllllllllllllllllllllllllll.",
    "................................................",
};
DRAWING_CHECK(kLog4, kRideInks);

// A water lily: they come in twos and threes, one pixel apart.
inline constexpr const char *const kPad[] = {
    "...hhhk...",
    ".hhhhhhkk.",
    ".hhjhhkkk.",
    "hhhFFkkkk.",
    "kjjFfkk...",
    "kkhkjkk...",
    "kkkjkkkkj.",
    ".kkjkkkjj.",
    ".kjkjjjjj.",
    "...jjjj...",
};
DRAWING_CHECK(kPad, kRideInks);

// A crocodile, its jaws in front. It bites nobody.
inline constexpr const char *const kCroc[] = {
    "..............hhd.................",
    "..........hhhhhhhdhdd.....W.W.W.W.",
    ".........hhhhhhhhhddddhhYKhhhhhhh.",
    ".......chhhhhhhdhddddhhhhhhhhhhhhh",
    "....cdccdhchdcdhcddcdhdhdhdhdhdhdh",
    "dcdcdcddcdhchdcddcddccdcdcdcdcdcdc",
    "....ccccddddddddddddccccccccccccc.",
    ".........ddddddddccccc..YKW.W.W.W.",
    "..........cdcdccccccc.............",
    "..............ccc.................",
};
DRAWING_CHECK(kCroc, kRideInks);

// A barge, a crate on it that takes the paint.
inline constexpr const char *const kBarge[] = {
    "........................m.....",
    "mmmmmmmmmmmmmmmmmmmmmmmmmm....",
    "mmvRRRRRQvuvvuvvuvvvvvmmmmm...",
    "mmvRQQQQQvuvvuvvuvvvvummmmmm..",
    "mmvRQQQQPvuvvuvvuvvvvummmmmmm.",
    "mmvRQQQQPvuvvuvvuvvvvummmmmmm.",
    "mmvRQQQQPvuvvuvvuvvvvummmmmm..",
    "mmvPPPPPPuuuuuuuuuuuuummmmm...",
    "lmlmlmlmlmlmlmlmlmlmlmlmlm....",
    "..............................",
};
DRAWING_CHECK(kBarge, kRideInks);

// A floe.
inline constexpr const char *const kFloe2[] = {
    "....WW................",
    "...WWWWWWWWWWWWW......",
    "..WWWWWWWSWWWWWWWW....",
    ".WWWWWWWWWSWWWWWWWWW..",
    "..WWWWWWWWWSWWWWWWWWWW",
    "...WWWWWWWWSWWWWWWWWWW",
    "....WWWWWWWWSWWWWWWWW.",
    ".....WWWWWWWWWWWWWWWW.",
    "......WWWWWWWWWWWWWW..",
    ".......BBBBBBBBBBBB...",
};
DRAWING_CHECK(kFloe2, kRideInks);

// A large floe.
inline constexpr const char *const kFloe3[] = {
    ".......W.........................",
    ".....WWWWWWWWWWWWWWWWWWW.........",
    "...WWWWWWWWWWSWWWWWWWWWWWWW......",
    ".WWWWWWWWWWWWWSWWWWWWWWWWWWWWW...",
    "..WWWWWWWWWWWWWSSWWWWWWWWWWWWWWWW",
    "....WWWWWWWWWWWWWSWWWWWWWWWWWWWW.",
    ".....WWWWWWWWWWWWWSWWWWWWWWWWWWW.",
    ".......WWWWWWWWWWWWWWWWWWWWWWWW..",
    "........WWWWWWWWWWWWWWWWWWWWWW...",
    "..........BBBBBBBBBBBBBBBBBBB....",
};
DRAWING_CHECK(kFloe3, kRideInks);

// Every one of them, under the name that the places give it.
enum Ride : uint8_t {
  CAR, TAXI, TRUCK, BUS, TRACTOR, PLOUGH, ENGINE, WAGON,
  LOG2, LOG3, LOG4, PAD, CROC, BARGE, FLOE2, FLOE3
};
inline constexpr Drawing kRides[] = {
    drawing(kCar),    drawing(kTaxi),  drawing(kTruck), drawing(kBus),  drawing(kTractor), drawing(kPlough),
    drawing(kEngine), drawing(kWagon), drawing(kLog2),  drawing(kLog3), drawing(kLog4),    drawing(kPad),
    drawing(kCroc),   drawing(kBarge), drawing(kFloe2), drawing(kFloe3),
};
inline constexpr int kRideCount = int(sizeof(kRides) / sizeof(kRides[0]));
static_assert(kRideCount == FLOE3 + 1, "a drawing for each name");

// ======================= the animals =======================
// Seen from the side, 12 x 12, going to the right; turned over when they go back. The shadow under them is the code's.

inline constexpr Ink kFrogInks[] = {
    {'K', {20, 14, 28}},
    {'W', {255, 255, 255}},
    {'a', {20, 96, 40}},
    {'b', {40, 150, 60}},
    {'c', {90, 206, 80}},
    {'d', {170, 244, 120}},
    {'x', {236, 244, 190}},
};
inline constexpr Ink kRabbitInks[] = {
    {'K', {20, 14, 28}},
    {'p', {250, 150, 170}},
    {'v', {150, 140, 150}},
    {'w', {206, 198, 204}},
    {'x', {250, 246, 250}},
};
inline constexpr Ink kHenInks[] = {
    {'K', {20, 14, 28}},
    {'O', {240, 130, 20}},
    {'Y', {255, 190, 40}},
    {'r', {200, 20, 30}},
    {'R', {250, 60, 60}},
    {'v', {190, 176, 160}},
    {'w', {226, 214, 200}},
    {'x', {250, 248, 244}},
};
inline constexpr Ink kHedgehogInks[] = {
    {'K', {20, 14, 28}},
    {'n', {58, 38, 30}},
    {'o', {96, 64, 46}},
    {'p', {136, 96, 66}},
    {'q', {196, 154, 110}},
    {'t', {150, 104, 66}},
    {'u', {206, 160, 112}},
    {'v', {240, 204, 160}},
};
inline constexpr Ink kDuckInks[] = {
    {'K', {20, 14, 28}},
    {'O', {240, 130, 20}},
    {'Y', {255, 190, 40}},
    {'a', {8, 80, 60}},
    {'b', {16, 130, 90}},
    {'c', {50, 190, 130}},
    {'n', {84, 56, 40}},
    {'o', {120, 84, 58}},
    {'p', {160, 118, 84}},
    {'q', {200, 160, 120}},
    {'v', {130, 130, 146}},
    {'w', {170, 172, 186}},
    {'x', {250, 248, 244}},
};

// The frog, on its feet.
inline constexpr const char *const kFrog[] = {
    "........K...",
    ".......KdK..",
    "......KddKK.",
    "......KWdWcK",
    "...KKKddddcK",
    "..Kddddcdccb",
    ".KddddccbbbK",
    ".KdcdxxbbbK.",
    "KcbcxxxxxxK.",
    "cccbbxxxxxK.",
    "KbabaaKbaaK.",
    ".KKKKK.KaK..",
};
DRAWING_CHECK(kFrog, kFrogInks);

// The frog, in a jump.
inline constexpr const char *const kFrogJumping[] = {
    "........K...",
    ".......KdK..",
    "......KddKK.",
    "......KWdWcK",
    "...KKKddddcK",
    "..Kddddcdccb",
    ".KddddccbbbK",
    "KbdcdxxbbbK.",
    "bbbcxxxxxxK.",
    "bbabbxxxxxK.",
    "aaKKKKKKbbK.",
    "KK......KaK.",
};
DRAWING_CHECK(kFrogJumping, kFrogInks);

// The rabbit, on its feet.
inline constexpr const char *const kRabbit[] = {
    ".....KK.KK..",
    "....KxvKxvK.",
    "....KxvKpvK.",
    "....KwvKpvK.",
    "...KKKKxxxxK",
    ".KKxxxxxxKxw",
    "Kxxxxxxxxxwp",
    "xxxxxxxwxwwK",
    "KxxxxxwwvKK.",
    ".KwwwvvvwK..",
    "KwwvvvvwvvK.",
    ".KKvvKKKvK..",
};
DRAWING_CHECK(kRabbit, kRabbitInks);

// The rabbit, in a jump.
inline constexpr const char *const kRabbitJumping[] = {
    "............",
    "........KK..",
    ".....KKKpvK.",
    "....KxvKpvK.",
    "...KKxvxxxxK",
    ".KKxxxxxxKxw",
    "Kxxxxxxxxxwp",
    "xxxxxxxwxwwK",
    "KxxxxxwwvKK.",
    "KwwwwvvvwwwK",
    "vwvvvvvKvvvK",
    "KKKKKKK.KKK.",
};
DRAWING_CHECK(kRabbitJumping, kRabbitInks);

// The hen, on its feet.
inline constexpr const char *const kHen[] = {
    ".......KrRK.",
    ".......KKKK.",
    "KKK...KxxxwK",
    "xxxKKKKxxKxK",
    "xxwxxxxxxxYY",
    "xwxxxxxxxwwK",
    "KvxwwwvxwwrK",
    "KxwwwvvwwvK.",
    ".KxwvvvwvvK.",
    ".KwwwvwvvK..",
    "..KKvOvOK...",
    "....KKKK....",
};
DRAWING_CHECK(kHen, kHenInks);

// The hen, in a jump.
inline constexpr const char *const kHenJumping[] = {
    ".......KrRK.",
    ".......KKKK.",
    "KKKKKKKxxxwK",
    "xxxxxwKxxKxK",
    "xxxxwwwxxxYY",
    "xwwwwwxxxwwK",
    "KvxxxxxxwwrK",
    "KxxxxxxwwvK.",
    ".KxxxxxwvvK.",
    ".KwwwvwvvK..",
    "..KKvOvOK...",
    "....KKKK....",
};
DRAWING_CHECK(kHenJumping, kHenInks);

// The hedgehog, on its feet.
inline constexpr const char *const kHedgehog[] = {
    "............",
    "..K.K.K.....",
    ".KnKnKnKK...",
    ".KqqqqqpnKK.",
    "KnqqqqnpnonK",
    "KqnqqnqqqoK.",
    "nqqnpnppoouK",
    "KpqqqpqonKvt",
    "KpononqonnuK",
    ".Koooqnnnttt",
    "..KntunutKKK",
    "...KKKKKK...",
};
DRAWING_CHECK(kHedgehog, kHedgehogInks);

// The hedgehog, in a jump.
inline constexpr const char *const kHedgehogJumping[] = {
    "............",
    "..K.K.K.....",
    ".KnKnKnKK...",
    ".KqqqqqpnKK.",
    "KnqqqqnpnonK",
    "KqnqqnqqqoK.",
    "nqqnpnppoouK",
    "KpqqqpqonKvt",
    "KpononqonnuK",
    ".Koooqnnnttt",
    ".KtunnnntuKK",
    "..KKKKKKKK..",
};
DRAWING_CHECK(kHedgehogJumping, kHedgehogInks);

// The duck, on its feet.
inline constexpr const char *const kDuck[] = {
    "............",
    ".......KKKK.",
    "......KcccbK",
    "......KccKYK",
    ".K..KKKcbbYY",
    "KxKKqqqxaaaK",
    "xxqxxxwxxxK.",
    "xpxxxwwvonK.",
    "KppwvvvonnK.",
    ".KpopoonnnK.",
    "..KnnOOOOK..",
    "...KKKKKK...",
};
DRAWING_CHECK(kDuck, kDuckInks);

// The duck, in a jump.
inline constexpr const char *const kDuckJumping[] = {
    "............",
    ".......KKKK.",
    "......KcccbK",
    "..KKKKKccKYK",
    ".KwwwwKcbbYY",
    "KxwwwvvxaaaK",
    "xxqvvvwxxxK.",
    "xpxxxwwvonK.",
    "KppwvvvonnK.",
    ".KpopoonnnK.",
    "..KnnOOOOK..",
    "...KKKKKK...",
};
DRAWING_CHECK(kDuckJumping, kDuckInks);

struct Animal {
  Drawing sitting, jumping;
  Inks inks;
  Rgb dot;  // its colour in the row of dots
};
inline constexpr Animal kAnimals[] = {
    {drawing(kFrog), drawing(kFrogJumping), make_inks(kFrogInks), {110, 220, 90}},
    {drawing(kRabbit), drawing(kRabbitJumping), make_inks(kRabbitInks), {250, 246, 250}},
    {drawing(kHen), drawing(kHenJumping), make_inks(kHenInks), {255, 90, 80}},
    {drawing(kHedgehog), drawing(kHedgehogJumping), make_inks(kHedgehogInks), {200, 150, 100}},
    {drawing(kDuck), drawing(kDuckJumping), make_inks(kDuckInks), {60, 200, 140}},
};
inline constexpr int kAnimalCount = int(sizeof(kAnimals) / sizeof(kAnimals[0]));

// The heart that rises from who is home.
inline constexpr Ink kHeartInks[] = {{'r', {255, 80, 120}}};
inline constexpr const char *const kHeart[] = {
    "rr.rr",
    "rrrrr",
    ".rrr.",
    "..r..",
};
DRAWING_CHECK(kHeart, kHeartInks);

// ======================= the places =======================

enum class Tree : uint8_t { ROUND, LAMP, PALM, FIR };

// What drives or floats in a place: a name twice comes twice as often.
struct Names {
  int count;
  Ride of[5];
};

struct Place {
  const char *name;  // written over the first seconds of a round
  Rgb soil[2];       // in squares of two colours
  bool paved;        // slabs and their joints, instead of grass or snow
  int blooms;        // flowers here and there: how many colours
  Rgb bloom[3];
  Rgb road;
  bool lined;  // false: a track, with two ruts
  Rgb line;
  Rgb ballast;  // between the sleepers of the rails
  Rgb water, foam;
  Names cars, floats;
  int train;  // its paint, of kPaints
  Tree tree;
  bool night;  // headlights, and the glow of the lamps
  bool clouds, snow;
};

inline constexpr Place kPlaces[] = {
    {
        "THE COUNTRY",
        {{84, 148, 60}, {98, 164, 70}},                     // soil
        false,                                              // paved
        3,                                                  // blooms
        {{255, 220, 90}, {255, 250, 250}, {250, 130, 160}}, // bloom
        {78, 78, 88},                                       // road
        true,                                               // lined
        {226, 226, 216},                                    // line
        {130, 122, 116},                                    // ballast
        {34, 98, 176},                                      // water
        {80, 160, 220},                                     // foam
        {4, {CAR, TRACTOR, TRUCK, CAR}},                    // cars
        {4, {LOG2, LOG3, LOG4, PAD}},                       // floats
        0,                                                  // train: red
        Tree::ROUND,                                        // tree
        false,                                              // night
        true,                                               // clouds
        false,                                              // snow
    },
    {
        "THE CITY",
        {{66, 66, 92}, {74, 74, 102}},                      // soil
        true,                                               // paved
        0,                                                  // blooms
        {},                                                 // bloom
        {34, 34, 48},                                       // road
        true,                                               // lined
        {214, 180, 90},                                     // line
        {70, 68, 84},                                       // ballast
        {12, 26, 70},                                       // water
        {40, 70, 140},                                      // foam
        {5, {TAXI, CAR, BUS, CAR, TAXI}},                   // cars
        {3, {BARGE, BARGE, LOG3}},                          // floats
        4,                                                  // train: white
        Tree::LAMP,                                         // tree
        true,                                               // night
        false,                                              // clouds
        false,                                              // snow
    },
    {
        "THE JUNGLE",
        {{34, 104, 48}, {46, 124, 56}},                     // soil
        false,                                              // paved
        2,                                                  // blooms
        {{255, 110, 60}, {220, 90, 220}},                   // bloom
        {146, 104, 66},                                     // road
        false,                                              // lined
        {},                                                 // line
        {130, 122, 116},                                    // ballast
        {22, 92, 96},                                       // water
        {54, 150, 140},                                     // foam
        {3, {CAR, TRUCK, CAR}},                             // cars
        {5, {LOG3, CROC, PAD, LOG2, CROC}},                 // floats
        3,                                                  // train: green
        Tree::PALM,                                         // tree
        false,                                              // night
        false,                                              // clouds
        false,                                              // snow
    },
    {
        "THE SNOW",
        {{222, 232, 246}, {236, 242, 252}},                 // soil
        false,                                              // paved
        0,                                                  // blooms
        {},                                                 // bloom
        {112, 122, 144},                                    // road
        true,                                               // lined
        {236, 240, 250},                                    // line
        {130, 122, 116},                                    // ballast
        {26, 84, 150},                                      // water
        {70, 140, 200},                                     // foam
        {4, {PLOUGH, CAR, BUS, CAR}},                       // cars
        {3, {FLOE2, FLOE3, FLOE3}},                         // floats
        1,                                                  // train: blue
        Tree::FIR,                                          // tree
        false,                                              // night
        false,                                              // clouds
        true,                                               // snow
    },
};
inline constexpr int kPlaceCount = int(sizeof(kPlaces) / sizeof(kPlaces[0]));

// ======================= the other colours =======================

inline constexpr Rgb kShade(4, 4, 20);  // of vehicles and animals
inline constexpr Rgb kRail(196, 200, 214), kRailSide(90, 92, 106), kSleeper(104, 70, 44);
inline constexpr Rgb kFinish[2] = {{30, 28, 40}, {250, 250, 250}};  // the squares of the finish line
inline constexpr Rgb kPost(40, 40, 50), kSignalOff(80, 90, 80), kSignalDark(120, 20, 20), kSignalOn(255, 60, 40);
inline constexpr Rgb kSignalGlow(255, 40, 20), kHeadlights(90, 80, 46);
inline constexpr Rgb kTreeShade(4, 10, 20);
inline constexpr Rgb kRoundTree[3] = {{36, 98, 40}, {60, 136, 52}, {120, 190, 84}};  // dark to light
inline constexpr Rgb kFir[3] = {{40, 96, 84}, {90, 150, 134}, {250, 252, 255}};
inline constexpr Rgb kPalm[2] = {{70, 180, 70}, {40, 150, 60}};
inline constexpr Rgb kLamp(255, 240, 190), kLampGlow(230, 160, 70);
inline constexpr Rgb kRipple(200, 230, 255), kDrop(220, 240, 255), kDust(255, 255, 250);
inline constexpr Rgb kSparks[2] = {{255, 255, 255}, {255, 240, 100}};
inline constexpr Rgb kCloudShade(10, 30, 40), kFlake(255, 255, 255);
inline constexpr Rgb kNight(8, 6, 20), kWordEdge(16, 10, 24), kTitle(255, 240, 180), kAllHome(255, 230, 110);
inline constexpr Rgb kDotOff(70, 66, 90);

}  // namespace crossing
}  // namespace megazillo
