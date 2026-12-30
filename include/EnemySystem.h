#pragma once

#include <functional>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "Enemy.h"
#include "EnemySpawn.h"
#include "EventBus.h"
#include "NetworkProtocol.h"
#include "Player.h"

class AbilitySystem;
class EffectManager;

// Server-side enemy management.
// - Spawns enemies (static map spawns and on demand for the match director)
// - Runs the per-tier AI: swarmers bite, casters shoot, brutes slam, the boss
//   cycles through set pieces. Every attack is telegraphed with a windup so it
//   can be dodged.
// - Applies damage and tracks deaths for the rest of the server to react to.
class EnemySystem {
 public:
  explicit EnemySystem(const std::vector<EnemySpawn>& spawns);

  // Spawn enemies at all static map spawn points (camp guards).
  void spawnAllEnemies();
  // Everything gone, and every camp from the map back at full strength (a
  // new match).
  void resetCamps();
  // Only camps in reach of the site the ship landed on spawn
  // (EnemySpawn::sites). -1 = every camp.
  void setActiveSite(int site) { activeSite = site; }
  int getActiveSite() const { return activeSite; }

  void setDamageMultiplier(float multiplier);
  // Extra damage from the question enemies only (H4, #126), on top of the
  // global multiplier. Defaults to Tuning::QUESTION_DAMAGE_MULT.
  void setQuestionDamageMultiplier(float multiplier);
  float getQuestionDamageMultiplier() const { return questionDamageMultiplier; }

  // Enemy Wound rules (issue #126); defaults from Arena::Tuning::*WOUND*.
  struct WoundRules {
    bool refresh = Arena::Tuning::ENEMY_WOUND_REFRESHES;
    int gruntCap = Arena::Tuning::GRUNT_WOUND_CAP;
    int behemothCap = Arena::Tuning::BEHEMOTH_WOUND_CAP;
    int otherCap = Arena::Tuning::OTHER_ENEMY_WOUND_CAP;
    bool scales = Arena::Tuning::ENEMY_WOUND_SCALES;
  };
  void setWoundRules(const WoundRules& rules) { woundRules = rules; }
  const WoundRules& getWoundRules() const { return woundRules; }
  // Every enemy-applied Wound goes through here: the cap, the scaling and
  // the no-refresh rule. `capOverride` > 0 is a tighter cap for this hit
  // (a pack Brute's). Public for tests.
  void woundPlayer(Arena::EnemyKind kind, uint32_t enemyId, Player& victim,
                   int stacks, int capOverride = 0);

  struct SpawnOptions {
    bool targetShip = false;  // true only for ship raids
    bool elite = false;
    bool campGuard = false;
    bool prowler = false;  // sent to fill a quiet gap (H4)
    float healthScale = 1.0f;
    float damageScale = 1.0f;
    int prisoners = 3;  // a Warden: how many it drags (issue #108)
  };

  // Start an enemy's hard cast (a Hexer's volley, or a lesson's): only an
  // interrupt or a break stops it.
  void beginHardCast(Enemy& enemy, float heroX, float heroY, const char* name,
                     float reach, float castMs);
  // Spawn one enemy on demand. Returns its id.
  uint32_t spawn(Arena::EnemyKind kind, float x, float y,
                 const SpawnOptions& options);
  uint32_t spawn(Arena::EnemyKind kind, float x, float y) {
    return spawn(kind, x, y, SpawnOptions());
  }

  // Remove enemies without awarding kills (round end). Camp guards placed
  // by the map stay unless includeCampGuards is set.
  void despawnAll(bool includeCampGuards = false);

  // Wiring. The combat system resolves damage/effects; the ship callback lets
  // enemies chew on the ship.
  void setCombat(AbilitySystem* combatSystem) { combat = combatSystem; }
  void setShip(float x, float y, bool attackable) {
    shipX = x;
    shipY = y;
    shipAttackable = attackable;
  }
  void setShipDamageCallback(std::function<void(float)> callback) {
    onShipDamaged = std::move(callback);
  }

  void setCivilianDropCallback(std::function<void(const Enemy&)> callback) {
    onCivilianDrop = std::move(callback);
  }

  // Update all enemy AI (called every frame). deltaTime in milliseconds.
  void update(float deltaTime, std::unordered_map<uint32_t, Player>& players,
              EffectManager* effectManager);

