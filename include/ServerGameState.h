#pragma once

#include <cstdlib>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "ArenaData.h"
#include "BossReveal.h"
#include "CameraMoment.h"
#include "CrewBrain.h"
#include "CrewPilot.h"
#include "EffectManager.h"
#include "EnemySpawn.h"
#include "EventBus.h"
#include "HeroTutorial.h"
#include "NetworkProtocol.h"
#include "Objective.h"
#include "ObjectiveSystem.h"
#include "Player.h"
#include "PlayerSpawn.h"
#include "WorldConfig.h"
#include "WorldItem.h"

class NetworkServer;
class CollisionSystem;
class EnemySystem;
class AbilitySystem;
class MatchDirector;

class ServerGameState {
 public:
  // --autoplay (demo recordings): human heroes are driven by the CPU pilot
  // too, and their own input is ignored.
  static bool autopilotHumans;
  // The map this server hosts (server_main sets it). Sent to each client
  // first on join (MapInfoPacket), so the client loads it. Empty: none
  // sent (embedded play, where client and server share the process).
  static std::string hostedMap;
  // CPU heroes run on the crew brain (navmesh crowd, coordinator and
  // rotation trees). False: the classic CrewPilot rules.
  static bool useCrewBrain;
  // Whether debug commands (DebugCommand packets: skip phase, god mode,
  // spawn bosses, free infusions) are obeyed. On by default (Solo, Training,
  // the sims and the tests); the hosted Server program turns it off unless
  // started with --allow-debug, so a tester cannot cheat the shared run.
  static bool debugCommandsAllowed;
  // --moment <name> [seconds]: the debug flag. Plays that camera moment
  // (assets/camera_moments.csv) once, this many seconds (default 8) after a
  // human first plays a fight. Nothing else starts a moment in this build.
  static std::string debugMoment;
  static float debugMomentDelaySec;
  // --exit-now [seconds]: the debug flag for the dungeon exit. Wins the
  // instance run that many seconds (default 5) after a human first plays it,
  // with the crew a short walk from the open exit. Negative: off.
  static float debugExitNowSec;
  // The ending's moment (assets/camera_moments.csv).
  static constexpr const char* EXIT_MOMENT = "exit_broll";
  // The reveal of Boss 1 (BossReveal.h): played once per instance run when
  // the first living hero steps through the open den door.
  static constexpr const char* BOSS1_MOMENT = "boss1_reveal";
  // The Altar Fiend's reveal and roar: the same rule, with no door; when the
  // moment ends he is awake and on the nearest living hero.
  static constexpr const char* ALTAR_MOMENT = "altar_roar";
  // Starts a named moment now (tests, the debug flag). False if unknown.
  bool startCameraMoment(const std::string& name);
  // The hero tutorial that is running, or null.
  HeroTutorial::Director* getHeroTutorial() { return heroTutorial.get(); }
  bool cameraMomentRunning() const { return moment.running(); }
  ServerGameState(NetworkServer* server, const WorldConfig& world,
                  bool managedCrew = true,
                  std::optional<uint32_t> seed = std::nullopt);
  ~ServerGameState();

  EnemySystem* getEnemySystem() { return enemySystem.get(); }
  EffectManager* getEffectManager() { return effectManager.get(); }
  ObjectiveSystem* getObjectiveSystem() { return objectiveSystem.get(); }
  AbilitySystem* getAbilitySystem() { return abilitySystem.get(); }
  MatchDirector* getMatchDirector() { return director.get(); }
  // The crash site this match landed on (-1 on one-site maps), and where.
  int getLandingSite() const { return landingSite; }
  float getShipX() const { return shipX; }
  float getShipY() const { return shipY; }
  std::unordered_map<uint32_t, Player>& getPlayers() { return players; }
  // A hero whose player dropped mid-run, kept for their rejoin.
  bool isHeldForRejoin(uint32_t heroId) const { return heldMs.count(heroId) != 0; }

