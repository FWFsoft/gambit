#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "CollisionShape.h"
#include "TerrainGrid.h"

class CollisionSystem {
 public:
  // `terrain` (optional): the map's blocked cells (sea, peaks, city blocks)
  // stop movement like the shapes do.
  CollisionSystem(const std::vector<CollisionShape>& collisionShapes,
                  const TerrainGrid* terrain = nullptr);

  // Returns true if movement is allowed, false if blocked
  // If blocked, adjusts newX/newY to slide along collision boundaries
  bool checkMovement(float oldX, float oldY, float& newX, float& newY,
                     float playerRadius = 16.0f) const;

  // Simple point-in-shapes test (for spawning, teleporting, etc.)
  bool isPositionValid(float x, float y, float playerRadius = 16.0f) const;

  const TerrainGrid* getTerrain() const { return terrain; }

  const std::vector<CollisionShape>& getShapes() const {
    return collisionShapes;
  }

  // ---- Terrain: solid outcrops on the map (Collision objects whose Tiled
  // type is "terrain"). Players and enemies go around them; Isaac's
  // Lifeline anchors to them, and to the ship's hull.
  static bool isTerrain(const CollisionShape& shape) {
    return shape.objectType == "terrain";
  }
  // ---- The ship's hull: a staircase of boxes under the ship as drawn, one
  // set per ship tier (Tiled type "hull" for tier 0, "hull1", "hull2").
  // Only the current tier's set is solid. Solid for players and enemies
  // like terrain, but not a rock: it is not drawn as one and Isaac's
  // Lifeline anchors to it like a rock (terrainNear).
  // The tier a hull box belongs to, or -1 for anything else.
  static int hullTierOf(const CollisionShape& shape);
  // Maps with several landing sites have a hull per site (type
  // "hull@<site>", "hull1@<site>"...): the site it stands at, or -1.
  static int hullSiteOf(const CollisionShape& shape);
  void setHullTier(int tier);
  int getHullTier() const { return hullTier; }
  // Only the hull at the site the ship landed on is solid (-1: every hull,
  // as on one-site maps).
  void setHullSite(int site);
  int getHullSite() const { return hullSite; }
  // Picks the site whose hull is nearest (x, y): the client knows where the
  // ship is, not which site that is.
  void placeHullNear(float x, float y);
  // A hull box of the current tier, at the current site.
  bool isActiveHull(const CollisionShape& shape) const {
    if (hullTierOf(shape) != hullTier) return false;
    int site = hullSiteOf(shape);
    return site < 0 || hullSite < 0 || site == hullSite;
  }
  // ---- Doors (instances, INSTANCE_0.md): Tiled type "door<n>", n 0..7.
  // Solid until door n is opened (the server opens it when its gate group
  // is dead; clients follow MatchStatePacket::doorsOpen).
  static int doorOf(const CollisionShape& shape);
  void setDoorsOpen(uint8_t mask) { doorsOpen = mask; }
  uint8_t getDoorsOpen() const { return doorsOpen; }
  bool isClosedDoor(const CollisionShape& shape) const {
    const int door = doorOf(shape);
    return door >= 0 && ((doorsOpen >> door) & 1u) == 0;
  }
  // A jump (blink, teleport) in a straight line from (x0, y0) to (x1, y1) by
  // something `radius` wide: how far along it, 0..1, it first touches a
  // CLOSED door (the segment swept against each door's box grown by the
  // radius, so a diagonal or a corner cannot slip through). 1 if it crosses
  // none. Walls and rocks are not looked at: a jump over them is allowed.
  float closedDoorOnPath(float x0, float y0, float x1, float y1,
                         float radius) const;
  // Blocks movement now (a hull box of another tier or site does not, nor
  // an open door).
  bool isSolid(const CollisionShape& shape) const {
    if (doorOf(shape) >= 0) return isClosedDoor(shape);
    return hullTierOf(shape) < 0 || isActiveHull(shape);
  }
  // Solid for enemies (players collide with every solid shape).
  bool blocksEnemies(const CollisionShape& shape) const {
    return isTerrain(shape) || isActiveHull(shape) || isClosedDoor(shape);
  }
  // The solid rectangular prop or active hull whose edge is nearest (x, y),
  // if within maxDist: what Isaac's Lifeline can anchor to. This includes
  // trees and other player-blocking props, not just enemy-blocking terrain.
  // Also searches the Lifeline-only anchors (setAnchors).
  const CollisionShape* terrainNear(float x, float y, float maxDist) const;
  // ---- Lifeline anchors that are NOT solid: the trunks of the map's
  // decorative trees, cacti, sea stacks and ruins (the "Props" layer, which
  // never blocks movement). Isaac can bond to them; nothing collides with
  // them. Replaces any earlier set.
  void setAnchors(std::vector<CollisionShape> anchorShapes);
  const std::vector<CollisionShape>& getAnchors() const { return anchors; }
  // The anchor box for a prop of `kind` at (x, y), scaled, or false for
  // kinds that are too small or flat to hold a tether (grass, reeds...).
  static bool anchorForProp(const std::string& kind, float x, float y,
                            float scale, CollisionShape& out);
  // The point of `box` nearest (x, y) (the point itself when inside).
  static void closestPoint(const AABB& box, float x, float y, float& outX,
                           float& outY);
  // Move (x, y) the shortest way out of every terrain piece and hull box it
  // overlaps.
  void pushOutOfTerrain(float& x, float& y, float radius) const;
  // Tests: false makes every query scan all shapes (the reference the
  // broad-phase grid must match exactly).
  void setBroadPhase(bool on) { broadPhase = on; }

 private:
  const std::vector<CollisionShape>& collisionShapes;
  std::vector<CollisionShape> anchors;  // Lifeline only, never solid
  const TerrainGrid* terrain = nullptr;
  int hullTier = 0;
  int hullSite = -1;
  uint8_t doorsOpen = 0;

  // ---- Broad phase. A big map (planet.tmx: ~5,400 shapes) made every
  // movement and push-out a scan of every shape, which is what made ArenaSim
  // crawl there. Shapes are bucketed in a uniform grid, built on first use
  // and rebuilt if the shape list changes. Small maps keep the plain scan.
  static constexpr float GRID_CELL = 256.0f;
  static constexpr size_t GRID_MIN_SHAPES = 64;
  mutable std::vector<std::vector<uint32_t>> grid;
  mutable std::vector<uint32_t> gridScratch;
  mutable float gridMinX = 0.0f, gridMinY = 0.0f;
  mutable int gridW = 0, gridH = 0;
  mutable const CollisionShape* gridBuiltData = nullptr;
  mutable size_t gridBuiltSize = 0;
  bool broadPhase = true;
  void ensureGrid() const;
  // Indices of the shapes whose box may overlap [minX,maxX]x[minY,maxY], in
  // their original order (so results match the full scan).
  const std::vector<uint32_t>& shapesNear(float minX, float minY, float maxX,
                                          float maxY) const;

  bool terrainBlocks(float x, float y, float radius) const {
    return terrain && terrain->blocksBody(x, y, radius);
  }

  // Check if player AABB intersects with collision shape
  bool intersects(float px, float py, float radius,
                  const CollisionShape& shape) const;

  // Swept AABB collision for smooth sliding
  void resolveCollision(float oldX, float oldY, float& newX, float& newY,
                        float radius, const CollisionShape& shape) const;
};