  // Combat: apply already-modified damage to an enemy.
  void damageEnemy(uint32_t enemyId, float damage, uint32_t attackerId);

  // Threat (issue #106). `amount` is already scaled by the hero's threat
  // multiplier; `raw` is the damage itself (0 for a heal).
  void addThreat(uint32_t enemyId, uint32_t playerId, float amount,
                 float raw);
  // A heal: HEAL_RATE of `amount` to every enemy fighting the healed hero.
  void addHealThreat(uint32_t healerId, uint32_t healedId, float amount);
  // Puts the taunter at the top of the enemy's table for durationMs.
  void taunt(uint32_t enemyId, uint32_t playerId, float durationMs);

  // ---- Instances (docs/design/INSTANCE_0.md) ------------------------------
  // On: map camps with an instance mob spawn with its kit, packs pull
  // together, aggro is aggroRange, and casters need line of sight.
  void setInstance(bool on, float aggroRange) {
    instance = on;
    instanceAggro = aggroRange;
  }
  bool isInstance() const { return instance; }
  // A wipe: every living mob goes home at full health, its pack un-pulled.
  void resetInstanceMobs();
  void resetInstanceMob(Enemy& enemy);
  // Can (x0, y0) see (x1, y1)? Walls and pillars (blocked terrain) block it.
  bool lineOfSight(float x0, float y0, float x1, float y1) const;

  // Mythic+ pack spike (docs/design/MPLUS_SPIKE.md).
  // An Interrupt: stops any cast, hard or soft. False if it was not casting.
  bool interrupt(Enemy& enemy, uint32_t byPlayerId);
  // Three Brutes, two Hexers and a Channeler around (x, y). Returns ids.
  std::vector<uint32_t> spawnMythicPack(float x, float y);
  // Training mode: a lone target dummy, a clump of five for area damage,
  // and a tank dummy that swings (with Crushing Blows) at whoever is near.
  std::vector<uint32_t> spawnTrainingDummies(float x, float y);
  // Pack tallies, for ArenaSim and the trial readout.
  struct PackStats {
    int volleysStarted = 0, volleysInterrupted = 0, volleysLanded = 0;
    int heavyStarted = 0, heavyBlows = 0;
    float heavyBlowDamage[4] = {0, 0, 0, 0};  // by Archetype of the victim
    std::unordered_map<uint32_t, int> interruptsBy;
  };
  PackStats& packStats() { return packTally; }

  // Shove an enemy (knockback / pull). Distance in pixels over durationMs.
  void pushEnemy(Enemy& enemy, float dirX, float dirY, float distance,
                 float durationMs);

  std::unordered_map<uint32_t, Enemy>& getEnemies() { return enemies; }
  // Wakes an instance boss that is standing at its post and puts it on a
  // hero, the way a pull does (it leaves its post, its first attacks keep
  // their own timers and telegraphs). False if it is not there, already
  // awake or dead. The Altar Fiend's roar ends with this.
  bool pullInstanceBoss(Arena::InstanceMob mob, uint32_t heroId);
  const std::unordered_map<uint32_t, Enemy>& getEnemies() const {
    return enemies;
  }
  Enemy* find(uint32_t enemyId);
  int livingCount() const;

  struct EnemyDeath {
    uint32_t enemyId;
    uint32_t killerId;
  };

  // Deaths since the last call (damage, DoT, anything). The caller owns the
  // reaction: score, loot, objectives, broadcasting.
  std::vector<EnemyDeath> takeDeaths();

  // Deaths recorded during the current frame (kept for existing callers).
  const std::vector<EnemyDeath>& getDiedThisFrame() const {
    return pendingDeaths;
  }

  // A Warden's prisoners (issue #108). A hero's heal landing at (x, y)
  // frees the nearest chained prisoner within reach.
  struct PrisonerFreed {
    uint32_t prisonerId, wardenId, freerId;
    float x, y;
  };
  int freePrisonersNear(float x, float y, float reach, uint32_t freerId);
  // Freed since the last call: the director drops their gifts.
  std::vector<PrisonerFreed> takeFreed() {
    std::vector<PrisonerFreed> out;
    out.swap(pendingFreed);
    return out;
  }
  // A Warden's chained prisoners (living, not freed).
  std::vector<Enemy*> chainedPrisoners(uint32_t wardenId);

