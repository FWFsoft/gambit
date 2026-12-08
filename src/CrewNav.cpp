#include "CrewNav.h"

#include <DetourCommon.h>
#include <DetourCrowd.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <DetourNavMeshQuery.h>
#include <Recast.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>

#include "ArenaData.h"
#include "CollisionSystem.h"
#include "Logger.h"
#include "TerrainGrid.h"

namespace {

// Recast grid: CELL world px per cell. Small enough to thread the gaps
// between rocks a hero fits through, coarse enough to bake in well under a
// second on the big planet.
constexpr float CELL = 8.0f;
constexpr int MAX_AGENTS = 16;
constexpr float AGENT_RADIUS = Arena::Tuning::PLAYER_RADIUS;
// Extent for finding the polygon under a point (half size, x / up / y).
const float FIND_EXTENT[3] = {64.0f, 4.0f, 64.0f};
constexpr float RETARGET_DISTANCE = 12.0f;

} // namespace

CrewNav::CrewNav(const CollisionSystem *collision, float worldW, float worldH)
    : collision(collision), worldW(worldW), worldH(worldH),
      filter(std::make_unique<dtQueryFilter>()) {
  assert(worldW > 0.0f && worldH > 0.0f);
}

CrewNav::~CrewNav() {
  dtFreeCrowd(crowd);
  dtFreeNavMeshQuery(query);
  dtFreeNavMesh(navMesh);
}

uint64_t CrewNav::solidSignature() const {
  if (!collision)
    return 1;
  uint64_t h = 1469598103934665603ull;
  const auto &shapes = collision->getShapes();
  for (size_t i = 0; i < shapes.size(); i++) {
    h ^= collision->isSolid(shapes[i]) ? (i * 2 + 1) : (i * 2);
    h *= 1099511628211ull;
  }
  return h;
}

void CrewNav::setFocus(float x, float y, float radius) {
  // Moved far enough to matter (a new landing site, a bigger zone): rebake
  // at the next refresh.
  if (std::hypot(x - focusX, y - focusY) > 200.0f ||
      std::abs(radius - focusR) > 200.0f) {
    focusX = x;
    focusY = y;
    focusR = radius;
    checkMs = 0.0f;
    signature = 0;
  }
}

bool CrewNav::refresh(float dtMs) {
  if (focusR <= 0.0f)
    return false; // not until we know where the crew is (setFocus)
  checkMs -= dtMs;
  if (checkMs > 0.0f)
    return navMesh != nullptr;
  // Checked (and, after a failed bake, retried) once a second, not every
  // tick.
  checkMs = 1000.0f;
  const uint64_t now = solidSignature();
  if (navMesh && now == signature)
    return true;
  signature = now;
  return bake();
}

