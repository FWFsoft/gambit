#include "CrewPilot.h"

#include <algorithm>
#include <cmath>

#include "CollisionSystem.h"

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
  if (Arena::isPrisoner(enemy.type)) return false;  // not an enemy (#108)
  return enemy.state != EnemyState::Dead && !Arena::isCivilian(enemy.type);
}

// A nine-slot kit's slot, ready to go (MPLUS_SPIKE.md).
bool slotReady(const Player& player, int slot) {
  const Arena::KitInfo* kit = Arena::kitInfo(player.characterId);
  const Arena::AbilityInfo* info = kit ? Arena::slotAbility(*kit, slot) : nullptr;
  return info && player.cooldownMs[slot] <= 0.0f &&
         (!info->onGcd || (player.gcdMs <= 0.0f && player.actionLockMs <= 0.0f));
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
        Arena::isPrisoner(e.type)) {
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

// Zephyr (twelve-slot, ZEPHYR_KIT.md): kick the hard casts, break the Brute
// that winds up, keep the crew's Tailwind up, stun-lock his target with
// Thunderbolts, and burn: Calm, then the Hurricane entry (Squall,
// Hurricane, Squall, Storm Cell), Thunderclap when the pack has drifted in.
void zephyrInput(const Player& me, const std::unordered_map<uint32_t, Enemy>& enemies,
                 const Enemy& target, ClientInputPacket& input) {
  constexpr uint8_t SHIFT = InputButtons::Mobility;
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
        Arena::isPrisoner(e.type)) {
      continue;
    }
    const float d = dist(me.x, me.y, e.x, e.y);
    if (d <= 420.0f) near++;
    if (d <= 140.0f + e.radius) close++;
    if (e.channeling && d <= 520.0f && (!kick || (e.hardCast && !kick->hardCast))) {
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
    input.buttons = (me.buttons & buttons) == buttons ? 0 : buttons;
  };
  auto at = [&](const Enemy& e) {
    input.aimX = e.x;
    input.aimY = e.y;
  };
  // Reactions, off the global cooldown.
  if (kick && (kick->hardCast || kick->windupMs < 900.0f) && slotReady(me, 5)) {
    at(*kick);
    press(SHIFT | InputButtons::Special);  // Stolen Breath
    return;
  }
  if (crush && slotReady(me, 6) && mana >= 10.0f) {
    at(*crush);
    press(SHIFT | InputButtons::Secondary);  // Pressure Drop
    return;
  }
  if (close >= 2 && slotReady(me, 7) && mana >= 10.0f) {
    press(SHIFT | InputButtons::Core);  // Thunderclap
    return;
  }
  if (slotReady(me, 12) && (mana < 45.0f || slotReady(me, 8))) {
    press(SHIFT | InputButtons::Ultimate);  // Calm Before the Storm
    return;
  }
  if (me.castSlot >= 0) return;  // let the cast land
  // The Hurricane entry: dump, Hurricane, dump, Storm Cell.
  if (near >= 3 && slotReady(me, 8) && mana >= 20.0f) {
    if (st >= 2 && slotReady(me, 3)) {
      press(InputButtons::Core);  // Squall first
    } else {
      press(InputButtons::Ultimate);  // Hurricane
    }
    return;
  }
  if (raging && st == 0 && slotReady(me, 11)) {
    press(InputButtons::CoreF);  // Storm Cell while the squall flies
    return;
  }
  // A mini burn: dump, then Storm Cell.
  if (!raging && slotReady(me, 11) && !slotReady(me, 8) && near >= 2) {
    if (st >= 2 && slotReady(me, 3)) {
      press(InputButtons::Core);
    } else if (st == 0) {
      press(InputButtons::CoreF);
    }
    if (input.buttons) return;
  }
  if (near >= 3 && slotReady(me, 14) && mana >= 30.0f) {
    press(SHIFT | InputButtons::CoreF);  // Updraft for the Striker
    return;
  }
  // The rotation: keep the crew's Tailwind up, else hold the target down.
  if (st >= ZEPHYR_STATIC_MAX && tailwind < 3 && slotReady(me, 3)) {
    press(InputButtons::Core);  // Squall
    return;
  }
  if (slotReady(me, 1)) press(InputButtons::Special);  // Gale / Thunderbolt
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

// Isaac shares one cursor among all four moves. Send one aimed action per
// packet so a blessing or rescue does not redirect a ray into an ally.
void isaacInput(const Player& me, const Player* patient, const Enemy* target,
                const std::unordered_map<uint32_t, Enemy>& enemies,
                const CollisionSystem* collision, bool useTactics,
                ClientInputPacket& input) {
  input.buttons = 0;
  input.attackTargetId = me.swingReleaseMs > 0.0f ? me.swingTarget : 0;
  const float distance =
      patient ? dist(me.x, me.y, patient->x, patient->y) : 0.0f;
  if (me.chargeSlot == 1) {
    const float hold = me.kitCounter[1] == 2 && me.health < me.maxHealth * 0.4f
                           ? 400.0f
                           : 2200.0f;
    if (me.kitCounter[1] != 0 && me.chargeMs < hold) {
      input.buttons = InputButtons::Secondary;
    }
    return;
  }

  const bool emergency =
      patient && patient->health < patient->maxHealth * 0.55f;
  if (emergency && ready(me, 3) && distance <= 430.0f) {
    input.aimX = patient->x;
    input.aimY = patient->y;
    input.buttons = InputButtons::Mobility;
    return;
  }
  if (patient && ready(me, 2) &&
      (me.kitCounter[0] != static_cast<int>(patient->id) ||
       missingHealth(*patient) >= 12.0f)) {
    input.aimX = patient->x;
    input.aimY = patient->y;
    input.buttons = InputButtons::Special;
    return;
  }
  if (ready(me, 1)) {
    if (target && me.health < me.maxHealth * 0.4f &&
        aimEscape(me, *target, collision, input)) {
      input.buttons = InputButtons::Secondary;
      return;
    }
    const bool noRay =
        !target ||
        dist(me.x, me.y, target->x, target->y) - target->radius > 235.0f;
    if (patient && patient->id != me.id && distance >= 60.0f &&
        (distance > 235.0f || noRay) &&
        distance <= Arena::Tuning::LIFELINE_RANGE &&
        missingHealth(*patient) >= 20.0f) {
      input.aimX = patient->x;
      input.aimY = patient->y;
      input.buttons = InputButtons::Secondary;
      return;
    }
  }

  // Pick the ray that lights the most enemies. Its healing radiates from
  // Isaac, so positioning and aiming are independent.
  constexpr float rayRange = 235.0f;
  if (me.swingReleaseMs > 0.0f || me.cooldownMs[0] > 0.0f) return;
  if (!useTactics) {
    input.attackTargetId = target ? target->id : 0;
    return;
  }
  int bestHits = 0;
  for (const auto& [id, enemy] : enemies) {
    if (!hostile(enemy)) continue;
    const float dx = enemy.x - me.x, dy = enemy.y - me.y;
    const float length = std::hypot(dx, dy);
    if (length < 1.0f ||
        length > Arena::attackRange(me.characterId) + enemy.radius)
      continue;
    int hits = 0;
    for (const auto& [otherId, other] : enemies) {
      if (!hostile(other)) continue;
      const float ox = other.x - me.x, oy = other.y - me.y;
      const float gap = std::hypot(ox, oy);
      if (gap <= rayRange && (dx * ox + dy * oy) >= 0.82f * length * gap) {
        ++hits;
      }
    }
    if (hits > bestHits) {
      bestHits = hits;
      input.aimX = enemy.x;
      input.aimY = enemy.y;
      input.attackTargetId = id;
    }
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
      if (enemy.type == Arena::EnemyKind::VenoxaridBehemoth &&
          (!behemoth ||
           gap < dist(me.x, me.y, behemoth->x, behemoth->y) - behemoth->radius))
        behemoth = &enemy;
    }

    const Player* leader = nullptr;
    const Player* strikerAlly = nullptr;
    const Player* downed = nullptr;
    float downedDist = 500.0f;
    for (const auto& [id, ally] : players) {
      if (id == me.id || ally.characterId == 0) continue;
      const float distance = dist(me.x, me.y, ally.x, ally.y);
      if (ally.isDead()) {
        if (distance < downedDist) {
          downed = &ally;
          downedDist = distance;
        }
        continue;
      }
      const auto* allyKit = Arena::kitInfo(ally.characterId);
      if (allyKit &&
          Arena::combatArchetype(*allyKit, ally.resource) ==
              Arena::Archetype::Striker &&
          (!strikerAlly ||
           distance < dist(me.x, me.y, strikerAlly->x, strikerAlly->y))) {
        strikerAlly = &ally;
      }
      if (isCpuPlayer(me.id) && !isCpuPlayer(id) &&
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
          if (distance > (raid ? 3000.0f : 800.0f) && !boss) continue;
          float score = -distance;
          if (boss) score += 1600.0f;
          if (striker && enemy.type == Arena::EnemyKind::VenoxaridJuggernaut) {
            score += 1200.0f;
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
        if (!Arena::isPrisoner(e.type) || e.freed ||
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

    bool mustReturn = phase == Arena::MatchPhase::Round &&
                      (match.timeRemaining < 12.0f + shipDist / 200.0f ||
                       shipDist > match.zoneRadius - 110.0f ||
                       me.scrapCarried >= Arena::Tuning::SCRAP_HEAVY_LOAD);
    if (phase == Arena::MatchPhase::BossFight &&
        shipDist > match.zoneRadius - 110.0f) {
      mustReturn = true;
    }

    // Hurt: fall back to the ship to patch up.
    // Volgore plays his health low on purpose (MPLUS_SPIKE.md).
    bool retreating = phase == Arena::MatchPhase::Round &&
                      me.characterId != Arena::CharacterId::Volgore &&
                      me.health < me.maxHealth * 0.35f && shipDist > 200.0f;
    if (retreating) mustReturn = true;

    const bool reviving = downed &&
                          downedDist <= Arena::Tuning::REVIVE_RADIUS &&
                          !blocking && me.health > me.maxHealth * 0.25f;
    if (mustReturn && !reviving && (!shipEmergency || retreating)) {
      goalX = shipX;
      goalY = shipY + 60.0f;
      hasGoal = shipDist > 120.0f;
    } else if (blocking) {
      goalX = blockX;
      goalY = blockY;
      hasGoal = dist(me.x, me.y, goalX, goalY) > 6.0f;
    } else if (downed) {
      goalX = downed->x;
      goalY = downed->y;
      hasGoal = !reviving && downedDist > 30.0f;
    } else if (prisonerNear) {
      goalX = prisonerNear->x;
      goalY = prisonerNear->y;
      hasGoal = dist(me.x, me.y, goalX, goalY) > 50.0f;
      target = prisonerWarden;
      targetDist = dist(me.x, me.y, target->x, target->y) - target->radius;
      engaging = true;
    } else if (winger && patient && patient->id != me.id &&
               dist(me.x, me.y, patient->x, patient->y) > 260.0f &&
               missingHealth(*patient) > 22.0f) {
      goalX = patient->x;
      goalY = patient->y;
      hasGoal = true;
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

    if (!walkBlocker && collision) {
      walkBlocker = std::make_unique<WalkBlocker>(
          collision, Config::Player::RADIUS + 4.0f);
    }
    Path::BlockedFn blocked;
    if (walkBlocker) {
      blocked = [this](float x, float y) { return (*walkBlocker)(x, y); };
    }
    const auto* path = walkBlocker ? &blocked : nullptr;

    if (autoAttack && engaging) {
      // Attack order on the target: the steering replaces the walk.
      std::vector<Orders::Foe> foes;
      for (const auto& [id, enemy] : enemies) {
        if (enemy.state == EnemyState::Dead || Arena::isPrisoner(enemy.type))
          continue;
        foes.push_back({id, enemy.x, enemy.y, enemy.radius});
      }
      // Stay on the enemy being fought while it lives and is in reach, as
      // a player would: switching mid-swing cancels the swing.
      const Orders::Foe* current = order.kind == Orders::Kind::Attack
                                       ? Orders::findFoe(foes, order.targetId)
                                       : nullptr;
      bool keep = current && !urgentTarget && !striker &&
                  Orders::distance(me.x, me.y, current->x, current->y) -
                          current->radius <=
                      range + Arena::Tuning::ATTACK_RANGE_SLACK;
      if (!keep && (order.kind != Orders::Kind::Attack ||
                    order.targetId != target->id)) {
        order = Orders::attack(target->id);
      }
      Orders::Steer steer = Orders::step(order, me.x, me.y, range, foes, path);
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

    if (me.characterId == Arena::CharacterId::Isaac) {
      isaacInput(me, patient, target, enemies, collision, useTactics, input);
      if (reviving && me.chargeSlot < 0 &&
          (input.buttons &
           (InputButtons::Secondary | InputButtons::Mobility))) {
        input.buttons = 0;
      }
    } else if (me.characterId == Arena::CharacterId::Volgore && target) {
      volgoreInput(me, players, enemies, *target, input);
    } else if (me.characterId == Arena::CharacterId::Zephyr && target) {
      zephyrInput(me, enemies, *target, input);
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
        if (me.characterId == Arena::CharacterId::Zephyr && !urgentTarget &&
            group != enemies.end() && hostile(group->second)) {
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
      if (!reviving && ready(me, 3) && tick % 11 == 0 &&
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
      if (!reviving && !interrupt) {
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
    const bool overmind = me.characterId == Arena::CharacterId::Miles;
    if ((patcher || overmind) && !reviving &&
        (me.chargeSlot == 1 || ready(me, 1))) {
      const Player* recipient = patient ? patient : &me;
      const float reach = patcher ? 430.0f : 480.0f;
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