  // Hex totems (#126). A Winger's heal landing on a hero at (x, y) burns
  // out every planted totem whose field reaches them (the healer gets the
  // kill); a purify there turns each into a buff zone. Returns how many.
  int cleanseHexAt(float x, float y, uint32_t heroId);
  int purifyHexAt(float x, float y, uint32_t heroId);
  // A planted totem whose field covers (x, y), or null.
  Enemy* hexFieldAt(float x, float y);

  // Record an enemy death (for DoT and other non-combat deaths)
  void recordDeath(uint32_t enemyId, uint32_t killerId) {
    pendingDeaths.push_back({enemyId, killerId});
  }

  // Disable enemy spawns within a radius (for CaptureOutpost completion)
  void disableSpawnsInRadius(float x, float y, float radius);

  float nowMs() const { return accumulatedTime; }

  // A boss's fight beats (Salvage, Refit, Breached...), for ArenaSim's
  // boss report: (boss, what, detail).
  std::function<void(const Enemy&, const char*, const std::string&)>
      onBossEvent;
  static const char* bossPhaseName(Enemy::BossPhase phase);

  // Damage each kind has done to the ship, before hull armour (ArenaSim).
  float shipDamageBy(Arena::EnemyKind kind) const {
    return shipDamage[static_cast<int>(kind)];
  }

 private:
  // Instances (INSTANCE_0.md).
  bool instance = false;
  float instanceAggro = Arena::Tuning::Inst::AGGRO_RANGE;
  void configureInstanceMob(Enemy& enemy, const EnemySpawn& spawn);
  // The pack is pulled: everyone in it joins the fight, on `playerId`.
  void engagePack(Enemy& puller, uint32_t playerId);
  // An instance mob's own kit, before the shared AI. True: it used the
  // frame (winding up a special, or a pylon, which never moves).
  bool updateInstanceMob(Enemy& enemy,
                         std::unordered_map<uint32_t, Player>& players,
                         float deltaTime, bool canAct);
  // Instance bosses (EnemyBoss.cpp): the Iron Juggernaut's fight.
  void configureBoss(Enemy& enemy);
  bool updateJuggernaut(Enemy& enemy,
                        std::unordered_map<uint32_t, Player>& players,
                        float deltaTime);
  void resolveBossTell(Enemy& enemy, const Enemy::Boss::Tell& tell,
                       std::unordered_map<uint32_t, Player>& players);
  void endRefit(Enemy& enemy, bool broken);
  // Boss 2, the Brood Overlord (EnemyBoss.cpp).
  bool updateOverlord(Enemy& enemy,
                      std::unordered_map<uint32_t, Player>& players,
                      float deltaTime);
  void overlordTell(Enemy& boss, uint8_t kind, const char* mechanic,
                    float x, float y, float dirX, float dirY, float range,
                    float halfDeg, float windupMs, uint32_t targetId);
  void startDeathCoil(Enemy& boss,
                      std::unordered_map<uint32_t, Player>& players);
  void spawnCoilSpawn(Enemy& boss,
                      std::unordered_map<uint32_t, Player>& players);
  void recoil(Enemy& boss);
  // The Slag Colossus, segment 3's mini-boss (EnemyBoss.cpp).
  bool updateColossus(Enemy& enemy,
                      std::unordered_map<uint32_t, Player>& players,
                      float deltaTime, bool canAct);
  // Boss 3, the Altar Fiend (EnemyBoss.cpp).
  bool updateAltarFiend(Enemy& enemy,
                        std::unordered_map<uint32_t, Player>& players,
                        float deltaTime, bool canAct);
  // Blades or fire tornadoes that wander a boss's room and hurt on touch.
  void moveWhirls(Enemy& boss, std::unordered_map<uint32_t, Player>& players,
                  float deltaTime, const char* mechanic, float speed,
                  float radius, float damage, float leash, VfxTheme theme);
  // A Hatchling at (x, y), fixed on a random hero; `owner` keeps its id.
  uint32_t spawnHatchling(Enemy* owner, float x, float y, int pull,
                          std::unordered_map<uint32_t, Player>& players);
  // Damage on a Coil Spawn, mirrored onto its Overlord.
  void mirrorToOverlord(const Enemy& spawn, float damage, uint32_t attackerId);
  void logAtrophyChain(const Enemy::Boss &b) const;
  void bossEvent(const Enemy& enemy, const char* what,
                 const std::string& detail);
  // Damage into a Refit shield first; what is left hurts it.
  float bossTakes(Enemy& enemy, float damage);
  // A Thug's Acid Splash where it died.
  void acidSplash(const Enemy& thug);
  // Segments 2 and 3 (EnemyInstance.cpp).
  void startSpecial(Enemy& enemy, uint8_t which, float ms);
  void armSurge(Enemy& enemy);
  void channelTick(Enemy& enemy, std::unordered_map<uint32_t, Player>& players,
                   bool last);
  void bloodPuddle(Enemy& bleeder, const Player& victim);
  // Venomlings that died since the last update: their Venom Bursts.
  struct Burst {
    uint32_t id;
    float x, y;
  };
  std::vector<Burst> pendingBursts;
  void venomBursts(std::unordered_map<uint32_t, Player>& players);
  // Walk toward (gx, gy) around walls: the next point to head for.
  void steer(Enemy& enemy, float gx, float gy, float deltaTime,
             float& outX, float& outY);
  // A random living hero within `range` that `enemy` can see, or null.
  Player* randomHeroInSight(const Enemy& enemy,
                            std::unordered_map<uint32_t, Player>& players,
                            float range);

