// Judas, the Fallen Ronin (docs/design/JUDAS_DOSSIER.md): the core kit on the
// real combat systems. The cases follow the dossier's "Minimum acceptance
// cases"; numbers come from include/config/JudasConfig.h.

#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "JudasPilot.h"
#include "NetworkProtocol.h"
#include "config/JudasConfig.h"

namespace {

namespace J = Config::Judas;
using namespace Arena::Tuning;

constexpr float TICK_MS = 1000.0f / 60.0f;
constexpr uint32_t JUDAS = 1;
constexpr uint32_t ALLY = 2;
constexpr uint8_t Q = InputButtons::Special;
constexpr uint8_t Wb = InputButtons::Secondary;
constexpr uint8_t E = InputButtons::Core;
constexpr uint8_t R = InputButtons::Ultimate;
constexpr uint8_t D = InputButtons::Flash;
constexpr uint8_t F = InputButtons::CoreF;
constexpr uint8_t SHIFT = InputButtons::Mobility;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  AbilitySystem combat{players, &enemies, &effects, nullptr,
                       8000.0f, 4000.0f,  [](const GameEventPacket &) {}};
  float aimX = 100.0f, aimY = 0.0f;
  // Damage booked, by who owns it.
  std::unordered_map<uint32_t, float> dealt;
  std::unordered_map<uint32_t, int> hits;

  World() {
    enemies.setCombat(&combat);
    combat.hitSink = [this](uint32_t by, int, uint32_t, float applied, float) {
      dealt[by] += applied;
      hits[by]++;
    };
    for (uint32_t id : {JUDAS, ALLY}) {
      Player p;
      p.id = id;
      p.characterId =
          id == JUDAS ? Arena::CharacterId::Judas : Arena::CharacterId::Mina;
      p.x = id == JUDAS ? 0.0f : -900.0f;
      players[id] = p;
      combat.applyKitStats(players[id]);
    }
    tick(0, 1);
  }
  Player &judas() { return players.at(JUDAS); }
  uint32_t foe(float x, float y, float health = 50000.0f) {
    const uint32_t id =
        enemies.spawn(Arena::EnemyKind::VenoxaridGrunt, x, y);
    Enemy &e = enemies.getEnemies().at(id);
    e.health = e.maxHealth = health;
    return id;
  }
  Enemy &enemy(uint32_t id) { return enemies.getEnemies().at(id); }
  void tick(uint8_t buttons, int ticks) {
    for (int i = 0; i < ticks; i++) {
      combat.setInput(judas(), buttons, aimX, aimY);
      combat.update(TICK_MS);
      effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
      reportDeaths();
    }
  }
  // As ServerGameState::handleEnemyDeaths does, at the end of a tick.
  void reportDeaths() {
    for (const auto &death : enemies.takeDeaths())
      if (const Enemy *e = enemies.find(death.enemyId))
        combat.onEnemyDied(*e, death.killerId);
  }
  void run(float ms) { tick(0, static_cast<int>(std::lround(ms / TICK_MS))); }
  void press(uint8_t buttons) {
    tick(buttons, 1);
    tick(0, 1);
  }
  void ready() {
    while (judas().gcdMs > 0.0f || judas().actionLockMs > 0.0f)
      tick(0, 1);
  }
  JudasPhase phase() { return judasPhase(judas().kitMode); }
  int mastery() { return judas().resource; }
  float note(const std::string &key) {
    auto it = combat.ledgers().find(JUDAS);
    if (it == combat.ledgers().end())
      return 0.0f;
    auto k = it->second.kit.find(key);
    return k == it->second.kit.end() ? 0.0f : k->second;
  }
  // Prepare `key`, then draw `ms` into it.
  void drawAt(uint8_t key, float ms) {
    ready();
    press(key);
    assert(phase() == JudasPhase::Preparing);
    run(ms - 2.0f * TICK_MS);
    press(Q);
  }
};

constexpr float GOLD = J::WINDOW_START * J::CRESCENT_CAST_MS;

// Crits make a hit bigger at random: compare against the most and least.
bool about(float got, float want) {
  return std::fabs(got - want) < 0.03f * want ||
         std::fabs(got - 1.75f * want) < 0.03f * 1.75f * want;
}

