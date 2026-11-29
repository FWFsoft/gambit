// Threat (issue #106) on the real server systems: damage makes threat
// (more for a Defender), healing makes half as much on the enemies
// fighting the healed hero, threat fades, an enemy fights the top of its
// table and switches only to a clearly bigger threat, a taunt wins for its
// duration, Marked is a bonus, and ship raiders keep to the ship until
// someone makes them angry.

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

constexpr float TICK_MS = 1000.0f / 60.0f;
namespace T = Arena::Tuning;
using Arena::EnemyKind;
namespace C = Arena::CharacterId;

// Heroes: A (a Striker) near the enemy, B (a Playmaker) further, D a
// Defender, H a Winger.
constexpr uint32_t A = 1, B = 2, D = 3, H = 4;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  AbilitySystem combat;

  World()
      : combat(players, &enemies, &effects, nullptr, 8000.0f, 8000.0f,
               [](const GameEventPacket&) {}) {
    enemies.setCombat(&combat);
    add(A, C::Gravon, 220.0f, 0.0f);
    add(B, C::Zephyr, -400.0f, 0.0f);
  }
  void add(uint32_t id, uint32_t character, float x, float y) {
    Player p;
    p.id = id;
    p.characterId = character;
    p.health = p.maxHealth = 100000.0f;
    p.godMode = true;
    p.x = x;
    p.y = y;
    players[id] = p;
  }
  Enemy& at(uint32_t id) {
    Enemy* e = enemies.find(id);
    assert(e);
    return *e;
  }
  // A grunt that stays where it is (so distances hold), at the origin.
  uint32_t grunt() {
    uint32_t id = enemies.spawn(EnemyKind::VenoxaridGrunt, 0.0f, 0.0f);
    at(id).health = at(id).maxHealth = 1e7f;
    return id;
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      enemies.update(TICK_MS, players, &effects);
      // Pin it in place: these tests are about who, not where.
      for (auto& [id, e] : enemies.getEnemies()) {
        e.x = 0.0f;
        e.y = 0.0f;
      }
      for (auto& [id, p] : players) {
        p.x = id == A ? 220.0f : (id == B ? -400.0f : p.x);
        p.y = id == A || id == B ? 0.0f : p.y;
      }
    }
  }
  uint32_t targetOf(uint32_t id) { return at(id).targetPlayerId; }
  // Hero `id` holds `buttons` aimed at (aimX, aimY): abilities cast.
  void press(uint32_t id, uint8_t buttons, float aimX, float aimY, float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      combat.setInput(players[id], buttons, aimX, aimY);
      combat.update(TICK_MS);
      run(TICK_MS);
    }
  }
};

void testDamageMakesThreat() {
  World w;
  w.add(D, C::Suds, 0.0f, 300.0f);
  uint32_t e = w.grunt();
  w.combat.damageEnemy(A, w.at(e), 50.0f, 0);
  w.combat.damageEnemy(D, w.at(e), 50.0f, 0);
  const Enemy& g = w.at(e);
  float a = g.threatOf(A), d = g.threatOf(D);
  assert(a >= 50.0f);  // 50, or more on a crit
  // A Defender makes 1.5x threat for the same blow.
  for (const Enemy::ThreatEntry& t : g.threatTable) {
    if (t.playerId == D) assert(std::abs(t.threat - t.hitBy * T::THREAT_DEFENDER) < 0.01f);
    if (t.playerId == A) assert(std::abs(t.threat - t.hitBy) < 0.01f);
  }
  assert(d > 0.0f);
  std::cout << "  ok: damage makes threat, 1.5x for a Defender\n";
}

void testThreatDecays() {
  World w;
  uint32_t e = w.grunt();
  w.enemies.addThreat(e, A, 100.0f, 100.0f);
  w.run(T::THREAT_HALF_LIFE_MS);
  float left = w.at(e).threatOf(A);
  assert(left > 45.0f && left < 55.0f);
  std::cout << "  ok: threat halves every " << T::THREAT_HALF_LIFE_MS / 1000.0f
            << " s\n";
}

void testTopOfTableWithMargin() {
  World w;
  uint32_t e = w.grunt();
  w.run(100.0f);
  assert(w.targetOf(e) == A);  // no threat yet: the nearest
  // B, further away, hits it hard: it turns on B.
  w.enemies.addThreat(e, B, 100.0f, 100.0f);
  w.run(100.0f);
  assert(w.targetOf(e) == B);
  // A edges just past B: not enough to pull it back.
  float b = w.at(e).threatOf(B);
  w.enemies.addThreat(e, A, b * 1.02f, b * 1.02f);
  w.run(50.0f);
  assert(w.targetOf(e) == B);
  // A clearly passes B: it switches.
  w.enemies.addThreat(e, A, b * 0.5f, b * 0.5f);
  w.run(50.0f);
  assert(w.targetOf(e) == A);
  std::cout << "  ok: it fights the top of its table and switches only "
               "past a margin\n";
}

void testTauntWinsForItsDuration() {
  World w;
  uint32_t e = w.grunt();
  w.enemies.addThreat(e, A, 500.0f, 500.0f);
  w.run(50.0f);
  assert(w.targetOf(e) == A);
  w.enemies.taunt(e, B, 2000.0f);
  w.run(50.0f);
  assert(w.targetOf(e) == B);
  assert(w.at(e).threatOf(B) > w.at(e).threatOf(A));
  // A keeps hitting harder, but the taunt holds.
  w.enemies.addThreat(e, A, 2000.0f, 2000.0f);
  w.run(1500.0f);
  assert(w.targetOf(e) == B);
  // Once it runs out, A's threat wins it back.
  w.run(600.0f);
  assert(w.targetOf(e) == A);
  std::cout << "  ok: a taunt puts the taunter on top for its duration\n";
}

