#include "MatchDirector.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "AbilitySystem.h"
#include "CollisionSystem.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Ground.h"
#include "HealthLedger.h"
#include "Infusions.h"
#include "Logger.h"
#include "QuestionMix.h"

using Arena::Archetype;
using Arena::charactersForRole;
using Arena::CREW_ROLES;
using Arena::kitInfo;
using Arena::KitInfo;
using Arena::EnemyKind;
using Arena::EnemyTier;
using Arena::Genus;
using Arena::MatchPhase;
namespace Tuning = Arena::Tuning;

namespace {

constexpr float PI = 3.14159265f;
constexpr float END_SCREEN_SECONDS = 8.0f;
constexpr float MIN_SPAWN_DISTANCE = 430.0f;   // from any living player
constexpr float MAX_SPAWN_DISTANCE = 1050.0f;  // from the nearest player

float dist(float x0, float y0, float x1, float y1) {
  float dx = x1 - x0;
  float dy = y1 - y0;
  return std::sqrt(dx * dx + dy * dy);
}

}  // namespace

MatchDirector::MatchDirector(std::unordered_map<uint32_t, Player>& players,
                             EnemySystem* enemySystem,
                             AbilitySystem* abilitySystem, float shipX,
                             float shipY, float worldWidth, float worldHeight,
                             Hooks hooks, bool managedCrew)
    : players(players),
      enemies(enemySystem),
      abilities(abilitySystem),
      shipX(shipX),
      shipY(shipY),
      worldWidth(worldWidth),
      worldHeight(worldHeight),
      hooks(std::move(hooks)),
      managedCrew(managedCrew) {
  enemies->setShip(shipX, shipY, false);
  enemies->setShipDamageCallback([this](float amount) { damageShip(amount); });
  abilities->setCombatEnabled(false);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

float MatchDirector::random01() {
  return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
}

float MatchDirector::randomRange(float lo, float hi) {
  return std::uniform_real_distribution<float>(lo, hi)(rng);
}

Genus MatchDirector::randomGenus() {
  return static_cast<Genus>(
      std::uniform_int_distribution<int>(1, Arena::GENUS_COUNT)(rng));
}

Arena::InfusionPart MatchDirector::randomPart() {
  return static_cast<Arena::InfusionPart>(
      std::uniform_int_distribution<int>(0, Arena::PART_COUNT - 1)(rng));
}

bool MatchDirector::insideWorld(float x, float y) const {
  float halfWidth = worldWidth / 2.0f;
  float halfHeight = worldHeight / 2.0f;
  if (halfWidth <= 0.0f || halfHeight <= 0.0f) return true;
  return std::abs(x) / halfWidth + std::abs(y) / halfHeight <= 0.96f;
}

int MatchDirector::participantCount() const {
  int count = 0;
  for (const auto& [id, player] : players) {
    if (isParticipant(player)) count++;
  }
  return count;
}

bool MatchDirector::hasCpuCrew() const {
  return managedCrew &&
         std::any_of(players.begin(), players.end(), [](const auto& entry) {
           return isCpuPlayer(entry.first);
         });
}

int MatchDirector::humanParticipantCount() const {
  int count = 0;
  for (const auto& [id, player] : players) {
    if (!isCpuPlayer(id) && isParticipant(player)) count++;
  }
  return count;
}

int MatchDirector::livingParticipants() const {
  int count = 0;
  for (const auto& [id, player] : players) {
    if (isParticipant(player) && player.isAlive()) count++;
  }
  return count;
}

bool MatchDirector::allParticipantsReady() const {
  int count = 0;
  for (const auto& [id, player] : players) {
    if (!isParticipant(player) || isCpuPlayer(id)) continue;
    if (!player.ready) return false;
    count++;
  }
  return count > 0;
}

void MatchDirector::bringPlayersHome(bool reviveAndHeal) {
  int index = 0;
  int count = std::max(1, participantCount());
  for (auto& [id, player] : players) {
    if (!isParticipant(player)) continue;
    // A row in the open ground in front of the hull (the hull's footprint
    // is solid: arena.tmx, "ShipHull_*").
    float t = count == 1 ? 0.5f : static_cast<float>(index) / (count - 1);
    index++;
    player.x = shipX - 150.0f + 300.0f * t;
    player.y = shipY + 150.0f;
    player.vx = player.vy = 0.0f;
    // A blip of forced motion tells clients not to predict across the jump.
    player.forcedVx = player.forcedVy = 0.0f;
    player.forcedMs = 100.0f;
    if (reviveAndHeal) {
      player.health = player.maxHealth;
      player.deathTime = 0.0f;
      player.reviveProgress = 0.0f;
      wasDead[id] = false;
    }
  }
}

bool MatchDirector::atShip(const Player& player) const {
  return Ground::dist(player.x, player.y, shipX, shipY) <= safeRadius();
}

void MatchDirector::makeCamp() {
  // Who is still standing, and where.
  std::vector<uint32_t> standing;
  for (auto& [id, player] : players) {
    if (isParticipant(player) && !player.isDead()) standing.push_back(id);
  }
  auto alliesNear = [&](const Player& player) {
    int n = 0;
    for (uint32_t other : standing) {
      if (other == player.id) continue;
      const Player& p = players.at(other);
      if (dist(p.x, p.y, player.x, player.y) <= Tuning::CAMP_SHARE_RADIUS) n++;
    }
    return n;
  };
  auto campHeal = [&](Player& player, int allies) {
    float fraction = Tuning::CAMP_HEAL_FRACTION +
                     Tuning::CAMP_HEAL_PER_ALLY * static_cast<float>(allies);
    player.health = std::min(player.maxHealth,
                             player.health + player.maxHealth * fraction);
  };

  // The downed first, against who was standing at nightfall.
  int index = 0;
  for (auto& [id, player] : players) {
    if (!isParticipant(player) || !player.isDead()) continue;
    player.deathTime = 0.0f;
    player.reviveProgress = 0.0f;
    wasDead[id] = false;
    player.vx = player.vy = 0.0f;
    player.forcedVx = player.forcedVy = 0.0f;
    player.forcedMs = 100.0f;
    int allies = alliesNear(player);
    if (allies > 0) {
      // Carried into the camp: they wake there, at the camp's heal.
      player.health = 0.0f;
      campHeal(player, allies - 1);
      assert(player.health > 0.0f);
    } else {
      // Nobody came for them: they limp home through the dark.
      player.x = shipX - 120.0f + 80.0f * static_cast<float>(index++ % 4);
      player.y = shipY + 190.0f;
      player.health = player.maxHealth;
      player.scrapCarried = 0;  // dropped somewhere out there
    }
  }

  for (uint32_t id : standing) {
    Player& player = players.at(id);
    player.vx = player.vy = 0.0f;
    if (atShip(player)) {
      player.health = player.maxHealth;
      // Scrap carried home tonight still counts.
      if (player.scrapCarried > 0) bankScrap(player);
    } else {
      campHeal(player, alliesNear(player));
    }
  }
}

void MatchDirector::onRepairNoise(float x, float y) {
  if (currentPhase != MatchPhase::Round) return;
  int size = Tuning::REPAIR_NOISE_PACK + std::max(1, participantCount()) - 1;
  float ax = x - shipX, ay = y - shipY;
  float len = std::sqrt(ax * ax + ay * ay);
  if (len < 1.0f) {
    ax = 0.0f;
    ay = 1.0f;
    len = 1.0f;
  }
  for (int attempt = 0; attempt < 8; attempt++) {
    float spread = randomRange(-0.7f, 0.7f);
    float c = std::cos(spread), s = std::sin(spread);
    float dx = (ax * c - ay * s) / len, dy = (ax * s + ay * c) / len;
    float px = x + dx * Tuning::REPAIR_NOISE_DISTANCE;
    float py = y + dy * Tuning::REPAIR_NOISE_DISTANCE;
    if (!insideWorld(px, py)) continue;
    spawnPack(px, py, size, false);
    addQuestions(px, py, false);
    Logger::info("Match: a turret repair drew a pack");
    return;
  }
}

void MatchDirector::dawnAmbush() {
  int round = std::min(currentRound, Tuning::ROUND_COUNT);
  int size = Tuning::DAWN_AMBUSH_SIZE[round - 1];
  if (size <= 0) return;
  // One ambush per camp: crewmates within sharing range are one camp.
  std::vector<std::pair<float, float>> camps;
  for (auto& [id, player] : players) {
    if (!isParticipant(player) || player.isDead() || atShip(player)) continue;
    bool joined = false;
    for (auto& camp : camps) {
      if (dist(camp.first, camp.second, player.x, player.y) <=
          Tuning::CAMP_SHARE_RADIUS) {
        joined = true;
        break;
      }
    }
    if (!joined) camps.emplace_back(player.x, player.y);
  }
  for (const auto& [cx, cy] : camps) {
    // Try a few directions for a spot on the planet.
    for (int attempt = 0; attempt < 8; attempt++) {
      float angle = randomRange(0.0f, 6.2831853f);
      float x = cx + std::cos(angle) * Tuning::DAWN_AMBUSH_DISTANCE;
      float y = cy + std::sin(angle) * Tuning::DAWN_AMBUSH_DISTANCE;
      if (!insideWorld(x, y)) continue;
      spawnPack(x, y, size, false);
      addQuestions(x, y, false);
      Logger::info("Match: dawn ambush near a wild camp");
      break;
    }
  }
}

// ---------------------------------------------------------------------------
// Phase transitions
// ---------------------------------------------------------------------------

void MatchDirector::startRound(int round) {
  fillCrew();
  clearFieldStations();  // they last one night
  currentRound = round;
  currentPhase = MatchPhase::Round;
  phaseTimeLeft = Tuning::ROUND_SECONDS[round - 1];
  phaseElapsed = 0.0f;
  zone = Tuning::ZONE_START_RADIUS[round - 1] * zoneScale;
  spawnTimer = 800.0f;
  raidTimer = Tuning::RAID_FIRST_MS;
  zoneTickTimer = 0.0f;
  quietSec = 0.0f;
  announcedNightfall = false;
  killsThisRound = 0;
  infusionDropsThisRound = 0;
  bossId = 0;
  bossSpawned = false;

  enemies->despawnAll();
  abilities->effects().clearAllEnemies();
  abilities->clearTransient();
  abilities->setMovementLocked(false);
  if (hooks.clearPickups) hooks.clearPickups();

  // The first morning is at the crash. After that the crew wakes wherever
  // it camped, still holding any scrap it did not bring home.
  if (round == 1) bringPlayersHome(true);
  for (auto& [id, player] : players) {
    if (!isParticipant(player)) continue;
    abilities->resetPlayerForRound(player);
    player.ready = false;
    if (round == 1) player.scrapCarried = 0;
    roundStartScore[id] = player.score;
  }

  enemies->setShip(shipX, shipY, true);
  if (instanceMode) startInstanceRun();
  if (round > 1) dawnAmbush();
  abilities->setCombatEnabled(true);
  // DAYBREAK is the arena's day; an instance run has no night.
  if (!instanceMode) abilities->fxAnnounce(Announcement::RoundStart);
  Logger::info("Match: round " + std::to_string(round) + " started");
}

void MatchDirector::endRound() {
  // Night falls where everyone stands (makeCamp, in startIntermission).
  // "When I win, we win": the round's top scorer earns an extra infusion.
  // The top scorer for their role: score gained against par (Rating), so a
  // Winger's good round is as likely to win it as a Striker's.
  uint32_t mvp = 0;
  float best = 0.0f;
  for (auto& [id, player] : players) {
    if (!isParticipant(player)) continue;
    int32_t gained = player.score - roundStartScore[id];
    float rated = static_cast<float>(
        Arena::ratingPercent(player.characterId, player.resource, gained));
    if (gained > 0 && rated > best) {
      best = rated;
      mvp = id;
    }
  }
  if (mvp != 0 && participantCount() > 1) {
    Infusions::addToInventory(players[mvp], randomGenus(), randomPart());
  }

  if (currentRound >= Tuning::ROUND_COUNT) {
    startIntermission();  // one last breather before the boss
  } else {
    startIntermission();
  }
}

void MatchDirector::startIntermission() {
  clearFieldStations();  // they last one night
  currentPhase = MatchPhase::Intermission;
  phaseTimeLeft = Tuning::INTERMISSION_SECONDS;
  phaseElapsed = 0.0f;

  enemies->despawnAll();
  abilities->effects().clearAllEnemies();
  abilities->clearTransient();
  abilities->setCombatEnabled(false);
  enemies->setShip(shipX, shipY, false);
  if (hooks.clearPickups) hooks.clearPickups();

  makeCamp();
  abilities->setMovementLocked(true);
  for (auto& [id, player] : players) {
    if (!isParticipant(player)) continue;
    abilities->resetPlayerForRound(player);
    player.ready = false;
  }
  abilities->fxAnnounce(Announcement::Intermission);
  Logger::info("Match: intermission after round " +
               std::to_string(currentRound));
}

void MatchDirector::startBossFight() {
  clearFieldStations();  // they last one night
  currentPhase = MatchPhase::BossFight;
  currentRound = Tuning::ROUND_COUNT + 1;
  phaseTimeLeft = 0.0f;
  phaseElapsed = 0.0f;
  zone = Tuning::BOSS_ZONE_RADIUS;
  spawnTimer = 6000.0f;
  bossSpawned = false;
  bossId = 0;

  enemies->despawnAll();
  abilities->clearTransient();
  abilities->setMovementLocked(false);
  // The finale is at the ship, whoever camped where.
  bringPlayersHome(true);
  for (auto& [id, player] : players) {
    if (!isParticipant(player)) continue;
    abilities->resetPlayerForRound(player);
    player.ready = false;
    if (player.scrapCarried > 0) bankScrap(player);
  }
  // The ship is beyond saving in the finale: nothing left to raid.
  enemies->setShip(shipX, shipY, false);
  abilities->setCombatEnabled(true);
  abilities->fxAnnounce(Announcement::BossIncoming);
  Logger::info("Match: boss fight started");
}

void MatchDirector::finishMatch(bool victory) {
  clearFieldStations();  // they last one night
  currentPhase = victory ? MatchPhase::Victory : MatchPhase::Defeat;
  phaseTimeLeft = END_SCREEN_SECONDS;
  phaseElapsed = 0.0f;
  abilities->setCombatEnabled(false);
  abilities->setMovementLocked(false);
  abilities->clearTransient();
  enemies->setShip(shipX, shipY, false);
  if (victory) {
    for (auto& [id, player] : players) {
      if (isParticipant(player)) player.score += Tuning::SCORE_BOSS;
    }
  } else {
    enemies->despawnAll();
  }
  for (auto& [id, player] : players) player.ready = false;
  abilities->fxAnnounce(victory ? Announcement::Victory
                                : Announcement::Defeat);
  Logger::info(std::string("Match: ") + (victory ? "VICTORY" : "DEFEAT"));
}

void MatchDirector::resetMatch() {
  for (auto it = players.begin(); it != players.end();) {
    const uint32_t id = (it++)->first;
    if (isCpuPlayer(id)) removeCpu(id);
  }
  clearFieldStations();  // they last one night
  exitRun.reset();
  run.finished = run.failed = false;
  roster.clear();  // the lobby holds no recap
  hasRecap = false;
  currentPhase = MatchPhase::Lobby;
  openingCrash = false;
  away.clear();  // a new match: nobody is away from it
  leftForMenu.clear();
  currentRound = 0;
  lastQuestion = EnemyKind::Count;
  phaseTimeLeft = 0.0f;
  shipHp = Tuning::SHIP_START_HEALTH;
  scrapBanked = 0;
  tier = 0;
  if (hooks.setShipTier) hooks.setShipTier(0);
  for (RoofTurret& turret : roofTurrets) turret = RoofTurret();
  bossId = 0;
  bossSpawned = false;
  prowlerPacks = 0;
  prowlerBehemoths = 0;
  quietSec = 0.0f;
  zone = Tuning::ZONE_START_RADIUS[0] * zoneScale;
  dealRegions();
  enemies->despawnAll();
  abilities->effects().clearAllEnemies();
  if (hooks.resetWorld) hooks.resetWorld();
  abilities->clearTransient();
  abilities->setCombatEnabled(false);
  abilities->setMovementLocked(false);
  if (hooks.clearPickups) hooks.clearPickups();

  for (auto& [id, player] : players) {
    player.score = 0;
    player.scoreAccum = 0.0f;
    player.setupPoints = 0.0f;
    player.preventedPoints = 0.0f;
    player.saves = 0;
    player.preventWindowPoints = 0.0f;
    player.preventWindowEndMs = 0.0f;
    player.playsMade = 0;
    player.kills = 0;
    player.deaths = 0;
    player.ready = false;
    player.scrapCarried = 0;
    Infusions::resetLoadout(player);
    if (isParticipant(player)) abilities->applyKitStats(player);
  }
  bringPlayersHome(true);
}

// ---------------------------------------------------------------------------
// Update
// ---------------------------------------------------------------------------

void MatchDirector::update(float dtMs) {
  // Fractional score becomes whole points.
  for (auto& [id, player] : players) {
    if (player.scoreAccum >= 1.0f) {
      int whole = static_cast<int>(player.scoreAccum);
      player.score += whole;
      player.scoreAccum -= whole;
    }
  }
  shipAlertCooldown = std::max(0.0f, shipAlertCooldown - dtMs);
  if (inCombat()) updateRoofTurrets(dtMs);

  switch (currentPhase) {
    case MatchPhase::Lobby:
      updateLobby(dtMs);
      break;
    case MatchPhase::Intro:
      updateIntro(dtMs);
      break;
    case MatchPhase::Round:
      updateRound(dtMs);
      break;
    case MatchPhase::Intermission:
      updateIntermission(dtMs);
      break;
    case MatchPhase::BossFight:
      updateBossFight(dtMs);
      break;
    case MatchPhase::Victory:
    case MatchPhase::Defeat:
      updateEnd(dtMs);
      break;
  }
}

uint32_t MatchDirector::hostId() const {
  // The host is the person who has been here longest: the lowest client id
  // still connected (ids only grow). If they leave, the next one takes over.
  uint32_t host = 0;
  for (const auto& [id, player] : players) {
    if (isCpuPlayer(id)) continue;
    if (host == 0 || id < host) host = id;
  }
  return host;
}

int MatchDirector::connectedHumans() const {
  int count = 0;
  for (const auto& [id, player] : players) {
    if (!isCpuPlayer(id)) count++;
  }
  return count;
}

void MatchDirector::updateLobby(float dtMs) {
  (void)dtMs;
  if (fullCrewHumans > 0) {
    // A hosted run: it starts when enough humans have locked in, or when an
    // admin client starts it with fewer (CPU heroes take the empty roles
    // in startIntro). Nobody else can start it early, host or not.
    const bool full = humanParticipantCount() >= fullCrewHumans;
    if ((full || startRequested) && humanParticipantCount() >= 1) startIntro();
    startRequested = false;
    return;
  }
  // Co-op: the host launches the run (Start in the lobby), so nobody is
  // pulled into the crash while a friend is still choosing. Whoever has not
  // picked by then drops in at the ship when they do (late join).
  if (connectedHumans() >= 2) {
    const auto host = players.find(hostId());
    const bool hostReady = host != players.end() && isParticipant(host->second);
    if (startRequested && hostReady) startIntro();
    startRequested = false;
    return;
  }
  startRequested = false;
  // Alone (or a CPU-only sim): start once everyone has picked a character,
  // straight into the crash intro, which is the count-in.
  int total = static_cast<int>(players.size());
  int picked = participantCount();
  const bool allRolesPicked = managedCrew &&
      picked == static_cast<int>(std::size(CREW_ROLES));
  if (total > 0 && (picked == total || allRolesPicked)) startIntro();
}

void MatchDirector::fillCrew() {
  if (trainingMode) return;  // you train alone
  if (!managedCrew || (humanParticipantCount() == 0 && away.empty())) return;
  for (Archetype role : CREW_ROLES) {
    bool filled = std::any_of(players.begin(), players.end(),
                              [role](const auto& entry) {
      const KitInfo* kit = kitInfo(entry.second.characterId);
      return kit && Arena::crewRole(*kit) == role;
    });
    if (filled) continue;

    auto candidates = charactersForRole(role);
    candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                                    [](uint32_t c) {
                                      // A CPU MILES does not yet keep up
                                      // with Isaac (miles-kit.md): he is
                                      // for players. So are Judas and
                                      // Wade: the role screen promises Mina
                                      // for an empty Striker seat. Nolan's
                                      // kit is a stand-in.
                                      return !Arena::isOnRoster(c) ||
                                             c == Arena::CharacterId::Miles ||
                                             c == Arena::CharacterId::Judas ||
                                             c == Arena::CharacterId::Nolan ||
                                             c == Arena::CharacterId::Wade;
                                    }),
                     candidates.end());
    if (candidates.empty()) continue;
    const auto index =
        std::uniform_int_distribution<size_t>(0, candidates.size() - 1)(crewRng);
    const uint32_t id = nextCpuId++;
    Player& cpu = players.try_emplace(id).first->second;
    cpu.id = id;
    onPlayerJoined(cpu);
    cpu.characterId = candidates[index];
    abilities->applyKitStats(cpu);
  }
}

