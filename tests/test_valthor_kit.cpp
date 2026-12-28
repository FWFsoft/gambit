// Valthor, the Sovereign (docs/design/valthor-kit.md): the parts of the kit
// that are built, on the real combat systems. Numbers come from
// include/config/ValthorConfig.h.

#include <cassert>
#include <cmath>
#include <iostream>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "NetworkProtocol.h"
#include "config/ValthorConfig.h"

namespace {

namespace V = Config::Valthor;
using namespace Arena::Tuning;
using S = ValthorSource;

constexpr float TICK_MS = 1000.0f / 60.0f;
constexpr uint32_t LORD = 1, ALLY = 2;
constexpr uint8_t Q = InputButtons::Special;
constexpr uint8_t Wb = InputButtons::Secondary;
constexpr uint8_t E = InputButtons::Core;
constexpr uint8_t R = InputButtons::Ultimate;
constexpr uint8_t D = InputButtons::Flash;
constexpr uint8_t SHIFT = InputButtons::Mobility;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  AbilitySystem combat{players,
                       &enemies,
                       &effects,
                       nullptr,
                       8000.0f,
                       4000.0f,
                       [](const GameEventPacket&) {}};
  float aimX = 100.0f, aimY = 0.0f;

  World() {
    enemies.setCombat(&combat);
    for (uint32_t id : {LORD, ALLY}) {
      Player p;
      p.id = id;
      p.characterId =
          id == LORD ? Arena::CharacterId::Valthor : Arena::CharacterId::Mina;
      p.x = id == LORD ? 0.0f : -500.0f;
      players[id] = p;
      combat.applyKitStats(players[id]);
    }
    tick(0, 2);
  }
  Player& lord() { return players.at(LORD); }
  Player& ally() { return players.at(ALLY); }
  uint32_t foe(float x, float y) {
    const uint32_t id = enemies.spawn(Arena::EnemyKind::VenoxaridGrunt, x, y);
    Enemy& e = enemies.getEnemies().at(id);
    e.health = e.maxHealth = 50000.0f;
    return id;
  }
  Enemy& enemy(uint32_t id) { return enemies.getEnemies().at(id); }
  float lost(uint32_t id) { return enemy(id).maxHealth - enemy(id).health; }
  void tick(uint8_t buttons, int ticks) {
    for (int i = 0; i < ticks; i++) {
      combat.setInput(lord(), buttons, aimX, aimY);
      combat.update(TICK_MS);
      effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
      combat.settleDeaths();
    }
  }
  void run(float ms) { tick(0, static_cast<int>(std::lround(ms / TICK_MS))); }
  void press(uint8_t buttons) {
    while (lord().gcdMs > 0.0f || lord().actionLockMs > 0.0f) tick(0, 1);
    tick(buttons, 1);
    tick(0, 1);
  }
  S sigil(int i) { return valthorSigil(lord().kitMode, i); }
  bool sigils(S a, S b, S c) {
    return sigil(0) == a && sigil(1) == b && sigil(2) == c;
  }
  void promise(uint8_t a, uint8_t b, uint8_t c) {
    press(a);
    press(b);
    press(c);
    lord().hoverAllyId = ALLY;
    press(SHIFT | R);
    assert(lord().kitDetail & VALTHOR_PROMISED_BIT);
    assert(sigils(S::None, S::None, S::None));
  }
  void kill(uint32_t id) {
    players.at(id).intangibleMs = 0.0f;
    combat.damagePlayer(players.at(id), 100000.0f, 0);
  }
};

void test_SourcesHitTheTargetOnlyAndLeaveSigils() {
  World w;
  const uint32_t target = w.foe(150.0f, 0.0f);
  const uint32_t beside = w.foe(150.0f, 60.0f);
  w.aimX = 150.0f;
  w.press(Q);
  assert(w.lost(target) > 0.0f && w.lost(beside) == 0.0f);
  assert(w.sigils(S::None, S::None, S::Iron));
  w.lord().health = 100.0f;
  w.press(Wb);
  assert(w.lord().health > 100.0f);
  w.press(E);
  assert(w.sigils(S::Iron, S::Blood, S::Abyss));
  // A fourth pushes out the oldest.
  w.press(E);
  assert(w.sigils(S::Blood, S::Abyss, S::Abyss));
  assert(w.lost(beside) == 0.0f);
}

