// Zephyr's twelve-slot kit and the poise system it is built on
// (docs/design/ZEPHYR_KIT.md): poise breaks (interrupt, Stun, Off Balance,
// Silence after), Winded, cast times, Static and Thunderbolt, Squall's
// Tailwind, Storm Cell's eruption and the Hurricane.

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
namespace B = InputButtons;

// Z: Zephyr. S: a Striker.
constexpr uint32_t Z = 1, S = 2;
constexpr uint8_t Q = B::Special, W = B::Secondary, E = B::Core,
                  R = B::Ultimate, F = B::CoreF, SHIFT = B::Mobility;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  std::vector<GameEventPacket> events;
  AbilitySystem combat;

  World()
      : combat(players, &enemies, &effects, nullptr, 8000.0f, 8000.0f,
               [this](const GameEventPacket& e) { events.push_back(e); }) {
    enemies.setCombat(&combat);
    add(Z, C::Zephyr, 0.0f, 0.0f);
    add(S, C::Gravon, -100.0f, 0.0f);
    run(TICK_MS);  // first tick: his breath is set up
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
  Player& z() { return players[Z]; }
  Enemy& at(uint32_t id) {
    Enemy* e = enemies.find(id);
    assert(e);
    return *e;
  }
  uint32_t grunt(float x, float y) {
    uint32_t id = enemies.spawn(EnemyKind::VenoxaridGrunt, x, y);
    at(id).health = at(id).maxHealth = 1e7f;
    at(id).passive = true;
    return id;
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      combat.setInput(players[Z], 0, players[Z].aimX, players[Z].aimY);
      combat.update(TICK_MS);
      enemies.update(TICK_MS, players, &effects);
      effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
    }
  }
  // Hold `buttons` for `ms`, then let go for a tick.
  void press(uint8_t buttons, float aimX, float aimY, float ms = 50.0f) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      combat.setInput(players[Z], buttons, aimX, aimY);
      combat.update(TICK_MS);
      enemies.update(TICK_MS, players, &effects);
      effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
    }
    combat.setInput(players[Z], 0, aimX, aimY);
    combat.update(TICK_MS);
    enemies.update(TICK_MS, players, &effects);
    effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
  }
  int count(GameEventKind kind) const {
    int n = 0;
    for (const GameEventPacket& e : events) n += e.kind == kind ? 1 : 0;
    return n;
  }
  bool stunned(uint32_t id) const {
    return effects.getEnemyEffects(id).hasEffect(EffectType::Stunned);
  }
  bool silenced(uint32_t id) const {
    return effects.getEnemyEffects(id).hasEffect(EffectType::Silenced);
  }
  int staticOf() { return players[Z].kitCounter[0]; }
  float mana() { return players[Z].kitTimer[0]; }
};

void testPoiseBreak() {
  World w;
  uint32_t e = w.grunt(200.0f, 0.0f);
  assert(!w.combat.addPoise(Z, w.at(e), 59.0f));
  assert(!w.at(e).winded());
  assert(!w.combat.addPoise(Z, w.at(e), 2.0f));
  assert(w.at(e).winded());
  // Full: it breaks. Stunned and Off Balance, poise back to nothing.
  assert(w.combat.addPoise(Z, w.at(e), 40.0f));
  assert(w.at(e).poise == 0.0f);
  assert(w.stunned(e));
  assert(w.at(e).offBalanceMs > 0.0f);
  assert(w.count(GameEventKind::PoiseBreak) == 1);
  // Off Balance: everyone's hits land 25% harder.
  float hit = w.combat.damageEnemy(S, w.at(e), 100.0f, DamageFlag::NoPoise);
  assert(hit >= 100.0f * T::OFF_BALANCE_TAKEN - 0.01f);
  // Anyone can fill it again at once, while it is still down.
  w.combat.addPoise(S, w.at(e), 30.0f);
  assert(w.at(e).poise >= 30.0f);
  // Silenced once it gets up.
  w.run(T::POISE_BREAK_STUN_MS + 50.0f);
  assert(!w.stunned(e));
  assert(w.silenced(e));
  std::cout << "  ok: a full bar breaks (Stun, Off Balance, then Silence), "
               "and fills again at once\n";
}

void testDrainAndHeavies() {
  World w;
  uint32_t e = w.grunt(200.0f, 0.0f);
  w.combat.addPoise(Z, w.at(e), 50.0f);
  w.run(T::POISE_DRAIN_DELAY_MS - 200.0f);
  assert(w.at(e).poise == 50.0f);  // held a while
  w.run(1500.0f);
  assert(w.at(e).poise < 50.0f);  // then it settles
  // A boss: a bigger bar, and a break never stuns it.
  uint32_t b = w.enemies.spawn(EnemyKind::Boss, 300.0f, 300.0f);
  w.at(b).passive = true;
  assert(!w.combat.addPoise(Z, w.at(b), 120.0f));
  assert(w.combat.addPoise(Z, w.at(b), 200.0f));
  assert(!w.stunned(b));
  assert(w.at(b).offBalanceMs >= T::OFF_BALANCE_HEAVY_MS - 1.0f);
  // Every hero's hit chips at it.
  uint32_t g = w.grunt(-200.0f, 200.0f);
  w.combat.damageEnemy(S, w.at(g), 10.0f);
  assert(std::fabs(w.at(g).poise - T::POISE_PER_HIT) < 0.01f);
  std::cout << "  ok: poise settles after a while; heavies take a bigger "
               "bar and no Stun; every hit chips\n";
}

