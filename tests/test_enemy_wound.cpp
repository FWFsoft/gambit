// Enemy Wound rules (issue #126): every Wound an enemy applies goes through
// EnemySystem::woundPlayer, which can (a) add stacks without resetting the
// timer, (b) stop a Grunt's / Behemoth's / any enemy's Wound at a cap, and
// (c) scale stacks with the enemy damage multipliers. Heroes' own Wound
// (Stitches, Suds) is untouched by all three.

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
#include "config/EffectConfig.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;
using Arena::EnemyKind;
constexpr uint32_t HERO = 1;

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
    Player p;
    p.id = HERO;
    p.characterId = Arena::CharacterId::Gravon;
    p.health = p.maxHealth = 100000.0f;
    players[HERO] = p;
  }
  Player& hero() { return players[HERO]; }
  int stacks() const {
    return effects.getPlayerEffects(HERO).getStacks(EffectType::Wound);
  }
  float remaining() const {
    const EffectInstance* w =
        effects.getPlayerEffects(HERO).findEffect(EffectType::Wound);
    assert(w);
    return w->remainingDuration;
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS)
      effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
  }
  void rules(bool refresh, int gruntCap, int behemothCap, int otherCap,
             bool scales) {
    EnemySystem::WoundRules r;
    r.refresh = refresh;
    r.gruntCap = gruntCap;
    r.behemothCap = behemothCap;
    r.otherCap = otherCap;
    r.scales = scales;
    enemies.setWoundRules(r);
  }
};

constexpr uint32_t GRUNT_ID = 7;

void testRefreshResetsTimer() {
  World w;
  w.rules(true, 0, 0, 0, false);
  w.enemies.woundPlayer(EnemyKind::VenoxaridGrunt, GRUNT_ID, w.hero(), 1);
  w.run(3000.0f);
  w.enemies.woundPlayer(EnemyKind::VenoxaridGrunt, GRUNT_ID, w.hero(), 1);
  assert(w.stacks() == 2);
  assert(w.remaining() > 5900.0f);  // back to the full 6 s
  std::cout << "  ok: with refresh on, a new stack resets the timer\n";
}

void testNoRefreshKeepsTimer() {
  World w;
  w.rules(false, 0, 0, 0, false);
  w.enemies.woundPlayer(EnemyKind::VenoxaridGrunt, GRUNT_ID, w.hero(), 1);
  w.run(3000.0f);
  const float before = w.remaining();
  w.enemies.woundPlayer(EnemyKind::VenoxaridGrunt, GRUNT_ID, w.hero(), 2);
  assert(w.stacks() == 3);
  assert(std::fabs(w.remaining() - before) < 1.0f);  // timer untouched
  // All of it runs out with the first stack's 6 s.
  w.run(before + 100.0f);
  assert(w.stacks() == 0);
  std::cout << "  ok: with refresh off, enemy stacks run out with the first\n";
}

void testHeroWoundStillRefreshes() {
  World w;
  w.rules(false, 0, 0, 0, false);
  w.enemies.woundPlayer(EnemyKind::VenoxaridGrunt, GRUNT_ID, w.hero(), 1);
  w.run(3000.0f);
  // A hero's own Wound (Stitches' Shrug Off, Suds' doubling) is not enemy
  // Wound: it still resets the timer.
  w.combat.applyToPlayer(w.hero(), EffectType::Wound, 1, HERO);
  assert(w.remaining() > 5900.0f);
  std::cout << "  ok: a hero's own Wound still refreshes\n";
}

void testCapsPerKind() {
  World w;
  w.rules(true, 3, 5, 0, false);
  for (int i = 0; i < 6; i++)
    w.enemies.woundPlayer(EnemyKind::VenoxaridGrunt, GRUNT_ID, w.hero(), 1);
  assert(w.stacks() == 3);
  // A Behemoth can add on top, up to its own cap.
  for (int i = 0; i < 6; i++)
    w.enemies.woundPlayer(EnemyKind::VenoxaridBehemoth, 8, w.hero(), 2);
  assert(w.stacks() == 5);
  // Other kinds are uncapped here (otherCap 0) and stop at the 10 maximum.
  for (int i = 0; i < 8; i++)
    w.enemies.woundPlayer(EnemyKind::VenoxaridJuggernaut, 9, w.hero(), 1);
  assert(w.stacks() == Config::Effects::WOUND_MAX_STACKS);
  std::cout << "  ok: Grunt and Behemoth caps hold; others reach the max\n";
}

void testOtherCapAndBruteOverride() {
  World w;
  w.rules(true, 0, 0, 4, false);
  for (int i = 0; i < 6; i++)
    w.enemies.woundPlayer(EnemyKind::VenoxaridWarden, 10, w.hero(), 1);
  assert(w.stacks() == 4);

  World b;
  b.rules(true, 5, 0, 0, false);
  // A pack Brute's own cap (3) is tighter than the Grunt cap (5).
  for (int i = 0; i < 6; i++)
    b.enemies.woundPlayer(EnemyKind::VenoxaridGrunt, GRUNT_ID, b.hero(), 2,
                          Arena::Tuning::BRUTE_WOUND_CAP);
  assert(b.stacks() == Arena::Tuning::BRUTE_WOUND_CAP);
  std::cout << "  ok: the other-enemy cap and a Brute's tighter cap hold\n";
}

void testScalesWithMultipliers() {
  World w;
  w.rules(true, 0, 0, 0, true);
  w.enemies.setQuestionDamageMultiplier(1.5f);
  // A question enemy (the Behemoth) at x1.5: 1, 2, 1, 2 ... stacks.
  int last = 0;
  int got[4];
  for (int i = 0; i < 4; i++) {
    w.enemies.woundPlayer(EnemyKind::VenoxaridBehemoth, 8, w.hero(), 1);
    got[i] = w.stacks() - last;
    last = w.stacks();
  }
  assert(got[0] == 1 && got[1] == 2 && got[2] == 1 && got[3] == 2);

  // A Grunt is not a question: x1 unless the global multiplier moves.
  World g;
  g.rules(true, 0, 0, 0, true);
  g.enemies.setQuestionDamageMultiplier(1.5f);
  g.enemies.woundPlayer(EnemyKind::VenoxaridGrunt, GRUNT_ID, g.hero(), 2);
  assert(g.stacks() == 2);
  g.enemies.setDamageMultiplier(0.5f);
  g.enemies.woundPlayer(EnemyKind::VenoxaridGrunt, GRUNT_ID, g.hero(), 1);
  assert(g.stacks() == 2);  // half a stack owed, none applied yet
  g.enemies.woundPlayer(EnemyKind::VenoxaridGrunt, GRUNT_ID, g.hero(), 1);
  assert(g.stacks() == 3);
  std::cout << "  ok: scaling follows the question and global multipliers\n";
}

void testScaleOffIgnoresMultipliers() {
  World w;
  w.rules(true, 0, 0, 0, false);
  w.enemies.setQuestionDamageMultiplier(2.0f);
  w.enemies.woundPlayer(EnemyKind::VenoxaridBehemoth, 8, w.hero(), 1);
  assert(w.stacks() == 1);
  std::cout << "  ok: with scaling off, multipliers leave Wound alone\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Enemy Wound rules (issue #126)\n";
  testRefreshResetsTimer();
  testNoRefreshKeepsTimer();
  testHeroWoundStillRefreshes();
  testCapsPerKind();
  testOtherCapAndBruteOverride();
  testScalesWithMultipliers();
  testScaleOffIgnoresMultipliers();
  std::cout << "All enemy Wound tests passed\n";
  return 0;
}