 private:
  NetworkServer* server;
  float worldWidth;
  float worldHeight;
  CollisionSystem* collisionSystem;
  const std::vector<PlayerSpawn>* playerSpawns;
  std::unordered_map<uint32_t, Player> players;
  uint32_t serverTick;
  // When each player last called for help (server ticks), for the
  // HELP_PING_COOLDOWN_MS rate limit.
  std::unordered_map<uint32_t, uint32_t> lastHelpPingTick;
  // Players whose refused debug command was already logged (once each).
  std::unordered_set<uint32_t> debugRefusedLogged;
  // Each player's hover and pick in a co-op hero select (LobbyCursorPacket),
  // the latest of each, for players who join after it was sent.
  std::unordered_map<uint32_t, LobbyCursorPacket> lobbyCursors;
  // What each enemy last looked like on the wire (only changes and a
  // periodic refresh are re-sent).
  std::unordered_map<uint32_t, NetworkEnemyState> lastSentEnemy;
  std::unique_ptr<EnemySystem> enemySystem;
  std::unique_ptr<EffectManager> effectManager;
  std::unique_ptr<ObjectiveSystem> objectiveSystem;
  std::unique_ptr<AbilitySystem> abilitySystem;
  std::unique_ptr<MatchDirector> director;
  std::vector<EnemySpawn> noSpawns;  // used when no map is loaded
  // Entities that had effects in the last effect broadcast, so one final
  // empty update can clear them on clients.
  std::vector<uint32_t> playersWithEffects;
  std::vector<uint32_t> enemiesWithEffects;

  // Ship (home base) position loaded from map
  float shipX = 0.0f;
  float shipY = 0.0f;
  bool hasShip = false;
  // Landing sites (TiledMap::getCrashSites); -1 on one-site maps.
  const TiledMap* tiledMap = nullptr;
  int landingSite = -1;
  std::vector<PlayerSpawn> siteSpawns;  // the active site's player spawns
  std::mt19937 siteRng;

  // World item management
  std::unordered_map<uint32_t, WorldItem> worldItems;
  uint32_t nextWorldItemId;

  void onClientConnected(const ClientConnectedEvent& e);
  void onClientDisconnected(const ClientDisconnectedEvent& e);
  void onNetworkPacketReceived(const NetworkPacketReceivedEvent& e);
  void onUpdate(const UpdateEvent& e);

  // Scripted camera moment (CameraMoment.h): the server's clock. While it
  // runs onUpdate advances nothing but the clock, so the fight waits.
  CameraMoments::Playback moment;
  int momentEndPackets = 0;      // "no moment" sent a few times as it ends
  bool debugMomentFired = false;
  float debugMomentClock = 0.0f;
  void freezeInputs();
  // Returns true while a moment holds the fight still this tick.
  bool updateCameraMoment(float dtMs);
  // The dungeon exit's ending (RunExit.h): starts the b-roll moment when the
  // countdown runs out, and tells the director when it is over.
  void updateRunEnding(float dtMs);
  // The bosses' reveals (BossReveal.h): the rule, fed the server's facts.
  void updateBossReveal();
  struct Reveal {
    BossReveal::Facts map;        // the markers, set up for an instance map
    const char* momentName = "";  // the camera moment it plays
    const char* label = "";       // for the log
    Arena::InstanceMob mob = Arena::InstanceMob::None;
    bool pullsAtEnd = false;      // the moment ends with the boss pulled
  };
  Reveal reveals[2];              // [0] the Juggernaut, [1] the Altar Fiend
  Reveal* momentReveal = nullptr; // the reveal whose moment is running
  void revealMomentEnded();       // what happens when the roar is over
  bool brollRunning = false;
  bool debugExitFired = false;
  float debugExitClock = 0.0f;
  void sendCameraMoment(uint32_t conn);

