#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <random>
#include <unordered_map>
#include <unordered_set>

#include "TerrainGrid.h"

#include "ArenaData.h"
#include "Enemy.h"
#include "NetworkProtocol.h"
#include "Player.h"
#include "RunExit.h"

class AbilitySystem;
class EnemySystem;

// Runs a match: lobby -> rounds (roam the planet, fight, bank scrap) ->
// nights (intermission: the crew camps where it stands; the ship is the safe
// camp) -> boss -> victory / defeat.
// It decides *when* and *what* spawns, owns the ship and the scoreboard, and
// hands out loot. How things fight is AbilitySystem / EnemySystem's job.
class MatchDirector {
 public:
  struct Hooks {
    // Drop a pickup in the world (Arena::PickupId).
    std::function<void(uint32_t itemId, float x, float y)> spawnPickup;
    // Remove every pickup lying on the ground.
    std::function<void()> clearPickups;
    // A new match: camps back at full strength, objectives undone.
    std::function<void()> resetWorld;
    // The ship reached a tier (Arena::Tuning::SHIP_TIER_*): its hull
    // footprint changes.
    std::function<void(int tier)> setShipTier;
    std::function<void(uint32_t)> cpuRemoved;
    // A match or an instance run began: the meters start again.
    std::function<void()> runStarted;
    // A run was won: fill in the numbers only the server's meters hold (each
    // row's damage and healing, the run number, the roles' moments).
    std::function<void(RunRecapPacket&)> recapFill;
  };

  MatchDirector(std::unordered_map<uint32_t, Player>& players,
                EnemySystem* enemySystem, AbilitySystem* abilitySystem,
                float shipX, float shipY, float worldWidth, float worldHeight,
                Hooks hooks, bool managedCrew = false);

  void update(float dtMs);

  // The map's regions: each is dealt a genus per match (Arena::regionGenus).
  void setTerrain(const TerrainGrid* terrain);
  void seedRegionLayout(uint32_t seed);
  void setRoamingPacks(bool enabled) { roamingPacks = enabled; }
  // Prowlers fill long quiet gaps in a round (Tuning::PROWLER_*). On by
  // default; ArenaSim and tests can switch them off to compare.
  void setProwlers(bool enabled) { prowlers = enabled; }
  int prowlerPacksThisMatch() const { return prowlerPacks; }
  int prowlerBehemothsThisMatch() const { return prowlerBehemoths; }
  // A bigger map has a bigger storm: the zone's radii and the "far"
  // objective distance are the Tuning values times this (map property
  // "zone_scale"; 1 on the prototype arena).
  void setZoneScale(float scale);
  // The ship lands somewhere else (a new match on a map with several
  // landing sites): the zone, the raids and the crew follow it.
  void moveShip(float x, float y);
  // The genus that holds this spot of the planet this match.
  Arena::Genus genusAt(float x, float y) const;

  // ---- events from the rest of the server --------------------------------
  void onPlayerJoined(Player& player);
  void onPlayerLeft(uint32_t playerId);
  // characterId 0 means the player went back to the main menu: they leave
  // the fight and may pick any character again.
  void onCharacterSelected(Player& player, uint32_t characterId);
  // Ready. In a co-op lobby (two or more people connected), the host's
  // ready is Start: the run waits for it instead of starting on its own.
  // admin: the client says it runs admin mode (Settings admin=true or
  // --admin); it only matters with fullCrewHumans on.
  void onReady(Player& player, bool ready, bool admin = false);
  // The host: the longest-connected person (lowest client id), 0 if none.
  uint32_t hostId() const;
  int connectedHumans() const;
  // node: an Arena::suitNode index, or Arena::CORE_NODE.
  void onSlotInfusion(Player& player, Arena::Genus genus,
                      Arena::InfusionPart part, int grade, int node);
  void onCombineInfusion(Player& player, Arena::Genus genus, int grade,
                         Arena::InfusionPart targetPart,
                         Arena::InfusionPart otherPart);
  void onEnemyKilled(const Enemy& enemy, uint32_t killerId);
  // Returns true if the pickup was consumed.
  bool onPickup(Player& player, uint32_t itemId);
  // salvagedScrap: the player picks up a scrapyard's bundle
  // (Tuning::SCRAP_BUNDLE), carried until banked at the ship or spent.
  void onObjectiveCompleted(Player& player, bool salvagedScrap,
                            float objectiveX, float objectiveY);
  // A Derelict Turret objective was repaired: the next roof turret stands
  // up on the ship. Returns false if every roof turret is already up. The
  // repair's scrap is paid by the caller (payForTurretRepair) before this.
  bool onTurretRepaired(Player& player);
  // A derelict turret repair costs Tuning::TURRET_REPAIR_SCRAP of the
  // repairer's carried scrap: checked when the repair starts, paid when it
  // finishes (walking away costs nothing).
  bool canAffordTurretRepair(const Player& player) const {
    return player.scrapCarried >= Arena::Tuning::TURRET_REPAIR_SCRAP;
  }
  void payForTurretRepair(Player& player);
  // Carried scrap: picked up, then banked at the ship or spent in the field.
  // Carrying Tuning::SCRAP_HEAVY_LOAD or more slows the player.
  void addScrap(Player& player, int amount);
  void spendScrap(Player& player, int amount);
  // Someone started hammering on a derelict turret: a pack comes for the
  // noise, from the side away from the ship.
  void onRepairNoise(float x, float y);
  // Spend banked scrap on the ship's next tier. Intermission only; returns
  // false if it is not intermission, the ship is at its top tier, or the
  // crew has not banked enough.
  bool onShipUpgrade(Player& player);
  // Set up a field station at the player's camp for carried scrap (issue
  // #45). Intermission only, away from the ship, not already inside a
  // station, one per player per night. Returns whether one was built.
  bool onBuildFieldStation(Player& player);
  // Inside a field station's radius tonight.
  bool atFieldStation(const Player& player) const;
  void damageShip(float amount);
  void onDebugCommand(Player& player, DebugCommandKind command, uint8_t arg);