void MatchDirector::removeCpu(uint32_t id) {
  dropCarriedScrap(players.at(id));
  abilities->effects().clearEntity(id, false);
  players.erase(id);
  wasDead.erase(id);
  roundStartScore.erase(id);
  if (hooks.cpuRemoved) hooks.cpuRemoved(id);
}

void MatchDirector::startIntro() {
  fillCrew();
  // The crash (ArenaIntro.cpp draws it). The crew lies at the wreck, held
  // still, until the intro ends with everyone on their feet.
  currentPhase = MatchPhase::Intro;
  phaseTimeLeft = Arena::Intro::LENGTH;
  phaseElapsed = 0.0f;
  bringPlayersHome(true);
  abilities->setCombatEnabled(false);
  abilities->setMovementLocked(true);
  for (auto& [id, player] : players) player.ready = false;
  if (hooks.runStarted) hooks.runStarted();
  Logger::info("Match: intro");
}

void MatchDirector::updateIntro(float dtMs) {
  // Straight in: to the dummies, or into the instance (but a first boot
  // sees the crash).
  if (trainingMode || (instanceMode && !openingCrash)) phaseTimeLeft = 0.0f;
  phaseTimeLeft -= dtMs / 1000.0f;
  phaseElapsed += dtMs / 1000.0f;
  if (phaseTimeLeft <= 0.0f) startRound(1);
}

bool MatchDirector::packTrialMode = false;
bool MatchDirector::trainingMode = false;
bool MatchDirector::tutorialMode = false;
bool MatchDirector::instanceMode = false;
bool MatchDirector::openingCrash = false;
int MatchDirector::fullCrewHumans = 0;

void MatchDirector::setInstanceMap(int forcesRequired, float finishX,
                                   float finishY, float finishR) {
  assert(forcesRequired > 0 && finishR > 0.0f);
  run.forcesRequired = forcesRequired;
  run.finishX = finishX;
  run.finishY = finishY;
  run.finishR = finishR;
}

void MatchDirector::startInstanceRun() {
  openingCrash = false;  // it has played
  InstanceRun fresh;
  fresh.forcesRequired = run.forcesRequired;
  fresh.finishX = run.finishX;
  fresh.finishY = run.finishY;
  fresh.finishR = run.finishR;
  exitRun.reset();
  for (const auto& [id, e] : enemies->getEnemies()) {
    if (e.gate >= 0 && e.gate < 8) fresh.gates |= static_cast<uint8_t>(1u << e.gate);
  }
  run = fresh;
  counted.clear();
  roster.clear();
  hasRecap = false;
  recap = RunRecapPacket{};
  // Battle rez: one per crewmate per run (Soul Spent lasts the run).
  for (auto& [id, player] : players) player.soulSpent = false;
  if (hooks.runStarted) hooks.runStarted();
  Logger::info("Instance: run started, " + std::to_string(run.forcesRequired) +
               " forces needed");
}

void MatchDirector::restartInstanceRun() {
  enemies->despawnAll(true);
  enemies->spawnAllEnemies();
  abilities->effects().clearAllEnemies();
  abilities->clearTransient();
  if (hooks.clearPickups) hooks.clearPickups();
  bringPlayersHome(true);
  for (auto& [id, player] : players) {
    if (!isParticipant(player)) continue;
    abilities->effects().clearEntity(id, false);
    abilities->resetPlayerForRound(player);
  }
  startInstanceRun();
  Logger::info("Instance: a fresh run");
}

