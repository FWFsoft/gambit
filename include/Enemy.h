#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Animatable.h"
#include "AnimationController.h"
#include "ArenaData.h"

// Attack = winding up a telegraphed attack.
enum class EnemyState : uint8_t { Idle = 0, Chase = 1, Attack = 2, Dead = 3 };

// The twelve alien kinds (4 genera x 3 tiers) plus the boss.
using EnemyType = Arena::EnemyKind;

struct Enemy : public Animatable {
  uint32_t id;       // Unique enemy ID
  EnemyType type;    // Enemy type (determines sprite, stats, etc.)
  EnemyState state;  // Current AI state

  // Transform
  float x, y;    // World position
  float vx, vy;  // Velocity (for animation direction)

  // Combat stats
  float health;          // Current health
  float maxHealth;       // Maximum health
  float damage;          // Damage per attack
  float attackRange;     // Melee attack range
  float detectionRange;  // How far enemy can detect players
  float speed;           // Movement speed (pixels/second)
  float lastAttackTime;  // Timestamp of last attack (milliseconds)

  // Target tracking
  uint32_t targetPlayerId;  // Player being chased/attacked (0 = no target)

  // LittleJohn: guardian starts passive (won't chase) until player enters zone
  bool passive = false;

  // --- Arena combat state -------------------------------------------------
  float radius = 12.0f;
  float windupMs = 0.0f;       // remaining telegraph time (state == Attack)
  float windupTotalMs = 0.0f;
  // The attack winding up (state == Attack): the area it will really hit,
  // which is not always the size of its drawing. The crew's pilots step
  // out of it (CrewBrain::dodge); inactive for attacks with no area (shots,
  // a diver's leap). Set by EnemySystem::noteTelegraph.
  struct Telegraph {
    bool active = false;
    bool basic = false;  // an ordinary swing or slam, not a mechanic
    bool cone = false;   // else a circle
    float x = 0.0f, y = 0.0f, dirX = 1.0f, dirY = 0.0f;
    float radius = 0.0f, halfAngleDeg = 180.0f;
  };
  Telegraph tell;
  // The same, as a HealthLedger danger (the sim's avoidable damage; 0 when
  // nobody listens).
  uint32_t dangerId = 0;
  float cooldownMs = 0.0f;     // until the next attack may start
  float aimX = 0.0f, aimY = 0.0f;  // where the attack was aimed
  bool aimedAtShip = false;        // the attack winding up is on the ship
  float knockVx = 0.0f, knockVy = 0.0f, knockMs = 0.0f;
  // Knocked into the air: helpless until it lands (AbilitySystem::knockUp).
  float airMs = 0.0f;
  // Held by a melee hit (hitstop): frozen in place, its windup paused.
  float hitStopMs = 0.0f;
  bool airborne() const { return airMs > 0.0f && state != EnemyState::Dead; }
  float deadMs = 0.0f;         // time since death (removed after a delay)
  bool targetShip = false;     // marches on the ship instead of players
  bool fromRaid = false;       // came with a ship raid (the Behemoth always
                               // targets the ship, raid or not)
  bool prowler = false;        // came with a prowler pack (H4)
  bool elite = false;
  bool droppedCivilianProps = false;
  bool campGuard = false;      // stays near its camp until provoked
  bool fromCamp = false;       // spawned as a camp guard (stays true when
                               // provoked): its death counts for the camp
  float homeX = 0.0f, homeY = 0.0f;
  uint32_t lastHitBy = 0;      // player who last damaged it
  // Metrics only (the sim's CC and amp credit): who last knocked, pulled or
  // threw it and with which ledger slot, and who broke its poise.
  uint32_t movedBy = 0;
  int movedSlot = -1;
  uint32_t brokenBy = 0;
  // Who filled its poise since it was last empty, and with which button,
  // scaled down as it drains (metrics: a Winded blow's mitigation).
  struct PoiseShare {
    uint32_t playerId = 0;
    int slot = -1;
    float amount = 0.0f;
  };
  std::vector<PoiseShare> poiseBy;
  int bossMove = 0;            // boss attack rotation
  float bossTimerMs = 0.0f;
  uint8_t netFlags = 0;        // EnemyFlags, mirrored to clients
  uint8_t netFlags2 = 0;       // EnemyFlags2, mirrored to clients
  float sinceHurtMs = 0.0f;    // since anything last damaged it
  // Training mode (MPLUS_SPIKE.md): 0 a real enemy; 1 a target dummy that
  // stands at home and never dies; 2 the same, and it swings at you.
  uint8_t trainingDummy = 0;
  // Hero tutorials (HeroTutorial.h): a real enemy that does what the lesson
  // says, when it says, so a scene plays the same way every time. Its body,
  // its attacks and its numbers are the game's own.
  struct Script {
    enum class Act : uint8_t { Stand, Swing, Heavy, Cast, Shoot };
    bool on = false;
    Act act = Act::Stand;
    uint32_t targetId = 0;  // the hero it is on
    float timerMs = 0.0f;   // until its next attack
    float everyMs = 0.0f;   // between attacks; 0: it attacks once
    bool chase = false;     // walks after its target
  };
  Script script;
  float holdMs = 0.0f;         // Behemoth: held by a blocker, this stretch
  float bracedMs = 0.0f;       // Behemoth: winded and open, time left
  float heldTotalMs = 0.0f;    // Behemoth: all the time it was held
  // Channeler (issue #110). channeling: the Attack windup is its rally.
  bool channeling = false;
  float plantMs = -1.0f;        // walking to its spot; <0 = not planting
  float plantX = 0.0f, plantY = 0.0f;
  float channelCdMs = -1.0f;    // until it may cast; <0 = not yet engaged
  float interruptedMs = 0.0f;   // showing the stagger
  float rallyFxMs = 0.0f;       // showing the rally going off
  bool knockSoft = false;       // the current shove is only a nudge
  // Mythic+ pack spike (docs/design/MPLUS_SPIKE.md).
  Arena::PackRole packRole = Arena::PackRole::None;
  int swings = 0;           // a Brute: swings started (every Nth is heavy)
  bool heavyBlow = false;   // a Brute: the swing winding up is a Crushing Blow
  bool hardCast = false;    // a Hexer: its cast stops only to an Interrupt

