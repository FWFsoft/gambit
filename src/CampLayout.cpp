#include "CampLayout.h"

#include <cassert>
#include <sstream>

namespace Camp {

int seatOf(Arena::Archetype role) {
  for (int i = 0; i < SEATS; i++) {
    if (SEAT_ROLES[i] == role) return i;
  }
  assert(false && "every role has a seat");
  return 0;
}

const Figure* Layout::hero(const std::string& name) const {
  for (const Figure& h : heroes) {
    if (h.name == name) return &h;
  }
  return nullptr;
}

namespace {

using Words = std::istringstream;

// Calls `line(words, first)` for each line that is not blank or a comment;
// stops and says so at the first it refuses.
template <typename Fn>
bool eachLine(const std::string& text, std::string& error, Fn line) {
  std::istringstream in(text);
  std::string row;
  while (std::getline(in, row)) {
    Words words(row);
    std::string first;
    if (!(words >> first) || first[0] == '#') continue;
    std::string rest;
    if (!line(words, first) || (words.clear(), words >> rest)) {
      error = "bad line: " + row.substr(0, 80);
      return false;
    }
  }
  return true;
}

bool read(Words& in, Rect& r) {
  return in >> r.x >> r.y >> r.w >> r.h && r.w > 0 && r.h > 0;
}

// One of the lines under a figure's name.
bool readFigureLine(Words& in, const std::string& word, Figure& f) {
  if (word == "at") return static_cast<bool>(in >> f.x >> f.y);
  if (word == "size") {
    return in >> f.width >> f.height && f.width > 0 && f.height > 0;
  }
  if (word == "thick") return in >> f.thick && f.thick > 0;
  if (word == "firelight") return static_cast<bool>(in >> f.firelight);
  if (word == "leaning") {
    f.leaning = true;
    return true;
  }
  if (word == "glow") {
    return in >> f.glowX >> f.glowY >> f.glowSize >> f.glowWide >> f.glow.r >>
               f.glow.g >> f.glow.b &&
           f.glowSize > 0;
  }
  if (word == "floor") {
    return static_cast<bool>(in >> f.floorX >> f.floorY >> f.floor.r >>
                             f.floor.g >> f.floor.b);
  }
  if (word == "ground") {
    for (float& g : f.ground) {
      if (!(in >> g) || g <= 0.0f || g > 1.0f) return false;
    }
    return true;
  }
  return false;
}

bool complete(const std::vector<Figure>& figures, std::string& error) {
  for (const Figure& f : figures) {
    if (f.width > 0 && f.thick > 0 && f.ground[0] > 0) continue;
    error = f.name + " needs size, thick and ground lines";
    return false;
  }
  return true;
}

}  // namespace

bool parse(const std::string& camp, const std::string& heroes, Layout& out,
           std::string& error) {
  Layout made;
  int seatsRead = 0;
  Figure* open = nullptr;  // the figure whose lines are being read
  auto begin = [&](Words& in, std::vector<Figure>& list, const char* folder) {
    Figure f;
    if (!(in >> f.name)) return false;
    f.file = folder + f.name;
    list.push_back(std::move(f));
    open = &list.back();
    return true;
  };
  const bool campOk =
      eachLine(camp, error, [&](Words& in, const std::string& w) {
        if (w == "prop") return begin(in, made.props, "");
        if (w == "seat") {
          return made.emptySeat.empty() && begin(in, made.emptySeat, "");
        }
        if (w == "fire") {
          return static_cast<bool>(in >> made.fireX >> made.fireY >>
                                   made.fireGround);
        }
        if (w == "drawings") {
          return in >> made.fireCols >> made.fireRows && made.fireCols > 0 &&
                 made.fireRows > 0;
        }
        if (w == "pit") return read(in, made.pit);
        if (w == "rv") return read(in, made.rv);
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
          if (!(in >> b.x >> b.y)) return false;
          made.bulbs.push_back(b);
          return true;
        }
        if (w == "rock") {
          Rock r{};
          if (!(in >> r.x >> r.y >> r.w >> r.h)) return false;
          made.rocks.push_back(r);
          return true;
        }
        return open && readFigureLine(in, w, *open);
      });
  if (!campOk) return false;
  if (made.fireGround <= 0 || made.fireCols == 0 || made.pit.w <= 0 ||
      made.rv.w <= 0 || seatsRead != SEATS) {
    error = "camp.txt needs fire, drawings, pit, rv and a spot for every role";
    return false;
  }
  open = nullptr;
  const bool heroesOk =
      eachLine(heroes, error, [&](Words& in, const std::string& w) {
        if (w != "hero") return open && readFigureLine(in, w, *open);
        if (!begin(in, made.heroes, "heroes/")) return false;
        return made.hero(open->name) == open;  // not a second time
      });
  if (!heroesOk) return false;
  if (!complete(made.props, error) || !complete(made.emptySeat, error) ||
      !complete(made.heroes, error)) {
    return false;
  }
  out = std::move(made);
  return true;
}

}  // namespace Camp