// --instance: the run. Packs wait where the map put them; the crew pulls
// them. Doors open when their gate group is dead; with every door open,
// the last boss's death ends the run.
void MatchDirector::updateInstance(float dtMs) {
  namespace I = Tuning::Inst;
  const float dt = dtMs / 1000.0f;
  updateDeathsAndRevives(dtMs);
  if (run.finished && exitRun.active()) {
    updateExit(dtMs);  // a won run leaves by its exit; no restart
    return;
  }
  if (run.finished) {
    // The result stays up, then the run starts over.
    run.restartMs -= dtMs;
    if (run.restartMs <= 0.0f) restartInstanceRun();
    return;
  }
  run.clock += dt;
  noteRoster();

  // Deaths (permadeath, a human, 2026-12-09): each adds to the clock, and
  // the dead stay dead for the run unless a Winger's battle rez raises
  // them (once each). Everyone dead: the run is over.
  for (auto& [id, player] : players) {
    if (!isParticipant(player)) continue;
    if (!player.isDead()) {
      counted.erase(id);
      continue;
    }
    if (counted.insert(id).second) {
      run.deaths++;
      // (noteRoster ran this tick: everyone in the run is on the roster.)
      const auto entry = roster.find(id);
      if (entry != roster.end()) entry->second.deaths++;
      run.clock += I::DEATH_PENALTY_S;
    }
  }
  if (participantCount() > 0 && livingParticipants() == 0) {
    run.wipes++;
    run.failed = true;
    run.finished = true;
    run.restartMs = I::RUN_RESTART_MS;
    abilities->fxAnnounce(Announcement::Defeat);
    Logger::info("Instance: the crew is dead, the run is over (" +
                 std::to_string(run.deaths) + " deaths)");
    return;
  }

  // Doors: open once nothing of their gate group stands.
  uint8_t standing = 0;
  for (const auto& [id, e] : enemies->getEnemies()) {
    if (e.state != EnemyState::Dead && e.gate >= 0 && e.gate < 8) {
      standing |= static_cast<uint8_t>(1u << e.gate);
    }
  }
  const uint8_t open = static_cast<uint8_t>(run.gates & ~standing);
  if (open != run.doorsOpen) {
    run.doorsOpen = open;
    abilities->fxAnnounce(Announcement::ObjectiveComplete);
    Logger::info("Instance: a door opens (doors " + std::to_string(open) + ")");
  }

  // The finish: every door open and the last boss down (walking into its
  // room is not enough; INSTANCE_0.md, a run is won when the boss falls).
  bool bossStanding = false;
  for (const auto& [id, e] : enemies->getEnemies()) {
    if (e.isBoss() && e.state != EnemyState::Dead) bossStanding = true;
  }
  if (run.doorsOpen == run.gates && !bossStanding) {
    for (const auto& [id, player] : players) {
      if (!isParticipant(player) || player.isDead()) continue;
      run.finished = true;
      run.restartMs = I::RUN_RESTART_MS;
      takeRecap();
      abilities->fxAnnounce(Announcement::Victory);
      if (exitRun.open()) {
        Logger::info("Instance: the exit is open");
      }
      char line[160];
      std::snprintf(line, sizeof(line),
                    "Instance: finished in %.0f s, forces %d/%d (%.0f%%), "
                    "%d deaths, %d wipes",
                    run.clock, run.forces, run.forcesRequired,
                    100.0f * run.forces / std::max(1, run.forcesRequired),
                    run.deaths, run.wipes);
      Logger::info(line);
      break;
    }
  }
}

// A won run: the exit stands open in the last room. The people it counts are
// the connected humans with a hero in the run (RunExit.h); CPU heroes do not
// wait and the dead do not block. Runs only while the director does: the
// b-roll's camera moment holds the server (ServerGameState).
void MatchDirector::updateExit(float dtMs) {
  const float dt = dtMs / 1000.0f;
  std::vector<RunExit::Human> humans;
  for (const auto& [id, player] : players) {
    if (isCpuPlayer(id) || !isParticipant(player)) continue;
    humans.push_back({id, !player.isDead(), player.x, player.y});
  }
  if (exitRun.update(dt, humans)) {
    Logger::info("Instance: the crew leaves, the b-roll starts");
  }
  if (exitRun.stage() == RunExit::Stage::Title &&
      exitRun.titleDone(dt, humanParticipantCount())) {
    Logger::info("Instance: the ending is over, back to the lobby");
    endRunToLobby();
  }
}

// The run is over for good: whoever is still on the title screen is out of
// it (they go home on their next press), and the lobby is ready for the next
// run.
void MatchDirector::endRunToLobby() {
  for (auto& [id, player] : players) {
    if (!isCpuPlayer(id) && isParticipant(player)) leaveToMenu(player);
  }
  resetMatch();
}

// Every hero that is in the run, or was, is on the roster: a hero stays
// listed after they leave (their numbers are part of the run), and a CPU
// that fills in is a hero of its own. Which of them get a row is decided at
// the win (takeRecap); the roster only has a sanity bound.
void MatchDirector::noteRoster() {
  constexpr size_t ROSTER_MAX = 255;  // "more" is one byte
  for (const auto& [id, player] : players) {
    if (!isParticipant(player)) continue;
    if (roster.count(id) == 0 && roster.size() >= ROSTER_MAX) continue;
    RosterEntry& entry = roster[id];
    entry.characterId = static_cast<uint8_t>(player.characterId);
    entry.cpu = isCpuPlayer(id);
  }
}

// The recap of a won run, as of this tick: the server's own count, before
// anyone leaves, so every screen shows the same thing.
//
// Rows: at most RUN_RECAP_MAX_ROWS. Anyone in the run at the win is always
// listed; the places left go to the heroes who were in it and are gone, those
// who gave most first (damage plus healing, then deaths, then the lower id).
// A hero a role moment names is kept ahead of the rest of those, so a moment
// never names someone who is not on screen. The crew row is everyone's, rows
// or not: crewDamage, crewHealing and deaths cover all heroes, and "more"
// says how many have no row.
void MatchDirector::takeRecap() {
  noteRoster();
  recap = RunRecapPacket{};
  recap.clock = run.clock;
  recap.deaths = static_cast<uint16_t>(std::min(run.deaths, 65535));
  for (const auto& [id, entry] : roster) {
    RunRecapRow row;
    row.playerId = id;
    row.characterId = entry.characterId;
    row.cpu = entry.cpu ? 1 : 0;
    row.deaths = static_cast<uint8_t>(std::min(entry.deaths, 255));
    recap.rows.push_back(row);
  }
  if (hooks.recapFill) hooks.recapFill(recap);
  auto inRun = [this](const RunRecapRow& row) {
    auto it = players.find(row.playerId);
    return it != players.end() && isParticipant(it->second);
  };
  // A hero who is gone and did nothing took no part (a CPU stand-in a player
  // replaced at the start, someone who left at once): not counted at all.
  recap.rows.erase(
      std::remove_if(recap.rows.begin(), recap.rows.end(),
                     [&](const RunRecapRow& row) {
                       return !inRun(row) && row.damage == 0 &&
                              row.healing == 0 && row.deaths == 0;
                     }),
      recap.rows.end());
  uint64_t crewDamage = 0, crewHealing = 0;
  for (const RunRecapRow& row : recap.rows) {
    crewDamage += row.damage;
    crewHealing += row.healing;
  }
  recap.crewDamage = static_cast<uint32_t>(std::min<uint64_t>(crewDamage, UINT32_MAX));
  recap.crewHealing = static_cast<uint32_t>(std::min<uint64_t>(crewHealing, UINT32_MAX));

  // Who gets a row: those in the run first (people before CPUs, then by id),
  // then moment heroes, then the rest by what they gave.
  auto named = [&](const RunRecapRow& row) {
    for (const RunRecapMoment& m : recap.moments) {
      if (m.heroId == row.playerId) return true;
    }
    return false;
  };
  auto tier = [&](const RunRecapRow& row) { return inRun(row) ? 0 : named(row) ? 1 : 2; };
  std::sort(recap.rows.begin(), recap.rows.end(),
            [&](const RunRecapRow& a, const RunRecapRow& b) {
              if (tier(a) != tier(b)) return tier(a) < tier(b);
              if (tier(a) == 0) {
                if (a.cpu != b.cpu) return a.cpu < b.cpu;
                return a.playerId < b.playerId;
              }
              const uint64_t ga = static_cast<uint64_t>(a.damage) + a.healing;
              const uint64_t gb = static_cast<uint64_t>(b.damage) + b.healing;
              if (ga != gb) return ga > gb;
              if (a.deaths != b.deaths) return a.deaths > b.deaths;
              return a.playerId < b.playerId;
            });
  const size_t took = recap.rows.size();
  if (recap.rows.size() > static_cast<size_t>(RUN_RECAP_MAX_ROWS)) {
    recap.rows.resize(static_cast<size_t>(RUN_RECAP_MAX_ROWS));
  }
  recap.more = static_cast<uint8_t>(std::min<size_t>(took - recap.rows.size(), 255));
  // On screen: people before CPUs, each in the order they joined.
  std::sort(recap.rows.begin(), recap.rows.end(),
            [](const RunRecapRow& a, const RunRecapRow& b) {
              if (a.cpu != b.cpu) return a.cpu < b.cpu;
              return a.playerId < b.playerId;
            });
  hasRecap = true;
  recapTaken++;
  Logger::info("Instance: recap taken, " + std::to_string(recap.rows.size()) +
               " heroes listed, " + std::to_string(recap.more) + " more");
}

void MatchDirector::debugFinishRun() {
  if (!instanceMode || run.finished) return;
  run.finished = true;
  run.failed = false;
  takeRecap();
  run.restartMs = Tuning::Inst::RUN_RESTART_MS;
  // A won run has no one left standing to fight (and the debug flag skips
  // the fight, so nothing is left to hurt a crew that is not fighting).
  enemies->despawnAll(false);
  abilities->effects().clearAllEnemies();
  if (exitRun.open()) {
    // The crew a short walk from the exit, in a row.
    int i = 0;
    for (auto& [id, player] : players) {
      if (!isParticipant(player)) continue;
      player.x = exitRun.x() - 700.0f;
      player.y = exitRun.y() + (i++ - 1) * 120.0f;
      player.vx = player.vy = 0.0f;
      player.forcedVx = player.forcedVy = 0.0f;
      player.forcedMs = 100.0f;
      // The debug jump skips the fight, so the packs of the rooms behind
      // are still about: keep the crew up for the walk to the exit.
      player.godMode = true;
    }
    Logger::info("Instance: --exit-now, the run is won and the exit is open");
  }
}

// --training: the dummies stand east of the ship; you get back up 3 s after
// going down, at full health with your cooldowns ready.
void MatchDirector::updateTraining(float dtMs) {
  if (tutorialMode) return;  // the lessons run the room
  if (!trainingSpawned) {
    trainingSpawned = true;
    enemies->despawnAll(false);
    enemies->spawnTrainingDummies(shipX + 420.0f, shipY);
    Logger::info("Training: dummies are up east of the ship");
  }
  // GAMBIT_AT_DUMMY=1: start in reach of the lone dummy, for recording a
  // hero's moves on it (feel testers). Once, when the hero is in.
  if (!placedAtDummy && std::getenv("GAMBIT_AT_DUMMY")) {
    for (auto& [id, player] : players) {
      if (!isParticipant(player)) continue;
      player.x = shipX + 420.0f - 70.0f;
      player.y = shipY;
      // GAMBIT_AT_DUMMY=pack: west of the pack instead, so a punch's area
      // (the Liver Shot's cone) has dummies behind its target.
      if (std::string(std::getenv("GAMBIT_AT_DUMMY")) == "pack") {
        player.x = shipX + 490.0f;
        player.y = shipY + 245.0f;
      }
      placedAtDummy = true;
      Logger::info("GAMBIT_AT_DUMMY: the hero starts at the lone dummy");
    }
  }
  for (auto& [id, player] : players) {
    if (!isParticipant(player)) continue;
    if (!player.isDead()) {
      trainingDownMs.erase(id);
      continue;
    }
    float& down = trainingDownMs[id];
    down += dtMs;
    if (down < 3000.0f) continue;
    trainingDownMs.erase(id);
    abilities->effects().clearEntity(id, false);
    player.health = player.maxHealth;
    player.deathTime = 0.0f;
    player.reviveProgress = 0.0f;
    std::fill(std::begin(player.cooldownMs), std::end(player.cooldownMs),
              0.0f);
    wasDead[id] = false;
  }
}

// --pack-trial: pull after pull. The next pack drops 4 s after the last one
// dies or the crew wipes, 650 px from the ship, the crew healed at home.
void MatchDirector::updatePackTrialLoop(float dtMs) {
  if (!packTrialMode) return;
  bool packAlive = false;
  for (const auto& [id, e] : enemies->getEnemies()) {
    if (e.state == EnemyState::Dead) continue;
    if (e.packRole != Arena::PackRole::None ||
        e.type == EnemyKind::VenoxaridChanneler) {
      packAlive = true;
      break;
    }
  }
  const bool wiped = participantCount() > 0 && livingParticipants() == 0;
  if (packTrial && packAlive && !wiped) return;
  if (packTrialRestartMs < 0.0f) {
    packTrialRestartMs = packTrialPulls == 0 ? 1500.0f : 4000.0f;
    if (packTrialPulls > 0) {
      Logger::info(std::string("Pack trial: pull ") +
                   std::to_string(packTrialPulls) +
                   (wiped ? " WIPED" : " cleared"));
    }
  }
  packTrialRestartMs -= dtMs;
  if (packTrialRestartMs > 0.0f) return;
  packTrialRestartMs = -1.0f;
  for (int attempt = 0; attempt < 12; attempt++) {
    float angle = randomRange(0.0f, 2.0f * PI);
    float x = shipX + std::cos(angle) * 650.0f;
    float y = shipY + std::sin(angle) * 650.0f;
    if (!insideWorld(x, y) && attempt < 11) continue;
    abilities->clampToWorld(x, y);
    startPackTrial(x, y, true);
    break;
  }
  packTrialPulls++;
}

