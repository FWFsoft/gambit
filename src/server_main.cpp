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
#include "MapSelectionState.h"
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
  //   --instance          a dungeon run (default map INSTANCE_MAP)
  //   --allow-debug       obey debug commands from clients (off when hosted)
  //   --port <n>          UDP port to listen on (default 1234), for a second
  //                       server on one machine or a test
  std::string mapPath = "assets/maps/planet.tmx";
  uint16_t port = Config::Network::PORT;
  // A hosted server refuses debug commands (skip phase, god mode, spawns,
  // free infusions) unless started with --allow-debug.
  ServerGameState::debugCommandsAllowed = false;
  for (int i = 1; i < argc; i++) {
    std::string arg = argv[i];
    if (arg == "--allow-debug") ServerGameState::debugCommandsAllowed = true;
    if (arg == "--map" && i + 1 < argc) mapPath = argv[++i];
    if (arg == "--port" && i + 1 < argc) {
      const int p = std::atoi(argv[++i]);
      if (p < 1 || p > 65535) {
        Logger::error("--port takes a number from 1 to 65535");
        return EXIT_FAILURE;
      }
      port = static_cast<uint16_t>(p);
    }
    if (arg == "--pack-trial") MatchDirector::packTrialMode = true;
    if (arg == "--training") MatchDirector::trainingMode = true;
    if (arg == "--instance") MatchDirector::instanceMode = true;
    // Debug: the CPU pilot flies the humans' heroes too, so a run with
    // no one at the keys still fights (use with --exit-now for real numbers).
    if (arg == "--autopilot") ServerGameState::autopilotHumans = true;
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
    mapPath = INSTANCE_MAP;  // INSTANCE_0.md
  }
  // A hosted instance run (the testers' Direct): four humans lock in and it
  // starts; fewer only when an admin client starts it (MatchDirector.h).
  if (MatchDirector::instanceMode && !MatchDirector::trainingMode) {
    MatchDirector::fullCrewHumans = static_cast<int>(std::size(Arena::CREW_ROLES));
    Logger::info("Hosted run: starts at " +
                 std::to_string(MatchDirector::fullCrewHumans) +
                 " humans locked in, or when an admin client starts it");
  }
  Logger::info(ServerGameState::debugCommandsAllowed
                   ? "Debug commands: allowed (--allow-debug)"
                   : "Debug commands: refused (start with --allow-debug to allow)");
  signal(SIGINT, signalHandler);

  // Load item definitions
  if (!ItemRegistry::instance().loadFromCSV("assets/items.csv")) {
    Logger::error("Failed to load items.csv - inventory will be empty");
  }

  auto transport = std::make_unique<ENetServerTransport>();
  NetworkServer server(std::move(transport));
  if (!server.initialize(Config::Network::SERVER_BIND_ADDRESS,
                         port)) {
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
