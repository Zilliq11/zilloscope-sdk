#pragma once
// The drawings of the plumber effect (plumber.cpp), but its hero's: rows of keys, '.' transparent, the colours in
// kPlumberColors (the hero's too). Drawn by hand for 16-pixel tiles.
#include "plumber_picture.h"

namespace megazillo {

inline constexpr PlumberColor kPlumberColors[] = {
    {'x', zilloscope::Rgb(26, 6, 10)},  // outline
    {'r', zilloscope::Rgb(240, 36, 64)},  // red
    {'R', zilloscope::Rgb(160, 12, 44)},  // dark red
    {'w', zilloscope::Rgb(250, 250, 250)},  // white
    {'h', zilloscope::Rgb(120, 60, 16)},  // brown
    {'H', zilloscope::Rgb(84, 36, 8)},  // dark brown
    {'s', zilloscope::Rgb(255, 192, 148)},  // skin
    {'S', zilloscope::Rgb(236, 124, 84)},  // dark skin
    {'k', zilloscope::Rgb(12, 8, 8)},  // black
    {'u', zilloscope::Rgb(64, 156, 208)},  // blue
    {'U', zilloscope::Rgb(32, 76, 156)},  // dark blue
    {'y', zilloscope::Rgb(255, 214, 48)},  // yellow
    {'o', zilloscope::Rgb(240, 140, 20)},  // orange
    {'b', zilloscope::Rgb(176, 92, 36)},  // chestnut
    {'B', zilloscope::Rgb(232, 156, 88)},  // light chestnut
    {'d', zilloscope::Rgb(112, 48, 14)},  // dark chestnut
    {'g', zilloscope::Rgb(48, 200, 64)},  // green
    {'G', zilloscope::Rgb(16, 120, 44)},  // dark green
    {'c', zilloscope::Rgb(255, 232, 168)},  // cream
    {'e', zilloscope::Rgb(120, 124, 150)},  // grey
    {'E', zilloscope::Rgb(44, 46, 62)},  // dark grey
};

// The walker, its two steps.
inline constexpr PlumberPicture kWalkers[2] = {
    {16, 15,
     ".....xxxxxx....."
     "...xxbbbbbbxx..."
     "..xbbBBbbbbbbx.."
     ".xbBBbbbbbbbbbx."
     ".xbbbbbbbbbbbbx."
     "xbxxbbbbxxbbbbdx"
     "xbbwxbbxwbbbbddx"
     "xbbwxbbxwbbbbddx"
     "xbbwwbbwwbbbbddx"
     "xbbbbbbbbbbbdddx"
     ".xbwxxxxxwbbddx."
     ".xxbbbbbbbbddxx."
     "xyyxxddddddxxyyx"
     "xyyyyxxxxxxyyyyx"
     ".xxxxx....xxxxx."},
    {16, 15,
     ".....xxxxxx....."
     "...xxbbbbbbxx..."
     "..xbbBBbbbbbbx.."
     ".xbBBbbbbbbbbbx."
     ".xbbbbbbbbbbbbx."
     "xbxxbbbbxxbbbbdx"
     "xbbwxbbxwbbbbddx"
     "xbbwxbbxwbbbbddx"
     "xbbwwbbwwbbbbddx"
     "xbbbbbbbbbbbdddx"
     ".xbwxxxxxwbbddx."
     ".xxbbbbbbbbddxx."
     ".xxyyxddddxyyxx."
     ".xyyyyxxxxyyyyx."
     "..xxxx....xxxx.."}};

// The turtle, its two steps.
inline constexpr PlumberPicture kTurtles[2] = {
    {16, 23,
     "...xxxxx........"
     "..xwwyyyx......."
     ".xxwxwyyyx......"
     ".xywxwyyyx......"
     "xyyywwyyyx......"
     "xyyyyyyyyx......"
     "xcyyyyyyyx......"
     ".xxccyyyyx......"
     "...xxcyyyxxxx..."
     "....xcyyxgggGx.."
     "....xcyxwggGGGx."
     "...xccyxwgggGGGx"
     "..xyycyxwggGGGGx"
     ".xyyccyxwggGGGGx"
     ".xyxccyyxwgGGGGx"
     "..xxcccyxwwgGGx."
     "...xcccyyxwwwwx."
     "...xxcccyyxxxx.."
     "....xyyyyyyyx..."
     "...xyyxxxyyx...."
     "..xxggx.xggxx..."
     ".xggggx.xggggx.."
     ".xxxxxx.xxxxxx.."},
    {16, 23,
     "...xxxxx........"
     "..xwwyyyx......."
     ".xxwxwyyyx......"
     ".xywxwyyyx......"
     "xyyywwyyyx......"
     "xyyyyyyyyx......"
     "xcyyyyyyyx......"
     ".xxccyyyyx......"
     "...xxcyyyxxxx..."
     "....xcyyxgggGx.."
     "....xcyxwggGGGx."
     "...xccyxwgggGGGx"
     "..xyycyxwggGGGGx"
     ".xyyccyxwggGGGGx"
     ".xyxccyyxwgGGGGx"
     "..xxcccyxwwgGGx."
     "...xcccyyxwwwwx."
     "...xxcccyyxxxx.."
     "....xyyyyyyyx..."
     "....xyyxyyx....."
     "....xxggggxx...."
     "...xggggggggx..."
     "...xxxxxxxxxx..."}};

// Its shell alone.
inline constexpr PlumberPicture kShell = {16, 14,
    "....xxxxxxxx...."
    "..xxggggggggxx.."
    ".xgggGggggGggGx."
    ".xggGggggggGgGx."
    "xgggGggggggGgGGx"
    "xggGgGggggGgGGGx"
    "xgGgggGGGGgggGGx"
    "xgggggGggGgggGGx"
    "xxggggGGGGggGGxx"
    "xwwxxggggggxxwwx"
    ".xwwwxxxxxxwwwx."
    ".xxwwwwwwwwwwxx."
    "..xkkxwwwwxkkx.."
    "...xxxxxxxxxx..."};

// The plant of the pipes, its mouth open and closed.
inline constexpr PlumberPicture kPlants[2] = {
    {16, 18,
     "..xxxx....xxxx.."
     ".xrrwwx..xwwrrx."
     "xrwrrwx..xwrrrrx"
     "xrrrrwwxxwwrrwrx"
     "xrrwrrwwwwrrrrrx"
     "xrrrrrrwwrrwrrrx"
     "xRrrwrrrrrrrrwRx"
     ".xRrrrrwrrrrrRx."
     "..xRRrrrrrwRRx.."
     "...xxRRRRRRxx..."
     ".xxx.xxggxx.xxx."
     "xgggxxxggxxxgggx"
     "xggggGxggxGggggx"
     ".xgggGGggGGgggx."
     "..xxGGGggGGGxx.."
     "....xxxggxxx...."
     "......xggx......"
     "......xggx......"},
    {16, 18,
     "................"
     "....xxxxxxxx...."
     "..xxrrrwwrrrxx.."
     ".xrrwrrwwrrrrrx."
     "xrrrrrrwwrrwrrrx"
     "xrwrrrrwwrrrrwrx"
     "xRrrrwrwwrwrrrRx"
     ".xRrrrrwwrrrrRx."
     "..xRRrrwwrrRRx.."
     "...xxRRRRRRxx..."
     ".xxx.xxggxx.xxx."
     "xgggxxxggxxxgggx"
     "xggggGxggxGggggx"
     ".xgggGGggGGgggx."
     "..xxGGGggGGGxx.."
     "....xxxggxxx...."
     "......xggx......"
     "......xggx......"}};

// The bullet.
inline constexpr PlumberPicture kBullet = {16, 12,
    "....xxxxxxx.xxxx"
    "..xxeeEEEEExEEEx"
    ".xeeEEEEEEExEEEx"
    "xeEwwEEEEEExEEEx"
    "xEwwxEEEEEExEEEx"
    "xEwwxEEEEEExEEEx"
    "xEEwwEEEEwwxEEEx"
    "xEEEEEEEwwwwxEEx"
    "xrrrrEEEwwwxxEEx"
    ".xrrrEEEExxEEEEx"
    "..xxEEEEEExEEEEx"
    "....xxxxxxxxxxxx"};

// The castles' boss, its two steps.
inline constexpr PlumberPicture kBosses[2] = {
    {26, 26,
     "....x....xx..............."
     "...xwx..xoox.............."
     "...xwwxxooowxx............"
     "...xwwgoooowwwx..x........"
     "..xgggggoooogwx.xwx......."
     ".xggwkggoooggx.xwwwxx....."
     "xggggkgggooggxxGGwxxwx...."
     "xgkggggggooggGGGGGGwwwx..."
     "xgggggggggogGGgGGGGGwx...."
     "xrrrrrgggggGGgwgGGGGGwx..."
     "xwrwrrrgggGGGGgGGGGGwwwx.."
     "xrrrrrgggyyGGGGGGgGGGwx..."
     "xggggggggyyyGGGGgwgGGGx..."
     ".xgggggyyyyyGGGGGgGGGwwx.."
     ".xxyyyyyyyyyGGGGGGGGGwwwx."
     "xyyyxyyyccyyyGGgGGGGGxxx.."
     "xwyyyyyccccyyGgwgGGGgx.x.."
     "xwxwyyccccccyyGgGGGggxxgx."
     ".x.xyyccccccyyGGGGgggggx.."
     "...xyycccccyyyygggygggx..."
     "...xyyyccccyyyyyyyyyxx...."
     "..xyyyyyyyyyyyyyyyyyx....."
     "..xyyyyyyxxxyyyyyyyx......"
     "..xyyyyyx...xyyyyyx......."
     ".xwyywyyyx.xwyywyyyx......"
     "..xxxxxxx...xxxxxxx......."},
    {26, 26,
     "....x....xx..............."
     "...xwx..xoox.............."
     "...xwwxxooowxx............"
     "...xwwgoooowwwx..x........"
     "..xgggggoooogwx.xwx......."
     ".xggwkggoooggx.xwwwxx....."
     "xggggkgggooggxxGGwxxwx...."
     "xgkggggggooggGGGGGGwwwx..."
     "xgggggggggogGGgGGGGGwx...."
     "xrrrrrgggggGGgwgGGGGGwx..."
     "xwrwrrrgggGGGGgGGGGGwwwx.."
     "xrrrrrgggyyGGGGGGgGGGwx..."
     "xggggggggyyyGGGGgwgGGGx..."
     ".xgggggyyyyyGGGGGgGGGwwx.."
     ".xxyyyyyyyyyGGGGGGGGGwwwx."
     "xyyyxyyyccyyyGGgGGGGGxxx.."
     "xwyyyyyccccyyGgwgGGGgx.x.."
     "xwxwyyccccccyyGgGGGggxxgx."
     ".x.xyyccccccyyGGGGgggggx.."
     "...xyycccccyyyygggygggx..."
     "...xyyyccccyyyyyyyyyxx...."
     "..xyyyyyyyyyyyyyyyyyx....."
     "..xyyyyyyxxxyyyyyyyx......"
     "...xyyyyyx..xyyyyyx......."
     "..xwywyyyx.xwywyyyx......."
     "...xxxxxx...xxxxxx........"}};

// The mushroom: the hero grows.
inline constexpr PlumberPicture kMushroom = {16, 15,
    ".....xxxxxx....."
    "...xxrrwwrrxx..."
    "..xrrrwwwwrrrx.."
    ".xrrrrwwwwrrrrx."
    ".xwrrrrwwrrrrwx."
    "xwwwrrrrrrrrwwwx"
    "xwwwrrrrrrrrwwwx"
    "xwwrrrrrrrrrrwwx"
    "xRrrrxxxxxxrrrRx"
    "xRRxxcwxxwcxxRRx"
    ".xxcccwxxwcccxx."
    "..xcccwxxwcccx.."
    "..xcccccccccSx.."
    "...xccccccSSx..."
    "....xxxxxxxx...."};

// The star: he runs through everything.
inline constexpr PlumberPicture kStar = {16, 15,
    ".......xx......."
    "......xyyx......"
    "......xyyx......"
    ".....xyyyyx....."
    "xxxxxxyyyyxxxxxx"
    "xyyyyyyyyyyyyyox"
    ".xyyyyxyyxyyyox."
    "..xyyyxyyxyyox.."
    "...xyyxyyxyox..."
    "...xyyyyyyyox..."
    "..xyyyyyyyyyox.."
    "..xyyyyxxyyyox.."
    ".xyyyxx..xxyyox."
    ".xyxx......xxox."
    ".xx..........xx."};

// A coin that turns: four widths.
inline constexpr PlumberPicture kCoins[4] = {
    {12, 14,
     "....xxxx...."
     "..xxyyyyxx.."
     ".xccyyyyyyx."
     ".xccyoooyyx."
     "xcccyoooyyyx"
     "xcccyoooyyyx"
     "xcccyoooyyyx"
     "xcccyoooyyyx"
     "xcccyoooyyyx"
     "xcccyoooyyyx"
     ".xccyoooyyx."
     ".xccyyyyyyx."
     "..xxyyyyxx.."
     "....xxxx...."},
    {12, 14,
     "....xxxx...."
     "...xcyyyx..."
     "...xcyyyx..."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "...xcyyyx..."
     "...xcyyyx..."
     "....xxxx...."},
    {12, 14,
     ".....xx....."
     ".....xx....."
     ".....xx....."
     "....xyyx...."
     "....xyyx...."
     "....xyyx...."
     "....xyyx...."
     "....xyyx...."
     "....xyyx...."
     "....xyyx...."
     "....xyyx...."
     ".....xx....."
     ".....xx....."
     ".....xx....."},
    {12, 14,
     "....xxxx...."
     "...xcyyyx..."
     "...xcyyyx..."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "..xccooyyx.."
     "...xcyyyx..."
     "...xcyyyx..."
     "....xxxx...."}};

// The axe that cuts the bridge.
inline constexpr PlumberPicture kAxe = {12, 10,
    "...yy....yy."
    "..yyyyhhyyyy"
    "..yyyyhhyyyy"
    "..yyyyhhyyyy"
    "...yy.hh.yy."
    "......hh...."
    "......hh...."
    "......hh...."
    "......hh...."
    "......hh...."};

}  // namespace megazillo