  // Instances (docs/design/INSTANCE_0.md). mob None: not an instance mob.
  Arena::InstanceMob mob = Arena::InstanceMob::None;
  int pack = -1;          // its pack: pull one, the pack comes
  int pull = 0;           // the planned route's pull (0 = off the route)
  int forces = 0;         // added to the forces bar when it dies
  int gate = -1;          // the door it holds shut (-1 = none)
  bool ccImmune = false;  // stuns, roots, grabs and knock-ups do nothing
  float linkMs = -1.0f;   // a packmate was pulled: joins when this runs out
  uint32_t linkTo = 0;    // ...and goes for this hero first
  int frenzy = 0;         // an Enforcer's stacks (crowd control clears them)
  float specialMs = 0.0f;   // until its next special (spit, breath, toll,
                            // pulse)
  float special2Ms = 0.0f;  // a second clock (the Hulk's Binding Spit)
  // Winding up or channelling: 1 Sweeping Breath, 2 Blood Toll, 3 Evolve,
  // 4 Corrosive Bite, 5 Rattle Chains, 6 Toxic Surge.
  uint8_t special = 0;
  bool evolved = false;     // a Brood Hexer: its next bolt hits every hero
  float surgeAngle = 0.0f;  // Toxic Surge: where its armed lines point
  bool surgeArmed = false;  // ...and they land on the next second
  float surgeX = 0.0f, surgeY = 0.0f;  // ...from where they were drawn
  uint32_t surgeDangers[3] = {};  // each armed line's Danger (the ledger's)
  float specialWindMs = 0.0f;
  float faceAngle = 0.0f;   // a special's aim (radians)
  // Walking around walls and pillars: the next corner, re-planned often.
  float pathMs = 0.0f;
  float wayX = 0.0f, wayY = 0.0f;
  bool hasWay = false;
  // ArenaSim tallies.
  int specialsLanded = 0;

