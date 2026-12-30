#include "AbilitySystem.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <unordered_set>

#include "CollisionSystem.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Ground.h"
#include "HealthLedger.h"
#include "Infusions.h"
#include "Logger.h"

namespace {

constexpr float DEG_TO_RAD = 3.14159265f / 180.0f;
constexpr float CHARGE_MOVE_MULT = 0.55f;
// A queued press (Kit::pressBufferMs) outlives the wait it was made for by
// this much, so a hitstop does not eat it.
constexpr float QUEUE_SLACK_MS = 200.0f;
constexpr float SCORE_PER_DAMAGE = 0.12f;
constexpr float SCORE_PER_HEAL = 0.25f;
constexpr float KIT_HOOK_RANGE = 450.0f;  // "nearby" for passive hooks

bool isHardCrowdControl(EffectType type) {
  return type == EffectType::Stunned || type == EffectType::Snared ||
         type == EffectType::Confused;
}

bool isControlEffect(EffectType type) {
  return type == EffectType::Stunned || type == EffectType::Snared ||
         type == EffectType::Slow || type == EffectType::Silenced ||
         type == EffectType::Confused || type == EffectType::Grappled;
}

float length(float x, float y) { return std::sqrt(x * x + y * y); }

// Sets who is acting for one scope, then puts back whoever was (#120).
class ActingAs {
 public:
  ActingAs(AbilitySystem::Actor& slot, AbilitySystem::Actor actor)
      : slot(slot), saved(slot) {
    slot = actor;
  }
  ~ActingAs() { slot = saved; }
  ActingAs(const ActingAs&) = delete;
  ActingAs& operator=(const ActingAs&) = delete;

 private:
  AbilitySystem::Actor& slot;
  AbilitySystem::Actor saved;
};

// A projectile's or zone's owner, as the actor its hits belong to.
AbilitySystem::Actor ownerActor(bool fromEnemy, uint32_t ownerId,
                                uint32_t playCast, int playSlot) {
  if (fromEnemy) return AbilitySystem::Actor{};
  return AbilitySystem::Actor{ownerId, playCast, playSlot};
}

}  // namespace

AbilitySystem::AbilitySystem(std::unordered_map<uint32_t, Player>& players,
                             EnemySystem* enemySystem,
                             EffectManager* effectManager,
                             const CollisionSystem* collisionSystem,
                             float worldWidth, float worldHeight, EmitFn emitFn)
    : players(players),
      enemies(enemySystem),
      effectManager(effectManager),
      collision(collisionSystem),
      worldWidth(worldWidth),
      worldHeight(worldHeight),
      emitFn(std::move(emitFn)) {
  assert(enemies != nullptr && effectManager != nullptr);
  // Wound and Poison on a hero are damage like any other: shields, guards,
  // shared damage and saves see them (they used to take health directly,
  // so Sanctuary and Answered Prayer could not stop a bleed).
  effectManager->setPlayerDotHandler(
      [this](uint32_t playerId, float amount, uint32_t sourceId,
             EffectType type) {
        Player* player = findPlayer(playerId);
        if (!player) return 0.0f;
        const float before = player->health;
        HealthLedger::Scope cause(HealthLedger::Cause::EffectDot,
                                  static_cast<int>(type));
        damagePlayer(*player, amount, sourceId, DamageFlag::Dot);
        return std::max(0.0f, before - player->health);
      });
  // A hero's effects carry the button that put them on, for the metrics.
  effectManager->setCreditSlotFn([this](uint32_t sourceId) {
    return findPlayer(sourceId) ? ledgerSlot(sourceId) : -1;
  });
}

const char* AbilitySystem::ampKindName(int kind) {
  static const char* names[AMP_KINDS] = {"Empowered", "Vulnerable",  "Expose",
                                         "opening",   "Off Balance", "kit",
                                         "infusion",  "Sharpened"};
  assert(kind >= 0 && kind < AMP_KINDS);
  return names[kind];
}

const char* AbilitySystem::mitigationKindName(int kind) {
  static const char* names[MIT_KINDS] = {
      "kit",       "plate",    "dodge",  "guard",    "shared", "Guard",
      "Fortified", "Weakened", "winded", "infusion", "shield", "cheat death"};
  assert(kind >= 0 && kind < MIT_KINDS);
  return names[kind];
}

void AbilitySystem::noteMitigation(uint32_t victimId, uint32_t giverId,
                                   int slot, int kind, float amount) {
  assert(kind >= 0 && kind < MIT_KINDS);
  if (amount <= 0.0f) return;
  ledger[victimId].mitigatedOnMe[kind] += amount;
  if (giverId == 0 || !findPlayer(giverId)) return;
  Ledger& g = ledger[giverId];
  g.mitigated[slot >= 0 && slot < Ledger::N ? slot : Ledger::OTHER] += amount;
  if (giverId != victimId) g.mitigatedForAllies += amount;
}

void AbilitySystem::creditShield(Player& player, float before) {
  if (before <= 0.0f) player.shieldParts.clear();
  if (player.shield <= before) return;
  player.shieldParts.push_back({acting.playerId,
                                acting.slot >= 0 ? acting.slot : Ledger::OTHER,
                                player.shield - before});
}

AbilitySystem::HitNote AbilitySystem::hitNoteFor(const Enemy& enemy) const {
  HitNote note;
  note.enemyId = enemy.id;
  const ActiveEffects& fx = effectManager->getEnemyEffects(enemy.id);
  const EffectInstance* weak = fx.findEffect(EffectType::Weakened);
  if (!weak) return note;
  // Weakened and Empowered add up (EffectManager::calculateModifiers).
  const float empowered =
      fx.getStacks(EffectType::Empowered) *
      EffectRegistry::get(EffectType::Empowered).baseIntensity;
  const float actual =
      effectManager->calculateModifiers(enemy.id, true).damageDealtMultiplier;
  const float without = std::max(0.0f, 1.0f + empowered);
  if (actual <= 0.0f || without <= actual) return note;
  note.weakBy = weak->creditId;
  note.weakSlot = weak->creditSlot;
  note.weakFactor = without / actual - 1.0f;
  return note;
}

void AbilitySystem::noteThreat(uint32_t playerId, float amount) {
  if (amount <= 0.0f || !findPlayer(playerId)) return;
  ledger[playerId].threat[ledgerSlot(playerId)] += amount;
}

AbilitySystem::~AbilitySystem() = default;

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

void AbilitySystem::update(float dtMs) {
  timeMs += dtMs;
  runTimers();
  for (auto& [id, player] : players) {
    ActingAs as(acting, Actor{id, player.playCast});
    updatePlayer(player, dtMs);
  }
  updateProjectiles(dtMs);
  updateZones(dtMs);
  updatePlays();
  updateRoleMoments(dtMs);
}

void AbilitySystem::setInput(Player& player, uint8_t buttons, float aimX,
                             float aimY) {
  player.pressedLatch |= buttons & ~player.lastPacketButtons;
  player.lastPacketButtons = buttons;
  player.buttons = buttons;
  player.aimX = aimX;
  player.aimY = aimY;
}

void AbilitySystem::setAttackOrder(Player& player, uint32_t targetId,
                                   uint8_t controlFlags) {
  player.attackTargetId = targetId;
  player.controlFlags = controlFlags;
}

void AbilitySystem::terminalKey(Player& player, const TerminalKeyPacket& key) {
  Kit* kit = kitFor(player);
  if (!kit) return;
  // What the key does is this hero's; the kit names the slot (CreditSlot).
  ActingAs as(acting, Actor{player.id, player.playCast});
  kit->onTerminalKey(*this, player, key);
}

bool AbilitySystem::canUseAbilities(const Player& player) const {
  const auto mods = effectManager->calculateModifiers(player.id, false);
  return player.isAlive() && combatEnabled && mods.canAct &&
         mods.canUseAbilities && player.forcedMs <= 0.0f;
}

void AbilitySystem::boostSpeed(Player& player, float amount, float cap,
                               float durationMs) {
  assert(amount > 0.0f && durationMs > 0.0f);
  if (player.speedBoostMs <= 0.0f) player.speedBoost = 0.0f;
  // A smaller boost never cuts a bigger one short.
  player.speedBoost =
      std::max(player.speedBoost, std::min(cap, player.speedBoost + amount));
  player.speedBoostMs = std::max(player.speedBoostMs, durationMs);
}

bool AbilitySystem::cancelSwing(Player& player) {
  if (player.swingReleaseMs <= 0.0f) return false;
  assert(player.swingId != 0);
  const uint32_t swingId = player.swingId;
  timers.erase(std::remove_if(timers.begin(), timers.end(),
                              [swingId](const Timer& timer) {
                                return timer.swingId == swingId;
                              }),
               timers.end());
  player.swingReleaseMs = 0.0f;
  player.swingLockMs = 0.0f;
  player.swingTarget = 0;
  player.swingId = 0;
  // Cancelled before the release: the attack is not spent.
  player.cooldownMs[0] = 0.0f;
  player.actionLockMs = 0.0f;
  if (Kit* kit = kitFor(player)) kit->onAttackCancelled(*this, player);
  GameEventPacket cancelled;
  cancelled.kind = GameEventKind::AttackCancelled;
  cancelled.sourceId = player.id;
  cancelled.x = player.x;
  cancelled.y = player.y;
  emit(cancelled);
  return true;
}

bool AbilitySystem::steerOrCancelSwing(Player& player, float dirX,
                                       float dirY) {
  if (player.swingReleaseMs <= 0.0f) return false;
  Kit* kit = kitFor(player);
  if (kit && kit->swingSteeredByMoves(player)) {
    float d = length(dirX, dirY);
    if (d > 0.001f) {
      player.swingSteered = true;
      player.swingSteerX = dirX / d;
      player.swingSteerY = dirY / d;
    }
    return true;
  }
  cancelSwing(player);
  return false;
}

bool AbilitySystem::attackableTarget(const Player& player, AttackTarget& out) {
  if (player.attackTargetId == 0 ||
      (player.controlFlags &
       (ControlFlags::TargetMirror | ControlFlags::TargetAlly)) ==
          (ControlFlags::TargetMirror | ControlFlags::TargetAlly))
    return false;
  if ((player.controlFlags & ControlFlags::TargetMirror) != 0) {
    // One of Kade's mirrors (any Kade's: they all reflect).
    const Zone* zone = findZone(player.attackTargetId);
    if (!zone || zone->variant != Arena::KadeMode::MirrorZone) return false;
    out = AttackTarget{zone->x, zone->y, 0.0f, 0.0f, zone->radius, zone->id};
  } else if (player.controlFlags & ControlFlags::TargetAlly) {
    if (!Arena::canAutoAttackAllies(player.characterId, player.resource))
      return false;
    const Player* ally = findPlayer(player.attackTargetId);
    if (!ally || !ally->isAlive() || !ally->characterId) return false;
    out = AttackTarget{
        ally->x, ally->y, ally->vx, ally->vy, Arena::Tuning::PLAYER_RADIUS,
        ally->id};
  } else {
    Enemy* enemy = findEnemy(player.attackTargetId);
    if (!enemy || enemy->state == EnemyState::Dead) return false;
    out = AttackTarget{enemy->x, enemy->y, enemy->vx, enemy->vy, enemy->radius,
                       enemy->id};
  }
  if (Arena::attackGap(player.characterId, player.resource, player.x, player.y,
                       out.x, out.y, out.radius) <=
      Arena::attackRange(player.characterId, player.resource) +
          Arena::Tuning::ATTACK_RANGE_SLACK) {
    return true;
  }
  // Out of direct range: the kit may still reach it (Kade's mirror chains).
  Kit* kit = kitFor(player);
  return (player.controlFlags & ControlFlags::TargetMirror) == 0 && kit &&
         kit->reachesBeyondRange(*this, player, out.x, out.y, out.radius);
}

void AbilitySystem::updateAutoAttack(Player& player, Kit& kit, bool ready) {
  if (player.swingReleaseMs > 0.0f) {
    // Winding up. A new target (or none) before the release cancels it;
    // otherwise the swing is committed, even if the target steps away.
    if (player.attackTargetId != player.swingTarget) cancelSwing(player);
    return;
  }
  if (!ready) return;
  if (player.chargeSlot >= 0 &&
      !kit.castsDuringChannel(player, player.chargeSlot, 0)) {
    return;
  }
  AttackTarget target;
  if (!attackableTarget(player, target) || !kit.canCast(*this, player, 0)) {
    return;
  }

  // Aim where the target will be when the attack gets there.
  float d = length(target.x - player.x, target.y - player.y);
  float leadS = std::max(0.0f, kit.attackTravelMs(d)) / 1000.0f;
  float aimX = target.x + target.vx * leadS;
  float aimY = target.y + target.vy * leadS;
  clampToWorld(aimX, aimY);
  const uint32_t targetId = target.id;

  // The kit reads the aim from the player: point it at the target for the
  // cast (the cast event carries it, so clients face the swing that way),
  // then give the cursor back to the other abilities. It can also see
  // exactly what it was aimed at.
  const float cursorX = player.aimX, cursorY = player.aimY;
  player.aimX = aimX;
  player.aimY = aimY;
  player.swingSteered = false;
  player.castTargetId = targetId;
  player.castTargetIsMirror =
      (player.controlFlags & ControlFlags::TargetMirror) != 0;
  const uint32_t swingId = nextSwingId++;
  schedulingSwing = swingId;
  fire(player, 0, 0.0f);
  schedulingSwing = 0;
  player.castTargetId = 0;
  player.castTargetIsMirror = false;
  player.aimX = cursorX;
  player.aimY = cursorY;

  float releaseMs = std::max(0.0f, kit.attackReleaseMs(player));
  if (releaseMs > 0.0f) {
    player.swingReleaseMs = releaseMs;
    player.swingTarget = targetId;
    player.swingId = swingId;
  }
  if ((player.controlFlags & ControlFlags::Modern) != 0) {
    player.swingLockMs = releaseMs + Arena::Tuning::ATTACK_FOLLOW_THROUGH_MS;
  }
}

Kit* AbilitySystem::kitFor(const Player& player) {
  auto it = kits.find(player.characterId);
  if (it == kits.end()) {
    it = kits.emplace(player.characterId, makeKit(player.characterId)).first;
  }
  return it->second.get();
}

void AbilitySystem::applyKitStats(Player& player) {
  const Arena::KitInfo* info = Arena::kitInfo(player.characterId);
  if (info) {
    player.maxHealth = info->maxHealth;
    player.moveSpeed = info->moveSpeed;
  } else {
    player.maxHealth = Config::Player::MAX_HEALTH;
    player.moveSpeed = Config::Player::SPEED;
  }
  player.maxHealth += Infusions::maxHealthBonus(player);
  player.health = player.maxHealth;
  resetPlayerForRound(player);
}

void AbilitySystem::resetPlayerForRound(Player& player) {
  for (float& cooldown : player.cooldownMs) cooldown = 0.0f;
  player.queuedSlot = -1;
  player.queuedMs = 0.0f;
  player.chargeSlot = -1;
  player.chargeMs = 0.0f;
  player.channelTimerMs = 0.0f;
  player.castSlot = -1;
  player.castMs = player.castTotalMs = 0.0f;
  player.actionLockMs = 0.0f;
  player.swingReleaseMs = 0.0f;
  player.swingLockMs = 0.0f;
  player.swingTarget = 0;
  player.swingId = 0;
  player.hitStopMs = 0.0f;
  player.forcedMs = 0.0f;
  player.forcedBy = 0;
  player.intangibleMs = 0.0f;
  player.hiddenMs = 0.0f;
  player.speedBoost = player.speedBoostMs = 0.0f;
  player.shield = 0.0f;
  player.shieldParts.clear();
  player.shieldMs = 0.0f;
  player.shieldBy = 0;
  player.recentAllyHealBy = 0;
  player.recentAllyHeal = 0.0f;
  player.recentAllyHealUntilMs = 0.0f;
  player.saveCooldownUntilMs = 0.0f;
  player.resource = 0;
  for (float& t : player.kitTimer) t = 0.0f;
  for (int& c : player.kitCounter) c = 0;
  player.kitTarget = 0;
  player.kitX = player.x;
  player.kitY = player.y;
  player.propX = player.propY = 0.0f;
  player.kitMode = 0;
  player.kitMeter = 0;
  player.kitDetail = 0;
  player.linkId = 0;
  player.kitAnchored = false;
  player.shelterMs = 0.0f;
  Infusions::resetForRound(player);
  player.reviveProgress = 0.0f;
  effectManager->clearEntity(player.id, false);
  if (Kit* kit = kitFor(player)) kit->onRoundStart(player);
}

void AbilitySystem::clearTransient() {
  for (auto& projectile : projectiles) {
    GameEventPacket end;
    end.kind = GameEventKind::ProjectileEnd;
    end.extraId = projectile.id;
    end.x = projectile.x;
    end.y = projectile.y;
    emit(end);
  }
  for (auto& zone : zones) {
    GameEventPacket end;
    end.kind = GameEventKind::ZoneEnd;
    end.extraId = zone.id;
    emit(end);
  }
  projectiles.clear();
  zones.clear();
  timers.clear();
  plays.clear();
}

void AbilitySystem::onEnemyDied(const Enemy& enemy, uint32_t killerId) {
  for (Play& play : plays) {
    if (std::find(play.caught.begin(), play.caught.end(), enemy.id) !=
        play.caught.end()) {
      play.kills++;
    }
  }
  // Before its effects go: some infusions read what it carried.
  Infusions::onEnemyDied(*this, enemy, killerId);
  for (auto& [id, player] : players) {
    if (player.characterId == 0) continue;
    if (Kit* kit = kitFor(player)) kit->onEnemyDying(*this, player, enemy);
  }
  effectManager->clearEntity(enemy.id, true);
  for (auto& [id, player] : players) {
    if (player.characterId == 0) continue;
    if (Kit* kit = kitFor(player)) kit->onEnemyDiedAnywhere(*this, player, enemy);
  }
  for (auto& [id, player] : players) {
    if (player.isDead()) continue;
    float d = length(player.x - enemy.x, player.y - enemy.y);
    if (d <= KIT_HOOK_RANGE) {
      if (Kit* kit = kitFor(player)) kit->onEnemyDiedNearby(*this, player, enemy);
    }
  }
  if (Player* killer = findPlayer(killerId)) {
    Infusions::onKill(*this, *killer, enemy);
  }
}