void testIdleDraw() {
  World w;
  const uint32_t id = w.foe(100.0f, 0.0f);
  w.press(Q);
  assert(w.hits[JUDAS] == 1);
  assert(about(w.dealt[JUDAS], J::DRAW_DAMAGE));
  assert(w.phase() == JudasPhase::Idle && w.mastery() == 0);
  assert(w.judas().gcdMs > J::GCD_MS - 100.0f);
  w.press(Q); // on the cooldown: nothing
  assert(w.hits[JUDAS] == 1);
  assert(w.enemy(id).health < 50000.0f);
  std::cout << "ok: an idle Q is one hit and the cooldown" << std::endl;
}

void testReleaseIsNotASecondHit() {
  World w;
  w.foe(100.0f, 0.0f);
  w.press(Wb);
  const float gcd = w.judas().gcdMs;
  w.press(Q); // well inside the cooldown: the release does not wait for it
  assert(w.phase() == JudasPhase::Idle);
  assert(w.hits[JUDAS] == 1 && w.note("draw.standalone") == 0.0f);
  assert(w.judas().gcdMs < gcd && w.judas().gcdMs > 0.0f);
  std::cout << "ok: Q while preparing is one release on the same cooldown"
            << std::endl;
}

void testWindow() {
  struct Case {
    float ms;
    const char *what;
  };
  const Case cases[] = {{GOLD - 60.0f, "draw.early"},
                        {GOLD + 30.0f, "draw.perfect"},
                        {GOLD + J::WINDOW_MS - 40.0f, "draw.perfect"},
                        {GOLD + J::WINDOW_MS + 40.0f, "draw.late"},
                        {J::CRESCENT_CAST_MS - 60.0f, "draw.late"}};
  for (const Case &c : cases) {
    World w;
    w.foe(100.0f, 0.0f);
    w.drawAt(Wb, c.ms);
    float all = 0.0f;
    for (const char *k : {"draw.early", "draw.perfect", "draw.late",
                          "draw.full"})
      all += w.note(k);
    assert(w.note(c.what) == 1.0f && all == 1.0f);
    const bool direct = c.ms < GOLD + J::WINDOW_MS;
    assert((w.hits[JUDAS] == 1) == direct); // Rot has not ticked yet
    w.run(3000.0f);
    assert(direct ? w.hits[JUDAS] == 1 : w.hits[JUDAS] >= 2);
  }
  std::cout << "ok: early, golden and late draws, one release each"
            << std::endl;
}

void testMastery() {
  World w;
  for (int i = 0; i < 4; i++)
    w.foe(80.0f + 40.0f * i, 0.0f);
  w.drawAt(Wb, GOLD + 60.0f);
  assert(w.hits[JUDAS] == 4 && w.mastery() == 1); // one stack, not four
  for (int i = 0; i < 6; i++)
    w.drawAt(Wb, GOLD + 60.0f);
  assert(w.mastery() == J::MASTERY_MAX);
  // A late draw neither spends nor grants.
  w.drawAt(Wb, GOLD + J::WINDOW_MS + 200.0f);
  assert(w.mastery() == J::MASTERY_MAX);
  w.run(J::MASTERY_DECAY_MS);
  assert(w.mastery() == J::MASTERY_MAX - 1); // one at a time
  World miss;
  miss.drawAt(Wb, GOLD + 60.0f);
  assert(miss.mastery() == 0); // it has to hit someone
  std::cout << "ok: Mastery is one a technique, capped, and fades by ones"
            << std::endl;
}