  // Instance bosses (EnemyBoss.cpp). The Iron Juggernaut's fight state; the
  // crew's pilots read it (CrewBrain: soak a cell, drag it to the dull heap).
  // The Juggernaut: Fight, Salvage, Climb, Refit. The Overlord: Fight and
  // Coil (its tethers).
  enum class BossPhase : uint8_t { Fight, Salvage, Climb, Refit, Coil };
  struct Boss {
    BossPhase phase = BossPhase::Fight;
    float energy = 0.0f;  // 0..1: Salvage at JUG_SALVAGE_AT, Refit at 1
    float heapX[3] = {}, heapY[3] = {};
    uint8_t cored = 0;    // bit n: heap n has a core on it (Salvage)
    int heap = -1;        // the heap it is climbing or refitting on
    float phaseMs = 0.0f;  // time in the current phase
    float climbFromX = 0.0f, climbFromY = 0.0f;
    float shield = 0.0f, shieldMax = 0.0f;
    bool overclocked = false;
    bool overdrive = false;  // below JUG_OVERDRIVE_AT of its health
    int overdrives = 0;
    float breachedMs = 0.0f;
    float stompMs = 0.0f, sprayMs = 0.0f, slickMs = 0.0f;
    int refits = 0;
    struct Cell {
      float x = 0.0f, y = 0.0f, lifeMs = 0.0f;
      bool soaked = false;
    };
    std::vector<Cell> cells;
    // Telegraphs beyond the one in `tell` (three Rivet Spray cones, an Oil
    // Slick line): the crew's pilots see these too.
    struct Tell {
      Telegraph shape;
      float windupMs = 0.0f, totalMs = 0.0f;
      // 1 Rivet Spray, 2 Oil Slick, 3 Piston Stomp; the Overlord's 11
      // Vindictive Lunge, 12 Venom Jet, 13 Recoil, 14 Death Coil (the
      // reach to leave; its tethers do the damage). The Colossus's 21 Slag
      // Spray, 22 Searing Breath. The Altar Fiend's 31 Flaying Sweep (a
      // branded hero steps in), 32 Chop Down.
      uint8_t kind = 0;
      uint32_t targetId = 0;  // a Lunge: who the jet then aims at
      uint32_t dangerId = 0;
    };
    std::vector<Tell> tells;
    // The Brood Overlord.
    float venomMs = 0.0f, atrophyMs = 0.0f, lungeMs = 0.0f;
    int atrophyLeft = 0;        // casts left in the chain
    bool atrophyCasting = false;
    float atrophyGapMs = 0.0f;  // until the next cast of the chain
    // Who stopped this cast (EnemySystem::interrupt), and the chain's tally:
    // how many casts were stopped, and by whom if every one was one hero's.
    uint32_t atrophyCastStopBy = 0, atrophyChainBy = 0;
    int atrophyChainStops = 0;
    bool atrophyChainShared = false;
    std::string atrophyChainLog; // each cast: who stopped it, or landed
    int coils = 0;              // Death Coils begun
    struct Tether {
      uint32_t playerId = 0;
      float lastX = 0.0f, lastY = 0.0f;
      bool live = true;
    };
    std::vector<Tether> tethers;
    float tetherTickMs = 0.0f;
    std::vector<uint32_t> spawn;  // its living Coil Spawn (Hatchlings, for
                                  // the Colossus)
    // The Slag Colossus.
    float colSprayMs = 0.0f, breathMs = 0.0f, whirlTickMs = 0.0f;
    struct Whirl {
      float x = 0.0f, y = 0.0f, dirX = 1.0f, dirY = 0.0f;
    };
    std::vector<Whirl> whirls;
    bool freed = false;
    // The Altar Fiend (the Rite's beams are `cells`; its Cleavers are
    // `whirls`).
    float riteMs = 0.0f, brandMs = 0.0f, sinceBrandMs = 1e9f, chopMs = 0.0f;
    int sweepsThisBrand = 0;
    int chopLeft = 0;           // hits of a Chop Down still to land
    float chopGapMs = 0.0f;
    uint32_t chopOn = 0;
    float empoweredMs = 0.0f;
    int empower = 0;            // beams missed while it is Empowered
    float brandTickMs = 0.0f;
    struct Brand {
      uint32_t playerId = 0;
      int stacks = 0;
      float ms = 0.0f;          // until it bursts
    };
    std::vector<Brand> brands;
    int brandStacks(uint32_t playerId) const {
      for (const Brand& br : brands) {
        if (br.playerId == playerId) return br.stacks;
      }
      return 0;
    }
    int rites = 0, beams = 0, beamsSoaked = 0, brandsDealt = 0,
        stacksCleared = 0, bursts = 0, burstStacks = 0, sweeps = 0,
        sweepHits = 0, chops = 0, puddles = 0, cleaverTicks = 0;
    float recoilMs = 0.0f;        // until they Recoil (0: none out)
    int venomTicks = 0, atrophyCasts = 0, atrophyKicked = 0, lunges = 0,
        lungeHits = 0, jets = 0, jetHits = 0, tethersMade = 0,
        tethersSnapped = 0, spawnsMade = 0, spawnsKilled = 0, recoilLines = 0,
        recoilHits = 0;
    float tetherDamage = 0.0f, mirrored = 0.0f;
    // Sim tallies (ArenaSim's boss report).
    int stomps = 0, sprays = 0, sprayCones = 0, sprayHits = 0,
        sprayExtra = 0, slicks = 0, slickHits = 0,
        hammers = 0, cellsMade = 0, cellsSoaked = 0, shieldsBroken = 0,
        overclocks = 0;
    float shieldDamage = 0.0f;  // the crew's damage that went into shields
  };
  Boss boss;
  // An instance boss: it ends a segment. Each has a script (EnemyBoss.cpp).
  bool isBoss() const {
    return mob == Arena::InstanceMob::IronJuggernaut ||
           mob == Arena::InstanceMob::BroodOverlord ||
           mob == Arena::InstanceMob::AltarFiend;
  }
  bool scriptedBoss() const {
    return mob == Arena::InstanceMob::IronJuggernaut ||
           mob == Arena::InstanceMob::BroodOverlord ||
           mob == Arena::InstanceMob::AltarFiend;
  }
  // A Coil Spawn: the hero it is fixed on, and whether it casts.
  uint32_t fixateId = 0;
  bool spawnCaster = false;
  bool bound = false;  // the Slag Colossus while a Conduit stands: unhurt
  bool egg = false;    // a Hatchling from the map, not hatched yet
  // A Warden's chained prisoner: not an enemy, nothing targets or hits it
  // (#108). An instance mob on the Prisoner's body (the Venomling) is a foe.
  bool isPrisoner() const {
    return Arena::isPrisoner(type) && mob == Arena::InstanceMob::None;
  }

