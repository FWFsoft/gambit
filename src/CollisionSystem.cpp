#include "CollisionSystem.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <utility>

CollisionSystem::CollisionSystem(
    const std::vector<CollisionShape>& collisionShapes,
    const TerrainGrid* terrain)
    : collisionShapes(collisionShapes), terrain(terrain) {}

void CollisionSystem::ensureGrid() const {
  if (gridBuiltData == collisionShapes.data() &&
      gridBuiltSize == collisionShapes.size()) {
    return;
  }
  gridBuiltData = collisionShapes.data();
  gridBuiltSize = collisionShapes.size();
  grid.clear();
  gridW = gridH = 0;
  if (collisionShapes.size() < GRID_MIN_SHAPES) return;
  float minX = collisionShapes[0].aabb.x, minY = collisionShapes[0].aabb.y;
  float maxX = minX, maxY = minY;
  for (const auto& s : collisionShapes) {
    minX = std::min(minX, s.aabb.x);
    minY = std::min(minY, s.aabb.y);
    maxX = std::max(maxX, s.aabb.x + s.aabb.width);
    maxY = std::max(maxY, s.aabb.y + s.aabb.height);
  }
  gridMinX = minX;
  gridMinY = minY;
  gridW = std::max(1, static_cast<int>((maxX - minX) / GRID_CELL) + 1);
  gridH = std::max(1, static_cast<int>((maxY - minY) / GRID_CELL) + 1);
  assert(gridW < 100000 && gridH < 100000 && "collision grid too large");
  grid.assign(static_cast<size_t>(gridW) * static_cast<size_t>(gridH), {});
  for (uint32_t i = 0; i < collisionShapes.size(); ++i) {
    const AABB& b = collisionShapes[i].aabb;
    int x0 = static_cast<int>((b.x - gridMinX) / GRID_CELL);
    int y0 = static_cast<int>((b.y - gridMinY) / GRID_CELL);
    int x1 = static_cast<int>((b.x + b.width - gridMinX) / GRID_CELL);
    int y1 = static_cast<int>((b.y + b.height - gridMinY) / GRID_CELL);
    x0 = std::clamp(x0, 0, gridW - 1);
    x1 = std::clamp(x1, 0, gridW - 1);
    y0 = std::clamp(y0, 0, gridH - 1);
    y1 = std::clamp(y1, 0, gridH - 1);
    for (int gy = y0; gy <= y1; ++gy) {
      for (int gx = x0; gx <= x1; ++gx) {
        grid[static_cast<size_t>(gy) * gridW + gx].push_back(i);
      }
    }
  }
}

const std::vector<uint32_t>& CollisionSystem::shapesNear(float minX,
                                                         float minY,
                                                         float maxX,
                                                         float maxY) const {
  ensureGrid();
  gridScratch.clear();
  if (grid.empty() || !broadPhase) {
    for (uint32_t i = 0; i < collisionShapes.size(); ++i) {
      gridScratch.push_back(i);
    }
    return gridScratch;
  }
  int x0 = std::clamp(static_cast<int>(std::floor((minX - gridMinX) / GRID_CELL)), 0, gridW - 1);
  int x1 = std::clamp(static_cast<int>(std::floor((maxX - gridMinX) / GRID_CELL)), 0, gridW - 1);
  int y0 = std::clamp(static_cast<int>(std::floor((minY - gridMinY) / GRID_CELL)), 0, gridH - 1);
  int y1 = std::clamp(static_cast<int>(std::floor((maxY - gridMinY) / GRID_CELL)), 0, gridH - 1);
  for (int gy = y0; gy <= y1; ++gy) {
    for (int gx = x0; gx <= x1; ++gx) {
      const auto& cell = grid[static_cast<size_t>(gy) * gridW + gx];
      gridScratch.insert(gridScratch.end(), cell.begin(), cell.end());
    }
  }
  std::sort(gridScratch.begin(), gridScratch.end());
  gridScratch.erase(std::unique(gridScratch.begin(), gridScratch.end()),
                    gridScratch.end());
  return gridScratch;
}

bool CollisionSystem::checkMovement(float oldX, float oldY, float& newX,
                                    float& newY, float playerRadius) const {
  bool collided = false;

  // Check against all collision shapes
  // Sliding only moves back toward the old position, so the box spanning
  // both (plus a margin) holds every shape the scan could touch.
  const float margin = playerRadius + GRID_CELL;
  const std::vector<uint32_t> near =
      shapesNear(std::min(oldX, newX) - margin, std::min(oldY, newY) - margin,
                 std::max(oldX, newX) + margin, std::max(oldY, newY) + margin);
  for (uint32_t idx : near) {
    const CollisionShape& shape = collisionShapes[idx];
    // Box test first: the hull checks parse the shape's type string.
    if (!intersects(newX, newY, playerRadius, shape)) continue;
    if (isSolid(shape)) {
      collided = true;
      // Resolve collision by sliding along edges
      resolveCollision(oldX, oldY, newX, newY, playerRadius, shape);
    }
  }

  // Blocked ground: slide along it like a wall, one axis at a time.
  if (terrainBlocks(newX, newY, playerRadius)) {
    collided = true;
    if (!terrainBlocks(newX, oldY, playerRadius)) {
      newY = oldY;
    } else if (!terrainBlocks(oldX, newY, playerRadius)) {
      newX = oldX;
    } else {
      newX = oldX;
      newY = oldY;
    }
  }

  return !collided;  // true if no collision
}

