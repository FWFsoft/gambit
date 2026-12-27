// WASM Client Entry Point
// Browser-compatible version of the game client
// Uses stub transport for MVP (no networking yet)

#include <memory>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "AnimationAssetLoader.h"
#include "AnimationSystem.h"
#include "ArenaClient.h"
#include "ArenaView.h"
#include "Camera.h"
#include "CameraMomentClient.h"
#include "CharacterRegistry.h"
#include "CharacterSelectionState.h"
#include "ClientPrediction.h"
#include "CollisionDebugRenderer.h"
#include "CollisionSystem.h"
#include "CombatSystem.h"
#include "DamageNumberSystem.h"
#include "EffectTracker.h"
#include "EnemyInterpolation.h"
#include "EventBus.h"
#include "GameLoop.h"
#include "GameSession.h"
#include "GameStateManager.h"
#include "InputSystem.h"
#include "ItemRegistry.h"
#include "Logger.h"
#include "LookStudy.h"
#include "MapSelectionState.h"
#include "MatchDirector.h"
#include "MilesTerminalUi.h"
#include "MusicSystem.h"
#include "MusicZoneDebugRenderer.h"
#include "NetworkClient.h"
#include "NetworkProtocol.h"
#include "Objective.h"
#include "ObjectiveDebugRenderer.h"
#include "PlayerProfile.h"
#include "PromptsClient.h"
#include "RemotePlayerInterpolation.h"
#include "RenderSystem.h"
#include "RunEndingClient.h"
#include "Settings.h"
#include "SfxSystem.h"
#include "Text.h"
#include "TileRenderer.h"
#include "TiledMap.h"
#include "TitleScreen.h"
#include "UISystem.h"
#include "Window.h"
#include "WorldConfig.h"
#include "config/ScreenConfig.h"
#include "config/TimingConfig.h"

