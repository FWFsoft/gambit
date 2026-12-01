// Auto-attacks (issue #88, C1) on the real combat systems, and the click
// orders (C2) that steer into them. League of Legends is the baseline: an
// attack locks onto a target and repeats until cancelled; before its release
// point it can be cancelled without spending it; classic controls may move
// right after the release, modern controls stay planted until it ends.

#include <cassert>
#include <cmath>
#include <iostream>
#include <unordered_map>
#include <string>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "ClickOrders.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Logger.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;
constexpr uint32_t HERO_ID = 1;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  std::vector<GameEventPacket> events;
  AbilitySystem combat{
      players,
      &enemies,
      &effects,
      nullptr,
      8000.0f,
      4000.0f,
      [this](const GameEventPacket &p) { events.push_back(p); }};
  uint32_t target = 0;
  uint8_t controlFlags = 0;

  explicit World(uint32_t characterId) {
    enemies.setCombat(&combat);
    Player hero;
    hero.id = HERO_ID;
    hero.characterId = characterId;
    hero.x = 0.0f;
    hero.y = 0.0f;
    players[HERO_ID] = hero;
    combat.applyKitStats(players[HERO_ID]);
  }

  Player &ally(float x, float y) {
    Player player;
    player.id = 2;
    player.characterId = Arena::CharacterId::Wade;
    player.x = x;
    player.y = y;
    auto &added = players.emplace(player.id, player).first->second;
    combat.applyKitStats(added);
    return added;
  }

  Player &hero() { return players[HERO_ID]; }

  uint32_t foe(float x, float y) {
    uint32_t id = enemies.spawn(Arena::EnemyKind::VenoxaridGrunt, x, y);
    Enemy &e = enemies.getEnemies().at(id);
    e.health = e.maxHealth = 5000.0f;
    return id;
  }
  Enemy &enemy(uint32_t id) { return enemies.getEnemies().at(id); }
  float lost(uint32_t id) { return 5000.0f - enemy(id).health; }

  // Only the combat system ticks: enemies stand where they were put. The
  // cursor sits off to the side, so a swing aimed anywhere but at the
  // target would show.
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      combat.setInput(hero(), 0, 0.0f, -300.0f);
      combat.setAttackOrder(hero(), target, controlFlags);
      combat.update(TICK_MS);
    }
  }

  // Buttons held and aimed, enemies moving too (throws and knockbacks
  // travel), for `ms`.
  void drive(float ms, uint8_t buttons, float aimX, float aimY) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      combat.setInput(hero(), buttons, aimX, aimY);
      combat.setAttackOrder(hero(), target, controlFlags);
      combat.update(TICK_MS);
      enemies.update(TICK_MS, players, &effects);
    }
  }
  bool has(uint32_t id, EffectType type) {
    return effects.getEnemyEffects(id).hasEffect(type);
  }

  int count(GameEventKind kind, int slot = -1) const {
    int n = 0;
    for (const GameEventPacket &p : events) {
      if (p.kind == kind && p.sourceId == HERO_ID &&
          (slot < 0 || p.param == slot)) {
        n++;
      }
    }
    return n;
  }
  int swings() const { return count(GameEventKind::AbilityCast, 0); }
};

// Wade's punch lands at once: it swings as soon as he names a target in
// range, aims at the target (not the cursor), repeats on its cooldown and
// stops when the target is cleared.
void test_InstantAttack_RepeatsUntilCleared() {
  World w(Arena::CharacterId::Wade);
  uint32_t foe = w.foe(60.0f, 0.0f);
  w.run(100.0f);
  assert(w.swings() == 0); // nothing named, nothing thrown

  w.target = foe;
  w.run(TICK_MS);
  assert(w.swings() == 1);
  assert(w.lost(foe) > 0.0f);
  const GameEventPacket *cast = nullptr;
  for (const GameEventPacket &p : w.events) {
    if (p.kind == GameEventKind::AbilityCast)
      cast = &p;
  }
  assert(cast && cast->x2 > 50.0f && std::abs(cast->y2) < 1.0f);
  // The cursor is given back to the other abilities.
  assert(w.hero().aimY == -300.0f);

  w.run(3000.0f);
  int streak = w.swings();
  assert(streak >= 4); // it repeats without another press

  w.target = 0;
  w.run(2000.0f);
  assert(w.swings() == streak);
  assert(w.count(GameEventKind::AttackCancelled) == 0);
}

// Out of reach, nothing is thrown; the server allows a little slack beyond
// the range for a client that saw the target late.
void test_RangeIsChecked_WithSlack() {
  World w(Arena::CharacterId::Wade);
  const float range = Arena::attackRange(Arena::CharacterId::Wade);
  const float radius = 12.0f; // VenoxaridGrunt
  uint32_t far =
      w.foe(range + radius + Arena::Tuning::ATTACK_RANGE_SLACK + 20.0f, 0.0f);
  w.target = far;
  w.run(500.0f);
  assert(w.swings() == 0);

  World near(Arena::CharacterId::Wade);
  uint32_t edge =
      near.foe(range + radius + Arena::Tuning::ATTACK_RANGE_SLACK - 5.0f, 0.0f);
  near.target = edge;
  near.run(TICK_MS);
  assert(near.swings() == 1);
}

// Nolan's sweep lands on frame 2 of its clip: a wind-up. Clearing the
// target before then cancels it: no hit, no hop, the attack is not spent,
// and clients are told.
void test_WindUp_CancelBeforeReleaseRefunds() {
  World w(Arena::CharacterId::Nolan);
  uint32_t foe = w.foe(70.0f, 0.0f);
  w.target = foe;
  w.run(TICK_MS);
  assert(w.swings() == 1);
  assert(w.hero().swingReleaseMs > 0.0f);
  assert(w.hero().cooldownMs[0] > 0.0f);
  assert(w.lost(foe) == 0.0f);

  w.target = 0; // a move order elsewhere
  w.run(TICK_MS);
  assert(w.count(GameEventKind::AttackCancelled) == 1);
  assert(w.hero().swingReleaseMs == 0.0f);
  assert(w.hero().cooldownMs[0] == 0.0f);
  w.run(600.0f);
  assert(w.lost(foe) == 0.0f);         // the kick never landed
  assert(std::abs(w.hero().x) < 1.0f); // and he never hopped

  // Not spent: naming it again swings at once.
  w.target = foe;
  w.run(TICK_MS);
  assert(w.swings() == 2);
}

// After the release the hit has landed; changing the target then is free
// (that is the animation cancel) and the hit stays.
void test_WindUp_AfterReleaseTheHitStands() {
  World w(Arena::CharacterId::Nolan);
  uint32_t foe = w.foe(70.0f, 0.0f);
  w.target = foe;
  w.run(150.0f); // past the 83 ms release
  assert(w.lost(foe) > 0.0f);
  assert(w.hero().swingReleaseMs == 0.0f);
  w.target = 0;
  w.run(TICK_MS);
  assert(w.count(GameEventKind::AttackCancelled) == 0);
  assert(w.lost(foe) > 0.0f);
}

