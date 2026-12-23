#pragma once
// The drawings of the speedster effect (speedster.cpp, speedster_pipe.cpp) and the colours of its zones. No code of the
// run here: rows of letters, one letter per pixel, '.' transparent. To change a drawing, change its letters (or add and
// remove whole rows and columns: every row of a drawing has the same length); to change a colour, change it in kInks,
// or in a zone of kZones. The build stops, and names the drawing, when something does not fit. All drawn for this
// display.
#include <cstddef>

#include "drawing.h"

namespace megazillo {
namespace speedster {

using zilloscope::Rgb;

// ======================= the colours of the drawings =======================

inline constexpr Ink kInks[] = {
    // outline, eye, white, mouth, inside of the ears
    {'X', {14, 16, 40}},
    {'K', {16, 14, 30}},
    {'W', {255, 255, 255}},
    {'S', {150, 70, 60}},
    {'p', {255, 170, 170}},
    // fur, dark to light
    {'1', {8, 84, 104}},
    {'2', {14, 130, 146}},
    {'3', {38, 184, 188}},
    {'4', {140, 236, 220}},
    // belly and muzzle, dark to light
    {'c', {214, 172, 130}},
    {'d', {250, 222, 178}},
    {'e', {255, 246, 220}},
    // boots, dark to light
    {'u', {92, 40, 150}},
    {'v', {150, 74, 220}},
    {'w', {214, 160, 255}},
    // metal, dark to light
    {'k', {50, 54, 74}},
    {'l', {96, 104, 130}},
    {'m', {160, 170, 196}},
    {'n', {232, 240, 255}},
    // red, dark to light
    {'r', {130, 16, 40}},
    {'s', {206, 34, 50}},
    {'t', {250, 84, 70}},
    // brown, orange, yellow
    {'g', {180, 90, 10}},
    {'h', {236, 150, 30}},
    {'y', {255, 210, 90}},
    // leaves, dark to light
    {'5', {12, 92, 60}},
    {'6', {30, 146, 70}},
    {'7', {92, 204, 84}},
    {'8', {186, 246, 130}},
    // rock
    {'i', {206, 116, 66}},
    // blue light, ice
    {'A', {30, 130, 220}},
    {'B', {130, 230, 255}},
};

// The scarf (its upper edge, the rest, its knot), which follows the hare and is drawn by the code.
inline constexpr Rgb kScarf{255, 150, 60}, kScarfShade{226, 70, 30}, kScarfKnot{255, 130, 50};
// The rings, from their top to their bottom.
inline constexpr Rgb kGold[3] = {{255, 236, 130}, {255, 190, 40}, {190, 110, 10}};
// The strips on the ground that throw the hare forward.
inline constexpr Rgb kStrip[2] = {{255, 90, 60}, {255, 230, 120}};
// What the hare leaves behind it at full speed: its own picture, most of the way to this colour; the same as a ball.
inline constexpr Rgb kTrail{90, 230, 255}, kBallTrail{255, 255, 255};

// ======================= the large hare (style run), 28 x 30, looking right =======================

// The run, step 1 of 4: one foot far behind, the other in front.
inline constexpr const char *kRun1[] = {
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "..XXXXXXXXX....XXXXX........",
    ".X333333333XXXX44443X.......",
    "X3211ppp2224443334443X......",
    ".X1121114433331124WW32X.....",
    "..XXX443pppp221114WWK21X....",
    ".X4422pp2111144443WKK21X....",
    ".X331111XXXX343433WKKeeKX...",
    "..XXXXXX...X333332WWeeeKX...",
    ".........XX4332322eeeeddX...",
    "........X444412121eeSSddX...",
    ".......X444444311111ddXX....",
    "......X444433eed222XXX......",
    "....XXX444332eed1211X.......",
    "...Xeeeed322eeedc11X........",
    "...Xeeeec22332ddcXX.........",
    "...Xeedcc2333333cX..........",
    "..XXcdcc2223233332X.........",
    ".X2vvu1111212233333X........",
    "Xvvvvvu111X11X222333X.......",
    "Xuvuuuu1XX.XX.XXX2333XXX....",
    ".XuuuuXX.........X2wwwwvX...",
    "..XXXX............XwwvvvuX..",
    "..................XvvvuuX...",
    "...................XXXXX....",
};
// The run, step 2 of 4: the feet cross under it.
inline constexpr const char *kRun2[] = {
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    ".................X..........",
    ".XXXXXXXXXXXXXXXX4XXX.......",
    "X33122222222244344433X......",
    "X2111pppp443333221WW32X.....",
    ".XXXX14433pp311124WWK22X....",
    "..X442pppp11111434WKK21X....",
    ".X43211111XX434343WKKeeKX...",
    "..X11XXXXX.X333333WWeeeKX...",
    "...XX....XXX223232eeeeedX...",
    "........X444422222eeSSddX...",
    ".......X44444311111ddddX....",
    ".......X44443ee3X1XXXXX.....",
    ".....XX444443eed2X..........",
    "....Xee444442eddcX..........",
    "...Xeee344432eedcX..........",
    "...Xeed334333eddcX..........",
    "...Xeddceed233dcc1X.........",
    "....XccXeec3333c1X..........",
    ".....XXXdcc13332X...........",
    "......XX2211X3332X..........",
    "....XX21111XX332X...........",
    "...X2vvv11X.X3wwwXX.........",
    "...XvvvuuuX.XwwwwvuX........",
    "...XuvuuuuX.XwvvvvuX........",
    "....XuuuuX...XuuuuX.........",
};
// The run, step 3 of 4: the other foot in front.
inline constexpr const char *kRun3[] = {
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "..XXXXXXXXX....XXXXX........",
    ".X333333333XXXX44443X.......",
    "X3211ppp2224443334443X......",
    ".X1121114433331124WW32X.....",
    "..XXX443pppp221114WWK21X....",
    ".X4422pp2111144443WKK21X....",
    ".X331111XXXX343433WKKeeKX...",
    "..XXXXXX...X333332WWeeeKX...",
    ".........XX4332322eeeeddX...",
    "........X444412121eeSSddX...",
    ".......X444444311111ddXX....",
    "......X4444444442XXXXX......",
    "....XXX4444434444eedX.......",
    "...Xeee3434e22334eecX.......",
    "...Xeee333332edd2dccX.......",
    "...Xeed232222ddccXXX........",
    "..XXcdc332222dcc21X.........",
    ".X3wwv222221cccc222X........",
    "Xwwwwwu222X11X111222X.......",
    "Xvwvvuu2XX.XX.XXX1222XXX....",
    ".XuuuuXX.........X1vvvvuX...",
    "..XXXX............XvvuuuuX..",
    "..................XuuuuuX...",
    "...................XXXXX....",
};
// The run, step 4 of 4: the feet cross again.
inline constexpr const char *kRun4[] = {
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    ".................X..........",
    ".XXXXXXXXXXXXXXXX4XXX.......",
    "X33122222222244344433X......",
    "X2111pppp443333221WW32X.....",
    ".XXXX14433pp311124WWK22X....",
    "..X442pppp11111434WKK21X....",
    ".X43211111XX434343WKKeeKX...",
    "..X11XXXXX.X333333WWeeeKX...",
    "...XX....XXX223232eeeeedX...",
    "........X444422222eeSSddX...",
    ".......X44444311111ddddX....",
    ".......X44444ee3X1XXXXX.....",
    ".....XX4444444ed2X..........",
    "....Xee44433444dcX..........",
    "...Xeee343334444cX..........",
    "...Xeed333332444eX..........",
    "...Xeddc33322d4eedX.........",
    "....XccX13222ccedcX.........",
    ".....XXX32321cc1cX..........",
    "......XX3322X2221X..........",
    "....XX32222XX221X...........",
    "...X3www22X.X2vvvXX.........",
    "...XwwwvvuX.XvvvvuuX........",
    "...XvwvvuuX.XvuuuuuX........",
    "....XuuuuX...XuuuuX.........",
};
// At full speed, its legs are wheels: turn 1 of 3.
inline constexpr const char *kDash1[] = {
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............XXXXXXXXX.......",
    ".XXXXXXXXXXX334334332X......",
    "X333223232344333314332X.....",
    "3312ppp24443232114WW321X....",
    "X11114334ppp211143WWK22X....",
    ".X442p2pp111343433WKKe1X....",
    "X4412111XXXX333333WKKeeKX...",
    ".X11XXXX..XX233323WWeeeKX...",
    "..XX.XXXXX44422222eeeeddX...",
    "....X21244444412111eSSdX....",
    "...Xed4333444ee2111XXXX.....",
    "..Xeedc323222eee1XX.........",
    "...Xdc2222222eedcX..........",
    "...Xeee3343eeeddcX..........",
    "...Xeee3333deddccX..........",
    "...Xdedvw32dddcvwXXX........",
    "...XvvvvwwwvvvvvwwwvX.......",
    "..XwuuXXX1uvvucXXXuvvX......",
    "..XvvX...XXvvXX...XvvX......",
    "..XvuXX..XXvuXX..XXwvX......",
    "..XuuuwXXvvuuuwXXvvuvX......",
    "...XvvvvvuuuvvvvvuuuX.......",
    "....XXXXXXXXXXXXXXXX........",
};
// At full speed, its legs are wheels: turn 2 of 3.
inline constexpr const char *kDash2[] = {
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............XXXXXXXXX.......",
    ".XXXXXXXXXXX334334332X......",
    "X333223232344333314332X.....",
    "3312ppp24443232114WW321X....",
    "X11114334ppp211143WWK22X....",
    ".X442p2pp111343433WKKe1X....",
    "X4412111XXXX333333WKKeeKX...",
    ".X11XXXX..XX233323WWeeeKX...",
    "..XX.XXXXX44422222eeeeddX...",
    "....X21244444412111eSSdX....",
    "...Xed4333444ee2111XXXX.....",
    "..Xeedc323222eee1XX.........",
    "...Xdc2222222eedcX..........",
    "...Xeee3343eeeddcX..........",
    "...Xeee3333deddccX..........",
    "...Xdedww32dddcwwXXX........",
    "...XvwwvvvvvvwwvvvvvX.......",
    "..XvuvXXX1uwwvcXXXuwwX......",
    "..XuuX...XXwwXX...XwwX......",
    "..XvvXX..XXvvXX..XXvuX......",
    "..XvvuvXXwwvvuvXXwwuuX......",
    "...XuuuuvvvuuuuuvvvuX.......",
    "....XXXXXXXXXXXXXXXX........",
};
// At full speed, its legs are wheels: turn 3 of 3.
inline constexpr const char *kDash3[] = {
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............XXXXXXXXX.......",
    ".XXXXXXXXXXX334334332X......",
    "X333223232344333314332X.....",
    "3312ppp24443232114WW321X....",
    "X11114334ppp211143WWK22X....",
    ".X442p2pp111343433WKKe1X....",
    "X4412111XXXX333333WKKeeKX...",
    ".X11XXXX..XX233323WWeeeKX...",
    "..XX.XXXXX44422222eeeeddX...",
    "....X21244444412111eSSdX....",
    "...Xed4333444ee2111XXXX.....",
    "..Xeedc323222eee1XX.........",
    "...Xdc2222222eedcX..........",
    "...Xeee3343eeeddcX..........",
    "...Xeee3333deddccX..........",
    "...Xdedvv32dddcvvXXX........",
    "...XwwvuvwwwwwvuvwwwX.......",
    "..XwvvXXX1vwvvcXXXvwvX......",
    "..XvvX...XXvvXX...XvvX......",
    "..XuuXX..XXuuXX..XXwvX......",
    "..XvvvwXXwwvvvwXXwwvvX......",
    "...XvvvuuuvvvvvuuuvvX.......",
    "....XXXXXXXXXXXXXXXX........",
};
// At rest, before the start.
inline constexpr const char *kIdle1[] = {
    ".........XXXX442X...........",
    "........X331X331X...........",
    "........X221X321X...........",
    ".........X2p2XppX...........",
    ".........X2p112p1X..........",
    "..........X1p12p1X..........",
    "..........X2p12p1XXX........",
    "...........X2p211143X.......",
    "...........X112114443X......",
    "............X44114WW32X.....",
    "...........X444214WWK21X....",
    "...........X444443WKK21X....",
    "...........X343433WKKeeKX...",
    "...........X333332WWeeeKX...",
    ".........XX4332322eeeeddX...",
    "........X444412121eeSSddX...",
    ".......X444444311111ddXX....",
    "......X444443eed2XXXXX......",
    "....XXX444442eed1X..........",
    "...Xeee344422eedcX..........",
    "...Xeee3ee222eddcX..........",
    "...Xeeddedc33ddccX..........",
    "...Xcdcccc3333ccX...........",
    "....XXXXX12332ccX...........",
    ".......X2212332X............",
    ".......X221X32X.............",
    ".......X221X33XXX...........",
    ".......XvvvuwwwvvX..........",
    "......XvvvuwwwvvuX..........",
    ".......XuuuuvvvuuX..........",
};
// At rest, an ear moves.
inline constexpr const char *kIdle2[] = {
    "............XXX.............",
    "........XX.X432X............",
    ".......X33XX221X............",
    ".......X322XX1pX............",
    ".......X1112X3p2X...........",
    "........X1p121p1X...........",
    ".........X1p12pp1X..........",
    ".........X21p12113XXX.......",
    "..........X1111114343X......",
    "...........X242111WW32X.....",
    "...........X444114WWK21X....",
    "...........X444443WKK22X....",
    "...........X343433WKKeeKX...",
    "...........X333333WWeeeKX...",
    ".........XXX232322eeeeedX...",
    "........X444422221eeSSddX...",
    ".......X44444411111ddddX....",
    ".......X44444ee2X1XXXXX.....",
    ".....XX444442eee1X..........",
    "....Xee344432eeddX..........",
    "...Xeee3ee32eeddcX..........",
    "...Xeeeeedc33ddccX..........",
    "...Xddceddc332cccX..........",
    "....XccXcc2332ccX...........",
    ".....XXX2213332X............",
    ".......X2212322X............",
    ".......X221X33XXX...........",
    ".......XvvvuwwwvvX..........",
    "......XvvvuwwwvvuX..........",
    ".......XuuuuvvvuuX..........",
};
// In the air, thrown by a spring.
inline constexpr const char *kLeap[] = {
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "............................",
    "...............XXXXX........",
    ".............XX44443X.......",
    "............X34434443X......",
    "..........XX344324WW32X.....",
    ".........X33442214WWK21X....",
    "........X3344p2143WKK21X....",
    "......XX3p44p1143edKKeeKX...",
    ".....X21143p2133eedceeeKX...",
    ".....X1144p233443dceeeddX...",
    "......X43214444232eeSSddX...",
    "......X4214444321111ddXX....",
    "......X11443322d2XXXXX......",
    "....XXX4444322ed1X..........",
    "...Xeee3434eeeedcX..........",
    "...Xeee333332eddcX..........",
    "...Xeed2323332dccX..........",
    "...Xcdcc2223332cX...........",
    "....XXX221223332X...........",
    "......X211112333X...........",
    ".....X2111XXX333X...........",
    "....XvvvvuX..X332XX.........",
    "....XvvuvuuX.XwwwwvX........",
    "....XuuuuuuX.XwwvvuuX.......",
    ".....XXuuXX..XvvvuuX........",
};
// After the gate.
inline constexpr const char *kWin[] = {
    ".........X...X442X..........",
    "........X3X..X321X..........",
    ".......X331X.X221X..........",
    "........X121XX3p2X..........",
    "........X2pp1X2p1X..........",
    ".........X1p223p1X..........",
    "..........X1p22p11XX........",
    "..........X2p1321143X.......",
    "...........X112111443X......",
    "...........X2441143332X.....",
    "...........X44421433321X....",
    "...........X444443KKK21X....",
    "...........X343433333eeKX...",
    "...........X333332333eeKX...",
    ".........XX4332322eeeeddX...",
    "........X444412121eeSSddX...",
    ".......X444444311111ddXX....",
    "......X444444444444XedX.....",
    "....XXX444433444444eeecX....",
    "...Xeee3434e2222333dedcX....",
    "...Xeee333332eddcXXXccX.....",
    "...Xeed2323332dccX..XX......",
    "...Xcdcc2223332cX...........",
    "....XXXX2122333cX...........",
    ".......X22112332X...........",
    "......X2211XX332X...........",
    "......X211XXX333XXX.........",
    "......XvvvvuX2wwwvvX........",
    ".....XvvuvuuXwwwvvuX........",
    "......XuuuuuXXvvvuuX........",
};
// Rolled into a ball: turn 1 of 4.
inline constexpr const char *kBall1[] = {
    ".......XXXXX.......",
    ".....XX44443XX.....",
    "...XX444444433XX...",
    "..X4444444434332X..",
    "..X4444444443333X..",
    ".X444444444333322X.",
    ".X444444443433222X.",
    "X34444444343323221X",
    "X44444443433332211X",
    "X34343434333322121X",
    "X334de333333222211X",
    "X233de333232222111X",
    ".X23dee32322221wvX.",
    ".X223dee222121wvvX.",
    "..X22ddeew12wwwvX..",
    "..X1212ddvwwwvv1X..",
    "...XX1111vvvv1XX...",
    ".....XX11111XX.....",
    ".......XXXXX.......",
};
// Rolled into a ball: turn 2 of 4.
inline constexpr const char *kBall2[] = {
    ".......XXXXX.......",
    ".....XX44443XX.....",
    "...XX444444433XX...",
    "..X4444444434332X..",
    "..X444ddd4443333X..",
    ".X44ddeee44433322X.",
    ".X44dee4443443222X.",
    "X34dee444343423221X",
    "X44de4443433432211X",
    "X3vvw3434333422121X",
    "X3vw34333333222211X",
    "X2vw33333232222111X",
    ".Xvww323232222111X.",
    ".X2vw232222121111X.",
    "..Xvww2222121111X..",
    "..X1vvw121111111X..",
    "...XXvv1111111XX...",
    ".....XX11111XX.....",
    ".......XXXXX.......",
};
// Rolled into a ball: turn 3 of 4.
inline constexpr const char *kBall3[] = {
    ".......XXXXX.......",
    ".....XX44443XX.....",
    "...XX4vvvv4433XX...",
    "..X4vvwwwvdd4332X..",
    "..Xvwww44weedd33X..",
    ".Xvvw444444eed322X.",
    ".Xvw44444434eed22X.",
    "X344444443433ed221X",
    "X444444434333ed211X",
    "X34343434333324121X",
    "X33434333333244211X",
    "X23333333232442111X",
    ".X233323244442111X.",
    ".X223232222121111X.",
    "..X2222222121111X..",
    "..X1212121111111X..",
    "...XX111111111XX...",
    ".....XX11111XX.....",
    ".......XXXXX.......",
};
// Rolled into a ball: turn 4 of 4.
inline constexpr const char *kBall4[] = {
    ".......XXXXX.......",
    ".....XX44443XX.....",
    "...XX4444444vvXX...",
    "..X444444443wvv2X..",
    "..X4444444443wwvX..",
    ".X444444444333wv2X.",
    ".X444444443433wwvX.",
    "X34444444343323wv1X",
    "X44444443433332wv1X",
    "X3434343433332wvv1X",
    "X3343443333322ed11X",
    "X233334332322eed11X",
    ".X2333442322eed11X.",
    ".X22323442eeedd11X.",
    "..X2222244ddd111X..",
    "..X1212121111111X..",
    "...XX111111111XX...",
    ".....XX11111XX.....",
    ".......XXXXX.......",
};

// ======================= the small hare (style course), 16 x 17, looking right =======================

// The run, step 1 of 4: one foot far behind, the other in front.
inline constexpr const char *kSmallRun1[] = {
    "................",
    "................",
    "................",
    ".XXX.....XX.....",
    "X323XXXXX44XX...",
    "X221124322433X..",
    ".X442312113WK1X.",
    ".X21XXX3433KKeX.",
    "..XX.XX223eeeKX.",
    "....X444111dddX.",
    "...X3433e221XX..",
    "..Xee32eed1X....",
    ".Xeed2333cX.....",
    ".X2c2222333X....",
    "Xvvu11X1X233XX..",
    "XuuuXX.X.X2wwvX.",
    ".XXX......XwvvuX",
};
// The run, step 2 of 4: the feet cross under it.
inline constexpr const char *kSmallRun2[] = {
    "................",
    "................",
    "................",
    ".XXXXXXXXXXX....",
    "X32323323444X...",
    ".X114333214WKX..",
    ".X322211443321X.",
    ".X1XXXX3333KKKX.",
    "..X..X44222eedX.",
    "....X4433111XX..",
    "..XX3443edXX....",
    ".Xee3342ecX.....",
    ".Xdece33dc1X....",
    "..XXXdc33XX.....",
    "...X221X32X.....",
    "..Xvv1XX3wX.....",
    ".XuvuuXXwwuX....",
};
// The run, step 3 of 4: the other foot in front.
inline constexpr const char *kSmallRun3[] = {
    "................",
    "................",
    "................",
    ".XXX.....XX.....",
    "X323XXXXX44XX...",
    "X221124322433X..",
    ".X442312113WK1X.",
    ".X21XXX3433KKeX.",
    "..XX.XX223eeeKX.",
    "....X444111dddX.",
    "...X344444XXXX..",
    "..Xe434233ecX...",
    ".Xee2322dcXX....",
    ".X32322ccc2X....",
    "Xwwv22X1X122XX..",
    "XuvuXX.X.X1vvuX.",
    ".XXX......XvuuuX",
};
// The run, step 4 of 4: the feet cross again.
inline constexpr const char *kSmallRun4[] = {
    "................",
    "................",
    "................",
    ".XXXXXXXXXXX....",
    "X32323323444X...",
    ".X114333214WKX..",
    ".X322211443321X.",
    ".X1XXXX3333KKKX.",
    "..X..X44222eedX.",
    "....X4433111XX..",
    "..XX34342dXX....",
    ".Xee333342X.....",
    ".Xdec3323edX....",
    "..XXX33ccdcX....",
    "...X332X21X.....",
    "..Xww2XX2vX.....",
    ".XvwvuXXvvuX....",
};
// At full speed, its legs are wheels: turn 1 of 3.
inline constexpr const char *kSmallDash1[] = {
    "................",
    "................",
    "................",
    "................",
    "...XXXXXXXXXX...",
    "XXX3333442433X..",
    "22214432113WKX..",
    "X4423113433KK1X.",
    "X21XXXX3332eeKX.",
    ".XX2X444222eedX.",
    ".Xee3434e2XXXX..",
    ".Xdc2222edX.....",
    ".Xee333eddXX....",
    "..XvwwwvvwwvX...",
    ".XvuXXuvuXvvuX..",
    ".XvXXXvuXXXwuX..",
    ".XuuvvuuvvuuX...",
};
// At full speed, its legs are wheels: turn 2 of 3.
inline constexpr const char *kSmallDash2[] = {
    "................",
    "................",
    "................",
    "................",
    "...XXXXXXXXXX...",
    "XXX3333442433X..",
    "22214432113WKX..",
    "X4423113433KK1X.",
    "X21XXXX3332eeKX.",
    ".XX2X444222eedX.",
    ".Xee3434e2XXXX..",
    ".Xdc2222edX.....",
    ".Xee333eddXX....",
    "..XwwvvvwwvuX...",
    ".XuvXXvwvXuwvX..",
    ".XuXXXvvXXXvvX..",
    ".XvuuvvvuvvvX...",
};
// At full speed, its legs are wheels: turn 3 of 3.
inline constexpr const char *kSmallDash3[] = {
    "................",
    "................",
    "................",
    "................",
    "...XXXXXXXXXX...",
    "XXX3333442433X..",
    "22214432113WKX..",
    "X4423113433KK1X.",
    "X21XXXX3332eeKX.",
    ".XX2X444222eedX.",
    ".Xee3434e2XXXX..",
    ".Xdc2222edX.....",
    ".Xee333eddXX....",
    "..XvvwwwvvwvX...",
    ".XvvXXvvvXvvuX..",
    ".XuXXXuuXXXwuX..",
    ".XvvuuvvvuuvX...",
};
// At rest, before the start.
inline constexpr const char *kSmallIdle1[] = {
    "......XX4X......",
    ".....X2X11X.....",
    ".....X2122X.....",
    ".....X2111X.....",
    "......X2214XX...",
    "......X241433X..",
    "......X4413WK1X.",
    "......X3433KKeX.",
    ".....XX223eeeKX.",
    "....X444111dddX.",
    "...X3443e2XXXX..",
    "..Xe4442edX.....",
    ".Xeeee23dcX.....",
    "..XcXc33ccX.....",
    "...XX2132X......",
    "....X2132X......",
    "...XvvuwwvX.....",
};
// At rest, an ear moves.
inline constexpr const char *kSmallIdle2[] = {
    ".....X.XX.......",
    "....X3X32X......",
    "....X22X1X......",
    ".....X1111X.....",
    ".....X1121XXX...",
    "......X131433X..",
    "......X4413WKX..",
    "......X3433KKeX.",
    ".....XX333eeeKX.",
    "....X444211dddX.",
    "...XX443e2XXXX..",
    "..Xe4442edX.....",
    ".Xee3e23dcX.....",
    "..Xccc33dcX.....",
    "...XX2132X......",
    "....X2132X......",
    "...XvvuwwvX.....",
};
// In the air, thrown by a spring.
inline constexpr const char *kSmallLeap[] = {
    "................",
    "................",
    "................",
    ".........XX.....",
    ".......XX44XX...",
    "......X343433X..",
    ".....X34213WK1X.",
    "....X24313eKKeX.",
    "...X142124dceKX.",
    "...X4244421dddX.",
    "...X344322XXXX..",
    "..Xe434eedX.....",
    ".Xee2333dcX.....",
    "..XcX2233cX.....",
    "...X11X232X.....",
    "..XvvuXX32XX....",
    "..XvuuXXwwvuX...",
};
// After the gate.
inline constexpr const char *kSmallWin[] = {
    ".....XX.X3X.....",
    "....X32X42X.....",
    "....X21X31X.....",
    ".....X2121X.....",
    "......X1324XX...",
    "......X141433X..",
    "......X4413WK1X.",
    "......X3433KKeX.",
    ".....XX223eeeKX.",
    "....X444111dddX.",
    "...X34444444eX..",
    "..Xe4342223ddX..",
    ".Xee2333dcXXX...",
    "..XcX2333cX.....",
    "...XX2133X......",
    "...X21XX32X.....",
    "...XvvuXwwvX....",
};
// Rolled into a ball: turn 1 of 4.
inline constexpr const char *kSmallBall1[] = {
    "...XXXXX...",
    "..X44443X..",
    ".X4444332X.",
    "X344444331X",
    "X444443322X",
    "X3d4433221X",
    "X3dd332211X",
    "X23d3221vvX",
    ".X1ddvvvvX.",
    "..X11vv1X..",
    "...XXXXX...",
};
// Rolled into a ball: turn 2 of 4.
inline constexpr const char *kSmallBall2[] = {
    "...XXXXX...",
    "..X44443X..",
    ".X44dd332X.",
    "X3ddd44331X",
    "X4d4444422X",
    "Xvv3434421X",
    "Xvv3332211X",
    "X2v2322111X",
    ".Xvv12111X.",
    "..Xv1111X..",
    "...XXXXX...",
};
// Rolled into a ball: turn 3 of 4.
inline constexpr const char *kSmallBall3[] = {
    "...XXXXX...",
    "..X4vv43X..",
    ".Xvvvvdd2X.",
    "Xvv4444d31X",
    "X444443dd2X",
    "X3434334d1X",
    "X333344411X",
    "X232344111X",
    ".X1212111X.",
    "..X11111X..",
    "...XXXXX...",
};
// Rolled into a ball: turn 4 of 4.
inline constexpr const char *kSmallBall4[] = {
    "...XXXXX...",
    "..X4444vX..",
    ".X44443vvX.",
    "X3444443v1X",
    "X4444433vvX",
    "X3444332vvX",
    "X3344322d1X",
    "X23244ddd1X",
    ".X121dd11X.",
    "..X11111X..",
    "...XXXXX...",
};

// ======================= the hare seen from behind (style pipe), 24 x 32 =======================

// The run in the pipe, step 1 of 4: the left foot down.
inline constexpr const char *kBack1[] = {
    ".......XX......XX.......",
    "......X43X....X44X......",
    ".....X4432X..X4432X.....",
    ".....X4331X..X4331X.....",
    ".....X1211X..X3211X.....",
    ".....X3111X..X3111X.....",
    "......X1111XX3211X......",
    "......X2111XX3311X......",
    "......X2211XX3221X......",
    "......X3214443211X......",
    "......X3444444321X......",
    "......X4444443322X......",
    "......X4444433331X......",
    "......X4444333322X......",
    "......X4343333221X......",
    "......X3333232211X......",
    "......X2232222111X......",
    ".......X21211111XXXXX...",
    ".....XX44411113344eedX..",
    "....X4444444433223eddX..",
    "...Xe3244434332212cdcX..",
    "..Xeed23434332211XXXX...",
    "..XddcX333eeee111X......",
    "...XXXX232eeee111X......",
    "......X312eeed11wvX.....",
    "......X332ddddwwwvX.....",
    "......X322XXXwvvvuX.....",
    ".....XwwwvX..XvuuuX.....",
    ".....XwwvvuX.X2uuX......",
    ".....XwvvuuX..X11X......",
    ".....XuuuuX....XX.......",
    "......XXXX..............",
};
// The run in the pipe, step 2 of 4: both feet under it.
inline constexpr const char *kBack2[] = {
    "........................",
    "......XX........XX......",
    ".....X44X......X44X.....",
    "....X4432X....X4432X....",
    "....X3321X....X3321X....",
    ".....X1111X..X4211X.....",
    ".....X2111X..X3211X.....",
    ".....X2111X..X3111X.....",
    "......X1111XX4211X......",
    "......X2114443211X......",
    "......X2444444321X......",
    "......X4444443322X......",
    "......X4444433331X......",
    "......X4444333322X......",
    "......X4343333221X......",
    "......X3333232211X......",
    "......X2232222111X......",
    "......XX21211111XX......",
    "...XXX444411113344XXX...",
    "..Xee32444444332244edX..",
    "..Xedd244434332213eedX..",
    "..XddcX3434332211XdccX..",
    "...XXXX333eeee111XXXX...",
    "......X232eeee111X......",
    "......X312eeed111X......",
    "......XwwvddddwwwX......",
    ".....XwwwvuXXwwwvvX.....",
    ".....XwvwvuXXvwvvuX.....",
    ".....XvvuuuXXvvvuuX.....",
    "......XuuuX..XuuuX......",
    ".......XXX....XXX.......",
    "........................",
};
// The run in the pipe, step 3 of 4: the right foot down.
inline constexpr const char *kBack3[] = {
    ".......XX......XX.......",
    "......X43X....X44X......",
    ".....X4432X..X4432X.....",
    ".....X4331X..X4331X.....",
    ".....X1211X..X3211X.....",
    ".....X3111X..X3111X.....",
    "......X1111XX3211X......",
    "......X2111XX3311X......",
    "......X2211XX3221X......",
    "......X3214443211X......",
    "......X3444444321X......",
    "......X4444443322X......",
    "......X4444433331X......",
    "......X4444333322X......",
    "......X4343333221X......",
    "......X3333232211X......",
    "......X2232222111X......",
    "...XXXXX21211111X.......",
    "..Xeed23441111334XX.....",
    "..Xeec2444444332244X....",
    "..Xdcc2444343322144eX...",
    "...XXXX34343322113eedX..",
    "......X333eeee111XddcX..",
    "......X232eeee111XXXX...",
    ".....Xww12eeed112X......",
    ".....Xwwwvdddd333X......",
    ".....XvwvvuXXX332X......",
    ".....XvuuuX..XwwwvX.....",
    "......Xuu1X.XwwwvvX.....",
    "......X11X..XvwvvuX.....",
    ".......XX....XuuuuX.....",
    "..............XXXX......",
};
// The run in the pipe, step 4 of 4: both feet under it, the ears together.
inline constexpr const char *kBack4[] = {
    ".......XXX....XXX.......",
    "......X443X..X443X......",
    "......X433X..X442X......",
    "......X3311XX3322X......",
    "......X3111XX4111X......",
    "......X2111XX3311X......",
    "......X2221XX2221X......",
    "......X1211XX1211X......",
    "......X3111XX3111X......",
    "......X2214443211X......",
    ".......X44444432X.......",
    "......X4444443322X......",
    "......X4444433331X......",
    "......X4444333322X......",
    "......X4343333221X......",
    "......X3333232211X......",
    "......X2232222111X......",
    "......XX21211111XX......",
    "...XXX444411113344XXX...",
    "..Xee32444444332244edX..",
    "..Xedd244434332213eedX..",
    "..XddcX3434332211XdccX..",
    "...XXXX333eeee111XXXX...",
    "......X232eeee111X......",
    "......X312eeed111X......",
    "......XwwvddddwwwX......",
    ".....XwwwvuXXwwwvvX.....",
    ".....XwvwvuXXvwvvuX.....",
    ".....XvvuuuXXvvvuuX.....",
    "......XuuuX..XuuuX......",
    ".......XXX....XXX.......",
    "........................",
};

// ======================= the machines, 20 x 14, looking left =======================

// The one that rolls on the ground: its wheels.
inline constexpr const char *kCrawler1[] = {
    "....................",
    "......XXXXXXXX......",
    "....XXyyyryyttXX....",
    "...XyyyyyryyyttsX...",
    "..XyyyyyyryrttttsX..",
    ".XynnnnyyrytyttssrX.",
    ".XnKKnnnyrtyttrtssX.",
    "XtnnKnnnyrrttstssrrX",
    "XttnnnnytrttstssrrrX",
    "XnnnnnnnnrnnnnnnnnmX",
    "XmlllllllllllllllllX",
    ".XmmmkXXmmlkXmmllXX.",
    ".XlllkXXllkXXlllkX..",
    "..XkkX..XkkX.XkkX...",
};
// The same, its wheels a little further.
inline constexpr const char *kCrawler2[] = {
    "....................",
    "......XXXXXXXX......",
    "....XXyyyryyttXX....",
    "...XyyyyyryyyttsX...",
    "..XyyyyyyryrttttsX..",
    ".XynnnnyyrytyttssrX.",
    ".XnKKnnnyrtyttrtssX.",
    "XtnnKnnnyrrttstssrrX",
    "XttnnnnytrttstssrrrX",
    "XnnnnnnnnrnnnnnnnnmX",
    "XmlllllllllllllllllX",
    ".XXmmllXXmmlkXmmmkX.",
    "..XlllkXXmllXXlllkX.",
    "...XkkX..XkkX.XkkX..",
};
// The one that flies: wings down.
inline constexpr const char *kDrone1[] = {
    "....................",
    "....................",
    ".......XXXXX........",
    ".....XXykyykXX......",
    "...XXyyykyykyyX.....",
    "..XnnnnykyykyykX....",
    "..XKnnnykyykyykmXXX.",
    "..XKKnnykyykyhkllllX",
    "..XnnnnykyhkhhklklX.",
    "..XhnnyhkhhkhgkgXXX.",
    "...XhhhhkhgkggknnnnX",
    "....XghgkggkggnmnmX.",
    ".....XXXXgXXXXmnmnX.",
    ".........X....XXXX..",
};
// The same, wings up.
inline constexpr const char *kDrone2[] = {
    "...............XXnX.",
    "..............XnnnX.",
    ".......XXXXXXXnnnnnX",
    ".....XXykyyknnnnnnnX",
    "...XXyyykyykyymnmXX.",
    "..XnnnnykyykyykXX...",
    "..XKnnnykyykyykmXXX.",
    "..XKKnnykyykyhkllllX",
    "..XnnnnykyhkhhklklX.",
    "..XhnnyhkhhkhgkgXX..",
    "...XhhhhkhgkggkX....",
    "....XghgkggkggX.....",
    ".....XXXXgXXXX......",
    ".........X..........",
};

// ======================= the spring, 16 x 10 =======================

// The spring at rest.
inline constexpr const char *kSpringDown[] = {
    "................",
    "................",
    "................",
    "................",
    ".XXXXXXXXXXXXXX.",
    ".XtttttttttttsX.",
    ".XsssssssssssrX.",
    "..XmXkXmXkXmXX..",
    ".XnnnnnnnnnnnmX.",
    ".XXXXXXXXXXXXXX.",
};
// The spring let go.
inline constexpr const char *kSpringUp[] = {
    ".XXXXXXXXXXXXXX.",
    ".XtttttttttttsX.",
    ".XsssssssssssrX.",
    "..XX.XX.XX.XXX..",
    "...XmX.XmX.Xm...",
    "....XmX.XmX.X...",
    "...XmX.XmX.Xm...",
    "..XmXkXmXkXmXX..",
    ".XnnnnnnnnnnnmX.",
    ".XXXXXXXXXXXXXX.",
};

// ======================= beside the way =======================

// Green meadow: a tall flower.
inline constexpr const char *kFlower[] = {
    "......XXtXX......",
    "...XXXtttssXXX...",
    "..XttttttstttsX..",
    "..XttstssrtttsX..",
    ".XstssrsytttssrX.",
    ".XXssryyyyyssrXX.",
    "XttrryyyyyyyrrssX",
    "XtttsyyyyyyhttsrX",
    "XtssryyyyyhhssrrX",
    "XrsrryyyyhhhtsrrX",
    ".XXrtthyhhhttsXX.",
    ".XtttssrhssstrrX.",
    "..XsssrttsrsrrX..",
    "..XrrrrssrrrrrX..",
    "...XXXrsrrrXXX...",
    "......X6r5X......",
    "......X655XXXXXX.",
    "......X655777776X",
    "......X6577767665",
    "..XXXXX655666555X",
    ".X77776655XXXXXX.",
    "X776766555X......",
    ".X66555655X......",
    "..XXXXX555X......",
    "......X655X......",
    "......X555X......",
    "......X655X......",
    "......X555X......",
};
// Green meadow: a round tree with fruit.
inline constexpr const char *kTree[] = {
    "..............................",
    "...........XXXXXXXX...........",
    ".........XX88888787XX.........",
    "........X888888887777X........",
    ".......X88888888787766X.......",
    "......X8888888888777766X......",
    "......X8888888887877666X......",
    ".....X88ttt8888787767665X.....",
    ".....X78tts8787877676655X.....",
    "...XX787sss78777767665556XX...",
    "..X777777878777767665655665X..",
    ".X7777777777777676ttt5556665X.",
    ".X7777776777777766tts5576655X.",
    "X67777767677777776sss55665555X",
    "X7777767777777776766556656555X",
    "X6767tts77777tts7665556565555X",
    "X6676tts77777tts6656555655555X",
    "X5666sss76767sss6565555555555X",
    ".X56565666666666555555555555X.",
    ".X55555566666565555555555555X.",
    "..X555555555555555555555555X..",
    "...XX55555555555555555555XX...",
    ".....XXX5XXX555555XXX5XXX.....",
    "........X...XihhhX...X........",
    "............XihhgX............",
    "............XihhgX............",
    "............XihhgX............",
    "............XihhgX............",
    "............XihhgX............",
    "............XhhhgX............",
    "............XihhgX............",
    "............XhhhgX............",
    "............XighgX............",
    ".............XggX.............",
};
// Red canyon: a cactus.
inline constexpr const char *kCactus[] = {
    ".......XXXX.......",
    "......XttttX......",
    ".....X8tsts6X.....",
    ".....X877775X.....",
    ".....X878776X.....",
    ".....X877775X.XX..",
    ".....X877756XX77X.",
    ".....X877775X7666X",
    "..XX.X878766X7665X",
    ".X77XX867675X7665X",
    "X7665X876756X7665X",
    "X7666X867675X7665X",
    "X7665X778766X7665X",
    "X7665X86767577665X",
    "X7665X77675666565X",
    "X7665X8676756655X.",
    "X7667777876555XX..",
    "X66766867675XX....",
    ".X5766776755X.....",
    "..XX55867675X.....",
    "....XX778765X.....",
    ".....X866665X.....",
    ".....X766655X.....",
    ".....X866665X.....",
    ".....X768665X.....",
    ".....X766665X.....",
    ".....X766655X.....",
    "......X5555X......",
};
// Red canyon: a rock on its foot.
inline constexpr const char *kRock[] = {
    "......XXXXXXXXXXXXXXXX....",
    ".....XiiiiiiiiiiiiiiiiX...",
    "....XiiiiiiiiiiiiiiiiiX...",
    "....XiiiiiiiiiiiiiiiiiiX..",
    "...XhihihihihihihihihihX..",
    "...XihihihihihihihihihiX..",
    "..XgggggggggggggggggggggX.",
    "..XhihihihihihihihihihihX.",
    "...XhihihihihihihihihihX..",
    "...XhhhhhhhhhhhhhhhhhhX...",
    "....XhhhhhhhhhhhhhhhhhX...",
    ".....XgggggggggggggggX....",
    ".....XhhhhhhhhhhhhhhX.....",
    "......XhhhhhhhhhhhhhX.....",
    "......XhhhhhhhhhhhhhX.....",
    ".....XhghghghghghghghX....",
    ".....XghghghghghghghgX....",
    ".....XgggggggggggggggX....",
    ".....XghghghghghghghgX....",
    "....XggggggggggggggggX....",
    "....XggggggggggggggggX....",
    "....XgggggggggggggggggX...",
    "....XgggggggggggggggggX...",
    "...XggggggggggggggggggX...",
    "...XggggggggggggggggggX...",
    "...XggggggggggggggggggX...",
    "...XggggggggggggggggggX...",
    "..XggggggggggggggggggggX..",
    "..XggggggggggggggggggggX..",
    "...XXXXXXXXXXXXXXXXXXXX...",
};
// Neon harbour: a street lamp.
inline constexpr const char *kLamp[] = {
    ".....XXXXX.....",
    "...XXBBBBBXX...",
    "..XBBBBBBBBAX..",
    "..XBBBBBBBBAX..",
    ".XBBBBBBBBAAAX.",
    ".XBBBBBBBAAAAX.",
    ".XBBBBBBAAAAAX.",
    "..XABABAAAAAX..",
    "..XAAAAAAAAAX..",
    "...XmmmmmmmX...",
    "....XXmlXXX....",
    ".....XmkX......",
    ".....XmlX......",
    ".....XmkX......",
    ".....XmkX......",
    ".....XmkX......",
    ".....XmkX......",
    ".....XmkX......",
    ".....XmkX......",
    ".....XmkX......",
    ".....XmkX......",
    ".....XmkX......",
    ".....XmkX......",
    ".....XmkX......",
    ".....XlkX......",
    ".....XmkX......",
    ".....XlkX......",
    ".....XmkX......",
    "....XXlkXX.....",
    "...XnnnnnmX....",
    "...XnmmmmlX....",
    "...XmlllllX....",
};
// Neon harbour: a sign with arrows of light.
inline constexpr const char *kSign[] = {
    "XllllllllllllllllllllllllllllX",
    "lklklklklklklklklklklklklklklk",
    "lkkkBBkkkkkkBBkkkkkkBBkkkkkkkk",
    "lkkkkBBkkkkkkBBkkkkkkBBkkkkkkk",
    "lkkkkkBBkkkkkkBBkkkkkkBBkkkkkk",
    "lkkkkkkBBkkkkkkBBkkkkkkBBkkkkk",
    "lkkkkkkkBBkkkkkkBBkkkkkkBBkkkk",
    "lkkkkkkkBBkkkkkkBBkkkkkkBBkkkk",
    "lkkkkkkBBkkkkkkBBkkkkkkBBkkkkk",
    "lkkkkkBBkkkkkkBBkkkkkkBBkkkkkk",
    "kkkkkBBkkkkkkBBkkkkkkBBkkkkkkk",
    "lkkkBBkkkkkkBBkkkkkkBBkkkkkkkk",
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "XkkkkkkkkkkkkkkkkkkkkkkkkkkkkX",
    ".XXXXmkXXXXXXXXXXXXXXXmlXXXXX.",
    "....XmkX.............XmkX.....",
    "....XmkX.............XmkX.....",
    "....XmkX.............XmkX.....",
    "....XmkX.............XmkX.....",
    "....XmkX.............XmkX.....",
    "....XmkX.............XlkX.....",
    "....XlkX.............XmkX.....",
    "....XmkX.............XlkX.....",
    "....XkkX.............XlkX.....",
};
// Blue glacier: a pine under the snow.
inline constexpr const char *kPine[] = {
    ".........XnWnX.........",
    ".........XnnnX.........",
    "........XnnnnnX........",
    "........XnnnnnX........",
    ".......XnnnnnnnX.......",
    "......XnnnnnnnnX.......",
    "......X656565656X......",
    "......X565656565X......",
    ".....X56565656565X.....",
    ".....X55555555555X.....",
    "....X5555555555555X....",
    "....X5555555555555X....",
    "...X555555555555555X...",
    "....XX65656565656XX....",
    ".....X56565656565X.....",
    "....X5656565656565X....",
    "....X5555555555555X....",
    "...X555555555555555X...",
    "..X55555555555555555X..",
    "..X55555555555555555X..",
    "...XX6565656565656XX...",
    "....X5656565656565X....",
    "...X565656565656565X...",
    "..X55555555555555555X..",
    ".X5555555555555555555X.",
    ".X5555555555555555555X.",
    "X555555555555555555555X",
    ".XXXXXXXXXihhXXXXXXXXX.",
    ".........XihgX.........",
    ".........XihgX.........",
    ".........XhhgX.........",
    ".........XhggX.........",
};
// Blue glacier: a block of ice.
inline constexpr const char *kCrystal[] = {
    ".........XBX.........",
    "........XBWBX........",
    "........XBWBX........",
    ".......XBBWBBX.......",
    ".......XBBWBBX.......",
    "......XBBBWBBBX..X...",
    "......XBBBWBBBX.XBX..",
    ".....XBBBBWBBBBXBBX..",
    "....XXBBBBWBBBBXBBBX.",
    "...XBXBBBBWBBBBBBBBX.",
    "..XBBBBBBBWBBBBBBBBBX",
    "..XBBBBBBBWBBBBBBBBBX",
    ".XBBBBABABWBABABABABA",
    ".XBBBBBABAWABABABABAB",
    "XBABABABABWBABABABABA",
    "XABABABABAWABABAAAAAA",
    ".XABABAAAAWAAAAAAAAAX",
    ".XAAAAAAAAWAAAAAAAAAX",
    ".XAAAAAAAAWAAAAAAAAAX",
    ".XAAAAAAAAWAAAAAAAAAX",
    "..XAAAAAAAWAAAAAAAAAX",
    "..XAAAAAAAWAAAAAAAAAX",
    "..XAAAAAAAWAAAAAAAAX.",
    "..XAAAAAAAWAAAAAAAAX.",
    "...XAAAAAAWAAAAAAAAX.",
    "....XXXXXXXXXXXXXXX..",
};

// ======================= the hare, put together =======================

// A size of the hare: its drawings, all of the same size but the ball, and the pixel its feet stand on, around which it
// turns.
struct Hare {
  Drawing run[4], dash[3], idle[2], leap, win, ball[4];
  int foot_x, foot_y;
};
inline constexpr Hare kLargeHare = {
    {drawing(kRun1), drawing(kRun2), drawing(kRun3), drawing(kRun4)},
    {drawing(kDash1), drawing(kDash2), drawing(kDash3)},
    {drawing(kIdle1), drawing(kIdle2)},
    drawing(kLeap),
    drawing(kWin),
    {drawing(kBall1), drawing(kBall2), drawing(kBall3), drawing(kBall4)},
    13,
    28,
};
inline constexpr Hare kSmallHare = {
    {drawing(kSmallRun1), drawing(kSmallRun2), drawing(kSmallRun3), drawing(kSmallRun4)},
    {drawing(kSmallDash1), drawing(kSmallDash2), drawing(kSmallDash3)},
    {drawing(kSmallIdle1), drawing(kSmallIdle2)},
    drawing(kSmallLeap),
    drawing(kSmallWin),
    {drawing(kSmallBall1), drawing(kSmallBall2), drawing(kSmallBall3), drawing(kSmallBall4)},
    8,
    16,
};
inline constexpr Drawing kBackRun[4] = {drawing(kBack1), drawing(kBack2), drawing(kBack3), drawing(kBack4)};
inline constexpr float kBackFootX = 11.5f, kBackFootY = 29;

inline constexpr Drawing kCrawler[2] = {drawing(kCrawler1), drawing(kCrawler2)};
inline constexpr Drawing kDrone[2] = {drawing(kDrone1), drawing(kDrone2)};
inline constexpr Drawing kSpring[2] = {drawing(kSpringDown), drawing(kSpringUp)};

// ======================= the zones =======================

// In turn: a green meadow, a red canyon, a harbour at night, a glacier. The code gives each its shapes: the hills
// behind, the pattern in the ground, what is in the sky.
struct Zone {
  const char *name;  // on its title card
  Rgb sky[2];        // top, bottom
  Rgb far[2];        // the hills farthest away: at their feet, at their tops
  Rgb near[2];       // the hills in front of them
  Rgb top[3];        // the edge of the ground, from the outside inwards
  Rgb soil[2];       // the two tones of the ground's pattern, and of the squares of the pipe
  Rgb deep;          // what the ground fades to
  Rgb ink;           // letters, rims of the pipe
  Drawing decor[3];  // what stands beside the way, each as often
};
inline constexpr int kZoneCount = 4;
inline constexpr Zone kZones[kZoneCount] = {
    {
        "GREEN MEADOW",
        {{46, 128, 236}, {168, 226, 255}},
        {{118, 150, 226}, {150, 186, 240}},
        {{60, 160, 120}, {110, 204, 130}},
        {{184, 250, 90}, {84, 206, 62}, {26, 132, 58}},
        {{214, 132, 64}, {170, 90, 48}},
        {92, 44, 40},
        {255, 230, 90},
        {drawing(kFlower), drawing(kTree), drawing(kFlower)},
    },
    {
        "RED CANYON",
        {{250, 120, 70}, {255, 220, 140}},
        {{220, 110, 96}, {240, 150, 110}},
        {{176, 66, 64}, {214, 98, 70}},
        {{255, 224, 140}, {246, 176, 84}, {200, 110, 56}},
        {{196, 82, 52}, {152, 54, 48}},
        {80, 26, 44},
        {255, 240, 170},
        {drawing(kCactus), drawing(kRock), drawing(kCactus)},
    },
    {
        "NEON HARBOUR",
        {{16, 10, 54}, {96, 32, 120}},
        {{40, 26, 92}, {58, 36, 116}},
        {{24, 18, 62}, {34, 26, 84}},
        {{150, 255, 255}, {30, 200, 240}, {20, 90, 170}},
        {{58, 54, 116}, {40, 36, 88}},
        {18, 14, 48},
        {120, 250, 255},
        {drawing(kLamp), drawing(kSign), drawing(kLamp)},
    },
    {
        "BLUE GLACIER",
        {{20, 60, 140}, {150, 220, 240}},
        {{130, 180, 226}, {196, 230, 250}},
        {{66, 122, 190}, {120, 180, 226}},
        {{255, 255, 255}, {214, 240, 255}, {130, 190, 236}},
        {{88, 160, 224}, {62, 124, 200}},
        {26, 58, 128},
        {255, 255, 255},
        {drawing(kPine), drawing(kCrystal), drawing(kPine)},
    },
};

// The lines of light that run in the ground of the harbour.
inline constexpr Rgb kWire{90, 70, 190};

// ======================= checked at each build =======================

DRAWING_CHECK(kRun1, kInks);
DRAWING_CHECK(kRun2, kInks);
DRAWING_CHECK(kRun3, kInks);
DRAWING_CHECK(kRun4, kInks);
DRAWING_CHECK(kDash1, kInks);
DRAWING_CHECK(kDash2, kInks);
DRAWING_CHECK(kDash3, kInks);
DRAWING_CHECK(kIdle1, kInks);
DRAWING_CHECK(kIdle2, kInks);
DRAWING_CHECK(kLeap, kInks);
DRAWING_CHECK(kWin, kInks);
DRAWING_CHECK(kBall1, kInks);
DRAWING_CHECK(kBall2, kInks);
DRAWING_CHECK(kBall3, kInks);
DRAWING_CHECK(kBall4, kInks);
DRAWING_CHECK(kSmallRun1, kInks);
DRAWING_CHECK(kSmallRun2, kInks);
DRAWING_CHECK(kSmallRun3, kInks);
DRAWING_CHECK(kSmallRun4, kInks);
DRAWING_CHECK(kSmallDash1, kInks);
DRAWING_CHECK(kSmallDash2, kInks);
DRAWING_CHECK(kSmallDash3, kInks);
DRAWING_CHECK(kSmallIdle1, kInks);
DRAWING_CHECK(kSmallIdle2, kInks);
DRAWING_CHECK(kSmallLeap, kInks);
DRAWING_CHECK(kSmallWin, kInks);
DRAWING_CHECK(kSmallBall1, kInks);
DRAWING_CHECK(kSmallBall2, kInks);
DRAWING_CHECK(kSmallBall3, kInks);
DRAWING_CHECK(kSmallBall4, kInks);
DRAWING_CHECK(kBack1, kInks);
DRAWING_CHECK(kBack2, kInks);
DRAWING_CHECK(kBack3, kInks);
DRAWING_CHECK(kBack4, kInks);
DRAWING_CHECK(kCrawler1, kInks);
DRAWING_CHECK(kCrawler2, kInks);
DRAWING_CHECK(kDrone1, kInks);
DRAWING_CHECK(kDrone2, kInks);
DRAWING_CHECK(kSpringDown, kInks);
DRAWING_CHECK(kSpringUp, kInks);
DRAWING_CHECK(kFlower, kInks);
DRAWING_CHECK(kTree, kInks);
DRAWING_CHECK(kCactus, kInks);
DRAWING_CHECK(kRock, kInks);
DRAWING_CHECK(kLamp, kInks);
DRAWING_CHECK(kSign, kInks);
DRAWING_CHECK(kPine, kInks);
DRAWING_CHECK(kCrystal, kInks);

constexpr bool same_size(const Drawing &a, const Drawing &b) { return a.w == b.w && a.h == b.h; }
constexpr bool fits(const Hare &hare) {
  for (const Drawing &one : hare.run)
    if (!same_size(one, hare.run[0]))
      return false;
  for (const Drawing &one : hare.dash)
    if (!same_size(one, hare.run[0]))
      return false;
  for (const Drawing &one : hare.idle)
    if (!same_size(one, hare.run[0]))
      return false;
  for (const Drawing &one : hare.ball)
    if (!same_size(one, hare.ball[0]))
      return false;
  return same_size(hare.leap, hare.run[0]) && same_size(hare.win, hare.run[0]) && hare.foot_x < hare.run[0].w &&
         hare.foot_y < hare.run[0].h;
}
static_assert(fits(kLargeHare), "the large hare: its drawings do not all have the same size, or its foot is outside");
static_assert(fits(kSmallHare), "the small hare: its drawings do not all have the same size, or its foot is outside");

}  // namespace speedster
}  // namespace megazillo
