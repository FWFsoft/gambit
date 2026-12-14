// Damage prevented scoring (specs/scoring-and-economy.md, "Damage
// Prevented"): enemy damage a hero keeps off a crewmate scores for that
// hero, keeping it off yourself scores a fraction, damage heroes do to
// themselves never counts, a window cap stops farming, and a save (a hit
// that would have downed a crewmate without the help) scores once per
// cooldown.

#include <cassert>
#include <cmath>
#include <iostream>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Logger.h"

namespace {

namespace T = Arena::Tuning;
namespace C = Arena::CharacterId;
using Arena::EnemyKind;
using Prevent = AbilitySystem::Prevent;

constexpr float TICK_MS = 1000.0f / 60.0f;
// Hero ids well clear of enemy ids (enemies count up from 1).
constexpr uint32_t HELPER = 101;
constexpr uint32_t TARGET = 102;
constexpr float HEAL_RATE = 0.25f;  // SCORE_PER_HEAL in AbilitySystem.cpp

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  AbilitySystem combat;
  uint32_t grunt = 0;

  World()
      : combat(players, &enemies, &effects, nullptr, 8000.0f, 8000.0f,
               [](const GameEventPacket&) {}) {
    enemies.setCombat(&combat);
    add(HELPER, C::Zephyr, 0.0f);
    add(TARGET, C::Isaac, 2000.0f);
    grunt = enemies.spawn(EnemyKind::VenoxaridGrunt, 3000.0f, 3000.0f);
    assert(grunt != 0 && grunt != HELPER && grunt != TARGET);
  }
  void add(uint32_t id, uint32_t character, float x) {
    Player p;
    p.id = id;
    p.characterId = character;
    p.health = p.maxHealth = 1000.0f;
    p.x = x;
    p.y = 0.0f;
    players[id] = p;
  }
  Player& helper() { return players[HELPER]; }
  // A shield on the target granted by the helper (in play, shieldBy is the
  // hero whose ability is running when it is granted).
  void shieldFromHelper(float amount) {
    combat.grantShield(target(), amount, 5000.0f);
    target().shieldBy = HELPER;
  }
  Player& target() { return players[TARGET]; }
  const AbilitySystem::Tally& tally(uint32_t id) {
    static const AbilitySystem::Tally none;
    auto it = combat.tallies().find(id);
    return it == combat.tallies().end() ? none : it->second;
  }
  float points(uint32_t id) { return tally(id).preventedPoints; }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) combat.update(TICK_MS);
  }
};

bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

void testAllyGuardScoresForWhoGaveIt() {
  World w;
  w.combat.applyToPlayer(w.target(), EffectType::Guard, 2, HELPER);
  w.combat.damagePlayer(w.target(), 100.0f, w.grunt);
  const float kept = w.tally(HELPER).prevented[static_cast<int>(Prevent::Guard)];
  assert(kept > 0.0f);
  assert(near(w.points(HELPER), kept * HEAL_RATE * T::PREVENTED_SHARE));
  assert(w.points(TARGET) == 0.0f);
  assert(w.helper().preventedPoints == w.points(HELPER));
  std::cout << "  ok: an ally's Guard scores for the ally who gave it\n";
}

void testOwnGuardScoresAFraction() {
  World w;
  w.combat.applyToPlayer(w.target(), EffectType::Guard, 2, TARGET);
  w.combat.damagePlayer(w.target(), 100.0f, w.grunt);
  const float kept = w.tally(TARGET).preventedSelf;
  assert(kept > 0.0f);
  assert(near(w.points(TARGET),
              kept * HEAL_RATE * T::PREVENTED_SHARE * T::PREVENTED_SELF_SHARE));
  std::cout << "  ok: your own Guard scores at the self share\n";
}

void testAllyShieldScoresForWhoGrantedIt() {
  World w;
  w.shieldFromHelper(40.0f);
  w.combat.damagePlayer(w.target(), 100.0f, w.grunt);
  const float kept =
      w.tally(HELPER).prevented[static_cast<int>(Prevent::Shield)];
  assert(near(kept, 40.0f));
  assert(w.points(TARGET) == 0.0f);
  std::cout << "  ok: a shield scores for the ally who granted it\n";
}

void testHeroDamageNeverCounts() {
  World w;
  w.shieldFromHelper(40.0f);
  // No enemy behind it (a kit's health cost, the zone), and a crewmate's
  // hit passed on: neither is enemy damage kept off anyone.
  w.combat.damagePlayer(w.target(), 20.0f, 0);
  w.combat.damagePlayer(w.target(), 20.0f, w.grunt, DamageFlag::Shared);
  assert(w.points(HELPER) == 0.0f);
  assert(w.tally(HELPER).prevented[static_cast<int>(Prevent::Shield)] == 0.0f);
  std::cout << "  ok: damage with no enemy behind it never scores\n";
}