// cancelSwing is what a classic move order calls (ServerGameState): the
// same refund as clearing the target.
void test_CancelSwing_IsTheMoveOrder() {
  World w(Arena::CharacterId::Gravon);
  uint32_t foe = w.foe(90.0f, 0.0f);
  w.target = foe;
  w.run(TICK_MS);
  assert(w.swings() == 1 && w.hero().swingReleaseMs > 200.0f);
  assert(w.combat.cancelSwing(w.hero()));
  assert(!w.combat.cancelSwing(w.hero())); // nothing left to cancel
  assert(w.hero().cooldownMs[0] == 0.0f);
  assert(w.hero().kitTimer[3] == 0.0f); // not stuck crawling in the swing
  w.target = 0;
  w.run(800.0f);
  assert(w.lost(foe) == 0.0f);
}

// A stun before the release interrupts the swing the same way.
void test_StunBeforeReleaseCancels() {
  World w(Arena::CharacterId::Gravon);
  uint32_t foe = w.foe(90.0f, 0.0f);
  w.target = foe;
  w.run(TICK_MS);
  assert(w.hero().swingReleaseMs > 0.0f);
  w.combat.applyToPlayer(w.hero(), EffectType::Stunned, 1, 0, 300.0f);
  w.run(TICK_MS);
  assert(w.count(GameEventKind::AttackCancelled) == 1);
  w.target = 0;
  w.run(800.0f);
  assert(w.lost(foe) == 0.0f);
}

// Modern controls: planted from the start of the swing until its follow-
// through ends (speedMult 0, which client prediction uses too). Classic
// controls never are.
void test_ModernControls_RootUntilTheSwingEnds() {
  World modern(Arena::CharacterId::Nolan);
  modern.controlFlags = ControlFlags::Modern;
  modern.target = modern.foe(70.0f, 0.0f);
  modern.run(TICK_MS * 2);
  assert(modern.hero().speedMult == 0.0f);
  const float swingMs =
      2000.0f / 24.0f + Arena::Tuning::ATTACK_FOLLOW_THROUGH_MS;
  modern.target = 0; // modern swings are not cancelled by letting go
  modern.run(swingMs + 50.0f);
  assert(modern.hero().speedMult > 0.0f);

  World classic(Arena::CharacterId::Nolan);
  classic.target = classic.foe(70.0f, 0.0f);
  classic.run(TICK_MS * 2);
  assert(classic.hero().speedMult > 0.0f);
}

// Shots aim where a moving target will be when they get there.
void test_Shots_LeadAMovingTarget() {
  World w(Arena::CharacterId::Mina);
  uint32_t foe = w.foe(300.0f, 0.0f);
  w.enemy(foe).vx = 0.0f;
  w.enemy(foe).vy = 120.0f; // walking down the screen
  w.target = foe;
  w.run(TICK_MS);
  const GameEventPacket *cast = nullptr;
  for (const GameEventPacket &p : w.events) {
    if (p.kind == GameEventKind::AbilityCast)
      cast = &p;
  }
  assert(cast);
  // 300 px at 560 px/s is about half a second: ~64 px of lead.
  assert(cast->y2 > 40.0f && cast->y2 < 90.0f);
}

// Kade, El Presidente and Nyx keep their pressed LMB until issue #101.
void test_UnconvertedKitsKeepThePressedLmb() {
  assert(!Arena::hasAutoAttack(Arena::CharacterId::Nyx));
  for (uint32_t id : {Arena::CharacterId::Suds, Arena::CharacterId::Gravon,
                      Arena::CharacterId::Kade, Arena::CharacterId::Presidente,
                      Arena::CharacterId::Isaac, Arena::CharacterId::Jeff,
                      Arena::CharacterId::Zephyr, Arena::CharacterId::Mina,
                      Arena::CharacterId::Volgore, Arena::CharacterId::Nolan,
                      Arena::CharacterId::Wade}) {
    assert(Arena::hasAutoAttack(id));
  }
}

void test_RemainingRosterKitsUseTargetedAutoAttacks() {
  using namespace Arena::CharacterId;
  for (uint32_t id = 1; id <= 20; ++id) {
    assert(Arena::isPlayable(id));
    assert(makeKit(id));
    assert(Arena::hasAutoAttack(id) == (id != Nyx));
  }

  for (uint32_t id :
       {Eliana, Fagan, Lilith, Miles, Mordryn, Namora, Stitches, Valthor}) {
    World w(id);
    const uint32_t foe = w.foe(60.0f, 0.0f);
    w.run(100.0f);
    assert(w.swings() == 0);
    w.target = foe;
    w.run(100.0f);
    assert(w.swings() == 1);
    const auto role = Arena::kitInfo(id)->archetype;
    if (role == Arena::Archetype::Winger ||
        role == Arena::Archetype::Playmaker) {
      assert(w.lost(foe) == 0.0f);
    } else {
      assert(w.lost(foe) > 0.0f);
    }
  }
}

// ---- El Presidente (specs/autoattack-presidente-kade.md) -------------------

constexpr uint8_t PRIMARY = InputButtons::Primary;
constexpr uint8_t W_KEY = InputButtons::Secondary;
constexpr uint8_t SHIFT_KEY = InputButtons::Mobility;
constexpr uint8_t Q_KEY = InputButtons::Special;

void test_RelicSelectionAndStanceSwitching() {
  World fagan(Arena::CharacterId::Fagan);
  fagan.drive(200.0f, W_KEY, 60.0f, 0.0f);
  fagan.drive(TICK_MS, W_KEY | Q_KEY, 60.0f, 0.0f);
  assert(fagan.hero().resource == 2 && fagan.hero().chargeSlot < 0);
  fagan.run(200.0f);
  fagan.drive(TICK_MS, Q_KEY, 60.0f, 0.0f);
  assert(fagan.hero().resource == 0 && fagan.hero().kitTimer[1] > 0.0f);

  World namora(Arena::CharacterId::Namora);
  const uint32_t foe = namora.foe(260.0f, 0.0f);
  namora.target = foe;
  namora.run(200.0f);
  assert(namora.swings() == 0);
  namora.drive(200.0f, W_KEY, 260.0f, 0.0f);
  namora.run(250.0f);
  assert(namora.hero().resource == 255 && namora.swings() == 1);
}