void test_SelectedTargetIsHitWithTheCursorAway() {
  World w;
  const uint32_t target = w.foe(150.0f, 0.0f);
  w.aimX = -400.0f;
  w.lord().selectedEnemyId = target;
  w.press(Q);
  assert(w.lost(target) > 0.0f);
}

void test_SigilsCanBePreparedWithNoEnemy() {
  World w;
  w.press(Q);
  w.press(Q);
  w.press(Wb);
  assert(w.sigils(S::Iron, S::Iron, S::Blood));
}

void test_TheDomainIsWhatMakesHimATank() {
  World w;
  const uint32_t foe = w.foe(100.0f, 0.0f);
  Player& lord = w.lord();
  const float in = w.combat.damagePlayer(lord, 40.0f, foe, DamageFlag::Melee);
  assert(std::fabs(in - 40.0f * V::DOMAIN_TAKEN) < 0.01f);
  assert(lord.shelterMs > 0.0f);
  w.combat.applyToPlayer(lord, EffectType::Stunned, 1, 0, 500.0f);
  assert(!w.effects.getPlayerEffects(LORD).hasEffect(EffectType::Stunned));

  // In a fight it stays where it is; outside it he is hit like anyone.
  w.enemy(foe).targetPlayerId = LORD;
  lord.x = 600.0f;
  w.run(200.0f);
  assert(std::fabs(lord.kitX) < 1.0f);
  const float out = w.combat.damagePlayer(lord, 40.0f, foe, DamageFlag::Melee);
  assert(std::fabs(out - 40.0f) < 0.01f);
  assert(lord.shelterMs <= 0.0f);

  // Shift+D sends it to him.
  w.enemy(foe).targetPlayerId = LORD;
  w.aimX = 600.0f;
  w.press(SHIFT | D);
  assert(std::fabs(lord.kitX - 600.0f) < 1.0f);
  assert(lord.shelterMs > 0.0f);
}

void test_TheDomainWalksWithHimBetweenFights() {
  World w;
  w.lord().x = 600.0f;
  w.run(50.0f);
  assert(w.lord().kitX == 600.0f);
}

void test_ThePortalDropsThemIntoTheDomain() {
  World w;
  const uint32_t a = w.foe(600.0f, 0.0f);
  const uint32_t b = w.foe(680.0f, 30.0f);
  const uint32_t away = w.foe(600.0f, 700.0f);
  w.aimX = 600.0f;
  w.press(SHIFT | Q);
  for (uint32_t id : {a, b}) {
    assert(std::hypot(w.enemy(id).x - w.lord().kitX,
                      w.enemy(id).y - w.lord().kitY) < V::DOMAIN_RADIUS);
    assert(w.enemy(id).airMs > 0.0f);
  }
  assert(w.enemy(away).y > 600.0f);
}

void test_AegisSwallowsOneHitAndKeepsIt() {
  World w;
  const uint32_t foe = w.foe(100.0f, 0.0f);
  const float before = w.lord().health;
  w.press(SHIFT | Wb);
  assert(w.lord().kitMode & VALTHOR_AEGIS_BIT);
  assert(w.combat.damagePlayer(w.lord(), 80.0f, foe) == 0.0f);
  assert(w.lord().health == before);
  w.tick(0, 1);
  assert(!(w.lord().kitMode & VALTHOR_AEGIS_BIT));
  assert(w.lord().kitMeter == 80);
  assert(w.combat.damagePlayer(w.lord(), 80.0f, foe) > 0.0f);
}

