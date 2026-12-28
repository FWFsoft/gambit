#pragma once

// ArenaSim's run metrics (ArenaSim --instance): what every hero's every
// button did, per second of fight, and why each hero died. Read with
// docs/design/SIM_METRICS.md. Built on AbilitySystem's combat ledger and
// HealthLedger's hit stream; nothing in the game reads any of it.
//
// The point is to tell, from a headless run, whether the bots are playing
// their heroes properly and whether the content is tuned right: a crew that
// never dies while Isaac leaves most of his buttons unpressed is under-
// tuned; deaths with saves cast on the wrong ally at the wrong time are a
// pilot problem, not a tuning one.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "HealthLedger.h"
#include "Player.h"
#include "config/WadeConfig.h"

namespace SimMetrics {

constexpr int SLOTS = Arena::SLOT_COUNT;
using Ledger = AbilitySystem::Ledger;
constexpr int BUCKETS = Ledger::N;  // slots, then OTHER, then BREAK
constexpr int HZ = 60;
constexpr int RECAP_TICKS = 5 * HZ;  // a death recap looks back 5 s
constexpr int SAVE_WATCH_TICKS = 4 * HZ;

inline std::string jsonEscape(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    if (static_cast<unsigned char>(c) < 0x20) continue;
    out += c;
  }
  return out;
}

inline std::string slotName(uint32_t characterId, int slot) {
  if (slot == static_cast<int>(Arena::AbilitySlot::Core)) return "";
  const Arena::KitInfo* kit = Arena::kitInfo(characterId);
  if (!kit) return "";
  const Arena::AbilityInfo* a = Arena::slotAbility(*kit, slot);
  return a && a->name ? a->name : "";
}

// Isaac's saves: Sanctuary, Martyr's Vow, Last Light, Answered Prayer,
// Intercession (assets/ai/crew/Isaac.xml).
inline bool isIsaacSave(int slot) {
  return slot == 6 || slot == 7 || slot == 12 || slot == 13 || slot == 14;
}

struct Hit {
  int tick = 0;
  uint32_t playerId = 0;
  float amount = 0.0f;
  std::string source;  // mob name and cause
  bool avoidable = false;  // Avoidance's verdict, at REACTION_MS
};

// Avoidable damage (SIM_METRICS.md, "Avoidable damage"). Every enemy
// telegraph and ground zone is noted as a HealthLedger danger, with the
// area it really hits. When a telegraph starts, each hero's way out is
// measured: how far to walk to be clear of it, at their speed, after the
// time they cannot move (stunned, grappled, rooted, confused, a modern
// swing's lock; not a cast, which a new move order stops for free). A hit from
// it was avoidable if the hero was outside it when it started (they walked in),
// or a reaction plus the way out fits in the warning. A ground zone's tick was
// avoidable once the zone had been down long enough to walk out of it from its
// centre.
//
// Only movement counts: line of sight (pillars against Venom Volley), a
// dash or a kick are not credited, so this is the share a hero could have
// avoided by walking, not everything they could have done.
constexpr float REACTION_MS = 300.0f;  // a call made for review
// Reactions the text report also shows the verdict at.
constexpr float REACTION_SENSITIVITY[3] = {0.0f, 300.0f, 600.0f};

struct Avoidance {
  enum class Verdict : uint8_t {
    WalkedIn,     // outside it when it started, hit anyway: avoidable
    WalkOut,      // inside, with time to walk out: avoidable
    StayedIn,     // a ground zone, down long enough to leave: avoidable
    Locked,       // would have made it, but control held them
    TooDeep,      // too far in for the warning
    NoWarning,    // no telegraph (an always-on pulse)
    LandedUnder,  // a ground zone, too fresh to have left yet
    Unknown,      // no snapshot of the hero when it started
    Wanted,       // the answer is to take it (branded, in a Flaying Sweep)
    ByDesign,     // left out of the count by a design call (Line 8)
    COUNT
  };
  static const char* verdictName(Verdict v) {
    switch (v) {
      case Verdict::WalkedIn:
        return "walked in";
      case Verdict::WalkOut:
        return "time to walk out";
      case Verdict::StayedIn:
        return "stood in it";
      case Verdict::Locked:
        return "locked (CC)";
      case Verdict::TooDeep:
        return "too far in";
      case Verdict::NoWarning:
        return "no warning";
      case Verdict::LandedUnder:
        return "landed under them";
      case Verdict::Unknown:
        return "unknown";
      case Verdict::Wanted:
        return "taken on purpose";
      case Verdict::ByDesign:
        return "not counted (design call)";
      case Verdict::COUNT:
        break;
    }
    return "?";
  }
  static bool avoidable(Verdict v) {
    return v == Verdict::WalkedIn || v == Verdict::WalkOut ||
           v == Verdict::StayedIn;
  }

  // A hero when a telegraph started: inside it or not, ms they could not
  // move, and ms of walking to get clear.
  struct At {
    bool inside = false;
    bool wanted = false;  // the mechanic's answer for this hero is to take it
    float lockedMs = 0.0f, walkMs = 0.0f;
  };
  struct Seen {
    HealthLedger::Danger d;
    int tick = 0;
    std::map<uint32_t, At> heroes;
  };
  // One hit from a noted danger, with what it takes to judge it.
  struct Taken {
    std::string mechanic;
    uint32_t heroId = 0;
    float amount = 0.0f;
    float t = 0.0f;  // fight clock, seconds (as the series and events)
    bool basic = false, ground = false, isTarget = false, known = false;
    At at;
    float windupMs = 0.0f, ageMs = 0.0f, groundWalkMs = 0.0f;
    bool byDesign = false;  // left out of the count (designCall)
    // A ground tick: how long control (stun, snare, grapple, confusion)
    // had held the hero when it hurt; -1 when they were free to walk.
    float heldMs = -1.0f;
  };

  static Verdict judge(const Taken& t, float reactionMs) {
    if (t.byDesign) return Verdict::ByDesign;
    if (t.ground) {
      if (t.ageMs < reactionMs + t.groundWalkMs) return Verdict::LandedUnder;
      // Held since before they could have walked out: control kept them in.
      if (t.heldMs >= 0.0f &&
          t.ageMs - t.heldMs < reactionMs + t.groundWalkMs) {
        return Verdict::Locked;
      }
      return Verdict::StayedIn;
    }
    if (t.windupMs <= 0.0f) return Verdict::NoWarning;
    if (!t.known) return Verdict::Unknown;
    if (t.at.wanted) return Verdict::Wanted;
    if (!t.at.inside) return Verdict::WalkedIn;
    if (reactionMs + t.at.lockedMs + t.at.walkMs <= t.windupMs) {
      return Verdict::WalkOut;
    }
    if (reactionMs + t.at.walkMs <= t.windupMs) return Verdict::Locked;
    return Verdict::TooDeep;
  }

  // Walking distance from (px, py) to clear the danger, counting the
  // hero's radius as the game's hit tests do (0 when already clear).
  static float escape(const HealthLedger::Danger& d, float px, float py) {
    const float R = Arena::Tuning::PLAYER_RADIUS;
    const float dx = px - d.x, dy = py - d.y;
    const float dist = std::hypot(dx, dy);
    if (d.shape == HealthLedger::Danger::Shape::Circle) {
      return std::max(0.0f, d.radius + R - dist);
    }
    if (d.shape == HealthLedger::Danger::Shape::Line) {
      // A band (Toxic Surge's lines): judged on the hero's centre.
      const float along = dx * d.dirX + dy * d.dirY;
      const float across = std::fabs(dx * d.dirY - dy * d.dirX);
      if (along < 0.0f || along > d.radius || across > d.halfWidth)
        return 0.0f;
      return std::min(d.halfWidth - across + 1.0f, d.radius - along + 1.0f);
    }
    // A cone (AbilitySystem::playersInCone): out the far end, or sideways
    // past its nearer edge.
    if (dist > d.radius + R) return 0.0f;
    const float radial = d.radius + R - dist;
    if (dist <= R + 10.0f)
      return std::min(radial, R + 11.0f - dist);  // behind it
    const float slack = std::atan2(R, dist);
    const float cosA = (dx * d.dirX + dy * d.dirY) / dist;
    const float angle = std::acos(std::max(-1.0f, std::min(1.0f, cosA)));
    const float edge = d.halfAngleDeg * 3.14159265f / 180.0f + slack;
    if (angle > edge) return 0.0f;
    const float sideways = dist * std::sin(std::min(1.5707963f, edge - angle));
    return std::min(radial, sideways);
  }

  static float speedOf(const Player& p) {
    return std::max(1.0f,
                    p.moveSpeed * (p.speedMult > 0.0f ? p.speedMult : 1.0f));
  }

  // The line 8 decision (DECISIONS.md, 2026-12-16): count only hits a
  // player could dodge. Not counted: Unstable Pulse, Blood Toll and Rattle
  // Chains (answered with healing, not feet); Crushing Blow and Corrosive
  // Bite on the tank (a defensive answers them). A Death Coil tether is
  // counted from its first tick: it has a grace (OVL_COIL_GRACE_MS) to
  // walk out in, so every tick lands on a hero who had time to leave.
  // nth: this hit's number for this hero from this danger, from 1.
  static bool designCall(const std::string& mechanic, bool onTank, int nth) {
    if (mechanic == "Unstable Pulse" || mechanic == "Blood Toll" ||
        mechanic == "Rattle Chains") {
      return true;
    }
    if (mechanic == "Crushing Blow" || mechanic == "Corrosive Bite") {
      return onTank;
    }
    (void)nth;
    return false;
  }
  // Hits so far from each danger, per hero.
  std::map<std::pair<uint32_t, uint32_t>, int> hitsFrom;

  // Whether control holds the hero where they are: stunned, grappled,
  // snared (rooted) or confused. Not a swing's lock: that is their choice.
  static bool heldByControl(uint32_t id, const EffectManager& effects) {
    for (const EffectInstance& e : effects.getPlayerEffects(id).effects) {
      if (e.type == EffectType::Stunned || e.type == EffectType::Grappled ||
          e.type == EffectType::Snared || e.type == EffectType::Confused) {
        return true;
      }
    }
    return false;
  }
  // The tick each held hero's control began (watchHolds, every tick).
  std::map<uint32_t, int> heldSince;
  void watchHolds(int tick, const std::unordered_map<uint32_t, Player>& players,
                  const EffectManager& effects) {
    for (const auto& [id, p] : players) {
      if (p.isAlive() && heldByControl(id, effects)) {
        heldSince.emplace(id, tick);
      } else {
        heldSince.erase(id);
      }
    }
  }

  // How long the hero cannot walk from now: a modern swing's lock, stun,
  // grapple, root or confusion. Not a cast: a new move order stops it.
  static float lockedMs(const Player& p, const EffectManager& effects) {
    float ms = std::max(0.0f, p.swingLockMs);
    for (const EffectInstance& e : effects.getPlayerEffects(p.id).effects) {
      if (e.type == EffectType::Stunned || e.type == EffectType::Grappled ||
          e.type == EffectType::Snared || e.type == EffectType::Confused) {
        ms = std::max(ms, e.remainingDuration);
      }
    }
    return ms;
  }

  std::map<uint32_t, Seen> seen;  // by danger id
  std::vector<Taken> taken;
  float lostInPulls = 0.0f;  // every hero's health lost in pulls, any cause
  std::map<uint32_t, float> lostBy;  // the same, per hero
  // ... and per hero per whole second of the fight clock (for the charts'
  // time ranges).
  std::map<uint32_t, std::map<int, float>> lostBySecond;

  // wanted: whether a hero should take this danger on purpose, by id.
  void note(const HealthLedger::Danger& d, int tick,
            const std::unordered_map<uint32_t, Player>& players,
            const EffectManager& effects,
            const std::function<bool(uint32_t)>& wanted = nullptr) {
    Seen& s = seen[d.id];
    s.d = d;
    s.tick = tick;
    if (d.ground) return;  // judged by its age when it hurts
    for (const auto& [id, p] : players) {
      if (!p.isAlive() || p.characterId == 0) continue;
      At at;
      const float out = escape(d, p.x, p.y);
      at.inside = out > 0.0f;
      at.wanted = wanted && wanted(id);
      at.lockedMs = lockedMs(p, effects);
      at.walkMs = 1000.0f * out / speedOf(p);
      s.heroes[id] = at;
    }
    // Keep the map small: a danger older than a minute is done.
    for (auto it = seen.begin(); it != seen.end();) {
      if (tick - it->second.tick > 60 * HZ) {
        it = seen.erase(it);
      } else {
        break;  // ids rise with time
      }
    }
  }

  // A hit; returns whether it was avoidable (at REACTION_MS).
  bool hit(const HealthLedger::Entry& e, int tick,
           const std::unordered_map<uint32_t, Player>& players) {
    lostInPulls += e.amount;
    lostBy[e.playerId] += e.amount;
    lostBySecond[e.playerId][tick / HZ] += e.amount;
    if (e.dangerId == 0) return false;
    // Taken for a crewmate (Isaac's Intercession and Martyr's Vow): where
    // the sharer stood had nothing to do with it. Counted as his walk-ins,
    // these were most of Isaac's Crushing Blow and Corrosive Bite hits.
    if (e.cause == HealthLedger::Cause::Shared) return false;
    auto it = seen.find(e.dangerId);
    if (it == seen.end()) return false;
    const Seen& s = it->second;
    Taken t;
    t.mechanic = s.d.mechanic;
    t.heroId = e.playerId;
    t.amount = e.amount;
    t.t = tick / static_cast<float>(HZ);
    t.basic = s.d.basic;
    t.ground = s.d.ground;
    t.isTarget = s.d.targetId == e.playerId;
    t.windupMs = s.d.windupMs;
    t.ageMs = 1000.0f * (tick - s.tick) / HZ;
    auto at = s.heroes.find(e.playerId);
    t.known = at != s.heroes.end();
    if (t.known) t.at = at->second;
    {
      auto p = players.find(e.playerId);
      bool onTank = false;
      if (p != players.end()) {
        if (const Arena::KitInfo* kit = Arena::kitInfo(p->second.characterId)) {
          onTank = Arena::combatArchetype(*kit, p->second.resource) ==
                   Arena::Archetype::Defender;
        }
      }
      const int nth = ++hitsFrom[{e.dangerId, e.playerId}];
      t.byDesign = designCall(t.mechanic, onTank, nth);
    }
    if (t.ground) {
      auto p = players.find(e.playerId);
      const float speed =
          p != players.end() ? speedOf(p->second) : Config::Player::SPEED;
      t.groundWalkMs =
          1000.0f * (s.d.radius + Arena::Tuning::PLAYER_RADIUS * 0.5f) / speed;
      auto held = heldSince.find(e.playerId);
      if (held != heldSince.end()) {
        t.heldMs = 1000.0f * (tick - held->second) / HZ;
      }
    }
    taken.push_back(t);
    return !t.basic && avoidable(judge(t, REACTION_MS));
  }