void testFullCastPaysOutOnce() {
  World w;
  w.foe(100.0f, 0.0f);
  w.press(Wb);
  w.run(J::CRESCENT_CAST_MS);
  assert(w.phase() == JudasPhase::Sheathing);
  assert(w.note("draw.full") == 1.0f);
  const float before = w.dealt[JUDAS];
  w.press(Q); // no new sword action while he sheathes
  w.press(Wb);
  assert(w.phase() == JudasPhase::Sheathing && w.dealt[JUDAS] == before);
  w.run(J::SHEATHE_MS);
  assert(w.phase() == JudasPhase::Idle);
  const float whole = J::CRESCENT_DAMAGE * (J::CHARGE_MIN + J::CHARGE_GAIN);
  assert(std::fabs(w.dealt[JUDAS] - whole) < 0.5f);
  w.run(J::ROT_MS + 2000.0f); // nothing is left to tick
  assert(std::fabs(w.dealt[JUDAS] - whole) < 0.5f);
  std::cout << "ok: a full cast pays its whole Rot once, on the click"
            << std::endl;
}

void testRotPaysItsWholeSum() {
  World w;
  w.foe(100.0f, 0.0f);
  const float at = GOLD + J::WINDOW_MS + 200.0f;
  w.drawAt(Wb, at);
  w.run(5000.0f);
  const float five = w.dealt[JUDAS];
  w.run(J::ROT_MS);
  const float whole =
      J::CRESCENT_DAMAGE *
      (J::CHARGE_MIN + J::CHARGE_GAIN * at / J::CRESCENT_CAST_MS);
  assert(five > 0.2f * whole && five < 0.6f * whole);
  assert(std::fabs(w.dealt[JUDAS] - whole) < 0.03f * whole);
  std::cout << "ok: left alone, Rot ticks out to its whole sum" << std::endl;
}

// What a 4-stack, 8 s wound of the ally's deals when nobody touches it.
float untouchedWound() {
  World w;
  const uint32_t id = w.foe(100.0f, 0.0f);
  w.combat.applyToEnemy(w.enemy(id), EffectType::Wound, 4, ALLY, 8000.0f);
  w.run(12000.0f);
  const float dealt = 50000.0f - w.enemy(id).health;
  assert(dealt > 0.0f);
  return dealt;
}

void testAllyWound() {
  World w;
  const uint32_t hit = w.foe(100.0f, 0.0f);
  const uint32_t missed = w.foe(-300.0f, 200.0f);
  w.press(Wb);
  w.run(J::CRESCENT_CAST_MS);
  assert(w.phase() == JudasPhase::Sheathing);
  // Put on during the sheathe: it still counts, on whom he struck.
  w.combat.applyToEnemy(w.enemy(hit), EffectType::Wound, 4, ALLY, 8000.0f);
  w.combat.applyToEnemy(w.enemy(missed), EffectType::Wound, 4, ALLY, 8000.0f);
  w.run(J::SHEATHE_MS);
  assert(!w.effects.getEnemyEffects(hit).hasEffect(EffectType::Wound));
  assert(w.effects.getEnemyEffects(missed).hasEffect(EffectType::Wound));
  // Exactly what it would have dealt, and the damage is the ally's; Judas
  // only brought it forward.
  assert(std::fabs(w.dealt[ALLY] - untouchedWound()) < 0.1f);
  assert(std::fabs(w.note("accelerated.allies") - w.dealt[ALLY]) < 0.1f);
  const float once = w.dealt[ALLY];
  w.run(3000.0f);
  assert(w.dealt[ALLY] == once);
  std::cout << "ok: an ally's wound pays once, to the ally" << std::endl;
}

void testCrosscutExtends() {
  World w;
  const uint32_t id = w.foe(100.0f, 0.0f);
  w.combat.applyToEnemy(w.enemy(id), EffectType::Wound, 2, ALLY);
  const auto left = [&] {
    return w.effects.getEnemyEffects(id)
        .findEffect(EffectType::Wound)
        ->remainingDuration;
  };
  w.press(E);
  const float before = left();
  w.press(Q);
  assert(left() > before + J::CROSSCUT_EXTEND_MS - 100.0f);
  assert(w.judas().cooldownMs[3] > J::CROSSCUT_COOLDOWN_MS - 100.0f);
  // However often, never past the cap, and still the ally's.
  for (int i = 0; i < 8; i++) {
    w.judas().cooldownMs[3] = 0.0f;
    w.ready();
    w.press(E);
    w.press(Q);
  }
  assert(left() <= EffectRegistry::get(EffectType::Wound).baseDuration +
                       J::EXTEND_CAP_MS);
  assert(w.effects.getEnemyEffects(id).findEffect(EffectType::Wound)->sourceId ==
         ALLY);
  std::cout << "ok: Crosscut adds real time to a wound, up to the cap"
            << std::endl;
}