void testCleanseOnlyAnEnemysWound() {
  World w;
  // An enemy's Wound: purifying it scores what it had left to tick.
  w.combat.applyToPlayer(w.target(), EffectType::Wound, 4, w.grunt);
  w.combat.purifyDebuffs(HELPER, TARGET, false);
  const float kept =
      w.tally(HELPER).prevented[static_cast<int>(Prevent::Cleanse)];
  const float full = 4 * EffectRegistry::get(EffectType::Wound).baseIntensity *
                     EffectRegistry::get(EffectType::Wound).baseDuration /
                     1000.0f;
  assert(kept > 0.0f && kept <= full + 0.01f);
  // A hero's own Wound (Stitches' fuel, Patch Up): cleansing it scores
  // nothing, however much is on.
  World own;
  own.combat.applyToPlayer(own.target(), EffectType::Wound, 10, TARGET);
  own.combat.purifyDebuffs(HELPER, TARGET, false);
  own.combat.applyToPlayer(own.target(), EffectType::Wound, 10, HELPER);
  own.combat.creditCleanse(HELPER, TARGET, EffectType::Wound);
  assert(own.points(HELPER) == 0.0f);
  std::cout << "  ok: cleansing scores an enemy's Wound, never a hero's\n";
}

void testCleanseCreditedOnce() {
  World w;
  const auto& def = EffectRegistry::get(EffectType::Wound);
  const float cap = 4 * def.baseIntensity * def.baseDuration / 1000.0f;
  auto kept = [&] {
    return w.tally(HELPER).prevented[static_cast<int>(Prevent::Cleanse)];
  };
  // One application, cleansed (the effect is gone, so a second cast finds
  // nothing) and then re-applied straight away: the same stretch of time
  // is not credited again.
  w.combat.applyToPlayer(w.target(), EffectType::Wound, 4, w.grunt);
  w.combat.creditCleanse(HELPER, TARGET, EffectType::Wound);
  const float first = kept();
  assert(first > 0.0f && first <= cap + 0.01f);
  w.combat.creditCleanse(HELPER, TARGET, EffectType::Wound);  // twice
  assert(near(kept(), first));
  // A second cast a second later, same stacks, refreshed or not: still the
  // same stretch of time, bar the one new second of look-ahead.
  w.run(1000.0f);
  w.effects.mutableEffects(TARGET, false)
      .findEffect(EffectType::Wound)
      ->remainingDuration -= 1000.0f;
  w.combat.creditCleanse(HELPER, TARGET, EffectType::Wound);
  // Only the one new second of the look-ahead, for the same four stacks.
  const float second = first + 4 * def.baseIntensity * 1.0f;
  assert(near(kept(), second));
  // Two stacks added on top (and the timer back to full): the new stacks
  // for the overlap and every stack for the one new second, nothing more.
  w.combat.applyToPlayer(w.target(), EffectType::Wound, 2, w.grunt);
  w.combat.creditCleanse(HELPER, TARGET, EffectType::Wound);
  const float most = (2 * def.baseDuration / 1000.0f + 6 * 1.0f) *
                     def.baseIntensity;
  assert(kept() > second && kept() <= second + most + 0.5f);
  std::cout << "  ok: a Wound cleansed twice or refreshed is credited once, "
               "capped\n";
}

void testWindowCap() {
  World w;
  // Far more than the cap in one window: the rest is held back.
  for (int i = 0; i < 10; i++) {
    w.combat.creditPrevented(HELPER, w.target(), 1000.0f, Prevent::Shield);
  }
  assert(near(w.points(HELPER), T::PREVENTED_CAP_POINTS));
  assert(w.tally(HELPER).preventedCapped > 0.0f);
  // A new window: it can score again.
  w.run(T::PREVENTED_CAP_WINDOW_MS + 100.0f);
  w.combat.creditPrevented(HELPER, w.target(), 1000.0f, Prevent::Shield);
  assert(near(w.points(HELPER), 2.0f * T::PREVENTED_CAP_POINTS));
  std::cout << "  ok: no more than the cap per window\n";
}

