// The Game of Life of the effects' kit (components/zilloscope_fx/life.h): known patterns behave as they must, on
// boards whose width is a multiple of four or not, with edges that touch or not; a generation equals the one counted
// cell by cell; the colonies' births; the light of the cells; the sweep that ends a scene (the disc cleared and the
// ring of light) against the rule applied cell by cell.
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "../components/zilloscope_fx/life.h"

using zilloscope::Rng;
using zilloscope::fx::Life;
using zilloscope::fx::LifeLight;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what.c_str());
  }
}

std::vector<bool> living(const Life &life) {
  std::vector<bool> cells;
  for (int y = 0; y < life.height(); y++)
    for (int x = 0; x < life.width(); x++)
      cells.push_back(life.alive(x, y));
  return cells;
}

int count(const Life &life) {
  int n = 0;
  for (bool cell : living(life))
    n += cell;
  return n;
}

const char *const kGlider[] = {".#.", "..#", "###"};
const char *const kGun[] = {
    "........................#...........", "......................#.#...........",
    "............##......##............##", "...........#...#....##............##",
    "##........#.....#...##..............", "##........#...#.##....#.#...........",
    "..........#.....#.......#...........", "...........#...#....................",
    "............##......................"};

// Every generation of a soup against the rule applied cell by cell.
void soups(int w, int h, bool wrap) {
  const std::string what = std::to_string(w) + " x " + std::to_string(h) + (wrap ? ", wrapped" : ", closed");
  for (uint32_t seed = 1; seed <= 20; seed++) {
    Life life;
    life.reset(w, h, wrap, seed % 2);
    Rng rng(seed);
    life.soup(rng, 0, 0, w, h, 5 + seed);
    bool same = true;
    for (int n = 0; n < 60; n++) {
      const std::vector<bool> before = living(life);
      life.step();
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
          int around = 0;
          for (int j = -1; j <= 1; j++)
            for (int i = -1; i <= 1; i++)
              if (i || j)
                around += before[size_t((y + j + h) % h * w + (x + i + w) % w)];
          bool alive = around == 3 || (around == 2 && before[size_t(y * w + x)]);
          if (!wrap && (!x || !y || x == w - 1 || y == h - 1))
            alive = false;
          same = same && alive == life.alive(x, y);
        }
    }
    check(same, what + ", seed " + std::to_string(seed) + ": the rule");
  }
}

void patterns() {
  for (int w : {35, 48}) {
    Life life;
    life.reset(w, 25, true, false);
    life.stamp({kGlider, 3}, w - 2, 23);  // across the edges
    const std::vector<bool> first = living(life);
    for (int n = 0; n < 4 * w * 25; n++)  // a cell down and right every four generations: back where it was
      life.step();
    check(living(life) == first, "a glider goes round a board " + std::to_string(w) + " wide");
  }
  Life life;
  life.reset(80, 60, false, false);
  life.stamp({kGun, 9}, 4, 4);
  const int gun = count(life);
  for (int n = 0; n < 120; n++)
    life.step();
  check(gun == 36 && count(life) == 36 + 4 * 5, "the gun fires a glider every 30 generations");
  life.clear(200);
  check(count(life) == 0 && life.empty(-5, -5, 90, 70), "clear() empties the board");
  life.put(-1, 0);
  life.put(80, 59);
  check(count(life) == 0, "nothing is put beyond closed edges");
}

void colonies() {
  Life life;
  life.reset(8, 8, true, true);
  life.put(2, 3, 1);
  life.put(3, 3, 4);
  life.put(4, 3, 4);
  life.step();
  check(life.alive(3, 2) && life.kind(3, 2) == 4 && life.kind(3, 4) == 4, "a birth takes the kind of most parents");
  check(!life.alive(2, 3) && life.kind(2, 3) == 1, "a dead cell keeps its kind");
  life.reset(8, 8, true, true);
  life.put(2, 3, 1);
  life.put(3, 3, 2);
  life.put(4, 3, 3);
  life.step();
  check(life.kind(3, 2) == 3 && life.kind(3, 4) == 2, "three kinds: one of them, by the place");
}