void MatchDirector::updateRound(float dtMs) {
  float dt = dtMs / 1000.0f;
  if (trainingMode) {
    updateTraining(dtMs);
    return;
  }
  if (instanceMode) {
    updateInstance(dtMs);
    return;
  }
  updatePackTrialLoop(dtMs);
  if (packTrial) {
    // The trial: no clock, no raids, no strays; the crew and the pack.
    updateDeathsAndRevives(dtMs);
    return;
  }
  phaseTimeLeft -= dt;
  phaseElapsed += dt;

  // No Blue Zone in a round: the crew may go anywhere. Night is the clock.
  if (!announcedNightfall && phaseTimeLeft <= 25.0f) {
    announcedNightfall = true;
    abilities->fxAnnounce(Announcement::ReturnToShip);  // "night is falling"
  }

  updateSpawning(dtMs, false);
  updateProwlers(dtMs);
  updateZoneDamage(dtMs);  // the ship's healing ring only
  updateScrapDelivery();
  updateDeathsAndRevives(dtMs);

  if (shipHp <= 0.0f) {
    finishMatch(false);
    return;
  }
  if (participantCount() > 0 && livingParticipants() == 0) {
    finishMatch(false);
    return;
  }
  if (phaseTimeLeft <= 0.0f) endRound();
}

void MatchDirector::updateIntermission(float dtMs) {
  phaseTimeLeft -= dtMs / 1000.0f;
  if (phaseTimeLeft <= 0.0f || allParticipantsReady()) {
    if (currentRound >= Tuning::ROUND_COUNT) {
      startBossFight();
    } else {
      startRound(currentRound + 1);
    }
  }
}

void MatchDirector::updateBossFight(float dtMs) {
  phaseElapsed += dtMs / 1000.0f;

  if (!bossSpawned && phaseElapsed >= 3.5f) spawnBoss();

  if (bossSpawned) {
    Enemy* boss = enemies->find(bossId);
    if (!boss || boss->state == EnemyState::Dead) {
      finishMatch(true);
      return;
    }
  }

  updateSpawning(dtMs, true);
  updateZoneDamage(dtMs);
  updateDeathsAndRevives(dtMs);

  if (participantCount() > 0 && livingParticipants() == 0) {
    finishMatch(false);
  }
}

void MatchDirector::updateEnd(float dtMs) {
  phaseTimeLeft = std::max(0.0f, phaseTimeLeft - dtMs / 1000.0f);
  // Everyone readies up (after the banner has had a moment) to play again.
  if (phaseTimeLeft <= 0.0f && allParticipantsReady()) resetMatch();
}

// ---------------------------------------------------------------------------
// Spawning
// ---------------------------------------------------------------------------

void MatchDirector::updateSpawning(float dtMs, bool bossPhase) {
  int participants = std::max(1, participantCount());
  // Solo has nobody to revive you, so it gets a lighter load.
  float playerScale = participants == 1 ? 0.65f : 0.55f + 0.45f * participants;

  // Live rounds use the camps at points of interest. ArenaSim can enable
  // roaming packs to measure how encounter cadence changes pressure.
  if (bossPhase || roamingPacks) spawnTimer -= dtMs;
  if ((bossPhase || roamingPacks) && spawnTimer <= 0.0f) {
    spawnTimer = Tuning::SPAWN_INTERVAL_MS -
                 400.0f * (std::min(currentRound, Tuning::ROUND_COUNT) - 1);

    int target;
    if (bossPhase) {
      target = static_cast<int>(4 * playerScale) + (bossSpawned ? 1 : 0);
    } else {
      float total = Tuning::ROUND_SECONDS[currentRound - 1];
      float ramp = 1.0f + Tuning::ENEMIES_RAMP * (phaseElapsed / total);
      target = static_cast<int>(
          (Tuning::ENEMIES_BASE + Tuning::ENEMIES_PER_ROUND * currentRound) *
          playerScale * ramp);
    }

    if (enemies->livingCount() < target) {
      // Pick a point inside the zone, away from players but not so far that
      // the pack never finds anyone.
      for (int attempt = 0; attempt < 12; attempt++) {
        float angle = randomRange(0.0f, 2.0f * PI);
        float inner = 320.0f;
        float outer = std::max(inner + 60.0f, zone - 60.0f);
        float radius = std::sqrt(randomRange(inner * inner, outer * outer));
        float x = shipX + std::cos(angle) * radius;
        float y = shipY + std::sin(angle) * radius;
        if (!insideWorld(x, y)) continue;

        float nearest = 1e9f;
        for (const auto& [id, player] : players) {
          if (!isParticipant(player) || player.isDead()) continue;
          nearest = std::min(nearest, dist(x, y, player.x, player.y));
        }
        if (nearest < MIN_SPAWN_DISTANCE) continue;
        if (nearest > MAX_SPAWN_DISTANCE && attempt < 9) continue;

        int size = currentRound <= 1
                       ? std::uniform_int_distribution<int>(2, 4)(rng)
                       : std::uniform_int_distribution<int>(3, 5)(rng);
        spawnPack(x, y, size, false);
        addQuestions(x, y, false);
        break;
      }
    }
  }

  if (!bossPhase) {
    raidTimer -= dtMs;
    if (raidTimer <= 0.0f) {
      raidTimer = Tuning::RAID_INTERVAL_MS;
      spawnRaid();
    }
  }
}

// A prowler pack sometimes brings the Behemoth, the Defender's question,
// so it is not raid-only (2026-11-30). Same live cap and no-repeat rule as
// every other question.
void MatchDirector::prowlerBehemoth(float x, float y, int roundIndex) {
  if (!questionsEnabled) return;
  const Arena::QuestionDef* q =
      Arena::questionFor(EnemyKind::VenoxaridBehemoth);
  assert(q);
  if (currentRound < q->firstRound || currentRound > Tuning::ROUND_COUNT) {
    return;
  }
  if (lastQuestion == EnemyKind::VenoxaridBehemoth) return;
  if (liveQuestions() >= Tuning::QUESTION_MAX_LIVE) return;
  if (random01() >= Tuning::PROWLER_BEHEMOTH_CHANCE[roundIndex]) return;
  abilities->clampToWorld(x, y);
  EnemySystem::SpawnOptions options;
  options.prowler = true;
  enemies->spawn(EnemyKind::VenoxaridBehemoth, x, y, options);
  abilities->fxAnnounce(Announcement::QuestionBehemoth);
  lastQuestion = EnemyKind::VenoxaridBehemoth;
  prowlerBehemoths++;
  Logger::info("Match: a Behemoth prowls in from the field");
}

// Prowlers (H4): when the crew has walked for a while with no enemy near
// any of them, a small pack lands within aggro reach of one crewmate.
// Only crewmates out in the field count: resting in the ship's ring is a
// choice, not dead time, and must not turn the ship into a prowler farm.
void MatchDirector::updateProwlers(float dtMs) {
  if (!prowlers || roamingPacks) return;
  bool anyOut = false;
  for (const auto& [pid, player] : players) {
    if (!isParticipant(player) || player.isDead()) continue;
    if (!atShip(player)) anyOut = true;
    for (const auto& [eid, enemy] : enemies->getEnemies()) {
      if (enemy.state == EnemyState::Dead || Arena::isCivilian(enemy.type)) {
        continue;
      }
      if (dist(enemy.x, enemy.y, player.x, player.y) <=
          Tuning::PROWLER_QUIET_RANGE) {
        quietSec = 0.0f;
        return;
      }
    }
  }
  if (!anyOut) return;  // everyone home: the clock holds
  quietSec += dtMs / 1000.0f;
  if (quietSec < Tuning::PROWLER_QUIET_SECONDS) return;
  // Try again next tick if nowhere fit (walls, the world's edge).
  if (spawnProwlers()) quietSec = 0.0f;
}

bool MatchDirector::spawnProwlers() {
  std::vector<const Player*> living;
  std::vector<const Player*> out;
  for (const auto& [pid, player] : players) {
    if (!isParticipant(player) || player.isDead()) continue;
    living.push_back(&player);
    if (!atShip(player)) out.push_back(&player);
  }
  assert(!out.empty());
  const Player& target =
      *out[std::uniform_int_distribution<size_t>(0, out.size() - 1)(rng)];
  for (int attempt = 0; attempt < 12; attempt++) {
    float angle = randomRange(0.0f, 2.0f * PI);
    float radius =
        randomRange(Tuning::PROWLER_SPAWN_MIN, Tuning::PROWLER_SPAWN_MAX);
    float x = target.x + std::cos(angle) * radius;
    float y = target.y + std::sin(angle) * radius;
    if (!insideWorld(x, y)) continue;
    if (Ground::dist(x, y, shipX, shipY) < safeRadius() + 100.0f) continue;
    bool crowded = false;
    for (const Player* p : living) {
      crowded = crowded || dist(x, y, p->x, p->y) < MIN_SPAWN_DISTANCE;
    }
    if (crowded) continue;
    int r = std::min(std::max(currentRound, 1), Tuning::ROUND_COUNT) - 1;
    int size = std::uniform_int_distribution<int>(
        Tuning::PROWLER_SIZE_MIN[r], Tuning::PROWLER_SIZE_MAX[r])(rng);
    spawningProwlers = true;
    spawnPack(x, y, size, false);
    spawningProwlers = false;
    prowlerPacks++;
    prowlerBehemoth(x, y, r);
    return true;
  }
  return false;
}

void MatchDirector::spawnPack(float x, float y, int size, bool targetShip,
                              Genus genusOverride, bool swarmersOnly) {
  // A cheat's override can still call up an unfielded genus's old aliens.
  Genus genus =
      genusOverride != Genus::None
          ? genusOverride
          : Arena::fieldedGenus(genusAt(x, y));
  int round = std::min(currentRound, Tuning::ROUND_COUNT);

  // Later rounds mix in more casters and brutes.
  static const float CASTER_CHANCE[3] = {0.20f, 0.30f, 0.32f};
  static const float BRUTE_CHANCE[3] = {0.03f, 0.10f, 0.17f};
  float healthScale = 1.0f + 0.2f * (round - 1);
  float damageScale = 1.0f + 0.15f * (round - 1);

  VfxTheme theme = VfxTheme::Poison;
  if (genus == Genus::Cerebrian) theme = VfxTheme::Psychic;
  if (genus == Genus::Frigidariant) theme = VfxTheme::Ice;
  if (genus == Genus::Magnarok) theme = VfxTheme::Fire;

  // A simplified genus fields hero-sized thugs: about two thirds as many
  // bodies, each worth more, and at most one elite enforcer leading them.
  bool thugs = Arena::hasThugRoster(genus);
  if (thugs) size = std::max(2, (size * 2 + 2) / 3);
  bool eliteSpawned = false;

  for (int i = 0; i < size; i++) {
    float roll = random01();
    EnemyTier tier = EnemyTier::Swarmer;
    if (roll < BRUTE_CHANCE[round - 1]) {
      tier = EnemyTier::Brute;
    } else if (roll < BRUTE_CHANCE[round - 1] + CASTER_CHANCE[round - 1]) {
      tier = EnemyTier::Caster;
    }
    if (targetShip && tier == EnemyTier::Brute) tier = EnemyTier::Swarmer;
    if (swarmersOnly) tier = EnemyTier::Swarmer;

    EnemySystem::SpawnOptions options;
    options.targetShip = targetShip;
    options.prowler = spawningProwlers;
    options.healthScale = healthScale;
    options.damageScale = damageScale;
    if (thugs) {
      // The enforcer takes the brute's place: never in a ship raid, never
      // in a cheat crowd, and rarer early.
      options.elite = !targetShip && !swarmersOnly && !eliteSpawned &&
                      random01() < 0.05f * currentRound;
      eliteSpawned = eliteSpawned || options.elite;
    } else {
      options.elite =
          tier != EnemyTier::Swarmer && random01() < 0.04f * currentRound;
    }

    float ox = randomRange(-70.0f, 70.0f);
    float oy = randomRange(-70.0f, 70.0f);
    enemies->spawn(Arena::enemyKindFor(genus, tier), x + ox, y + oy, options);

    GameEventPacket puff;
    puff.kind = GameEventKind::SpawnPuff;
    puff.x = x + ox;
    puff.y = y + oy;
    puff.param2 = static_cast<uint8_t>(theme);
    abilities->emit(puff);
  }
}