  // ---- state -------------------------------------------------------------
  Arena::MatchPhase phase() const { return currentPhase; }
  bool hasCpuCrew() const;
  int round() const { return currentRound; }
  float shipHealth() const { return shipHp; }
  int shipTier() const { return tier; }
  int scrapInBank() const { return scrapBanked; }
  float shipMaxHealth() const {
    return Arena::Tuning::SHIP_TIER_MAX_HEALTH[tier];
  }
  float safeRadius() const {
    return Arena::Tuning::SHIP_TIER_SAFE_RADIUS[tier];
  }
  float zoneRadius() const { return zone; }
  float shipPosX() const { return shipX; }
  float shipPosY() const { return shipY; }
  MatchStatePacket buildState() const;
  // True while enemies and abilities are live.
  bool inCombat() const {
    return currentPhase == Arena::MatchPhase::Round ||
           currentPhase == Arena::MatchPhase::BossFight;
  }

  // Enemy questions in raids and stray packs (F6, #119). ArenaSim's
  // single-kind trials turn them off so they measure one kind alone.
  void setQuestionsEnabled(bool on) { questionsEnabled = on; }
  // Mythic+ pack trial (MPLUS_SPIKE.md): the round clock and the director's
  // spawns stop, and a fresh pack drops at (x, y) with the crew topped up.
  // gatherCrew: first bring the crew home to the ship (ArenaSim).
  void startPackTrial(float x, float y, bool gatherCrew = false);
  bool inPackTrial() const { return packTrial; }
  // --pack-trial (Client --embedded or Server): every round is a pack trial
  // that drops a fresh pack near the ship after each clear or wipe.
  static bool packTrialMode;
  // --training: you alone (no crew bots) against training dummies by the
  // ship; no clock, no raids, and you get straight back up when you die.
  static bool trainingMode;
  // With trainingMode (--hero-tutorial): the lessons run the room
  // (HeroTutorial.h), so no dummies and no revives of its own.
  static bool tutorialMode;
  // --instance (docs/design/INSTANCE_0.md): a dungeon run on an instance
  // map. No rounds, storm, raids, prowlers, night or scrap: the map's
  // packs, a forces bar, doors held by gate groups, a run clock with no
  // stakes yet, and a wipe resets the packs and sends the crew home.
  static bool instanceMode;
  // The opening tutorial (first boot): the instance run opens with the whole
  // crash intro, which nobody can skip. For one run: the lobby after it goes
  // back to starting runs straight in.
  static bool openingCrash;
  // A hosted run (the Server binary with --instance; testers join it over the
  // network): the lobby waits for this many humans to lock in a hero (0 = off,
  // the rule is not used: Solo, Training, --embedded, the sim and the tests
  // keep the old start). With it on, the run starts by itself at that many
  // humans locked in; fewer start only when a locked-in human whose client
  // says it is an admin presses Start (onReady's `admin`). Convenience for
  // the team's own Monday runs, not security: the claim is just a byte.
  static int fullCrewHumans;
  // From the map (generate_instance.py): forces needed, and the finish disc.
  void setInstanceMap(int forcesRequired, float finishX, float finishY,
                      float finishR);
  struct InstanceRun {
    int forces = 0;          // forces killed so far
    int forcesRequired = 0;
    float clock = 0.0f;      // seconds, death penalties included
    int deaths = 0;
    int wipes = 0;
    uint8_t doorsOpen = 0;   // bit n: door n open
    uint8_t gates = 0;       // bit n: the map has a gate group n
    bool finished = false;
    bool failed = false;     // finished with the whole crew dead
    float restartMs = 0.0f;  // finished: until a fresh run starts
    float finishX = 0.0f, finishY = 0.0f, finishR = 0.0f;
    // Boss 1's reveal (BossReveal.h) has played, or was skipped, in this run.
    // A fresh run (a wipe, a restart) starts with it false: the door is shut
    // again and the Juggernaut is new to the crew.
    bool bossSeen = false;
    // The Altar Fiend's reveal and roar: the same rule, the same once per run.
    bool altarSeen = false;
  };
  const InstanceRun& instanceRun() const { return run; }
  // The run recap (RunRecap.h): taken once, the tick the last boss falls,
  // from the heroes that took part. Null until a run is won, and again from
  // the next run's start. recapSerial() moves each time one is taken, so
  // the server knows when to send it.
  const RunRecapPacket* runRecap() const { return hasRecap ? &recap : nullptr; }
  uint32_t recapSerial() const { return recapTaken; }
  void markBossSeen() { run.bossSeen = true; }
  void markAltarSeen() { run.altarSeen = true; }
  // The way out of a won run (RunExit.h): an exit opens in the last room when
  // the last boss falls. Off until a map names where it stands, so the sim
  // and maps without one keep the old result-then-restart.
  void setInstanceExit(float x, float y) { exitRun.place(x, y); }
  void setExitEnabled(bool on) { exitRun.setEnabled(on); }
  const RunExit::Machine& exitState() const { return exitRun; }
  // The b-roll moment ran out (or never started): the title picture.
  void onExitBrollEnded() { exitRun.brollEnded(); }
  // --exit-now: win the run on the spot and open the exit, the crew near it.
  void debugFinishRun();
  // A Warden's prisoner broke free at (x, y) (issue #108): it drops scrap
  // and maybe an infusion, and whoever freed it scores.
  void onPrisonerFreed(float x, float y, uint32_t freerId);
  // A fresh run: the map's mobs back in place, the crew at the entrance
  // (after a result, or when the host restarts it).
  void restartInstanceRun();

