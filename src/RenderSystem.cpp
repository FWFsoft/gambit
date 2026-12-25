#include "RenderSystem.h"

#include <SDL2/SDL_image.h>
#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>

#ifndef __EMSCRIPTEN__
#include <zlib.h>
#endif

#include "GameStateManager.h"
#include "Letterbox.h"
#include "Logger.h"
#include "OpenGLUtils.h"
#include "PresentationLayer.h"
#include "RunEndingClient.h"
#include "Texture.h"
#include "TextureManager.h"
#include "config/LookConfig.h"
#include "config/PlayerConfig.h"
#include "config/ScreenConfig.h"

RenderSystem::~RenderSystem() = default;

RenderSystem::RenderSystem(Window* window, ClientPrediction* clientPrediction,
                           RemotePlayerInterpolation* remoteInterpolation,
                           EnemyInterpolation* enemyInterpolation,
                           Camera* camera, TiledMap* tiledMap,
                           CollisionDebugRenderer* collisionDebugRenderer,
                           MusicZoneDebugRenderer* musicZoneDebugRenderer,
                           ObjectiveDebugRenderer* objectiveDebugRenderer)
    : window(window),
      clientPrediction(clientPrediction),
      remoteInterpolation(remoteInterpolation),
      enemyInterpolation(enemyInterpolation),
      camera(camera),
      tiledMap(tiledMap),
      collisionDebugRenderer(collisionDebugRenderer),
      musicZoneDebugRenderer(musicZoneDebugRenderer),
      objectiveDebugRenderer(objectiveDebugRenderer) {
  // Initialize sprite renderer
  spriteRenderer = std::make_unique<SpriteRenderer>();

  // Create a white pixel texture for colored rectangles
  whitePixelTexture = std::make_unique<Texture>();
  whitePixelTexture->createWhitePixel();

  // Set up orthographic projection
  glm::mat4 projection =
      glm::ortho(Config::Screen::ORTHO_LEFT, Config::Screen::ORTHO_RIGHT,
                 Config::Screen::ORTHO_BOTTOM, Config::Screen::ORTHO_TOP,
                 Config::Screen::ORTHO_NEAR, Config::Screen::ORTHO_FAR);
  spriteRenderer->setProjection(projection);

  // Enable blending for transparency
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  // Create tile renderer with sprite renderer and white pixel texture
  tileRenderer = std::make_unique<TileRenderer>(camera, spriteRenderer.get(),
                                                whitePixelTexture.get());

  // The look: offscreen scene, light map, bloom and grade.
  presentation = std::make_unique<PresentationLayer>();
  tileRenderer->setPresentation(presentation.get());

  // Try to load animated player sprite sheet (fallback to colored rectangle if
  // not found)
  playerTexture = TextureManager::instance().get("assets/player_animated.png");
  if (!playerTexture) {
    Logger::info("Player sprite sheet not found, using colored rectangles");
    playerTexture = whitePixelTexture.get();
  }

  // Load ship sprite
  shipTexture = TextureManager::instance().get("assets/ship.png");
  if (!shipTexture) {
    Logger::info("Ship sprite not found");
  }

  Logger::info("RenderSystem initialized with OpenGL");

  EventBus::instance().subscribe<RenderEvent>(
      [this](const RenderEvent& e) { onRender(e); });
}

// The overworld arrives (RunEnding::setUpClient) while the crew walks to the
// exit: build its part of the ground now, so the b-roll's first frame does
// not. Gone again when the ending is over.
void RenderSystem::prepareOverworld() {
  RunEnding::Scene& scene = RunEnding::scene();
  const TiledMap* planet = scene.overworld.map();
  if (!planet) {
    overworldTiles.reset();
    overworldPrimed = false;
    return;
  }
  if (overworldPrimed) return;
  overworldPrimed = true;  // one try: a failure leaves the b-roll to the void
  auto tiles = std::make_unique<TileRenderer>(camera, spriteRenderer.get(),
                                              whitePixelTexture.get());
  tiles->setPresentation(presentation.get());
  if (!tiles->adoptTextures(*tileRenderer)) {
    Logger::info("Overworld b-roll: the tileset is not up yet, no overworld");
    return;
  }
  tiles->setOpenGround(true);
  const RunEnding::Region region = RunEnding::regionOf("exit_broll");
  if (region.valid) {
    tiles->setRegion(region.minX, region.maxX, region.minY, region.maxY);
  }
  const Uint32 t0 = SDL_GetTicks();
  tiles->prime(*planet);
  Logger::info("Overworld b-roll: ground built in " +
               std::to_string(SDL_GetTicks() - t0) + " ms");
  overworldTiles = std::move(tiles);
}

