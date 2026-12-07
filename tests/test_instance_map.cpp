#undef NDEBUG
// The first instance as the engine loads it (assets/maps/instance0.tmx, from
// tools/maps/generate_instance.py; design in docs/design/INSTANCE_0.md):
// packs stand together, the pylons hold the gate shut, the gate is a wall
// until its door opens, and the yard's pillars block line of sight.

#include <cassert>
#include <cmath>
#include <iostream>
#include <map>
#include <set>

#include "ArenaData.h"
#include "CollisionSystem.h"
#include "Logger.h"
#include "TiledMap.h"

using Arena::InstanceMob;

int main() {
  Logger::init();
  TiledMap map;
  const bool loaded = map.load("assets/maps/instance0.tmx");
  std::cout << "loaded " << loaded << ", " << map.getEnemySpawns().size()
            << " spawns\n";
  assert(loaded);
  const float required = map.getMapFloat("forces_required", 0.0f);
  assert(required > 0.0f);

  std::map<int, std::vector<const EnemySpawn*>> packs;
  std::map<InstanceMob, int> kinds;
  int forces = 0, pylons = 0;
  std::set<int> pulls;
  for (const EnemySpawn& s : map.getEnemySpawns()) {
    if (s.mob == InstanceMob::None) continue;
    assert(s.pack >= 0);
    packs[s.pack].push_back(&s);
    kinds[s.mob]++;
    forces += s.forces;
    if (s.pull > 0) pulls.insert(s.pull);
    if (s.mob == InstanceMob::Pylon) {
      pylons++;
      assert(s.gate == 0);  // the pylons hold the yard's gate
    }
  }
  std::cout << packs.size() << " packs, " << pylons << " pylons, forces "
            << forces << " of " << required << " required\n";
  assert(pylons == 4);
  assert(packs.size() >= 10);
  assert(pulls.size() >= 5);
  // Every kind of yard trash is in it.
  for (InstanceMob m : {InstanceMob::Thug, InstanceMob::Enforcer,
                        InstanceMob::Hexer, InstanceMob::Hulk,
                        InstanceMob::Ringleader}) {
    assert(kinds[m] > 0);
  }
  // Only segment 1 is built; required counts the whole instance. The yard
  // holds more than the 43% the first boss gate asks for (slack, as in M+).
  assert(forces > 0.43f * required);

  // A pack stands together (within 12 m of its first mob), so tagging one
  // brings the lot. A pylon stands apart, guarded by its pack.
  for (const auto& [pack, mobs] : packs) {
    const EnemySpawn* anchor = nullptr;
    for (const EnemySpawn* s : mobs) {
      if (s->mob != InstanceMob::Pylon && !anchor) anchor = s;
    }
    assert(anchor);
    for (const EnemySpawn* s : mobs) {
      if (s->mob == InstanceMob::Pylon) continue;
      const float d = std::hypot(s->x - anchor->x, s->y - anchor->y);
      assert(d < 12.0f * 55.0f);
    }
  }

  // The gate: a wall while door 0 is shut, open floor once the pylons die.
  CollisionSystem solid(map.getCollisionShapes(), &map.terrain());
  int doors = 0;
  for (const CollisionShape& shape : map.getCollisionShapes()) {
    if (CollisionSystem::doorOf(shape) != 0) continue;
    doors++;
    const float cx = shape.aabb.x + shape.aabb.width * 0.5f;
    const float cy = shape.aabb.y + shape.aabb.height * 0.5f;
    solid.setDoorsOpen(0);
    assert(!solid.isPositionValid(cx, cy, 16.0f));
    solid.setDoorsOpen(1);
    assert(solid.isPositionValid(cx, cy, 16.0f) ||
           map.terrain().blockedAt(cx, cy));
  }
  assert(doors >= 1);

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
