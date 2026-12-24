#pragma once
// The drawings of the muncher effect (muncher.cpp) and its colours: the four heroes, their pursuers, the four worlds.
// No code of the game here: rows of letters, one letter per pixel, '.' transparent. To change a drawing, change its
// letters; to change a colour, change it in the tables. A character is drawn twice: small, 10 x 10, in the maze, whose
// cells are 12 pixels wide (another size stays in the middle of its cell); large, 40 x 40, between two levels, its feet
// at the foot of the drawing. Each time in two pictures, shown in turn. It looks to the right, the code turns it. The
// build stops, and names the drawing, when something does not fit. The walls, the floors and the crumbs are drawn by
// the code, in the colours of kWorlds. All drawn for this display.
#include "drawing.h"

namespace megazillo {
namespace muncher {

using zilloscope::Rgb;

// ======================= the colours of the characters =======================

struct CastInks {
  Ink table[19];
};
// The letters of a character: its own body, from the darkest to the lightest, and those they all share.
constexpr CastInks with_body(Rgb darkest, Rgb dark, Rgb light, Rgb lightest) {
  return {{
      {'a', darkest},
      {'b', dark},
      {'c', light},
      {'d', lightest},
      // the outline, a visor
      {'K', {16, 12, 26}},
      {'k', {40, 40, 60}},
      // the white of an eye, the pupil of a pursuer
      {'W', {255, 255, 255}},
      {'N', {30, 30, 90}},
      // a belly or a muzzle, its shadow
      {'x', {255, 246, 232}},
      {'w', {226, 206, 186}},
      // ears, nose and paws; the inside of a mouth
      {'p', {250, 140, 150}},
      {'m', {120, 20, 40}},
      // the light in the pumpkin
      {'Y', {255, 230, 90}},
      // the stalk: dark, light
      {'g', {40, 90, 30}},
      {'h', {90, 160, 50}},
      // metal: dark, light
      {'u', {60, 62, 76}},
      {'v', {140, 146, 164}},
      // the tip of the aerial, the eyes of the robot
      {'e', {255, 60, 50}},
      {'i', {90, 250, 255}},
  }};
}

inline constexpr CastInks kHamsterInks = with_body({130, 70, 24}, {190, 112, 44}, {232, 156, 74}, {255, 196, 120});
inline constexpr CastInks kPufferInks = with_body({176, 104, 0}, {232, 160, 10}, {255, 206, 50}, {255, 238, 130});
inline constexpr CastInks kPumpkinInks = with_body({150, 60, 0}, {214, 96, 10}, {250, 134, 30}, {255, 180, 80});
inline constexpr CastInks kRobotInks = with_body({100, 110, 130}, {164, 174, 194}, {214, 222, 236}, {246, 250, 255});
// The four pursuers, the same in every world: red, lime, violet, teal.
inline constexpr CastInks kPursuerInks[4] = {
    with_body({110, 14, 24}, {186, 34, 40}, {240, 70, 66}, {255, 140, 120}),
    with_body({60, 80, 16}, {110, 150, 30}, {164, 210, 60}, {214, 244, 130}),
    with_body({90, 20, 110}, {150, 50, 180}, {206, 96, 236}, {238, 170, 255}),
    with_body({8, 84, 70}, {16, 140, 112}, {50, 200, 160}, {150, 244, 214}),
};
// All of them while they are afraid, and what changes besides their body: the pupils, the belly and its shadow.
inline constexpr CastInks kFearInks = with_body({16, 24, 110}, {34, 50, 180}, {70, 90, 236}, {130, 150, 255});
inline constexpr Ink kFearChanges[] = {{'N', {255, 200, 200}}, {'x', {130, 150, 255}}, {'w', {70, 90, 236}}};

// ======================= the heroes =======================

// The hamster of the garden: cheeks full, paws under it.
// Small, its mouth shut.
inline constexpr const char *const kSmallHamster[] = {
    "..KK.KK...",
    ".KcbKccK..",
    "KbddddccK.",
    "KddddccKbK",
    "KdddcdcKaK",
    "ccdxxxxxxK",
    "KcxxxxxxxK",
    "KbxxxxxxwK",
    ".KaxwxwwK.",
    "..KpKKpK..",
};
DRAWING_CHECK(kSmallHamster, kHamsterInks.table);
// Small, its mouth open.
inline constexpr const char *const kSmallHamsterOpen[] = {
    "..KK.KK...",
    ".KcbKccK..",
    "KbddddccK.",
    "KddddccKbK",
    "KdddcdcKaK",
    "ccdxxxxKK.",
    "KcxxxxxK..",
    "KbxxxxxxK.",
    ".KaxwxwwK.",
    "..KpKKpK..",
};
DRAWING_CHECK(kSmallHamsterOpen, kHamsterInks.table);
// Large, its mouth shut.
inline constexpr const char *const kLargeHamster[] = {
    "........................................",
    ".......................KK...............",
    ".........KKKK........KKccKK.............",
    "........KccccKK.....KccccccK............",
    ".......KccccccbK...KccccccbbK...........",
    "......KccccccbbaKKKccccccbcbbK..........",
    ".....KccccpppcbbKdcdccccbcbbaK..........",
    ".....KcccppppddddddddcdcccbaaK..........",
    ".....KcccpddddddddddddcdccccaK..........",
    ".....KcbcddddddddddddddcdccccbK.........",
    ".....KbdddddddddddddddcdcdccccbK........",
    ".....KdddddddddddddddddcdWWccbcbK.......",
    "....KdddddddddddddddddcWWWWWWcbcbK......",
    "...KdddddddddddddddddcWWWWWWWWcbbbK.....",
    "...KdddddddddddddddddWWWWWKKWWWcbbaK....",
    "..KddddddddddddddddddWWWWKKWWWWbbbbK....",
    "..KdddddddddddddddddcWWWWKKWWWWbbbaaK...",
    ".KdddddddddddddddddcdWWWWKKKKWWbbbbaK...",
    ".KcdddddddddddddcdcdcWWWWKKKKWWbbbaaK...",
    ".KdcdddddddddddcdcdcdcWWWWKKWWxxxxbaaK..",
    ".KcdcdddddddcdcdcdxxxxWWWWWWWWxxxxxppK..",
    ".KdcdcdcdcdcdcdxxxxxxxxxWWWWxxxxxxxxaK..",
    ".KcdcdcdcdcdcxxxxxxxxxxxxxxxxxxxxxxxxK..",
    ".KccdcdcdcdxxxxxxxxxxxxxxxxxxxxxxxxxxK..",
    ".KcccccdccxxxxxxxxxxxxxxxxxxxxxxxxxxxK..",
    ".KccccccccxxxxxxxxxxxxxxxxxxxxxxxxxxxK..",
    ".KbccccccxxxxxxxxxxxxxxxxxxxxxxxxxxxxK..",
    "..KbcbcccxxxxxxxxxxxxxxxxxxxxxxxxxxxK...",
    "..KbbcbcbxxxxxxxxxxxxxxxxxxxxxxxxxxxK...",
    "...KbbcbcxxxxxxxxxxxxxxxxxxxxxxxxxxK....",
    "...KabbbbxxxxxxxxxxxxxxxxxxxxxxxxwwK....",
    "....KabbbxxxxxxxxxxxxxxxxwxwxwwwwwwK....",
    ".....KababxxxxxxxxxxxxwxwxwwwwwwwwK.....",
    "......KababwxxxxxxxwxwxwxwwwwwwwwK......",
    ".......KKaaawxwxwxwxwxwwwwwwwwwwK.......",
    ".........KaaawwwwwwwwwwwwwwwwwwK........",
    "..........KKpppppwwwwwwwpppppKK.........",
    "...........KpppppaaawwwwpppppK..........",
    "...........KpppppKKKKKKKpppppK..........",
    "............KKKKK.......KKKKK...........",
};
DRAWING_CHECK(kLargeHamster, kHamsterInks.table);
// Large, its mouth open.
inline constexpr const char *const kLargeHamsterOpen[] = {
    "........................................",
    ".......................KK...............",
    ".........KKKK........KKccKK.............",
    "........KccccKK.....KccccccK............",
    ".......KccccccbK...KccccccbbK...........",
    "......KccccccbbaKKKccccccbcbbK..........",
    ".....KccccpppcbbKdcdccccbcbbaK..........",
    ".....KcccppppddddddddcdcccbaaK..........",
    ".....KcccpddddddddddddcdccccaK..........",
    ".....KcbcddddddddddddddcdccccbK.........",
    ".....KbdddddddddddddddcdcdccccbK........",
    ".....KdddddddddddddddddcdWWccbcbK.......",
    "....KdddddddddddddddddcWWWWWWcbcbK......",
    "...KdddddddddddddddddcWWWWWWWWcbbbK.....",
    "...KdddddddddddddddddWWWWWKKWWWcbbaK....",
    "..KddddddddddddddddddWWWWKKWWWWbbbbK....",
    "..KdddddddddddddddddcWWWWKKWWWWbbbaaK...",
    ".KdddddddddddddddddcdWWWWKKKKWWbbbbaK...",
    ".KcdddddddddddddcdcdcWWWWKKKKWWbbbaK....",
    ".KdcdddddddddddcdcdcdcWWWWKKWWxxxKKKK...",
    ".KcdcdddddddcdcdcdxxxxWWWWWWWWxxK.KppK..",
    ".KdcdcdcdcdcdcdxxxxxxxxxWWWWxxKK...KK...",
    ".KcdcdcdcdcdcxxxxxxxxxxxxxxxxmK.........",
    ".KccdcdcdcdxxxxxxxxxxxxxxxxmmmK.........",
    ".KcccccdccxxxxxxxxxxxxxxxmmmmmK.........",
    ".KccccccccxxxxxxxxxxxxxxxxmmmmK.........",
    ".KbccccccxxxxxxxxxxxxxxxxxxxmmK.........",
    "..KbcbcccxxxxxxxxxxxxxxxxxxxxmK.........",
    "..KbbcbcbxxxxxxxxxxxxxxxxxxxxxxK........",
    "...KbbcbcxxxxxxxxxxxxxxxxxxxxxxxKK......",
    "...KabbbbxxxxxxxxxxxxxxxxxxxxxxxxwK.....",
    "....KabbbxxxxxxxxxxxxxxxxwxwxwwwwwwK....",
    ".....KababxxxxxxxxxxxxwxwxwwwwwwwwK.....",
    "......KababwxxxxxxxwxwxwxwwwwwwwwK......",
    ".......KKaaawxwxwxwxwxwwwwwwwwwwK.......",
    ".........KaaawwwwwwwwwwwwwwwwwwK........",
    "..........KKpppppwwwwwwwpppppKK.........",
    "...........KpppppaaawwwwpppppK..........",
    "...........KpppppKKKKKKKpppppK..........",
    "............KKKKK.......KKKKK...........",
};
DRAWING_CHECK(kLargeHamsterOpen, kHamsterInks.table);

// The puffer fish of the reef: a round body, a tail, spines around it when it is large.
// Small, its mouth shut.
inline constexpr const char *const kSmallPuffer[] = {
    "....KKK...",
    "..KKdddKK.",
    "KKddddcKbK",
    "bbdddddKbK",
    "bbddcdccbK",
    "bbdbbxxxbK",
    "bbbaaxxxwK",
    "bbbxxxxwwK",
    "KKKKwwwwK.",
    "....KKKK..",
};
DRAWING_CHECK(kSmallPuffer, kPufferInks.table);
// Small, its mouth open.
inline constexpr const char *const kSmallPufferOpen[] = {
    "....KKK...",
    "..KKdddKK.",
    "KKddddcKbK",
    "bbdddddKbK",
    "bbddcdccK.",
    "bbdbbxKK..",
    "bbbaaxxxK.",
    "bbbxxxxwwK",
    "KKKKwwwwK.",
    "....KKKK..",
};
DRAWING_CHECK(kSmallPufferOpen, kPufferInks.table);
// Large, its mouth shut.
inline constexpr const char *const kLargePuffer[] = {
    "........................................",
    ".................K......................",
    "................KbK.........K...........",
    ".................KKKKKKKKK.KbK..........",
    "...............KKKddddcdccKKK...........",
    ".............KKddddddddddcdccKK.........",
    "............KdddddddddddddcdccbK........",
    "........K..KdddddddddddddcdccccbK.......",
    ".......KbKKddddddddddddddWWWccccbK......",
    "K.......KKdddddddaddddddWWWWWWcbcbK.K...",
    "bK......KddddddddddddddWWWWWWWWcbbbKbK..",
    "cbK....KddddddddddddddWWWWWKKWWbcbbaK...",
    "bcbK...KddddadddddddddWWWWKKWWWWbbbbK...",
    "cbcbK.KcddddddddddddddWWWWKKWWWWcbbaaK..",
    "bbbbbKKdddddddddddddddWWWWKKKKWWbbbbaK..",
    "bbbbbbKddddddddddddddcWWWWKKKKWbcbbabK..",
    "bbbbbbcdddadddddddddcdcWWWWKKWWcbbbbaaK.",
    "bbbbbbdcdddddddddddcdcdWWWWWWWcbbbbaaaK.",
    "bbbbbbcdcdddddddcdcdcdcccWWWWcbbbbabaaK.",
    "bbbbbbccdcdcdcbbbbbadccccccbcbbbbabaaaKK",
    "bbbbbbcdcdcdcbbbbbbbaxxxxxxcbbbbbbaaaaKb",
    "bbbbbbccdcdabbbbbbbabaxxxxxxxxbbbaaaaaKK",
    "bbbbbbcccccdbbbbbbabaaxxxxaxxxxxabaaaaK.",
    "bbbbbbccccccbbbbbabaaaxxxxxxxxxxxaaaaaK.",
    "bbbbbbbcccccababaaaaaaxxxxxxxxxxwxaaaK..",
    "bbbbbbbbccccxaaaaaaaaxxxxxxxxxxxxwwaaK..",
    "bbbbbbbbbcbxxxxaaaaxxxxxxxxxxxxxwwwaaK..",
    "bbbbbbKKbbcxxxxxxxxxxxxxxxxxxxxwxwwaK...",
    "bbbbbKbKabbxxxxxxxxxxxxxxxxxxxwxwwwaK...",
    "bbbKK.K.KabxxxxxxxxxxxxxxxxxxwxwwwwK....",
    "bbK......KabxxxxxxxxxxxxxxwxwwwwwwwK....",
    "bK........KaxxxxxxxxxxxwxwxwwwwwwwKbK...",
    "K..........KaxwxxxxxwxwxwwwwwwwwwK.K....",
    "............KawwxwxwxwwwwwwwwwwwK.......",
    ".............KKawwwwwwwwwwwwwwKK........",
    "..............KKKKawwwwwwwwKKK..........",
    ".............KbK..KKKKKKKKK.............",
    "..............K.........................",
    "........................................",
    "........................................",
};
DRAWING_CHECK(kLargePuffer, kPufferInks.table);
// Large, its mouth open.
inline constexpr const char *const kLargePufferOpen[] = {
    "........................................",
    ".................K......................",
    "................KbK.........K...........",
    ".................KKKKKKKKK.KbK..........",
    "...............KKKddddcdccKKK...........",
    ".............KKddddddddddcdccKK.........",
    "............KdddddddddddddcdccbK........",
    "........K..KdddddddddddddcdccccbK.......",
    ".......KbKKddddddddddddddWWWccccbK......",
    "K.......KKdddddddaddddddWWWWWWcbcbK.K...",
    "bK......KddddddddddddddWWWWWWWWcbbbKbK..",
    "cbK....KddddddddddddddWWWWWKKWWbcbbaK...",
    "bcbK...KddddadddddddddWWWWKKWWWWbbbbK...",
    "cbcbK.KcddddddddddddddWWWWKKWWWWcbbaaK..",
    "bbbbbKKdddddddddddddddWWWWKKKKWWbbbbaK..",
    "bbbbbbKddddddddddddddcWWWWKKKKWbcbbKK...",
    "bbbbbbcdddadddddddddcdcWWWWKKWWcbbK.....",
    "bbbbbbdcdddddddddddcdcdWWWWWWWcbKK......",
    "bbbbbbcdcdddddddcdcdcdcccWWWWcbK........",
    "bbbbbbccdcdcdcbbbbbadccccccbcmmK........",
    "bbbbbbcdcdcdcbbbbbbbaxxxxxxcmmmK........",
    "bbbbbbccdcdabbbbbbbabaxxxxmmmmmK........",
    "bbbbbbcccccdbbbbbbabaaxxxxmmmmmK........",
    "bbbbbbccccccbbbbbabaaaxxxxxxmmmK........",
    "bbbbbbbcccccababaaaaaaxxxxxxxmmK........",
    "bbbbbbbbccccxaaaaaaaaxxxxxxxxxxK........",
    "bbbbbbbbbcbxxxxaaaaxxxxxxxxxxxxxKK......",
    "bbbbbbKKbbcxxxxxxxxxxxxxxxxxxxxwxwK.....",
    "bbbbbKbKabbxxxxxxxxxxxxxxxxxxxwxwwwK....",
    "bbbKK.K.KabxxxxxxxxxxxxxxxxxxwxwwwwK....",
    "bbK......KabxxxxxxxxxxxxxxwxwwwwwwwK....",
    "bK........KaxxxxxxxxxxxwxwxwwwwwwwKbK...",
    "K..........KaxwxxxxxwxwxwwwwwwwwwK.K....",
    "............KawwxwxwxwwwwwwwwwwwK.......",
    ".............KKawwwwwwwwwwwwwwKK........",
    "..............KKKKawwwwwwwwKKK..........",
    ".............KbK..KKKKKKKKK.............",
    "..............K.........................",
    "........................................",
    "........................................",
};
DRAWING_CHECK(kLargePufferOpen, kPufferInks.table);

// The pumpkin of the old manor: a stalk, ribs, eyes cut out.
// Small, its mouth shut.
inline constexpr const char *const kSmallPumpkin[] = {
    "....KhK...",
    ".KKKKgKKK.",
    "KccdddccbK",
    "KcdddddbcK",
    "ccdddYcYba",
    "ccdddccbba",
    "bccdccbbaa",
    "KbcccbbbaK",
    "KaabbbbaaK",
    ".KKKKKKKK.",
};
DRAWING_CHECK(kSmallPumpkin, kPumpkinInks.table);
// Small, its mouth open.
inline constexpr const char *const kSmallPumpkinOpen[] = {
    "....KhK...",
    ".KKKKgKKK.",
    "KccdddccbK",
    "KcdddddbcK",
    "ccdddYcYbK",
    "ccdddccKK.",
    "bccdcKK...",
    "KbcccbbKK.",
    "KaabbbbaaK",
    ".KKKKKKKK.",
};
DRAWING_CHECK(kSmallPumpkinOpen, kPumpkinInks.table);
// Large, its mouth shut.
inline constexpr const char *const kLargePumpkin[] = {
    ".................KhhhhgK................",
    ".................KhghggKKKKKK...........",
    ".................KhhghghhhhhgKK.........",
    ".................KhghhhhhhhhhggK........",
    ".................KhhghhhhhhhgggK........",
    ".................KhghghhhghggggK........",
    "........KKKKKK.KKdddddcgggggggKK........",
    "......KKcccccbKddddddddcdgcccccbKK......",
    ".....KccccccccddddddddddcdccccccbbK.....",
    "....KccccccccddddddddddddccccccccbbK....",
    "...KccccccccdbddddddddddcdbcccccbcbbK...",
    "...KcccccccddbdddddddddddcbccccccbcbK...",
    "..KcccccccdddbdddYddddddcdbccYccbcbbbK..",
    "..KcccccccdddbdddYYddddcdcbcYYcccbcbbK..",
    ".KcccccccddddbddYYYdddddcdbcYYYcbcbbbbK.",
    ".KcccccccddddbddYYYYdddcdcbYYYYYcbbbbaK.",
    "KccccccccddddbdYYYYYYdcdcdbYYYYYbcbbbbaK",
    "KcccccccdddddbdYYYYYYcdcdcYYYYYYYbbbbaaK",
    "KcccccccdddddbYYYYYYYYcdccYYYYYYYbbbabaK",
    "KcccccccdddddbYYYYYYYYdccYYYYYYYYYbbbaaK",
    "KccccccccddddbddddddcdccccbcbcbbbbbbaaaK",
    "KbccccccdddddbdddcdcdcdcccbbcbbbbbbabaaK",
    "KccccccccddddbddcdcdcdccccbcbbbbbbabaaaK",
    "KbcbcbcbdcdcdbdcdcdcdcccccbbbbbbbbbaaaaK",
    "KcbcbcbccdcdcbcdcdcdccccccbcbbbbbbabaaaK",
    "KbcbcbcbccdcdbdcdccccccccbbbbbbbbabaaaaK",
    "KbbcbcbbcccdcbcdccccccccbcbbbbbbabaaaaaK",
    "KbbbbbbbbccccbcccccccccbcbbbbbbabaaaaaaK",
    ".KbbbbbbbccccbccccccccbcbbbbbbbbaaaaaaK.",
    ".KbbbbbbbbcccbcccccbcbcbbbbbbbbaaaaaaaK.",
    "..KbbbbbabbccbccccbcbcbbbbbbbbaaaaaaaK..",
    "..KabababacbcbcbcbcbcbbbbbbbbbaaaaaaaK..",
    "...KababaaacbbbcbcbbbbbbbbbbbaaaaaaaK...",
    "...KaaaaaaaabbcbbbbbbbbbbbbbaaaaaaaaK...",
    "....KaaaaaaaabbbbbbbbbbbbbbaaaaaaaaK....",
    ".....KaaaaaaaabbbbbbbbbbbbaaaaaaaaK.....",
    "......KKaaaaaaKbbbbbbbbbbKaaaaaaKK......",
    "........KKKKKK.KKbbbbbbKK.KKKKKK........",
    ".................KKKKKK.................",
    "........................................",
};
DRAWING_CHECK(kLargePumpkin, kPumpkinInks.table);
// Large, its mouth open.
inline constexpr const char *const kLargePumpkinOpen[] = {
    ".................KhhhhgK................",
    ".................KhghggKKKKKK...........",
    ".................KhhghghhhhhgKK.........",
    ".................KhghhhhhhhhhggK........",
    ".................KhhghhhhhhhgggK........",
    ".................KhghghhhghggggK........",
    "........KKKKKK.KKdddddcgggggggKK........",
    "......KKcccccbKddddddddcdgcccccbKK......",
    ".....KccccccccddddddddddcdccccccbbK.....",
    "....KccccccccddddddddddddccccccccbbK....",
    "...KccccccccdbddddddddddcdbcccccbcbbK...",
    "...KcccccccddbdddddddddddcbccccccbcbK...",
    "..KcccccccdddbdddYddddddcdbccYccbcbbbK..",
    "..KcccccccdddbdddYYddddcdcbcYYcccbcbbK..",
    ".KcccccccddddbddYYYdddddcdbcYYYcbcbbbbK.",
    ".KcccccccddddbddYYYYdddcdcbYYYYYcbbbbaK.",
    "KccccccccddddbdYYYYYYdcdcdbYYYYYbcbbbbaK",
    "KcccccccdddddbdYYYYYYcdcdcYYYYYYYbbbbaK.",
    "KcccccccdddddbYYYYYYYYcdccYYYYYYYbbbKK..",
    "KcccccccdddddbYYYYYYYYdccYYYYYYYYYKK....",
    "KccccccccddddbddddddcdccccbcbcbbKK......",
    "KbccccccdddddbdddcdcdcdcccbbcbKK........",
    "KccccccccddddbddcdcdcdccccbcKK..........",
    "KbcbcbcbdcdcdbdcdcdcdcccccKK............",
    "KcbcbcbccdcdcbcdcdcdccccYYK.............",
    "KbcbcbcbccdcdbdcdcccccYYYYK.............",
    "KbbcbcbbcccdcbcdccccccYYYYK.............",
    "KbbbbbbbbccccbcccccccccbYYK.............",
    ".KbbbbbbbccccbccccccccbcbbKK............",
    ".KbbbbbbbbcccbcccccbcbcbbbbbKK..........",
    "..KbbbbbabbccbccccbcbcbbbbbbbbKK........",
    "..KabababacbcbcbcbcbcbbbbbbbbbaaKK......",
    "...KababaaacbbbcbcbbbbbbbbbbbaaaaaKK....",
    "...KaaaaaaaabbcbbbbbbbbbbbbbaaaaaaaaK...",
    "....KaaaaaaaabbbbbbbbbbbbbbaaaaaaaaK....",
    ".....KaaaaaaaabbbbbbbbbbbbaaaaaaaaK.....",
    "......KKaaaaaaKbbbbbbbbbbKaaaaaaKK......",
    "........KKKKKK.KKbbbbbbKK.KKKKKK........",
    ".................KKKKKK.................",
    "........................................",
};
DRAWING_CHECK(kLargePumpkinOpen, kPumpkinInks.table);

// The robot of the factory: an aerial, a visor, three wheels.
// Small, its mouth shut.
inline constexpr const char *const kSmallRobot[] = {
    "...KeeK...",
    "..KKKvKKK.",
    ".KdddddddK",
    "Kdccikkica",
    "KdbkiKKiKb",
    "KccbKKKKca",
    "Kdbcbcbcba",
    "Kcbbbbbbba",
    "KvuavuvvaK",
    "KuuKuKKuK.",
};
DRAWING_CHECK(kSmallRobot, kRobotInks.table);
// Small, its mouth open.
inline constexpr const char *const kSmallRobotOpen[] = {
    "...KeeK...",
    "..KKKvKKK.",
    ".KdddddddK",
    "Kdccikkica",
    "KdbkiKKiKK",
    "KccbKKKKK.",
    "KdbcbcK...",
    "KcbbbbbKK.",
    "KvuavuvvaK",
    "KuuKuKKuK.",
};
DRAWING_CHECK(kSmallRobotOpen, kRobotInks.table);
// Large, its mouth shut.
inline constexpr const char *const kLargeRobot[] = {
    "................KeeeeK..................",
    "................KeeeeeK.................",
    "...............KeeeeeeK.................",
    "................KeeeeeK.................",
    "................KeeeeK..................",
    "........KKKKKKKKKKvvvKKKKKKKKK..........",
    "......KKddddddddddddddddddddddKK........",
    ".....KccccccccccccccccccccccccccK.......",
    "....KccccccccccccccccccccccccccccK......",
    "...KccccccccccccccccccccccccccccccK.....",
    "..KccccccccckkkkkkkkkkkkkkkkkkkkkccK....",
    "..KccccccccKKKKKKKKKKKKKKKKKKKKKKKcK....",
    ".KdccccccckKKKKKiiiiKKKKKKiiiiKKKKKbK...",
    ".KdbcbcbcbkKKKKKiiiiKKKKKKiiiiKKKKKaK...",
    ".KdcbcbcbckKKKKKiiiiKKKKKKiiiiKKKKKbK...",
    ".KdbcbcbcbkKKKKKiiiiKKKKKKiiiiKKKKKaK...",
    ".KdcbcbcbckKKKKKiiiiKKKKKKiiiiKKKKKbK...",
    ".KdbcbcbcbkKKKKKiiiiKKKKKKiiiiKKKKKaK...",
    ".KccbcbcbcbKKKKKKKKKKKKKKKKKKKKKKKbbK...",
    ".KdbcbcbcbcbKKKKKKKKKKKKKKKKKKKKKbcaK...",
    ".KccbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbaK...",
    ".KdbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcaK...",
    ".KccbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbaK...",
    ".KdbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcaK...",
    ".KccbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbaK...",
    ".KdbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcaK...",
    ".KcbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbaK...",
    "..KbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbK....",
    "..KbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbK....",
    "...KbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbK.....",
    "....KbbbbbbbbbbbbbbbbbbbbbbbbbbbbK......",
    ".....KvvvvbbbbbbvvvvvbbbbbbvvvvbK.......",
    "....KvvvvvuaaaavvvvvuuaaaavvvvvvK.......",
    "...KvvvvvvvuKKKvvvvvvuKKKvvvvvvuuK......",
    "...KvvvvvvuuKKvvvvvvuuK.KvvvvvuuuK......",
    "...KvvvuvuuuKKvvvvvuuuK.KvvvvuuuuK......",
    "...KuvuvuuuuK.KvuvuuuuK.KvuvuuuuK.......",
    "....KuuuuuuK..KuuuuuuK...KuuuuuuK.......",
    ".....KuuuuK....KKuuuK.....KuuuKK........",
    "......KKKK.......KKK.......KKK..........",
};
DRAWING_CHECK(kLargeRobot, kRobotInks.table);
// Large, its mouth open.
inline constexpr const char *const kLargeRobotOpen[] = {
    "................KeeeeK..................",
    "................KeeeeeK.................",
    "...............KeeeeeeK.................",
    "................KeeeeeK.................",
    "................KeeeeK..................",
    "........KKKKKKKKKKvvvKKKKKKKKK..........",
    "......KKddddddddddddddddddddddKK........",
    ".....KccccccccccccccccccccccccccK.......",
    "....KccccccccccccccccccccccccccccK......",
    "...KccccccccccccccccccccccccccccccK.....",
    "..KccccccccckkkkkkkkkkkkkkkkkkkkkccK....",
    "..KccccccccKKKKKKKKKKKKKKKKKKKKKKKcK....",
    ".KdccccccckKKKKKiiiiKKKKKKiiiiKKKKKbK...",
    ".KdbcbcbcbkKKKKKiiiiKKKKKKiiiiKKKKKaK...",
    ".KdcbcbcbckKKKKKiiiiKKKKKKiiiiKKKKKbK...",
    ".KdbcbcbcbkKKKKKiiiiKKKKKKiiiiKKKKKaK...",
    ".KdcbcbcbckKKKKKiiiiKKKKKKiiiiKKKKKbK...",
    ".KdbcbcbcbkKKKKKiiiiKKKKKKiiiiKKKKKaK...",
    ".KccbcbcbcbKKKKKKKKKKKKKKKKKKKKKKKbbK...",
    ".KdbcbcbcbcbKKKKKKKKKKKKKKKKKKKKKbKK....",
    ".KccbcbcbcbcbcbcbcbcbcbcbcbcbcbcKK......",
    ".KdbcbcbcbcbcbcbcbcbcbcbcbcbcbcK........",
    ".KccbcbcbcbcbcbcbcbcbcbcbcbcbKK.........",
    ".KdbcbcbcbcbcbcbcbcbcbcbcbcmmK..........",
    ".KccbcbcbcbcbcbcbcbcbcbcbcmmmK..........",
    ".KdbcbcbcbcbcbcbcbcbcbcbmmmmmK..........",
    ".KcbbbbbbbbbbbbbbbbbbbbbmmmmmK..........",
    "..KbbbbbbbbbbbbbbbbbbbbbbbmmmK..........",
    "..KbbbbbbbbbbbbbbbbbbbbbbbbmmK..........",
    "...KbbbbbbbbbbbbbbbbbbbbbbbbbKK.........",
    "....KbbbbbbbbbbbbbbbbbbbbbbbbbbK........",
    ".....KvvvvbbbbbbvvvvvbbbbbbvvvvbK.......",
    "....KvvvvvuaaaavvvvvuuaaaavvvvvvK.......",
    "...KvvvvvvvuKKKvvvvvvuKKKvvvvvvuuK......",
    "...KvvvvvvuuKKvvvvvvuuK.KvvvvvuuuK......",
    "...KvvvuvuuuKKvvvvvuuuK.KvvvvuuuuK......",
    "...KuvuvuuuuK.KvuvuuuuK.KvuvuuuuK.......",
    "....KuuuuuuK..KuuuuuuK...KuuuuuuK.......",
    ".....KuuuuK....KKuuuK.....KuuuKK........",
    "......KKKK.......KKK.......KKK..........",
};
DRAWING_CHECK(kLargeRobotOpen, kRobotInks.table);

// ======================= the pursuers =======================

// The cats of the garden: ears, a tail behind.
// Small, the feet apart.
inline constexpr const char *const kSmallCatOne[] = {
    "..KKKKK.KK",
    ".KbdddcKbb",
    ".Kddddccbb",
    "KcdWWcWWbb",
    "KccWNcWNaK",
    "bbcbxpxaaK",
    "bccbaaaaK.",
    "bbcbbbbaK.",
    "KKabaaaK..",
    "..KbabKbK.",
};
DRAWING_CHECK(kSmallCatOne, kPursuerInks[0].table);
// Small, the feet the other way.
inline constexpr const char *const kSmallCatTwo[] = {
    "..KKKKK.KK",
    ".KbdddcKbb",
    ".Kddddccbb",
    "KcdWWcWWbb",
    "KccWNcWNaK",
    "bbcbxpxaaK",
    "bccbaaaaK.",
    "bbcbbbbaK.",
    "KKabaaaK..",
    ".KcKcKKbK.",
};
DRAWING_CHECK(kSmallCatTwo, kPursuerInks[0].table);
// Large, the feet apart.
inline constexpr const char *const kLargeCatOne[] = {
    ".......K..........................K.....",
    "......KbK........................KcK....",
    "......KcbKK....................KKcbK....",
    "......KbcbcK.......KKKK.......KbcbcK....",
    "......KbbbbbK..KKKKdcdcKKKK..KbbbbbK....",
    "......KbbbbbbKKddddddddcdccKKbbbbbbK....",
    "......KbbbbbddddddddddddcdcccbbbbbbK....",
    "......KbbbbddddddddddddddcdccbcbbbbK....",
    "......KbbbddddddddddddddcdccccbbbbbK....",
    "......KbbdaadddddddddddcdcdccaabbbbK....",
    "......KbddddaaadddddddcdcdaaacbcbbbK....",
    "......KdddddddWWWWdddddcdWWWWbcbbbaK....",
    "......KddddddWWWWWWdddcdWWWWWWbbbbaK....",
    ".....KdddddddWWWWNWcdcdWWWWWNWcbbabK....",
    ".....KcdddddWWWWNNNWcdcWWWWNNNbbbbaaK...",
    ".....KdcddddWWWWNNNWdccWWWNNNNWbbaaaK...",
    ".....KcdcdcdWWWWNNNWcccWWWNNNNWbabaaK...",
    "...KKKccdcdcdWWWNNNccccWWWWNNNbabaaaK...",
    "..KbbbcccdcdcWWWWNWcccbcWWWWNWabaaaaK...",
    ".KbbbbccccccccWWWWcccbcbcWWWWabaaaaaK...",
    ".KbbbbbcccccccccccbxxxxxxxxbabaaaaaK....",
    "KbbbbbbbcbcccbcbcbxxxxxpxxxxbaaaaaaK....",
    "KbbbbbcbbcbcbcbcbxxxxxxxxxxxaaaaaaK.....",
    "KbbbbcccbbbbbbbbbxxxxxxxxxxxaaaaaaK.....",
    "KbbbbccccbbbbbbbbbxxxxxxxxxxaaaaaK......",
    "KbbbccccccbababababaxxxxxxaaaaaaK.......",
    "KbbbbccccccaaaabaaaaaaaaaaaaaaaaK.......",
    "KbbbcccccccccaaaaaaaaaaaaaaabaaaK.......",
    "KbabbcbcccccbcbcaaaaaaaaaaabaaaaK.......",
    "KababbcbcbcbcbcbcbbbbbbbbabaaaaaK.......",
    "KaabbbbcbcbcbcbbbbbbbbababaaaaaaK.......",
    ".KaaabbbbbbbbbbbbbbbbabaaaaaaaaK........",
    ".KaaabbbbbbbbbbbbbababaaaaaaaaaK........",
    "..KaaababbbbbbbababaaaaaaaaaaaK.........",
    "...KKKKaababababaaaaaaaaaaaaaKKKK.......",
    ".......KKacccccaaaaacccccaaKcccccK......",
    ".........KccbcbaaaaaccbcbKKKccbcbK......",
    ".........KcbcbbaaaaacbcbbK.KcbcbbK......",
    ".........KbbbbbKKKKKbbbbbK.KbbbbbK......",
    "..........KKKKK.....KKKKK...KKKKK.......",
};
DRAWING_CHECK(kLargeCatOne, kPursuerInks[0].table);
// Large, the feet the other way.
inline constexpr const char *const kLargeCatTwo[] = {
    ".......K..........................K.....",
    "......KbK........................KcK....",
    "......KcbKK....................KKcbK....",
    "......KbcbcK.......KKKK.......KbcbcK....",
    "......KbbbbbK..KKKKdcdcKKKK..KbbbbbK....",
    "......KbbbbbbKKddddddddcdccKKbbbbbbK....",
    "......KbbbbbddddddddddddcdcccbbbbbbK....",
    "......KbbbbddddddddddddddcdccbcbbbbK....",
    "......KbbbddddddddddddddcdccccbbbbbK....",
    "......KbbdaadddddddddddcdcdccaabbbbK....",
    "......KbddddaaadddddddcdcdaaacbcbbbK....",
    "......KdddddddWWWWdddddcdWWWWbcbbbaK....",
    "......KddddddWWWWWWdddcdWWWWWWbbbbaK....",
    ".....KdddddddWWWWNWcdcdWWWWWNWcbbabK....",
    ".....KcdddddWWWWNNNWcdcWWWWNNNbbbbaaK...",
    ".....KdcddddWWWWNNNWdccWWWNNNNWbbaaaK...",
    ".....KcdcdcdWWWWNNNWcccWWWNNNNWbabaaK...",
    "...KKKccdcdcdWWWNNNccccWWWWNNNbabaaaK...",
    "..KbbbcccdcdcWWWWNWcccbcWWWWNWabaaaaK...",
    ".KbbbbccccccccWWWWcccbcbcWWWWabaaaaaK...",
    ".KbbbbbcccccccccccbxxxxxxxxbabaaaaaK....",
    "KbbbbbbbcbcccbcbcbxxxxxpxxxxbaaaaaaK....",
    "KbbbbbcbbcbcbcbcbxxxxxxxxxxxaaaaaaK.....",
    "KbbbbcccbbbbbbbbbxxxxxxxxxxxaaaaaaK.....",
    "KbbbbccccbbbbbbbbbxxxxxxxxxxaaaaaK......",
    "KbbbccccccbababababaxxxxxxaaaaaaK.......",
    "KbbbbccccccaaaabaaaaaaaaaaaaaaaaK.......",
    "KbbbcccccccccaaaaaaaaaaaaaaabaaaK.......",
    "KbabbcbcccccbcbcaaaaaaaaaaabaaaaK.......",
    "KababbcbcbcbcbcbcbbbbbbbbabaaaaaK.......",
    "KaabbbbcbcbcbcbbbbbbbbababaaaaaaK.......",
    ".KaaabbbbbbbbbbbbbbbbabaaaaaaaaK........",
    ".KaaabbbbbbbbbbbbbababaaaaaaaaaK........",
    "..KaaababbbbbbbababaaaaaaaaaaaK.........",
    "...KKKKaababababaaaaaaaaaaaaaKK.........",
    ".....KcccccaaaaacccccaaaaacccccK........",
    ".....KccbcbaaaaaccbcbaaaaKccbcbK........",
    ".....KcbcbbKKKaacbcbbaKKKKcbcbbK........",
    ".....KbbbbbK..KKbbbbbK...KbbbbbK........",
    "......KKKKK.....KKKKK.....KKKKK.........",
};
DRAWING_CHECK(kLargeCatTwo, kPursuerInks[0].table);

// The sharks of the reef: a fin on the back, teeth.
// Small, the tail down.
inline constexpr const char *const kSmallSharkOne[] = {
    "....KK....",
    "K..KbaKK..",
    "bKKdddccK.",
    "bbddddWWbK",
    "bdddcdWNba",
    "bcccxxxxba",
    "bbbxxxxxwK",
    "bbKabawwK.",
    "aK.KabKK..",
    "K...KK....",
};
DRAWING_CHECK(kSmallSharkOne, kPursuerInks[0].table);
// Small, the tail up.
inline constexpr const char *const kSmallSharkTwo[] = {
    "....KK....",
    "K..KbaKK..",
    "bKKdddccK.",
    "bbddddWWbK",
    "bdddcdWNba",
    "bcccxxxxba",
    "bbbxxxxxwK",
    "baKabawwK.",
    "KK.KabKK..",
    "....KK....",
};
DRAWING_CHECK(kSmallSharkTwo, kPursuerInks[0].table);
// Large, the tail down.
inline constexpr const char *const kLargeSharkOne[] = {
    "..................K.....................",
    ".................KbK....................",
    "................KbabK...................",
    "................KababK..................",
    "................KbababK.................",
    "...............KbabababK................",
    "...............KababababK...............",
    "K.............KababababaKKK.............",
    "bK............KbadddddddcdcKKK..........",
    "cbK.........KKdddddddddddcdcccKK........",
    "bcbK......KKddddddddddddddcdccccKK......",
    "bbbbK....KdddddddddddddddcdWWWWccbK.....",
    "bbbbbK..KdddddddddddddddddWWWWWWbcbK....",
    "bbbbbbKKdddddddddddddddddWWWWNNWcbbbK...",
    "bbbbbbbdddddddddddddddddcWWWWNNNbcbbaK..",
    "bbbbbbdddddddddddddddddcdWWWNNNNcbbbbaK.",
    "bbbbbbcdddddddddddddddcdcWWWWNNNbbbbaaK.",
    "bbbbbbdddddddddddddcdcdcdcWWWNNWbbbabaK.",
    "bbbbbccdddddddddcdcdcdccccWWWWWcbbbbaaaK",
    "bbbbbcdcdcdcdcdcdcdcdccccccbWWcbbbbaaaaK",
    "bbbbbccdcdcdcdcdcdccccxxxxbcbbbbbbabaaaK",
    "bbbbbcccdcdcdcdcxxxxxxxxxxxxxxxxbabaaaaK",
    "bbbbbbccccccccxxxxxxxxxxxxxxxxxxxxaaaaK.",
    "bbbbbbccccccxxxxxxxxxxxKKKxKKKxKKKxKKKK.",
    "bbbbbbbcbccxxxxxxxxxxxxxWxxxWxxxWxwwWaK.",
    "bbbbbbbbcbcxxxxxxxxxxxxxWxxxWxxxWwxwWK..",
    "bbbbbbbbbbbxxxxxxxbxxxxxxxxxxxwxwwwwwK..",
    "bbbbbbbKKabxxxxxxababxxxxxxxxwxwwwwwwK..",
    "abababK..KabxxxxxbababaxwxwxwwwwwwwwK...",
    "bababK....KKaaxwbababababwwwwwwwwwKK....",
    "ababK.......KKaaababababwwwwwwwwKK......",
    "babK..........KabababawwwwaKKKKK........",
    "abaK.........KabababKKKKKKK.............",
    "baK..........KbabaKK....................",
    "KK..........KbabaK......................",
    "............KabKK.......................",
    ".............KK.........................",
    "........................................",
    "........................................",
    "........................................",
};
DRAWING_CHECK(kLargeSharkOne, kPursuerInks[0].table);
// Large, the tail up.
inline constexpr const char *const kLargeSharkTwo[] = {
    "..................K.....................",
    ".................KbK....................",
    "................KbabK...................",
    "................KababK..................",
    "................KbababK.................",
    "K..............KbabababK................",
    "bK.............KababababK...............",
    "cbK...........KababababaKKK.............",
    "bcbK..........KbadddddddcdcKKK..........",
    "bbbbK.......KKdddddddddddcdcccKK........",
    "bbbbK.....KKddddddddddddddcdccccKK......",
    "bbbbbK...KdddddddddddddddcdWWWWccbK.....",
    "bbbbbbK.KdddddddddddddddddWWWWWWbcbK....",
    "bbbbbbbKdddddddddddddddddWWWWNNWcbbbK...",
    "bbbbbbbdddddddddddddddddcWWWWNNNbcbbaK..",
    "bbbbbbdddddddddddddddddcdWWWNNNNcbbbbaK.",
    "bbbbbbcdddddddddddddddcdcWWWWNNNbbbbaaK.",
    "bbbbbbdddddddddddddcdcdcdcWWWNNWbbbabaK.",
    "bbbbbccdddddddddcdcdcdccccWWWWWcbbbbaaaK",
    "bbbbbcdcdcdcdcdcdcdcdccccccbWWcbbbbaaaaK",
    "bbbbbccdcdcdcdcdcdccccxxxxbcbbbbbbabaaaK",
    "bbbbbcccdcdcdcdcxxxxxxxxxxxxxxxxbabaaaaK",
    "bbbbbbccccccccxxxxxxxxxxxxxxxxxxxxaaaaK.",
    "bbbbbbccccccxxxxxxxxxxxKKKxKKKxKKKxKKKK.",
    "bbbbbbbcbccxxxxxxxxxxxxxWxxxWxxxWxwwWaK.",
    "bbbbbbbbcbcxxxxxxxxxxxxxWxxxWxxxWwxwWK..",
    "abababaKbbbxxxxxxxbxxxxxxxxxxxwxwwwwwK..",
    "bababaK.KabxxxxxxababxxxxxxxxwxwwwwwwK..",
    "ababaK...KabxxxxxbababaxwxwxwwwwwwwwK...",
    "babaK.....KKaaxwbababababwwwwwwwwwKK....",
    "abaK........KKaaababababwwwwwwwwKK......",
    "baK...........KabababawwwwaKKKKK........",
    "KK...........KabababKKKKKKK.............",
    ".............KbabaKK....................",
    "............KbabaK......................",
    "............KabKK.......................",
    ".............KK.........................",
    "........................................",
    "........................................",
    "........................................",
};
DRAWING_CHECK(kLargeSharkTwo, kPursuerInks[0].table);

// The ghosts of the old manor: arms, and a tail that trails behind.
// Small, one arm up.
inline constexpr const char *const kSmallGhostOne[] = {
    "...KddcK..",
    "..KddddcK.",
    ".KddddccbK",
    ".KddWWcWWK",
    ".KccWNbWNc",
    "Kcbbcbbabb",
    ".KcbaaaacK",
    ".KccccccK.",
    ".KcccccK..",
    "KbcbcKK...",
};
DRAWING_CHECK(kSmallGhostOne, kPursuerInks[0].table);
// Small, the other arm up.
inline constexpr const char *const kSmallGhostTwo[] = {
    "...KddcK..",
    "..KddddcK.",
    ".KddddccbK",
    ".KddWWcWWK",
    "KcbcWNbWNc",
    "Kbbbcbbacb",
    ".KcbaaaacK",
    ".KccccccK.",
    ".KcccccK..",
    "KbcbcKK...",
};
DRAWING_CHECK(kSmallGhostTwo, kPursuerInks[0].table);
// Large, one arm up.
inline constexpr const char *const kLargeGhostOne[] = {
    ".................KKKKKKKKKK.............",
    "...............KKddddddcdccKK...........",
    ".............KKdddddddddcdcccKK.........",
    "............KddddddddddddcdccccK........",
    "...........KddddddddddddddcdccbcK.......",
    "..........KddddddddddddddcdccccbbK......",
    ".........KddddddddddddddcdcdccccbbK.....",
    "........KcdddddddddddddddcdccccbcbbK....",
    "........KdddddddddddddddcdccccbcbbaK....",
    ".......KddddddddddWWdddcdccccWWbbbbaK...",
    ".......KddddddddWWWWWdcdcdcWWWWWWbaaK...",
    ".......KddddddddWWWWWWdcdccWWWWWWbbaK...",
    "......KccddddddWWWWNNNcdccWWWWNNNWaaaK..",
    "......KcdcdddddWWWNNNNWcccWWWWNNNWbaaK..",
    "......KccdcdcdcWWWNNNNWcccWWWWNNNWaaaK..",
    "......KcdcdcdcdWWWNNNNccccWWWWNNNWaaaK..",
    "......KccdcdcdcdWWWNNWccbcbWWWNNNaaaaKK.",
    "......KbccccdcccWWWWWccbcbcWWWWWWccccccK",
    ".......KccccccccccWWccbcbcbbbWWbccccccbb",
    "....KKKKcccccccccccbcbcbbbbbbabacccccbbb",
    "...KccccccbcccccbcbcbcbNNNNbabaabcbcbbbb",
    "..KccccccbcbcbcbcbcbbbbNNNNNbaaaabbbbbbK",
    "..KcccccbbbbbcbcbbbbbbNNNNNNaaaaaaabbKK.",
    "..KccccbbbbbbbbbbbbbbbNNNNNNaaaaaaKKK...",
    "...KbcbbbbcbbbbbbbbbabNNNNNNaaaaaK......",
    "....KbbbbcccbababababaaNNNNaaaaaK.......",
    ".....KKKcccccaabaaaaaaaaNNaaaaaK........",
    ".......KccccccaaaaaaaaaaaaaaaaK.........",
    ".......KccccccccaaaaaaaaaaaaccK.........",
    ".......KccccccccccccaaaacccccK..........",
    ".......KcccccccccccccccccccccK..........",
    "......KccccccccccccccccccccKK...........",
    "......KcbcbcbcbcbcbcbcbcbKK.............",
    ".....KcbcbcbcbcbcbcbcbcbK...............",
    "....KcbcbcbcbcbcbcbcbcKK................",
    "...KcbcbcbcbcbcbcbcbKK..................",
    "...KbcbcbcbcbcbcbcKK....................",
    "....KKKKKKKKKKKKKK......................",
    "........................................",
    "........................................",
};
DRAWING_CHECK(kLargeGhostOne, kPursuerInks[0].table);
// Large, the other arm up.
inline constexpr const char *const kLargeGhostTwo[] = {
    ".................KKKKKKKKKK.............",
    "...............KKddddddcdccKK...........",
    ".............KKdddddddddcdcccKK.........",
    "............KddddddddddddcdccccK........",
    "...........KddddddddddddddcdccbcK.......",
    "..........KddddddddddddddcdccccbbK......",
    ".........KddddddddddddddcdcdccccbbK.....",
    "........KcdddddddddddddddcdccccbcbbK....",
    "........KdddddddddddddddcdccccbcbbaK....",
    ".......KddddddddddWWdddcdccccWWbbbbaK...",
    ".......KddddddddWWWWWdcdcdcWWWWWWbaaK...",
    ".......KddddddddWWWWWWdcdccWWWWWWbbaK...",
    "......KccddddddWWWWNNNcdccWWWWNNNWaaaK..",
    "......KcdcdddddWWWNNNNWcccWWWWNNNWbaaK..",
    "......KccdcdcdcWWWNNNNWcccWWWWNNNWaaaK..",
    ".....KKcdcdcdcdWWWNNNNccccWWWWNNNWaaaK..",
    "....KcccbdcdcdcdWWWNNWccbcbWWWNNNaaaaK..",
    "...KcccccbccdcccWWWWWccbcbcWWWWWWaaaaK..",
    "..KcccccbcbcccccccWWccbcbcbbbWWbaaaaK...",
    "..KccccbcbbccccccccbcbcbbbbbbabaaaaaKK..",
    "..KcbcbbbbbcccccbcbcbcbNNNNbabaaaaccccK.",
    "...KbbbbbbcbcbcbcbcbbbbNNNNNbaaaaccccccK",
    "....KKKKcbbbbcbcbbbbbbNNNNNNaaaaccccccbb",
    ".......KccbbbbbbbbbbbbNNNNNNaaaacccccbbb",
    ".......KcccbbbbbbbbbabNNNNNNaaaabcbcbbbb",
    ".......KccccbababababaaNNNNaaaaaKbbbbbbK",
    ".......KcccccaabaaaaaaaaNNaaaaaK.KKKKKK.",
    ".......KccccccaaaaaaaaaaaaaaaaK.........",
    ".......KccccccccaaaaaaaaaaaaccK.........",
    ".......KccccccccccccaaaacccccK..........",
    ".......KcccccccccccccccccccccK..........",
    "......KccccccccccccccccccccKK...........",
    ".....KcccccccccccccccccccKK.............",
    ".....KccccccccccccccccccK...............",
    "....KcbcbcbcbcbcbcbcbcKK................",
    "...KcbcbcbcbcbcbcbcbKK..................",
    "..KcbcbcbcbcbcbcbcKK....................",
    "..KbcbcbcbcbcbcbKK......................",
    ".KbcbcbcbKKKKKKK........................",
    "KbcKKKKKK...............................",
};
DRAWING_CHECK(kLargeGhostTwo, kPursuerInks[0].table);

// The drones of the factory: two propellers, two legs.
// Small, the propellers seen from their end.
inline constexpr const char *const kSmallDroneOne[] = {
    ".KK....KK.",
    "KvvK..KvvK",
    ".KvKKKKKvK",
    ".KvdddddvK",
    ".KdWWkWWaK",
    ".KdWNKWNbK",
    ".KccbcbcaK",
    "..KaaaaaK.",
    "..KvKKKvK.",
    "..KuK.KuK.",
};
DRAWING_CHECK(kSmallDroneOne, kPursuerInks[0].table);
// Small, the propellers seen from their side.
inline constexpr const char *const kSmallDroneTwo[] = {
    "KKKK..KKKK",
    "vvvvKKvvvv",
    "KKvKKKKKvK",
    ".KvdddddvK",
    ".KdWWkWWaK",
    ".KdWNKWNbK",
    ".KccbcbcaK",
    "..KaaaaaK.",
    "..KvKKKvK.",
    "..KuK.KuK.",
};
DRAWING_CHECK(kSmallDroneTwo, kPursuerInks[0].table);
// Large, the propellers seen from their end.
inline constexpr const char *const kLargeDroneOne[] = {
    "........................................",
    "........................................",
    "........................................",
    "....KKKKKKKK.................KKKKKKKK...",
    "...KvvvvvvvvK...............KvvvvvvvvK..",
    "...KvvvvvvvvK...............KvvvvvvvvK..",
    "....KKKvvKKK.................KKKvvKKK...",
    "......KvvK.....................KvvK.....",
    "......KvvK.....................KvvK.....",
    "......KvvK.....................KvvK.....",
    "......KvvK.....................KvvK.....",
    "......KvvK.KKKKKKKKKKKKKKKKKK..KvvK.....",
    "......KvvKKddddddddddddddddddKKKvvK.....",
    "......KvvccccccccccccccccccccccKvvK.....",
    ".......KccccccccccccccccccccccccKK......",
    "......KccccccccccccccccccccccccccK......",
    "......KcccckkkWWWWkkkkkkWWWWkkkccK......",
    ".....KdbcbkKKWWWWWWKKKKWWWWWWKKKcaK.....",
    ".....KdcbckKKWWWNNWKKKKWWWNNWKKKbbK.....",
    ".....KdbcbkKKWWWNNNKKKKWWWNNNKKKcaK.....",
    ".....KccbckKKWWWNNNKKKKWWWNNNKKKbbK.....",
    ".....KdbcbkKKWWWNNNKKKKWWWNNNKKKcaK.....",
    ".....KccbcKKKWWWWNWKKKKWWWWNWKKKbaK.....",
    ".....KdbcbkKKKWWWWKKKKKKWWWWKKKKcaK.....",
    ".....KccbcbKKKKKKKKKKKKKKKKKKKKcbaK.....",
    "......KbbbbbbbbbbbbbbbbbbbbbbbbbbK......",
    "......KbbbbbbbbbbbbbbbbbbbbbbbbbbK......",
    ".......KbbbbbbbbbbbbbbbbbbbbbbbbK.......",
    "........KbbbbbbbbbbbbbbbbbbbbbbK........",
    ".........KKaaaaaaaaaaaaaaaaaaKK.........",
    ".........KvvuKKKKKKKKKKKKKvvuK..........",
    ".........KvuuK...........KvuuK..........",
    ".........KvvuK...........KvvuK..........",
    ".........KvuuK...........KvuuK..........",
    ".........KvvuK...........KvvuK..........",
    ".........KvuuK...........KvuuK..........",
    ".........KvvuK...........KvvuK..........",
    ".........KuuuK...........KuuuK..........",
    "..........KKK.............KKK...........",
    "........................................",
};
DRAWING_CHECK(kLargeDroneOne, kPursuerInks[0].table);
// Large, the propellers seen from their side.
inline constexpr const char *const kLargeDroneTwo[] = {
    "........................................",
    "........................................",
    "........................................",
    "KKKKKKKKKKKKKKKK.........KKKKKKKKKKKKKKK",
    "vvvvvvvvvvvvvvvvK.......Kvvvvvvvvvvvvvvv",
    "vvvvvvvvvvvvvvvvK.......Kvvvvvvvvvvvvvvv",
    "KKKKKKKvvKKKKKKK.........KKKKKKKvvKKKKKK",
    "......KvvK.....................KvvK.....",
    "......KvvK.....................KvvK.....",
    "......KvvK.....................KvvK.....",
    "......KvvK.....................KvvK.....",
    "......KvvK.KKKKKKKKKKKKKKKKKK..KvvK.....",
    "......KvvKKddddddddddddddddddKKKvvK.....",
    "......KvvccccccccccccccccccccccKvvK.....",
    ".......KccccccccccccccccccccccccKK......",
    "......KccccccccccccccccccccccccccK......",
    "......KcccckkkWWWWkkkkkkWWWWkkkccK......",
    ".....KdbcbkKKWWWWWWKKKKWWWWWWKKKcaK.....",
    ".....KdcbckKKWWWNNWKKKKWWWNNWKKKbbK.....",
    ".....KdbcbkKKWWWNNNKKKKWWWNNNKKKcaK.....",
    ".....KccbckKKWWWNNNKKKKWWWNNNKKKbbK.....",
    ".....KdbcbkKKWWWNNNKKKKWWWNNNKKKcaK.....",
    ".....KccbcKKKWWWWNWKKKKWWWWNWKKKbaK.....",
    ".....KdbcbkKKKWWWWKKKKKKWWWWKKKKcaK.....",
    ".....KccbcbKKKKKKKKKKKKKKKKKKKKcbaK.....",
    "......KbbbbbbbbbbbbbbbbbbbbbbbbbbK......",
    "......KbbbbbbbbbbbbbbbbbbbbbbbbbbK......",
    ".......KbbbbbbbbbbbbbbbbbbbbbbbbK.......",
    "........KbbbbbbbbbbbbbbbbbbbbbbK........",
    ".........KKaaaaaaaaaaaaaaaaaaKK.........",
    ".........KvvuKKKKKKKKKKKKKvvuK..........",
    ".........KvuuK...........KvuuK..........",
    ".........KvvuK...........KvvuK..........",
    ".........KvuuK...........KvuuK..........",
    ".........KvvuK...........KvvuK..........",
    ".........KuuuK...........KuuuK..........",
    "..........KKK.............KKK...........",
    "........................................",
    "........................................",
    "........................................",
};
DRAWING_CHECK(kLargeDroneTwo, kPursuerInks[0].table);

// ======================= the worlds =======================

struct Character {
  Drawing small[2], large[2];  // the two pictures; of a hero: the mouth shut, open
};
struct World {
  const char *name;  // capitals and spaces
  Character hero;
  CastInks inks;  // of the hero
  Character pursuer;
  Rgb ink;         // of what is written, of the gauge, of the door
  Rgb crumb, big;  // the small ones and the four large ones
  Rgb floor[2];    // it goes from one to the other
  Rgb wall[3];     // its shadow, its body, its light
  Rgb speck;       // here and there on the walls of the garden and of the reef
};
enum : int { GARDEN, REEF, MANOR, FACTORY };
inline constexpr World kWorlds[] = {
    // earth, hedges in flower
    {"THE GARDEN",
     {{drawing(kSmallHamster), drawing(kSmallHamsterOpen)}, {drawing(kLargeHamster), drawing(kLargeHamsterOpen)}},
     kHamsterInks,
     {{drawing(kSmallCatOne), drawing(kSmallCatTwo)}, {drawing(kLargeCatOne), drawing(kLargeCatTwo)}},
     {255, 210, 120},
     {250, 226, 150}, {255, 210, 40},
     {{92, 66, 42}, {104, 76, 50}},
     {{24, 84, 34}, {54, 140, 50}, {130, 206, 90}},
     {255, 140, 170}},
    // water, coral
    {"THE REEF",
     {{drawing(kSmallPuffer), drawing(kSmallPufferOpen)}, {drawing(kLargePuffer), drawing(kLargePufferOpen)}},
     kPufferInks,
     {{drawing(kSmallSharkOne), drawing(kSmallSharkTwo)}, {drawing(kLargeSharkOne), drawing(kLargeSharkTwo)}},
     {120, 230, 255},
     {200, 246, 255}, {255, 250, 220},
     {{8, 34, 84}, {16, 58, 120}},
     {{150, 30, 80}, {240, 90, 110}, {255, 190, 150}},
     {255, 240, 200}},
    // flagstones, old stones
    {"THE OLD MANOR",
     {{drawing(kSmallPumpkin), drawing(kSmallPumpkinOpen)}, {drawing(kLargePumpkin), drawing(kLargePumpkinOpen)}},
     kPumpkinInks,
     {{drawing(kSmallGhostOne), drawing(kSmallGhostTwo)}, {drawing(kLargeGhostOne), drawing(kLargeGhostTwo)}},
     {255, 160, 60},
     {255, 220, 120}, {255, 120, 40},
     {{44, 28, 54}, {56, 36, 66}},
     {{70, 58, 90}, {122, 106, 146}, {186, 172, 206}},
     {186, 172, 206}},
    // steel plates, tubes of light
    {"THE FACTORY",
     {{drawing(kSmallRobot), drawing(kSmallRobotOpen)}, {drawing(kLargeRobot), drawing(kLargeRobotOpen)}},
     kRobotInks,
     {{drawing(kSmallDroneOne), drawing(kSmallDroneTwo)}, {drawing(kLargeDroneOne), drawing(kLargeDroneTwo)}},
     {120, 255, 230},
     {240, 250, 255}, {90, 255, 220},
     {{30, 34, 46}, {38, 44, 58}},
     {{0, 80, 110}, {0, 200, 230}, {190, 255, 255}},
     {190, 255, 255}},
};

// The colours of the rest, the same in every world.
// Around the letters; under the large words, where the display is darker.
inline constexpr Rgb kWordEdge{16, 10, 24}, kBand{8, 6, 20};
// The points of a pursuer who is caught; the one who goes home: a bubble, its edge, the pupils.
inline constexpr Rgb kPoints{150, 255, 255}, kBubble{160, 210, 255}, kBubbleEdge{220, 240, 255}, kBubbleEye{20, 20, 60};
// The light that moves on the floor of the reef.
inline constexpr Rgb kWater{30, 70, 90};
// Under the feet of the large ones.
inline constexpr Rgb kFootShadow{4, 4, 14};
// A life lost, the part of the gauge that is not full.
inline constexpr Rgb kLifeLost{40, 34, 50}, kGaugeBack{20, 16, 30}, kGameOver{255, 92, 70};
// The door of the pursuers in the style retro.
inline constexpr Rgb kRetroDoor{255, 180, 220};

}  // namespace muncher
}  // namespace megazillo