void RenderSystem::onRender(const RenderEvent& e) {
  prepareOverworld();
  // Menus never draw the match behind them (it keeps running on the server).
  GameState currentState = GameStateManager::instance().getCurrentState();
  if (!showsMatchWorld(currentState)) {
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    return;
  }

  SDL_Window* sdlWindow = window->getWindow();

  const Player& localPlayer = clientPrediction->getLocalPlayer();
  // Locked (or Space held): centred on the hero as predicted this frame.
  // Unlocked: the camera stays where InputSystem panned it.
  // On high ground the hero is drawn lifted: centre on where they are drawn.
  if (tiledMap && tiledMap->terrain().isDeep()) {
    // LookStudy "rooms": the hero's own floor is the level drawn at zero.
    const TerrainGrid& ground = tiledMap->terrain();
    ground.setOrigin(ground.absoluteLiftAt(localPlayer.x, localPlayer.y));
  }
  if (camera->isFollowing()) {
    float lift = tiledMap
                     ? tiledMap->terrain().liftAt(localPlayer.x, localPlayer.y)
                     : 0.0f;
    camera->follow(localPlayer.x, localPlayer.y - lift);
  }

  // With the look on, the world goes to the presentation layer's scene
  // target and reaches the screen when ArenaView / UISystem resolve it.
  const bool lookOn = presentation->beginScene(*camera);

  // Night sky beyond the map. The scene's alpha is its emissive mask (what
  // blooms), so it starts at 0 and the floor must not write to it.
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  const float dark = tiledMap && tiledMap->terrain().isDeep()
                         ? 0.4f
                         : 1.0f;  // LookStudy "rooms"
  glClearColor(Config::Look::VOID_R * dark, Config::Look::VOID_G * dark,
               Config::Look::VOID_B * dark, lookOn ? 0.0f : 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  if (lookOn) glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);

  if (!legacyEntities) {
    // Arena mode: ground only. Everything standing on it is drawn by
    // ArenaView during the UI pass.
    if (RunEnding::scene().showing && overworldTiles) {
      // The ending's b-roll: the open world, not the dungeon. Nothing else
      // of the dungeon's ground (debug overlays) is drawn over it.
      overworldTiles->render(*RunEnding::scene().overworld.map(),
                             [](float, float) {});
      glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
      OpenGLUtils::checkGLError("RenderSystem::onRender");
      return;
    }
    tileRenderer->render(*tiledMap, [](float, float) {});
    if (musicZoneDebugRenderer) musicZoneDebugRenderer->render();
    if (collisionDebugRenderer) {
      collisionDebugRenderer->render();
      if (tiledMap) {
        collisionDebugRenderer->renderMapBounds(tiledMap->getWorldWidth(),
                                                tiledMap->getWorldHeight());
      }
    }
    if (objectiveDebugRenderer) objectiveDebugRenderer->render();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    OpenGLUtils::checkGLError("RenderSystem::onRender");
    return;
  }

  // Gather all players
  std::vector<Player> allPlayers;

  // Add local player if alive
  if (localPlayer.isAlive()) {
    allPlayers.push_back(localPlayer);
  }

  auto remotePlayerIds = remoteInterpolation->getRemotePlayerIds();
  for (uint32_t playerId : remotePlayerIds) {
    Player remotePlayer;
    if (remoteInterpolation->getInterpolatedState(playerId, e.interpolation,
                                                  remotePlayer)) {
      // Skip dead players
      if (remotePlayer.isDead()) {
        continue;
      }
      allPlayers.push_back(remotePlayer);
    }
  }

  // Gather all enemies (with frustum culling for performance)
  std::vector<Enemy> allEnemies;
  if (enemyInterpolation) {
    auto enemyIds = enemyInterpolation->getEnemyIds();

    for (uint32_t enemyId : enemyIds) {
      Enemy enemy;
      if (enemyInterpolation->getInterpolatedState(enemyId, e.interpolation,
                                                   enemy)) {
        // Skip dead enemies
        if (enemy.state == ::EnemyState::Dead) {
          continue;
        }

        // Frustum culling: Check if enemy is potentially visible on screen
        // Use generous bounds to account for isometric projection
        int screenX, screenY;
        camera->worldToScreen(enemy.x, enemy.y, screenX, screenY);

        // Cull enemies far off-screen (beyond 200px margin)
        if (screenX < -200 || screenX > Config::Screen::WIDTH + 200 ||
            screenY < -200 || screenY > Config::Screen::HEIGHT + 200) {
          continue;
        }

        allEnemies.push_back(enemy);
      }
    }
  }

  // Fixed world position for the ship
  constexpr float SHIP_WORLD_X = 400.0f;
  constexpr float SHIP_WORLD_Y = 300.0f;

  // Collect all entities with their depths for sorting
  struct EntityToRender {
    float depth;
    enum Type { Player, Enemy, WorldItem, Ship } type;
    union {
      const ::Player* player;
      const ::Enemy* enemy;
      const ::WorldItem* worldItem;
      struct {
        float x, y;
      } shipPos;
    };
  };

  // Get world items from client prediction
  const auto& worldItems = clientPrediction->getWorldItems();

  std::vector<EntityToRender> entitiesToRender;
  entitiesToRender.reserve(allPlayers.size() + allEnemies.size() +
                           worldItems.size() + 1);

  for (const Player& player : allPlayers) {
    EntityToRender entity;
    entity.depth = player.x + player.y;
    entity.type = EntityToRender::Player;
    entity.player = &player;
    entitiesToRender.push_back(entity);
  }

  for (const Enemy& enemy : allEnemies) {
    EntityToRender entity;
    entity.depth = enemy.x + enemy.y;
    entity.type = EntityToRender::Enemy;
    entity.enemy = &enemy;
    entitiesToRender.push_back(entity);
  }

  for (const auto& [id, worldItem] : worldItems) {
    EntityToRender entity;
    entity.depth = worldItem.x + worldItem.y;
    entity.type = EntityToRender::WorldItem;
    entity.worldItem = &worldItem;
    entitiesToRender.push_back(entity);
  }

  {
    EntityToRender entity;
    entity.depth = SHIP_WORLD_X + SHIP_WORLD_Y;
    entity.type = EntityToRender::Ship;
    entity.shipPos = {SHIP_WORLD_X, SHIP_WORLD_Y};
    entitiesToRender.push_back(entity);
  }

  // Sort by depth (back to front for painter's algorithm)
  std::sort(entitiesToRender.begin(), entitiesToRender.end(),
            [](const EntityToRender& a, const EntityToRender& b) {
              return a.depth < b.depth;
            });

  // Render tiles first, then all entities in depth order (single callback)
  tileRenderer->render(*tiledMap, [&](float minDepth, float maxDepth) {
    // Draw objective zones first (as ground markers)
    const auto& objectives = clientPrediction->getObjectives();
    for (const auto& [id, objective] : objectives) {
      drawObjective(objective);
    }

    // Render all entities in sorted order
    for (const auto& entity : entitiesToRender) {
      if (entity.type == EntityToRender::Player) {
        drawPlayer(*entity.player);
      } else if (entity.type == EntityToRender::Enemy) {
        drawEnemy(*entity.enemy);
      } else if (entity.type == EntityToRender::WorldItem) {
        drawWorldItem(*entity.worldItem);
      } else if (entity.type == EntityToRender::Ship) {
        drawShip(entity.shipPos.x, entity.shipPos.y);
      }
    }
  });

  // Render music zone debug overlay (if enabled)
  if (musicZoneDebugRenderer) {
    musicZoneDebugRenderer->render();
  }

  // Render collision debug overlay (if enabled)
  if (collisionDebugRenderer) {
    collisionDebugRenderer->render();
    // Also render map bounds in debug mode
    if (tiledMap) {
      collisionDebugRenderer->renderMapBounds(tiledMap->getWorldWidth(),
                                              tiledMap->getWorldHeight());
    }
  }

  // Render objective debug overlay (if enabled)
  if (objectiveDebugRenderer) {
    objectiveDebugRenderer->render();
  }

  // NOTE: Buffer swap moved to GameLoop to ensure UI renders after game world
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  OpenGLUtils::checkGLError("RenderSystem::onRender");
}

