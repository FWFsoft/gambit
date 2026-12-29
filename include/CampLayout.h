#pragma once

// Where everything stands in the camp behind the home screen, read from two
// text files written by hand and by tools/home/camp: assets/home/camp.txt (the
// place) and assets/home/heroes.txt (one entry per hero). Places are in a
// 1920 x 1080 picture. No window needed, so it is tested
// (tests/test_camp_home.cpp).

#include <array>
#include <string>
#include <vector>

#include "ArenaData.h"

namespace Camp {

constexpr float PICTURE_W = 1920.0f;
constexpr float PICTURE_H = 1080.0f;
constexpr int SEATS = 4;

// The seats, left to right. Each belongs to a role.
inline constexpr std::array<Arena::Archetype, SEATS> SEAT_ROLES = {
    Arena::Archetype::Winger, Arena::Archetype::Defender,
    Arena::Archetype::Striker, Arena::Archetype::Playmaker};

int seatOf(Arena::Archetype role);

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
};

struct Colour {
  float r = 0, g = 0, b = 0;
};

struct Bulb {
  float x, y;
};

// A stone painted into the ground: its middle, foot and size.
struct Rock {
  float x, y, w, h;
};

constexpr int GROUND_POINTS = 49;

// A drawing standing in the camp, lit by the game: assets/home/<file>.png and
// <file>_n.jpg, its middle at x and its lowest point at y.
struct Figure {
  std::string name;
  std::string file;
  float x = 0, y = 0, width = 0, height = 0;
  // How deep it is on the ground, front to back: how thick its shadows are.
  float thick = 0;
  // How far down the picture it touches the ground, 0..1, evenly spaced from
  // its left edge to its right. Shadows start on this line.
  std::array<float, GROUND_POINTS> ground{};
  // Against the camper: in its shade, with a shadow right behind.
  bool leaning = false;
  // How much of the fire's light reaches it.
  float firelight = 1;
  // A lamp of its own in the picture: middle and size (0..1 across it), how
  // much wider than tall, and its colour. size 0: none.
  float glowX = 0, glowY = 0, glowSize = 0, glowWide = 1;
  Colour glow;
  // The light that lamp throws on the ground.
  float floorX = 0, floorY = 0;
  Colour floor;
};

struct Layout {
  float fireX = 0, fireY = 0;  // the foot of the flame
  float fireGround = 0;        // how far down the picture the fire lies
  int fireCols = 0, fireRows = 0;
  Rect pit;                          // the ring of stones
  Rect rv;                           // the camper
  std::array<float, SEATS> seatX{};  // ground point of each seat
  std::array<float, SEATS> seatY{};
  std::vector<Figure> props;
  std::vector<Figure> emptySeat;  // one, or none: nothing is drawn there
  std::vector<Bulb> bulbs;
  std::vector<Rock> rocks;
  std::vector<Figure> heroes;

  const Figure* hero(const std::string& name) const;
};

// Reads the two files' text into `out`. False, with the reason in `error`,
// for a malformed or missing line; `out` is then unchanged.
bool parse(const std::string& camp, const std::string& heroes, Layout& out,
           std::string& error);

}  // namespace Camp
