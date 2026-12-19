#pragma once

#include <string>
#include <tmxlite/Map.hpp>
#include <tmxlite/ObjectGroup.hpp>
#include <tmxlite/TileLayer.hpp>
#include <vector>

#include "CollisionShape.h"
#include "EnemySpawn.h"
#include "MusicZone.h"
#include "Objective.h"
#include "PlayerSpawn.h"
#include "TerrainGrid.h"

class TiledMap {
 public:
  TiledMap() = default;

  bool load(const std::string& filepath);

  int getWidth() const { return mapWidth; }
  int getHeight() const { return mapHeight; }
  int getTileWidth() const { return tileWidth; }
  int getTileHeight() const { return tileHeight; }
  int getWorldWidth() const;
  int getWorldHeight() const;
  const std::vector<const tmx::TileLayer*>& getTileLayers() const {
    return tileLayers;
  }
  const std::vector<CollisionShape>& getCollisionShapes() const {
    return collisionShapes;
  }
  const std::vector<MusicZone>& getMusicZones() const { return musicZones; }
  const std::vector<EnemySpawn>& getEnemySpawns() const { return enemySpawns; }
  const std::vector<PlayerSpawn>& getPlayerSpawns() const {
    return playerSpawns;
  }
  const std::vector<Objective>& getObjectives() const { return objectives; }
  // Height, walkability and regions (flat and open on maps without them).
  const TerrainGrid& terrain() const { return terrainGrid; }
  // Set dressing from the "Props" object layer.
  const std::vector<MapProp>& getProps() const { return props; }
  // A float map property (Tiled: Map > Map Properties), or `fallback`.
  float getMapFloat(const std::string& name, float fallback) const;
  bool hasShipPosition() const { return hasShip; }
  // Where the ship can land (layer "CrashSites", objects "Site_<n>"), by
  // index n. Each match lands on one; its camps, objectives, spawns and hull
  // carry that index as their "site" property. Empty on one-site maps.
  struct CrashSite {
    float x = 0.0f, y = 0.0f;
  };
  const std::vector<CrashSite>& getCrashSites() const { return crashSites; }
  // Any named object on any object layer, by name (camera moments look at
  // these). The position is in world coordinates, like the rest; a shape
  // gives its centre. False if there is no such name.
  bool findMarker(const std::string& name, float& x, float& y) const;
  float getShipX() const { return shipX; }
  float getShipY() const { return shipY; }

  // Tileset information
  std::string getTilesetImagePath() const;
  int getTilesetColumns() const;
  int getTilesetSpacing() const;
  const tmx::Map& getTmxMap() const { return tmxMap; }

 private:
  tmx::Map tmxMap;
  int mapWidth = 0;
  int mapHeight = 0;
  int tileWidth = 0;
  int tileHeight = 0;
  std::vector<const tmx::TileLayer*> tileLayers;
  std::vector<CollisionShape> collisionShapes;
  std::vector<MusicZone> musicZones;
  std::vector<EnemySpawn> enemySpawns;
  std::vector<PlayerSpawn> playerSpawns;
  std::vector<Objective> objectives;
  std::vector<CrashSite> crashSites;
  TerrainGrid terrainGrid;
  std::vector<MapProp> props;
  struct Marker {
    std::string name;
    float x, y;
  };
  std::vector<Marker> markers;
  float shipX = 0.0f;
  float shipY = 0.0f;
  bool hasShip = false;

  void extractCollisionShapes();
  void extractEnemySpawns();
  void extractPlayerSpawns();
  void extractShip();
  void extractObjectives();
  void extractTerrain();
  void extractProps();
  void extractMarkers();
};