void RenderSystem::drawPlayer(const Player& player) {
  int screenX, screenY;
  camera->worldToScreen(player.x, player.y, screenX, screenY);

  if (playerTexture) {
    // If using actual sprite, render without color tint
    // If using white pixel fallback, tint with player color
    bool isPlaceholder = (playerTexture == whitePixelTexture.get());

    float r = isPlaceholder ? player.r / 255.0f : 1.0f;
    float g = isPlaceholder ? player.g / 255.0f : 1.0f;
    float b = isPlaceholder ? player.b / 255.0f : 1.0f;

    // Use animation frame if animation controller exists
    const AnimationController* controller = player.getAnimationController();
    if (controller && !isPlaceholder) {
      int srcX, srcY, srcW, srcH;
      controller->getCurrentFrame(srcX, srcY, srcW, srcH);

      spriteRenderer->drawRegion(
          *playerTexture, screenX - Config::Player::SIZE / 2.0f,
          screenY - Config::Player::SIZE / 2.0f, Config::Player::SIZE,
          Config::Player::SIZE, srcX, srcY, srcW, srcH, r, g, b, 1.0f);
    } else {
      // Fallback to full sprite (for placeholder or if no animation)
      spriteRenderer->draw(
          *playerTexture, screenX - Config::Player::SIZE / 2.0f,
          screenY - Config::Player::SIZE / 2.0f, Config::Player::SIZE,
          Config::Player::SIZE, r, g, b, 1.0f);
    }
  }

  // Render health bar above player
  drawHealthBar(screenX, screenY - Config::Player::SIZE / 2.0f - 10,
                player.health, Config::Player::MAX_HEALTH);
}