bool CollisionSystem::isPositionValid(float x, float y,
                                      float playerRadius) const {
  for (uint32_t idx : shapesNear(x - playerRadius, y - playerRadius,
                                 x + playerRadius, y + playerRadius)) {
    const CollisionShape& shape = collisionShapes[idx];
    if (intersects(x, y, playerRadius, shape) && isSolid(shape)) {
      return false;
    }
  }
  return !terrainBlocks(x, y, playerRadius);
}

bool CollisionSystem::intersects(float px, float py, float radius,
                                 const CollisionShape& shape) const {
  // Player bounding box (circle approximated as square for simplicity)
  AABB playerAABB;
  playerAABB.x = px - radius;
  playerAABB.y = py - radius;
  playerAABB.width = radius * 2;
  playerAABB.height = radius * 2;

  if (shape.type == CollisionShape::Type::Rectangle) {
    return playerAABB.intersects(shape.aabb);
  }
  // Future: Add polygon collision support

  return false;
}

void CollisionSystem::resolveCollision(float oldX, float oldY, float& newX,
                                       float& newY, float radius,
                                       const CollisionShape& shape) const {
  // Simple axis-aligned sliding collision resolution
  // Try moving only in X direction
  float testX = newX;
  float testY = oldY;
  if (!intersects(testX, testY, radius, shape)) {
    newX = testX;
    newY = testY;
    return;
  }

  // Try moving only in Y direction
  testX = oldX;
  testY = newY;
  if (!intersects(testX, testY, radius, shape)) {
    newX = testX;
    newY = testY;
    return;
  }

  // Both blocked, stay at old position
  newX = oldX;
  newY = oldY;
}

float CollisionSystem::closedDoorOnPath(float x0, float y0, float x1, float y1,
                                        float radius) const {
  const float dx = x1 - x0, dy = y1 - y0;
  float first = 1.0f;
  for (uint32_t idx : shapesNear(std::min(x0, x1) - radius, std::min(y0, y1) - radius,
                                 std::max(x0, x1) + radius, std::max(y0, y1) + radius)) {
    const CollisionShape& shape = collisionShapes[idx];
    if (shape.type != CollisionShape::Type::Rectangle || !isClosedDoor(shape)) continue;
    // Slab test of the segment against the box grown by the radius.
    const float minX = shape.aabb.x - radius, maxX = shape.aabb.x + shape.aabb.width + radius;
    const float minY = shape.aabb.y - radius, maxY = shape.aabb.y + shape.aabb.height + radius;
    float t0 = 0.0f, t1 = 1.0f;
    bool hit = true;
    const float origin[2] = {x0, y0}, delta[2] = {dx, dy};
    const float lo[2] = {minX, minY}, hi[2] = {maxX, maxY};
    for (int axis = 0; axis < 2 && hit; axis++) {
      if (std::fabs(delta[axis]) < 1e-6f) {
        if (origin[axis] < lo[axis] || origin[axis] > hi[axis]) hit = false;
      } else {
        float a = (lo[axis] - origin[axis]) / delta[axis];
        float b = (hi[axis] - origin[axis]) / delta[axis];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        if (t0 > t1) hit = false;
      }
    }
    if (hit) first = std::min(first, t0);
  }
  return first;
}

int CollisionSystem::hullTierOf(const CollisionShape& shape) {
  // "hull", "hull1".."hull9", each optionally "@<site>" (a landing site).
  const std::string& full = shape.objectType;
  const size_t at = full.find('@');
  const size_t len = at == std::string::npos ? full.size() : at;
  if (len == 4 && full.compare(0, 4, "hull") == 0) return 0;
  if (len == 5 && full.compare(0, 4, "hull") == 0 && full[4] >= '1' &&
      full[4] <= '9') {
    return full[4] - '0';
  }
  return -1;
}

int CollisionSystem::doorOf(const CollisionShape& shape) {
  const std::string& full = shape.objectType;
  if (full.size() != 5 || full.compare(0, 4, "door") != 0) return -1;
  const int door = full[4] - '0';
  assert(door >= 0 && door < 8 && "door number out of range");
  return door;
}

int CollisionSystem::hullSiteOf(const CollisionShape& shape) {
  const std::string& full = shape.objectType;
  const size_t at = full.find('@');
  if (at == std::string::npos || hullTierOf(shape) < 0) return -1;
  int site = std::atoi(full.c_str() + at + 1);
  assert(site >= 0 && site < 64 && "hull site out of range");
  return site;
}

void CollisionSystem::setHullTier(int tier) {
  assert(tier >= 0 && tier <= 9);
  hullTier = tier;
}

void CollisionSystem::setHullSite(int site) {
  assert(site >= -1 && site < 64);
  hullSite = site;
}