bool AbilitySystem::isTargetable(const Player& player) const {
  return player.characterId != 0 && player.isAlive() &&
         player.hiddenMs <= 0.0f;
}

// ---------------------------------------------------------------------------
// Per-player update
// ---------------------------------------------------------------------------

bool AbilitySystem::savedByCrew(Player& player) {
  for (auto& [id, other] : players) {
    if (id == player.id) continue;
    Kit* kit = kitFor(other);
    if (kit && kit->onAllyLethal(*this, other, player)) return true;
  }
  return false;
}

void AbilitySystem::settleDeath(Player& player) {
  if (player.characterId == 0) return;
  if (player.isDead() && !player.deathSeen) {
    // Died outside damagePlayer (damage over time, zone damage): the kit
    // still gets its say (Gravon's host falling leaves the blade).
    player.deathSeen = true;
    Kit* dying = kitFor(player);
    if ((dying && dying->onLethal(*this, player)) ||
        savedByCrew(player)) {
      player.health = std::max(player.health, 1.0f);
    } else {
      player.health = 0.0f;
    }
  }
  if (player.isAlive()) player.deathSeen = false;
}

void AbilitySystem::battleRez(Player &rezzer, Player &target, float health) {
  assert(rezzer.isAlive() && rezzer.id != target.id);
  assert(canBattleRez(target));
  target.health = std::clamp(health, 1.0f, target.maxHealth);
  target.deathTime = 0.0f;
  target.reviveProgress = 0.0f;
  target.deathSeen = false;
  target.intangibleMs = std::max(target.intangibleMs, 1500.0f);
  target.soulSpent = true;
  rezzer.score += Arena::Tuning::SCORE_REVIVE;
  kitNote(rezzer.id, "battleRez.count");
  fxAnnounce(Announcement::PlayerRevived);
  fxRing(target.x, target.y, 90.0f, VfxTheme::Holy);
  Logger::info("Battle rez: " + std::to_string(rezzer.id) + " raised " +
               std::to_string(target.id) + " (soul spent)");
}

void AbilitySystem::settleDeaths() {
  for (auto& [id, player] : players) settleDeath(player);
}

void AbilitySystem::updatePlayer(Player& player, float dtMs) {
  if (player.characterId == 0) {
    // Still picking a character: not in the world yet.
    player.stateFlags = PlayerFlags::Hidden;
    player.prevButtons = player.buttons;
    return;
  }
  settleDeath(player);
  if (player.isDead()) {
    cancelSwing(player);
    stopCast(player, STOP_DIED);
    player.swingLockMs = 0.0f;
    player.chargeSlot = -1;
    player.queuedSlot = -1;
    player.forcedMs = 0.0f;
    player.forcedBy = 0;
    player.stateFlags = PlayerFlags::Dead;
    if (player.soulSpent)
      player.stateFlags |= PlayerFlags::SoulSpent;
    player.prevButtons = player.buttons;
    return;
  }

  Kit* kit = kitFor(player);
  auto mods = effectManager->calculateModifiers(player.id, false);
  const ActiveEffects& active = effectManager->getPlayerEffects(player.id);

  // Haste / Slow also change how fast abilities recharge.
  float rechargeRate = 1.0f + 0.15f * active.getStacks(EffectType::Haste) -
                       0.15f * active.getStacks(EffectType::Slow);
  rechargeRate = std::max(0.4f, rechargeRate);
  // Hitstop: the swing holds, so its clocks stand still for that long.
  float heldMs = std::min(player.hitStopMs, dtMs);
  player.hitStopMs -= heldMs;
  float actionDtMs = dtMs - heldMs;
  const Arena::KitInfo* kitInfo = Arena::kitInfo(player.characterId);
  for (int slot = 0; slot < Arena::SLOT_COUNT; slot++) {
    float& cooldown = player.cooldownMs[slot];
    float rate = rechargeRate * Infusions::rechargeMultiplier(player, slot);
    bool isCore = slot == static_cast<int>(Arena::AbilitySlot::Core);
    float baseMs = isCore ? Arena::coreAbility(player.coreGenus).cooldownMs
                   : kitInfo && slot == 3 ? kitInfo->abilities[slot].cooldownMs
                                          : 0.0f;
    float floorMs = isCore      ? Infusions::CORE_COOLDOWN_FLOOR_MS
                    : slot == 3 ? Infusions::SHIFT_COOLDOWN_FLOOR_MS
                                : 0.0f;
    if (floorMs > 0.0f) {
      // A base already at or under the floor gets no faster.
      rate = std::min(rate, std::max(1.0f, baseMs / floorMs));
    }
    cooldown = std::max(0.0f, cooldown - actionDtMs * rate);
  }
  player.actionLockMs = std::max(0.0f, player.actionLockMs - actionDtMs);
  player.gcdMs = std::max(0.0f, player.gcdMs - actionDtMs);
  // The swing's release runs on the same clock as the timers it scheduled.
  player.swingReleaseMs = std::max(0.0f, player.swingReleaseMs - dtMs);
  if (player.swingReleaseMs <= 0.0f) {
    player.swingTarget = 0;
    player.swingId = 0;
  }
  player.swingLockMs = std::max(0.0f, player.swingLockMs - dtMs);
  player.intangibleMs = std::max(0.0f, player.intangibleMs - dtMs);
  player.hiddenMs = std::max(0.0f, player.hiddenMs - dtMs);
  player.shelterMs = std::max(0.0f, player.shelterMs - dtMs);
  if (player.shieldMs > 0.0f) {
    player.shieldMs -= dtMs;
    if (player.shieldMs <= 0.0f) {
      player.shield = 0.0f;
      player.shieldParts.clear();
    }
  }

  if (kit) kit->tick(*this, player, dtMs);
  Infusions::tick(*this, player, dtMs);

  float speed = mods.movementSpeedMultiplier;
  if (kit) speed *= kit->speedMultiplier(player);
  speed *= Infusions::speedMultiplier(player);
  player.speedBoostMs = std::max(0.0f, player.speedBoostMs - dtMs);
  if (player.speedBoostMs > 0.0f) speed *= 1.0f + player.speedBoost;
  if (player.chargeSlot >= 0) speed *= CHARGE_MOVE_MULT;
  // Casting (ZEPHYR_KIT.md): he stands still until the cast completes.
  if (player.castSlot >= 0) speed = 0.0f;
  // Modern controls: planted from the start of a swing until it ends.
  if (player.swingLockMs > 0.0f &&
      (player.controlFlags & ControlFlags::Modern) != 0) {
    speed = 0.0f;
  }
  if (movementLocked) speed = 0.0f;
  player.speedMult = std::max(0.0f, speed);

  updateForcedMotion(player, dtMs);

  bool canAct = mods.canAct && player.forcedMs <= 0.0f && combatEnabled;
  // A cast completes (or is stopped) before new presses are read, so the
  // next spell can start on the tick the last one lands.
  updateCast(player, actionDtMs, canAct);
  if (canAct) {
    updateAbilityInput(player, dtMs, actionDtMs);
  } else {
    // Interrupted (stunned, or combat off): a swing that has not landed is
    // lost, not spent. The hero's own dash is not an interruption (Kade's
    // auto-attack leaps in as part of its swing).
    if (!mods.canAct || !combatEnabled) cancelSwing(player);
    if (player.chargeSlot >= 0) {
      // The charge is lost but the cooldown is not spent.
      player.chargeSlot = -1;
      player.chargeMs = 0.0f;
    }
  }
  // Presses made while stunned or mid-dash are dropped, not queued. Nor does
  // one queued before a stun outlive it.
  if (!mods.canAct || !combatEnabled) player.queuedSlot = -1;
  player.pressedLatch = 0;
  player.prevButtons = player.buttons;

  uint8_t flags = 0;
  if (!mods.canMove) flags |= PlayerFlags::Rooted;
  if (!mods.canAct) flags |= PlayerFlags::Stunned;
  if (player.forcedMs > 0.0f || player.kitAnchored) {
    flags |= PlayerFlags::MoveLocked;
  }
  if (player.chargeSlot >= 0) flags |= PlayerFlags::Charging;
  if (player.hiddenMs > 0.0f || player.intangibleMs > 0.0f) {
    flags |= PlayerFlags::Hidden;
  }
  if (player.soulSpent)
    flags |= PlayerFlags::SoulSpent;
  player.stateFlags = flags;
}

AbilityContext AbilitySystem::makeContext(Player& player, float charge) {
  float dx = player.aimX - player.x;
  float dy = player.aimY - player.y;
  float d = length(dx, dy);
  float dirX = d > 0.001f ? dx / d : 1.0f;
  float dirY = d > 0.001f ? dy / d : 0.0f;
  return AbilityContext{*this, player, player.aimX, player.aimY, dirX, dirY,
                        charge};
}

void AbilitySystem::updateAbilityInput(Player& player, float dtMs,
                                       float actionDtMs) {
  Kit* kit = kitFor(player);
  const Arena::KitInfo* info = Arena::kitInfo(player.characterId);
  if (!kit || !info) return;

  bool silenced =
      !effectManager->calculateModifiers(player.id, false).canUseAbilities;
  // A latched press counts as held for this tick even if it was already
  // released (tap shorter than a tick). Keys become slots by the kit's
  // layout (MPLUS_SPIKE.md: Shift+Q is a reaction on a nine-slot kit).
  // A latched tap keeps the Shift that was held with it.
  const uint8_t shift =
      info->twelveSlot ? (player.buttons | player.prevButtons) &
                           InputButtons::Mobility
                     : 0;
  const uint16_t latched =
      player.pressedLatch
          ? Arena::slotsFromButtons(*info, player.pressedLatch | shift)
          : 0;
  uint16_t nowSlots = Arena::slotsFromButtons(*info, player.buttons);
  uint16_t pressed =
      (nowSlots & ~Arena::slotsFromButtons(*info, player.prevButtons)) |
      latched;
  uint16_t held = nowSlots | latched;
  player.pressedLatch = 0;

  // An early press waits its turn (Kit::pressBufferMs); a newer press of
  // anything but the basic attack replaces it.
  const float bufferMs = kit->pressBufferMs();
  if (player.queuedSlot >= 0) {
    player.queuedMs -= dtMs;
    if (player.queuedMs <= 0.0f || (pressed & ~1u) != 0 || silenced)
      player.queuedSlot = -1;
  }

  for (int slot = 0; slot < Arena::SLOT_COUNT; slot++) {
    uint16_t bit = static_cast<uint16_t>(1u << slot);
    bool isCore = slot == static_cast<int>(Arena::AbilitySlot::Core);
    if (isCore && player.coreGenus == Arena::Genus::None) continue;
    const Arena::AbilityInfo* slotInfo =
        isCore ? &Arena::coreAbility(player.coreGenus)
               : Arena::slotAbility(*info, slot);
    if (!slotInfo) continue;
    // Silence allows the basic attack only.
    if (silenced && slot != 0) {
      if (player.chargeSlot == slot) player.chargeSlot = -1;
      continue;
    }

    const Arena::AbilityInfo& ability = *slotInfo;
    bool ready = player.cooldownMs[slot] <= 0.0f &&
                 player.actionLockMs <= 0.0f &&
                 (!ability.onGcd || player.gcdMs <= 0.0f);

    switch (ability.mode) {
      case Arena::AbilityMode::Tap: {
        if (slot == 0 && Arena::hasAutoAttack(player.characterId)) {
          // An auto-attack: driven by the target, not the button. A press
          // of the button is the kit's own (an attack-move cast).
          if ((pressed & bit) != 0 &&
              (player.chargeSlot < 0 ||
               kit->castsDuringChannel(player, player.chargeSlot, 0))) {
            AbilityContext ctx = makeContext(player, 0.0f);
            kit->primaryPress(ctx);
          }
          updateAutoAttack(player, *kit, ready && player.castSlot < 0);
          break;
        }
        bool wants = (pressed & bit) != 0;
        const bool queued = player.queuedSlot == slot && ready;
        if (queued) {
          wants = true;
          player.queuedSlot = -1;
        }
        // The basic attack repeats while the button is held.
        if (slot == 0 && (held & bit) != 0) wants = true;
        if (!wants) break;
        // Mid-cast, only what is off the global cooldown goes (reactions,
        // Storm Cell); the rest waits for the cast to land.
        if (player.castSlot >= 0 && (ability.onGcd || slot == 0 ||
                                     ability.castMs > 0.0f)) {
          break;
        }
        if (player.chargeSlot >= 0 &&
            !kit->castsDuringChannel(player, player.chargeSlot, slot)) {
          break;
        }
        bool recast =
            (pressed & bit) != 0 && !isCore && kit->canRecast(player, slot);
        if ((ready || recast) && (isCore || kit->canCast(*this, player, slot))) {
          if (ability.castMs > 0.0f && !recast) {
            startCast(player, slot, ability);
          } else {
            fire(player, slot, 0.0f);
          }
        } else if (!ready && !recast && bufferMs > 0.0f && ability.onGcd &&
                   std::max({player.gcdMs, player.actionLockMs,
                             player.cooldownMs[slot]}) <= bufferMs) {
          player.queuedSlot = slot;
          // The clocks it waits on can be held (hitstop) or slowed: a little
          // more than the wait itself.
          player.queuedMs = bufferMs + player.hitStopMs + QUEUE_SLACK_MS;
        }
        break;
      }
      case Arena::AbilityMode::Charge: {
        if (player.chargeSlot < 0 && player.castSlot < 0 &&
            (pressed & bit) != 0 && ready &&
            (isCore || kit->canCast(*this, player, slot))) {
          player.chargeSlot = slot;
          player.chargeMs = 0.0f;
        }
        if (player.chargeSlot != slot) break;
        if ((held & bit) != 0) {
          player.chargeMs += dtMs;
          float charge = std::min(1.0f, player.chargeMs / ability.maxChargeMs);
          AbilityContext ctx = makeContext(player, charge);
          kit->chargeTick(ctx, slot, dtMs);
          // Holding well past full charge releases automatically.
          if (player.chargeMs >= ability.maxChargeMs + 1500.0f) {
            player.chargeSlot = -1;
            fire(player, slot, 1.0f);
          }
        } else {
          float charge = std::min(1.0f, player.chargeMs / ability.maxChargeMs);
          player.chargeSlot = -1;
          fire(player, slot, charge);
        }
        break;
      }
      case Arena::AbilityMode::Channel: {
        bool channelling = player.chargeSlot == slot;
        if (!channelling && (pressed & bit) != 0 && ready &&
            player.chargeSlot < 0 && player.castSlot < 0) {
          player.chargeSlot = slot;
          player.chargeMs = 0.0f;
          player.channelTimerMs = 0.0f;
          channelling = true;
          // A channel is one ability use, however many times it ticks.
          acting.cast = ++player.playCast;
          slotUses[player.id][slot]++;
        }
        if (!channelling) break;
        acting.slot = slot;  // its ticks are this ability's
        if ((held & bit) != 0) {
          player.chargeMs += dtMs;
          player.channelTimerMs -= actionDtMs;
          if (player.channelTimerMs <= 0.0f) {
            int haste = effectManager->getPlayerEffects(player.id).getStacks(
                EffectType::Haste);
            player.channelTimerMs = ability.maxChargeMs / (1.0f + 0.2f * haste);
            AbilityContext ctx = makeContext(player, 0.0f);
            GameEventPacket cast;
            cast.kind = GameEventKind::AbilityCast;
            cast.sourceId = player.id;
            cast.x = player.x;
            cast.y = player.y;
            cast.x2 = player.aimX;
            cast.y2 = player.aimY;
            cast.value = 120.0f;
            cast.param = static_cast<uint8_t>(slot);
            // The kit picks the form (which hand) while casting, so the
            // event goes out after it.
            player.castVariant = 0;
            kit->cast(ctx, slot);
            cast.extraId = player.castVariant;
            emit(cast);
          }
        } else {
          player.chargeSlot = -1;
          player.cooldownMs[slot] = ability.cooldownMs;
          kit->channelEnd(*this, player, slot);
        }
        break;
      }
    }
  }
}

void AbilitySystem::startCast(Player& player, int slot,
                              const Arena::AbilityInfo& ability) {
  assert(ability.castMs > 0.0f);
  assert(player.castSlot < 0);
  Kit* kit = kitFor(player);
  const int haste =
      effectManager->getPlayerEffects(player.id).getStacks(EffectType::Haste) +
      (kit ? kit->castHaste(player) : 0);
  player.castSlot = slot;
  player.castMs = 0.0f;
  // A move already held does not stop it; a new one will.
  player.castMoveLatch = player.moveHeld;
  player.castTotalMs =
      ability.castMs / (1.0f + Arena::CAST_HASTE_CUT * static_cast<float>(haste));
  // The global cooldown starts with the cast, as in WoW: it is the cast
  // that takes the time.
  if (ability.onGcd) player.gcdMs = Arena::GLOBAL_COOLDOWN_MS;
  cancelSwing(player);
  if (kit) kit->onCastStart(*this, player, slot);
  // The kit may shorten it (it reads its target, locked just now).
  const float scale = kit ? kit->castTimeScale(*this, player, slot) : 1.0f;
  if (scale <= 0.0f) {
    // Instant: it lands now, through the same path as a finished cast.
    player.castTotalMs = 0.0f;
    updateCast(player, 0.0f, true);
    return;
  }
  player.castTotalMs *= scale;
  GameEventPacket start;
  start.kind = GameEventKind::CastStart;
  start.sourceId = player.id;
  start.x = player.x;
  start.y = player.y;
  start.x2 = player.aimX;
  start.y2 = player.aimY;
  start.value = player.castTotalMs;
  start.param = static_cast<uint8_t>(slot);
  emit(start);
}