  // Totals over mechanics (not basic swings) for one hero (0: everyone).
  struct Totals {
    float mechanic = 0.0f, avoid = 0.0f, basic = 0.0f, basicAvoid = 0.0f;
    int hits = 0, avoidHits = 0;
  };
  Totals totals(uint32_t heroId, float reactionMs = REACTION_MS) const {
    Totals out;
    for (const Taken& t : taken) {
      if (heroId != 0 && t.heroId != heroId) continue;
      const bool a = avoidable(judge(t, reactionMs));
      if (t.basic) {
        out.basic += t.amount;
        if (a) out.basicAvoid += t.amount;
        continue;
      }
      out.mechanic += t.amount;
      out.hits++;
      if (a) {
        out.avoid += t.amount;
        out.avoidHits++;
      }
    }
    return out;
  }
};

struct SaveWatch {
  uint32_t by = 0, target = 0;
  int slot = -1, tick = 0, pull = 0;
  float hpAtCast = 0.0f;  // target's health fraction when it was cast
  float takenAfter = 0.0f;
  bool died = false;
};

struct Recap {
  std::string hero;
  int pull = 0;
  float second = 0.0f;  // into the pull
  std::vector<std::pair<std::string, float>> sources;  // last 5 s, most first
  float biggest = 0.0f;
  std::string biggestFrom;
  float hpTrail[6] = {};  // health fraction 5, 4, ... 0 s before
  std::vector<std::string> readyOwn;      // own buttons ready at death
  std::vector<std::string> isaacSaves;    // "Last Light 12s", "Sanctuary ready"
  std::string lastSave;                   // Isaac's last save before it
  float healerDistance = -1.0f;
  float avoidable = 0.0f;  // of the last 5 s, health lost to avoidable hits
  float lastFive = 0.0f;   // all health lost in the last 5 s
  int stacks = 0, maxStacks = 0;  // cleansable debuff stacks at death / most in 5 s
  std::string debuffs;
  bool mending = false, mendingIn5 = false;  // Isaac's Mending light on them
  bool lastLightReady = false, sanctuaryReady = false;
};

struct Hero {
  std::string name;
  uint32_t characterId = 0;
  int fightTicks = 0;  // alive, during a pull
  std::array<int, SLOTS> readyTicks{};  // off cooldown and alive in a fight
  std::array<bool, SLOTS> exists{};
  std::array<bool, SLOTS> timed{};  // a cooldown of 3 s or more: idle counts
  std::array<std::string, SLOTS> names;
  int lastCastSlot = -1;
  std::array<uint32_t, SLOTS> lastUses{};
  int fizzled = 0, cancelledByCc = 0, movedOff = 0;
  // Ledger counts last tick, to turn new breaks and kicks into events.
  std::array<int, BUCKETS> lastBreaks{}, lastHard{}, lastSoft{};
  // Running totals at the last time-series sample (Series::FIELDS).
  std::array<float, 10> lastSample{};  // Series::AMOUNTS
  // The pilot rule that last pressed each slot (--brain).
  std::array<std::string, SLOTS> ruleBySlot;
  // The same per button (Series::SLOT_AMOUNTS), for per-ability series.
  std::array<std::array<float, 7>, BUCKETS> lastSlot{};
  std::map<std::string, float> lastParts;  // Series::HeroSample::parts
  std::deque<float> hp;  // health fraction per tick, last 5 s
  // At the last tick alive (death recaps): cleansable debuff stacks and
  // what they were, the most stacks in the last 5 s, and whether Isaac's
  // Mending light was on them (now / at any time in the last 5 s).
  int lastStacks = 0;
  std::string lastDebuffs;
  std::deque<int> stackTrail;
  std::deque<char> mendTrail;
  // Mina: Heat on the ball and the Big One when they were spent.
  int lastHeat = 0, lastBig = 0;
  std::vector<int> heatAtSpend, bigAtSpend;
  // The cast (castSlot) and channel (chargeSlot) under way, for the
  // ability timeline: which button, since when, and why a cast stopped.
  int openCast = -1, openChan = -1;
  float openCastT = 0.0f, openChanT = 0.0f;
  std::map<int, float> openSpan;  // a kit span's start, by slot
  std::string castWhy;
  // The kit's own counts (AbilitySystem::kitNote), during pulls only.
  std::map<std::string, float> kit, lastKit;
  std::map<std::string, float> lastPilot;  // pilotCounts at the last tick
  // Movement in fights; for Mina, the part spent going after a ball that
  // will not come back by itself (lying on the ground, or riding an enemy).
  float lastX = 0.0f, lastY = 0.0f;
  int moveTicks = 0, chaseTicks = 0;
  float moveDist = 0.0f, chaseDist = 0.0f;
  // Zephyr: Storm Cells and what came with them.
  int lastCalmTick = -100000, lastHurricaneTick = -100000;
  int lastCellTick = -100000;
  int cells = 0, cellsAfterCalm = 0, cellsWithHurricane = 0;
  std::vector<float> calmToCell;  // seconds
  // Isaac.
  int saves = 0, savesWasted = 0, savesEarly = 0, savesThenDied = 0;
  // Crowd control this hero's buttons held on engaged enemies, in ticks
  // (hard: stunned, grappled, airborne, knocked; one source per enemy-tick).
  std::array<int, BUCKETS> ccGiven{};
  std::array<int, BUCKETS> silenceGiven{};
  // Hard control on this hero (stunned, grappled, confused) and silence,
  // in ticks alive in a fight, by what put it on.
  int ccTaken = 0, silenceTaken = 0;
  std::map<std::string, int> ccTakenBy;
  // Casts that ended without firing, by why.
  std::map<std::string, int> castStops;
  // Buffs on this hero (ticks held, and from whom); effects this hero put
  // on allies (ally-ticks) and on engaged enemies (enemy-ticks), by
  // "Effect (button)".
  std::map<std::string, int> buffTicks;
  // Debuffs on this hero, alive in a pull: ticks under any, under one
  // Mending can cleanse, the sum of debuffs (distinct) and of their stacks,
  // and ticks under each.
  int debuffAny = 0, debuffCleansable = 0;
  long debuffCount = 0, debuffStacks = 0;
  std::map<std::string, int> debuffOn;
  std::map<std::string, std::map<std::string, int>> buffFrom;
  std::map<std::string, int> givenAllies, givenEnemies;
  // Ledger totals when the pull started, and ticks alive in it.
  float pullStart[6] = {};
  float firstDamage = -1.0f;  // s into the pull
  int stoolTicks = 0;         // Wade, this pull
  bool stoolAtOpen = false;
  int pullAliveTicks = 0;
  // This sample so far: ticks alive, hard controlled, casting; the lowest
  // health fraction (0 while dead; above 1 until a tick is seen); ticks
  // alive below half and a quarter health; max health at the last tick.
  int iAlive = 0, iCc = 0, iCast = 0;
  float iHpMin = 2.0f, iMaxHp = 0.0f;
  int iBelow50 = 0, iBelow25 = 0;
};

// The time series: one sample per second of pull time (the last of a
// pull may be shorter: dt). Per hero, what happened in that second, and
// their state at its end; for the enemies, how many were engaged, hard
// controlled and silenced on average.
struct Series {
  // Per-second amounts, from the ledger: damage, healing, overhealing,
  // threat, poise, mitigation given, amp given, damage taken, damage that
  // came at the hero (before reductions), and mitigation on the hero.
  static constexpr int AMOUNTS = 10;
  static constexpr const char* AMOUNT_NAMES[AMOUNTS] = {
      "damage",          "heal",     "overheal", "threat", "poise",
      "mitigationGiven", "ampGiven", "taken",    "rawIn",  "mitigatedOnMe"};
  // Per button (a Ledger bucket): the first SLOT_AMOUNTS of AMOUNTS.
  static constexpr int SLOT_AMOUNTS = 7;
  struct HeroSample {
    float amount[AMOUNTS] = {};
    std::array<std::array<float, SLOT_AMOUNTS>, BUCKETS> slot{};
    float hp = 0.0f, shield = 0.0f;  // at the end of the sample
    float alive = 0.0f, hardCc = 0.0f, casting = 0.0f;  // seconds of it
    float hpMin = 0.0f;   // lowest health fraction in the sample (0 dead)
    float below50 = 0.0f, below25 = 0.0f;  // seconds alive under 50%, 25%
    float maxHp = 0.0f;   // max health at the end of the sample
    std::vector<float> gauge;  // the kit's resources at the end (gaugesOf)
    // Damage by what a button cast (kit notes "part.<slot>.<spell>"), for a
    // button that casts many spells (Valthor's Invoke).
    std::map<std::string, float> parts;
  };
  struct Sample {
    float t = 0.0f, dt = 0.0f;  // seconds of pull time, from the run start
    int pull = 0, attempt = 0;
    std::vector<HeroSample> heroes;  // in Run::order
    float engaged = 0.0f, hardCc = 0.0f, silenced = 0.0f;
  };
  std::vector<Sample> samples;
};

// A kit's resources, sampled each second for the charts: name, the most it
// holds, and where it is read from on the Player. Only kits whose resources
// shape the pilot's choices so far (Isaac: mana, Devotion, Light; Wade: the
// corner combos' head and body buff stacks).
struct Gauge {
  const char* name;
  float max;
  float (*read)(const Player&);
};
inline std::vector<Gauge> gaugesOf(uint32_t characterId) {
  using namespace Arena::Tuning;
  if (characterId == Arena::CharacterId::Isaac) {
    return {{"mana", ISAAC_MANA_MAX,
             [](const Player& p) { return static_cast<float>(p.resource); }},
            {"devotion", ISAAC_DEVOTION_MAX,
             [](const Player& p) { return p.propY; }},
            {"light", ISAAC_LIGHT_MAX,
             [](const Player& p) { return p.propX; }}};
  }
  if (characterId == Arena::CharacterId::Wade) {
    // Server-side mirrors (WadeKit's mirror): kitCounter[1] and [2].
    return {{"head buff stacks", static_cast<float>(Config::Wade::BUFF_MAX_STACKS),
             [](const Player& p) { return static_cast<float>(p.kitCounter[1]); }},
            {"body buff stacks", static_cast<float>(Config::Wade::BUFF_MAX_STACKS),
             [](const Player& p) { return static_cast<float>(p.kitCounter[2]); }}};
  }
  return {};
}

// Something that happened, for timelines.
struct Event {
  float t = 0.0f;
  int pull = 0;
  std::string kind;    // pull, press, castStop, break, kick, death
  std::string hero;    // who (empty for pull)
  std::string what;    // the button, or the pull's result
  std::string detail;  // why a cast stopped, hard or soft, what a press did
  std::string rule;    // press: the pilot rule that made it
  int slot = -1;       // the button (press, cast, channel, castStop)
  float dur = 0.0f;    // cast and channel: how long it ran, in seconds
};

// One pull attempt, for the per-pull table: how long it took and every
// hero's damage, healing, threat and poise per second alive in it.
struct PullRow {
  int pull = 0, attempt = 0, deaths = 0;
  std::string result;
  float seconds = 0.0f;
  struct PerHero {
    std::string name;
    float alive = 0, dmg = 0, heal = 0, threat = 0, poise = 0, mitig = 0,
          amp = 0;
    // Seconds from the pull's start to this hero's first damage (-1 none).
    float firstDamage = -1.0f;
    // Wade: seconds on the stool in this pull, and whether he was sitting
    // when the crew's first damage of the pull landed.
    float stool = 0.0f;
    bool stoolAtOpen = false;
  };
  std::vector<PerHero> heroes;
};

class Run {
 public:
  // With --brain: the pilot rule a hero's brain last fired, and its slot.
  std::function<std::pair<std::string, int>(uint32_t)> ruleOf;
  // Counts a hero's pilot keeps (WadePilot::Log), as running totals: booked
  // with the kit's own counts, during pulls only.
  std::function<std::map<std::string, float>(uint32_t)> pilotCounts;
  // Health the crew lost in pulls, by "<mob>: <mechanic>" or
  // "<mob> (<cause>)" (the same labels as the death recaps).
  std::map<std::string, double> lostBySource;
  Run(AbilitySystem& abilities, EnemySystem& enemies,
      std::unordered_map<uint32_t, Player>& players)
      : abilities(abilities), enemies(enemies), players(players) {
    abilities.keepPressNotes = true;
    HealthLedger::sink() = [this](const HealthLedger::Entry& e) {
      Hit h;
      h.tick = tick;
      h.playerId = e.playerId;
      h.amount = e.amount;
      const Enemy* src = this->enemies.find(e.sourceId);
      std::string who = src && src->mob != Arena::InstanceMob::None
                            ? Arena::instanceMobDef(src->mob).key
                            : (e.sourceId ? "enemy" : "world");
      auto named = dangerNames.find(e.dangerId);
      h.source = e.dangerId != 0 && named != dangerNames.end()
                     ? who + ": " + named->second
                     : who + " (" + HealthLedger::causeName(e.cause) + ")";
      if (inPull) {
        h.avoidable = avoid.hit(e, tick, this->players);
        lostBySource[h.source] += e.amount;
      }
      hits.push_back(h);
      for (SaveWatch& w : watching) {
        if (w.target == e.playerId) w.takenAfter += e.amount;
      }
    };
    HealthLedger::dangerSink() = [this](const HealthLedger::Danger& d) {
      dangerNames[d.id] = d.mechanic;
      if (dangerNames.size() > 4096) dangerNames.erase(dangerNames.begin());
      // The Altar Fiend's Flaying Sweep clears Hellbrand: a branded hero is
      // meant to stand in it (INSTANCE_0_PLAN.md), so that hit is not
      // avoidable damage.
      std::function<bool(uint32_t)> wanted;
      if (std::string(d.mechanic) == "Flaying Sweep") {
        if (const Enemy* boss = this->enemies.find(d.enemyId)) {
          wanted = [boss](uint32_t id) {
            return boss->boss.brandStacks(id) > 0;
          };
        }
      }
      avoid.note(d, tick, this->players, this->abilities.effects(), wanted);
    };
    // Casts that did not land, from the engine: why, and whose doing.
    abilities.castStopSink = [this](uint32_t playerId, int slot, int reason,
                                    uint32_t by) {
      auto it = heroes.find(playerId);
      if (!inPull || it == heroes.end()) return;
      Hero& h = it->second;
      std::string why = AbilitySystem::castStopName(reason);
      if (reason == AbilitySystem::STOP_CONTROL ||
          reason == AbilitySystem::STOP_SILENCED ||
          reason == AbilitySystem::STOP_FORCED) {
        h.cancelledByCc++;
        why += " by " + (by ? label(by, -2) : std::string("the game"));
      } else if (reason == AbilitySystem::STOP_FIZZLED) {
        h.fizzled++;
      } else if (reason == AbilitySystem::STOP_MOVED) {
        h.movedOff++;
      }
      h.castStops[slotLabel(h, slot) + ": " + why]++;
      event("castStop", h.name, slotLabel(h, slot), why, slot);
      h.castWhy = why;
    };
    abilities.hitSink = [this](uint32_t playerId, int bucket, uint32_t enemyId,
                               float applied, float full) {
      if (!inPull || !heroes.count(playerId)) return;
      const Enemy* e = this->enemies.find(enemyId);
      hitLog.push_back({tick, pull, playerId, bucket, enemyId, e && e->isBoss(),
                        applied, full});
    };
    // A kit's state with an outcome (Answered Prayer): a "span" event from
    // when it opened to how it ended.
    abilities.kitSpanSink = [this](uint32_t playerId, int slot, bool open,
                                   const std::string& detail) {
      auto it = heroes.find(playerId);
      if (!inPull || it == heroes.end()) return;
      Hero& h = it->second;
      const float now = tick / static_cast<float>(HZ);
      if (open) {
        h.openSpan[slot] = now;
        return;
      }
      auto s = h.openSpan.find(slot);
      if (s == h.openSpan.end()) return;
      event("span", h.name, slotLabel(h, slot), detail, slot, s->second);
      h.openSpan.erase(s);
    };
  }
  ~Run() {
    HealthLedger::sink() = nullptr;
    HealthLedger::dangerSink() = nullptr;
    abilities.castStopSink = nullptr;
    abilities.hitSink = nullptr;
    abilities.kitSpanSink = nullptr;
  }
  Run(const Run&) = delete;
  Run& operator=(const Run&) = delete;