  // Poise (docs/design/ZEPHYR_KIT.md): 0 up to its bar (Arena::poiseMax).
  // Winded from POISE_WINDED; full breaks it (AbilitySystem::addPoise).
  float poise = 0.0f;
  float poiseIdleMs = 0.0f;  // since it last took poise (drains after a while)
  float offBalanceMs = 0.0f;  // broken: takes more damage from everyone
  // Caught in a Shatter (a re-break while Off Balance): an Opening for a
  // Striker while it lasts, credited to whoever shattered it.
  float shatteredMs = 0.0f;
  uint32_t shatteredBy = 0;
  // Zephyr's Storm Cell on it: who seeded it, the poise stored so far, and
  // whether it waits on his Hurricane (0 ms then) or its own clock.
  uint32_t stormCellBy = 0;
  float stormStored = 0.0f;
  float stormCellMs = 0.0f;
  bool stormWaitsOnHurricane = false;
  // Wade's Worn Down on it, mirrored from his kit for the client: whose, how
  // many stacks and the time left (the kit holds the real count).
  uint32_t wornBy = 0;
  int wornStacks = 0;
  float wornLeftMs = 0.0f;
  // Bosses and the Behemoth carry a bigger bar, and a break never stuns them.
  bool heavyPoise() const {
    return type == Arena::EnemyKind::Boss ||
           type == Arena::EnemyKind::VenoxaridBehemoth;
  }
  float poiseMax() const {
    return heavyPoise() ? Arena::Tuning::POISE_MAX_HEAVY
                        : Arena::Tuning::POISE_MAX;
  }
  bool winded() const {
    return poise >= poiseMax() * (Arena::Tuning::POISE_WINDED /
                                  Arena::Tuning::POISE_MAX);
  }

  // The Diver (issue #107).
  enum class Dive : uint8_t { Stalk, Mark, Leap, Latched };
  Dive dive = Dive::Stalk;
  uint32_t diveVictim = 0;
  float diveMs = 0.0f;       // time in the current Mark / Leap / shred tick
  float diveCdMs = -1.0f;    // until it may pick a victim; -1 = not started
  float diveFromX = 0.0f, diveFromY = 0.0f;  // where the leap began
  float stalkAngle = 0.0f;
  bool caught = false;
  // ArenaSim tallies.
  int divesStarted = 0, divesLanded = 0, victimsDowned = 0;
  float mauled = 0.0f;  // damage it dealt

  // The Warden and its prisoners (issue #108).
  uint32_t wardenId = 0;   // a prisoner: whose chain it is on
  int chainSlot = 0;       // a prisoner: where it trails behind
  bool freed = false;      // a prisoner: broken free, fleeing
  float fleeMs = 0.0f;
  float faceX = 0.0f, faceY = 1.0f;  // a Warden: the way it last walked
  int prisonersFreed = 0;  // a Warden: ArenaSim tally
  float exposedAtMs = -1.0f;  // a Warden: when its last prisoner went