void testDyingTarget() {
  World w;
  const uint32_t id = w.foe(100.0f, 0.0f);
  w.press(E);
  w.enemy(id).health = 0.0f;
  w.enemy(id).state = EnemyState::Dead;
  w.press(Q);
  assert(w.phase() == JudasPhase::Idle && w.hits[JUDAS] == 0);
  assert(w.judas().cooldownMs[3] == 0.0f); // nothing spent
  assert(w.note("draw.fizzled") == 1.0f && w.mastery() == 0);
  w.ready();
  w.press(E); // no one to aim at: the press is refused
  assert(w.phase() == JudasPhase::Idle);
  std::cout << "ok: a dead target is no strike and costs nothing" << std::endl;
}

void testSever() {
  World w;
  const uint32_t back = w.foe(220.0f, 0.0f);
  const uint32_t front = w.foe(90.0f, 0.0f);
  w.press(F);
  w.run(J::SEVER_CAST_MS + J::SHEATHE_MS + 50.0f);
  const float first = 50000.0f - w.enemy(front).health;
  const float second = 50000.0f - w.enemy(back).health;
  assert(first > 0.0f);
  assert(std::fabs(second - J::SEVER_BEHIND * first) < 0.5f);
  std::cout << "ok: Sever is full on the first and less behind" << std::endl;
}

void testPassingCut() {
  float went[2];
  int i = 0;
  for (float x : {70.0f, 180.0f}) {
    World w;
    w.aimX = x;
    w.foe(x, 0.0f);
    w.press(D);
    w.press(Q);
    w.run(300.0f);
    went[i++] = w.judas().x;
    assert(w.hits[JUDAS] == 1);
    assert(w.judas().propY == J::PASSING_CHARGES - 1);
    w.run(J::PASSING_RECHARGE_MS);
    assert(w.judas().propY == J::PASSING_CHARGES);
  }
  // Near or far, the same dash.
  assert(std::fabs(went[0] - went[1]) < 1.0f);
  assert(std::fabs(went[0] - J::PASSING_DISTANCE) < 40.0f);
  std::cout << "ok: Passing Cut always goes the same way through" << std::endl;
}

void testSilence() {
  World w;
  w.drawAt(Wb, 100.0f); // no one there: still no Mastery to spend
  const uint32_t id = w.foe(100.0f, 0.0f);
  w.ready();
  w.press(R);
  assert(w.phase() == JudasPhase::Silence);
  assert(w.judas().cooldownMs[8] > J::SILENCE_COOLDOWN_MS - 100.0f);
  w.run(1500.0f);
  w.press(Q);
  w.press(Wb);
  assert(w.phase() == JudasPhase::Silence); // nothing else until it ends
  w.run(J::SILENCE_MS - 1500.0f + 100.0f);
  assert(w.phase() == JudasPhase::Idle);
  const float whole = J::SILENCE_PULSES * J::SILENCE_DAMAGE;
  // The extensions add ticks on top of what the four cuts carry.
  const float got = w.dealt[JUDAS];
  assert(got > whole && got < 1.6f * whole);
  assert(w.note("accelerated.clicks") == 1.0f);
  w.run(4000.0f);
  assert(w.dealt[JUDAS] == got && w.enemy(id).health < 50000.0f);
  std::cout << "ok: Moment of Silence is four cuts and one click" << std::endl;
}