void AbilitySystem::updateCast(Player& player, float actionDtMs, bool canAct) {
  if (player.castSlot < 0) return;
  const auto mods = effectManager->calculateModifiers(player.id, false);
  if (!canAct || !mods.canUseAbilities) {
    // Why it stopped, and whose doing it was.
    const ActiveEffects& fx = effectManager->getPlayerEffects(player.id);
    int reason = STOP_OTHER;
    uint32_t by = 0;
    if (!mods.canAct) {
      reason = STOP_CONTROL;
      for (EffectType type :
           {EffectType::Stunned, EffectType::Grappled, EffectType::Confused}) {
        const EffectInstance* e = fx.findEffect(type);
        if (e && !by) by = e->creditId;
      }
    } else if (player.forcedMs > 0.0f) {
      reason = STOP_FORCED;
      by = player.forcedBy;
    } else if (!mods.canUseAbilities) {
      reason = STOP_SILENCED;
      if (const EffectInstance* e = fx.findEffect(EffectType::Silenced)) {
        by = e->creditId;
      }
    }
    stopCast(player, reason, by);
    return;
  }
  player.castMs += actionDtMs;
  if (player.castMs < player.castTotalMs) return;
  const int slot = player.castSlot;
  player.castSlot = -1;
  player.castMs = player.castTotalMs = 0.0f;
  // What it was cast at may be gone (or the mana spent meanwhile): then it
  // fizzles, and nothing is spent.
  Kit* kit = kitFor(player);
  if (!kit || !kit->canCast(*this, player, slot)) {
    if (kit) kit->onCastStopped(*this, player, slot);
    GameEventPacket stopped;
    stopped.kind = GameEventKind::CastStopped;
    stopped.sourceId = player.id;
    stopped.param = static_cast<uint8_t>(slot);
    emit(stopped);
    noteCastStop(player, slot, STOP_FIZZLED, 0);
    return;
  }
  ledger[player.id].castsLanded[slot]++;
  fire(player, slot, 0.0f, true);
}

void AbilitySystem::finishCastNow(Player& player) {
  if (player.castSlot < 0) return;
  player.castMs = player.castTotalMs;
  updateCast(player, 0.0f, true);
}

const char* AbilitySystem::castStopName(int reason) {
  static const char* names[CAST_STOP_KINDS] = {
      "moved", "control", "silenced", "forced motion",
      "died",  "fizzled", "other"};
  assert(reason >= 0 && reason < CAST_STOP_KINDS);
  return names[reason];
}

void AbilitySystem::noteCastStop(const Player& player, int slot, int reason,
                                 uint32_t by) {
  assert(slot >= 0 && slot < Arena::SLOT_COUNT);
  assert(reason >= 0 && reason < CAST_STOP_KINDS);
  ledger[player.id].castStops[slot][reason]++;
  if (castStopSink) castStopSink(player.id, slot, reason, by);
}

void AbilitySystem::cancelCastByMove(Player& player) {
  stopCast(player, STOP_MOVED, player.id);
}

void AbilitySystem::cancelCastForced(Player& player) {
  stopCast(player, STOP_FORCED);
}

void AbilitySystem::stopCast(Player& player, int reason, uint32_t by) {
  if (player.castSlot < 0) return;
  GameEventPacket stopped;
  stopped.kind = GameEventKind::CastStopped;
  stopped.sourceId = player.id;
  stopped.param = static_cast<uint8_t>(player.castSlot);
  emit(stopped);
  const int slot = player.castSlot;
  player.castSlot = -1;
  player.castMs = player.castTotalMs = 0.0f;
  player.castMoveLatch = false;
  noteCastStop(player, slot, reason, by);
  if (Kit* kit = kitFor(player)) kit->onCastStopped(*this, player, slot);
}

void AbilitySystem::fire(Player& player, int slot, float charge,
                         bool fromCast) {
  Kit* kit = kitFor(player);
  const Arena::KitInfo* info = Arena::kitInfo(player.characterId);
  if (!kit || !info) return;
  bool isCore = slot == static_cast<int>(Arena::AbilitySlot::Core);
  const Arena::AbilityInfo* slotInfo =
      isCore ? &Arena::coreAbility(player.coreGenus)
             : Arena::slotAbility(*info, slot);
  if (!slotInfo) return;
  const Arena::AbilityInfo& ability = *slotInfo;

  bool wasReady = player.cooldownMs[slot] <= 0.0f;
  if (wasReady) player.cooldownMs[slot] = ability.cooldownMs;
  if (ability.onGcd && !fromCast) player.gcdMs = Arena::GLOBAL_COOLDOWN_MS;
  // Reactions are off the GCD and do not lock the hero out of the next one;
  // nor does a cast that just landed (the next can start at once).
  const bool reaction = !ability.onGcd && info->twelveSlot && slot != 0 &&
                        !isCore;
  player.actionLockMs =
      slot == 0 ? 80.0f : (reaction || fromCast ? 0.0f : 160.0f);

  // A targeted ability faces its target; the cursor comes back after it.
  const float cursorX = player.aimX, cursorY = player.aimY;
  const bool aimed = !isCore && kit->aimAtTarget(*this, player, slot,
                                                 player.aimX, player.aimY);

  GameEventPacket cast;
  cast.kind = GameEventKind::AbilityCast;
  cast.sourceId = player.id;
  cast.x = player.x;
  cast.y = player.y;
  cast.x2 = player.aimX;
  cast.y2 = player.aimY;
  cast.value = slot == 0 ? 180.0f : 280.0f;
  cast.param = static_cast<uint8_t>(slot);

  AbilityContext ctx = makeContext(player, charge);
  player.castVariant = 0;
  if (slot == static_cast<int>(Arena::AbilitySlot::Flash)) {
    // Flash (D): everyone's suit blink, toward the cursor.
    float d = length(player.aimX - player.x, player.aimY - player.y);
    float reach = std::min(d, Arena::FLASH_DISTANCE);
    float fromX = player.x, fromY = player.y;
    blinkPlayer(player, player.x + ctx.dirX * reach,
                player.y + ctx.dirY * reach);
    fxDashTrail(fromX, fromY, player.x, player.y, VfxTheme::Holy, player.id);
    emit(cast);
    return;
  }
  ActingAs as(acting, Actor{player.id, ++player.playCast, slot});
  castTarget[player.id] = 0;
  if (isCore) {
    Infusions::castCore(ctx);
    kit->onCoreCast(ctx);
  } else {
    kit->cast(ctx, slot);
  }
  if (aimed) {
    player.aimX = cursorX;
    player.aimY = cursorY;
  }
  Infusions::onAbilityUsed(*this, player, slot);
  slotUses[player.id][slot]++;
  // Sent after the cast so it can carry the form the kit chose, and for an
  // auto-attack, when its hit lands (clients hold still until then).
  cast.extraId = player.castVariant;
  if (slot == 0 && Arena::hasAutoAttack(player.characterId)) {
    cast.value2 = std::max(0.0f, kit->attackReleaseMs(player));
  }
  emit(cast);
}

void AbilitySystem::updateForcedMotion(Player& player, float dtMs) {
  if (player.forcedMs <= 0.0f) return;

  float step = std::min(player.forcedMs, dtMs) / 1000.0f;
  float oldX = player.x;
  float oldY = player.y;
  float newX = player.x + player.forcedVx * step;
  float newY = player.y + player.forcedVy * step;
  if (collision) {
    collision->checkMovement(oldX, oldY, newX, newY,
                             Arena::Tuning::PLAYER_RADIUS);
  }
  clampToWorld(newX, newY);
  player.x = newX;
  player.y = newY;
  player.vx = player.forcedVx;
  player.vy = player.forcedVy;
  player.forcedMs -= dtMs;
  if (player.forcedMs <= 0.0f) {
    player.forcedMs = 0.0f;
    player.forcedGhost = false;
    player.forcedBy = 0;
    player.vx = 0.0f;
    player.vy = 0.0f;
  }
}

// ---------------------------------------------------------------------------
// Damage pipeline
// ---------------------------------------------------------------------------

float AbilitySystem::damageEnemy(uint32_t attackerId, Enemy& enemy,
                                 float amount, uint32_t flags) {
  if (enemy.state == EnemyState::Dead || amount <= 0.0f) return 0.0f;

  if (enemy.isPrisoner()) return 0.0f;  // never hit (#108)

  // The Diver (issue #107): hits do nothing. Say so ("IMMUNE"), throttled
  // so damage over time does not flood it; it still notes who swung.
  if (enemy.type == Arena::EnemyKind::VenoxaridDiver) {
    enemies->damageEnemy(enemy.id, 0.0f, attackerId);
    if (!(flags & DamageFlag::Dot)) {
      GameEventPacket immune;
      immune.kind = GameEventKind::Damage;
      immune.sourceId = enemy.id;
      immune.sourceIsEnemy = true;
      immune.x = enemy.x;
      immune.y = enemy.y;
      immune.value = 0.0f;
      immune.param = 16;  // immune
      emit(immune);
    }
    return 0.0f;
  }

  Player* attacker = findPlayer(attackerId);
  float damage = amount;
  bool crit = false;
  // Every multiplier above 1 and whose it was, for the amp ledger.
  struct Amp {
    uint32_t by;
    int slot, kind;
    float mult;
  };
  std::array<Amp, 8> amps{};
  int ampCount = 0;
  auto noteAmp = [&](uint32_t by, int slot, int kind, float mult) {
    if (mult <= 1.0001f || ampCount >= static_cast<int>(amps.size())) return;
    if (!findPlayer(by)) {
      by = attackerId;
      slot = Ledger::OTHER;
    }
    amps[ampCount++] = Amp{by, slot, kind, mult};
  };
  // A multiplier from an effect, credited to whoever put the effect on.
  auto noteFxAmp = [&](const ActiveEffects& fx, EffectType type, int kind,
                       float mult) {
    const EffectInstance* e = fx.findEffect(type);
    if (e) noteAmp(e->creditId, e->creditSlot, kind, mult);
  };

  if (attacker) {
    auto mods = effectManager->calculateModifiers(attackerId, false);
    damage *= mods.damageDealtMultiplier;
    {
      // Empowered and Weakened add up: Empowered's part is what the sum is
      // over the sum without it.
      const ActiveEffects& own = effectManager->getPlayerEffects(attackerId);
      const float without = std::max(
          0.0f,
          mods.damageDealtMultiplier -
              own.getStacks(EffectType::Empowered) *
                  EffectRegistry::get(EffectType::Empowered).baseIntensity);
      if (without > 0.0f) {
        noteFxAmp(own, EffectType::Empowered, AMP_EMPOWERED,
                  mods.damageDealtMultiplier / without);
      }
    }
    const float infused =
        Infusions::damageMultiplier(*this, *attacker, enemy, flags);
    damage *= infused;
    noteAmp(attackerId, Ledger::OTHER, AMP_INFUSION, infused);
    if (Kit* kit = kitFor(*attacker)) {
      const float own = kit->damageDealtMultiplier(*this, *attacker);
      damage *= own;
      noteAmp(attackerId, Ledger::OTHER, AMP_KIT, own);
    }
    // Striker opening (MPLUS_SPIKE.md): a helpless enemy takes more from a
    // Striker. The Playmaker makes the opening; the Striker cashes it.
    if (isArchetype(*attacker, Arena::Archetype::Striker)) {
      const ActiveEffects& foe = effectManager->getEnemyEffects(enemy.id);
      if (enemy.airborne() || foe.hasEffect(EffectType::Stunned) ||
          foe.hasEffect(EffectType::Grappled) || enemy.shatteredMs > 0.0f) {
        damage *= Arena::Tuning::STRIKER_OPENING;
        openingDamage += damage * (1.0f - 1.0f / Arena::Tuning::STRIKER_OPENING);
        // The opening is whoever made it.
        const EffectInstance* held = foe.findEffect(EffectType::Stunned);
        if (!held) held = foe.findEffect(EffectType::Grappled);
        if (held) {
          noteAmp(held->creditId, held->creditSlot, AMP_OPENING,
                  Arena::Tuning::STRIKER_OPENING);
        } else if (enemy.shatteredMs > 0.0f && !enemy.airborne()) {
          noteAmp(enemy.shatteredBy, Ledger::BREAK, AMP_OPENING,
                  Arena::Tuning::STRIKER_OPENING);
          if (findPlayer(enemy.shatteredBy)) {
            kitNote(enemy.shatteredBy, "shatter_opening_damage",
                    damage * (1.0f - 1.0f / Arena::Tuning::STRIKER_OPENING));
          }
        } else {
          noteAmp(enemy.movedBy, enemy.movedSlot, AMP_OPENING,
                  Arena::Tuning::STRIKER_OPENING);
        }
      }
    }

    if (!(flags & DamageFlag::Dot)) {
      const ActiveEffects& fx = effectManager->getPlayerEffects(attackerId);
      bool sharpened = fx.hasEffect(EffectType::Sharpened);
      bool dulled = fx.hasEffect(EffectType::Dulled);
      float chance = dulled ? 0.0f
                            : (sharpened ? 0.40f : 0.05f) +
                                  Infusions::critChanceBonus(*attacker);
      crit = (flags & DamageFlag::ForceCrit) != 0 || random01() < chance;
      if (crit) {
        damage *= (sharpened ? 2.0f : 1.75f) +
                  Infusions::critDamageBonus(*attacker, chance);
      }  // Sharpened's amp, at its expected value per hit (a crit is a coin
      // toss): the mean crit multiplier with it over the mean without.
      if (sharpened && !dulled && !(flags & DamageFlag::ForceCrit)) {
        const float plain = 0.05f + Infusions::critChanceBonus(*attacker);
        const float withIt = 1.0f + chance * (1.0f + Infusions::critDamageBonus(
                                                         *attacker, chance));
        const float without =
            1.0f +
            plain * (0.75f + Infusions::critDamageBonus(*attacker, plain));
        noteFxAmp(fx, EffectType::Sharpened, AMP_SHARPENED, withIt / without);
      }
    }
  }
  // How hard the blow is, before the target's armour: drives the hitstop.
  const float power = damage;

  // Guard / Expose are consumed by real hits, not by damage over time.
  {
    const ActiveEffects& foe = effectManager->getEnemyEffects(enemy.id);
    // Vulnerable and Fortified add up the same way.
    const float vulnerable =
        foe.getStacks(EffectType::Vulnerable) *
        EffectRegistry::get(EffectType::Vulnerable).baseIntensity;
    const float fortified =
        foe.getStacks(EffectType::Fortified) *
        EffectRegistry::get(EffectType::Fortified).baseIntensity;
    const float withV = std::max(0.0f, 1.0f + vulnerable - fortified);
    const float withoutV = std::max(0.0f, 1.0f - fortified);
    if (withoutV > 0.0f) {
      noteFxAmp(foe, EffectType::Vulnerable, AMP_VULNERABLE, withV / withoutV);
    }
    if (!(flags & DamageFlag::Dot)) {
      noteFxAmp(
          foe, EffectType::Expose, AMP_EXPOSE,
          1.0f + foe.getStacks(EffectType::Expose) *
                     EffectRegistry::get(EffectType::Expose).baseIntensity);
    }
  }
  if (flags & DamageFlag::Dot) {
    damage *= effectManager->calculateModifiers(enemy.id, true)
                  .damageTakenMultiplier;
  } else {
    auto consumed = effectManager->consumeOnDamage(enemy.id, true, damage);
    if (consumed.guardPrevented > 0.0f) {
      notifyGuardLost(true, enemy.id, enemy.x, enemy.y,
                      consumed.guardPrevented);
    }
  }

  damage = shareDamage(true, enemy.id, damage);
  // The Juggernaut's hide turns everyone's hits but a Striker's, until a
  // stun, a grab or a knock-up staggers it open for the whole crew
  // (issue #111).
  bool glanced = false;
  if (enemy.type == Arena::EnemyKind::VenoxaridJuggernaut &&
      enemy.mob == Arena::InstanceMob::None && !enemy.airborne() &&
      effectManager->calculateModifiers(enemy.id, true).canAct) {
    const Arena::KitInfo* info =
        attacker ? Arena::kitInfo(attacker->characterId) : nullptr;
    if (!info || info->archetype != Arena::Archetype::Striker) {
      damage *= Arena::Tuning::JUGGERNAUT_ARMOUR;
      glanced = true;
    }
  }
  // A Warden with prisoners on its chains shrugs off most of every hit
  // (issue #108): the grey "glanced" numbers say so.
  if (enemy.type == Arena::EnemyKind::VenoxaridWarden &&
      !enemies->chainedPrisoners(enemy.id).empty()) {
    damage *= Arena::Tuning::WARDEN_CHAINED_DAMAGE_TAKEN;
    glanced = true;
  }
  // A winded Behemoth is wide open (issue #109).
  if (enemy.type == Arena::EnemyKind::VenoxaridBehemoth &&
      enemy.bracedMs > 0.0f) {
    damage *= Arena::Tuning::BEHEMOTH_BRACED_DAMAGE_TAKEN;
  }
  // Broken (poise): Off Balance, open to the whole crew.
  if (enemy.offBalanceMs > 0.0f) {
    const float open = enemy.heavyPoise()
                           ? Arena::Tuning::OFF_BALANCE_TAKEN_HEAVY
                           : Arena::Tuning::OFF_BALANCE_TAKEN;
    damage *= open;
    noteAmp(enemy.brokenBy, Ledger::BREAK, AMP_OFF_BALANCE, open);
  }
  // A Hex totem is slow to break by damage (#126): the grey numbers say
  // so. Cleansing it is the quick way.
  if (enemy.type == Arena::EnemyKind::VenoxaridHexTotem &&
      enemy.mob != Arena::InstanceMob::Pylon &&     // a Hex Pylon and a
      enemy.mob != Arena::InstanceMob::Conduit) {   // Conduit just break
    damage *= Arena::Tuning::HEX_DAMAGE_TAKEN;
    glanced = true;
  }
  // Boss 1 Breached: its shield broken, it takes more from everyone.
  if (enemy.isBoss() && enemy.boss.breachedMs > 0.0f) {
    damage *= Arena::Tuning::Inst::JUG_BREACHED_TAKEN;
  }
  // A quenched Burner is Brittle (#126).
  if (enemy.type == Arena::EnemyKind::MagnarokBurner && enemy.quenched) {
    damage *= Arena::Tuning::BURNER_BRITTLE_DAMAGE_TAKEN;
  }
  if (damage <= 0.0f) return 0.0f;
  float applied = std::min(damage, enemy.health);
  if (attacker) {
    tally[attacker->id].damageDealt[static_cast<int>(enemy.type)] += applied;
    Ledger& l = ledger[attacker->id];
    const int at = ledgerSlot(attacker->id);
    l.damage[at] += applied;
    if (hitSink) hitSink(attacker->id, at, enemy.id, applied, damage);
    l.hits[at]++;
    if (l.lastHitMs[at] != timeMs + 1.0f) {
      l.lastHitMs[at] = timeMs + 1.0f;
      l.hitTicks[at]++;
    }
    l.damageToMob[static_cast<int>(enemy.mob) % Arena::INSTANCE_MOB_COUNT] +=
        applied;
    const ActiveEffects& foe = effectManager->getEnemyEffects(enemy.id);
    if (enemy.airborne() || enemy.offBalanceMs > 0.0f ||
        enemy.shatteredMs > 0.0f || foe.hasEffect(EffectType::Stunned) ||
        foe.hasEffect(EffectType::Grappled)) {
      l.intoOpening[at] += applied;
    }
    // The extra the multipliers added, split by each one's log share.
    float logSum = 0.0f;
    for (int i = 0; i < ampCount; i++) logSum += std::log(amps[i].mult);
    if (logSum > 0.0f) {
      const float extra = applied * (1.0f - std::exp(-logSum));
      for (int i = 0; i < ampCount; i++) {
        const float share = extra * std::log(amps[i].mult) / logSum;
        Ledger& g = ledger[amps[i].by];
        const int slot = amps[i].slot >= 0 && amps[i].slot < Ledger::N
                             ? amps[i].slot
                             : Ledger::OTHER;
        g.amp[slot] += share;
        g.ampByKind[amps[i].kind] += share;
        if (amps[i].by != attacker->id) {
          g.ampToAllies += share;
          ledger[attacker->id].ampReceived += share;
        }
      }
    }
  }
  if (attacker) creditSetup(*attacker, enemy, applied);
  uint32_t enemyId = enemy.id;
  float ex = enemy.x, ey = enemy.y;
  // A glancing hit doesn't stop it regenerating: only a real cut does.
  const float sinceHurtMs = enemy.sinceHurtMs;
  if (attacker) {
    enemies->addThreat(enemyId, attacker->id,
                       damage * threatMultiplier(*attacker), damage);
  }
  enemies->damageEnemy(enemyId, damage, attackerId);
  if (glanced) {
    if (Enemy* still = findEnemy(enemyId)) still->sinceHurtMs = sinceHurtMs;
  }

  GameEventPacket number;
  number.kind = GameEventKind::Damage;
  number.sourceId = enemyId;
  number.sourceIsEnemy = true;
  number.x = ex;
  number.y = ey;
  number.value = damage;
  number.param = crit ? 1 : 0;
  if (flags & DamageFlag::Dot) number.param |= 4;
  if (glanced) number.param |= 8;
  number.extraId = attackerId;  // who dealt it: numbers are personal
  emit(number);

  if (attacker && (flags & DamageFlag::Melee) &&
      !(flags & (DamageFlag::Proc | DamageFlag::Dot | DamageFlag::NoHitStop))) {
    // Every melee hit lands with weight, the killing blow included.
    if (Enemy* still = findEnemy(enemyId)) {
      hitStop(*attacker, *still, power);
    } else {
      attacker->hitStopMs =
          std::max(attacker->hitStopMs, attackerHitStopMs(*attacker, power));
    }
  }

  if (attacker) {
    attacker->scoreAccum += applied * SCORE_PER_DAMAGE;
    if (!(flags & (DamageFlag::Proc | DamageFlag::Dot))) {
      // The enemy may have died; hooks still get to see the hit.
      if (Enemy* still = findEnemy(enemyId)) {
        if (Kit* kit = kitFor(*attacker)) {
          kit->onDealDamage(*this, *attacker, *still, damage, flags);
        }
        for (auto& [id, observer] : players) {
          if (observer.isDead()) continue;
          if (Kit* kit = kitFor(observer)) {
            kit->onEnemyHit(*this, observer, *attacker, *still, applied);
          }
        }
        Infusions::onHitEnemy(*this, *attacker, *still, damage, flags);
        // Every hero's hit chips at its poise (a Playmaker fills it).
        if (!(flags & DamageFlag::NoPoise)) {
          if (Enemy* shaken = findEnemy(enemyId)) {
            addPoise(attacker->id, *shaken, Arena::Tuning::POISE_PER_HIT);
          }
        }
      }
    }
  }
  return damage;
}