void RenderSystem::drawEnemy(const Enemy& enemy) {
  int screenX, screenY;
  camera->worldToScreen(enemy.x, enemy.y, screenX, screenY);

  // Render enemy sprite (POC: use player sprite with red tint)
  const AnimationController* controller = enemy.getAnimationController();
  if (controller && playerTexture) {
    int srcX, srcY, srcW, srcH;
    controller->getCurrentFrame(srcX, srcY, srcW, srcH);

    // Red tint for enemies
    spriteRenderer->drawRegion(
        *playerTexture, screenX - Config::Player::SIZE / 2.0f,
        screenY - Config::Player::SIZE / 2.0f, Config::Player::SIZE,
        Config::Player::SIZE, srcX, srcY, srcW, srcH, 1.0f, 0.3f, 0.3f,
        1.0f  // Red tint (R=1.0, G=0.3, B=0.3)
    );
  }

  // Render health bar
  drawHealthBar(screenX, screenY - 20, enemy.health, enemy.maxHealth);
}

void RenderSystem::drawWorldItem(const WorldItem& worldItem) {
  int screenX, screenY;
  camera->worldToScreen(worldItem.x, worldItem.y, screenX, screenY);

  // Render as 16x16 gold square (placeholder for now)
  constexpr float ITEM_SIZE = 16.0f;
  glm::vec4 color(1.0f, 0.84f, 0.0f, 1.0f);  // Gold color

  spriteRenderer->draw(*whitePixelTexture,
                       static_cast<float>(screenX - ITEM_SIZE / 2),
                       static_cast<float>(screenY - ITEM_SIZE / 2), ITEM_SIZE,
                       ITEM_SIZE, color.r, color.g, color.b, color.a);
}