void testInterruptAndDeath() {
  World w;
  w.foe(100.0f, 0.0f);
  w.press(Wb);
  w.combat.applyToPlayer(w.judas(), EffectType::Stunned, 1, 0, 300.0f);
  w.run(3000.0f);
  assert(w.phase() == JudasPhase::Idle && w.hits[JUDAS] == 0);

  // A stun after a full cast has landed does not take the click away.
  w.press(Wb);
  w.run(J::CRESCENT_CAST_MS);
  assert(w.phase() == JudasPhase::Sheathing);
  w.combat.applyToPlayer(w.judas(), EffectType::Stunned, 1, 0, 300.0f);
  w.run(J::SHEATHE_MS);
  assert(w.note("accelerated.clicks") == 1.0f);

  // Death does; the Rot stays and ticks on.
  w.ready();
  w.press(Wb);
  w.run(J::CRESCENT_CAST_MS);
  const float before = w.dealt[JUDAS];
  w.judas().health = 0.0f;
  w.run(J::SHEATHE_MS + 100.0f);
  assert(w.note("accelerated.clicks") == 1.0f);
  w.run(4000.0f);
  assert(w.dealt[JUDAS] > before);
  std::cout << "ok: control drops a preparation, death drops the click"
            << std::endl;
}

void testHiltStrike() {
  World w;
  const uint32_t id = w.foe(80.0f, 0.0f);
  w.judas().attackTargetId = id;
  w.run(50.0f);
  assert(w.hits[JUDAS] == 1 && about(w.dealt[JUDAS], J::HILT_DAMAGE));
  assert(w.mastery() == 0 && w.judas().gcdMs <= 0.0f);
  assert(w.hits[JUDAS] == 1);
  while (w.hits[JUDAS] < 2) // hit stop makes it a little over the swing time
    w.tick(0, 1);
  // The very next tick takes a technique, and preparing it, and the sheathe
  // after it, hold the hilt still.
  w.press(F);
  w.run(J::SEVER_CAST_MS - 100.0f);
  assert(w.phase() == JudasPhase::Preparing && w.hits[JUDAS] == 2);
  // Up the screen the ground is half as long: out of reach there.
  World far;
  far.judas().attackTargetId = far.foe(0.0f, 115.0f);
  far.run(100.0f);
  assert(far.hits[JUDAS] == 0);
  std::cout << "ok: the hilt strikes between techniques only" << std::endl;
}

// Every cut lies flat: as long across the screen as twice what it is up it.
void testCutsLieOnTheGround() {
  const auto hitAt = [](float x, float y) {
    World w;
    w.aimX = x;
    w.aimY = y;
    w.foe(x, y);
    w.press(Q);
    return w.hits[JUDAS] == 1;
  };
  assert(hitAt(J::DRAW_RANGE, 0.0f));
  assert(hitAt(0.0f, J::DRAW_RANGE * 0.5f));
  assert(!hitAt(0.0f, J::DRAW_RANGE));
  std::cout << "ok: a draw up the screen is as long on the ground" << std::endl;
}

void testPartingHeaven() {
  World w;
  int landed = 0, wentOff = 0;
  const auto shot = [&](float x, float y, bool fromEnemy) {
    AbilitySystem::Projectile p;
    p.fromEnemy = fromEnemy;
    p.ownerId = fromEnemy ? 0 : ALLY;
    p.x = x;
    p.y = y;
    p.vx = fromEnemy ? -40.0f : 0.0f;
    p.lifeMs = 60000.0f;
    p.onHitPlayer = [&](AbilitySystem::Projectile &, Player &) { landed++; };
    p.onEnd = [&](AbilitySystem::Projectile &) { wentOff++; };
    w.combat.spawnProjectile(p);
  };
  shot(120.0f, 0.0f, true);   // coming at him
  shot(90.0f, 60.0f, true);   // at whoever stands beside him
  shot(-150.0f, 0.0f, true);  // behind: not in the sweep
  shot(120.0f, -20.0f, false); // an ally's own
  w.press(SHIFT | Q);
  assert(w.phase() == JudasPhase::Preparing);
  w.press(SHIFT | Q); // Shift still down: it draws all the same
  assert(w.phase() == JudasPhase::Idle);
  assert(w.note("parting.cut") == 2.0f);
  assert(landed == 0 && wentOff == 0); // cut, not set off
  assert(w.judas().cooldownMs[5] > J::PARTING_COOLDOWN_MS - 200.0f);
  std::cout << "ok: Parting Heaven cuts the shots in front, no others"
            << std::endl;
}

