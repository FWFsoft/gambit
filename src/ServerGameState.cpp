#include "ServerGameState.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

#include "AbilitySystem.h"
#include "CollisionSystem.h"
#include "CpuBuilds.h"
#include "CrewSpacing.h"
#include "EnemySystem.h"
#include "MatchDirector.h"
#include "ItemRegistry.h"
#include "Logger.h"
#include "NetworkServer.h"
#include "RunRecap.h"
#include "TiledMap.h"
#include "config/GameplayConfig.h"
#include "config/PlayerConfig.h"
#include "config/TimingConfig.h"

ServerGameState::ServerGameState(NetworkServer* server,
                                 const WorldConfig& world, bool managedCrew,
                                 std::optional<uint32_t> seed)
    : server(server),
      worldWidth(world.width),
      worldHeight(world.height),
      collisionSystem(world.collisionSystem),
      playerSpawns(nullptr),
      serverTick(0),
      siteRng(seed ? *seed : std::random_device{}()),
      nextWorldItemId(1) {
  // Initialize player spawns
  if (world.tiledMap != nullptr && !world.tiledMap->getPlayerSpawns().empty()) {
    playerSpawns = &world.tiledMap->getPlayerSpawns();
    Logger::info("Using " + std::to_string(playerSpawns->size()) +
                 " player spawn points");
  }

  // Initialize enemy system (camp guards come from the map; everything else
  // is spawned by the match director)
  enemySystem = std::make_unique<EnemySystem>(
      world.tiledMap != nullptr ? world.tiledMap->getEnemySpawns() : noSpawns);
  // --instance (INSTANCE_0.md): the map's packs carry their kits and pull
  // together.
  if (MatchDirector::instanceMode) {
    const float aggro =
        world.tiledMap != nullptr
            ? world.tiledMap->getMapFloat("aggro_range",
                                          Arena::Tuning::Inst::AGGRO_RANGE)
            : Arena::Tuning::Inst::AGGRO_RANGE;
    enemySystem->setInstance(true, aggro);
  }
  enemySystem->spawnAllEnemies();

  // Initialize effect manager
  effectManager = std::make_unique<EffectManager>();
  Logger::info("EffectManager initialized");

  // Load ship position from map
  tiledMap = world.tiledMap;
  if (world.tiledMap != nullptr && world.tiledMap->hasShipPosition()) {
    shipX = world.tiledMap->getShipX();
    shipY = world.tiledMap->getShipY();
    hasShip = true;
    Logger::info("Ship position loaded: (" + std::to_string(shipX) + ", " +
                 std::to_string(shipY) + ")");
  }

  // A developer's shortcut, to look at one part of an instance without
  // playing up to it: GAMBIT_START_AT=<spawn name> (e.g. P2-02_egg_1)
  // starts the crew beside that spawn (GAMBIT_START_OFFSET: how far). Not for play: the doors behind are
  // still shut.
  if (MatchDirector::instanceMode && world.tiledMap != nullptr) {
    if (const char* at = std::getenv("GAMBIT_START_AT")) {
      for (const EnemySpawn& s : world.tiledMap->getEnemySpawns()) {
        if (s.name != at) continue;
        // GAMBIT_START_OFFSET="dx,dy": where from it (default 0,-260).
        float dx = 0.0f, dy = -260.0f;
        if (const char* off = std::getenv("GAMBIT_START_OFFSET")) {
          char* rest = nullptr;
          dx = std::strtof(off, &rest);
          if (rest && *rest == ',') dy = std::strtof(rest + 1, nullptr);
        }
        shipX = s.x + dx;
        shipY = s.y + dy;
        Logger::info(std::string("GAMBIT_START_AT: the crew starts by ") + at);
      }
    }
  }

  // Isaac's Lifeline bonds to the map's trees, cacti and ruins too, though
  // they never block anyone (the Props layer is set dressing).
  if (world.tiledMap != nullptr && collisionSystem != nullptr) {
    std::vector<CollisionShape> anchors;
    for (const MapProp& prop : world.tiledMap->getProps()) {
      CollisionShape anchor;
      if (CollisionSystem::anchorForProp(prop.kind, prop.x, prop.y, prop.scale,
                                         anchor)) {
        anchors.push_back(anchor);
      }
    }
    Logger::info("Lifeline anchors: " + std::to_string(anchors.size()) +
                 " props");
    collisionSystem->setAnchors(std::move(anchors));
  }

  // Combat + match flow
  abilitySystem = std::make_unique<AbilitySystem>(
      players, enemySystem.get(), effectManager.get(), collisionSystem,
      worldWidth, worldHeight, [this](const GameEventPacket& packet) {
        this->server->broadcastPacket(serialize(packet));
      });
  enemySystem->setCombat(abilitySystem.get());
  enemySystem->setCivilianDropCallback([this](const Enemy& enemy) {
    using namespace Arena::PickupId;
    switch (enemy.type) {
      case Arena::EnemyKind::VenoxaridGrandma:
        spawnWorldItem(GrandmaBagA, enemy.x - 12.0f, enemy.y);
        spawnWorldItem(GrandmaBagB, enemy.x + 12.0f, enemy.y + 4.0f);
        break;
      case Arena::EnemyKind::VenoxaridKid:
        spawnWorldItem(KidLollipop, enemy.x, enemy.y);
        break;
      case Arena::EnemyKind::VenoxaridBusinessman:
        spawnWorldItem(BusinessmanBriefcase, enemy.x - 10.0f, enemy.y);
        spawnWorldItem(BusinessmanPhone, enemy.x + 12.0f, enemy.y + 4.0f);
        break;
      default:
        break;
    }
  });

  MatchDirector::Hooks hooks;
  hooks.spawnPickup = [this](uint32_t itemId, float x, float y) {
    spawnWorldItem(itemId, x, y);
  };
  hooks.clearPickups = [this]() { clearArenaPickups(); };
  hooks.resetWorld = [this]() { resetWorld(); };
  hooks.setShipTier = [this](int tier) {
    if (collisionSystem) collisionSystem->setHullTier(tier);
  };
  hooks.cpuRemoved = [this](uint32_t id) {
    cpuPilots.erase(id);
    cpuBuilds.erase(id);
    this->server->broadcastPacket(serialize(PlayerLeftPacket{PacketType::PlayerLeft, id}));
  };
  hooks.runStarted = [this]() { startMeterRun(); };
  hooks.recapFill = [this](RunRecapPacket& recap) { fillRecap(recap); };
  director = std::make_unique<MatchDirector>(
      players, enemySystem.get(), abilitySystem.get(), shipX, shipY,
      worldWidth, worldHeight, hooks, managedCrew);
  if (world.tiledMap != nullptr) {
    director->setTerrain(&world.tiledMap->terrain());
    director->setZoneScale(world.tiledMap->getMapFloat("zone_scale", 1.0f));
    if (MatchDirector::instanceMode) {
      const TiledMap& map = *world.tiledMap;
      const float required = map.getMapFloat("forces_required", 0.0f);
      assert(required > 0.0f && "--instance needs an instance map");
      director->setInstanceMap(static_cast<int>(required),
                               map.getMapFloat("finish_x", 0.0f),
                               map.getMapFloat("finish_y", 0.0f),
                               map.getMapFloat("finish_r", 0.0f));
      // The way out: a map object named run_exit. --autoplay heroes never
      // walk to it, so the demo and soak runs keep their restart loop.
      float exitX = 0.0f, exitY = 0.0f;
      if (map.findMarker("run_exit", exitX, exitY)) {
        director->setInstanceExit(exitX, exitY);
        // (--exit-now keeps it: that run is meant to reach the ending.)
        director->setExitEnabled(!autopilotHumans || debugExitNowSec >= 0.0f);
      }
      // Boss 1's reveal: the den door and the point just past it. A map
      // without both (a trimmed instance) never plays it.
      Reveal& first = reveals[0];
      first.momentName = BOSS1_MOMENT;
      first.label = "Boss 1 reveal";
      first.mob = Arena::InstanceMob::IronJuggernaut;
      BossReveal::Facts& reveal = first.map;
      reveal.enabled =
          map.findMarker("Den door", reveal.doorX, reveal.doorY) &&
          map.findMarker("boss1_reveal", reveal.thresholdX, reveal.thresholdY);
      // The Altar Fiend's: the point at the mouth of his room and his own
      // spot. There is no door, so "from" is the point on the far side of the
      // threshold from him (only the direction counts), and he is awake only
      // when pulled. A map without both never plays it.
      Reveal& last = reveals[1];
      last.momentName = ALTAR_MOMENT;
      last.label = "Altar Fiend reveal";
      last.mob = Arena::InstanceMob::AltarFiend;
      last.pullsAtEnd = true;
      BossReveal::Facts& altar = last.map;
      float fiendX = 0.0f, fiendY = 0.0f;
      altar.enabled =
          map.findMarker("boss3_reveal", altar.thresholdX, altar.thresholdY) &&
          map.findMarker("B3_altar_fiend", fiendX, fiendY);
      if (altar.enabled) {
        altar.doorX = 2.0f * altar.thresholdX - fiendX;
        altar.doorY = 2.0f * altar.thresholdY - fiendY;
        altar.doorOpen = true;
      }
    }
  }

  if (seed) {
    director->seedRegionLayout(*seed);
    // Crits and other combat rolls follow the seed too (a fixed seed alone
    // made every seeded run the same).
    abilitySystem->reseed(*seed);
  }

  // Every hit on a hero, named, for the combat log and the death recap.
  abilitySystem->setCombatLogFn([this](const CombatLogPacket& log) {
    this->server->broadcastPacket(serialize(log));
  });

  // What a MILES' terminal shows: the prompt to everyone, the names on it to
  // him.
  abilitySystem->setTerminalFn(
      [this](uint32_t to, const std::vector<uint8_t>& packet) {
        if (to == 0) {
          this->server->broadcastPacket(packet);
        } else if (!isCpuPlayer(to)) {
          this->server->send(connOf(to), packet);
        }
      });

  // Damage-over-time ticks show numbers and count toward the source's score.
  effectManager->setDotCallback([this](const EffectManager::DotTick& tick) {
    GameEventPacket number;
    number.kind = tick.isHeal ? GameEventKind::Heal : GameEventKind::Damage;
    number.sourceId = tick.entityId;
    number.sourceIsEnemy = tick.isEnemy;
    number.x = tick.x;
    number.y = tick.y;
    number.value = tick.amount;
    number.param = tick.isEnemy ? 4 : 6;  // 4 = DoT, 2 = on a player
    number.extraId = tick.sourceId;       // who applied it
    this->server->broadcastPacket(serialize(number));
    if (tick.isEnemy && !tick.isHeal) {
      auto it = players.find(tick.sourceId);
      if (it != players.end()) it->second.scoreAccum += tick.amount * 0.12f;
    }
  });

  // Initialize objective system
  if (world.tiledMap != nullptr) {
    objectiveSystem = std::make_unique<ObjectiveSystem>();
    mapObjectives = world.tiledMap->getObjectives();
    // A turret repair is quick; its price is scrap, not time
    // (Arena::Tuning::TURRET_REPAIR_*), whatever the map says.
    for (Objective& objective : mapObjectives) {
      if (objective.type == ObjectiveType::DerelictTurret) {
        objective.interactionTime = Arena::Tuning::TURRET_REPAIR_SECONDS;
      }
    }
    objectiveSystem->initialize(mapObjectives);

    // Set up callbacks for state changes
    objectiveSystem->setStateCallback(
        [this](uint32_t objectiveId, ObjectiveState newState) {
          broadcastObjectiveState(objectiveId);
        });

    objectiveSystem->setProgressCallback(
        [this](uint32_t objectiveId, float progress) {
          broadcastObjectiveState(objectiveId);
        });

    // Set up completion callback for rewards and effects
    objectiveSystem->setCompletionCallback(
        [this](uint32_t objectiveId, uint32_t playerId) {
          const Objective* obj = objectiveSystem->getObjective(objectiveId);
          if (!obj) return;

          // Score, ship repair and loot for the match
          auto completer = players.find(playerId);
          if (director && completer != players.end()) {
            director->onObjectiveCompleted(
                completer->second, obj->type == ObjectiveType::AlienScrapyard,
                obj->x, obj->y);
          }

          // Remove Slow debuff from player (applied during pickup phase).
          // Scrap keeps it: the weight stays until the scrap is banked.
          if (obj->type == ObjectiveType::RecoverProbe && effectManager) {
            effectManager->cleanseDebuff(playerId, EffectType::Slow);
            Logger::info("Removed Slow from player " +
                         std::to_string(playerId) +
                         " on objective completion");
          }

          // CaptureOutpost: disable enemy spawns in radius
          if (obj->type == ObjectiveType::CaptureOutpost && enemySystem) {
            enemySystem->disableSpawnsInRadius(obj->x, obj->y, obj->radius);
          }

          // SalvageMedpacks: spawn healing pickups
          if (obj->type == ObjectiveType::SalvageMedpacks) {
            for (int i = 0; i < 3; i++) {
              float offsetX = (i - 1) * 30.0f;
              spawnWorldItem(1, obj->x + offsetX, obj->y);
            }
            Logger::info("Spawned 3 Health Potions for SalvageMedpacks at (" +
                         std::to_string(obj->x) + ", " +
                         std::to_string(obj->y) + ")");
          }

          // RecoverProbe: it boots and scans; the land around it is mapped
          // for the whole crew (intel, where a scrapyard pays in scrap).
          if (obj->type == ObjectiveType::RecoverProbe) {
            assert(!obj->hasDepositPoint);
            GameEventPacket scan;
            scan.kind = GameEventKind::Reveal;
            scan.x = obj->x;
            scan.y = obj->y;
            scan.value = Arena::Tuning::PROBE_REVEAL_RADIUS;
            scan.sourceId = playerId;
            this->server->broadcastPacket(serialize(scan));
            spawnWorldItem(1, obj->x, obj->y);
            Logger::info("Probe at (" + std::to_string(obj->x) + ", " +
                         std::to_string(obj->y) + ") scanned the land");
          }

          // NoxiousGas: gas disperses, spawn loot at spore location
          if (obj->type == ObjectiveType::NoxiousGas) {
            spawnWorldItem(1, obj->x, obj->y);
            Logger::info("NoxiousGas cleared - loot spawned at (" +
                         std::to_string(obj->x) + ", " +
                         std::to_string(obj->y) + ")");
          }

          // LittleJohn: if guardian still alive, apply Berserk to it
          if (obj->type == ObjectiveType::LittleJohn && enemySystem) {
            if (obj->guardianEnemyId != 0) {
              auto& enemies = enemySystem->getEnemies();
              auto it = enemies.find(obj->guardianEnemyId);
              if (it != enemies.end() &&
                  it->second.state != EnemyState::Dead) {
                effectManager->applyEffect(obj->guardianEnemyId,
                                           EffectType::Berserk, 5, 999999.0f,
                                           0, enemySystem->getEnemies());
                Logger::info("LittleJohn gate opened - guardian " +
                             std::to_string(obj->guardianEnemyId) +
                             " enrages with Berserk x5");
              }
            }
          }

          // DigPitTrap: trap is now armed — no immediate reward
          if (obj->type == ObjectiveType::DigPitTrap) {
            Logger::info("DigPitTrap '" + obj->name +
                         "' armed and waiting for victims");
          }

          // StringTripwire: trap is now armed — no immediate reward
          if (obj->type == ObjectiveType::StringTripwire) {
            Logger::info("StringTripwire '" + obj->name +
                         "' armed and waiting for victims");
          }

          // DerelictTurret: the repair is paid for in scrap and the gun
          // stands up on the ship's roof.
          if (obj->type == ObjectiveType::DerelictTurret && director &&
              completer != players.end()) {
            director->payForTurretRepair(completer->second);
            director->onTurretRepaired(completer->second);
          }

          // SaveTheFrogs: spawn healing pickups at pond
          if (obj->type == ObjectiveType::SaveTheFrogs) {
            float lootX = obj->hasDepositPoint ? obj->depositX : obj->x;
            float lootY = obj->hasDepositPoint ? obj->depositY : obj->y;
            for (int i = 0; i < 2; i++) {
              float offsetX = (i == 0) ? -20.0f : 20.0f;
              spawnWorldItem(1, lootX + offsetX, lootY);
            }
            Logger::info("Spawned frog rescue rewards at pond");
          }
        });

    // Set up stop callback for removing Slow when player stops interacting
    objectiveSystem->setStopCallback(
        [this](uint32_t objectiveId, uint32_t playerId) {
          const Objective* obj = objectiveSystem->getObjective(objectiveId);
          if (!obj) return;

          // Remove Slow debuff when player stops interacting
          if ((obj->type == ObjectiveType::AlienScrapyard ||
               obj->type == ObjectiveType::RecoverProbe) &&
              effectManager) {
            effectManager->cleanseDebuff(playerId, EffectType::Slow);
            Logger::info("Removed Slow from player " +
                         std::to_string(playerId) +
                         " on interaction stop");
          }
        });
  }

  // Subscribe to client connection events
  EventBus::instance().subscribe<ClientConnectedEvent>(
      [this](const ClientConnectedEvent& e) { onClientConnected(e); });

  EventBus::instance().subscribe<ClientDisconnectedEvent>(
      [this](const ClientDisconnectedEvent& e) { onClientDisconnected(e); });

  // Subscribe to network packet events
  EventBus::instance().subscribe<NetworkPacketReceivedEvent>(
      [this](const NetworkPacketReceivedEvent& e) {
        onNetworkPacketReceived(e);
      });

  // Subscribe to update events
  EventBus::instance().subscribe<UpdateEvent>(
      [this](const UpdateEvent& e) { onUpdate(e); });

  // A map with several landing sites: the first match lands on one of them,
  // with only its camps and objectives.
  if (tiledMap != nullptr && !tiledMap->getCrashSites().empty()) {
    resetWorld();
    return;
  }

  // Link LittleJohn guardian enemies now that both systems are initialized
  if (objectiveSystem && enemySystem) {
    initializeLittleJohnGuardians();
  }
}