void MatchDirector::spawnRaid() {
  // A pack marches on the ship from the edge of the zone.
  for (int attempt = 0; attempt < 12; attempt++) {
    float angle = randomRange(0.0f, 2.0f * PI);
    float radius = std::max(450.0f, zone - 40.0f);
    float x = shipX + std::cos(angle) * radius;
    float y = shipY + std::sin(angle) * radius;
    if (!insideWorld(x, y)) continue;
    int participants = std::max(1, participantCount());
    int size = 2 + currentRound + participants;
    spawnPack(x, y, size, true);
    addQuestions(x, y, true);
    return;
  }
}

int MatchDirector::liveQuestions() const {
  int live = 0;
  for (const auto& [id, enemy] : enemies->getEnemies()) {
    if (enemy.state != EnemyState::Dead && Arena::questionFor(enemy.type)) {
      live++;
    }
  }
  return live;
}

void MatchDirector::addQuestions(float x, float y, bool raid) {
  if (!questionsEnabled) return;
  // Scale with the round: raids always bring one, later raids often two;
  // stray packs sometimes bring one.
  int round = std::clamp(currentRound, 1, Tuning::ROUND_COUNT);
  int count = Arena::questionCount(round, raid, random01(), liveQuestions());
  // Behind the pack is away from the ship.
  float ax = x - shipX, ay = y - shipY;
  float len = std::max(1.0f, std::sqrt(ax * ax + ay * ay));
  ax /= len;
  ay /= len;
  EnemyKind picked = EnemyKind::Count;
  // A Burner is only a question where there is water to lead it to (#126):
  // most of the planet's crash sites are thousands of pixels from the sea.
  float shoreX = 0.0f, shoreY = 0.0f;
  const bool water = terrain && count > 0 &&
                     terrain->nearestShore(x, y, Tuning::BURNER_WATER_RANGE,
                                           shoreX, shoreY);
  const EnemyKind excluded =
      water ? EnemyKind::Count : EnemyKind::MagnarokBurner;
  for (int i = 0; i < count; i++) {
    EnemyKind kind = Arena::pickQuestion(currentRound, raid, lastQuestion,
                                         picked, rng, excluded);
    if (kind == EnemyKind::Count) break;
    float qx = x, qy = y;
    Announcement says = Announcement::QuestionJuggernaut;
    if (kind == EnemyKind::VenoxaridChanneler) {
      qx += ax * Tuning::QUESTION_CHANNELER_BEHIND;
      qy += ay * Tuning::QUESTION_CHANNELER_BEHIND;
      says = Announcement::QuestionChanneler;
    } else if (kind == EnemyKind::VenoxaridBehemoth) {
      says = Announcement::QuestionBehemoth;
    } else if (kind == EnemyKind::VenoxaridDiver) {
      says = Announcement::QuestionDiver;
    } else if (kind == EnemyKind::VenoxaridWarden) {
      says = Announcement::QuestionWarden;
    } else if (kind == EnemyKind::VenoxaridBruiser) {
      says = Announcement::QuestionBruiser;
    } else if (kind == EnemyKind::VenoxaridHexTotem) {
      says = Announcement::QuestionHexTotem;
    } else if (kind == EnemyKind::MagnarokBurner) {
      says = Announcement::QuestionBurner;
    }
    abilities->clampToWorld(qx, qy);
    EnemySystem::SpawnOptions options;
    options.targetShip = raid;
    options.prisoners = Tuning::WARDEN_PRISONERS[round - 1];
    enemies->spawn(kind, qx, qy, options);
    abilities->fxAnnounce(says);
    picked = kind;
    lastQuestion = kind;
    Logger::info(std::string("Match: a question joins the ") +
                 (raid ? "raid: " : "pack: ") + Arena::enemyDef(kind).name);
  }
}

void MatchDirector::spawnBoss() {
  bossSpawned = true;
  float angle = randomRange(0.0f, 2.0f * PI);
  float x = shipX + std::cos(angle) * 520.0f;
  float y = shipY + std::sin(angle) * 380.0f;
  if (!insideWorld(x, y)) {
    x = shipX;
    y = shipY - 380.0f;
  }
  EnemySystem::SpawnOptions options;
  options.healthScale = 1.0f + 0.7f * (std::max(1, participantCount()) - 1);
  bossId = enemies->spawn(EnemyKind::Boss, x, y, options);
  abilities->fxRing(x, y, 260.0f, VfxTheme::Shadow);
  abilities->fxBurst(x, y, 200.0f, VfxTheme::Blood);
  Logger::info("Match: boss spawned");
}

// ---------------------------------------------------------------------------
// Zone, turrets, scrap, deaths
// ---------------------------------------------------------------------------

void MatchDirector::updateZoneDamage(float dtMs) {
  zoneTickTimer -= dtMs;
  if (zoneTickTimer > 0.0f) return;
  zoneTickTimer = 500.0f;

  for (auto& [id, player] : players) {
    if (!isParticipant(player) || player.isDead()) continue;
    const float shipDistance =
        Ground::dist(player.x, player.y, shipX, shipY);
    if (shipDistance <= safeRadius() && currentPhase == MatchPhase::Round &&
        player.health < player.maxHealth) {
      abilities->healPlayer(
          0, player,
          player.maxHealth * Tuning::SHIP_TIER_HEAL_PER_SECOND[tier] * 0.5f);
    }
    // Only the finale has a shield to stay inside.
    if (currentPhase != MatchPhase::BossFight) continue;
    if (shipDistance <= zone) continue;
    // Outside the boss arena's shield the planet itself is killing you.
    HealthLedger::Scope zone(HealthLedger::Cause::ZoneDamage);
    abilities->damagePlayer(
        player, player.maxHealth * Tuning::ZONE_DAMAGE_PER_SECOND * 0.5f, 0,
        DamageFlag::Dot);
  }
}

bool MatchDirector::onTurretRepaired(Player& player) {
  for (int i = 0; i < Tuning::ROOF_TURRET_COUNT; i++) {
    RoofTurret& turret = roofTurrets[i];
    if (turret.online) continue;
    turret = RoofTurret();
    turret.online = true;
    float mx = shipX + Tuning::ROOF_TURRET_MOUNT_X[tier][i];
    float my = shipY + Tuning::ROOF_TURRET_MOUNT_Y[tier][i];
    // The repaired gun is hauled up and bolted on: a lob from the repairer
    // to the roof, then the weld flares.
    abilities->fxLob(player.x, player.y, mx, my, 22.0f, 380.0f, VfxTheme::Steel,
                     0);
    abilities->fxBurst(mx, my, 70.0f, VfxTheme::Steel);
    abilities->fxRing(mx, my, Tuning::ROOF_TURRET_RANGE[tier], VfxTheme::Steel);
    abilities->fxAnnounce(Announcement::RoofTurretOnline);
    Logger::info("Match: roof turret " + std::to_string(i) +
                 " online, repaired by player " + std::to_string(player.id));
    return true;
  }
  return false;
}

bool MatchDirector::onShipUpgrade(Player& player) {
  if (currentPhase != MatchPhase::Intermission) return false;
  // Built by hand: only someone who camped at the ship can do it.
  if (!atShip(player)) return false;
  if (tier + 1 >= Tuning::SHIP_TIER_COUNT) return false;
  int cost = Tuning::SHIP_TIER_COST[tier + 1];
  if (scrapBanked < cost) return false;
  scrapBanked -= cost;
  tier++;
  assert(tier < Tuning::SHIP_TIER_COUNT && scrapBanked >= 0);
  // Built out and patched up: a full hull at the new tier's maximum.
  shipHp = shipMaxHealth();
  if (hooks.setShipTier) hooks.setShipTier(tier);
  // The hull changed shape: anyone now standing inside it steps out to the
  // open ground in front.
  if (const CollisionSystem* solid = abilities->collisionSystem()) {
    float slot = -150.0f;
    for (auto& [id, other] : players) {
      if (!isParticipant(other) ||
          solid->isPositionValid(other.x, other.y, Tuning::PLAYER_RADIUS)) {
        continue;
      }
      other.x = shipX + slot;
      other.y = shipY + 150.0f;
      other.forcedVx = other.forcedVy = 0.0f;
      other.forcedMs = 100.0f;  // clients do not predict across the jump
      slot += 100.0f;
    }
  }
  abilities->fxBurst(shipX, shipY - 120.0f, 320.0f, VfxTheme::Heal);
  abilities->fxRing(shipX, shipY, safeRadius(), VfxTheme::Heal);
  abilities->fxAnnounce(Announcement::ShipUpgraded);
  Logger::info("Match: ship upgraded to tier " + std::to_string(tier) +
               " by player " + std::to_string(player.id) + " (" +
               std::to_string(scrapBanked) + " scrap left)");
  return true;
}

void MatchDirector::updateRoofTurrets(float dtMs) {
  constexpr float TAU = 2.0f * PI;
  for (int i = 0; i < Tuning::ROOF_TURRET_COUNT; i++) {
    RoofTurret& turret = roofTurrets[i];
    if (!turret.online) continue;
    turret.cooldownMs = std::max(0.0f, turret.cooldownMs - dtMs);
    turret.recoilMs = std::max(0.0f, turret.recoilMs - dtMs);
    float mx = shipX + Tuning::ROOF_TURRET_MOUNT_X[tier][i];
    float my = shipY + Tuning::ROOF_TURRET_MOUNT_Y[tier][i];

    // Keep a target while it lives and stays in range; else the nearest.
    Enemy* target =
        turret.targetId ? abilities->findEnemy(turret.targetId) : nullptr;
    if (target && (target->state == EnemyState::Dead ||
                   Ground::gap(mx, my, target->x, target->y, target->radius) >
                       Tuning::ROOF_TURRET_RANGE[tier])) {
      target = nullptr;
    }
    if (!target)
      target = abilities->nearestEnemy(mx, my, Tuning::ROOF_TURRET_RANGE[tier]);
    turret.targetId = target ? target->id : 0;
    if (!target) continue;

    // Swivel on the base toward it, at a readable speed.
    float want = std::atan2(target->x - mx, target->y - my);  // cw from down
    float delta = std::remainder(want - turret.aim, TAU);
    float step =
        Tuning::ROOF_TURRET_TURN_DEG_PER_S * PI / 180.0f * dtMs / 1000.0f;
    turret.aim += std::clamp(delta, -step, step);
    turret.aim = std::remainder(turret.aim, TAU);
    if (std::fabs(std::remainder(want - turret.aim, TAU)) >
            Tuning::ROOF_TURRET_AIM_TOLERANCE_DEG * PI / 180.0f ||
        turret.cooldownMs > 0.0f) {
      continue;
    }

    turret.cooldownMs = Tuning::ROOF_TURRET_INTERVAL_MS;
    turret.recoilMs = 220.0f;
    float muzzleX = mx + std::sin(turret.aim) * Tuning::ROOF_TURRET_BARREL_PX;
    float muzzleY =
        my + std::cos(turret.aim) * Tuning::ROOF_TURRET_BARREL_PX * 0.5f -
        Tuning::ROOF_TURRET_MUZZLE_LIFT_PX;
    abilities->fxBeam(muzzleX, muzzleY, target->x, target->y - 20.0f, 9.0f,
                      160.0f, VfxTheme::Steel);
    abilities->fxBurst(muzzleX, muzzleY, 26.0f, VfxTheme::Fire);
    abilities->fxBurst(target->x, target->y, 46.0f, VfxTheme::Fire);
    // No attacker: the kill (score, loot, on-kill infusions) goes to the
    // player who last hit this enemy, or to no one.
    abilities->damageEnemy(0, *target, Tuning::ROOF_TURRET_DAMAGE[tier],
                           DamageFlag::Proc);
  }
}

void MatchDirector::addScrap(Player& player, int amount) {
  assert(amount > 0);
  bool wasHeavy = player.scrapCarried >= Tuning::SCRAP_HEAVY_LOAD;
  player.scrapCarried =
      std::min(player.scrapCarried + amount, Tuning::SCRAP_CARRY_MAX);
  updateScrapLoad(player, wasHeavy);
}

void MatchDirector::spendScrap(Player& player, int amount) {
  assert(amount > 0 && amount <= player.scrapCarried);
  bool wasHeavy = player.scrapCarried >= Tuning::SCRAP_HEAVY_LOAD;
  player.scrapCarried -= amount;
  updateScrapLoad(player, wasHeavy);
}