void light() {
  Life life;
  LifeLight light;
  life.reset(16, 16, true, false);
  light.reset(16, 16, 0.9f);
  for (int y = 7; y < 9; y++)
    for (int x = 7; x < 9; x++)
      life.put(x, y);
  const int at = 7 * 16 + 7;
  for (int n = 0; n < 6; n++)
    light.tick(life);
  check(light.light()[at] > 250, "a birth flashes");
  for (int n = 0; n < 40; n++) {
    if (n < 4)
      life.step();
    light.tick(life);
  }
  check(light.light()[at] == LifeLight::kRest, "a living cell comes to rest");
  light.begin_halo();
  const uint8_t *halo = light.halo(7);
  check(halo[7] > halo[6] && halo[6] > halo[4] && halo[4] > 0 && halo[3] == 0, "the halo reaches three cells");
  life.clear(100);
  int steps = 0;
  while (light.light()[at] && steps < 1000) {
    light.tick(life);
    steps++;
  }
  check(steps > 20 && steps < 80, "a trail goes out: " + std::to_string(steps) + " steps");
}

// The halo, two cells per word, against the sum written plainly.
void halos(int w, int h) {
  constexpr int kWeights[4] = {56, 46, 31, 23};
  Life life;
  LifeLight light;
  life.reset(w, h, true, false);
  light.reset(w, h, 0.95f);
  Rng rng(7);
  life.soup(rng, 0, 0, w, h, 12);
  bool same = true;
  for (int n = 0; n < 40; n++) {
    life.step();
    light.tick(life);
    const uint8_t *v = light.light();
    const auto across = [&](int x, int y) {
      int sum = 0;
      for (int d = -3; d <= 3; d++)
        sum += v[(y + h) % h * w + (x + d + w) % w] * kWeights[d < 0 ? -d : d];
      return sum >> 8;
    };
    light.begin_halo();
    for (int y = 0; y < h; y++) {
      const uint8_t *halo = light.halo(y);
      for (int x = 0; x < w; x++) {
        int sum = 0;
        for (int d = -3; d <= 3; d++)
          sum += across(x, y + d) * kWeights[d < 0 ? -d : d];
        same = same && halo[x] == sum >> 8;
      }
    }
  }
  check(same, "the halo of a board " + std::to_string(w) + " wide");
}

// The end of a scene, at every radius an effect asks for and at a few others: the cells nearer than the radius die and
// keep their kind, the others live on; the ring of light is the one worked out cell by cell.
void sweeps(int w, int h) {
  const std::string what = std::to_string(w) + " x " + std::to_string(h);
  const float cx = float(w) / 2 - 0.5f, cy = float(h) / 2 - 0.5f;
  std::vector<float> radii = {0, 0.2f, 0.5f, 0.75f, 1, 2.4f, 2.5f, 2.6f, float(w), float(w + h)};
  for (int n = 0; n <= 80; n++)
    radii.push_back(float(n) * float(w) * 0.56f / 38);
  bool cleared = true, ringed = true;
  for (float radius : radii) {
    Life life;
    life.reset(w, h, true, true);
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
        life.put(x, y, (x + 3 * y) % 5);
    life.clear(radius);
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        const float dx = float(x) - cx, dy = float(y) - cy, square = radius * radius - dy * dy;
        const bool dead = square > 0 && dx * dx < square;
        cleared = cleared && life.alive(x, y) == !dead && life.kind(x, y) == (x + 3 * y) % 5;
      }

    Life soup;
    LifeLight light;
    soup.reset(w, h, true, false);
    light.reset(w, h, 0.95f);
    Rng rng(uint32_t(radius * 16) + 1);
    soup.soup(rng, 0, 0, w, h, 30);
    for (int n = 0; n < 5; n++) {
      soup.step();
      light.tick(soup);
    }
    const std::vector<uint8_t> before(light.light(), light.light() + w * h);
    light.ring(radius);
    const float inner = radius - 2.5f > 0 ? radius - 2.5f : 0, outer = radius + 2.5f;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        const float dx = float(x) - cx, dy = float(y) - cy, square = dx * dx + dy * dy;
        int expected = before[size_t(y * w + x)];
        if (outer * outer - dy * dy > 0 && !(square >= outer * outer || square < inner * inner)) {
          const int v = int(250 - std::fabs(std::sqrt(square) - radius) * 50);
          if (v > expected)
            expected = v;
        }
        ringed = ringed && light.light()[y * w + x] == expected;
      }
  }
  check(cleared, what + ": the disc cleared, cell by cell");
  check(ringed, what + ": the ring of light, cell by cell");
}

}  // namespace

int main() {
  for (bool wrap : {true, false}) {
    soups(48, 32, wrap);
    soups(35, 25, wrap);
  }
  patterns();
  colonies();
  light();
  halos(48, 32);
  halos(35, 25);
  halos(192, 64);
  for (const auto &size : {std::pair<int, int>{48, 32}, {35, 25}, {192, 64}, {96, 64}, {36, 25}, {35, 24}})
    sweeps(size.first, size.second);
  std::printf("life: %d failure(s)\n", failures);
  return failures ? 1 : 0;
}
