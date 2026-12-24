#include "FogOfWar.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "config/CameraConfig.h"

namespace {
namespace Tune = Config::CameraView;

float smoothstep(float t) {
  t = std::max(0.0f, std::min(1.0f, t));
  return t * t * (3.0f - 2.0f * t);
}
}  // namespace

FogOfWar::FogOfWar(float worldWidth, float worldHeight) : cell(Tune::FOG_CELL) {
  assert(worldWidth > 0.0f && worldHeight > 0.0f);
  assert(cell > 0.0f);
  // Two cells of margin, so the map edge is not the texture edge.
  columns = static_cast<int>(std::ceil(worldWidth / cell)) + 4;
  rows = static_cast<int>(std::ceil(worldHeight / cell)) + 4;
  assert(columns > 0 && rows > 0);
  assert(columns <= 4096 && rows <= 4096 &&
         "fog grid too large: raise FOG_CELL");
  left = -columns * cell * 0.5f;
  top = -rows * cell * 0.5f;
  seen.assign(static_cast<size_t>(columns) * rows, 0.0f);
  pixels.assign(seen.size() * 4, 0);
  update({});
}

void FogOfWar::reset() {
  std::fill(seen.begin(), seen.end(), 0.0f);
  allDirty = true;
  update({});
}

float FogOfWar::sight(const Source& source, float x, float y, float reach) {
  if (source.radius <= 0.0f) return 0.0f;
  assert(reach >= 0.0f);
  const float dx = x - source.x;
  const float dy = y - source.y;
  const float distance = std::max(0.0f, std::sqrt(dx * dx + dy * dy) - reach);
  const float soft = std::min(Tune::SIGHT_SOFT_EDGE, source.radius);
  return smoothstep((source.radius - distance) / soft);
}

float FogOfWar::visibility(float x, float y, float reach) const {
  float best = 0.0f;
  for (size_t i = 0; i < current.size(); i++) {
    const Source& source = current[i];
    float s = sight(source, x, y, reach);
    if (s > best && solidAt && reach <= 0.0f && !source.through && i < rays.size()) {
      const float dx = x - source.x, dy = y - source.y;
      const float turn = std::atan2(dy, dx) / 6.2831853f + 1.0f;
      const float at = (turn - std::floor(turn)) * RAYS;
      const int a = static_cast<int>(at) % RAYS;
      // Arm's reach is always seen, however close the wall beside you.
      const float clear = std::max(90.0f, rays[i][a] + (rays[i][(a + 1) % RAYS] - rays[i][a]) * (at - std::floor(at)));
      s *= smoothstep((clear + 72.0f - std::sqrt(dx * dx + dy * dy)) / 40.0f);
    }
    best = std::max(best, s);
  }
  return best;
}

void FogOfWar::setBlocker(std::function<bool(float, float)> solid, float faceHeight) {
  solidAt = std::move(solid);
  faceTall = faceHeight;
  allDirty = true;
}

std::vector<std::vector<float>> FogOfWar::castRays(const std::vector<Source>& from) const {
  std::vector<std::vector<float>> out(from.size());
  if (!solidAt) return out;
  constexpr float STEP = 14.0f;
  for (size_t i = 0; i < from.size(); i++) {
    out[i].assign(RAYS, from[i].radius);
    if (from[i].through) continue;
    for (int k = 0; k < RAYS; k++) {
      const float a = k * 6.2831853f / RAYS, c = std::cos(a), s = std::sin(a);
      for (float d = STEP * 2.0f; d < from[i].radius; d += STEP) {
        if (!solidAt(from[i].x + c * d, from[i].y + s * d)) continue;
        out[i][k] = d;
        break;
      }
    }
  }
  return out;
}

float FogOfWar::cellSight(float x, float y) const {
  if (!solidAt || !solidAt(x, y)) return visibility(x, y);
  // A wall: as visible as the floor at its foot, down the screen.
  for (float d = 16.0f; d <= faceTall; d += 16.0f) {
    if (!solidAt(x, y + d)) return visibility(x, y + d);
  }
  return visibility(x, y);
}

bool FogOfWar::reveals(float x, float y, float reach) const {
  return visibility(x, y, reach) >= Tune::REVEAL_THRESHOLD;
}

float FogOfWar::explored(float x, float y) const {
  const int column = static_cast<int>(std::floor((x - left) / cell));
  const int row = static_cast<int>(std::floor((y - top) / cell));
  if (column < 0 || column >= columns || row < 0 || row >= rows) return 0.0f;
  return seen[static_cast<size_t>(row) * columns + column];
}