void AbilitySystem::touchEnemy(uint32_t attackerId, Enemy& enemy,
                               uint32_t flags) {
  assert(!(flags & (DamageFlag::Proc | DamageFlag::Dot)));
  if (enemy.state == EnemyState::Dead) return;
  Player* attacker = findPlayer(attackerId);
  if (!attacker) return;
  Infusions::onHitEnemy(*this, *attacker, enemy, 0.0f, flags);
}

float AbilitySystem::hitStopMsFor(float power, int hasteStacks) {
  assert(power >= 0.0f);
  assert(hasteStacks >= 0);
  using namespace Arena::Tuning;
  float ms = std::min(HITSTOP_MAX_MS,
                      HITSTOP_BASE_MS + HITSTOP_MS_PER_DAMAGE * power);
  return ms / (1.0f + HITSTOP_HASTE_CUT * static_cast<float>(hasteStacks));
}

float AbilitySystem::attackerHitStopMs(Player& attacker, float power) {
  int haste = effectManager->getPlayerEffects(attacker.id)
                  .getStacks(EffectType::Haste);
  float ms = hitStopMsFor(power, haste);
  Kit* kit = kitFor(attacker);
  if (kit) ms = kit->hitStopMs(attacker, ms);
  assert(ms >= 0.0f);
  float speed = kit ? kit->hitStopSpeed(attacker) : 1.0f;
  assert(speed > 0.0f);
  return ms / speed;
}

float AbilitySystem::hitStop(Player& attacker, Enemy& target, float power) {
  const float ms = attackerHitStopMs(attacker, power);
  holdHit(attacker, target, ms);
  return ms;
}

void AbilitySystem::holdHit(Player& attacker, Enemy& target, float ms,
                            bool struck) {
  assert(ms >= 0.0f);
  // Several targets struck in the same instant hold once, not once each.
  attacker.hitStopMs = std::max(attacker.hitStopMs, ms);
  float targetMs = ms;
  if (target.type == Arena::EnemyKind::Boss) {
    targetMs *= Arena::Tuning::HITSTOP_BOSS_TARGET_SCALE;
  }
  if (target.state != EnemyState::Dead) {
    target.hitStopMs = std::max(target.hitStopMs, targetMs);
  }

  GameEventPacket stop;
  stop.kind = GameEventKind::HitStop;
  stop.sourceId = attacker.id;
  stop.extraId = target.id;
  stop.x = target.x;
  stop.y = target.y;
  stop.value = ms;
  stop.value2 = target.state != EnemyState::Dead ? targetMs : 0.0f;
  stop.param = struck ? 0 : 1;  // held, not hurt: it must not flash as a hit
  emit(stop);
}

void AbilitySystem::holdTarget(const Player &attacker, Enemy &target,
                               float ms) {
  assert(ms >= 0.0f);
  if (target.state == EnemyState::Dead)
    return;
  if (target.type == Arena::EnemyKind::Boss) {
    ms *= Arena::Tuning::HITSTOP_BOSS_TARGET_SCALE;
  }
  target.hitStopMs = std::max(target.hitStopMs, ms);

  GameEventPacket stop;
  stop.kind = GameEventKind::HitStop;
  stop.sourceId = attacker.id;
  stop.extraId = target.id;
  stop.x = target.x;
  stop.y = target.y;
  stop.value = 0.0f;
  stop.value2 = ms;
  emit(stop);
}

bool AbilitySystem::isArchetype(const Player& player,
                                Arena::Archetype role) const {
  const Arena::KitInfo* info = Arena::kitInfo(player.characterId);
  return info && Arena::combatArchetype(*info, player.resource) == role;
}

// Damage prevented (Arena::Tuning::PREVENTED_*): scores like healing, at
// PREVENTED_SHARE, for enemy damage a hero keeps off a crewmate (a fraction
// for yourself), and never more than PREVENTED_CAP_POINTS a window.
float AbilitySystem::creditPrevented(uint32_t preventerId, const Player& target,
                                     float amount, Prevent kind) {
  namespace T = Arena::Tuning;
  if (amount <= 0.0f || preventerId == 0) return 0.0f;
  Player* preventer = findPlayer(preventerId);
  if (!preventer || preventer->characterId == 0) return 0.0f;
  // A taunted enemy's hit lands on the taunter, but it is the crew it was
  // kept off: it scores as help, not as looking after yourself.
  const bool self = preventer->id == target.id && kind != Prevent::Taunt;
  Tally& t = tally[preventer->id];
  if (self) {
    t.preventedSelf += amount;
  } else {
    t.prevented[static_cast<int>(kind)] += amount;
  }
  float points = amount * SCORE_PER_HEAL * preventedShare *
                 (self ? T::PREVENTED_SELF_SHARE : 1.0f);
  if (timeMs >= preventer->preventWindowEndMs) {
    preventer->preventWindowPoints = 0.0f;
    preventer->preventWindowEndMs = timeMs + T::PREVENTED_CAP_WINDOW_MS;
  }
  const float room =
      std::max(0.0f, T::PREVENTED_CAP_POINTS - preventer->preventWindowPoints);
  if (points > room) {
    t.preventedCapped += points - room;
    points = room;
  }
  preventer->preventWindowPoints += points;
  preventer->scoreAccum += points;
  preventer->preventedPoints += points;
  t.preventedPoints += points;
  return points;
}

void AbilitySystem::creditDodge(const Player& target, float damage) {
  if (target.isDead() || damage <= 0.0f) return;
  const EffectInstance* haste =
      effectManager->getPlayerEffects(target.id).findEffect(EffectType::Haste);
  if (!haste || haste->sourceId == target.id) return;
  creditPrevented(haste->sourceId, target, damage, Prevent::Kite);
}

void AbilitySystem::creditCleanse(uint32_t healerId, uint32_t targetId,
                                  EffectType type, int stacks) {
  if (type != EffectType::Wound && type != EffectType::Poison) return;
  Player* target = findPlayer(targetId);
  if (!target || target->isDead()) return;
  const EffectInstance* effect =
      effectManager->getPlayerEffects(targetId).findEffect(type);
  if (!effect) return;
  // Only an enemy's: a hero's own Wound (Stitches' fuel, Suds' Frothy,
  // Patch Up) is the crew's business, and cleansing it scores nothing.
  // Hero and enemy ids can coincide; a match counts as a hero's.
  if (effect->sourceId == 0 || findPlayer(effect->sourceId)) return;
  const int removed =
      stacks < 0 ? effect->stacks : std::min<int>(stacks, effect->stacks);
  // What it would still have dealt: remaining time (never more than
  // CLEANSE_HORIZON_MS) times the tick damage of the stacks removed.
  const float tickDamage = EffectRegistry::get(type).baseIntensity;
  const float left =
      std::clamp(effect->remainingDuration, 0.0f,
                 std::min(EffectRegistry::get(type).baseDuration,
                          Arena::Tuning::CLEANSE_HORIZON_MS));
  // Each stretch of a debuff's life is credited once: a refresh or a second
  // cleanse inside a window already credited only scores the stacks or the
  // time not yet counted.
  CleanseCredit& done =
      cleanseCredited[(static_cast<uint64_t>(targetId) << 8) |
                      static_cast<uint8_t>(type)];
  const float end = timeMs + left;
  const float overlap =
      std::max(0.0f, std::min(end, done.untilMs) - timeMs);
  const float fresh = left - overlap;
  const int extra = std::max(0, removed - done.stacks);
  float value = tickDamage * (removed * fresh + extra * overlap) / 1000.0f;
  done.untilMs = std::max(done.untilMs, end);
  done.stacks = removed;
  // And never more than the health it could have taken.
  value = std::min(value, std::max(0.0f, target->health));
  creditPrevented(healerId, *target, value, Prevent::Cleanse);
}

// Health taken by damagePlayer, by cause, for ArenaSim's ledger.
void AbilitySystem::recordLoss(const Player& player, float lost,
                               uint32_t sourceEnemyId, uint32_t flags) {
  using HealthLedger::Cause;
  if (lost <= 0.0f || !HealthLedger::sink()) return;
  HealthLedger::Entry entry;
  entry.playerId = player.id;
  entry.amount = lost;
  entry.sourceId = sourceEnemyId;
  entry.dangerId = HealthLedger::dangerSlot();
  const Enemy* source = findEnemy(sourceEnemyId);
  if (source) entry.detail = static_cast<int>(source->type);
  if (HealthLedger::overrideSlot()) {
    entry.cause = *HealthLedger::overrideSlot();
    if (HealthLedger::overrideDetail() >= 0) {
      entry.detail = HealthLedger::overrideDetail();
    }
  } else if (flags & DamageFlag::Shared) {
    entry.cause = Cause::Shared;
  } else if (sourceEnemyId == 0) {
    entry.cause = (flags & DamageFlag::Proc) ? Cause::Shared : Cause::Other;
  } else if (!source || source->state == EnemyState::Dead) {
    entry.cause = Cause::EnemyHitOrphan;
  } else if (flags & DamageFlag::Dot) {
    entry.cause = Cause::EnemyHazard;
  } else {
    entry.cause = Cause::EnemyHit;
  }
  HealthLedger::record(entry);
}