ServerGameState::~ServerGameState() = default;

void ServerGameState::onClientConnected(const ClientConnectedEvent& e) {
  uint32_t playerId = e.clientId;

  Player player = createPlayer(playerId);
  assignPlayerColor(player, players.size());

  players[playerId] = player;
  director->onPlayerJoined(players[playerId]);
  meterSent.clear();  // the newcomer gets every hero's meters next send

  Logger::info("Player " + std::to_string(playerId) + " joined");

  welcomeNewcomer(e.clientId, playerId);
}

// What a newcomer is told, in order: the map, who they are, who else is
// here, then the world. A rejoined client hears it again as its hero.
void ServerGameState::welcomeNewcomer(uint32_t conn, uint32_t playerId) {
  const Player& player = players.at(playerId);
  // The map first, before anything the client draws on it.
  if (!hostedMap.empty()) {
    MapInfoPacket mapInfo;
    mapInfo.path = hostedMap;
    mapInfo.mode = MatchDirector::instanceMode   ? MapMode::Instance
                   : MatchDirector::trainingMode ? MapMode::Training
                   : MatchDirector::packTrialMode ? MapMode::PackTrial
                                                  : MapMode::Arena;
    server->send(conn, serialize(mapInfo));
  }

  // Send new player's own PlayerJoined packet to them FIRST
  // (so they recognize it as their local player before receiving existing
  // players)
  PlayerJoinedPacket newPlayerPacket;
  newPlayerPacket.playerId = playerId;
  newPlayerPacket.r = player.r;
  newPlayerPacket.g = player.g;
  newPlayerPacket.b = player.b;
  server->send(conn, serialize(newPlayerPacket));

  // Then send existing players to new client
  for (const auto& [existingId, existingPlayer] : players) {
    if (existingId != playerId && !isCpuPlayer(existingId)) {
      PlayerJoinedPacket existingPacket;
      existingPacket.playerId = existingId;
      existingPacket.r = existingPlayer.r;
      existingPacket.g = existingPlayer.g;
      existingPacket.b = existingPlayer.b;
      server->send(conn, serialize(existingPacket));
      Logger::info("Sent existing player " + std::to_string(existingId) +
                   " to new player " + std::to_string(playerId));
    }
  }

  // Broadcast new player join to all clients (new client will ignore duplicate)
  server->broadcastPacket(serialize(newPlayerPacket));

  // Send all objectives to the new client
  if (objectiveSystem) {
    broadcastAllObjectives(conn);
  }

  for (const auto& [id, item] : worldItems) {
    if (!Arena::PickupId::isCivilianProp(item.itemId)) continue;
    ItemSpawnedPacket packet;
    packet.worldItemId = id;
    packet.itemId = item.itemId;
    packet.x = item.x;
    packet.y = item.y;
    server->send(conn, serialize(packet));
  }

  // Send ship position to new client
  if (hasShip) {
    ShipLocationPacket shipPacket;
    shipPacket.x = shipX;
    shipPacket.y = shipY;
    server->send(conn, serialize(shipPacket));
  }

  // A moment in progress: the newcomer joins it where the others are.
  if (moment.running()) sendCameraMoment(conn);

  // The ending is up: the run's recap is theirs too.
  if (director && director->exitState().active()) {
    if (const RunRecapPacket* recap = director->runRecap()) {
      server->send(conn, serialize(*recap));
    }
  }

  // Who is hovering and holding which hero, if a hero select is under way.
  for (const auto& [id, cursor] : lobbyCursors) {
    server->send(conn, serialize(cursor));
  }
}

void ServerGameState::onClientDisconnected(const ClientDisconnectedEvent& e) {
  const uint32_t playerId = heroOf(e.clientId);
  heroOfConn.erase(e.clientId);
  connOfHero.erase(playerId);
  auto it = players.find(playerId);
  // A hero in a run is held for its player's rejoin, if they can say who
  // they are (a token); the CPU flies it meanwhile so the crew is not a
  // hero short.
  const bool inRun = director->phase() != Arena::MatchPhase::Lobby;
  if (it != players.end() && inRun && it->second.characterId != 0 &&
      !isCpuPlayer(playerId) && rejoinToken.count(playerId) != 0) {
    heldMs[playerId] = 0.0f;
    lobbyCursors.erase(playerId);
    Logger::info("Player " + std::to_string(playerId) +
                 " dropped: their hero is held for a rejoin");
    return;
  }
  removePlayer(playerId);
}

// The player is gone for good: their hero leaves the match.
void ServerGameState::removePlayer(uint32_t playerId) {
  players.erase(playerId);
  lastHelpPingTick.erase(playerId);
  lobbyCursors.erase(playerId);
  rejoinToken.erase(playerId);
  heldMs.erase(playerId);
  cpuPilots.erase(playerId);
  director->onPlayerLeft(playerId);
  effectManager->clearEntity(playerId, false);

  Logger::info("Player " + std::to_string(playerId) + " left");

  // Broadcast player left to all clients
  PlayerLeftPacket packet;
  packet.playerId = playerId;

  server->broadcastPacket(serialize(packet));
}

uint32_t ServerGameState::heroOf(uint32_t conn) const {
  auto it = heroOfConn.find(conn);
  return it == heroOfConn.end() ? conn : it->second;
}

uint32_t ServerGameState::connOf(uint32_t hero) const {
  auto it = connOfHero.find(hero);
  return it == connOfHero.end() ? hero : it->second;
}

void ServerGameState::onHello(uint32_t conn, const HelloPacket& hello) {
  // Only a fresh connection says hello, and only once.
  if (heroOfConn.count(conn) != 0 || players.count(conn) == 0) return;
  if (hello.token != 0) {
    for (const auto& [hero, ms] : heldMs) {
      auto t = rejoinToken.find(hero);
      if (t == rejoinToken.end() || t->second != hello.token) continue;
      // Back on their hero: the placeholder made on connect goes, the
      // connection speaks for the hero, and the client hears the welcome
      // again as that hero.
      const uint32_t heroId = hero;
      heldMs.erase(heroId);
      players.erase(conn);
      lobbyCursors.erase(conn);
      director->onPlayerLeft(conn);
      PlayerLeftPacket gone;
      gone.playerId = conn;
      server->broadcastPacket(serialize(gone));
      heroOfConn[conn] = heroId;
      connOfHero[heroId] = conn;
      Player& back = players.at(heroId);
      back.lastInputSequence = 0;  // a fresh client counts from zero
      RejoinedPacket rejoined;
      rejoined.playerId = heroId;
      rejoined.characterId = static_cast<uint8_t>(back.characterId);
      rejoined.token = hello.token;
      server->send(conn, serialize(rejoined));
      welcomeNewcomer(conn, heroId);
      meterSent.clear();
      if (abilitySystem) broadcastInventoryUpdate(heroId);
      Logger::info("Player " + std::to_string(heroId) +
                   " rejoined on connection " + std::to_string(conn));
      return;
    }
  }
  // A fresh join: keep their token, unless another player here has it (two
  // clients from one folder) or they have none; then deal a new one.
  uint64_t token = hello.token;
  for (const auto& [hero, t] : rejoinToken) {
    if (t == token) token = 0;
  }
  while (token == 0) token = tokenRng();
  rejoinToken[conn] = token;
  WelcomePacket welcome;
  welcome.token = token;
  server->send(conn, serialize(welcome));
}

void ServerGameState::releaseHeldHeroes(float dtMs) {
  std::vector<uint32_t> expired;
  for (auto& [hero, ms] : heldMs) {
    ms += dtMs;
    // Held past the wait, or the run is over: let it go.
    if (ms >= REJOIN_HOLD_MS ||
        director->phase() == Arena::MatchPhase::Lobby) {
      expired.push_back(hero);
    }
  }
  for (uint32_t hero : expired) {
    Logger::info("Player " + std::to_string(hero) +
                 " did not rejoin: their hero leaves");
    removePlayer(hero);
  }
}