void testTauntScoresAsHelp() {
  World w;
  w.enemies.taunt(w.grunt, TARGET, 3000.0f);
  w.combat.damagePlayer(w.target(), 100.0f, w.grunt);
  const float kept = w.tally(TARGET).prevented[static_cast<int>(Prevent::Taunt)];
  assert(kept > 0.0f);
  assert(w.tally(TARGET).preventedSelf == 0.0f);
  assert(near(w.points(TARGET), kept * HEAL_RATE * T::PREVENTED_SHARE));
  std::cout << "  ok: a hit a taunted enemy lands on its taunter scores "
               "in full\n";
}

void testSaveOncePerCooldown() {
  World w;
  w.target().health = 30.0f;
  // Without the 40 shield, 60 would down them; with it they keep 10.
  w.shieldFromHelper(40.0f);
  w.combat.damagePlayer(w.target(), 60.0f, w.grunt);
  assert(w.target().health > 0.0f);
  assert(w.helper().saves == 1);
  assert(w.tally(HELPER).saves == 1);
  // Again straight away: no second save inside the cooldown.
  w.target().health = 30.0f;
  w.shieldFromHelper(40.0f);
  w.combat.damagePlayer(w.target(), 60.0f, w.grunt);
  assert(w.helper().saves == 1);
  // A crewmate's heal just before counts too, once the cooldown is over.
  w.run(T::SAVE_COOLDOWN_MS + 100.0f);
  w.target().health = 10.0f;
  w.combat.healPlayer(HELPER, w.target(), 40.0f);  // 10 -> 50
  w.combat.damagePlayer(w.target(), 45.0f, w.grunt);
  assert(w.target().health > 0.0f);
  assert(w.helper().saves == 2);
  std::cout << "  ok: a save scores once per crewmate per cooldown\n";
}

void testNoSaveWhenNotLow() {
  World w;
  // They keep 600 of 1000 after the hit: a shield helped, but this is
  // not a save.
  w.shieldFromHelper(40.0f);
  w.combat.damagePlayer(w.target(), 40.0f, w.grunt);
  w.target().health = 700.0f;
  w.combat.damagePlayer(w.target(), 100.0f, w.grunt);
  assert(w.helper().saves == 0);
  std::cout << "  ok: no save above the low-health line\n";
}

void testNoSaveWhenTheyGoDownAnyway() {
  World w;
  w.target().health = 30.0f;
  w.shieldFromHelper(10.0f);
  w.combat.damagePlayer(w.target(), 100.0f, w.grunt);
  assert(w.helper().saves == 0);
  std::cout << "  ok: no save when they go down anyway\n";
}

// --- Crowd control credit (Tuning::CONTROL_SHARE) -------------------------

// The grunt next to the target, held by `by` with `type`, for `ms`.
void holdGrunt(World& w, EffectType type, uint32_t by, float x = 2030.0f) {
  Enemy* g = w.enemies.find(w.grunt);
  assert(g);
  g->x = x;
  g->y = 0.0f;
  w.combat.applyToEnemy(*g, type, 1, by, 5000.0f);
}
void tickEnemies(World& w, float ms) {
  for (float t = 0.0f; t < ms; t += TICK_MS) {
    w.enemies.update(TICK_MS, w.players, &w.effects);
  }
}

void testStunScoresForTheStunner() {
  World w;
  holdGrunt(w, EffectType::Stunned, HELPER);
  tickEnemies(w, 1000.0f);
  const float kept = w.tally(HELPER).prevented[static_cast<int>(Prevent::Stun)];
  const Arena::EnemyKindDef& def = Arena::enemyDef(EnemyKind::VenoxaridGrunt);
  const float expected = w.enemies.find(w.grunt)->damage * 1000.0f /
                         (def.windupMs + def.cooldownMs);
  assert(kept > 0.0f);
  assert(std::fabs(kept - expected) < expected * 0.05f &&
         "the hits it would have landed in that time");
  assert(near(w.points(HELPER), kept * HEAL_RATE * T::PREVENTED_SHARE));
  assert(w.points(TARGET) == 0.0f);
  std::cout << "  ok: a stun scores the hits it kept off a crewmate\n";
}

void testNoCreditWhenNoCrewmateIsThreatened() {
  World w;
  holdGrunt(w, EffectType::Stunned, HELPER, 6000.0f);  // far from everyone
  tickEnemies(w, 1000.0f);
  assert(w.points(HELPER) == 0.0f);
  std::cout << "  ok: holding an enemy nobody is near scores nothing\n";
}

void testControlOfYourselfScoresTheSelfShare() {
  World w;
  w.helper().x = 2030.0f;  // the only hero in reach is the one who stuns
  w.players.erase(TARGET);
  holdGrunt(w, EffectType::Stunned, HELPER, 2060.0f);
  tickEnemies(w, 1000.0f);
  const float kept = w.tally(HELPER).preventedSelf;
  assert(kept > 0.0f);
  assert(near(w.points(HELPER), kept * HEAL_RATE * T::PREVENTED_SHARE *
                                    T::PREVENTED_SELF_SHARE));
  std::cout << "  ok: control that only protects yourself earns the self share\n";
}