void test_RegentMakesTheAllyTheTank() {
  World w;
  const uint32_t foe = w.foe(100.0f, 0.0f);
  // No ally chosen: refused, and not spent.
  w.press(R);
  assert(w.lord().linkId == 0 && w.lord().cooldownMs[8] == 0.0f);
  w.enemy(foe).targetPlayerId = LORD;
  w.lord().hoverAllyId = ALLY;
  w.press(R);
  assert(w.lord().linkId == ALLY);
  assert(w.enemy(foe).tauntedBy == ALLY);
  const float theirs = w.combat.damagePlayer(w.ally(), 40.0f, foe);
  assert(std::fabs(theirs - 40.0f * V::DOMAIN_TAKEN) < 0.01f);
  w.run(150.0f);  // his own shelter has run out
  assert(std::fabs(w.combat.damagePlayer(w.lord(), 40.0f, foe) - 40.0f) <
         0.01f);
  w.run(V::REGENT_MS);
  assert(w.lord().linkId == 0);
  assert(w.combat.damagePlayer(w.ally(), 40.0f, foe) > 39.0f);
}

void test_HisOwnSpareWorksOnce() {
  World w;
  w.kill(LORD);
  assert(w.lord().isAlive());
  assert(w.lord().kitMode & VALTHOR_RETURNING_BIT);
  w.run(V::RETURN_MS + 50.0f);
  assert(std::fabs(w.lord().health - V::RETURN_HEALTH * w.lord().maxHealth) <
         1.0f);
  w.kill(LORD);
  assert(w.lord().isDead());
}

void test_AnAllysSpareComesBackByWhatHeSpent() {
  {
    World w;
    w.promise(Q, Wb, Q);
    w.kill(ALLY);
    assert(w.ally().isAlive());
    assert(w.ally().health < 0.1f * w.ally().maxHealth);
    assert(w.ally().shield > 0.9f * w.ally().maxHealth);
    w.run(V::IRON_SHIELD_MS + 100.0f);
    assert(w.ally().shield == 0.0f);
    w.kill(ALLY);
    assert(w.ally().isDead());  // one second life
  }
  {
    World w;
    w.promise(Wb, Wb, E);
    w.kill(ALLY);
    assert(w.ally().health > 0.99f * w.ally().maxHealth);
    w.run(3000.0f);
    assert(w.ally().health < 0.8f * w.ally().maxHealth);
  }
  {
    World w;
    w.promise(E, Q, E);
    w.kill(ALLY);
    assert(std::fabs(w.ally().health - 0.25f * w.ally().maxHealth) < 1.0f);
    assert(w.effects.getPlayerEffects(ALLY).hasEffect(EffectType::Empowered));
  }
  {
    World w;
    w.promise(Q, Wb, E);
    w.kill(ALLY);
    assert(w.ally().isAlive() && w.ally().shield > 0.0f);
  }
}

void test_AnAllysSpareNeedsThreeSigils() {
  World w;
  w.press(Q);
  w.press(Q);
  w.lord().hoverAllyId = ALLY;
  w.press(SHIFT | R);
  assert(!(w.lord().kitDetail & VALTHOR_PROMISED_BIT));
  assert(w.sigils(S::None, S::Iron, S::Iron));
  w.kill(ALLY);
  assert(w.ally().isDead());
}

}  // namespace

int main() {
  test_SourcesHitTheTargetOnlyAndLeaveSigils();
  test_SelectedTargetIsHitWithTheCursorAway();
  test_SigilsCanBePreparedWithNoEnemy();
  test_TheDomainIsWhatMakesHimATank();
  test_TheDomainWalksWithHimBetweenFights();
  test_ThePortalDropsThemIntoTheDomain();
  test_AegisSwallowsOneHitAndKeepsIt();
  test_RegentMakesTheAllyTheTank();
  test_HisOwnSpareWorksOnce();
  test_AnAllysSpareComesBackByWhatHeSpent();
  test_AnAllysSpareNeedsThreeSigils();
  std::cout << "Valthor kit: all tests passed\n";
  return 0;
}
