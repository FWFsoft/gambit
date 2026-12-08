#pragma once

// Navigation for the CPU crew, on Recast & Detour (recastnavigation):
//
//   - a navmesh baked from the map (terrain, the ship's solid hull, the edge
//     of the world), rebuilt when what is solid changes (the ship's tier);
//   - a DetourCrowd with one agent per hero, so CPU heroes walking to nearby
//     spots spread out and flow around each other instead of queueing on one
//     line (playtest: "they follow you in single file").
//
// The server stays authoritative. Each tick the agents are put where the
// heroes really are, the crowd works out where each CPU wants to go, and
// the CPU sends that direction as its stick input like any player. Heroes
// with no move target (humans, a CPU standing still) are agents too, so the
// others steer around them.
//
// The game is 2D: world (x, y) is Recast's (x, 0, y), on one flat floor.

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

class CollisionSystem;
class dtNavMesh;
class dtNavMeshQuery;
class dtCrowd;
class dtQueryFilter;

class CrewNav {
public:
  // The world is the diamond |x|/(worldW/2) + |y|/(worldH/2) <= 1.
  CrewNav(const CollisionSystem *collision, float worldW, float worldH);
  ~CrewNav();
  CrewNav(const CrewNav &) = delete;
  CrewNav &operator=(const CrewNav &) = delete;

  // Bake only the square of half-size `radius` around (x, y): where the
  // crew can go this match. Nothing is baked before the first call.
  void setFocus(float x, float y, float radius);
  // Rebuilds the navmesh if what is solid changed since the last bake.
  // Cheap to call every tick (checks every second). False if the bake failed.
  bool refresh(float dtMs);
  bool ready() const { return navMesh != nullptr; }

  // Can a hero stand here (on the navmesh, near enough)?
  bool walkable(float x, float y) const;
  // The nearest point on the navmesh within `reach`; false if none.
  bool snap(float x, float y, float reach, float &outX, float &outY) const;
  // Walking distance along the navmesh (straight-line if no path).
  float pathLength(float x0, float y0, float x1, float y1) const;

  // Agents: one per living hero. `speed` in world px per second.
  void syncAgent(uint32_t id, float x, float y, float vx, float vy,
                 float speed);
  void dropAgentsExcept(const std::vector<uint32_t> &keep);
  // A move target for a CPU (re-requested only when it moved). Clear it to
  // stand still (the others still steer around the agent).
  void setTarget(uint32_t id, float x, float y);
  void clearTarget(uint32_t id);
  void update(float dtMs);
  // The crowd's wanted velocity for the agent (px/s), after avoidance.
  bool velocity(uint32_t id, float &vx, float &vy) const;
  // The agent's straight path corners toward its target (debug drawing).
  std::vector<std::pair<float, float>> corners(uint32_t id) const;

  // Every navmesh polygon's outline (debug drawing).
  std::vector<std::vector<std::pair<float, float>>> polygons() const;
  int polyCount() const { return polys; }
  float bakeMs() const { return lastBakeMs; }

private:
  bool bake();
  uint64_t solidSignature() const;

  const CollisionSystem *collision;
  float worldW, worldH;
  dtNavMesh *navMesh = nullptr;
  dtNavMeshQuery *query = nullptr;
  dtCrowd *crowd = nullptr;
  std::unique_ptr<dtQueryFilter> filter;
  uint64_t signature = 0;
  float checkMs = 0.0f;
  int polys = 0;
  float lastBakeMs = 0.0f;
  float focusX = 0.0f, focusY = 0.0f, focusR = 0.0f;

  struct Agent {
    int index = -1;
    bool hasTarget = false;
    float tx = 0.0f, ty = 0.0f;
  };
  std::unordered_map<uint32_t, Agent> agents;
};