void testSlowCountsOnlyOnTheWayIn() {
  World w;
  // In reach: a slow does not stop an attack, so it earns nothing.
  holdGrunt(w, EffectType::Slow, HELPER, 2030.0f);
  tickEnemies(w, 500.0f);
  assert(w.points(HELPER) == 0.0f);
  // On its way in, it earns the share of the approach it lost.
  World v;
  Enemy* g = v.enemies.find(v.grunt);
  const float reach = g->attackRange + 15.0f;
  holdGrunt(v, EffectType::Slow, HELPER, 2000.0f + reach + g->speed * 0.5f);
  tickEnemies(v, 100.0f);
  assert(v.tally(HELPER).prevented[static_cast<int>(Prevent::Slow)] > 0.0f);
  std::cout << "  ok: a slow scores on the way in, not in reach\n";
}

void testTauntIsNotCreditedTwice() {
  World w;
  holdGrunt(w, EffectType::Stunned, TARGET);
  Enemy* g = w.enemies.find(w.grunt);
  g->tauntedBy = HELPER;
  g->tauntMs = 4000.0f;
  tickEnemies(w, 500.0f);
  // The stunner (TARGET) is credited for the stun; the taunter gets nothing
  // for the same time. Taunt scores only where a hit lands on the taunter.
  assert(w.tally(HELPER).prevented[static_cast<int>(Prevent::Taunt)] == 0.0f);
  assert(w.points(HELPER) == 0.0f);
  std::cout << "  ok: control and taunt are not double counted\n";
}

void testControlSharesTheWindowCap() {
  World w;
  holdGrunt(w, EffectType::Stunned, HELPER);
  w.combat.creditPrevented(HELPER, w.target(), 100000.0f, Prevent::Guard);
  const float before = w.points(HELPER);
  assert(near(before, T::PREVENTED_CAP_POINTS));
  tickEnemies(w, 1000.0f);
  assert(near(w.points(HELPER), before) && "the cap is one pool");
  assert(w.tally(HELPER).preventedCapped > 0.0f);
  std::cout << "  ok: crowd control credit shares the cap\n";
}

void testRatingIsScoreAgainstRolePar() {
  using Arena::Archetype;
  for (Archetype role : {Archetype::Defender, Archetype::Striker,
                         Archetype::Winger, Archetype::Playmaker}) {
    const float par = Arena::rolePar(role);
    assert(par > 0.0f);
    assert(Arena::ratingPercent(role, static_cast<int>(par)) == 100);
    assert(Arena::ratingPercent(role, 0) == 0);
    assert(Arena::ratingPercent(role, static_cast<int>(par * 2.0f)) == 200);
  }
  // The same score rates higher in a role whose par is lower.
  const int score = 1000;
  assert(Arena::rolePar(Archetype::Defender) < Arena::rolePar(Archetype::Playmaker));
  assert(Arena::ratingPercent(Archetype::Defender, score) >
         Arena::ratingPercent(Archetype::Playmaker, score));
  // By character: Isaac is a Winger, Suds a Defender.
  assert(Arena::ratingPercent(C::Isaac, 0, score) ==
         Arena::ratingPercent(Archetype::Winger, score));
  assert(Arena::ratingPercent(C::Suds, 0, score) ==
         Arena::ratingPercent(Archetype::Defender, score));
  std::cout << "  ok: rating is score against the role's par\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Damage prevented\n";
  testAllyGuardScoresForWhoGaveIt();
  testOwnGuardScoresAFraction();
  testAllyShieldScoresForWhoGrantedIt();
  testHeroDamageNeverCounts();
  testCleanseOnlyAnEnemysWound();
  testCleanseCreditedOnce();
  testWindowCap();
  testTauntScoresAsHelp();
  testSaveOncePerCooldown();
  testNoSaveWhenTheyGoDownAnyway();
  testNoSaveWhenNotLow();
  testStunScoresForTheStunner();
  testNoCreditWhenNoCrewmateIsThreatened();
  testControlOfYourselfScoresTheSelfShare();
  testSlowCountsOnlyOnTheWayIn();
  testTauntIsNotCreditedTwice();
  testControlSharesTheWindowCap();
  testRatingIsScoreAgainstRolePar();
  std::cout << "All damage prevented tests passed\n";
  return 0;
}
