#pragma once

// Grid A* for click-to-move (ClickOrders.h). Only used when the straight
// line to where the hero is going is blocked: the ship, rocks, cliffs.
// Pure: the caller says what is blocked, so the client, the CPU players and
// the tests all walk the same way.
//
// The grid is aligned on the start point, `cell` world units per step, with
// 8 neighbours (no corner cutting). The search is capped: if the goal is
// unreachable or too far, the path goes to the reachable cell nearest to
// it. The raw cell path is pulled tight with line-of-sight checks, so the
// hero walks straight lines between corners.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <queue>
#include <unordered_map>
#include <vector>

namespace Path {

struct Point {
  float x, y;
};

// True if a hero standing at (x, y) would overlap something solid.
using BlockedFn = std::function<bool(float x, float y)>;

constexpr float CELL = 24.0f;
constexpr int MAX_EXPANDED = 9000;

// True if the segment can be walked: samples every `step` world units.
inline bool clearLine(float x0, float y0, float x1, float y1,
                      const BlockedFn &blocked, float step = CELL * 0.5f) {
  float dx = x1 - x0, dy = y1 - y0;
  float d = std::sqrt(dx * dx + dy * dy);
  int n = std::max(1, static_cast<int>(std::ceil(d / step)));
  for (int i = 1; i <= n; i++) {
    float t = static_cast<float>(i) / static_cast<float>(n);
    if (blocked(x0 + dx * t, y0 + dy * t))
      return false;
  }
  return true;
}

// Waypoints from (sx, sy) toward (gx, gy), not including the start. The last
// one is the goal itself when it can be reached, else the nearest reachable
// point to it. Boxed in: just the goal (walk straight and slide).
inline std::vector<Point> find(float sx, float sy, float gx, float gy,
                               const BlockedFn &blocked, float cell = CELL,
                               int maxExpanded = MAX_EXPANDED) {
  std::vector<Point> out;
  if (clearLine(sx, sy, gx, gy, blocked)) {
    out.push_back({gx, gy});
    return out;
  }

  // Cells are (i, j) offsets from the start, packed into one key.
  auto key = [](int i, int j) {
    return (static_cast<int64_t>(i) << 32) ^ static_cast<uint32_t>(j);
  };
  auto worldX = [&](int i) { return sx + static_cast<float>(i) * cell; };
  auto worldY = [&](int j) { return sy + static_cast<float>(j) * cell; };
  const int gi = static_cast<int>(std::lround((gx - sx) / cell));
  const int gj = static_cast<int>(std::lround((gy - sy) / cell));
  auto heuristic = [&](int i, int j) {
    float di = static_cast<float>(std::abs(i - gi));
    float dj = static_cast<float>(std::abs(j - gj));
    return (std::max(di, dj) + 0.41421356f * std::min(di, dj)) * cell;
  };

  std::unordered_map<int64_t, char> blockedCache;
  auto isBlocked = [&](int i, int j) {
    int64_t k = key(i, j);
    auto it = blockedCache.find(k);
    if (it != blockedCache.end())
      return it->second != 0;
    bool b = blocked(worldX(i), worldY(j));
    blockedCache.emplace(k, b ? 1 : 0);
    return b;
  };

  struct Node {
    float f;
    float g;
    int i, j;
    bool operator<(const Node &o) const { return f > o.f; } // min-heap
  };
  std::priority_queue<Node> open;
  std::unordered_map<int64_t, float> best;
  std::unordered_map<int64_t, int64_t> cameFrom;
  open.push({heuristic(0, 0), 0.0f, 0, 0});
  best[key(0, 0)] = 0.0f;

  int reachedI = 0, reachedJ = 0;
  float reachedH = heuristic(0, 0);
  bool arrived = false;
  int expanded = 0;
  static const int DI[8] = {1, -1, 0, 0, 1, 1, -1, -1};
  static const int DJ[8] = {0, 0, 1, -1, 1, -1, 1, -1};

  while (!open.empty() && expanded < maxExpanded) {
    Node n = open.top();
    open.pop();
    auto bestIt = best.find(key(n.i, n.j));
    if (bestIt != best.end() && n.g > bestIt->second + 0.01f)
      continue;
    expanded++;
    float h = heuristic(n.i, n.j);
    if (h < reachedH) {
      reachedH = h;
      reachedI = n.i;
      reachedJ = n.j;
    }
    if (n.i == gi && n.j == gj) {
      arrived = true;
      reachedI = n.i;
      reachedJ = n.j;
      break;
    }
    for (int k = 0; k < 8; k++) {
      int ni = n.i + DI[k], nj = n.j + DJ[k];
      if (isBlocked(ni, nj))
        continue;
      // No squeezing diagonally between two blocked cells.
      if (DI[k] != 0 && DJ[k] != 0 &&
          (isBlocked(n.i + DI[k], n.j) || isBlocked(n.i, n.j + DJ[k]))) {
        continue;
      }
      float step = (DI[k] != 0 && DJ[k] != 0) ? cell * 1.41421356f : cell;
      float g = n.g + step;
      int64_t nk = key(ni, nj);
      auto it = best.find(nk);
      if (it != best.end() && it->second <= g)
        continue;
      best[nk] = g;
      cameFrom[nk] = key(n.i, n.j);
      open.push({g + heuristic(ni, nj), g, ni, nj});
    }
  }
  if (reachedI == 0 && reachedJ == 0) {
    // Boxed in (pressed against a wall, so every neighbour looks blocked):
    // head straight for it and let the walk slide along the wall.
    out.push_back({gx, gy});
    return out;
  }

  // Walk back from the end to the start.
  std::vector<Point> cells;
  int64_t k = key(reachedI, reachedJ);
  const int64_t startKey = key(0, 0);
  while (k != startKey) {
    int i = static_cast<int>(k >> 32);
    int j = static_cast<int>(static_cast<int32_t>(k & 0xffffffff));
    cells.push_back({worldX(i), worldY(j)});
    auto it = cameFrom.find(k);
    if (it == cameFrom.end())
      break;
    k = it->second;
  }
  std::reverse(cells.begin(), cells.end());
  if (arrived && !blocked(gx, gy))
    cells.back() = {gx, gy};

  // Pull it tight: from each corner, skip to the farthest point in sight.
  Point from{sx, sy};
  size_t i = 0;
  while (i < cells.size()) {
    size_t far = i;
    for (size_t j = cells.size(); j-- > i + 1;) {
      if (clearLine(from.x, from.y, cells[j].x, cells[j].y, blocked)) {
        far = j;
        break;
      }
    }
    out.push_back(cells[far]);
    from = cells[far];
    i = far + 1;
  }
  return out;
}

} // namespace Path
