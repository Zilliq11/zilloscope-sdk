#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "demons_stones.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "demons_art.h"
#include "pen.h"

namespace megazillo {
namespace demons {

using namespace zilloscope;

namespace {

// A draw in [0, 1) for a place of a stone.
float grain(int x, int y, int what) {
  return float(hash32(91, uint32_t(x), uint32_t(y), uint32_t(what)) % 1000) / 1000;
}
float distance(float x, float y) { return std::sqrt(x * x + y * y); }

// Blocks of wide x high pixels, the light from the top left, a joint on the right and under each one.
Rgb block(int x, int y, int wide, int high, Rgb c) {
  const int u = x % wide, v = y % high;
  float light = 0.92f + 0.16f * grain(x, y, 1);
  if (u == wide - 1 || v == high - 1)
    light = 0.35f;
  else if (u == 0 || v == 0)
    light = 1.35f;
  else if (u == wide - 2 || v == high - 2)
    light = 0.75f;
  return pen::scaled(c, light);
}

// ---- the walls, the floor and the ceiling of each place ----

Rgb base(int pattern, int x, int y) {
  switch (pattern) {
    case Stones::WALL:
      if (y > 13 && y < 18)
        return y == 14 || y == 17 ? kLampEdge : x % 8 < 6 ? kLampLine : kLampGap;
      return block(x, y > 15 ? y - 2 : y, 16, 14, kPanel);
    case Stones::OTHER_WALL:
      if (x % 16 < 3)
        return pen::scaled(kRackPost, x % 16 == 0 ? 1.2f : 0.7f);
      if (y <= 5 || y >= 25)
        return block(x, y, 16, 6, kRack);
      if (x % 2 == 0 || y % 3 != 0)
        return kRackBack;
      return grain(x, y, 5) < 0.45f ? kLedGreen : grain(x, y, 6) < 0.3f ? kLedRed : kLedOff;
    case Stones::PASSAGE:
      return block(x, y, 8, 32, y % 10 < 2 ? kRibDark : kRib);
    case Stones::FLOOR:
      return block(x, y, 16, 16, kSteelSlabs[((x >> 4) ^ (y >> 4)) & 1]);
    default:
      return x > 9 && x < 22 && y > 9 && y < 22 ? kCeilingLamp : block(x, y, 32, 32, kCeilingPanel);
  }
}

Rgb citadel(int pattern, int x, int y) {
  switch (pattern) {
    case Stones::WALL:
      return block(x + (y >> 3 & 1) * 8, y, 16, 8, pen::mixed(kBlocks[0], kBlocks[1], grain(x >> 1, y >> 1, 2)));
    case Stones::OTHER_WALL: {
      const float u = std::fabs(float(x) - 15.5f), v = float(y) - 16;
      if (u >= 10 || std::fabs(v) >= 12)
        return block(x, y, 32, 32, kMaskWall);
      if (distance(u - 4.4f, v + 2) < 2.7f)
        return kMaskEyes;
      if (v > 5 && v < 9 && u < 6)
        return kMaskMouth;
      return pen::scaled(kMask, 1.25f - distance(u, v) * 0.055f);
    }
    case Stones::PASSAGE:
      return block(x + (y >> 2 & 1) * 4, y, 8, 4, kSmallBricks);
    case Stones::FLOOR:
      return block(x, y, 8, 8, kTiles[((x >> 3) ^ (y >> 3)) & 1]);
    default:
      return block(x, y, 16, 16, kVault);
  }
}

Rgb foundry(int pattern, int x, int y) {
  switch (pattern) {
    case Stones::WALL:
      if (x % 16 == 7 && y % 8 == 3)
        return kRivet;
      return block(x, y, 16, 16, pen::mixed(kRust[0], kRust[1], grain(x >> 2, y >> 2, 3)));
    case Stones::OTHER_WALL: {
      const int u = x % 11;
      if (u >= 7)
        return kPipeBack;
      return pen::scaled(y % 12 < 2 ? kPipeRing : kPipe, 1.25f - std::fabs(float(u) - 2.4f) * 0.2f);
    }
    case Stones::PASSAGE:
      return y > 22 ? kStripes[(x + y) % 16 < 8] : block(x, y, 32, 11, kConcrete);
    case Stones::FLOOR:
      return (x + y) % 4 == 0 || (x - y + 64) % 4 == 0 ? kGrating : kGratingHoles;
    default:
      return block(x, y, 32, 8, kBeams);
  }
}

Rgb inferno(int pattern, int x, int y) {
  switch (pattern) {
    case Stones::WALL: {
      const float v = std::fabs(fx::wave(float(x * 9) + 40 * fx::isin(y * 11)) + fx::isin(y * 14 + x * 5));
      return v < 0.16f ? kVein : pen::scaled(kRock, 0.55f + 0.35f * v + 0.2f * grain(x, y, 4));
    }
    case Stones::OTHER_WALL: {  // skulls in rows
      const float u = std::fabs(float(x % 16) - 7.5f), v = float(y % 16) - 6;
      if (distance(u, v) >= 6 && !(u < 3.6f && v < 8 && v > 0))
        return kBoneWall;
      if (distance(u - 2.6f, v - 0.5f) < 1.7f || (v > 4 && (x & 1)))
        return kBoneHoles;
      return pen::scaled(kBone, 1.1f - distance(u, v) * 0.07f);
    }
    case Stones::PASSAGE:
      return block(x + (y >> 3 & 1) * 5, y, 11, 8, kDarkBricks);
    case Stones::FLOOR: {
      const float v = std::fabs(fx::isin(x * 8 + 50) + fx::isin(y * 8 + x * 8));
      return v < 0.12f ? kCrack : pen::scaled(kScorched, 0.7f + 0.3f * grain(x, y, 5));
    }
    default:
      return pen::scaled(kRockVault, 0.7f + 0.4f * grain(x >> 1, y >> 1, 6));
  }
}

// ---- the same everywhere, but for the colours of the pools ----

Rgb pool(const Rgb (&tones)[2], int x, int y) {
  const float v = 0.5f + 0.35f * fx::wave(float(x * 16) + 30 * fx::isin(y * 8)) +
                  0.35f * fx::wave(float(y * 16) + 20 * fx::isin(x * 8));
  return pen::mixed(tones[0], tones[1], std::clamp(v, 0.0f, 1.0f));
}
Rgb crate(int x, int y) {
  const int u = x % 16, v = y % 16;
  if (u < 2 || v < 2 || u > 13 || v > 13)
    return pen::scaled(kCrateFrame, u == 0 || v == 0 ? 1.2f : 0.95f);
  return std::abs(u - v) < 2 ? kCrateBar : pen::scaled(kCrateBoards, 0.85f + 0.3f * grain(x, y, 8));
}
Rgb riser(int x, int y) { return y < 3 ? kStepEdge : pen::scaled(kStepFace, 0.8f + 0.3f * grain(x, y, 9)); }

Rgb stone(int place, int pattern, int x, int y) {
  switch (pattern) {
    case Stones::POOL:
      return pool(kPlaces[place].pool, x, y);
    case Stones::CRATE:
      return crate(x, y);
    case Stones::STEP:
      return riser(x, y);
    default:
      return place == BASE      ? base(pattern, x, y)
             : place == CITADEL ? citadel(pattern, x, y)
             : place == FOUNDRY ? foundry(pattern, x, y)
                                : inferno(pattern, x, y);
  }
}

}  // namespace

void Stones::begin(int place) {
  place_ = place;
  painted_ = tones_ = first_ = 0;
}

// The number of a colour of the pattern that is painted: one that is the same or nearly, else a new one, else the
// nearest.
uint8_t Stones::tone_of_(Rgb color) {
  constexpr int kNearly = 5;  // the three differences, together
  int best = first_, least = 1 << 20;
  for (int i = first_; i < tones_ && least > 0; i++) {
    const uint32_t known = colors_[i];
    const int off = std::abs(int(known & 255) - color.r) + std::abs(int(known >> 8 & 255) - color.g) +
                    std::abs(int(known >> 16) - color.b);
    if (off < least) {
      least = off;
      best = i;
    }
  }
  if (least > kNearly && tones_ < kTones) {
    best = tones_++;
    colors_[best] = uint32_t(color.r) | uint32_t(color.g) << 8 | uint32_t(color.b) << 16;
  }
  return uint8_t(best);
}

void Stones::paint(int rows) {
  for (; rows > 0 && painted_ < kRows; rows--, painted_++) {
    const int pattern = painted_ / kSide, y = painted_ % kSide;
    if (y == 0) {
      first_ = tones_;
      brightest_[pattern] = 0;
    }
    for (int x = 0; x < kSide; x++) {
      const Rgb color = stone(place_, pattern, x, y);
      texels_[pattern][y * kSide + x] = tone_of_(color);
      brightest_[pattern] = std::max({brightest_[pattern], color.r, color.g, color.b});
    }
  }
}

}  // namespace demons
}  // namespace megazillo