void test_FaganRelicsCoverAllFourRoles() {
  const auto &kit = *Arena::kitInfo(Arena::CharacterId::Fagan);
  assert(Arena::combatArchetype(kit, 0) == Arena::Archetype::Playmaker);

  World crystal(Arena::CharacterId::Fagan);
  const auto target = crystal.foe(70.0f, 0.0f);
  crystal.drive(200.0f, W_KEY, 70.0f, 0.0f);
  crystal.drive(TICK_MS, 0, 70.0f, 0.0f);
  assert(Arena::combatArchetype(kit, crystal.hero().resource) ==
         Arena::Archetype::Winger);
  crystal.hero().health -= 35.0f;
  const float health = crystal.hero().health;
  crystal.target = target;
  crystal.run(250.0f);
  assert(crystal.hero().health > health && crystal.lost(target) == 0.0f);

  World horn(Arena::CharacterId::Fagan);
  const auto foe = horn.foe(100.0f, 0.0f);
  horn.drive(200.0f, W_KEY, 100.0f, 0.0f);
  horn.drive(TICK_MS, W_KEY | Q_KEY, 100.0f, 0.0f);
  assert(Arena::combatArchetype(kit, horn.hero().resource) ==
         Arena::Archetype::Defender);
  assert(horn.combat.threatMultiplier(horn.hero()) ==
         Arena::Tuning::THREAT_DEFENDER);
  assert(horn.combat.damagePlayer(horn.hero(), 20.0f, foe) == 15.0f);
  horn.run(250.0f);
  horn.drive(TICK_MS, Q_KEY, 100.0f, 0.0f);
  assert(horn.enemy(foe).tauntedBy == HERO_ID);
  assert(Arena::combatArchetype(kit, horn.hero().resource) ==
         Arena::Archetype::Playmaker);

  World metal(Arena::CharacterId::Fagan);
  const auto victim = metal.foe(175.0f, 0.0f);
  metal.drive(200.0f, W_KEY, 175.0f, 0.0f);
  metal.drive(TICK_MS, W_KEY | SHIFT_KEY, 175.0f, 0.0f);
  assert(Arena::combatArchetype(kit, metal.hero().resource) ==
         Arena::Archetype::Striker);
  metal.target = victim;
  metal.run(250.0f);
  assert(metal.lost(victim) > horn.lost(foe));
  assert(metal.has(victim, EffectType::Wound));
  assert(!metal.has(victim, EffectType::Slow));
  assert(!metal.has(victim, EffectType::Snared));
}

// Playtest: Stitches bled himself to death by auto-attacking. Shrug Off
// adds Wound only below 3 stacks, where its heal roughly cancels the bleed.
void test_StitchesShrugOffDoesNotBleedHimOut() {
  World w(Arena::CharacterId::Stitches);
  const uint32_t foe = w.foe(60.0f, 0.0f);
  w.target = foe;
  w.hero().health = w.hero().maxHealth * 0.5f;
  for (float t = 0.0f; t < 30000.0f; t += TICK_MS) {
    w.run(TICK_MS);
    w.effects.update(TICK_MS, w.players, w.enemies.getEnemies(), &w.enemies);
    assert(w.effects.getPlayerEffects(w.hero().id).getStacks(
               EffectType::Wound) <= 3);
  }
  assert(!w.hero().isDead());
  assert(w.hero().health > w.hero().maxHealth * 0.3f);
}

// Flesh Wound: Wound never downs Stitches. Let Me See That takes an ally's
// Wound only up to 5 stacks on him and heals 10 per stack moved (min 20).
void test_StitchesFleshWoundAndLetMeSeeThat() {
  World w(Arena::CharacterId::Stitches);
  w.combat.applyToPlayer(w.hero(), EffectType::Wound, 10, 0);
  w.hero().health = 20.0f;
  for (float t = 0.0f; t < 8000.0f; t += TICK_MS)
    w.effects.update(TICK_MS, w.players, w.enemies.getEnemies(), &w.enemies);
  assert(!w.hero().isDead() && w.hero().health >= 1.0f);

  World q(Arena::CharacterId::Stitches);
  auto &ally = q.ally(80.0f, 0.0f);
  q.combat.applyToPlayer(ally, EffectType::Wound, 8, 0);
  ally.health = 100.0f;
  q.drive(TICK_MS, Q_KEY, ally.x, ally.y);
  q.run(100.0f);
  const auto &mine = q.effects.getPlayerEffects(q.hero().id);
  const auto &theirs = q.effects.getPlayerEffects(ally.id);
  assert(mine.getStacks(EffectType::Wound) == 5);
  assert(theirs.getStacks(EffectType::Wound) == 3);
  assert(ally.health >= 100.0f + 50.0f - 0.01f);
}

void test_WingersCanAutoAttackAnAlly() {
  using namespace Arena::CharacterId;
  for (uint32_t id : {Isaac, Eliana, Lilith, Stitches, Fagan, Valthor}) {
    World w(id);
    auto &ally = w.ally(50.0f, 0.0f);
    ally.health -= 50.0f;
    const float before = ally.health;
    if (id == Fagan) {
      w.drive(100.0f, W_KEY, ally.x, ally.y);
      w.drive(TICK_MS, 0, ally.x, ally.y);
      assert(w.hero().resource == 1);
    }
    w.target = ally.id;
    w.controlFlags = ControlFlags::TargetAlly;
    w.run(300.0f);
    assert((ally.health > before) == (id != Valthor));
  }
}

void test_SanctuaryTotemCanBeReclaimedFromTheGroundAndAnAlly() {
  World w(Arena::CharacterId::Eliana);
  auto &carrier = w.ally(600.0f, 0.0f);
  w.drive(TICK_MS, SHIFT_KEY, 210.0f, 0.0f);
  auto *zone = w.combat.findZone(w.hero().kitTarget);
  assert(zone && zone->x == 210.0f);
  w.run(10000.0f);
  w.drive(TICK_MS, SHIFT_KEY, 0.0f, 0.0f);
  assert(w.hero().x == 210.0f && w.hero().kitTarget == 0);
  assert(w.hero().cooldownMs[3] == 0.0f);

  w.run(200.0f);
  w.drive(TICK_MS, SHIFT_KEY, carrier.x, carrier.y);
  w.run(200.0f);
  assert(w.hero().linkId == carrier.id);
  carrier.x += 125.0f;
  w.drive(TICK_MS, SHIFT_KEY, 0.0f, 0.0f);
  assert(w.hero().x == carrier.x && w.hero().kitTarget == 0);
}

void test_MilesCanStayInAndLeaveAnAlly() {
  World w(Arena::CharacterId::Miles);
  const auto &host = w.ally(110.0f, 0.0f);
  w.target = host.id;
  w.controlFlags = ControlFlags::TargetAlly;
  w.run(8000.0f);
  assert(w.hero().kitAnchored && w.hero().linkId == host.id);
  w.target = 0;
  w.drive(TICK_MS, PRIMARY, 0.0f, 0.0f);
  assert(!w.hero().kitAnchored && w.hero().linkId == 0);
}