void ServerGameState::onNetworkPacketReceived(
    const NetworkPacketReceivedEvent& raw) {
  if (raw.size == 0) return;

  // In embedded mode, server and client share the same EventBus.
  // Skip client-side events (clientId == 0) — only process real client messages.
  if (raw.clientId == 0) return;

  PacketType type = static_cast<PacketType>(raw.data[0]);
  if (type == PacketType::Hello) {
    if (raw.size == HELLO_SIZE) {
      onHello(raw.clientId, deserializeHello(raw.data, raw.size));
    }
    return;
  }
  // From here on the sender is their hero (a rejoined connection speaks
  // for the hero it took back).
  const NetworkPacketReceivedEvent e{heroOf(raw.clientId), raw.data, raw.size};

  switch (type) {
    case PacketType::ClientInput:
      processClientInput(e.clientId, e.data, e.size);
      break;

    case PacketType::AttackEnemy:
      // Legacy auto-attack packet. Combat now runs through AbilitySystem
      // from the buttons carried in ClientInput.
      break;

    case PacketType::UseItem:
      processUseItem(e.clientId, e.data, e.size);
      break;

    case PacketType::EquipItem:
      processEquipItem(e.clientId, e.data, e.size);
      break;

    case PacketType::CharacterSelected: {
      if (e.size < 5) {
        Logger::info("Invalid CharacterSelected packet size");
        break;
      }

      CharacterSelectedPacket charPacket =
          deserializeCharacterSelected(e.data, e.size);

      auto playerIt = players.find(e.clientId);
      if (playerIt != players.end()) {
        director->onCharacterSelected(playerIt->second, charPacket.characterId);
        if (charPacket.characterId != 0 && playerIt->second.characterId == 0) {
          CharacterSelectedPacket rejected;
          rejected.characterId = 0;
          server->send(connOf(e.clientId), serialize(rejected));
        }
      }
      break;
    }

    case PacketType::ItemPickupRequest:
      processItemPickupRequest(e.clientId, e.data, e.size);
      break;

    case PacketType::ObjectiveInteract:
      processObjectiveInteract(e.clientId, e.data, e.size);
      break;

    case PacketType::InfusionSlot: {
      if (e.size < 5) break;
      InfusionSlotPacket packet = deserializeInfusionSlot(e.data, e.size);
      auto playerIt = players.find(e.clientId);
      if (playerIt != players.end()) {
        director->onSlotInfusion(playerIt->second,
                                 static_cast<Arena::Genus>(packet.genus),
                                 static_cast<Arena::InfusionPart>(packet.part),
                                 packet.grade, packet.node);
      }
      break;
    }

    case PacketType::InfusionCombine: {
      if (e.size < 5) break;
      InfusionCombinePacket packet = deserializeInfusionCombine(e.data, e.size);
      auto playerIt = players.find(e.clientId);
      if (playerIt != players.end()) {
        director->onCombineInfusion(
            playerIt->second, static_cast<Arena::Genus>(packet.genus),
            packet.grade, static_cast<Arena::InfusionPart>(packet.targetPart),
            static_cast<Arena::InfusionPart>(packet.otherPart));
      }
      break;
    }

    case PacketType::ShipUpgrade: {
      auto playerIt = players.find(e.clientId);
      if (playerIt != players.end()) director->onShipUpgrade(playerIt->second);
      break;
    }

    case PacketType::BuildFieldStation: {
      auto playerIt = players.find(e.clientId);
      if (playerIt != players.end()) {
        director->onBuildFieldStation(playerIt->second);
      }
      break;
    }

    case PacketType::TerminalKey: {
      if (e.size != TERMINAL_KEY_BYTES) break;
      auto playerIt = players.find(e.clientId);
      if (playerIt == players.end() || playerIt->second.characterId == 0) {
        break;
      }
      TerminalKeyPacket key = deserializeTerminalKey(e.data, e.size);
      // A camera moment holds the crew: the key is answered but does
      // nothing, so the client's prompt stays in step.
      if (moment.running()) key.key = 0;
      if (heroTutorial && !heroTutorial->takesKeys()) key.key = 0;
      abilitySystem->terminalKey(playerIt->second, key);
      break;
    }

    case PacketType::HelpPing: {
      // The sender and where they stand come from the server, never from
      // the packet; a player calling again too soon is ignored.
      auto playerIt = players.find(e.clientId);
      if (playerIt == players.end() || playerIt->second.characterId == 0) {
        break;
      }
      const uint32_t cooldownTicks = static_cast<uint32_t>(
          HELP_PING_COOLDOWN_MS / (1000.0f / 60.0f));
      auto last = lastHelpPingTick.find(e.clientId);
      if (last != lastHelpPingTick.end() &&
          serverTick - last->second < cooldownTicks) {
        break;
      }
      lastHelpPingTick[e.clientId] = serverTick;
      HelpPingPacket ping;
      ping.playerId = e.clientId;
      ping.x = playerIt->second.x;
      ping.y = playerIt->second.y;
      server->broadcastPacket(serialize(ping));
      break;
    }

    case PacketType::AbandonMatch: {
      auto playerIt = players.find(e.clientId);
      if (playerIt != players.end()) director->onAbandon(playerIt->second);
      break;
    }

    case PacketType::RestartRun: {
      // The host starts the instance run over, from the entrance.
      auto playerIt = players.find(e.clientId);
      if (playerIt != players.end() && MatchDirector::instanceMode &&
          director->phase() != Arena::MatchPhase::Lobby &&
          director->hostId() == e.clientId) {
        Logger::info("Player " + std::to_string(e.clientId) +
                     " restarted the run");
        director->restartInstanceRun();
      }
      break;
    }

    case PacketType::LobbyCursor: {
      if (e.size != LOBBY_CURSOR_SIZE || players.count(e.clientId) == 0) break;
      LobbyCursorPacket cursor = deserializeLobbyCursor(e.data, e.size);
      cursor.playerId = e.clientId;  // only ever your own
      lobbyCursors[e.clientId] = cursor;
      server->broadcastPacket(serialize(cursor));
      break;
    }

    case PacketType::PlayerReady: {
      if (e.size < PLAYER_READY_BYTES) break;
      PlayerReadyPacket packet = deserializePlayerReady(e.data, e.size);
      auto playerIt = players.find(e.clientId);
      if (playerIt != players.end()) {
        director->onReady(playerIt->second, packet.ready != 0,
                          packet.admin != 0);
      }
      break;
    }

    case PacketType::DebugCommand: {
      if (e.size < 3) break;
      if (!debugCommandsAllowed) {
        // A hosted server without --allow-debug: say so once per player.
        if (debugRefusedLogged.insert(e.clientId).second) {
          Logger::info("Player " + std::to_string(e.clientId) +
                       " sent a debug command; refused (start the server "
                       "with --allow-debug to allow them)");
        }
        break;
      }
      DebugCommandPacket packet = deserializeDebugCommand(e.data, e.size);
      auto playerIt = players.find(e.clientId);
      if (playerIt != players.end() &&
          packet.command ==
              static_cast<uint8_t>(DebugCommandKind::EffectLab) &&
          packet.arg ==
              static_cast<uint8_t>(EffectLabAction::SpawnAllies)) {
        spawnTrainingAllies(playerIt->second);
      } else if (playerIt != players.end()) {
        director->onDebugCommand(
            playerIt->second, static_cast<DebugCommandKind>(packet.command),
            packet.arg);
      }
      break;
    }

    default:
      Logger::info("Unknown packet type: " +
                   std::to_string(static_cast<int>(type)));
      break;
  }
}

void ServerGameState::processClientInput(uint32_t clientId, const uint8_t* data,
                                         size_t size) {
  if (size < CLIENT_INPUT_BYTES) {
    Logger::info("Invalid ClientInput packet size");
    return;
  }
  auto playerIt = players.find(clientId);
  if (playerIt == players.end() || isCpuPlayer(clientId)) return;
  if (autopilotHumans && director && director->inCombat()) return;
  ClientInputPacket input = deserializeClientInput(data, size);
  // The aim comes off the network: a number that is not real (NaN,
  // infinity) keeps the last good aim, and one far outside the map is held
  // to its edge, before anything (targeting, casts, broadcasts) reads it.
  {
    const float bound = std::max(worldWidth, worldHeight);
    auto sane = [bound](float v, float last) {
      if (!std::isfinite(v)) return last;
      return bound > 0.0f ? std::max(-bound, std::min(bound, v)) : v;
    };
    input.aimX = sane(input.aimX, playerIt->second.aimX);
    input.aimY = sane(input.aimY, playerIt->second.aimY);
  }
  if (moment.running()) {
    // A camera moment holds the crew: nothing pressed counts, and the
    // sequence still advances so prediction stays in step.
    input.moveLeft = input.moveRight = input.moveUp = input.moveDown = false;
    input.moveX = input.moveY = 0;
    input.buttons = 0;
    input.attackTargetId = 0;
    input.controlFlags &= ControlFlags::Modern;
    input.hoverAllyId = 0;
    input.selectedEnemyId = 0;
  }
  if (heroTutorial) heroTutorial->filterInput(playerIt->second, input);
  applyClientInput(playerIt->second, input);
}

bool ServerGameState::autopilotHumans = false;
bool ServerGameState::debugCommandsAllowed = true;
float ServerGameState::debugExitNowSec = -1.0f;
std::string ServerGameState::debugMoment;
float ServerGameState::debugMomentDelaySec = 8.0f;
std::string ServerGameState::hostedMap;
bool ServerGameState::useCrewBrain = true;

void ServerGameState::spaceCrew(float dtMs) {
  ::spaceCrew(
      players, dtMs, [](uint32_t id) { return isCpuPlayer(id); },
      [this](const Player& p) {
        return effectManager->calculateModifiers(p.id, false).canMove;
      },
      [this](float& x, float& y) {
        abilitySystem->clampToWorld(x, y);
        return !collisionSystem ||
               collisionSystem->isPositionValid(x, y,
                                                Arena::Tuning::PLAYER_RADIUS);
      });
}

// H3 (#123): CPUs work on their suits toward the build they picked for
// this match, one step at a time, through the same director calls a
// player's packets reach (so only where the suit opens: at the ship, or a
// field station at night).
void ServerGameState::driveCpuSuits(float dtMs) {
  const Arena::MatchPhase phase = director->phase();
  // A new match: every CPU picks again.
  if (phase == Arena::MatchPhase::Intro &&
      lastCpuPhase != Arena::MatchPhase::Intro) {
    cpuBuilds.clear();
  }
  lastCpuPhase = phase;
  if (phase != Arena::MatchPhase::Round &&
      phase != Arena::MatchPhase::Intermission &&
      phase != Arena::MatchPhase::BossFight) {
    return;
  }
  constexpr float CPU_SUIT_STEP_MS = 300.0f;
  cpuSuitTimerMs -= dtMs;
  if (cpuSuitTimerMs > 0.0f) return;
  cpuSuitTimerMs = CPU_SUIT_STEP_MS;
  for (auto& [id, player] : players) {
    if (!isCpuPlayer(id) || player.characterId == 0) continue;
    auto it = cpuBuilds.find(id);
    if (it == cpuBuilds.end()) {
      it = cpuBuilds
               .emplace(id, CpuBuilds::chooseBuildFor(player.characterId,
                                                      cpuRng))
               .first;
      Logger::info("Match: CPU " + std::to_string(id) + " is building " +
                   CpuBuilds::build(it->second).name);
    }
    const CpuBuilds::Action act = CpuBuilds::nextAction(
        player, CpuBuilds::build(it->second), director->round());
    if (act.kind == CpuBuilds::Action::Kind::Slot) {
      director->onSlotInfusion(player, act.genus, act.part, act.grade,
                               act.node);
    } else if (act.kind == CpuBuilds::Action::Kind::Combine) {
      director->onCombineInfusion(player, act.genus, act.grade, act.part,
                                  act.other);
    }
  }
}

void ServerGameState::applyClientInput(Player& player,
                                       const ClientInputPacket& input) {
  const uint32_t playerId = player.id;

  // Validate input sequence (prevent replay attacks)
  if (input.inputSequence <= player.lastInputSequence &&
      player.lastInputSequence != 0) {
    return;
  }
  player.lastInputSequence = input.inputSequence;

  // Aim and ability buttons are consumed by AbilitySystem on the next tick.
  abilitySystem->setInput(player, input.buttons, input.aimX, input.aimY);
  player.hoverAllyId = input.hoverAllyId;
  player.selectedEnemyId = input.selectedEnemyId;
  abilitySystem->setAttackOrder(player, input.attackTargetId,
                                input.controlFlags);

  // A cast roots the hero; a new move order stops it (nothing is spent). A
  // move held since before the cast began does not, until it is let go.
  const bool moveOrder = input.moveLeft || input.moveRight || input.moveUp ||
                         input.moveDown || input.moveX != 0 || input.moveY != 0;
  player.moveHeld = moveOrder;
  if (player.castSlot >= 0) {
    if (!moveOrder) {
      player.castMoveLatch = false;
    } else if (!player.castMoveLatch && !player.isDead()) {
      abilitySystem->cancelCastByMove(player);
    }
  }

  // Mid-dash, a classic move order can still aim a steerable swing (Kade
  // leaping in: where he leaps away to).
  if (player.forcedMs > 0.0f && player.swingReleaseMs > 0.0f &&
      (input.controlFlags & ControlFlags::Modern) == 0 &&
      (input.moveX != 0 || input.moveY != 0)) {
    Kit* kit = abilitySystem->kitFor(player);
    if (kit && kit->swingSteeredByMoves(player)) {
      abilitySystem->steerOrCancelSwing(
          player, MovementInput::fromPacketAxis(input.moveX),
          MovementInput::fromPacketAxis(input.moveY));
    }
  }

  // No walking while dead, still choosing a character, or mid-dash.
  if (player.isDead() || player.characterId == 0 || player.forcedMs > 0.0f ||
      player.kitAnchored) {
    return;
  }

  MovementInput movementInput(input.moveLeft, input.moveRight, input.moveUp,
                              input.moveDown, Config::Timing::TARGET_DELTA_MS,
                              worldWidth, worldHeight, collisionSystem);
  if (director && director->phase() == Arena::MatchPhase::Lobby) {
    movementInput.leashX = director->shipPosX();
    movementInput.leashY = director->shipPosY();
    movementInput.leashRadius = Arena::Tuning::LOBBY_LEASH_RADIUS;
  }
  movementInput.setAnalog(input.moveX, input.moveY);

  // Classic controls: moving before a swing releases cancels it (its attack
  // is not spent); after the release it skips the follow-through. Modern
  // controls are planted instead (AbilitySystem sets speedMult to 0).
  bool moving = input.moveLeft || input.moveRight || input.moveUp ||
                input.moveDown || input.moveX != 0 || input.moveY != 0;
  if (moving && (input.controlFlags & ControlFlags::Modern) == 0) {
    // A move during a steerable wind-up (Kade's leap) aims it; the hero
    // stays put until the swing releases. Otherwise it cancels the swing.
    float dx = MovementInput::fromPacketAxis(input.moveX);
    float dy = MovementInput::fromPacketAxis(input.moveY);
    if (input.moveX == 0 && input.moveY == 0) {
      dx = (input.moveRight ? 1.0f : 0.0f) - (input.moveLeft ? 1.0f : 0.0f);
      dy = (input.moveDown ? 1.0f : 0.0f) - (input.moveUp ? 1.0f : 0.0f);
    }
    if (abilitySystem->steerOrCancelSwing(player, dx, dy)) {
      player.vx = player.vy = 0.0f;
      return;
    }
  }

  // speedMult already folds in effects, kit and infusion bonuses; the same
  // value is sent to the client so prediction matches.
  MovementModifiers modifiers;
  modifiers.speedMultiplier = player.speedMult;
  modifiers.canMove =
      effectManager->calculateModifiers(playerId, false).canMove;

  applyInput(player, movementInput, modifiers);
}

