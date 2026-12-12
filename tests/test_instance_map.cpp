#undef NDEBUG
// The first instance as the engine loads it (assets/maps/instance0.tmx, from
// tools/maps/generate_instance.py --segments 1,2,3; design in
// docs/design/INSTANCE_0.md): all three segments, the 15 planned pulls and
// three bosses; packs stand together, the pylons, the bosses and the
// Colossus hold the four doors shut, each door is a wall until its gate
// group dies, and the yard's pillars block line of sight.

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
  std::map<InstanceMob, const EnemySpawn*> bosses;
  int forces = 0, pylons = 0;
  std::set<int> pulls, gates;
  for (const EnemySpawn& s : map.getEnemySpawns()) {
    if (s.mob == InstanceMob::None) continue;
    assert(s.pack >= 0);
    packs[s.pack].push_back(&s);
    kinds[s.mob]++;
    forces += s.forces;
    if (s.pull > 0) pulls.insert(s.pull);
    if (s.gate >= 0) gates.insert(s.gate);
    if (s.mob == InstanceMob::Pylon) {
      pylons++;
      assert(s.gate == 0);  // the pylons hold the yard's gate
    }
    if (s.mob == InstanceMob::Colossus) assert(s.gate == 3);  // the gate room's
    if (s.mob == InstanceMob::IronJuggernaut ||
        s.mob == InstanceMob::BroodOverlord ||
        s.mob == InstanceMob::AltarFiend) {
      assert(!bosses.count(s.mob));
      bosses[s.mob] = &s;
    }
  }
  std::cout << packs.size() << " packs, " << pylons << " pylons, forces "
            << forces << " of " << required << " required\n";
  assert(pylons == 4);
  assert(packs.size() >= 30);
  // The planned route: 15 pulls, 1 to 15 (tools/maps/instance0_layout.py).
  assert(pulls.size() == 15);
  assert(*pulls.begin() == 1 && *pulls.rbegin() == 15);
  // Every kind of trash of all three segments is in it. (Hatchlings, Coil
  // Spawn and conduits come with their mechanics: eggs, Boss 2, the bind.)
  for (InstanceMob m :
       {InstanceMob::Thug, InstanceMob::Enforcer, InstanceMob::Hexer,
        InstanceMob::Hulk, InstanceMob::Ringleader, InstanceMob::BroodHexer,
        InstanceMob::ChainWarden, InstanceMob::Bleeder, InstanceMob::Cutter,
        InstanceMob::Chosen, InstanceMob::Venomling, InstanceMob::Colossus}) {
    assert(kinds[m] > 0);
  }
  assert(kinds[InstanceMob::Colossus] == 1);
  // Three bosses, one each, on their planned pulls. Each but the last holds
  // its segment's exit door; the last holds none (the run ends in its room).
  assert(bosses.size() == 3);
  assert(bosses[InstanceMob::IronJuggernaut]->pull == 5);
  assert(bosses[InstanceMob::IronJuggernaut]->gate == 1);
  assert(bosses[InstanceMob::BroodOverlord]->pull == 8);
  assert(bosses[InstanceMob::BroodOverlord]->gate == 2);
  assert(bosses[InstanceMob::AltarFiend]->pull == 15);
  assert(bosses[InstanceMob::AltarFiend]->gate == -1);
  assert((gates == std::set<int>{0, 1, 2, 3}));
  // The finish is the last boss's room.
  const float fx = map.getMapFloat("finish_x", 0.0f);
  const float fy = map.getMapFloat("finish_y", 0.0f);
  const float fr = map.getMapFloat("finish_r", 0.0f);
  const EnemySpawn* fiend = bosses[InstanceMob::AltarFiend];
  assert(fr > 0.0f && std::hypot(fiend->x - fx, fiend->y - fy) < fr);
  // The whole instance is built: what it holds covers what it asks for.
  assert(forces >= required);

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

  // The doors: each a wall while it is shut (every other door open), open
  // floor once its gate group dies.
  CollisionSystem solid(map.getCollisionShapes(), &map.terrain());
  std::set<int> doors;
  for (const CollisionShape& shape : map.getCollisionShapes()) {
    const int door = CollisionSystem::doorOf(shape);
    if (door < 0) continue;
    assert(!doors.count(door));
    doors.insert(door);
    const float cx = shape.aabb.x + shape.aabb.width * 0.5f;
    const float cy = shape.aabb.y + shape.aabb.height * 0.5f;
    solid.setDoorsOpen(static_cast<uint8_t>(0xFF & ~(1u << door)));
    assert(!solid.isPositionValid(cx, cy, 16.0f));
    solid.setDoorsOpen(0xFF);
    assert(solid.isPositionValid(cx, cy, 16.0f));
  }
  assert((doors == std::set<int>{0, 1, 2, 3}));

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