bool CrewNav::bake() {
  const auto started = std::chrono::steady_clock::now();
  const float halfW = worldW * 0.5f, halfH = worldH * 0.5f;

  rcConfig cfg{};
  cfg.cs = CELL;
  cfg.ch = 1.0f;
  cfg.walkableSlopeAngle = 45.0f;
  cfg.walkableHeight = 2;
  cfg.walkableClimb = 0;
  cfg.walkableRadius = static_cast<int>(std::ceil(AGENT_RADIUS / CELL));
  cfg.maxEdgeLen = static_cast<int>(400.0f / CELL);
  cfg.maxSimplificationError = 1.3f;
  cfg.minRegionArea = 8 * 8;
  cfg.mergeRegionArea = 20 * 20;
  cfg.maxVertsPerPoly = 6;
  // Only the area the crew can reach this match (around the ship), else
  // the whole world: the big planet is too large to bake whole.
  float x0 = -halfW, x1 = halfW, y0 = -halfH, y1 = halfH;
  if (focusR > 0.0f) {
    x0 = std::max(x0, focusX - focusR);
    x1 = std::min(x1, focusX + focusR);
    y0 = std::max(y0, focusY - focusR);
    y1 = std::min(y1, focusY + focusR);
  }
  const float bmin[3] = {x0, -1.0f, y0};
  const float bmax[3] = {x1, 4.0f, y1};
  rcVcopy(cfg.bmin, bmin);
  rcVcopy(cfg.bmax, bmax);
  rcCalcGridSize(cfg.bmin, cfg.bmax, cfg.cs, &cfg.width, &cfg.height);

  rcContext ctx(false);
  rcHeightfield *solid = rcAllocHeightfield();
  if (!solid || !rcCreateHeightfield(&ctx, *solid, cfg.width, cfg.height,
                                     cfg.bmin, cfg.bmax, cfg.cs, cfg.ch)) {
    rcFreeHeightField(solid);
    Logger::error("CrewNav: heightfield allocation failed");
    return false;
  }
  // One flat floor over the whole bounding box; what is not ground is
  // cut out below.
  const float verts[12] = {x0, 0, y0, x1, 0, y0, x1, 0, y1, x0, 0, y1};
  const int tris[6] = {0, 2, 1, 0, 3, 2};
  const unsigned char areas[2] = {RC_WALKABLE_AREA, RC_WALKABLE_AREA};
  rcRasterizeTriangles(&ctx, verts, 4, tris, areas, 2, *solid, 1);

  rcCompactHeightfield *chf = rcAllocCompactHeightfield();
  bool ok = chf && rcBuildCompactHeightfield(&ctx, cfg.walkableHeight,
                                             cfg.walkableClimb, *solid, *chf);
  rcFreeHeightField(solid);
  if (!ok) {
    rcFreeCompactHeightfield(chf);
    Logger::error("CrewNav: compact heightfield failed");
    return false;
  }

  // Cut out everything a hero cannot stand on: off the diamond, blocked
  // terrain, solid shapes (rocks, the ship's hull at its current tier).
  std::vector<uint8_t> blocked(static_cast<size_t>(cfg.width) * cfg.height, 0);
  auto cellOf = [&](float v, float origin) {
    return static_cast<int>(std::floor((v - origin) / CELL));
  };
  if (collision) {
    for (const CollisionShape &shape : collision->getShapes()) {
      if (!collision->isSolid(shape))
        continue;
      const AABB &b = shape.aabb;
      int x0 = std::max(0, cellOf(b.x, bmin[0]));
      int x1 = std::min(cfg.width - 1, cellOf(b.x + b.width, bmin[0]));
      int z0 = std::max(0, cellOf(b.y, bmin[2]));
      int z1 = std::min(cfg.height - 1, cellOf(b.y + b.height, bmin[2]));
      for (int z = z0; z <= z1; z++) {
        for (int x = x0; x <= x1; x++)
          blocked[x + z * cfg.width] = 1;
      }
    }
  }
  const TerrainGrid *terrain = collision ? collision->getTerrain() : nullptr;
  for (int z = 0; z < cfg.height; z++) {
    for (int x = 0; x < cfg.width; x++) {
      uint8_t &b = blocked[x + z * cfg.width];
      if (b)
        continue;
      const float wx = bmin[0] + (x + 0.5f) * CELL;
      const float wy = bmin[2] + (z + 0.5f) * CELL;
      if (std::abs(wx) / halfW + std::abs(wy) / halfH > 1.0f) {
        b = 1;
      } else if (terrain && terrain->blockedAt(wx, wy)) {
        b = 1;
      }
    }
  }
  for (int z = 0; z < cfg.height; z++) {
    for (int x = 0; x < cfg.width; x++) {
      if (!blocked[x + z * cfg.width])
        continue;
      const rcCompactCell &c = chf->cells[x + z * cfg.width];
      for (unsigned i = c.index, n = c.index + c.count; i < n; i++) {
        chf->areas[i] = RC_NULL_AREA;
      }
    }
  }

  rcContourSet *cset = nullptr;
  rcPolyMesh *pmesh = nullptr;
  auto cleanup = [&] {
    rcFreeCompactHeightfield(chf);
    rcFreeContourSet(cset);
    rcFreePolyMesh(pmesh);
  };
  ok = rcErodeWalkableArea(&ctx, cfg.walkableRadius, *chf) &&
       rcBuildDistanceField(&ctx, *chf) &&
       rcBuildRegions(&ctx, *chf, 0, cfg.minRegionArea, cfg.mergeRegionArea);
  if (ok) {
    cset = rcAllocContourSet();
    ok = cset && rcBuildContours(&ctx, *chf, cfg.maxSimplificationError,
                                 cfg.maxEdgeLen, *cset);
  }
  if (ok) {
    pmesh = rcAllocPolyMesh();
    ok = pmesh && rcBuildPolyMesh(&ctx, *cset, cfg.maxVertsPerPoly, *pmesh);
  }
  // No detail mesh: the floor is flat, and Detour triangulates the polygons
  // itself without one. (Recast's detail pass also crashes on a perfectly
  // flat floor with height sampling off.)
  if (!ok || pmesh->nverts >= 0xffff) {
    Logger::error("CrewNav: navmesh build failed (" +
                  std::to_string(pmesh ? pmesh->nverts : -1) + " verts)");
    cleanup();
    return false;
  }
  for (int i = 0; i < pmesh->npolys; i++) {
    if (pmesh->areas[i] == RC_WALKABLE_AREA)
      pmesh->flags[i] = 1;
  }

  dtNavMeshCreateParams params{};
  params.verts = pmesh->verts;
  params.vertCount = pmesh->nverts;
  params.polys = pmesh->polys;
  params.polyAreas = pmesh->areas;
  params.polyFlags = pmesh->flags;
  params.polyCount = pmesh->npolys;
  params.nvp = pmesh->nvp;
  params.walkableHeight = 2.0f;
  params.walkableRadius = AGENT_RADIUS;
  params.walkableClimb = 0.0f;
  rcVcopy(params.bmin, pmesh->bmin);
  rcVcopy(params.bmax, pmesh->bmax);
  params.cs = cfg.cs;
  params.ch = cfg.ch;
  params.buildBvTree = true;
  unsigned char *data = nullptr;
  int dataSize = 0;
  const int polyCount = pmesh->npolys;
  ok = dtCreateNavMeshData(&params, &data, &dataSize);
  cleanup();
  if (!ok) {
    Logger::error("CrewNav: navmesh data failed");
    return false;
  }

  dtNavMesh *mesh = dtAllocNavMesh();
  if (!mesh || dtStatusFailed(mesh->init(data, dataSize, DT_TILE_FREE_DATA))) {
    dtFree(data);
    dtFreeNavMesh(mesh);
    Logger::error("CrewNav: navmesh init failed");
    return false;
  }
  dtNavMeshQuery *q = dtAllocNavMeshQuery();
  dtCrowd *c = dtAllocCrowd();
  if (!q || dtStatusFailed(q->init(mesh, 2048)) || !c ||
      !c->init(MAX_AGENTS, AGENT_RADIUS * 3.0f, mesh)) {
    dtFreeNavMeshQuery(q);
    dtFreeCrowd(c);
    dtFreeNavMesh(mesh);
    Logger::error("CrewNav: query or crowd init failed");
    return false;
  }
  // High-quality avoidance (the Detour demo's "high" preset).
  dtObstacleAvoidanceParams avoid = *c->getObstacleAvoidanceParams(0);
  avoid.velBias = 0.5f;
  avoid.adaptiveDivs = 7;
  avoid.adaptiveRings = 3;
  avoid.adaptiveDepth = 3;
  c->setObstacleAvoidanceParams(0, &avoid);

  // Swap in; agents are re-added by the next sync.
  dtFreeCrowd(crowd);
  dtFreeNavMeshQuery(query);
  dtFreeNavMesh(navMesh);
  navMesh = mesh;
  query = q;
  crowd = c;
  agents.clear();
  polys = polyCount;
  lastBakeMs = std::chrono::duration<float, std::milli>(
                   std::chrono::steady_clock::now() - started)
                   .count();
  Logger::info("CrewNav: navmesh baked, " + std::to_string(polys) +
               " polygons in " + std::to_string(static_cast<int>(lastBakeMs)) +
               " ms");
  return true;
}