int main(int argc, char* argv[]) {
  Logger::init();

  // Pick the text language before anything reads text (include/Text.h).
  {
    Settings saved;
    saved.load(Settings::path());
    Text::setLocale(saved.language);
  }
  Logger::info("=== WASM Client Starting ===");

  // Load item definitions
  if (!ItemRegistry::instance().loadFromCSV("assets/items.csv")) {
    Logger::error("Failed to load items.csv - inventory will be empty");
  }

  // The browser build is the link a friend opens: it plays what the team
  // plays, the Instance 0 dungeon run (the native client's --embedded
  // --instance), not the old planet arena.
  MatchDirector::instanceMode = true;
  MapSelectionState::instance().setSelectedMap(INSTANCE_MAP);

  // First boot: the press on the title rolls into the crash and the tutorial
  // (same as the native client).
  // The player's save lives on the IDBFS mount (web/idbfs_pre.js).
  PlayerProfile::store().open(PlayerProfile::defaultPath(-1),
                              static_cast<float>(Config::Screen::WIDTH),
                              static_cast<float>(Config::Screen::HEIGHT));
  {
    if (Title::opensOnTutorial(PlayerProfile::store().get().tutorialCompleted,
                               false)) {
      Title::setFirstBoot(true);
      MatchDirector::openingCrash = true;
    }
  }

  // Create embedded game session (client + server in same process)
  auto gameSession = GameSession::create();
  if (!gameSession) {
    Logger::error("Failed to create embedded game session");
    return EXIT_FAILURE;
  }

  NetworkClient& client = *gameSession->getClient();

  // The title until the tutorial is finished, the home screen after (same as
  // the native client).
  GameStateManager::instance().transitionTo(
      Title::launchState(PlayerProfile::store().get().tutorialCompleted));

  Window window("Gambit WASM", Config::Screen::WIDTH, Config::Screen::HEIGHT);
  window.initImGui();
  GameLoop gameLoop;

  // Map is already loaded by GameSession, but we need a reference for rendering
  TiledMap map;
  std::string mapPath = MapSelectionState::instance().getSelectedMapPath();
  LookStudy::useMap(mapPath);
  if (!map.load(mapPath)) {
    Logger::error("Failed to load map: " + mapPath);
    return EXIT_FAILURE;
  }

  CollisionSystem collisionSystem(map.getCollisionShapes(), &map.terrain());
  Logger::info("Collision system initialized");

  Camera camera(Config::Screen::WIDTH, Config::Screen::HEIGHT);
  camera.setWorldBounds(map.getWorldWidth(), map.getWorldHeight());

  CollisionDebugRenderer collisionDebugRenderer(&camera, &collisionSystem);
  MusicZoneDebugRenderer musicZoneDebugRenderer(&camera, &map);

  uint32_t localPlayerId = 1;  // Fixed player ID for embedded mode
  WorldConfig world(map.getWorldWidth(), map.getWorldHeight(),
                    &collisionSystem);
  ClientPrediction clientPrediction(&client, localPlayerId, world);

  clientPrediction.setupObjectiveEventHandlers();

  ObjectiveDebugRenderer objectiveDebugRenderer(&camera, &clientPrediction);

  InputSystem inputSystem(&clientPrediction, &collisionDebugRenderer,
                          &musicZoneDebugRenderer, &objectiveDebugRenderer);
  inputSystem.setCamera(&camera);
  clientPrediction.setCamera(&camera);

  AnimationSystem animationSystem;
  MusicSystem musicSystem(&clientPrediction, &map);
  // Hit sounds; MusicSystem has opened the audio device.
  SfxSystem sfxSystem(&clientPrediction);

  RemotePlayerInterpolation remoteInterpolation(localPlayerId,
                                                &animationSystem);
  EnemyInterpolation enemyInterpolation(&animationSystem);
  CombatSystem combatSystem(&client, &clientPrediction, &enemyInterpolation);

  RenderSystem renderSystem(&window, &clientPrediction, &remoteInterpolation,
                            &enemyInterpolation, &camera, &map,
                            &collisionDebugRenderer, &musicZoneDebugRenderer,
                            &objectiveDebugRenderer);

  DamageNumberSystem damageNumberSystem(&camera,
                                        renderSystem.getSpriteRenderer());
  EffectTracker effectTracker;
  UISystem uiSystem(&window, &clientPrediction, &client, &damageNumberSystem,
                    &effectTracker, &remoteInterpolation, &enemyInterpolation,
                    &camera);

  // The match as the client sees it, and the view that draws it.
  static ArenaClient arenaClient;
  // Music follows the match: phase, the party's state, the biome.
  musicSystem.setArena(&arenaClient);
  static ArenaView arenaView(&arenaClient, &clientPrediction, &effectTracker,
                             &camera);
  uiSystem.setArenaView(&arenaView);
  arenaView.useMeterLayout(&PlayerProfile::store());
  // Scripted camera moments: the in-page server can start one, so this
  // client must play it (shared with the native client).
  CameraMoments::setUpClient(camera, map, clientPrediction, arenaClient);
  // The dungeon exit's ending: the overworld b-roll and the title
  // (RunEndingClient.h).
  RunEnding::setUpClient(clientPrediction, arenaClient);
  // One-time tutorial prompts: on for a first boot; the seen file may not
  // save, which is harmless.
  Prompts::setUpClient(arenaClient, clientPrediction, -1, Title::firstBoot(),
                       false);
  // MILES' keyboard.
  MilesTerminalUi::setUpClient(arenaClient, clientPrediction);
  // Esc closes the settings panel or suit screen before it pauses.
  inputSystem.setOverlayCloser(
      [&uiSystem](GameState state) { return uiSystem.closeTopOverlay(state); });
  // The look: dark world, light pools, cast shadows, bloom and grade.
  arenaView.setPresentation(renderSystem.getPresentation());
  arenaView.setProps(&map.getProps());
  uiSystem.setPresentation(renderSystem.getPresentation());
  renderSystem.setLegacyEntityRendering(false);

  // Load local player animations
  Player& localPlayer = clientPrediction.getLocalPlayerMutable();
  AnimationAssetLoader::loadPlayerAnimations(
      *localPlayer.getAnimationController(), "assets/player_animated.png");
  animationSystem.registerEntity(&localPlayer);

  // Default player appearance
  localPlayer.r = 255;
  localPlayer.g = 255;
  localPlayer.b = 255;
  localPlayer.characterId = 0;

  // Add test items to inventory
  localPlayer.inventory[0] = ItemStack(1, 5);
  localPlayer.inventory[1] = ItemStack(2, 3);
  localPlayer.inventory[2] = ItemStack(3, 1);

  // Subscribe to UpdateEvent
  EventBus::instance().subscribe<UpdateEvent>([&](const UpdateEvent& e) {
    window.pollEvents();

    // Tick the embedded game session (processes both server and client)
    gameSession->tick();

    if (!window.isOpen()) {
      gameLoop.stop();
    }

    if (e.frameNumber % Config::Timing::LOG_FRAME_INTERVAL == 0) {
      Logger::debug("Frame: " + std::to_string(e.frameNumber));
    }
  });

  Logger::info("Starting game loop");
  gameLoop.run();

  Logger::info("=== WASM Client Shutting Down ===");
  return EXIT_SUCCESS;
}