void RenderSystem::drawShip(float worldX, float worldY) {
  if (!shipTexture) return;

  int screenX, screenY;
  camera->worldToScreen(worldX, worldY, screenX, screenY);

  constexpr float SHIP_W = 96.0f;
  constexpr float SHIP_H = 96.0f;

  spriteRenderer->draw(*shipTexture, static_cast<float>(screenX) - SHIP_W / 2,
                       static_cast<float>(screenY) - SHIP_H / 2, SHIP_W, SHIP_H,
                       1.0f, 1.0f, 1.0f, 1.0f);
}

void RenderSystem::drawHealthBar(int x, int y, float health, float maxHealth) {
  constexpr int BAR_WIDTH = 32;
  constexpr int BAR_HEIGHT = 4;

  float healthPercent = health / maxHealth;
  int filledWidth = static_cast<int>(BAR_WIDTH * healthPercent);

  // Background (black)
  spriteRenderer->draw(*whitePixelTexture, x - BAR_WIDTH / 2, y, BAR_WIDTH,
                       BAR_HEIGHT, 0.0f, 0.0f, 0.0f, 0.8f);

  // Foreground (green to red gradient based on health)
  float r = 1.0f - healthPercent;  // More red when low health
  float g = healthPercent;         // More green when high health

  spriteRenderer->draw(*whitePixelTexture, x - BAR_WIDTH / 2, y, filledWidth,
                       BAR_HEIGHT, r, g, 0.0f, 1.0f);
}

void RenderSystem::drawObjective(const ClientObjective& objective) {
  int screenX, screenY;
  camera->worldToScreen(objective.x, objective.y, screenX, screenY);

  // Choose color based on state
  float r, g, b, alpha;
  switch (objective.state) {
    case ObjectiveState::Inactive:
      r = 1.0f;
      g = 1.0f;
      b = 0.2f;  // Yellow
      alpha = 0.3f;
      break;
    case ObjectiveState::InProgress:
      r = 0.2f;
      g = 0.6f;
      b = 1.0f;  // Blue
      alpha = 0.4f;
      break;
    case ObjectiveState::Completed:
      r = 0.2f;
      g = 1.0f;
      b = 0.2f;  // Green
      alpha = 0.2f;
      break;
    default:
      r = 0.5f;
      g = 0.5f;
      b = 0.5f;  // Gray
      alpha = 0.3f;
      break;
  }

  // Draw a diamond shape for the objective zone
  // We approximate by drawing a rotated square (4 triangles from center)
  // For simplicity, draw as a filled circle approximation using multiple
  // rectangles

  // Draw as a series of horizontal bars to approximate a circle/diamond
  float radius = objective.radius;
  constexpr int NUM_SEGMENTS = 16;

  for (int i = 0; i < NUM_SEGMENTS; i++) {
    // Calculate Y offset for this segment
    float t =
        (static_cast<float>(i) / (NUM_SEGMENTS - 1)) * 2.0f - 1.0f;  // -1 to 1
    float yOffset = t * radius;

    // Width at this Y (diamond shape: width = radius - |yOffset|)
    float width = radius - std::abs(yOffset);
    if (width <= 0) continue;

    // Convert to screen coordinates
    // In isometric view, we need to account for the projection
    int segScreenX, segScreenY;
    camera->worldToScreen(objective.x, objective.y + yOffset, segScreenX,
                          segScreenY);

    // Draw horizontal bar at this Y level
    spriteRenderer->draw(
        *whitePixelTexture, static_cast<float>(segScreenX - width),
        static_cast<float>(segScreenY - 2), width * 2.0f, 4.0f, r, g, b, alpha);
  }

  // Draw a small icon in the center based on objective type
  float iconR, iconG, iconB;
  if (objective.type == ObjectiveType::AlienScrapyard) {
    iconR = 0.8f;
    iconG = 0.6f;
    iconB = 0.2f;  // Orange/brown for scrapyard
  } else {
    iconR = 1.0f;
    iconG = 0.2f;
    iconB = 0.2f;  // Red for outpost
  }

  // Draw center marker (small square)
  constexpr float ICON_SIZE = 12.0f;
  spriteRenderer->draw(*whitePixelTexture,
                       static_cast<float>(screenX - ICON_SIZE / 2),
                       static_cast<float>(screenY - ICON_SIZE / 2), ICON_SIZE,
                       ICON_SIZE, iconR, iconG, iconB, 0.9f);

  // Draw progress ring for in-progress objectives
  if (objective.state == ObjectiveState::InProgress &&
      objective.progress > 0.0f) {
    // Draw a progress indicator arc (simplified as a bar below the icon)
    float progressWidth = ICON_SIZE * 2.0f * objective.progress;
    spriteRenderer->draw(
        *whitePixelTexture, static_cast<float>(screenX - ICON_SIZE),
        static_cast<float>(screenY + ICON_SIZE / 2 + 4), progressWidth, 4.0f,
        0.2f, 1.0f, 0.2f, 0.9f);  // Green progress bar
  }
}

