#pragma once

// Where everything stands in the camp behind the home screen, read from two
// text files: assets/home/camp.txt (written by tools/home/camp/bake.py) and
// assets/home/heroes.txt (written by hand, one line per hero's picture).
// Places are in a 1920 x 1080 picture. No window needed, so it is tested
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

struct Bulb {
  float x, y, size;
};

// A hero's picture at the fire: assets/home/heroes/<name>.png, its middle at
// x and its lowest point at y, `height` tall.
struct HeroPicture {
  std::string name;
  float x = 0, y = 0, height = 0;
  // The dark where they touch the ground: middle, half its width and height.
  float shadowX = 0, shadowY = 0, shadowW = 0, shadowH = 0;
};

struct Layout {
  Rect fire;  // the flame's picture
  int fireCols = 0, fireRows = 0;
  Rect seats;                        // the part of the camp seats_*.jpg covers
  Rect stones;                       // the ring round the fire (stones.png)
  std::array<float, SEATS> seatX{};  // ground point of each seat
  std::array<float, SEATS> seatY{};
  std::vector<Bulb> bulbs;
  std::vector<HeroPicture> heroes;

  const HeroPicture* hero(const std::string& name) const;
};

// Where the top of a hero's shadow falls, from its feet: away from the fire
// along the ground, longer than the hero because the fire is low.
struct Lean {
  float x = 0, y = 0;
};
Lean shadowLean(const Layout& layout, const HeroPicture& hero);

// The shadow of someone behind the fire on the side of the camper: their
// picture, larger and further out from the fire.
Rect wallShadow(const Layout& layout, const HeroPicture& hero, float width);
constexpr float WALL_FOOT = 800.0f;  // below this the camper's side has ended

// Reads the two files' text into `out`. False, with the reason in `error`,
// for a malformed or missing line.
bool parse(const std::string& camp, const std::string& heroes, Layout& out,
           std::string& error);

}  // namespace Camp
