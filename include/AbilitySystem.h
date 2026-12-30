#pragma once

#include <array>
#include <cassert>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "ArenaData.h"
#include "Effect.h"
#include "Enemy.h"
#include "NetworkProtocol.h"
#include "Player.h"
#include "RunRecap.h"

class AbilitySystem;
class CollisionSystem;
class EffectManager;
class EnemySystem;

// Bit flags describing a hit. They gate on-hit procs so effects cannot
// trigger each other forever.
namespace DamageFlag {
constexpr uint32_t None = 0;
constexpr uint32_t Basic = 1 << 0;      // came from the primary attack
constexpr uint32_t Core = 1 << 1;       // came from a core (infusion) ability
constexpr uint32_t Dot = 1 << 2;        // damage over time tick
constexpr uint32_t Proc = 1 << 3;       // triggered by another hit: no procs
constexpr uint32_t ForceCrit = 1 << 4;  // guaranteed critical
constexpr uint32_t Melee = 1 << 5;      // attacker was adjacent
constexpr uint32_t Explosion = 1 << 6;
constexpr uint32_t Shared = 1 << 7;  // passed on to an ally: not shared again
constexpr uint32_t NoHitStop = 1 << 8;  // a melee hit that does not hold
// Adds no poise of its own: the kit sets the poise itself (Zephyr).
constexpr uint32_t NoPoise = 1 << 9;
}  // namespace DamageFlag

// What a kit gets when one of its abilities fires.
struct AbilityContext {
  AbilitySystem& sys;
  Player& self;
  float aimX, aimY;  // cursor in world space
  float dirX, dirY;  // unit vector from the player to the cursor
  float charge;      // 0-1 for Charge abilities, 0 otherwise
};

// A character's behaviour. One instance per character type; all per-player
// state lives in Player::kitTimer / kitCounter / kitTarget.
class Kit {
 public:
  virtual ~Kit() = default;

  // Tap: on press. Charge: on release. Channel: every interval while held.
  virtual void cast(AbilityContext& ctx, int slot) = 0;
  // Called every tick while a Charge ability is being held.
  virtual void chargeTick(AbilityContext& ctx, int slot, float dtMs) {
    (void)ctx;
    (void)slot;
    (void)dtMs;
  }
  // Hero tutorials (HeroTutorial.h): put one of the kit's own numbers where
  // a lesson needs it ("fury" 60). `entity` is who it is about, when it is
  // about someone (the enemy a ball rides). An unknown name asserts.
  virtual void tutorialSet(AbilitySystem& sys, Player& self,
                           const std::string& what, float value,
                           uint32_t entity) {
    (void)sys;
    (void)self;
    (void)what;
    (void)value;
    (void)entity;
    assert(false && "this kit has no such tutorial value");
  }
  // Called when a Channel ability is released.
  virtual void channelEnd(AbilitySystem& sys, Player& self, int slot) {
    (void)sys;
    (void)self;
    (void)slot;
  }
  virtual void tick(AbilitySystem& sys, Player& self, float dtMs) {
    (void)sys;
    (void)self;
    (void)dtMs;
  }
  // False refuses a press that has nothing to act on (no target in reach),
  // so the ability is not spent. May show the player why. Tap and Charge.
  virtual bool canCast(AbilitySystem& sys, const Player& self, int slot) {
    (void)sys;
    (void)self;
    (void)slot;
    return true;
  }
  // A press made up to this long before the ability is ready is kept and
  // goes off the moment it can (0: it is dropped). Tap abilities on the
  // global cooldown only.
  virtual float pressBufferMs() const { return 0.0f; }
  // Where a targeted ability is aimed: the kit sets the point (its target)
  // and returns true, and the cast faces it instead of the cursor.
  virtual bool aimAtTarget(AbilitySystem& sys, const Player& self, int slot,
                           float& x, float& y) {
    (void)sys;
    (void)self;
    (void)slot;
    (void)x;
    (void)y;
    return false;
  }
  // Lets an ability be pressed again while on cooldown (recasts/toggles).
  virtual bool canRecast(const Player& self, int slot) const {
    (void)self;
    (void)slot;
    return false;
  }
  virtual void onDealDamage(AbilitySystem& sys, Player& self, Enemy& enemy,
                            float damage, uint32_t flags) {
    (void)sys;
    (void)self;
    (void)enemy;
    (void)damage;
    (void)flags;
  }
  // Observe a direct hero hit, enemy attack, or non-echo heal on the crew.
  virtual void onEnemyHit(AbilitySystem&, Player&, Player&, Enemy&, float) {}
  virtual float onAllyAttacked(AbilitySystem&, Player&, Player&, Enemy&,
                               float damage) {
    return damage;
  }
  virtual void onAllyHealed(AbilitySystem&, Player&, Player&, float) {}
  // Return the damage that should actually be applied.
  virtual float onTakeDamage(AbilitySystem& sys, Player& self, float damage,
                             uint32_t sourceEnemyId) {
    (void)sys;
    (void)self;
    (void)sourceEnemyId;
    return damage;
  }
  // Return true if the kit prevented the death.
  virtual bool onLethal(AbilitySystem& sys, Player& self) {
    (void)sys;
    (void)self;
    return false;
  }
  // A crewmate is about to die and their own kit did not stop it. Return
  // true (with their health set) if this kit did: Valthor's Spare. Asked of
  // every hero, alive or not.
  virtual bool onAllyLethal(AbilitySystem& sys, Player& self, Player& ally) {
    (void)sys;
    (void)self;
    (void)ally;
    return false;
  }
  virtual void onEnemyDiedNearby(AbilitySystem& sys, Player& self,
                                 const Enemy& enemy) {
    (void)sys;
    (void)self;
    (void)enemy;
  }
  virtual void onHealDone(AbilitySystem& sys, Player& self, Player& target,
                          float amount) {
    (void)sys;
    (void)self;
    (void)target;
    (void)amount;
  }
  // A creature near `self` lost Guard that prevented `prevented` damage.
  virtual void onGuardLostNearby(AbilitySystem& sys, Player& self,
                                 bool targetIsEnemy, uint32_t targetId,
                                 float prevented) {
    (void)sys;
    (void)self;
    (void)targetIsEnemy;
    (void)targetId;
    (void)prevented;
  }
  // An enemy is dying and its effects are still on it (Judas's Inherit reads
  // what wounds it carried). Called for every hero, before the hooks below.
  virtual void onEnemyDying(AbilitySystem& sys, Player& self,
                            const Enemy& enemy) {
    (void)sys;
    (void)self;
    (void)enemy;
  }
  // Any enemy died, anywhere on the map (onEnemyDiedNearby is only for
  // players close by). Called once per living or dead player with this kit.
  virtual void onEnemyDiedAnywhere(AbilitySystem& sys, Player& self,
                                   const Enemy& enemy) {
    (void)sys;
    (void)self;
    (void)enemy;
  }
  // Multiplier on all damage the player deals (1 = none). Jeff's Resonance.
  virtual float damageDealtMultiplier(AbilitySystem& sys,
                                      const Player& self) {
    (void)sys;
    (void)self;
    return 1.0f;
  }
  // Extra movement speed multiplier from the kit (1 = none).
  virtual float speedMultiplier(const Player& self) const {
    (void)self;
    return 1.0f;
  }
  // Attack speed the kit grants outside Haste (Volgore's passive): a melee
  // hit's hitstop is divided by it, as by Haste.
  virtual float hitStopSpeed(const Player& self) const {
    (void)self;
    return 1.0f;
  }
  // A kit's own hitstop for its hit, given the engine's (by power).
  virtual float hitStopMs(const Player& self, float ms) const {
    (void)self;
    return ms;
  }
  virtual void onRoundStart(Player& self) { (void)self; }
  // Sim only: ms left of this hero's lasting heal on an ally (Isaac's
  // Mending light), for death recaps.
  virtual float lastingHealMs(const Player& self, uint32_t allyId) {
    (void)self;
    (void)allyId;
    return 0.0f;
  }
  // Damage is about to land on a creature (an enemy, or a player other than
  // `self`). Return how much of it the creature still takes; the kit may
  // take a share itself (Nyx riding the target as a swarm).
  virtual float onCreatureDamaged(AbilitySystem& sys, Player& self,
                                  bool isEnemy, uint32_t targetId,
                                  float damage) {
    (void)sys;
    (void)self;
    (void)isEnemy;
    (void)targetId;
    return damage;
  }
  // Called after the player's core (infusion) ability is cast.
  virtual void onCoreCast(AbilityContext& ctx) { (void)ctx; }
  // Casts with a cast time (AbilityInfo::castMs): one began (the kit may
  // lock its target), or stopped before it completed.
  virtual void onCastStart(AbilitySystem& sys, Player& self, int slot) {
    (void)sys;
    (void)self;
    (void)slot;
  }
  virtual void onCastStopped(AbilitySystem& sys, Player& self, int slot) {
    (void)sys;
    (void)self;
    (void)slot;
  }
  // Haste the kit adds to its casts only (Zephyr's Static), on top of the
  // Haste effect.
  virtual int castHaste(const Player& self) const {
    (void)self;
    return 0;
  }
  // Scales one cast's time as it begins (Isaac: Devotion and Grace speed
  // Benediction). 0 or less: it lands at once, still on the global cooldown.
  virtual float castTimeScale(AbilitySystem& sys, const Player& self,
                              int slot) {
    (void)sys;
    (void)self;
    (void)slot;
    return 1.0f;
  }