#ifndef __EMSCRIPTEN__
namespace {

// A PNG of top-down RGBA rows, written as RGB at zlib's fastest level.
// SDL_image's writer took about 0.45 s for a 1280x720 frame, most of a
// demo recording's time (tools/demo/); this takes a small part of that.
bool writeFastPng(const std::string& path, const uint8_t* rgba, int width,
                  int height, int pitch) {
  std::vector<uint8_t> raw(static_cast<size_t>(height) * (1 + width * 3));
  size_t o = 0;
  // Filter "Up" (each byte less the one above it): the world is mostly
  // dark and even, so this packs about three times smaller than none.
  for (int y = 0; y < height; y++) {
    raw[o++] = 2;  // filter: Up
    const uint8_t* row = rgba + static_cast<size_t>(y) * pitch;
    const uint8_t* above =
        y > 0 ? rgba + static_cast<size_t>(y - 1) * pitch : nullptr;
    for (int x = 0; x < width; x++) {
      for (int c = 0; c < 3; c++) {
        const uint8_t up = above ? above[x * 4 + c] : 0;
        raw[o++] = static_cast<uint8_t>(row[x * 4 + c] - up);
      }
    }
  }
  uLongf packedSize = compressBound(static_cast<uLong>(raw.size()));
  std::vector<uint8_t> packed(packedSize);
  if (compress2(packed.data(), &packedSize, raw.data(),
                static_cast<uLong>(raw.size()), Z_BEST_SPEED) != Z_OK) {
    return false;
  }
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  auto be32 = [](uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v >> 24);
    p[1] = static_cast<uint8_t>(v >> 16);
    p[2] = static_cast<uint8_t>(v >> 8);
    p[3] = static_cast<uint8_t>(v);
  };
  auto chunk = [&](const char* type, const uint8_t* data, uint32_t size) {
    uint8_t head[8];
    be32(head, size);
    std::memcpy(head + 4, type, 4);
    uLong crc = crc32(0L, head + 4, 4);
    if (size > 0) crc = crc32(crc, data, size);
    uint8_t tail[4];
    be32(tail, static_cast<uint32_t>(crc));
    std::fwrite(head, 1, 8, f);
    if (size > 0) std::fwrite(data, 1, size, f);
    std::fwrite(tail, 1, 4, f);
  };
  static const uint8_t SIGNATURE[8] = {0x89, 'P',  'N',  'G',
                                       '\r', '\n', 0x1A, '\n'};
  std::fwrite(SIGNATURE, 1, 8, f);
  uint8_t ihdr[13];
  be32(ihdr, static_cast<uint32_t>(width));
  be32(ihdr + 4, static_cast<uint32_t>(height));
  ihdr[8] = 8;   // bit depth
  ihdr[9] = 2;   // colour type: RGB
  ihdr[10] = 0;  // compression
  ihdr[11] = 0;  // filter method
  ihdr[12] = 0;  // no interlace
  chunk("IHDR", ihdr, 13);
  chunk("IDAT", packed.data(), static_cast<uint32_t>(packedSize));
  chunk("IEND", nullptr, 0);
  const bool ok = std::ferror(f) == 0;
  return std::fclose(f) == 0 && ok;
}

}  // namespace
#endif