void testMarkedIsABonus() {
  World w;
  uint32_t e = w.grunt();
  w.enemies.addThreat(e, A, 40.0f, 40.0f);
  w.run(50.0f);
  assert(w.targetOf(e) == A);
  w.effects.applyEffect(B, EffectType::Marked, 1, 5000.0f, 0, w.players);
  w.enemies.addThreat(e, B, 30.0f, 30.0f);
  w.run(50.0f);
  // 30 x 1.5 + 30 = 75 beats A's ~40 (+ proximity).
  assert(w.targetOf(e) == B);
  std::cout << "  ok: Marked adds to a hero's threat\n";
}

void testHealingMakesThreat() {
  World w;
  w.add(H, C::Isaac, 0.0f, -300.0f);
  uint32_t e = w.grunt();
  w.run(50.0f);
  assert(w.targetOf(e) == A);
  w.players[A].health = 1000.0f;  // hurt, so the heal lands
  float applied = w.combat.healPlayer(H, w.players[A], 200.0f, false, false);
  assert(applied > 199.0f);
  float h = w.at(e).threatOf(H);
  assert(std::abs(h - 200.0f * T::THREAT_HEAL_RATE) < 0.5f);
  std::cout << "  ok: healing makes half as much threat on the enemies "
               "fighting the healed hero\n";
}

void testRaidersKeepToTheShip() {
  World w;
  w.enemies.setShip(0.0f, -900.0f, true);
  uint32_t e = w.enemies.spawn(EnemyKind::VenoxaridGrunt, 0.0f, 0.0f,
                               EnemySystem::SpawnOptions{true});
  w.at(e).health = w.at(e).maxHealth = 1e7f;
  w.run(50.0f);
  assert(w.targetOf(e) == 0);  // the ship, though A is near (not in its way)
  w.enemies.addThreat(e, A, T::THREAT_RAIDER_PEEL + 5.0f, 45.0f);
  w.run(50.0f);
  assert(w.targetOf(e) == A);
  std::cout << "  ok: a raider keeps to the ship until it is angry enough\n";
}

// Every Defender has a taunt: Volgore's Ferocious Bellow and Suds' Round's
// On Me! (Q) pull an enemy off a hero with far more threat on it.
void testDefendersTaunt() {
  for (uint32_t defender : {C::Volgore, C::Suds}) {
    World w;
    w.add(D, defender, 0.0f, 150.0f);
    uint32_t e = w.grunt();
    w.enemies.addThreat(e, A, 1000.0f, 1000.0f);
    w.run(50.0f);
    assert(w.targetOf(e) == A);
    // Volgore bellows around himself; Suds lobs his round at the enemy.
    w.press(D, InputButtons::Special, 0.0f, 0.0f, 50.0f);
    w.press(D, 0, 0.0f, 0.0f, 1200.0f);  // the brews land
    assert(w.at(e).tauntedBy == D);
    assert(w.targetOf(e) == D);
    assert((w.at(e).netFlags2 & EnemyFlags2::Taunted) != 0);
    // It lasts DEFENDER_TAUNT_MS. The taunt lifted the Defender's threat
    // above A's, so the enemy stays on them until A out-threatens them.
    w.run(T::DEFENDER_TAUNT_MS + 500.0f);
    assert(w.at(e).tauntedBy == 0);
    assert((w.at(e).netFlags2 & EnemyFlags2::Taunted) == 0);
    assert(w.targetOf(e) == D);
  }
  std::cout << "  ok: Volgore's bellow and Suds' round taunt\n";
}

void testCiviliansDropPropsOnce() {
  for (EnemyKind kind : {EnemyKind::VenoxaridGrandma, EnemyKind::VenoxaridKid,
                         EnemyKind::VenoxaridBusinessman}) {
    World w;
    w.players.erase(B);
    Player& player = w.players.at(A);
    player.x = 1500.0f;
    player.y = 1000.0f;
    const uint32_t id = w.enemies.spawn(kind, 1000.0f, 1000.0f);
    int drops = 0;
    w.enemies.setCivilianDropCallback([&](const Enemy& civilian) {
      assert(civilian.id == id);
      assert(civilian.x == 1000.0f && civilian.y == 1000.0f);
      ++drops;
    });
    auto tick = [&]() { w.enemies.update(TICK_MS, w.players, &w.effects); };
    auto hasDropped = [&]() {
      return (w.at(id).netFlags2 & EnemyFlags2::DroppedCivilianProps) != 0;
    };

    tick();
    assert(w.at(id).state == EnemyState::Idle && !hasDropped() && drops == 0);
    player.x = 1100.0f;
    tick();
    assert(w.at(id).state == EnemyState::Chase && w.at(id).vx < 0.0f);
    assert(w.targetOf(id) == 0 && hasDropped() && drops == 1);

    player.x = 1500.0f;
    tick();
    assert(w.at(id).state == EnemyState::Idle && hasDropped());
    player.x = 1100.0f;
    tick();
    assert(w.at(id).state == EnemyState::Chase && hasDropped() && drops == 1);
  }
  std::cout << "  ok: each civilian flees and drops props once\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Threat (issue #106)\n";
  testDamageMakesThreat();
  testThreatDecays();
  testTopOfTableWithMargin();
  testTauntWinsForItsDuration();
  testMarkedIsABonus();
  testHealingMakesThreat();
  testRaidersKeepToTheShip();
  testDefendersTaunt();
  testCiviliansDropPropsOnce();
  std::cout << "All threat tests passed\n";
  return 0;
}