  // ---- auto-attack (slot 0, for kits with Arena::hasAutoAttack) ---------
  // How long after cast(ctx, 0) the attack's hit lands: its release point.
  // Until then the swing can be cancelled (anything the kit scheduled during
  // that cast is dropped and the attack is not spent). Called right after
  // the cast, so it may depend on the form the kit chose. 0: it lands at
  // once (shots, lobs, instant swings), so there is nothing to cancel.
  virtual float attackReleaseMs(const Player& self) const {
    (void)self;
    return 0.0f;
  }
  // How long the attack takes to reach something `distance` away (a shot's
  // flight, a lob's arc). The swing aims where the target will be by then.
  virtual float attackTravelMs(float distance) const {
    (void)distance;
    return 0.0f;
  }
  // A swing was cancelled before its release: undo what cast(ctx, 0) set
  // up that should not outlive it (slows, stances).
  virtual void onAttackCancelled(AbilitySystem& sys, Player& self) {
    (void)sys;
    (void)self;
  }
  // While this swing winds up, a (classic) move order aims it instead of
  // cancelling it: the hero stays put and the direction is kept in
  // Player::swingSteerX/Y (Kade's leap, like Kalista's hop).
  virtual bool swingSteeredByMoves(const Player& self) const {
    (void)self;
    return false;
  }
  // An enemy out of the auto-attack's direct range that the kit can still
  // reach (Kade, through a chain of his mirrors): it counts as in range.
  virtual bool reachesBeyondRange(AbilitySystem& sys, const Player& self,
                                  float targetX, float targetY,
                                  float targetRadius) {
    (void)sys;
    (void)self;
    (void)targetX;
    (void)targetY;
    (void)targetRadius;
    return false;
  }
  // A deliberate LMB press for a kit with an auto-attack (the client sends
  // one only for attack-move casts, Arena::attackMoveCasts, and modern
  // controls' LMB on open ground). ctx aims at the clicked point.
  virtual void primaryPress(AbilityContext& ctx) { (void)ctx; }
  // A key typed into this hero's terminal (MILES only).
  virtual void onTerminalKey(AbilitySystem& sys, Player& self,
                             const TerminalKeyPacket& key) {
    (void)sys;
    (void)self;
    (void)key;
  }
  // While `channelSlot` is being channelled, may `slot` (0 = the
  // auto-attack, or the LMB press) still be used? Casting it is then up to
  // the kit, which ends the channel if it should.
  virtual bool castsDuringChannel(const Player& self, int channelSlot,
                                  int slot) const {
    (void)self;
    (void)channelSlot;
    (void)slot;
    return false;
  }
};

// Defined in CharacterKits.cpp. nullptr for characters without a kit.
std::unique_ptr<Kit> makeKit(uint32_t characterId);
// Wade, the Boxer (src/WadeKit.cpp, docs/design/wade-kit.md).
std::unique_ptr<Kit> makeWadeKit();
// Judas, the Fallen Ronin (src/JudasKit.cpp, docs/design/JUDAS_DOSSIER.md).
std::unique_ptr<Kit> makeJudasKit();
// Valthor, the Sovereign (src/ValthorKit.cpp, docs/design/valthor-kit.md).
std::unique_ptr<Kit> makeValthorKit();
// MILES, the Hacker (src/MilesKit.cpp, docs/design/miles-kit.md).
std::unique_ptr<Kit> makeMilesKit();