float AbilitySystem::damagePlayer(Player& player, float amount,
                                  uint32_t sourceEnemyId, uint32_t flags) {
  if (player.trainingDummy && !player.drillPatient) return 0.0f;
  if (player.isDead() || player.godMode || amount <= 0.0f) return 0.0f;

  float damage = amount;
  Kit* kit = kitFor(player);
  Ledger& victim = ledger[player.id];
  victim.rawIn += amount;
  // A Weakened enemy's blow came in already softened (EnemySystem notes
  // it when the blow or shot is made): what Weakened took off counts as
  // damage that came at the hero, kept off by whoever put it on. Read once:
  // a guard that passes the hit on does not count it again.
  if (pendingHit.enemyId != 0 && pendingHit.enemyId == sourceEnemyId &&
      pendingHit.weakFactor > 0.0f && !(flags & DamageFlag::Dot)) {
    const float cut = amount * pendingHit.weakFactor;
    victim.rawIn += cut;
    noteMitigation(player.id, pendingHit.weakBy, pendingHit.weakSlot,
                   MIT_WEAKENED, cut);
  }
  pendingHit = HitNote{};
  // Every change below is booked: what took damage off (mitigation, to
  // whoever's it was) and what added to it (ampOnMe), so the ledger
  // balances to the health lost.
  auto book = [&](float before, float after, uint32_t giver, int slot,
                  int kind) {
    if (after < before) {
      noteMitigation(player.id, giver, slot, kind, before - after);
    } else if (after > before) {
      victim.ampOnMe += after - before;
    }
  };
  if (kit && !(flags & DamageFlag::Dot)) {
    const float before = damage;
    guardNote = -1;  // the kit names the button that saved it, if one did
    damage = kit->onTakeDamage(*this, player, damage, sourceEnemyId);
    victim.selfPrevented += std::max(0.0f, before - damage);
    book(before, damage, player.id, guardNote >= 0 ? guardNote : Ledger::OTHER,
         MIT_KIT);
  }
  // Valthor's domain, his or handed to a Regent.
  float sheltered = 0.0f;
  if (player.shelterMs > 0.0f) {
    const float before = damage;
    damage *= player.shelterTaken;
    sheltered = before - damage;
    if (player.shelterBy == player.id) victim.selfPrevented += sheltered;
    book(before, damage, player.shelterBy, player.shelterSlot, MIT_KIT);
  }
  // Defender plate (MPLUS_SPIKE.md): only a Defender can stand in a pack.
  // Valthor has none: his domain is what protects him.
  if ((flags & DamageFlag::Melee) &&
      player.characterId != Arena::CharacterId::Valthor &&
      isArchetype(player, Arena::Archetype::Defender)) {
    victim.selfPrevented += damage * (1.0f - Arena::Tuning::DEFENDER_PLATE);
    const float before = damage;
    damage *= Arena::Tuning::DEFENDER_PLATE;
    book(before, damage, player.id, Ledger::OTHER, MIT_PLATE);
  }
  if (damage > 0.0f && player.intangibleMs > 0.0f) {
    noteMitigation(player.id, player.id, Ledger::OTHER, MIT_DODGE, damage);
  }
  if (damage <= 0.0f || player.intangibleMs > 0.0f) return 0.0f;

  // Damage prevented: only an enemy's damage counts. `helped` is what other
  // heroes kept off this hit (for a save), `helper` who kept off the most.
  const bool fromEnemy =
      sourceEnemyId != 0 && !(flags & (DamageFlag::Shared | DamageFlag::Proc));
  float helped = 0.0f, helperBest = 0.0f;
  uint32_t helper = 0;
  auto credit = [&](uint32_t by, float amount, Prevent kind) {
    if (!fromEnemy || amount <= 0.0f || by == 0) return;
    creditPrevented(by, player, amount, kind);
    if (by == player.id || !findPlayer(by)) return;
    helped += amount;
    if (amount > helperBest) {
      helperBest = amount;
      helper = by;
    }
  };
  if (player.shelterBy != player.id)
    credit(player.shelterBy, sheltered, Prevent::Intercept);

  if (auto* enemy = findEnemy(sourceEnemyId);
      enemy && !(flags & DamageFlag::Dot)) {
    for (auto& [id, observer] : players) {
      if (observer.isDead()) continue;
      if (Kit* guard = kitFor(observer)) {
        const float before = damage;
        guardNote = -1;
        damage = guard->onAllyAttacked(*this, observer, player, *enemy, damage);
        const int guardSlot = guardNote >= 0 ? guardNote : Ledger::OTHER;
        if (observer.id != player.id && before > damage) {
          ledger[observer.id].prevented[guardSlot] += before - damage;
        }
        book(before, damage, observer.id, guardSlot, MIT_GUARD);
        if (observer.id != player.id && damage < before) {
          credit(observer.id, before - std::max(0.0f, damage),
                 Prevent::Intercept);
        }
      }
    }
  }
  if (damage <= 0.0f) return 0.0f;

  // What Guard, Fortified and a shield keep off (Retribution).
  float prevented = 0.0f;
  const ActiveEffects& fxOnMe = effectManager->getPlayerEffects(player.id);
  const int fortified = fxOnMe.getStacks(EffectType::Fortified);
  // Who put the Guard and Fortified on (read before a Guard is spent).
  const EffectInstance* guardFx = fxOnMe.findEffect(EffectType::Guard);
  const uint32_t guardBy = guardFx ? guardFx->creditId : 0;
  const int guardBySlot = guardFx ? guardFx->creditSlot : -1;
  const EffectInstance* fortFx = fxOnMe.findEffect(EffectType::Fortified);
  const uint32_t fortBy = fortFx ? fortFx->creditId : 0;
  const int fortBySlot = fortFx ? fortFx->creditSlot : -1;
  // Vulnerable and Fortified add up into one multiplier: Vulnerable's part
  // is what it adds over none, Fortified's what it takes off that.
  const float vulnerable =
      fxOnMe.getStacks(EffectType::Vulnerable) *
      EffectRegistry::get(EffectType::Vulnerable).baseIntensity;
  const float fortCut =
      fortified * EffectRegistry::get(EffectType::Fortified).baseIntensity;
  auto bookTakenMultiplier = [&](float base) {
    const float withVulnerable = base * std::max(0.0f, 1.0f + vulnerable);
    const float withBoth = base * std::max(0.0f, 1.0f + vulnerable - fortCut);
    victim.ampOnMe += withVulnerable - base;
    noteMitigation(player.id, fortBy, fortBySlot, MIT_FORTIFIED,
                   withVulnerable - withBoth);
  };
  if (flags & DamageFlag::Dot) {
    bookTakenMultiplier(damage);
    damage *= effectManager->calculateModifiers(player.id, false)
                  .damageTakenMultiplier;
  } else {
    float raw = damage;
    auto consumed = effectManager->consumeOnDamage(player.id, false, damage);
    if (consumed.guardPrevented > 0.0f) {
      notifyGuardLost(false, player.id, player.x, player.y,
                      consumed.guardPrevented);
      credit(consumed.guardSourceId, consumed.guardPrevented, Prevent::Guard);
    }
    prevented += consumed.guardPrevented;
    noteMitigation(player.id, guardBy, guardBySlot, MIT_GUARD_FX,
                   consumed.guardPrevented);
    victim.ampOnMe += consumed.exposeAdded;
    bookTakenMultiplier(raw - consumed.guardPrevented + consumed.exposeAdded);
    if (fortified > 0) {
      const float soaked =
          (raw - consumed.guardPrevented) * std::min(0.9f, fortCut);
      prevented += soaked;
      if (const EffectInstance* fort =
              effectManager->getPlayerEffects(player.id).findEffect(
                  EffectType::Fortified)) {
        credit(fort->sourceId, soaked, Prevent::Fortified);
      }
    }
  }

  Enemy* source = findEnemy(sourceEnemyId);
  // A Winded enemy (poise) hits softer: kept off by everyone who filled
  // its poise, in their shares.
  if (source && source->winded() && !(flags & DamageFlag::Dot)) {
    const float cut = damage * (1.0f - Arena::Tuning::WINDED_DAMAGE);
    float filled = 0.0f;
    for (const Enemy::PoiseShare& share : source->poiseBy) {
      filled += share.amount;
    }
    if (filled > 0.0f) {
      for (const Enemy::PoiseShare& share : source->poiseBy) {
        noteMitigation(player.id, share.playerId, share.slot, MIT_WINDED,
                       cut * share.amount / filled);
      }
    } else {
      noteMitigation(player.id, 0, Ledger::OTHER, MIT_WINDED, cut);
    }
    damage *= Arena::Tuning::WINDED_DAMAGE;
  }
  {
    const float before = damage;
    damage = Infusions::onPlayerDamaged(*this, player, damage, source, flags);
    book(before, damage, player.id, Ledger::OTHER, MIT_INFUSION);
  }
  damage = shareDamage(false, player.id, damage);
  for (const auto& [by, taken] : lastShares) credit(by, taken, Prevent::Share);
  if (damage <= 0.0f) return 0.0f;

  float total = damage;
  // Taunt: this enemy is held on this hero by their own taunt, so the hit
  // is one the crew didn't take.
  if (fromEnemy && source && source->tauntedBy == player.id &&
      source->tauntMs > 0.0f) {
    creditPrevented(player.id, player, total, Prevent::Taunt);
  }
  if (source) crewDamageByKind[static_cast<int>(source->type)] += total;
  if (player.shield > 0.0f) {
    float absorbed = std::min(player.shield, damage);
    // Each giver's part of the shield takes its share of the blow.
    float parts = 0.0f;
    for (const Player::ShieldPart& part : player.shieldParts) {
      parts += part.amount;
    }
    if (parts > 0.0f) {
      for (Player::ShieldPart& part : player.shieldParts) {
        const float share = absorbed * part.amount / parts;
        noteMitigation(player.id, part.by ? part.by : player.id,
                       part.by ? part.slot : Ledger::OTHER, MIT_SHIELD, share);
        if (part.by != 0 && part.by != player.id) {
          ledger[part.by].prevented[part.slot >= 0 && part.slot < Ledger::N
                                        ? part.slot
                                        : Ledger::OTHER] += share;
        } else {
          victim.selfPrevented += share;
        }
        part.amount = std::max(0.0f, part.amount * (1.0f - absorbed / parts));
      }
    } else {
      noteMitigation(player.id, player.id, Ledger::OTHER, MIT_SHIELD, absorbed);
      victim.selfPrevented += absorbed;
    }
    player.shield -= absorbed;
    damage -= absorbed;
    prevented += absorbed;
    victim.shieldedOnMe += absorbed;
    credit(player.shieldBy ? player.shieldBy : player.id, absorbed,
           Prevent::Shield);
    if (player.shield <= 0.0f) {
      player.shieldMs = 0.0f;
      player.shieldParts.clear();
    }
  }
  if (prevented > 0.0f) Infusions::onDamagePrevented(player, prevented);
  // A save: this enemy hit leaves them standing, but without the crew's
  // help (prevention on this hit, another hero's healing just before) it
  // would have downed them.
  // Rare on purpose: only a hit that leaves them under SAVE_BELOW_FRACTION
  // of their health counts, so topping up a bar is not a save.
  if (fromEnemy && savePoints > 0 && player.health - damage > 0.0f &&
      player.health - damage <
          player.maxHealth * Arena::Tuning::SAVE_BELOW_FRACTION &&
      timeMs >= player.saveCooldownUntilMs) {
    float healed = 0.0f;
    if (timeMs < player.recentAllyHealUntilMs) healed = player.recentAllyHeal;
    if (player.health - damage - helped - healed <= 0.0f) {
      const uint32_t saver =
          healed > helperBest ? player.recentAllyHealBy : helper;
      if (Player* by = findPlayer(saver); by && by->id != player.id) {
        const float points = static_cast<float>(savePoints);
        by->scoreAccum += points;
        by->preventedPoints += points;
        by->saves++;
        tally[by->id].saves++;
        tally[by->id].preventedPoints += points;
        player.saveCooldownUntilMs = timeMs + Arena::Tuning::SAVE_COOLDOWN_MS;
        emitRoleMoment(RoleMoment::Save, *by, player.id, 0.0f, 0.0f);
      }
    }
  }
  const float healthBefore = player.health;
  player.health -= damage;
  recordLoss(player, healthBefore - std::max(0.0f, player.health),
             sourceEnemyId, flags);

  GameEventPacket number;
  number.kind = GameEventKind::Damage;
  number.sourceId = player.id;
  number.sourceIsEnemy = false;
  number.x = player.x;
  number.y = player.y;
  number.value = total;
  number.param = 2;
  if (flags & DamageFlag::Dot) number.param |= 4;
  emit(number);
  logHeroDamage(player, total, sourceEnemyId, flags);

  if (player.health <= 0.0f) {
    if ((kit && kit->onLethal(*this, player)) || savedByCrew(player)) {
      player.health = std::max(player.health, 1.0f);
    } else {
      player.health = 0.0f;
      player.deathSeen = true;
    }
  }
  // Into the ledger: health lost, past the last of it, or kept by a save.
  const float lost = std::max(0.0f, healthBefore - player.health);
  victim.taken += lost;
  if (player.isDead() || player.health <= 0.0f) {
    victim.overkill += damage - lost;
  } else {
    noteMitigation(player.id, player.id, Ledger::OTHER, MIT_CHEAT_DEATH,
                   damage - lost);
  }
  return total;
}

float AbilitySystem::shareDamage(bool isEnemy, uint32_t targetId,
                                 float damage) {
  if (sharingDamage || damage <= 0.0f) return damage;
  sharingDamage = true;
  std::vector<uint32_t> ids;
  ids.reserve(players.size());
  for (const auto& [id, p] : players) {
    if (p.isAlive() && p.characterId != 0 && (isEnemy || id != targetId)) {
      ids.push_back(id);
    }
  }
  lastShares.clear();
  for (uint32_t id : ids) {
    Player* sharer = findPlayer(id);
    if (!sharer) continue;
    if (Kit* kit = kitFor(*sharer)) {
      const float before = damage;
      guardNote = -1;
      damage = kit->onCreatureDamaged(*this, *sharer, isEnemy, targetId, damage);
      if (!isEnemy && before > damage) {
        ledger[id].prevented[guardNote >= 0 ? guardNote : Ledger::OTHER] +=
            before - damage;
        noteMitigation(targetId, id, guardNote >= 0 ? guardNote : Ledger::OTHER,
                       MIT_SHARED, before - damage);
        lastShares.emplace_back(id, before - std::max(0.0f, damage));
      }
    }
  }
  sharingDamage = false;
  return damage;
}

float AbilitySystem::healPlayer(uint32_t healerId, Player& target, float amount,
                                bool allowEcho, bool isEcho) {
  if ((!playerHealingEnabled && healerId != 0) || target.isDead() ||
      amount <= 0.0f) return 0.0f;
  // A hero's heal splashes onto any Warden's prisoner near the one healed
  // and frees it (issue #108), even at full health. Pickups don't count.
  if (healerId != 0 && enemies && findPlayer(healerId)) {
    enemies->freePrisonersNear(target.x, target.y,
                               Arena::Tuning::PRISONER_FREE_REACH, healerId);
  }
  Ledger* healerLedger =
      healerId != 0 && findPlayer(healerId) ? &ledger[healerId] : nullptr;
  const int healSlot = ledgerSlot(healerId);
  if (target.healAbsorb > 0.0f) {
    const float eaten = std::min(target.healAbsorb, amount);
    target.healAbsorb -= eaten;
    amount -= eaten;
    if (healerLedger) healerLedger->healEaten[healSlot] += eaten;
    if (amount <= 0.0f) return 0.0f;
  }
  float applied = std::min(target.maxHealth - target.health, amount);
  target.health += applied;
  if (healerLedger) {
    healerLedger->heal[healSlot] += applied;
    healerLedger->overheal[healSlot] += amount - applied;
  }

  if (applied >= 0.5f) {
    GameEventPacket number;
    number.kind = GameEventKind::Heal;
    number.sourceId = target.id;
    number.x = target.x;
    number.y = target.y;
    number.value = applied;
    number.extraId = healerId;
    number.param = isEcho ? 1 : 0;
    emit(number);
  }

  Player* healer = findPlayer(healerId);
  if (healer && enemies && applied > 0.0f) {
    enemies->addHealThreat(healer->id, target.id,
                           applied * threatMultiplier(*healer));
  }
  if (healer && healer->id != target.id && applied > 0.0f) {
    // For saves: healing from crewmates in the last SAVE_WINDOW_MS.
    if (timeMs >= target.recentAllyHealUntilMs) target.recentAllyHeal = 0.0f;
    target.recentAllyHeal += applied;
    target.recentAllyHealBy = healer->id;
    target.recentAllyHealUntilMs = timeMs + Arena::Tuning::SAVE_WINDOW_MS;
  }
  if (healer) {
    Tally& t = tally[healer->id];
    (healer->id == target.id ? t.selfHealing : t.healingGiven) += applied;
    // Healing someone else is worth more than topping yourself up.
    float rate = healer->id == target.id ? SCORE_PER_HEAL * 0.3f : SCORE_PER_HEAL;
    healer->scoreAccum += applied * rate;
    if (allowEcho) {
      if (Kit* kit = kitFor(*healer)) {
        kit->onHealDone(*this, *healer, target, amount);
      }
    }
    if (!isEcho && healer->id != target.id) {
      Infusions::onHealDone(*this, *healer, target, amount);
    }
  }
  if (allowEcho && applied > 0.0f) {
    for (auto& [id, observer] : players) {
      if (observer.isDead()) continue;
      if (Kit* kit = kitFor(observer))
        kit->onAllyHealed(*this, observer, target, applied);
    }
  }
  // A Winger's heal on someone standing in a Hex totem's field burns the
  // totem out (#126). After the heal's own hooks, so a Purifier talent
  // that turned the hex debuff on the healed ally has its say first.
  if (healerId != 0 && healer && enemies && isArchetype(*healer, Arena::Archetype::Winger)) {
    enemies->cleanseHexAt(target.x, target.y, healerId);
  }
  return applied;
}

void AbilitySystem::applyToEnemy(Enemy& enemy, EffectType type, int stacks,
                                 uint32_t sourceId, float durationMs) {
  if (enemy.state == EnemyState::Dead || stacks <= 0) return;
  const EffectDefinition& def = EffectRegistry::get(type);
  float duration = durationMs >= 0.0f ? durationMs : def.baseDuration;

  if (enemy.isPrisoner()) return;
  // Instance anchors (INSTANCE_0.md) are immune to crowd control: stuns,
  // roots, grabs, confusion, silences. Slows and damage effects still land.
  if (enemy.ccImmune &&
      (type == EffectType::Stunned || type == EffectType::Snared ||
       type == EffectType::Grappled || type == EffectType::Confused ||
       type == EffectType::Silenced || type == EffectType::Berserk)) {
    return;
  }
  // A Warden with prisoners passes every debuff down a chain onto one of
  // them (issue #108): a tether shows where it went.
  if (enemy.type == Arena::EnemyKind::VenoxaridWarden &&
      def.category == EffectCategory::Debuff) {
    std::vector<Enemy*> chained = enemies->chainedPrisoners(enemy.id);
    if (!chained.empty()) {
      Enemy& prisoner = *chained[static_cast<size_t>(
          random01() * static_cast<float>(chained.size())) % chained.size()];
      effectManager->applyEffect(prisoner.id, type,
                                 static_cast<uint8_t>(std::min(stacks, 255)),
                                 duration, sourceId, enemies->getEnemies());
      GameEventPacket chain;
      chain.kind = GameEventKind::Tether;
      chain.x = enemy.x;
      chain.y = enemy.y;
      chain.x2 = prisoner.x;
      chain.y2 = prisoner.y;
      chain.value2 = 300.0f;
      chain.param2 = static_cast<uint8_t>(VfxTheme::Poison);
      emit(chain);
      return;
    }
  }

  // The Diver (issue #107) takes only what catches it: a stun, snare,
  // slow or grab (EnemySystem kills it next tick). Nothing else sticks.
  if (enemy.type == Arena::EnemyKind::VenoxaridDiver &&
      type != EffectType::Stunned && type != EffectType::Snared &&
      type != EffectType::Slow && type != EffectType::Grappled) {
    return;
  }

  // A planted Hex totem is a fixture (#126): nothing grabs, lifts or
  // confuses it.
  if (enemy.type == Arena::EnemyKind::VenoxaridHexTotem && enemy.hexPlanted &&
      (type == EffectType::Grappled || type == EffectType::Confused)) {
    return;
  }

  // The boss cannot be turned on its own brood and shrugs off most control.
  if (enemy.type == Arena::EnemyKind::Boss) {
    if (type == EffectType::Confused || type == EffectType::Grappled) return;
    if (type == EffectType::Stunned || type == EffectType::Snared) {
      duration *= 0.3f;
    }
  }

  bool had = effectManager->getEnemyEffects(enemy.id).hasEffect(type);
  effectManager->applyEffect(enemy.id, type,
                             static_cast<uint8_t>(std::min(stacks, 255)),
                             duration, sourceId, enemies->getEnemies());
  bool has = effectManager->getEnemyEffects(enemy.id).hasEffect(type);

  if (has && !had && isControlEffect(type) && type != EffectType::Slow) {
    fxEffectText(enemy.x, enemy.y - enemy.radius * 2.0f, type, sourceId, 0);
  }
  if (has && isHardCrowdControl(type)) {
    if (Player* source = findPlayer(sourceId)) {
      Infusions::onHardCrowdControl(*this, *source, enemy);
    }
  }
  if (has && (isHardCrowdControl(type) || type == EffectType::Grappled)) {
    noteSetup(sourceId, enemy);
  }
  if (has && !had && type == EffectType::Grappled) {
    // A grab is a displacement for the grabber's talents (Setup, Gather).
    if (Player* grabber = findPlayer(sourceId)) {
      Infusions::onDisplaced(*this, *grabber, enemy);
    }
  }
  if (has && def.category == EffectCategory::Debuff) {
    Infusions::onEnemyDebuffed(*this, enemy, type, stacks, sourceId,
                               durationMs);
  }
}

void AbilitySystem::applyToPlayer(Player& player, EffectType type, int stacks,
                                  uint32_t sourceId, float durationMs,
                                  bool refresh) {
  if (player.isDead() || stacks <= 0) return;
  const EffectDefinition& def = EffectRegistry::get(type);
  if (def.category == EffectCategory::Debuff) {
    if (player.godMode || player.intangibleMs > 0.0f) return;
    if (isControlEffect(type) && Infusions::blocksCrowdControl(player)) return;
    if (isControlEffect(type) && player.shelterMs > 0.0f) return;
  }
  float duration = durationMs >= 0.0f ? durationMs : def.baseDuration;

  int heldBefore = effectManager->getPlayerEffects(player.id).getStacks(type);
  bool had = effectManager->getPlayerEffects(player.id).hasEffect(type);
  effectManager->applyEffect(player.id, type,
                             static_cast<uint8_t>(std::min(stacks, 255)),
                             duration, sourceId, players, refresh);
  bool has = effectManager->getPlayerEffects(player.id).hasEffect(type);
  if (has) Infusions::onPlayerBuffed(*this, player, type, stacks, heldBefore);
  if (has && !had &&
      (isControlEffect(type) || type == EffectType::Berserk ||
       type == EffectType::Stealth)) {
    fxEffectText(player.x, player.y - 60.0f, type, sourceId, player.id);
  }
}

// ---------------------------------------------------------------------------
// Effect verbs
// ---------------------------------------------------------------------------