bool CrewNav::snap(float x, float y, float reach, float &outX,
                   float &outY) const {
  if (!query)
    return false;
  const float p[3] = {x, 0.0f, y};
  const float ext[3] = {reach, 4.0f, reach};
  dtPolyRef ref = 0;
  float nearest[3];
  if (dtStatusFailed(
          query->findNearestPoly(p, ext, filter.get(), &ref, nearest)) ||
      ref == 0) {
    return false;
  }
  outX = nearest[0];
  outY = nearest[2];
  return true;
}

bool CrewNav::walkable(float x, float y) const {
  float sx, sy;
  if (!snap(x, y, CELL * 2.0f, sx, sy))
    return false;
  return std::abs(sx - x) < 1.0f && std::abs(sy - y) < 1.0f;
}

float CrewNav::pathLength(float x0, float y0, float x1, float y1) const {
  const float straight = std::hypot(x1 - x0, y1 - y0);
  if (!query)
    return straight;
  const float a[3] = {x0, 0.0f, y0}, b[3] = {x1, 0.0f, y1};
  dtPolyRef ra = 0, rb = 0;
  float na[3], nb[3];
  query->findNearestPoly(a, FIND_EXTENT, filter.get(), &ra, na);
  query->findNearestPoly(b, FIND_EXTENT, filter.get(), &rb, nb);
  if (!ra || !rb)
    return straight;
  dtPolyRef path[128];
  int n = 0;
  query->findPath(ra, rb, na, nb, filter.get(), path, &n, 128);
  if (n == 0)
    return straight;
  float pts[32 * 3];
  int count = 0;
  query->findStraightPath(na, nb, path, n, pts, nullptr, nullptr, &count, 32);
  float total = 0.0f;
  float px = x0, py = y0;
  for (int i = 0; i < count; i++) {
    total += std::hypot(pts[i * 3] - px, pts[i * 3 + 2] - py);
    px = pts[i * 3];
    py = pts[i * 3 + 2];
  }
  return std::max(total, straight);
}