 private:
  InstanceRun run;
  RunExit::Machine exitRun;
  void updateExit(float dtMs);
  void endRunToLobby();
  std::unordered_set<uint32_t> counted;  // instance: deaths already counted
  // Every hero that was in this run (a leaver keeps their row; a CPU that
  // filled in is its own), with its last hero and deaths this run.
  struct RosterEntry {
    uint8_t characterId = 0;
    bool cpu = false;
    int deaths = 0;
  };
  std::map<uint32_t, RosterEntry> roster;
  void noteRoster();
  void takeRecap();
  RunRecapPacket recap;
  bool hasRecap = false;
  uint32_t recapTaken = 0;
  void updateInstance(float dtMs);
  void startInstanceRun();
  std::unordered_map<uint32_t, Player>& players;
  const TerrainGrid* terrain = nullptr;
  uint8_t regionGenera[Arena::REGION_SLOTS] = {};
  float zoneScale = 1.0f;
  // Its own stream, seeded fresh per server: the layout differs between
  // runs, while everything rng drives stays reproducible.
  std::mt19937 regionRng{std::random_device{}()};
  void dealRegions();
  EnemySystem* enemies;
  AbilitySystem* abilities;
  float shipX, shipY;
  float worldWidth, worldHeight;
  Hooks hooks;
  bool managedCrew;
  bool startRequested = false;  // the host pressed Start (lobby)
  bool roamingPacks = false;
  bool prowlers = true;
  float quietSec = 0.0f;  // no enemy near any living crewmate (prowlers)
  int prowlerPacks = 0;
  int prowlerBehemoths = 0;
  bool spawningProwlers = false;  // spawnPack is filling a prowler pack
  uint32_t nextCpuId = FIRST_CPU_PLAYER_ID;
  std::mt19937 crewRng{std::random_device{}()};

  Arena::MatchPhase currentPhase = Arena::MatchPhase::Lobby;
  int currentRound = 0;
  float phaseTimeLeft = 0.0f;  // seconds
  float phaseElapsed = 0.0f;   // seconds
  float shipHp = Arena::Tuning::SHIP_START_HEALTH;
  float zone = Arena::Tuning::ZONE_START_RADIUS[0];
  int scrapBanked = 0;  // delivered and not yet spent on a tier
  int tier = 0;         // the ship's upgrade tier
  uint32_t bossId = 0;
  bool bossSpawned = false;