namespace {
float entityX(AbilitySystem& sys, uint32_t id, bool isEnemy, float* y) {
  if (isEnemy) {
    if (Enemy* e = sys.findEnemy(id)) {
      *y = e->y;
      return e->x;
    }
  } else if (Player* p = sys.findPlayer(id)) {
    *y = p->y;
    return p->x;
  }
  *y = 0.0f;
  return 0.0f;
}
}  // namespace

int AbilitySystem::amplifyEffect(uint32_t targetId, bool isEnemy,
                                 EffectType type, float factor) {
  ActiveEffects& fx = effectManager->mutableEffects(targetId, isEnemy);
  EffectInstance* effect = fx.findEffect(type);
  if (!effect) return 0;
  const EffectDefinition& def = EffectRegistry::get(type);
  int before = effect->stacks;
  int after = static_cast<int>(std::ceil(before * factor));
  if (def.maxStacks > 0) after = std::min<int>(after, def.maxStacks);
  after = std::min(after, 255);
  effect->stacks = static_cast<uint8_t>(after);
  effect->remainingDuration = std::max(effect->remainingDuration,
                                       def.baseDuration);
  if (!isEnemy) {
    HealthLedger::recordStacks({targetId, static_cast<int>(type), 0,
                                after - before, "amplified"});
  }
  float y = 0.0f;
  float x = entityX(*this, targetId, isEnemy, &y);
  fxEffectVerb(EffectVerb::Amplify, type, targetId, isEnemy, x, y,
               static_cast<float>(before), static_cast<float>(after));
  return after - before;
}

int AbilitySystem::spreadEffect(Enemy& from, EffectType type, float radius,
                                float fraction) {
  const EffectInstance* effect =
      effectManager->getEnemyEffects(from.id).findEffect(type);
  if (!effect) return 0;
  int give = std::max(1, static_cast<int>(effect->stacks * fraction));
  uint32_t sourceId = effect->sourceId;
  uint32_t fromId = from.id;
  float fx = from.x, fy = from.y;
  int reached = 0;
  enemiesInCircle(fx, fy, radius, [&](Enemy& other) {
    if (other.id == fromId) return;
    int before = effectManager->getEnemyEffects(other.id).getStacks(type);
    applyToEnemy(other, type, give, sourceId);
    Enemy* still = findEnemy(other.id);
    if (!still) return;
    int after = effectManager->getEnemyEffects(other.id).getStacks(type);
    if (after <= before) return;  // immune, or already at the cap
    fxEffectVerb(EffectVerb::Spread, type, other.id, true, still->x,
                 still->y, static_cast<float>(before),
                 static_cast<float>(after), fromId, fx, fy);
    reached++;
  });
  return reached;
}

int AbilitySystem::spreadEffectToAllies(Player& from, EffectType type,
                                        float radius, float fraction) {
  const EffectInstance* effect =
      effectManager->getPlayerEffects(from.id).findEffect(type);
  if (!effect) return 0;
  int give = std::max(1, static_cast<int>(effect->stacks * fraction));
  int reached = 0;
  playersInCircle(from.x, from.y, radius, [&](Player& ally) {
    if (ally.id == from.id || ally.isDead()) return;
    int before = effectManager->getPlayerEffects(ally.id).getStacks(type);
    applyToPlayer(ally, type, give, from.id);
    int after = effectManager->getPlayerEffects(ally.id).getStacks(type);
    if (after <= before) return;
    fxEffectVerb(EffectVerb::Spread, type, ally.id, false, ally.x, ally.y,
                 static_cast<float>(before), static_cast<float>(after),
                 from.id, from.x, from.y);
    reached++;
  });
  return reached;
}

int AbilitySystem::detonateEffect(uint32_t attackerId, Enemy& on,
                                  EffectType type, float damagePerStack) {
  ActiveEffects& fx = effectManager->mutableEffects(on.id, true);
  const EffectInstance* effect = fx.findEffect(type);
  if (!effect) return 0;
  int stacks = effect->stacks;
  fx.removeEffect(type);
  float radius = 60.0f + std::min(stacks, 40) * 5.0f;
  float damage = stacks * damagePerStack;
  float x = on.x, y = on.y;
  uint32_t onId = on.id;
  fxEffectVerb(EffectVerb::Detonate, type, onId, true, x, y,
               static_cast<float>(stacks), radius);
  enemiesInCircle(x, y, radius, [&](Enemy& enemy) {
    // The carrier takes the full blast, the crowd a little less.
    float scale = enemy.id == onId ? 1.0f : 0.7f;
    damageEnemy(attackerId, enemy, damage * scale, DamageFlag::Explosion);
  });
  return stacks;
}

namespace {
// Flip every effect of one category that has a mirror into that mirror.
int flipEffects(AbilitySystem& sys, EffectManager& manager, uint32_t sourceId,
                uint32_t targetId, bool isEnemy, EffectCategory from,
                EffectVerb verb, bool allowDamage = true) {
  struct Flip {
    EffectType was, becomes;
    int stacks;
  };
  std::vector<Flip> flips;
  // Doomed: debuffs cannot be purified. Anchored: buffs cannot be
  // corrupted (specs/effects_system.md).
  const ActiveEffects& held = manager.mutableEffects(targetId, isEnemy);
  if (held.hasEffect(from == EffectCategory::Debuff ? EffectType::Doomed
                                                    : EffectType::Anchored)) {
    return 0;
  }
  for (const EffectInstance& effect :
       manager.mutableEffects(targetId, isEnemy).effects) {
    const EffectDefinition& def = EffectRegistry::get(effect.type);
    if (def.category != from || !def.hasOpposite) continue;
    EffectType mirror = def.oppositeEffect;
    if (EffectRegistry::getCategory(mirror) == from) continue;
    flips.push_back({effect.type, mirror, effect.stacks});
  }
  int flipped = 0;
  for (const Flip& flip : flips) {
    if (!isEnemy && from == EffectCategory::Debuff) {
      sys.creditCleanse(sourceId, targetId, flip.was);
    }
    manager.removeEffect(targetId, isEnemy, flip.was);
    float x = 0.0f, y = 0.0f;
    int after = 0;
    if (isEnemy) {
      if (!allowDamage && (flip.becomes == EffectType::Wound ||
                           flip.becomes == EffectType::Poison)) {
        continue;
      }
      Enemy* enemy = sys.findEnemy(targetId);
      if (!enemy) break;
      sys.applyToEnemy(*enemy, flip.becomes, flip.stacks, sourceId);
      x = enemy->x;
      y = enemy->y;
      after = manager.getEnemyEffects(targetId).getStacks(flip.becomes);
    } else {
      Player* player = sys.findPlayer(targetId);
      if (!player) break;
      sys.applyToPlayer(*player, flip.becomes, flip.stacks, sourceId);
      x = player->x;
      y = player->y;
      after = manager.getPlayerEffects(targetId).getStacks(flip.becomes);
      // A purify on a hero in a Hex totem's field turns the totem's field
      // into a buff zone (#126).
      if (verb == EffectVerb::Purify) {
        sys.enemySystem().purifyHexAt(x, y, sourceId);
      }
    }
    sys.fxEffectVerb(verb, flip.becomes, targetId, isEnemy, x, y,
                     static_cast<float>(flip.stacks),
                     static_cast<float>(after),
                     static_cast<uint32_t>(flip.was));
    flipped += flip.stacks;
  }
  return flipped;
}
}  // namespace

int AbilitySystem::corruptBuffs(uint32_t sourceId, uint32_t targetId,
                                bool isEnemy, bool allowDamage) {
  return flipEffects(*this, *effectManager, sourceId, targetId, isEnemy,
                     EffectCategory::Buff, EffectVerb::Corrupt, allowDamage);
}

int AbilitySystem::purifyDebuffs(uint32_t sourceId, uint32_t targetId,
                                 bool isEnemy) {
  return flipEffects(*this, *effectManager, sourceId, targetId, isEnemy,
                     EffectCategory::Debuff, EffectVerb::Purify);
}

void AbilitySystem::applyFrom(const Player& caster, Enemy& enemy,
                              EffectType type, int stacks) {
  int before = effectManager->getEnemyEffects(enemy.id).getStacks(type);
  applyToEnemy(enemy, type, stacks, caster.id);
  Enemy* still = findEnemy(enemy.id);
  if (!still) return;
  int after = effectManager->getEnemyEffects(enemy.id).getStacks(type);
  if (after == before) return;
  fxEffectVerb(EffectVerb::Apply, type, enemy.id, true, still->x, still->y,
               static_cast<float>(before), static_cast<float>(after),
               caster.id, caster.x, caster.y);
}

void AbilitySystem::applyFrom(const Player& caster, Player& ally,
                              EffectType type, int stacks) {
  int before = effectManager->getPlayerEffects(ally.id).getStacks(type);
  applyToPlayer(ally, type, stacks, caster.id);
  int after = effectManager->getPlayerEffects(ally.id).getStacks(type);
  if (after == before) return;
  fxEffectVerb(EffectVerb::Apply, type, ally.id, false, ally.x, ally.y,
               static_cast<float>(before), static_cast<float>(after),
               caster.id, caster.x, caster.y);
}

void AbilitySystem::grantShield(Player& player, float amount,
                                float durationMs) {
  if (player.isDead()) return;
  const float before = player.shield;
  player.shield = std::max(player.shield, amount);
  player.shieldMs = std::max(player.shieldMs, durationMs);
  player.shieldBy = acting.playerId;
  player.shieldSlot = acting.slot;
  creditShield(player, before);

  GameEventPacket bubble;
  bubble.kind = GameEventKind::ShieldBubble;
  bubble.sourceId = player.id;
  bubble.x = player.x;
  bubble.y = player.y;
  bubble.value = amount;
  bubble.value2 = durationMs;
  emit(bubble);
}

void AbilitySystem::notifyGuardLost(bool targetIsEnemy, uint32_t targetId,
                                    float x, float y, float prevented) {
  for (auto& [id, player] : players) {
    if (player.isDead()) continue;
    if (length(player.x - x, player.y - y) > KIT_HOOK_RANGE) continue;
    if (Kit* kit = kitFor(player)) {
      kit->onGuardLostNearby(*this, player, targetIsEnemy, targetId, prevented);
    }
  }
}

// ---------------------------------------------------------------------------
// Motion
// ---------------------------------------------------------------------------

void AbilitySystem::dashPlayer(Player& player, float dirX, float dirY,
                               float distance, float durationMs, bool ghost) {
  if (durationMs < 16.0f) durationMs = 16.0f;
  float speed = distance / (durationMs / 1000.0f);
  player.forcedVx = dirX * speed;
  player.forcedVy = dirY * speed;
  player.forcedMs = durationMs;
  player.forcedGhost = ghost;
  player.forcedBy = acting.playerId;
  float endX = player.x + dirX * distance;
  float endY = player.y + dirY * distance;
  clampToWorld(endX, endY);
  Infusions::onDash(*this, player, player.x, player.y, endX, endY);
}

void AbilitySystem::blinkPlayer(Player& player, float x, float y) {
  float fromX = player.x, fromY = player.y;
  clampToWorld(x, y);
  if (collision) {
    // A shut door is a wall to a blink (a leap over rock is fine, a door
    // is not): the hero lands just short of it, on the side they started.
    const float t = collision->closedDoorOnPath(
        fromX, fromY, x, y, Arena::Tuning::PLAYER_RADIUS);
    if (t < 1.0f) {
      const float len = std::hypot(x - fromX, y - fromY);
      const float stop = std::max(0.0f, t * len - 2.0f) / std::max(len, 0.001f);
      x = fromX + (x - fromX) * stop;
      y = fromY + (y - fromY) * stop;
    }
  }
  if (collision &&
      !collision->isPositionValid(x, y, Arena::Tuning::PLAYER_RADIUS)) {
    // Blocked destination: stay put rather than land inside a wall.
    return;
  }
  player.x = x;
  player.y = y;
  player.vx = 0.0f;
  player.vy = 0.0f;
  // One tick of forced motion tells the client not to predict over the jump.
  player.forcedVx = 0.0f;
  player.forcedVy = 0.0f;
  player.forcedMs = 50.0f;
  Infusions::onDash(*this, player, fromX, fromY, x, y);
}

void AbilitySystem::knockbackEnemy(Enemy& enemy, float fromX, float fromY,
                                   float distance) {
  float dx = enemy.x - fromX;
  float dy = enemy.y - fromY;
  float d = length(dx, dy);
  if (d < 0.001f) {
    dx = 1.0f;
    dy = 0.0f;
    d = 1.0f;
  }
  enemies->pushEnemy(enemy, dx / d, dy / d, distance, 170.0f);
  noteDisplaced(enemy);
}

void AbilitySystem::knockUpEnemy(Enemy& enemy, float durationMs) {
  assert(durationMs >= 0.0f);
  if (enemy.state == EnemyState::Dead) return;
  if (enemy.ccImmune) return;  // an instance anchor shrugs it off
  const Arena::EnemyKindDef& def = Arena::enemyDef(enemy.type);
  if (def.tier == Arena::EnemyTier::Brute) durationMs *= 0.6f;
  if (def.tier == Arena::EnemyTier::Boss) durationMs *= 0.25f;
  enemy.airMs = std::max(enemy.airMs, durationMs);
  noteDisplaced(enemy);
}

void AbilitySystem::tauntEnemy(uint32_t playerId, Enemy& enemy,
                               float durationMs) {
  assert(durationMs > 0.0f);
  if (!enemies || enemy.state == EnemyState::Dead) return;
  if (enemy.isPrisoner()) return;  // chained, it fights no one
  enemies->taunt(enemy.id, playerId, durationMs);
  noteSetup(playerId, enemy);
}

void AbilitySystem::pullEnemy(Enemy& enemy, float toX, float toY,
                              float maxDistance, float stopShort) {
  float dx = toX - enemy.x;
  float dy = toY - enemy.y;
  float d = length(dx, dy);
  float move = std::min(maxDistance, std::max(0.0f, d - stopShort));
  if (move <= 1.0f || d < 0.001f) return;
  enemies->pushEnemy(enemy, dx / d, dy / d, move, 240.0f);
  noteDisplaced(enemy);
}

// ---------------------------------------------------------------------------
// Poise (docs/design/ZEPHYR_KIT.md)
// ---------------------------------------------------------------------------

bool AbilitySystem::addPoise(uint32_t attackerId, Enemy& enemy, float amount,
                             bool store) {
  if (amount <= 0.0f || enemy.state == EnemyState::Dead) return false;
  if (enemy.isPrisoner() || Arena::isCivilian(enemy.type) ||
      enemy.type == Arena::EnemyKind::VenoxaridDiver) {
    return false;
  }
  enemy.poiseIdleMs = 0.0f;
  if (store && enemy.stormCellBy != 0) enemy.stormStored += 0.5f * amount;
  if (findPlayer(attackerId)) {
    const int slot = ledgerSlot(attackerId);
    const float filled =
        std::min(amount, std::max(0.0f, enemy.poiseMax() - enemy.poise));
    ledger[attackerId].poise[slot] += filled;
    bool found = false;
    for (Enemy::PoiseShare& share : enemy.poiseBy) {
      if (share.playerId == attackerId && share.slot == slot) {
        share.amount += filled;
        found = true;
      }
    }
    if (!found) enemy.poiseBy.push_back({attackerId, slot, filled});
  }
  enemy.poise += amount;
  if (enemy.poise < enemy.poiseMax()) return false;
  // Broken. What spills over is lost: it starts again from nothing.
  enemy.poise = 0.0f;
  enemy.poiseBy.clear();
  breakPoise(attackerId, enemy);
  return true;
}

void AbilitySystem::noteInterrupt(uint32_t byPlayerId, bool hard) {
  if (!findPlayer(byPlayerId)) return;
  Ledger& l = ledger[byPlayerId];
  (hard ? l.kicksHard : l.kicksSoft)[ledgerSlot(byPlayerId)]++;
}

void AbilitySystem::noteSoftInterrupt(const Enemy& enemy) {
  // The control that holds it now, strongest first.
  const ActiveEffects& fx = effectManager->getEnemyEffects(enemy.id);
  uint32_t by = 0;
  int slot = Ledger::OTHER;
  for (EffectType type : {EffectType::Stunned, EffectType::Grappled}) {
    const EffectInstance* e = fx.findEffect(type);
    if (!by && e && findPlayer(e->creditId)) {
      by = e->creditId;
      slot = e->creditSlot;
    }
  }
  if (!by && (enemy.airborne() || enemy.knockMs > 0.0f) &&
      findPlayer(enemy.movedBy)) {
    by = enemy.movedBy;
    slot = enemy.movedSlot;
  }
  if (!by) by = enemy.lastHitBy;
  if (!findPlayer(by)) return;
  ledger[by].kicksSoft[slot >= 0 && slot < Ledger::N ? slot : Ledger::OTHER]++;
}

void AbilitySystem::breakPoise(uint32_t attackerId, Enemy& enemy) {
  using namespace Arena::Tuning;
  breakTally[attackerId]++;
  Player* breaker = findPlayer(attackerId);
  if (breaker) ledger[attackerId].breaks[ledgerSlot(attackerId)]++;
  // What the break does is the break's, in the ledger and the metrics.
  const uint32_t breakCast = acting.playerId == attackerId
                                 ? acting.cast
                                 : (breaker ? breaker->playCast : 0u);
  ActingAs asBreak(
      acting, breaker ? Actor{attackerId, breakCast, Ledger::BREAK} : acting);
  // Broken again while still Off Balance from the last break: it shatters.
  const bool shatters = enemy.offBalanceMs > 0.0f;
  if (breaker) {
    enemy.brokenBy = attackerId;
    kitNote(attackerId, "breaks");
  }
  // Whatever it was casting stops, hard casts too.
  enemies->interrupt(enemy, attackerId);
  if (enemy.heavyPoise()) {
    // Too big to fall: its telegraphed blow is cancelled, and it is open.
    if (enemy.state == EnemyState::Attack) {
      enemy.state = EnemyState::Chase;
      enemy.windupMs = 0.0f;
      enemy.cooldownMs = std::max(enemy.cooldownMs, 500.0f);
    }
    enemy.offBalanceMs = std::max(enemy.offBalanceMs, OFF_BALANCE_HEAVY_MS);
    noteSetup(attackerId, enemy);
  } else {
    // Stunned (the windup drops, the Striker's opening is on) and Off
    // Balance for as long; Silenced once it gets up, so the caster cannot
    // simply start again.
    applyToEnemy(enemy, EffectType::Stunned, 1, attackerId,
                 POISE_BREAK_STUN_MS);
    enemy.offBalanceMs = std::max(enemy.offBalanceMs, POISE_BREAK_STUN_MS);
    const uint32_t enemyId = enemy.id;
    schedule(POISE_BREAK_STUN_MS, [this, enemyId, attackerId, breakCast]() {
      if (Enemy* e = findEnemy(enemyId)) {
        ActingAs asBreak(acting,
                         findPlayer(attackerId)
                             ? Actor{attackerId, breakCast, Ledger::BREAK}
                             : acting);
        applyToEnemy(*e, EffectType::Silenced, 1, attackerId,
                     POISE_BREAK_SILENCE_MS);
      }
    });
  }
  GameEventPacket broke;
  broke.kind = GameEventKind::PoiseBreak;
  broke.sourceId = enemy.id;
  broke.sourceIsEnemy = true;
  broke.extraId = attackerId;
  broke.x = enemy.x;
  broke.y = enemy.y;
  broke.param = enemy.heavyPoise() ? 1 : 0;
  emit(broke);
  if (shatters)
    shatter(attackerId, enemy);
}

