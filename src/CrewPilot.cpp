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

// Isaac's Lifeline needs an anchor: a rock in reach on the way to the
// fight, else a hurt ally in reach.
void lifelineAim(const Player &me, const Enemy &target,
                 ClientInputPacket &input, const CollisionSystem *collision,
                 const std::unordered_map<uint32_t, Player> &players) {
  const float reach = Arena::Tuning::LIFELINE_RANGE - 10.0f;
  float best = 1e9f;
  if (collision)
    for (const CollisionShape &shape : collision->getShapes()) {
      if (!CollisionSystem::isTerrain(shape))
        continue;
      float fx, fy;
      CollisionSystem::closestPoint(shape.aabb, me.x, me.y, fx, fy);
      if (dist(me.x, me.y, fx, fy) > reach)
        continue;
      float score = dist(fx, fy, target.x, target.y);
      if (score < best) {
        best = score;
        input.aimX = fx;
        input.aimY = fy;
      }
    }
  if (best < 1e9f)
    return;
  for (const auto &[id, ally] : players) {
    if (id == me.id || ally.characterId == 0 || !ally.isAlive())
      continue;
    if (dist(me.x, me.y, ally.x, ally.y) > reach)
      continue;
    input.aimX = ally.x;
    input.aimY = ally.y;
    return;
  }
}

} // namespace