void testCastTimeAndStatic() {
  World w;
  uint32_t e = w.grunt(250.0f, 0.0f);
  const float manaBefore = w.mana();
  // Rising Gale: a 1 s cast. Nothing lands until it completes.
  w.press(Q, 250.0f, 0.0f, 50.0f);
  assert(w.z().castSlot == 1);
  assert(w.count(GameEventKind::CastStart) == 1);
  assert(w.at(e).poise == 0.0f);
  w.run(1000.0f);
  assert(w.z().castSlot == -1);
  assert(w.staticOf() == 1);
  assert(std::fabs(w.at(e).poise - 10.0f) < 0.01f);
  assert(w.mana() < manaBefore);
  // A Stun stops the cast; nothing is spent.
  w.press(Q, 250.0f, 0.0f, 50.0f);
  assert(w.z().castSlot == 1);
  const float manaMid = w.mana();
  w.effects.applyEffect(Z, EffectType::Stunned, 1, 300.0f, 0, w.players);
  w.run(50.0f);
  assert(w.z().castSlot == -1);
  assert(w.count(GameEventKind::CastStopped) == 1);
  assert(w.staticOf() == 1);
  assert(w.mana() >= manaMid - 0.01f);
  std::cout << "  ok: a cast lands when it completes, builds Static; a Stun "
               "stops it and spends nothing\n";
}

void testThunderbolt() {
  World w;
  uint32_t e = w.grunt(250.0f, 0.0f);
  w.z().kitCounter[0] = 4;
  w.press(Q, 250.0f, 0.0f, 50.0f);
  // Faster at full Static: 1 s over (1 + 0.1 x 4).
  assert(std::fabs(w.z().castTotalMs - 1000.0f / 1.4f) < 1.0f);
  w.run(800.0f);
  assert(std::fabs(w.at(e).poise - 50.0f) < 0.01f);
  assert(w.staticOf() == 4);  // a Thunderbolt does not spend it
  std::cout << "  ok: at 4 Static, Q is Thunderbolt: 50 poise, faster, keeps "
               "the Static\n";
}

void testSquallAndTailwind() {
  World w;
  uint32_t a = w.grunt(250.0f, 0.0f), b = w.grunt(300.0f, 40.0f);
  w.z().kitCounter[0] = 4;
  w.press(E, 250.0f, 0.0f, 30.0f);
  assert(w.staticOf() == 0);
  assert(w.z().kitCounter[1] == 2);  // a stack per 2 Static
  int haste = w.effects.getPlayerEffects(S).getStacks(EffectType::Haste);
  assert(haste == 2);  // the crew near him has it
  w.run(1000.0f);  // the squall lands
  assert(std::fabs(w.at(a).poise - 80.0f) < 0.01f);  // double on the target
  assert(std::fabs(w.at(b).poise - 40.0f) < 0.01f);
  // It fades a stack at a time once he stops spending Static.
  w.run(10000.0f + 2100.0f);
  assert(w.z().kitCounter[1] == 1);
  std::cout << "  ok: Squall spends Static, bursts over the clump, gives the "
               "crew Tailwind that fades\n";
}

void testStormCell() {
  World w;
  uint32_t carrier = w.grunt(250.0f, 0.0f);
  uint32_t near1 = w.grunt(320.0f, 60.0f), near2 = w.grunt(200.0f, -80.0f);
  w.press(SHIFT | F, 250.0f, 0.0f, 30.0f);  // Shift+F is Updraft: not this
  // Storm Cell is plain F.
  w.run(1100.0f);
  w.at(near1).poise = w.at(near2).poise = 0.0f;
  w.press(F, 250.0f, 0.0f, 30.0f);
  assert(w.at(carrier).stormCellBy == Z);
  assert(w.staticOf() == 4);
  // 240 poise on the carrier from anyone: 120 stored (and it breaks twice).
  w.combat.addPoise(S, w.at(carrier), 120.0f);
  w.combat.addPoise(S, w.at(carrier), 120.0f);
  assert(std::fabs(w.at(carrier).stormStored - 120.0f) < 0.01f);
  w.run(6200.0f);
  assert(w.at(carrier).stormCellBy == Z);  // still storing: it lasts 12 s
  w.run(6000.0f);
  // Erupted: everyone around took it all at once and broke.
  assert(w.at(carrier).stormCellBy == 0);
  assert(w.stunned(near1) || w.at(near1).offBalanceMs > 0.0f);
  assert(w.stunned(near2) || w.at(near2).offBalanceMs > 0.0f);
  std::cout << "  ok: Storm Cell stores half the poise taken and the eruption "
               "breaks the clump\n";
}

