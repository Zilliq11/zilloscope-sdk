#pragma once
// The bodies of the orrery effect (orrery.h) seen from near: the maps of their grounds, painted ahead, then a globe,
// its rings and its light, and the Sun. The colours and the outlines are in orrery_art.h.
//
// A map is a byte per point, the number of one of the 256 colours of its body. It follows from the body alone, never
// from the seed: the Earth is always the Earth. It is painted row by row, at any time and in any order: the noise is
// read between the points of lattices, of which the rows in use are kept; an outline fills the rows of a mask between
// its crossings.
//
// A globe is drawn without any arcsine nor square root per pixel: the latitude, then the longitude, come from two
// tables, whatever its size and its lean.
#include <cstdint>
#include <memory>
#include <vector>

#include "orrery_art.h"
#include "orrery_sky.h"

namespace megazillo {

class Pen;

namespace orrery {

// Where the light comes from: x to the right, y down, z towards us. Its length is 1.
struct Light {
  float x, y, z;
};
Light light_from(float x, float y, float z);

// The columns of a row of the display that a disc covers for good: what is under them does not need to be drawn.
Span solid_row(float x, float y, float r, int row);

// A colour in a word, in the order of the canvas's bytes: a product does red and blue at once.
constexpr uint32_t pack(Rgb c) { return uint32_t(c.b) << 16 | uint32_t(c.g) << 8 | c.r; }
constexpr Rgb unpack(uint32_t c) { return Rgb(uint8_t(c), uint8_t(c >> 8), uint8_t(c >> 16)); }
constexpr uint32_t kRedBlue = 0xFF00FF;
// Between two colours, k 256ths of the second. a * 256 + (b - a) * k is a * (256 - k) + b * k with one product less:
// what a channel borrows from its neighbour in the difference is given back by the sum.
inline uint32_t between(uint32_t a, uint32_t b, uint32_t k) {
  const uint32_t red_blue = a & kRedBlue, green = a >> 8 & 255;
  return ((red_blue * 256 + ((b & kRedBlue) - red_blue) * k) >> 8 & kRedBlue) |
         ((green * 256 + ((b >> 8 & 255) - green) * k) & 0xFF00);
}
inline bool has_air(const BodyArt &body) { return body.air.r | body.air.g | body.air.b; }

// The tables of a sphere of radius 1.
struct Sphere {
  static constexpr int kParts = 1024;  // of a radius
  Sphere();
  // The arcsine of s (-1 to 1), in turns.
  float arcsine(float s) const;

  uint16_t turn[kParts + 1];    // the arcsine, 65536 a turn
  uint16_t widen[kParts + 1];   // the inverse of the radius of the parallel at this height, in 1024ths
  uint16_t height[kParts + 1];  // the height above the middle by the squared distance from it, in 4096ths
};

// Paints the maps.
class Painter {
 public:
  static constexpr int kWide = 512, kHigh = 256;            // a fine map: a world seen from a low orbit
  static constexpr int kSmallWide = 128, kSmallHigh = 64;   // a small one: a globe
  static constexpr int kSunWide = 256, kSunHigh = 128;
  static constexpr int kCity = 3;  // the lowest bits of the fine clouds are the lights of the cities

  // What paint() will paint: a map of this body.
  void begin(Body body, bool fine);
  Body body() const { return body_; }
  // A row of the map, from the north pole (0) to the south pole. clouds: a byte per point too, for the Earth alone; 255
  // hides the ground of a small map; on a fine one, 63 in the six highest bits.
  void paint(int y, uint8_t *ground, uint8_t *clouds);
  // The lights of the cities in the rows of the fine clouds, `rows` of them from `first` on.
  static void light_cities(uint8_t *clouds, int first, int rows);
  // A row of the two maps of the Sun, whose sum is its light.
  void paint_sun(int y, uint8_t *fire, uint8_t *boil);

  // The 256 colours that a map takes; those of a small map of the Earth are others.
  static void take_tones(Body body, bool fine, uint32_t *tones);
  static constexpr int kSunTones = 2 * 255 + 1;  // by the sum of the two maps of the Sun
  static void take_sun_tones(uint32_t *tones);

 private:
  static constexpr int kKept = 8, kOctaves = 5, kWeaves = 5, kLattice = 2400, kMostCells = 384;
  static constexpr int kMostPits = 190;
  static constexpr int kMaskWide = 1024, kMaskHigh = 512, kMaskKept = 32;

  // Noise: octaves, each twice as fine as the one before and 0.55 of it.
  struct Octave {
    int16_t cells, seed, kept;
    uint16_t weight;
    uint16_t at;           // of its first row in lattice_
    int16_t held[kKept];  // the rows that are there; -1 for none
  };
  struct Weave {
    Octave octaves[kOctaves];
    int count;
  };
  struct Pit {
    int16_t x, y;
    float size, wide;
  };
  // What a point of the ground is made of.
  struct Matter {
    uint32_t a;    // its place in a range of colours, 65536 the last
    uint32_t b;    // the second one, when the body has two
    uint8_t kind;
  };

