#pragma once
// The drawings of the demons effect (demons.cpp, demons_view.cpp) and the colours of its places. No code here: rows of
// letters, one letter per pixel, '.' transparent. To change a drawing, change its letters (or add and remove whole rows
// and columns: every row of a drawing has the same length); to change a colour, change it in kInks, or in the colours
// of a place. The build stops, and names the drawing, when something does not fit. All drawn for this display.
#include "drawing.h"

namespace megazillo {
namespace demons {

using zilloscope::Rgb;

// ======================= the colours of the drawings =======================

inline constexpr Ink kInks[] = {
    // outline, dark of a mouth, white
    {'X', {12, 6, 10}},
    {'K', {18, 6, 10}},
    {'W', {255, 255, 246}},
    // fire: eyes, flames, embers
    {'Y', {255, 236, 110}},
    {'O', {255, 146, 36}},
    {'R', {226, 40, 26}},
    // the fiend's hide, dark to light
    {'a', {70, 34, 22}},
    {'b', {122, 64, 38}},
    {'c', {170, 98, 56}},
    {'d', {214, 142, 86}},
    // the brute's
    {'e', {92, 32, 70}},
    {'f', {150, 62, 104}},
    {'g', {204, 104, 136}},
    {'h', {246, 160, 172}},
    // the lord's
    {'i', {92, 14, 20}},
    {'j', {150, 28, 26}},
    {'k', {206, 56, 36}},
    {'l', {246, 112, 66}},
    // horn and bone
    {'m', {150, 134, 104}},
    {'n', {240, 228, 190}},
    // fur, wood, leather
    {'t', {62, 36, 22}},
    {'u', {106, 64, 36}},
    {'v', {152, 98, 54}},
    // the soldier's sleeves, his gloves
    {'q', {40, 58, 40}},
    {'r', {66, 92, 58}},
    {'s', {100, 130, 80}},
    {'G', {70, 44, 30}},
    {'H', {124, 80, 50}},
    {'I', {180, 124, 80}},
    // steel, dark to light
    {'1', {30, 32, 42}},
    {'2', {58, 62, 78}},
    {'3', {96, 102, 122}},
    {'4', {150, 158, 178}},
    {'5', {214, 220, 234}},
    // green paint, dark to light
    {'6', {22, 64, 34}},
    {'7', {38, 106, 50}},
    {'8', {70, 156, 70}},
    {'9', {130, 210, 110}},
};

// His face, in the bar.
inline constexpr Ink kFaceInks[] = {
    {'h', {40, 28, 30}},     // hair
    {'H', {70, 50, 48}},     // light on it
    {'r', {220, 40, 40}},    // headband
    {'R', {150, 20, 30}},    // its shadow
    {'l', {232, 170, 120}},  // skin: light
    {'s', {196, 132, 88}},   // skin
    {'S', {150, 92, 60}},    // skin: shadow
    {'E', {250, 250, 250}},  // eyes
    {'M', {90, 30, 26}},     // mouth
    {'g', {80, 110, 70}},    // collar
};
inline constexpr Rgb kPupil(30, 20, 40), kBrow(90, 50, 40), kShutEye(60, 20, 20), kScratch(170, 20, 20);
inline constexpr Rgb kOpenMouth(40, 6, 10), kTeeth(255, 255, 255);

// The bar: its stone, the grooves between its parts, what is written on it.
inline constexpr Rgb kBar(92, 86, 78), kGroove(30, 28, 26), kGrooveLight(130, 122, 110), kFaceBack(40, 38, 36);
inline constexpr Rgb kWellInk(255, 70, 50), kWoundedInk(255, 150, 40), kDyingInk(255, 220, 60);  // the shells, his life
inline constexpr Rgb kLifeCross(80, 220, 90), kShieldGreen(90, 200, 120);
inline constexpr Rgb kLabel(200, 190, 170), kCount(255, 210, 90), kUnderText(20, 0, 0);
// The cards, at the start and at the end of a map.
inline constexpr Rgb kTitle(230, 220, 210), kUnderTitle(40, 0, 0), kScore(220, 210, 200), kScoreCount(255, 90, 60);

// ======================= the places =======================

struct PlaceColors {
  const char *name;
  Rgb fog;      // added to all that is seen
  Rgb pool[2];  // dark, light
  Rgb sky[2];   // high, low
  Rgb hill;     // under the sky
  Rgb ink;      // of what is written, of the gate
  bool stars;
};
// In the order of a tour, and of the option `place`.
enum PlaceIndex : int { BASE, CITADEL, FOUNDRY, INFERNO };
inline constexpr PlaceColors kPlaces[] = {
    {"MOON BASE", {6, 8, 12}, {{40, 150, 40}, {130, 240, 70}}, {{8, 8, 24}, {40, 40, 80}}, {44, 42, 60},
     {120, 255, 120}, true},
    {"THE CITADEL", {8, 4, 14}, {{20, 50, 120}, {60, 130, 210}}, {{40, 16, 70}, {180, 80, 120}}, {36, 20, 50},
     {200, 150, 255}, true},
    {"THE FOUNDRY", {12, 6, 3}, {{210, 60, 10}, {255, 190, 50}}, {{70, 30, 20}, {240, 140, 50}}, {50, 24, 20},
     {255, 190, 80}, false},
    {"INFERNO", {16, 2, 2}, {{190, 30, 6}, {255, 150, 30}}, {{70, 0, 0}, {250, 80, 20}}, {60, 6, 10},
     {255, 120, 80}, false},
};
inline constexpr int kPlaceCount = int(sizeof(kPlaces) / sizeof(kPlaces[0]));

// The stones (their patterns are in demons_stones.cpp). Each place has a wall, a second one here and there, the wall of
// the passages, a floor and a ceiling.
// The moon base: panels with a line of lamps; computers; ribbed passages; slabs of steel; a lamp in the ceiling
inline constexpr Rgb kPanel(112, 120, 116), kLampLine(255, 180, 80), kLampGap(90, 60, 30), kLampEdge(50, 54, 60);
inline constexpr Rgb kRack(96, 98, 108), kRackPost(150, 156, 160), kRackBack(16, 24, 24);
inline constexpr Rgb kLedGreen(70, 255, 110), kLedRed(255, 70, 60), kLedOff(20, 50, 34), kLedBlink(90, 255, 130);
inline constexpr Rgb kRib(140, 112, 80), kRibDark(90, 70, 50);
inline constexpr Rgb kSteelSlabs[2] = {{72, 74, 80}, {84, 86, 92}};
inline constexpr Rgb kCeilingPanel(70, 72, 80), kCeilingLamp(225, 235, 255);
// The citadel: green blocks, from one tone to the other; a mask of stone; small bricks; tiles; a vault
inline constexpr Rgb kBlocks[2] = {{54, 110, 84}, {92, 150, 112}};
inline constexpr Rgb kMask(120, 160, 126), kMaskWall(60, 104, 84), kMaskEyes(255, 90, 40), kMaskMouth(30, 10, 14);
inline constexpr Rgb kSmallBricks(112, 92, 78), kTiles[2] = {{80, 62, 60}, {104, 82, 70}}, kVault(56, 46, 62);
// The foundry: rusted plates, from one tone to the other, and their rivets; pipes; stripes of warning; a grating; beams
inline constexpr Rgb kRust[2] = {{140, 78, 46}, {92, 56, 44}}, kRivet(220, 190, 150);
inline constexpr Rgb kPipe(190, 90, 44), kPipeRing(170, 160, 150), kPipeBack(34, 22, 20);
inline constexpr Rgb kConcrete(106, 92, 84), kStripes[2] = {{30, 26, 24}, {230, 180, 40}};
inline constexpr Rgb kGrating(104, 92, 84), kGratingHoles(52, 42, 40), kBeams(66, 50, 46);
// Inferno: red rock and its veins of fire; rows of bones; dark bricks; a floor that cracks; a vault of rock
inline constexpr Rgb kRock(150, 42, 34), kVein(255, 130, 40);
inline constexpr Rgb kBone(226, 204, 160), kBoneHoles(40, 6, 8), kBoneWall(70, 16, 18);
inline constexpr Rgb kDarkBricks(120, 50, 44), kScorched(104, 44, 36), kCrack(230, 80, 20), kRockVault(74, 22, 24);
// Everywhere: crates, the face of a step
inline constexpr Rgb kCrateFrame(176, 120, 62), kCrateBar(160, 106, 54), kCrateBoards(112, 70, 38);
inline constexpr Rgb kStepEdge(190, 180, 170), kStepFace(110, 100, 96);

// ======================= the light of what burns =======================

inline constexpr Rgb kMuzzle(255, 150, 40), kMuzzleRay(255, 236, 140), kMuzzleHeart(255, 255, 236);
inline constexpr Rgb kEmber(255, 90, 30), kEmberLight(255, 190, 70);           // of a demon that dies
inline constexpr Rgb kBurning(255, 170, 60), kAshes(34, 20, 18), kGlowingAsh(255, 120, 30);
inline constexpr Rgb kStruck(255, 240, 220);                                  // a demon that is hit
inline constexpr Rgb kHandFire(255, 150, 40);                                 // in its hands, before it throws it
inline constexpr Rgb kBallGlow(255, 90, 20), kBallHeart(255, 250, 180), kBallEdge(255, 110, 20);
inline constexpr Rgb kRocketGlow(255, 160, 60), kRocketBody(220, 224, 235);
inline constexpr Rgb kPuffHot(255, 230, 150), kPuffSmoke(170, 160, 150), kSparkFire(255, 120, 30);
inline constexpr Rgb kBlastGlow(255, 130, 30), kBlastHeart(255, 244, 170);
inline constexpr Rgb kBlastFire[4] = {{255, 250, 200}, {255, 170, 50}, {200, 70, 30}, {80, 60, 60}};  // as it cools
inline constexpr Rgb kGateSpark(255, 255, 255);
inline constexpr Rgb kStar(230, 230, 255);

// ======================= the demons: two steps, then the strike =======================
// They stand on their lowest row; 40 pixels are as high as a cell is wide.

// ---- The fiend: it throws fire from afar ----

// It walks: one foot forward
inline constexpr const char *const kFiendStep[] = {
    "...........X.........X..........",
    "..........XnX.......XnX.........",
    "..........XnX..XXX..XnX.........",
    "...........XmXXddcXXmX..........",
    "...........XmdddddccmX..........",
    "...........XmddddcdcmX..........",
    "...........XddddddccbX..........",
    "......X...XcYYdddcYYbaX...X.....",
    ".....XnX..XdRYcdccRYaaX..XnX....",
    "......XnX.XcdcdccbcbbaX.XnX.....",
    ".......XmXXcccccbbbbaaXXmX......",
    "....X...XmXXcnKnKnKnaXXmX...X...",
    "...XnX..XdddabbbaaaaacccX..XnX..",
    "....XnXXdddddaaaaaaacbcccXXnX...",
    ".....XmdddddddddadccccbcccmX....",
    "......XmdcdddddddcdccbbccmcXX...",
    ".....XddcdddddddcdccbbbaccccbX..",
    "....XddcccddddddddcbcbbacccccX..",
    "...XdddcbdcdcdddddccbbaabcccbaX.",
    "...XdddbbcdcdddddddcbaaaXcccbaX.",
    "..XdddcbXccccdddddccaaaaXcccbX..",
    "..XcdddbXXccdddddccbbaaXXccbbX..",
    "...XdddcXXbcbdcdccbbaaaXXcccaX..",
    "...XdddcXXcbbccccbbbaabXXccbaX..",
    "...XdddcXcccabbcbbbaacbXXccbaX..",
    "...XdddcXccccaabbbaaccbXXccaX...",
    "...XcddcXcccbbaXaXccccbaXbaaX...",
    "....XddbcccbbaX.XXcccccaXnnnX...",
    "....XcbbccccaaX..XbcccbbXnnnX...",
    "....XnnncccbbX....XccccaXXXX....",
    "....XnnnbcccbX....XcccbaX.......",
    ".....XXXXcccbX....XccccaX.......",
    "........XcbbbX....XcccbaX.......",
    ".......XbbbbbaX...XbcccaX.......",
    ".......XbbabaaX....XcbbXX.......",
    "........XaaaaX....XbbbbaaX......",
    ".........XXXX.....XbbbaaaX......",
    "...................XaaaaX.......",
};
DRAWING_CHECK(kFiendStep, kInks);

// It walks: the other one
inline constexpr const char *const kFiendPass[] = {
    "...........X.........X..........",
    "..........XnX.......XnX.........",
    "..........XnX..XXX..XnX.........",
    "...........XmXXddcXXmX..........",
    "...........XmdddddccmX..........",
    "...........XmddddcdcmX..........",
    "...........XddddddccbX..........",
    "......X...XcYYdddcYYbaX...X.....",
    ".....XnX..XdRYcdccRYaaX..XnX....",
    "......XnX.XcdcdccbcbbaX.XnX.....",
    ".......XmXXcccccbbbbaaXXmX......",
    "....X...XmXXcnKnKnKnaXXmX...X...",
    "...XnX..XdddabbbaaaaacccX..XnX..",
    "....XnXXdddddaaaaaaacbcccXXnX...",
    ".....XmdddddddddadccccbccbmX....",
    "....XXdmdbdddddddcdccbbccmX.....",
    "...XdddcbdddddddcdccbbbaccbX....",
    "...XdddbbcddddddddcbcbbacccbX...",
    "..XdddcbbdcdcdddddccbbaaccccbX..",
    "..XcdddbXcdcdddddddcbaaacccccX..",
    "...XdddcXccccdddddccaaaaXcccbaX.",
    "...XdddcXXccdddddccbbaaXXcccbaX.",
    "...XdddcXXbcbdcdccbbaaaXXcccbX..",
    "...XdddcXXcbbccccbbbaabXXccbbX..",
    "...XcddcXXccabbcbbbaacbaXcccaX..",
    "....XddbXXcccaabbbaacccbXccbaX..",
    "....XcbbXccccbaXaXbccccbXccbaX..",
    "....XnnnXccccbaXX.XccccbaccaX...",
    "....XnnnXcccbbaX..XccccbabaaX...",
    ".....XXXXccccaX....XcccbannnX...",
    "........XcccbaX....XccbbannnX...",
    "........XccccaX....XcccaXXXX....",
    "........XcccbaX....XcbbaX.......",
    "........XbcccaX...XbbbbaaX......",
    "........XXbbbX....XbbbaaaX......",
    ".......XbbbbbaX....XaaaaX.......",
    ".......XbbabaaX.....XXXX........",
    "........XaaaaX..................",
};
DRAWING_CHECK(kFiendPass, kInks);

// It strikes: the arms up, the mouth open
inline constexpr const char *const kFiendStrike[] = {
    ".......X...X.........X...X......",
    "......XcX.XnX.......XnX.XbX.....",
    ".....XddcXXnX..XXX..XnXXccbX....",
    "....XcdccbXXmXXddcXXmXXbcbbaX...",
    "....XcccbX.XmdddddccmX.XbbaaX...",
    "....XcbbbX.XmddddcdcmX.XaaaaX...",
    "...XccbbbX.XddddddccbX.XaaaaaX..",
    "...XcbbbX.XcYYdddcYYbaX.XaaaaX..",
    "...XbbnbX.XdRYcdccRYaaX.XanaaX..",
    "..XccbbncXXcdcdccbcbbaXXcnaaaaX.",
    "...XbbbbmcXcccccbbbbaaXcmcaaaX..",
    "...XbbbbbmbXcnKnKnKnaXcmbbaaaX..",
    "...XnbbbbbbcaKKKKKKKacbbaaaanX..",
    "....XnbbbbbddKKKKKKKcbbaaaanX...",
    ".....XmbbbddddddadccccbaaamX....",
    "......XmbbdddddddcdccbbaamX.....",
    ".......XXdddddddcdccbbbaXX......",
    "........XcddddddddcbcbbaX.......",
    "........XdcdcdddddccbbaaX.......",
    "........XcdcdddddddcbaaaX.......",
    "........XccccdddddccaaaaX.......",
    ".........XccdddddccbbaaX........",
    ".........XbcbdcdccbbaaaX........",
    ".........XcbbccccbbbaabX........",
    "........XcccabbcbbbaacbX........",
    "........XccccaabbbaaccbX........",
    "........XcccbbaXaXccccbaX.......",
    ".......XcccbbaX.XXcccccaX.......",
    ".......XccccaaX..XbcccbbX.......",
    ".......XcccbbX....XccccaX.......",
    ".......XbcccbX....XcccbaX.......",
    "........XcccbX....XccccaX.......",
    "........XcbbbX....XcccbaX.......",
    ".......XbbbbbaX...XbcccaX.......",
    ".......XbbabaaX....XcbbXX.......",
    "........XaaaaX....XbbbbaaX......",
    ".........XXXX.....XbbbaaaX......",
    "...................XaaaaX.......",
};
DRAWING_CHECK(kFiendStrike, kInks);

// ---- The brute: it runs and bites ----

// It walks: one foot forward
inline constexpr const char *const kBruteStep[] = {
    "........................................",
    "........................................",
    "....X...............................X...",
    "...XnX.............................XnX..",
    "....XX.............................XX...",
    "....XnX.........XXXXXXXXX.........XnX...",
    ".....XnX......XXhhhhhhgggXX......XnX....",
    ".....XmnX...XXhhhhhhhhhghggXX...XnmX....",
    "......XmmXXXhhhhhhhhhhhhggggfXXXmmX.....",
    ".......XmmmmhhhhhhhhhhhghggffmmmmX......",
    ".....XXgXhmmmhYYhhhhhhhhYYggmmmfXgXX....",
    "....XggghhhmmmRYhhhhhhhgRYgmmmgffggfX...",
    "...XgggghhhhhhhhhhhhhhghggfgfffffgggeX..",
    "...XggghhhhhhhhhhhhhfghggfgffegffegffX..",
    "..XgggghhhghhhhhhhffffegfgffeeefffggfeX.",
    "..XggghhhhhghghghgfKfKefgffefefffeeggeX.",
    "..XgggghhhhgghghggnenengffefeeffeeegffX.",
    "..XggghghhhfggnKnKnKnKnKnKneeefefeeggfX.",
    ".XggggghghghnKnKnKKKKKKKnKnKnfffeeegffX.",
    ".XgggggghghKnKKKKKKKKKKKKKKKnKfeeeeggfeX",
    ".XgggggggggKKKKKKKKKKKKKKKKKKKeeeeegggeX",
    ".XgggfgggggKKnKKKKKKKKKKKKKKKneeeeeggffX",
    "XfgggfeggggggnKnKnKKKKKKKnKneneeeeggggfX",
    ".XgggggfgfgfgfgnKnKnKnKnKnfneeeeeegggffX",
    "Xgggggfffgfgfgfgfffnfnfnefeeeeeeefgggfee",
    "XggggffffffffffffffffefefeeeeeeeeXgggggX",
    "XgfgffffXfffffffffefefeeeeeeeeeeXgggggff",
    ".XfffffXXfeefefefefeeeeeeeeeeeeeXggggfff",
    "..XXfXX.XgggeeeeeeeeeeeeeeeeegfeXgfgffff",
    "....X...XggggfeeeeeeeeeeeeeggffeXXfffffX",
    "........XgggggfeeeeeeeeeegggggfeX.XXfXX.",
    "........XffffffeXXXXXXXXXggggffeX...X...",
    ".......XffffffefX.......XgggggfeX.......",
    "......XefffffefeeX......XfgffffeX.......",
    ".......XefefeeeeX.......XfffffffeX......",
    "........XXeeeeXX.......XfffffffeeX......",
    "..........XXXX..........XfefeeeeeX......",
    ".........................XXeeeeXX.......",
};
DRAWING_CHECK(kBruteStep, kInks);

// It walks: the other one
inline constexpr const char *const kBrutePass[] = {
    "........................................",
    "........................................",
    "....X...............................X...",
    "...XnX.............................XnX..",
    "....XX.............................XX...",
    "....XnX.........XXXXXXXXX.........XnX...",
    ".....XnX......XXhhhhhhgggXX......XnX....",
    ".....XmnX...XXhhhhhhhhhghggXX...XnmX....",
    "......XmmXXXhhhhhhhhhhhhggggfXXXmmX.....",
    ".......XmmmmhhhhhhhhhhhghggffmmmmX......",
    ".....XXgXhmmmhYYhhhhhhhhYYggmmmfXgXX....",
    "....XggghhhmmmRYhhhhhhhgRYgmmmgffggfX...",
    "...XgggghhhhhhhhhhhhhhghggfgfffffgggfX..",
    "...XggghhhhhhhhhhhhhfghggfgffegffegffX..",
    "..XgggghhhghhhhhhhffffegfgffeeefffggfeX.",
    "..XggghhhhhghghghgfKfKefgffefefffeeggeX.",
    "..XgggghhhhgghghggnenengffefeeffeeegffX.",
    "..XggghghhhfggnKnKnKnKnKnKneeefefeeggfX.",
    "..XgggghghghnKnKnKKKKKKKnKnKnfffeeegggeX",
    ".XgggggghghKnKKKKKKKKKKKKKKKnKfeeeeggffX",
    ".XgggggggggKKKKKKKKKKKKKKKKKKKeeeeegggfX",
    ".XgggggggggKKnKKKKKKKKKKKKKKKneeeeeggffX",
    ".XggggfggggggnKnKnKKKKKKKnKneneeeegggfee",
    ".XgggfffgfgfgfgnKnKnKnKnKnfneeeeeegggggX",
    "Xfgggfeefgfgfgfgfffnfnfnefeeeeeeegggggff",
    ".XgggggXfffffffffffffefefeeeeeeeeggggfff",
    "XgggggffXfffffffffefefeeeeeeeeeeXgfgffff",
    "XggggfffXgeefefefefeeeeeeeeeeeeeXXfffffX",
    "XgfgffffXgggeeeeeeeeeeeeeeeeegfeX.XXfXX.",
    ".XfffffXXgggggeeeeeeeeeeeeeggffeX...X...",
    "..XXfXX.XgggggffeeeeeeeeegggggfeX.......",
    "....X...XggggffeXXXXXXXXXfgffffeX.......",
    "........XgggggfeX.......XfffffffeX......",
    "........XffffffeX......XfffffffeeX......",
    ".......XffffffefX.......XfefeeeeeX......",
    "......XefffffefeeX.......XXeeeeXX.......",
    ".......XefefeeeeX..........XXXX.........",
    "........XXeeeeXX........................",
};
DRAWING_CHECK(kBrutePass, kInks);

// It strikes: the mouth wide open
inline constexpr const char *const kBruteStrike[] = {
    "........................................",
    "........................................",
    "....X...............................X...",
    "...XnX.............................XnX..",
    "....XX.............................XX...",
    "....XnX.........XXXXXXXXX.........XnX...",
    ".....XnX......XXhhhhhhgggXX......XnX....",
    ".....XmnX...XXhhhhhhhhhghggXX...XnmX....",
    "......XmmXXXhhhhhhhhhhhhggggfXXXmmX.....",
    ".......XmmmmhhhhhhhhhhhghggffmmmmX......",
    ".....XXgXhmmmhYYhhhhhhhhYYggmmmfXgXX....",
    "....XggghhhmmmRYhhhhhhhgRYgmmmgffggfX...",
    "...XgggghhhhhhhhhhhhhhghggfgfffffgggeX..",
    "...XggghhhhhhhhhhhhhfghggfgffegffegffX..",
    "..XgggghhhghhhhhhhffffegfgffeeefffggfeX.",
    "..XggghhhhhghghghgfKfKefgffefefffeeggeX.",
    "..XgggghhhhgghghnKnKnKnKnfefeeffeeegffX.",
    "..XggghghhhfggnKnKnKnKnKnKneeefefeeggfX.",
    ".XggggghghghfKnKKKKKKKKKKKnKefffeeegffX.",
    ".XgggggghghgnKKKKKKKKKKKKKKKnffeeeeggfeX",
    ".XggggggggghnKKKKKKKKKKKKKKKnfeeeeegggeX",
    ".XgggfgggggKKKKKKKKKKKKKKKKKKKeeeeeggffX",
    "XfgggfeggggKKKKKKKKKKKKKKKKKKKeeeeggggfX",
    ".XgggggfgfgKKKKKKKKKKKKKKKKKKKeeeegggffX",
    "XgggggfffgfgKnKKKKKKRKKKKKKKKneeefgggfee",
    "XggggfffffffKnKKKOOOOOORKKKKKneeeXgggggX",
    "XgfgffffXffffKKnROOORRRRRKKneeeeXgggggff",
    ".XfffffXXfeefefnKRRRRRRRKneneeeeXggggfff",
    "..XXfXX.XgggeeeeenKnRnKneneeegfeXgfgffff",
    "....X...XggggfeeeeeeeeeeeeeggffeXXfffffX",
    "........XgggggfeeeeeeeeeegggggfeX.XXfXX.",
    "........XffffffeXXXXXXXXXggggffeX...X...",
    ".......XffffffefX.......XgggggfeX.......",
    "......XefffffefeeX......XfgffffeX.......",
    ".......XefefeeeeX.......XfffffffeX......",
    "........XXeeeeXX.......XfffffffeeX......",
    "..........XXXX..........XfefeeeeeX......",
    ".........................XXeeeeXX.......",
};
DRAWING_CHECK(kBruteStrike, kInks);

// ---- The skull: it flies, in flames ----

// It flies: the flames one way
inline constexpr const char *const kSkullStep[] = {
    "........X..XOORX............",
    ".......XOX.XOORX..X.........",
    "......XOORXXOORYXXRX........",
    "....X.XOORXXRRROOOORX...X...",
    "...XnXXORROYRRRYOOORX..XnX..",
    "...XnXXRRRYYYRYOOOORYX.XnX..",
    "...XRmYRRROYYYnOORRROOXmX...",
    "..XOOmYYROWWWWWWWnnRYOOmX...",
    "..XOORmYYWWWWWWWnWnnOOmRX...",
    "..XOORmWWWWWWWWWWnnnnmmRX...",
    "..XRRROWWWWWWWWWnWnnnnRROX..",
    ".XYRRRWWWWWWWWWnWnnnnnnRYOX.",
    ".XYYRYWWWWWWWWnWnnnnnnmROORX",
    ".XOYYOWWWKKKWnWnKKKnnmmOOOOX",
    "XOOROnnWKKKKKWnKKKKKnnmmORRX",
    "XOOROOnnKKYOKnnKKYOKnmmOORRX",
    "XORROOnnKKKKKnnKKKKKmmmORROX",
    "XRRRYOnnnKKKnnnnKKKmmmmRRRYO",
    "YRRROORnnnnnnnKnmnmmmmYRRROO",
    "YYROOOOmnnnnnKKmmmmmmmYYROOO",
    "YYYYOORXXnnnnnnnnnnmXXYYYYOO",
    "YOYOOORXXnnKnKnKnKnmXXYOYOOO",
    "OOOOOORXXnnnnnnnnnnmXXOOOOOO",
    "OOOOORRX.XmmmmmmmmmX.XOOOOOR",
    "OOOORRRX..XXXXXXXXX..XOOOORR",
    "XRORRRX...............XRORRR",
    ".XRRRX.................XRRRX",
    "..XXX...................XXX.",
    "............................",
    "............................",
};
DRAWING_CHECK(kSkullStep, kInks);

// It flies: the flames the other way
inline constexpr const char *const kSkullPass[] = {
    "..........X..XOORX..........",
    ".........XOXXYORRX..X.......",
    "........XOORYYRRRX.XRX......",
    "....X...XOOYYYRRRRXOORX.X...",
    "...XnX.XYORYYYOROOXOORXXnX..",
    "...XnXXYYRRYYYYOORYOORXXnX..",
    "....XmYYYRRYOYnOOYYRRRXmX...",
    "....XmYYYOWWWWWWWnnRRROmOX..",
    "....XOmYYWWWWWWWnWnnROmOORX.",
    "...XYOmWWWWWWWWWWnnnnmmOORX.",
    "..XYYROWWWWWWWWWnWnnnnYORRX.",
    ".XYYYRWWWWWWWWWnWnnnnnnRRRX.",
    ".XYYYYWWWWWWWWnWnnnnnnmRRRRX",
    ".XYYOOWWWKKKWnWnKKKnnmmOROOX",
    ".XOOOnnWKKKKKWnKKKKKnnmmOOOR",
    ".XOOORnnKKYOKnnKKYOKnmmOOOOR",
    ".XYORRnnKKKKKnnKKKKKmmmOYORR",
    "XYYRRRnnnKKKnnnnKKKmmmmYYRRR",
    "YYYRRRRnnnnnnnKnmnmmmmYYYRRR",
    "YYYOROOmnnnnnKKmmmmmmmYYYORO",
    "YYYYOORXXnnnnnnnnnnmXXYYYYOO",
    "YOYOOORXXnnKnKnKnKnmXXYOYOOO",
    "OOOOOORXXnnnnnnnnnnmXXOOOOOO",
    "OOOOORRX.XmmmmmmmmmX.XOOOOOR",
    "OOOORRRX..XXXXXXXXX..XOOOORR",
    "XRORRRX...............XRORRR",
    ".XRRRX.................XRRRX",
    "..XXX...................XXX.",
    "............................",
    "............................",
};
DRAWING_CHECK(kSkullPass, kInks);

// It strikes: the jaw down
inline constexpr const char *const kSkullStrike[] = {
    "..........X.XYOORX..........",
    ".........XOXYYRRRX..X.......",
    "........XOOYYYRRROXXRX......",
    "....X...XOOYYYYROOXOORX.X...",
    "...XnX.XYORYYYOOOOXOORXXnX..",
    "...XnXXYYRROYOOOORYOORXXnX..",
    "....XmYYYRROOOnOOYYRRRXmX...",
    "....XmYYYOWWWWWWWnnRRROmOX..",
    "....XOmYYWWWWWWWnWnnROmOORX.",
    "...XYOmWWWWWWWWWWnnnnmmOORX.",
    "..XYYROWWWWWWWWWnWnnnnYORRX.",
    ".XYYYRWWWWWWWWWnWnnnnnnRRRX.",
    ".XYYYYWWWWWWWWnWnnnnnnmRRRRX",
    ".XYYOOWWWKKKWnWnKKKnnmmOROOX",
    ".XOOOnnWKKKKKWnKKKKKnnmmOOOR",
    ".XOOORnnKKYOKnnKKYOKnmmOOOOR",
    ".XYORRnnKKKKKnnKKKKKmmmOYORR",
    "XYYRRRnnnKKKnnnnKKKmmmmYYRRR",
    "YYYRRRRnnnnnnnKnmnmmmmYYYRRR",
    "YYYOROOmnnnnnKKmmmmmmmYYYORO",
    "YYYYOORXXnnnnnnnnnnmXXYYYYOO",
    "YOYOOORXXnnKnKnKnKnmXXYOYOOO",
    "OOOOOORXXnKKKKKKKKKmXXOOOOOO",
    "OOOOORRXXnKKKKKKKKKmXXOOOOOR",
    "OOOORRRXXnnKnKnKnKnmXXOOOORR",
    "XRORRRX.XnnnnnnnnnnmX.XRORRR",
    ".XRRRX...XmmmmmmmmmX...XRRRX",
    "..XXX.....XXXXXXXXX.....XXX.",
    "............................",
    "............................",
};
DRAWING_CHECK(kSkullStrike, kInks);

// ---- The lord, in the last room: three balls of fire at a time ----

// He walks: one foot forward
inline constexpr const char *const kLordStep[] = {
    ".............XnnX...............XnnX............",
    ".............XnnX...............XnnX............",
    "............XnnX.................XnnX...........",
    "............XmmmX.....XXXXX.....XmmmX...........",
    "............XmmmmX..XXllllkXX..XmmmmX...........",
    ".............XXmmmXXlllllllkkXXmmmXX............",
    "...............XmmmmllllllkkjmmmmX..............",
    "................XmmmmmlllklmmmmmX...............",
    ".................XkmmmmlklmmmmiX................",
    ".................XlYYllklkkYYiiX................",
    ".................XkRYlklkkjRYjiX................",
    ".................XkklkkkkjkjjiiX................",
    ".................XjkkkkkjjjjiiiX................",
    "...........XXX....XjnKnKnKnKniX....XXX..........",
    ".........XXlllXX.XljKKKKKKKKKikX.XXkkkXX........",
    "........XllllkkkXllkiijiiiiiijkjXkkkkkkjX.......",
    "........XlllkljklllllliiiiikkkkkjkkkkkkkiX......",
    ".......XlllklkkllllllkkjlkkkkkkjjikkkkkkkX......",
    "......XlllllkkllllllklkklkkkkkjkjjikkkkkkkX.....",
    "......XllllkkjkllllkkkkjjkkkkjjjjiikkkkkkkjX....",
    ".....XllllkkjlllklkkkkjjkkjkjjjjiiiikkkkkkkjX...",
    ".....XlllkkjjklkkkkjkjjjljjjjijiiijikkkkkkkjX...",
    "....XlllkljkjlkljjjjjjjlkkiiiiiiijiijkkkkkkkjX..",
    "...XlllklkkjjklklkljlklkkkkkkijjjiiijjkkkkkjjiX.",
    "...XllllkkjjjkklklklkkkkkkjkjjjjiiiiXjjkkkjjiiX.",
    "..XlllllljjjXkkkkkkkiiiiiiiiijjijiiiXXjkkkkjiiX.",
    "..XlllllkkjXXkkkkkkkkkkkjkjjjjijiiiiXXkkkkjjiX..",
    "..XklllllkX..XkjkkkkkjkjkjjjjijiiiiX.XkkkjjiiX..",
    "...XlllllljX.XjkjkjkiiiiiiiiijiiiiiX.XkkkkjiX...",
    "...XlllllkkX..XjjjjjjjjjjijiiiiiiiX.XkkjkjjiX...",
    "....XlllllkX..XvjjjjjjjjijiiiiiiiuX.XkkkjjiiX...",
    "....XklllkljXXvvvvvvvvvvYvvvvvvvvutXXkkkkjiX....",
    "....XkllllkkXXvvuuuuuuuYYYuuuuuututXjkkkkjiX....",
    ".....XllkkkkXXvvuuuuuuYYYYOuuuuutuuXkkkkkjiX....",
    ".....XkkkkkjjXvvtttttttYOOttttttvvuXjkkkjjiX....",
    ".....XkkkkkjivvvvvvuuttXOXuvvvvvvuutjjjjjiiX....",
    ".....XjkkkjjivvuuuuutttXXXuvvvvuuuuuXjijiiX.....",
    ".....XjjjjjiivuuuuuuttX...XuvvuuuuuuXXiiiX......",
    "......XjijiiXuuuuuttttX...XuvuuuuuttX.XXX.......",
    ".......XiiiXuuuuuuuttX.....XuuuuuuuttX..........",
    "........XXX.XuuuuuutX.......XuuuuuttX...........",
    "............XuuuuuutX.......XuuuututX...........",
    ".............XuuuuuuX.......XuuuuuttX...........",
    ".............XuuuuutX.......XuuuuttX............",
    ".............XuuuuuuX.......XuuuuutX............",
    "..............XuuuutXX......XuuuuttX............",
    ".............XmmmmmmmmX.....XuuuuutX............",
    ".............XmmmmmmmmX.....XuuuutXX............",
    ".............XmmmmmmmmX....XmmmmmmmmX...........",
    "..............XXXXXXXX.....XmmmmmmmmX...........",
    "...........................XmmmmmmmmX...........",
    "............................XXXXXXXX............",
};
DRAWING_CHECK(kLordStep, kInks);

// He walks: the other one
inline constexpr const char *const kLordPass[] = {
    ".............XnnX...............XnnX............",
    ".............XnnX...............XnnX............",
    "............XnnX.................XnnX...........",
    "............XmmmX.....XXXXX.....XmmmX...........",
    "............XmmmmX..XXllllkXX..XmmmmX...........",
    ".............XXmmmXXlllllllkkXXmmmXX............",
    "...............XmmmmllllllkkjmmmmX..............",
    "................XmmmmmlllklmmmmmX...............",
    ".................XkmmmmlklmmmmiX................",
    ".................XlYYllklkkYYiiX................",
    ".................XkRYlklkkjRYjiX................",
    ".................XkklkkkkjkjjiiX................",
    ".................XjkkkkkjjjjiiiX................",
    "...........XXX....XjnKnKnKnKniX....XXX..........",
    ".........XXlllXX.XljKKKKKKKKKikX.XXkkkXX........",
    "........XllllkkkXllkiijiiiiiijkjXkkkkkkjX.......",
    ".......XllllkkkklllllliiiiikkkkkjkkkkkkkX.......",
    ".......XlllkkkkllllllkkjlkkkkkkjjikkkkkjjX......",
    "......XlllklkkllllllklkklkkkkkjkjjikkkkkjjX.....",
    ".....XlllklkkjkllllkkkkjjkkkkjjjjiikkkkkkjX.....",
    "....XlllklkkjlllklkkkkjjkkjkjjjjiiiikkkkkkjX....",
    "....XllklkkjjklkkkkjkjjjljjjjijiiijikkkkkkkX....",
    "...XllllkkjjjlkljjjjjjjlkkiiiiiiijiikkkkkkjjX...",
    "..XlllllljjjjklklkljlklkkkkkkijjjiiikkkkkkkjjX..",
    "..XlllllkkjjXkklklklkkkkkkjkjjjjiiiijkkkkkkkjX..",
    "..XklllllkjXXkkkkkkkiiiiiiiiijjijiiiXjkkkkkjjiX.",
    "...XlllllljXXkkkkkkkkkkkjkjjjjijiiiiXXjkkkjjiiX.",
    "...XlllllkkX.XkjkkkkkjkjkjjjjijiiiiX..XkkkkjiiX.",
    "....XlllllkX.XjkjkjkiiiiiiiiijiiiiiX.XkkkkjjiX..",
    "....XklllkljX.XjjjjjjjjjjijiiiiiiiX..XkkkjjiiX..",
    "....XkllllkkX.XvjjjjjjjjijiiiiiiiuX..XkkkkjiX...",
    ".....XllkkkkXXvvvvvvvvvvYvvvvvvvvutXXkkjkjjiX...",
    ".....XkkkkkjjXvvuuuuuuuYYYuuuuuututXXkkkjjiiX...",
    ".....XkkkkkjiXvvuuuuuuYYYYOuuuuutuuXXkkkkjiX....",
    ".....XjkkkjjiXvvtttttttYOOttttttvvuXjkkkkjiX....",
    ".....XjjjjjiivvvvvvuuttXOXuvvvvvvuutkkkkkjiX....",
    "......XjijiiXvvuuuuutttXXXuvvvvuuuuujkkkjjiX....",
    ".......XiiiXXvuuuuuuttX...XuvvuuuuuujjjjjiiX....",
    "........XXX.XuuuuuttttX...XuvuuuuuttXjijiiX.....",
    "...........XuuuuuuuttX.....XuuuuuuuttXiiiX......",
    "............XuuuuuutX.......XuuuuuttX.XXX.......",
    "............XuuuuuutX.......XuuuutttX...........",
    "............XuuuuuttX.......XuuuuutX............",
    ".............XuuuuutX.......XuuuuttX............",
    ".............XuuuuuuX.......XuuuuutX............",
    ".............XuuuuutX.......XuuuutXX............",
    ".............XuuuuuuX......XmmmmmmmmX...........",
    "..............XuuuutXX.....XmmmmmmmmX...........",
    ".............XmmmmmmmmX....XmmmmmmmmX...........",
    ".............XmmmmmmmmX.....XXXXXXXX............",
    ".............XmmmmmmmmX.........................",
    "..............XXXXXXXX..........................",
};
DRAWING_CHECK(kLordPass, kInks);

// He strikes: the arms up
inline constexpr const char *const kLordStrike[] = {
    ".......XXX...XnnX...............XnnX...XXX......",
    "......XkkjX..XnnX...............XnnX..XkkjX.....",
    ".....XkkkkjXXnnX.................XnnXXkkkkjX....",
    "....XkkkkjjiXmmmX.....XXXXX.....XmmmXkkkkjjiX...",
    "....XkkkjjiiXmmmmX..XXllllkXX..XmmmmXkkkjjiiX...",
    "....XjkjjiiiXXXmmmXXlllllllkkXXmmmXXXjkjjiiiX...",
    "....XkijiiiX...XmmmmllllllkkjmmmmX...XijiiiiX...",
    "...XlkkiiijX....XmmmmmlllklmmmmmX....XjiiiiiiX..",
    "...XkkjjjjjX.....XkmmmmlklmmmmiX.....XiiiiiiiX..",
    "...XkjjjjjjX.....XlYYllklkkYYiiX.....XjiiiiiiX..",
    "...XjkjjjjX......XkRYlklkkjRYjiX......XjiiiiiX..",
    "..XkkjjjjjjXX....XkklkkkkjkjjiiX....XXkiiiiiiiX.",
    "..XlkkjjjjjkkX...XjkkkkkjjjjiiiX...XkkkjiiiiiiX.",
    "..XkkjjjjjjjjjX...XjnKnKnKnKniX...XkkjkjiiiiiiX.",
    "...XjjjjjjjjjjjXXXljKKKKKKKKKikXXXkkjjjjiiiiiX..",
    "....XjjjjjjjjjjjkllkKKKKKKKKKjkjkkkjjjjiiiiiX...",
    ".....XjjjjjjjjjjllllKKKKKKKKKkkkjkjjjjiiiiiX....",
    "......XjjjjjjjjllllllkkjlkkkkkkjjijjjiiiiiX.....",
    "......XjjjjjjjllllllklkklkkkkkjkjjiiiiiiiiX.....",
    ".......XjjjjjjkllllkkkkjjkkkkjjjjiiiiiiiiX......",
    "........XjjjjlllklkkkkjjkkjkjjjjiiiiiiiiX.......",
    ".........XjjjklkkkkjkjjjljjjjijiiijiiiiX........",
    "..........XXjlkljjjjjjjlkkiiiiiiijiiiXX.........",
    "............XklklkljlklkkkkkkijjjiiiX...........",
    "............XkklklklkkkkkkjkjjjjiiiiX...........",
    "............XkkkkkkkiiiiiiiiijjijiiiX...........",
    "............XkkkkkkkkkkkjkjjjjijiiiiX...........",
    ".............XkjkkkkkjkjkjjjjijiiiiX............",
    ".............XjkjkjkiiiiiiiiijiiiiiX............",
    "..............XjjjjjjjjjjijiiiiiiiX.............",
    "..............XvjjjjjjjjijiiiiiiiuX.............",
    ".............XvvvvvvvvvvYvvvvvvvvutX............",
    ".............XvvuuuuuuuYYYuuuuuututX............",
    ".............XvvuuuuuuYYYYOuuuuutuuX............",
    ".............XvvtttttttYOOttttttvvuX............",
    "............XvvvvvvuuttXOXuvvvvvvuutX...........",
    "............XvvuuuuutttXXXuvvvvuuuuuX...........",
    "............XvuuuuuuttX...XuvvuuuuuuX...........",
    "............XuuuuuttttX...XuvuuuuuttX...........",
    "...........XuuuuuuuttX.....XuuuuuuuttX..........",
    "............XuuuuuutX.......XuuuuuttX...........",
    "............XuuuuuutX.......XuuuututX...........",
    ".............XuuuuuuX.......XuuuuuttX...........",
    ".............XuuuuutX.......XuuuuttX............",
    ".............XuuuuuuX.......XuuuuutX............",
    "..............XuuuutXX......XuuuuttX............",
    ".............XmmmmmmmmX.....XuuuuutX............",
    ".............XmmmmmmmmX.....XuuuutXX............",
    ".............XmmmmmmmmX....XmmmmmmmmX...........",
    "..............XXXXXXXX.....XmmmmmmmmX...........",
    "...........................XmmmmmmmmX...........",
    "............................XXXXXXXX............",
};
DRAWING_CHECK(kLordStrike, kInks);

// ======================= the weapons, in his hands =======================
// Their tip in the middle, a little left of it; the lowest row is the last one of the view.

// The shotgun, one hand on its wooden pump
inline constexpr const char *const kShotgun[] = {
    "...............................XX...............................",
    "..............................X55X..............................",
    "............................XX3333XX............................",
    "...........................X33KKKK21X...........................",
    "..........................X433KKKK212X..........................",
    "..........................X43KKKKKK12X..........................",
    "..........................X412KKKK111X..........................",
    "..........................X4331111332X..........................",
    "..........................X4333543331X..........................",
    "..........................X4333543332X..........................",
    "..........................X4232543231X..........................",
    "..........................X4323542322X..........................",
    "..........................X4232543231X..........................",
    "..........................X3323542322X..........................",
    ".........................XX4232543231XX.........................",
    "........................XvvvvvvvvvvvvvvX........................",
    "......................XXvuuuuuuuuuuuuuuuX.......................",
    ".....................XIXtIttItttttttttttX.......................",
    "....................XIIHIIHIIHuuuuuuuuutX.......................",
    "....................XIIHIHHIIHttttttttttX.......................",
    "....................XIHHHHGIHGuuuuuuuuutX.......................",
    "...................XIGHGHGGGGGGtttttttttX.......................",
    "...................XHIIIHGHHGHGuuuuuuuutX.......................",
    "..................XsHHIHIHHGHGGtttttttttXX......................",
    ".................XsrsHHHHHGHGGtttttttttXXIXXXX..................",
    "................XssssGHGHGG3333333333IIHIIHIIHX.................",
    "...............XssssrrGGGG32222222222IIHIIHIHHX.................",
    "...............Xsssrqqrqrq32222222222HIGIHHHHGqX................",
    "..............Xsssrrrqqqqq32222222222HGGGHGHGGqX................",
    ".............Xsssrrrqqqqqq3222222222HIIIIGHHHGGqX...............",
    "............Xsssrrrqqqqqqq22222222222IHIHHHHGGqqqX..............",
    "...........Xsssrrrrqrqqqqq32222222222HHHHGHGGGqqqqX.............",
    "..........XsssrrrrqqqqqqqX222222222222GHGGGGGqqqqqqX............",
    "..........XssrrrrqqqqqqqX.X111111111111GGGGGqqqqqqqqX...........",
};
DRAWING_CHECK(kShotgun, kInks);

// The chaingun, its six barrels
inline constexpr const char *const kChaingun[] = {
    "................................................................",
    "................................................................",
    "...........................XXX....XXX...........................",
    "..........................XKKKX..XKKKX..........................",
    ".........................X5KKK1XX5KKK3X.........................",
    ".........................X54443XX54441X.........................",
    "........................XX54441XX54443X.........................",
    ".......................XKK53433XX54341XX........................",
    "......................X5KK443414453433KKX.......................",
    "......................X544534344434341KK3X......................",
    "......................X544443444332431441X......................",
    "......................X543534333324341443X......................",
    "......................X534433312253331341X......................",
    "......................X44353331XX43331433X......................",
    "......................X53443331XX43331341X......................",
    "......................X44341113XX51111431X......................",
    ".....................X45333134144534333414X.....................",
    "....................X3343331433334434133133X....................",
    "...................X433433313413353433331332X...................",
    "...................X43331113431YY44341331331X...................",
    "...................X4333YO44341OO53431113332X...................",
    "................X..X4232OO53331OO43331OO3231XX..X...............",
    "...............XIXXI43I3234333132533312323I2XIXXIX..............",
    "..............XIIHIIHIIH32433312343331323IIHIIHIIHX.............",
    "..............XIIHIIHIHH23211123231113232IIHIIHIHHX.............",
    "..............XHHGIHHHHG32323232323232323HHGIHHHHGX.............",
    ".............XIHGGGHGHGGG323232323232323IHGGGHGHGGGX............",
    ".............XIIIIIHHHHGG232323232323232IIIIIHHHHGGX............",
    "............XsHIHIHHHHGGG323232323232323HIHIHHHHGGGrX...........",
    "...........XsssHHHHHHGGG22222222222222222HHHHHHGGGqqqX..........",
    "..........XsssrsGHGGGGG2222222222222222222GHGGGGGqqqqqX.........",
    "........XXsssrsrqGGGGG222222222222222222222GGGGGqqqqqqqXX.......",
    ".......Xssssrrrrqqqqq2222222222222222222222qqqqqqqqqqqqqrX......",
    "......Xssssrrrrqrqqqqq11111111111111111111qqqqqqqqqqqqqqqqX.....",
};
DRAWING_CHECK(kChaingun, kInks);

// The same, the barrels turned by half a place: the two alternate while it fires
inline constexpr const char *const kChaingunTurned[] = {
    "................................................................",
    "................................................................",
    "...............................XXX..............................",
    "..............................XKKKX.............................",
    ".........................XXX.X5KKK1XXXX.........................",
    "........................XKKKXX54443XKKKX........................",
    ".......................X5KKK1X544415KKK3X.......................",
    ".......................X54443X5343354441X.......................",
    ".......................X54441X4444154443X.......................",
    ".......................X53433X4443354341X.......................",
    ".......................X4434144433253433X.......................",
    ".......................X53433X3332144341X.......................",
    ".......................X44341X4223153431X.......................",
    ".......................X5343155333144341X.......................",
    ".......................X4333154333153331X.......................",
    "......................XX5333154111X43331XX......................",
    ".....................X44433315343344333144X.....................",
    "....................X3335111144341341111333X....................",
    "...................X433344341534333534313332X...................",
    "...................X43335333144341Y433313331X...................",
    "...................X43334333153431O533313332X...................",
    "................X..X42324333143331O433313231XX..X...............",
    "...............XIXXI43I3211125333123111323I2XIXXIX..............",
    "..............XIIHIIHIIH32323433313232323IIHIIHIIHX.............",
    "..............XIIHIIHIHH23232311132323232IIHIIHIHHX.............",
    "..............XHHGIHHHHG32323232323232323HHGIHHHHGX.............",
    ".............XIHGGGHGHGGG323232323232323IHGGGHGHGGGX............",
    ".............XIIIIIHHHHGG232323232323232IIIIIHHHHGGX............",
    "............XsHIHIHHHHGGG323232323232323HIHIHHHHGGGrX...........",
    "...........XsssHHHHHHGGG22222222222222222HHHHHHGGGqqqX..........",
    "..........XsssrsGHGGGGG2222222222222222222GHGGGGGqqqqqX.........",
    "........XXsssrsrqGGGGG222222222222222222222GGGGGqqqqqqqXX.......",
    ".......Xssssrrrrqqqqq2222222222222222222222qqqqqqqqqqqqqrX......",
    "......Xssssrrrrqrqqqqq11111111111111111111qqqqqqqqqqqqqqqqX.....",
};
DRAWING_CHECK(kChaingunTurned, kInks);

// The launcher, a rocket in its mouth
inline constexpr const char *const kLauncher[] = {
    "................................................................",
    ".............................XXXXXXX............................",
    "..........................XXX4444433XXX.........................",
    "........................XX4444444443433XX.......................",
    ".......................X44444444K44433332X......................",
    "......................X44444KKKKKKKKK33332X.....................",
    ".....................X4444KKKKKKKKKKKKK3222X....................",
    "....................X4444KKKKKKKKKKKKKKK3221X...................",
    "....................X444KKKKKOOOOORRKKKKK222X...................",
    "...................X444KKKKKOOOOOOORRKKKKK211X..................",
    "...................X344KKKKOOOOOOORORRKKKK111X..................",
    "...................X334KKKOOOOOWWnORRRRKKK211X..................",
    "...................X333KKKROOOnWnnnRRRRKKK111X..................",
    "...................X333KKKRROROnnnRRRRRKKK111X..................",
    "....................X333KKKRRRRRRRRRRRKKK111X...................",
    "....................X2323KKKRRRRRRRRRKKK1111X...................",
    "....................X72222KKKRRRRRRRKKK11119X...................",
    "....................X7612222KKKKKKKKK1111168X...................",
    "....................X79612121211K11111111699X...................",
    "....................X66969111111111111196968X...................",
    "....................X79696969111111196969699X...................",
    "..................X.X66969696969696969696968X...................",
    ".................XIXXI96I6969696969696969699X..X................",
    "................XIIHIIHIIH696969696969696I68IXXIX...............",
    "................XIHHIIHIHHYYYYYYYYYYYYYYIIHIIHIIHX..............",
    "................XHHGIHHHHGOOOOOOOOOOOOOOIIHIIHIHHX..............",
    "...............XIHGGGHGHGGG6969696969696HHGIHHHHGX..............",
    "...............XIIIIIGHHHGG969696969696IHGGGHGHGGGX.............",
    "..............XsHIHIHHHHGGG999999999999IIIIIHHHHGGX.............",
    ".............XsssHHHHHHGGG9999999999999HIHIHHHHGGGX.............",
    "............XsssrHGHGHGGGG99999999999999HHHHHHGGGqqX............",
    "..........XXsssrsrGGGGGGG9999999999999999GHGGGGGqqqqX...........",
    ".........Xssssrrrrqqq699999999999999999999GGGGGqqqqqqX..........",
    "........Xssssrrrrqrqqq999999999999999999999qrqqqqqqqqqX.........",
};
DRAWING_CHECK(kLauncher, kInks);

// ======================= what stands in the rooms =======================

// The medical kit. Its cross is green on purpose: a red cross is a protected emblem
inline constexpr const char *const kMedkit[] = {
    "................",
    "..XXXXXXXXXXXX..",
    ".XWWWWWWWWWWWWX.",
    "XWnnnnn77nnnnnnX",
    "XWnnnnn77nnnnnmX",
    "XWnnn777777nnnnX",
    "XWnnn777777nnnmX",
    "Xnnnn777777nnnmX",
    "XWnnnnn77nnnnnmX",
    "Xnnnnnn77nnnnnmX",
    ".XmmmmmmmmmmmmX.",
    "..XXXXXXXXXXXX..",
};
DRAWING_CHECK(kMedkit, kInks);

// A box of shells; also in the bar, beside their number
inline constexpr const char *const kShells[] = {
    "...X..X..X..X...",
    "..XOXXOXXOXXOX..",
    ".XORRORRORRORRX.",
    ".XORRORRORRORRX.",
    ".XRRRORRRRRORRX.",
    "XvvYvvYvvYvvYvuX",
    "XvuuuuuuuuuuuutX",
    "XvuuuuuuuuuuuutX",
    "XvuuuuuuuuuuuutX",
    "XuuuuuuuuuuuuutX",
    "XutttttttttttttX",
    ".XXXXXXXXXXXXXX.",
};
DRAWING_CHECK(kShells, kInks);

// The armour
inline constexpr const char *const kArmor[] = {
    "......X.....X.....",
    ".XXXXX8X...X8XXXXX",
    "X8888888X.X8888888",
    "X78787878X87878787",
    ".X787878787878787X",
    ".X878787878787878X",
    ".X777777777777777X",
    "..X7775555557777X.",
    "..X7775555547777X.",
    "..X6765555547676X.",
    "..X7675555546767X.",
    "..X6765444447676X.",
    "...X66666666666X..",
    "...X66666666666X..",
    "...X66666666666X..",
    "....XXXXXXXXXXX...",
};
DRAWING_CHECK(kArmor, kInks);

// The barrel that blows up
inline constexpr const char *const kBarrel[] = {
    ".....XXXXXX.....",
    "..XXXWWWWWWXXX..",
    ".XWWWWWWWW9999X.",
    "X999W9W99999997X",
    "X98899999999886X",
    "X66666666666666X",
    "X98888888888886X",
    "X98787878787877X",
    "X97878787878786X",
    "X98787878787877X",
    "X97878787878786X",
    "X66666666666666X",
    "X9787YYYYYY8786X",
    "X8878YYYYYY7876X",
    "X9787YYYYYY8786X",
    "X8878YYYYYY7876X",
    "X97777777777776X",
    "X66666666666666X",
    "X87777777777776X",
    "X87777777777776X",
    ".X666666666666X.",
    "..XXXXXXXXXXXX..",
};
DRAWING_CHECK(kBarrel, kInks);

// ======================= the bar =======================

// His face, at rest
inline constexpr const char *const kFace[] = {
    "...hhhhhhhh...",
    "..hHHhhhhhhh..",
    ".hHhhhhhhhhhh.",
    ".rrrrrrrrrrrr.",
    ".RrrrrrrrrrRrr",
    ".sllssssssssSr",
    ".sEEEEssEEEES.",
    ".sEEEEssEEEES.",
    ".ssssslsssssS.",
    "..slssSSsssS..",
    "..ssMMMMMMsS..",
    "...sSssssSS...",
    "..gggSSSSggg..",
};
DRAWING_CHECK(kFace, kFaceInks);

// The armour, small
inline constexpr const char *const kArmorSign[] = {
    ".88..88.",
    "99888877",
    "98888877",
    ".888877.",
    ".888877.",
    ".888877.",
    ".688776.",
    "..6666..",
};
DRAWING_CHECK(kArmorSign, kInks);

}  // namespace demons
}  // namespace megazillo