  void addHero(uint32_t id, const std::string& name) {
    Hero& h = heroes[id];
    h.name = name;
    h.characterId = players.at(id).characterId;
    for (int s = 0; s < SLOTS; s++) {
      h.names[s] = slotName(h.characterId, s);
      h.exists[s] = !h.names[s].empty();
      const Arena::KitInfo* kit = Arena::kitInfo(h.characterId);
      const Arena::AbilityInfo* a = kit ? Arena::slotAbility(*kit, s) : nullptr;
      h.timed[s] = h.exists[s] && a && a->cooldownMs >= 3000.0f;
    }
    auto it = abilities.slotUses.find(id);
    if (it != abilities.slotUses.end()) h.lastUses = it->second;
    order.push_back(id);
  }

  // A boss fight (ArenaSim --instance): its beats on the timeline, and the
  // report written as "boss" in the JSON (docs/design/SIM_METRICS.md).
  struct BossReport {
    std::string name;
    int pull = 0;
    std::string result;
    float start = 0.0f, seconds = 0.0f;  // fight clock, s
    struct Sample {
      float t = 0.0f, health = 0.0f, shield = 0.0f, energy = 0.0f;
      std::string phase;
      bool breached = false, overclocked = false;
    };
    std::vector<Sample> trail;  // one a second
    struct Span {
      std::string name;
      float t0 = 0.0f, t1 = 0.0f;
      std::string detail;
    };
    std::vector<Span> phases;
    // Each mechanic: casts, hits or soaks, the answer it asks for.
    struct Mechanic {
      std::string name, answer;
      int casts = 0, handled = 0, missed = 0;
      std::string note;
    };
    std::vector<Mechanic> mechanics;
  };
  std::vector<BossReport> bosses;
  // Deaths so far, with their recaps.
  struct DeathNote {
    std::string hero, biggestFrom;
    int pull = 0;
    float lastFive = 0.0f;
    std::vector<std::pair<std::string, float>> sources;
  };
  std::vector<DeathNote> deathNotes() const {
    std::vector<DeathNote> out;
    for (const Recap& r : recaps) {
      out.push_back({r.hero, r.biggestFrom, r.pull, r.lastFive, r.sources});
    }
    return out;
  }
  float now() const { return tick / static_cast<float>(HZ); }
  void bossEvent(const std::string& what, const std::string& detail) {
    event("boss", "", what, detail);
  }

  void startPull(int pullIndex) {
    pull = pullIndex;
    pullTick = 0;
    pullDeaths = 0;
    attempt = pullIndex == lastPullIndex ? attempt + 1 : 1;
    lastPullIndex = pullIndex;
    inPull = true;
    pullOpened = false;
    sinceSample = 0;
    iEngaged = iHardCc = iSilenced = 0;
    for (auto& [id, h] : heroes) {
      h.hp.clear();
      h.lastCastSlot = -1;
      h.openCast = h.openChan = -1;
      h.openSpan.clear();
      totals(id, h.pullStart);
      h.pullAliveTicks = 0;
      cumulative(id, h.lastSample.data());
      cumulativeSlots(id, h.lastSlot);
      h.lastParts = cumulativeParts(id);
      h.iAlive = h.iCc = h.iCast = 0;
      h.iHpMin = 2.0f;
      h.iBelow50 = h.iBelow25 = 0;
      const Ledger L = ledgerOf(id);
      for (int s = 0; s < BUCKETS; s++) {
        h.lastBreaks[s] = L.breaks[s];
        h.lastHard[s] = L.kicksHard[s];
        h.lastSoft[s] = L.kicksSoft[s];
      }
      h.lastUses = usesOf(id);
      h.lastKit = L.kit;
      if (pilotCounts) h.lastPilot = pilotCounts(id);
      h.firstDamage = -1.0f;
      h.stoolTicks = 0;
      h.stoolAtOpen = false;
      h.lastX = players.at(id).x;
      h.lastY = players.at(id).y;
    }
    event("pull", "", "start", attempt > 1 ? "again" : "");
  }

  // Casts and channels as spans on the ability timeline: a "cast" event
  // from start to end, with how it ended (landed, or why it stopped); a
  // "channel" for a held button.
  void trackSpans(Hero& h, int castSlot, int chargeSlot) {
    const float now = tick / static_cast<float>(HZ);
    if (castSlot != h.openCast) {
      if (h.openCast >= 0) {
        event("cast", h.name, slotLabel(h, h.openCast),
              h.castWhy.empty() ? "landed" : h.castWhy, h.openCast,
              h.openCastT);
      }
      h.openCast = castSlot;
      h.openCastT = now;
      h.castWhy.clear();
    }
    if (chargeSlot != h.openChan) {
      if (h.openChan >= 0) {
        event("channel", h.name, slotLabel(h, h.openChan), "", h.openChan,
              h.openChanT);
      }
      h.openChan = chargeSlot;
      h.openChanT = now;
    }
  }

  // The pull attempt is over: "cleared", "wiped" or "timeout".
  void endPull(const char* result, float seconds) {
    if (sinceSample > 0) sample();
    for (auto& [id, h] : heroes) {
      if (h.openCast >= 0) h.castWhy = "pull over";
      trackSpans(h, -1, -1);
      for (const auto& [slot, t0] : h.openSpan) {
        event("span", h.name, slotLabel(h, slot), "pull over", slot, t0);
      }
      h.openSpan.clear();
    }
    event("pull", "", "end", result);
    inPull = false;
    PullRow row;
    row.pull = pull;
    row.attempt = attempt;
    row.result = result;
    row.seconds = seconds;
    row.deaths = pullDeaths;
    for (uint32_t id : order) {
      Hero& h = heroes[id];
      float now[6];
      totals(id, now);
      PullRow::PerHero ph;
      ph.name = h.name;
      ph.alive = h.pullAliveTicks / static_cast<float>(HZ);
      ph.dmg = now[0] - h.pullStart[0];
      ph.heal = now[1] - h.pullStart[1];
      ph.threat = now[2] - h.pullStart[2];
      ph.poise = now[3] - h.pullStart[3];
      ph.mitig = now[4] - h.pullStart[4];
      ph.amp = now[5] - h.pullStart[5];
      ph.firstDamage = h.firstDamage;
      ph.stool = h.stoolTicks / static_cast<float>(HZ);
      ph.stoolAtOpen = h.stoolAtOpen;
      row.heroes.push_back(ph);
    }
    pullRows.push_back(row);
  }

  // After every sim.step() of a pull.
  void step() {
    tick++;
    avoid.watchHolds(tick, players, abilities.effects());
    pullTick++;
    pullTicksTotal++;
    for (uint32_t id : order) {
      Hero& h = heroes[id];
      const Player& p = players.at(id);
      const auto& uses = abilities.slotUses[id];
      if (ruleOf) {
        const auto [rule, slot] = ruleOf(id);
        if (slot >= 0 && slot < SLOTS) h.ruleBySlot[slot] = rule;
      }
      std::array<bool, SLOTS> pressed{};
      for (int s = 0; s < SLOTS; s++) pressed[s] = uses[s] != h.lastUses[s];
      for (int s = 0; s < SLOTS; s++) {
        if (!pressed[s]) continue;
        event("press", h.name, slotLabel(h, s), abilities.takePressNote(id, s),
              s);
        events.back().rule = h.ruleBySlot[s];
      }
      {
        // New breaks and kicks, as events, by the button that did them.
        const Ledger L = ledgerOf(id);
        for (int s = 0; s < BUCKETS; s++) {
          for (int k = h.lastBreaks[s]; k < L.breaks[s]; k++) {
            event("break", h.name, slotLabel(h, s), "");
          }
          for (int k = h.lastHard[s]; k < L.kicksHard[s]; k++) {
            event("kick", h.name, slotLabel(h, s), "hard");
          }
          for (int k = h.lastSoft[s]; k < L.kicksSoft[s]; k++) {
            event("kick", h.name, slotLabel(h, s), "soft");
          }
          h.lastBreaks[s] = L.breaks[s];
          h.lastHard[s] = L.kicksHard[s];
          h.lastSoft[s] = L.kicksSoft[s];
        }
        for (const auto& [key, total] : L.kit) {
          h.kit[key] += total - h.lastKit[key];
          h.lastKit[key] = total;
        }
        if (pilotCounts) {
          for (const auto& [key, total] : pilotCounts(id)) {
            h.kit[key] += total - h.lastPilot[key];
            h.lastPilot[key] = total;
          }
        }
      }
      {
        const float mx = p.x - h.lastX, my = p.y - h.lastY;
        const float moved = std::sqrt(mx * mx + my * my);
        h.lastX = p.x;
        h.lastY = p.y;
        if (p.isAlive() && moved > 0.5f && moved < 60.0f) {  // not a teleport
          h.moveTicks++;
          h.moveDist += moved;
          namespace T = Arena::Tuning;
          const uint8_t ball = p.kitMode & T::MINA_BALL_MASK;
          if (p.characterId == Arena::CharacterId::Mina &&
              (ball == T::MINA_BALL_GROUND || ball == T::MINA_BALL_STUCK)) {
            const float bx = p.kitX - p.x, by = p.kitY - p.y;
            if (mx * bx + my * by >
                0.7f * moved * std::sqrt(bx * bx + by * by)) {
              h.chaseTicks++;
              h.chaseDist += moved;
            }
          }
        }
      }
      trackSpans(h, p.castSlot, p.chargeSlot);
      h.lastCastSlot = p.castSlot;
      h.lastUses = uses;
      const float hpNow =
          p.isDead() ? 0.0f : p.health / std::max(1.0f, p.maxHealth);
      h.hp.push_back(hpNow);
      while (static_cast<int>(h.hp.size()) > RECAP_TICKS + 1) h.hp.pop_front();
      h.iHpMin = std::min(h.iHpMin, hpNow);
      h.iMaxHp = p.maxHealth;
      if (p.isDead()) continue;
      if (hpNow < 0.5f) h.iBelow50++;
      if (hpNow < 0.25f) h.iBelow25++;
      h.fightTicks++;
      h.pullAliveTicks++;
      h.iAlive++;
      if (p.castSlot >= 0) h.iCast++;
      {
        const ActiveEffects& fx = abilities.effects().getPlayerEffects(id);
        bool hard = false;
        int nDebuffs = 0;
        bool cleansable = false;
        for (const EffectInstance& e : fx.effects) {
          const std::string name = EffectRegistry::get(e.type).name;
          if (EffectRegistry::getCategory(e.type) == EffectCategory::Debuff) {
            nDebuffs++;
            h.debuffStacks += e.stacks;
            h.debuffOn[name]++;
            const EffectDefinition& def = EffectRegistry::get(e.type);
            if (def.hasOpposite &&
                EffectRegistry::getCategory(def.oppositeEffect) != EffectCategory::Debuff &&
                !fx.hasEffect(EffectType::Doomed))
              cleansable = true;
          }
          if (e.type == EffectType::Stunned || e.type == EffectType::Grappled ||
              e.type == EffectType::Confused) {
            if (!hard) h.ccTakenBy[name + " by " + enemyName(e.creditId)]++;
            hard = true;
          } else if (e.type == EffectType::Silenced) {
            h.silenceTaken++;
          }
          if (EffectRegistry::getCategory(e.type) != EffectCategory::Buff)
            continue;
          h.buffTicks[name]++;
          const std::string from = label(e.creditId, e.creditSlot);
          h.buffFrom[name][from]++;
          auto g = heroes.find(e.creditId);
          if (g != heroes.end()) {
            g->second.givenAllies[name + " (" +
                                  slotLabel(g->second, e.creditSlot) + ")"]++;
          }
        }
        {
          int stacks = 0;
          std::string what;
          for (const EffectInstance& e : fx.effects) {
            const EffectDefinition& def = EffectRegistry::get(e.type);
            if (def.category != EffectCategory::Debuff || !def.hasOpposite ||
                EffectRegistry::getCategory(def.oppositeEffect) == EffectCategory::Debuff)
              continue;
            stacks += std::max(1, static_cast<int>(e.stacks));
            what += std::string(what.empty() ? "" : " ") + def.name + "x" + std::to_string(std::max(1, static_cast<int>(e.stacks)));
          }
          bool mend = false;
          for (uint32_t other : order) {
            const Player& q = players.at(other);
            if (q.characterId != Arena::CharacterId::Isaac || q.isDead()) continue;
            if (Kit* k = abilities.kitFor(q); k && k->lastingHealMs(q, id) > 0.0f) mend = true;
          }
          h.lastStacks = stacks;
          h.lastDebuffs = what;
          h.stackTrail.push_back(stacks);
          h.mendTrail.push_back(mend ? 1 : 0);
          while (static_cast<int>(h.stackTrail.size()) > RECAP_TICKS) h.stackTrail.pop_front();
          while (static_cast<int>(h.mendTrail.size()) > RECAP_TICKS) h.mendTrail.pop_front();
        }
        h.ccTaken += hard;
        h.iCc += hard;
        h.debuffAny += nDebuffs > 0;
        h.debuffCleansable += cleansable;
        h.debuffCount += nDebuffs;
      }
      for (int s = 1; s < SLOTS; s++) {
        if (h.timed[s] && p.cooldownMs[s] <= 0.0f) h.readyTicks[s]++;
      }
      namespace CI = Arena::CharacterId;
      if (p.characterId == CI::Mina) {
        const int heat = Arena::Tuning::minaHeat(p.resource);
        const int big = Arena::Tuning::minaBigHeat(p.resource);
        if (heat == 0 && h.lastHeat > 0) h.heatAtSpend.push_back(h.lastHeat);
        if (big == 0 && h.lastBig > 0) h.bigAtSpend.push_back(h.lastBig);
        h.lastHeat = heat;
        h.lastBig = big;
      } else if (p.characterId == CI::Zephyr) {
        if (pressed[12]) h.lastCalmTick = tick;
        if (pressed[8]) {
          h.lastHurricaneTick = tick;
          if (tick - h.lastCellTick < 8 * HZ) h.cellsWithHurricane++;
        }
        if (pressed[11]) {
          h.cells++;
          h.lastCellTick = tick;
          const int since = tick - h.lastCalmTick;
          if (since < 10 * HZ) {
            h.cellsAfterCalm++;
            h.calmToCell.push_back(since / static_cast<float>(HZ));
          }
          if (tick - h.lastHurricaneTick < 8 * HZ) h.cellsWithHurricane++;
        }
      } else if (p.characterId == CI::Isaac) {
        for (int s = 0; s < SLOTS; s++) {
          if (!pressed[s] || !isIsaacSave(s)) continue;
          // The ally it went to, as the kit reports it (0: into the
          // lantern, or it found no one).
          auto ct = abilities.castTarget.find(id);
          const uint32_t best = ct == abilities.castTarget.end() ? 0 : ct->second;
          if (!best || !players.count(best)) continue;
          const Player& q = players.at(best);
          const float bestFrac = q.health / std::max(1.0f, q.maxHealth);
          SaveWatch w;
          w.by = id;
          w.target = best;
          w.slot = s;
          w.tick = tick;
          w.pull = pull;
          w.hpAtCast = bestFrac;
          watching.push_back(w);
          h.saves++;
          lastSave[id] = w;
        }
      }
    }
    stepOpening();
    stepEnemies();
    if (++sinceSample >= HZ) sample();
    // Saves whose 4 s are up: judge them.
    for (auto it = watching.begin(); it != watching.end();) {
      if (tick - it->tick < SAVE_WATCH_TICKS) {
        ++it;
        continue;
      }
      finishSave(*it);
      it = watching.erase(it);
    }
    while (!hits.empty() && tick - hits.front().tick > RECAP_TICKS) hits.pop_front();
  }