void CollisionSystem::placeHullNear(float x, float y) {
  // The landing site whose hull is nearest the ship. Cheap: a handful of
  // boxes, and only when the ship moves.
  int best = -1;
  float bestDist = 0.0f;
  for (const CollisionShape& shape : collisionShapes) {
    int site = hullSiteOf(shape);
    if (site < 0 || shape.type != CollisionShape::Type::Rectangle) continue;
    float cx = shape.aabb.x + shape.aabb.width * 0.5f;
    float cy = shape.aabb.y + shape.aabb.height * 0.5f;
    float d = (cx - x) * (cx - x) + (cy - y) * (cy - y);
    if (best < 0 || d < bestDist) {
      best = site;
      bestDist = d;
    }
  }
  hullSite = best;
}

const CollisionShape* CollisionSystem::terrainNear(float x, float y,
                                                   float maxDist) const {
  assert(maxDist >= 0.0f);
  const CollisionShape* best = nullptr;
  float bestDist = maxDist;
  for (const auto& shape : collisionShapes) {
    // Every prop that blocks players is an anchor, not only the rocks that
    // also block enemies. Ignore inactive hulls and unsupported polygons.
    if (!isSolid(shape) || shape.type != CollisionShape::Type::Rectangle) {
      continue;
    }
    float cx, cy;
    closestPoint(shape.aabb, x, y, cx, cy);
    float d = std::hypot(cx - x, cy - y);
    if (d <= bestDist) {
      bestDist = d;
      best = &shape;
    }
  }
  for (const auto& shape : anchors) {
    float cx, cy;
    closestPoint(shape.aabb, x, y, cx, cy);
    float d = std::hypot(cx - x, cy - y);
    if (d < bestDist) {  // a solid shape wins a tie
      bestDist = d;
      best = &shape;
    }
  }
  return best;
}

void CollisionSystem::setAnchors(std::vector<CollisionShape> anchorShapes) {
  for (const CollisionShape& shape : anchorShapes) {
    assert(shape.type == CollisionShape::Type::Rectangle);
    assert(shape.objectType == "anchor");
    assert(shape.aabb.width > 0.0f && shape.aabb.height > 0.0f);
  }
  anchors = std::move(anchorShapes);
}

bool CollisionSystem::anchorForProp(const std::string& kind, float x, float y,
                                    float scale, CollisionShape& out) {
  // Half the width of what a tether can wrap round, in world px at scale 1:
  // the trunk, not the canopy. Ground cover (grass, reeds, flora, debris,
  // bones, craters) holds nothing. City blocks are not here: they block as
  // terrain cells, not as boxes.
  struct Trunk {
    const char* kind;
    float half;
  };
  static const Trunk TRUNKS[] = {
      {"conifer", 18.0f},  {"snow_conifer", 18.0f}, {"cypress", 18.0f},
      {"jungle_tree", 20.0f}, {"palm", 14.0f},   {"cactus", 14.0f},
      {"boulder", 30.0f},  {"sea_stack", 45.0f},    {"ruin", 34.0f},
      {"monolith", 30.0f}, {"spire", 30.0f},        {"ribcage", 40.0f},
      {"freighter", 90.0f}, {"lamp", 10.0f},        {"sign", 10.0f},
  };
  assert(scale > 0.0f);
  for (const Trunk& trunk : TRUNKS) {
    if (kind != trunk.kind) continue;
    float half = trunk.half * scale;
    out.type = CollisionShape::Type::Rectangle;
    // Flattened like the ground plane (isometric: half as deep as wide).
    out.aabb = {x - half, y - half * 0.5f, half * 2.0f, half};
    out.name = kind;
    out.objectType = "anchor";
    return true;
  }
  return false;
}

void CollisionSystem::closestPoint(const AABB& box, float x, float y,
                                   float& outX, float& outY) {
  assert(box.width >= 0.0f && box.height >= 0.0f);
  outX = std::clamp(x, box.x, box.x + box.width);
  outY = std::clamp(y, box.y, box.y + box.height);
}

void CollisionSystem::pushOutOfTerrain(float& x, float& y, float radius) const {
  // Each push leaves the box it hit, so a generous margin around the start
  // covers any shape a chain of pushes could reach.
  const float margin = radius + 2.0f * GRID_CELL;
  const std::vector<uint32_t> near =
      shapesNear(x - margin, y - margin, x + margin, y + margin);
  for (uint32_t idx : near) {
    const CollisionShape& shape = collisionShapes[idx];
    if (!intersects(x, y, radius, shape) || !blocksEnemies(shape)) continue;
    const AABB& b = shape.aabb;
    // Distance to leave through each side; take the shortest.
    float left = x + radius - b.x;
    float right = b.x + b.width - (x - radius);
    float up = y + radius - b.y;
    float down = b.y + b.height - (y - radius);
    float best = std::min(std::min(left, right), std::min(up, down));
    if (best == left) {
      x -= left + 0.01f;
    } else if (best == right) {
      x += right + 0.01f;
    } else if (best == up) {
      y -= up + 0.01f;
    } else {
      y += down + 0.01f;
    }
  }
  if (terrain) terrain->nearestOpen(x, y, radius, 400.0f);
}
