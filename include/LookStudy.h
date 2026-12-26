#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "TerrainGrid.h"

// Look ideas for Instance 0, off by default. The rooms map
// (assets/maps/instance0_rooms.tmx) turns its own set on; any other map needs
// GAMBIT_LOOK, so one build draws both:
//   GAMBIT_LOOK=floor,story,dress,air ./build/Client --embedded --instance
// Unset, the game draws exactly as before. Looks only: nothing here touches
// collision, spawns or the map file.
namespace LookStudy {

// What the loaded map asks for. Call once the map is known and before
// anything draws: the answers below are read once and kept.
inline std::string mapLook;
inline void useMap(const std::string& path) {
  mapLook = path.find("instance0_rooms") != std::string::npos
                ? "rooms,value,floor,story,air"
                : "";
}
inline bool on(const char* name) {
  const char* v = std::getenv("GAMBIT_LOOK");
  return std::strstr(v ? v : mapLook.c_str(), name) != nullptr;
}
// Screenshots only: GAMBIT_START_AT moves the ship with the crew, so a yard
// shot would show a wreck that is not there in play.
inline bool hideShip() {
  static const bool hide = std::getenv("GAMBIT_HIDE_SHIP") != nullptr;
  return hide;
}

// "value": the floor steps back and the bodies step forward, so the crew is
// brighter than the ground beside it (ART_DIRECTION.md). GAMBIT_VALUE=
// "floor,pool,sight,hero,enemy" overrides the numbers while tuning.
struct Value {
  float floor = 0.55f;  // times the floor's base values
  float pool = 0.35f;   // times the light each hero carries
  float sight = 0.60f;  // times the wide light over what the crew can see
  float hero = 0.55f;   // light added to a hero's own colours (ink stays black)
  float enemy = 0.25f;
};
inline const Value& value() {
  static const Value v = [] {
    Value r;
    if (!on("value")) return Value{1.0f, 1.0f, 1.0f, 0.0f, 0.0f};
    if (const char* e = std::getenv("GAMBIT_VALUE")) {
      std::sscanf(e, "%f,%f,%f,%f,%f", &r.floor, &r.pool, &r.sight, &r.hero, &r.enemy);
    }
    return r;
  }();
  return v;
}

// "ground": zones and cones lie on the floor in the camera's 2:1 perspective.
// DRAWING ONLY: the server still hits a circle flat to the screen, so the
// warning is shorter up and down than the real hit. Never ship it without
// changing the hit tests with it.
inline bool ground() {
  static const bool g = on("ground");
  return g;
}
constexpr float GROUND_SQUASH = 0.5f;
// A direction on screen, as an angle on the ground before the squash.
inline float groundAngle(float screenAngle) {
  if (!ground()) return screenAngle;
  return std::atan2(std::sin(screenAngle) / GROUND_SQUASH, std::cos(screenAngle));
}

inline float hash(uint32_t n) {
  n = (n ^ 61u) ^ (n >> 16);
  n *= 9u;
  n ^= n >> 4;
  n *= 0x27d4eb2du;
  n ^= n >> 15;
  return static_cast<float>(n & 0xffffffu) / 16777216.0f;
}

// Layout metres (tools/maps/instance0_layout.py) to world pixels.
constexpr float METRE = 55.0f;
constexpr float CRASH_X = -8772.5f, CRASH_Y = -8800.0f;
inline float wx(float m) { return CRASH_X + m * METRE; }
inline float wy(float m) { return CRASH_Y + m * METRE; }

// Marks on the ground, drawn by the floor shader. Sizes are in metres on the
// ground, which the camera squashes 2:1.
enum Mark { Scorch = 1, Trench = 2, Drag = 3, Oil = 4, Crest = 5, Gouge = 6, Channel = 7 };
struct Decal {
  float a[4];  // world x, world y, mark, seed
  float b[4];  // direction on the ground (unit), half length, half width
};
constexpr int MAX_DECALS = 40;

inline std::vector<Decal> decals() {
  std::vector<Decal> out;
  auto spot = [&](Mark m, float x, float y, float r) {
    out.push_back({{wx(x), wy(y), float(m), float(out.size()) * 7.3f},
                   {1.0f, 0.0f, r * METRE, r * METRE}});
  };
  auto line = [&](Mark m, float x0, float y0, float x1, float y1, float half) {
    float dx = x1 - x0, dy = (y1 - y0) * 2.0f;
    float len = std::sqrt(dx * dx + dy * dy);
    out.push_back({{wx((x0 + x1) * 0.5f), wy((y0 + y1) * 0.5f), float(m),
                    float(out.size()) * 7.3f},
                   {dx / len, dy / len, len * 0.5f * METRE, half * METRE}});
  };
  if (on("rooms")) {
    auto at = [](float u, float v, float& x, float& y) { x = u + v; y = (u - v) / 2; };
    auto run = [&](Mark m, float u0, float v0, float u1, float v1, float half) {
      float a, b, c, d;
      at(u0, v0, a, b);
      at(u1, v1, c, d);
      line(m, a, b, c, d, half);
    };
    auto put = [&](Mark m, float u, float v, float r) {
      float a, b;
      at(u, v, a, b);
      spot(m, a, b, r);
    };
    spot(Scorch, 0, 0, 12.0f);
    spot(Oil, 6, 3, 2.4f);
    // What they cut off the ship: across the hall, to the altar room.
    run(Drag, 14, 14, 16, 30, 0.8f);
    run(Drag, 16, 29, 66, 50, 0.8f);
    run(Drag, 65, 49, 80, 90, 0.8f);
    run(Drag, 80, 89, 88, 108, 0.8f);
    run(Drag, 60, 48, 84, 28, 0.6f);
    put(Crest, 52, 12, 3.4f);
    put(Crest, -12, 70, 3.4f);
    put(Crest, -4, 104, 3.0f);
    put(Crest, 36, 112, 3.0f);
    put(Crest, 50, 58, 7.0f);
    spot(Crest, 212, -5, 6.0f);
    spot(Gouge, 205, -2, 3.0f);
    run(Gouge, 116, 128, 113, 116, 1.5f);
    run(Gouge, 118, 126, 108, 110, 1.2f);
    // The vault: one straight line of fire, down the way to the god.
    run(Channel, 484, -256, 484, -146, 0.42f);
    put(Crest, 484, -152, 9.0f);
    put(Crest, 387, -272, 9.0f);
    return out;
  }
  // The crash: she came in from the north-east, nose first, and ploughed to
  // a stop. Her engines still point back along the trench.
  line(Trench, 23, -9.5f, -4, 0.8f, 2.6f);
  spot(Scorch, 0, 0, 10.0f);
  spot(Scorch, 11, -5, 5.0f);
  spot(Oil, 5.5f, 3.2f, 2.4f);
  spot(Oil, -5, 4.0f, 1.6f);
  spot(Scorch, 13, -7, 2.6f);
  // What the cult cut off her, dragged out through the gap to the yard.
  line(Drag, 5, 1.5f, 24, 0.5f, 0.8f);
  line(Drag, 23, 0.5f, 47, -0.8f, 0.8f);
  line(Drag, 46, -0.8f, 66, -5, 0.8f);
  line(Drag, 6, -1.5f, 27, -1.2f, 0.6f);
  line(Drag, 26, -1.2f, 58, 4, 0.6f);
  line(Drag, 65, -5, 104, 2, 0.8f);
  line(Drag, 103, 2, 160, -5, 0.8f);
  line(Drag, 159, -5, 200, -5, 0.8f);
  // The shrine floor she came down on: their mark, under her.
  spot(Crest, 1.0f, 3.4f, 6.5f);
  // The yard: whose ground this is, and what they do on it.
  spot(Crest, 52, -1, 3.0f);
  spot(Crest, 74, 9, 3.4f);
  spot(Crest, 160, -5, 3.0f);
  spot(Oil, 69, 5, 1.8f);
  spot(Oil, 80, 7, 1.3f);
  spot(Scorch, 63, 12, 2.4f);
  spot(Oil, 100, 9, 2.2f);
  spot(Scorch, 112, 2, 3.0f);
  spot(Oil, 138, -2, 2.0f);
  // Boss 1: the Juggernaut's own ground, worn between its three heaps.
  spot(Crest, 208, -5, 6.5f);
  line(Gouge, 206, -3, 208, 4, 1.4f);
  line(Gouge, 205, -6, 199, -10, 1.4f);
  line(Gouge, 211, -6, 217, -10, 1.4f);
  line(Gouge, 190, 2, 201, -2, 1.1f);
  line(Gouge, 214, 1, 226, 5, 1.1f);
  spot(Scorch, 194, -14, 3.2f);
  spot(Scorch, 222, 3, 2.8f);
  spot(Oil, 203, 2, 1.8f);
  spot(Oil, 213, -11, 2.2f);
  return out;
}

// The map's props plus sprites the game already ships and never places here.
inline std::vector<MapProp> dress(const std::vector<MapProp>& from,
                                  const TerrainGrid& grid) {
  std::vector<MapProp> out = from;
  auto put = [&](const char* kind, float x, float y, float scale, uint32_t s) {
    MapProp p;
    p.kind = kind;
    p.x = x;
    p.y = y;
    p.scale = scale;
    p.variant = static_cast<int>(hash(s) * 4.0f);
    out.push_back(p);
  };
  if (on("rooms")) return out;  // the map brings its own
  if (on("dress"))
  // Broken rock along the foot of every wall, standing on the wall's own
  // tiles: the walkable floor stays clear.
  for (int ty = 1; ty < grid.height() - 1; ty++) {
    for (int tx = 1; tx < grid.width() - 1; tx++) {
      if (!grid.blockedTile(tx, ty)) continue;
      const bool south = !grid.blockedTile(tx + 1, ty) || !grid.blockedTile(tx, ty + 1);
      const bool north = !grid.blockedTile(tx - 1, ty) || !grid.blockedTile(tx, ty - 1);
      if (!south && !north) continue;
      const uint32_t s = static_cast<uint32_t>(ty * 4099 + tx);
      if (hash(s) > (south ? 0.42f : 0.24f)) continue;
      float x, y;
      grid.cornerToWorld(tx + 0.5f, ty + 0.5f, x, y);
      // Tall behind the floor, low in front of it, so nothing hides a hero.
      const float scale = south ? 0.7f + 0.7f * hash(s + 7u) : 0.45f + 0.25f * hash(s + 7u);
      put(south && hash(s + 9u) > 0.86f ? "ruin" : "cliff_rock", x, y, scale, s);
    }
  }
  // Her own light: a neutral dark round the crash, so her fires carry it.
  if (on("air")) {
    put("ambient", wx(0), wy(0), 40.0f, 1u);
    out.back().variant = 3;
    out.back().tall = 0.55f;
  }
  if (!on("dress")) return out;
  auto scatter = [&](float mx, float my, float reach, int n, float inner, uint32_t s0) {
    for (int i = 0; i < n; i++) {
      const uint32_t s = s0 + static_cast<uint32_t>(i) * 131u;
      const float a = hash(s) * 6.2831853f;
      const float d = inner + (reach - inner) * hash(s + 1u);
      const float x = wx(mx + std::cos(a) * d), y = wy(my + std::sin(a) * d * 0.8f);
      if (grid.blockedAt(x, y)) continue;
      // Never in the lane the crew walks.
      const float lx = (x - CRASH_X) / METRE, ly = (y - CRASH_Y) / METRE;
      if (lx > 2.0f && lx < 60.0f && std::fabs(ly) < 4.5f) continue;
      put("debris", x, y, 0.5f + 0.35f * hash(s + 2u), s);
    }
  };
  // The wreck's own debris, thickest beside the trench behind her.
  scatter(0, 0, 19, 26, 7.5f, 1000u);
  scatter(13, -8, 8, 16, 2.5f, 5000u);
  // Dropped on the way out, and sorted into piles in the yard.
  scatter(34, 0, 5, 5, 4.0f, 9000u);
  scatter(64, -16, 4, 8, 0.5f, 13000u);
  scatter(78, 14, 4, 8, 0.5f, 17000u);
  scatter(120, 14, 5, 9, 0.5f, 21000u);
  scatter(150, -14, 4, 8, 0.5f, 25000u);
  scatter(208, -5, 25, 26, 19.0f, 29000u);
  return out;
}

}  // namespace LookStudy
