#include "CampLayout.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <sstream>

namespace Camp {

int seatOf(Arena::Archetype role) {
  for (int i = 0; i < SEATS; i++) {
    if (SEAT_ROLES[i] == role) return i;
  }
  assert(false && "every role has a seat");
  return 0;
}

const HeroPicture* Layout::hero(const std::string& name) const {
  for (const HeroPicture& h : heroes) {
    if (h.name == name) return &h;
  }
  return nullptr;
}

Lean shadowLean(const Layout& layout, const HeroPicture& hero) {
  // Pixels in a metre at the fire: across the picture, and into it.
  constexpr float ACROSS = 200.0f, INTO = 36.0f;
  constexpr float LENGTH = 1.15f;  // of the hero's height
  // Drawn steeper than the ground really lies, or a shadow would be a sliver
  // hidden behind the hero who casts it.
  constexpr float STEEP = 0.45f;
  constexpr float LEAST_DEPTH = 0.13f;  // of the hero's height
  const float fireX = layout.fire.x + layout.fire.w * 0.5f;
  const float fireY = layout.stones.y + layout.stones.h * 0.6f;
  const float across = (hero.x - fireX) / ACROSS;
  const float into = (fireY - hero.y) / INTO;
  const float distance = std::max(std::hypot(across, into), 0.01f);
  Lean lean;
  lean.x = across / distance * LENGTH * hero.height;
  lean.y = -into / distance * LENGTH * hero.height * STEEP;
  // The fire is nearer the camera than every seat, so a shadow never comes
  // toward it.
  lean.y = std::min(lean.y, -LEAST_DEPTH * hero.height);
  return lean;
}

Rect wallShadow(const Layout& layout, const HeroPicture& hero, float width) {
  constexpr float OUTWARD = 1.42f, LARGER = 1.22f;
  const float fireX = layout.fire.x + layout.fire.w * 0.5f;
  const float middle = fireX + (hero.x - fireX) * OUTWARD;
  Rect r;
  r.w = width * LARGER;
  r.h = hero.height * LARGER;
  r.x = middle - r.w * 0.5f;
  r.y = WALL_FOOT + 12.0f - r.h;
  return r;
}

namespace {

// Calls `line(stream, word)` for each line that is not blank or a comment;
// stops and says so at the first it refuses.
template <typename Fn>
bool eachLine(const std::string& text, std::string& error, Fn line) {
  std::istringstream in(text);
  std::string row;
  while (std::getline(in, row)) {
    std::istringstream words(row);
    std::string word;
    if (!(words >> word) || word[0] == '#') continue;
    if (!line(words, word)) {
      error = "bad line: " + row;
      return false;
    }
  }
  return true;
}

}  // namespace

bool parse(const std::string& camp, const std::string& heroes, Layout& out,
           std::string& error) {
  Layout made;
  int seatsRead = 0;
  const bool campOk =
      eachLine(camp, error, [&](std::istringstream& in, const std::string& w) {
        if (w == "fire") {
          Rect& r = made.fire;
          return static_cast<bool>(in >> r.x >> r.y >> r.w >> r.h >>
                                   made.fireCols >> made.fireRows) &&
                 made.fireCols > 0 && made.fireRows > 0;
        }
        if (w == "seats" || w == "stones") {
          float x1 = 0, y1 = 0;
          Rect& r = w == "seats" ? made.seats : made.stones;
          if (!(in >> r.x >> r.y >> x1 >> y1)) return false;
          r.w = x1 - r.x;
          r.h = y1 - r.y;
          return r.w > 0 && r.h > 0;
        }
        if (w == "spot") {
          std::string role;
          float x = 0, y = 0;
          if (!(in >> role >> x >> y)) return false;
          for (int i = 0; i < SEATS; i++) {
            if (role != Arena::archetypeName(SEAT_ROLES[i])) continue;
            made.seatX[i] = x;
            made.seatY[i] = y;
            seatsRead++;
            return true;
          }
          return false;
        }
        if (w == "bulb") {
          Bulb b{};
          if (!(in >> b.x >> b.y >> b.size)) return false;
          made.bulbs.push_back(b);
          return true;
        }
        return false;
      });
  if (!campOk) return false;
  if (made.fireCols == 0 || made.seats.w <= 0 || made.stones.w <= 0 ||
      seatsRead != SEATS) {
    error = "camp.txt needs fire, seats, stones and a spot for every role";
    return false;
  }
  const bool heroesOk = eachLine(
      heroes, error, [&](std::istringstream& in, const std::string& w) {
        HeroPicture h;
        h.name = w;
        if (!(in >> h.x >> h.y >> h.height >> h.shadowX >> h.shadowY >>
              h.shadowW >> h.shadowH) ||
            h.height <= 0 || made.hero(w)) {
          return false;
        }
        made.heroes.push_back(h);
        return true;
      });
  if (!heroesOk) return false;
  out = std::move(made);
  return true;
}

}  // namespace Camp