void AbilitySystem::shatter(uint32_t attackerId, Enemy &enemy) {
  using namespace Arena::Tuning;
  // Called from breakPoise, under the break's ActingAs: the burst is the
  // break's in the ledger. It carries no poise, so it cannot chain.
  const float x = enemy.x, y = enemy.y;
  const uint32_t centreId = enemy.id;
  if (findPlayer(attackerId)) {
    kitNote(attackerId, "shatters");
    if (enemy.heavyPoise())
      kitNote(attackerId, "shatters_heavy");
  }
  GameEventPacket burst;
  burst.kind = GameEventKind::PoiseBreak;
  burst.sourceId = centreId;
  burst.sourceIsEnemy = true;
  burst.extraId = attackerId;
  burst.x = x;
  burst.y = y;
  burst.param = 2; // Shatter
  emit(burst);
  int splashed = 0;
  enemiesInCircle(x, y, SHATTER_RADIUS, [&](Enemy &hit) {
    if (hit.isPrisoner() || Arena::isCivilian(hit.type))
      return;
    const bool centre = hit.id == centreId;
    // Open first, so the Striker's next hit finds it open.
    hit.shatteredMs = std::max(hit.shatteredMs, SHATTER_OPENING_MS);
    hit.shatteredBy = attackerId;
    const float dealt = damageEnemy(
        attackerId, hit, centre ? SHATTER_DAMAGE : SHATTER_SPLASH_DAMAGE,
        DamageFlag::NoPoise | DamageFlag::Proc | DamageFlag::Explosion);
    if (findPlayer(attackerId)) {
      kitNote(attackerId, "shatter_damage", dealt);
      if (!centre)
        kitNote(attackerId, "shatter_splash_hits");
    }
    if (!centre)
      splashed++;
  });
  // A Shatter that caught fewer than two others: a stun-lock on a lone
  // mob, where a spread break would have done more (the pilot's call).
  if (splashed < 2 && findPlayer(attackerId)) {
    kitNote(attackerId, "shatters_lone");
  }
}

// ---------------------------------------------------------------------------
// Setup credit and plays (#120)
// ---------------------------------------------------------------------------

void AbilitySystem::noteDisplaced(Enemy& enemy) {
  if (acting.playerId == 0) return;
  enemy.movedBy = acting.playerId;
  enemy.movedSlot = acting.slot >= 0 ? acting.slot : Ledger::OTHER;
  uint32_t enemyId = enemy.id;
  noteSetup(acting.playerId, enemy);
  Player* actor = findPlayer(acting.playerId);
  Enemy* still = findEnemy(enemyId);
  if (actor && still) Infusions::onDisplaced(*this, *actor, *still);
}

void AbilitySystem::noteSetup(uint32_t playerId, Enemy& enemy) {
  if (enemy.state == EnemyState::Dead || enemy.isPrisoner()) return;
  Player* player = findPlayer(playerId);
  if (!player) return;
  const Arena::KitInfo* info = Arena::kitInfo(player->characterId);
  if (!info || info->archetype != Arena::Archetype::Playmaker) return;
  enemy.setupBy = playerId;
  enemy.setupUntilMs = timeMs + Arena::Tuning::SETUP_WINDOW_MS;
  const uint32_t cast =
      acting.playerId == playerId ? acting.cast : player->playCast;
  for (Play& play : plays) {
    if (play.playerId != playerId || play.cast != cast) continue;
    if (std::find(play.caught.begin(), play.caught.end(), enemy.id) ==
        play.caught.end()) {
      play.caught.push_back(enemy.id);
    }
    return;
  }
  Play play;
  play.playerId = playerId;
  play.cast = cast;
  play.endsMs = timeMs + Arena::Tuning::PLAY_WINDOW_MS;
  play.x = enemy.x;
  play.y = enemy.y;
  play.caught.push_back(enemy.id);
  plays.push_back(std::move(play));
}

void AbilitySystem::creditSetup(const Player& attacker, const Enemy& enemy,
                                float applied) {
  assert(applied >= 0.0f);
  for (Play& play : plays) {
    if (std::find(play.caught.begin(), play.caught.end(), enemy.id) !=
        play.caught.end()) {
      play.crewDamage += applied;
    }
  }
  if (enemy.setupBy == 0 || enemy.setupBy == attacker.id ||
      timeMs >= enemy.setupUntilMs) {
    return;
  }
  Player* setter = findPlayer(enemy.setupBy);
  if (!setter) return;
  const float points =
      applied * SCORE_PER_DAMAGE * Arena::Tuning::SETUP_CREDIT_SHARE;
  setter->scoreAccum += points;
  setter->setupPoints += points;
  tally[setter->id].setupDamage += applied;
}

float AbilitySystem::dealtTotal(uint32_t playerId) const {
  auto t = tally.find(playerId);
  if (t == tally.end()) return 0.0f;
  float sum = 0.0f;
  for (float d : t->second.damageDealt) sum += d;
  return sum;
}

void AbilitySystem::emitRoleMoment(uint8_t kind, const Player& hero,
                                   uint32_t allyId, float value,
                                   float value2) {
  GameEventPacket moment;
  moment.kind = GameEventKind::RoleMoment;
  moment.sourceId = hero.id;
  moment.extraId = allyId;
  moment.x = hero.x;
  moment.y = hero.y;
  moment.param = kind;
  moment.value = value;
  moment.value2 = value2;
  emit(moment);
  roleLog.note(kind, hero.id, value, value2);
  Logger::info("Role moment " + std::to_string(kind) + ": hero " +
               std::to_string(hero.id) + " ally " + std::to_string(allyId) +
               " value " + std::to_string(value) + " at " +
               std::to_string(timeMs / 1000.0f) + " s");
}

void AbilitySystem::updateRoleMoments(float dtMs) {
  using namespace Arena::Tuning;
  // Who the engaged enemies are on, and which packs are in the fight.
  int engaged = 0;
  std::unordered_map<uint32_t, int> on;
  std::unordered_set<int> packs;
  for (const auto& [id, e] : enemies->getEnemies()) {
    if (e.state == EnemyState::Dead || e.isPrisoner() ||
        Arena::isCivilian(e.type) || e.targetPlayerId == 0) {
      continue;
    }
    engaged++;
    on[e.targetPlayerId]++;
    if (e.pack >= 0) packs.insert(e.pack);
  }
  // Members of those packs not engaged yet: the pull is not done.
  int waiting = 0;
  for (const auto& [id, e] : enemies->getEnemies()) {
    if (e.state != EnemyState::Dead && e.targetPlayerId == 0 && e.pack >= 0 &&
        packs.count(e.pack) != 0) {
      waiting++;
    }
  }
  if (engaged == 0) {
    fight.quietMs += dtMs;
    if (fight.quietMs >= ROLE_QUIET_MS) fight.on = false;
    return;
  }
  fight.quietMs = 0.0f;
  if (!fight.on) {
    fight = Fight{};
    fight.on = true;
    fight.startMs = timeMs;
    for (const auto& [id, p] : players) fight.dealtAtStart[id] = dealtTotal(id);
  }
  const float into = timeMs - fight.startMs;
  auto archetypeOf = [](const Player& p) {
    const Arena::KitInfo* kit = Arena::kitInfo(p.characterId);
    return kit ? kit->archetype : Arena::Archetype::Playmaker;
  };
  // The clean pull: every enemy of the packs pulled on one Defender, early.
  if (!fight.pullDone && into <= ROLE_PULL_WINDOW_MS && waiting == 0) {
    for (const auto& [id, n] : on) {
      if (n != engaged || n < ROLE_PULL_MIN) continue;
      const Player* tank = findPlayer(id);
      if (!tank || !tank->isAlive() ||
          archetypeOf(*tank) != Arena::Archetype::Defender) {
        continue;
      }
      fight.pullDone = true;
      emitRoleMoment(RoleMoment::Pull, *tank, 0, static_cast<float>(n),
                     into / 1000.0f);
    }
  }
  // The opening burst: the crew's most damage in the window, a Striker's.
  if (!fight.burstDone && into >= ROLE_BURST_WINDOW_MS) {
    fight.burstDone = true;
    const Player* best = nullptr;
    float bestDealt = 0.0f;
    for (const auto& [id, p] : players) {
      if (p.characterId == 0) continue;
      auto at = fight.dealtAtStart.find(id);
      const float dealt =
          dealtTotal(id) - (at != fight.dealtAtStart.end() ? at->second : 0.0f);
      if (dealt > bestDealt) {
        bestDealt = dealt;
        best = &p;
      }
    }
    if (best && bestDealt >= ROLE_BURST_MIN &&
        archetypeOf(*best) == Arena::Archetype::Striker) {
      emitRoleMoment(RoleMoment::Burst, *best, 0, bestDealt, 0.0f);
    }
  }
}

void AbilitySystem::updatePlays() {
  for (size_t i = 0; i < plays.size();) {
    if (plays[i].endsMs > timeMs) {
      i++;
      continue;
    }
    Play play = std::move(plays[i]);
    plays[i] = std::move(plays.back());
    plays.pop_back();
    const int caught = static_cast<int>(play.caught.size());
    if (caught < Arena::Tuning::PLAY_MIN_CAUGHT) continue;
    Player* player = findPlayer(play.playerId);
    if (!player) continue;
    player->playsMade++;
    Tally& t = tally[player->id];
    t.plays++;
    t.playCaught += caught;
    GameEventPacket made;
    made.kind = GameEventKind::PlayMade;
    made.sourceId = player->id;
    made.extraId = player->characterId;
    made.x = play.x;
    made.y = play.y;
    made.value = play.crewDamage;
    made.param = static_cast<uint8_t>(std::min(caught, 255));
    made.param2 = static_cast<uint8_t>(std::min(play.kills, 255));
    emit(made);
    roleLog.note(RoleMoment::Play, player->id);
  }
}