void CrewNav::syncAgent(uint32_t id, float x, float y, float vx, float vy,
                        float speed) {
  if (!crowd)
    return;
  const float pos[3] = {x, 0.0f, y};
  auto it = agents.find(id);
  if (it == agents.end() || it->second.index < 0) {
    dtCrowdAgentParams ap{};
    ap.radius = AGENT_RADIUS;
    ap.height = 2.0f;
    ap.maxAcceleration = speed * 40.0f; // the hero turns on a dime
    ap.maxSpeed = speed;
    ap.collisionQueryRange = AGENT_RADIUS * 12.0f;
    ap.pathOptimizationRange = AGENT_RADIUS * 30.0f;
    ap.separationWeight = 2.0f;
    ap.updateFlags = DT_CROWD_ANTICIPATE_TURNS | DT_CROWD_OBSTACLE_AVOIDANCE |
                     DT_CROWD_SEPARATION | DT_CROWD_OPTIMIZE_VIS |
                     DT_CROWD_OPTIMIZE_TOPO;
    ap.obstacleAvoidanceType = 0;
    const int index = crowd->addAgent(pos, &ap);
    if (index < 0)
      return; // full
    agents[id] = Agent{index, false, 0.0f, 0.0f};
    return;
  }
  dtCrowdAgent *ag = crowd->getEditableAgent(it->second.index);
  if (!ag || !ag->active)
    return;
  // Put the agent where the hero really is: slide its corridor along.
  bool lost = ag->state != DT_CROWDAGENT_STATE_WALKING;
  if (!lost) {
    ag->corridor.movePosition(pos, query, filter.get());
    const float *at = ag->corridor.getPos();
    // A teleport (sent home, a blink, a revive) or a shove the corridor
    // cannot follow: the agent would steer from the wrong place.
    lost = std::hypot(at[0] - x, at[2] - y) > 8.0f;
  }
  if (lost) {
    const bool hadTarget = it->second.hasTarget;
    const float tx = it->second.tx, ty = it->second.ty;
    crowd->removeAgent(it->second.index);
    agents.erase(it);
    syncAgent(id, x, y, vx, vy, speed); // re-added where the hero is
    if (hadTarget)
      setTarget(id, tx, ty);
    return;
  }
  dtVcopy(ag->npos, ag->corridor.getPos());
  ag->vel[0] = vx;
  ag->vel[1] = 0.0f;
  ag->vel[2] = vy;
  ag->params.maxSpeed = speed;
  ag->params.maxAcceleration = speed * 40.0f;
}