// Server-side combat: turns player input into abilities and owns the damage
// pipeline, projectiles, ground zones and timed callbacks. Kits, enemies and
// infusions all go through here so every hit obeys the same rules.
class AbilitySystem {
 public:
  // Every cast that went off, per hero and slot (GCD-only spells too, which
  // leave no cooldown behind). ArenaSim reads it to count rotations.
  std::unordered_map<uint32_t, std::array<uint32_t, Arena::SLOT_COUNT>> slotUses;
  // The ally an ability use went to (0: none, or not an ally ability), as
  // the kit reports it; set by the last fire() of each hero. For ArenaSim.
  std::unordered_map<uint32_t, uint32_t> castTarget;
  // Battle rez (a human, 2026-12-09): every Winger has one, each with its
  // own flavor; the shared rule lives here. A downed crewmate whose soul is
  // not yet spent stands up at `health` (at least 1), briefly intangible,
  // and is Soul Spent for the rest of the run. Asserts both.
  bool canBattleRez(const Player &target) const {
    return target.characterId != 0 && target.isDead() && !target.soulSpent;
  }
  void battleRez(Player &rezzer, Player &target, float health);
  void noteCastTarget(uint32_t casterId, uint32_t allyId) {
    castTarget[casterId] = allyId;
  }
  using EmitFn = std::function<void(const GameEventPacket&)>;

  AbilitySystem(std::unordered_map<uint32_t, Player>& players,
                EnemySystem* enemySystem, EffectManager* effectManager,
                const CollisionSystem* collisionSystem, float worldWidth,
                float worldHeight, EmitFn emitFn);
  ~AbilitySystem();

  // ---- lifecycle ---------------------------------------------------------
  void update(float dtMs);
  void setInput(Player& player, uint8_t buttons, float aimX, float aimY);
  // The enemy to auto-attack (0 = none) and the ControlFlags, from the same
  // input. Clearing or changing the target before a swing releases cancels
  // that swing.
  void setAttackOrder(Player& player, uint32_t targetId, uint8_t controlFlags);
  // Cancel the swing in progress if it has not released yet (a move order
  // in classic controls). Returns true if there was one to cancel.
  bool cancelSwing(Player& player);
  // A classic move order arrived while a swing winds up. Returns true if
  // the swing took it as its direction (the hero must not move), false if
  // it cancelled the swing (or there was none).
  bool steerOrCancelSwing(Player& player, float dirX, float dirY);
  // A key typed into a hero's terminal (MILES).
  void terminalKey(Player& player, const TerminalKeyPacket& key);
  // A kit casts one of its slots itself (a command MILES submitted): the
  // same cast a button press makes, cooldown and event included. The kit
  // has checked that it may.
  void castFromKit(Player& player, int slot) { fire(player, slot, 0.0f); }
  // What terminals show. `to` 0: everyone, else that player only.
  using TerminalFn =
      std::function<void(uint32_t to, const std::vector<uint8_t>& packet)>;
  void setTerminalFn(TerminalFn fn) { terminalFn = std::move(fn); }
  void sendTerminal(uint32_t to, const std::vector<uint8_t>& packet) {
    if (terminalFn) terminalFn(to, packet);
  }
  // Can this hero use abilities now (not stunned, silenced or thrown, and
  // combat is on)?
  bool canUseAbilities(const Player& player) const;
  // `amount` more speed for a while (0.04 = 4%). Boosts add up to `cap`.
  void boostSpeed(Player& player, float amount, float cap, float durationMs);
  // Apply kit stats (health, speed) after a character is chosen.
  void applyKitStats(Player& player);
  // Clear cooldowns / transient state at the start of a round.
  void resetPlayerForRound(Player& player);
  // Remove projectiles, zones and pending timers (round end).
  void clearTransient();
  void onEnemyDied(const Enemy& enemy, uint32_t killerId);
  // Give each kit its say on any player who died outside the damage
  // pipeline since the last tick (damage over time, zone damage), before
  // anything else judges them dead. Call before the match rules run.
  void settleDeaths();
  // When false, players cannot use abilities (lobby / intermission / end).
  // ArenaSim can isolate the contribution of player-sourced healing.
  void setPlayerHealingEnabled(bool enabled) { playerHealingEnabled = enabled; }
  // Damage prevented scoring (Arena::Tuning::PREVENTED_SHARE, SAVE_SCORE);
  // ArenaSim overrides them to compare weights.
  void setPreventedScoring(float share, int saveScore,
                           float controlShare = Arena::Tuning::CONTROL_SHARE) {
    preventedShare = share;
    savePoints = saveScore;
    controlShare_ = controlShare;
  }
  float controlShare() const { return controlShare_; }
  void setCombatEnabled(bool enabled) { combatEnabled = enabled; }
  // Night: the crew is camped and nobody walks (speedMult 0, which client
  // prediction also uses).
  void setMovementLocked(bool locked) { movementLocked = locked; }