// Every player's held buttons and orders drop to nothing: what they were
// pressing when a moment began (or ended) must not fire on its own.
void ServerGameState::freezeInputs() {
  for (auto& [id, player] : players) {
    abilitySystem->setInput(player, 0, player.aimX, player.aimY);
    abilitySystem->setAttackOrder(player, 0, 0);
    player.moveHeld = false;
  }
}

bool ServerGameState::startCameraMoment(const std::string& name) {
  const int index = CameraMoments::table().indexOf(name);
  if (index != 0 && !CameraMoments::table().byIndex(index)->onThisMap) {
    Logger::error("Camera moment '" + name + "' is for another map");
    return false;
  }
  if (index == 0 || !moment.start(CameraMoments::table(), index)) {
    Logger::error("Camera moment '" + name + "' does not exist");
    return false;
  }
  momentEndPackets = 0;
  freezeInputs();
  Logger::info("Camera moment '" + name + "' starts: the fight waits (" +
               std::to_string(
                   CameraMoments::table().byIndex(index)->duration()) +
               " s)");
  sendCameraMoment(0);
  return true;
}

// conn 0: everyone. The moment is state, not an event: it is sent every tick
// while it runs, so a client that joins late or misses a packet is caught up
// by the next one.
void ServerGameState::sendCameraMoment(uint32_t conn) {
  CameraMomentPacket packet;
  packet.index = static_cast<uint8_t>(moment.running() ? moment.index() : 0);
  packet.elapsed = moment.running() ? moment.elapsed() : 0.0f;
  if (conn == 0) {
    server->broadcastPacket(serialize(packet));
  } else {
    server->send(conn, serialize(packet));
  }
}

bool ServerGameState::updateCameraMoment(float dtMs) {
  // The debug flag: once, after a human has been in a fight a while.
  if (!debugMoment.empty() && !debugMomentFired && !moment.running() &&
      director && director->inCombat()) {
    bool humanPlaying = false;
    for (const auto& [id, player] : players) {
      if (!isCpuPlayer(id) && player.characterId != 0) humanPlaying = true;
    }
    if (humanPlaying) {
      debugMomentClock += dtMs / 1000.0f;
      if (debugMomentClock >= debugMomentDelaySec) {
        debugMomentFired = true;
        startCameraMoment(debugMoment);
      }
    }
  }
  if (moment.running()) {
    const bool still = moment.tick(dtMs / 1000.0f);
    if (still) {
      sendCameraMoment(0);
      return true;
    }
    // It ran out this tick. The crew wakes with nothing held, and the
    // clients are told it is over a few times in case one is lost.
    freezeInputs();
    momentEndPackets = 3;
    Logger::info("Camera moment ends: the fight resumes");
    revealMomentEnded();
  }
  if (momentEndPackets > 0) {
    momentEndPackets--;
    sendCameraMoment(0);
  }
  return false;
}

void ServerGameState::updateRunEnding(float dtMs) {
  if (!director || !MatchDirector::instanceMode) return;
  // The debug flag: win the run a few seconds in.
  // (Back in the lobby it arms again: a second run is won the same way.)
  if (!director->inCombat()) {
    debugExitFired = false;
    debugExitClock = 0.0f;
  }
  if (debugExitNowSec >= 0.0f && !debugExitFired && director->inCombat()) {
    bool humanPlaying = false;
    for (const auto& [id, player] : players) {
      if (!isCpuPlayer(id) && player.characterId != 0) humanPlaying = true;
    }
    if (humanPlaying) {
      debugExitClock += dtMs / 1000.0f;
      if (debugExitClock >= debugExitNowSec) {
        debugExitFired = true;
        director->debugFinishRun();
      }
    }
  }
  const RunExit::Stage stage = director->exitState().stage();
  if (stage == RunExit::Stage::Broll && !brollRunning && !moment.running()) {
    // The countdown ran out: the b-roll, on every screen at once. If the
    // moment is missing, go straight to the title picture.
    brollRunning = startCameraMoment(EXIT_MOMENT);
    if (!brollRunning) director->onExitBrollEnded();
  } else if (brollRunning && !moment.running()) {
    brollRunning = false;
    director->onExitBrollEnded();
  } else if (stage == RunExit::Stage::None) {
    brollRunning = false;
  }
}

// The bosses' reveals (BossReveal.h, DECISIONS.md "A door into Boss 1" and
// "The Altar Fiend's roar"). The rule is BossReveal::decide, one rule for both
// bosses; this gathers each one's facts. It lives in the instance map (its
// markers), not in the real run's mode, so any run on that map has it (the
// tutorials will). Nothing here touches a cooldown, health or the boss: the
// moment holds the whole fight still, like any other.
void ServerGameState::updateBossReveal() {
  if (!director || !MatchDirector::instanceMode) return;
  const MatchDirector::InstanceRun& run = director->instanceRun();
  if (!director->inCombat() || run.finished) return;
  for (Reveal& reveal : reveals) {
    if (!reveal.map.enabled) continue;
    const bool altar = reveal.mob == Arena::InstanceMob::AltarFiend;
    BossReveal::Facts facts = reveal.map;
    if (!altar) facts.doorOpen = (run.doorsOpen & 1u) != 0;  // the den door
    facts.seen = altar ? run.altarSeen : run.bossSeen;
    facts.momentRunning = moment.running();
    for (const auto& [id, e] : enemySystem->getEnemies()) {
      if (e.state == EnemyState::Dead) continue;
      if (e.mob == reveal.mob) {
        // The Juggernaut stands idle until pulled; the Fiend stands at his
        // post (campGuard) until pulled or hurt.
        facts.bossAsleep = altar ? e.campGuard : e.state == EnemyState::Idle;
      } else if (e.state == EnemyState::Chase ||
                 e.state == EnemyState::Attack) {
        facts.fightOn = true;
      }
    }
    for (const auto& [id, player] : players) {
      if (player.characterId == 0) continue;
      facts.heroes.push_back({player.x, player.y, !player.isDead()});
    }
    const BossReveal::Verdict verdict = BossReveal::decide(facts);
    if (verdict == BossReveal::Verdict::Wait) continue;
    if (altar) {
      director->markAltarSeen();
    } else {
      director->markBossSeen();
    }
    if (verdict == BossReveal::Verdict::Skip) {
      Logger::info(std::string(reveal.label) + ": he is awake, no reveal");
      continue;
    }
    Logger::info(std::string(reveal.label) +
                 ": a hero is through, the moment starts");
    if (startCameraMoment(reveal.momentName)) momentReveal = &reveal;
    return;  // one moment at a time
  }
}

// The moment ran out. A reveal that ends in a pull (the Altar Fiend's roar)
// wakes him now and puts him on the nearest living hero: the same pull a
// tank's first hit makes, with every attack still on its own timer and
// telegraph. This is the one place the tutorial run will change: it will end
// the run here (a closing line, the fade home) instead of pulling.
void ServerGameState::revealMomentEnded() {
  Reveal* reveal = momentReveal;
  momentReveal = nullptr;
  if (!reveal || !reveal->pullsAtEnd) return;
  float bossX = 0.0f, bossY = 0.0f;
  bool found = false;
  for (const auto& [id, e] : enemySystem->getEnemies()) {
    if (e.mob == reveal->mob && e.state != EnemyState::Dead && e.campGuard) {
      bossX = e.x;
      bossY = e.y;
      found = true;
    }
  }
  if (!found) return;
  uint32_t nearest = 0;
  float best = 1e18f;
  for (const auto& [id, player] : players) {
    if (player.characterId == 0 || player.isDead()) continue;
    const float d = std::hypot(player.x - bossX, player.y - bossY);
    if (d < best) {
      best = d;
      nearest = id;
    }
  }
  if (nearest == 0) return;  // nobody left standing: he stays at his post
  enemySystem->pullInstanceBoss(reveal->mob, nearest);
  Logger::info(std::string(reveal->label) + ": the roar ends, he is pulled");
}

void ServerGameState::onUpdate(const UpdateEvent& e) {
  serverTick++;
  updateRunEnding(e.deltaTime);
  updateBossReveal();

  // A scripted camera moment holds the fight still: no enemy acts, no
  // cooldown, effect, projectile, ground zone or damage over time advances,
  // and the run's clocks wait with them.
  if (updateCameraMoment(e.deltaTime)) {
    broadcastStateUpdate();
    return;
  }

  // A hero tutorial freezes the fight the same way, at the moment it teaches.
  if (MatchDirector::tutorialMode && director->inCombat()) {
    if (!heroTutorial) startHeroTutorial();
    if (heroTutorial->tick(e.deltaTime)) {
      broadcastStateUpdate();
      return;
    }
  }

  // React to everything that died since the last tick: score, loot, kit
  // hooks, objectives, and telling the clients.
  handleEnemyDeaths();

  // Deaths from damage over time last tick reach the kits first: a kit
  // that cheats death (Gravon's blade) must do so before the match counts
  // the team as down.
  abilitySystem->settleDeaths();

  // Match flow: phases, spawns, the zone, the ship, revives.
  director->update(e.deltaTime);
  sendRecap();  // the tick a run is won
  // Instance doors follow the run (clients follow MatchState).
  if (MatchDirector::instanceMode && collisionSystem) {
    collisionSystem->setDoorsOpen(director->instanceRun().doorsOpen);
  }
  if (MatchDirector::trainingMode && !MatchDirector::tutorialMode) {
    updateHealerDrill(e.deltaTime);
  }
  releaseHeldHeroes(e.deltaTime);
  // (--autopilot stops flying once the run is won: the crew near the exit
  // would bake a navmesh over the whole level on this thread and stall the
  // server for seconds, dropping the clients the ending is meant to show.)
  const bool debugEndingStill = autopilotHumans && director->instanceRun().finished;
  if (director->inCombat() && !debugEndingStill &&
      (director->hasCpuCrew() || autopilotHumans || !heldMs.empty())) {
    const auto match = director->buildState();
    if (useCrewBrain && !crewBrain) {
      crewBrain = std::make_unique<CrewBrain>(collisionSystem, worldWidth,
                                              worldHeight);
      // --autoplay: the pilot drives the humans' heroes too, so the brain
      // leads them as its own (else it waits on a "human" tank to pull).
      crewBrain->setInstance(MatchDirector::instanceMode);
      // The brain leads CPU heroes, and humans' too under --autoplay or
      // while their player is away (held for a rejoin).
      crewBrain->setCpuCheck([this](uint32_t id) {
        return autopilotHumans || isCpuPlayer(id) || isHeldForRejoin(id);
      });
    }
    if (crewBrain) {
      crewBrain->setObjectives(objectiveSystem.get());
      crewBrain->setEffects(effectManager.get());
      crewBrain->setCombat(abilitySystem.get());
      crewBrain->update(players, enemySystem->getEnemies(), match,
                        e.deltaTime);
    }
    for (auto& [id, player] : players) {
      cpuPilots[id].setBrain(crewBrain.get());
      if (!isCpuPlayer(id)) {
        // Humans fly themselves, unless --autoplay, or they dropped and
        // their hero waits for them (the pilot keeps its place meanwhile).
        const bool piloted = autopilotHumans || isHeldForRejoin(id);
        if (!piloted || player.characterId == 0) continue;
        player.lastInputSequence = 0;  // the pilot keeps its own count
      }
      auto input = cpuPilots[id].drive(
          player, players, enemySystem->getEnemies(), match, collisionSystem,
          cpuRng, e.deltaTime, serverTick + id);
      applyClientInput(player, input);
      for (const TerminalKeyPacket& key : cpuPilots[id].terminalKeys()) {
        abilitySystem->terminalKey(player, key);
      }
      // The crew brain sent it to work an objective and it is in reach:
      // the same start a player's ObjectiveInteract gets.
      if (cpuPilots[id].interactRequest() != 0) {
        startObjectiveInteraction(id);
      }
    }
  }
  driveCpuSuits(e.deltaTime);
  spaceCrew(e.deltaTime);

  // Player abilities, projectiles, ground zones.
  abilitySystem->update(e.deltaTime);

  // Enemy AI (attacks go through AbilitySystem's damage pipeline).
  enemySystem->update(e.deltaTime, players, effectManager.get());

  // Effects (DoT/HoT, duration ticking)
  effectManager->update(e.deltaTime, players, enemySystem->getEnemies(),
                        enemySystem.get());

  // Objective side effects: gas damage, LittleJohn activation
  if (objectiveSystem && effectManager) {
    updateObjectiveSideEffects(e.deltaTime);
  }

  // Update objective system (handles interaction timers)
  if (objectiveSystem) {
    // Stop work by anyone who walked out of range, went down or left the
    // match, before the timers tick: nobody finishes a job they are no
    // longer doing (a turret repair is paid from scrap they would have
    // dropped).
    auto interactions =
        objectiveSystem->getPlayerInteractions();  // copy — stopInteraction
                                                   // mutates
    for (const auto& [playerId, objId] : interactions) {
      auto playerIt = players.find(playerId);
      const Objective* obj = objectiveSystem->getObjective(objId);
      if (playerIt == players.end()) {
        objectiveSystem->stopInteraction(playerId);  // disconnected
      } else if (obj) {
        const Player& worker = playerIt->second;
        if (!obj->isInRange(worker.x, worker.y) || worker.isDead() ||
            worker.characterId == 0) {
          objectiveSystem->stopInteraction(playerId);
        }
      }
    }
    objectiveSystem->update(e.deltaTime);

    for (const auto& [playerId, player] : players) {
      if (player.isAlive()) {
        objectiveSystem->deliverOnArrival(playerId, player.x, player.y);
      }
    }
  }

  processArenaPickups();

  // Broadcast state update every frame
  broadcastStateUpdate();
  broadcastMeters(e.deltaTime);
}