void test_StitchesWoundsAnAllyWhenPatchingAtFullHealth() {
  World w(Arena::CharacterId::Stitches);
  const auto &ally = w.ally(130.0f, 0.0f);
  w.drive(300.0f, W_KEY, ally.x, ally.y);
  w.drive(TICK_MS, 0, ally.x, ally.y);
  w.run(350.0f);
  assert(w.effects.getPlayerEffects(ally.id).hasEffect(EffectType::Wound));
}

void test_FaganCanSwitchDirectlyBetweenRelics() {
  World w(Arena::CharacterId::Fagan);
  w.drive(150.0f, W_KEY, 0.0f, 0.0f);
  w.drive(TICK_MS, 0, 0.0f, 0.0f);
  assert(w.hero().resource == 1);
  w.run(200.0f);
  w.drive(100.0f, W_KEY, 0.0f, 0.0f);
  w.drive(TICK_MS, W_KEY | SHIFT_KEY, 0.0f, 0.0f);
  assert(w.hero().resource == 3 && w.hero().kitTimer[0] > 0.0f);
  w.run(200.0f);
  w.drive(100.0f, W_KEY, 0.0f, 0.0f);
  w.drive(TICK_MS, W_KEY | Q_KEY, 0.0f, 0.0f);
  assert(w.hero().resource == 2 && w.hero().kitTimer[2] > 0.0f);
}

void test_SovereignDomainPersistsAndRefreshesTaunt() {
  World w(Arena::CharacterId::Valthor);
  const auto foe = w.foe(710.0f, 0.0f);
  w.drive(TICK_MS, Q_KEY, 550.0f, 0.0f);
  const auto first = w.hero().kitTarget;
  assert(w.combat.findZone(first)->x == 550.0f);
  w.run(11000.0f);
  assert(w.combat.findZone(first));
  assert(w.enemy(foe).tauntedBy == HERO_ID);
  w.drive(TICK_MS, Q_KEY, -550.0f, 0.0f);
  assert(!w.combat.findZone(first));
  assert(w.combat.findZone(w.hero().kitTarget)->x == -550.0f);
}

void test_MordrynEruptsAndStaysInDemonForm() {
  World w(Arena::CharacterId::Mordryn);
  const auto foe = w.foe(90.0f, 0.0f);
  for (int i = 0; i < 6; ++i) {
    w.combat.damageEnemy(HERO_ID, w.enemy(foe), 50.0f);
  }
  const float before = w.lost(foe);
  w.run(TICK_MS);
  assert(w.hero().kitMode == 1 && w.lost(foe) > before);
  w.run(10000.0f);
  assert(w.hero().kitMode == 1);
  w.run(6500.0f);
  assert(w.hero().kitMode == 0);
}

void test_MilesLeavesWhenTheHostDies() {
  World w(Arena::CharacterId::Miles);
  const uint32_t foe = w.foe(200.0f, 0.0f);
  w.target = foe;
  w.run(100.0f);
  assert(w.hero().kitTarget == foe && w.hero().kitAnchored);
  assert(w.has(foe, EffectType::Confused));
  w.enemies.damageEnemy(foe, 6000.0f, 0);
  w.run(100.0f);
  assert(w.hero().kitTarget == 0 && !w.hero().kitAnchored);
  assert(w.hero().hiddenMs == 0.0f);
}

void test_ElianaHealsFromAnAllysHit() {
  World w(Arena::CharacterId::Eliana);
  Player ally;
  ally.id = 2;
  ally.characterId = Arena::CharacterId::Mordryn;
  ally.x = 40.0f;
  w.players.emplace(ally.id, ally);
  w.combat.applyKitStats(w.players.at(ally.id));
  const uint32_t foe = w.foe(100.0f, 0.0f);
  w.target = foe;
  w.run(100.0f);
  assert(w.has(foe, EffectType::Weakened));

  w.hero().health -= 2.0f;
  Player &striker = w.players.at(ally.id);
  striker.health -= 50.0f;
  const float healthBefore = striker.health;
  w.combat.damageEnemy(ally.id, w.enemy(foe), 40.0f);
  assert(w.hero().health == w.hero().maxHealth);
  assert(striker.health > healthBefore);
}

void test_ValthorProtectsAnAllyBehindHisBarrier() {
  World w(Arena::CharacterId::Valthor);
  Player ally;
  ally.id = 2;
  ally.characterId = Arena::CharacterId::Stitches;
  ally.x = -25.0f;
  w.players.emplace(ally.id, ally);
  w.combat.applyKitStats(w.players.at(ally.id));
  const uint32_t foe = w.foe(140.0f, 0.0f);
  w.drive(350.0f, W_KEY, 140.0f, 0.0f);
  w.drive(TICK_MS, 0, 140.0f, 0.0f);
  Player &patient = w.players.at(ally.id);
  assert(w.combat.damagePlayer(patient, 20.0f, foe) == 0.0f);
  assert(w.lost(foe) > 0.0f);
  patient.y = 300.0f;
  assert(w.combat.damagePlayer(patient, 20.0f, foe) > 0.0f);
}

// RMB on an enemy: he grabs it into a tie-up. Both slow down, it stands
// (not lifted), and his reach becomes a throw's.
void test_Presidente_AutoAttackGrabsIntoATieUp() {
  World w(Arena::CharacterId::Presidente);
  uint32_t foe = w.foe(60.0f, 0.0f);
  float walk = Arena::attackRange(Arena::CharacterId::Presidente, 0);
  w.target = foe;
  w.run(TICK_MS * 3);
  assert(w.hero().kitTarget == foe);
  assert(w.has(foe, EffectType::Grappled));
  assert(w.enemy(foe).tiedUp && !w.enemy(foe).heldLow);
  assert(w.hero().resource == 255);
  assert(w.hero().speedMult < 0.6f);
  assert(Arena::attackRange(Arena::CharacterId::Presidente, 255) > walk * 4.0f);
  // His action bar shows the holding forms.
  const Arena::AbilityInfo* alt =
      Arena::alternateAbility(Arena::CharacterId::Presidente, 0, 255);
  assert(alt && std::string(alt->name) == "Latigo");
  assert(!Arena::alternateAbility(Arena::CharacterId::Presidente, 0, 0));
}