void FogOfWar::reveal(float x, float y, float radius) {
  assert(radius > 0.0f);
  for (int row = 0; row < rows; row++) {
    const float cy = top + (row + 0.5f) * cell;
    for (int column = 0; column < columns; column++) {
      const float cx = left + (column + 0.5f) * cell;
      const float dx = cx - x, dy = cy - y;
      if (dx * dx + dy * dy > radius * radius) continue;
      seen[static_cast<size_t>(row) * columns + column] = 1.0f;
    }
  }
  // Rare (a probe's scan): rebuild every texel on the next update().
  allDirty = true;
}

void FogOfWar::update(const std::vector<Source>& sources) {
  assert(seen.size() == static_cast<size_t>(columns) * rows);
  if (allDirty) {
    current = sources;
    rays = castRays(current);
    refreshCells(0, 0, columns, rows);
    allDirty = false;
    return;
  }
  // Cells last frame's sources lit go dark again; cells this frame's light
  // up. Everywhere else neither `seen` nor the sight changed, so the texel
  // is already right. Overlaps are refreshed twice, which is harmless.
  std::vector<Source> previous;
  previous.swap(current);
  current = sources;
  rays = castRays(current);
  if (solidAt && !previous.empty() && !current.empty()) {
    // A crew stands together: one pass over everything any of them sees,
    // when that is less work than a pass for each.
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, each = 0.0f;
    for (const auto* list : {&previous, &current}) {
      for (const Source& s : *list) {
        if (s.radius <= 0.0f) continue;
        x0 = std::min(x0, s.x - s.radius);
        y0 = std::min(y0, s.y - s.radius - faceTall);
        x1 = std::max(x1, s.x + s.radius);
        y1 = std::max(y1, s.y + s.radius);
        each += 2.0f * s.radius * (2.0f * s.radius + faceTall);
      }
    }
    if (each > 0.0f && (x1 - x0) * (y1 - y0) < each) {
      auto at = [this](float v, float from) { return static_cast<int>(std::floor((v - from) / cell)); };
      refreshCells(std::max(0, at(x0, left)), std::max(0, at(y0, top)),
                   std::min(columns, at(x1, left) + 2), std::min(rows, at(y1, top) + 2));
      return;
    }
  }
  for (const Source& source : previous) refreshAround(source);
  for (const Source& source : current) refreshAround(source);
}

void FogOfWar::refreshAround(const Source& source) {
  // sight() is exactly 0 at or beyond `radius` from the source.
  if (source.radius <= 0.0f) return;
  const int column0 =
      static_cast<int>(std::floor((source.x - source.radius - left) / cell));
  const int column1 =
      static_cast<int>(std::ceil((source.x + source.radius - left) / cell)) + 1;
  const int row0 =
      static_cast<int>(std::floor((source.y - source.radius - faceTall - top) / cell));
  const int row1 =
      static_cast<int>(std::ceil((source.y + source.radius - top) / cell)) + 1;
  refreshCells(std::max(0, column0), std::max(0, row0),
               std::min(columns, column1), std::min(rows, row1));
}

void FogOfWar::refreshCells(int column0, int row0, int column1, int row1) {
  for (int row = row0; row < row1; row++) {
    const float y = top + (row + 0.5f) * cell;
    for (int column = column0; column < column1; column++) {
      const float x = left + (column + 0.5f) * cell;
      const size_t index = static_cast<size_t>(row) * columns + column;
      const float now = cellSight(x, y);
      seen[index] = std::max(seen[index], now);
      const bool rooms = static_cast<bool>(solidAt);
      const float cover = rooms ? 0.985f - 0.265f * seen[index] :
          Tune::FOG_UNEXPLORED +
          (Tune::FOG_EXPLORED - Tune::FOG_UNEXPLORED) * seen[index];
      const float alpha = (1.0f - now) * cover;
      uint8_t* pixel = &pixels[index * 4];
      pixel[0] = static_cast<uint8_t>(rooms ? 5 : Tune::FOG_R);
      pixel[1] = static_cast<uint8_t>(rooms ? 5 : Tune::FOG_G);
      pixel[2] = static_cast<uint8_t>(rooms ? 9 : Tune::FOG_B);
      pixel[3] = static_cast<uint8_t>(alpha * 255.0f + 0.5f);
    }
  }
}