MeterLedgerPacket ServerGameState::meterTotals(uint32_t heroId) const {
  static_assert(AbilitySystem::Ledger::N == METER_SOURCES,
                "the meter packet carries every ledger bucket");
  MeterLedgerPacket out;
  out.heroId = heroId;
  out.run = meterRun;
  const auto& ledgers = abilitySystem->ledgers();
  auto it = ledgers.find(heroId);
  if (it == ledgers.end()) return out;
  const AbilitySystem::Ledger& l = it->second;
  auto whole = [](float v) {
    return static_cast<uint32_t>(std::max(0.0f, std::round(v)));
  };
  for (int i = 0; i < METER_SOURCES; i++) {
    out.damage[i] = whole(l.damage[i]);
    out.healing[i] = whole(l.heal[i]);
    out.threat[i] = whole(l.threat[i]);
    out.interrupts[i] = static_cast<uint16_t>(
        std::min(65535, std::max(0, l.kicksHard[i] + l.kicksSoft[i])));
  }
  return out;
}

// The numbers of a won run: the same count the live meters show (the
// ledger now, less the ledger when the run began), summed over every button,
// plus the roles' moments. Taken once, as the run is won.
void ServerGameState::fillRecap(RunRecapPacket& recap) const {
  recap.run = meterRun;
  recap.epoch = recapEpoch;
  for (RunRecapRow& row : recap.rows) {
    const MeterLedgerPacket now = meterTotals(row.playerId);
    const auto base = meterBase.find(row.playerId);
    uint64_t damage = 0, healing = 0;
    for (int i = 0; i < METER_SOURCES; i++) {
      const uint32_t d0 = base != meterBase.end() ? base->second.damage[i] : 0;
      const uint32_t h0 = base != meterBase.end() ? base->second.healing[i] : 0;
      damage += RunRecap::since(now.damage[i], d0);
      healing += RunRecap::since(now.healing[i], h0);
    }
    row.damage = static_cast<uint32_t>(std::min<uint64_t>(damage, UINT32_MAX));
    row.healing = static_cast<uint32_t>(std::min<uint64_t>(healing, UINT32_MAX));
  }
  recap.moments = abilitySystem->roleMoments().best();
}

// The recap goes out once, reliably, the tick the run is won; a client that
// joins or rejoins while the ending is up is sent it as it arrives.
void ServerGameState::sendRecap() {
  if (!director) return;
  const uint32_t serial = director->recapSerial();
  if (serial == recapSent) return;
  recapSent = serial;
  if (const RunRecapPacket* recap = director->runRecap()) {
    server->broadcastPacket(serialize(*recap));
  }
}

void ServerGameState::startMeterRun() {
  // The ledger is never reset (ArenaSim reads it across runs): the meters
  // count from what it held when the run began.
  meterRun++;
  abilitySystem->clearRoleMoments();
  meterBase.clear();
  meterSent.clear();
  for (const auto& [id, ledger] : abilitySystem->ledgers()) {
    meterBase[id] = meterTotals(id);
  }
  meterClockMs = METER_SEND_MS;  // send the zeros straight away
}

void ServerGameState::broadcastMeters(float dtMs) {
  meterClockMs += dtMs;
  if (meterClockMs < METER_SEND_MS) return;
  meterClockMs = 0.0f;
  for (const auto& [id, player] : players) {
    if (player.characterId == 0) continue;
    MeterLedgerPacket now = meterTotals(id);
    auto base = meterBase.find(id);
    if (base != meterBase.end()) {
      for (int i = 0; i < METER_SOURCES; i++) {
        auto less = [](auto v, auto b) { return v > b ? v - b : 0; };
        now.damage[i] = less(now.damage[i], base->second.damage[i]);
        now.healing[i] = less(now.healing[i], base->second.healing[i]);
        now.threat[i] = less(now.threat[i], base->second.threat[i]);
        now.interrupts[i] = static_cast<uint16_t>(
            less(now.interrupts[i], base->second.interrupts[i]));
      }
    }
    auto sent = meterSent.find(id);
    auto same = [](const MeterLedgerPacket& a, const MeterLedgerPacket& b) {
      return a.run == b.run &&
             std::equal(a.damage, a.damage + METER_SOURCES, b.damage) &&
             std::equal(a.healing, a.healing + METER_SOURCES, b.healing) &&
             std::equal(a.threat, a.threat + METER_SOURCES, b.threat) &&
             std::equal(a.interrupts, a.interrupts + METER_SOURCES,
                        b.interrupts);
    };
    if (sent != meterSent.end() && same(sent->second, now)) continue;
    meterSent[id] = now;
    server->broadcastPacket(serialize(now));
  }
}

void ServerGameState::handleEnemyDeaths() {
  // Prisoners freed from a Warden leave their gifts (issue #108).
  for (const auto& freed : enemySystem->takeFreed()) {
    director->onPrisonerFreed(freed.x, freed.y, freed.freerId);
  }
  auto deaths = enemySystem->takeDeaths();
  for (const auto& death : deaths) {
    const Enemy* enemy = enemySystem->find(death.enemyId);
    if (enemy) {
      director->onEnemyKilled(*enemy, death.killerId);
      abilitySystem->onEnemyDied(*enemy, death.killerId);
      // A camp guard counts for the place it guards, wherever it fell,
      // even after it was provoked into chasing someone out of the camp.
      // Civilians are not camp guards: they never count toward clearing one.
      if (objectiveSystem && !Arena::isCivilian(enemy->type)) {
        objectiveSystem->onEnemyDeath(
            enemy->fromCamp ? enemy->homeX : enemy->x,
            enemy->fromCamp ? enemy->homeY : enemy->y, death.killerId);
        objectiveSystem->onGuardianDeath(enemy->id, death.killerId);
      }
    }

    EnemyDiedPacket deathPacket;
    deathPacket.enemyId = death.enemyId;
    deathPacket.killerId = death.killerId;
    server->broadcastPacket(serialize(deathPacket));
  }
}

void ServerGameState::processArenaPickups() {
  if (worldItems.empty()) return;
  const float radius = Arena::Tuning::PICKUP_RADIUS;

  std::vector<std::pair<uint32_t, uint32_t>> taken;  // worldItemId, playerId
  for (const auto& [worldItemId, item] : worldItems) {
    if (item.itemId < Arena::PickupId::InfusionBase ||
        Arena::PickupId::isCivilianProp(item.itemId)) {
      continue;
    }
    for (auto& [playerId, player] : players) {
      float dx = player.x - item.x;
      float dy = player.y - item.y;
      if (dx * dx + dy * dy > radius * radius) continue;
      if (director->onPickup(player, item.itemId)) {
        taken.emplace_back(worldItemId, playerId);
        break;
      }
    }
  }
  for (const auto& [worldItemId, playerId] : taken) {
    worldItems.erase(worldItemId);
    ItemPickedUpPacket packet;
    packet.worldItemId = worldItemId;
    packet.playerId = playerId;
    server->broadcastPacket(serialize(packet));
  }
}

void ServerGameState::clearArenaPickups(bool includeCivilianProps) {
  std::vector<uint32_t> ids;
  for (const auto& [worldItemId, item] : worldItems) {
    if (item.itemId < Arena::PickupId::InfusionBase ||
        (!includeCivilianProps && Arena::PickupId::isCivilianProp(item.itemId))) {
      continue;
    }
    ids.push_back(worldItemId);
  }
  for (uint32_t worldItemId : ids) {
    worldItems.erase(worldItemId);
    ItemPickedUpPacket packet;
    packet.worldItemId = worldItemId;
    packet.playerId = 0;  // nobody: it just disappears
    server->broadcastPacket(serialize(packet));
  }
}

void ServerGameState::broadcastStateUpdate() {
  StateUpdatePacket packet;
  packet.serverTick = serverTick;

  for (const auto& [id, player] : players) {
    PlayerState ps;
    ps.playerId = player.id;
    ps.x = player.x;
    ps.y = player.y;
    ps.vx = player.vx;
    ps.vy = player.vy;
    ps.health = player.health;
    ps.r = player.r;
    ps.g = player.g;
    ps.b = player.b;
    ps.lastInputSequence = player.lastInputSequence;
    ps.maxHealth = player.maxHealth;
    ps.shield = player.shield;
    ps.characterId = static_cast<uint8_t>(player.characterId);
    ps.flags = player.stateFlags;
    ps.speedMult = player.speedMult;
    ps.aimX = player.aimX;
    ps.aimY = player.aimY;
    ps.chargeSlot =
        player.chargeSlot >= 0 ? static_cast<uint8_t>(player.chargeSlot) : 255;
    ps.charge = 0;
    if (player.castSlot >= 0 && player.castTotalMs > 0.0f) {
      // A cast in progress (ZEPHYR_KIT.md): the charge bytes carry its
      // progress, which every client draws as his cast bar.
      ps.chargeSlot = static_cast<uint8_t>(player.castSlot);
      ps.charge = static_cast<uint8_t>(std::lround(
          std::clamp(player.castMs / player.castTotalMs, 0.0f, 1.0f) * 255.0f));
    } else if (player.chargeSlot >= 0) {
      const Arena::KitInfo* kit = Arena::kitInfo(player.characterId);
      if (kit && player.chargeSlot < Arena::KIT_SLOT_COUNT) {
        const Arena::AbilityInfo& ability = kit->abilities[player.chargeSlot];
        float charge = ability.mode == Arena::AbilityMode::Charge
                           ? player.chargeMs / ability.maxChargeMs
                           : 1.0f;
        ps.charge = static_cast<uint8_t>(
            std::min(255.0f, std::max(0.0f, charge) * 255.0f));
      }
    }
    // Rounded up: the bar never says ready before he is.
    assert(player.gcdMs <= Arena::GCD_LONGEST_MS);
    ps.gcd = static_cast<uint8_t>(
        std::ceil(std::max(0.0f, player.gcdMs) / Arena::GCD_STEP_MS));
    for (int slot = 0; slot < Arena::SLOT_COUNT; slot++) {
      ps.cooldowns[slot] = static_cast<uint16_t>(
          std::min(65535.0f, player.cooldownMs[slot] / 10.0f));
    }
    ps.resource = player.resource;
    ps.kitX = player.kitX;
    ps.kitY = player.kitY;
    ps.propX = player.propX;
    ps.propY = player.propY;
    ps.kitMode = player.kitMode;
    ps.kitMeter = player.kitMeter;
    ps.kitDetail = player.kitDetail;
    ps.linkId = player.linkId;
    for (const auto& [enemyId, enemy] : enemySystem->getEnemies()) {
      for (const Enemy::Boss::Brand& br : enemy.boss.brands) {
        if (br.playerId != player.id || br.stacks <= 0) continue;
        ps.hellbrand = static_cast<uint8_t>(std::min(br.stacks, 255));
        ps.hellbrandSecs = static_cast<uint8_t>(
            std::clamp(std::ceil(br.ms / 1000.0f), 0.0f, 255.0f));
      }
    }
    packet.players.push_back(ps);
  }

  server->broadcastPacket(serialize(packet));

  // Enemy state. Most of the planet's camps stand still most of the time:
  // an enemy whose state has not changed since it was last sent goes out
  // only on its turn, every ENEMY_RESEND_TICKS (staggered by id), well
  // inside the client's 400 ms stale window. Any change goes out at once.
  {
    constexpr uint32_t ENEMY_RESEND_TICKS = 12;  // 5 Hz at 60 ticks/s
    EnemyStateUpdatePacket enemyPacket;
    for (auto it = lastSentEnemy.begin(); it != lastSentEnemy.end();) {
      if (enemySystem->find(it->first) == nullptr) {
        it = lastSentEnemy.erase(it);
      } else {
        ++it;
      }
    }
    for (const auto& [id, enemy] : enemySystem->getEnemies()) {
      NetworkEnemyState state;
      state.id = enemy.id;
      state.type = static_cast<uint8_t>(enemy.type);
      state.state = static_cast<uint8_t>(enemy.state);
      state.x = enemy.x;
      state.y = enemy.y;
      state.vx = enemy.vx;
      state.vy = enemy.vy;
      state.health = enemy.health;
      state.maxHealth = enemy.maxHealth;
      state.flags = enemy.netFlags;
      state.flags2 = enemy.netFlags2;
      state.dummy = enemy.trainingDummy;
      state.poise = static_cast<uint8_t>(std::lround(
          std::clamp(enemy.poise / enemy.poiseMax(), 0.0f, 1.0f) * 255.0f));
      state.flags3 = 0;
      if (enemy.winded()) state.flags3 |= EnemyFlags3::Winded;
      if (enemy.offBalanceMs > 0.0f) state.flags3 |= EnemyFlags3::OffBalance;
      if (enemy.heavyPoise()) state.flags3 |= EnemyFlags3::HeavyPoise;
      if (enemy.stormCellBy != 0) state.flags3 |= EnemyFlags3::StormCell;
      if (enemy.egg) state.flags3 |= EnemyFlags3::Egg;
      state.mob = static_cast<uint8_t>(enemy.mob);
      state.storm = static_cast<uint8_t>(
          std::min(255.0f, std::round(enemy.stormStored)));
      // Gone with the Wade who put it there.
      state.worn = players.count(enemy.wornBy) != 0
                       ? Arena::Tuning::wadePackWorn(enemy.wornStacks,
                                                     enemy.wornLeftMs)
                       : 0;
      // Aggro (#118): who it is on, and the top of its threat table.
      bool fighting = enemy.state == EnemyState::Chase ||
                      enemy.state == EnemyState::Attack;
      state.targetId = fighting ? enemy.targetPlayerId : 0;
      {
        Enemy::ThreatEntry top[Enemy::THREAT_SLOTS];
        int n = 0;
        for (const Enemy::ThreatEntry& e : enemy.threatTable) {
          if (e.playerId != 0 && e.threat >= 0.5f) top[n++] = e;
        }
        std::sort(top, top + n, [](const Enemy::ThreatEntry& a,
                                   const Enemy::ThreatEntry& b) {
          return a.threat > b.threat;
        });
        n = std::min(n, NetworkEnemyState::NET_THREAT_SLOTS);
        state.threatCount = static_cast<uint8_t>(n);
        for (int i = 0; i < n; i++) {
          state.threatPlayer[i] = top[i].playerId;
          state.threat[i] = static_cast<uint16_t>(
              std::min(65535.0f, std::round(top[i].threat)));
        }
      }
      state.windup = 0;
      if (enemy.state == EnemyState::Attack && enemy.windupTotalMs > 0.0f) {
        float progress = 1.0f - enemy.windupMs / enemy.windupTotalMs;
        state.windup = static_cast<uint8_t>(
            std::min(255.0f, std::max(0.0f, progress) * 255.0f));
      }
      auto sent = lastSentEnemy.find(id);
      bool unchanged =
          sent != lastSentEnemy.end() && sent->second.state == state.state &&
          sent->second.x == state.x && sent->second.y == state.y &&
          sent->second.vx == state.vx && sent->second.vy == state.vy &&
          sent->second.health == state.health &&
          sent->second.maxHealth == state.maxHealth &&
          sent->second.flags == state.flags &&
          sent->second.flags2 == state.flags2 &&
          sent->second.dummy == state.dummy &&
          sent->second.poise == state.poise &&
          sent->second.flags3 == state.flags3 &&
          sent->second.storm == state.storm &&
          sent->second.worn == state.worn &&
          sent->second.windup == state.windup &&
          sent->second.type == state.type &&
          sent->second.targetId == state.targetId &&
          sent->second.threatCount == state.threatCount &&
          std::equal(state.threatPlayer, state.threatPlayer + state.threatCount,
                     sent->second.threatPlayer) &&
          std::equal(state.threat, state.threat + state.threatCount,
                     sent->second.threat);
      if (unchanged && (serverTick + id) % ENEMY_RESEND_TICKS != 0) continue;
      lastSentEnemy[id] = state;
      enemyPacket.enemies.push_back(state);
    }
    server->broadcastPacket(serialize(enemyPacket));
  }

  // Match state and effects change slowly: ten times a second is plenty.
  if (serverTick % 6 == 0) {
    server->broadcastPacket(serialize(director->buildState()));
    broadcastEffects();
  }
}