  // ---- damage pipeline ---------------------------------------------------
  // All return the amount actually applied.
  float damageEnemy(uint32_t attackerId, Enemy& enemy, float amount,
                    uint32_t flags = DamageFlag::None);
  // A hit that deals no damage (a Winger's or Playmaker's base kit):
  // on-hit infusions still fire, so their damage comes from infusions only.
  void touchEnemy(uint32_t attackerId, Enemy& enemy,
                  uint32_t flags = DamageFlag::None);
  // Damage each enemy kind has dealt to the crew, before shields (ArenaSim).
  float crewDamageBy(Arena::EnemyKind kind) const {
    return crewDamageByKind[static_cast<int>(kind)];
  }
  float damagePlayer(Player& player, float amount, uint32_t sourceEnemyId,
                     uint32_t flags = DamageFlag::None);
  // The hero's archetype right now (Fagan's relic can change it).
  bool isArchetype(const Player& player, Arena::Archetype role) const;
  // ArenaSim: extra damage Strikers dealt through openings.
  float openingDamage = 0.0f;
  // healerId == 0 for environment heals. `isEcho`: this heal is part of
  // another passed on (Isaac's Blessing); clients mark it with a sparkle.
  float healPlayer(uint32_t healerId, Player& target, float amount,
                   bool allowEcho = true, bool isEcho = false);
  // durationMs < 0 uses the effect's base duration.
  void applyToEnemy(Enemy& enemy, EffectType type, int stacks,
                    uint32_t sourceId, float durationMs = -1.0f);
  // refresh = false: stacks added to an existing instance keep its timer.
  void applyToPlayer(Player& player, EffectType type, int stacks,
                     uint32_t sourceId, float durationMs = -1.0f,
                     bool refresh = true);
  void grantShield(Player& player, float amount, float durationMs);
  // How a hero kept enemy damage off a crewmate (ArenaSim breaks it down).
  enum class Prevent : uint8_t {
    Guard,      // their Guard stack soaked it
    Fortified,  // their Fortified took the edge off
    Shield,     // their shield absorbed it
    Intercept,  // they stepped in or redirected it (onAllyAttacked)
    Share,      // they took a share of it (onCreatureDamaged)
    Cleanse,    // they removed an enemy's Wound or Poison before it ticked
    Taunt,      // it hit them instead: the enemy was held by their taunt
    Kite,       // the crewmate outran a telegraphed hit on their Haste
    // Crowd control (EnemySystem::creditControl): hits an enemy would have
    // landed on a crewmate while the hero held it.
    Stun,       // Stunned or Grappled
    Root,       // Snared, about to reach a crewmate
    Slow,       // Slowed on the way to a crewmate (the share it lost)
    Shove,      // knocked back, pulled or up in the air
    Interrupt,  // a cast that was stopped
    Count
  };
  // Score `amount` of enemy damage kept off `target` for hero `preventerId`
  // (ignored unless that is a hero). Returns the points given.
  float creditPrevented(uint32_t preventerId, const Player& target,
                        float amount, Prevent kind);
  // Call before removing `type` from player `targetId`: if it is an
  // enemy's Wound or Poison, the damage it had left scores for healerId.
  // stacks < 0: all of them.
  // An enemy's telegraphed hit aimed at `target` landed on nothing of
  // theirs: if they carry another hero's Haste, that hero gets the dodge.
  void creditDodge(const Player& target, float damage);
  void creditCleanse(uint32_t healerId, uint32_t targetId, EffectType type,
                     int stacks = -1);
  // Hitstop length for a melee hit of `power` damage by an attacker with
  // `hasteStacks` Haste (Arena::Tuning::HITSTOP_*).
  static float hitStopMsFor(float power, int hasteStacks);
  // Hold the attacker's swing and the target for a melee hit. Called by
  // damageEnemy for every Melee hit that is not a proc or damage over time.
  // Returns the attacker's hold in ms.
  float hitStop(Player& attacker, Enemy& target, float power);
  // The attacker's hold for a hit of `power`: Haste and the kit's own
  // attack speed (Kit::hitStopSpeed) shorten it.
  float attackerHitStopMs(Player& attacker, float power);
  // The same for a set time: a kit's own big moment.
  void holdHit(Player& attacker, Enemy& target, float ms, bool struck = true);
  // Only the target holds: something thrown stopped on it (Mina's ball), and
  // whoever threw it moves on.
  void holdTarget(const Player &attacker, Enemy &target, float ms);

  // ---- effect verbs ------------------------------------------------------
  // The effect manipulations builds are made of. Each one also sends an
  // EffectVerb event so clients can show the moment. Return values are the
  // number of stacks or targets affected.
  //
  // Multiply the stacks of `type` on a target (capped at its max).
  int amplifyEffect(uint32_t targetId, bool isEnemy, EffectType type,
                    float factor);
  // Copy `type` from an enemy to every other enemy within radius, each
  // getting `fraction` of its stacks (at least 1).
  int spreadEffect(Enemy& from, EffectType type, float radius,
                   float fraction = 1.0f);
  // The same for a player's buff, to living allies within radius.
  int spreadEffectToAllies(Player& from, EffectType type, float radius,
                           float fraction = 1.0f);
  // Consume every stack of `type` on an enemy: a blast around it whose
  // damage and size grow with the stacks consumed.
  int detonateEffect(uint32_t attackerId, Enemy& on, EffectType type,
                     float damagePerStack);
  // Flip every buff that has a mirrored debuff into that debuff, keeping
  // stacks (Empowered x5 -> Weakened x5).
  int corruptBuffs(uint32_t sourceId, uint32_t targetId, bool isEnemy,
                   bool allowDamage = true);
  // The reverse: debuffs into their mirrored buffs (Poison -> Mend).
  int purifyDebuffs(uint32_t sourceId, uint32_t targetId, bool isEnemy);
  // A cast in progress lands now, as if its time were up (Isaac's Answered
  // Prayer). Nothing if the player is not casting.
  void finishCastNow(Player& player);
  // Why a cast ended without landing.
  enum CastStop {
    STOP_MOVED,     // the hero moved
    STOP_CONTROL,   // stunned, grappled or confused
    STOP_SILENCED,  // silenced
    STOP_FORCED,    // moved by a dash, an ally or the game
    STOP_DIED,      // died
    STOP_FIZZLED,   // its target was gone, or the mana spent, when it ended
    STOP_OTHER,     // combat switched off
    CAST_STOP_KINDS
  };
  static const char* castStopName(int reason);
  // What Weakened took off an enemy's blow, captured when the blow (or the
  // shot) was made, so the hit credits it even if it lands later.
  struct HitNote {
    uint32_t enemyId = 0;
    uint32_t weakBy = 0;  // who put Weakened on it (0: no one)
    int weakSlot = -1;
    float weakFactor = 0.0f;  // the damage it would have done, over what it
                              // does, minus one
  };
  HitNote hitNoteFor(const Enemy& enemy) const;
  // Combat rolls (crits) from this seed on.
  void reseed(uint32_t seed) { rng.seed(seed); }
  // A shield was raised on `player` from `before`: the part it added is
  // the acting hero's (metrics). Call after any change to Player::shield.
  void creditShield(Player& player, float before);
  // Holds a HitNote for the next damagePlayer from that enemy.
  class HitScope {
   public:
    HitScope(AbilitySystem& sys, const HitNote& note)
        : sys(sys), saved(sys.pendingHit) {
      sys.pendingHit = note;
    }
    ~HitScope() { sys.pendingHit = saved; }
    HitScope(const HitScope&) = delete;
    HitScope& operator=(const HitScope&) = delete;

   private:
    AbilitySystem& sys;
    HitNote saved;
  };
  // A new move order mid-cast (ServerGameState): the cast stops.
  void cancelCastByMove(Player& player);
  // A cast in progress ends without landing, moved by the game (the kit
  // hears of it, as for any stop). Nothing if the player is not casting.
  void cancelCastForced(Player& player);
  // Every cast that ended without landing, for the metrics: the hero, the
  // slot, why, and who did it (the enemy or hero whose control or push
  // stopped it; 0 if none).
  std::function<void(uint32_t playerId, int slot, int reason, uint32_t by)>
      castStopSink;
  // Every hit on an enemy the ledger books, for the sim's hit log: the
  // hero, the ledger bucket it went to, the enemy, the damage booked (never
  // past its last health) and the hit's full size.
  std::function<void(uint32_t playerId, int bucket, uint32_t enemyId,
                     float applied, float full)>
      hitSink;
  // A kit's state with an outcome, for the sim's timeline: opened when it
  // starts (Answered Prayer armed), closed with how it ended ("saved",
  // "not needed: the heal landed", "cast stopped"). Only while someone
  // listens (the sim's metrics).
  std::function<void(uint32_t playerId, int slot, bool open,
                     const std::string& detail)>
      kitSpanSink;
  void kitSpan(uint32_t playerId, int slot, bool open,
               const std::string& detail = "") {
    if (kitSpanSink) kitSpanSink(playerId, slot, open, detail);
  }
  // Apply with a visible source (a bolt from the caster to the target).
  void applyFrom(const Player& caster, Enemy& enemy, EffectType type,
                 int stacks);
  void applyFrom(const Player& caster, Player& ally, EffectType type,
                 int stacks);