void AbilitySystem::clampToWorld(float& x, float& y) const {
  float halfWidth = worldWidth / 2.0f;
  float halfHeight = worldHeight / 2.0f;
  if (halfWidth <= 0.0f || halfHeight <= 0.0f) return;
  float norm = std::abs(x) / halfWidth + std::abs(y) / halfHeight;
  if (norm > 1.0f) {
    x /= norm;
    y /= norm;
  }
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------

std::vector<uint32_t> AbilitySystem::enemyIdsNear(float x, float y,
                                                  float radius,
                                                  bool inAir) const {
  std::vector<uint32_t> ids;
  for (const auto& [id, enemy] : enemies->getEnemies()) {
    if (enemy.state == EnemyState::Dead) continue;
    if (enemy.isPrisoner()) continue;  // not an enemy (#108)
    const bool in =
        inAir ? length(enemy.x - x, enemy.y - y) <= radius + enemy.radius
              : Ground::inCircle(x, y, radius, enemy.x, enemy.y, enemy.radius);
    if (in) ids.push_back(id);
  }
  return ids;
}

void AbilitySystem::enemiesInCircle(float x, float y, float radius,
                                    const std::function<void(Enemy&)>& fn) {
  for (uint32_t id : enemyIdsNear(x, y, radius)) {
    Enemy* enemy = findEnemy(id);
    if (enemy && enemy->state != EnemyState::Dead) fn(*enemy);
  }
}

void AbilitySystem::enemiesNear(float x, float y, float radius,
                                const std::function<void(Enemy&)>& fn) {
  for (uint32_t id : enemyIdsNear(x, y, radius, true)) {
    Enemy* enemy = findEnemy(id);
    if (enemy && enemy->state != EnemyState::Dead) fn(*enemy);
  }
}

void AbilitySystem::enemiesInCone(float x, float y, float dirX, float dirY,
                                  float range, float halfAngleDeg,
                                  const std::function<void(Enemy&)>& fn) {
  for (uint32_t id : enemyIdsNear(x, y, range)) {
    Enemy* enemy = findEnemy(id);
    if (!enemy || enemy->state == EnemyState::Dead) continue;
    if (Ground::inCone(x, y, dirX, dirY, range, halfAngleDeg * DEG_TO_RAD,
                       enemy->x, enemy->y, enemy->radius, 14.0f)) {
      fn(*enemy);
    }
  }
}

void AbilitySystem::enemiesInLine(float x0, float y0, float x1, float y1,
                                  float halfWidth,
                                  const std::function<void(Enemy&)>& fn) {
  const float reach = Ground::dist(x0, y0, x1, y1) / 2.0f + halfWidth;
  for (uint32_t id :
       enemyIdsNear((x0 + x1) / 2.0f, (y0 + y1) / 2.0f, reach)) {
    Enemy* enemy = findEnemy(id);
    if (!enemy || enemy->state == EnemyState::Dead) continue;
    if (Ground::inLine(x0, y0, x1, y1, halfWidth, enemy->x, enemy->y,
                       enemy->radius)) {
      fn(*enemy);
    }
  }
}

void AbilitySystem::playersInCircle(float x, float y, float radius,
                                    const std::function<void(Player&)>& fn) {
  for (auto& [id, player] : players) {
    if (player.isDead() || player.characterId == 0) continue;
    if (Ground::inCircle(x, y, radius, player.x, player.y,
                         Arena::Tuning::PLAYER_RADIUS)) {
      fn(player);
    }
  }
}

void AbilitySystem::playersInCone(float x, float y, float dirX, float dirY,
                                  float range, float halfAngleDeg,
                                  const std::function<void(Player&)>& fn) {
  for (auto& [id, player] : players) {
    if (player.isDead() || player.characterId == 0) continue;
    if (Ground::inCone(x, y, dirX, dirY, range, halfAngleDeg * DEG_TO_RAD,
                       player.x, player.y, Arena::Tuning::PLAYER_RADIUS,
                       10.0f)) {
      fn(player);
    }
  }
}

Player* AbilitySystem::nearestAlly(const Player& self, float x, float y,
                                   float maxDistance, bool includeSelf) {
  Player* best = nullptr;
  float bestDist = maxDistance;
  for (auto& [id, player] : players) {
    if (player.isDead() || player.characterId == 0) continue;
    if (!includeSelf && id == self.id) continue;
    float d = length(player.x - x, player.y - y);
    if (d <= bestDist) {
      bestDist = d;
      best = &player;
    }
  }
  return best;
}

Enemy* AbilitySystem::nearestEnemy(float x, float y, float maxDistance) {
  Enemy* best = nullptr;
  float bestDist = maxDistance;
  for (auto& [id, enemy] : enemies->getEnemies()) {
    if (enemy.state == EnemyState::Dead) continue;
    float d = Ground::gap(x, y, enemy.x, enemy.y, enemy.radius);
    if (d <= bestDist) {
      bestDist = d;
      best = &enemy;
    }
  }
  return best;
}

Player* AbilitySystem::findPlayer(uint32_t playerId) {
  if (playerId == 0) return nullptr;
  auto it = players.find(playerId);
  return it == players.end() ? nullptr : &it->second;
}

Enemy* AbilitySystem::findEnemy(uint32_t enemyId) {
  if (enemyId == 0) return nullptr;
  return enemies->find(enemyId);
}

int AbilitySystem::countEnemies(
    float x, float y, float radius,
    const std::function<bool(const Enemy&)>& predicate) {
  int count = 0;
  for (uint32_t id : enemyIdsNear(x, y, radius)) {
    Enemy* enemy = findEnemy(id);
    if (enemy && predicate(*enemy)) count++;
  }
  return count;
}

// ---------------------------------------------------------------------------
// Projectiles, zones, timers
// ---------------------------------------------------------------------------

uint32_t AbilitySystem::spawnProjectile(Projectile spec) {
  spec.id = nextSpawnId++;
  if (!spec.fromEnemy && acting.playerId == spec.ownerId) {
    spec.playCast = acting.cast;
    spec.playSlot = acting.slot;
  }

  GameEventPacket spawn;
  spawn.kind = GameEventKind::ProjectileSpawn;
  spawn.sourceId = spec.ownerId;
  spawn.sourceIsEnemy = spec.fromEnemy;
  spawn.x = spec.x;
  spawn.y = spec.y;
  spawn.x2 = spec.vx;
  spawn.y2 = spec.vy;
  spawn.value = spec.radius;
  spawn.value2 = spec.lifeMs;
  spawn.param = spec.sprite;
  spawn.param2 = static_cast<uint8_t>(spec.theme);
  spawn.extraId = spec.id;
  emit(spawn);

  uint32_t id = spec.id;
  projectiles.push_back(std::move(spec));
  return id;
}

uint32_t AbilitySystem::spawnZone(Zone spec) {
  spec.id = nextSpawnId++;
  if (!spec.fromEnemy && acting.playerId == spec.ownerId) {
    spec.playCast = acting.cast;
    spec.playSlot = acting.slot;
  }
  // First tick lands quickly so walking through a zone always registers.
  spec.tickTimer = std::min(spec.tickMs, 120.0f);
  // An enemy's ground zone is a danger the crew can see (the sim's
  // avoidable damage); it hurts with the tick, not on landing.
  if (spec.fromEnemy && spec.onPlayerTick) {
    HealthLedger::Danger danger;
    danger.enemyId = spec.ownerId;
    danger.mechanic = spec.dangerName ? spec.dangerName : "ground";
    danger.x = spec.x;
    danger.y = spec.y;
    danger.radius = spec.radius;
    danger.ground = true;
    spec.dangerId = HealthLedger::noteDanger(danger);
  }

  GameEventPacket spawn;
  spawn.kind = GameEventKind::ZoneSpawn;
  spawn.sourceId = spec.ownerId;
  spawn.sourceIsEnemy = spec.fromEnemy;
  spawn.x = spec.x;
  spawn.y = spec.y;
  spawn.value = spec.radius;
  spawn.value2 = spec.lifeMs;
  spawn.param = spec.variant;
  spawn.param2 = static_cast<uint8_t>(spec.theme);
  spawn.extraId = spec.id;
  spawn.x2 = spec.dirX;
  spawn.y2 = spec.dirY;
  emit(spawn);

  uint32_t id = spec.id;
  zones.push_back(std::move(spec));
  return id;
}

const AbilitySystem::Zone* AbilitySystem::findZone(uint32_t zoneId) const {
  for (const Zone& zone : zones) {
    if (zone.id == zoneId && zone.lifeMs > 0.0f) return &zone;
  }
  return nullptr;
}

void AbilitySystem::endZone(uint32_t zoneId) {
  for (Zone& zone : zones) {
    if (zone.id == zoneId) zone.lifeMs = 0.0f;
  }
}

void AbilitySystem::schedule(float delayMs, std::function<void()> fn) {
  timers.push_back({timeMs + delayMs, std::move(fn), schedulingSwing, acting});
}

void AbilitySystem::runTimers() {
  if (timers.empty()) return;
  // Callbacks may schedule more timers: pull the due ones out first.
  std::vector<Timer> due;
  for (size_t i = 0; i < timers.size();) {
    if (timers[i].atMs <= timeMs) {
      due.push_back(std::move(timers[i]));
      timers[i] = std::move(timers.back());
      timers.pop_back();
    } else {
      i++;
    }
  }
  std::sort(due.begin(), due.end(),
            [](const Timer& a, const Timer& b) { return a.atMs < b.atMs; });
  for (auto& timer : due) {
    ActingAs as(acting, timer.actor);
    timer.fn();
  }
}

int AbilitySystem::destroyEnemyProjectiles(float x, float y, float radius,
                                           float dirX, float dirY,
                                           float halfAngleDeg) {
  int cut = 0;
  for (size_t i = 0; i < projectiles.size();) {
    const Projectile& p = projectiles[i];
    if (!p.fromEnemy ||
        !Ground::inCone(x, y, dirX, dirY, radius, halfAngleDeg * DEG_TO_RAD,
                        p.x, p.y, p.radius, 0.0f)) {
      i++;
      continue;
    }
    GameEventPacket end;
    end.kind = GameEventKind::ProjectileEnd;
    end.extraId = p.id;
    end.x = p.x;
    end.y = p.y;
    emit(end);
    fxBurst(p.x, p.y, 24.0f, VfxTheme::Steel);
    projectiles.erase(projectiles.begin() + static_cast<std::ptrdiff_t>(i));
    cut++;
  }
  return cut;
}

void AbilitySystem::updateProjectiles(float dtMs) {
  if (projectiles.empty()) return;
  float dt = dtMs / 1000.0f;

  // Callbacks can spawn projectiles, so work on a detached batch and merge
  // the survivors back afterwards.
  std::vector<Projectile> batch;
  batch.swap(projectiles);
  std::vector<Projectile> survivors;
  survivors.reserve(batch.size());

  for (Projectile& p : batch) {
    ActingAs as(acting, ownerActor(p.fromEnemy, p.ownerId, p.playCast, p.playSlot));
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    p.lifeMs -= dtMs;
    bool done = p.lifeMs <= 0.0f;

    float halfWidth = worldWidth / 2.0f;
    float halfHeight = worldHeight / 2.0f;
    if (halfWidth > 0.0f && halfHeight > 0.0f &&
        std::abs(p.x) / halfWidth + std::abs(p.y) / halfHeight > 1.05f) {
      done = true;
    }

    if (!done) {
      if (p.fromEnemy) {
        for (auto& [id, player] : players) {
          // Intangible players still "catch" shots (damagePlayer ignores
          // them) so dodge windows like Wade's Slip can react to projectiles.
          if (player.isDead() || player.characterId == 0) continue;
          float reach = p.radius + Arena::Tuning::PLAYER_RADIUS;
          // All combat geometry lives on the ground plane; the client
          // draws projectiles lifted to chest height.
          float dx = player.x - p.x;
          float dy = player.y - p.y;
          if (dx * dx + dy * dy > reach * reach) continue;
          if (p.onHitPlayer) p.onHitPlayer(p, player);
          done = true;
          break;
        }
      } else {
        // Kade's mirrors turn the players' shots straight out of the glass.
        for (const Zone& mirror : zones) {
          if (mirror.variant != Arena::KadeMode::MirrorZone) continue;
          if (mirror.id == p.lastMirror || mirror.lifeMs <= 0.0f) continue;
          float mx = p.x - mirror.x, my = p.y - mirror.y;
          float reach = mirror.radius + p.radius;
          if (mx * mx + my * my > reach * reach) continue;
          float speed = std::sqrt(p.vx * p.vx + p.vy * p.vy);
          p.x = mirror.x;
          p.y = mirror.y;
          p.vx = mirror.dirX * speed;
          p.vy = mirror.dirY * speed;
          p.lastMirror = mirror.id;
          fxBurst(mirror.x, mirror.y, 26.0f, VfxTheme::Optic);
          // Clients take a spawn for a shot they already have as its new
          // course.
          GameEventPacket turn;
          turn.kind = GameEventKind::ProjectileSpawn;
          turn.sourceId = p.ownerId;
          turn.x = p.x;
          turn.y = p.y;
          turn.x2 = p.vx;
          turn.y2 = p.vy;
          turn.value = p.radius;
          turn.value2 = p.lifeMs;
          turn.param = p.sprite;
          turn.param2 = static_cast<uint8_t>(p.theme);
          turn.extraId = p.id;
          emit(turn);
          break;
        }
        for (uint32_t id : enemyIdsNear(p.x, p.y, p.radius, true)) {
          if (std::find(p.alreadyHit.begin(), p.alreadyHit.end(), id) !=
              p.alreadyHit.end()) {
            continue;
          }
          Enemy* enemy = findEnemy(id);
          if (!enemy || enemy->state == EnemyState::Dead) continue;
          p.alreadyHit.push_back(id);
          if (p.onHitEnemy) p.onHitEnemy(p, *enemy);
          if (!p.pierce) {
            done = true;
            break;
          }
        }
      }
    }

    if (done) {
      if (p.onEnd) p.onEnd(p);
      GameEventPacket end;
      end.kind = GameEventKind::ProjectileEnd;
      end.extraId = p.id;
      end.x = p.x;
      end.y = p.y;
      end.param2 = static_cast<uint8_t>(p.theme);
      emit(end);
    } else {
      survivors.push_back(std::move(p));
    }
  }

  // Anything spawned during callbacks is already in `projectiles`.
  for (Projectile& p : survivors) projectiles.push_back(std::move(p));
}

void AbilitySystem::updateZones(float dtMs) {
  if (zones.empty()) return;

  std::vector<Zone> batch;
  batch.swap(zones);
  std::vector<Zone> survivors;
  survivors.reserve(batch.size());

  for (Zone& zone : batch) {
    ActingAs as(acting, ownerActor(zone.fromEnemy, zone.ownerId,
                                   zone.playCast, zone.playSlot));
    zone.lifeMs -= dtMs;
    zone.tickTimer -= dtMs;
    if (zone.tickTimer <= 0.0f) {
      zone.tickTimer += zone.tickMs;
      if (zone.onEnemyTick) {
        for (uint32_t id : enemyIdsNear(zone.x, zone.y, zone.radius)) {
          Enemy* enemy = findEnemy(id);
          if (enemy && enemy->state != EnemyState::Dead) {
            zone.onEnemyTick(zone, *enemy);
          }
        }
      }
      if (zone.onPlayerTick) {
        for (auto& [id, player] : players) {
          if (player.isDead()) continue;
          if (Ground::inCircle(zone.x, zone.y, zone.radius, player.x, player.y,
                               Arena::Tuning::PLAYER_RADIUS * 0.5f)) {
            HealthLedger::DangerScope danger(zone.dangerId);
            zone.onPlayerTick(zone, player);
          }
        }
      }
    }

    if (zone.lifeMs <= 0.0f) {
      if (zone.onEnd) zone.onEnd(zone);
      GameEventPacket end;
      end.kind = GameEventKind::ZoneEnd;
      end.extraId = zone.id;
      emit(end);
    } else {
      survivors.push_back(std::move(zone));
    }
  }

  for (Zone& zone : survivors) zones.push_back(std::move(zone));
}

// ---------------------------------------------------------------------------
// VFX
// ---------------------------------------------------------------------------

void AbilitySystem::emit(const GameEventPacket& packet) {
  if (emitFn) emitFn(packet);
}

// The combat log's line for a hit on a hero: who did it, with what, and
// what the hero had left (the death recap is the last of these).
void AbilitySystem::logHeroDamage(const Player& player, float total,
                                  uint32_t sourceEnemyId, uint32_t flags) {
  if (!combatLogFn) return;
  CombatLogPacket log;
  log.heroId = player.id;
  log.amount = total;
  log.healthAfter = std::max(0.0f, player.health);
  if (const Enemy* source = findEnemy(sourceEnemyId)) {
    log.sourceId = source->id;
    setCombatLogName(log.who,
                     source->mob != Arena::InstanceMob::None
                         ? Arena::instanceMobDef(source->mob).name
                         : Arena::enemyName(source->type));
  }
  const HealthLedger::Cause* cause = HealthLedger::overrideSlot();
  if (cause && *cause == HealthLedger::Cause::EffectDot &&
      HealthLedger::overrideDetail() >= 0) {
    log.kind = CombatLogKind::Dot;
    setCombatLogName(log.what,
                     EffectRegistry::get(static_cast<EffectType>(
                                             HealthLedger::overrideDetail()))
                         .name);
  } else if (flags & DamageFlag::Shared) {
    log.kind = CombatLogKind::Shared;
  } else if (log.sourceId == 0) {
    log.kind = CombatLogKind::Other;
  } else {
    log.kind = CombatLogKind::Hit;
    setCombatLogName(log.what,
                     HealthLedger::mechanicOf(HealthLedger::dangerSlot()));
  }
  combatLogFn(log);
}

void AbilitySystem::fxSlash(float x, float y, float dirX, float dirY,
                            float radius, float arcDeg, VfxTheme theme,
                            uint32_t ownerId, bool reverse, bool chain) {
  GameEventPacket p;
  p.kind = GameEventKind::Slash;
  p.sourceId = ownerId;
  p.param = (reverse ? 1 : 0) | (chain ? 2 : 0);
  p.x = x;
  p.y = y;
  p.x2 = dirX;
  p.y2 = dirY;
  p.value = radius;
  p.value2 = arcDeg;
  p.param2 = static_cast<uint8_t>(theme);
  emit(p);
}

void AbilitySystem::fxCone(float x, float y, float dirX, float dirY,
                           float radius, float arcDeg, VfxTheme theme,
                           uint32_t ownerId, uint8_t moment) {
  GameEventPacket p;
  p.kind = GameEventKind::Cone;
  p.sourceId = ownerId;
  p.extraId = moment;
  p.x = x;
  p.y = y;
  p.x2 = dirX;
  p.y2 = dirY;
  p.value = radius;
  p.value2 = arcDeg;
  p.param2 = static_cast<uint8_t>(theme);
  emit(p);
}

void AbilitySystem::fxBurst(float x, float y, float radius, VfxTheme theme,
                            uint32_t ownerId, uint8_t moment) {
  GameEventPacket p;
  p.sourceId = ownerId;
  p.extraId = moment;
  p.kind = GameEventKind::Burst;
  p.x = x;
  p.y = y;
  p.value = radius;
  p.param2 = static_cast<uint8_t>(theme);
  emit(p);
}

void AbilitySystem::fxRing(float x, float y, float radius, VfxTheme theme,
                           uint32_t ownerId, uint8_t moment) {
  GameEventPacket p;
  p.sourceId = ownerId;
  p.extraId = moment;
  p.kind = GameEventKind::Ring;
  p.x = x;
  p.y = y;
  p.value = radius;
  p.param2 = static_cast<uint8_t>(theme);
  emit(p);
}

void AbilitySystem::fxMina(uint32_t minaId, Arena::MinaMoment moment, float x,
                           float y, float radius, float heat, float fromX,
                           float fromY, bool primed) {
  assert(minaId != 0 && moment != Arena::MinaMoment::None);
  assert(radius >= 0.0f && heat >= 0.0f);
  GameEventPacket p;
  p.kind = GameEventKind::Burst;
  p.sourceId = minaId;
  p.extraId = static_cast<uint32_t>(moment);
  p.x = x;
  p.y = y;
  p.x2 = fromX;
  p.y2 = fromY;
  p.value = radius;
  p.value2 = heat;
  p.param = primed ? 1 : 0;
  p.param2 = static_cast<uint8_t>(VfxTheme::Fire);
  emit(p);
}

void AbilitySystem::fxShockwave(float x, float y, float dirX, float dirY,
                                float length, float halfWidth,
                                float durationMs) {
  assert(length > 0.0f && halfWidth > 0.0f && durationMs > 0.0f);
  GameEventPacket p;
  p.kind = GameEventKind::Ring;
  p.param = 1;
  p.x = x;
  p.y = y;
  // Direction scaled by the half width: clients read both from it.
  p.x2 = dirX * halfWidth;
  p.y2 = dirY * halfWidth;
  p.value = length;
  p.value2 = durationMs;
  p.param2 = static_cast<uint8_t>(VfxTheme::Blood);
  emit(p);
}

void AbilitySystem::fxBeam(float x0, float y0, float x1, float y1, float width,
                           float durationMs, VfxTheme theme) {
  GameEventPacket p;
  p.kind = GameEventKind::Beam;
  p.x = x0;
  p.y = y0;
  p.x2 = x1;
  p.y2 = y1;
  p.value = width;
  p.value2 = durationMs;
  p.param2 = static_cast<uint8_t>(theme);
  emit(p);
}

void AbilitySystem::fxLob(float x0, float y0, float x1, float y1, float radius,
                          float flightMs, VfxTheme theme, uint8_t sprite) {
  GameEventPacket p;
  p.kind = GameEventKind::Lob;
  p.x = x0;
  p.y = y0;
  p.x2 = x1;
  p.y2 = y1;
  p.value = radius;
  p.value2 = flightMs;
  p.param = sprite;
  p.param2 = static_cast<uint8_t>(theme);
  emit(p);
}

void AbilitySystem::fxTelegraphCircle(float x, float y, float radius,
                                      float durationMs, VfxTheme theme) {
  GameEventPacket p;
  p.kind = GameEventKind::TelegraphCircle;
  p.x = x;
  p.y = y;
  p.value = radius;
  p.value2 = durationMs;
  p.param2 = static_cast<uint8_t>(theme);
  emit(p);
}

void AbilitySystem::fxTelegraphCone(float x, float y, float dirX, float dirY,
                                    float radius, float halfAngleDeg,
                                    float durationMs, uint32_t ownerId,
                                    uint8_t moment) {
  GameEventPacket p;
  p.kind = GameEventKind::TelegraphCone;
  p.sourceId = ownerId;
  p.extraId = moment;
  p.x = x;
  p.y = y;
  p.x2 = dirX;
  p.y2 = dirY;
  p.value = radius;
  p.value2 = durationMs;
  p.param = static_cast<uint8_t>(std::min(180.0f, halfAngleDeg));
  p.param2 = static_cast<uint8_t>(VfxTheme::Danger);
  emit(p);
}

void AbilitySystem::fxDashTrail(float x0, float y0, float x1, float y1,
                                VfxTheme theme, uint32_t ownerId) {
  GameEventPacket p;
  p.kind = GameEventKind::DashTrail;
  p.sourceId = ownerId;
  p.x = x0;
  p.y = y0;
  p.x2 = x1;
  p.y2 = y1;
  p.param2 = static_cast<uint8_t>(theme);
  emit(p);
}

void AbilitySystem::fxTether(float x0, float y0, float x1, float y1,
                             float durationMs, VfxTheme theme) {
  GameEventPacket p;
  p.kind = GameEventKind::Tether;
  p.x = x0;
  p.y = y0;
  p.x2 = x1;
  p.y2 = y1;
  p.value2 = durationMs;
  p.param2 = static_cast<uint8_t>(theme);
  emit(p);
}

void AbilitySystem::fxEffectText(float x, float y, EffectType type,
                                 uint32_t by, uint32_t on) {
  GameEventPacket p;
  p.kind = GameEventKind::EffectText;
  p.x = x;
  p.y = y;
  p.param = static_cast<uint8_t>(type);
  p.extraId = by;
  p.sourceId = on;
  emit(p);
}

void AbilitySystem::fxEffectVerb(EffectVerb verb, EffectType type,
                                 uint32_t targetId, bool isEnemy, float x,
                                 float y, float before, float after,
                                 uint32_t extraId, float x2, float y2) {
  GameEventPacket p;
  p.kind = GameEventKind::EffectVerb;
  p.sourceId = targetId;
  p.sourceIsEnemy = isEnemy;
  p.x = x;
  p.y = y;
  p.x2 = x2;
  p.y2 = y2;
  p.value = before;
  p.value2 = after;
  p.param = static_cast<uint8_t>(verb);
  p.param2 = static_cast<uint8_t>(type);
  p.extraId = extraId;
  emit(p);
}

void AbilitySystem::fxAnnounce(Announcement announcement) {
  GameEventPacket p;
  p.kind = GameEventKind::Announcement;
  p.param = static_cast<uint8_t>(announcement);
  emit(p);
}

float AbilitySystem::random01() {
  return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
}

float AbilitySystem::randomRange(float lo, float hi) {
  return std::uniform_real_distribution<float>(lo, hi)(rng);
}

float AbilitySystem::threatMultiplier(const Player& player) const {
  float m = player.threatBonus;
  const Arena::KitInfo* info = Arena::kitInfo(player.characterId);
  if (info && Arena::combatArchetype(*info, player.resource) ==
                  Arena::Archetype::Defender) {
    m *= Arena::Tuning::THREAT_DEFENDER;
  }
  return m;
}