void testShiftHeldRelease() {
  World w;
  w.foe(100.0f, 0.0f);
  w.press(SHIFT | Wb);
  assert(w.phase() == JudasPhase::Preparing);
  w.press(SHIFT | Q);
  assert(w.phase() == JudasPhase::Idle && w.hits[JUDAS] == 1);
  assert(w.judas().cooldownMs[5] == 0.0f); // Parting Heaven was not used
  std::cout << "ok: Shift+Q releases what Shift started" << std::endl;
}

void testEightDirections() {
  World w;
  const uint32_t ids[] = {w.foe(90.0f, 0.0f), w.foe(-90.0f, 0.0f),
                          w.foe(0.0f, 90.0f), w.foe(0.0f, -90.0f)};
  const uint32_t far = w.foe(400.0f, 0.0f);
  w.combat.applyToEnemy(w.enemy(ids[1]), EffectType::Wound, 3, ALLY);
  w.press(SHIFT | Wb);
  w.run(J::EIGHT_CAST_MS + J::SHEATHE_MS + 50.0f);
  const float whole = J::EIGHT_DAMAGE * (J::CHARGE_MIN + J::CHARGE_GAIN);
  for (uint32_t id : ids)
    assert(50000.0f - w.enemy(id).health > whole - 1.0f);
  assert(w.enemy(far).health == 50000.0f);
  assert(!w.effects.getEnemyEffects(ids[1]).hasEffect(EffectType::Wound));
  assert(w.note("accelerated.allies") > 0.0f);
  std::cout << "ok: Eight Directions cuts all round and cashes in" << std::endl;
}

void testInherit() {
  World w;
  const uint32_t dying = w.foe(100.0f, 0.0f);
  const uint32_t heirs[] = {w.foe(150.0f, 60.0f), w.foe(150.0f, -60.0f)};
  const uint32_t far = w.foe(900.0f, 0.0f);
  w.combat.applyToEnemy(w.enemy(dying), EffectType::Wound, 4, ALLY, 8000.0f);
  const float owed = untouchedWound();
  w.press(SHIFT | E);
  assert(w.phase() == JudasPhase::Idle && w.judas().gcdMs <= 0.0f);
  const float before = w.dealt[ALLY];
  w.combat.damageEnemy(JUDAS, w.enemy(dying), 1e6f);
  w.reportDeaths();
  assert(std::fabs(w.note("inherit.passed") - owed) < 0.1f);
  w.run(J::ROT_MS + 500.0f);
  // Every point arrives once, in the ally's name, on the two beside it.
  assert(std::fabs(w.dealt[ALLY] - before - owed) < 0.5f);
  float lost = 0.0f;
  for (uint32_t id : heirs)
    lost += 50000.0f - w.enemy(id).health;
  assert(std::fabs(lost - owed) < 0.5f);
  assert(w.enemy(far).health == 50000.0f);

  // Dying on the click: what was not yet paid is passed on, not lost.
  World c;
  const uint32_t weak = c.foe(100.0f, 0.0f, 100.0f);
  const uint32_t heir = c.foe(60.0f, 120.0f); // near it, outside the cut
  c.press(SHIFT | E);
  c.press(Wb);
  c.run(J::CRESCENT_CAST_MS);
  c.combat.applyToEnemy(c.enemy(weak), EffectType::Wound, 4, ALLY, 8000.0f);
  c.run(J::SHEATHE_MS);
  assert(std::fabs(c.note("inherit.passed") - owed) < 0.1f);
  c.run(J::ROT_MS + 500.0f);
  assert(std::fabs(50000.0f - c.enemy(heir).health - owed) < 0.5f);

  // Killed by a Rot tick, which lands before his own tick that round.
  World rot;
  const uint32_t rotting = rot.foe(100.0f, 0.0f, 100.0f);
  const uint32_t next = rot.foe(60.0f, 120.0f);
  rot.drawAt(Wb, GOLD + J::WINDOW_MS + 600.0f); // late: all of it is Rot
  rot.press(SHIFT | E);
  rot.run(J::INHERIT_MARK_MS - 500.0f);
  assert(rot.enemy(rotting).health <= 0.0f);
  assert(rot.note("inherit.passed") > 0.0f);
  assert(rot.enemy(next).health < 50000.0f);
  std::cout << "ok: Inherit passes wounds on once, none lost or copied"
            << std::endl;
}