  // ---- motion ------------------------------------------------------------
  void dashPlayer(Player& player, float dirX, float dirY, float distance,
                  float durationMs, bool ghost);
  void blinkPlayer(Player& player, float x, float y);
  void knockbackEnemy(Enemy& enemy, float fromX, float fromY, float distance);
  // Throw an enemy into the air for durationMs: it cannot act until it lands.
  // Brutes stay up for less, the boss for much less.
  void knockUpEnemy(Enemy& enemy, float durationMs);
  // A Defender's taunt (#106): the enemy fights this hero for durationMs,
  // whatever its threat table says.
  void tauntEnemy(uint32_t playerId, Enemy& enemy, float durationMs);
  void pullEnemy(Enemy& enemy, float toX, float toY, float maxDistance,
                 float stopShort);

  // ---- poise (docs/design/ZEPHYR_KIT.md) -----------------------------------
  // Add poise to an enemy. A full bar breaks it: its cast or windup is
  // interrupted, it is Stunned and Off Balance (takes more damage), then
  // Silenced once the Stun ends; a boss or the Behemoth is only interrupted
  // and Off Balance. Its poise starts again from 0 at once. `store`: half of
  // it also goes into a Storm Cell on it (an eruption's own poise does not).
  // Returns true if it broke.
  bool addPoise(uint32_t attackerId, Enemy& enemy, float amount,
                bool store = true);
  // ArenaSim / tests: breaks so far, per hero.
  const std::unordered_map<uint32_t, int>& breaks() const { return breakTally; }

  // ---- queries -----------------------------------------------------------
  // Callbacks may damage or kill; iteration is over a snapshot of ids.
  void enemiesInCircle(float x, float y, float radius,
                       const std::function<void(Enemy&)>& fn);
  // By distance on the screen, for picking a target or touching a body:
  // nothing is drawn on the ground for it.
  void enemiesNear(float x, float y, float radius,
                   const std::function<void(Enemy&)>& fn);
  void enemiesInCone(float x, float y, float dirX, float dirY, float range,
                     float halfAngleDeg,
                     const std::function<void(Enemy&)>& fn);
  void enemiesInLine(float x0, float y0, float x1, float y1, float halfWidth,
                     const std::function<void(Enemy&)>& fn);
  void playersInCircle(float x, float y, float radius,
                       const std::function<void(Player&)>& fn);
  void playersInCone(float x, float y, float dirX, float dirY, float range,
                     float halfAngleDeg,
                     const std::function<void(Player&)>& fn);
  // Living ally closest to (x, y) within maxDistance.
  Player* nearestAlly(const Player& self, float x, float y, float maxDistance,
                      bool includeSelf);
  Enemy* nearestEnemy(float x, float y, float maxDistance);
  Player* findPlayer(uint32_t playerId);
  Enemy* findEnemy(uint32_t enemyId);
  int countEnemies(float x, float y, float radius,
                   const std::function<bool(const Enemy&)>& predicate);

  // ---- spawned things ----------------------------------------------------
  struct Projectile {
    uint32_t id = 0;
    bool fromEnemy = false;
    uint32_t ownerId = 0;
    float x = 0, y = 0, vx = 0, vy = 0;
    float radius = 10.0f;
    float lifeMs = 1000.0f;
    bool pierce = false;
    VfxTheme theme = VfxTheme::Neutral;
    uint8_t sprite = 0;  // 0 orb, 1 crescent, 2 can, 3 ball
    uint32_t playCast = 0;  // set at spawn: the owner's ability use (#120)
    int playSlot = -1;      // and its slot (the sim's ledger)
    std::function<void(Projectile&, Enemy&)> onHitEnemy;
    std::function<void(Projectile&, Player&)> onHitPlayer;
    std::function<void(Projectile&)> onEnd;  // expiry or first non-pierce hit
    std::vector<uint32_t> alreadyHit;
    uint32_t lastMirror = 0;  // the mirror it last left (Kade)
  };

  struct Zone {
    uint32_t id = 0;
    bool fromEnemy = false;
    uint32_t ownerId = 0;
    float x = 0, y = 0;
    float radius = 80.0f;
    float lifeMs = 3000.0f;
    float tickMs = 500.0f;
    float tickTimer = 0.0f;
    VfxTheme theme = VfxTheme::Neutral;
    uint8_t variant = 0;  // 0 cloud, 1 pool, 2 domain ring, 3 Kade's mirror
    float dirX = 0.0f, dirY = 0.0f;  // which way it faces (mirrors)
    uint32_t playCast = 0;  // set at spawn: the owner's ability use (#120)
    int playSlot = -1;      // and its slot (the sim's ledger)
    // An enemy's zone: what it is called, for the sim's avoidable damage,
    // and the HealthLedger danger it was noted as (set at spawn).
    const char* dangerName = nullptr;
    uint32_t dangerId = 0;
    std::function<void(Zone&, Enemy&)> onEnemyTick;
    std::function<void(Zone&, Player&)> onPlayerTick;
    std::function<void(Zone&)> onEnd;
  };

  uint32_t spawnProjectile(Projectile spec);
  // Cuts enemy shots out of the air: every one within `radius` of (x, y) and
  // inside the arc on the ground (Ground::inCone). They
  // do not go off. Returns how many. Not from inside a projectile's callback.
  int destroyEnemyProjectiles(float x, float y, float radius, float dirX,
                              float dirY, float halfAngleDeg);
  uint32_t spawnZone(Zone spec);
  // A live zone by id (null once it has ended or is ending).
  const Zone* findZone(uint32_t zoneId) const;
  const std::vector<Zone>& allZones() const { return zones; }
  const std::vector<Projectile>& allProjectiles() const { return projectiles; }
  // End a zone on the next tick (its onEnd runs and clients are told).
  void endZone(uint32_t zoneId);
  void schedule(float delayMs, std::function<void()> fn);

