#pragma once
// The drawings of the dungeon effect (dungeon.cpp, dungeon_view.cpp) and the colours of its places. No code here: rows
// of letters, one letter per pixel, '.' transparent. To change a drawing, change its letters (or add and remove whole
// rows and columns: every row of a drawing has the same length); to change a colour, change it in kInks, or in the
// colours of a place. The build stops, and names the drawing, when something does not fit. All drawn for this display.
#include "drawing.h"

namespace megazillo {
namespace dungeon {

using zilloscope::Rgb;

// ======================= the colours of the drawings =======================

inline constexpr Ink kInks[] = {
    // outline, black of an eye or a mouth, white
    {'X', {10, 8, 16}},
    {'K', {16, 10, 22}},
    {'W', {250, 250, 244}},
    // fire and gold, red
    {'Y', {255, 226, 96}},
    {'O', {255, 140, 40}},
    {'R', {240, 50, 46}},
    // the slime, dark to light
    {'1', {22, 84, 40}},
    {'2', {40, 140, 56}},
    {'3', {92, 200, 74}},
    {'4', {186, 246, 130}},
    // the wraith
    {'a', {34, 26, 60}},
    {'b', {62, 50, 104}},
    {'c', {104, 90, 156}},
    {'d', {156, 146, 206}},
    // the stone of the golem
    {'e', {56, 54, 62}},
    {'f', {98, 94, 100}},
    {'g', {146, 140, 142}},
    {'h', {198, 192, 186}},
    // the flesh of the watcher
    {'i', {96, 26, 58}},
    {'j', {156, 52, 82}},
    {'k', {212, 98, 110}},
    {'l', {250, 164, 152}},
    // strips of cloth, bone
    {'m', {104, 82, 54}},
    {'n', {160, 134, 92}},
    {'o', {206, 184, 138}},
    {'p', {242, 228, 190}},
    // skin, its shadow
    {'s', {250, 200, 156}},
    {'S', {204, 140, 104}},
    // steel, dark to light; a gleam
    {'u', {120, 126, 146}},
    {'U', {186, 194, 212}},
    {'v', {244, 248, 255}},
    // leather and hair, wood
    {'t', {116, 66, 32}},
    {'T', {176, 110, 56}},
    // blue, green, purple, red cloth
    {'B', {50, 90, 210}},
    {'G', {60, 170, 80}},
    {'P', {140, 60, 180}},
    {'r', {170, 40, 40}},
    // fair hair and gold; grey hair
    {'y', {214, 160, 40}},
    {'w', {220, 224, 232}},
};

// ======================= the monsters =======================
//
// Each one at rest, then striking: two drawings of the same size, that stand on their lowest row.

// The green slime: it grins; when it strikes it rises, its mouth wide open
inline constexpr const char *const kSlime[] = {
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "....................X...................",
    "...............XXXXX4XXXXX..............",
    ".............XX44444443433XX............",
    "...........XX444444444434333XX..........",
    "..........X4444444444444443333X.........",
    ".........X444444444444444443333X........",
    "........X44444444444444444443323X.......",
    ".......X4444WWW4444444444WWW43322X......",
    "......X4444WWWWW44444444WWWWW43322X.....",
    ".....X4444WWWWWWW444444WWWWWWW32222X....",
    ".....X4444WWWKKWW444444WWWKKWW33221X....",
    "....X34444WWWKKKW444444WWWKKKW322121X...",
    "....X44444WWKKKKW444444WWKKKKW332211X...",
    "....X34444WWWKKKW444444WWWKKKW322121X...",
    "....X434444WWKKW44444444WWKKW3222211X...",
    "....X3444444WWW4444444434WWW32222111X...",
    "...X343444444444444444343333232211111X..",
    "....X3344444444444444343333232211121X...",
    "...X233444444444443434333323221111221X..",
    "...X3333434444K34343333332K2214441212X..",
    "..X333333434343K333333232K221444442211X.",
    "..X2323333333333KK33323KK2211444432111X.",
    ".X2323234323333323KKKKK2121114443311111X",
    "..X22234442232323222222121111133311111X.",
    "..X22244443222222222121111111112111111X.",
    "...X222443222121212111111111212111111X..",
    "..X22222322222211111111111444111111111X.",
    ".X2222222222222222221121214441111111111X",
    "X222222212222222121212111144311111111111",
    ".X2222222111212111111111111111111111111X",
    "..X11212121211111111111111111111111111X.",
    "...XX1111111111111111111111111111111XX..",
};
DRAWING_CHECK(kSlime, kInks);

inline constexpr const char *const kSlimeStrikes[] = {
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "........................................",
    "....................X...................",
    "...............XXXXX3XXXXX..............",
    ".............XX44444444343XX............",
    "............X444444444443433X...........",
    "..........XX44444444444444333XX.........",
    ".........X444444444444444444332X........",
    "........X44444444444444444444332X.......",
    ".......X4444WWW4444444444WWW34332X......",
    ".......X444WWWWW44444444WWWWW3322X......",
    "......X444WWWWWWW444444WWWWWWW3322X.....",
    "......X444WWWKKWW444444WWWKKWW3222X.....",
    ".....X4444WWWKKKW444444WWWKKKW33221X....",
    ".....X4444WWKKKKW444444WWKKKKW32212X....",
    "....X44444WWWKKKW444444WWWKKKW232211X...",
    "....X344444WWKKW44444444WWKKW2322121X...",
    "....X4344444WWW4444444443WWW33221111X...",
    "....X3444444433444444443433332222121X...",
    "....X4344444444444443433333322221111X...",
    "....X3434444444444434333323222211111X...",
    "....X3333434443434343333232222111111X...",
    "....X3433343434343333332322221111111X...",
    "....X333233333333KKKKKKK221211111211X...",
    "....X333323333WKKKWKKKWKKKW111112221X...",
    "...X2333332323WKKKWKKKWKKKW1111222221X..",
    "...X333333312KKKKKKKKKKKKKKK114442212X..",
    "..X3333333333KKKKKKKKKKKKKKK2444442211X.",
    "..X232333333KKKKKKKKKKKKKKKKK444432111X.",
    ".X23232343232KKKKKKKKKKKKKKK24443311111X",
    "..X2223444323KKKKKKKKKKKKKKK2233311111X.",
    "..X22244443222KKKKKKKKKKKKK22212111111X.",
    "...X22244322222KKKKKKKKKKK22212111111X..",
    "..X22222322222222KKKKKKK22444111111111X.",
    ".X2222222222222222222121214441111111111X",
    "X222222212222222121212111144311111111111",
    ".X2222222111212111111111111111111111111X",
    "..X11212121211111111111111111111111111X.",
    "...XX1111111111111111111111111111111XX..",
};
DRAWING_CHECK(kSlimeStrikes, kInks);

// The wraith: a hood without a face, its claws hanging; then raised
inline constexpr const char *const kWraith[] = {
    "....................X...................",
    ".................XXXdXXX................",
    "...............XXdddddccXX..............",
    "..............XddddddddccbX.............",
    ".............XddddddddcdccbX............",
    "............XddddddddddccccbX...........",
    "............XdddddddddcdccbbX...........",
    "...........XddddddKKKKKccccbbX..........",
    "...........XdddddKKKKKKKccbbaX..........",
    "..........XcddddKKKKKKKKKbcbbaX.........",
    "..........XddddKKKKKKKKKKKbbaaX.........",
    "..........XcdddKKKKKKKKKKKbbbaX.........",
    "..........XdcdKKKKKKKKKKKKKbaaX.........",
    "..........XcdcKKRRKKKKRRKKKaaaX.........",
    "..........XcccKKRWKKKKRWKKKaaaX.........",
    "..........XbccKKKKKKKKKKKKKaaaX.........",
    ".......XXXXXbcKKKKKKKKKKKKKaaXXXXX......",
    "......XbbbbbbbcKKKKKKKKKKKabbbbbbbX.....",
    ".....XbbbbbbbbbKKKKKKKKKKKaabbbbbbX.....",
    ".....XbbbbbbbabbKKKKKKKKKaaabbbbbbbX....",
    "....XbbbbbbbababaaKKKKKKaaababbbbbbX....",
    "....XbbbbbbababaaaKKKKKaaababbbbbbbbX...",
    "...XbbbbbbbbababaaaaaaaaabababbbbbbbX...",
    "...XbbbbbbbababababaaabaaabababbbbbbbX..",
    "..XbbbbbbbaaaaaaaaaaaaaaaaaaaaabbbbbbX..",
    "..XbbbbbbaaaaaaaaaaaaaaaaaaaaaabbbbbbbX.",
    ".XabababXaaaaaaaaaaaaaaaaaaaaaaaabababX.",
    ".XbababaXaaaaaaaaaaaaaaaaaaaaaaababababX",
    "XpXpXpXpXaaaaaaaaaaaaaaaaaaaaaaaXpXpXpXp",
    "XpXpXpXpaaaaaaaaaaaaaaaaaaaaaaaaXpXpXpXp",
    "XpXpXpXpaaaaaaaaaaaaaaaaaaaaaaaaapXpXpXp",
    "XpXpXpXpaaaaaaaaaaaaaaaaaaaaaaaaapXpXpXp",
    "XnXnXnXnaaaaaaaaaaaaaaaaaaaaaaaaanXnXnXn",
    ".X.X.XXaaaaaaaaaaaaaaaaaaaaaaaaaaX.X.X.X",
    "......XaaaaaaaaaaaaaaaaaaaaaaaaaaaX.....",
    "......XaaaaaaaaaaaaaaaaaaaaaaaaaaaX.....",
    "......XaaaaaaaaaaaaaaaaaaaaaaaaaaaX.....",
    ".....XaaaaaaaaaaaaaaaaaaaaaaaaaaaaX.....",
    ".....XaaaaaaaaXaaaaaaaXaaaaaaaXXaaaX....",
    "......XaaaaaaXXaaaaaaaXXaaaaaaX.XaaX....",
    ".......XaaaaX..XaaaaaX..XaaaaX...XX.....",
    ".......XaaaX....XaaaX...XaaaaX..........",
    "........XXX.....XaaaX....XaaX...........",
    ".................XXX......XX............",
};
DRAWING_CHECK(kWraith, kInks);

inline constexpr const char *const kWraithStrikes[] = {
    "....................X...................",
    ".................XXXdXXX................",
    "...............XXdddddccXX..............",
    "..............XddddddddccbX.............",
    ".............XddddddddcdccbX............",
    "............XddddddddddccccbX...........",
    "............XdddddddddcdccbbX...........",
    "...........XddddddKKKKKccccbbX..........",
    "...........XdddddKKKKKKKccbbaX..........",
    "..........XcddddKKKKKKKKKbcbbaX.........",
    "..........XddddKKKKKKKKKKKbbaaX.........",
    "..........XcdddKKKKKKKKKKKbbbaX.........",
    "..........XdcdKKKKKKKKKKKKKbaaX.........",
    "..........XcdcKKRRKKKKRRKKKaaaX.........",
    ".X.X.X.X..XcccKKRWKKKKRWKKKaaaX..X.X.X.X",
    "XnXnXnXnX.XbccKKKKKKKKKKKKKaaaX.XnXnXnXn",
    "XpXpXpXpXXXXbcKKKKKKKKKKKKKaaXXXXpXpXpXp",
    "XpXpXpXpbbbbbbcKKKKKKKKKKKabbbbbbpXpXpXp",
    "XpXpbpbpbbXbabbKKKKKKKKKKKaaabbbbpbpbpXp",
    "XpXpXpXpXXXababbKKKKKKKKKaaabaXXXpXpXpXp",
    ".X.X.X.X..XbababaaKKKKKKaaababX..X.X.X.X",
    "..........XababaaaKKKKKaaababaX.........",
    ".........XabababaaaaaaaaabababaX........",
    ".........XbababababaaabaaabababX........",
    ".........XaaaaaaaaaaaaaaaaaaaaaX........",
    "........XaaaaaaaaaaaaaaaaaaaaaaX........",
    "........XaaaaaaaaaaaaaaaaaaaaaaaX.......",
    "........XaaaaaaaaaaaaaaaaaaaaaaaX.......",
    "........XaaaaaaaaaaaaaaaaaaaaaaaX.......",
    ".......XaaaaaaaaaaaaaaaaaaaaaaaaX.......",
    ".......XaaaaaaaaaaaaaaaaaaaaaaaaaX......",
    ".......XaaaaaaaaaaaaaaaaaaaaaaaaaX......",
    ".......XaaaaaaaaaaaaaaaaaaaaaaaaaX......",
    "......XaaaaaaaaaaaaaaaaaaaaaaaaaaX......",
    "......XaaaaaaaaaaaaaaaaaaaaaaaaaaaX.....",
    "......XaaaaaaaaaaaaaaaaaaaaaaaaaaaX.....",
    "......XaaaaaaaaaaaaaaaaaaaaaaaaaaaX.....",
    ".....XaaaaaaaaaaaaaaaaaaaaaaaaaaaaX.....",
    ".....XaaaaaaaaXaaaaaaaXaaaaaaaXXaaaX....",
    "......XaaaaaaXXaaaaaaaXXaaaaaaX.XaaX....",
    ".......XaaaaX..XaaaaaX..XaaaaX...XX.....",
    ".......XaaaX....XaaaX...XaaaaX..........",
    "........XXX.....XaaaX....XaaX...........",
    ".................XXX......XX............",
};
DRAWING_CHECK(kWraithStrikes, kInks);

// The stone golem: a gem in its chest; then its two fists in the air
inline constexpr const char *const kGolem[] = {
    "........................................",
    "........................................",
    "..............XXXXXXXXXXXX..............",
    ".............XhhhhhhhhhhhhX.............",
    "............XhggggggggggggeX............",
    "............XhggggggggggggfX............",
    "............XhfgfgfgfgfgfgeX............",
    "............XhgKKKKfgKKKKffX............",
    "............XhfKOYKgfKOYKgeX............",
    "............XggKKKKfgKKKKfeX............",
    "............XhfgfgfgfgfgfgeX............",
    "............XggfgfgfgfgfgfeX............",
    "............XhffKKKKKKKKffeX............",
    "..XXXXX.....XgffffffffffffeX.....XXXXX..",
    ".XhhhhhX..XXXXeeeeeeeeeeeeXXXX..XhhhhhX.",
    "XhgggggeXXhhhhhhhhhhhhhhhhhhhhXXhgggggfX",
    "XhgggggfXggggggggggggggggggggggXhgggggeX",
    "XhgggggehgggggggggggggggggggeggehgggggfX",
    "XhfgfgffhggggggggggggggggggegggfhgfgfgeX",
    "XhgfgfgehggggggggggggggggggegggehfgfgffX",
    "XhfgfgffhgegfgfgfgfgYgfgfgegfgffggfgfgeX",
    "XggfgfgehfgeefgfgfYYYYYfgegfgfgehfgfgffX",
    "XhfgfgfehgfgfeegfgYYYYOgfefgfgffggfgfgeX",
    "XggfgfgehfgfgfgeeYYYYOOOefgfgfgehfgfgfeX",
    "XhfgfgfeggfgfgfgfeYYOOOgfefgfgffggfgfgeX",
    "XgfffffehfgfgfgfgeOOOOOfgegfgfgehfffffeX",
    "XhfffffeggfgfgfgegfgOgfgfgegfgfegfffffeX",
    "XgfffffehfgfgfgfefgfgfgfgfefgfgegfffffeX",
    ".XhhhhhhggfgfgfgegfgfgfgfgfefgfehhhhhhX.",
    "XhggggggffffffffeffffffffffefffhggggggfX",
    "XhggggggfffffffefffffffffffffffhggggggfX",
    "XhggggggfffffffefffffffffffffffhggggggfX",
    "XhggggggeffffffffffffffffffffffhggggggeX",
    "XhgfgfgffXeeeeeeeeeeeeeeeeeeeeXhgfgfgffX",
    "XhfgfgfgeXXhgggggfXXXXhgggggeXXhfgfgfgeX",
    "XggfgfgffXXhgggggeX..XhgggggfXXggfgfgffX",
    ".XeeeeeeX.XhfgfgffX..XhgfgfgeX.XeeeeeeX.",
    "..XXXXXX..XggfgfgeX..XhfgfgffX..XXXXXX..",
    "..........XhfgfgffX..XggfgfgeX..........",
    "..........XggfgfgeX..XhfgfgfeX..........",
    "..........XhfgfgfeX..XggfgfgeX..........",
    "..........XgfffffeX..XhfffffeX..........",
    "..........XgfffffeX..XgfffffeX..........",
    "...........XeeeeeX....XeeeeeX...........",
};
DRAWING_CHECK(kGolem, kInks);

inline constexpr const char *const kGolemStrikes[] = {
    "........................................",
    "..XXXXXX........................XXXXXX..",
    ".XhhhhhhX.....XXXXXXXXXXXX.....XhhhhhhX.",
    "XhggggggfX...XhhhhhhhhhhhhX...XhggggggfX",
    "XhggggggfX..XhggggggggggggeX..XhggggggfX",
    "XhggggggfX..XhggggggggggggfX..XhggggggfX",
    "XhggggggeX..XhfgfgfgfgfgfgeX..XhggggggeX",
    "XhgfgfgffX..XhgKKKKfgKKKKffX..XhgfgfgffX",
    "XhfgfgfgeX..XhfKOYKgfKOYKgeX..XhfgfgfgeX",
    "XggfgfgffX..XggKKKKfgKKKKfeX..XggfgfgffX",
    "XheeeeeeX...XhfgfgfgfgfgfgeX...XeeeeeeeX",
    "XhgfgfgeX...XggfgfgfgfgfgfeX...XhfgfgffX",
    "XhfgfgffX...XhffKKKKKKKKffeX...XggfgfgeX",
    "XggfgfgeX...XgffffffffffffeX...XhfgfgffX",
    "XhfgfgfeX.XXXXeeeeeeeeeeeeXXXX.XggfgfgeX",
    "XggfgfgeXXhhhhhhhhhhhhhhhhhhhhXXhfgfgfeX",
    "XhfgfgfeXggggggggggggggggggggggXggfgfgeX",
    "XgfffffehgggggggggggggggggggeggehfffffeX",
    "XhfffffehggggggggggggggggggegggfgfffffeX",
    "XgfffffehggggggggggggggggggegggegfffffeX",
    ".XeeeeeXhgegfgfgfgfgYgfgfgegfgffXeeeeeX.",
    "..XXXXXXhfgeefgfgfYYYYYfgegfgfgeXXXXXX..",
    ".......XhgfgfeegfgYYYYOgfefgfgffX.......",
    ".......XhfgfgfgeeYYYYOOOefgfgfgeX.......",
    ".......XggfgfgfgfeYYOOOgfefgfgffX.......",
    ".......XhfgfgfgfgeOOOOOfgegfgfgeX.......",
    ".......XggfgfgfgegfgOgfgfgegfgfeX.......",
    ".......XhfgfgfgfefgfgfgfgfefgfgeX.......",
    ".......XggfgfgfgegfgfgfgfgfefgfeX.......",
    ".......XhfffffffeffffffffffefffeX.......",
    ".......XgffffffefffffffffffffffeX.......",
    ".......XgffffffefffffffffffffffeX.......",
    "........XffffffffffffffffffffffX........",
    ".........XeeeeeeeeeeeeeeeeeeeeX.........",
    "..........XhgggggfXXXXhgggggeX..........",
    "..........XhgggggeX..XhgggggfX..........",
    "..........XhfgfgffX..XhgfgfgeX..........",
    "..........XggfgfgeX..XhfgfgffX..........",
    "..........XhfgfgffX..XggfgfgeX..........",
    "..........XggfgfgeX..XhfgfgfeX..........",
    "..........XhfgfgfeX..XggfgfgeX..........",
    "..........XgfffffeX..XhfffffeX..........",
    "..........XgfffffeX..XgfffffeX..........",
    "...........XeeeeeX....XeeeeeX...........",
};
DRAWING_CHECK(kGolemStrikes, kInks);

// The watcher: an eye with eyes around it; then its iris on fire, its teeth apart
inline constexpr const char *const kWatcher[] = {
    "............XWWWX......XWWWX............",
    "...........XWWWWWX....XWWWWWX...........",
    "...........XWWKRWX....XWWKRWX...........",
    ".....XXX...XWWWWWX...XkWWWWWX....XXX....",
    "....XWWWX..XkWWWX....XkjWWWX....XWWWX...",
    "...XWWWWWX.XkjjX....XkkjXXX...XXWWWWWX..",
    "...XWWKRWX..XkjX....XkjjX....XkkWWKRWX..",
    "...XWWWWWX..XjjjX...XkjjX...XkkjWWWWWX..",
    "....XWWWjX..XkjjjXXXXkjjX..XkkjjXWWWX...",
    ".....XjjkjX..XjjlllllklkkXXXkkjX.XXX....",
    "......XjjjkXXXllllllllklkkkkjjX.........",
    ".......XkjjjlllllllllllklkkkkjX.........",
    "........XkllllllllllllllklkkkkjX....XXX.",
    "........XlllllllllllWllklklkkkkjXXXXWWWX",
    ".......XllllllllWWWWWWWWWlkkkkjkjkkWWWWW",
    "......XllllllllWWWWWWWWWWWkkkkkjjikWWKRW",
    "......XllllllWWWWWWYYYWWWWWWkkjkjjjWWWWW",
    ".....XlllllllWWWWYYYYOYRWWWWkkkjjjjXWWWX",
    ".....XllllllWWWWYWWKKKOORWWWWkjkjjiXXXX.",
    "....XkllllllWWWWYYYKKKORRWWWWjkjjjjiX...",
    "....XlllllllWWWYYYKKKKKORRWWWkjjjjiiX...",
    "....XklllllWWWWOYOKKKKKRRRWWWWjjjijiX...",
    "....XlklllllWWWOOOKKKKKRRRWWWkjjjjiiX...",
    "....XklkllllWWWWOOOKKKRRRWWWWjjjjiiiX...",
    "...XklklklklWWWWRRRKKKRRRWWWWjjjijiiiX..",
    "....XkjjjklklWWWWRRRRRRRWWWWjjjijiiiX...",
    "....XkjjilklkWWWWWWRRRWWWWWWjjijiiiiX...",
    "....XkiiikkkkkkWWWWWWWWWWWjjjijjjiiiX...",
    "....XkkkkkkkkkkkWWWWWWWWWjjjijijjiiiX...",
    "....XjkkkkkkkkkkkjkjWjjjjjjijiiiiiiiX...",
    ".....XjkjkjkjkjkjkjkjjjjjjijiiiiiiiX....",
    ".....XjjkjkjkjkjkjjjjjjjjijiiiiiiiiX....",
    "......XjjjjjjkjjKKKKKKKKKjiiiiiiiiX.....",
    "......XijjjiKWKKWKKWKKWKKWKKKiiiiiX.....",
    ".......XiiiiKWKKWKKWKKWKKWKKKKiiiX......",
    "........XijiKKWKKWKKWKKWKKWKKiiiX.......",
    ".........XiiijijKKKKKKKKKiiiiiiX........",
    "..........XXiiiiiiiiiiiiiiiiiXX.........",
    "............XXiiiiiiiiiiiiiXX...........",
    "..............XXiiiiiiiiiXX.............",
    "................XXXXXXXXX...............",
    "........................................",
    "........................................",
    "........................................",
};
DRAWING_CHECK(kWatcher, kInks);

inline constexpr const char *const kWatcherStrikes[] = {
    "............XWWWX......XWWWX............",
    "...........XWWWWWX....XWWWWWX...........",
    "...........XWWKRWX....XWWKRWX...........",
    ".....XXX...XWWWWWX...XkWWWWWX....XXX....",
    "....XWWWX..XkWWWX....XkjWWWX....XWWWX...",
    "...XWWWWWX.XkjjX....XkkjXXX...XXWWWWWX..",
    "...XWWKRWX..XkjX....XkjjX....XkkWWKRWX..",
    "...XWWWWWX..XjjjX...XkjjX...XkkjWWWWWX..",
    "....XWWWjX..XkjjjXXXXkjjX..XkkjjXWWWX...",
    ".....XjjkjX..XjjlllllklkkXXXkkjX.XXX....",
    "......XjjjkXXXllllllllklkkkkjjX.........",
    ".......XkjjjlllllllllllklkkkkjX.........",
    "........XkllllllllllllllklkkkkjX....XXX.",
    "........XlllllllllllWllklklkkkkjXXXXWWWX",
    ".......XllllllllWWWWWWWWWlkkkkjkjkkWWWWW",
    "......XllllllllWWWWWWWWWWWkkkkkjjikWWKRW",
    "......XllllllWWWWWWOOOWWWWWWkkjkjjjWWWWW",
    ".....XlllllllWWWWOOOORORWWWWkkkjjjjXWWWX",
    ".....XllllllWWWWOWWKKKRRRWWWWkjkjjiXXXX.",
    "....XkllllllWWWWOOOKKKRRRWWWWjkjjjjiX...",
    "....XlllllllWWWOOOKKKKKRRRWWWkjjjjiiX...",
    "....XklllllWWWWRORKKKKKRRRWWWWjjjijiX...",
    "....XlklllllWWWRRRKKKKKRRRWWWkjjjjiiX...",
    "....XklkllllWWWWRRRKKKRRRWWWWjjjjiiiX...",
    "...XklklklklWWWWRRRKKKRRRWWWWjjjijiiiX..",
    "....XkjjjklklWWWWRRRRRRRWWWWjjjijiiiX...",
    "....XkjjilklkWWWWWWRRRWWWWWWjjijiiiiX...",
    "....XkiiikkkkkkWWWWWWWWWWWjjjijjjiiiX...",
    "....XkkkkkkkkkkkWWWWWWWWWjjjijijjiiiX...",
    "....XjkkkkkkkkkkkjkjKjjjjjjijiiiiiiiX...",
    ".....XjkjkjkjkjKKKKKKKKKKKijiiiiiiiX....",
    ".....XjjkjkjkWKKWKKWKKWKKWKKiiiiiiiX....",
    "......XjjjjjKWKKWKKWKKWKKWKKKiiiiiX.....",
    "......XijjjiKKKKKKKKKKKKKKKKKiiiiiX.....",
    ".......XiiiiKKKKKKKKKKKKKKKKKKiiiX......",
    "........XijiKKKKKKKKKKKKKKKKKiiiX.......",
    ".........XiiKKKKKKKKKKKKKKKKKiiX........",
    "..........XXiKWKKWKKWKKWKKWKiXX.........",
    "............XXiKKKKKKKKKKKiXX...........",
    "..............XXiiiiKiiiiXX.............",
    "................XXXXXXXXX...............",
    "........................................",
    "........................................",
    "........................................",
};
DRAWING_CHECK(kWatcherStrikes, kInks);

// The mummy: a strip of cloth that hangs; then its arms out
inline constexpr const char *const kMummy[] = {
    ".................XXXoXXX................",
    "................XpppmmmmX...............",
    "...............XppmmppoonX..............",
    "..............XmmmpppppoonX.............",
    ".............XmmmmppppooonmX............",
    ".............XppppmmmoooonmX............",
    ".............XppppppommmmmmX............",
    ".............XpKKKKKKKKKKmnX............",
    "............XooKKOYKKKOYKnmmX...........",
    ".............XmKKKKKKKKKKmmX............",
    ".............XmmmmmononnmmmX............",
    ".............XononommnnmmmmX............",
    ".............XnononnnmmmmmmX............",
    "..............XnnnnnnmmmmmX.............",
    "......XXXXXXXXppmnmmmmmmmpXXXXXXXXX.....",
    ".....XoooooooommmmmmmmmmoooooommmmmX....",
    ".....XoooooooommmmmmmooooooooommmmmX....",
    ".....XoooooommoooooommoooooommoooooX....",
    ".....XmmmmmmnooooooooommmmmmnonononX....",
    "....XnommmmmonononononmmmmmmnnonononX...",
    "....XmmononommmononommnononommnononoX...",
    "....XnnnnnnnonommmmmononononnnmmmmmmX...",
    "....XnnnnnnnnonmmmmmnonononomnnmmmmmX...",
    "....XmmnnnnnommnononmmmnononmmmnnnnnX...",
    "....XnnmmmmmmonononononmmmmmmnnnnnnnX...",
    "...XnmnmmmmmmnononononommmmmmXnmnmnmnX..",
    "...XmmmponmpnmmonononmmononomXmnpponmX..",
    "...XmppppononnnmmmmmmnnnnnnnmXnmmmmmnX..",
    "...XmpppoompnnnnmmmmmnnnnnnnmXpmmmmmmX..",
    "...XpmmmonmXnmmmnnnnnmmnnnnnXXmopoonmX..",
    "...XoooommmXmnnnnnnnnnnmmmmmXnoooonnmX..",
    "....XnnmmmX.XmmmmmmmmmmmmmmXXnXnnmmmX...",
    ".....XmmmX..XpmmoomXXmmmoomXXnXXmmmX....",
    "......XXX...XpoommmXXpoooonXXnX.XXX.....",
    "............XpnommmXXmnonomX.XnX........",
    "............XpmmonnXXpmmonnX.XnX........",
    "............XmnonomXXpnommmX.XnX........",
    "............XmononmXXoonmmmX.XnX........",
    "............XpmmmomXXpmmnomX..X.........",
    "............XoonommXXmononmX............",
    "............XpnnnmmXXmnnnnmX............",
    "............XonmmnmXXommmnmX............",
    "............XmmnnnmXXonnnmmX............",
    ".............XmmmmX..XmmmmX.............",
};
DRAWING_CHECK(kMummy, kInks);

inline constexpr const char *const kMummyStrikes[] = {
    ".................XXXoXXX................",
    "................XpppmmmmX...............",
    "...............XppmmppoonX..............",
    "..............XmmmpppppoonX.............",
    ".............XmmmmppppooonmX............",
    ".............XppppmmmoooonmX............",
    ".............XppppppommmmmmX............",
    ".............XpKKKKKKKKKKmnX............",
    "............XooKKOYKKKOYKnmmX...........",
    ".............XmKKKKKKKKKKmmX............",
    ".............XmmmmmononnmmmX............",
    ".............XononommnnmmmmX............",
    ".............XnononnnmmmmmmX............",
    "..............XnnnnnnmmmmmX.............",
    "......XXXXXXXXppmnmmmmmmmpXXXXXXXXX.....",
    ".....XoooooooommmmmmmmmmoooooommmmmX....",
    ".....XnonononommmmmmmooooooonommmmmX....",
    "....XmonononmmoooooommoooooommononomX...",
    "....XnmmmmmmoooooooooommmmmmmnnnpponX...",
    "...XnppmmmmmonononononmmmmmmnXnpppponX..",
    "...XmmmpoompmmmononommnononomXppppoomX..",
    "...XpopoonmoonommmmmononononnXmmmmmmmX..",
    "...XmooonnmpnonmmmmmnonononomXommmmmmX..",
    "....XmmmmmXoommnononmmmnononmXXnnmmmX...",
    ".....XmmmXXmmonononononmmmmmmX.XmmmX....",
    "......XXX.XmmnononononommmmmmX..XXX.....",
    "..........XpnmmonononmmononomX..........",
    "..........XonnnmmmmmmnnnnnnnmX..........",
    "..........XpnnnnmmmmmnnnnnnnmX..........",
    "...........XnmmmnnnnnmmnnnnnXX..........",
    "...........XmnnnnnnnnnnmmmmmXnX.........",
    "............XmmmmmmmmmmmmmmXXnX.........",
    "............XpmmoomXXmmmoomXXnX.........",
    "............XpoommmXXpoooonXXnX.........",
    "............XpnommmXXmnonomX.XnX........",
    "............XpmmonnXXpmmonnX.XnX........",
    "............XmnonomXXpnommmX.XnX........",
    "............XmononmXXoonmmmX.XnX........",
    "............XpmmmomXXpmmnomX..X.........",
    "............XoonommXXmononmX............",
    "............XpnnnmmXXmnnnnmX............",
    "............XonmmnmXXommmnmX............",
    "............XmmnnnmXXonnnmmX............",
    ".............XmmmmX..XmmmmX.............",
};
DRAWING_CHECK(kMummyStrikes, kInks);

// ======================= the party =======================
//
// Four faces of the same size, in the corners of the display.

// The fighter: a helmet, a brown beard
inline constexpr const char *const kFighter[] = {
    "....uuuuuu....",
    "...uUUUUUUu...",
    "..uUUvvUUUUu..",
    "..uUUvUUUUUu..",
    "..uuuuuuuuuu..",
    "..uKssssssKu..",
    "..uKWKssWKKu..",
    "..uUssSSssUu..",
    "..uUsssSssUu..",
    "...utttttttu..",
    "...uttssttu...",
    "..rrttttttrr..",
    ".rrrrttttrrrr.",
};
DRAWING_CHECK(kFighter, kInks);

// The mage: a pointed hat
inline constexpr const char *const kMage[] = {
    "......PP......",
    ".....PPPP.....",
    "....PPPPPP....",
    "...PPPYPPPP...",
    ".PPPPPPPPPPPP.",
    "...tssssssst..",
    "..ttWKssWKst..",
    "..ttsssSsstt..",
    "..ttssssssttt.",
    "..tttsRRsttt..",
    "..ttt.ss.ttt..",
    "..PPPPPPPPPP..",
    ".PPPPYYYYPPPP.",
};
DRAWING_CHECK(kMage, kInks);

// The archer: fair hair, pointed ears
inline constexpr const char *const kArcher[] = {
    ".....yyyy.....",
    "...yyYYYYyy...",
    "..yYYYYYYYYy..",
    "..yYYYYYYYYy..",
    "..yYssssssYy..",
    ".ssysGKsGKys..",
    "..sysssSssys..",
    "..yssssSsssy..",
    "..yysssssSyy..",
    "..yy.sRRs.yy..",
    "..yy..ss..yy..",
    "...GGGGGGGG...",
    "..GGGGGGGGGG..",
};
DRAWING_CHECK(kArcher, kInks);

// The priest: a white beard
inline constexpr const char *const kPriest[] = {
    "....wwwwww....",
    "...wsssssssw..",
    "..wsssssssss..",
    "..wsssssssSs..",
    "..wwwsssswww..",
    "..sWKssssWKs..",
    "..ssssSSssss..",
    "..swwwSSwwws..",
    "..wwwwwwwwww..",
    "..wwwwRRwwww..",
    "...wwwwwwww...",
    "..BBwwwwwwBB..",
    ".BBBBwwwwBBBB.",
};
DRAWING_CHECK(kPriest, kInks);

// ======================= what one finds =======================

// A potion
inline constexpr const char *const kPotion[] = {
    ".....tt.....",
    ".....vv.....",
    ".....vv.....",
    "....vRRv....",
    "...vRRRRv...",
    "..vRROORRv..",
    "..vROORRRv..",
    "..vRRRRRRv..",
    "...vvvvvv...",
    "............",
};
DRAWING_CHECK(kPotion, kInks);

// A heap of gold
inline constexpr const char *const kGold[] = {
    "............",
    "............",
    "............",
    "......YY....",
    "....YYyyYY..",
    "...YyyyyyyY.",
    "..YYYyyYYYyy",
    ".YyyyYYyyyYy",
    ".yyyyyyyyyyy",
    "............",
};
DRAWING_CHECK(kGold, kInks);

// A chest: once open, light comes out of its lid, the first rows
inline constexpr const char *const kChest[] = {
    "............",
    "...TTTTTT...",
    "..TttttttT..",
    ".TttttttttT.",
    ".yyyyYYyyyy.",
    ".TtttYYtttT.",
    ".TttttttttT.",
    ".TttttttttT.",
    ".yyyyyyyyyy.",
    "............",
};
DRAWING_CHECK(kChest, kInks);

// ======================= on the walls =======================

// A torch: its bracket. The flame is drawn by the code (dungeon_view.cpp), on the first five rows.
inline constexpr const char *const kTorch[] = {
    ".......",
    ".......",
    ".......",
    ".......",
    ".......",
    ".uuuuu.",
    ".uTtTu.",
    "..TtT..",
    "..TtT..",
    "..Ttt..",
    ".uuuuu.",
    "...T...",
    "...t...",
    ".......",
};
DRAWING_CHECK(kTorch, kInks);

// What hangs here and there on the walls, one for each place: a niche with a skull (the crypt)
inline constexpr const char *const kSkull[] = {
    "................",
    "....KKKKKKKK....",
    "...KKKKKKKKKK...",
    "..KKKooppooKKK..",
    "..KKoppppppoKK..",
    "..KKppppppppKK..",
    "..KKpKKppKKpKK..",
    "..KKpKRppRKpKK..",
    "..KKoppKKppoKK..",
    "..KKKoppppoKKK..",
    "..KKKpKpKpKKKK..",
    "..KKKnpnpnnKKK..",
    "..KKKKKKKKKKKK..",
    "..KKKKKKKKKKKK..",
    "..nnnnnnnnnnnn..",
    "................",
};
DRAWING_CHECK(kSkull, kInks);

// The mouth of a pipe (the sewers): what runs out goes on to the floor
inline constexpr const char *const kPipe[] = {
    "................",
    ".....uuuuuu.....",
    "....uUUUUUUu....",
    "...uUKKKKKKUu...",
    "...uUKKKKKKUu...",
    "...uUK3333KUu...",
    "...uU333343Uu...",
    "....u343333u....",
    ".....333343.....",
    ".....334333.....",
    ".....333333.....",
    ".....343334.....",
    ".....333333.....",
    ".....334333.....",
    "....33333433....",
    "...3334333333...",
};
DRAWING_CHECK(kPipe, kInks);

// A sun with an eye (the temple)
inline constexpr const char *const kSun[] = {
    "................",
    ".......r........",
    "..r....r....r...",
    "...r..rrr..r....",
    "....rYYYYYr.....",
    "....YYOOOYY.....",
    "...rYOKKKOYr....",
    ".rrrYOKWKOYrrr..",
    "...rYOKKKOYr....",
    "....YYOOOYY.....",
    "....rYYYYYr.....",
    "...r..rrr..r....",
    "..r....r....r...",
    ".......r........",
    "................",
    "................",
};
DRAWING_CHECK(kSun, kInks);

// A shield (the forge)
inline constexpr const char *const kShield[] = {
    "................",
    "..uUUUUUUUUUUu..",
    "..UrrrrYYrrrrU..",
    "..UrrrrYYrrrrU..",
    "..UrrrrYYrrrrU..",
    "..UYYYYYYYYYYU..",
    "..UYYYYYYYYYYU..",
    "..UrrrrYYrrrrU..",
    "..UrrrrYYrrrrU..",
    "..uUrrrYYrrrUu..",
    "...UrrrYYrrrU...",
    "...uUrrYYrrUu...",
    "....uUrYYrUu....",
    ".....uUYYUu.....",
    "......uUUu......",
    "................",
};
DRAWING_CHECK(kShield, kInks);

// ======================= the places =======================

struct PlaceColors {
  const char *name;
  Rgb wall[3];   // the stones: their edges in the light, their face, their edges in the shadow
  Rgb gap;       // between them
  Rgb floor[2];  // the slabs, light and dark
  Rgb roof;
  Rgb fog;       // added to all that is seen
  Rgb torch;     // the light of the torches
  int wide, high;  // of a stone of the walls, in pixels, 32 to a cell
  Drawing hung;  // 16 x 16, on some of the walls
};
// In the order of a tour, and of the option `place`.
enum PlaceIndex : int { CRYPT, SEWERS, TEMPLE, FORGE };
inline constexpr PlaceColors kPlaces[] = {
    {"THE CRYPT", {{156, 148, 172}, {116, 108, 136}, {82, 76, 104}}, {40, 34, 56}, {{92, 86, 104}, {66, 60, 80}},
     {44, 38, 60}, {6, 4, 12}, {255, 170, 80}, 8, 6, drawing(kSkull)},
    {"THE SEWERS", {{126, 146, 104}, {90, 112, 82}, {58, 78, 62}}, {22, 40, 34}, {{56, 92, 84}, {36, 66, 66}},
     {26, 44, 38}, {2, 10, 8}, {236, 226, 120}, 8, 4, drawing(kPipe)},
    {"THE TEMPLE", {{238, 202, 136}, {202, 160, 98}, {154, 114, 70}}, {94, 62, 42}, {{190, 150, 96}, {156, 118, 74}},
     {96, 68, 46}, {16, 8, 4}, {255, 190, 90}, 16, 8, drawing(kSun)},
    {"THE FORGE", {{128, 92, 92}, {90, 62, 68}, {58, 40, 50}}, {226, 84, 20}, {{76, 52, 56}, {54, 36, 44}},
     {34, 22, 28}, {14, 3, 2}, {255, 130, 50}, 11, 8, drawing(kShield)},
};
inline constexpr int kPlaceCount = int(sizeof(kPlaces) / sizeof(kPlaces[0]));

// The sewers: moss on the stones, what runs out of the pipes, the water in the middle of the floor, dark to light
inline constexpr Rgb kMoss(90, 200, 70), kSludge(92, 200, 74), kWater[2] = {{40, 120, 80}, {90, 200, 110}};
// The door: its planks, the gap between two of them, its iron bars, its lock. The stairs: the dark at the bottom
inline constexpr Rgb kPlanks(150, 92, 46), kPlankGap(52, 28, 16), kBars[2] = {{96, 100, 120}, {150, 156, 176}};
inline constexpr Rgb kLock(255, 214, 90), kDepths(4, 4, 10);

// ======================= the light of what burns =======================

inline constexpr Rgb kFlame(255, 250, 200);                             // the heart of a torch's flame
inline constexpr Rgb kStruck(255, 255, 255), kFalling(255, 180, 80);    // a monster that is hit, that dies
inline constexpr Rgb kSmoke(200, 190, 210);                             // what is left of it
inline constexpr Rgb kOpenLid[2] = {{255, 240, 150}, {120, 60, 20}};    // the lid of the open chest, top and bottom
inline constexpr Rgb kFireball(255, 120, 30), kFireballHeart(255, 240, 180), kFireballTail(255, 90, 20);
inline constexpr Rgb kFireBurst(255, 130, 40), kFireRing(255, 230, 140);
inline constexpr Rgb kArrow(230, 200, 140), kArrowHead(255, 255, 255);
inline constexpr Rgb kBlade(230, 244, 255), kMace(255, 210, 120), kMaceRing(255, 220, 130);
inline constexpr Rgb kClaw(255, 40, 40), kClawEdge(255, 180, 160), kPain(220, 20, 20);

// ======================= what is written, the corners =======================

inline constexpr const char *kPartyNames[4] = {"BRAN", "ZORA", "LIN", "ODO"};
inline constexpr const char *kMonsterNames[5] = {"GREEN SLIME", "WRAITH", "STONE GOLEM", "WATCHER", "MUMMY"};
// The line of text and the figures: a loss, a hit or gold, good news, the door, the stairs
inline constexpr Rgb kLossInk(255, 90, 70), kHitInk(255, 226, 96), kGoodInk(120, 240, 120), kDoorInk(220, 220, 220);
inline constexpr Rgb kStairsInk(130, 200, 255), kUnderFigure(20, 6, 10);
inline constexpr Rgb kLevelInk(230, 220, 240), kNameInk(255, 240, 220);
inline constexpr Rgb kStrength(255, 70, 60), kStrengthBack(70, 16, 20);  // of a monster
// The life of each one: well, wounded, dying; what is lost
inline constexpr Rgb kWell(90, 220, 90), kWounded(255, 200, 60), kDying(255, 70, 50), kLostLife(50, 14, 18);
// Behind a face that is hurt, over it; behind one that strikes
inline constexpr Rgb kHurtBack(255, 40, 40), kHurtFace(255, 60, 50), kActsBack(255, 220, 120);
inline constexpr Rgb kMapFloor(16, 14, 22);  // its walls: the light edges of the stones

}  // namespace dungeon
}  // namespace megazillo