  std::function<void(const Enemy&)> onCivilianDrop;
  float damageMultiplier = 1.0f;
  float questionDamageMultiplier = Arena::Tuning::QUESTION_DAMAGE_MULT;
  WoundRules woundRules;
  // Fractional Wound stacks owed per enemy when woundRules.scales is on.
  std::unordered_map<uint32_t, float> woundCarry;
  struct DisabledZone {
    float x, y, radius;
  };
  std::vector<DisabledZone> disabledZones;

  const std::vector<EnemySpawn>& spawns;
  int activeSite = -1;
  std::unordered_map<uint32_t, Enemy> enemies;  // enemyId -> Enemy
  uint32_t nextEnemyId;
  std::vector<EnemyDeath> pendingDeaths;
  std::vector<PrisonerFreed> pendingFreed;
  float accumulatedTime;  // Milliseconds since server start

  AbilitySystem* combat = nullptr;
  float shipX = 0.0f, shipY = 0.0f;
  bool shipAttackable = false;
  std::function<void(float)> onShipDamaged;
  float shipDamage[static_cast<int>(Arena::EnemyKind::Count)] = {};
  std::mt19937 rng{1337};

  // The point of the ship a raider at (x, y) goes for: the nearest face of
  // the hull (CollisionSystem::isHull), or the ship's centre on a map that
  // has no hull. True when (x, y) itself is on or in the hull.
  bool shipPoint(float x, float y, float& outX, float& outY) const;

  struct Target {
    bool valid = false;
    bool isShip = false;
    bool isEnemy = false;  // confused enemies fight each other
    uint32_t id = 0;
    float x = 0.0f, y = 0.0f;
    float radius = 0.0f;
  };