  // Cadence timers (milliseconds)
  float spawnTimer = 0.0f;
  float raidTimer = 0.0f;
  float zoneTickTimer = 0.0f;
  // Roof turrets, stood up by repairing Derelict Turret objectives.
  struct RoofTurret {
    bool online = false;
    float aim = 0.0f;  // radians, clockwise from straight down
    float cooldownMs = 0.0f;
    float recoilMs = 0.0f;
    uint32_t targetId = 0;
  };
  RoofTurret roofTurrets[Arena::Tuning::ROOF_TURRET_COUNT];
  float shipAlertCooldown = 0.0f;
  bool announcedNightfall = false;
  int killsThisRound = 0;
  int infusionDropsThisRound = 0;
  std::unordered_map<uint32_t, int32_t> roundStartScore;
  std::unordered_map<uint32_t, bool> wasDead;
  // Players who left for the main menu during a round. Picking again that
  // round brings them back with abilities on cooldown, and still down if
  // they left down, so the menu is no escape or free refresh.
  struct MenuLeave {
    int round;
    bool down;
  };
  std::unordered_map<uint32_t, MenuLeave> leftForMenu;
  std::unordered_set<uint32_t> away;  // at the menu, may Rejoin
  // Tonight's field stations, and who has built one tonight.
  std::vector<FieldStationState> stations;
  std::unordered_set<uint32_t> builtStationTonight;
  void clearFieldStations() {
    stations.clear();
    builtStationTonight.clear();
  }

  void leaveToMenu(Player& player);
  void fillCrew();
  void removeCpu(uint32_t id);
  int humanParticipantCount() const;
 public:
  // A player at the main menu gives up their place in the running match:
  // no Rejoin penalties to remember. If that leaves nobody playing it and
  // nobody away who might come back, the match resets to the lobby.
  void onAbandon(Player& player);
  // Away at the menu, able to Rejoin (left with characterId 0, not abandoned).
  bool isAway(uint32_t playerId) const { return away.count(playerId) != 0; }

 private:
  std::mt19937 rng{4242};

  // Phase transitions
  void startIntro();
  void startRound(int round);
  void endRound();
  void startIntermission();
  void startBossFight();
  void finishMatch(bool victory);
  void resetMatch();

  // Per-phase updates
  void updateLobby(float dtMs);
  void updateIntro(float dtMs);
  void updateRound(float dtMs);
  void updateIntermission(float dtMs);
  void updateBossFight(float dtMs);
  void updateEnd(float dtMs);

  // Shared helpers
  void updateSpawning(float dtMs, bool bossPhase);
  void updateZoneDamage(float dtMs);
  void updateRoofTurrets(float dtMs);
  void updateDeathsAndRevives(float dtMs);
  void updateScrapDelivery();
  // genusOverride / swarmersOnly are for playtest cheats.
  void spawnPack(float x, float y, int size, bool targetShip,
                 Arena::Genus genusOverride = Arena::Genus::None,
                 bool swarmersOnly = false);
  void spawnRaid();
  // Enemy questions (F6, #119): add some to a pack at (x, y).
  void addQuestions(float x, float y, bool raid);
  int liveQuestions() const;
  Arena::EnemyKind lastQuestion = Arena::EnemyKind::Count;  // none yet
  bool questionsEnabled = true;
  bool packTrial = false;
  float packTrialRestartMs = -1.0f;  // counting down to the next pull
  int packTrialPulls = 0;
  void updatePackTrialLoop(float dtMs);
  bool trainingSpawned = false;
  bool placedAtDummy = false;  // GAMBIT_AT_DUMMY, once
  std::unordered_map<uint32_t, float> trainingDownMs;
  void updateTraining(float dtMs);
  void spawnBoss();
  void dropLoot(const Enemy& enemy);
  void bringPlayersHome(bool reviveAndHeal);
  // Night falls where the crew stands: heal by camp, revive or send home
  // the downed, bank scrap only at the ship.
  void makeCamp();
  // Dawn: an ambush near every camp out of the ship's reach.
  void dawnAmbush();
  bool atShip(const Player& player) const;
  // Slotting and combining only happen beside the ship during a match.
  bool canWorkOnSuit(const Player& player) const;
  void bankScrap(Player& player);
  // Applies or lifts the heavy-load slow after the carried amount changed.
  void updateScrapLoad(Player& player, bool wasHeavy);
  // Drops everything the player carries on the ground where they stand.
  void dropCarriedScrap(Player& player);

  int participantCount() const;
  int livingParticipants() const;
  bool allParticipantsReady() const;
  void runEffectLab(Player& player, EffectLabAction action);
  bool isParticipant(const Player& player) const {
    return player.characterId != 0;
  }
  float random01();
  float randomRange(float lo, float hi);
  Arena::Genus randomGenus();
  Arena::InfusionPart randomPart();
  bool insideWorld(float x, float y) const;
  void updateProwlers(float dtMs);
  bool spawnProwlers();
  void prowlerBehemoth(float x, float y, int roundIndex);
};