  // ---- VFX (broadcast to clients) ----------------------------------------
  void emit(const GameEventPacket& packet);
  // The combat log (hits on heroes, for the log and the death recap).
  using CombatLogFn = std::function<void(const CombatLogPacket&)>;
  void setCombatLogFn(CombatLogFn fn) { combatLogFn = std::move(fn); }
  void logHeroDamage(const Player& player, float total, uint32_t sourceEnemyId,
                     uint32_t flags);
  // ownerId: the player swinging, so the trail holds with their hitstop.
  // reverse: the trail sweeps from the swinger's right to their left.
  // chain: Volgore's thrown chain (clients draw the hook at the trail's
  // head and links back to his fist).
  void fxSlash(float x, float y, float dirX, float dirY, float radius,
               float arcDeg, VfxTheme theme, uint32_t ownerId = 0,
               bool reverse = false, bool chain = false);
  void fxCone(float x, float y, float dirX, float dirY, float radius,
              float arcDeg, VfxTheme theme, uint32_t ownerId = 0,
              uint8_t moment = 0);
  // `ownerId` and `moment` (the kit's own list, like Arena::WadeMoment) let
  // the client draw this in the hero's own style.
  void fxBurst(float x, float y, float radius, VfxTheme theme,
               uint32_t ownerId = 0, uint8_t moment = 0);
  void fxRing(float x, float y, float radius, VfxTheme theme,
              uint32_t ownerId = 0, uint8_t moment = 0);
  // A moment of Mina's (Arena::MinaMoment), sent as a Burst she owns.
  void fxMina(uint32_t minaId, Arena::MinaMoment moment, float x, float y,
              float radius, float heat, float fromX, float fromY,
              bool primed = false);
  // A molten, bloody shockwave rolling forward over the ground in a strip
  // (Volgore's landings): from (x, y) along (dirX, dirY) for `length`,
  // halfWidth each side, drawn for durationMs. A Ring with param 1.
  void fxShockwave(float x, float y, float dirX, float dirY, float length,
                   float halfWidth, float durationMs);
  void fxBeam(float x0, float y0, float x1, float y1, float width,
              float durationMs, VfxTheme theme);
  void fxLob(float x0, float y0, float x1, float y1, float radius,
             float flightMs, VfxTheme theme, uint8_t sprite);
  void fxTelegraphCircle(float x, float y, float radius, float durationMs,
                         VfxTheme theme = VfxTheme::Danger);
  void fxTelegraphCone(float x, float y, float dirX, float dirY, float radius,
                       float halfAngleDeg, float durationMs,
                       uint32_t ownerId = 0, uint8_t moment = 0);
  void fxDashTrail(float x0, float y0, float x1, float y1, VfxTheme theme,
                   uint32_t ownerId = 0);
  void fxTether(float x0, float y0, float x1, float y1, float durationMs,
                VfxTheme theme);
  // by: who applied it, on: who it landed on (players; 0 for an enemy).
  // The client shows the word only to those two.
  void fxEffectText(float x, float y, EffectType type, uint32_t by,
                    uint32_t on);
  void fxEffectVerb(EffectVerb verb, EffectType type, uint32_t targetId,
                    bool isEnemy, float x, float y, float before, float after,
                    uint32_t extraId = 0, float x2 = 0.0f, float y2 = 0.0f);
  void fxAnnounce(Announcement announcement);

  // ---- misc --------------------------------------------------------------
  EffectManager& effects() { return *effectManager; }
  EnemySystem& enemySystem() { return *enemies; }
  std::unordered_map<uint32_t, Player>& allPlayers() { return players; }
  Kit* kitFor(const Player& player);
  float nowMs() const { return timeMs; }
  float random01();
  float randomRange(float lo, float hi);
  // Clamp a point to the playable diamond.
  void clampToWorld(float& x, float& y) const;
  // The map's solid shapes and terrain (null in tests without a map).
  const CollisionSystem* collisionSystem() const { return collision; }
  bool isTargetable(const Player& player) const;
  // How much threat this hero makes per point of damage (issue #106).
  float threatMultiplier(const Player& player) const;
  // Overmind (#112): the last link group handed out, and whether a debuff
  // is being shared across a link right now.
  uint32_t overmindGroup = 0;
  bool overmindSharing = false;

  // ---- setup credit and plays (#120) -------------------------------------
  // The player whose action is running (0 = none) and which of their
  // ability uses it is. Timers, projectiles and zones carry it on, so a
  // shove from a delayed hit is still credited to its maker.
  struct Actor {
    uint32_t playerId = 0;
    uint32_t cast = 0;
    int slot = -1;  // the ability slot that acted (-1: not an ability)
  };
  const Actor& actor() const { return acting; }
  // `playerId` controlled or moved `enemy`. Only Playmakers earn credit.
  void noteSetup(uint32_t playerId, Enemy& enemy);
  // The acting player moved `enemy` (shove, knock-up, pull, throw).
  // Also fires the actor's on-displace talents (Setup, Gather).
  void noteDisplaced(Enemy& enemy);

  // Running totals per player for ArenaSim's balance table (issue #113).
  // Never reset by the game: the sim reads them at the end of a run.
  struct Tally {
    // Damage dealt to enemies, per kind, after their armour.
    float damageDealt[static_cast<int>(Arena::EnemyKind::Count)] = {};
    float healingGiven = 0.0f;  // applied to other players
    float selfHealing = 0.0f;   // applied to yourself
    float setupDamage = 0.0f;   // crew damage credited to you (#120)
    int plays = 0;              // plays made (#120)
    int playCaught = 0;         // enemies caught across those plays
    // Enemy damage kept off crewmates / off yourself, by how, the points it
    // earned (after the cap), and saves.
    float prevented[static_cast<int>(Prevent::Count)] = {};
    float preventedSelf = 0.0f;
    float preventedPoints = 0.0f;
    float preventedCapped = 0.0f;  // points the window cap held back
    int saves = 0;
  };
  const std::unordered_map<uint32_t, Tally>& tallies() const {
    return tally;
  }
  // Each role's moment this run, for the run recap. Cleared when a run
  // starts (the tallies above are not).
  const RunRecap::Moments& roleMoments() const { return roleLog; }
  void clearRoleMoments() { roleLog.reset(); }

