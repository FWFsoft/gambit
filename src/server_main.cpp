#include <cstdlib>
#include <cassert>
#include <csignal>
#include <memory>
#include <string>

#include "CollisionSystem.h"
#include "EventBus.h"
#include "GameLoop.h"
#include "ItemRegistry.h"
#include "Logger.h"
#include "MatchDirector.h"
#include "NetworkServer.h"
#include "CameraMoment.h"
#include "ServerGameState.h"
#include "TiledMap.h"
#include "WorldConfig.h"
#include "config/NetworkConfig.h"
#include "transport/ENetServerTransport.h"

volatile bool serverRunning = true;

void signalHandler(int signum) { serverRunning = false; }

int main(int argc, char* argv[]) {
  Logger::init();

  //   --map <path.tmx>    map to host (clients must load the same one)
  //   --instance          a dungeon run (default map instance0.tmx)
  std::string mapPath = "assets/maps/planet.tmx";
  for (int i = 1; i < argc; i++) {
    std::string arg = argv[i];
    if (arg == "--map" && i + 1 < argc) mapPath = argv[++i];
    if (arg == "--pack-trial") MatchDirector::packTrialMode = true;
    if (arg == "--training") MatchDirector::trainingMode = true;
    if (arg == "--instance") MatchDirector::instanceMode = true;
    // Debug: play a camera moment (assets/camera_moments.csv) once in the
    // first fight, after an optional number of seconds (default 8).
    if (arg == "--exit-now") {
      // Debug: win the instance run a few seconds in (default 5), the crew
      // near the exit, to reach the ending quickly.
      ServerGameState::debugExitNowSec = 5.0f;
      if (i + 1 < argc && argv[i + 1][0] != '-') {
        ServerGameState::debugExitNowSec =
            static_cast<float>(std::atof(argv[++i]));
      }
    }
    if (arg == "--moment" && i + 1 < argc) {
      ServerGameState::debugMoment = argv[++i];
      if (i + 1 < argc && argv[i + 1][0] != '-') {
        ServerGameState::debugMomentDelaySec =
            static_cast<float>(std::atof(argv[++i]));
      }
    }
  }
  bool mapNamed = false;
  for (int i = 1; i < argc; i++) {
    if (std::string(argv[i]) == "--map") mapNamed = true;
  }
  if (MatchDirector::trainingMode && !mapNamed) {
    mapPath = "assets/maps/training.tmx";
  }
  if (MatchDirector::instanceMode && !mapNamed) {
    mapPath = "assets/maps/instance0.tmx";  // INSTANCE_0.md
  }
  signal(SIGINT, signalHandler);

  // Load item definitions
  if (!ItemRegistry::instance().loadFromCSV("assets/items.csv")) {
    Logger::error("Failed to load items.csv - inventory will be empty");
  }

  auto transport = std::make_unique<ENetServerTransport>();
  NetworkServer server(std::move(transport));
  if (!server.initialize(Config::Network::SERVER_BIND_ADDRESS,
                         Config::Network::PORT)) {
    return EXIT_FAILURE;
  }

  TiledMap map;
  if (!map.load(mapPath)) {
    Logger::error("Failed to load map: " + mapPath);
    return EXIT_FAILURE;
  }
  Logger::info("Hosting map " + mapPath);
  CameraMoments::loadGlobalOrDie(
      "assets/camera_moments.csv",
      [&map](const std::string& name, float& x, float& y) {
        return map.findMarker(name, x, y);
      });
  if (!ServerGameState::debugMoment.empty() &&
      CameraMoments::table().indexOf(ServerGameState::debugMoment) == 0) {
    Logger::error("--moment: no camera moment named '" +
                  ServerGameState::debugMoment + "'");
    return EXIT_FAILURE;
  }
  if (!ServerGameState::debugMoment.empty() &&
      !CameraMoments::table()
           .byIndex(CameraMoments::table().indexOf(ServerGameState::debugMoment))
           ->onThisMap) {
    Logger::error("--moment: '" + ServerGameState::debugMoment +
                  "' looks at something this map does not have");
    return EXIT_FAILURE;
  }
  ServerGameState::hostedMap = mapPath;

  CollisionSystem collisionSystem(map.getCollisionShapes(), &map.terrain());
  Logger::info("Collision system initialized with " +
               std::to_string(map.getCollisionShapes().size()) + " shapes");

  GameLoop gameLoop;
  WorldConfig world(map.getWorldWidth(), map.getWorldHeight(), &collisionSystem,
                    &map);
  ServerGameState gameState(&server, world);

  // Subscribe to UpdateEvent to process network events
  EventBus::instance().subscribe<UpdateEvent>([&](const UpdateEvent& e) {
    server.poll();  // Process network events

    if (!serverRunning) {
      gameLoop.stop();
    }
  });

  // Run the game loop (which will drive ServerGameState updates)
  gameLoop.run();

  Logger::info("Server shutting down");
  return EXIT_SUCCESS;
}
