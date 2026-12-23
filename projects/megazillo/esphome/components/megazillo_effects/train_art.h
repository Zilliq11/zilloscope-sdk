#pragma once
// The drawings of the train effect's trains (train.cpp) and their colours; the lands they cross are in
// train_scenery_art.h. No code here: rows of letters, one letter per pixel, '.' transparent. To change a drawing,
// change its letters (or add and remove whole rows and columns: every row of a drawing has the same length); to change
// a colour, change it in kInks. The build stops, and names the drawing, when something does not fit.
// Every train looks to the right. The colours are those of noon: the code gives them the light of the hour. A window
// (m) lights up at night.
#include "drawing.h"

namespace megazillo {
namespace train {

using zilloscope::Rgb;

// ======================= the colours =======================

inline constexpr Ink kInks[] = {
    // black, for the shadows, the wheels and the gaps
    {'x', {14, 14, 20}},
    // dark green to light green
    {'1', {24, 40, 34}},
    {'2', {34, 78, 60}},
    {'3', {58, 122, 90}},
    {'4', {140, 200, 160}},
    // dark red to light red: the frontier train, the containers
    {'5', {100, 20, 20}},
    {'6', {176, 36, 30}},
    {'7', {230, 84, 60}},
    // brass
    {'y', {176, 124, 40}},
    {'Y', {250, 214, 110}},
    // the steam train's coaches
    {'r', {92, 24, 30}},
    {'s', {140, 40, 40}},
    {'t', {190, 74, 60}},
    // the windows
    {'m', {120, 150, 170}},
    // white, greys, coal
    {'w', {240, 240, 236}},
    {'g', {150, 150, 160}},
    {'h', {100, 100, 112}},
    {'k', {30, 26, 30}},
    // wood, logs
    {'b', {90, 60, 44}},
    {'B', {140, 94, 60}},
    {'o', {226, 130, 50}},
    // the white trains, their bands
    {'e', {240, 242, 248}},
    {'d', {204, 210, 222}},
    {'c', {140, 148, 166}},
    {'n', {70, 96, 120}},
    {'O', {236, 96, 30}},
    {'z', {40, 170, 110}},
    // the diesel
    {'q', {150, 66, 14}},
    {'Q', {216, 108, 20}},
    {'P', {255, 168, 50}},
    // the night express
    {'j', {16, 26, 70}},
    {'J', {28, 46, 112}},
    {'K', {60, 86, 160}},
    // yellow wood
    {'u', {130, 84, 30}},
    {'U', {190, 134, 50}},
    {'W', {232, 184, 90}},
};

// The containers' colours: the paint (6 in their drawing), their edges (7), their foot (5).
struct Paint {
  Rgb paint, edge, foot;
};
inline constexpr Paint kPaints[] = {
    {{200, 48, 42}, {138, 28, 36}, {232, 80, 62}},      // red
    {{31, 99, 180}, {20, 62, 124}, {63, 138, 222}},     // blue
    {{44, 138, 86}, {26, 90, 58}, {76, 180, 120}},      // green
    {{216, 146, 30}, {148, 96, 14}, {244, 184, 68}},    // yellow
    {{138, 142, 154}, {92, 96, 108}, {180, 184, 196}},  // grey
    {{106, 58, 140}, {68, 34, 92}, {144, 88, 184}},     // violet
};

// ======================= a car =======================

// A wheel: its column in the drawing, and its radius. It stands on the rail; one of more than 3 has spokes.
struct Wheel {
  int16_t x;
  float radius;
};
// A drawing on its wheels: how many rows its top is above the rail, how many wheels, and which.
struct Car {
  Drawing drawing;
  int rise;
  int wheels;
  Wheel wheel[6];
};

// ======================= the steam train =======================

// The engine. The code draws its wheels, its rods and its smoke.
inline constexpr const char *kEngine[] = {
    "1111111111111111........................yYyYy.....",
    "1xxxxxxxxxxxxxxx.........................11x......",
    ".4444444444443...........................1xx......",
    ".4333333333332........YYYYY....443.......11x......",
    ".433mmmm333332........YYYYy....444....1111xx11....",
    ".433mmmm3333324444y444YYYyyy44444244y411111111....",
    ".433mmmm3333324444y444yyyyyy44432144y4111111112...",
    ".433mmmm3333314444y44444444y44444444y4111111112...",
    ".43333333333324444y44444444y44444444y4111111112...",
    ".43232323232314343y34343434y43434343y3111111112Y..",
    ".42323232323223333y33333333y33333333y3x1x1x1x12Y..",
    ".33232323232312222y22222222y22222222y21x1x1x1x2...",
    ".42323232323211212y21212121y12121212y2xxxxxxxx2...",
    ".33232323232311111y11111111y11111111y1xxxxxxxx....",
    ".47777777777777777777777777777777777777777777776..",
    ".26555555555555555555555555555555555555555555575..",
    "............................................6.55..",
    "............................................6666..",
};
inline constexpr Car kEngineCar = {drawing(kEngine), 20, 5, {{6, 4}, {16, 4}, {26, 4}, {36, 2}, {42, 2}}};

// Its tender, full of coal.
inline constexpr const char *kTender[] = {
    ".....111111111......",
    "....1x1x1x1x1x1.....",
    "...1x1x1x1x1x1x1x...",
    ".444444444444444443.",
    ".433333333333333332.",
    ".433333333333333332.",
    ".43yyyyyyyyyyyyyy31.",
    ".432323232323232322.",
    ".423232323232323231.",
    ".332323232323232321.",
    ".423232323232323231.",
    "17777777777777777776",
    "x6555555555555555555",
};
inline constexpr Car kTenderCar = {drawing(kTender), 16, 3, {{4, 2}, {9, 2}, {15, 2}}};

// A coach.
inline constexpr const char *kCoach[] = {
    "222222222222222222222222222222222222222222",
    "211111111111111111111111111111111111111111",
    ".ttttttttttttttttttttttttttttttttttttttts.",
    ".ttststststststststststststststststststss.",
    ".tstmmmmstmmmmstmmmmstmmmmstmmmmstmmmmstr.",
    ".ttsmmmmtsmmmmtsmmmmtsmmmmtsmmmmtsmmmmtss.",
    ".tssmmmmssmmmmssmmmmssmmmmssmmmmssmmmmssr.",
    ".tssmmmmssmmmmssmmmmssmmmmssmmmmssmmmmssr.",
    ".tssssssssssssssssssssssssssssssssssssssr.",
    ".yYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyY.",
    ".tssssssssssssssssssssssssssssssssssssssr.",
    ".tssssssssssssssssssssssssssssssssssssssr.",
    ".srrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrr.",
    "1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x",
};
inline constexpr Car kCoachCar = {drawing(kCoach), 17, 4, {{6, 2}, {12, 2}, {29, 2}, {35, 2}}};

// ======================= the high-speed train =======================

// The engine, at both ends: the last one is turned around.
inline constexpr const char *kBullet[] = {
    "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee.........................",
    "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeedeeeeeeeeeeeee....................",
    "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeedeeeeeeeeeeeeeeeee................",
    "eeeeeecccceeeecccceeeecccceeeedeeeeeeeeeennnnnnneeee............",
    "eeeeeecccceeeecccceeeecccceeeedeeeeeeeeeeexnxnxnxneeeee.........",
    "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeedeeeeeeeeeeeexnxnxnxnxneeee.......",
    "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeedeeeeeeeeeeeeeeeeeeeeeeeeeeee.....",
    "oooooooooooooooooooooooooooooodooooooooooooooooooooooooooooeee..",
    "OOOOOOOOOOOOOOOOOOOOOOOOOOOOOOdOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOee",
    "OOOOOOOOOOOOOOOOOOOOOOOOOOOOOOdOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOO",
    "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeedeeeeeeeeeeeeeeeeeeeeeeeeeeeeeYYee",
    "dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddccc",
    "ccccccccccccccccccccccccccccccdccccccccccccccccccccccccccccccccc",
    "ccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc...",
};
inline constexpr Car kBulletCar = {drawing(kBullet), 14, 4, {{12, 1.4f}, {18, 1.4f}, {42, 1.4f}, {48, 1.4f}}};

// A coach.
inline constexpr const char *kBulletCoach[] = {
    "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeex.",
    "eedeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeex.",
    "eedeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeex.",
    "eedeeemmmmmeemmmmmeemmmmmeemmmmmeemmmmmeemmmmmeex.",
    "eedeeemmmmmeemmmmmeemmmmmeemmmmmeemmmmmeemmmmmeex.",
    "eedeeemmmmmeemmmmmeemmmmmeemmmmmeemmmmmeemmmmmeex.",
    "eedeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeex.",
    "oodooooooooooooooooooooooooooooooooooooooooooooox.",
    "OOdOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOx.",
    "OOdOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOx.",
    "eedeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeex.",
    "ddddddddddddddddddddddddddddddddddddddddddddddddx.",
    "ccccccccccccccccccccccccccccccccccccccccccccccccx.",
    "ccccccccccccccccccccccccccccccccccccccccccccccccx.",
};
inline constexpr Car kBulletCoachCar = {drawing(kBulletCoach), 14, 4, {{8, 1.4f}, {14, 1.4f}, {35, 1.4f}, {41, 1.4f}}};

// ======================= the freight train =======================

// The engine.
inline constexpr const char *kDiesel[] = {
    ".........................................1x1x1x1x1x1x1x.....",
    "..........................................PPPPPPPPPPPQ......",
    "............1111x.........11111111........PPQPQPQPQPQQ......",
    "............1xxxx.........1xxxxxxx........PQmmmmPQmmmq......",
    "..1212121212121212121212121212121212121212PPmmmmQPmmmQ......",
    "..PPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPQPQmmmmPQmmmq......",
    "..PPQPQPQPQPQPQPQPQPQPQPQPQPQPQPQPQPQPQPQQPPQPQPQPQPQQ......",
    "..PQPqPQPqPQPqPQPqPQPqPQPqPQPqPQPqPQPqPQPqPQPQPQPQPQPqPPPPQ.",
    "..PQQqQQQqQQQqQQQqQQQqQQQqQQQqQQQqQQQqQQQQPQQQQQQQQQQQPQQQY.",
    "..PQQqQQQqQQQqQQQqQQQqQQQqQQQqQQQqQQQqQQQqPQQQQQQQQQQqPQQQY.",
    "..PQQqQQQqQQQqQQQqQQQqQQQqQQQqQQQqQQQqQQQqPQQQQQQQQQQqPQQQq.",
    "..111111111111111111111111111111111111111111111111111xPQQQq.",
    "..xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxQQQQq.",
    "g.Qqqqgqqqqqgqqqqqgqqqqqgqqqqqgqqqqqgqqqqqgqqqqqgqqqqqgqqqq.",
    "111111111111111111111111111111111111111111111111111111111111",
    "1xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx",
};
inline constexpr Car kDieselCar = {drawing(kDiesel), 19, 6, {{8, 2}, {13, 2}, {18, 2}, {42, 2}, {47, 2}, {52, 2}}};

// Two containers, each pair painted in one of kPaints.
inline constexpr const char *kBoxes[] = {
    ".777777777777777777777777.777777777777777777777776..",
    ".767676767676767676767675.776767676767676767676766..",
    ".776767676767676767676766.767676767676767676767675..",
    ".766666666666666666666665.766666666666666666666666..",
    ".766666666666666666666666.766666666666666666666665..",
    ".766666666666666666666665.766666666666666666666665..",
    ".766666666666666666666665.766666666666666666666665..",
    ".766666666666666666666665.766666666666666666666665..",
    ".766666666666666666666665.766666666666666666666665..",
    ".766666666666666666666665.766666666666666666666665..",
    ".655555555555555555555555.655555555555555555555555..",
    "11111111111111111111111111111111111111111111111111x.",
    "1xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx.",
};
inline constexpr Car kBoxesCar = {drawing(kBoxes), 16, 4, {{7, 2}, {12, 2}, {38, 2}, {43, 2}}};

// A tank.
inline constexpr const char *kTank[] = {
    "..................hhhhhg....................",
    "..................hhghgg....................",
    ".....wwwwwwwwwwwwwhgggggwwwwwwwwwwwwww......",
    "...wwwwwwwwwgwwwwwwwwwwwwwwwwwgwwwwwwwww....",
    "...wwwwwwwwwgwwwwwwwwwwwwwwwwwgwwwwwwwww....",
    "..wwwwwwwwwwgwwwwwwwwwwwwwwwwwgwwwwwwwwww...",
    "..whwhwhwhwhghwhwhwhwhwhwhwhwhghwhwhwhwhw...",
    "..hhhhhhhhhhghhhhhhhhhhhhhhhhhghhhhhhhhhh...",
    "..hOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOh...",
    "...hghghghghghghghghghghghghghghghghghgh....",
    "...ggggggggggggggggggggggggggggggggggggg....",
    ".....ggggggggggggggggggggggggggggggggg......",
    "............................................",
    "111111111111111111111111111111111111111111x.",
    "1xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx.",
};
inline constexpr Car kTankCar = {drawing(kTank), 18, 4, {{6, 2}, {11, 2}, {31, 2}, {36, 2}}};

// Coal.
inline constexpr const char *kHopper[] = {
    "....kx...........x.kx...........x.kx......",
    "...kxkkxk.......xkkxkkx........xkkxkkx....",
    "...xkkxkk..k..kxkkxkkxkk..k..kxkkxkkxk....",
    "...kkxkkxkkxkkxkkxkkxkkxkkxkkxkkxkkxkk....",
    ".hghghghghghghghghghghghghghghghghghghghg.",
    ".hhhh1hhhh1hhhh1hhhh1hhhh1hhhh1hhhh1hhhhh.",
    "..hhh1hhhh1hhhh1hhhh1hhhh1hhhh1hhhh1hhhh..",
    "..hhh1hhhh1hhhh1hhhh1hhhh1hhhh1hhhh1hhhh..",
    "...hh1hhhh1hhhh1hhhh1hhhh1hhhh1hhhh1hhh...",
    "...h111h1h1h1h111h1h1h1h111h1h1h1h111h1...",
    "....h1h1h111h1h1h1h111h1h1h1h111h1h1h1....",
    "....111h1h1h1h111h1h1h1h111h1h1h1h111h....",
    ".....11111111111111111111111111111111.....",
    "1111111111111111111111111111111111111111x.",
    "1xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx.",
};
inline constexpr Car kHopperCar = {drawing(kHopper), 18, 4, {{6, 2}, {11, 2}, {29, 2}, {34, 2}}};

// Logs.
inline constexpr const char *kLogs[] = {
    "......tttttttttttttto....tttttttttttttto......",
    "..x...tttttttttttttoy.x..tttttttttttttoy...1..",
    "..1...BBBBBBBBBBBBBoy.1..BBBBBBBBBBBBBoy...x..",
    "..x...bbbbbbbbbbbbbbo.x..bbbbbbbbbbbbbbo...1..",
    "..1..tttttttttttttttto1.tttttttttttttttto..x..",
    "..x..tttttttttttttttoyx.tttttttttttttttoy..1..",
    "..1..BBBBBBBBBBBBBBBoy1.BBBBBBBBBBBBBBBoy..x..",
    "..x..bbbbbbbbbbbbbbbbox.bbbbbbbbbbbbbbbbo..1..",
    "..1.tttttttttttttttttt1tttttttttttttttttto.x..",
    "..x.tttttttttttttttttoxtttttttttttttttttoy.1..",
    "..1.BBBBBBBBBBBBBBBBBo1BBBBBBBBBBBBBBBBBoy.x..",
    "..x.bbbbbbbbbbbbbbbbbbxbbbbbbbbbbbbbbbbbbo.1..",
    "111111111111111111111111111111111111111111111.",
    "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx.",
};
inline constexpr Car kLogsCar = {drawing(kLogs), 17, 4, {{7, 2}, {12, 2}, {33, 2}, {38, 2}}};

// ======================= the night express =======================

// The engine.
inline constexpr const char *kNight[] = {
    "...x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1.....",
    "..KKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKK...",
    ".KKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKj..",
    ".KJmmmnKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJnmmmJ..",
    ".KJmmmnJJJJJxxxxxJJJxxxxxJJJxxxxxJJJJJJJJnmmmj..",
    ".KJmmmnJJJJJ1x1x1JJJ1x1x1JJJ1x1x1JJJJJJJJnmmmJ..",
    ".KJJJJJJJJJJxxxxxJJJxxxxxJJJxxxxxJJJJJJJJJJJJj..",
    ".KJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJj..",
    ".KJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJj..",
    ".YyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYy.",
    ".KJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJjY.",
    ".KJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJj..",
    "..jjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjj...",
    "1111111111111111111111111111111111111111111111x.",
    "1xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx.",
};
inline constexpr Car kNightCar = {drawing(kNight), 18, 4, {{7, 2}, {13, 2}, {33, 2}, {39, 2}}};

// A sleeping car.
inline constexpr const char *kSleeper[] = {
    "ggggggggggggggggggggggggggggggggggggggggggggggggx.",
    "hhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhx.",
    "KKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKJKx.",
    "yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyx.",
    "KJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJx.",
    "KJJmmmmJJmmmmJJmmmmJJmmmmJJJJmmmmJJmmmmJJmmmmJJJx.",
    "KJJmmmmJJmmmmJJmmmmJJmmmmJJJJmmmmJJmmmmJJmmmmJJJx.",
    "KJJmmmmJJmmmmJJmmmmJJmmmmJJJJmmmmJJmmmmJJmmmmJJJx.",
    "KJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJx.",
    "YyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyYyx.",
    "KJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJx.",
    "KJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJx.",
    "Jjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjx.",
    "1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1xx.",
};
inline constexpr Car kSleeperCar = {drawing(kSleeper), 17, 4, {{7, 2}, {13, 2}, {35, 2}, {41, 2}}};

// ======================= the frontier train =======================

// The engine.
inline constexpr const char *kFrontier[] = {
    "...................................1x1x1x1x1x1........",
    "....................................xxxxxxxxx.........",
    "....................................xxxxxxxxx.........",
    "111111111111111......................1x1x1x1..........",
    "xxxxxxxxxxxxxxx......................x1x1x1YYYy.......",
    ".777777777777......YYY.....YYY.........11x.YYyw.......",
    ".76mmm67mmm75.....YYYYy...YYYYy........1xx.YyYw.......",
    ".77mmm76mmm66.....YYYyy...YYYyy.......1xxx1yyyy.......",
    ".76mmm67mmm753333yyYyyy3y3yYyyy3y3333311111...........",
    ".76mmm66mmm663333y3yyy33y33yyy33y3333311111...........",
    ".7666666666653333y333333y3333333y3333311111...........",
    ".7666666666652323y323232y2323232y2323211111...........",
    ".7666666666652222y222222y2222222y22222x1x1x...........",
    ".7666666666651111y111111y1111111y11111xxxxx...........",
    ".7666666666651111y111111y1111111y11111xxxxx...........",
    ".66666666666666666666666666666666666666666667676......",
    "............................................66565.....",
    "............................................665656....",
    "............................................56555555..",
    "............................................656565656.",
};
inline constexpr Car kFrontierCar = {drawing(kFrontier), 22, 5, {{7, 4}, {17, 4}, {28, 2}, {34, 2}, {40, 2}}};

// Its tender, full of wood.
inline constexpr const char *kWood[] = {
    "....bBb.bBb.bB......",
    "...bBbbBbbBbbBb.....",
    "...BbbBbbBbbBbb.....",
    "777777777777777776..",
    "766666666666666666..",
    "766666666666666665..",
    "766666666666666665..",
    "766666666666666665..",
    "666666666666666665..",
    "766666666666666665..",
    "yYyYyYyYyYyYyYyYyYy.",
};
inline constexpr Car kWoodCar = {drawing(kWood), 14, 2, {{5, 2}, {13, 2}}};

// A wooden coach and its platforms.
inline constexpr const char *kWagon[] = {
    "........12121212121212121212121212..........",
    ".22222222222222222222222222222222222222221..",
    ".21111111111111111111111111111111111111111..",
    ".k..WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWU...k..",
    ".k..WWUWUWUWUWUWUWUWUWUWUWUWUWUWUWUWUU...k..",
    ".k..WUWmmmWUWmmmWUWmmmWUWmmmWUWmmmWUWu...k..",
    ".k..WUUmmmUUUmmmUUUmmmUUUmmmUUUmmmUUUU...k..",
    ".k..WUUmmmUUUmmmUUUmmmUUUmmmUUUmmmUUUu...k..",
    ".k11WUUmmmUUUmmmUUUmmmUUUmmmUUUmmmUUUu111k..",
    ".k..WUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUu...k..",
    ".k..uuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuu...k..",
    ".k11WUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUu111k..",
    ".k..Uuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuu...k..",
    ".11x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x11..",
};
inline constexpr Car kWagonCar = {drawing(kWagon), 18, 4, {{9, 2}, {14, 2}, {28, 2}, {33, 2}}};

// ======================= the metro =======================

// The car with the cab, at both ends: the last one is turned around.
inline constexpr const char *kMetro[] = {
    "..ghghghghghghghghghghghghghghghghghghghghghghgh........",
    "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwhw.....",
    "wwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwh...",
    "wmmmmmmhcmmcwmmmmmmhcmmcwmmmmmmhcmmcwmmmmmmhcmmcwhmmm...",
    "wmmmmmmwcmmchmmmmmmwcmmchmmmmmmwcmmchmmmmmmwcmmchwmmmm..",
    "wmmmmmmhcmmcwmmmmmmhcmmcwmmmmmmhcmmcwmmmmmmhcmmcwhmmmm..",
    "wmmmmmmwcmmchmmmmmmwcmmchmmmmmmwcmmchmmmmmmwcmmchhmmmm..",
    "whhhhhhhchhchhhhhhhhchhchhhhhhhhchhchhhhhhhhchhchhhhhhh.",
    "whhhhhhhchhchhhhhhhhchhchhhhhhhhchhchhhhhhhhchhchhhhhhh.",
    "zzzzzzzzczzczzzzzzzzczzczzzzzzzzczzczzzzzzzzczzczzzzzzh.",
    "zzzzzzzzczzczzzzzzzzczzczzzzzzzzczzczzzzzzzzczzczzzzzYc.",
    "whhhhhhhchhchhhhhhhhchhchhhhhhhhchhchhhhhhhhchhchchchch.",
    "hcccccccccccccccccccccccccccccccccccccccccccccccccc.....",
    "1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x..",
};
inline constexpr Car kMetroCar = {drawing(kMetro), 17, 4, {{8, 2}, {14, 2}, {38, 2}, {44, 2}}};

// A car.
inline constexpr const char *kMetroMiddle[] = {
    "..ghghghghghghghghghghghghghghghghghghghghghghgh....",
    "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwx.",
    "wwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwhwx.",
    "wmmmmmmhcmmcwmmmmmmhcmmcwmmmmmmhcmmcwmmmmmmhcmmcwhx.",
    "wmmmmmmwcmmchmmmmmmwcmmchmmmmmmwcmmchmmmmmmwcmmchwx.",
    "wmmmmmmhcmmcwmmmmmmhcmmcwmmmmmmhcmmcwmmmmmmhcmmcwhx.",
    "wmmmmmmwcmmchmmmmmmwcmmchmmmmmmwcmmchmmmmmmwcmmchwx.",
    "whhhhhhhchhchhhhhhhhchhchhhhhhhhchhchhhhhhhhchhchhx.",
    "whhhhhhhchhchhhhhhhhchhchhhhhhhhchhchhhhhhhhchhchhx.",
    "zzzzzzzzczzczzzzzzzzczzczzzzzzzzczzczzzzzzzzczzczzx.",
    "zzzzzzzzczzczzzzzzzzczzczzzzzzzzczzczzzzzzzzczzczzx.",
    "whhhhhhhchhchhhhhhhhchhchhhhhhhhchhchhhhhhhhchhchhx.",
    "hcccccccccccccccccccccccccccccccccccccccccccccccccx.",
    "1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1x1xx.",
};
inline constexpr Car kMetroMiddleCar = {drawing(kMetroMiddle), 17, 4, {{8, 2}, {14, 2}, {36, 2}, {42, 2}}};

// ======================= checks =======================

DRAWING_CHECK(kEngine, kInks);
DRAWING_CHECK(kTender, kInks);
DRAWING_CHECK(kCoach, kInks);
DRAWING_CHECK(kBullet, kInks);
DRAWING_CHECK(kBulletCoach, kInks);
DRAWING_CHECK(kDiesel, kInks);
DRAWING_CHECK(kBoxes, kInks);
DRAWING_CHECK(kTank, kInks);
DRAWING_CHECK(kHopper, kInks);
DRAWING_CHECK(kLogs, kInks);
DRAWING_CHECK(kNight, kInks);
DRAWING_CHECK(kSleeper, kInks);
DRAWING_CHECK(kFrontier, kInks);
DRAWING_CHECK(kWood, kInks);
DRAWING_CHECK(kWagon, kInks);
DRAWING_CHECK(kMetro, kInks);
DRAWING_CHECK(kMetroMiddle, kInks);

}  // namespace train
}  // namespace megazillo