void MatchDirector::updateScrapLoad(Player& player, bool wasHeavy) {
  assert(player.scrapCarried >= 0 &&
         player.scrapCarried <= Tuning::SCRAP_CARRY_MAX);
  bool heavy = player.scrapCarried >= Tuning::SCRAP_HEAVY_LOAD;
  if (heavy == wasHeavy) return;
  // A full load is heavy: the haul home is the cost of a big pile.
  if (heavy) {
    abilities->applyToPlayer(player, EffectType::Slow, 1, 0, 600000.0f);
  } else {
    abilities->effects().cleanseDebuff(player.id, EffectType::Slow);
  }
}

void MatchDirector::payForTurretRepair(Player& player) {
  // Checked at the start; only walking away (which cancels the repair) or
  // going down could lose scrap in between, so the bill always fits.
  assert(canAffordTurretRepair(player));
  spendScrap(player, Tuning::TURRET_REPAIR_SCRAP);
}

void MatchDirector::dropCarriedScrap(Player& player) {
  if (player.scrapCarried <= 0) return;
  int amount = player.scrapCarried;
  spendScrap(player, amount);
  if (hooks.spawnPickup) {
    hooks.spawnPickup(Arena::PickupId::scrap(amount), player.x, player.y);
  }
}

void MatchDirector::bankScrap(Player& player) {
  int amount = player.scrapCarried;
  assert(amount > 0);
  spendScrap(player, amount);
  scrapBanked += amount;
  float repaired = std::min(shipMaxHealth() - shipHp,
                            Tuning::SHIP_REPAIR_PER_SCRAP * amount);
  shipHp += repaired;
  player.score += Tuning::SCORE_SCRAP * amount;
  // A full load gets the banner; pocket change just flares the hull.
  if (amount >= Tuning::SCRAP_HEAVY_LOAD) {
    abilities->fxAnnounce(Announcement::ScrapDelivered);
  }
  // The scrap is heaved onto the hull, which flares as it is welded on.
  abilities->fxLob(player.x, player.y, shipX, shipY - 30.0f, 22.0f, 380.0f,
                   VfxTheme::Heal, 0);
  abilities->fxBurst(shipX, shipY - 20.0f, 120.0f, VfxTheme::Heal);
  abilities->fxRing(shipX, shipY, 140.0f, VfxTheme::Heal);
  abilities->fxRing(shipX, shipY, Tuning::SHIP_DROP_RADIUS, VfxTheme::Heal);
  GameEventPacket hull;
  hull.kind = GameEventKind::Heal;
  hull.x = shipX;
  hull.y = shipY - 40.0f;
  hull.value =
      repaired > 0.0f ? repaired : Tuning::SHIP_REPAIR_PER_SCRAP * amount;
  abilities->emit(hull);
}

void MatchDirector::updateScrapDelivery() {
  for (auto& [id, player] : players) {
    if (player.scrapCarried <= 0 || player.isDead()) continue;
    if (Ground::dist(player.x, player.y, shipX, shipY) <=
        Tuning::SHIP_DROP_RADIUS) {
      bankScrap(player);
    }
  }
}

void MatchDirector::updateDeathsAndRevives(float dtMs) {
  for (auto& [id, player] : players) {
    if (!isParticipant(player)) continue;
    // Effect-lab training allies shrug off everything, damage over time too,
    // and never stay down. The lab's "wound allies" hit stays until they are
    // healed full (to see the crew frames and edge cues, issues #103, #105).
    if (player.trainingDummy && !player.drillPatient) {
      if (player.health >= player.maxHealth - 0.5f) player.labWounded = false;
      if (!player.labWounded || player.health < 1.0f) {
        player.health = player.maxHealth;
      }
      continue;
    }

    bool dead = player.isDead();
    if (dead && !wasDead[id]) {
      // Just went down.
      wasDead[id] = true;
      player.deaths++;
      player.score += Tuning::SCORE_DEATH;
      player.reviveProgress = 0.0f;
      player.deathTime = 1.0f;
      abilities->effects().clearEntity(id, false);
      dropCarriedScrap(player);
      abilities->fxAnnounce(Announcement::PlayerDown);
    }
    if (!dead) {
      wasDead[id] = false;
      continue;
    }

    // Permadeath: no one stands a body up (only a battle rez,
    // AbilitySystem::battleRez).
  }
  (void)dtMs;
}

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------

void MatchDirector::onPlayerJoined(Player& player) {
  player.x = shipX + randomRange(-120.0f, 120.0f);
  player.y = shipY + 120.0f + randomRange(-30.0f, 30.0f);
  player.ready = false;
  wasDead[player.id] = false;
}

void MatchDirector::onPlayerLeft(uint32_t playerId) {
  wasDead.erase(playerId);
  roundStartScore.erase(playerId);
  leftForMenu.erase(playerId);
  away.erase(playerId);
  if (managedCrew && currentPhase != MatchPhase::Lobby) {
    if (humanParticipantCount() == 0 && away.empty()) {
      resetMatch();
    } else {
      fillCrew();
    }
  }
}

void MatchDirector::onAbandon(Player& player) {
  leaveToMenu(player);  // no-op if already left
  leftForMenu.erase(player.id);
  away.erase(player.id);
  Logger::info("Match: player " + std::to_string(player.id) +
               " abandoned the match");
  if (currentPhase != MatchPhase::Lobby && humanParticipantCount() == 0 &&
      away.empty()) {
    // Nobody is playing this match and nobody can come back to it.
    Logger::info("Match: abandoned by everyone, back to the lobby");
    resetMatch();
  }
}

void MatchDirector::leaveToMenu(Player& player) {
  if (!isParticipant(player)) return;
  if (inCombat()) {
    leftForMenu[player.id] = MenuLeave{currentRound, player.isDead()};
  }
  if (currentPhase != MatchPhase::Lobby) away.insert(player.id);
  dropCarriedScrap(player);
  abilities->effects().clearEntity(player.id, false);
  player.characterId = 0;
  player.ready = false;
  player.reviveProgress = 0.0f;
  wasDead[player.id] = false;
  Logger::info("Match: player " + std::to_string(player.id) +
               " left for the main menu");
}

void MatchDirector::onCharacterSelected(Player& player, uint32_t characterId) {
  if (characterId == 0) {
    leaveToMenu(player);
    if (currentPhase != MatchPhase::Lobby) fillCrew();
    return;
  }
  const KitInfo* selectedKit = kitInfo(characterId);
  if (!selectedKit) {
    Logger::info("Match: character " + std::to_string(characterId) +
                 " has no kit yet, ignoring selection");
    return;
  }
  // Someone who went home from the ending picks a hero again while the rest
  // are still on the title: the old run is closed for everyone, and this is
  // a pick in the lobby (nobody is dropped into a finished dungeon).
  if (instanceMode && exitRun.stage() == RunExit::Stage::Title &&
      player.characterId == 0) {
    Logger::info("Match: a new pick during the ending, back to the lobby");
    endRunToLobby();
  }
  // Characters are locked once a player is in the fight. Going back to the
  // main menu (characterId 0 above) takes them out of it.
  bool swappable = currentPhase == MatchPhase::Lobby || player.characterId == 0;
  if (!swappable) return;

  uint32_t replacedCpu = 0;
  if (managedCrew) {
    for (const auto& [id, other] : players) {
      if (id == player.id) continue;
      const KitInfo* kit = kitInfo(other.characterId);
      if (!kit || Arena::crewRole(*kit) != Arena::crewRole(*selectedKit)) {
        continue;
      }
      if (!isCpuPlayer(id)) return;
      replacedCpu = id;
    }
  }
  if (replacedCpu) removeCpu(replacedCpu);

  bool joiningLate = player.characterId == 0 && currentPhase != MatchPhase::Lobby;
  away.erase(player.id);
  float leftX = player.x;
  float leftY = player.y;
  player.characterId = characterId;
  abilities->applyKitStats(player);
  wasDead[player.id] = false;
  if (joiningLate) {
    // Late joiners drop in at the ship.
    player.x = shipX + randomRange(-100.0f, 100.0f);
    player.y = shipY + 130.0f;
    player.forcedMs = 100.0f;
    if (roundStartScore.find(player.id) == roundStartScore.end()) {
      roundStartScore[player.id] = player.score;
    }
  }
  auto left = leftForMenu.find(player.id);
  if (left != leftForMenu.end()) {
    bool sameRound = inCombat() && left->second.round == currentRound;
    if (sameRound) {
      // Back from the menu mid-round: the new kit starts on full cooldowns.
      for (int slot = 0; slot < Arena::KIT_SLOT_COUNT; slot++) {
        player.cooldownMs[slot] = selectedKit->abilities[slot].cooldownMs;
      }
    }
    if (sameRound && left->second.down) {
      // Left while down: come back down where they fell, waiting for a
      // revive. The death was already counted.
      player.x = leftX;
      player.y = leftY;
      player.health = 0.0f;
      player.reviveProgress = 0.0f;
      player.deathTime = 1.0f;
      player.deathSeen = true;  // the new kit's on-death has no say
      player.forcedMs = 0.0f;
      wasDead[player.id] = true;
    }
    leftForMenu.erase(left);
  }
  if (joiningLate) fillCrew();
}

void MatchDirector::onReady(Player& player, bool ready, bool admin) {
  player.ready = ready;
  if (currentPhase == MatchPhase::Lobby && fullCrewHumans > 0) {
    // Any locked-in admin client may start, host or not: the host is only
    // whoever connected first, and the admin may be someone else.
    if (ready && admin && isParticipant(player) && !isCpuPlayer(player.id)) {
      startRequested = true;
      Logger::info("Match: admin " + std::to_string(player.id) +
                   " started the run with " +
                   std::to_string(humanParticipantCount()) + " human(s)");
    } else if (ready && isParticipant(player)) {
      Logger::info("Match: player " + std::to_string(player.id) +
                   " pressed Start, not an admin: waiting for " +
                   std::to_string(fullCrewHumans) + " players");
    }
    return;
  }
  // In the lobby, the host's ready is Start (ArenaView::drawLobby).
  if (currentPhase == MatchPhase::Lobby && ready && player.id == hostId() &&
      isParticipant(player)) {
    startRequested = true;
    Logger::info("Match: the host started the run");
  }
  // During the intro, ready is "skip": anyone skipping skips it for the
  // whole crew, straight to the fade-in (everyone still gets up).
  // Not the opening tutorial's: that one always plays through.
  if (currentPhase == MatchPhase::Intro && ready && !openingCrash &&
      isParticipant(player)) {
    float skipLeft = Arena::Intro::LENGTH - Arena::Intro::SKIP_TO;
    if (phaseTimeLeft > skipLeft) {
      phaseTimeLeft = skipLeft;
      phaseElapsed = Arena::Intro::SKIP_TO;
      Logger::info("Match: intro skipped");
    }
  }
}

bool MatchDirector::canWorkOnSuit(const Player& player) const {
  // The suit opens at the ship, night or day, or at night at a field
  // station (issue #45). Checked on every install and combine.
  if (currentPhase == MatchPhase::Intermission) {
    return atShip(player) || atFieldStation(player);
  }
  if (currentPhase == MatchPhase::Round ||
      currentPhase == MatchPhase::BossFight) {
    return atShip(player);
  }
  return true;
}

bool MatchDirector::atFieldStation(const Player& player) const {
  if (currentPhase != MatchPhase::Intermission) return false;
  if (!isParticipant(player) || player.isDead()) return false;
  for (const FieldStationState& s : stations) {
    if (Ground::dist(player.x, player.y, s.x, s.y) <=
        Tuning::FIELD_STATION_RADIUS) {
      return true;
    }
  }
  return false;
}

bool MatchDirector::onBuildFieldStation(Player& player) {
  if (currentPhase != MatchPhase::Intermission) return false;
  if (!isParticipant(player) || player.isDead()) return false;
  if (!std::isfinite(player.x) || !std::isfinite(player.y)) return false;
  if (atShip(player) || atFieldStation(player)) return false;  // no need
  if (builtStationTonight.count(player.id) != 0) return false;
  if (static_cast<int>(stations.size()) >= Tuning::FIELD_STATION_MAX) {
    return false;
  }
  if (player.scrapCarried < Tuning::FIELD_STATION_SCRAP) return false;
  spendScrap(player, Tuning::FIELD_STATION_SCRAP);
  FieldStationState station;
  station.x = player.x;
  station.y = player.y;
  station.builderId = player.id;
  stations.push_back(station);
  builtStationTonight.insert(player.id);
  abilities->fxBurst(player.x, player.y - 20.0f, 120.0f, VfxTheme::Heal);
  abilities->fxRing(player.x, player.y, Tuning::FIELD_STATION_RADIUS,
                    VfxTheme::Heal);
  Logger::info("Match: player " + std::to_string(player.id) +
               " set up a field station");
  return true;
}