void testUnmoved() {
  World w;
  const uint32_t id = w.foe(60.0f, 0.0f);
  w.press(SHIFT | R);
  assert(w.phase() == JudasPhase::Unmoved);
  const float health = w.judas().health;
  w.combat.damagePlayer(w.judas(), 50.0f, id);
  const float took = health - w.judas().health;
  assert(took > 0.0f && took <= 50.0f * J::UNMOVED_TAKEN + 0.1f);
  w.press(Wb);
  assert(w.phase() == JudasPhase::Unmoved); // he stands
  w.run(J::UNMOVED_MS);
  assert(w.phase() == JudasPhase::Idle);
  assert(about(w.dealt[JUDAS], J::UNMOVED_BASE + J::UNMOVED_SHARE * 50.0f));
  assert(w.mastery() == 0);
  std::cout << "ok: Unmoved takes less and answers with it" << std::endl;
}

void testDrift() {
  World w;
  w.aimX = 0.0f;
  w.aimY = 300.0f;
  w.press(Wb);
  w.press(SHIFT | D);
  w.run(400.0f);
  assert(w.phase() == JudasPhase::Preparing);
  assert(std::fabs(w.judas().y - J::DRIFT_DISTANCE) < 20.0f);
  w.run(J::CRESCENT_CAST_MS - 400.0f);
  assert(w.phase() == JudasPhase::Sheathing);
  w.judas().cooldownMs[13] = 0.0f;
  w.press(SHIFT | D);
  assert(w.phase() == JudasPhase::Sheathing);
  w.run(J::SHEATHE_MS);
  assert(w.note("accelerated.clicks") == 1.0f);
  std::cout << "ok: Drift interrupts neither preparing nor sheathing"
            << std::endl;
}

void testStillWater() {
  World w;
  const uint32_t id = w.foe(80.0f, 0.0f);
  w.press(SHIFT | F); // nothing in hand to answer with
  assert(w.judas().cooldownMs[14] == 0.0f);
  w.press(Wb);
  w.press(SHIFT | F);
  assert(w.phase() == JudasPhase::Preparing);
  const float health = w.judas().health;
  w.combat.damagePlayer(w.judas(), 60.0f, id);
  assert(w.judas().health == health);
  w.tick(0, 1);
  assert(w.phase() == JudasPhase::Idle);
  assert(w.note("draw.parried") == 1.0f && w.hits[JUDAS] == 1);
  assert(w.mastery() == 1); // one stack, not one for each
  assert(about(w.dealt[JUDAS],
               J::CRESCENT_DAMAGE *
                   (J::CHARGE_MIN + J::CHARGE_GAIN * J::WINDOW_START)));
  // Too early: the window closes, and the next hit lands.
  World late;
  const uint32_t other = late.foe(80.0f, 0.0f);
  late.press(Wb);
  late.press(SHIFT | F);
  late.run(J::STILL_WINDOW_MS + 50.0f);
  const float full = late.judas().health;
  late.combat.damagePlayer(late.judas(), 60.0f, other);
  assert(late.judas().health < full && late.mastery() == 0);
  std::cout << "ok: Still Water parries once and draws the technique"
            << std::endl;
}

// The dossier's 8 s cycle, three times over, by its own timeline.
void testCycle() {
  World w;
  w.foe(100.0f, 0.0f, 1e6f);
  const auto until = [&](float &clock, float at) {
    while (clock < at) {
      w.tick(0, 1);
      clock += TICK_MS;
    }
  };
  const auto hit = [&](float &clock, float at, uint8_t key) {
    until(clock, at);
    w.tick(key, 1);
    clock += TICK_MS;
  };
  for (int n = 0; n < 3; n++) {
    float t = 0.0f;
    hit(t, 0.0f, Wb);
    hit(t, 740.0f, Q); // golden
    hit(t, 850.0f, Wb);
    hit(t, 2150.0f, Q); // late
    hit(t, 2200.0f, E);
    hit(t, 3020.0f, Q); // golden
    hit(t, 3080.0f, Wb);
    hit(t, 4380.0f, Q); // late
    hit(t, 4430.0f, F); // runs out, sheathes, clicks at about 7.05 s
    hit(t, 7100.0f, Q);
    until(t, 8000.0f);
  }
  assert(w.note("draw.perfect") == 6.0f);
  assert(w.note("draw.late") == 6.0f);
  assert(w.note("draw.full") == 3.0f);
  assert(w.note("draw.standalone") == 3.0f);
  assert(w.note("draw.fizzled") == 0.0f);
  std::cout << "ok: the 8 s cycle repeats (" << std::lround(
                   w.dealt[JUDAS] / 24.0f)
            << " damage a second on one enemy)" << std::endl;
}

