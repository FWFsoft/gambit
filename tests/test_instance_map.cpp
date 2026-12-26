#undef NDEBUG
// The first instance as the engine loads it (assets/maps/instance0_rooms.tmx, from
// tools/maps/generate_instance.py; design in docs/design/INSTANCE_0.md and
// INSTANCE_0_PACKS.md): all three segments, the 15 planned pulls and three
// bosses; packs stand together, the pylons hold the den door shut, each
// door is a wall until its gate dies, a hero can walk from the crash site
// to the boss 3 room one door at a time, and the yard's pillars block line
// of sight.

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <map>
#include <queue>
#include <set>
#include <vector>

#include "ArenaData.h"
#include "MapSelectionState.h"
#include "CollisionSystem.h"
#include "Logger.h"
#include "TiledMap.h"

using Arena::InstanceMob;

int main() {
  Logger::init();
  TiledMap map;
  const bool loaded = map.load(INSTANCE_MAP);
  std::cout << "loaded " << loaded << ", " << map.getEnemySpawns().size()
            << " spawns\n";
  assert(loaded);
  const float required = map.getMapFloat("forces_required", 0.0f);
  assert(required > 0.0f);

  std::map<int, std::vector<const EnemySpawn*>> packs;
  std::map<InstanceMob, int> kinds;
  std::map<InstanceMob, const EnemySpawn*> bosses;
  const EnemySpawn* colossus = nullptr;
  int forces = 0, pylons = 0, conduits = 0;
  std::set<int> pulls;
  for (const EnemySpawn& s : map.getEnemySpawns()) {
    if (s.mob == InstanceMob::None) continue;
    assert(s.pack >= 0);
    kinds[s.mob]++;
    forces += s.forces;
    if (s.pull > 0) pulls.insert(s.pull);
    if (s.mob == InstanceMob::IronJuggernaut ||
        s.mob == InstanceMob::BroodOverlord ||
        s.mob == InstanceMob::AltarFiend) {
      assert(!bosses.count(s.mob));
      bosses[s.mob] = &s;
      continue;  // a boss stands alone in its room
    }
    packs[s.pack].push_back(&s);
    if (s.mob == InstanceMob::Hatchling) assert(s.forces == 0);  // eggs
    if (s.mob == InstanceMob::Conduit) {
      conduits++;
      assert(s.gate == -1);  // the Colossus holds the door, not its conduits
    } else if (s.mob == InstanceMob::Pylon) {
      pylons++;
      assert(s.gate == 0);  // the pylons hold the den door
    } else if (s.mob == InstanceMob::Colossus) {
      assert(!colossus);
      colossus = &s;
      assert(s.gate == 3);  // the mini-boss holds the gate room's exit
    } else {
      assert(s.gate == -1);  // trash holds no door
    }
  }
  std::cout << packs.size() << " packs, " << pylons << " pylons, "
            << bosses.size() << " bosses, " << pulls.size()
            << " planned pulls, forces " << forces << " of " << required
            << " required\n";
  assert(pylons == 4);
  assert(conduits == 4);  // the Slag Colossus's binding
  assert(packs.size() == 40);  // INSTANCE_0_PACKS.md: every pack, skips too
  // The planned route: pulls 1 to 15, nothing else.
  assert(pulls.size() == 15);
  assert(*pulls.begin() == 1 && *pulls.rbegin() == 15);
  // Three bosses on their planned pulls; the first two hold their exits,
  // the last holds none (the run finishes in its room).
  assert(bosses.size() == 3);
  assert(bosses[InstanceMob::IronJuggernaut]->pull == 5);
  assert(bosses[InstanceMob::IronJuggernaut]->gate == 1);
  assert(bosses[InstanceMob::BroodOverlord]->pull == 8);
  assert(bosses[InstanceMob::BroodOverlord]->gate == 2);
  assert(bosses[InstanceMob::AltarFiend]->pull == 15);
  assert(bosses[InstanceMob::AltarFiend]->gate == -1);
  assert(colossus && colossus->pull == 10);
  // Pull 5 (the pack before the first boss) carries an anchor with a
  // telegraphed mechanic, so it lasts: a Yard Hulk (tuning, 2026-12-13).
  {
    bool hulk = false;
    for (const auto& [pack, members] : packs) {
      for (const EnemySpawn* m : members) {
        if (m->pull == 5 && m->mob == InstanceMob::Hulk) hulk = true;
      }
    }
    assert(hulk);
  }
  // The Brood Pens' eggs: 4 + 4 on the route, 6 in the optional room.
  assert(kinds[InstanceMob::Hatchling] == 14);
  // Every kind of trash of all three segments is in it.
  for (InstanceMob m :
       {InstanceMob::Thug, InstanceMob::Enforcer, InstanceMob::Hexer,
        InstanceMob::Hulk, InstanceMob::Ringleader, InstanceMob::BroodHexer,
        InstanceMob::ChainWarden, InstanceMob::Bleeder, InstanceMob::Cutter,
        InstanceMob::Chosen, InstanceMob::Venomling}) {
    assert(kinds[m] > 0);
  }
  // The whole instance is built: it holds more than the run needs (slack
  // for skips, as in M+).
  assert(forces >= required);

  // A pack stands together (within 12 m of its first mob), so tagging one
  // brings the lot. A pylon stands apart, guarded by its pack.
  for (const auto& [pack, mobs] : packs) {
    const EnemySpawn* anchor = nullptr;
    for (const EnemySpawn* s : mobs) {
      if (s->mob != InstanceMob::Pylon && s->mob != InstanceMob::Conduit &&
          !anchor) {
        anchor = s;
      }
    }
    assert(anchor);
    for (const EnemySpawn* s : mobs) {
      if (s->mob == InstanceMob::Pylon || s->mob == InstanceMob::Conduit) {
        continue;
      }
      const float d = std::hypot(s->x - anchor->x, s->y - anchor->y);
      assert(d < 12.0f * 55.0f);
    }
  }

  // Every door: a wall while it is shut, open floor once its gate dies
  // (door 0 the pylons, 1 the Juggernaut, 2 the Overlord, 3 the Colossus).
  CollisionSystem solid(map.getCollisionShapes(), &map.terrain());
  int doors[4] = {};
  for (const CollisionShape& shape : map.getCollisionShapes()) {
    const int n = CollisionSystem::doorOf(shape);
    if (n < 0) continue;
    assert(n < 4);
    doors[n]++;
    const float cx = shape.aabb.x + shape.aabb.width * 0.5f;
    const float cy = shape.aabb.y + shape.aabb.height * 0.5f;
    solid.setDoorsOpen(static_cast<uint8_t>(0xF & ~(1u << n)));
    assert(!solid.isPositionValid(cx, cy, 16.0f));
    solid.setDoorsOpen(static_cast<uint8_t>(1u << n));
    assert(solid.isPositionValid(cx, cy, 16.0f) ||
           map.terrain().blockedAt(cx, cy));
  }
  // A door across a slanted doorway is several boxes with one number.
  for (int n = 0; n < 4; n++) assert(doors[n] >= 1);

  // Nothing stands in a wall: every spawn is on open floor a hero could
  // stand on (a pylon never moves, so one in a wall could never be broken).
  for (const EnemySpawn& s : map.getEnemySpawns()) {
    if (s.mob == InstanceMob::None) continue;
    solid.setDoorsOpen(0xF);
    if (!solid.isPositionValid(s.x, s.y, 16.0f)) {
      std::cout << "in a wall: " << s.name << "\n";
      assert(false);
    }
  }

  // The walk: from the crash site, each door opened in turn lets a hero
  // reach the next room and no further; with all four open, the boss 3
  // room (the finish).
  {
    assert(!map.getPlayerSpawns().empty());
    const float sx = map.getPlayerSpawns()[0].x;
    const float sy = map.getPlayerSpawns()[0].y;
    const float fx = map.getMapFloat("finish_x", 0.0f);
    const float fy = map.getMapFloat("finish_y", 0.0f);
    float x0 = sx, x1 = sx, y0 = sy, y1 = sy;
    for (const EnemySpawn& s : map.getEnemySpawns()) {
      x0 = std::min(x0, s.x), x1 = std::max(x1, s.x);
      y0 = std::min(y0, s.y), y1 = std::max(y1, s.y);
    }
    x0 -= 3000.0f, y0 -= 3000.0f, x1 += 3000.0f, y1 += 3000.0f;
    constexpr float CELL = 50.0f;
    const int w = static_cast<int>((x1 - x0) / CELL) + 1;
    const int h = static_cast<int>((y1 - y0) / CELL) + 1;
    auto cellOf = [&](float x, float y) {
      return static_cast<int>((y - y0) / CELL) * w +
             static_cast<int>((x - x0) / CELL);
    };
    // Is (x, y) within reach of anything the hero can stand on?
    auto reaches = [&](const std::vector<char>& seen, float x, float y) {
      for (int dy = -8; dy <= 8; dy++) {
        for (int dx = -8; dx <= 8; dx++) {
          const float px = x + dx * CELL, py = y + dy * CELL;
          if (px < x0 || px >= x1 || py < y0 || py >= y1) continue;
          if (seen[cellOf(px, py)]) return true;
        }
      }
      return false;
    };
    auto flood = [&](uint8_t open) {
      solid.setDoorsOpen(open);
      std::vector<char> seen(static_cast<size_t>(w) * h, 0);
      std::queue<int> todo;
      todo.push(cellOf(sx, sy));
      seen[cellOf(sx, sy)] = 1;
      while (!todo.empty()) {
        const int c = todo.front();
        todo.pop();
        const int cx = c % w, cy = c / w;
        const int nx[4] = {cx + 1, cx - 1, cx, cx};
        const int ny[4] = {cy, cy, cy + 1, cy - 1};
        for (int k = 0; k < 4; k++) {
          if (nx[k] < 0 || ny[k] < 0 || nx[k] >= w || ny[k] >= h) continue;
          const int n = ny[k] * w + nx[k];
          if (seen[n]) continue;
          const float px = x0 + (nx[k] + 0.5f) * CELL;
          const float py = y0 + (ny[k] + 0.5f) * CELL;
          if (!solid.isPositionValid(px, py, 16.0f)) continue;
          seen[n] = 1;
          todo.push(n);
        }
      }
      return seen;
    };
    const EnemySpawn* b1 = bosses[InstanceMob::IronJuggernaut];
    const EnemySpawn* b2 = bosses[InstanceMob::BroodOverlord];
    struct Step {
      uint8_t open;
      float x, y;   // reachable with these doors open
      float nx, ny;  // and this, beyond the next door, is not
      const char* what;
    };
    const Step steps[] = {
        {0x0, b1->x, b1->y, b1->x, b1->y, "doors shut: the den is sealed"},
        {0x1, b1->x, b1->y, b2->x, b2->y, "den door: boss 1"},
        {0x3, b2->x, b2->y, colossus->x, colossus->y, "boss 1 exit: boss 2"},
        {0x7, colossus->x, colossus->y, fx, fy, "boss 2 exit: the gate room"},
        {0xF, fx, fy, fx, fy, "gate room exit: the boss 3 room"},
    };
    for (const Step& st : steps) {
      const std::vector<char> seen = flood(st.open);
      const bool there = reaches(seen, st.x, st.y);
      const bool beyond = reaches(seen, st.nx, st.ny);
      std::cout << "doors " << int(st.open) << " (" << st.what << "): "
                << (there ? "reached" : "not reached") << ", next "
                << (beyond ? "reached" : "sealed") << "\n";
      if (st.open == 0x0) {
        assert(!there);
      } else if (st.open == 0xF) {
        assert(there);
      } else {
        assert(there && !beyond);
      }
    }
  }

  // Pillars: somewhere in the yard a pillar stands between two open spots
  // (casters need sight; a tank breaks it to pull them in).
  const TerrainGrid& grid = map.terrain();
  int blockedLines = 0;
  for (const auto& [pack, mobs] : packs) {
    const EnemySpawn* s = mobs[0];
    for (int a = 0; a < 16; a++) {
      const float ang = a * 3.14159f / 8.0f;
      const float ex = s->x + std::cos(ang) * 900.0f;
      const float ey = s->y + std::sin(ang) * 900.0f;
      if (grid.blockedAt(ex, ey)) continue;
      bool blocked = false;
      for (int i = 1; i < 45; i++) {
        const float t = i / 45.0f;
        if (grid.blockedAt(s->x + (ex - s->x) * t, s->y + (ey - s->y) * t)) {
          blocked = true;
        }
      }
      blockedLines += blocked;
    }
  }
  std::cout << blockedLines << " sight lines from packs are broken\n";
  assert(blockedLines > 0);
  std::cout << "instance map ok\n";
  return 0;
}