  // What a hero's damage gained from someone's multiplier, for the ledger.
  enum AmpKind {
    AMP_EMPOWERED,    // Empowered on the attacker
    AMP_VULNERABLE,   // Vulnerable on the enemy
    AMP_EXPOSE,       // an Expose stack spent
    AMP_OPENING,      // a Striker into a stunned, grappled or airborne enemy
    AMP_OFF_BALANCE,  // a poise break left it Off Balance
    AMP_KIT,          // the attacker's own kit multiplier
    AMP_INFUSION,     // the attacker's infusions
    AMP_SHARPENED,    // Sharpened (crits), at its expected value
    AMP_KINDS
  };
  // What kept damage off a hero.
  enum MitigationKind {
    MIT_KIT,          // the victim's own kit (onTakeDamage)
    MIT_PLATE,        // Defender plate
    MIT_DODGE,        // intangible
    MIT_GUARD,        // a hero's guard (onAllyAttacked)
    MIT_SHARED,       // damage taken on by another hero (onCreatureDamaged)
    MIT_GUARD_FX,     // a Guard stack spent
    MIT_FORTIFIED,    // Fortified
    MIT_WEAKENED,     // Weakened on the enemy that hit
    MIT_WINDED,       // the enemy was Winded (poise)
    MIT_INFUSION,     // the victim's infusions
    MIT_SHIELD,       // a shield absorbed it
    MIT_CHEAT_DEATH,  // a kit kept the hero up through a killing blow
    MIT_KINDS
  };
  static const char* ampKindName(int kind);
  static const char* mitigationKindName(int kind);
  // The combat ledger: what each hero's every ability did, for headless
  // runs to judge play and difficulty (ArenaSim --instance). Bucket OTHER
  // holds what no ability slot owns: passives, guards, reactions to hits.
  // Never reset by the game; a reader takes differences.
  struct Ledger {
    static constexpr int OTHER = Arena::SLOT_COUNT;
    // What a poise break did: its stun, silence, interrupt and Off Balance.
    static constexpr int BREAK = Arena::SLOT_COUNT + 1;
    static constexpr int N = Arena::SLOT_COUNT + 2;
    float damage[N] = {};      // dealt to enemies, after their armour
    float intoOpening[N] = {}; // of that, into a stunned, airborne,
                               // grappled or Off Balance enemy
    float heal[N] = {};        // health restored to anyone
    float overheal[N] = {};    // healing that found no missing health
    float healEaten[N] = {};   // healing eaten by a heal absorb
    float prevented[N] = {};   // damage kept off allies: shields given,
                               // guards (OTHER); not self-defence
    float poise[N] = {};
    float threat[N] = {};      // threat generated (damage, heals, taunts)
    int breaks[N] = {};        // poise breaks
    // Enemies hit, and the ticks with a hit: hits / hitTicks is how many a
    // hit of that button lands on (an AoE into a gathered pack is high).
    int hits[N] = {};
    int hitTicks[N] = {};
    float lastHitMs[N] = {};   // the tick of the last hit (timeMs + 1)
    int kicksHard[N] = {};     // casts stopped with a lockout (kick, break)
    int kicksSoft[N] = {};     // casts stopped without one (stun, knock)
    int castsLanded[N] = {};   // casts (with a cast time) that finished
    int castStops[N][CAST_STOP_KINDS] = {};  // casts that did not, by why
    float damageToMob[Arena::INSTANCE_MOB_COUNT] = {};  // by InstanceMob
    float taken = 0.0f;        // damage taken, after everything
    float selfPrevented = 0.0f;  // own defences (onTakeDamage, plate)
    float shieldedOnMe = 0.0f;   // absorbed by shields on this hero
    // Damage amps: extra damage this hero's buttons added to anyone's hits
    // (own included), split across every multiplier by its log share.
    float amp[N] = {};
    float ampByKind[AMP_KINDS] = {};
    float ampToAllies = 0.0f;  // of amp, onto other heroes' hits
    float ampReceived = 0.0f;  // extra in this hero's hits from others
    // Mitigation this hero's buttons gave (own included), and what came at
    // this hero: rawIn before every reduction, and what each kind kept off.
    float mitigated[N] = {};
    float mitigatedForAllies = 0.0f;
    float rawIn = 0.0f;
    float mitigatedOnMe[MIT_KINDS] = {};
    // What made damage on this hero bigger (Vulnerable, Expose, a kit or
    // infusion), and what went past their last health. The ledger
    // balances: rawIn + ampOnMe = taken + overkill + sum of mitigatedOnMe.
    float ampOnMe = 0.0f;
    float overkill = 0.0f;
    // A kit's own counts and seconds, by name ("big.heads", "ball.out"):
    // what only the kit can see (how a Heat point was made, where the ball
    // was). Running totals; readers take differences.
    std::map<std::string, float> kit;
  };
  // A kit's words on the press it just made ("Big One, Perfect, Heat 6"),
  // for the sim's timeline. Kept only while someone reads them
  // (keepPressNotes, the sim's metrics); takePressNote reads one once.
  bool keepPressNotes = false;
  void pressNote(uint32_t playerId, int slot, std::string text) {
    if (keepPressNotes)
      pressNotes[(static_cast<uint64_t>(playerId) << 8) |
                 static_cast<uint8_t>(slot)] = std::move(text);
  }
  std::string takePressNote(uint32_t playerId, int slot) {
    auto it = pressNotes.find((static_cast<uint64_t>(playerId) << 8) |
                              static_cast<uint8_t>(slot));
    if (it == pressNotes.end()) return "";
    std::string out = std::move(it->second);
    pressNotes.erase(it);
    return out;
  }
  // Books one of a kit's own counts (or seconds) to its hero's ledger.
  void kitNote(uint32_t playerId, const std::string& key, float amount = 1.0f) {
    ledger[playerId].kit[key] += amount;
  }
  const std::unordered_map<uint32_t, Ledger>& ledgers() const {
    return ledger;
  }
  // Credits what a kit does on its own clock (a delayed burst) to the
  // button that set it up, for the ledger. Only while the kit's own hero
  // is acting; otherwise it stays with whoever is.
  class CreditSlot {
   public:
    CreditSlot(AbilitySystem& sys, uint32_t playerId, int slot)
        : sys(sys), saved(sys.acting.slot) {
      if (sys.acting.playerId == playerId) sys.acting.slot = slot;
    }
    ~CreditSlot() { sys.acting.slot = saved; }
    CreditSlot(const CreditSlot&) = delete;
    CreditSlot& operator=(const CreditSlot&) = delete;

   private:
    AbilitySystem& sys;
    int saved;
  };
  // A kit's guard (onAllyAttacked, onCreatureDamaged) names the button
  // that took damage off an ally, for the ledger; unnamed is OTHER.
  void noteGuardSlot(int slot) { guardNote = slot; }
  // A cast was stopped (EnemySystem): hard with a lockout.
  void noteInterrupt(uint32_t byPlayerId, bool hard);
  // A cast stopped by a stun, grab or knock (no lockout): credited to the
  // control's source, else to whoever hit it last.
  void noteSoftInterrupt(const Enemy& enemy);
  // Threat an enemy took toward `playerId` (EnemySystem).
  void noteThreat(uint32_t playerId, float amount);