void ServerGameState::broadcastEffects() {
  auto sendFor = [this](uint32_t id, bool isEnemy, const ActiveEffects& effects) {
    EffectUpdatePacket packet;
    packet.targetId = id;
    packet.isEnemy = isEnemy;
    for (const auto& effect : effects.effects) {
      NetworkEffect ne;
      ne.effectType = static_cast<uint8_t>(effect.type);
      ne.stacks = effect.stacks;
      ne.remainingDuration = effect.remainingDuration;
      ne.mark = static_cast<uint8_t>(effect.mark);
      ne.markMs =
          static_cast<uint16_t>(std::clamp(effect.markMs, 0.0f, 65535.0f));
      packet.effects.push_back(ne);
    }
    server->broadcastPacket(serialize(packet));
  };

  // Anything that had effects last time gets one more (possibly empty)
  // update so clients drop effects that have expired.
  std::vector<uint32_t> nowPlayers;
  for (const auto& [id, player] : players) {
    const ActiveEffects& effects = effectManager->getPlayerEffects(id);
    bool had = std::find(playersWithEffects.begin(), playersWithEffects.end(),
                         id) != playersWithEffects.end();
    if (effects.effects.empty() && !had) continue;
    sendFor(id, false, effects);
    if (!effects.effects.empty()) nowPlayers.push_back(id);
  }
  playersWithEffects.swap(nowPlayers);

  std::vector<uint32_t> nowEnemies;
  for (const auto& [id, enemy] : enemySystem->getEnemies()) {
    const ActiveEffects& effects = effectManager->getEnemyEffects(id);
    bool had = std::find(enemiesWithEffects.begin(), enemiesWithEffects.end(),
                         id) != enemiesWithEffects.end();
    if (effects.effects.empty() && !had) continue;
    sendFor(id, true, effects);
    if (!effects.effects.empty()) nowEnemies.push_back(id);
  }
  enemiesWithEffects.swap(nowEnemies);
}

void ServerGameState::updateHealerDrill(float dtMs) {
  // The room's owner: a real player with a hero.
  const Player* owner = nullptr;
  for (const auto& [id, p] : players) {
    if (!p.trainingDummy && p.characterId != 0) {
      owner = &p;
      break;
    }
  }
  const Arena::KitInfo* kit = owner ? Arena::kitInfo(owner->characterId) : nullptr;
  if (!kit || Arena::combatArchetype(*kit, owner->resource) !=
                  Arena::Archetype::Winger) {
    return;
  }
  // Where the dummies stand: the tank dummy, and the lone target with the
  // clump behind it.
  const Enemy* tankDummy = nullptr;
  const Enemy* lone = nullptr;
  for (const auto& [id, e] : enemySystem->getEnemies()) {
    if (e.trainingDummy == 2 && !tankDummy) tankDummy = &e;
    if (e.trainingDummy == 1 && (!lone || e.id < lone->id)) lone = &e;
  }
  if (!tankDummy || !lone) return;

  const uint32_t ids[3] = {900011, 900012, 900013};
  const uint32_t characters[3] = {Arena::CharacterId::Gravon,
                                  Arena::CharacterId::Mina,
                                  Arena::CharacterId::Zephyr};
  const float spots[3][2] = {
      {tankDummy->homeX + 70.0f, tankDummy->homeY + 10.0f},  // tanking it
      {lone->homeX + 110.0f, lone->homeY + 230.0f},            // at the clump
      {lone->homeX - 60.0f, lone->homeY + 140.0f}};            // behind
  if (!drillSpawned) {
    drillSpawned = true;
    for (int i = 0; i < 3; i++) {
      Player ally = createPlayer(ids[i]);
      assignPlayerColor(ally, players.size());
      ally.characterId = characters[i];
      ally.trainingDummy = true;
      ally.drillPatient = true;
      players[ids[i]] = ally;
      director->onPlayerJoined(players[ids[i]]);
      abilitySystem->applyKitStats(players[ids[i]]);
      Player& p = players[ids[i]];
      p.health = p.maxHealth;
      PlayerJoinedPacket joined;
      joined.playerId = ids[i];
      joined.r = p.r;
      joined.g = p.g;
      joined.b = p.b;
      server->broadcastPacket(serialize(joined));
    }
    Logger::info("Training: the healer drill's allies are up");
  }
  // They hold their spots (a dash or a shove may have moved them).
  Player* crew[3] = {};
  for (int i = 0; i < 3; i++) {
    auto it = players.find(ids[i]);
    if (it == players.end()) return;
    crew[i] = &it->second;
    if (crew[i]->isDead()) continue;
    crew[i]->x = spots[i][0];
    crew[i]->y = spots[i][1];
    crew[i]->aimX = tankDummy->x;
    crew[i]->aimY = tankDummy->y;
  }

  // A 24 s script, on top of the tank dummy's own swings at the tank:
  //   every 1 s   chip on the one behind (2%), and on the tank (2%)
  //   at 8 s      a volley on all three (30%), telegraphed for 1.5 s
  //   at 18 s     a killing blow on the one at the clump (75%), telegraphed
  //               for 2 s: a save (Sanctuary, Intercession, Answered
  //               Prayer) or a full bar before it lands
  const float before = drillClockMs;
  drillClockMs = std::fmod(drillClockMs + dtMs, 24000.0f);
  const float now = drillClockMs < before ? drillClockMs + 24000.0f : drillClockMs;
  auto crossed = [&](float t) { return before < t && now >= t; };
  auto hit = [&](Player* p, float share) {
    if (p && p->isAlive()) abilitySystem->damagePlayer(*p, p->maxHealth * share, 0);
  };
  auto warn = [&](Player* p, float radius) {
    if (p && p->isAlive()) abilitySystem->fxRing(p->x, p->y, radius, VfxTheme::Danger);
  };
  for (int s = 1; s <= 24; s++) {
    if (crossed(s * 1000.0f)) {
      hit(crew[2], 0.02f);
      hit(crew[0], 0.02f);
    }
  }
  for (float t : {6500.0f, 7000.0f, 7500.0f}) {
    if (crossed(t)) {
      for (Player* p : crew) warn(p, 90.0f - (t - 6500.0f) / 20.0f);
    }
  }
  if (crossed(8000.0f)) {
    for (Player* p : crew) {
      if (p && p->isAlive()) abilitySystem->fxBurst(p->x, p->y, 50.0f, VfxTheme::Danger);
      hit(p, 0.30f);
    }
  }
  for (float t : {16000.0f, 16500.0f, 17000.0f, 17500.0f}) {
    if (crossed(t)) warn(crew[1], 120.0f - (t - 16000.0f) / 20.0f);
  }
  if (crossed(18000.0f)) {
    if (crew[1] && crew[1]->isAlive()) {
      abilitySystem->fxBurst(crew[1]->x, crew[1]->y, 80.0f, VfxTheme::Danger);
    }
    hit(crew[1], 0.75f);
  }
}

// --hero-tutorial: the training room, run by the lessons (HeroTutorial.h).
void ServerGameState::startHeroTutorial() {
  assert(!heroTutorial);
  HeroTutorial::World world;
  world.players = &players;
  world.enemies = enemySystem.get();
  world.abilities = abilitySystem.get();
  world.x = shipX + 420.0f;  // where Training's dummies stand: open ground
  world.y = shipY;
  world.addAlly = [this](uint32_t id, uint32_t characterId, float x, float y) {
    Player ally = createPlayer(id);
    assignPlayerColor(ally, players.size());
    ally.characterId = characterId;
    ally.trainingDummy = true;
    ally.drillPatient = true;  // can be hurt, and healed
    ally.x = x;
    ally.y = y;
    players[id] = ally;
    Player& p = players[id];
    director->onPlayerJoined(p);
    abilitySystem->applyKitStats(p);
    PlayerJoinedPacket joined;
    joined.playerId = id;
    joined.r = p.r;
    joined.g = p.g;
    joined.b = p.b;
    server->broadcastPacket(serialize(joined));
  };
  world.removeAlly = [this](uint32_t id) { removePlayer(id); };
  heroTutorial = std::make_unique<HeroTutorial::Director>(world);
}

void ServerGameState::spawnTrainingAllies(const Player& owner) {
  // Ids far above real client ids. A second press moves them back beside you.
  const uint32_t ids[2] = {900001, 900002};
  const uint32_t characters[2] = {Arena::CharacterId::Wade,
                                  Arena::CharacterId::Suds};
  for (int i = 0; i < 2; i++) {
    uint32_t id = ids[i];
    bool fresh = players.find(id) == players.end();
    if (fresh) {
      Player ally = createPlayer(id);
      assignPlayerColor(ally, players.size());
      ally.characterId = characters[i];
      ally.trainingDummy = true;
      players[id] = ally;
      director->onPlayerJoined(players[id]);
      PlayerJoinedPacket joined;
      joined.playerId = id;
      joined.r = ally.r;
      joined.g = ally.g;
      joined.b = ally.b;
      server->broadcastPacket(serialize(joined));
    }
    Player& ally = players[id];
    ally.characterId = characters[i];
    ally.x = owner.x + (i == 0 ? -90.0f : 90.0f);
    ally.y = owner.y + 40.0f;
    ally.aimX = ally.x;
    ally.aimY = ally.y + 100.0f;
    ally.health = ally.maxHealth;
  }
  Logger::info("Effect lab: training allies beside player " +
               std::to_string(owner.id));
}

