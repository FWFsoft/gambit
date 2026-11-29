// The Venoxarid Warden and its prisoners (issue #108) on the real server
// systems: prisoners trail it on chains and are not enemies (nothing hits
// or counts them); while any is chained the Warden takes 15% of every hit
// and its debuffs move onto a prisoner; a hero's heal beside a prisoner
// frees it, and it flees and is gone; with none left the
// Warden is exposed.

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

constexpr uint32_t W = 1, H = 2;  // a Winger and a Striker

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  AbilitySystem combat;
  uint32_t warden = 0;

  World()
      : combat(players, &enemies, &effects, nullptr, 8000.0f, 8000.0f,
               [](const GameEventPacket&) {}) {
    enemies.setCombat(&combat);
    add(W, C::Isaac, -900.0f, 0.0f);
    add(H, C::Gravon, -900.0f, 80.0f);
    EnemySystem::SpawnOptions options;
    options.prisoners = 3;
    warden = enemies.spawn(EnemyKind::VenoxaridWarden, 0.0f, 0.0f, options);
    at(warden).health = at(warden).maxHealth = 100000.0f;
  }
  void add(uint32_t id, uint32_t character, float x, float y) {
    Player p;
    p.id = id;
    p.characterId = character;
    p.health = p.maxHealth = 5000.0f;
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
  void tick() {
    combat.update(TICK_MS);
    enemies.update(TICK_MS, players, &effects);
    effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) tick();
  }
  std::vector<Enemy*> chained() { return enemies.chainedPrisoners(warden); }
};

void testChainedAndNotEnemies() {
  World w;
  assert(w.chained().size() == 3);
  assert(w.enemies.livingCount() == 1);  // only the Warden counts
  w.run(1500.0f);  // it walks toward the heroes; the prisoners trail it
  for (Enemy* p : w.chained()) {
    float d = std::hypot(p->x - w.at(w.warden).x, p->y - w.at(w.warden).y);
    assert(d < T::WARDEN_CHAIN + 40.0f);
  }
  // Area hits and damage go through prisoners as if they were not there.
  Enemy* p = w.chained()[0];
  int touched = 0;
  w.combat.enemiesInCircle(p->x, p->y, 10.0f, [&](Enemy& e) {
    touched += Arena::isPrisoner(e.type);
  });
  assert(touched == 0);
  float before = p->health;
  w.combat.damageEnemy(H, *p, 50.0f, 0);
  assert(p->health == before);
  std::cout << "  ok: prisoners trail on chains and are not enemies\n";
}

void testShieldedAndDebuffsMove() {
  World w;
  Enemy& warden = w.at(w.warden);
  float before = warden.health;
  w.combat.damageEnemy(H, warden, 100.0f, DamageFlag::ForceCrit * 0);
  float lost = before - warden.health;
  assert(lost > 0.0f && lost <= 100.0f * 2.0f * T::WARDEN_CHAINED_DAMAGE_TAKEN + 0.1f);
  w.combat.applyToEnemy(warden, EffectType::Vulnerable, 2, H);
  assert(!w.effects.getEnemyEffects(w.warden).hasEffect(EffectType::Vulnerable));
  int carrying = 0;
  for (Enemy* p : w.chained()) {
    carrying += w.effects.getEnemyEffects(p->id).hasEffect(EffectType::Vulnerable);
  }
  assert(carrying == 1);
  std::cout << "  ok: chained, it shrugs off most damage and passes debuffs "
               "down a chain\n";
}

void testHealFreesAndExposes() {
  World w;
  w.run(600.0f);  // the prisoners fan out on their chains
  // The Winger heals the Striker standing beside a prisoner.
  Enemy* p = w.chained()[0];
  uint32_t pid = p->id;
  w.players[H].x = p->x + 40.0f;
  w.players[H].y = p->y;
  w.players[H].health = 4000.0f;
  w.combat.healPlayer(W, w.players[H], 50.0f);
  assert(w.at(pid).freed);
  auto freed = w.enemies.takeFreed();
  assert(freed.size() == 1 && freed[0].freerId == W && freed[0].wardenId == w.warden);
  assert(w.chained().size() == 2);
  // A buff frees nothing (only heals do), and a pickup's heal neither.
  Enemy* q = w.chained()[0];
  w.players[H].x = q->x + 40.0f;
  w.players[H].y = q->y;
  w.combat.applyToPlayer(w.players[H], EffectType::Guard, 3, W);
  w.combat.healPlayer(0, w.players[H], 50.0f);
  assert(w.chained().size() == 2);
  // Free the rest: the Warden is exposed. Debuffs stick, hits land in full.
  while (!w.chained().empty()) {
    Enemy* r = w.chained()[0];
    w.players[H].x = r->x;
    w.players[H].y = r->y;
    w.combat.healPlayer(W, w.players[H], 10.0f);
  }
  w.tick();
  Enemy& warden = w.at(w.warden);
  assert((warden.netFlags2 & EnemyFlags2::WardenExposed) != 0);
  w.combat.applyToEnemy(warden, EffectType::Vulnerable, 1, H);
  assert(w.effects.getEnemyEffects(w.warden).hasEffect(EffectType::Vulnerable));
  w.effects.removeEffect(w.warden, true, EffectType::Vulnerable);
  float before = warden.health;
  w.combat.damageEnemy(H, warden, 100.0f, 0);
  assert(before - warden.health >= 100.0f - 0.1f);
  // The freed flee, and are gone.
  w.run(T::PRISONER_FLEE_MS + 200.0f);
  assert(w.enemies.find(pid) == nullptr);
  std::cout << "  ok: a heal frees a prisoner (a buff does not); with none "
               "left the Warden is exposed\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Warden (issue #108)\n";
  testChainedAndNotEnemies();
  testShieldedAndDebuffsMove();
  testHealFreesAndExposes();
  std::cout << "All Warden tests passed\n";
  return 0;
}