// RMB on another enemy while holding: a whirl, then the Irish whip. The
// first thing the thrown foe runs into is Stunned; the flip knocks up the
// rest around it.
void test_Presidente_LatigoWhipsIntoTheTarget() {
  World w(Arena::CharacterId::Presidente);
  uint32_t held = w.foe(60.0f, 0.0f);
  w.target = held;
  w.run(TICK_MS * 3);
  assert(w.hero().kitTarget == held);
  uint32_t mark = w.foe(260.0f, 0.0f);
  uint32_t near = w.foe(290.0f, 50.0f);
  // Named until the throw (it shares the auto-attack's clock with the grab).
  w.target = mark;
  bool sawStun = false, sawAir = false;
  for (int i = 0; i < 120 && !(sawStun && sawAir); i++) {
    w.drive(TICK_MS, 0, 0.0f, -300.0f);
    if (w.hero().kitTarget == 0) w.target = 0;
    sawStun |= w.has(mark, EffectType::Stunned);
    sawAir |= w.enemy(near).airborne();
  }
  assert(w.hero().kitTarget == 0);
  assert(!w.has(held, EffectType::Grappled));
  assert(sawStun);
  assert(sawAir);
}

// Attack-move while holding: the foe is whipped toward the clicked spot.
void test_Presidente_AttackMoveThrowsAtTheSpot() {
  World w(Arena::CharacterId::Presidente);
  uint32_t held = w.foe(60.0f, 0.0f);
  w.target = held;
  w.run(TICK_MS * 3);
  w.target = 0;
  w.drive(TICK_MS, PRIMARY, 0.0f, 300.0f);  // the attack-move cast
  w.drive(600.0f, 0, 0.0f, 300.0f);
  assert(w.hero().kitTarget == 0);
  assert(w.enemy(held).y > 120.0f);  // ran off south, toward the spot
}

// W held: a Sion-style run toward the cursor that builds up speed; the
// first enemy in the way is picked up (costing speed); carrying, the run
// knocks up everyone it goes through; letting go throws the foe ahead.
void test_Presidente_PesadoRunsGrabsAndCarries() {
  World w(Arena::CharacterId::Presidente);
  w.drive(TICK_MS * 2, W_KEY, 2000.0f, 0.0f);
  assert(w.hero().kitAnchored);
  float early = w.hero().kitTimer[2];
  w.drive(500.0f, W_KEY, 2000.0f, 0.0f);
  float later = w.hero().kitTimer[2];
  assert(later > early + 50.0f);  // building up, not full speed at once
  assert(w.hero().x > 100.0f);
  assert(w.hero().cooldownMs[1] == 0.0f);  // no cooldown

  uint32_t scooped = w.foe(w.hero().x + 60.0f, 0.0f);
  w.drive(200.0f, W_KEY, 2000.0f, 0.0f);
  assert(w.hero().kitTarget == scooped);
  assert(w.enemy(scooped).heldLow);  // carried, not tied up
  assert(w.hero().kitTimer[2] < later);  // the pick-up cost him speed

  uint32_t bystander = w.foe(w.hero().x + 80.0f, 5.0f);
  bool knocked = false;
  for (int i = 0; i < 30 && !knocked; i++) {
    w.drive(TICK_MS, W_KEY, 2000.0f, 0.0f);
    knocked = w.enemy(bystander).airborne();
  }
  assert(knocked);

  // Let go: Látigo straight ahead.
  w.drive(TICK_MS, 0, 2000.0f, 0.0f);
  assert(!w.hero().kitAnchored);
  w.drive(400.0f, 0, 2000.0f, 0.0f);
  assert(w.hero().kitTarget == 0);
}

// Running with a foe, LSHIFT is still a Grande Rana Bomba (the run ends).
void test_Presidente_RanaBombaOutOfTheRun() {
  World w(Arena::CharacterId::Presidente);
  uint32_t held = w.foe(60.0f, 0.0f);
  w.target = held;
  w.run(TICK_MS * 3);
  w.target = 0;
  w.drive(150.0f, 0, 2000.0f, 0.0f);  // past the grab's brief action lock
  w.drive(200.0f, W_KEY, 2000.0f, 0.0f);
  assert((w.hero().kitMode & Arena::PresidenteMode::Running) != 0);
  assert((w.hero().kitMode & Arena::PresidenteMode::Carrying) != 0);
  int leaps = w.count(GameEventKind::AbilityCast, 3);
  w.drive(TICK_MS * 2, W_KEY | SHIFT_KEY, 2000.0f, 0.0f);
  assert(w.count(GameEventKind::AbilityCast, 3) == leaps + 1);
  assert((w.hero().kitMode & Arena::PresidenteMode::Running) == 0);
}

// Q: a chop on the enemy under the cursor; with nobody there it refuses.
void test_Presidente_ChopIsTargeted() {
  World w(Arena::CharacterId::Presidente);
  w.drive(TICK_MS * 2, Q_KEY, 500.0f, 500.0f);
  assert(w.count(GameEventKind::CannotCast) == 1);
  assert(w.hero().cooldownMs[2] == 0.0f);
  w.drive(TICK_MS * 2, 0, 500.0f, 500.0f);
  uint32_t foe = w.foe(90.0f, 0.0f);
  uint32_t other = w.foe(0.0f, 100.0f);
  w.drive(TICK_MS * 2, Q_KEY, 90.0f, 0.0f);
  assert(w.has(foe, EffectType::Vulnerable));
  assert(!w.has(other, EffectType::Vulnerable));  // one target, not a cone
}

// ---- Kade ---------------------------------------------------------------

// Kade's auto-attack is two leaps every time: in, slamming a mirror at the
// target's feet (a new one with no mirror near: a charge spent), then away,
// blasting the mirror so the shot ricochets into the target (a stun).
void test_Kade_AutoAttack_LeapsInSlamsLeapsAwayAndBlasts() {
  World w(Arena::CharacterId::Kade);
  uint32_t foe = w.foe(150.0f, 0.0f);
  w.target = foe;
  bool stunned = false, wentIn = false;
  for (int i = 0; i < 40; i++) {
    w.drive(TICK_MS, 0, 0.0f, -300.0f);
    // The client names the target through its own wind-up.
    if (i > 0 && w.hero().swingReleaseMs <= 0.0f) w.target = 0;
    wentIn |= w.hero().x > 60.0f;
    stunned |= w.has(foe, EffectType::Stunned);
  }
  assert(w.swings() == 1);
  assert(w.count(GameEventKind::AttackCancelled) == 0);
  assert(wentIn);                    // leap 1: in
  assert(w.hero().x < 20.0f);        // leap 2: back out
  uint32_t mirror = static_cast<uint32_t>(w.hero().kitCounter[0]);
  assert(mirror != 0 && w.combat.findZone(mirror));
  assert(w.hero().kitCounter[3] == 1);  // a charge spent
  assert(stunned);
}

