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
constexpr uint8_t F = InputButtons::CoreF;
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
                       [](const GameEventPacket &) {}};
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
  Player &lord() { return players.at(LORD); }
  Player &ally() { return players.at(ALLY); }
  uint32_t foe(float x, float y) {
    const uint32_t id = enemies.spawn(Arena::EnemyKind::VenoxaridGrunt, x, y);
    Enemy &e = enemies.getEnemies().at(id);
    e.health = e.maxHealth = 50000.0f;
    return id;
  }
  Enemy &enemy(uint32_t id) { return enemies.getEnemies().at(id); }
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
    while (lord().gcdMs > 0.0f || lord().actionLockMs > 0.0f)
      tick(0, 1);
    tick(buttons, 1);
    tick(0, 1);
  }
  S sigil(int i) { return valthorSigil(lord().kitMode, i); }
  bool sigils(S a, S b, S c) {
    return sigil(0) == a && sigil(1) == b && sigil(2) == c;
  }
  // Three sigils, then the button that spends them.
  void spell(uint8_t a, uint8_t b, uint8_t c, uint8_t button = F) {
    press(a);
    press(b);
    press(c);
    press(button);
  }
  float size() { return lord().resource / 255.0f; }
  ValthorSpell ritual() { return valthorRitual(lord().kitDetail); }
  float hit(uint32_t victim, uint32_t by, float amount) {
    return combat.damagePlayer(players.at(victim), amount, by);
  }
  // Ready to press everything again.
  void rested() {
    for (float &cd : lord().cooldownMs)
      cd = 0.0f;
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
  Player &lord = w.lord();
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
  w.run(150.0f); // his own shelter has run out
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
    assert(w.ally().isDead()); // one second life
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

void test_EveryThreeSigilsMakeOneOfTenSpells() {
  std::vector<int> seen(VALTHOR_SPELLS + 1, 0);
  const S all[3] = {S::Iron, S::Blood, S::Abyss};
  for (S a : all)
    for (S b : all)
      for (S c : all) {
        const ValthorSpell spell = valthorSpell(a, b, c);
        assert(spell != ValthorSpell::None);
        assert(spell == valthorSpell(c, a, b) &&
               spell == valthorSpell(b, a, c));
        seen[static_cast<int>(spell)]++;
      }
  for (int i = 1; i <= VALTHOR_SPELLS; i++)
    assert(seen[i] > 0);
  for (int i = 0; i <= VALTHOR_SPELLS; i++) {
    const auto spell = static_cast<ValthorSpell>(i);
    const uint16_t bits =
        valthorPackDetail(ValthorSpell::DarkBargain, S::Abyss, spell, spell);
    assert(valthorScheme(bits) == spell && valthorContingency(bits) == spell);
    assert(valthorRitual(bits) == ValthorSpell::DarkBargain);
    assert(valthorWhisper(bits) == S::Abyss && (bits & 7) == 0);
    assert(valthorLastSpell(1.0f + i) == spell);
  }
}

void test_InvokeNeedsThreeSigilsAndSpendsThem() {
  World w;
  w.press(E);
  w.press(E);
  w.press(F);
  assert(w.ritual() == ValthorSpell::None && w.lord().cooldownMs[11] == 0.0f);
  w.press(E);
  w.press(F);
  assert(w.ritual() == ValthorSpell::HandBelow);
  assert(w.sigils(S::None, S::None, S::None));
  // One that needs an enemy is refused without one, and keeps its sigils.
  w.rested();
  w.spell(Wb, Wb, Wb);
  assert(w.sigils(S::Blood, S::Blood, S::Blood));
}

void test_ARitualGrowsUnlessHeIsHit() {
  World w;
  const uint32_t foe = w.foe(200.0f, 0.0f);
  w.spell(E, E, E);
  w.run(V::RITUAL_FULL_MS * 0.5f);
  const float half = w.size();
  assert(half > 0.45f && half < 0.55f);
  w.hit(LORD, foe, 1.0f);
  w.tick(0, 1);
  assert(std::fabs(w.size() - (half - V::RITUAL_HIT)) < 0.02f);
  // Aegis swallows a hit before the ritual feels it.
  w.press(SHIFT | Wb);
  const float before = w.size();
  w.hit(LORD, foe, 1.0f);
  w.tick(0, 1);
  assert(w.size() >= before);
  w.run(V::HAND_MS);
  assert(w.ritual() == ValthorSpell::None);
}

void test_ARegentTakesTheHitsSoTheRitualFills() {
  const auto grown = [](bool regent) {
    World w;
    const uint32_t foe = w.foe(200.0f, 0.0f);
    w.enemy(foe).targetPlayerId = LORD;
    if (regent) {
      w.lord().hoverAllyId = ALLY;
      w.press(R);
    }
    w.spell(E, E, E);
    for (int i = 0; i < 12; i++) {
      w.run(500.0f);
      const uint32_t victim = w.enemy(foe).tauntedBy == ALLY ? ALLY : LORD;
      w.hit(victim, foe, 1.0f);
      w.lord().health = w.lord().maxHealth;
    }
    return std::make_pair(w.size(), w.lost(foe));
  };
  const auto alone = grown(false), crowned = grown(true);
  assert(alone.first < 0.2f && crowned.first > 0.95f);
  assert(crowned.second > 2.0f * alone.second);
}

void test_LateComersGoForTheRegentToo() {
  World w;
  w.enemy(w.foe(100.0f, 0.0f)).targetPlayerId = LORD;
  w.lord().hoverAllyId = ALLY;
  w.press(R);
  const uint32_t late = w.foe(150.0f, 50.0f);
  w.run(400.0f);
  assert(w.enemy(late).tauntedBy == 0); // asleep: left asleep
  w.enemy(late).targetPlayerId = LORD;
  w.run(400.0f);
  assert(w.enemy(late).tauntedBy == ALLY);
}

void test_ExsanguinateBitesHarderNearDeathAndFeedsAnAlly() {
  const auto drained = [](float health) {
    World w;
    const uint32_t foe = w.foe(200.0f, 0.0f);
    w.aimX = 200.0f;
    w.spell(Wb, Wb, Wb);
    assert(w.ritual() == ValthorSpell::Exsanguinate);
    w.run(V::RITUAL_FULL_MS * 0.6f);
    w.enemy(foe).health = w.enemy(foe).maxHealth * health;
    w.lord().health = w.lord().maxHealth;
    w.ally().health = 50.0f;
    const float before = w.enemy(foe).health;
    w.run(2000.0f);
    assert(w.ally().health > 50.0f);
    return before - w.enemy(foe).health;
  };
  assert(drained(0.1f) > 1.8f * drained(1.0f));
}

void test_DarkBargainMakesTheCrewHitHarderForAPrice() {
  World w;
  const uint32_t foe = w.foe(200.0f, 0.0f);
  w.spell(Q, Wb, E);
  assert(w.ritual() == ValthorSpell::DarkBargain);
  w.run(1000.0f);
  const auto stacks = [&] {
    return w.effects.getPlayerEffects(ALLY).getStacks(EffectType::Empowered);
  };
  assert(stacks() == 1);
  w.run(V::RITUAL_FULL_MS);
  assert(stacks() == V::BARGAIN_EMPOWERED);
  w.ally().health = w.ally().maxHealth;
  w.combat.damageEnemy(ALLY, w.enemy(foe), 10.0f);
  assert(w.ally().health < w.ally().maxHealth);
  w.ally().health = V::BARGAIN_STOPS_AT * w.ally().maxHealth;
  const float low = w.ally().health;
  w.combat.damageEnemy(ALLY, w.enemy(foe), 10.0f);
  assert(w.ally().health == low);
  for (int i = 0; i < 6; i++)
    w.hit(LORD, foe, 1.0f);
  w.run(600.0f);
  assert(stacks() < V::BARGAIN_EMPOWERED);
  w.run(V::BARGAIN_MS);
  assert(stacks() == 0);
}

void test_AllBlowsAreMine() {
  World w;
  const uint32_t foe = w.foe(100.0f, 0.0f);
  w.spell(Q, Q, Q);
  const float mine = w.lord().health, theirs = w.ally().health;
  w.hit(ALLY, foe, 40.0f);
  assert(w.ally().health == theirs);
  assert(std::fabs(mine - w.lord().health - 40.0f * V::DOMAIN_TAKEN) < 0.1f);
  w.run(V::BLOWS_MS + 100.0f);
  w.hit(ALLY, foe, 40.0f);
  assert(w.ally().health < theirs);
}

void test_ConscriptShieldsAndMends() {
  World w;
  const uint32_t foe = w.foe(100.0f, 0.0f);
  w.lord().hoverAllyId = ALLY;
  w.ally().health = 60.0f;
  w.spell(Q, Q, Wb);
  assert(w.ally().shield == V::CONSCRIPT_SHIELD);
  w.hit(ALLY, foe, 10.0f);
  w.run(400.0f);
  assert(w.ally().health > 60.0f);
}

void test_SummonsDragsThemIn() {
  World w;
  const uint32_t foe = w.foe(600.0f, 0.0f);
  w.aimX = 600.0f;
  w.spell(Q, Q, E);
  assert(std::hypot(w.enemy(foe).x - w.lord().kitX,
                    w.enemy(foe).y - w.lord().kitY) < 60.0f);
}

void test_TributeHealsWhoeverHitsTheBranded() {
  World w;
  const uint32_t foe = w.foe(200.0f, 0.0f), other = w.foe(200.0f, 300.0f);
  w.aimX = 200.0f;
  w.spell(Wb, Wb, Q);
  w.ally().health = 60.0f;
  w.combat.damageEnemy(ALLY, w.enemy(other), 5.0f);
  w.run(300.0f);
  assert(w.ally().health == 60.0f);
  w.combat.damageEnemy(ALLY, w.enemy(foe), 5.0f);
  w.run(300.0f);
  assert(w.ally().health > 60.0f);
}

void test_BloodlineSharesDamageAndTheBrand() {
  World w;
  const uint32_t a = w.foe(200.0f, 0.0f), b = w.foe(260.0f, 40.0f),
                 far = w.foe(200.0f, 700.0f);
  w.aimX = 200.0f;
  w.spell(Wb, Wb, E);
  w.rested();
  const float before = w.lost(b);
  w.combat.damageEnemy(ALLY, w.enemy(a), 100.0f);
  w.run(300.0f);
  assert(w.lost(b) > before + 15.0f && w.lost(far) == 0.0f);
  w.spell(Wb, Wb, Q); // brands a: hits on b pay as well
  w.ally().health = 60.0f;
  w.combat.damageEnemy(ALLY, w.enemy(b), 5.0f);
  w.run(300.0f);
  assert(w.ally().health > 60.0f);
}

void test_KneelStunsTheDomainThenTaunts() {
  World w;
  const uint32_t in = w.foe(120.0f, 0.0f), out = w.foe(900.0f, 0.0f);
  w.spell(E, E, Q);
  const auto stunned = [&](uint32_t id) {
    return w.effects.getEnemyEffects(id).hasEffect(EffectType::Stunned);
  };
  assert(stunned(in) && !stunned(out));
  w.run(V::KNEEL_MS + 100.0f);
  assert(!stunned(in) && w.enemy(in).tauntedBy == LORD);
  assert(w.enemy(out).tauntedBy == 0);
}

void test_UsurpFeedsTheNextSpell() {
  World w;
  const uint32_t foe = w.foe(150.0f, 0.0f);
  w.combat.applyToEnemy(w.enemy(foe), EffectType::Empowered, 2, 0, 60000.0f);
  w.spell(E, E, Wb);
  assert(!w.effects.getEnemyEffects(foe).hasEffect(EffectType::Empowered));
  assert(w.lord().kitMeter == static_cast<int>(2 * V::USURP_POWER));
  w.rested();
  w.lord().hoverAllyId = ALLY;
  w.spell(Q, Q, Wb);
  assert(w.ally().shield > 1.5f * V::CONSCRIPT_SHIELD);
  assert(w.lord().kitMeter == 0);
  // Nothing to take: some of its strength.
  w.rested();
  w.spell(E, E, Wb);
  assert(w.effects.getEnemyEffects(foe).hasEffect(EffectType::Weakened));
}

void test_BeaconRepeatsTheLastSpellAndCannotBeHit() {
  World w;
  const uint32_t foe = w.foe(200.0f, 0.0f);
  w.enemy(foe).targetPlayerId = ALLY;
  w.press(D);
  assert(w.lord().cooldownMs[10] == 0.0f); // nothing to repeat yet
  w.spell(E, E, E);
  w.aimX = 200.0f;
  w.press(D);
  assert(w.lord().cooldownMs[10] > 0.0f);
  assert(!w.combat.allZones().empty());
  // His own is beaten flat; the pylon's still fills.
  for (int i = 0; i < 14; i++) {
    w.run(500.0f);
    w.hit(LORD, foe, 0.5f);
    w.hit(LORD, foe, 0.5f);
  }
  assert(w.size() < 0.2f);
  const float before = w.lost(foe);
  w.run(V::HAND_EVERY_MS * 2.0f);
  assert(w.lost(foe) - before > V::HAND_DAMAGE * V::BEACON_RITUAL);
}

void test_SchemeKeepsASpellForLater() {
  World w;
  w.lord().hoverAllyId = ALLY;
  w.spell(Q, Q, Wb, SHIFT | E);
  assert(valthorScheme(w.lord().kitDetail) == ValthorSpell::Conscript);
  assert(w.ally().shield == 0.0f && w.lord().cooldownMs[7] == 0.0f);
  w.press(SHIFT | E);
  assert(w.ally().shield > 0.0f && w.lord().cooldownMs[7] > 0.0f);
  assert(valthorScheme(w.lord().kitDetail) == ValthorSpell::None);
}

void test_ContingencyCastsItselfWhenHeIsLow() {
  World w;
  const uint32_t foe = w.foe(100.0f, 0.0f);
  w.lord().hoverAllyId = 0;
  w.spell(Q, Q, Wb, SHIFT | F);
  w.run(200.0f);
  assert(valthorContingency(w.lord().kitDetail) == ValthorSpell::Conscript);
  assert(w.lord().shield == 0.0f);
  w.lord().health = 0.3f * w.lord().maxHealth;
  w.hit(LORD, foe, 1.0f);
  w.tick(0, 1);
  assert(w.lord().shield > 0.0f && w.lord().cooldownMs[14] > 0.0f);
  assert(valthorContingency(w.lord().kitDetail) == ValthorSpell::None);
}

void test_TheWhisperWaitsForItsSource() {
  World w;
  w.enemy(w.foe(200.0f, 0.0f)).targetPlayerId = LORD;
  w.run(V::WHISPER_EVERY_MS + 100.0f);
  const S source = valthorWhisper(w.lord().kitDetail);
  assert(source != S::None);
  // Another kind of spell leaves it; one of its own spends it.
  const uint8_t key = source == S::Iron ? Q : source == S::Blood ? Wb : E;
  const uint8_t other = key == Q ? E : Q;
  w.aimX = 200.0f;
  w.spell(other, other, other);
  assert(valthorWhisper(w.lord().kitDetail) == source);
  w.rested();
  w.spell(key, key, key);
  assert(valthorWhisper(w.lord().kitDetail) == S::None);
}

void test_RitualsFallWithHim() {
  World w;
  w.spell(E, E, E);
  w.run(1000.0f);
  w.kill(LORD);
  w.tick(0, 1);
  assert(w.lord().isAlive() && w.ritual() == ValthorSpell::None);
}

} // namespace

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
  test_EveryThreeSigilsMakeOneOfTenSpells();
  test_InvokeNeedsThreeSigilsAndSpendsThem();
  test_ARitualGrowsUnlessHeIsHit();
  test_ARegentTakesTheHitsSoTheRitualFills();
  test_LateComersGoForTheRegentToo();
  test_ExsanguinateBitesHarderNearDeathAndFeedsAnAlly();
  test_DarkBargainMakesTheCrewHitHarderForAPrice();
  test_AllBlowsAreMine();
  test_ConscriptShieldsAndMends();
  test_SummonsDragsThemIn();
  test_TributeHealsWhoeverHitsTheBranded();
  test_BloodlineSharesDamageAndTheBrand();
  test_KneelStunsTheDomainThenTaunts();
  test_UsurpFeedsTheNextSpell();
  test_BeaconRepeatsTheLastSpellAndCannotBeHit();
  test_SchemeKeepsASpellForLater();
  test_ContingencyCastsItselfWhenHeIsLow();
  test_TheWhisperWaitsForItsSource();
  test_RitualsFallWithHim();
  std::cout << "Valthor kit: all tests passed\n";
  return 0;
}