Player ServerGameState::createPlayer(uint32_t playerId) {
  Player player;
  player.id = playerId;
  player.vx = 0;
  player.vy = 0;
  player.health = Config::Player::MAX_HEALTH;
  player.lastInputSequence = 0;

  // Find spawn position
  const std::vector<PlayerSpawn>* spawns =
      siteSpawns.empty() ? playerSpawns : &siteSpawns;
  if (spawns && !spawns->empty()) {
    // Use round-robin spawn point selection based on player ID
    size_t spawnIndex = playerId % spawns->size();
    const PlayerSpawn& spawn = (*spawns)[spawnIndex];
    player.x = spawn.x;
    player.y = spawn.y;

    Logger::info("Player " + std::to_string(playerId) + " spawned at " +
                 spawn.name + " (" + std::to_string(player.x) + ", " +
                 std::to_string(player.y) + ")");
  } else {
    // Fallback: use world center (map is centered at origin)
    player.x = 0.0f;
    player.y = 0.0f;
    Logger::info("Player " + std::to_string(playerId) +
                 " spawned at world center (no spawn points)");
  }

  if (!findValidSpawnPosition(player.x, player.y)) {
    Logger::error("Failed to find valid spawn position");
  }

  // Add test items to inventory for demonstration
  player.inventory[0] = ItemStack(1, 5);    // 5x Health Potion
  player.inventory[1] = ItemStack(2, 3);    // 3x Greater Health Potion
  player.inventory[2] = ItemStack(3, 1);    // Iron Sword
  player.inventory[3] = ItemStack(6, 1);    // Leather Armor
  player.inventory[5] = ItemStack(4, 1);    // Steel Sword
  player.inventory[10] = ItemStack(9, 10);  // 10x Mana Potion

  // Equip items
  player.equipment[EQUIPMENT_WEAPON_SLOT] = ItemStack(5, 1);  // Dragon Sword
  player.equipment[EQUIPMENT_ARMOR_SLOT] = ItemStack(7, 1);   // Iron Armor

  return player;
}

bool ServerGameState::findValidSpawnPosition(float& x, float& y) {
  if (collisionSystem &&
      !collisionSystem->isPositionValid(x, y, Config::Player::RADIUS)) {
    Logger::info("Default spawn invalid, searching...");

    for (float radius = Config::Gameplay::SPAWN_SEARCH_RADIUS_INCREMENT;
         radius < Config::Gameplay::SPAWN_SEARCH_MAX_RADIUS;
         radius += Config::Gameplay::SPAWN_SEARCH_RADIUS_INCREMENT) {
      for (float angle = 0; angle < 360.0f;
           angle += Config::Gameplay::SPAWN_SEARCH_ANGLE_INCREMENT) {
        float testX = 0.0f + radius * std::cos(angle * 3.14159f / 180.0f);
        float testY = 0.0f + radius * std::sin(angle * 3.14159f / 180.0f);
        if (collisionSystem->isPositionValid(testX, testY,
                                             Config::Player::RADIUS)) {
          x = testX;
          y = testY;
          return true;
        }
      }
    }
    return false;
  }
  return true;
}

void ServerGameState::assignPlayerColor(Player& player, size_t playerCount) {
  int colorIndex = playerCount % Config::Player::MAX_PLAYERS;
  player.r = Config::Player::COLORS[colorIndex].r;
  player.g = Config::Player::COLORS[colorIndex].g;
  player.b = Config::Player::COLORS[colorIndex].b;
}

void ServerGameState::processUseItem(uint32_t clientId, const uint8_t* data,
                                     size_t size) {
  if (size < 2) {
    Logger::info("Invalid UseItem packet size");
    return;
  }

  UseItemPacket packet = deserializeUseItem(data, size);

  uint32_t playerId = clientId;

  auto playerIt = players.find(playerId);
  if (playerIt == players.end()) {
    Logger::info("Player not found for UseItem");
    return;
  }

  Player& player = playerIt->second;

  // Validate slot index
  if (packet.slotIndex >= INVENTORY_SIZE) {
    Logger::info("Invalid inventory slot: " + std::to_string(packet.slotIndex));
    return;
  }

  ItemStack& stack = player.inventory[packet.slotIndex];
  if (stack.isEmpty()) {
    Logger::info("Attempted to use empty inventory slot");
    return;
  }

  // Get item definition
  const ItemDefinition* item = ItemRegistry::instance().getItem(stack.itemId);
  if (!item) {
    Logger::error("Invalid item ID in inventory: " +
                  std::to_string(stack.itemId));
    return;
  }

  // Only consumables can be used
  if (item->type != ItemType::Consumable) {
    Logger::info("Attempted to use non-consumable item");
    return;
  }

  // Apply consumable effect (healing)
  if (item->healAmount > 0) {
    // Don't allow using healing items at max health
    if (player.health >= Config::Player::MAX_HEALTH) {
      Logger::info("Player " + std::to_string(playerId) + " tried to use " +
                   item->name + " at full health");
      return;
    }

    float oldHealth = player.health;
    player.health =
        std::min(player.health + item->healAmount, Config::Player::MAX_HEALTH);
    Logger::info("Player " + std::to_string(playerId) + " used " + item->name +
                 " (healed from " + std::to_string(oldHealth) + " to " +
                 std::to_string(player.health) + ")");
  }

  // Consume one item
  stack.quantity--;
  if (stack.quantity <= 0) {
    stack = ItemStack();  // Clear slot
  }

  // Broadcast inventory update
  broadcastInventoryUpdate(playerId);
}

void ServerGameState::processEquipItem(uint32_t clientId, const uint8_t* data,
                                       size_t size) {
  if (size < 3) {
    Logger::info("Invalid EquipItem packet size");
    return;
  }

  EquipItemPacket packet = deserializeEquipItem(data, size);

  uint32_t playerId = clientId;

  auto playerIt = players.find(playerId);
  if (playerIt == players.end()) {
    Logger::info("Player not found for EquipItem");
    return;
  }

  Player& player = playerIt->second;

  // Validate equipment slot (255 = unequip)
  if (packet.equipmentSlot != 255 && packet.equipmentSlot >= EQUIPMENT_SLOTS) {
    Logger::info("Invalid equipment slot: " +
                 std::to_string(packet.equipmentSlot));
    return;
  }

  // Unequip case
  if (packet.equipmentSlot == 255) {
    // Find first empty inventory slot
    int emptySlot = player.findEmptySlot();
    if (emptySlot == -1) {
      Logger::info("No empty inventory slot for unequip");
      return;
    }

    // Move from equipment to inventory (use inventorySlot as equipment index)
    if (packet.inventorySlot >= EQUIPMENT_SLOTS) {
      Logger::info("Invalid equipment index for unequip");
      return;
    }

    ItemStack& equipSlot = player.equipment[packet.inventorySlot];
    if (!equipSlot.isEmpty()) {
      player.inventory[emptySlot] = equipSlot;
      equipSlot = ItemStack();
      Logger::info("Player " + std::to_string(playerId) +
                   " unequipped item to slot " + std::to_string(emptySlot));
    }

    broadcastInventoryUpdate(playerId);
    return;
  }

  // Equip case: validate inventory slot
  if (packet.inventorySlot >= INVENTORY_SIZE) {
    Logger::info("Invalid inventory slot: " +
                 std::to_string(packet.inventorySlot));
    return;
  }

  ItemStack& invStack = player.inventory[packet.inventorySlot];
  if (invStack.isEmpty()) {
    Logger::info("Attempted to equip from empty inventory slot");
    return;
  }

  // Validate item type matches equipment slot
  const ItemDefinition* item =
      ItemRegistry::instance().getItem(invStack.itemId);
  if (!item) {
    Logger::error("Invalid item ID: " + std::to_string(invStack.itemId));
    return;
  }

  if (packet.equipmentSlot == EQUIPMENT_WEAPON_SLOT &&
      item->type != ItemType::Weapon) {
    Logger::info("Attempted to equip non-weapon in weapon slot");
    return;
  }

  if (packet.equipmentSlot == EQUIPMENT_ARMOR_SLOT &&
      item->type != ItemType::Armor) {
    Logger::info("Attempted to equip non-armor in armor slot");
    return;
  }

  // Swap: if equipment slot has item, move it to inventory
  ItemStack& equipSlot = player.equipment[packet.equipmentSlot];
  if (!equipSlot.isEmpty()) {
    // Swap
    ItemStack temp = equipSlot;
    equipSlot = invStack;
    invStack = temp;
    Logger::info("Player " + std::to_string(playerId) + " swapped equipment");
  } else {
    // Simple equip
    equipSlot = invStack;
    invStack = ItemStack();
    Logger::info("Player " + std::to_string(playerId) + " equipped " +
                 item->name);
  }

  broadcastInventoryUpdate(playerId);
}

void ServerGameState::broadcastInventoryUpdate(uint32_t playerId) {
  auto playerIt = players.find(playerId);
  if (playerIt == players.end()) {
    return;
  }

  const Player& player = playerIt->second;

  InventoryUpdatePacket packet;
  packet.playerId = playerId;

  // Copy inventory
  for (int i = 0; i < INVENTORY_SIZE; i++) {
    packet.inventory[i].itemId = player.inventory[i].itemId;
    packet.inventory[i].quantity = player.inventory[i].quantity;
  }

  // Copy equipment
  for (int i = 0; i < EQUIPMENT_SLOTS; i++) {
    packet.equipment[i].itemId = player.equipment[i].itemId;
    packet.equipment[i].quantity = player.equipment[i].quantity;
  }

  server->broadcastPacket(serialize(packet));
}

// World item management

void ServerGameState::spawnWorldItem(uint32_t itemId, float x, float y) {
  uint32_t worldItemId = nextWorldItemId++;

  WorldItem worldItem(worldItemId, itemId, x, y,
                      static_cast<float>(serverTick));
  worldItems[worldItemId] = worldItem;

  // Broadcast spawn to all clients
  ItemSpawnedPacket packet;
  packet.worldItemId = worldItemId;
  packet.itemId = itemId;
  packet.x = x;
  packet.y = y;

  server->broadcastPacket(serialize(packet));

  Logger::debug("Spawned world item " + std::to_string(worldItemId) + " at (" +
                std::to_string(x) + ", " + std::to_string(y) + ")");
}

void ServerGameState::processItemPickupRequest(uint32_t clientId,
                                               const uint8_t* data,
                                               size_t size) {
  if (size < 5) {
    Logger::info("Invalid ItemPickupRequest packet size");
    return;
  }

  ItemPickupRequestPacket packet = deserializeItemPickupRequest(data, size);

  uint32_t playerId = clientId;

  auto playerIt = players.find(playerId);
  if (playerIt == players.end()) {
    return;
  }
  Player& player = playerIt->second;

  // Validate world item exists
  auto itemIt = worldItems.find(packet.worldItemId);
  if (itemIt == worldItems.end()) {
    Logger::debug("World item " + std::to_string(packet.worldItemId) +
                  " does not exist (already picked up?)");
    return;
  }
  const WorldItem& worldItem = itemIt->second;
  if (Arena::PickupId::isCivilianProp(worldItem.itemId)) return;

  // Validate distance (anti-cheat)
  constexpr float PICKUP_RADIUS = 32.0f;
  float dx = player.x - worldItem.x;
  float dy = player.y - worldItem.y;
  float distanceSquared = dx * dx + dy * dy;

  if (distanceSquared > PICKUP_RADIUS * PICKUP_RADIUS) {
    Logger::info("Player " + std::to_string(playerId) + " too far from item " +
                 std::to_string(packet.worldItemId));
    return;
  }

  // Validate inventory space
  int emptySlot = player.findEmptySlot();
  if (emptySlot == -1) {
    Logger::info("Player " + std::to_string(playerId) +
                 " inventory full, cannot pick up item");
    return;
  }

  const ItemDefinition* itemDef =
      ItemRegistry::instance().getItem(worldItem.itemId);
  if (!itemDef) {
    Logger::error("Invalid item ID: " + std::to_string(worldItem.itemId));
    return;
  }

  // Check for stacking (consumables)
  if (itemDef->maxStackSize > 1) {
    int existingSlot = player.findItemStack(worldItem.itemId);
    if (existingSlot != -1) {
      ItemStack& stack = player.inventory[existingSlot];
      if (stack.quantity < itemDef->maxStackSize) {
        stack.quantity++;

        Logger::info("Player " + std::to_string(playerId) + " picked up " +
                     itemDef->name + " (stacked to " +
                     std::to_string(stack.quantity) + ")");

        // Remove from world
        worldItems.erase(packet.worldItemId);

        // Broadcast pickup
        ItemPickedUpPacket pickupPacket;
        pickupPacket.worldItemId = packet.worldItemId;
        pickupPacket.playerId = playerId;
        server->broadcastPacket(serialize(pickupPacket));

        // Update inventory
        broadcastInventoryUpdate(playerId);
        return;
      }
    }
  }

  // Add to inventory (new stack or non-stackable item)
  player.inventory[emptySlot] = ItemStack(worldItem.itemId, 1);

  Logger::info("Player " + std::to_string(playerId) + " picked up " +
               itemDef->name);

  // Remove from world
  worldItems.erase(packet.worldItemId);

  // Broadcast pickup
  ItemPickedUpPacket pickupPacket;
  pickupPacket.worldItemId = packet.worldItemId;
  pickupPacket.playerId = playerId;
  server->broadcastPacket(serialize(pickupPacket));

  // Update inventory
  broadcastInventoryUpdate(playerId);
}

void ServerGameState::processObjectiveInteract(uint32_t clientId,
                                               const uint8_t* data,
                                               size_t size) {
  if (size < 5) {
    Logger::info("Invalid ObjectiveInteract packet size");
    return;
  }

  ObjectiveInteractPacket packet = deserializeObjectiveInteract(data, size);
  (void)packet;  // the nearest objective in reach is the one
  startObjectiveInteraction(clientId);
}