void MatchDirector::onSlotInfusion(Player& player, Genus genus,
                                   Arena::InfusionPart part, int grade,
                                   int node) {
  if (!canWorkOnSuit(player)) return;
  Genus ascendedBefore = player.ascendedGenus;
  if (Infusions::slotInfusion(player, genus, part, grade, node,
                              Arena::suitTierCap(currentRound))) {
    std::string where = node == Arena::CORE_NODE
                            ? std::string("the core")
                            : std::string(Arena::suitNode(node).name);
    Logger::info("Match: player " + std::to_string(player.id) + " slotted " +
                 Arena::gradeName(grade) + " " + Arena::genusName(genus) + " " +
                 Arena::partInfo(part).name + " into " + where);
    if (ascendedBefore == Genus::None && player.ascendedGenus != Genus::None) {
      Logger::info("Match: player " + std::to_string(player.id) +
                   " ascended as " + Arena::genusName(player.ascendedGenus));
    }
  }
}

void MatchDirector::onCombineInfusion(Player& player, Genus genus, int grade,
                                      Arena::InfusionPart targetPart,
                                      Arena::InfusionPart otherPart) {
  if (!canWorkOnSuit(player)) return;
  if (Infusions::combineInfusions(player, genus, grade, targetPart,
                                  otherPart)) {
    Logger::info("Match: player " + std::to_string(player.id) + " combined " +
                 Arena::gradeName(grade) + " " + Arena::genusName(genus) +
                 " into " + Arena::gradeName(grade + 1) + " " +
                 Arena::partInfo(targetPart).name);
  }
}

void MatchDirector::onEnemyKilled(const Enemy& enemy, uint32_t killerId) {
  const Arena::EnemyKindDef& def = Arena::enemyDef(enemy.type);
  auto it = players.find(killerId);
  if (it != players.end()) {
    it->second.kills++;
    it->second.score += enemy.elite ? def.score * 2 : def.score;
  }
  killsThisRound++;
  if (instanceMode && !run.finished) run.forces += enemy.forces;
  if (inCombat()) dropLoot(enemy);
}

void MatchDirector::dropLoot(const Enemy& enemy) {
  if (!hooks.spawnPickup) return;
  const Arena::EnemyKindDef& def = Arena::enemyDef(enemy.type);
  if (def.tier == EnemyTier::Boss) return;

  static const float INFUSION_CHANCE[3] = {0.07f, 0.24f, 0.75f};
  float chance = INFUSION_CHANCE[static_cast<int>(def.tier)];
  // A thug pack is fewer bodies with no caster or brute in it: 0.16 a head
  // keeps a pack's expected infusions where the mixed pack had them.
  bool thug = Arena::hasThugRoster(def.genus);
  if (thug) chance = 0.16f;
  if (enemy.elite) chance = 1.0f;
  int pityKills = thug ? 4 : 6;
  // The infusion is the territory's, not the body's: with one genus fielded
  // everywhere, where you fight still decides what you can build.
  Genus lootGenus =
      thug ? genusAt(enemy.x, enemy.y) : def.genus;
  // Pity: every round hands out its first infusion early so there is always
  // something to slot at the first intermission.
  int participants = std::max(1, participantCount());
  if (infusionDropsThisRound < participants &&
      killsThisRound >= pityKills * (infusionDropsThisRound + 1)) {
    chance = 1.0f;
  }

  if (random01() < chance) {
    infusionDropsThisRound++;
    hooks.spawnPickup(Arena::PickupId::infusion(lootGenus, randomPart()),
                      enemy.x, enemy.y);
  }
  // Every kill can drop a little scrap; the heavier the body, the more.
  // An elite always drops its own pile.
  int tierIndex = std::min(static_cast<int>(def.tier), 2);
  int scrap = 0;
  if (enemy.elite) {
    scrap = Tuning::SCRAP_DROP_ELITE;
  } else if (random01() < Tuning::SCRAP_DROP_CHANCE[tierIndex]) {
    scrap = Tuning::SCRAP_DROP_AMOUNT[tierIndex];
  }
  if (scrap > 0) {
    hooks.spawnPickup(Arena::PickupId::scrap(scrap), enemy.x + 24.0f, enemy.y);
  }
  if (random01() < 0.05f) {
    hooks.spawnPickup(Arena::PickupId::Medkit, enemy.x - 20.0f, enemy.y);
  }
}

void MatchDirector::onPrisonerFreed(float x, float y, uint32_t freerId) {
  // The user's call: freed prisoners drop something and flee.
  if (hooks.spawnPickup) {
    hooks.spawnPickup(Arena::PickupId::scrap(Tuning::PRISONER_SCRAP), x + 18.0f,
                      y);
    if (random01() < Tuning::PRISONER_INFUSION_CHANCE) {
      hooks.spawnPickup(
          Arena::PickupId::infusion(Arena::fieldedGenus(genusAt(x, y)) ==
                                            Genus::None
                                        ? Genus::Venoxarid
                                        : genusAt(x, y),
                                    randomPart()),
          x - 18.0f, y);
    }
  }
  auto it = players.find(freerId);
  if (it != players.end()) it->second.score += 20;
}

bool MatchDirector::onPickup(Player& player, uint32_t itemId) {
  if (!isParticipant(player) || player.isDead()) return false;

  if (Arena::PickupId::isInfusion(itemId)) {
    if (!Infusions::addToInventory(player,
                                   Arena::PickupId::infusionGenus(itemId),
                                   Arena::PickupId::infusionPart(itemId))) {
      return false;
    }
    player.score += 15;
    return true;
  }
  if (Arena::PickupId::isScrap(itemId)) {
    if (player.scrapCarried >= Tuning::SCRAP_CARRY_MAX) return false;
    addScrap(player, Arena::PickupId::scrapAmount(itemId));
    return true;
  }
  if (itemId == Arena::PickupId::Medkit) {
    if (player.health >= player.maxHealth) return false;
    abilities->healPlayer(0, player, player.maxHealth * 0.35f);
    return true;
  }
  return false;
}

void MatchDirector::onObjectiveCompleted(Player& player, bool salvagedScrap,
                                         float objectiveX, float objectiveY) {
  player.score += Tuning::SCORE_OBJECTIVE;
  if (salvagedScrap) {
    abilities->fxAnnounce(Announcement::ScrapSalvaged);
    addScrap(player, Tuning::SCRAP_BUNDLE);
    return;
  }
  abilities->fxAnnounce(Announcement::ObjectiveComplete);
  if (hooks.spawnPickup) {
    // Objectives always pay out an infusion from the local genus, and the
    // far ones pay two: the trip out is the price.
    Genus genus = genusAt(objectiveX, objectiveY);
    bool far = dist(objectiveX, objectiveY, shipX, shipY) >=
               Tuning::FAR_OBJECTIVE_DISTANCE * zoneScale;
    for (int i = 0; i < (far ? 2 : 1); i++) {
      hooks.spawnPickup(Arena::PickupId::infusion(genus, randomPart()),
                        player.x + 30.0f - 60.0f * i, player.y);
    }
  }
}

void MatchDirector::runEffectLab(Player& player, EffectLabAction action) {
  AbilitySystem& sys = *abilities;
  float ax = player.aimX, ay = player.aimY;
  // The enemy nearest the cursor that carries `type` (or any, if None).
  auto pick = [&](EffectType type, bool any) -> Enemy* {
    Enemy* best = nullptr;
    float bestDist = 260.0f;
    for (auto& [id, enemy] : enemies->getEnemies()) {
      if (enemy.state == EnemyState::Dead) continue;
      if (!any && !sys.effects().getEnemyEffects(id).hasEffect(type)) continue;
      float d = dist(ax, ay, enemy.x, enemy.y);
      if (d < bestDist) {
        bestDist = d;
        best = &enemy;
      }
    }
    return best;
  };
  auto allies = [&](const std::function<void(Player&)>& fn) {
    for (auto& [id, other] : players) {
      if (id == player.id || !isParticipant(other) || other.isDead()) continue;
      if (dist(player.x, player.y, other.x, other.y) <= 520.0f) fn(other);
    }
  };

  switch (action) {
    case EffectLabAction::SpawnAllies:
      break;  // handled by ServerGameState, which can add players
    case EffectLabAction::SpawnCrowd:
      for (int i = 0; i < 4; i++) {
        float a = i * PI * 0.5f;
        spawnPack(ax + std::cos(a) * 70.0f, ay + std::sin(a) * 50.0f, 6, false,
                  Genus::Venoxarid, true);
      }
      break;
    case EffectLabAction::Poison:
      if (Enemy* e = pick(EffectType::Poison, true)) {
        sys.applyFrom(player, *e, EffectType::Poison, 3);
      }
      break;
    case EffectLabAction::AmplifyPoison:
      if (Enemy* e = pick(EffectType::Poison, false)) {
        sys.amplifyEffect(e->id, true, EffectType::Poison, 4.0f);
      }
      break;
    case EffectLabAction::SpreadPoison:
      if (Enemy* e = pick(EffectType::Poison, false)) {
        sys.spreadEffect(*e, EffectType::Poison, 300.0f, 1.0f);
      }
      break;
    case EffectLabAction::DetonatePoison: {
      // A cascade: nearest to the cursor first, rippling outward.
      std::vector<std::pair<float, uint32_t>> order;
      for (auto& [id, enemy] : enemies->getEnemies()) {
        if (enemy.state == EnemyState::Dead) continue;
        if (!sys.effects().getEnemyEffects(id).hasEffect(EffectType::Poison)) {
          continue;
        }
        float d = dist(ax, ay, enemy.x, enemy.y);
        if (d <= 450.0f) order.push_back({d, id});
      }
      std::sort(order.begin(), order.end());
      uint32_t casterId = player.id;
      for (size_t i = 0; i < order.size(); i++) {
        uint32_t id = order[i].second;
        AbilitySystem* s = &sys;
        sys.schedule(i * 55.0f, [s, id, casterId]() {
          if (Enemy* e = s->findEnemy(id)) {
            if (e->state != EnemyState::Dead) {
              s->detonateEffect(casterId, *e, EffectType::Poison, 3.0f);
            }
          }
        });
      }
      break;
    }
    case EffectLabAction::Empower:
      sys.applyFrom(player, player, EffectType::Empowered, 1);
      break;
    case EffectLabAction::AmplifyEmpower:
      sys.amplifyEffect(player.id, false, EffectType::Empowered, 5.0f);
      break;
    case EffectLabAction::SpreadEmpower:
      sys.spreadEffectToAllies(player, EffectType::Empowered, 520.0f, 1.0f);
      break;
    case EffectLabAction::EnrageEnemy:
      if (Enemy* e = pick(EffectType::Empowered, true)) {
        e->elite = true;
        uint32_t id = e->id;
        sys.applyToEnemy(*e, EffectType::Empowered, 5, id, 15000.0f);
        if (Enemy* still = sys.findEnemy(id)) {
          sys.applyToEnemy(*still, EffectType::Fortified, 5, id, 15000.0f);
        }
        if (Enemy* still = sys.findEnemy(id)) {
          sys.applyToEnemy(*still, EffectType::Haste, 3, id, 15000.0f);
        }
      }
      break;
    case EffectLabAction::Corrupt:
      if (Enemy* e = pick(EffectType::Empowered, false)) {
        sys.corruptBuffs(player.id, e->id, true);
      }
      break;
    case EffectLabAction::AfflictAllies:
      allies([&](Player& ally) {
        sys.applyToPlayer(ally, EffectType::Poison, 12, 0, 15000.0f);
        sys.applyToPlayer(ally, EffectType::Weakened, 4, 0, 15000.0f);
        sys.applyToPlayer(ally, EffectType::Slow, 2, 0, 15000.0f);
      });
      break;
    case EffectLabAction::Purify:
      allies([&](Player& ally) { sys.purifyDebuffs(player.id, ally.id, false); });
      break;
    case EffectLabAction::WoundAllies:
      // To see the crew frames' big-hit flash and the edge cue for a low
      // crewmate (issues #103, #105). One real hit, so clients see it as
      // any other; training allies are let take it.
      for (auto& [id, other] : players) {
        if (id == player.id || !isParticipant(other) || other.isDead()) continue;
        float target = other.maxHealth * 0.3f;
        if (other.health <= target) continue;
        bool dummy = other.trainingDummy;
        other.trainingDummy = false;
        sys.damagePlayer(other, other.health - target, 0);
        other.trainingDummy = dummy;
        other.labWounded = dummy;
      }
      break;
  }
}

void MatchDirector::damageShip(float amount) {
  if (currentPhase != MatchPhase::Round) return;
  shipHp = std::max(0.0f, shipHp - amount * Tuning::SHIP_DAMAGE_SCALE);
  if (shipAlertCooldown <= 0.0f) {
    shipAlertCooldown = 12000.0f;
    abilities->fxAnnounce(Announcement::ShipUnderAttack);
  }
}