ClientInputPacket CrewPilot::drive(
    const Player &me, const std::unordered_map<uint32_t, Player> &players,
    const std::unordered_map<uint32_t, Enemy> &enemies,
    const MatchStatePacket &match, const CollisionSystem *collision,
    std::mt19937 &rng, float dtMs, uint64_t tick, bool idle) {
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

    // Nearest living enemy, but a Juggernaut or Behemoth in reach is
    // the crew's focus: it is the question on the field.
    const Enemy *target = nullptr;
    float targetDist = 1e9f;
    const Enemy *juggernaut = nullptr;
    float juggernautDist = 900.0f;
    const Enemy *behemoth = nullptr;
    for (const auto &[id, enemy] : enemies) {
      if (enemy.state == EnemyState::Dead || Arena::isCivilian(enemy.type))
        continue;
      // A Diver can't be hurt; it is only worth going for once it lands.
      if (enemy.type == Arena::EnemyKind::VenoxaridDiver)
        continue;
      float d = dist(me.x, me.y, enemy.x, enemy.y) - enemy.radius;
      if (d < targetDist) {
        targetDist = d;
        target = &enemy;
      }
      if ((enemy.type == Arena::EnemyKind::VenoxaridJuggernaut ||
           enemy.type == Arena::EnemyKind::VenoxaridBehemoth) &&
          d < juggernautDist) {
        juggernautDist = d;
        juggernaut = &enemy;
      }
      if (enemy.type == Arena::EnemyKind::VenoxaridBehemoth) {
        behemoth = &enemy;
      }
    }
    if (juggernaut) {
      target = juggernaut;
      targetDist = juggernautDist;
    }
    // The Playmaker goes for a Channeler getting ready to rally or
    // casting it (issue #110); the rest fight the pack in front of it.
    const Arena::KitInfo *playKit = Arena::kitInfo(me.characterId);
    if (playKit && playKit->archetype == Arena::Archetype::Playmaker) {
      for (const auto &[id, enemy] : enemies) {
        if (enemy.state == EnemyState::Dead ||
            enemy.type != Arena::EnemyKind::VenoxaridChanneler ||
            !(enemy.channeling || enemy.plantMs >= 0.0f)) {
          continue;
        }
        float d = dist(me.x, me.y, enemy.x, enemy.y) - enemy.radius;
        if (d < 900.0f) {
          target = &enemy;
          targetDist = d;
        }
      }
    }

    // A Diver mauling a crewmate (issue #107) is caught by control: the
    // Playmaker goes for it from far, anyone else with control from near.
    // Strikers have none, so they leave it.
    if (playKit && playKit->archetype != Arena::Archetype::Striker) {
      float reach =
          playKit->archetype == Arena::Archetype::Playmaker ? 900.0f : 450.0f;
      for (const auto &[id, enemy] : enemies) {
        if (enemy.state == EnemyState::Dead ||
            enemy.type != Arena::EnemyKind::VenoxaridDiver ||
            enemy.dive != Enemy::Dive::Latched) {
          continue;
        }
        float d = dist(me.x, me.y, enemy.x, enemy.y) - enemy.radius;
        if (d < reach) {
          target = &enemy;
          targetDist = d;
          reach = d;
        }
      }
    }

    if (match.bossId != 0) {
      auto boss = enemies.find(match.bossId);
      if (boss != enemies.end() && boss->second.state != EnemyState::Dead) {
        target = &boss->second;
        targetDist = dist(me.x, me.y, target->x, target->y) - target->radius;
      }
    }

    // Somebody has to answer when raiders reach the ship: the bot with
    // the lowest id that is still standing peels off to defend it.
    const Enemy *raider = nullptr;
    for (const auto &[id, enemy] : enemies) {
      if (enemy.state == EnemyState::Dead || !enemy.targetShip)
        continue;
      if (dist(enemy.x, enemy.y, shipX, shipY) < 260.0f)
        raider = &enemy;
    }
    if (raider) {
      uint32_t defender = 0;
      for (const auto &[id, other] : players) {
        if (other.characterId != 0 && other.isAlive() &&
            (!isCpuPlayer(me.id) || isCpuPlayer(id)) &&
            (defender == 0 || id < defender)) {
          defender = id;
        }
      }
      if (defender == me.id) {
        target = raider;
        targetDist = dist(me.x, me.y, raider->x, raider->y) - raider->radius;
      }
    }

    const bool autoAttack = Arena::hasAutoAttack(me.characterId);
    float range = autoAttack ? Arena::attackRange(me.characterId, me.resource)
                             : preferredRange(me.characterId);
    float goalX = me.x, goalY = me.y;
    bool hasGoal = false;
    bool engaging = false;

    // The Defender stands in a Behemoth's path to the ship (issue #109),
    // unless it is winded and there is nothing to hold.
    const Arena::KitInfo *myKit = Arena::kitInfo(me.characterId);
    bool blocking = behemoth && !idle && myKit &&
                    myKit->archetype == Arena::Archetype::Defender &&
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

    // A downed ally nearby is worth a detour.
    const Player *downed = nullptr;
    for (const auto &[id, other] : players) {
      if (id != me.id && other.characterId != 0 && other.isDead() &&
          dist(me.x, me.y, other.x, other.y) < 500.0f) {
        downed = &other;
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
    bool retreating = phase == Arena::MatchPhase::Round &&
                      me.health < me.maxHealth * 0.35f && shipDist > 200.0f;
    if (retreating)
      mustReturn = true;

    if (mustReturn) {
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
      hasGoal = dist(me.x, me.y, goalX, goalY) > 30.0f;
    } else if (target && (targetDist < 700.0f || target == raider ||
                          target->id == match.bossId)) {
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
    } else {
      // Wander the zone looking for a fight.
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
    const auto *path = walkBlocker ? &blocked : nullptr;

    if (autoAttack && engaging) {
      // Attack order on the target: the steering replaces the walk.
      std::vector<Orders::Foe> foes;
      for (const auto &[id, enemy] : enemies) {
        if (enemy.state == EnemyState::Dead)
          continue;
        foes.push_back({id, enemy.x, enemy.y, enemy.radius});
      }
      // Stay on the enemy being fought while it lives and is in reach, as
      // a player would: switching mid-swing cancels the swing.
      const Orders::Foe *current = order.kind == Orders::Kind::Attack
                                       ? Orders::findFoe(foes, order.targetId)
                                       : nullptr;
      bool keep = current && target != raider &&
                  Orders::distance(me.x, me.y, current->x, current->y) -
                          current->radius <=
                      range + Arena::Tuning::ATTACK_RANGE_SLACK;
      if (!keep && (order.kind != Orders::Kind::Attack ||
                    order.targetId != target->id)) {
        order = Orders::attack(target->id);
      }
      Orders::Steer steer = Orders::step(order, me.x, me.y, range, foes, path);
      if (me.swingReleaseMs > 0.0f)
        Orders::holdForSwing(order, steer);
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

    if (target) {
      input.aimX = target->x;
      input.aimY = target->y;
      bool inRange = targetDist <= range + 60.0f;
      bool close = targetDist <= range + 160.0f;

      if (inRange && !autoAttack)
        input.buttons |= InputButtons::Primary;

      // Hold the charged ability for a beat, then release.
      const Arena::KitInfo *kit = Arena::kitInfo(me.characterId);
      bool secondaryReady = me.cooldownMs[1] <= 0.0f;
      bool holding = me.chargeSlot == 1;
      if (kit && (holding || (secondaryReady && close))) {
        float holdFor = kit->abilities[1].mode == Arena::AbilityMode::Channel
                            ? 1500.0f
                            : kit->abilities[1].maxChargeMs * 0.7f;
        if (me.characterId == Arena::CharacterId::Isaac) {
          lifelineAim(me, *target, input, collision, players);
        }
        if (chargeHeldMs < holdFor) {
          input.buttons |= InputButtons::Secondary;
          input.buttons &= ~InputButtons::Primary;
          chargeHeldMs += dtMs;
        } else if (kit->abilities[1].mode == Arena::AbilityMode::Tap) {
          if (!(me.buttons & InputButtons::Secondary)) {
            input.buttons |= InputButtons::Secondary;
          }
        } else {
          chargeHeldMs = 0.0f; // release this tick
        }
      } else {
        chargeHeldMs = 0.0f;
      }

      if (close && me.cooldownMs[2] <= 0.0f && tick % 7 == 0) {
        input.buttons |= InputButtons::Special;
      }
      if (me.cooldownMs[3] <= 0.0f && tick % 11 == 0 &&
          (close || me.health < me.maxHealth * 0.4f)) {
        input.buttons |= InputButtons::Mobility;
      }
      if (me.coreGenus != Arena::Genus::None && me.cooldownMs[4] <= 0.0f &&
          targetDist < 180.0f && tick % 13 == 0) {
        input.buttons |= InputButtons::Core;
      }
    }
  }

  if (idle) {
    input.buttons = 0;
    input.attackTargetId = 0; // auto-attackers too
  }
  return input;
}