void CrewNav::dropAgentsExcept(const std::vector<uint32_t> &keep) {
  for (auto it = agents.begin(); it != agents.end();) {
    if (std::find(keep.begin(), keep.end(), it->first) == keep.end()) {
      if (crowd && it->second.index >= 0)
        crowd->removeAgent(it->second.index);
      it = agents.erase(it);
    } else {
      ++it;
    }
  }
}

void CrewNav::setTarget(uint32_t id, float x, float y) {
  auto it = agents.find(id);
  if (!crowd || it == agents.end())
    return;
  Agent &a = it->second;
  if (a.hasTarget && std::hypot(a.tx - x, a.ty - y) < RETARGET_DISTANCE)
    return;
  float sx, sy;
  if (!snap(x, y, 200.0f, sx, sy))
    return;
  const float p[3] = {sx, 0.0f, sy};
  dtPolyRef ref = 0;
  float nearest[3];
  query->findNearestPoly(p, FIND_EXTENT, filter.get(), &ref, nearest);
  if (!ref)
    return;
  if (crowd->requestMoveTarget(a.index, ref, nearest)) {
    a.hasTarget = true;
    a.tx = x;
    a.ty = y;
  }
}

void CrewNav::clearTarget(uint32_t id) {
  auto it = agents.find(id);
  if (!crowd || it == agents.end() || !it->second.hasTarget)
    return;
  crowd->resetMoveTarget(it->second.index);
  it->second.hasTarget = false;
}

void CrewNav::update(float dtMs) {
  if (crowd)
    crowd->update(dtMs / 1000.0f, nullptr);
}

bool CrewNav::velocity(uint32_t id, float &vx, float &vy) const {
  auto it = agents.find(id);
  if (!crowd || it == agents.end() || !it->second.hasTarget)
    return false;
  const dtCrowdAgent *ag = crowd->getAgent(it->second.index);
  if (!ag || !ag->active)
    return false;
  vx = ag->nvel[0];
  vy = ag->nvel[2];
  return true;
}

std::vector<std::pair<float, float>> CrewNav::corners(uint32_t id) const {
  std::vector<std::pair<float, float>> out;
  auto it = agents.find(id);
  if (!crowd || it == agents.end())
    return out;
  const dtCrowdAgent *ag = crowd->getAgent(it->second.index);
  if (!ag || !ag->active)
    return out;
  for (int i = 0; i < ag->ncorners; i++) {
    out.push_back({ag->cornerVerts[i * 3], ag->cornerVerts[i * 3 + 2]});
  }
  return out;
}

std::vector<std::vector<std::pair<float, float>>> CrewNav::polygons() const {
  std::vector<std::vector<std::pair<float, float>>> out;
  if (!navMesh)
    return out;
  const dtNavMesh &mesh = *navMesh;
  for (int t = 0; t < mesh.getMaxTiles(); t++) {
    const dtMeshTile *tile = mesh.getTile(t);
    if (!tile || !tile->header)
      continue;
    for (int i = 0; i < tile->header->polyCount; i++) {
      const dtPoly &poly = tile->polys[i];
      std::vector<std::pair<float, float>> outline;
      for (int v = 0; v < poly.vertCount; v++) {
        const float *p = &tile->verts[poly.verts[v] * 3];
        outline.push_back({p[0], p[2]});
      }
      out.push_back(std::move(outline));
    }
  }
  return out;
}