void MatchDirector::onDebugCommand(Player& player, DebugCommandKind command,
                                   uint8_t arg) {
  switch (command) {
    case DebugCommandKind::SkipPhase:
      if (currentPhase == MatchPhase::Lobby) {
        if (participantCount() > 0) startRound(1);
      } else if (currentPhase == MatchPhase::Intro) {
        startRound(1);
      } else if (currentPhase == MatchPhase::Round) {
        phaseTimeLeft = 0.0f;  // night falls where everyone stands
      } else if (currentPhase == MatchPhase::Intermission) {
        phaseTimeLeft = 0.0f;
      } else if (currentPhase == MatchPhase::BossFight) {
        finishMatch(true);
      } else {
        resetMatch();
      }
      break;
    case DebugCommandKind::GiveInfusions:
      // One of every item, at every grade.
      for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
        for (int p = 0; p < Arena::PART_COUNT; p++) {
          for (int grade = Arena::GRADE_RAW; grade <= Arena::GRADE_EXALTED;
               grade++) {
            Infusions::addToInventory(player, static_cast<Genus>(g),
                                      static_cast<Arena::InfusionPart>(p),
                                      grade);
          }
        }
      }
      break;
    case DebugCommandKind::SpawnWave: {
      // arg 1-4: a swarm of that genus's smallest alien, in the direction
      // the player is aiming (for testing moves and recording clips).
      float angle = randomRange(0.0f, 2.0f * PI);
      if (arg >= 1 && arg <= Arena::GENUS_COUNT) {
        angle = std::atan2(player.aimY - player.y, player.aimX - player.x);
      }
      Genus genus = arg >= 1 && arg <= Arena::GENUS_COUNT
                        ? static_cast<Genus>(arg)
                        : Genus::None;
      spawnPack(player.x + std::cos(angle) * 300.0f,
                player.y + std::sin(angle) * 300.0f, 6, false, genus,
                genus != Genus::None);
      break;
    }
    case DebugCommandKind::ToggleGodMode:
      player.godMode = !player.godMode;
      break;
    case DebugCommandKind::SpawnBoss:
      if (inCombat() && !bossSpawned) spawnBoss();
      break;
    case DebugCommandKind::SpawnJuggernaut: {
      float x = player.aimX, y = player.aimY;
      abilities->clampToWorld(x, y);
      enemies->spawn(EnemyKind::VenoxaridJuggernaut, x, y);
      break;
    }
    case DebugCommandKind::SpawnBehemoth: {
      float x = player.aimX, y = player.aimY;
      abilities->clampToWorld(x, y);
      enemies->spawn(EnemyKind::VenoxaridBehemoth, x, y);
      break;
    }
    case DebugCommandKind::SpawnDiver: {
      float x = player.aimX, y = player.aimY;
      abilities->clampToWorld(x, y);
      enemies->spawn(EnemyKind::VenoxaridDiver, x, y);
      break;
    }
    case DebugCommandKind::SpawnWarden: {
      float x = player.aimX, y = player.aimY;
      abilities->clampToWorld(x, y);
      EnemySystem::SpawnOptions options;
      options.prisoners = 3;
      enemies->spawn(EnemyKind::VenoxaridWarden, x, y, options);
      break;
    }
    case DebugCommandKind::SpawnQuestion: {
      // Only the kinds that stand alone (a Warden brings its prisoners
      // through its own command; a Channeler its pack).
      const auto kind = static_cast<EnemyKind>(arg);
      if (kind != EnemyKind::VenoxaridBruiser &&
          kind != EnemyKind::VenoxaridHexTotem &&
          kind != EnemyKind::MagnarokBurner) {
        break;
      }
      float x = player.aimX, y = player.aimY;
      abilities->clampToWorld(x, y);
      enemies->spawn(kind, x, y);
      break;
    }
    case DebugCommandKind::PackTrial: {
      float x = player.aimX, y = player.aimY;
      abilities->clampToWorld(x, y);
      startPackTrial(x, y);
      break;
    }
    case DebugCommandKind::SpawnChanneler: {
      float x = player.aimX, y = player.aimY;
      abilities->clampToWorld(x, y);
      enemies->spawn(EnemyKind::VenoxaridChanneler, x, y);
      for (int i = 0; i < 4; i++) {
        float a = i * 1.5708f + 0.4f;
        float gx = x + std::cos(a) * 90.0f, gy = y + std::sin(a) * 90.0f;
        abilities->clampToWorld(gx, gy);
        enemies->spawn(EnemyKind::VenoxaridGrunt, gx, gy);
      }
      break;
    }
    case DebugCommandKind::EffectLab:
      runEffectLab(player, static_cast<EffectLabAction>(arg));
      break;
    case DebugCommandKind::RoofTurrets:
      // To see the roof turrets fight and the wreck burn without playing
      // for them.
      while (onTurretRepaired(player)) {
      }
      shipHp = std::max(1.0f, shipHp - shipMaxHealth() * 0.6f);
      // And enough scrap in the bank for every tier.
      scrapBanked += Tuning::SHIP_TIER_COST[1] + Tuning::SHIP_TIER_COST[2];
      break;
    case DebugCommandKind::KillAll: {
      std::vector<uint32_t> ids;
      for (auto& [id, enemy] : enemies->getEnemies()) {
        if (enemy.state != EnemyState::Dead && enemy.type != EnemyKind::Boss) {
          ids.push_back(id);
        }
      }
      for (uint32_t id : ids) enemies->damageEnemy(id, 1e9f, player.id);
      break;
    }
  }
}

void MatchDirector::startPackTrial(float x, float y, bool gatherCrew) {
  packTrial = true;
  enemies->despawnAll(false);
  if (gatherCrew) bringPlayersHome(true);
  for (auto& [id, player] : players) {
    if (!isParticipant(player)) continue;
    player.health = player.maxHealth;
    player.deathTime = 0.0f;
    player.reviveProgress = 0.0f;
    std::fill(std::begin(player.cooldownMs), std::end(player.cooldownMs), 0.0f);
    wasDead[id] = false;
  }
  enemies->packStats() = EnemySystem::PackStats{};
  enemies->spawnMythicPack(x, y);
}

void MatchDirector::setTerrain(const TerrainGrid* grid) {
  terrain = grid;
  dealRegions();
}

void MatchDirector::seedRegionLayout(uint32_t seed) {
  regionRng.seed(seed);
  dealRegions();
}

void MatchDirector::setZoneScale(float scale) {
  assert(scale >= 0.25f && scale <= 8.0f);
  zoneScale = scale;
  if (currentPhase == MatchPhase::Lobby) {
    zone = Tuning::ZONE_START_RADIUS[0] * zoneScale;
  }
}

void MatchDirector::moveShip(float x, float y) {
  shipX = x;
  shipY = y;
  enemies->setShip(shipX, shipY, false);
  bringPlayersHome(false);
  Logger::info("Match: the ship lands at (" +
               std::to_string(static_cast<int>(x)) + ", " +
               std::to_string(static_cast<int>(y)) + ")");
}

void MatchDirector::dealRegions() {
  // Deal the genera in shuffled hands of four, so every genus holds about
  // the same share of the planet and no two matches lay it out alike.
  int slot = 1;
  while (slot < Arena::REGION_SLOTS) {
    uint8_t hand[Arena::GENUS_COUNT];
    for (int g = 0; g < Arena::GENUS_COUNT; g++) {
      hand[g] = static_cast<uint8_t>(g + 1);
    }
    std::shuffle(hand, hand + Arena::GENUS_COUNT, regionRng);
    for (int g = 0; g < Arena::GENUS_COUNT && slot < Arena::REGION_SLOTS;
         g++) {
      regionGenera[slot++] = hand[g];
    }
  }
  regionGenera[0] = 0;
}

Arena::Genus MatchDirector::genusAt(float x, float y) const {
  int region = terrain ? terrain->regionAt(x, y) : 0;
  return Arena::regionGenus(regionGenera, region, x - shipX, y - shipY);
}

MatchStatePacket MatchDirector::buildState() const {
  MatchStatePacket packet;
  for (int i = 0; i < Arena::REGION_SLOTS; i++) {
    packet.regionGenus[i] = regionGenera[i];
  }
  packet.phase = static_cast<uint8_t>(currentPhase);
  packet.round = static_cast<uint8_t>(currentRound);
  packet.roundCount = static_cast<uint8_t>(Tuning::ROUND_COUNT);
  packet.timeRemaining = std::max(0.0f, phaseTimeLeft);
  packet.shipHealth = shipHp;
  packet.shipMaxHealth = shipMaxHealth();
  packet.shipX = shipX;
  packet.shipY = shipY;
  packet.zoneRadius = zone;
  packet.scrapBanked = static_cast<uint16_t>(scrapBanked);
  packet.shipTier = static_cast<uint8_t>(tier);
  packet.bossId = bossId;
  packet.hostId = hostId();
  packet.crewNeeded = static_cast<uint8_t>(fullCrewHumans);
  packet.stations = stations;
  if (instanceMode) {
    packet.instance = 1;
    packet.forces = static_cast<uint16_t>(std::min(run.forces, 65535));
    packet.forcesRequired = static_cast<uint16_t>(run.forcesRequired);
    packet.runClock = run.clock;
    packet.doorsOpen = run.doorsOpen;
    packet.deaths = static_cast<uint16_t>(std::min(run.deaths, 65535));
    packet.finished = !run.finished ? 0 : run.failed ? 2 : 1;
    packet.restartIn = exitRun.active()
                           ? 0
                           : static_cast<uint8_t>(std::ceil(
                                 std::max(0.0f, run.restartMs) / 1000.0f));
    packet.exitStage = static_cast<uint8_t>(exitRun.stage());
    packet.exitCountdown =
        static_cast<uint8_t>(std::ceil(std::max(0.0f, exitRun.countdown())));
    packet.exitHere = static_cast<uint8_t>(std::min(exitRun.here(), 255));
    packet.exitCounted = static_cast<uint8_t>(std::min(exitRun.counted(), 255));
    packet.exitX = exitRun.x();
    packet.exitY = exitRun.y();
  }
  for (int i = 0; i < Tuning::ROOF_TURRET_COUNT; i++) {
    const RoofTurret& turret = roofTurrets[i];
    if (!turret.online) continue;
    packet.roofTurrets |= static_cast<uint8_t>(1u << i);
    float turn = turret.aim / (2.0f * PI);
    turn -= std::floor(turn);
    packet.roofAim[i] = static_cast<uint8_t>(std::lround(turn * 256.0f) & 255);
    packet.roofRecoil[i] = static_cast<uint8_t>(
        std::clamp(turret.recoilMs / 220.0f, 0.0f, 1.0f) * 255.0f);
  }

  for (const auto& [id, player] : players) {
    MatchPlayerState p;
    p.playerId = id;
    p.characterId = static_cast<uint8_t>(player.characterId);
    p.score = player.score;
    p.kills = player.kills;
    p.deaths = player.deaths;
    p.ready = player.ready ? 1 : 0;
    p.coreGenus = static_cast<uint8_t>(player.coreGenus);
    p.corePart = static_cast<uint8_t>(player.corePart);
    p.coreGrade = player.coreGrade;
    for (int i = 0; i < Arena::suitNodeCount(); i++) {
      p.nodeGenus[i] = static_cast<uint8_t>(player.nodeGenus[i]);
      p.nodePart[i] = static_cast<uint8_t>(player.nodePart[i]);
      p.nodeGrade[i] = player.nodeGrade[i];
    }
    for (int g = 0; g < Arena::GENUS_COUNT; g++) {
      for (int part = 0; part < Arena::PART_COUNT; part++) {
        for (int grade = 0; grade < Arena::GRADE_COUNT; grade++) {
          p.inventory[g][part][grade] =
              player.infusionInventory[g][part][grade];
        }
      }
    }
    assert(player.scrapCarried >= 0 &&
           player.scrapCarried <= Tuning::SCRAP_CARRY_MAX);
    p.scrapCarried = static_cast<uint8_t>(player.scrapCarried);
    p.reviveProgress = player.reviveProgress;
    p.setupScore = static_cast<int32_t>(player.setupPoints);
    p.plays = player.playsMade;
    if (abilities) {
      const auto& tallies = abilities->tallies();
      if (auto t = tallies.find(id); t != tallies.end()) {
        float dealt = 0.0f;
        for (float d : t->second.damageDealt) dealt += d;
        p.damageDone = static_cast<uint32_t>(std::max(0.0f, dealt));
        p.healingDone = static_cast<uint32_t>(
            std::max(0.0f, t->second.healingGiven + t->second.selfHealing));
      }
    }
    p.preventedScore = static_cast<int32_t>(player.preventedPoints);
    p.saves = player.saves;
    p.rating = static_cast<uint16_t>(std::clamp(
        Arena::ratingPercent(player.characterId, player.resource, player.score),
        0, 65535));
    packet.players.push_back(p);
  }
  return packet;
}