  std::unordered_map<uint32_t, CrewPilot> cpuPilots;
  // The CPU crew's shared brain (CrewBrain.h), made the first time CPUs
  // fight. Off: the pilots' own rules only (--classic-crew).
  std::unique_ptr<CrewBrain> crewBrain;
  std::mt19937 cpuRng{std::random_device{}()};
  // H3 (#123): each CPU's build (CpuBuilds index), chosen per match, and
  // the pace of its suit work (one step per CPU_SUIT_STEP_MS).
  std::unordered_map<uint32_t, int> cpuBuilds;
  float cpuSuitTimerMs = 0.0f;
  Arena::MatchPhase lastCpuPhase = Arena::MatchPhase::Lobby;
  void driveCpuSuits(float dtMs);
  void spaceCrew(float dtMs);
  void applyClientInput(Player& player, const ClientInputPacket& input);
  void processClientInput(uint32_t clientId, const uint8_t* data, size_t size);
  void processUseItem(uint32_t clientId, const uint8_t* data, size_t size);
  void processEquipItem(uint32_t clientId, const uint8_t* data, size_t size);
  void broadcastStateUpdate();
  void broadcastInventoryUpdate(uint32_t playerId);
  // Rejoin mid-run (HelloPacket). A player whose connection drops while
  // their hero is in a run is not removed: the hero stays, piloted by the
  // CPU, for REJOIN_HOLD_MS, and a client that says the same token takes
  // it back. A hero keeps its id for good; a rejoined connection maps to
  // it (heroOf / connOf), every other connection is its own hero.
  static constexpr float REJOIN_HOLD_MS = 5.0f * 60.0f * 1000.0f;
  std::unordered_map<uint32_t, uint64_t> rejoinToken;  // hero -> token
  std::unordered_map<uint32_t, uint32_t> heroOfConn, connOfHero;
  std::unordered_map<uint32_t, float> heldMs;  // held heroes, ms held
  std::mt19937_64 tokenRng{std::random_device{}()};
  uint32_t heroOf(uint32_t conn) const;
  uint32_t connOf(uint32_t hero) const;
  void welcomeNewcomer(uint32_t conn, uint32_t playerId);
  void removePlayer(uint32_t playerId);
  void onHello(uint32_t conn, const HelloPacket& hello);
  void releaseHeldHeroes(float dtMs);
  // The meters (MeterLedgerPacket): each hero's ledger since the run
  // started, sent every METER_SEND_MS to everyone when it moved.
  static constexpr float METER_SEND_MS = 500.0f;
  float meterClockMs = 0.0f;
  uint16_t meterRun = 0;
  std::unordered_map<uint32_t, MeterLedgerPacket> meterBase, meterSent;
  MeterLedgerPacket meterTotals(uint32_t heroId) const;
  void startMeterRun();
  void broadcastMeters(float dtMs);
  // The run recap (MatchDirector::runRecap): its numbers from the meters, and
  // the one reliable send per win.
  void fillRecap(RunRecapPacket& recap) const;
  void sendRecap();
  uint32_t recapSent = 0;
  // Names this server process to a client: the run number restarts with it.
  uint32_t recapEpoch = std::random_device{}();

  // Helper methods for player spawning
  Player createPlayer(uint32_t playerId);
  bool findValidSpawnPosition(float& x, float& y);
  void assignPlayerColor(Player& player, size_t playerCount);

  // Arena match glue
  void handleEnemyDeaths();
  void processArenaPickups();
  void clearArenaPickups(bool includeCivilianProps = false);
  void broadcastEffects();
  // Effect lab: add server-side allies that stand beside `owner`.
  void spawnTrainingAllies(const Player& owner);
  // Training: a healer's drill. Three allies who take scripted damage (a
  // tank at the tank dummy, chip, a telegraphed volley and a telegraphed
  // killing blow) appear once a Winger is in the room.
  void updateHealerDrill(float dtMs);
  // --hero-tutorial (MatchDirector::tutorialMode).
  void startHeroTutorial();
  std::unique_ptr<HeroTutorial::Director> heroTutorial;
  float drillClockMs = 0.0f;
  bool drillSpawned = false;

  // World item management methods
  void spawnWorldItem(uint32_t itemId, float x, float y);
  void processItemPickupRequest(uint32_t clientId, const uint8_t* data,
                                size_t size);
  // Start the objective in reach of this player (a player's ObjectiveInteract
  // packet, or a CPU sent to work one by the crew brain).
  void startObjectiveInteraction(uint32_t playerId);
  void processObjectiveInteract(uint32_t clientId, const uint8_t* data,
                                size_t size);

  // Objective management methods
  void broadcastObjectiveState(uint32_t objectiveId);
  void broadcastAllObjectives(uint32_t clientId);

  // Per-frame objective side effects (gas damage, LittleJohn activation)
  void updateObjectiveSideEffects(float deltaTime);

  // Link LittleJohn objectives to their guardian enemies
  void initializeLittleJohnGuardians();
  // A new match: camps and objectives back as the map has them.
  void resetWorld();
  // A new match lands on a different crash site (maps with several): moves
  // the ship, its hull and the crew there. The planet's objectives and camps
  // stay where they are; those in reach of the site are in play, plus the
  // ship's own (its turrets).
  void chooseLandingSite();
  std::vector<Objective> siteObjectives() const;
  // The objectives as the map places them, to restore for a new match.
  std::vector<Objective> mapObjectives;
};