// The CPU pilot has a use for each Shift button that answers something.
void testPilotShiftRow() {
  JudasPilot pilot;
  ClientInputPacket input;
  const auto decide = [&](World &w, uint32_t target,
                          const JudasPilot::Sense &sense) {
    input = ClientInputPacket{};
    pilot.decide(w.judas(), w.enemies.getEnemies(), &w.enemy(target), sense,
                 input);
    return input.buttons;
  };
  {
    // A shot on its way: Parting Heaven, aimed at it, let go once it is near.
    World w;
    const uint32_t foe = w.foe(150.0f, 0.0f);
    JudasPilot::Sense sense;
    sense.shot = true;
    sense.shotX = 0.0f;
    sense.shotY = 400.0f;
    assert(decide(w, foe, sense) == (SHIFT | Q));
    assert(input.aimX == 0.0f && input.aimY == 400.0f);
    w.press(SHIFT | Q);
    assert(w.phase() == JudasPhase::Preparing);
    assert(decide(w, foe, sense) == 0); // still too far
    sense.shotY = 60.0f;
    assert(decide(w, foe, sense) == Q);
  }
  {
    // Three in front: the same sweep. Two are left to the other cuts.
    World w;
    w.judas().cooldownMs[7] = 1000.0f; // Inherit would come first
    const uint32_t foe = w.foe(200.0f, 0.0f);
    w.foe(200.0f, 30.0f);
    assert(decide(w, foe, {}) != (SHIFT | Q));
    w.foe(200.0f, -30.0f);
    assert(decide(w, foe, {}) == (SHIFT | Q));
  }
  {
    // Ground to leave mid-technique: Drift, and the technique goes on.
    World w;
    const uint32_t foe = w.foe(100.0f, 0.0f);
    JudasPilot::Sense sense;
    sense.leaving = true;
    sense.leaveX = -200.0f;
    w.press(Wb);
    assert(decide(w, foe, sense) == (SHIFT | D));
    assert(input.aimX == -200.0f);
    sense.leaveX = -30.0f; // a step he can walk
    assert(decide(w, foe, sense) != (SHIFT | D));
  }
  {
    // A blow winding up at him: Unmoved, unless he is walking out of it.
    World w;
    const uint32_t foe = w.foe(100.0f, 0.0f);
    w.enemy(foe).state = EnemyState::Attack;
    w.enemy(foe).targetPlayerId = JUDAS;
    w.enemy(foe).windupMs = 600.0f;
    assert(decide(w, foe, {}) == (SHIFT | R));
    JudasPilot::Sense leaving;
    leaving.leaving = true;
    assert(decide(w, foe, leaving) != (SHIFT | R));
  }
  std::cout << "ok: the pilot answers shots, crowds, blows and bad ground"
            << std::endl;
}

} // namespace

int main() {
  testPilotShiftRow();
  testIdleDraw();
  testReleaseIsNotASecondHit();
  testWindow();
  testMastery();
  testFullCastPaysOutOnce();
  testRotPaysItsWholeSum();
  testAllyWound();
  testCrosscutExtends();
  testDyingTarget();
  testSever();
  testPassingCut();
  testSilence();
  testInterruptAndDeath();
  testHiltStrike();
  testCutsLieOnTheGround();
  testPartingHeaven();
  testShiftHeldRelease();
  testEightDirections();
  testInherit();
  testUnmoved();
  testDrift();
  testStillWater();
  testCycle();
  std::cout << "All Judas kit tests passed" << std::endl;
  return 0;
}