  // The Hex totem (#126).
  enum class HexDebuff : uint8_t { Slow, Weakened, Wound };
  enum class HexEnd : uint8_t { None, Cleansed, Purified, Broken };
  bool hexPlanted = false;
  HexDebuff hexDebuff = HexDebuff::Slow;
  float hexTickMs = 0.0f;
  HexEnd hexEnd = HexEnd::None;  // how it went (ArenaSim)
  float hexedMs = 0.0f;  // hero-milliseconds spent under its hex (ArenaSim)
  // The Burner (#126).
  bool quenched = false;
  float burnTickMs = 0.0f;
  float burned = 0.0f;  // its fire's damage to heroes (ArenaSim)
  // The Bruiser (#126): heroes it has put down (ArenaSim).
  int bruiserDowns = 0;
  // Its grab: the hero it holds (0: nobody), how long until the slam, its
  // health when it grabbed (enough damage since breaks the hold), the
  // slam's damage, and the wait before it can grab again.
  uint32_t grabbedId = 0;
  float grabMs = 0.0f;
  float grabHealth = 0.0f;
  float grabSlamDamage = 0.0f;
  float grabCooldownMs = 0.0f;
  int bruiserGrabs = 0;        // ArenaSim tallies
  int bruiserGrabsBroken = 0;
  int bruiserSlams = 0;

  // Threat (issue #106): who it wants to fight. `threat` drives targeting;
  // `hitBy` is the same damage with no multipliers, heals or taunts (what
  // ArenaSim compares against).
  struct ThreatEntry {
    uint32_t playerId = 0;
    float threat = 0.0f;
    float hitBy = 0.0f;
  };
  static constexpr int THREAT_SLOTS = 8;
  ThreatEntry threatTable[THREAT_SLOTS];
  uint32_t tauntedBy = 0;
  float tauntMs = 0.0f;
  // Setup credit (#120): the Playmaker who last controlled or moved it.
  uint32_t setupBy = 0;
  float setupUntilMs = 0.0f;
  // Overmind (#112): one link group per core cast; 0 = not linked.
  uint32_t overmindGroup = 0;
  float overmindUntilMs = 0.0f;
  float threatOf(uint32_t playerId) const {
    for (const ThreatEntry& e : threatTable) {
      if (e.playerId == playerId && playerId != 0) return e.threat;
    }
    return 0.0f;
  }
  float topThreat() const {
    float top = 0.0f;
    for (const ThreatEntry& e : threatTable) {
      if (e.playerId != 0) top = top > e.threat ? top : e.threat;
    }
    return top;
  }
  // The entry for a hero, made if need be (replacing the weakest).
  ThreatEntry& threatEntry(uint32_t playerId) {
    ThreatEntry* weakest = &threatTable[0];
    for (ThreatEntry& e : threatTable) {
      if (e.playerId == playerId) return e;
    }
    for (ThreatEntry& e : threatTable) {
      if (e.playerId == 0) {
        e = ThreatEntry{playerId, 0.0f, 0.0f};
        return e;
      }
      if (e.threat < weakest->threat) weakest = &e;
    }
    *weakest = ThreatEntry{playerId, 0.0f, 0.0f};
    return *weakest;
  }
  int castsStarted = 0, castsInterrupted = 0, castsCompleted = 0;
  bool heldLow = false;        // grappled at chest height (set by a kit)
  bool tiedUp = false;         // grappled standing, in a tie-up (set by a kit)

  // Respawn tracking
  uint32_t spawnIndex;  // Which spawn point this enemy came from
  float deathTime;      // Timestamp when enemy died (milliseconds)
  float respawnDelay;   // Random respawn delay in milliseconds (1-5 seconds)

  // Animation
  AnimationController animController;

  // Animatable interface (for AnimationSystem)
  AnimationController* getAnimationController() override {
    return &animController;
  }
  const AnimationController* getAnimationController() const override {
    return &animController;
  }
  float getVelocityX() const override { return vx; }
  float getVelocityY() const override { return vy; }

  // Constructor with defaults for Slime enemy type
  Enemy()
      : id(0),
        type(EnemyType::VenoxaridGrunt),
        state(EnemyState::Idle),
        x(0.0f),
        y(0.0f),
        vx(0.0f),
        vy(0.0f),
        health(50.0f),
        maxHealth(50.0f),
        damage(10.0f),
        attackRange(40.0f),
        detectionRange(200.0f),
        speed(100.0f),
        lastAttackTime(0.0f),
        targetPlayerId(0),
        spawnIndex(0),
        deathTime(0.0f),
        respawnDelay(0.0f) {}
};
