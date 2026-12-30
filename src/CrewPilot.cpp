#include "CrewPilot.h"
#include "Ground.h"

#include <algorithm>
#include <cmath>

#include <cstdio>

#include "CollisionSystem.h"
#include "CrewBrain.h"
#include "config/ValthorConfig.h"

namespace {
float dist(float x0, float y0, float x1, float y1) {
  return std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
}

// How close a character wants to be to what it is hitting.
float preferredRange(uint32_t characterId) {
  switch (characterId) {
    case Arena::CharacterId::Gravon:
      return 85.0f;
    case Arena::CharacterId::Wade:
      return 60.0f;
    case Arena::CharacterId::Judas:
      return 110.0f;
    case Arena::CharacterId::Valthor:
      return 90.0f;
    case Arena::CharacterId::Nolan:
      return 70.0f;
    case Arena::CharacterId::Presidente:
      return 70.0f;
    case Arena::CharacterId::Volgore:
      return 75.0f;
    case Arena::CharacterId::Isaac:
      return 170.0f;
    case Arena::CharacterId::Suds:
      return 260.0f;
    case Arena::CharacterId::Nyx:
      return 240.0f;
    case Arena::CharacterId::Zephyr:
      return 250.0f;
    case Arena::CharacterId::Mina:
      return 330.0f;
    default:
      return 150.0f;
  }
}

bool hostile(const Enemy& enemy) {
  // A Diver can't be hurt; it is only worth going for once it lands on
  // someone (issue #107), and then only to catch it.
  if (enemy.type == Arena::EnemyKind::VenoxaridDiver &&
      enemy.dive != Enemy::Dive::Latched) {
    return false;
  }
  if (enemy.isPrisoner()) return false;  // not an enemy (#108)
  if (enemy.bound) return false;  // the Colossus: break its conduits first
  if (enemy.egg) return false;    // not hatched: walk around it
  return enemy.state != EnemyState::Dead && !Arena::isCivilian(enemy.type);
}

// A nine-slot kit's slot, ready to go (MPLUS_SPIKE.md).
bool slotReady(const Player& player, int slot) {
  const Arena::KitInfo* kit = Arena::kitInfo(player.characterId);
  const Arena::AbilityInfo* info = kit ? Arena::slotAbility(*kit, slot) : nullptr;
  // As the server judges a press: the action lock holds every button.
  return info && player.cooldownMs[slot] <= 0.0f &&
         player.actionLockMs <= 0.0f && (!info->onGcd || player.gcdMs <= 0.0f);
}

// Volgore (twelve-slot, VOLGORE_KIT.md): bleed with Blood Price, hold with
// Chain Sweep, spend Fury before the healer has to catch him, and keep the
// pack together with the chains. He keeps Into the Red as his death save.
void volgoreInput(const Player& me,
                  const std::unordered_map<uint32_t, Player>& players,
                  const std::unordered_map<uint32_t, Enemy>& enemies,
                  const Enemy& target, ClientInputPacket& input) {
  const float reach = Arena::volgoreReach(me.resource);
  const float hp = me.health / std::max(1.0f, me.maxHealth);
  const bool inRed = me.kitY > 0.0f;
  const int fury = me.kitMode & 0x7F;
  constexpr uint8_t SHIFT = InputButtons::Mobility;
  int near = 0, casters = 0;
  const Enemy* loose = nullptr;  // on an ally, within hook reach
  const Enemy* crush = nullptr;  // winding up a Crushing Blow on him
  float looseX = 0.0f, looseY = 0.0f;
  int looseCount = 0;
  std::unordered_map<uint32_t, int> onAlly;
  for (const auto& [id, e] : enemies) {
    if (e.state == EnemyState::Dead || Arena::isCivilian(e.type) ||
        e.isPrisoner()) {
      continue;
    }
    const float d = dist(me.x, me.y, e.x, e.y) - e.radius;
    if (d <= reach) near++;
    if (d <= 2.0f * reach &&
        Arena::enemyDef(e.type).tier == Arena::EnemyTier::Caster) {
      casters++;
    }
    if (e.heavyBlow && e.state == EnemyState::Attack &&
        e.targetPlayerId == me.id) {
      crush = &e;
    }
    auto victim = players.find(e.targetPlayerId);
    if (victim != players.end() && victim->first != me.id) {
      onAlly[victim->first]++;
      if (d <= 2.0f * reach) {
        if (!loose || d < dist(me.x, me.y, loose->x, loose->y)) loose = &e;
        looseX += e.x;
        looseY += e.y;
        looseCount++;
      }
    }
  }
  input.aimX = target.x;
  input.aimY = target.y;
  // Reactions first: they are off the global cooldown.
  if (crush && slotReady(me, 7)) {
    input.buttons = SHIFT | InputButtons::Core;  // Grit Your Teeth
    return;
  }
  if (slotReady(me, 6) && ((crush && hp < 0.6f) || (hp < 0.25f && !inRed))) {
    input.buttons = SHIFT | InputButtons::Secondary;  // Scar Tissue
    return;
  }
  if ((casters >= 1 || looseCount >= 3) && slotReady(me, 12)) {
    input.buttons = SHIFT | InputButtons::Ultimate;  // Berserker's Howl
    return;
  }
  if (looseCount >= 2 && slotReady(me, 5)) {
    input.aimX = looseX / looseCount;
    input.aimY = looseY / looseCount;
    input.buttons = SHIFT | InputButtons::Special;  // Chain Drag
    return;
  }
  if (loose && slotReady(me, 11)) {
    input.aimX = loose->x;
    input.aimY = loose->y;
    input.buttons = InputButtons::CoreF;  // Chain Hook
    return;
  }
  for (const auto& [allyId, count] : onAlly) {
    auto ally = players.find(allyId);
    if (count >= 2 && hp > 0.5f && ally != players.end() &&
        slotReady(me, 13)) {
      input.aimX = ally->second.x;
      input.aimY = ally->second.y;
      input.buttons = SHIFT | InputButtons::Flash;  // Take the Pain
      return;
    }
  }
  if (near >= 2 && hp > 0.7f && slotReady(me, 14)) {
    input.buttons = SHIFT | InputButtons::CoreF;  // Open the Veins
    return;
  }
  // The rotation, on the global cooldown.
  if (near >= 1 && slotReady(me, 2)) {
    input.buttons = InputButtons::Secondary;  // Chain Sweep
    return;
  }
  if (slotReady(me, 3) && fury >= 40 && (inRed || hp < 0.35f || fury >= 90)) {
    input.buttons = InputButtons::Core;  // Reaver's Cleave
    return;
  }
  if (near >= 1 && slotReady(me, 10)) {
    input.buttons = InputButtons::Flash;  // Gore
    return;
  }
  if (near >= 1 && slotReady(me, 1) && (inRed || hp > 0.3f)) {
    input.buttons = InputButtons::Special;  // Blood Price
  }
}

// The Brood Overlord's Toxic Atrophy chain: three hard casts, 2.7 s
// apart, every 32 s. It is the cast that matters most in its fight: a
// Playmaker keeps Stolen Breath for it from 8 s before the chain (its
// cooldown) until the chain ends. The engaged Overlord, if the chain is
// under way or due that soon.
const Enemy* atrophyDue(const std::unordered_map<uint32_t, Enemy>& enemies) {
  for (const auto& [id, e] : enemies) {
    if (e.state == EnemyState::Dead || e.targetPlayerId == 0 ||
        e.mob != Arena::InstanceMob::BroodOverlord) {
      continue;
    }
    if (e.boss.atrophyLeft > 0 || e.boss.atrophyMs <= 8000.0f) return &e;
  }
  return nullptr;
}

// The caster a Playmaker must be ready to kick: an engaged Hexer or
// Channeler near the fight (camp guards are not pulled yet), or the
// Overlord when its chain is due.
const Enemy* kickDuty(const Player& me,
                      const std::unordered_map<uint32_t, Enemy>& enemies) {
  if (const Enemy* overlord = atrophyDue(enemies)) return overlord;
  const Enemy* best = nullptr;
  float bestD = 1500.0f;
  for (const auto& [id, e] : enemies) {
    // Only casters in the fight: chasing idle ones across the map pulls
    // the Playmaker off the crew (it lost planet matches).
    if (e.state == EnemyState::Dead || e.campGuard || e.targetPlayerId == 0) {
      continue;
    }
    if (e.packRole != Arena::PackRole::Hexer &&
        e.type != Arena::EnemyKind::VenoxaridChanneler) {
      continue;
    }
    const float d = dist(me.x, me.y, e.x, e.y);
    // A cast in progress outranks distance.
    const float score = e.channeling ? d - 1000.0f : d;
    if (score < bestD) {
      bestD = score;
      best = &e;
    }
  }
  return best;
}

// The tank gathers first, as a human crew would call it: while a tank close
// by has Chain Drag ready, or pulled with it in the last second (the pack
// is still landing), the others hold their gathers back.
bool tankGathering(const Player& me,
                   const std::unordered_map<uint32_t, Player>& players) {
  constexpr int CHAIN_DRAG = 5;
  for (const auto& [id, p] : players) {
    if (id == me.id || !p.isAlive() ||
        p.characterId != Arena::CharacterId::Volgore) {
      continue;
    }
    if (dist(me.x, me.y, p.x, p.y) > 900.0f) continue;
    const Arena::KitInfo* kit = Arena::kitInfo(p.characterId);
    const Arena::AbilityInfo* drag =
        kit ? Arena::slotAbility(*kit, CHAIN_DRAG) : nullptr;
    if (!drag) continue;
    const float cd = p.cooldownMs[CHAIN_DRAG];
    if (cd <= 0.0f || cd > drag->cooldownMs - 1000.0f) return true;
  }
  return false;
}

// The ally Valthor hands something to: the healthiest (to take the hits as
// Regent) or the one nearest death (to come back by The Spare).
const Player *valthorAlly(const Player &me,
                          const std::unordered_map<uint32_t, Player> &players,
                          bool healthiest) {
  const Player *best = nullptr;
  float bestShare = 0.0f;
  for (const auto &[id, ally] : players) {
    if (id == me.id || ally.characterId == 0 || !ally.isAlive() ||
        dist(me.x, me.y, ally.x, ally.y) >
            Config::Valthor::ALLY_RANGE * 0.95f) {
      continue;
    }
    const float share = ally.health / ally.maxHealth;
    const bool better = healthiest ? share > bestShare : share < bestShare;
    if (!best || better || (share == bestShare && id < best->id)) {
      best = &ally;
      bestShare = share;
    }
  }
  return best;
}

// Valthor (twelve-slot, valthor-kit.md), a stand-in pilot until he is on the
// roster. The heart of it: three sigils of a ritual ready, hand the hits to a
// Regent, then perform it untouched, with a Beacon's copy beside it. Around
// that he makes whichever spell the fight asks for, keeps one in Scheme and
// one in Contingency, stays in the domain and gathers with the portal.
void valthorInput(const Player &me,
                  const std::unordered_map<uint32_t, Player> &players,
                  const std::unordered_map<uint32_t, Enemy> &enemies,
                  const Enemy &target, ClientInputPacket &input) {
  using namespace Arena::Tuning;
  using Spell = ValthorSpell;
  using Source = ValthorSource;
  namespace V = Config::Valthor;
  constexpr uint8_t SHIFT = InputButtons::Mobility;
  constexpr int PACK = 3; // this many in the fight is worth his ultimate
  input.aimX = target.x;
  input.aimY = target.y;

  // The fight: who is on whom.
  int near = 0, onMe = 0, loose = 0, packed = 0;
  const Enemy *caster = nullptr;
  for (const auto &[id, e] : enemies) {
    (void)id;
    if (e.state == EnemyState::Dead || e.health <= 0.0f ||
        e.targetPlayerId == 0 || Arena::isCivilian(e.type) || e.isPrisoner())
      continue;
    if (dist(me.x, me.y, e.x, e.y) > V::REGENT_SIGHT)
      continue;
    near++;
    if (e.targetPlayerId == me.id) {
      onMe++;
    } else if (e.targetPlayerId != me.linkId && !e.ccImmune &&
               Ground::dist(me.kitX, me.kitY, e.x, e.y) < V::DOMAIN_RADIUS) {
      loose++;
    }
    if (dist(target.x, target.y, e.x, e.y) <= V::BLOODLINE_RADIUS)
      packed++;
    if (e.channeling && !caster &&
        dist(me.x, me.y, e.x, e.y) <= V::SPELL_RANGE * 0.95f)
      caster = &e;
  }
  const Player *weakest = valthorAlly(me, players, false);
  const Player *healthiest = valthorAlly(me, players, true);
  float crew = 0.0f;
  int heroes = 0;
  for (const auto &[id, p] : players) {
    if (id == me.id || p.characterId == 0 || !p.isAlive())
      continue;
    crew += p.health / p.maxHealth;
    heroes++;
  }
  crew = heroes > 0 ? crew / heroes : 1.0f;

  const bool home =
      Ground::dist(me.kitX, me.kitY, me.x, me.y) <= V::DOMAIN_RADIUS * 0.8f;
  const bool crowned = me.linkId != 0; // the domain is with his Regent
  const bool fighting = target.targetPlayerId != 0;
  const bool boss = target.isBoss();
  const Spell made = valthorSpell(me.kitMode);
  const Spell ritual = valthorRitual(me.kitDetail);
  const Spell scheme = valthorScheme(me.kitDetail);
  const Spell plan = valthorContingency(me.kitDetail);
  const Spell last = valthorLastSpell(me.propX);
  const float left = target.health / target.maxHealth;
  const bool regentSoon = me.cooldownMs[8] <= 4000.0f && !crowned &&
                          healthiest &&
                          healthiest->health > healthiest->maxHealth * 0.6f &&
                          (boss || near >= PACK);

  // The ritual that suits the fight: Exsanguinate for a boss that is nearly
  // dead, the Bargain while the crew has a pack to spend everything on, else
  // the Hand.
  const Spell rite = boss && left < 0.4f ? Spell::Exsanguinate
                     : near >= 5 || boss ? Spell::DarkBargain
                                         : Spell::HandBelow;
  const bool empowered = target.frenzy > 0 || target.evolved;
  Spell want = Spell::HandBelow;
  if (caster && caster->id == target.id) {
    want = Spell::Summons;
  } else if (weakest && weakest->health < weakest->maxHealth * 0.4f) {
    want = Spell::Conscript;
  } else if (crowned && ritual == Spell::None) {
    want = rite;
  } else if (regentSoon && ritual == Spell::None) {
    want = rite;
  } else if (plan == Spell::None && slotReady(me, 14)) {
    want = Spell::Conscript;
  } else if (loose >= 2) {
    want = Spell::Kneel;
  } else if (crew < 0.55f && near >= PACK) {
    want = Spell::AllBlowsAreMine;
  } else if (crew < 0.75f) {
    want = Spell::Tribute;
  } else if (empowered) {
    want = Spell::Usurp;
  } else if (packed >= 3) {
    want = Spell::Bloodline;
  } else if (ritual == Spell::None) {
    want = rite;
  } else {
    want = Spell::Tribute;
  }

  // The source to press next for `want`: with the last two sigils kept if
  // they are part of it.
  const auto nextSource = [&](Spell spell) {
    static const Source ALL[3] = {Source::Iron, Source::Blood, Source::Abyss};
    const Source b = valthorSigil(me.kitMode, 1);
    const Source c = valthorSigil(me.kitMode, 2);
    for (Source s : ALL) {
      if (valthorSpell(b, c, s) == spell)
        return s;
    }
    for (Source s : ALL) {
      for (Source t : ALL) {
        if (valthorSpell(c, s, t) == spell)
          return s;
      }
    }
    for (Source s : ALL) {
      for (Source t : ALL) {
        for (Source u : ALL) {
          if (valthorSpell(s, t, u) == spell)
            return s;
        }
      }
    }
    return Source::Iron;
  };
  const auto keyOf = [&](Source s) -> uint8_t {
    return s == Source::Iron    ? InputButtons::Special
           : s == Source::Blood ? InputButtons::Secondary
                                : InputButtons::Core;
  };
  const auto onAlly = [&](Spell spell) {
    if (spell == Spell::Conscript && weakest)
      input.hoverAllyId = weakest->id;
  };

  const bool canPromise =
      (me.kitDetail & VALTHOR_PROMISE_USED_BIT) == 0 && made != Spell::None;
  uint8_t press = 0;
  if (fighting && canPromise && slotReady(me, 12) && weakest &&
      weakest->health < weakest->maxHealth * 0.35f) {
    input.hoverAllyId = weakest->id;
    press = SHIFT | InputButtons::Ultimate;
  } else if (fighting && regentSoon && slotReady(me, 8) &&
             (ritual != Spell::None ||
              (valthorIsRitual(made) && me.cooldownMs[11] <= 700.0f))) {
    // The danger goes first, so the ritual never feels a hit.
    input.hoverAllyId = healthiest->id;
    press = InputButtons::Ultimate;
  } else if (fighting && slotReady(me, 11) && made != Spell::None &&
             (made == want ||
              (crowned && ritual == Spell::None && valthorIsRitual(made))) &&
             !(valthorIsRitual(made) &&
               (ritual != Spell::None || (regentSoon && !crowned)))) {
    onAlly(made);
    press = InputButtons::CoreF;
  } else if (fighting && slotReady(me, 10) && valthorIsRitual(last) &&
             ritual != Spell::None && near > 0) {
    press = InputButtons::Flash; // the same ritual again, out of reach
  } else if (made == Spell::Conscript && plan == Spell::None &&
             slotReady(me, 14)) {
    press = SHIFT | InputButtons::CoreF;
  } else if (fighting && scheme != Spell::None && slotReady(me, 7) &&
             me.cooldownMs[11] > 1500.0f &&
             (scheme == want || scheme == Spell::Bloodline)) {
    onAlly(scheme);
    press = SHIFT | InputButtons::Core;
  } else if (scheme == Spell::None && slotReady(me, 7) &&
             (made == Spell::Bloodline || made == Spell::Tribute ||
              made == Spell::Kneel) &&
             me.cooldownMs[11] > 1500.0f) {
    press = SHIFT | InputButtons::Core;
  } else if (fighting && !crowned && !home && slotReady(me, 13)) {
    input.aimX = me.x;
    input.aimY = me.y;
    press = SHIFT | InputButtons::Flash;
  } else if (onMe > 0 && slotReady(me, 6) &&
             (ritual != Spell::None || me.health < me.maxHealth * 0.7f)) {
    press = SHIFT | InputButtons::Secondary;
  } else if (fighting && slotReady(me, 5) &&
             Ground::dist(me.kitX, me.kitY, target.x, target.y) >
                 V::DOMAIN_RADIUS) {
    press = SHIFT | InputButtons::Special;
  } else if (slotReady(me, 1)) {
    // Holding the right three: the oldest again keeps them.
    press =
        keyOf(made == want ? valthorSigil(me.kitMode, 0) : nextSource(want));
  }
  // A press is an edge: let the keys up for a tick between two.
  if ((me.buttons & ~(SHIFT | InputButtons::Primary)) == 0) {
    input.buttons |= press;
  }
}

// Zephyr (twelve-slot, ZEPHYR_KIT.md): kick the hard casts, break the Brute
// that winds up, keep the crew's Tailwind up, stun-lock his target with
// Thunderbolts, and burn: Calm, then the Hurricane entry (Squall,
// Hurricane, Squall, Storm Cell), Thunderclap when the pack has drifted in.
// The "rule:" tags name each rule for its lesson (HeroTutorialLessons.cpp;
// tests/test_hero_tutorial.cpp reads them): a new press needs a tag.
void zephyrInput(const Player& me,
                 const std::unordered_map<uint32_t, Player>& players,
                 const std::unordered_map<uint32_t, Enemy>& enemies,
                 const Enemy& target, ClientInputPacket& input) {
  constexpr uint8_t SHIFT = InputButtons::Mobility;
  // The Atrophy plan's numbers (measured, ArenaSim GAMBIT_SIM_ATROPHY): the
  // crew chips about 13 poise a second into the boss, a Thunderbolt about
  // 70; a kick 0.4 s before the cast lands still lands first.
  constexpr float ATROPHY_LATE_KICK_MS = 400.0f;
  constexpr float ATROPHY_BREAK_SOON = 40.0f;
  constexpr float ATROPHY_CHIP_PER_S = 15.0f;
  constexpr float ATROPHY_BOLT_POISE = 80.0f;
  constexpr float ATROPHY_GALE_MS = 700.0f;  // a Gale's cast, at 4 Static
  using namespace Arena::Tuning;
  const int st = me.kitMode & ZEPHYR_STATIC_MASK;
  const int tailwind = (me.kitMode & ZEPHYR_TAILWIND_MASK) >> ZEPHYR_TAILWIND_SHIFT;
  const bool raging = (me.kitMode & ZEPHYR_HURRICANE_BIT) != 0;
  const float mana = static_cast<float>(me.resource);
  int near = 0, close = 0;
  const Enemy* kick = nullptr;
  const Enemy* crush = nullptr;
  for (const auto& [id, e] : enemies) {
    if (e.state == EnemyState::Dead || Arena::isCivilian(e.type) ||
        e.isPrisoner()) {
      continue;
    }
    const float d = dist(me.x, me.y, e.x, e.y);
    if (d <= 420.0f) near++;
    if (d <= 140.0f + e.radius) close++;
    if (e.channeling && d <= 520.0f && (!kick || (e.hardCast && !kick->hardCast))) {
      kick = &e;
    }
    // The Overlord's own cast outranks every other (its Coil Spawn cast
    // Toxic Atrophy too).
    if (e.channeling && e.hardCast && d <= 520.0f &&
        e.mob == Arena::InstanceMob::BroodOverlord) {
      kick = &e;
    }
    if (e.heavyBlow && e.state == EnemyState::Attack && d <= 400.0f &&
        e.poise >= e.poiseMax() * 0.55f) {
      crush = &e;
    }
  }
  input.aimX = target.x;
  input.aimY = target.y;
  // A key held from last tick must come up before it can be pressed again.
  auto press = [&](uint8_t buttons) {
    input.buttons = Crew::pressKeys(me, buttons);
  };
  auto at = [&](const Enemy& e) {
    input.aimX = e.x;
    input.aimY = e.y;
  };
  // Stolen Breath is kept for the Overlord's chain while it is due: spent
  // on anything else, it would be cooling when the chain starts.
  if (kick && kick->mob != Arena::InstanceMob::BroodOverlord &&
      atrophyDue(enemies)) {
    kick = nullptr;  // rule: breath kept for the chain
  }
  // The Overlord's Toxic Atrophy chain: three 2 s casts, 0.7 s apart, and a
  // kick or a break only brings the next one sooner. Stolen Breath (8 s)
  // stops one; the other two are poise breaks (300 on the boss), so the
  // bar is the plan: filled to just short of a break before the chain,
  // never broken between casts (that stops nothing), poured into while a
  // cast runs, and the kick goes late in a cast no break will reach.
  if (const Enemy* ovl = atrophyDue(enemies)) {
    const Enemy::Boss& b = ovl->boss;
    const float d = dist(me.x, me.y, ovl->x, ovl->y);
    const float full = ovl->poiseMax();
    // A Gale under way that lands before this cast does counts as poise
    // already in.
    const bool boltIn = me.castSlot == 1 && st >= ZEPHYR_STATIC_MAX &&
                        me.castTotalMs - me.castMs < ovl->windupMs;
    const float soon = ovl->poise + (boltIn ? ATROPHY_BOLT_POISE : 0.0f);
    if (b.atrophyCasting && ovl->channeling) {
      if (slotReady(me, 5) && ovl->windupMs <= ATROPHY_LATE_KICK_MS &&
          soon < full - ATROPHY_BREAK_SOON) {
        at(*ovl);
        press(SHIFT | InputButtons::Special);  // rule: cast chain: late breath
        return;
      }
      if (d <= 400.0f && slotReady(me, 6) && mana >= 10.0f) {
        at(*ovl);
        press(SHIFT |
              InputButtons::Secondary);  // rule: cast chain: pressure drop
        return;
      }
      if (d <= 200.0f && slotReady(me, 7) && mana >= 10.0f) {
        press(SHIFT | InputButtons::Core);  // rule: cast chain: thunderclap
        return;
      }
      if (me.castSlot >= 0) return;  // a Gale on its way: let it land
      // A Gale that would land after this cast ends, and break the bar
      // then, stops nothing and empties it for the next.
      const bool late = ovl->windupMs < ATROPHY_GALE_MS;
      if (d <= 400.0f && slotReady(me, 1) && mana >= 6.0f &&
          (!late || ovl->poise + ATROPHY_BOLT_POISE < full)) {
        at(*ovl);
        press(InputButtons::Special);  // rule: cast chain: thunderbolt
        return;
      }
    } else if (&target == ovl) {
      // Before the chain, or between its casts: hold off a bolt that would
      // break it now. The crew's chip fills it meanwhile.
      const float dueS = b.atrophyLeft > 0
                             ? b.atrophyGapMs / 1000.0f
                             : std::max(0.0f, b.atrophyMs / 1000.0f);
      const float coming = ovl->poise + ATROPHY_CHIP_PER_S * dueS;
      if (coming + ATROPHY_BOLT_POISE >= full) {
        input.buttons = 0;  // rule: cast chain: hold the bolt
        return;
      }
    }
  }
  // Reactions, off the global cooldown.
  if (kick && (kick->hardCast || kick->windupMs < 900.0f) && slotReady(me, 5)) {
    at(*kick);
    press(SHIFT | InputButtons::Special);  // rule: stolen breath
    return;
  }
  // Stolen Breath on cooldown: a break stops the cast just as well (a
  // Stun). Pressure Drop if 35 finishes it, a Thunderbolt if 50 does,
  // Thunderclap if it stands close enough to be thrown.
  if (kick && kick->hardCast && !slotReady(me, 5)) {
    // Against the Overlord's chain every bit of poise counts toward the
    // one break that can stop a second cast, so do not wait to finish it.
    const bool chain = kick->mob == Arena::InstanceMob::BroodOverlord;
    const float need =
        chain ? 0.0f : kick->poiseMax() - kick->poise;
    const float d = dist(me.x, me.y, kick->x, kick->y);
    if (need <= 35.0f && d <= 400.0f && slotReady(me, 6) && mana >= 10.0f) {
      at(*kick);
      press(SHIFT |
            InputButtons::Secondary);  // rule: break the cast: pressure drop
      return;
    }
    if (d <= 200.0f && slotReady(me, 7) && mana >= 10.0f) {
      press(SHIFT | InputButtons::Core);  // rule: break the cast: thunderclap
      return;
    }
    if (need <= 50.0f && (chain || st >= ZEPHYR_STATIC_MAX) && d <= 400.0f &&
        me.castSlot < 0 && slotReady(me, 1) && mana >= 6.0f) {
      at(*kick);
      press(InputButtons::Special);  // rule: break the cast: thunderbolt
      return;
    }
  }
  if (crush && slotReady(me, 6) && mana >= 10.0f) {
    at(*crush);
    press(SHIFT |
          InputButtons::Secondary);  // rule: pressure drop on a heavy blow
    return;
  }
  // Gather: the pack is on the crew but spread out (a pull just started):
  // hold Vortex on its centre for a full-size swirl and set it down
  // together for the area damage. Held, it keeps the key down until full.
  // The tank's Chain Drag goes first; Vortex only while it is cooling.
  {
    int engaged = 0, wide = 0;
    float cx = 0.0f, cy = 0.0f;
    for (const auto& [id, e] : enemies) {
      if (!hostile(e) || e.targetPlayerId == 0) continue;
      if (dist(me.x, me.y, e.x, e.y) > 700.0f) continue;
      engaged++;
      cx += e.x;
      cy += e.y;
    }
    if (engaged > 0) {
      cx /= engaged;
      cy /= engaged;
      for (const auto& [id, e] : enemies) {
        if (!hostile(e) || e.targetPlayerId == 0) continue;
        if (dist(me.x, me.y, e.x, e.y) > 700.0f) continue;
        if (dist(e.x, e.y, cx, cy) > 130.0f) wide++;
      }
    }
    if (me.chargeSlot == 2) {
      input.aimX = engaged > 0 ? cx : target.x;
      input.aimY = engaged > 0 ? cy : target.y;
      // Hold to full (1.2 s: radius 240), then let go to set them down.
      input.buttons = me.chargeMs < 1150.0f ? InputButtons::Secondary : 0;
      return;
    }
    if (engaged >= 3 && wide >= 2 && !tankGathering(me, players) &&
        slotReady(me, 2) && mana >= 10.0f &&
        dist(me.x, me.y, cx, cy) <= 460.0f) {
      input.aimX = cx;
      input.aimY = cy;
      input.buttons = InputButtons::Secondary;  // rule: vortex
      return;
    }
  }
  if (close >= 2 && slotReady(me, 7) && mana >= 10.0f) {
    press(SHIFT | InputButtons::Core);  // rule: thunderclap
    return;
  }
  // The cycle (ZEPHYR_KIT.md, "The cycle"; an Arcane-style rotation): hold
  // 4 Static and Thunderbolt the target; burn when Storm Cell is up (45 s),
  // a big burn when the Hurricane is too (90 s), each in the Storm Front
  // that Calm opens 3 s earlier. Static is spent for the crew only when a
  // refill is coming, to load an erupting cell, or when Tailwind is fading.
  const float cellCd = me.cooldownMs[11];
  const float calmCd = me.cooldownMs[12];
  // Off cooldown, whatever the GCD says (slotReady waits out the GCD too,
  // which made a Squall's GCD read as "no Hurricane this burn").
  const bool hurricaneUp = me.cooldownMs[8] <= 0.0f;
  const bool calming = calmCd > ZEPHYR_CALM_COOLDOWN_MS - ZEPHYR_CALM_MS;
  // Calm 3 s before the next burn, and only then: off schedule it would
  // miss every cell after (both are 45 s).
  if (slotReady(me, 12) && cellCd <= ZEPHYR_CALM_MS + 500.0f) {
    press(SHIFT | InputButtons::Ultimate);  // rule: calm before a burn
    return;
  }
  if (me.castSlot >= 0) return;  // rule: let the cast land
  // Out of kick range of the caster he answers for: dash in if it is far
  // (a movement spell in the rotation), and start no cast while walking
  // in (a cast roots him; walking under the GCD is free).
  const Enemy* duty = kickDuty(me, enemies);
  const float dutyDist = duty ? dist(me.x, me.y, duty->x, duty->y) : 0.0f;
  const bool outOfPosition = duty && dutyDist > PLAYMAKER_KICK_LEASH;
  if (duty && dutyDist > 750.0f && slotReady(me, 10) && mana >= 15.0f) {
    at(*duty);
    press(InputButtons::Flash);  // rule: tempest dash
    if (input.buttons) return;
    input.aimX = target.x;
    input.aimY = target.y;
  }
  // The burns wait out the calm (Static built meanwhile), then go.
  const bool burnReady = slotReady(me, 11) && !calming && near >= 2;
  // The big burn: Squall, Hurricane, Squall, Storm Cell while it flies.
  if (burnReady && near >= 3 && hurricaneUp && mana >= 20.0f) {
    if (st >= ZEPHYR_STATIC_MAX && slotReady(me, 3)) {
      press(InputButtons::Core);  // rule: big burn: squall
    } else if ((st >= ZEPHYR_STATIC_MAX || st == 0) && slotReady(me, 8)) {
      press(InputButtons::Ultimate);  // rule: big burn: hurricane
    } else if (st > 0 && slotReady(me, 1)) {
      press(InputButtons::Special);  // rule: big burn: top up
    }
    return;  // the big burn waits on the GCD; no mini burn instead
  }
  if (raging && slotReady(me, 11)) {
    if (st >= ZEPHYR_STATIC_MAX && slotReady(me, 3)) {
      press(InputButtons::Core);  // rule: hurricane: second squall
    } else if (st == 0) {
      press(InputButtons::CoreF);  // rule: hurricane: storm cell
    }
    if (input.buttons) return;
  }
  // The mini burn: Squall at 4 Static, Storm Cell while it flies.
  if (burnReady && !hurricaneUp && !raging) {
    if (st >= ZEPHYR_STATIC_MAX && slotReady(me, 3)) {
      press(InputButtons::Core);  // rule: mini burn: squall
    } else if (st == 0) {
      press(InputButtons::CoreF);  // rule: mini burn: storm cell
    }
    if (input.buttons) return;
  }
  // Load the cell: a Squall that lands just before it erupts, then a couple
  // of Gales to build Static back. Server-side the kit's timer says when;
  // a client reads it from the cooldown (Haste makes that a little early).
  float cellLeft = me.kitTimer[7];
  if (cellLeft <= 0.0f && !raging && !slotReady(me, 11)) {
    cellLeft = std::max(0.0f, cellCd - (ZEPHYR_CELL_COOLDOWN_MS - ZEPHYR_CELL_MS));
  }
  if (raging && me.kitTarget != 0) cellLeft = me.kitX;  // erupts as it ends
  if (cellLeft > 700.0f && cellLeft < 1900.0f && st >= 2 && slotReady(me, 3)) {
    auto cell = enemies.find(me.kitTarget);
    if (cell != enemies.end() && cell->second.state != EnemyState::Dead) {
      at(cell->second);
    }
    press(InputButtons::Core);  // rule: squall into the cell
    return;
  }
  if (near >= 3 && slotReady(me, 14) && mana >= 30.0f) {
    press(SHIFT | InputButtons::CoreF);  // rule: updraft
    return;
  }
  // Between burns: keep the crew's Tailwind from lapsing, only when it is
  // nearly gone and no burn is close (not every fourth cast).
  if (st >= ZEPHYR_STATIC_MAX && tailwind <= 1 && cellCd > 8000.0f &&
      slotReady(me, 3)) {
    press(InputButtons::Core);  // rule: tailwind upkeep
    return;
  }
  // Breath for the next burn: Storm Cell (10), and the Hurricane (20) when
  // it comes with it. Below that, Gusts (the auto) instead of Gales.
  float reserve = cellCd < 12000.0f ? 10.0f : 0.0f;
  if (me.cooldownMs[8] < 12000.0f) reserve += 20.0f;
  const float galeCost = st >= ZEPHYR_STATIC_MAX ? 6.0f : 2.0f + st;
  if (slotReady(me, 1) && mana - galeCost >= reserve && !outOfPosition) {
    press(InputButtons::Special);  // rule: gale and thunderbolt
  } else {
    input.buttons = InputButtons::Primary;  // Gust
  }
}

// Mina (twelve-slot, MINA_KIT.md): Kick the ball into the pack and Kick it
// again as it lands (Perfect), then cash the Heat in the way the pack calls
// for: Detonate on a clump, Penalty on a big or nearly dead one, Scatter
// Shot when it is spread; Stick on a big one; the Big One on a clump, set off
// once it is hot. Bicycle Kick and Dive to get out.
void minaInput(const Player& me,
               const std::unordered_map<uint32_t, Player>& players,
               const std::unordered_map<uint32_t, Enemy>& enemies,
               const Enemy& target, ClientInputPacket& input) {
  constexpr uint8_t SHIFT = InputButtons::Mobility;
  using namespace Arena::Tuning;
  (void)players;
  input.aimX = target.x;
  input.aimY = target.y;
  auto press = [&](uint8_t buttons) {
    input.buttons = (me.buttons & buttons) == buttons ? 0 : buttons;
  };
  const int heat = minaHeat(me.resource);
  const int bigHeat = minaBigHeat(me.resource);
  const uint8_t ball = me.kitMode & MINA_BALL_MASK;
  const bool feet = ball == MINA_BALL_FEET;
  const bool perfect = (me.kitMode & MINA_PERFECT_BIT) != 0;
  const bool big = (me.kitMode & MINA_BIG_BIT) != 0;
  const bool bigFeet = big && dist(me.x, me.y, me.propX, me.propY) <= 1.0f;
  const bool bigPerfect = (me.kitMode & MINA_BIG_PERFECT_BIT) != 0;
  const float bx = me.kitX, by = me.kitY;
  int clump = 0, onMe = 0, close = 0, nearBall = 0, nearBig = 0, spread = 0;
  const Enemy* chaser = nullptr;
  const float bigR = MINA_BIG_RADIUS + MINA_BIG_RADIUS_PER_HEAT * bigHeat;
  for (const auto& [id, e] : enemies) {
    if (!hostile(e)) continue;
    const float d = dist(me.x, me.y, e.x, e.y);
    if (dist(e.x, e.y, target.x, target.y) <= 170.0f) clump++;
    if (d <= 500.0f) spread++;
    if (d <= 150.0f + e.radius) close++;
    if (dist(e.x, e.y, bx, by) <= 120.0f + e.radius) nearBall++;
    if (big && dist(e.x, e.y, me.propX, me.propY) <= bigR) nearBig++;
    if (e.targetPlayerId == me.id && d <= 260.0f) {
      onMe++;
      chaser = &e;
    }
  }
  const float hp = me.health / std::max(1.0f, me.maxHealth);
  const bool bigOne = target.maxHealth >= 800.0f ||
                      target.health < 0.4f * target.maxHealth;
  // Getting out.
  if (slotReady(me, 13) &&
      ((onMe >= 2 && close >= 1) || (hp < 0.35f && onMe > 0))) {
    press(SHIFT | InputButtons::Flash);  // Dive
    return;
  }
  if (close >= 2 && slotReady(me, 6) && chaser) {
    input.aimX = chaser->x;
    input.aimY = chaser->y;
    press(SHIFT | InputButtons::Secondary);  // Bicycle Kick: leaves the ball
    return;
  }
  if (me.castSlot >= 0) return;  // let Penalty land
  // The Big One: a second ball at her feet; Kick sends it first. Set it
  // off once it is hot among them, or full anywhere near them.
  if (big && !bigFeet &&
      ((nearBig >= 2 && bigHeat >= 6) ||
       (nearBig >= 1 && bigHeat >= MINA_HEAT_MAX))) {
    press(InputButtons::Ultimate);
    return;
  }
  if (!big && clump >= 2 && slotReady(me, 8) && slotReady(me, 1) &&
      dist(me.x, me.y, target.x, target.y) < 540.0f) {
    press(InputButtons::Ultimate);
    return;
  }
  // The execute: Penalty anything below 40% in reach (it reads the Heat
  // and spends none), whatever the Heat.
  if (slotReady(me, 5) && target.health < 0.4f * target.maxHealth &&
      dist(me.x, me.y, target.x, target.y) < 540.0f) {
    press(SHIFT | InputButtons::Special);  // Penalty
    return;
  }
  if (me.linkId == 0 && slotReady(me, 11) && bigOne) {
    press(InputButtons::CoreF);  // Mark Your Man
    return;
  }
  // Scatter Shot reads the Heat and keeps it: on two or more.
  if (heat >= 4 && spread >= 2 && slotReady(me, 7)) {
    press(SHIFT | InputButtons::Core);
    return;
  }
  if (slotReady(me, 12) && clump >= 2) {
    press(SHIFT | InputButtons::Ultimate);  // In the Zone
    return;
  }
  // The Perfect Kick, whatever else is going on.
  const bool energy = me.kitMeter >= 25;  // a Kick's cost
  if ((perfect || bigPerfect) && energy && slotReady(me, 1)) {
    press(InputButtons::Special);
    return;
  }
  // Cash in.
  if (ball == MINA_BALL_STUCK && heat >= 3 && slotReady(me, 3)) {
    press(InputButtons::Core);  // Detonate it on its rider
    return;
  }
  // Hot: spend it the way the pack calls for. Full, any head will do.
  const bool hot = heat >= 8;
  const bool out = ball == MINA_BALL_FLYING || ball == MINA_BALL_RETURNING;
  if (hot && slotReady(me, 3) && out &&
      (nearBall >= 2 || (heat >= MINA_HEAT_MAX && nearBall >= 1))) {
    press(InputButtons::Core);  // Detonate it in the pack
    return;
  }
  if (hot && feet) {
    if (bigOne && slotReady(me, 5)) {
      press(SHIFT | InputButtons::Special);  // Penalty
      return;
    }
    if (spread >= 3 && clump < 3 && slotReady(me, 7)) {
      press(SHIFT | InputButtons::Core);  // Scatter Shot
      return;
    }
    if (target.maxHealth >= 800.0f && slotReady(me, 2)) {
      press(InputButtons::Secondary);  // Stick it on the big one
      return;
    }
    if (close >= 2 && slotReady(me, 3)) {
      press(InputButtons::Core);  // point blank
      return;
    }
  }
  // A ball left lying (or riding something, cold): fetch it. Close, step
  // over it; else call it back through whatever is in the way.
  if (ball == MINA_BALL_GROUND || (ball == MINA_BALL_STUCK && heat < 3)) {
    const float d = dist(me.x, me.y, bx, by);
    if (ball == MINA_BALL_GROUND && d <= 170.0f && slotReady(me, 10)) {
      input.aimX = bx;
      input.aimY = by;
      press(InputButtons::Flash);  // Step-over it
      return;
    }
    if (slotReady(me, 14)) {
      press(SHIFT | InputButtons::CoreF);
      return;
    }
  }
  // The rally: Kick it from her feet; while it is out, mini balls.
  if (slotReady(me, 1) && energy && (feet || bigFeet)) {
    press(InputButtons::Special);
  }
}

bool ready(const Player& player, int slot) {
  return player.actionLockMs <= 0.0f && player.cooldownMs[slot] <= 0.0f &&
         !(player.buttons & (1u << slot));
}

float missingHealth(const Player& player) {
  return std::max(0.0f, player.maxHealth - player.health);
}

float danger(const Player& ally,
             const std::unordered_map<uint32_t, Enemy>& enemies) {
  float pressure = 0.0f;
  for (const auto& [id, enemy] : enemies) {
    if (!hostile(enemy) || enemy.targetPlayerId != ally.id) continue;
    const float reach = enemy.attackRange + enemy.radius + 100.0f;
    if (dist(ally.x, ally.y, enemy.x, enemy.y) <= reach)
      pressure += enemy.damage;
  }
  return pressure;
}

bool aimEscape(const Player& me, const Enemy& threat,
               const CollisionSystem* collision, ClientInputPacket& input) {
  if (!collision) return false;
  float best = dist(me.x, me.y, threat.x, threat.y) + 90.0f;
  bool found = false;
  for (const CollisionShape& shape : collision->getShapes()) {
    if (!CollisionSystem::isTerrain(shape)) continue;
    float x, y;
    CollisionSystem::closestPoint(shape.aabb, me.x, me.y, x, y);
    if (dist(me.x, me.y, x, y) > Arena::Tuning::LIFELINE_RANGE - 10.0f)
      continue;
    const float separation = dist(x, y, threat.x, threat.y);
    if (separation <= best) continue;
    best = separation;
    input.aimX = x;
    input.aimY = y;
    found = true;
  }
  return found;
}

// Isaac (twelve-slot, ISAAC_KIT.md): Hallowing and Palm/Ray to build
// Devotion, Mending then Benediction on whoever is going down, the lantern
// on the crew's front, Kindle when it is full and several are hurt, and the
// big saves (Answered Prayer, Sanctuary, Last Light, Intercession) for a
// life in danger.
void isaacInput(const Player& me,
                const std::unordered_map<uint32_t, Player>& players,
                const Player* patient, const Enemy* target,
                const Player* fallen, ClientInputPacket& input) {
  constexpr uint8_t SHIFT = InputButtons::Mobility;
  using namespace Arena::Tuning;
  input.buttons = 0;
  input.attackTargetId = target ? target->id : 0;
  const float mana = static_cast<float>(me.resource);
  const float light = me.propX;
  auto press = [&](uint8_t buttons) {
    input.buttons = (me.buttons & buttons) == buttons ? 0 : buttons;
  };
  // Aim at an ally the way a player hovers one: heals, saves and the lantern
  // go to the crewmate named in the input (ClientInputPacket::hoverAllyId),
  // not to whoever is nearest the aim point.
  auto at = [&](const Player& p) {
    input.aimX = p.x;
    input.aimY = p.y;
    input.hoverAllyId = p.id;
  };
  auto frac = [](const Player& p) { return p.health / std::max(1.0f, p.maxHealth); };
  float lx = me.kitX, ly = me.kitY;
  int hurtInLight = 0, hurtNear = 0;
  const Player* front = nullptr;  // the ally the pack is hitting most
  float frontPressure = 0.0f;
  for (const auto& [id, p] : players) {
    if (p.isDead() || p.characterId == 0) continue;
    if (frac(p) < 0.8f) {
      if (Ground::inCircle(lx, ly, ISAAC_LANTERN_RADIUS, p.x, p.y, PLAYER_RADIUS))
        hurtInLight++;
      if (dist(p.x, p.y, me.x, me.y) <= ISAAC_HEAL_RANGE) hurtNear++;
    }
    const Arena::KitInfo* kit = Arena::kitInfo(p.characterId);
    float weight = kit && kit->archetype == Arena::Archetype::Defender ? 2.0f : 1.0f;
    if (p.id != me.id && weight > frontPressure) {
      frontPressure = weight;
      front = &p;
    }
  }
  const float pf = patient ? frac(*patient) : 1.0f;
  const bool patientInReach =
      patient && dist(me.x, me.y, patient->x, patient->y) <= ISAAC_HEAL_RANGE;

  // Mid-cast: only what is off the global cooldown.
  if (me.castSlot >= 0) {
    if (patient && pf < 0.3f && slotReady(me, 13) &&
        !(me.kitMode & ISAAC_PRAYER_BIT)) {
      press(SHIFT | InputButtons::Flash);  // Answered Prayer
      return;
    }
    if (hurtInLight >= 2 && light >= 60.0f && slotReady(me, 10)) {
      press(InputButtons::Flash);  // Kindle
    }
    return;
  }
  // Rekindle (Shift+Q, a battle rez) on a body in reach. Slot 5 was Ray of
  // Benevolence before permadeath; aimed at an enemy it raised no one.
  if (fallen && slotReady(me, 5) && mana >= 20.0f &&
      dist(me.x, me.y, fallen->x, fallen->y) <= ISAAC_HEAL_RANGE * 0.8f) {
    at(*fallen);
    press(SHIFT | InputButtons::Special);
    return;
  }
  // The lantern goes on the front once he is fighting.
  if (front && me.linkId == me.id && slotReady(me, 11) && target) {
    at(*front);
    press(InputButtons::CoreF);
    return;
  }
  if ((hurtInLight >= 2 && light >= 80.0f) ||
      (me.kitMode & (ISAAC_STORED_SANCTUARY_BIT | ISAAC_STORED_LAST_LIGHT_BIT))) {
    if (hurtInLight >= 2 && slotReady(me, 10)) {
      press(InputButtons::Flash);  // Kindle
      return;
    }
  }
  if (patientInReach) {
    if (pf < 0.2f && slotReady(me, 12)) {
      at(*patient);
      press(SHIFT | InputButtons::Ultimate);  // Last Light
      return;
    }
    if (pf < 0.35f && slotReady(me, 6) && mana >= 8.0f) {
      at(*patient);
      press(SHIFT | InputButtons::Secondary);  // Sanctuary
      return;
    }
    if (patient->id != me.id && pf < 0.4f && slotReady(me, 14) &&
        mana >= 5.0f) {
      at(*patient);
      press(SHIFT | InputButtons::CoreF);  // Intercession
      return;
    }
  }
  if (hurtNear >= 2 && slotReady(me, 8) && mana >= 15.0f) {
    press(InputButtons::Ultimate);  // Dawn
    return;
  }
  if (patientInReach && pf < 0.55f && slotReady(me, 1) && mana >= 22.0f) {
    at(*patient);
    press(InputButtons::Special);  // Benediction
    return;
  }
  if (patientInReach && pf < 0.8f && slotReady(me, 2) && mana >= 6.0f) {
    at(*patient);
    press(InputButtons::Secondary);  // Mending (Grace)
    return;
  }
  if (patientInReach && pf < 0.95f && slotReady(me, 3) && mana >= 40.0f) {
    at(*patient);
    press(InputButtons::Core);  // Hallowing
    return;
  }
}

}  // namespace