  Weave &weave_(int cells, int seed, int octaves, int kept = 2);
  const uint8_t *lattice_row_(Octave &octave, int row);
  void noise_(Weave &weave, uint32_t v, const uint16_t *u, uint16_t *out);
  void wavy_noise_(Weave &weave, const uint32_t *v, const uint16_t *u, uint16_t *out);
  void dig_(float y);
  void sample_(uint32_t v);
  void sample_earth_(uint32_t v);
  void sample_mars_(uint32_t v);
  void sample_jupiter_(uint32_t v);
  void sample_neptune_(uint32_t v);
  void sample_pluto_(uint32_t v);
  void set_(int x, int a, int b = 0, int kind = 0) { row_[x] = {uint32_t(a), uint32_t(b), uint8_t(kind)}; }
  uint8_t tone_(const Matter &matter, int cover, int x, int y) const;
  bool land_(int x, int y);
  void fill_mask_(int y);

  Body body_{kBodyCount};
  bool fine_{false};
  int count_{0};  // the samples of a row
  int weaves_used_{0}, lattice_used_{0};
  Weave weaves_[kWeaves];
  uint8_t lattice_[kLattice];
  int pits_used_{0};
  Pit pits_[kMostPits];
  uint8_t level_[257];  // of the bands of Jupiter

  uint16_t u_[kWide], shifted_[kWide];
  uint32_t v_[kWide];
  int line_[kMostCells + 1];
  uint16_t noises_[4][kWide];
  uint16_t shade_[kWide];  // of the craters, 256 where there is none
  Matter matter_[kWide];   // the samples of a row; of two rows, one after the other, for a small map
  uint8_t cloud_[kWide];   // likewise
  Matter *row_{matter_};   // where those of the row that is sampled go
  uint8_t *sky_{cloud_};
  int16_t mask_held_[kMaskKept];
  uint8_t mask_[kMaskKept][kMaskWide / 8];
};

// The globes of the journey: their maps, kept, and how they are drawn.
class Globes {
 public:
  void start();
  // Paints rows of the maps that are still missing, first those of the Sun and of `first`, then those that come into
  // sight early; work: how much, 3 for a row of the Sun; far: the view is from afar, it leaves time for the maps that a
  // zoom to `first` does not show. A map that is not ready when it is to be drawn is painted at once.
  void paint_ahead(Body first, int work, bool far);
  bool ready() const { return missing_ == 0; }
  size_t bytes() const { return maps_.size() + sun_.size(); }
  // How many rows of maps had to be painted at once because they were not ready, since the start.
  int late() const { return late_; }
  const Sphere &sphere() const { return *sphere_; }

  // spin: how far it has turned on itself, in turns; cloud_lead: how far its clouds are ahead of the ground; hidden:
  // what the Sun will cover for good, a span per row, or nullptr.
  void draw(Pen &pen, float x, float y, float r, Body body, float spin, float cloud_lead, const Light &light,
            const Span *hidden);
  // The half of the rings that is behind (side -1) or before (1) the globe, which throws its shadow on them.
  void draw_ring(Pen &pen, float x, float y, float r, Body body, const Light &light, int side) const;
  // hidden: what a globe before it will cover for good, likewise.
  void draw_sun(Pen &pen, float x, float y, float r, uint64_t now_ms, const Span *hidden);

 private:
  static constexpr int kPlanets = PLUTO - MERCURY + 1;
  static constexpr int kMapBytes = Painter::kSmallWide * Painter::kSmallHigh;
  static constexpr int kSunBytes = Painter::kSunWide * Painter::kSunHigh;
  struct Look {  // what does not change from a frame to the next, by the light or by the distance from the middle
    uint16_t bright[513];                 // what a colour is multiplied by, in 256ths, by the light: -1 to 1
    uint8_t lit[513];                     // the light alone, of the air
    uint8_t rim[Sphere::kParts + 1];      // how much of the air there is, by the squared distance
    uint8_t ember[Sphere::kParts + 1];    // how red the Sun is, likewise
    uint32_t rings[256];                  // the colours of the rings of Saturn, by the squared distance
    uint8_t dense[256];                   // how much they hide
    uint32_t glow[257];                   // the light around the Sun, by the squared distance
  };
  static constexpr int kSunSeen = Painter::kSunWide / 2 + 8;  // columns of the maps of the Sun
  static constexpr int kMostPixels = 192;                     // in a row of the display
  struct Row {  // of a disc that is drawn: its pixels, from the first one
    uint32_t colors[kMostPixels];
    uint32_t places[kMostPixels];  // where they look on the map of a globe, then their light
    int lons[kMostPixels];         // their longitudes on the Sun
    int grains[kSunSeen], bubbles[kSunSeen];  // the maps of the Sun, by column
    int16_t up[kSunSeen];                     // how far the second one is moved
  };

  uint8_t *map_(int planet) { return maps_.data() + size_t(planet) * kMapBytes; }
  void paint_rows_(int planet, int rows);
  void paint_sun_rows_(int rows);
  const uint8_t *map_of_(Body body);
  void draw_glow_(Pen &pen, float x, float y, float r, const Span *hidden) const;
  void draw_arches_(Pen &pen, float x, float y, float r, uint64_t now_ms) const;

  std::unique_ptr<Painter> painter_;
  std::unique_ptr<Sphere> sphere_;
  std::unique_ptr<Look> look_;
  std::unique_ptr<Row> row_;
  std::vector<uint8_t> maps_;  // a small map per planet, then the clouds of the Earth
  std::vector<uint8_t> sun_;   // its two maps
  std::vector<uint32_t> tones_;  // 256 per planet, then those of the Sun
  uint8_t painted_[kPlanets]{};  // rows
  int sun_painted_{0};
  int missing_{0};               // rows, the Sun's too
  int late_{0};
  int work_{0};  // to do, less than a row
};

}  // namespace orrery
}  // namespace megazillo