void testHurricane() {
  World w;
  uint32_t e = w.grunt(300.0f, 0.0f);
  w.press(R, 300.0f, 0.0f, 30.0f);
  assert(w.z().castSlot == 8);
  assert(w.staticOf() == 0);  // the Static comes when the channel completes
  w.run(1050.0f);
  assert(w.staticOf() == 4);
  assert(w.z().kitTimer[4] > 0.0f);
  const float before = w.at(e).x;
  w.run(2000.0f);
  assert(w.at(e).x < before - 40.0f);  // drifting in toward him
  // Double poise: a Thunderbolt is a break on its own.
  w.press(Q, w.at(e).x, 0.0f, 30.0f);
  w.run(800.0f);
  assert(w.count(GameEventKind::PoiseBreak) >= 1);
  std::cout << "  ok: Hurricane fills Static on completion, pulls the pack "
               "in, doubles his poise\n";
}

void testWindedSoftens() {
  World w;
  uint32_t e = w.grunt(30.0f, 0.0f);
  Enemy& g = w.at(e);
  w.combat.addPoise(Z, g, 70.0f);
  assert(g.winded());
  Player& victim = w.players[S];
  victim.godMode = false;
  victim.health = victim.maxHealth;
  float dealt = w.combat.damagePlayer(victim, 100.0f, e);
  assert(std::fabs(dealt - 100.0f * T::WINDED_DAMAGE) < 0.5f);
  std::cout << "  ok: a Winded enemy hits softer\n";
}

}  // namespace

// Shatter: a break on an enemy still Off Balance bursts. A modest hit on it
// and a smaller one around it, and every mob it caught is an Opening for a
// Striker for a while, stunned or not.
void testShatter() {
  World w;
  uint32_t e = w.grunt(200.0f, 0.0f);
  uint32_t n1 = w.grunt(300.0f, 0.0f);   // within SHATTER_RADIUS
  uint32_t n2 = w.grunt(200.0f, 80.0f);  // within it: half as far up and down
  uint32_t far = w.grunt(200.0f, 600.0f);
  // Smaller bars than grunt()'s, so a float still shows a 0.25.
  const float full = 1e5f;
  for (uint32_t id : {e, n1, n2, far})
    w.at(id).health = w.at(id).maxHealth = full;
  // A first break is a plain break: no burst.
  assert(w.combat.addPoise(Z, w.at(e), 100.0f));
  assert(w.at(e).health == full && w.at(n1).health == full);
  assert(w.at(e).shatteredMs == 0.0f);
  // Broken again while Off Balance: it shatters.
  assert(w.at(e).offBalanceMs > 0.0f);
  assert(w.combat.addPoise(Z, w.at(e), 100.0f));
  assert(w.count(GameEventKind::PoiseBreak) == 3); // two breaks, a Shatter
  const float onIt = full - w.at(e).health;
  assert(onIt >= T::SHATTER_DAMAGE * T::OFF_BALANCE_TAKEN - 0.01f);
  for (uint32_t n : {n1, n2}) {
    const float lost = full - w.at(n).health;
    assert(lost >= T::SHATTER_SPLASH_DAMAGE - 0.01f);
    assert(lost <= T::SHATTER_SPLASH_DAMAGE * 1.75f + 0.01f); // a crit at most
    assert(w.at(n).shatteredMs > 0.0f);
    assert(w.at(n).poise == 0.0f); // the burst carries no poise
    assert(!w.stunned(n));
  }
  assert(w.at(far).health == full && w.at(far).shatteredMs == 0.0f);
  // A Striker cashes it on a splashed mob that is not stunned.
  auto hits = [](float got, float base) {
    return std::fabs(got - base) < 0.5f || std::fabs(got - base * 1.75f) < 0.5f;
  };
  float open = w.combat.damageEnemy(S, w.at(n1), 100.0f, DamageFlag::NoPoise);
  assert(hits(open, 100.0f * T::STRIKER_OPENING));
  float shut = w.combat.damageEnemy(S, w.at(far), 100.0f, DamageFlag::NoPoise);
  assert(hits(shut, 100.0f));
  // It closes after SHATTER_OPENING_MS.
  w.run(T::SHATTER_OPENING_MS + 50.0f);
  assert(w.at(n1).shatteredMs == 0.0f);
  float after = w.combat.damageEnemy(S, w.at(n1), 100.0f, DamageFlag::NoPoise);
  assert(hits(after, 100.0f));
  std::cout << "  ok: a re-break while Off Balance shatters: a burst around "
               "it, and an Opening for the Striker on all it caught\n";
}

int main() {
  Logger::init();
  std::cout << "Zephyr's kit and poise (ZEPHYR_KIT.md)\n";
  testPoiseBreak();
  testDrainAndHeavies();
  testCastTimeAndStatic();
  testThunderbolt();
  testSquallAndTailwind();
  testStormCell();
  testHurricane();
  testWindedSoftens();
  testShatter();
  std::cout << "All Zephyr kit tests passed\n";
  return 0;
}
