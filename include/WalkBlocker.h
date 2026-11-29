#pragma once

// "Can a hero stand here?" for the path finder (PathFinder.h), fast enough
// to ask thousands of times per path. The map's solid shapes are bucketed on
// a coarse grid once, so each question only looks at the shapes nearby.
// Solidity is asked at query time (CollisionSystem::isSolid), so ship hulls
// that change with its tier stay right. Used by the client's click orders
// and by the CPU players.

#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "CollisionSystem.h"
#include "TerrainGrid.h"

class WalkBlocker {
public:
  // `radius`: the hero's, plus a little room so paths do not graze walls.
  WalkBlocker(const CollisionSystem *collision, float radius)
      : collision(collision), radius(radius) {
    if (!collision)
      return;
    const auto &shapes = collision->getShapes();
    for (size_t i = 0; i < shapes.size(); i++) {
      const AABB &box = shapes[i].aabb;
      int x0 = bucketOf(box.x - radius),
          x1 = bucketOf(box.x + box.width + radius);
      int y0 = bucketOf(box.y - radius),
          y1 = bucketOf(box.y + box.height + radius);
      for (int by = y0; by <= y1; by++) {
        for (int bx = x0; bx <= x1; bx++)
          buckets[key(bx, by)].push_back(i);
      }
    }
  }

  bool operator()(float x, float y) const {
    if (!collision)
      return false;
    auto it = buckets.find(key(bucketOf(x), bucketOf(y)));
    if (it != buckets.end()) {
      const auto &shapes = collision->getShapes();
      for (size_t i : it->second) {
        const CollisionShape &shape = shapes[i];
        if (!collision->isSolid(shape))
          continue;
        const AABB &b = shape.aabb;
        if (x + radius > b.x && x - radius < b.x + b.width &&
            y + radius > b.y && y - radius < b.y + b.height) {
          return true;
        }
      }
    }
    const TerrainGrid *terrain = collision->getTerrain();
    return terrain && terrain->blocksBody(x, y, radius);
  }

private:
  static constexpr float BUCKET = 256.0f;
  static int bucketOf(float v) {
    return static_cast<int>(std::floor(v / BUCKET));
  }
  static int64_t key(int bx, int by) {
    return (static_cast<int64_t>(bx) << 32) ^ static_cast<uint32_t>(by);
  }

  const CollisionSystem *collision;
  float radius;
  std::unordered_map<int64_t, std::vector<size_t>> buckets;
};