ClientInputPacket CrewPilot::drive(
    const Player& me, const std::unordered_map<uint32_t, Player>& players,
    const std::unordered_map<uint32_t, Enemy>& enemies,
    const MatchStatePacket& match, const CollisionSystem* collision,
    std::mt19937& rng, float dtMs, uint64_t tick, bool idle) {
  ClientInputPacket input;
  input.inputSequence = inputSequence++;
  interactWanted = 0;
  typed.clear();
  interactCooldownMs = std::max(0.0f, interactCooldownMs - dtMs);
  input.moveLeft = input.moveRight = input.moveUp = input.moveDown = false;
  input.aimX = me.x + 50.0f;
  input.aimY = me.y;

  const auto phase = static_cast<Arena::MatchPhase>(match.phase);
  bool fighting = (phase == Arena::MatchPhase::Round ||
                   phase == Arena::MatchPhase::BossFight) &&
                  me.isAlive() && me.characterId != 0;
  if (fighting) {
    float shipX = match.shipX, shipY = match.shipY;
    float shipDist = dist(me.x, me.y, shipX, shipY);
    // The shield lies on the ground (Ground.h).
    const float shieldDist = Ground::dist(me.x, me.y, shipX, shipY);

    const auto* myKit = Arena::kitInfo(me.characterId);
    if (!myKit) return input;
    const auto& kit = *myKit;
    const auto role = Arena::combatArchetype(kit, me.resource);
    const bool winger = role == Arena::Archetype::Winger;
    const bool defender = role == Arena::Archetype::Defender;
    const bool playmaker = role == Arena::Archetype::Playmaker;
    const bool striker = role == Arena::Archetype::Striker;
    const auto defendingShip = [&](const Enemy& enemy) {
      const bool hullInDanger = match.shipHealth < match.shipMaxHealth * 0.35f;
      return enemy.targetShip && (defender || playmaker || hullInDanger) &&
             dist(shipX, shipY, enemy.x, enemy.y) < 420.0f;
    };

    const Enemy* nearest = nullptr;
    const Enemy* behemoth = nullptr;
    float nearestDist = 1e9f;
    for (const auto& [id, enemy] : enemies) {
      if (!hostile(enemy)) continue;
      const float gap = dist(me.x, me.y, enemy.x, enemy.y) - enemy.radius;
      if (gap < nearestDist) {
        nearest = &enemy;
        nearestDist = gap;
      }
      // The arena's Behemoth walks on the ship. An instance mob built on it
      // (the Yard Hulk) does not: blocking its "path to the ship" parked
      // the tank by a Hulk asleep in its camp while a pack ate the
      // backline (the 2026-12-14 demo, between pulls 1 and 2).
      if (enemy.type == Arena::EnemyKind::VenoxaridBehemoth &&
          enemy.mob == Arena::InstanceMob::None &&
          (!behemoth ||
           gap < dist(me.x, me.y, behemoth->x, behemoth->y) - behemoth->radius))
        behemoth = &enemy;
    }

    const Player* leader = nullptr;
    const Player* strikerAlly = nullptr;
    // A body a battle rez could still raise (a Winger walks to it).
    const Player* fallen = nullptr;
    float fallenDist = 1e9f;
    for (const auto& [id, ally] : players) {
      if (id == me.id || ally.characterId == 0) continue;
      const float distance = dist(me.x, me.y, ally.x, ally.y);
      if (ally.isDead() && !ally.soulSpent && distance < fallenDist) {
        fallen = &ally;
        fallenDist = distance;
      }
      if (ally.isDead()) continue;  // permadeath: no body to stand on
      const auto* allyKit = Arena::kitInfo(ally.characterId);
      if (allyKit &&
          Arena::combatArchetype(*allyKit, ally.resource) ==
              Arena::Archetype::Striker &&
          (!strikerAlly ||
           distance < dist(me.x, me.y, strikerAlly->x, strikerAlly->y))) {
        strikerAlly = &ally;
      }
      if (isCpu(me.id) && !isCpu(id) &&
          (!leader || distance < dist(me.x, me.y, leader->x, leader->y))) {
        leader = &ally;
      }
    }

    // Cheap steering runs every tick, while skill controls how quickly pilots
    // notice a change and whether they spot the right target or intervention.
    decisionMs -= dtMs;
    if (decisionMs <= 0.0f && !idle) {
      decisionMs = 100.0f + (100 - skill) * 7.0f;
      useTactics = skill == 100 || std::uniform_int_distribution<int>(
                                       0, 99)(rng) < 35 + skill * 65 / 100;
      focusId = aidId = groupId = 0;
      if (useTactics) {
        float urgency = 0.0f;
        for (const auto& [id, ally] : players) {
          if (ally.characterId == 0 || ally.isDead()) continue;
          const float score =
              missingHealth(ally) + danger(ally, enemies) * 2.0f;
          if (score > urgency) {
            urgency = score;
            aidId = id;
          }
        }

        float best = -1e9f;
        float bestGroup = -1e9f;
        for (const auto& [id, enemy] : enemies) {
          if (!hostile(enemy)) continue;
          const float distance = dist(me.x, me.y, enemy.x, enemy.y);
          const bool boss = id == match.bossId;
          const bool raid = defendingShip(enemy);
          // An enemy on a crewmate that the Defender does not hold: his to
          // take back, by hitting it (he builds threat fast), from further
          // than he would walk to start a fight.
          const auto onWhom = players.find(enemy.targetPlayerId);
          const bool notHeld =
              defender && onWhom != players.end() && onWhom->first != me.id &&
              onWhom->second.isAlive() && onWhom->second.characterId != 0 &&
              dist(enemy.x, enemy.y, onWhom->second.x, onWhom->second.y) <
                  500.0f &&
              enemy.threatOf(me.id) < enemy.topThreat();
          if (distance > (raid ? 3000.0f : (notHeld ? 1400.0f : 800.0f)) &&
              !boss)
            continue;
          float score = -distance;
          if (boss) score += 1600.0f;
          // A Coil Spawn is fixed on one crewmate (no taunt moves it) and
          // its damage is mirrored onto the Overlord, so the crew kills
          // them before the boss: first those on whoever is lowest (often
          // the healer; how many are on them counts for less), the weakest
          // first, so they die one at a time. Left to cleave, two or three
          // on Isaac outlived him (seeds 3, 14, 26).
          if (enemy.mob == Arena::InstanceMob::CoilSpawn) {
            const auto fixed = players.find(enemy.fixateId);
            if (fixed != players.end() && fixed->second.isAlive() &&
                fixed->second.characterId != 0) {
              int onThem = 0;
              for (const auto& [otherId, other] : enemies) {
                if (hostile(other) &&
                    other.mob == Arena::InstanceMob::CoilSpawn &&
                    other.fixateId == enemy.fixateId)
                  ++onThem;
              }
              const Player& ally = fixed->second;
              score += 1800.0f + 120.0f * static_cast<float>(onThem - 1) +
                       1200.0f * missingHealth(ally) / ally.maxHealth +
                       300.0f * (1.0f - enemy.health / enemy.maxHealth);
            }
          }
          if (striker && enemy.type == Arena::EnemyKind::VenoxaridJuggernaut) {
            score += 1200.0f;
          }
          // The Bruiser (#126) is the Defender's to stand in front of.
          if (defender && enemy.type == Arena::EnemyKind::VenoxaridBruiser) {
            score += 1300.0f;
          }
          // A planted Hex totem barely takes damage: the Winger burns it out
          // with a heal; everyone else leaves it.
          if (enemy.type == Arena::EnemyKind::VenoxaridHexTotem &&
              enemy.hexPlanted) {
            continue;
          }
          // Mythic+ pack: a Striker burns the casters first.
          if (striker && enemy.packRole == Arena::PackRole::Hexer) {
            score += 700.0f;
          }
          if (playmaker && enemy.type == Arena::EnemyKind::VenoxaridChanneler &&
              (enemy.channeling || enemy.plantMs >= 0.0f))
            score += 1250.0f;
          if (raid) score += 2400.0f;
          // A Diver mauling a crewmate is caught by control: the Playmaker
          // goes for it from far, a Defender or Winger from near, a
          // Striker (no control) leaves it.
          if (enemy.type == Arena::EnemyKind::VenoxaridDiver) {
            if (striker || (!playmaker && distance > 450.0f)) continue;
            score += playmaker ? 1500.0f : 900.0f;
          }

          const auto victim = players.find(enemy.targetPlayerId);
          if ((playmaker || defender) && victim != players.end() &&
              victim->first != me.id && victim->second.isAlive()) {
            const auto& ally = victim->second;
            score += 120.0f + 420.0f * missingHealth(ally) / ally.maxHealth;
            if (enemy.state == EnemyState::Attack) score += 130.0f;
          }
          // Hit what he does not hold before what he does: what is on him
          // already stays on him (a human, 2026-12-14).
          if (notHeld) score += 900.0f;
          if (striker || (playmaker && strikerAlly)) {
            int neighbors = 0;
            for (const auto& [otherId, other] : enemies) {
              if (otherId != id && hostile(other) &&
                  dist(enemy.x, enemy.y, other.x, other.y) < 155.0f)
                ++neighbors;
            }
            if (striker) score += std::min(neighbors, 7) * 78.0f;
            if (strikerAlly && distance < 460.0f && neighbors > 0) {
              const float groupScore =
                  100.0f * neighbors -
                  dist(strikerAlly->x, strikerAlly->y, enemy.x, enemy.y);
              if (groupScore > bestGroup) {
                bestGroup = groupScore;
                groupId = id;
              }
            }
          }
          if (score > best) {
            best = score;
            focusId = id;
          }
        }
      }
    }

    const auto focus = enemies.find(focusId);
    const Enemy* target = focus != enemies.end() && hostile(focus->second)
                              ? &focus->second
                              : nearest;
    // Let the tank pull (MPLUS_SPIKE.md): with a Defender up and close, the
    // rest of the crew leaves a fresh pack alone until it is on someone.
    const Player* tank = nullptr;
    if (!defender) {
      for (const auto& [id, ally] : players) {
        if (id == me.id || ally.isDead() || ally.characterId == 0) continue;
        const auto* allyKit = Arena::kitInfo(ally.characterId);
        if (allyKit && Arena::combatArchetype(*allyKit, ally.resource) ==
                           Arena::Archetype::Defender &&
            dist(me.x, me.y, ally.x, ally.y) < 1000.0f) {
          tank = &ally;
        }
      }
    }
    bool waitForTank = false;
    if (tank && target && target->packRole != Arena::PackRole::None &&
        target->targetPlayerId == 0 && !target->channeling &&
        target->id != match.bossId && !target->targetShip) {
      bool engaged = false;
      for (const auto& [id, e] : enemies) {
        if (hostile(e) && e.targetPlayerId != 0 &&
            dist(e.x, e.y, target->x, target->y) < 500.0f) {
          engaged = true;
          break;
        }
      }
      waitForTank = !engaged;
    }
    const auto aid = players.find(aidId);
    const Player* patient = aid != players.end() && aid->second.isAlive() &&
                                    aid->second.characterId != 0
                                ? &aid->second
                                : nullptr;
    float targetDist =
        target ? dist(me.x, me.y, target->x, target->y) - target->radius : 1e9f;
    const bool shipEmergency = target && useTactics && defendingShip(*target);
    const bool urgentTarget =
        target && (target->id == match.bossId || shipEmergency ||
                   (useTactics && target->id == focusId &&
                    (target->targetShip || target->channeling ||
                     target->type == Arena::EnemyKind::VenoxaridDiver ||
                     (striker &&
                      target->type == Arena::EnemyKind::VenoxaridJuggernaut))));

    const bool autoAttack = Arena::hasAutoAttack(me.characterId);
    float range = autoAttack ? Arena::attackRange(me.characterId, me.resource)
                             : preferredRange(me.characterId);
    float goalX = me.x, goalY = me.y;
    bool hasGoal = false;
    bool engaging = false;

    // The Defender stands in a Behemoth's path to the ship (issue #109),
    // unless it is winded and there is nothing to hold.
    bool blocking = behemoth && !idle && defender && useTactics &&
                    me.health >= me.maxHealth * 0.3f &&
                    behemoth->bracedMs <= 0.0f &&
                    dist(me.x, me.y, behemoth->x, behemoth->y) < 1400.0f;
    float blockX = 0.0f, blockY = 0.0f;
    if (blocking) {
      float bx = shipX - behemoth->x, by = shipY - behemoth->y;
      float bd = std::max(1.0f, std::sqrt(bx * bx + by * by));
      float gap = behemoth->radius + Arena::Tuning::PLAYER_RADIUS + 2.0f;
      blockX = behemoth->x + bx / bd * gap;
      blockY = behemoth->y + by / bd * gap;
      target = behemoth;
      targetDist =
          dist(me.x, me.y, behemoth->x, behemoth->y) - behemoth->radius;
    }

    // The Winger frees a Warden's prisoners (issue #108): stand beside the
    // nearest and heal there (Isaac's light heals him too, which frees it),
    // aiming at the Warden.
    const Enemy* prisonerNear = nullptr;
    const Enemy* prisonerWarden = nullptr;
    if (winger && !idle && useTactics) {
      float best = 900.0f;
      for (const auto& [id, e] : enemies) {
        if (!e.isPrisoner() || e.freed ||
            e.state == EnemyState::Dead) {
          continue;
        }
        auto w = enemies.find(e.wardenId);
        if (w == enemies.end() || w->second.state == EnemyState::Dead) continue;
        const float d = dist(me.x, me.y, e.x, e.y);
        if (d < best) {
          best = d;
          prisonerNear = &e;
          prisonerWarden = &w->second;
        }
      }
    }

    // The Winger burns out a planted Hex totem (#126): walk into its field
    // and heal there (a heal on anyone in the field breaks it).
    const Enemy* hexTotem = nullptr;
    if (winger && !idle && useTactics && !prisonerNear) {
      float best = 900.0f;
      for (const auto& [id, e] : enemies) {
        if (e.type != Arena::EnemyKind::VenoxaridHexTotem || !e.hexPlanted ||
            e.state == EnemyState::Dead) {
          continue;
        }
        const float d = dist(me.x, me.y, e.x, e.y);
        if (d < best) {
          best = d;
          hexTotem = &e;
        }
      }
    }

    // The Defender breaks a Bruiser's grab (#126): shoulder in beside it
    // before the slam lands.
    const Enemy* grabbing = nullptr;
    if (defender && !idle && useTactics) {
      float best = 1000.0f;
      for (const auto& [id, e] : enemies) {
        if (e.type != Arena::EnemyKind::VenoxaridBruiser || e.grabbedId == 0 ||
            e.state == EnemyState::Dead) {
          continue;
        }
        const float d = dist(me.x, me.y, e.x, e.y);
        if (d < best) {
          best = d;
          grabbing = &e;
        }
      }
    }

    // The Playmaker answers a Magnarok Burner (#126): stand on its land side
    // so each gust shoves it toward the nearest shore, and pull it there with
    // the Vortex. Water at its feet puts its fire out for good.
    const Enemy* burner = nullptr;
    const TerrainGrid* ground = collision ? collision->getTerrain() : nullptr;
    lureRecheckMs -= dtMs;
    if (playmaker && !idle && useTactics && !prisonerNear && ground) {
      float best = 900.0f;
      for (const auto& [id, e] : enemies) {
        if (e.type != Arena::EnemyKind::MagnarokBurner || e.quenched ||
            e.state == EnemyState::Dead) {
          continue;
        }
        const float d = dist(me.x, me.y, e.x, e.y);
        if (d < best) {
          best = d;
          burner = &e;
        }
      }
      if (burner) {
        const bool stale = burner->id != lureBurnerId || lureRecheckMs <= 0.0f ||
                           dist(burner->x, burner->y, lureBurnerX,
                                lureBurnerY) > 120.0f;
        if (stale) {
          lureBurnerId = burner->id;
          lureBurnerX = burner->x;
          lureBurnerY = burner->y;
          lureRecheckMs = 1000.0f;
          lureHasShore = ground->nearestShore(
              burner->x, burner->y, Arena::Tuning::BURNER_LURE_SEARCH,
              lureShoreX, lureShoreY);
        }
        if (!lureHasShore) burner = nullptr;  // no water near: just fight it
      }
    }

    // A worker carrying scrap to a turret repair spends it there instead of
    // banking it (CrewBrain's objectives).
    const bool working =
        brain && brain->drives(me.id) && brain->orderFor(me.id).workId != 0;
    // An instance run has no ship to fall back to and no round clock:
    // these planet rules walked healthy heroes out of the fight, 6000 px
    // back to where the ship stands, while the tank died alone.
    const bool inInstance = match.instance != 0;
    bool mustReturn = !inInstance && phase == Arena::MatchPhase::Round &&
                      (match.timeRemaining < 12.0f + shipDist / 200.0f ||
                       shipDist > match.zoneRadius - 110.0f ||
                       (me.scrapCarried >= Arena::Tuning::SCRAP_HEAVY_LOAD &&
                        !working));
    if (!inInstance && phase == Arena::MatchPhase::BossFight &&
        shieldDist > match.zoneRadius - 110.0f) {
      mustReturn = true;
    }

    // Hurt: fall back to the ship to patch up.
    // Volgore plays his health low on purpose (MPLUS_SPIKE.md).
    bool retreating = !inInstance && phase == Arena::MatchPhase::Round &&
                      me.characterId != Arena::CharacterId::Volgore &&
                      me.health < me.maxHealth * 0.35f && shipDist > 200.0f;
    if (retreating) mustReturn = true;

    // Duties the crew brain leaves to these rules (it only steers them).
    bool special = true;
    bool aiding = false;  // a Winger going to a hurt ally
    bool rezWalk = false;  // Isaac walking to a body he can raise
    if (mustReturn && (!shipEmergency || retreating)) {
      goalX = shipX;
      goalY = shipY + 60.0f;
      hasGoal = shipDist > 120.0f;
    } else if (blocking) {
      goalX = blockX;
      goalY = blockY;
      hasGoal = dist(me.x, me.y, goalX, goalY) > 6.0f;
    } else if (grabbing) {
      goalX = grabbing->x;
      goalY = grabbing->y;
      hasGoal = true;
      target = grabbing;
      targetDist = dist(me.x, me.y, target->x, target->y) - target->radius;
    } else if (prisonerNear) {
      goalX = prisonerNear->x;
      goalY = prisonerNear->y;
      hasGoal = dist(me.x, me.y, goalX, goalY) > 50.0f;
      target = prisonerWarden;
      targetDist = dist(me.x, me.y, target->x, target->y) - target->radius;
      engaging = true;
    } else if (burner) {
      // Behind the Burner as seen from the shore, at shoving range.
      float ux = lureShoreX - burner->x, uy = lureShoreY - burner->y;
      const float ud = std::max(1.0f, std::sqrt(ux * ux + uy * uy));
      ux /= ud;
      uy /= ud;
      const float standoff =
          std::min(range * 0.8f, Arena::Tuning::BURNER_LURE_STANDOFF);
      goalX = burner->x - ux * standoff;
      goalY = burner->y - uy * standoff;
      target = burner;
      targetDist = dist(me.x, me.y, target->x, target->y) - target->radius;
      // In place and in reach: fight from here (the gusts shove it).
      if (dist(me.x, me.y, goalX, goalY) <= Arena::Tuning::BURNER_LURE_SLACK &&
          targetDist <= range) {
        engaging = true;
      } else {
        hasGoal = true;
      }
    } else if (hexTotem) {
      // Inside the field, a little short of the totem itself.
      float hx = me.x - hexTotem->x, hy = me.y - hexTotem->y;
      float hd = std::max(1.0f, std::sqrt(hx * hx + hy * hy));
      float stand = std::min(hd, Arena::Tuning::HEX_FIELD_RADIUS * 0.5f);
      goalX = hexTotem->x + hx / hd * stand;
      goalY = hexTotem->y + hy / hd * stand;
      hasGoal = dist(me.x, me.y, goalX, goalY) > 30.0f;
      target = hexTotem;
      targetDist = dist(me.x, me.y, target->x, target->y) - target->radius;
      engaging = true;
    } else if (winger && fallen &&
               (me.characterId == Arena::CharacterId::Isaac ||
                (me.characterId == Arena::CharacterId::Miles &&
                 me.kitY <= 0.0f)) &&
               fallenDist > Arena::Tuning::ISAAC_HEAL_RANGE * 0.8f) {
      // A crewmate dead that his battle rez can still raise (Isaac's, or
      // MILES' restore, both with the same reach): walk toward the body (where
      // they last stood, so on the walkable map) until it is in reach; the cast
      // waits for a safe moment (CrewBrain).
      goalX = fallen->x;
      goalY = fallen->y;
      hasGoal = true;
      rezWalk = true;
    } else if (winger && patient && patient->id != me.id &&
               dist(me.x, me.y, patient->x, patient->y) > 260.0f &&
               missingHealth(*patient) > 22.0f) {
      goalX = patient->x;
      goalY = patient->y;
      hasGoal = true;
      aiding = true;
    } else if ((special = false)) {
      // Not reached: every branch above is a duty; the rest are not.
    } else if (leader && !urgentTarget &&
               dist(me.x, me.y, leader->x, leader->y) > 520.0f) {
      goalX = leader->x;
      goalY = leader->y;
      hasGoal = true;
    } else if (waitForTank) {
      // Hang back behind the tank until the pack is on someone.
      goalX = tank->x + (tank->x - target->x) * 0.4f;
      goalY = tank->y + (tank->y - target->y) * 0.4f;
      hasGoal = dist(me.x, me.y, goalX, goalY) > 60.0f;
      target = nullptr;
    } else if (target && (targetDist < 700.0f || urgentTarget)) {
      engaging = true;
      if (targetDist > range) {
        goalX = target->x;
        goalY = target->y;
        hasGoal = true;
      } else if (targetDist < range * 0.5f && range > 120.0f) {
        // Ranged characters back off.
        goalX = me.x - (target->x - me.x);
        goalY = me.y - (target->y - me.y);
        hasGoal = true;
      }
    } else if (leader || (winger && strikerAlly)) {
      const Player& ally = leader ? *leader : *strikerAlly;
      goalX = ally.x;
      goalY = ally.y;
      hasGoal = dist(me.x, me.y, goalX, goalY) > (winger ? 170.0f : 230.0f);
    } else if (nearest && nearest->campGuard &&
               dist(shipX, shipY, nearest->x, nearest->y) <
                   (defender || playmaker ? std::min(1400.0f, match.zoneRadius)
                                          : match.zoneRadius)) {
      goalX = nearest->x;
      goalY = nearest->y;
      hasGoal = true;
    } else {
      // Unaccompanied simulation pilots look for a fight.
      wanderTimerMs -= dtMs;
      if (wanderTimerMs <= 0.0f) {
        wanderTimerMs = 4000.0f;
        wanderAngle = std::uniform_real_distribution<float>(0, 6.28f)(rng);
      }
      float roam = std::min(700.0f, match.zoneRadius * 0.55f);
      goalX = shipX + std::cos(wanderAngle) * roam;
      goalY = shipY + std::sin(wanderAngle) * roam;
      hasGoal = dist(me.x, me.y, goalX, goalY) > 40.0f;
    }

    CrewBrain* crew = brain && brain->drives(me.id) ? brain : nullptr;
    bool holding = false;
    bool dodgeNow = false;  // walking out of a telegraph or a ground zone
    if (crew && aiding) {
      // Into heal range of the hurt ally, not onto them (they may be the
      // tank, in the middle of the pack).
      const float d = dist(me.x, me.y, patient->x, patient->y);
      const float r = Arena::Tuning::ISAAC_HEAL_RANGE * 0.7f;
      goalX = patient->x + (me.x - patient->x) / std::max(1.0f, d) * r;
      goalY = patient->y + (me.y - patient->y) / std::max(1.0f, d) * r;
    }
    if (crew && !special) {
      const Crew::Order& o = crew->orderFor(me.id);
      if (o.valid && o.workId != 0) {
        // On an objective: stand on it, start nothing, interact in reach.
        target = nullptr;
        holding = true;
        targetDist = 1e9f;
        goalX = o.x;
        goalY = o.y;
        hasGoal = dist(me.x, me.y, o.x, o.y) > 10.0f;
        if (o.interact && interactCooldownMs <= 0.0f) {
          interactWanted = o.workId;
          interactCooldownMs = 500.0f;
        }
      } else if (o.valid) {
        if (o.pullId) {
          const auto pull = enemies.find(o.pullId);
          if (pull != enemies.end() && hostile(pull->second)) {
            target = &pull->second;
          }
        } else if (o.hold && !(target && (target->targetPlayerId != 0 ||
                                           target->targetShip ||
                                           target->id == match.bossId))) {
          // The tank has not pulled: leave the pack alone, even a caster
          // that is channelling at its camp (kicking it starts the pull).
          target = nullptr;
          holding = true;
        }
        targetDist = target ? dist(me.x, me.y, target->x, target->y) -
                                  target->radius
                            : 1e9f;
        float sx = o.x, sy = o.y;
        hasGoal = true;
        if (crew->mode() == Crew::Mode::Fight) {
          hasGoal = target && crew->fightSpot(me, *target, range, players,
                                              enemies, sx, sy);
          // A Playmaker stands in kick range of the caster it answers for,
          // walking back in only once it is past the leash (no constant
          // shuffling).
          if (const Enemy* duty = playmaker ? kickDuty(me, enemies) : nullptr) {
            const float d = dist(me.x, me.y, duty->x, duty->y);
            if (d > Arena::Tuning::PLAYMAKER_KICK_LEASH) {
              const float k = Arena::Tuning::PLAYMAKER_KICK_SPOT / std::max(1.0f, d);
              sx = duty->x + (me.x - duty->x) * k;
              sy = duty->y + (me.y - duty->y) * k;
              hasGoal = true;
            }
          }
        } else if (o.pullId && target && targetDist <= range * 0.9f) {
          hasGoal = false;  // in reach of the pull: open
        }
        goalX = sx;
        goalY = sy;
      }
    }

    if (!walkBlocker && collision) {
      walkBlocker = std::make_unique<WalkBlocker>(
          collision, Config::Player::RADIUS + 4.0f);
    }
    Path::BlockedFn blocked;
    if (walkBlocker) {
      blocked = [this](float x, float y) { return (*walkBlocker)(x, y); };
    }
    const auto* path = walkBlocker ? &blocked : nullptr;

    if (crew) {
      // Out of a telegraph or a ground zone first, then the fight spot.
      dodgeNow = crew->dodge(me, enemies, goalX, goalY);
      if (dodgeNow) hasGoal = true;
    }
    if (rezWalk && !dodgeNow) {
      // To a body: the crowd's navmesh is baked around the ship and
      // instance pulls run far past it, so walk the pilot's own grid path.
      if (order.kind != Orders::Kind::Move) {
        order = Orders::moveTo(goalX, goalY);
      } else {
        order.x = goalX;
        order.y = goalY;
      }
      const auto steer = Orders::step(order, me.x, me.y, range, {}, path);
      input.moveX = MovementInput::toPacketAxis(steer.dirX);
      input.moveY = MovementInput::toPacketAxis(steer.dirY);
    } else if (crew) {
      // The crowd walks the hero; the attack names the target once in reach.
      crew->steer(me, hasGoal, goalX, goalY, input, dodgeNow);
      // Getting out cancels a cast under way, but only with a new move
      // order: a move held since the cast began must be let go first.
      if (dodgeNow && me.castSlot >= 0 && me.castMoveLatch) {
        input.moveX = input.moveY = 0;
      }
      order = Orders::Order{};
      if (autoAttack && target && !holding &&
          targetDist <= range + Arena::Tuning::ATTACK_RANGE_SLACK) {
        input.attackTargetId = target->id;
        // A swing about to land holds still, unless it is time to get out.
        if (me.swingReleaseMs > 0.0f && !crew->dodging(me.id)) {
          input.moveX = input.moveY = 0;
        }
      }
    } else if (autoAttack && engaging) {
      // Attack order on the target: the steering replaces the walk.
      std::vector<Orders::Foe> foes;
      for (const auto& [id, enemy] : enemies) {
        if (enemy.state == EnemyState::Dead || enemy.isPrisoner())
          continue;
        foes.push_back({id, enemy.x, enemy.y, enemy.radius});
      }
      // Stay on the enemy being fought while it lives and is in reach, as
      // a player would: switching mid-swing cancels the swing.
      const Orders::Foe* current = order.kind == Orders::Kind::Attack
                                       ? Orders::findFoe(foes, order.targetId)
                                       : nullptr;
      bool keep = current && !urgentTarget && !striker &&
                  Arena::attackGap(me.characterId, me.resource, me.x, me.y,
                                   current->x, current->y, current->radius) <=
                      range + Arena::Tuning::ATTACK_RANGE_SLACK;
      if (!keep && (order.kind != Orders::Kind::Attack ||
                    order.targetId != target->id)) {
        order = Orders::attack(target->id);
      }
      Orders::Steer steer = Orders::step(
          order, me.x, me.y, range, foes, path, nullptr,
          Arena::swingsOnGround(me.characterId, me.resource));
      if (me.swingReleaseMs > 0.0f) Orders::holdForSwing(order, steer);
      input.moveLeft = input.moveRight = input.moveUp = input.moveDown = false;
      input.moveX = MovementInput::toPacketAxis(steer.dirX);
      input.moveY = MovementInput::toPacketAxis(steer.dirY);
      input.attackTargetId = steer.attackTargetId;
    } else if (hasGoal) {
      if (order.kind != Orders::Kind::Move) {
        order = Orders::moveTo(goalX, goalY);
      } else {
        order.x = goalX;
        order.y = goalY;
      }
      const auto steer = Orders::step(order, me.x, me.y, range, {}, path);
      input.moveX = MovementInput::toPacketAxis(steer.dirX);
      input.moveY = MovementInput::toPacketAxis(steer.dirY);
    } else {
      order = Orders::Order{};
    }
    // Casting: stand and let it land. A new move order would stop it,
    // which is what a dodge wants.
    if (me.castSlot >= 0 && !dodgeNow) {
      input.moveLeft = input.moveRight = input.moveUp = input.moveDown = false;
      input.moveX = input.moveY = 0;
    }

    // Isaac's tree also runs with no enemy while a body can be raised
    // (Rekindle after the fight).
    const bool rezDuty =
        me.characterId == Arena::CharacterId::Isaac && fallen != nullptr;
    if (crew && (target || rezDuty) &&
        crew->rotate(me, players, enemies, target, input)) {
      // The hero's behaviour tree (assets/ai/crew/<Name>.xml) pressed it.
    } else if (me.characterId == Arena::CharacterId::Isaac) {
      isaacInput(me, players, patient, target, fallen, input);
    } else if (me.characterId == Arena::CharacterId::Volgore && target) {
      volgoreInput(me, players, enemies, *target, input);
    } else if (me.characterId == Arena::CharacterId::Zephyr && target) {
      zephyrInput(me, players, enemies, *target, input);
    } else if (me.characterId == Arena::CharacterId::Valthor && target) {
      valthorInput(me, players, enemies, *target, input);
    } else if (me.characterId == Arena::CharacterId::Mina && target) {
      minaInput(me, players, enemies, *target, input);
    } else if (me.characterId == Arena::CharacterId::Judas) {
      JudasPilot::Sense sense;
      sense.leaving = dodgeNow;
      sense.leaveX = goalX;
      sense.leaveY = goalY;
      sense.bossId = match.bossId;
      sense.shot = crew && crew->shotComing(me, JudasPilot::SHOT_SIGHT,
                                            sense.shotX, sense.shotY);
      judas.decide(me, enemies, target, sense, input);
      if (crew && judas.pressedNow()) {
        crew->notePress(me.id, judas.lastRule(), judas.lastSlot());
      }
    } else if (me.characterId == Arena::CharacterId::Miles) {
      // MILES types (MilesPilot.h). With no enemy too: a body to raise, or
      // someone to heal between pulls.
      MilesPilot::Sense sense;
      sense.tactics = useTactics;
      sense.leaving = dodgeNow;
      sense.effects = crew ? crew->effectsSeen() : nullptr;
      if (target) {
        input.aimX = target->x;
        input.aimY = target->y;
      }
      typed = miles.decide(me, players, target, fallen, sense, rng, dtMs);
      if (!typed.empty()) input.hoverAllyId = typed.back().hoverAllyId;
      if (crew && miles.startedNow()) {
        crew->notePress(me.id, miles.line(), miles.slot());
      }
    } else if (me.characterId == Arena::CharacterId::Wade) {
      // Wade's own pilot (WadePilot): runs with no target too, for the
      // corner between pulls and the count when he is down.
      WadePilot::Sense sense;
      sense.tactics = useTactics;
      // The party waits on the tank (Pull) or has nothing to do (Idle): a
      // good time to sit. Without a brain, only the no-fight check applies.
      sense.lull = !crew || crew->mode() == Crew::Mode::Pull ||
                   crew->mode() == Crew::Mode::Idle;
      sense.leaving = dodgeNow;
      sense.leaveX = goalX;
      sense.leaveY = goalY;
      sense.bossId = match.bossId;
      wade.decide(me, enemies, target, sense, dtMs, input);
      // The rule behind the press, for the sim's timeline.
      if (crew && wade.pressedNow()) {
        crew->notePress(me.id, wade.lastRule(), wade.lastSlot());
      }
    } else if (target) {
      input.aimX = target->x;
      input.aimY = target->y;
      bool inRange = targetDist <= range + 60.0f;
      bool close = targetDist <= range + 160.0f;

      if (inRange && !autoAttack) input.buttons |= InputButtons::Primary;

      // Hold the charged ability for a beat, then release.
      bool secondaryReady = me.cooldownMs[1] <= 0.0f;
      bool holding = me.chargeSlot == 1;
      if (holding || (secondaryReady && close)) {
        float holdFor = kit.abilities[1].mode == Arena::AbilityMode::Channel
                            ? 1500.0f
                            : kit.abilities[1].maxChargeMs * 0.7f;
        if (me.characterId == Arena::CharacterId::Zephyr &&
            target->channeling) {
          holdFor = 130.0f;
        }
        const auto group = enemies.find(groupId);
        if (burner && target == burner) {
          // The Vortex pulls toward where it is aimed: the water's edge.
          input.aimX = lureShoreX;
          input.aimY = lureShoreY;
        } else if (me.characterId == Arena::CharacterId::Zephyr &&
                   !urgentTarget && group != enemies.end() &&
                   hostile(group->second)) {
          input.aimX = group->second.x;
          input.aimY = group->second.y;
        }
        if (chargeHeldMs < holdFor) {
          input.buttons |= InputButtons::Secondary;
          input.buttons &= ~InputButtons::Primary;
          chargeHeldMs += dtMs;
        } else if (kit.abilities[1].mode == Arena::AbilityMode::Tap) {
          if (!(me.buttons & InputButtons::Secondary)) {
            input.buttons |= InputButtons::Secondary;
          }
        } else {
          chargeHeldMs = 0.0f;  // release this tick
        }
      } else {
        chargeHeldMs = 0.0f;
      }

      if (close && ready(me, 2) && tick % 7 == 0 &&
          me.characterId != Arena::CharacterId::Zephyr) {
        input.buttons |= InputButtons::Special;
      }
      if (ready(me, 3) && tick % 11 == 0 &&
          (close || me.health < me.maxHealth * 0.4f)) {
        input.buttons |= InputButtons::Mobility;
      }
      if (me.coreGenus != Arena::Genus::None && me.cooldownMs[4] <= 0.0f &&
          targetDist < 180.0f && tick % 13 == 0) {
        input.buttons |= InputButtons::Core;
      }
    }

    if (me.characterId == Arena::CharacterId::Fagan &&
        me.resource == static_cast<uint8_t>(Arena::FaganRelic::None)) {
      // Stay a Playmaker until a fight calls for a different role.
      input.buttons &= ~(InputButtons::Secondary | InputButtons::Special);
      const bool interrupt =
          target && (target->channeling ||
                     target->type == Arena::EnemyKind::VenoxaridDiver);
      uint8_t selection = 0;
      if (!interrupt) {
        if (target && me.kitTimer[1] <= 0.0f &&
            (shipEmergency || danger(me, enemies) >= 30.0f)) {
          selection = InputButtons::Special;
        } else if (patient && me.kitTimer[0] <= 0.0f &&
                   missingHealth(*patient) >= 35.0f &&
                   dist(me.x, me.y, patient->x, patient->y) <= 235.0f) {
          selection = InputButtons::Secondary;
        } else if (target && me.kitTimer[2] <= 0.0f && targetDist < 230.0f &&
                   (!strikerAlly ||
                    target->type == Arena::EnemyKind::VenoxaridJuggernaut)) {
          selection = InputButtons::Mobility;
        }
      }
      if (me.chargeSlot == 1) {
        input.buttons &= ~InputButtons::Mobility;
        if (selection != InputButtons::Secondary && selection != 0) {
          input.buttons |= InputButtons::Secondary | selection;
        }
      } else if (selection && ready(me, 1)) {
        input.buttons &= ~InputButtons::Mobility;
        input.buttons |= InputButtons::Secondary;
        chargeHeldMs = 0.0f;
      }
      if (interrupt && targetDist <= 245.0f && ready(me, 3)) {
        input.buttons |= InputButtons::Mobility;
      }
    }

    const bool patcher = me.characterId == Arena::CharacterId::Stitches;
    if (patcher && (me.chargeSlot == 1 || ready(me, 1))) {
      const Player* recipient = patient ? patient : &me;
      const float reach = 430.0f;
      if (dist(me.x, me.y, recipient->x, recipient->y) <= reach &&
          (me.chargeSlot == 1 || missingHealth(*recipient) >= 18.0f)) {
        input.aimX = recipient->x;
        input.aimY = recipient->y;
        input.buttons &= InputButtons::Secondary;
        if (me.chargeSlot < 0) {
          chargeHeldMs = dtMs;
          input.buttons |= InputButtons::Secondary;
        }
      }
    }

    const auto group = enemies.find(groupId);
    if (me.characterId == Arena::CharacterId::Presidente &&
        me.resource >= 200 && group != enemies.end() &&
        hostile(group->second) && group->first != me.kitTarget &&
        dist(me.x, me.y, group->second.x, group->second.y) <= range &&
        !(me.buttons & InputButtons::Primary)) {
      input.aimX = group->second.x;
      input.aimY = group->second.y;
      input.buttons = InputButtons::Primary;
      input.attackTargetId = 0;
    }
    // Stepping out of a telegraph: start no cast (it would root the hero).
    if (crew) crew->holdCasts(me, input);

  } else {
    focusId = aidId = groupId = 0;
    decisionMs = 0.0f;
    order = Orders::Order{};
    chargeHeldMs = 0.0f;
  }

  if (idle) {
    input.buttons = 0;
    input.attackTargetId = 0;  // auto-attackers too
  }
  return input;
}
