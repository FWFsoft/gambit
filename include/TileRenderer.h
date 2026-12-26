#pragma once

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif

#include <functional>
#include <glm/glm.hpp>
#include <vector>

#include "Camera.h"
#include "SpriteRenderer.h"
#include "Texture.h"
#include "TiledMap.h"

class PresentationLayer;

using PlayerRenderCallback =
    std::function<void(float minDepth, float maxDepth)>;

class TileRenderer {
 public:
  TileRenderer(Camera* camera, SpriteRenderer* spriteRenderer,
               Texture* whitePixel);
  ~TileRenderer();
  void render(const TiledMap& map, PlayerRenderCallback playerCallback);

  // With a presentation layer the floor takes the look's world values and
  // is lit by its light map whenever a scene is open.
  void setPresentation(const PresentationLayer* layer) { presentation = layer; }

  // A second renderer for another map on the same tileset (the dungeon exit's
  // overworld b-roll): takes the tileset and the ground detail from the one
  // that has already drawn, so nothing is decoded again, and draws only the
  // tiles whose centre lies inside the world rectangle (the b-roll's path).
  // Call both before the first render. False if `from` has not drawn yet.
  bool adoptTextures(const TileRenderer& from);
  void setRegion(float minX, float maxX, float minY, float maxY);
  // Open country: grounds grade into each other, water at its banks too, and
  // none of the dungeon's look is drawn on it. Call before prime().
  void setOpenGround(bool on) { openGround = on; }
  // Builds the vertices now, so the first frame that shows the map does not.
  void prime(const TiledMap& map);

 private:
  Camera* camera;
  SpriteRenderer* spriteRenderer;
  Texture* whitePixel;
  Texture* tilesetTexture;  // Managed by TextureManager, not owned
  const PresentationLayer* presentation = nullptr;  // not owned

  // Batched rendering
  GLuint shaderProgram;
  GLuint VAO, VBO;
  GLint uniformProjection;
  GLint uniformCameraPos;
  GLint uniformScreenCenter;
  GLint uniformZoom;
  GLint uniformLook;
  GLint uniformViewportSize;
  GLint uniformViewportOrigin;
  GLint uniformDetailParams;
  GLint uniformWaterParams;
  GLuint detailTexture = 0;  // ground detail array, 0 if the map has none
  bool ownsDetail = true;    // false: borrowed from another renderer
  bool hasRegion = false;
  bool openGround = false;
  float regionMinX = 0.0f, regionMaxX = 0.0f, regionMinY = 0.0f,
        regionMaxY = 0.0f;
  // x, y, u, v, shade, ground x, ground y, material layer
  static constexpr int FLOATS_PER_VERTEX = 8;
  std::vector<float> batchVertices;
  bool batchBuilt;        // Cache flag - tiles are static
  bool verticesUploaded;  // Cache flag - vertices uploaded to GPU
  size_t vboCapacity;     // Current VBO buffer capacity in floats

  void initBatchRenderer();
  void buildTileBatch(const TiledMap& map);
  void renderBatch();
  void addTerrainTile(const TerrainGrid& terrain, int tileX, int tileY,
                      float worldX, float worldY, int tileWidth, int tileHeight,
                      float u1, float v1, float u2, float v2, float layer);
  void loadDetail(const std::string& tilesetPath);
  static float slopeShade(const TerrainGrid& terrain, int cx, int cy);
  void gridToWorld(const TiledMap& map, int tileX, int tileY, float& worldX,
                   float& worldY);
  void buildStudy(const TiledMap& map);  // LookStudy
  GLuint studyTextures[4] = {0, 0, 0, 0};
  float liftOrigin = 0.0f;  // LookStudy "rooms" (TerrainGrid::setOrigin)
};