// A ground click during the wind-up (even mid leap-in) aims the leap away
// instead of cancelling it, like Kalista's hop.
void test_Kade_MoveDuringWindUpAimsTheLeap() {
  World w(Arena::CharacterId::Kade);
  uint32_t foe = w.foe(150.0f, 0.0f);
  w.target = foe;
  w.drive(TICK_MS, 0, 0.0f, -300.0f);
  assert(w.hero().swingReleaseMs > 0.0f);
  assert(w.combat.steerOrCancelSwing(w.hero(), 0.0f, 1.0f));  // south
  assert(w.hero().swingReleaseMs > 0.0f);  // not cancelled
  w.drive(700.0f, 0, 0.0f, -300.0f);
  assert(w.count(GameEventKind::AttackCancelled) == 0);
  assert(w.hero().y > 100.0f);
}

// With one of his mirrors near the target, he slams that one: no new
// mirror, no charge, the same two leaps and the stun.
void test_Kade_MirrorNearby_SlamsTheSameMirror() {
  World w(Arena::CharacterId::Kade);
  uint32_t foe = w.foe(150.0f, 0.0f);
  w.target = foe;
  w.drive(700.0f, 0, 0.0f, -300.0f);  // the first: a mirror at its feet
  const AbilitySystem::Zone* m =
      w.combat.findZone(static_cast<uint32_t>(w.hero().kitCounter[0]));
  assert(m);
  w.enemy(foe).x = m->x + 20.0f;
  w.enemy(foe).y = m->y;
  w.hero().x = m->x - 130.0f;
  w.hero().y = m->y;
  w.hero().forcedMs = 0.0f;
  w.hero().cooldownMs[0] = 0.0f;
  w.hero().actionLockMs = 0.0f;
  w.effects.clearEntity(foe, true);
  int charges = w.hero().kitCounter[3];
  int casts = w.swings();
  bool stunned = false;
  for (int i = 0; i < 30; i++) {
    w.drive(TICK_MS, 0, 0.0f, -300.0f);
    stunned |= w.has(foe, EffectType::Stunned);
  }
  assert(w.swings() >= casts + 1);
  assert(w.hero().kitCounter[3] == charges);  // no charge spent
  assert(stunned);
}

// Attack-move: LMB down pins a mirror, up sets it, and a shot leaps off it
// into an enemy near it. RMB on the mirror bounces his shot off it too.
void test_Kade_MirrorFromAttackMove_AndShotsOffIt() {
  World w(Arena::CharacterId::Kade);
  w.drive(TICK_MS * 3, PRIMARY, 150.0f, 0.0f);   // pin
  w.drive(TICK_MS * 3, PRIMARY, 150.0f, -100.0f);  // turn the glass
  uint32_t near = w.foe(150.0f, 120.0f);
  // Let go: it stands, then he blasts it and the shot stuns the enemy.
  bool shot = false;
  for (int i = 0; i < 45; i++) {
    w.drive(TICK_MS, 0, 150.0f, -100.0f);
    shot |= w.has(near, EffectType::Stunned);
  }
  uint32_t mirror = static_cast<uint32_t>(w.hero().kitCounter[0]);
  assert(mirror != 0 && w.combat.findZone(mirror));
  assert(shot);

  // RMB on the mirror: plant, blast it, the shot carries on to the enemy.
  w.effects.clearEntity(near, true);
  w.hero().cooldownMs[0] = 0.0f;
  int casts = w.swings();  // setting the mirror counts as a cast too
  w.target = mirror;
  w.controlFlags = ControlFlags::TargetMirror;
  bool bounced = false;
  for (int i = 0; i < 30; i++) {
    w.drive(TICK_MS, 0, 0.0f, -300.0f);
    bounced |= w.has(near, EffectType::Stunned);
  }
  assert(w.swings() >= casts + 1);
  assert(bounced);
}

// Mirror chains: the fewest hops, each at most the reach.
void test_Kade_MirrorChainSearch() {
  using Arena::KadeMode::ChainPoint;
  std::vector<ChainPoint> m = {{400.0f, 0.0f}, {200.0f, 0.0f}};
  std::vector<int> path;
  assert(Arena::KadeMode::mirrorChain(0.0f, 0.0f, 600.0f, 0.0f, 12.0f, m,
                                      240.0f, path));
  assert(path.size() == 2 && path[0] == 1 && path[1] == 0);  // near one first
  // Too far past the last mirror: no chain.
  assert(!Arena::KadeMode::mirrorChain(0.0f, 0.0f, 900.0f, 0.0f, 12.0f, m,
                                       240.0f, path));
  // A gap too wide between mirrors breaks it.
  std::vector<ChainPoint> gap = {{200.0f, 0.0f}, {600.0f, 0.0f}};
  assert(!Arena::KadeMode::mirrorChain(0.0f, 0.0f, 800.0f, 0.0f, 12.0f, gap,
                                       240.0f, path));
  // One hop when one will do.
  std::vector<ChainPoint> three = {{200.0f, 0.0f}, {380.0f, 0.0f},
                                   {200.0f, 100.0f}};
  assert(Arena::KadeMode::mirrorChain(0.0f, 0.0f, 420.0f, 0.0f, 12.0f, three,
                                      240.0f, path));
  assert(path.size() == 1 && path[0] == 0);
}

// RMB on an enemy far out of his reach that a chain of his mirrors reaches:
// he stays put, plants, and the shot ricochets through them into it.
void test_Kade_ShootsThroughAChainOfMirrors() {
  World w(Arena::CharacterId::Kade);
  // Two mirrors in a line east of him (set with attack-move, from where he
  // stands; he is put back after each).
  auto setMirror = [&](float x) {
    w.hero().x = x - 120.0f;
    w.hero().y = 0.0f;
    w.drive(TICK_MS * 2, PRIMARY, x, 0.0f);
    w.drive(700.0f, 0, x, 0.0f);
    w.hero().x = 0.0f;
    w.hero().y = 0.0f;
    w.hero().forcedMs = 0.0f;
    w.hero().cooldownMs[0] = 0.0f;
  };
  setMirror(200.0f);
  setMirror(420.0f);
  assert(w.hero().kitCounter[0] != 0 && w.hero().kitCounter[1] != 0);
  uint32_t far = w.foe(620.0f, 0.0f);
  w.effects.clearEntity(far, true);
  w.target = far;
  bool stunned = false;
  for (int i = 0; i < 30; i++) {
    w.drive(TICK_MS, 0, 0.0f, -300.0f);
    stunned |= w.has(far, EffectType::Stunned);
  }
  assert(stunned);
  assert(w.hero().x < 10.0f);  // he did not walk or leap to it
}

// ---- click orders ---------------------------------------------------------

void test_Orders_MoveArrivesAndEnds() {
  Orders::Order order = Orders::moveTo(100.0f, 0.0f);
  std::vector<Orders::Foe> none;
  float x = 0.0f;
  for (int i = 0; i < 100 && order.kind != Orders::Kind::None; i++) {
    Orders::Steer s = Orders::step(order, x, 0.0f, 80.0f, none);
    assert(s.attackTargetId == 0);
    x += s.dirX * 4.0f;
  }
  assert(order.kind == Orders::Kind::None);
  assert(std::abs(x - 100.0f) <= Orders::ARRIVE_DISTANCE);
}

