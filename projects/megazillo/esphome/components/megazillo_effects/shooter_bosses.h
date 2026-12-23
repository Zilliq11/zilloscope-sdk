#pragma once
// The four bosses of the shooter effect (shooter.cpp), one per world. No code of the game here: rows of letters, one
// letter per pixel, '.' transparent, in the colours of kInks (shooter_art.h). To change a drawing, change its letters
// (every row of a drawing has the same length); if its eye or its muzzles move, change their places under it. The build
// stops, and names the boss, when something does not fit.
#include "shooter_art.h"

namespace megazillo {
namespace shooter {

// A place in a drawing: its column and its row, from 0.
struct Place {
  int16_t x, y;
};

struct Boss {
  Drawing body;
  Place eye;       // the middle of its eye, drawn over the body (kEyes)
  Place gun, gun2;  // its muzzles
  int16_t beyond;  // how many of its last columns stay beyond the right edge
  int16_t top;     // its first row on the display, and how far it goes above and below
  int16_t way;
};

// ---- the belt: a fortress ship ----
// Its eye opens in the round hole of its middle; two beams leave from the ends of its two long guns, on the left.
inline constexpr const char *kFort[] = {
    "........................................................xxxxxx8xx...........",
    "..................................................xxxxxx888888888xx.........",
    "............................................xxxxxx88888888888888888xx.......",
    "..........................................xx8888888888888888888888888xx.....",
    "........................................xx88888888888888888888888888888x....",
    ".....................................xxx888888888888888888888888884343xx....",
    "...................................xx87878787878787878787878743434343434x...",
    "..............................xxxxx78787878787878787878733333333333333333xx.",
    "............................xx333878787878787878787333333333333333333333333x",
    "...........................x3337777777777777777333333333x333333333333333333x",
    ".........................xx3377777777777x773555555555555x555555555555554333x",
    ".......................xx377777777777773x333544444444444x444444444444442333x",
    ".....................xx37777777777733333x333544422222222x222222222224442333x",
    "....................x2323232325555555555x232534321212121x121212121214342323x",
    "xxx...............xx23232523235444444444x3235434xxxxxxxxxxxxxxxxxxxx3432232x",
    "221xxxxxxxxxxxxxxx3255555554544444444444x232533333333333x333333333333332323x",
    "21x5555555555555555555555555454434444444x323321212121212x212121212121212232x",
    "21x5555555555555555555555555544443222222x232323232323232x232323232323232323x",
    "21x4343434343434555552222212454434322222x222222222222222x222222222222222221x",
    "21x121212121212555522222222121444332xxxxxxxxxxxxxxxxxxxxx221111111111111111x",
    "xxxxxxxxx22222555522222222221214343322222222222222222222x22111111111111111xx",
    "xxx...x222222255522222222221211x433222222222229222922292x22111111111111111xx",
    "....xx22222225552222222222221111x33322222222222222222222x22111111111111111xx",
    "...x222222222555222222222221211x133221222222222222222222x22111111111111111xx",
    "...x1212121215522222222222121111xx2322121212121212121212x21111111111111111xx",
    "...x212121212451222222222121111xxx3221212121212121212121x12111111111111111xx",
    "....xxxxxxxx354222222212121111x1xx22111xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx",
    "...x2121212124512121212121111x1xxx2221212121212121212121x12111111111111111xx",
    "...x121212121441121212111111x1xxxx2211121212121212121212x21111111111111111xx",
    "...x22222222234411111111111x1xxxx22111222222222222222222x22111111111111111xx",
    "....xx222222233411111111x1xxxxxxx21111222222222222222222x22111111111111111xx",
    "xxx...x2222222334x1x1x1x1xxxxxxx211112222222229222922292x22111111111111111xx",
    "xxxxxxxxx222222333x1x1xxxxxxxxx2111112222222222222222222x22111111111111111xx",
    "21x1212121212122323xxxxxxxxxxx211111xxxxxxxxxxxxxxxxxxxxx221111111111111111x",
    "21x434343434343422232xxxxxxx111111122222x222222222222222x222222222222222221x",
    "21x5555555555555512222222121111111222222x232323232323232x232323232323232323x",
    "21x5555555555555551212121111111114444444x323321212121212x212121212121212232x",
    "221xxxxxxxxxxxxxxx3211111111111444444444x232533333333333x333333333333332323x",
    "xxx...............xx23232123235444444444x3235434xxxxxxxxxxxxxxxxxxxx3432232x",
    "....................x2323232325555555555x232534321212121x121212121214342323x",
    ".....................xx37777777777733333x333544422222222x222222222224442333x",
    ".......................xx377777777777773x333544444444444x444444444444442333x",
    ".........................xx3377777777777x773555555555555x555555555555554333x",
    "...........................x3337777777777777777333333333x333333333333333333x",
    "............................xx333878787878787878787333333333333333333333333x",
    "..............................xxxxx78787878787878787878733333333333333333xx.",
    "...................................xx87878787878787878787878743434343434x...",
    ".....................................xxx888888888888888888888888884343xx....",
    "........................................xx88888888888888888888888888888x....",
    "..........................................xx8888888888888888888888888xx.....",
    "............................................xxxxxx88888888888888888xx.......",
    "..................................................xxxxxx888888888xx.........",
    "........................................................xxxxxx8xx...........",
};
inline constexpr Boss kFortBoss = {drawing(kFort), {24, 26}, {0, 18}, {0, 34}, 2, 5, 7};

// ---- the hive: the queen ----
// Her eye is in the hole of her skull; her balls and her missiles come out of her mouth, between the teeth.
inline constexpr const char *kQueen[] = {
    "...................................................xxxdx.........xxxxxdx",
    "...............................................xxxxdddx.....xxxxxddddddx",
    ".........................................xxxxxxddddddxxxxxxxdddddddddddx",
    "..................................x...xxxeeedcdcdcdcdddcdcdcdcdcdcdcdcdx",
    "..........................xxxxxxxxdxxxeecdcdcdcdcdcdcdcdcdcdcdcdcdcdcdcx",
    ".......................xxxeeeeeeeeeeeccccccccccccccccccccccccccccccccccx",
    "....................xxxeeeeeeeeeeccccccccccccccccccccccccccccccccccccccc",
    "...................xeeeeeeeeeecbcbcbcbcbcbcbcbcbcbcccccccccccccccccccccc",
    ".................xxeeeeeeeeeeeeeeeeeeeeededdbcbcbcbcbcbcbcbcbcbcbcbcbcbc",
    "................xeeeeeeeeeeeeeeeeeeeeeededdbbacbcbcbcbcbcbcbcbcbcbcbcbcb",
    "...............xeeeeeeeeeeeeeeeeeeeeeededeabaaadbcbcbcbcbcbcbcbcbcbcbcbc",
    "..............xeeeeeeeeeeeeeeeeeeeeeedededdaaadcccbbbbbbbbbbbbbbbbbbbbbb",
    ".............xeeeeeeeeeeaaaaaeeeeeeedededdddddcdcbbbbbadddddcdccccbcbbxx",
    ".............xeeeeeeeeaaaaaaaaaeeeededebbadddcdcabbaabbddddcdccccbcbbbax",
    "............xeeeeeeeeaaaaaaaaaxxdededeabaaadcdcccaaabbaaddcdccccccbbbbax",
    "............xdeeeeeeeaaaaaaaaxaxededdddaaadcdccccbcbbbbadcdccccccbcbbaba",
    "............xedeeeeeaaaaaaaaaaxxxeddddddcdcdccccbcbbbbaabbacccccbcbbbbaa",
    "...........xddedededaaaaaaaxaxxxxddddddcdcdccccbcbbbbaaabaaacccbcbbbbaba",
    "............xddddedexaaaaaxaxxxxxdddcdcdccccccbcbbbbabaaaaa98888bbbbabaa",
    "............xddddddddxaxaxaxxxxxdddcdcdccccccbcbbbbabaaa9898988887bbbaaa",
    "............xdcddddddxxaxxxxxxxxcdcdccccccbcbcbbbbabaaaa99898988887baaaa",
    ".............xdcdcddddxxxxxxxxxcdccccccccbcbbbbbbaaaaaa999989bba8887baaa",
    ".............xcccdcdcdcdxxxxxdccccccccbcbcbbbbabaaaaaaa99989abaaa8787aaa",
    "........xxxxxxxccccccccccccccccccccbcbcbbbbbbabaaaaaaa9999989aaa888777aa",
    ".......x7878787878787878787878787878787878787aaaaaaaa999998989888878776a",
    "........x7878787878787878787878787878787878787aaaaaa9999989898888787777a",
    ".........x7777777777777777777777777777777777777aaa9999998989888888787766",
    "..........xeed77777777777777777eed7eed7777777777a99999989898888887877776",
    "...........xd76eed6eed6eed6eed67d767d7676767676799a999898989888878777766",
    "...........xc676d676d676d676d676c676c6767676767679a998a89898888887877776",
    "............xxxxcxxxcxxxcxxxcbbcbcac666666666666668989a989a8888878777766",
    "................x...x...x...xxbbbbcb6x6x6x6x6x6x6x689a9898a888a787777676",
    "..............................xbbxxxxxxxxxxxxxxxxxx98a888a8888a877a76766",
    "............................xxxxxxxxxxxexxxxxxxxxxx89a888a888a8777a776a6",
    ".........................xxxxxxexxxexxxdxxxxxxxxxxx8c8888a887a777a7767a6",
    "...................x..xxxxxexxxdxxxdxxddcxxxxxxxxxxcd888a887a7877a767a66",
    "..................xexxxexxxdxxddcxddcxxxxxxxxxxxxxxdc888a878a777a7676a66",
    "..................xdxxxdxxddcxxxxccccccccccccccccccccc8a8787a777a676a666",
    ".................xddcxddcccccccccccccccccccccccccccccc7a787a777a6766a666",
    "..............xxxxcccccccccccccccccccccccccccccccccccc8a877a777a766a6666",
    ".............xcccccccccccccccccccccccccccccccccccccccca777a7776a666a6666",
    "..............xbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcba777a776a666a66666",
    "...............xbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbcbca777a767a666a66666",
    "................xbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb77a767a666a66666x",
    ".................xbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb76a666a666a66666x",
    "..................xbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb6a666a666a66666x.",
    "...................xbbbbbbbbbbbbbbbbbbbbbbbbbbxxa667a766a666a666a6666x..",
    "....................xxxxxxxxxxxxxxxxxxxxxxxxxx..x6666666666666666666x...",
    ".................................................x66666666666666666x....",
    "..................................................x666666666666666x.....",
    "...................................................xx66666666666xx......",
    ".....................................................xxxxx6xxxxx........",
    "..........................................................x.............",
    "........................................................................",
};
inline constexpr Boss kQueenBoss = {drawing(kQueen), {26, 17}, {14, 33}, {14, 33}, 2, 5, 6};
// The red of her neck and of her gums, her own.
inline constexpr Ink kQueenInks[] = {
    {'6', {70, 14, 60}},
    {'7', {130, 30, 84}},
    {'8', {190, 60, 110}},
    {'9', {240, 130, 150}},
};

// ---- the clouds: an airship ----
// Its eye is on the gondola; the gun on the left of the gondola aims, the missiles leave from the nose of the balloon.
inline constexpr const char *kAirship[] = {
    ".................................................................................xxx8x",
    "...............................xxxxxxxxxxxxxxxxxxx............................xxx8888x",
    "........................xxxxxxxeee9999999989898dddxxxxxxx..................xxx8888888x",
    "...................xxxxxeeeeeeeeee9999999999989dededdddddxxxxx..........xxx7878787878x",
    "................xxx999eeeeeeeeeeee9999999999999edededdddddc878xxx....xxx7878787878787x",
    ".............xxx999999eeeeeeeeeeee9999999999999dedededddddd888878xxxx7878787878787878x",
    "...........xx999999999eeeeeeeeeeee9999999999999ededededdddd88888787778787878787878787x",
    ".........xxee999999999eeeeeeeeeeee9999999999999dedededddddd888878787cb7777777777777777",
    ".......xxeeee999999999eeeeeeeeeeee9999999999998edededdddddd888887878ccbb77777777777777",
    "......xeeeeee999999999eeeeeeeeeeee9999999999989dededddddddd888878787cbcbbb777777777777",
    ".....xeeeeeee999999999eeeeeeeeeeee9999999999898ededdddddddd888887878ccbcbbb77777777777",
    "....xeeeeeeee999999999eeeeeeeeeeee9999999898989dedddddddddd888878787cbcbbbba7777777777",
    "..xx4eeeeeeee999999999eeeeeeeeeeee9999998989898dddddddddcdc878787877bcbcbbbba777777777",
    ".x55554eeeeee999999999eeeeeeeeeeee9998989898989ddddddddcdcd787878777cbcbbbbaba76767676",
    "x5555544eeeee999999999eeeeeeeeeede8989898989898dddddddcdcdc878787777bcbbbbbbaaa5555557",
    "555554432eeee999999999eeeeedededed9898989898888ddddcdcdcdcc787877777cbbbbbbabaa555555x",
    "555555432eded999999989dededededede8989898888888dcdcdcdcdccc877777777bbbbbbabaaa444444x",
    "555454422bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba33333x",
    "454444321eded989898989dededddddddd8888888888888dcdccccccccc777777767bbbbabaaaaa222222x",
    "334333211dddd898989898dddddddddddd8888888888878ccccccccccbc777777676bababaaaaaa111111x",
    "x3332211ddddd888888888dddddddddddd8888888878787cccccccbcbcb777676767abaaaaaaaaaxxxxxx.",
    ".x22211cddddd888888888dddddcdcdcdc8887878787878ccccbcbcbcbb676767666baaaaaaaaax......x",
    "..xx1ccdcdcdc888888888cdcdcdcdcdcd7878787878777cbcbcbcbbbbb767676666aaaaaaaaax..xxxxx8",
    "....xcccccdcd787878787dcdcdccccccc8787877777777bcbcbbbbbbbb676666666aaaaaaaaxxxx878787",
    ".....xbcccccc878787878cccccccccccc7777777777777cbbbbbbbbbba666666666aaaaaaa77777777777",
    "......xbcbccc777878787cccccccccccb7777777777767bbbbbbababab666666666aaaaaa777777777777",
    ".......xxbbcb777777777bcbcbcbcbcbc7777776767676bbbabababaaa666666666aaaa77777777777777",
    ".........xxbb677777777cbcbcbcbbbbb7676767676766ababaaaaaaaa666666666aa7777777777777777",
    "...........xx667676767bbbbbbbbbbbb6767676666666aaaaaaaaaaaa666666666777777777777777777",
    ".............xxx666676babababababa6666666666666aaaaaaaaaaaa666666xxxx6767676767676767x",
    "................xxx666aaab3babaaaa6666666666666aaaaaaaaa3aa666xxx....x676767676767676x",
    "...................xxxxxaa3aaaaaaa6666666666666aaaaaaaaa3xxxxx........xx7676767676767x",
    "........................xxxxxxxaaa6666666666666aaaxxxxxxxx..............xxx7676767676x",
    ".......................x2322222222222222222222222222222223x................xx66666666x",
    "......................xx2311111111111111111111111111111113xx.................xx666666x",
    ".....................x553xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx35x..................xxx666x",
    "....................x4343434343434343434343434343434343434343x....................xxx.",
    "...................x534343434343434343434343434343434343434342x.......................",
    ".........xxxx......x433333mmmL333mmmL333mmmL333mmmL333mmmL3332x.......................",
    "........x5554xxxxxxx533333mLLl333mLLl333mLLl333mLLl333mLLl3331x.......................",
    "........x53422222222222333llll333Llll333llll333Llll333llll3332x.......................",
    "........x43322222222222333333333333333333333333333333333333331x.......................",
    "........x53311111111111333333333333333333333333333333333333332x.......................",
    "........x4321xxxxxxxxxx232323232323232323232323232323232323231x.......................",
    "........x3111xxxxxxxx3232329999999999999999999999999999323232x........................",
    ".........xxxx........x11119787878787878787878787878787861111x.........................",
    "......................xxxx887878787878787878787878787876xxxx..........................",
    "..........................x6666666666666666666666666666x..............................",
    "...........................xxxxxxxxxxxxxxxxxxxxxxxxxxxx...............................",
    "......................................................................................",
};
inline constexpr Boss kAirshipBoss = {drawing(kAirship), {40, 40}, {9, 42}, {2, 17}, 1, 6, 5};

// ---- the foundry: an iron idol ----
// Its eye is on its brow; embers come out of the furnace of its mouth.
inline constexpr const char *kIdol[] = {
    "................................x555555554x.x555555554xx555555553x",
    "................................x433333331x.x433333331xx533333332x",
    "................................x311111111x.x311111111xx211111111x",
    ".................................x211111xx...x211111xx..x211111xx.",
    ".....................xxxxxxxxxxxxx211111xxxxxx211111xxxxx211111xx.",
    "....................x555555555555555555555555555555555555555555xx.",
    "...................x54444444444444444444444444444444444444444443x.",
    "...................x54444444444444444444444444444444444444444442x.",
    ".................xxx5444x444444x444444x444444x444444x444444x4442x.",
    "...............xx55553434343434343434343434343434343434343434342x.",
    "..............x4343454343434343434343434343434343434343434343432x.",
    ".............x43434353434343434343434343434343434343434343434342x.",
    "............x434343432121212421212121212121212121212121212121214x.",
    "............x343434343435454545454534343434343434343434343434343x.",
    "...........x54343434444444444444444444444434343434343434343434342x",
    "...........x53434444444444444444444444444343434343434343434343432x",
    "........xxxx44444444444444444444444444444434343434222222222222342x",
    ".......x43434343434343434343434343434343434343434321212121212x432x",
    ".......x343434343434343434343434343434343434343434225555555411342x",
    ".......x43434343434343434343434343434343434343434321534343421x432x",
    ".......x333333333333333333333333343434343434343434214333333211342x",
    ".......x33333333333333333333333333333333333333333321533333311x332x",
    ".......x333333333333333333333333333333333333333333214333333211332x",
    "........xxxx5333333333333333333333333333333333333321423232311x332x",
    "...........x4333333333333333333333333333333333333321211111111x331x",
    "...........x5333333333333333333333333333333333333321111111111x332x",
    "...........x4333333333333333333333333333333333333321111111111x331x",
    "...........x5333333333333333333333333333333333333321555555531x332x",
    "...........x4333333333333333333333333333333333333321543434321x331x",
    "...........x5333333333333333333333333333333333333321533333311x332x",
    "...........x4333333333333333333333333333333333333321433333321x331x",
    "...........x5333333333333333333333333333333333333321433333311x332x",
    "...........x4333355542255542255542255542255543333321432323211x331x",
    "...........x5333254431254431254431254431254433333321311111111x332x",
    "...........x433115442FF5442FF5442FF5442FF54423333321111111111x331x",
    "...........x433115442fF5442fF5442fF5442fF54423333321111111111x332x",
    "...........x432114222Ff4222Ff4222Ff4222Ff4222x333311555555541x331x",
    "...........x4321FfFfFfFfFfFfFfFfFfFfFfFfFfFf1x333321534343421x332x",
    "...........x4321FFfFfFfFfFfFfFfFfFfFfFfFfFff1x333311433333321x331x",
    "...........x4321FfFfFfFfFfFfFfFfFfFfFfFfFfFf1x333321533333311x331x",
    "...........x4321FFfFfFfFfFfFfFfFfFfFfFfFfFff1x333311433333321x331x",
    "...........x4221FfFfFfFfFfFfFfFfFfFfFfFfFfFf1x323221423232311x321x",
    "...........x4321FFfFfFfFfFfFfFfFfFfFfFfFfFff1x232311211111111x231x",
    "...........x422115554fF5554fF5554fF5554fF5554x32322x1x1x1x1x1x321x",
    "...........x432115342Ff5342Ff5342Ff5342Ff53423232311x1x1x1x1xx231x",
    "...........x423115432ff5432ff5432ff5432ff5432232321xxxxxxxxxxx321x",
    "...........x4323x53311x53311x53311x53311x533132323232323232323231x",
    "...........x423234332xx4332xx4332xx4332xx433223232323232323232321x",
    "............x323231213231213231213231213231213232323232323232323x.",
    "...........xx232323232323232323232323232323232323232323232323232x.",
    "..........x9999999999999999999999999999999999999999999999999999x..",
    ".........x978787878787878787878787878787878787878787878787878786x.",
    ".........x887878787878787878787878787878787878787878787878787876x.",
    ".........x877777777777777777777777777777777777777777777777777776x.",
    "..........x6666666666666666666666666666666666666666666666666666x..",
    "...........xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx...",
};
inline constexpr Boss kIdolBoss = {drawing(kIdol), {24, 23}, {15, 40}, {15, 40}, 1, 3, 3};
// Its smoke leaves from its three chimneys: the middle of the first, on the first row, then the columns from one to the
// next. Sparks dance in its furnace: its top left corner, its size.
inline constexpr Place kIdolChimney = {37, 0};
inline constexpr int kIdolChimneyStep = 11;
inline constexpr Place kIdolFurnace = {17, 35}, kIdolFurnaceSize = {26, 10};

inline constexpr Boss kBosses[4] = {kFortBoss, kQueenBoss, kAirshipBoss, kIdolBoss};  // in the order of the worlds

// ---- checked at each build ----

constexpr bool place_inside(Place place, const Drawing &body) {
  return place.x >= 0 && place.y >= 0 && place.x < body.w && place.y < body.h;
}
constexpr bool places_inside(const Boss &boss) {
  return place_inside(boss.eye, boss.body) && place_inside(boss.gun, boss.body) && place_inside(boss.gun2, boss.body);
}
DRAWING_CHECK(kFort, kInks);
DRAWING_CHECK(kQueen, kInks);
DRAWING_CHECK(kAirship, kInks);
DRAWING_CHECK(kIdol, kInks);
static_assert(places_inside(kFortBoss), "kFortBoss: its eye or a muzzle is outside its drawing");
static_assert(places_inside(kQueenBoss), "kQueenBoss: her eye or a muzzle is outside her drawing");
static_assert(places_inside(kAirshipBoss), "kAirshipBoss: its eye or a muzzle is outside its drawing");
static_assert(places_inside(kIdolBoss), "kIdolBoss: its eye or a muzzle is outside its drawing");
static_assert(place_inside(kIdolChimney, kIdolBoss.body) && place_inside(kIdolFurnace, kIdolBoss.body),
              "kIdolChimney, kIdolFurnace: outside the idol's drawing");

}  // namespace shooter
}  // namespace megazillo
