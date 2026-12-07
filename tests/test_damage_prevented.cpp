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

void testNoSaveWhenTheyGoDownAnyway() {
  World w;
  w.target().health = 30.0f;
  w.shieldFromHelper(10.0f);
  w.combat.damagePlayer(w.target(), 100.0f, w.grunt);
  assert(w.helper().saves == 0);
  std::cout << "  ok: no save when they go down anyway\n";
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
  testWindowCap();
  testTauntScoresAsHelp();
  testSaveOncePerCooldown();
  testNoSaveWhenTheyGoDownAnyway();
  std::cout << "All damage prevented tests passed\n";
  return 0;
}