  // A hero just went down.
  void death(uint32_t id) {
    Hero& h = heroes[id];
    const Player& p = players.at(id);
    Recap r;
    r.hero = h.name;
    r.pull = pull;
    r.second = pullTick / static_cast<float>(HZ);
    std::map<std::string, float> by;
    for (const Hit& hit : hits) {
      if (hit.playerId != id) continue;
      by[hit.source] += hit.amount;
      r.lastFive += hit.amount;
      if (hit.avoidable) r.avoidable += hit.amount;
      if (hit.amount > r.biggest) {
        r.biggest = hit.amount;
        r.biggestFrom = hit.source;
      }
    }
    for (auto& kv : by) r.sources.push_back(kv);
    std::sort(r.sources.begin(), r.sources.end(),
              [](auto& a, auto& b) { return a.second > b.second; });
    for (int k = 0; k <= 5; k++) {
      const int back = (5 - k) * HZ;
      const int idx = static_cast<int>(h.hp.size()) - 1 - back;
      r.hpTrail[k] = idx >= 0 && idx < static_cast<int>(h.hp.size())
                         ? h.hp[idx] : (h.hp.empty() ? 1.0f : h.hp.front());
    }
    for (int s = 1; s < SLOTS; s++) {
      if (h.timed[s] && p.cooldownMs[s] <= 0.0f) r.readyOwn.push_back(h.names[s]);
    }
    r.stacks = h.lastStacks;
    r.debuffs = h.lastDebuffs;
    for (int v : h.stackTrail) r.maxStacks = std::max(r.maxStacks, v);
    r.mending = !h.mendTrail.empty() && h.mendTrail.back();
    for (char v : h.mendTrail) r.mendingIn5 = r.mendingIn5 || v;
    for (uint32_t other : order) {
      const Player& q = players.at(other);
      if (q.characterId != Arena::CharacterId::Isaac) continue;
      const Hero& isaac = heroes[other];
      if (q.isDead()) {
        r.isaacSaves.push_back("(Isaac is down)");
      } else {
        r.healerDistance = std::hypot(q.x - p.x, q.y - p.y);
        for (int s = 0; s < SLOTS; s++) {
          if (!isIsaacSave(s) || !isaac.exists[s]) continue;
          char buf[96];
          if (q.cooldownMs[s] <= 0.0f) {
            if (isaac.names[s] == "Last Light") r.lastLightReady = true;
            if (isaac.names[s] == "Sanctuary") r.sanctuaryReady = true;
            std::snprintf(buf, sizeof buf, "%s ready", isaac.names[s].c_str());
          } else {
            std::snprintf(buf, sizeof buf, "%s %.0fs", isaac.names[s].c_str(),
                          q.cooldownMs[s] / 1000.0f);
          }
          r.isaacSaves.push_back(buf);
        }
      }
      auto ls = lastSave.find(other);
      if (ls != lastSave.end()) {
        char buf[160];
        std::snprintf(buf, sizeof buf, "%s on %s (at %.0f%%) %.1fs before",
                      isaac.names[ls->second.slot].c_str(),
                      heroes[ls->second.target].name.c_str(),
                      100.0f * ls->second.hpAtCast,
                      (tick - ls->second.tick) / static_cast<float>(HZ));
        r.lastSave = buf;
      }
    }
    for (SaveWatch& w : watching) {
      if (w.target == id) w.died = true;
    }
    recaps.push_back(r);
    pullDeaths++;
    event("death", h.name, "", r.biggestFrom);
  }

  void finish() {
    for (SaveWatch& w : watching) finishSave(w);
    watching.clear();
  }

  // Every hero's ledger must balance: what came at them, plus what made it
  // bigger, is what they lost, what went past their last health, and what
  // was kept off. A gap means damage reached health by a path the ledger
  // does not book.
  struct Balance {
    std::string hero;
    float in = 0, lost = 0, kept = 0, gap = 0;
  };
  std::vector<Balance> balances() const {
    std::vector<Balance> out;
    for (uint32_t id : order) {
      const Ledger L = ledgerOf(id);
      Balance b;
      b.hero = heroes.at(id).name;
      b.in = L.rawIn + L.ampOnMe;
      b.lost = L.taken + L.overkill;
      for (int k = 0; k < AbilitySystem::MIT_KINDS; k++)
        b.kept += L.mitigatedOnMe[k];
      b.gap = b.in - b.lost - b.kept;
      out.push_back(b);
    }
    return out;
  }
  // Within 0.1% (float sums over a run), or under 1 point.
  bool balanced() const {
    for (const Balance& b : balances()) {
      if (std::fabs(b.gap) > std::max(1.0f, 0.001f * b.in)) return false;
    }
    return true;
  }

  // One run's headline numbers, flat, for --seeds to average.
  void summarize(std::map<std::string, double>& out) const {
    for (const PullRow& r : pullRows) {
      if (r.attempt > 1) continue;
      out["pull " + std::to_string(r.pull) + " seconds"] = r.seconds;
      out["pull " + std::to_string(r.pull) + " cleared"] =
          r.result == "cleared";
    }
    out["deaths"] = static_cast<double>(recaps.size());
    out["health lost"] = avoid.lostInPulls;
    for (const auto& [source, amount] : lostBySource) {
      out["health lost: " + source] = amount;
    }
    {
      const Avoidance::Totals all = avoid.totals(0);
      const double minutes = std::max(1.0, pullTicksTotal / (60.0 * HZ));
      out["avoidable % of taken"] =
          avoid.lostInPulls > 0 ? 100.0 * all.avoid / avoid.lostInPulls : 0.0;
      out["avoidable % of mechanic dmg"] =
          all.mechanic > 0 ? 100.0 * all.avoid / all.mechanic : 0.0;
      out["avoidable hits"] = all.avoidHits;
      out["avoidable hits /min"] = all.avoidHits / minutes;
      out["mechanic % of taken"] =
          avoid.lostInPulls > 0 ? 100.0 * all.mechanic / avoid.lostInPulls
                                : 0.0;
      int mostly = 0;
      for (const Recap& r : recaps) {
        if (r.lastFive > 0 && r.avoidable > 0.5f * r.lastFive) mostly++;
      }
      out["deaths mostly avoidable"] = mostly;
    }
    out["enemies hard CC'd %"] = 100.0 * ccTicks / std::max(1, engagedTicks);
    out["enemies open %"] = 100.0 * openTicks / std::max(1, engagedTicks);
    out["pack gathered %"] = 100.0 * gatheredTicks / std::max(1, packTicks);
    out["pack spread"] = spreadSum / std::max(1, packTicks);
    for (uint32_t id : order) {
      const Hero& h = heroes.at(id);
      const Ledger L = ledgerOf(id);
      float now[Series::AMOUNTS];
      cumulative(id, now);
      const double secs = std::max(1.0, h.fightTicks / static_cast<double>(HZ));
      const std::string n = h.name + " ";
      out[n + "DPS"] = now[0] / secs;
      out[n + "HPS"] = now[1] / secs;
      out[n + "TPS"] = now[3] / secs;
      out[n + "PPS"] = now[4] / secs;
      out[n + "mitigation given /s"] = now[5] / secs;
      out[n + "amp given /s"] = now[6] / secs;
      out[n + "taken /s"] = now[7] / secs;
      out[n + "mitigated on me %"] =
          L.rawIn > 0 ? 100.0 * now[9] / L.rawIn : 0.0;
      out[n + "hard CC'd %"] = 100.0 * h.ccTaken / std::max(1, h.fightTicks);
      {
        const Avoidance::Totals t = avoid.totals(id);
        auto lost = avoid.lostBy.find(id);
        const double all = lost != avoid.lostBy.end() ? lost->second : 0.0;
        out[n + "avoidable % of taken"] = all > 0 ? 100.0 * t.avoid / all : 0.0;
      }
      out[n + "debuffed %"] = 100.0 * h.debuffAny / std::max(1, h.fightTicks);
      out[n + "cleansable debuff %"] =
          100.0 * h.debuffCleansable / std::max(1, h.fightTicks);
      out[n + "debuffs (avg)"] =
          static_cast<double>(h.debuffCount) / std::max(1, h.fightTicks);
      out[n + "casts fizzled"] = h.fizzled;
      out[n + "buttons used"] = buttons(id).first;
      float dmg = 0, open = 0;
      for (int s = 0; s < BUCKETS; s++) {
        dmg += L.damage[s];
        open += L.intoOpening[s];
      }
      out[n + "into opening %"] = dmg > 0 ? 100.0 * open / dmg : 0.0;
    }
  }