  void updateEnemy(Enemy& enemy, std::unordered_map<uint32_t, Player>& players,
                   float deltaTime, EffectManager* effectManager);
  Target pickTarget(const Enemy& enemy,
                    const std::unordered_map<uint32_t, Player>& players,
                    bool confused) const;
  // City civilians: flee players, never attack.
  void updateCivilian(Enemy& enemy,
                      const std::unordered_map<uint32_t, Player>& players,
                      bool canMove, float speedMultiplier, float dt);
  // The Behemoth: marches on the ship, stops for blockers (issue #109).
  void updateBehemoth(Enemy& enemy,
                      const std::unordered_map<uint32_t, Player>& players,
                      bool canMove, float speedMultiplier, float deltaTime);
  // A Defender, or a hero with Guard, Fortified or Berserk: the Behemoth's
  // smash does not flatten them.
  bool standsFirm(const Player& player) const;
  // The Bruiser's grab (#126): holds its catch, then slams, unless the hold
  // breaks. True while it holds someone (it does nothing else then).
  bool updateBruiserGrab(Enemy& enemy,
                         std::unordered_map<uint32_t, Player>& players,
                         bool canAct, float deltaTime);
  void releaseGrab(Enemy& enemy, Player* victim, bool broken);
  // The Channeler (issue #110): walks behind its pack and starts its rally.
  // False when it has nothing to do but fight (the caster AI then runs).
  bool updateChanneler(Enemy& enemy,
                       const std::unordered_map<uint32_t, Player>& players,
                       bool canMove, float speedMultiplier, float deltaTime);
  // Its pack: living fighters (not civilians, the boss or other
  // Channelers) within CHANNELER_PACK_RADIUS.
  std::vector<Enemy*> channelerPack(const Enemy& channeler);
  void interruptChannel(Enemy& enemy);
  void finishRally(Enemy& enemy, EffectManager* effectManager);
  // A Hexer: kites like a caster, and casts Venom Volley when it may.
  void updateScripted(Enemy& enemy,
                      const std::unordered_map<uint32_t, Player>& players,
                      bool canMove, bool silenced, float speedMult,
                      float deltaTime);
  void updateTrainingDummy(Enemy& enemy,
                           const std::unordered_map<uint32_t, Player>& players,
                           bool canMove, float deltaTime);
  bool updateHexer(Enemy& enemy,
                   const std::unordered_map<uint32_t, Player>& players,
                   float deltaTime);
  void finishVolley(Enemy& enemy, std::unordered_map<uint32_t, Player>& players);
  // Miasma: the pack's rot on heroes standing in it.
  // Crowd control credit (Tuning::CONTROL_SHARE): one tick of the hits this
  // enemy would have landed on a crewmate had a hero not held it.
  void creditControl(const Enemy& enemy,
                     const std::unordered_map<uint32_t, Player>& players,
                     EffectManager* effectManager, float deltaTimeMs);
  void updateMiasma(std::unordered_map<uint32_t, Player>& players,
                    EffectManager* effectManager, float deltaTime);
  float miasmaMs = 0.0f;
  // Body blocking (a human's playtest, 2026-12-01): an enemy never stands
  // inside a hero; it is pushed out to touching. Heroes are not moved.
  void blockOnHeroes(Enemy& enemy,
                     const std::unordered_map<uint32_t, Player>& players,
                     EffectManager* effectManager);
  float nextHexerGapMs = 0.0f;
  PackStats packTally;
  // The Diver (issue #107): stalk, mark, leap, maul; caught by control.
  void updateDiver(Enemy& enemy, std::unordered_map<uint32_t, Player>& players,
                   EffectManager* effectManager, float deltaTime);
  // The control that has caught it, and who did it; 0 if none.
  bool diverCaughtBy(const Enemy& enemy, EffectManager* effectManager,
                     uint32_t& catcher) const;
  // A prisoner trails its Warden, or flees once free (issue #108).
  void updatePrisoner(Enemy& enemy, float deltaTime);
  // A planted Hex totem keeps its debuff on heroes in its field (#126).
  void updateHexField(Enemy& enemy,
                      std::unordered_map<uint32_t, Player>& players,
                      float deltaTime);
  // A Burner: quenched at the water's edge, else its fire burns (#126).
  void updateBurner(Enemy& enemy, std::unordered_map<uint32_t, Player>& players,
                    float deltaTime);
  // The Bruiser's haymaker lands (#126).
  void resolveBruiser(Enemy& enemy, float damage, float dirX, float dirY);
  const Player* pickDiveVictim(const Enemy& enemy,
                               const std::unordered_map<uint32_t, Player>& players) const;
  float lastChannelStartMs = -1e9f;
  void beginAttack(Enemy& enemy, const Target& target);
  // Notes the attack `enemy` is winding up as a HealthLedger danger: the
  // area it will really hit (a cone when halfAngleDeg < 180), for the
  // sim's avoidable damage. Does nothing unless the sim listens.
  void noteTelegraph(Enemy& enemy, const char* mechanic, float x, float y,
                     float dirX, float dirY, float radius, float halfAngleDeg,
                     float windupMs, bool basic, float lineHalfWidth = 0.0f);
  void resolveAttack(Enemy& enemy,
                     std::unordered_map<uint32_t, Player>& players,
                     EffectManager* effectManager);
  void resolveBossAttack(Enemy& enemy,
                         std::unordered_map<uint32_t, Player>& players);
  void separate(Enemy& enemy);
  void kill(Enemy& enemy, uint32_t killerId);

  float distance(float x1, float y1, float x2, float y2) const;
};