 private:
  // ArenaSim's health ledger: what damagePlayer took, and why.
  void recordLoss(const Player& player, float lost, uint32_t sourceEnemyId,
                  uint32_t flags);
  float crewDamageByKind[static_cast<int>(Arena::EnemyKind::Count)] = {};
  std::unordered_map<uint32_t, Tally> tally;
  std::unordered_map<uint64_t, std::string> pressNotes;
  std::unordered_map<uint32_t, Ledger> ledger;
  int guardNote = -1;
  HitNote pendingHit;
  void noteMitigation(uint32_t victimId, uint32_t giverId, int slot, int kind,
                      float amount);
  // The ledger bucket for what `playerId` is doing now.
  int ledgerSlot(uint32_t playerId) const {
    return acting.playerId == playerId && acting.slot >= 0 ? acting.slot
                                                           : Ledger::OTHER;
  }
  std::unordered_map<uint32_t, Player>& players;
  EnemySystem* enemies;
  EffectManager* effectManager;
  const CollisionSystem* collision;
  float worldWidth, worldHeight;
  EmitFn emitFn;
  CombatLogFn combatLogFn;
  TerminalFn terminalFn;
  bool playerHealingEnabled = true;
  bool combatEnabled = true;
  bool movementLocked = false;

  float timeMs = 0.0f;
  uint32_t nextSpawnId = 1;
  std::vector<Projectile> projectiles;
  std::vector<Zone> zones;
  struct Timer {
    float atMs;
    std::function<void()> fn;
    // The auto-attack swing that scheduled it (0 = none): dropped if that
    // swing is cancelled before its release.
    uint32_t swingId = 0;
    Actor actor;  // who scheduled it (#120)
  };
  // While a kit casts an auto-attack, that swing's id: timers scheduled
  // meanwhile belong to it.
  uint32_t schedulingSwing = 0;
  uint32_t nextSwingId = 1;
  std::vector<Timer> timers;
  Actor acting;
  struct Play {
    uint32_t playerId = 0;
    uint32_t cast = 0;
    float endsMs = 0.0f;
    float x = 0.0f, y = 0.0f;  // where it started
    std::vector<uint32_t> caught;
    float crewDamage = 0.0f;
    int kills = 0;
  };
  std::vector<Play> plays;
  void updatePlays();
  // Role moments (Arena::Tuning::ROLE_*): the fight under way, and what
  // each hero had dealt when it started.
  struct Fight {
    bool on = false;
    float quietMs = 0.0f;
    float startMs = 0.0f;
    bool burstDone = false, pullDone = false;
    std::unordered_map<uint32_t, float> dealtAtStart;
  };
  Fight fight;
  RunRecap::Moments roleLog;
  void updateRoleMoments(float dtMs);
  void emitRoleMoment(uint8_t kind, const Player& hero, uint32_t allyId,
                      float value, float value2);
  float dealtTotal(uint32_t playerId) const;
  // Crew damage `applied` to `enemy` by `attacker`: setup credit to its
  // Playmaker, and to any play it was caught in.
  void creditSetup(const Player& attacker, const Enemy& enemy, float applied);
  std::unordered_map<uint32_t, std::unique_ptr<Kit>> kits;
  std::mt19937 rng{20240107};

  void updatePlayer(Player& player, float dtMs);
  void settleDeath(Player& player);
  // Another hero's kit stops this death (Kit::onAllyLethal).
  bool savedByCrew(Player& player);
  // actionDtMs is dtMs less any hitstop: channels keep that rhythm.
  void updateAbilityInput(Player& player, float dtMs, float actionDtMs);
  // fromCast: the end of a cast (AbilityInfo::castMs), whose start already
  // took the global cooldown.
  void fire(Player& player, int slot, float charge, bool fromCast = false);
  // Casts with a cast time. Start one (the press), run it (true while it is
  // still going), or stop it (nothing is spent).
  void startCast(Player& player, int slot, const Arena::AbilityInfo& ability);
  void updateCast(Player& player, float actionDtMs, bool canAct);
  void stopCast(Player& player, int reason, uint32_t by = 0);
  void noteCastStop(const Player& player, int slot, int reason, uint32_t by);
  void breakPoise(uint32_t attackerId, Enemy& enemy);
  // A break on an enemy still Off Balance (ZEPHYR_KIT.md, "Shatter").
  void shatter(uint32_t attackerId, Enemy &enemy);
  std::unordered_map<uint32_t, int> breakTally;
  // Slot 0 for kits with an auto-attack: start, hold or cancel the swing at
  // Player::attackTargetId.
  void updateAutoAttack(Player& player, Kit& kit, bool ready);
  // The enemy a swing would aim at, if it may: alive, visible, and in range
  // (with ATTACK_RANGE_SLACK).
  // Where the auto-attack target is, if it may be swung at. A mirror target
  // (ControlFlags::TargetMirror) is one of Kade's mirror zones.
  struct AttackTarget {
    float x = 0, y = 0, vx = 0, vy = 0, radius = 0;
    uint32_t id = 0;
  };
  bool attackableTarget(const Player& player, AttackTarget& out);
  void updateForcedMotion(Player& player, float dtMs);
  void updateProjectiles(float dtMs);
  void updateZones(float dtMs);
  void runTimers();
  AbilityContext makeContext(Player& player, float charge);
  void notifyGuardLost(bool targetIsEnemy, uint32_t targetId, float x,
                       float y, float prevented);
  // Touching the circle on the ground (Ground.h), or, for a shot in the
  // air, a round one as wide up and down as across.
  std::vector<uint32_t> enemyIdsNear(float x, float y, float radius,
                                     bool inAir = false) const;
  // Let every kit in play take its share of damage aimed at a creature.
  float shareDamage(bool isEnemy, uint32_t targetId, float damage);
  // Who took how much of the last shareDamage for a hero (for credit).
  std::vector<std::pair<uint32_t, float>> lastShares;
  float preventedShare = Arena::Tuning::PREVENTED_SHARE;
  float controlShare_ = Arena::Tuning::CONTROL_SHARE;
  int savePoints = Arena::Tuning::SAVE_SCORE;
  bool sharingDamage = false;  // no share of a share
  // Cleanse credit already given, per target and debuff (see creditCleanse).
  struct CleanseCredit {
    float untilMs = 0.0f;
    int stacks = 0;
  };
  std::unordered_map<uint64_t, CleanseCredit> cleanseCredited;
};