void test_Orders_AttackChasesThenStandsAndNamesTheTarget() {
  std::vector<Orders::Foe> foes = {{7, 200.0f, 0.0f, 12.0f}};
  Orders::Order order = Orders::attack(7);
  const float range = 80.0f;
  float x = 0.0f;
  // Out of range: walk at it without naming it (no swing mid-stride).
  Orders::Steer s = Orders::step(order, x, 0.0f, range, foes);
  assert(s.dirX > 0.99f && s.attackTargetId == 0);
  while (s.moving()) {
    x += s.dirX * 4.0f;
    s = Orders::step(order, x, 0.0f, range, foes);
  }
  // In range: stand and name it.
  assert(s.attackTargetId == 7);
  float gap = 200.0f - x - 12.0f;
  assert(gap <= range - Arena::Tuning::ATTACK_RANGE_MARGIN);
  // A small step back by the target does not break the streak...
  foes[0].x += Arena::Tuning::ATTACK_RANGE_MARGIN * 0.5f;
  s = Orders::step(order, x, 0.0f, range, foes);
  assert(!s.moving() && s.attackTargetId == 7);
  // ...leaving the range does.
  foes[0].x += Arena::Tuning::ATTACK_RANGE_MARGIN * 2.0f;
  s = Orders::step(order, x, 0.0f, range, foes);
  assert(s.moving() && s.attackTargetId == 0);
  // Dead or gone: the order ends.
  foes.clear();
  s = Orders::step(order, x, 0.0f, range, foes);
  assert(!s.moving() && order.kind == Orders::Kind::None);
}

void test_Orders_AttackMovePicksUpFoesOnTheWay() {
  const float range = 80.0f;
  std::vector<Orders::Foe> foes = {{3, 300.0f, 150.0f, 12.0f}};
  Orders::Order order = Orders::attackMoveTo(600.0f, 0.0f);
  float x = 0.0f;
  Orders::Steer s = Orders::step(order, x, 0.0f, range, foes);
  assert(s.dirX > 0.99f && order.targetId == 0); // nobody in reach yet
  int engagedAt = -1;
  for (int i = 0; i < 200; i++) {
    x += s.dirX * 4.0f;
    s = Orders::step(order, x, 0.0f, range, foes);
    if (order.targetId == 3) {
      engagedAt = i;
      break;
    }
  }
  assert(engagedAt >= 0);
  assert(s.dirY > 0.0f); // turned toward it
  // Killed: carry on to the destination.
  foes.clear();
  s = Orders::step(order, x, 0.0f, range, foes);
  assert(order.kind == Orders::Kind::AttackMove && order.targetId == 0);
  assert(s.dirX > 0.99f);
}

void test_Orders_StuckWalkIsDropped() {
  Orders::Order order = Orders::moveTo(500.0f, 0.0f);
  std::vector<Orders::Foe> none;
  int ticks = 0;
  while (order.kind != Orders::Kind::None && ticks < 200) {
    Orders::step(order, 0.0f, 0.0f, 80.0f, none); // a rock: no progress
    ticks++;
  }
  assert(order.kind == Orders::Kind::None);
  assert(ticks <= Orders::STALL_TICKS + 2);
}

void test_Orders_FoePicking() {
  std::vector<Orders::Foe> foes = {{1, 0.0f, 0.0f, 12.0f},
                                   {2, 100.0f, 0.0f, 30.0f}};
  assert(Orders::foeAt(foes, 5.0f, 5.0f) == 1);
  assert(Orders::foeAt(foes, 70.0f + 1.0f, 0.0f) == 2); // on the big one's edge
  assert(Orders::foeAt(foes, 50.0f, 200.0f) == 0);
  assert(Orders::nearestFoe(foes, 60.0f, 0.0f, 50.0f) == 2);
  assert(Orders::nearestFoe(foes, 500.0f, 0.0f, 50.0f) == 0);
}

// Tab: nearest first, then outward, wrapping; only within reach.
void test_Orders_TabCyclesByDistance() {
  std::vector<Orders::Foe> foes = {{1, 300.0f, 0.0f, 12.0f},
                                   {2, 100.0f, 0.0f, 12.0f},
                                   {3, 200.0f, 0.0f, 12.0f},
                                   {4, 5000.0f, 0.0f, 12.0f}};
  const float reach = 700.0f;
  uint32_t t = Orders::cycleFoe(foes, 0.0f, 0.0f, 0, reach);
  assert(t == 2);
  t = Orders::cycleFoe(foes, 0.0f, 0.0f, t, reach);
  assert(t == 3);
  t = Orders::cycleFoe(foes, 0.0f, 0.0f, t, reach);
  assert(t == 1);
  t = Orders::cycleFoe(foes, 0.0f, 0.0f, t, reach);
  assert(t == 2); // wrapped; 4 is out of reach
  std::vector<Orders::Foe> none;
  assert(Orders::cycleFoe(none, 0.0f, 0.0f, 2, reach) == 0);
}

// Through its own wind-up the hero stands and keeps the target named, even
// if it stepped out of reach; a fresh move order is never held.
void test_Orders_HoldThroughTheWindUp() {
  std::vector<Orders::Foe> foes = {{9, 300.0f, 0.0f, 12.0f}};
  Orders::Order order = Orders::attack(9);
  Orders::Steer s = Orders::step(order, 0.0f, 0.0f, 80.0f, foes);
  assert(s.moving() && s.attackTargetId == 0); // would chase
  Orders::holdForSwing(order, s);
  assert(!s.moving() && s.attackTargetId == 9);

  Orders::Order walk = Orders::moveTo(500.0f, 0.0f);
  s = Orders::step(walk, 0.0f, 0.0f, 80.0f, foes);
  Orders::holdForSwing(walk, s);
  assert(s.moving() && s.attackTargetId == 0);
}

// A wall from y = -200 to 200 at x = 100..140 between the hero and the
// goal: the path goes round its end, and every leg is walkable.
bool wallBlocked(float x, float y) {
  const float r = 20.0f;
  return x + r > 100.0f && x - r < 140.0f && y + r > -200.0f && y - r < 200.0f;
}

