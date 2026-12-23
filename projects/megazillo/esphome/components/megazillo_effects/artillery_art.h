#pragma once
// The drawings of the artillery (artillery.cpp) and its colours: the moles, their graves, the barrels, the bomber, the
// four places. No code of the battle here. To change a drawing, change its letters: one letter per pixel, '.'
// transparent. A mole is drawn twice: 10 x 10 pixels for the whole field, 20 x 20 close up; it looks to the right, the
// code turns it, and it stands on the last row. It may take another size, all the drawings of a view the same one. To
// change a colour, change it in the tables. The build stops, and names the drawing, when something does not fit. The
// weapons in their paws, the shells, the blasts, the land and the sky are drawn by the code, in the colours below. All
// drawn for this display.
#include "drawing.h"

namespace megazillo {
namespace artillery {

using zilloscope::Rgb;

// ======================= the colours =======================

// The two teams, red and blue, from the darkest to the lightest: the helmets, the bomber, the bars, what is written.
struct TeamColors {
  Rgb darkest, dark, light, lightest;
};
inline constexpr TeamColors kTeams[2] = {
    {{130, 18, 24}, {200, 36, 40}, {248, 84, 70}, {255, 170, 150}},
    {{14, 60, 140}, {30, 104, 210}, {84, 160, 255}, {180, 220, 255}},
};
inline constexpr const char *kTeamNames[2] = {"RED", "BLUE"};

struct CrewInks {
  Ink table[23];
};
// The letters of the drawings.
constexpr CrewInks with_team(const TeamColors &team) {
  return {{
      // the colours of the team
      {'T', team.darkest},
      {'U', team.dark},
      {'V', team.light},
      {'X', team.lightest},
      // the outline, the eye; white, its glint
      {'K', {18, 12, 24}},
      {'W', {255, 255, 255}},
      // fur, from the darkest to the lightest
      {'a', {50, 40, 58}},
      {'b', {84, 68, 92}},
      {'c', {122, 102, 128}},
      {'d', {166, 146, 168}},
      // paws and nose: their shadow, their skin, the tip of the nose
      {'o', {200, 110, 110}},
      {'p', {255, 170, 160}},
      {'q', {226, 110, 130}},
      // the stone of a grave, from the darkest to the lightest
      {'1', {70, 72, 88}},
      {'2', {112, 116, 134}},
      {'3', {156, 162, 180}},
      {'4', {206, 212, 226}},
      // a barrel, from the darkest to the lightest, and its mark
      {'e', {110, 20, 16}},
      {'f', {170, 36, 26}},
      {'g', {220, 66, 40}},
      {'h', {255, 120, 80}},
      {'Y', {255, 220, 70}},
      // the windows of the bomber
      {'i', {150, 230, 255}},
  }};
}
inline constexpr CrewInks kRedInks = with_team(kTeams[0]), kBlueInks = with_team(kTeams[1]);

// The places, in the order of the option `place`: meadow, canyon, snow, moon. The name is written over the first
// seconds, in capitals.
struct PlaceColors {
  const char *name;
  Rgb sky[2];   // at the top, at the foot
  Rgb hill[2];  // far away, nearer
  Rgb dirt[3];  // the earth in its layers, from dark to light, and the specks in it
  Rgb turf[2];  // what grows or lies on it: under its edge, its edge
  Rgb sea[2];   // the water (or the lava, or worse), its edge
  Rgb cloud;    // not on the moon
};
inline constexpr PlaceColors kPlaces[] = {
    {"GREEN HILLS",
     {{70, 150, 236}, {206, 238, 255}},
     {{120, 180, 200}, {90, 160, 130}},
     {{84, 50, 30}, {124, 78, 44}, {156, 104, 62}},
     {{44, 126, 40}, {110, 206, 70}},
     {{24, 80, 170}, {130, 200, 255}},
     {255, 250, 240}},
    {"RED CANYON",
     {{230, 110, 60}, {255, 220, 140}},
     {{200, 110, 80}, {160, 74, 60}},
     {{120, 46, 28}, {170, 74, 40}, {206, 110, 60}},
     {{214, 140, 70}, {255, 206, 120}},
     {{170, 30, 10}, {255, 190, 50}},
     {255, 250, 240}},
    {"FROZEN PEAKS",
     {{24, 30, 80}, {130, 150, 210}},
     {{70, 90, 150}, {100, 124, 180}},
     {{50, 66, 104}, {78, 100, 146}, {112, 140, 186}},
     {{190, 214, 244}, {255, 255, 255}},
     {{14, 40, 90}, {120, 180, 230}},
     {150, 160, 200}},
    {"FAR MOON",
     {{4, 4, 16}, {26, 22, 54}},
     {{40, 38, 60}, {56, 54, 78}},
     {{70, 70, 84}, {104, 104, 118}, {138, 138, 150}},
     {{160, 160, 172}, {214, 214, 224}},
     {{20, 110, 40}, {150, 255, 110}},
     {0, 0, 0}},
};
// In their skies: the sun of the canyon and its light; the planet over the moon, its seas and its lands; the stars of
// the snow and of the moon; the flakes of the snow.
inline constexpr Rgb kSun(255, 250, 210), kSunLight(255, 240, 170);
inline constexpr Rgb kPlanetSea(40, 100, 210), kPlanetLand(70, 170, 90);
inline constexpr Rgb kStar(255, 255, 255), kFlake(240, 246, 255);

// What they fire. The tube on the shoulder: its light side, its dark side, its mouth. The radio that calls the bomber,
// its aerial. The grenade, its glint, its cap, its light that blinks. The body of a shell, that of a cluster, the tip.
inline constexpr Rgb kTube(100, 140, 90), kTubeDark(50, 74, 50), kMouth(220, 226, 220);
inline constexpr Rgb kRadio(60, 70, 60), kAerial(230, 230, 240);
inline constexpr Rgb kGrenade(50, 130, 50), kGrenadeGlint(170, 240, 150), kGrenadeCap(220, 220, 200);
inline constexpr Rgb kFuse(255, 80, 50);
inline constexpr Rgb kShell(226, 230, 240), kClusterShell(250, 200, 70), kTip(240, 70, 50);
// The trail of a shell, at its start and behind; the arrow at the top edge, under which one flies above the display.
inline constexpr Rgb kTrailFire(255, 190, 80), kTrailSmoke(220, 220, 226);
inline constexpr Rgb kAbove(255, 255, 255), kAboveFoot(255, 220, 90);
// The aim: the cross, its middle, the force of the shot from the least to the most.
inline constexpr Rgb kCross(255, 255, 255), kCrossMiddle(255, 60, 50), kForce[2] = {{255, 240, 90}, {255, 50, 30}};
// A blast: its first flash, the next one, its light, then its smoke as it cools. The puff of a mole that goes.
inline constexpr Rgb kFlash[2] = {{255, 255, 255}, {255, 250, 190}}, kBlastLight(255, 150, 50);
inline constexpr Rgb kSmoke[4] = {{255, 246, 170}, {255, 160, 40}, {190, 70, 40}, {90, 80, 84}};
inline constexpr Rgb kPuff(240, 240, 250);
// What is written: around the letters and behind the bars, behind the large words, the name of the place. The wind.
inline constexpr Rgb kEdge(14, 10, 26), kBand(8, 6, 20), kTitle(255, 230, 120);
inline constexpr Rgb kWindMiddle(200, 200, 220), kWind(130, 220, 255);
inline constexpr Rgb kWhite(255, 255, 255);

// ======================= the drawings =======================

// ---- for the whole field, 10 x 10 ----

// It stands, or a step out of two.
inline constexpr const char *const kSmallStand[] = {
    "...KKKKK..",
    "..KVVVVVK.",
    ".KUVUVUVUK",
    "KTTTTTTTVK",
    ".KccccWKdK",
    ".Kdbbaaccp",
    "KccdappaKK",
    ".KccdoobK.",
    ".KabbcbK..",
    "..KopKpoK.",
};
DRAWING_CHECK(kSmallStand, kRedInks.table);

// The other step: a foot forward.
inline constexpr const char *const kSmallWalk[] = {
    "...KKKKK..",
    "..KVVVVVK.",
    ".KUVUVUVUK",
    "KTTTTTTTVK",
    ".KccccWKdK",
    ".Kdbbaaccp",
    "KccdaacaKK",
    ".KccdppbK.",
    ".KabbcbpK.",
    "..KopKKK..",
};
DRAWING_CHECK(kSmallWalk, kRedInks.table);

// Hit, or in the air: the helmet slips.
inline constexpr const char *const kSmallHurt[] = {
    "....KKKKK.",
    "...KVVVVVK",
    ".KKVUVUVUV",
    "KTTTTTTTVU",
    ".KccccbWdK",
    ".Kdbbaaccp",
    "KccdappaKK",
    ".KccdoobK.",
    ".KabbcbK..",
    "..KopKpoK.",
};
DRAWING_CHECK(kSmallHurt, kRedInks.table);

// It has won: both arms up.
inline constexpr const char *const kSmallJoy[] = {
    ".KKVVVVVK.",
    "KpVUVUVUpK",
    "ppTTTTTTpo",
    "KocccbWKoK",
    ".Kdbbbadcp",
    ".KddaacaKK",
    ".KccddcaK.",
    ".KcbdccK..",
    "..KaabKK..",
    "..KopKpoK.",
};
DRAWING_CHECK(kSmallJoy, kRedInks.table);

// What is left of it.
inline constexpr const char *const kSmallGrave[] = {
    "..........",
    "...KKKK...",
    "..K4442K..",
    "..K4433K..",
    "..K33112K.",
    "..K21111K.",
    "..K32121K.",
    "..K32121K.",
    "..K32221K.",
    "...K111K..",
};
DRAWING_CHECK(kSmallGrave, kRedInks.table);

// A barrel: it blows up near a blast.
inline constexpr const char *const kSmallBarrel[] = {
    "..........",
    "..........",
    "...KKKK...",
    "..KhhhhK..",
    ".KeeeeeeK.",
    ".KhfYYgeK.",
    ".KggfgffK.",
    ".KhfgfgeK.",
    ".KeeeeeeK.",
    ".KhffffeK.",
};
DRAWING_CHECK(kSmallBarrel, kRedInks.table);

// ---- close up, 20 x 20 ----

// It stands, or a step out of two.
inline constexpr const char *const kLargeStand[] = {
    ".........KKK........",
    "......KKKVVVKKK.....",
    ".....KVVVVVVVVVK....",
    "....KUVUVUVUVUVUK...",
    "....KVUVUVUVUVUVUK..",
    "...KVUVUVUVUVUVUVK..",
    "..KTTTTTTTTTTTTTTTK.",
    "..KTTTTTTTTTTTTTTTK.",
    "...KcdcdccccWWKKdppK",
    "...KdccccccbWWKKdppq",
    "...Kdbbcbbbbadddcqqq",
    "..KcddbbbabaaaccccKK",
    "..KddddaaaapppaaKK..",
    "..KcdcddddppppoaK...",
    "..KccccdddopoooaK...",
    "...KcbccdcdooobK....",
    "...KbbbcccccbbbK....",
    "....KababbbbbbK.....",
    ".....KpaaaaappoK....",
    ".....KpooKKKpooK....",
};
DRAWING_CHECK(kLargeStand, kRedInks.table);

// The other step: a foot forward.
inline constexpr const char *const kLargeWalk[] = {
    ".........KKK........",
    "......KKKVVVKKK.....",
    ".....KVVVVVVVVVK....",
    "....KUVUVUVUVUVUK...",
    "....KVUVUVUVUVUVUK..",
    "...KVUVUVUVUVUVUVK..",
    "..KTTTTTTTTTTTTTTTK.",
    "..KTTTTTTTTTTTTTTTK.",
    "...KcdcdccccWWKKdppK",
    "...KdccccccbWWKKdppq",
    "...Kdbbcbbbbadddcqqq",
    "..KcddbbbabaaaccccKK",
    "..KddddaaaaaaaaaKK..",
    "..KcdcdddddpppbaK...",
    "..KccccdddppppoaK...",
    "...KcbccdcpopooK....",
    "...KbbbcccccobbK....",
    "....KababbbbbbpK....",
    "....KppaaaaaoooK....",
    "....KoooKKKKKKK.....",
};
DRAWING_CHECK(kLargeWalk, kRedInks.table);

// Hit, or in the air: the helmet slips.
inline constexpr const char *const kLargeHurt[] = {
    "..........KKK.......",
    ".......KKKVVVKKK....",
    "......KVVVVVVVVVK...",
    ".....KVUVUVUVUVUVK..",
    ".....KUVUVUVUVUVUVK.",
    "...KKUVUVUVUVUVUVUK.",
    "..KTTTTTTTTTTTTTTTUK",
    "..KTTTTTTTTTTTTTTTK.",
    "...KcdcdccccbKdddppK",
    "...KdccccccbKdKddppq",
    "...Kdbbcbbbbadddcqqq",
    "..KcddbbbabaaaccccKK",
    "..KddddaaaapppaaKK..",
    "..KcdcddddppppoaK...",
    "..KccccdddopoooaK...",
    "...KcbccdcdooobK....",
    "...KbbbcccccbbbK....",
    "....KababbbbbbK.....",
    ".....KpaaaaappoK....",
    ".....KpooKKKpooK....",
};
DRAWING_CHECK(kLargeHurt, kRedInks.table);

// It has won: both arms up.
inline constexpr const char *const kLargeJoy[] = {
    ".....KVVVVVVVVVK....",
    "..K.KUVUVUVUVUVUKK..",
    ".KpKKVUVUVUVUVUVUpK.",
    "KppoVUVUVUVUVUVUpppK",
    "KpppTTTTTTTTTTTTppoK",
    "KppoTTTTTTTTTTTTpooK",
    "KpoocdcdccccWWKKoooK",
    ".KoKKccccccbWWKKdopq",
    "..KKdbbcbbbbadddcqqq",
    "...KddbbbabaaaccccKK",
    "..KddddaaaaaaaaaKK..",
    "..KcdddcdddddcbaK...",
    "..KccdcdddddccbaK...",
    "..KccccddddcccbaK...",
    "...KbcbdcdccccbK....",
    "...KbbbccccbbbbK....",
    "....KbabbbbbbbK.....",
    ".....KKaaaaaKKK.....",
    ".....KppoKKKppoK....",
    ".....KpooK.KpooK....",
};
DRAWING_CHECK(kLargeJoy, kRedInks.table);

// What is left of it.
inline constexpr const char *const kLargeGrave[] = {
    "....................",
    "....................",
    "........KKKK........",
    "......KK4443KK......",
    ".....K44444432K.....",
    ".....K44444332K.....",
    "....K4444433321K....",
    "....K3444113321K....",
    "....K3343113221K....",
    "....K2311111111K....",
    "....K3211111111K....",
    "....K3212111111K....",
    "....K3221111221K....",
    "....K3222112221K....",
    "....K3222112221K....",
    "....K2222222221K....",
    "....K3222222221K....",
    "....K2222222221K....",
    ".....K12121212K.....",
    "......K111111K......",
};
DRAWING_CHECK(kLargeGrave, kRedInks.table);

// A barrel: it blows up near a blast.
inline constexpr const char *const kLargeBarrel[] = {
    "....................",
    "....................",
    "....................",
    "....................",
    ".....KKKKKKKKKK.....",
    "....KhhhhhhhhhhK....",
    "...KhggggggggggfK...",
    "...KhggggggggggeK...",
    "...KeeeeeeeeeeeeK...",
    "...KhfgfgfgfgfgeK...",
    "...KhgfgYYYYfgffK...",
    "...KhfgYYYYYYfgeK...",
    "...KggfYYYYYYgffK...",
    "...KhfgfYYYYgfgeK...",
    "...KggfgfYYgfgfeK...",
    "...KeeeeeeeeeeeeK...",
    "...KgffffffffffeK...",
    "...KhffffffffffeK...",
    "...KgffffffffffeK...",
    "....KeeeeeeeeeeK....",
};
DRAWING_CHECK(kLargeBarrel, kRedInks.table);

// ---- in both views ----

// The bomber, flying to the right, in the colours of the team that calls it.
inline constexpr const char *const kBomber[] = {
    ".K................................",
    "KVK...............................",
    "KVUKK................KKKKK.....K..",
    "KUVUVK...KKKKKKKKKKKKiiiiiK...K4K.",
    ".KUVUVKKKXXXXXXXXXXXiiiiiiiKKKK4K.",
    ".KVUVXXXXXXXXXXXXXXXiiiiiiiUUUK4K.",
    ".KUXXXXXXXXXXXXXVXVXViiiiiUUUUT4K.",
    ".KVVXVXVXVXVXVXVVVVVVUVUVUUUUTT4TK",
    "..KVVVVVVVVUUUUUUUUUUUUUTUTTTTT4K.",
    "...KKUUUUUUTUTUTUTUTUTTTTTTTTTK4K.",
    ".....KKKKUTUTUTUTUTTTTTTTTKKKKK4K.",
    "........KTUTUTUTUKKKKKKKKK....K4K.",
    ".........KKKKKKKK..............K..",
    "..................................",
};
DRAWING_CHECK(kBomber, kRedInks.table);

}  // namespace artillery
}  // namespace megazillo