void ServerGameState::startObjectiveInteraction(uint32_t playerId) {
  auto playerIt = players.find(playerId);
  if (playerIt == players.end()) {
    return;
  }
  const Player& player = playerIt->second;

  if (!objectiveSystem) {
    return;
  }

  // A derelict turret is repaired with carried scrap: no scrap, no start.
  if (director) {
    const Objective* near =
        objectiveSystem->findObjectiveNear(player.x, player.y);
    if (near && near->type == ObjectiveType::DerelictTurret &&
        near->state == ObjectiveState::Inactive &&
        !director->canAffordTurretRepair(player)) {
      return;
    }
  }

  Logger::info("ObjectiveInteract: player " + std::to_string(playerId) +
               " pos=(" + std::to_string(player.x) + "," +
               std::to_string(player.y) + ")");

  // Try to interact with nearest objective
  if (objectiveSystem->tryInteract(playerId, player.x, player.y)) {
    Logger::info("Player " + std::to_string(playerId) +
                 " started objective interaction");

    // Apply Slow debuff for AlienScrapyard interactions
    if (effectManager) {
      // Check if the player is now interacting with an AlienScrapyard
      const auto& interactions = objectiveSystem->getPlayerInteractions();
      auto interIt = interactions.find(playerId);
      if (interIt != interactions.end()) {
        const Objective* obj =
            objectiveSystem->getObjective(interIt->second);
        if (obj && obj->type == ObjectiveType::DerelictTurret &&
            !obj->alarmRaised && director) {
          // Once per turret: restarting a repair is not a loot farm.
          objectiveSystem->getObjective(obj->id)->alarmRaised = true;
          director->onRepairNoise(obj->x, obj->y);
        }
        if (obj && obj->type == ObjectiveType::AlienScrapyard) {
          effectManager->applyEffect(playerId, EffectType::Slow, 1, 999999.0f,
                                     0, players);
          Logger::info("Applied Slow to player " + std::to_string(playerId) +
                       " for " + objectiveTypeToString(obj->type) +
                       " interaction");
        }
      }
    }
  } else {
    Logger::info("Player " + std::to_string(playerId) +
                 " failed to interact: pos=(" + std::to_string(player.x) +
                 "," + std::to_string(player.y) +
                 ") not in range or already interacting");
  }
}

void ServerGameState::broadcastObjectiveState(uint32_t objectiveId) {
  if (!objectiveSystem) {
    return;
  }

  const Objective* obj = objectiveSystem->getObjective(objectiveId);
  if (!obj) {
    return;
  }

  ObjectiveStatePacket packet;
  packet.objectiveId = obj->id;
  packet.objectiveType = static_cast<uint8_t>(obj->type);
  packet.objectiveState = static_cast<uint8_t>(obj->state);
  packet.x = obj->x;
  packet.y = obj->y;
  packet.radius = obj->radius;
  packet.progress = obj->getProgress();
  // SaveTheFrogs reuses enemiesRequired/Killed fields for frog counts
  if (obj->type == ObjectiveType::SaveTheFrogs) {
    packet.enemiesRequired = obj->frogsRequired;
    packet.enemiesKilled = obj->frogsDeposited;
  } else {
    packet.enemiesRequired = obj->enemiesRequired;
    packet.enemiesKilled = obj->enemiesKilled;
  }
  packet.depositX = obj->depositX;
  packet.depositY = obj->depositY;

  server->broadcastPacket(serialize(packet));

  Logger::debug("Broadcast objective state: id=" + std::to_string(obj->id) +
                " state=" + objectiveStateToString(obj->state) +
                " progress=" + std::to_string(obj->getProgress()));
}

void ServerGameState::broadcastAllObjectives(uint32_t clientId) {
  if (!objectiveSystem) {
    return;
  }

  const auto& objectives = objectiveSystem->getObjectives();
  for (const auto& obj : objectives) {
    ObjectiveStatePacket packet;
    packet.objectiveId = obj.id;
    packet.objectiveType = static_cast<uint8_t>(obj.type);
    packet.objectiveState = static_cast<uint8_t>(obj.state);
    packet.x = obj.x;
    packet.y = obj.y;
    packet.radius = obj.radius;
    packet.progress = obj.getProgress();
    if (obj.type == ObjectiveType::SaveTheFrogs) {
      packet.enemiesRequired = obj.frogsRequired;
      packet.enemiesKilled = obj.frogsDeposited;
    } else {
      packet.enemiesRequired = obj.enemiesRequired;
      packet.enemiesKilled = obj.enemiesKilled;
    }
    packet.depositX = obj.depositX;
    packet.depositY = obj.depositY;

    server->send(clientId, serialize(packet));
  }

  Logger::info("Sent " + std::to_string(objectives.size()) +
               " objectives to new client");
}

void ServerGameState::updateObjectiveSideEffects(float deltaTime) {
  auto& objectives = objectiveSystem->getObjectivesMutable();

  for (auto& obj : objectives) {
    // NoxiousGas: apply Wound to players in zone while not completed
    if (obj.type == ObjectiveType::NoxiousGas &&
        obj.state != ObjectiveState::Completed) {
      obj.gasDamageTimer += deltaTime;
      if (obj.gasDamageTimer >= 2000.0f) {  // Tick every 2 seconds
        obj.gasDamageTimer = 0.0f;
        for (auto& [playerId, player] : players) {
          if (player.isAlive() && obj.isInRange(player.x, player.y)) {
            effectManager->applyEffect(playerId, EffectType::Wound, 1,
                                       4000.0f, 0, players);
          }
        }
      }
    }

    // DigPitTrap: once completed, fire Snared+Wound at any entity that enters
    if (obj.type == ObjectiveType::DigPitTrap &&
        obj.state == ObjectiveState::Completed && !obj.pitTrapArmed) {
      // Collect entity IDs in range first to avoid mutation during iteration
      std::vector<uint32_t> trappedPlayers;
      std::vector<uint32_t> trappedEnemies;

      for (const auto& [playerId, player] : players) {
        if (player.isAlive() && obj.isInRange(player.x, player.y)) {
          trappedPlayers.push_back(playerId);
        }
      }
      if (enemySystem) {
        for (const auto& [enemyId, enemy] : enemySystem->getEnemies()) {
          if (enemy.state != EnemyState::Dead &&
              obj.isInRange(enemy.x, enemy.y)) {
            trappedEnemies.push_back(enemyId);
          }
        }
      }

      if (!trappedPlayers.empty() || !trappedEnemies.empty()) {
        obj.pitTrapArmed = true;
        Logger::info("DigPitTrap '" + obj.name + "' triggered!");

        for (uint32_t pid : trappedPlayers) {
          effectManager->applyEffect(pid, EffectType::Snared, 1, 5000.0f, 0,
                                     players);
          effectManager->applyEffect(pid, EffectType::Wound, 1, 5000.0f, 0,
                                     players);
          Logger::info("  Player " + std::to_string(pid) + " caught in trap");
        }
        if (enemySystem) {
          for (uint32_t eid : trappedEnemies) {
            effectManager->applyEffect(eid, EffectType::Snared, 1, 5000.0f, 0,
                                       enemySystem->getEnemies());
            effectManager->applyEffect(eid, EffectType::Wound, 1, 5000.0f, 0,
                                       enemySystem->getEnemies());
            Logger::info("  Enemy " + std::to_string(eid) + " caught in trap");
          }
        }
      }
    }

    // StringTripwire: once completed, fire Wound+Snared at any entity that
    // enters (affects friendlies too, one-time trigger like DigPitTrap)
    if (obj.type == ObjectiveType::StringTripwire &&
        obj.state == ObjectiveState::Completed && !obj.tripwireArmed) {
      std::vector<uint32_t> trappedPlayers;
      std::vector<uint32_t> trappedEnemies;

      for (const auto& [playerId, player] : players) {
        if (player.isAlive() && obj.isInRange(player.x, player.y)) {
          trappedPlayers.push_back(playerId);
        }
      }
      if (enemySystem) {
        for (const auto& [enemyId, enemy] : enemySystem->getEnemies()) {
          if (enemy.state != EnemyState::Dead &&
              obj.isInRange(enemy.x, enemy.y)) {
            trappedEnemies.push_back(enemyId);
          }
        }
      }

      if (!trappedPlayers.empty() || !trappedEnemies.empty()) {
        obj.tripwireArmed = true;
        Logger::info("StringTripwire '" + obj.name + "' triggered!");

        for (uint32_t pid : trappedPlayers) {
          effectManager->applyEffect(pid, EffectType::Wound, 1, 5000.0f, 0,
                                     players);
          effectManager->applyEffect(pid, EffectType::Snared, 1, 5000.0f, 0,
                                     players);
          Logger::info("  Player " + std::to_string(pid) +
                       " caught in tripwire");
        }
        if (enemySystem) {
          for (uint32_t eid : trappedEnemies) {
            effectManager->applyEffect(eid, EffectType::Wound, 1, 5000.0f, 0,
                                       enemySystem->getEnemies());
            effectManager->applyEffect(eid, EffectType::Snared, 1, 5000.0f, 0,
                                       enemySystem->getEnemies());
            Logger::info("  Enemy " + std::to_string(eid) +
                         " caught in tripwire");
          }
        }
      }
    }

    // DerelictTurret: a repaired turret now lives on the ship's roof
    // (MatchDirector::updateRoofTurrets); nothing stays out here.

    // LittleJohn: activate guardian when a player enters the zone
    if (obj.type == ObjectiveType::LittleJohn &&
        obj.state == ObjectiveState::Inactive && obj.guardianEnemyId != 0) {
      for (const auto& [playerId, player] : players) {
        if (player.isAlive() && obj.isInRange(player.x, player.y)) {
          // Player entered gate zone — activate guardian and start objective
          auto& enemies = enemySystem->getEnemies();
          auto it = enemies.find(obj.guardianEnemyId);
          if (it != enemies.end()) {
            it->second.passive = false;
            Logger::info("LittleJohn guardian " +
                         std::to_string(obj.guardianEnemyId) +
                         " activated by player " + std::to_string(playerId));
          }
          obj.state = ObjectiveState::InProgress;
          broadcastObjectiveState(obj.id);
          break;
        }
      }
    }
  }
}

void ServerGameState::chooseLandingSite() {
  if (tiledMap == nullptr) return;
  const auto& sites = tiledMap->getCrashSites();
  if (sites.empty()) return;
  // Somewhere new every match: never the site just played.
  const int count = static_cast<int>(sites.size());
  int next = 0;
  if (count > 1) {
    if (landingSite < 0) {
      next = std::uniform_int_distribution<int>(0, count - 1)(siteRng);
    } else {
      next = std::uniform_int_distribution<int>(0, count - 2)(siteRng);
      if (next >= landingSite) next++;
    }
  }
  assert(next >= 0 && next < count);
  landingSite = next;
  shipX = sites[next].x;
  shipY = sites[next].y;
  hasShip = true;
  enemySystem->setActiveSite(next);
  if (collisionSystem) collisionSystem->setHullSite(next);
  siteSpawns.clear();
  for (const PlayerSpawn& spawn : tiledMap->getPlayerSpawns()) {
    if (spawn.site < 0 || spawn.site == next) siteSpawns.push_back(spawn);
  }
  if (director) director->moveShip(shipX, shipY);

  ShipLocationPacket shipPacket;
  shipPacket.x = shipX;
  shipPacket.y = shipY;
  server->broadcastPacket(serialize(shipPacket));
  Logger::info("Landing site " + std::to_string(next) + " of " +
               std::to_string(count));
}

std::vector<Objective> ServerGameState::siteObjectives() const {
  if (landingSite < 0) return mapObjectives;
  std::vector<Objective> out;
  for (const Objective& objective : mapObjectives) {
    if (!objective.activeFor(landingSite)) continue;
    out.push_back(objective);
    // The map baked in one ship position; this match landed elsewhere.
    if (out.back().depositAtShip) {
      assert(hasShip);
      out.back().depositX = shipX;
      out.back().depositY = shipY;
    }
  }
  return out;
}

void ServerGameState::resetWorld() {
  if (!enemySystem) return;
  clearArenaPickups(true);
  chooseLandingSite();
  enemySystem->resetCamps();
  if (!objectiveSystem) return;
  objectiveSystem->initialize(siteObjectives());
  initializeLittleJohnGuardians();
  for (const auto& [id, player] : players) {
    if (!isCpuPlayer(id) && !isHeldForRejoin(id)) broadcastAllObjectives(connOf(id));
  }
}

void ServerGameState::initializeLittleJohnGuardians() {
  auto& objectives = objectiveSystem->getObjectivesMutable();
  auto& enemies = enemySystem->getEnemies();

  for (auto& obj : objectives) {
    if (obj.type != ObjectiveType::LittleJohn) continue;

    // Find nearest enemy within the objective radius and mark it as guardian
    uint32_t nearestId = 0;
    float nearestDistSq = std::numeric_limits<float>::max();

    for (auto& [enemyId, enemy] : enemies) {
      if (enemy.state == EnemyState::Dead) continue;
      float dx = enemy.x - obj.x;
      float dy = enemy.y - obj.y;
      float distSq = dx * dx + dy * dy;
      float searchRadius = obj.radius * 2.0f;  // Search a bit wider than zone
      if (distSq < searchRadius * searchRadius && distSq < nearestDistSq) {
        nearestDistSq = distSq;
        nearestId = enemyId;
      }
    }

    if (nearestId != 0) {
      obj.guardianEnemyId = nearestId;
      enemies[nearestId].passive = true;
      Logger::info("LittleJohn '" + obj.name + "' linked to guardian enemy " +
                   std::to_string(nearestId));
    } else {
      Logger::info("LittleJohn '" + obj.name +
                   "' has no nearby enemy to use as guardian");
    }
  }
}