void RenderSystem::captureScreenshot(const std::string& path) {
  // Ensure output directory exists
  std::filesystem::path filePath(path);
  if (filePath.has_parent_path()) {
    std::filesystem::create_directories(filePath.parent_path());
  }

  // Read pixels from OpenGL framebuffer
  // The whole framebuffer: on a display with more pixels than points
  // (Retina) it is larger than the game's 1280x720, and reading only that
  // much would save the bottom-left corner.
  int width = Config::Screen::WIDTH;
  int height = Config::Screen::HEIGHT;
  if (SDL_Window* current = SDL_GL_GetCurrentWindow()) {
    int drawW = 0, drawH = 0;
    SDL_GL_GetDrawableSize(current, &drawW, &drawH);
    if (drawW > 0 && drawH > 0) {
      width = drawW;
      height = drawH;
    }
  }
  // Just the picture: full screen on another shape has bars around it.
  int readX = 0, readY = 0;
  const Letterbox::Rect box = Letterbox::rect();
  if (box.w > 0 && box.h > 0 && box.x + box.w <= width &&
      box.y + box.h <= height) {
    readX = box.x;
    readY = box.y;
    width = box.w;
    height = box.h;
  }

  std::vector<uint8_t> pixels(width * height * 4);
  glReadPixels(readX, readY, width, height, GL_RGBA, GL_UNSIGNED_BYTE,
               pixels.data());

  // Create SDL surface from pixel data
  SDL_Surface* surface =
      SDL_CreateRGBSurfaceFrom(pixels.data(), width, height, 32, width * 4,
                               0x000000FF, 0x0000FF00, 0x00FF0000, 0xFF000000);

  if (!surface) {
    Logger::error("Failed to create surface for screenshot: " +
                  std::string(SDL_GetError()));
    return;
  }

  // Flip image vertically (OpenGL has origin at bottom-left)
  SDL_Surface* flipped = SDL_CreateRGBSurface(
      0, width, height, 32, 0x000000FF, 0x0000FF00, 0x00FF0000, 0xFF000000);

  if (!flipped) {
    SDL_FreeSurface(surface);
    Logger::error("Failed to create flipped surface: " +
                  std::string(SDL_GetError()));
    return;
  }

  SDL_LockSurface(surface);
  SDL_LockSurface(flipped);

  uint8_t* srcPixels = static_cast<uint8_t*>(surface->pixels);
  uint8_t* dstPixels = static_cast<uint8_t*>(flipped->pixels);

  for (int y = 0; y < height; y++) {
    memcpy(dstPixels + y * flipped->pitch,
           srcPixels + (height - 1 - y) * surface->pitch, width * 4);
  }

  SDL_UnlockSurface(flipped);
  SDL_UnlockSurface(surface);

  // Save to PNG using atomic write (write to temp file, then rename)
  // This prevents race conditions where readers get partial/corrupt files
  std::string tempPath = path + ".tmp";
#ifndef __EMSCRIPTEN__
  const bool saved =
      writeFastPng(tempPath, dstPixels, width, height, flipped->pitch);
#else
  const bool saved = IMG_SavePNG(flipped, tempPath.c_str()) == 0;
#endif
  if (!saved) {
    Logger::error("Failed to save screenshot to " + path + ": " +
                  std::string(IMG_GetError()));
  } else {
    // Atomic rename - ensures readers never see partial file
    std::error_code ec;
    std::filesystem::rename(tempPath, path, ec);
    if (ec) {
      Logger::error("Failed to rename screenshot temp file: " + ec.message());
    } else {
      Logger::debug("Screenshot saved to " + path);
    }
  }

  SDL_FreeSurface(flipped);
  SDL_FreeSurface(surface);
}