  // The text report.
  void print() const {
    printPulls();
    std::printf("\n  per hero, per second alive in a fight:\n");
    std::printf(
        "    %-8s %6s %6s %6s %6s %6s %5s %5s %5s %6s %5s %9s %7s %8s\n",
        "hero", "fight", "DPS", "HPS", "TPS", "PPS", "open%", "over%", "eaten",
        "taken", "brk", "kick h/s", "buttons", "fiz/cc/mv");
    for (uint32_t id : order) {
      const Hero& h = heroes.at(id);
      const Ledger L = ledgerOf(id);
      const float secs = std::max(1.0f, h.fightTicks / static_cast<float>(HZ));
      float dmg = 0, open = 0, heal = 0, over = 0, eaten = 0, poise = 0,
            threat = 0;
      int brk = 0, hard = 0, soft = 0;
      for (int s = 0; s < BUCKETS; s++) {
        dmg += L.damage[s];
        open += L.intoOpening[s];
        heal += L.heal[s];
        over += L.overheal[s];
        eaten += L.healEaten[s];
        poise += L.poise[s];
        threat += L.threat[s];
        brk += L.breaks[s];
        hard += L.kicksHard[s];
        soft += L.kicksSoft[s];
      }
      const auto [used, total] = buttons(id);
      std::printf(
          "    %-8s %5.0fs %6.0f %6.0f %6.0f %6.1f %4.0f%% %4.0f%% %5.0f "
          "%6.0f %5d %4d/%-4d %3d/%-3d %d/%d/%d\n",
          h.name.c_str(), secs, dmg / secs, heal / secs, threat / secs,
          poise / secs, dmg > 0 ? 100.0f * open / dmg : 0.0f,
          heal + over > 0 ? 100.0f * over / (heal + over) : 0.0f, eaten,
          L.taken / secs, brk, hard, soft, used, total, h.fizzled,
          h.cancelledByCc, h.movedOff);
    }
    std::printf(
        "    (TPS threat, PPS poise; open%%: damage into a stunned, "
        "airborne, grappled or Off Balance enemy;\n"
        "     kick h/s: casts stopped hard (lockout) / soft; "
        "fiz/cc/mv: casts that fizzled / were stopped by control or a "
        "push / the hero moved off)\n");

    std::printf(
        "  mitigation (what came at each hero and what kept it off) and "
        "damage amps:\n");
    for (uint32_t id : order) {
      const Hero& h = heroes.at(id);
      const Ledger L = ledgerOf(id);
      const float secs = std::max(1.0f, h.fightTicks / static_cast<float>(HZ));
      float onMe = 0, gave = 0, amp = 0;
      for (int k = 0; k < AbilitySystem::MIT_KINDS; k++)
        onMe += L.mitigatedOnMe[k];
      for (int s = 0; s < BUCKETS; s++) {
        gave += L.mitigated[s];
        amp += L.amp[s];
      }
      std::printf("    %-8s in %.0f, %.0f%% mitigated:", h.name.c_str(),
                  L.rawIn, L.rawIn > 0 ? 100.0f * onMe / L.rawIn : 0.0f);
      printShares(L.mitigatedOnMe, AbilitySystem::MIT_KINDS, onMe,
                  &AbilitySystem::mitigationKindName);
      std::printf("\n             gave mitigation %.0f/s (%.0f/s to allies):",
                  gave / secs, L.mitigatedForAllies / secs);
      printSlots(h, L.mitigated, gave);
      std::printf(
          "\n             gave amp %.0f/s (%.0f/s to allies), got %.0f/s "
          "from allies:",
          amp / secs, L.ampToAllies / secs, L.ampReceived / secs);
      printShares(L.ampByKind, AbilitySystem::AMP_KINDS, amp,
                  &AbilitySystem::ampKindName);
      std::printf("\n");
    }

    std::printf("  control:\n");
    const float eng = std::max(1, engagedTicks) / static_cast<float>(HZ);
    std::printf(
        "    enemies hard CC'd %.0f%% of engaged time (%.1fs of %.0fs; "
        "%.0fs on CC-immune anchors left out), silenced %.0f%%; "
        "%.1fs from no hero\n",
        100.0f * ccTicks / std::max(1, engagedTicks),
        ccTicks / static_cast<float>(HZ), eng,
        immuneTicks / static_cast<float>(HZ),
        100.0f * silenceTicks / std::max(1, engagedTicks),
        ccUnowned / static_cast<float>(HZ));
    std::printf(
        "    enemies open (stunned, grappled, airborne or Off Balance) %.0f%% "
        "of engaged time: a hero's open%% above that lines damage up with "
        "openings\n",
        100.0f * openTicks / std::max(1, engagedTicks));
    if (packTicks > 0) {
      std::printf(
          "    pack (3+ engaged, %.0fs): %.1f enemies, %.0f from its centre on "
          "average, %.1f within %.0f of one enemy; gathered (3/4 of it that "
          "close) %.0f%% of the time\n",
          packTicks / static_cast<float>(HZ), packSizeSum / packTicks,
          spreadSum / packTicks, groupSum / packTicks, GATHER,
          100.0 * gatheredTicks / packTicks);
    }
    for (uint32_t id : order) {
      const Hero& h = heroes.at(id);
      const Ledger L = ledgerOf(id);
      // Enemies hit per press (a zone's ticks each count, so it reads as
      // enemy-hits per press), for buttons pressed 3+ times that hit.
      const auto uses = usesOf(id);
      std::vector<std::pair<float, std::string>> per;
      for (int s = 0; s < SLOTS; s++) {
        if (uses[s] >= 3 && L.hits[s] > 0)
          per.push_back(
              {L.hits[s] / static_cast<float>(uses[s]), slotLabel(h, s)});
      }
      std::sort(per.rbegin(), per.rend());
      std::string line;
      for (auto& [v, name] : per) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%s%s %.1f", line.empty() ? "" : ", ",
                      name.c_str(), v);
        line += buf;
      }
      std::printf("    %-8s enemies hit a press: %s\n", h.name.c_str(),
                  line.empty() ? "none" : line.c_str());
    }
    for (uint32_t id : order) {
      const Hero& h = heroes.at(id);
      const Ledger L = ledgerOf(id);
      std::string cc, sil, hard, soft, taken, stops;
      for (int s = 0; s < BUCKETS; s++) {
        appendTicks(cc, slotLabel(h, s), h.ccGiven[s]);
        appendTicks(sil, slotLabel(h, s), h.silenceGiven[s]);
        appendCount(hard, slotLabel(h, s), L.kicksHard[s]);
        appendCount(soft, slotLabel(h, s), L.kicksSoft[s]);
      }
      for (const auto& [why, n] : h.ccTakenBy) appendTicks(taken, why, n);
      for (const auto& [why, n] : h.castStops) appendCount(stops, why, n);
      const float fight = std::max(1, h.fightTicks);
      std::printf("    %s\n", h.name.c_str());
      std::printf("      CC on enemies: %s; silence: %s\n", orNone(cc).c_str(),
                  orNone(sil).c_str());
      std::printf("      interrupts hard: %s; soft: %s\n", orNone(hard).c_str(),
                  orNone(soft).c_str());
      std::printf("      hard CC'd %.1f%% of fight (%s), silenced %.1f%%\n",
                  100.0f * h.ccTaken / fight, orNone(taken).c_str(),
                  100.0f * h.silenceTaken / fight);
      std::printf("      casts stopped: %s\n", orNone(stops).c_str());
    }

    std::printf("  damage by target (thug enforcer hexer hulk ringleader pylon):\n");
    for (uint32_t id : order) {
      const Ledger L = ledgerOf(id);
      float sum = 0;
      for (int m = 1; m < Arena::INSTANCE_MOB_COUNT; m++) sum += L.damageToMob[m];
      std::printf("    %-8s", heroes.at(id).name.c_str());
      for (int m = 1; m < Arena::INSTANCE_MOB_COUNT; m++) {
        std::printf(" %4.0f%%", sum > 0 ? 100.0f * L.damageToMob[m] / sum : 0.0f);
      }
      std::printf("\n");
    }
    std::printf(
        "  abilities (presses, then what they did; idle: share and "
        "seconds of fight time it sat off cooldown, unpressed):\n");
    for (uint32_t id : order) {
      const Hero& h = heroes.at(id);
      const Ledger L = ledgerOf(id);
      const auto& uses = usesOf(id);
      std::printf("    %s\n", h.name.c_str());
      for (int s = 0; s < BUCKETS; s++) {
        const bool other = s >= SLOTS;
        if (!other && !h.exists[s]) continue;
        const uint32_t n = other ? 0 : uses[s];
        std::string what;
        char buf[96];
        auto add = [&](const char* fmt, double v) {
          if (v <= 0.5) return;
          std::snprintf(buf, sizeof buf, fmt, v);
          what += buf;
        };
        add(" dmg %.0f", L.damage[s]);
        add(" heal %.0f", L.heal[s]);
        add(" overheal %.0f", L.overheal[s]);
        add(" eaten %.0f", L.healEaten[s]);
        add(" threat %.0f", L.threat[s]);
        add(" mitigated %.0f", L.mitigated[s]);
        add(" amp %.0f", L.amp[s]);
        add(" poise %.0f", L.poise[s]);
        add(" breaks %.0f", L.breaks[s]);
        add(" hard kicks %.0f", L.kicksHard[s]);
        add(" soft kicks %.0f", L.kicksSoft[s]);
        add(" CC %.1fs", h.ccGiven[s] / static_cast<double>(HZ));
        add(" silence %.1fs", h.silenceGiven[s] / static_cast<double>(HZ));
        if (other && what.empty()) continue;
        const float idle = !other && h.timed[s] && h.fightTicks
                               ? 100.0f * h.readyTicks[s] / h.fightTicks : -1.0f;
        if (other) {
          std::printf(
              "      %-22s %5s %14s%s\n",
              s == Ledger::BREAK ? "(poise break)" : "(passive, guards)", "",
              "", what.c_str());
        } else if (idle >= 0.0f) {
          std::printf("      %-22s %5u  idle %3.0f%% %4.0fs%s\n",
                      h.names[s].c_str(), n, idle,
                      h.readyTicks[s] / static_cast<float>(HZ), what.c_str());
        } else {
          std::printf("      %-22s %5u %14s%s\n", h.names[s].c_str(), n, "",
                      what.c_str());
        }
      }
    }
    std::printf(
        "  buff uptime (share of fight time alive; from whom) and "
        "effects given (seconds summed over targets):\n");
    for (uint32_t id : order) {
      const Hero& h = heroes.at(id);
      const float fight = std::max(1, h.fightTicks);
      std::printf("    %s:", h.name.c_str());
      if (h.buffTicks.empty()) std::printf(" (none)");
      for (const auto& [name, ticks] : h.buffTicks) {
        std::printf(" %s %.0f%%", name.c_str(), 100.0f * ticks / fight);
        std::string from;
        for (const auto& [who, n] : h.buffFrom.at(name))
          appendTicks(from, who, n);
        std::printf(" (%s);", from.c_str());
      }
      std::string allies, foes;
      for (const auto& [k, n] : h.givenAllies) appendTicks(allies, k, n);
      for (const auto& [k, n] : h.givenEnemies) appendTicks(foes, k, n);
      std::printf("\n      gave heroes: %s\n      gave enemies: %s\n",
                  orNone(allies).c_str(), orNone(foes).c_str());
    }
    std::printf("    debuffs on engaged enemies (share of enemy time):");
    for (const auto& [name, n] : debuffTicks) {
      std::printf(" %s %.0f%%;", name.c_str(),
                  100.0f * n / std::max(1, engagedTicks + immuneTicks));
    }
    std::printf("\n");
    printSignals();
    {
      float worst = 0.0f;
      for (const Balance& b : balances()) {
        worst = std::max(worst, std::fabs(b.gap) / std::max(1.0f, b.in));
      }
      if (balanced()) {
        std::printf("  ledger balance: ok (largest gap %.3f%%)\n",
                    100.0f * worst);
      } else {
        std::printf("  LEDGER OUT OF BALANCE:");
        for (const Balance& b : balances()) {
          std::printf(" %s in %.0f lost %.0f kept %.0f gap %.0f;",
                      b.hero.c_str(), b.in, b.lost, b.kept, b.gap);
        }
        std::printf("\n");
      }
    }
    if (!recaps.empty()) std::printf("  deaths:\n");
    for (const Recap& r : recaps) {
      std::printf("    %s, pull %d at %.1fs. Health 5s..0s:", r.hero.c_str(),
                  r.pull, r.second);
      for (float f : r.hpTrail) std::printf(" %.0f%%", 100.0f * f);
      std::printf("\n      last 5s:");
      for (size_t k = 0; k < r.sources.size() && k < 4; k++) {
        std::printf(" %s %.0f;", r.sources[k].first.c_str(), r.sources[k].second);
      }
      std::printf(" biggest %.0f from %s\n", r.biggest, r.biggestFrom.c_str());
      std::printf("      own ready:");
      for (const std::string& s : r.readyOwn) std::printf(" %s,", s.c_str());
      std::printf("\n      Isaac (%.0f px):", r.healerDistance);
      for (const std::string& s : r.isaacSaves) std::printf(" %s,", s.c_str());
      if (!r.lastSave.empty()) std::printf(" last save %s", r.lastSave.c_str());
      std::printf("\n      avoidable in the last 5s: %.0f of %.0f\n",
                  r.avoidable, r.lastFive);
    }
    printAvoidance();
  }

  // The same, for scripts: --metrics FILE.
  void writeJson(FILE* f) const {
    std::fprintf(f, "\"metricsVersion\": 5,\n");
    writeSeries(f);
    std::fprintf(f, ",\n");
    writeEvents(f);
    std::fprintf(f, ",\n");
    writeHits(f);
    std::fprintf(f, ",\n\"balance\": [");
    {
      const auto bs = balances();
      for (size_t i = 0; i < bs.size(); i++) {
        std::fprintf(f,
                     "%s{\"hero\": \"%s\", \"in\": %.1f, \"lost\": %.1f, "
                     "\"kept\": %.1f, \"gap\": %.2f}",
                     i ? ", " : "", jsonEscape(bs[i].hero).c_str(), bs[i].in,
                     bs[i].lost, bs[i].kept, bs[i].gap);
      }
    }
    std::fprintf(f, "],\n\"pullHeroes\": [");
    for (size_t i = 0; i < pullRows.size(); i++) {
      const PullRow& r = pullRows[i];
      std::fprintf(f,
                   "%s\n  {\"pull\": %d, \"attempt\": %d, \"result\": \"%s\", "
                   "\"seconds\": %.1f, \"deaths\": %d, \"heroes\": [",
                   i ? "," : "", r.pull, r.attempt, r.result.c_str(), r.seconds,
                   r.deaths);
      for (size_t k = 0; k < r.heroes.size(); k++) {
        const PullRow::PerHero& p = r.heroes[k];
        const float a = std::max(1.0f, p.alive);
        std::fprintf(f,
                     "%s{\"name\": \"%s\", \"alive\": %.1f, \"dps\": %.1f, "
                     "\"hps\": %.1f, \"tps\": %.1f, \"pps\": %.2f, "
                     "\"mitigationPs\": %.1f, \"ampPs\": %.1f, "
                     "\"firstDamage\": %.1f, \"stool\": %.1f, "
                     "\"stoolAtOpen\": %s}",
                     k ? ", " : "", jsonEscape(p.name).c_str(), p.alive,
                     p.dmg / a, p.heal / a, p.threat / a, p.poise / a,
                     p.mitig / a, p.amp / a, p.firstDamage, p.stool,
                     p.stoolAtOpen ? "true" : "false");
      }
      std::fprintf(f, "]}");
    }
    std::fprintf(f,
                 "],\n\"enemyControl\": {\"engagedSeconds\": %.1f, "
                 "\"immuneSeconds\": %.1f, \"hardCcSeconds\": %.1f, "
                 "\"hardCcShare\": %.3f, \"silenceSeconds\": %.1f, "
                 "\"fromNoHeroSeconds\": %.1f, \"debuffSeconds\": ",
                 engagedTicks / static_cast<float>(HZ),
                 immuneTicks / static_cast<float>(HZ),
                 ccTicks / static_cast<float>(HZ),
                 ccTicks / static_cast<float>(std::max(1, engagedTicks)),
                 silenceTicks / static_cast<float>(HZ),
                 ccUnowned / static_cast<float>(HZ));
    writeTicks(f, debuffTicks);
    std::fprintf(f, "},\n\"heroes\": [\n");
    for (size_t i = 0; i < order.size(); i++) {
      const uint32_t id = order[i];
      const Hero& h = heroes.at(id);
      const Ledger L = ledgerOf(id);
      const auto& uses = usesOf(id);
      const auto [used, total] = buttons(id);
      std::fprintf(
          f,
          "  {\"name\": \"%s\", \"fightSeconds\": %.1f, \"taken\": %.0f, "
          "\"selfPrevented\": %.0f, \"shieldedOnMe\": %.0f, "
          "\"buttonsUsed\": %d, \"buttons\": %d, \"castsFizzled\": %d, "
          "\"castsCancelledByCc\": %d, \"rawIn\": %.0f, "
          "\"mitigationForAllies\": %.0f, \"ampToAllies\": %.0f, "
          "\"ampReceived\": %.0f, \"ccTakenSeconds\": %.1f, "
          "\"silenceTakenSeconds\": %.1f, \"ampOnMe\": %.0f, "
          "\"overkill\": %.0f, \"castsMovedOff\": %d, \"damageToMob\": {",
          jsonEscape(h.name).c_str(), h.fightTicks / static_cast<float>(HZ),
          L.taken, L.selfPrevented, L.shieldedOnMe, used, total, h.fizzled,
          h.cancelledByCc, L.rawIn, L.mitigatedForAllies, L.ampToAllies,
          L.ampReceived, h.ccTaken / static_cast<float>(HZ),
          h.silenceTaken / static_cast<float>(HZ), L.ampOnMe, L.overkill,
          h.movedOff);
      for (int m = 1; m < Arena::INSTANCE_MOB_COUNT; m++) {
        std::fprintf(f, "%s\"%s\": %.0f", m > 1 ? ", " : "",
                     Arena::instanceMobDef(static_cast<Arena::InstanceMob>(m)).key,
                     L.damageToMob[m]);
      }
      std::fprintf(f, "},\n   \"mitigatedOnMe\": {");
      for (int k = 0; k < AbilitySystem::MIT_KINDS; k++) {
        std::fprintf(f, "%s\"%s\": %.0f", k ? ", " : "",
                     AbilitySystem::mitigationKindName(k), L.mitigatedOnMe[k]);
      }
      std::fprintf(f, "}, \"ampByKind\": {");
      for (int k = 0; k < AbilitySystem::AMP_KINDS; k++) {
        std::fprintf(f, "%s\"%s\": %.0f", k ? ", " : "",
                     AbilitySystem::ampKindName(k), L.ampByKind[k]);
      }
      std::fprintf(f, "},\n   \"ccTakenBy\": ");
      writeTicks(f, h.ccTakenBy);
      std::fprintf(f, ", \"castStops\": {");
      bool first = true;
      for (const auto& [why, n] : h.castStops) {
        std::fprintf(f, "%s\"%s\": %d", first ? "" : ", ",
                     jsonEscape(why).c_str(), n);
        first = false;
      }
      std::fprintf(f, "},\n   \"buffUptime\": {");
      first = true;
      for (const auto& [name, n] : h.buffTicks) {
        std::fprintf(f, "%s\"%s\": {\"share\": %.3f, \"from\": ",
                     first ? "" : ", ", jsonEscape(name).c_str(),
                     n / static_cast<float>(std::max(1, h.fightTicks)));
        writeTicks(f, h.buffFrom.at(name));
        std::fprintf(f, "}");
        first = false;
      }
      {
        const float ft = static_cast<float>(std::max(1, h.fightTicks));
        std::fprintf(f,
                     "},\n   \"debuffs\": {\"anyShare\": %.3f, \"cleansableShare\": %.3f, "
                     "\"avgCount\": %.3f, \"avgStacks\": %.3f, \"share\": {",
                     h.debuffAny / ft, h.debuffCleansable / ft, h.debuffCount / ft,
                     h.debuffStacks / ft);
        first = true;
        for (const auto& [name, n] : h.debuffOn) {
          std::fprintf(f, "%s\"%s\": %.3f", first ? "" : ", ", jsonEscape(name).c_str(),
                       n / ft);
          first = false;
        }
      }
      std::fprintf(f, "}}");  // the share map, then debuffs
      std::fprintf(f, ",\n   \"gaveHeroes\": ");
      writeTicks(f, h.givenAllies);
      std::fprintf(f, ", \"gaveEnemies\": ");
      writeTicks(f, h.givenEnemies);
      std::fprintf(f, ",\n   \"signals\": {");
      writeSignals(f, h);
      // The spells one button chooses between: name and text, for the viewer.
      if (h.characterId == Arena::CharacterId::Valthor) {
        std::fprintf(f, "},\n   \"spells\": [");
        for (int s = 1; s <= Arena::Tuning::VALTHOR_SPELLS; s++) {
          const Arena::ValthorSpellText text = Arena::valthorSpellText(s);
          std::fprintf(f, "%s{\"name\": \"%s\", \"desc\": \"%s\"}",
                       s > 1 ? ", " : "", jsonEscape(text.name).c_str(),
                       jsonEscape(text.description).c_str());
        }
        std::fprintf(f, "],\n   \"kitButtons\": [");
      } else {
        std::fprintf(f, "},\n   \"kitButtons\": [");
      }
      {
        const Arena::KitInfo* kit = Arena::kitInfo(h.characterId);
        bool firstButton = true;
        for (int s = 0; kit && s < SLOTS; s++) {
          const Arena::AbilityInfo* a = Arena::slotAbility(*kit, s);
          if (!a || !h.exists[s]) continue;
          std::fprintf(
              f,
              "%s{\"slot\": %d, \"name\": \"%s\", \"icon\": \"%s\", "
              "\"castMs\": %.0f, \"cooldownMs\": %.0f, \"onGcd\": %s, "
              "\"mode\": %d, \"desc\": \"%s\"}",
              firstButton ? "" : ", ", s, jsonEscape(h.names[s]).c_str(),
              a->icon ? jsonEscape(a->icon).c_str() : "", a->castMs,
              a->cooldownMs, a->onGcd ? "true" : "false",
              static_cast<int>(a->mode),
              a->description ? jsonEscape(a->description).c_str() : "");
          firstButton = false;
        }
        std::fprintf(
            f, "],\n   \"passive\": {\"name\": \"%s\", \"desc\": \"%s\"}",
            kit && kit->passiveName ? jsonEscape(kit->passiveName).c_str() : "",
            kit && kit->passiveDescription
                ? jsonEscape(kit->passiveDescription).c_str()
                : "");
      }
      std::fprintf(f,
                   ",\n   \"movement\": {\"movingSeconds\": %.1f, "
                   "\"distance\": %.0f, \"chasingBallSeconds\": %.1f, "
                   "\"chasingBallDistance\": %.0f}",
                   h.moveTicks / static_cast<float>(HZ), h.moveDist,
                   h.chaseTicks / static_cast<float>(HZ), h.chaseDist);
      std::fprintf(f, ",\n   \"kit\": {");
      {
        bool firstKey = true;
        for (const auto& [key, v] : h.kit) {
          std::fprintf(f, "%s\"%s\": %.2f", firstKey ? "" : ", ",
                       jsonEscape(key).c_str(), v);
          firstKey = false;
        }
      }
      std::fprintf(f, "},\n   \"abilities\": [");
      first = true;
      for (int s = 0; s < BUCKETS; s++) {
        const bool other = s >= SLOTS;
        if (!other && !h.exists[s]) continue;
        std::fprintf(
            f,
            "%s\n    {\"slot\": %d, \"name\": \"%s\", \"uses\": %u, "
            "\"readySeconds\": %.1f, \"damage\": %.0f, \"intoOpening\": %.0f, "
            "\"heal\": %.0f, \"overheal\": %.0f, \"healEaten\": %.0f, "
            "\"prevented\": %.0f, \"threat\": %.0f, \"mitigated\": %.0f, "
            "\"amp\": %.0f, \"poise\": %.0f, \"breaks\": %d, "
            "\"kicksHard\": %d, \"kicksSoft\": %d, \"ccSeconds\": %.1f, "
            "\"silenceSeconds\": %.1f, \"hits\": %d, \"hitTicks\": %d}",
            first ? "" : ",", s == Ledger::BREAK ? -2 : (other ? -1 : s),
            s == Ledger::BREAK
                ? "(poise break)"
                : (other ? "(passive)" : jsonEscape(h.names[s]).c_str()),
            other ? 0u : uses[s],
            other ? 0.0f : h.readyTicks[s] / static_cast<float>(HZ),
            L.damage[s], L.intoOpening[s], L.heal[s], L.overheal[s],
            L.healEaten[s], L.prevented[s], L.threat[s], L.mitigated[s],
            L.amp[s], L.poise[s], L.breaks[s], L.kicksHard[s], L.kicksSoft[s],
            h.ccGiven[s] / static_cast<float>(HZ),
            h.silenceGiven[s] / static_cast<float>(HZ), L.hits[s],
            L.hitTicks[s]);
        first = false;
      }
      std::fprintf(f, "]}%s\n", i + 1 < order.size() ? "," : "");
    }
    std::fprintf(f, "],\n\"deaths\": [");
    for (size_t i = 0; i < recaps.size(); i++) {
      const Recap& r = recaps[i];
      std::fprintf(f, "%s\n  {\"hero\": \"%s\", \"pull\": %d, \"second\": %.1f, "
                   "\"biggest\": %.0f, \"biggestFrom\": \"%s\", \"hpTrail\": [",
                   i ? "," : "", jsonEscape(r.hero).c_str(), r.pull, r.second,
                   r.biggest, jsonEscape(r.biggestFrom).c_str());
      for (int k = 0; k < 6; k++) std::fprintf(f, "%s%.2f", k ? ", " : "", r.hpTrail[k]);
      std::fprintf(f, "], \"sources\": {");
      for (size_t k = 0; k < r.sources.size(); k++) {
        std::fprintf(f, "%s\"%s\": %.0f", k ? ", " : "",
                     jsonEscape(r.sources[k].first).c_str(), r.sources[k].second);
      }
      std::fprintf(f, "}, \"readyOwn\": [");
      for (size_t k = 0; k < r.readyOwn.size(); k++) {
        std::fprintf(f, "%s\"%s\"", k ? ", " : "", jsonEscape(r.readyOwn[k]).c_str());
      }
      std::fprintf(f, "], \"isaac\": [");
      for (size_t k = 0; k < r.isaacSaves.size(); k++) {
        std::fprintf(f, "%s\"%s\"", k ? ", " : "", jsonEscape(r.isaacSaves[k]).c_str());
      }
      std::fprintf(f,
                   "], \"isaacDistance\": %.0f, \"lastSave\": \"%s\", "
                   "\"avoidable\": %.0f, \"lastFive\": %.0f, \"stacks\": %d, "
                   "\"maxStacks\": %d, \"debuffs\": \"%s\", \"mending\": %s, "
                   "\"mendingIn5\": %s}",
                   r.healerDistance, jsonEscape(r.lastSave).c_str(),
                   r.avoidable, r.lastFive, r.stacks, r.maxStacks,
                   jsonEscape(r.debuffs).c_str(), r.mending ? "true" : "false",
                   r.mendingIn5 ? "true" : "false");
    }
    std::fprintf(f, "],\n");
    writeBosses(f);
    std::fprintf(f, ",\n");
    writeAvoidance(f);
    std::fprintf(f, "\n");
  }

  void writeBosses(FILE* f) const {
    std::fprintf(f, "\"bosses\": [");
    for (size_t i = 0; i < bosses.size(); i++) {
      const BossReport& b = bosses[i];
      std::fprintf(f,
                   "%s\n  {\"name\": \"%s\", \"pull\": %d, \"result\": \"%s\", "
                   "\"start\": %.1f, \"seconds\": %.1f, \"trail\": [",
                   i ? "," : "", jsonEscape(b.name).c_str(), b.pull,
                   jsonEscape(b.result).c_str(), b.start, b.seconds);
      for (size_t k = 0; k < b.trail.size(); k++) {
        const BossReport::Sample& s = b.trail[k];
        std::fprintf(f,
                     "%s{\"t\": %.1f, \"health\": %.3f, \"shield\": %.3f, "
                     "\"energy\": %.2f, \"phase\": \"%s\", \"breached\": %s, "
                     "\"overclocked\": %s}",
                     k ? "," : "", s.t, s.health, s.shield, s.energy,
                     s.phase.c_str(), s.breached ? "true" : "false",
                     s.overclocked ? "true" : "false");
      }
      std::fprintf(f, "], \"phases\": [");
      for (size_t k = 0; k < b.phases.size(); k++) {
        const BossReport::Span& s = b.phases[k];
        std::fprintf(f, "%s{\"name\": \"%s\", \"t0\": %.1f, \"t1\": %.1f, "
                     "\"detail\": \"%s\"}",
                     k ? "," : "", jsonEscape(s.name).c_str(), s.t0, s.t1,
                     jsonEscape(s.detail).c_str());
      }
      std::fprintf(f, "], \"mechanics\": [");
      for (size_t k = 0; k < b.mechanics.size(); k++) {
        const BossReport::Mechanic& m = b.mechanics[k];
        std::fprintf(f,
                     "%s{\"name\": \"%s\", \"answer\": \"%s\", \"casts\": %d, "
                     "\"handled\": %d, \"missed\": %d, \"note\": \"%s\"}",
                     k ? "," : "", jsonEscape(m.name).c_str(),
                     jsonEscape(m.answer).c_str(), m.casts, m.handled, m.missed,
                     jsonEscape(m.note).c_str());
      }
      std::fprintf(f, "]}");
    }
    std::fprintf(f, "]");
  }

  // Columnar: one array per field, one entry per sample.
  void writeSeries(FILE* f) const {
    const auto& v = series.samples;
    auto column = [&](const char* name, auto get, const char* fmt) {
      std::fprintf(f, "\"%s\": [", name);
      for (size_t i = 0; i < v.size(); i++) {
        if (i) std::fprintf(f, ",");
        std::fprintf(f, fmt, get(v[i]));
      }
      std::fprintf(f, "]");
    };
    std::fprintf(f, "\"series\": {\"interval\": 1.0, ");
    column("t", [](const Series::Sample& x) { return x.t; }, "%.2f");
    std::fprintf(f, ", ");
    column("dt", [](const Series::Sample& x) { return x.dt; }, "%.3f");
    std::fprintf(f, ", ");
    column("pull", [](const Series::Sample& x) { return x.pull; }, "%d");
    std::fprintf(f, ", ");
    column("attempt", [](const Series::Sample& x) { return x.attempt; }, "%d");
    std::fprintf(f, ",\n \"enemies\": {");
    column(
        "engaged", [](const Series::Sample& x) { return x.engaged; }, "%.2f");
    std::fprintf(f, ", ");
    column("hardCc", [](const Series::Sample& x) { return x.hardCc; }, "%.2f");
    std::fprintf(f, ", ");
    column(
        "silenced", [](const Series::Sample& x) { return x.silenced; }, "%.2f");
    std::fprintf(f, "},\n \"heroes\": {");
    for (size_t h = 0; h < order.size(); h++) {
      std::fprintf(f, "%s\n  \"%s\": {", h ? "," : "",
                   jsonEscape(heroes.at(order[h]).name).c_str());
      for (int k = 0; k < Series::AMOUNTS; k++) {
        column(
            Series::AMOUNT_NAMES[k],
            [h, k](const Series::Sample& x) { return x.heroes[h].amount[k]; },
            "%.1f");
        std::fprintf(f, ", ");
      }
      column(
          "hp", [h](const Series::Sample& x) { return x.heroes[h].hp; },
          "%.3f");
      std::fprintf(f, ", ");
      column(
          "shield", [h](const Series::Sample& x) { return x.heroes[h].shield; },
          "%.0f");
      std::fprintf(f, ", ");
      column(
          "alive", [h](const Series::Sample& x) { return x.heroes[h].alive; },
          "%.2f");
      std::fprintf(f, ", ");
      column(
          "hardCc", [h](const Series::Sample& x) { return x.heroes[h].hardCc; },
          "%.2f");
      std::fprintf(f, ", ");
      column(
          "casting",
          [h](const Series::Sample& x) { return x.heroes[h].casting; }, "%.2f");
      std::fprintf(f, ", ");
      column(
          "hpMin", [h](const Series::Sample& x) { return x.heroes[h].hpMin; },
          "%.3f");
      std::fprintf(f, ", ");
      column(
          "below50",
          [h](const Series::Sample& x) { return x.heroes[h].below50; }, "%.2f");
      std::fprintf(f, ", ");
      column(
          "below25",
          [h](const Series::Sample& x) { return x.heroes[h].below25; }, "%.2f");
      std::fprintf(f, ", ");
      column(
          "maxHp", [h](const Series::Sample& x) { return x.heroes[h].maxHp; },
          "%.0f");
      // The kit's resources: {"mana": {"max": 100, "v": [...]}, ...}.
      const std::vector<Gauge> gauges =
          gaugesOf(players.at(order[h]).characterId);
      if (!gauges.empty()) {
        std::fprintf(f, ", \"gauges\": {");
        for (size_t g = 0; g < gauges.size(); g++) {
          std::fprintf(f, "%s\"%s\": {\"max\": %.0f, \"v\": [", g ? ", " : "",
                       gauges[g].name, gauges[g].max);
          for (size_t i = 0; i < v.size(); i++) {
            const auto& gv = v[i].heroes[h].gauge;
            std::fprintf(f, "%s%.2f", i ? "," : "", g < gv.size() ? gv[g] : 0.0f);
          }
          std::fprintf(f, "]}");
        }
        std::fprintf(f, "}");
      }
      // {"11": {"The Hand Below": [...]}}: damage by slot, then by spell.
      std::set<std::string> partKeys;
      for (const auto& x : v) {
        for (const auto& [key, dealt] : x.heroes[h].parts) partKeys.insert(key);
      }
      if (!partKeys.empty()) {
        std::fprintf(f, ", \"parts\": {");
        std::string slotOpen;
        for (const std::string& key : partKeys) {
          const size_t dot = key.find('.');
          const std::string slot = key.substr(0, dot);
          if (slot != slotOpen) {
            std::fprintf(f, "%s\"%s\": {", slotOpen.empty() ? "" : "}, ",
                         slot.c_str());
          } else {
            std::fprintf(f, ", ");
          }
          slotOpen = slot;
          column(
              jsonEscape(key.substr(dot + 1)).c_str(),
              [h, &key](const Series::Sample& x) {
                const auto it = x.heroes[h].parts.find(key);
                return it == x.heroes[h].parts.end() ? 0.0f : it->second;
              },
              "%.1f");
        }
        std::fprintf(f, "}}");
      }
      // Per button, keyed by the slot as in "abilities" (-1 passive, -2
      // poise break); only amounts that are ever nonzero.
      std::fprintf(f, ", \"bySlot\": {");
      bool firstSlot = true;
      for (int b = 0; b < BUCKETS; b++) {
        const int key = b == Ledger::BREAK ? -2 : (b >= SLOTS ? -1 : b);
        bool firstAmount = true;
        for (int k = 0; k < Series::SLOT_AMOUNTS; k++) {
          bool any = false;
          for (const auto& x : v) any = any || x.heroes[h].slot[b][k] != 0.0f;
          if (!any) continue;
          if (firstAmount) {
            std::fprintf(f, "%s\"%d\": {", firstSlot ? "" : ", ", key);
            firstSlot = false;
          } else {
            std::fprintf(f, ", ");
          }
          firstAmount = false;
          column(
              Series::AMOUNT_NAMES[k],
              [h, b, k](const Series::Sample& x) {
                return x.heroes[h].slot[b][k];
              },
              "%.1f");
        }
        if (!firstAmount) std::fprintf(f, "}");
      }
      std::fprintf(f, "}}");
    }
    std::fprintf(f, "}}");
  }

  // The hit log, columnar. "slot" is keyed as in "abilities" (-1 passive,
  // -2 poise break); "tick" is on the events' clock (t = tick / 60).
  void writeHits(FILE* f) const {
    auto column = [&](const char* name, auto get, const char* fmt) {
      std::fprintf(f, "\"%s\": [", name);
      for (size_t i = 0; i < hitLog.size(); i++) {
        if (i) std::fprintf(f, ",");
        std::fprintf(f, fmt, get(hitLog[i]));
      }
      std::fprintf(f, "]");
    };
    std::fprintf(f, "\"hits\": {\"heroes\": {");
    for (size_t i = 0; i < order.size(); i++) {
      std::fprintf(f, "%s\"%u\": \"%s\"", i ? ", " : "", order[i],
                   jsonEscape(heroes.at(order[i]).name).c_str());
    }
    std::fprintf(f, "}, ");
    column("tick", [](const HeroHit& h) { return h.tick; }, "%d");
    std::fprintf(f, ", ");
    column("pull", [](const HeroHit& h) { return h.pull; }, "%d");
    std::fprintf(f, ", ");
    column("hero", [](const HeroHit& h) { return h.playerId; }, "%u");
    std::fprintf(f, ", ");
    column(
        "slot",
        [](const HeroHit& h) {
          return h.bucket == Ledger::BREAK
                     ? -2
                     : (h.bucket >= SLOTS ? -1 : h.bucket);
        },
        "%d");
    std::fprintf(f, ", ");
    column("enemy", [](const HeroHit& h) { return h.enemyId; }, "%u");
    std::fprintf(f, ", ");
    column("boss", [](const HeroHit& h) { return h.boss ? 1 : 0; }, "%d");
    std::fprintf(f, ", ");
    column("applied", [](const HeroHit& h) { return h.applied; }, "%.1f");
    std::fprintf(f, ", ");
    column("full", [](const HeroHit& h) { return h.full; }, "%.1f");
    std::fprintf(f, "}");
  }

  void writeEvents(FILE* f) const {
    std::fprintf(f, "\"events\": [");
    for (size_t i = 0; i < events.size(); i++) {
      const Event& e = events[i];
      std::fprintf(f,
                   "%s\n  {\"t\": %.2f, \"pull\": %d, \"kind\": \"%s\", "
                   "\"hero\": \"%s\", \"what\": \"%s\", \"detail\": \"%s\", "
                   "\"slot\": %d, \"dur\": %.2f%s%s%s}",
                   i ? "," : "", e.t, e.pull, e.kind.c_str(),
                   jsonEscape(e.hero).c_str(), jsonEscape(e.what).c_str(),
                   jsonEscape(e.detail).c_str(), e.slot, e.dur,
                   e.rule.empty() ? "" : ", \"rule\": \"",
                   jsonEscape(e.rule).c_str(), e.rule.empty() ? "" : "\"");
    }
    std::fprintf(f, "]");
  }

  // Each pull attempt: how long, deaths, and every hero's numbers per
  // second alive in it.
  void printPulls() const {
    std::printf("\n  pulls (per second alive: DPS / HPS / TPS / PPS):\n");
    for (const PullRow& r : pullRows) {
      std::printf("    pull %d%s %-7s %5.1fs, deaths %d:", r.pull,
                  r.attempt > 1 ? " (again)" : "", r.result.c_str(), r.seconds,
                  r.deaths);
      for (const PullRow::PerHero& p : r.heroes) {
        const float a = std::max(1.0f, p.alive);
        std::printf("  %s %.0f/%.0f/%.0f/%.1f", p.name.c_str(), p.dmg / a,
                    p.heal / a, p.threat / a, p.poise / a);
      }
      std::printf("\n");
    }
  }

  // Avoidable damage: by mechanic, by hero, and how the headline moves
  // with the reaction time allowed.
  void printAvoidance() const {
    using V = Avoidance::Verdict;
    const Avoidance::Totals all = avoid.totals(0);
    std::printf(
        "  avoidable damage (walking only, %.0f ms reaction): %.0f of %.0f "
        "health lost (%.1f%%), %d hits; mechanics did %.0f (%.1f%% of it "
        "avoidable)\n",
        REACTION_MS, all.avoid, avoid.lostInPulls,
        avoid.lostInPulls > 0 ? 100.0f * all.avoid / avoid.lostInPulls : 0.0f,
        all.avoidHits, all.mechanic,
        all.mechanic > 0 ? 100.0f * all.avoid / all.mechanic : 0.0f);
    std::printf("    reaction");
    for (float ms : REACTION_SENSITIVITY) {
      const Avoidance::Totals t = avoid.totals(0, ms);
      std::printf(
          "  %.0f ms: %.1f%% of taken", ms,
          avoid.lostInPulls > 0 ? 100.0f * t.avoid / avoid.lostInPulls : 0.0f);
    }
    std::printf("\n");
    // Per mechanic: hits, damage, then damage by verdict.
    struct Row {
      int hits = 0, targetHits = 0;
      float dmg = 0.0f;
      float by[static_cast<int>(V::COUNT)] = {};
    };
    std::map<std::string, Row> rows;
    for (const Avoidance::Taken& t : avoid.taken) {
      Row& r = rows[t.mechanic + (t.basic ? " (basic)" : "")];
      r.hits++;
      if (t.isTarget) r.targetHits++;
      r.dmg += t.amount;
      r.by[static_cast<int>(Avoidance::judge(t, REACTION_MS))] += t.amount;
    }
    std::printf("    %-24s %5s %6s %7s  %s\n", "mechanic", "hits", "on tgt",
                "damage", "by verdict (avoidable marked *)");
    for (const auto& [name, r] : rows) {
      std::printf("    %-24s %5d %6d %7.0f ", name.c_str(), r.hits,
                  r.targetHits, r.dmg);
      for (int v = 0; v < static_cast<int>(V::COUNT); v++) {
        if (r.by[v] <= 0.0f) continue;
        std::printf(" %s%s %.0f%%;",
                    Avoidance::avoidable(static_cast<V>(v)) ? "*" : "",
                    Avoidance::verdictName(static_cast<V>(v)),
                    100.0f * r.by[v] / r.dmg);
      }
      std::printf("\n");
    }
    std::printf("    per hero (avoidable / health lost):");
    for (uint32_t id : order) {
      const Avoidance::Totals t = avoid.totals(id);
      auto lost = avoid.lostBy.find(id);
      const float l = lost != avoid.lostBy.end() ? lost->second : 0.0f;
      std::printf(" %s %.0f/%.0f (%.0f%%);", heroes.at(id).name.c_str(),
                  t.avoid, l, l > 0 ? 100.0f * t.avoid / l : 0.0f);
    }
    std::printf("\n");
  }

  void writeAvoidance(FILE* f) const {
    using V = Avoidance::Verdict;
    const Avoidance::Totals all = avoid.totals(0);
    std::fprintf(f,
                 "\"avoidance\": {\"reactionMs\": %.0f, \"lost\": %.1f, "
                 "\"avoidable\": %.1f, \"avoidableHits\": %d, "
                 "\"mechanic\": %.1f, \"mechanicHits\": %d, \"basic\": %.1f, "
                 "\"hits\": [",
                 REACTION_MS, avoid.lostInPulls, all.avoid, all.avoidHits,
                 all.mechanic, all.hits, all.basic);
    for (size_t i = 0; i < avoid.taken.size(); i++) {
      const Avoidance::Taken& t = avoid.taken[i];
      const V v = Avoidance::judge(t, REACTION_MS);
      auto h = heroes.find(t.heroId);
      std::fprintf(
          f,
          "%s\n  {\"t\": %.2f, \"mechanic\": \"%s\", \"hero\": \"%s\", "
          "\"amount\": %.1f, \"basic\": %s, \"ground\": %s, "
          "\"target\": %s, \"verdict\": \"%s\", \"avoidable\": %s, "
          "\"windupMs\": %.0f, \"lockedMs\": %.0f, \"walkMs\": %.0f, "
          "\"ageMs\": %.0f}",
          i ? "," : "", t.t, jsonEscape(t.mechanic).c_str(),
          h != heroes.end() ? jsonEscape(h->second.name).c_str() : "?",
          t.amount, t.basic ? "true" : "false", t.ground ? "true" : "false",
          t.isTarget ? "true" : "false", Avoidance::verdictName(v),
          Avoidance::avoidable(v) && !t.basic ? "true" : "false", t.windupMs,
          t.ground ? std::max(0.0f, t.heldMs) : t.at.lockedMs, t.at.walkMs,
          t.ageMs);
    }
    std::fprintf(f, "], \"lostBySecond\": {");
    bool firstHero = true;
    for (const auto& [id, bySec] : avoid.lostBySecond) {
      auto h = heroes.find(id);
      if (h == heroes.end()) continue;
      std::fprintf(f, "%s\n  \"%s\": {", firstHero ? "" : ",",
                   jsonEscape(h->second.name).c_str());
      firstHero = false;
      bool first = true;
      for (const auto& [sec, v] : bySec) {
        std::fprintf(f, "%s\"%d\": %.1f", first ? "" : ", ", sec, v);
        first = false;
      }
      std::fprintf(f, "}");
    }
    std::fprintf(f, "}}");
  }

  static std::string orNone(const std::string& s) {
    return s.empty() ? "none" : s;
  }
  static void appendTicks(std::string& out, const std::string& what,
                          int ticks) {
    if (ticks <= 0) return;
    char buf[160];
    std::snprintf(buf, sizeof buf, "%s%s %.1fs", out.empty() ? "" : ", ",
                  what.c_str(), ticks / static_cast<float>(HZ));
    out += buf;
  }
  static void appendCount(std::string& out, const std::string& what, int n) {
    if (n <= 0) return;
    char buf[160];
    std::snprintf(buf, sizeof buf, "%s%s %d", out.empty() ? "" : ", ",
                  what.c_str(), n);
    out += buf;
  }
  static void writeTicks(FILE* f, const std::map<std::string, int>& m) {
    std::fprintf(f, "{");
    bool first = true;
    for (const auto& [k, n] : m) {
      std::fprintf(f, "%s\"%s\": %.1f", first ? "" : ", ",
                   jsonEscape(k).c_str(), n / static_cast<float>(HZ));
      first = false;
    }
    std::fprintf(f, "}");
  }
  // " kit 40%, shield 30%" of `total`, biggest first.
  static void printShares(const float* v, int n, float total,
                          const char* (*name)(int)) {
    std::vector<std::pair<float, int>> ranked;
    for (int k = 0; k < n; k++) {
      if (v[k] > 0.5f) ranked.push_back({v[k], k});
    }
    std::sort(ranked.rbegin(), ranked.rend());
    if (ranked.empty()) std::printf(" none");
    for (const auto& [x, k] : ranked) {
      std::printf(" %s %.0f%%,", name(k),
                  total > 0 ? 100.0f * x / total : 0.0f);
    }
  }
  // The same by button.
  static void printSlots(const Hero& h, const float* v, float total) {
    std::vector<std::pair<float, int>> ranked;
    for (int s = 0; s < BUCKETS; s++) {
      if (v[s] > 0.5f) ranked.push_back({v[s], s});
    }
    std::sort(ranked.rbegin(), ranked.rend());
    if (ranked.empty()) std::printf(" none");
    for (const auto& [x, s] : ranked) {
      std::printf(" %s %.0f%%,", slotLabel(h, s).c_str(),
                  total > 0 ? 100.0f * x / total : 0.0f);
    }
  }

 private:
  AbilitySystem& abilities;
  EnemySystem& enemies;
  std::unordered_map<uint32_t, Player>& players;
  std::map<uint32_t, Hero> heroes;
  std::vector<uint32_t> order;
  std::deque<Hit> hits;
  std::vector<SaveWatch> watching;
  std::map<uint32_t, SaveWatch> lastSave;
  std::vector<Recap> recaps;
  Avoidance avoid;
  int pullTicksTotal = 0;  // ticks in pulls, all attempts
  int tick = 0, pull = 0, pullTick = 0;
  int attempt = 0, lastPullIndex = 0, pullDeaths = 0;
  std::vector<PullRow> pullRows;
  bool inPull = false;
  bool pullOpened = false;  // the crew has done damage in this pull
  int sinceSample = 0;
  int iEngaged = 0, iHardCc = 0, iSilenced = 0;  // enemy-ticks this sample
  Series series;
  std::vector<Event> events;
  // Every hit on an enemy in a pull (AbilitySystem::hitSink).
  struct HeroHit {
    int tick, pull;
    uint32_t playerId;
    int bucket;
    uint32_t enemyId;
    bool boss;
    float applied, full;
  };
  std::vector<HeroHit> hitLog;
  std::map<uint32_t, std::string> dangerNames;  // danger id -> mechanic

  void event(const char* kind, const std::string& hero, const std::string& what,
             const std::string& detail, int slot = -1, float startT = -1.0f) {
    Event e;
    e.t = tick / static_cast<float>(HZ);
    e.slot = slot;
    if (startT >= 0.0f) {
      e.dur = e.t - startT;
      e.t = startT;
    }
    e.pull = pull;
    e.kind = kind;
    e.hero = hero;
    e.what = what;
    e.detail = detail;
    events.push_back(std::move(e));
  }

  // The kit's running "part.<slot>.<spell>" damage, without the "part.".
  std::map<std::string, float> cumulativeParts(uint32_t id) const {
    static const std::string PREFIX = "part.";
    std::map<std::string, float> out;
    for (const auto& [key, total] : ledgerOf(id).kit) {
      if (key.compare(0, PREFIX.size(), PREFIX) == 0) {
        out[key.substr(PREFIX.size())] = total;
      }
    }
    return out;
  }
  // The ledger's running totals per button behind Series::SLOT_AMOUNTS.
  void cumulativeSlots(
      uint32_t id,
      std::array<std::array<float, Series::SLOT_AMOUNTS>, BUCKETS>& out) const {
    const Ledger L = ledgerOf(id);
    for (int s = 0; s < BUCKETS; s++) {
      out[s] = {L.damage[s], L.heal[s],      L.overheal[s], L.threat[s],
                L.poise[s],  L.mitigated[s], L.amp[s]};
    }
  }

  // The ledger's running totals behind Series::AMOUNTS.
  void cumulative(uint32_t id, float out[Series::AMOUNTS]) const {
    const Ledger L = ledgerOf(id);
    for (int k = 0; k < Series::AMOUNTS; k++) out[k] = 0.0f;
    for (int s = 0; s < BUCKETS; s++) {
      out[0] += L.damage[s];
      out[1] += L.heal[s];
      out[2] += L.overheal[s];
      out[3] += L.threat[s];
      out[4] += L.poise[s];
      out[5] += L.mitigated[s];
      out[6] += L.amp[s];
    }
    out[7] = L.taken;
    out[8] = L.rawIn;
    for (int k = 0; k < AbilitySystem::MIT_KINDS; k++)
      out[9] += L.mitigatedOnMe[k];
  }

  // Who opened this pull and when: each hero's first damage, and whether
  // Wade was on the stool when the crew's first damage landed.
  void stepOpening() {
    if (!inPull) return;
    bool opens = false;
    for (uint32_t id : order) {
      Hero& h = heroes[id];
      const Player& p = players.at(id);
      if (p.characterId == Arena::CharacterId::Wade && p.isAlive() &&
          (p.kitMode & Arena::Tuning::WADE_SITTING_BIT)) {
        h.stoolTicks++;
      }
      if (h.firstDamage >= 0.0f) continue;
      float now[6];
      totals(id, now);
      if (now[0] <= h.pullStart[0]) continue;
      h.firstDamage = pullTick / static_cast<float>(HZ);
      opens = opens || !pullOpened;
    }
    if (!opens) return;
    pullOpened = true;
    for (uint32_t id : order) {
      const Player& p = players.at(id);
      heroes[id].stoolAtOpen =
          p.characterId == Arena::CharacterId::Wade &&
          (p.kitMode & Arena::Tuning::WADE_SITTING_BIT) != 0;
    }
  }

  void sample() {
    Series::Sample smp;
    smp.dt = sinceSample / static_cast<float>(HZ);
    smp.t = tick / static_cast<float>(HZ) - smp.dt;
    smp.pull = pull;
    smp.attempt = attempt;
    for (uint32_t id : order) {
      Hero& h = heroes[id];
      const Player& p = players.at(id);
      float now[Series::AMOUNTS];
      cumulative(id, now);
      Series::HeroSample hs;
      for (int k = 0; k < Series::AMOUNTS; k++) {
        hs.amount[k] = now[k] - h.lastSample[k];
        h.lastSample[k] = now[k];
      }
      std::array<std::array<float, Series::SLOT_AMOUNTS>, BUCKETS> nowSlot;
      cumulativeSlots(id, nowSlot);
      for (int b = 0; b < BUCKETS; b++) {
        for (int k = 0; k < Series::SLOT_AMOUNTS; k++) {
          hs.slot[b][k] = nowSlot[b][k] - h.lastSlot[b][k];
        }
      }
      h.lastSlot = nowSlot;
      const std::map<std::string, float> nowParts = cumulativeParts(id);
      for (const auto& [key, total] : nowParts) {
        hs.parts[key] = total - h.lastParts[key];
      }
      h.lastParts = nowParts;
      hs.hp = p.isDead() ? 0.0f : p.health / std::max(1.0f, p.maxHealth);
      hs.shield = p.shield;
      hs.alive = h.iAlive / static_cast<float>(HZ);
      hs.hardCc = h.iCc / static_cast<float>(HZ);
      hs.casting = h.iCast / static_cast<float>(HZ);
      h.iAlive = h.iCc = h.iCast = 0;
      hs.hpMin = h.iHpMin > 1.5f ? hs.hp : h.iHpMin;
      hs.below50 = h.iBelow50 / static_cast<float>(HZ);
      hs.below25 = h.iBelow25 / static_cast<float>(HZ);
      hs.maxHp = h.iMaxHp > 0.0f ? h.iMaxHp : p.maxHealth;
      for (const Gauge& g : gaugesOf(p.characterId)) hs.gauge.push_back(g.read(p));
      h.iHpMin = 2.0f;
      h.iBelow50 = h.iBelow25 = 0;
      smp.heroes.push_back(hs);
    }
    const float ticks = static_cast<float>(std::max(1, sinceSample));
    smp.engaged = iEngaged / ticks;
    smp.hardCc = iHardCc / ticks;
    smp.silenced = iSilenced / ticks;
    iEngaged = iHardCc = iSilenced = 0;
    sinceSample = 0;
    series.samples.push_back(std::move(smp));
  }
  // Enemies with a target, alive, in ticks: all of them; anchors immune to
  // control (left out of the CC share); hard-controlled; silenced; and
  // hard control from no hero (their own kit, a hazard).
  // The pack: ticks with 3+ engaged enemies; of them, ticks gathered (3/4
  // of the pack within GATHER of one enemy); the mean distance from the
  // pack's centre, and the most enemies within GATHER of one enemy.
  static constexpr float GATHER = 170.0f;
  int packTicks = 0, gatheredTicks = 0;
  int openTicks = 0;  // engaged enemy-ticks open: stunned, grappled, airborne
                      // or Off Balance
  double spreadSum = 0.0, groupSum = 0.0, packSizeSum = 0.0;
  int engagedTicks = 0, immuneTicks = 0, ccTicks = 0, silenceTicks = 0,
      ccUnowned = 0;
  std::map<std::string, int> debuffTicks;  // enemy-ticks under each debuff

  // Damage, healing, threat, poise, mitigation given and amp given so far.
  void totals(uint32_t id, float out[6]) const {
    const Ledger L = ledgerOf(id);
    for (int k = 0; k < 6; k++) out[k] = 0.0f;
    for (int s = 0; s < BUCKETS; s++) {
      out[0] += L.damage[s];
      out[1] += L.heal[s];
      out[2] += L.threat[s];
      out[3] += L.poise[s];
      out[4] += L.mitigated[s];
      out[5] += L.amp[s];
    }
  }
  std::string enemyName(uint32_t enemyId) const {
    const Enemy* e = enemies.find(enemyId);
    if (!e) return enemyId ? "(gone)" : "world";
    if (e->mob != Arena::InstanceMob::None)
      return Arena::instanceMobDef(e->mob).key;
    return Arena::enemyDef(e->type).name;
  }
  static std::string slotLabel(const Hero& h, int slot) {
    if (slot == Ledger::BREAK) return "poise break";
    if (slot < 0 || slot >= SLOTS) return "passive";
    if (slot == 0 && h.names[0].empty()) return "attack";
    return h.names[slot].empty() ? "slot " + std::to_string(slot)
                                 : h.names[slot];
  }
  // "Isaac Sanctuary", "Zephyr poise break", or an enemy's name.
  std::string label(uint32_t by, int slot) const {
    auto it = heroes.find(by);
    if (it == heroes.end()) return enemyName(by);
    if (slot == -2) return it->second.name;  // the hero, no button
    return it->second.name + " " + slotLabel(it->second, slot);
  }
  static int bucket(int slot) {
    return slot >= 0 && slot < BUCKETS ? slot : Ledger::OTHER;
  }

  void stepEnemies() {
    {
      std::vector<std::pair<float, float>> at;
      for (const auto& [eid, e] : enemies.getEnemies()) {
        if (e.state != EnemyState::Dead && e.targetPlayerId != 0 &&
            !Arena::isPrisoner(e.type)) {
          at.push_back({e.x, e.y});
        }
      }
      const size_t n = at.size();
      if (n >= 3) {
        float cx = 0.0f, cy = 0.0f;
        for (auto& [x, y] : at) {
          cx += x;
          cy += y;
        }
        cx /= n;
        cy /= n;
        float spread = 0.0f;
        size_t best = 0;
        for (auto& [x, y] : at) {
          spread += std::hypot(x - cx, y - cy);
          size_t near = 0;
          for (auto& [ox, oy] : at)
            near += std::hypot(x - ox, y - oy) <= GATHER;
          best = std::max(best, near);
        }
        packTicks++;
        packSizeSum += n;
        spreadSum += spread / n;
        groupSum += best;
        if (best * 4 >= n * 3) gatheredTicks++;
      }
    }
    for (const auto& [eid, e] : enemies.getEnemies()) {
      if (e.state == EnemyState::Dead || e.targetPlayerId == 0 ||
          Arena::isPrisoner(e.type)) {
        continue;
      }
      const ActiveEffects& fx = abilities.effects().getEnemyEffects(eid);
      for (const EffectInstance& x : fx.effects) {
        if (EffectRegistry::getCategory(x.type) != EffectCategory::Debuff)
          continue;
        const std::string name = EffectRegistry::get(x.type).name;
        debuffTicks[name]++;
        auto g = heroes.find(x.creditId);
        if (g != heroes.end()) {
          g->second.givenEnemies[name + " (" +
                                 slotLabel(g->second, x.creditSlot) + ")"]++;
        }
      }
      if (e.ccImmune) {
        immuneTicks++;
        continue;
      }
      engagedTicks++;
      iEngaged++;
      if (e.airborne() || e.offBalanceMs > 0.0f ||
          fx.hasEffect(EffectType::Stunned) ||
          fx.hasEffect(EffectType::Grappled)) {
        openTicks++;
      }
      uint32_t by = 0;
      int slot = -1;
      bool hard = false;
      for (EffectType t : {EffectType::Stunned, EffectType::Grappled}) {
        const EffectInstance* x = fx.findEffect(t);
        if (!hard && x) {
          hard = true;
          by = x->creditId;
          slot = x->creditSlot;
        }
      }
      if (!hard && (e.airborne() || e.knockMs > 0.0f)) {
        hard = true;
        by = e.movedBy;
        slot = e.movedSlot;
      }
      if (hard) {
        ccTicks++;
        iHardCc++;
        auto g = heroes.find(by);
        if (g != heroes.end()) {
          g->second.ccGiven[bucket(slot)]++;
        } else {
          ccUnowned++;
        }
      }
      if (const EffectInstance* x = fx.findEffect(EffectType::Silenced)) {
        silenceTicks++;
        iSilenced++;
        auto g = heroes.find(x->creditId);
        if (g != heroes.end()) g->second.silenceGiven[bucket(x->creditSlot)]++;
      }
    }
  }

  AbilitySystem::Ledger ledgerOf(uint32_t id) const {
    auto it = abilities.ledgers().find(id);
    return it == abilities.ledgers().end() ? AbilitySystem::Ledger{} : it->second;
  }
  std::array<uint32_t, SLOTS> usesOf(uint32_t id) const {
    auto it = abilities.slotUses.find(id);
    return it == abilities.slotUses.end() ? std::array<uint32_t, SLOTS>{}
                                          : it->second;
  }
  // Buttons pressed at least once, of the kit's buttons (auto-attack and
  // Flash left out: everyone has them).
  std::pair<int, int> buttons(uint32_t id) const {
    const Hero& h = heroes.at(id);
    const auto uses = usesOf(id);
    int used = 0, total = 0;
    for (int s = 1; s < SLOTS; s++) {
      if (!h.exists[s] || s == static_cast<int>(Arena::AbilitySlot::Flash)) continue;
      total++;
      used += uses[s] > 0;
    }
    return {used, total};
  }

  void finishSave(const SaveWatch& w) {
    Hero& h = heroes[w.by];
    const float maxHp = std::max(1.0f, players.at(w.target).maxHealth);
    if (w.died) {
      h.savesThenDied++;
    } else if (w.takenAfter < 0.15f * maxHp) {
      h.savesWasted++;  // the ally took little in the next 4 s
    }
    // Martyr's Vow and Intercession go out ahead of the damage by design;
    // early only counts for the emergency saves.
    const bool emergency = w.slot == 6 || w.slot == 12 || w.slot == 13;
    if (emergency && w.hpAtCast > 0.6f) h.savesEarly++;
  }

  static float mean(const std::vector<int>& v) {
    if (v.empty()) return 0.0f;
    float s = 0;
    for (int x : v) s += x;
    return s / v.size();
  }
  static float meanF(const std::vector<float>& v) {
    if (v.empty()) return 0.0f;
    float s = 0;
    for (float x : v) s += x;
    return s / v.size();
  }

  void printSignals() const {
    std::printf("  play signals:\n");
    for (uint32_t id : order) {
      const Hero& h = heroes.at(id);
      namespace CI = Arena::CharacterId;
      if (h.characterId == CI::Mina) {
        int full = 0;
        for (int x : h.heatAtSpend) full += x >= 5;
        std::printf("    Mina: ball spent %zu times at %.1f Heat (%d at 5+), Big One "
                    "%zu times at %.1f\n",
                    h.heatAtSpend.size(), mean(h.heatAtSpend), full,
                    h.bigAtSpend.size(), mean(h.bigAtSpend));
        auto k = [&](const char* key) {
          auto it = h.kit.find(key);
          return it == h.kit.end() ? 0.0f : it->second;
        };
        std::printf(
            "      Kicks: %.0f Perfect, %.0f with the ball, %.0f mini; "
            "Penalty %.0f, Stick %.0f, Scatter Shot %.0f with the ball; Heat "
            "lost at 10: %.0f of %.0f\n",
            k("kick.perfect"), k("kick.ball"), k("kick.mini"),
            k("penalty.ball"), k("stick.ball"), k("scatter.ball"),
            k("heat.lostAtCap"), k("heat.gained") + k("heat.lostAtCap"));
        std::printf(
            "      Big One: down %.0f times for %.0f s; Heat %.0f from heads "
            "(%.0f Kicks aimed at it), %.0f from blasts; off by R %.0f, by "
            "itself %.0f; Kicks while it was down: %.0f Perfect, %.0f with "
            "the ball, %.0f mini\n",
            k("big.placed"), k("big.upSeconds"), k("big.heatFromHeads"),
            k("big.kickedAt.perfect") + k("big.kickedAt.ball"),
            k("big.heatFromBlasts"), k("big.offPressed"), k("big.offByItself"),
            k("bigUp.kick.perfect"), k("bigUp.kick.ball"),
            k("bigUp.kick.mini"));
        std::printf(
            "      Ball: at her feet %.0f s, out %.0f s, coming back %.0f s, "
            "re-forming %.0f s, lying %.0f s, riding %.0f s; she went after "
            "it %.1f s of %.0f s moving\n",
            k("ball.feet"), k("ball.out"), k("ball.back"), k("ball.gone"),
            k("ball.ground"), k("ball.stuck"), h.chaseTicks / float(HZ),
            h.moveTicks / float(HZ));
      } else if (h.characterId == CI::Zephyr) {
        std::printf("    Zephyr: %d Storm Cells, %d after a Calm (%.1fs from Calm), "
                    "%d with a Hurricane; casts fizzled %d, stopped by CC %d\n",
                    h.cells, h.cellsAfterCalm, meanF(h.calmToCell),
                    h.cellsWithHurricane, h.fizzled, h.cancelledByCc);
      } else if (h.characterId == CI::Isaac) {
        std::printf("    Isaac: %d saves; %d on an ally above 60%%, %d where the "
                    "ally then took under 15%% in 4s, %d where the ally died anyway "
                    "\n",
                    h.saves, h.savesEarly, h.savesWasted, h.savesThenDied);
      }
    }
  }

  void writeSignals(FILE* f, const Hero& h) const {
    namespace CI = Arena::CharacterId;
    if (h.characterId == CI::Mina) {
      std::fprintf(f, "\"ballSpends\": %zu, \"heatAtSpend\": %.2f, \"bigSpends\": %zu, "
                   "\"bigHeatAtSpend\": %.2f",
                   h.heatAtSpend.size(), mean(h.heatAtSpend), h.bigAtSpend.size(),
                   mean(h.bigAtSpend));
    } else if (h.characterId == CI::Zephyr) {
      std::fprintf(f, "\"stormCells\": %d, \"cellsAfterCalm\": %d, \"calmToCell\": %.2f, "
                   "\"cellsWithHurricane\": %d",
                   h.cells, h.cellsAfterCalm, meanF(h.calmToCell),
                   h.cellsWithHurricane);
    } else if (h.characterId == CI::Isaac) {
      std::fprintf(f, "\"saves\": %d, \"savesEarly\": %d, \"savesWasted\": %d, "
                   "\"savesThenDied\": %d",
                   h.saves, h.savesEarly, h.savesWasted, h.savesThenDied);
    }
  }
};

}  // namespace SimMetrics
