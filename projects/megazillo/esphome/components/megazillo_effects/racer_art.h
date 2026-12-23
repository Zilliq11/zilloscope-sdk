#pragma once
// The drawings of the racer effect (racer.cpp) and its colours. No code here: rows of letters, one letter per pixel,
// '.' transparent. To change a drawing, change its letters (or add and remove whole rows and columns: every row of a
// drawing has the same length); to change a colour, change it in kInks, or in kPlaces for the sky, the ground and the
// road. The build stops, and names the drawing, when something does not fit.
// Everything is seen from behind and drawn at every size as it comes closer. How high it stands, in metres, and how
// often it comes are in racer.cpp: a drawing keeps its size on the road when it gets more rows.
#include "drawing.h"

namespace megazillo {
namespace racer {

using zilloscope::Rgb;

// ======================= the colours =======================

inline constexpr Ink kInks[] = {
    // outline, tyres
    {'k', {16, 14, 24}},
    {'t', {26, 24, 34}},
    // a body, light to dark: red here, each car of the traffic has its own paint (kPaints)
    {'R', {232, 40, 44}},
    {'r', {178, 22, 38}},
    {'D', {118, 12, 30}},
    // white, then greys, light to dark
    {'W', {255, 255, 255}},
    {'w', {206, 212, 226}},
    {'g', {140, 146, 166}},
    {'G', {70, 74, 92}},
    // tail lights, on and off
    {'L', {255, 86, 60}},
    {'l', {150, 18, 24}},
    // glass
    {'C', {190, 226, 244}},
    {'c', {96, 150, 190}},
    // number plate, exhaust pipe
    {'p', {250, 230, 120}},
    {'e', {180, 184, 196}},
    // skin, brown hair
    {'s', {240, 186, 140}},
    {'h', {96, 54, 30}},
    // yellow, orange, blues
    {'y', {255, 200, 70}},
    {'o', {255, 140, 40}},
    {'B', {50, 90, 210}},
    {'b', {30, 52, 140}},
    // dark greys: the wheels and a tower, the rider's leathers
    {'n', {46, 44, 60}},
    {'N', {34, 32, 46}},
    // leaves, light to dark
    {'F', {70, 170, 70}},
    {'f', {40, 120, 54}},
    {'d', {26, 80, 44}},
    // trunks
    {'u', {150, 98, 58}},
    {'U', {104, 64, 40}},
    // sand and plaster
    {'q', {250, 214, 150}},
    {'Q', {214, 168, 104}},
    // snow
    {'z', {240, 246, 255}},
    {'Z', {184, 204, 232}},
    // red rock
    {'m', {196, 104, 70}},
    {'M', {140, 66, 50}},
    // a street lamp
    {'i', {255, 244, 200}},
    // the other towers
    {'v', {30, 38, 84}},
    {'V', {66, 34, 70}},
};

// The paints of the traffic and of the other racing cars: what R, r and D become.
struct Paint {
  Rgb light, middle, dark;
};
inline constexpr Paint kPaints[] = {
    {{60, 130, 236}, {36, 88, 184}, {22, 54, 124}},      // blue
    {{250, 200, 50}, {206, 150, 30}, {140, 96, 20}},     // yellow
    {{70, 190, 110}, {40, 140, 80}, {24, 90, 56}},       // green
    {{236, 236, 244}, {180, 184, 200}, {120, 124, 146}}, // white
    {{250, 130, 50}, {204, 90, 30}, {140, 56, 20}},      // orange
    {{180, 90, 220}, {130, 56, 170}, {84, 32, 116}},     // violet
    {{70, 210, 220}, {40, 150, 170}, {22, 98, 118}},     // turquoise
    {{90, 94, 112}, {62, 66, 82}, {40, 42, 56}},         // grey
};
static_assert(sizeof(kPaints) / sizeof(kPaints[0]) == 8, "kPaints: the traffic takes one of eight");

// The places, in the order of the option `style`, then the circuit of the grand prix.
struct PlaceColors {
  const char *name;  // capitals and blanks
  Rgb sky[3];        // from the top to the horizon
  Rgb haze;          // over what is far
  Rgb ground[2];     // its bands, and those of the road and of its kerbs
  Rgb road[2];
  Rgb kerb[2];
  Rgb line;          // between the lanes
  Rgb glare;         // the light at the end of the tunnel that leads there
  Rgb rock;          // around the mouth of a tunnel
};
inline constexpr PlaceColors kPlaces[] = {
    {"COAST", {{36, 110, 226}, {120, 196, 250}, {226, 244, 250}}, {214, 236, 246},
     {{84, 176, 74}, {72, 160, 66}}, {{112, 114, 126}, {104, 106, 118}}, {{236, 236, 240}, {226, 60, 54}},
     {250, 250, 250}, {255, 250, 230}, {98, 128, 88}},
    {"DESERT", {{38, 128, 190}, {130, 200, 214}, {252, 226, 176}}, {248, 220, 172},
     {{226, 168, 98}, {214, 154, 86}}, {{124, 108, 104}, {116, 100, 98}}, {{240, 226, 200}, {190, 92, 52}},
     {255, 226, 120}, {255, 246, 220}, {190, 112, 74}},
    {"CITY", {{8, 8, 30}, {26, 18, 66}, {84, 44, 104}}, {54, 34, 86},  // at night
     {{34, 32, 52}, {30, 28, 46}}, {{46, 46, 64}, {42, 42, 58}}, {{120, 124, 160}, {74, 76, 108}},
     {240, 230, 170}, {24, 20, 54}, {52, 48, 74}},
    {"ALPS", {{70, 130, 210}, {160, 200, 236}, {236, 244, 250}}, {226, 236, 246},
     {{232, 240, 250}, {216, 228, 244}}, {{104, 110, 128}, {96, 102, 120}}, {{250, 250, 255}, {90, 130, 210}},
     {255, 220, 90}, {255, 255, 255}, {220, 230, 244}},
    {"GRAND PRIX", {{60, 136, 226}, {140, 200, 246}, {222, 238, 248}}, {206, 226, 240},  // no lanes, no tunnel
     {{70, 166, 78}, {60, 150, 70}}, {{92, 94, 106}, {86, 88, 100}}, {{250, 250, 250}, {226, 40, 44}},
     {}, {}, {}},
};
// Inside every tunnel: nothing changes there when a place gives way to the next one.
inline constexpr Rgb kTunnelFloor(70, 62, 66), kTunnelWall(104, 78, 62), kTunnelRoof(66, 54, 52);
inline constexpr Rgb kTunnelLitWall(150, 104, 66), kTunnelLitRoof(112, 82, 60), kTunnelLamp(255, 236, 180);
inline constexpr Rgb kTunnelRoad[2] = {{108, 108, 116}, {100, 100, 108}};
inline constexpr Rgb kTunnelKerb[2] = {{236, 232, 216}, {128, 108, 92}};
inline constexpr Rgb kTunnelLine(246, 236, 190), kTunnelFrame(230, 224, 210);  // the frame: around its mouth

// ======================= ours =======================

// The open car. Its two first groups of rows lean in the bends: rows 0 to 3, the windscreen, by twice as much as rows 4
// to 8. The code puts the two heads (below) over the windscreen, and shakes the last four rows.
inline constexpr const char *kCar[] = {
    ".........kkkkkkkkkkkkkkkkkk.........",
    "........kCccccccccccccccccCk........",
    "........kcCccccccccccccccCck........",
    ".......kkccCccccccccccccCcckk.......",
    ".....kkRRRRRRRRRRRRRRRRRRRRRRkk.....",
    "...kkRWWWRRRRRRRRRRRRRRRRRRWWWRkk...",
    "..kRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRk..",
    ".kRRrrrrrrrrrrrrrrrrrrrrrrrrrrrrRRk.",
    "kRRkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkRRk",
    "kRkLLLlkLLLlkGGGGGGGGGGklLLLklLLLkRk",
    "kRkLWLlkLWLlkGppppppppGklLWLklLWLkRk",
    "kRkllllkllllkGppppppppGkllllkllllkRk",
    "kRRkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkRRk",
    "krrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrk",
    "kDGGGGGeeGGGGGGGGGGGGGGGGGGeeGGGGGDk",
    ".ttttttkkkkkkkkkkkkkkkkkkkkkktttttt.",
    ".ttttttt....................ttttttt.",
    "..ttttt......................ttttt..",
};

// The two heads above it, the hair in the wind.
inline constexpr const char *kHeadsFirst[] = {
    "..hhh...........yyyy.",
    ".hhhhh.........yyyyyy",
    ".hhhhh.........yyyyyy",
    ".shhhs........yyyyyy.",
    "..sss.........yyyys..",
    ".WWWWW.......yyBBBB..",
};

// The same, a moment later.
inline constexpr const char *kHeadsNext[] = {
    "..hhh..........yyyyy.",
    ".hhhhh........yyyyyy.",
    ".hhhhh.........yyyyyy",
    ".shhhs.........yyyyyy",
    "..sss.........yyyyys.",
    ".WWWWW........yBBBB..",
};

// The motorbike and its rider, turned as one around the foot of the wheel when they lean.
inline constexpr const char *kBike[] = {
    "......kkkkkk......",
    "....kkRRRRRRkk....",
    "...kRRWRRRRWRRk...",
    "...kRWRRRRRRWRk...",
    "...kRRRRRRRRRRk...",
    "...kDRRRRRRRRDk...",
    "....kkDDDDDDkk....",
    "..kkkWkkkkkkWkkk..",
    ".kWWWWWWWWWWWWWWk.",
    "kWWwRRRWWWWRRRwWWk",
    "kWwkRRRRWWRRRRkwWk",
    "kWkwRRRRRRRRRRwkWk",
    "kwkkwRRRRRRRRwkkwk",
    "kskkwwRRRRRRwwkksk",
    ".kkkkwwwDDwwwkkkk.",
    "..kNNNkkkkkkNNNk..",
    ".kNNNNNkkkkNNNNNk.",
    ".kNNkkNNkkNNkkNNk.",
    ".kNNkRkkkkkkRkNNk.",
    "..kNkRRRRRRRRkNk..",
    "..kNkrLLLLLLrkNk..",
    "..kkkDLWLLWLDkkk..",
    "...kkDDDDDDDDkk...",
    "..ekkkkkkkkkkkke..",
    "..eGkkttttttkkGe..",
    "..eekttnttnttkee..",
    "...eettnttnttee...",
    "....ettnttntte....",
    ".....ttnttntt.....",
    ".....tttttttt.....",
    "......tttttt......",
};

// The car of the grand prix, ours (red) and the seven others.
inline constexpr const char *kFormula[] = {
    ".................kkkkkk.................",
    "................kRRRRRRk................",
    "................kRWRRWRk................",
    ".kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk.",
    ".kRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRk.",
    ".kRWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWRk.",
    ".krrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrk.",
    ".kk....kGkkRRRRRRRRRRRRRRRRRRkkGk....kk.",
    "tttttttkkkRRRRRRRRRRRRRRRRRRRRkkkttttttt",
    "tnnnnnttkRRRrrrrrrrrrrrrrrrrRRRkttnnnnnt",
    "tnntnnttkRrkkkkkLLLkkLLLkkkkkrRkttnntnnt",
    "tnntnnttkrkGGGGkLWLkkLWLkGGGGkrkttnntnnt",
    "tnntnnttGkkGgGgkLLLkkLLLkgGgGkkGttnntnnt",
    "tnntnnttkkGgGgGGkkkkkkkkGGgGgGkkttnntnnt",
    "tnnnnnttkGgGgGgGgGgGGgGgGgGgGgGkttnnnnnt",
    "ttttttt.kkkkkkkkkkkkkkkkkkkkkkkk.ttttttt",
    ".ttttt............................ttttt.",
};

// ======================= the traffic =======================

// A car.
inline constexpr const char *kCoupe[] = {
    "....kkkkkkkkkkkkkkkkkk....",
    "...kRRRRRRRRRRRRRRRRRRk...",
    "..kRcCcCccccccccccCcCcRk..",
    "..kccCcCccccccccccCcCcck..",
    ".kRcCccCccccccccccCccCcRk.",
    "kRRRRRRRRRRRRRRRRRRRRRRRRk",
    "kRRRRRRRRRRRRRRRRRRRRRRRRk",
    "krLLLkkkkkkkkkkkkkkkkLLLrk",
    "krLWLkgppppppppppppgkLWLrk",
    "krlllkgppppppppppppgklllrk",
    "krrrrrrrrrrrrrrrrrrrrrrrrk",
    "kDDDDDDDDDDDDDDDDDDDDDDDDk",
    ".tttttkkkkkkkkkkkkkkttttt.",
    ".tttt................tttt.",
};

// A van.
inline constexpr const char *kVan[] = {
    "..kkkkkkkkkkkkkkkkkkkkkk..",
    ".kRRRRRRRRRRRRRRRRRRRRRRk.",
    ".kRRRRRRRRRRRRRRRRRRRRRRk.",
    ".kRcccccckcccccckccccccRk.",
    ".kRcCccccckcccckcccccCcRk.",
    ".kRccCcccccckkccccccCccRk.",
    ".kRccccccccckkcccccccccRk.",
    ".kRkkkkkkkkkkkkkkkkkkkkRk.",
    ".kRRRRRRRRRRkkRRRRRRRRRRk.",
    ".kRRRRRRRRRRkkRRRRRRRRRRk.",
    ".kRRRRRRRRRRkkRRRRRRRRRRk.",
    ".kRRRRRRRRggkkggRRRRRRRRk.",
    ".kRRRRRRRRRRkkRRRRRRRRRRk.",
    "kLRRRRRRRRRRkkRRRRRRRRRRLk",
    "kLRRRRppppppppppppppRRRRLk",
    "klrrrrpppppppppppppprrrrlk",
    "kGGGGGGGGGGGGGGGGGGGGGGGGk",
    "kDDDDDDDDDDDDDDDDDDDDDDDDk",
    ".ttttkkkkkkkkkkkkkkkktttt.",
    ".tttt................tttt.",
};

// A truck: its box takes the paint as a band.
inline constexpr const char *kTruck[] = {
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "kwwwwwwwwwwwwwwwWWwwwwwwwwwwwwwwwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRwk",
    "kwRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRwk",
    "kwrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWgGggGgWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWgGggGgWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwWWWWWWWWWWWWWWggWWWWWWWWWWWWWWwk",
    "kwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwk",
    "kGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGk",
    "kLLkyyGGGGGGppppppppppGGGGGGyykLLk",
    "kllkkkkkkkkkkkkkkkkkkkkkkkkkkkkllk",
    ".ttttttkkkkkkkkkkkkkkkkkkkktttttt.",
    ".ttttttk..................ktttttt.",
    ".tttttt....................tttttt.",
};

// ======================= by the road =======================

// The coast: a palm tree.
inline constexpr const char *kPalm[] = {
    "............ddd.............",
    "....FFFFF..dFFdd..FFFFF.....",
    "..FFffffFFFdFFFdFFFffffFF...",
    ".FfffdddfffFFFFfffdddfffFF..",
    "FffddFFFffffFfffffFFFFddffF.",
    "fdd.FFffffddffdfffffffFFddfF",
    "d..FffdddffddduddffdddffF.df",
    "..Ffdd..dfd.uUu.dfd..ddffF.d",
    ".Ffd...dfd..uUu..dfd...dfF..",
    ".fd....df...uUu...fd....dfF.",
    "Fd.....fd...uUu...df.....df.",
    "f......d....uuU....f......d.",
    "d...........uUU....d........",
    "............uuU.............",
    "............uUU.............",
    "............uuU.............",
    "...........uUUu.............",
    "...........uuUu.............",
    "...........uUUu.............",
    "...........uuUu.............",
    "...........uUU..............",
    "...........uuU..............",
    "..........uuUU..............",
    "..........uUUu..............",
    "..........uuUu..............",
    "..........uUUu..............",
    "..........uuUu..............",
    "..........uUU...............",
    ".........uuUU...............",
    ".........uUUu...............",
    ".........uuUu...............",
    ".........uUUu...............",
    "........uuuUuu..............",
    "......ffuUUUuuff............",
};

// A sunshade and a towel.
inline constexpr const char *kShade[] = {
    ".......kk.......",
    "....RRRWWRRR....",
    "..RRRRWWWWRRRR..",
    ".RRRRRWWWWRRRRR.",
    "RRRRRWWWWWWRRRRR",
    "r..r..wWWw..r..r",
    ".......gG.......",
    ".......gG.......",
    ".......gG.......",
    "..BBBB.gG.......",
    ".BBBBBBgGqq.....",
    "QQQQQQQQQQQQQQQQ",
};

// A bush, there, in the desert and by the circuit.
inline constexpr const char *kBush[] = {
    ".....FF..FF.....",
    "...FFffFFffFF...",
    "..FfffffffffdF..",
    ".FffdffdffdffdF.",
    ".fffddffdffddfd.",
    "Fffdffddffdffddd",
    "ffddfddffddfdddd",
    "dddddddddddddddd",
};

// A house, there and in the mountains.
inline constexpr const char *kHouse[] = {
    ".....rrrrrrrrrrrrrrrr.....",
    "....rRRRRRRRRRRRRRRRRr....",
    "...rRRRRRRRRRRRRRRRRRRr...",
    "..rRRRRRRRRRRRRRRRRRRRRr..",
    ".rrrrrrrrrrrrrrrrrrrrrrrr.",
    "..qqqqqqqqqqqqqqqqqqqqqq..",
    "..qqcCqqqcCqqqqcCqqqcCqq..",
    "..qqccqqqccqqqqccqqqccqq..",
    "..qqqqqqqqqqqqqqqqqqqqqq..",
    "..QQQQQQQQQQQQQQQQQQQQQQ..",
    "..qqcCqqqcCqqUUqqcCqqqqq..",
    "..qqccqqqccqqUUqqccqqqqq..",
    "..qqqqqqqqqqqUUqqqqqqqqq..",
    "..QQQQQQQQQQQUUQQQQQQQQQ..",
};

// The desert: a cactus.
inline constexpr const char *kCactus[] = {
    ".....kFFk......",
    "....kFFfdk.....",
    "....kFffdk.....",
    "....kFFfdk.kkk.",
    "....kFffdkkFfdk",
    ".kk.kFFfdkkFfdk",
    "kFfkkFffdkkFfdk",
    "kFfkkFFfdkkFfdk",
    "kFfkkFffdkFFfdk",
    "kFfkkFFfdFFfddk",
    "kFffFFffdfffdk.",
    "kFfffFFfdkkkk..",
    ".kfddFffdk.....",
    "..kkkFFfdk.....",
    "....kFffdk.....",
    "....kFFfdk.....",
    "....kFffdk.....",
    "....kFFfdk.....",
    "....kFffdk.....",
    "...qkFFfdkq....",
};

// A rock.
inline constexpr const char *kRock[] = {
    ".......mmmm.......",
    ".....mmqqmmmm.....",
    "....mqqmmmmMMm....",
    "...mqmmmmMmmMMM...",
    "..mqmmmmMMmmmMMM..",
    ".mqmmmMmmMMmmmMMM.",
    ".mmmmmMMmmmMMmMMMM",
    "mmmmMmmMMmmmMMMMMM",
    "mMMMMMMMMMMMMMMMMM",
};

// The city: a street lamp, its light over the road (on the right side; turned round on the left).
inline constexpr const char *kLamp[] = {
    "..gggggggggg",
    ".gggggggggGg",
    "iiiii.....gG",
    "iiiii.....gG",
    ".iii......gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    "..........gG",
    ".........ggG",
};

// A tower, its lit windows yellow.
inline constexpr const char *kTower[] = {
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nknnynnynnknnknnknnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nknnynnynnknnynnynnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nknnynnknnknnknnynnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nknnynnknnynnknnknnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nynnknnynnynnynnknnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nynnynnynnknnynnknnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nynnknnynnynnynnynnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nknnynnknnknnknnknnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nynnynnknnynnknnynnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nknnknnknnknnknnynnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nknnynnknnknnynnknnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nynnynnknnynnknnknnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nynnknnknnynnknnknnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nynnynnynnynnynnknnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nnnnnnnnnnnnnnnnnnnk",
    "nknnknnknnynnknnknnk",
    "nnnnnnnnnnnnnnnnnnnk",
};

// A taller one, blue.
inline constexpr const char *kTallTower[] = {
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vCvvCvvCvvkvvkvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vkvvkvvkvvCvvCvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vkvvCvvkvvCvvkvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vCvvkvvkvvkvvkvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vCvvkvvCvvkvvCvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vCvvCvvkvvkvvCvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vCvvkvvkvvkvvkvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vCvvCvvCvvCvvCvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vCvvkvvCvvkvvkvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vkvvCvvCvvCvvCvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vkvvkvvkvvkvvkvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vkvvkvvCvvkvvkvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vkvvkvvkvvkvvCvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vCvvkvvkvvCvvCvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vkvvkvvkvvCvvkvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vkvvkvvCvvkvvkvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vCvvkvvCvvCvvCvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vCvvCvvkvvCvvkvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vkvvkvvCvvCvvCvk",
    "vvvvvvvvvvvvvvvk",
    "vvvvvvvvvvvvvvvk",
    "vkvvkvvCvvCvvCvk",
};

// A wide one, violet.
inline constexpr const char *kWideTower[] = {
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VkVVoVVkVVoVVkVVoVVoVVkVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VkVVoVVkVVoVVoVVoVVoVVkVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VkVVkVVoVVoVVkVVkVVoVVkVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VkVVkVVkVVkVVkVVkVVkVVkVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VoVVkVVkVVoVVoVVoVVoVVoVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VkVVkVVoVVkVVkVVoVVkVVoVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VkVVkVVkVVkVVoVVoVVoVVkVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VoVVkVVoVVoVVoVVoVVkVVkVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VoVVkVVoVVkVVkVVkVVkVVoVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VoVVkVVkVVkVVkVVkVVoVVoVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
    "VkVVkVVkVVoVVoVVoVVkVVkVVk",
    "VVVVVVVVVVVVVVVVVVVVVVVVVk",
};

// The mountains: a fir under the snow.
inline constexpr const char *kPine[] = {
    "..........zz..........",
    ".........zzzz.........",
    ".........zZZz.........",
    "........zzffzz........",
    ".......zZffffZz.......",
    "......zzffddffzz......",
    "........zffffz........",
    "......zzffffffzz......",
    ".....zZfffddfffZz.....",
    "....zzfffddddfffzz....",
    "...zZfffddddddfffZz...",
    "......zzffffffzz......",
    ".....zzffffffffzz.....",
    "....zZffffddffffZz....",
    "...zzfffddddddfffzz...",
    "..zZfffddddddddfffZz..",
    ".zzfffddddddddddfffzz.",
    "....zzffffffffffzz....",
    "...zZfffffddfffffZz...",
    "..zzffffddddddffffzz..",
    ".zZfffddddddddddfffZz.",
    "zzfffddddddddddddfffzz",
    "zddddddddddddddddddddz",
    ".........uUUu.........",
    ".........uUUu.........",
    ".......zzuUUuzz.......",
};

// A snowdrift.
inline constexpr const char *kDrift[] = {
    "......zzzz......",
    "...zzzzzzzzzz...",
    ".zzzzzzzZZzzzzz.",
    "zzzZZzzZZZZzzZZZ",
    "ZZZZZZZZZZZZZZZZ",
};

// The circuit: a tree.
inline constexpr const char *kTree[] = {
    ".FFFF.",
    "FFffFF",
    "FffffF",
    "ffffff",
    "ffddff",
    ".dUUd.",
    "..UU..",
};

// A stand full of people.
inline constexpr const char *kCrowd[] = {
    "gggggggggggggggggggggggggggggggggggggggggggggggggggggggggggg",
    "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww",
    "gggggggggggggggggggggggggggggggggggggggggggggggggggggggggggg",
    "GGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGG",
    "GGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGG",
    "GGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGG",
    "ssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssn",
    "WWnRRnoonffnyynoonRRnffnffnyynyynoonyynoonoonyynBBnffnBBnBBn",
    "ffnoonWWnRRnBBnRRnWWnRRnWWnRRnffnffnffnRRnWWnffnWWnBBnoonBBn",
    "GGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGG",
    "ssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssn",
    "ffnoonWWnRRnBBnRRnWWnRRnWWnRRnffnffnffnRRnWWnffnWWnBBnoonBBn",
    "WWnRRnWWnBBnRRnWWnffnWWnWWnWWnWWnoonoonffnRRnyynBBnBBnWWnyyn",
    "GGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGG",
    "ssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssn",
    "WWnRRnWWnBBnRRnWWnffnWWnWWnWWnWWnoonoonffnRRnyynBBnBBnWWnyyn",
    "RRnyynyynRRnBBnyynyynyynoonWWnBBnffnffnBBnyynWWnyynyynWWnyyn",
    "GGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGG",
    "ssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssnssn",
    "RRnyynyynRRnBBnyynyynyynoonWWnBBnffnffnBBnyynWWnyynyynWWnyyn",
    "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww",
    "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww",
};

// A wall of tyres.
inline constexpr const char *kTyres[] = {
    "tttttttttttttttt",
    "tRRtWWtRRtWWtRRt",
    "tttttttttttttttt",
    "tRRtWWtRRtWWtRRt",
    "tttttttttttttttt",
};

// The sign of a bend to the left (turned round for a bend to the right).
inline constexpr const char *kTurn[] = {
    "kkkkkkkkkkkkkk",
    "kyyyyyyyyyyyyk",
    "kyyyykkyyyyyyk",
    "kyyykkyyyyyyyk",
    "kyykkkkkkkkyyk",
    "kykkkkkkkkkyyk",
    "kyykkkkkkkkyyk",
    "kyyykkyyyykkyk",
    "kyyyykkyyykkyk",
    "kyyyyyyyyyyyyk",
    "kkkkkkkkkkkkkk",
    "...gG....gG...",
    "...gG....gG...",
    "...gG....gG...",
    "...gG....gG...",
};

// ======================= boards =======================

// By the coast.
inline constexpr const char *kSurfBoard[] = {
    "kkkkkkkkkkkkkkkkkkkkk",
    "kBBBBBBBBBBBBBBBBBBBk",
    "kBBWWBWBWBWWBBWWWBBBk",
    "kBWBBBWBWBWBWBWBBBBBk",
    "kBBWBBWBWBWWBBWWBBBBk",
    "kBBBWBWBWBWBWBWBBBBBk",
    "kBWWBBWWWBWBWBWBBBBBk",
    "kBBBBBBBBBBBBBBBBBBBk",
    "kkkkkkkkkkkkkkkkkkkkk",
    ".....G.........G.....",
    ".....G.........G.....",
    ".....G.........G.....",
    ".....G.........G.....",
    ".....G.........G.....",
};

// In the desert.
inline constexpr const char *kMotelBoard[] = {
    "kkkkkkkkkkkkkkkkkkkkkkkkk",
    "koooooooooooooooooooooook",
    "koWoWooWooWWWoWWWoWoooook",
    "koWWWoWoWooWooWoooWoooook",
    "koWWWoWoWooWooWWooWoooook",
    "koWoWoWoWooWooWoooWoooook",
    "koWoWooWoooWooWWWoWWWoook",
    "koooooooooooooooooooooook",
    "kkkkkkkkkkkkkkkkkkkkkkkkk",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
};

// In the desert.
inline constexpr const char *kGasBoard[] = {
    "kkkkkkkkkkkkkkkkk",
    "krrrrrrrrrrrrrrrk",
    "krrWWrrWrrrWWrrrk",
    "krWrrrWrWrWrrrrrk",
    "krWrWrWWWrrWrrrrk",
    "krWrWrWrWrrrWrrrk",
    "krrWWrWrWrWWrrrrk",
    "krrrrrrrrrrrrrrrk",
    "kkkkkkkkkkkkkkkkk",
    ".....G.....G.....",
    ".....G.....G.....",
    ".....G.....G.....",
    ".....G.....G.....",
    ".....G.....G.....",
};

// In the city.
inline constexpr const char *kHotelBoard[] = {
    "kkkkkkkkkkkkkkkkkkkkkkkkk",
    "kDDDDDDDDDDDDDDDDDDDDDDDk",
    "kDWDWDDWDDWWWDWWWDWDDDDDk",
    "kDWDWDWDWDDWDDWDDDWDDDDDk",
    "kDWWWDWDWDDWDDWWDDWDDDDDk",
    "kDWDWDWDWDDWDDWDDDWDDDDDk",
    "kDWDWDDWDDDWDDWWWDWWWDDDk",
    "kDDDDDDDDDDDDDDDDDDDDDDDk",
    "kkkkkkkkkkkkkkkkkkkkkkkkk",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
};

// In the city.
inline constexpr const char *kArcadeBoard[] = {
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "kbbbbbbbbbbbbbbbbbbbbbbbbbbbk",
    "kbbWbbWWbbbWWbbWbbWWbbWWWbbbk",
    "kbWbWbWbWbWbbbWbWbWbWbWbbbbbk",
    "kbWWWbWWbbWbbbWWWbWbWbWWbbbbk",
    "kbWbWbWbWbWbbbWbWbWbWbWbbbbbk",
    "kbWbWbWbWbbWWbWbWbWWbbWWWbbbk",
    "kbbbbbbbbbbbbbbbbbbbbbbbbbbbk",
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    ".....G.................G.....",
    ".....G.................G.....",
    ".....G.................G.....",
    ".....G.................G.....",
    ".....G.................G.....",
};

// In the mountains.
inline constexpr const char *kSkiBoard[] = {
    "kkkkkkkkkkkkkkkkk",
    "kBBBBBBBBBBBBBBBk",
    "kBBWWBWBWBWWWBBBk",
    "kBWBBBWBWBBWBBBBk",
    "kBBWBBWWBBBWBBBBk",
    "kBBBWBWBWBBWBBBBk",
    "kBWWBBWBWBWWWBBBk",
    "kBBBBBBBBBBBBBBBk",
    "kkkkkkkkkkkkkkkkk",
    ".....G.....G.....",
    ".....G.....G.....",
    ".....G.....G.....",
    ".....G.....G.....",
    ".....G.....G.....",
};

// By the circuit.
inline constexpr const char *kTurboBoard[] = {
    "kkkkkkkkkkkkkkkkkkkkkkkkk",
    "kRRRRRRRRRRRRRRRRRRRRRRRk",
    "kRWWWRWRWRWWRRWWRRRWRRRRk",
    "kRRWRRWRWRWRWRWRWRWRWRRRk",
    "kRRWRRWRWRWWRRWWRRWRWRRRk",
    "kRRWRRWRWRWRWRWRWRWRWRRRk",
    "kRRWRRWWWRWRWRWWRRRWRRRRk",
    "kRRRRRRRRRRRRRRRRRRRRRRRk",
    "kkkkkkkkkkkkkkkkkkkkkkkkk",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
};

// By the circuit.
inline constexpr const char *kZilloBoard[] = {
    "kkkkkkkkkkkkkkkkkkkkkkkkk",
    "kBBBBBBBBBBBBBBBBBBBBBBBk",
    "kBWWWBWWWBWBBBWBBBBWBBBBk",
    "kBBBWBBWBBWBBBWBBBWBWBBBk",
    "kBBWBBBWBBWBBBWBBBWBWBBBk",
    "kBWBBBBWBBWBBBWBBBWBWBBBk",
    "kBWWWBWWWBWWWBWWWBBWBBBBk",
    "kBBBBBBBBBBBBBBBBBBBBBBBk",
    "kkkkkkkkkkkkkkkkkkkkkkkkk",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
    ".....G.............G.....",
};

// By the circuit.
inline constexpr const char *kFuelBoard[] = {
    "kkkkkkkkkkkkkkkkkkkkk",
    "kfffffffffffffffffffk",
    "kfWWWfWfWfWWWfWfffffk",
    "kfWfffWfWfWfffWfffffk",
    "kfWWffWfWfWWffWfffffk",
    "kfWfffWfWfWfffWfffffk",
    "kfWfffWWWfWWWfWWWfffk",
    "kfffffffffffffffffffk",
    "kkkkkkkkkkkkkkkkkkkkk",
    ".....G.........G.....",
    ".....G.........G.....",
    ".....G.........G.....",
    ".....G.........G.....",
    ".....G.........G.....",
};

// ======================= over the road =======================

// The arch halfway through a stage: its feet are on both sides of the road.
inline constexpr const char *kCheckpoint[] = {
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB",
    "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB",
    "BBBBBBBBBBBBBBBBBWWBWBWBWWWBBWWBWBWBWWBBBWBBWWWBWWBBWWWBBBBBBBBBBBBBBBBB",
    "BBBBBBBBBBBBBBBBWBBBWBWBWBBBWBBBWBWBWBWBWBWBBWBBWBWBBWBBBBBBBBBBBBBBBBBB",
    "BBBBBBBBBBBBBBBBWBBBWWWBWWBBWBBBWWBBWWBBWBWBBWBBWBWBBWBBBBBBBBBBBBBBBBBB",
    "BBBBBBBBBBBBBBBBWBBBWBWBWBBBWBBBWBWBWBBBWBWBBWBBWBWBBWBBBBBBBBBBBBBBBBBB",
    "BBBBBBBBBBBBBBBBBWWBWBWBWWWBBWWBWBWBWBBBBWBBWWWBWBWBBWBBBBBBBBBBBBBBBBBB",
    "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB",
    "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB",
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
    "kWW..................................................................WWk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
    "kWW..................................................................WWk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
    "kWW..................................................................WWk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
    "kWW..................................................................WWk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
    "kWW..................................................................WWk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
};

// The one of the grand prix.
inline constexpr const char *kFinish[] = {
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "kkWWkkWWkkWWkkWWkkWWkRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRkkWWkkWWkkWWkkWWkkWW",
    "WWkkWWkkWWkkWWkkWWkkWRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRWWkkWWkkWWkkWWkkWWkk",
    "WWkkWWkkWWkkWWkkWWkkWRRRWWWRWWWRWWRRWWWRRWWRWRWRRRRRWWkkWWkkWWkkWWkkWWkk",
    "kkWWkkWWkkWWkkWWkkWWkRRRWRRRRWRRWRWRRWRRWRRRWRWRRRRRkkWWkkWWkkWWkkWWkkWW",
    "kkWWkkWWkkWWkkWWkkWWkRRRWWRRRWRRWRWRRWRRRWRRWWWRRRRRkkWWkkWWkkWWkkWWkkWW",
    "WWkkWWkkWWkkWWkkWWkkWRRRWRRRRWRRWRWRRWRRRRWRWRWRRRRRWWkkWWkkWWkkWWkkWWkk",
    "WWkkWWkkWWkkWWkkWWkkWRRRWRRRWWWRWRWRWWWRWWRRWRWRRRRRWWkkWWkkWWkkWWkkWWkk",
    "kkWWkkWWkkWWkkWWkkWWkRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRkkWWkkWWkkWWkkWWkkWW",
    "kkWWkkWWkkWWkkWWkkWWkRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRkkWWkkWWkkWWkkWWkkWW",
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
    "kWW..................................................................WWk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
    "kWW..................................................................WWk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
    "kWW..................................................................WWk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
    "kWW..................................................................WWk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
    "kWW..................................................................WWk",
    "kRR..................................................................RRk",
    "kRR..................................................................RRk",
    "kWW..................................................................WWk",
};

// ======================= checks =======================

DRAWING_CHECK(kCar, kInks);
DRAWING_CHECK(kHeadsFirst, kInks);
DRAWING_CHECK(kHeadsNext, kInks);
DRAWING_CHECK(kBike, kInks);
DRAWING_CHECK(kFormula, kInks);
DRAWING_CHECK(kCoupe, kInks);
DRAWING_CHECK(kVan, kInks);
DRAWING_CHECK(kTruck, kInks);
DRAWING_CHECK(kPalm, kInks);
DRAWING_CHECK(kShade, kInks);
DRAWING_CHECK(kBush, kInks);
DRAWING_CHECK(kHouse, kInks);
DRAWING_CHECK(kCactus, kInks);
DRAWING_CHECK(kRock, kInks);
DRAWING_CHECK(kLamp, kInks);
DRAWING_CHECK(kTower, kInks);
DRAWING_CHECK(kTallTower, kInks);
DRAWING_CHECK(kWideTower, kInks);
DRAWING_CHECK(kPine, kInks);
DRAWING_CHECK(kDrift, kInks);
DRAWING_CHECK(kTree, kInks);
DRAWING_CHECK(kCrowd, kInks);
DRAWING_CHECK(kTyres, kInks);
DRAWING_CHECK(kTurn, kInks);
DRAWING_CHECK(kSurfBoard, kInks);
DRAWING_CHECK(kMotelBoard, kInks);
DRAWING_CHECK(kGasBoard, kInks);
DRAWING_CHECK(kHotelBoard, kInks);
DRAWING_CHECK(kArcadeBoard, kInks);
DRAWING_CHECK(kSkiBoard, kInks);
DRAWING_CHECK(kTurboBoard, kInks);
DRAWING_CHECK(kZilloBoard, kInks);
DRAWING_CHECK(kFuelBoard, kInks);
DRAWING_CHECK(kCheckpoint, kInks);
DRAWING_CHECK(kFinish, kInks);

}  // namespace racer
}  // namespace megazillo