void test_Path_GoesAroundAWall() {
  Path::BlockedFn blocked = wallBlocked;
  std::vector<Path::Point> path = Path::find(0.0f, 0.0f, 300.0f, 0.0f, blocked);
  assert(!path.empty());
  assert(std::abs(path.back().x - 300.0f) < 1.0f &&
         std::abs(path.back().y) < 1.0f);
  float x = 0.0f, y = 0.0f;
  bool rounded = false;
  for (const Path::Point &p : path) {
    assert(Path::clearLine(x, y, p.x, p.y, blocked));
    if (std::abs(p.y) > 200.0f) rounded = true;
    x = p.x;
    y = p.y;
  }
  assert(rounded);
  // Pulled tight: a couple of corners, not a staircase of cells.
  assert(path.size() <= 4);

  // A clear line is a single leg straight to the goal.
  std::vector<Path::Point> straight =
      Path::find(0.0f, 300.0f, 300.0f, 300.0f, blocked);
  assert(straight.size() == 1);
}

// Clicking on something solid walks to the nearest open ground instead.
void test_Path_UnreachableGoalGetsAsCloseAsItCan() {
  Path::BlockedFn blocked = wallBlocked;
  std::vector<Path::Point> path = Path::find(0.0f, 0.0f, 120.0f, 0.0f, blocked);
  assert(!path.empty());
  assert(!blocked(path.back().x, path.back().y));
  assert(Orders::distance(path.back().x, path.back().y, 120.0f, 0.0f) < 70.0f);
}

// A move order with collision walks round the wall and arrives, through
// the same steering a player's click uses.
void test_Orders_MoveWalksAroundAWall() {
  Path::BlockedFn blocked = wallBlocked;
  Orders::Order order = Orders::moveTo(300.0f, 0.0f);
  std::vector<Orders::Foe> none;
  float x = 0.0f, y = 0.0f;
  int ticks = 0;
  while (order.kind != Orders::Kind::None && ticks < 2000) {
    Orders::Steer s = Orders::step(order, x, y, 80.0f, none, &blocked);
    float nx = x + s.dirX * 4.0f, ny = y + s.dirY * 4.0f;
    assert(!blocked(nx, ny));  // it never walks into the wall
    x = nx;
    y = ny;
    ticks++;
  }
  assert(Orders::distance(x, y, 300.0f, 0.0f) <= Orders::ARRIVE_DISTANCE + 4.0f);
}

// A click on the body counts, not just at the feet: the cursor's ground
// point is above the feet (the screen's up) when you click a chest.
void test_Orders_BodyPicking() {
  std::vector<Orders::Foe> foes = {{1, 0.0f, 0.0f, 12.0f}};
  assert(Orders::pickFoe(foes, 0.0f, 0.0f) == 1);     // feet
  assert(Orders::pickFoe(foes, 4.0f, -35.0f) == 1);   // chest
  assert(Orders::pickFoe(foes, 0.0f, -60.0f) == 1);   // head
  assert(Orders::pickFoe(foes, 30.0f, -20.0f) == 1);  // just beside: generous
  // Between outstretched arms, at the corner of its box: still it.
  assert(Orders::pickFoe(foes, 45.0f, -75.0f) == 1);
  assert(Orders::pickFoe(foes, 0.0f, -110.0f) == 0);  // well above it
  assert(Orders::pickFoe(foes, 90.0f, 0.0f) == 0);    // well beside it
  // Two side by side: the nearer body wins.
  foes.push_back({2, 40.0f, 0.0f, 12.0f});
  assert(Orders::pickFoe(foes, 34.0f, -25.0f) == 2);
}

// RMB on an enemy, it dies: you stop where you are.
void test_Orders_AttackEndsWhenTheTargetDies() {
  std::vector<Orders::Foe> foes = {{5, 400.0f, 0.0f, 12.0f}};
  Orders::Order order = Orders::attack(5);
  Orders::Steer s = Orders::step(order, 0.0f, 0.0f, 80.0f, foes);
  assert(s.moving());
  foes.clear();  // killed by someone else on the way
  s = Orders::step(order, 40.0f, 0.0f, 80.0f, foes);
  assert(!s.moving() && order.kind == Orders::Kind::None);
}

} // namespace

int main() {
  Logger::init();
  test_InstantAttack_RepeatsUntilCleared();
  test_RangeIsChecked_WithSlack();
  test_WindUp_CancelBeforeReleaseRefunds();
  test_WindUp_AfterReleaseTheHitStands();
  test_CancelSwing_IsTheMoveOrder();
  test_StunBeforeReleaseCancels();
  test_ModernControls_RootUntilTheSwingEnds();
  test_Shots_LeadAMovingTarget();
  test_UnconvertedKitsKeepThePressedLmb();
  test_RemainingRosterKitsUseTargetedAutoAttacks();
  test_RelicSelectionAndStanceSwitching();
  test_FaganRelicsCoverAllFourRoles();
  test_WingersCanAutoAttackAnAlly();
  test_SanctuaryTotemCanBeReclaimedFromTheGroundAndAnAlly();
  test_MilesCanStayInAndLeaveAnAlly();
  test_StitchesWoundsAnAllyWhenPatchingAtFullHealth();
  test_FaganCanSwitchDirectlyBetweenRelics();
  test_SovereignDomainPersistsAndRefreshesTaunt();
  test_MordrynEruptsAndStaysInDemonForm();
  test_MilesLeavesWhenTheHostDies();
  test_ElianaHealsFromAnAllysHit();
  test_ValthorProtectsAnAllyBehindHisBarrier();
  test_Presidente_AutoAttackGrabsIntoATieUp();
  test_Presidente_LatigoWhipsIntoTheTarget();
  test_Presidente_AttackMoveThrowsAtTheSpot();
  test_Presidente_PesadoRunsGrabsAndCarries();
  test_Presidente_RanaBombaOutOfTheRun();
  test_Presidente_ChopIsTargeted();
  test_Kade_AutoAttack_LeapsInSlamsLeapsAwayAndBlasts();
  test_Kade_MoveDuringWindUpAimsTheLeap();
  test_Kade_MirrorNearby_SlamsTheSameMirror();
  test_Kade_MirrorChainSearch();
  test_Kade_ShootsThroughAChainOfMirrors();
  test_Kade_MirrorFromAttackMove_AndShotsOffIt();
  test_Orders_MoveArrivesAndEnds();
  test_Orders_AttackChasesThenStandsAndNamesTheTarget();
  test_Orders_AttackMovePicksUpFoesOnTheWay();
  test_Orders_StuckWalkIsDropped();
  test_Orders_FoePicking();
  test_Orders_TabCyclesByDistance();
  test_Orders_HoldThroughTheWindUp();
  test_Path_GoesAroundAWall();
  test_Path_UnreachableGoalGetsAsCloseAsItCan();
  test_Orders_MoveWalksAroundAWall();
  test_Orders_BodyPicking();
  test_Orders_AttackEndsWhenTheTargetDies();
  test_StitchesShrugOffDoesNotBleedHimOut();
  test_StitchesFleshWoundAndLetMeSeeThat();
  std::cout << "Auto-attack tests passed" << std::endl;
  return 0;
}
