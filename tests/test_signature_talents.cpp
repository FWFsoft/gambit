// Signature talents (G5, #127; specs/infusion-builds.md, "Signature
// talents"): a third tier-3 option in every tree that only one archetype
// sees, and what each of the sixteen does.

#include <cstdlib>
#include <iostream>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Infusions.h"
#include "Logger.h"
#include "NetworkProtocol.h"

// Always evaluated, also in builds where CHECK() is compiled out.
#define CHECK(cond)                                                \
  do {                                                             \
    if (!(cond)) {                                                 \
      std::cerr << __FILE__ << ":" << __LINE__ << ": " #cond "\n"; \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {

using Arena::Archetype;
using Arena::Genus;
using Arena::InfusionPart;
using Arena::InfusionTree;
using Arena::Talent;
namespace Id = Arena::CharacterId;

constexpr uint32_t P1 = 1, P2 = 2;

// One hero per archetype for the talent's owner (P1); P2 is an ally
// standing beside it.
uint32_t heroOf(Archetype archetype) {
  switch (archetype) {
    case Archetype::Playmaker:
      return Id::Kade;
    case Archetype::Winger:
      return Id::Isaac;
    case Archetype::Defender:
      return Id::Valthor;
    case Archetype::Striker:
      return Id::Wade;
  }
  return Id::Wade;
}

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

  explicit World(uint32_t hero, uint32_t ally = Id::Wade) {
    enemies.setCombat(&combat);
    const uint32_t heroes[] = {hero, ally};
    const float xs[] = {0.0f, 60.0f};
    for (uint32_t id : {P1, P2}) {
      Player p;
      p.id = id;
      p.characterId = heroes[id - 1];
      p.x = xs[id - 1];
      p.y = 0.0f;
      players[id] = p;
      combat.applyKitStats(players[id]);
    }
  }
  Player &p(uint32_t id) { return players[id]; }

  Enemy &spawnEnemy(float x, float y) {
    uint32_t id = enemies.spawn(Arena::EnemyKind::VenoxaridGrunt, x, y);
    Enemy &enemy = enemies.getEnemies().at(id);
    enemy.maxHealth = enemy.health = 100000.0f;
    return enemy;
  }
  Enemy &enemy(uint32_t id) { return enemies.getEnemies().at(id); }
  int stacks(uint32_t playerId, EffectType type) {
    return effects.getPlayerEffects(playerId).getStacks(type);
  }
  int enemyStacks(uint32_t enemyId, EffectType type) {
    return effects.getEnemyEffects(enemyId).getStacks(type);
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += 16.0f) {
      combat.update(16.0f);
      effects.update(16.0f, players, enemies.getEnemies(), &enemies);
    }
  }
};

void slot(Player &player, Genus genus, int where, int grade) {
  bool ok = Infusions::addToInventory(player, genus, InfusionPart::Talon,
                                      grade) &&
            Infusions::slotInfusion(player, genus, InfusionPart::Talon, grade,
                                    where);
  if (!ok) {
    std::cerr << "slot refused: node " << where << "\n";
    std::abort();
  }
}

int nodeAt(InfusionTree tree, int tier) {
  for (int n = 0; n < Arena::suitNodeCount(); n++) {
    const Arena::SuitNode &node = Arena::suitNode(n);
    if (node.tree == tree && node.tier == tier &&
        node.archetype == Arena::ANY_ARCHETYPE) {
      return n;
    }
  }
  CHECK(false && "no general node");
  return -1;
}

// Give `player` a signature talent: the core (if empty), the tree's tiers
// 1 and 2, then the signature at tier 3 with a Refined, all of `genus`.
void giveSignature(Player &player, Talent talent,
                   Genus genus = Genus::Frigidariant,
                   Genus core = Genus::Magnarok) {
  const Arena::SuitNode &sig = Arena::suitNode(static_cast<int>(talent));
  if (player.coreGenus == Genus::None) {
    slot(player, core, Arena::CORE_NODE, Arena::GRADE_RAW);
  }
  slot(player, genus, nodeAt(sig.tree, 1), Arena::GRADE_RAW);
  slot(player, genus, nodeAt(sig.tree, 2), Arena::GRADE_RAW);
  slot(player, genus, static_cast<int>(talent), Arena::GRADE_REFINED);
  CHECK(player.hasTalent(talent));
}

// ---- the suit -----------------------------------------------------------------

void testLayout() {
  int perArchetype[4] = {};
  int perTreeArchetype[Arena::TREE_COUNT][4] = {};
  for (int n = 0; n < Arena::suitNodeCount(); n++) {
    const Arena::SuitNode &node = Arena::suitNode(n);
    if (node.archetype == Arena::ANY_ARCHETYPE) continue;
    CHECK(node.tier == 3);
    perArchetype[node.archetype]++;
    perTreeArchetype[static_cast<int>(node.tree)][node.archetype]++;
  }
  for (int a = 0; a < 4; a++) {
    CHECK(perArchetype[a] == 4);
    for (int t = 0; t < Arena::TREE_COUNT; t++) {
      CHECK(perTreeArchetype[t][a] == 1);
    }
  }
  CHECK(Arena::suitNodeCount() <= Arena::MAX_SUIT_NODES);
  // Every tree's tier 3 shows two general options and one signature.
  for (Archetype a : Arena::CREW_ROLES) {
    for (int t = 0; t < Arena::TREE_COUNT; t++) {
      int seen = 0;
      for (int n = 0; n < Arena::suitNodeCount(); n++) {
        const Arena::SuitNode &node = Arena::suitNode(n);
        if (static_cast<int>(node.tree) == t && node.tier == 3 &&
            Arena::nodeOpenTo(n, static_cast<int>(a))) {
          seen++;
        }
      }
      CHECK(seen == 3);
    }
  }
}

void testOnlyYourArchetype() {
  World w(Id::Wade);  // a Striker
  Player &me = w.p(P1);
  slot(me, Genus::Magnarok, Arena::CORE_NODE, Arena::GRADE_RAW);
  slot(me, Genus::Venoxarid, nodeAt(InfusionTree::Offense, 1),
       Arena::GRADE_RAW);
  slot(me, Genus::Venoxarid, nodeAt(InfusionTree::Offense, 2),
       Arena::GRADE_RAW);
  // Setup is the Playmaker's: closed to a Striker even with the tree ready.
  CHECK(Arena::slotBlock(me.suitSlots(), static_cast<int>(Talent::Setup),
                         Genus::Venoxarid, Arena::GRADE_REFINED) ==
        Arena::SlotBlock::NodeNotOpen);
  CHECK(Arena::slotBlock(me.suitSlots(), static_cast<int>(Talent::Overkill),
                         Genus::Venoxarid, Arena::GRADE_REFINED) ==
        Arena::SlotBlock::None);
  // A hero without a kit sees no signatures.
  Player nobody;
  CHECK(nobody.suitSlots().archetype == Arena::ANY_ARCHETYPE);
  CHECK(!Arena::nodeOpenTo(static_cast<int>(Talent::Overkill),
                           Arena::ANY_ARCHETYPE));
  // Taking the signature closes the row's other options.
  slot(me, Genus::Venoxarid, static_cast<int>(Talent::Overkill),
       Arena::GRADE_REFINED);
  CHECK(Arena::nodeState(me.nodeGenus, true,
                         static_cast<int>(Talent::Executioner)) ==
        Arena::NodeState::Closed);
  CHECK(Arena::nodeState(me.nodeGenus, true,
                         nodeAt(InfusionTree::Offense, 4)) ==
        Arena::NodeState::Open);
}

// ---- Playmaker --------------------------------------------------------------

void testSetupAndGather() {
  World w(heroOf(Archetype::Playmaker));
  Player &me = w.p(P1);
  giveSignature(me, Talent::Setup);
  giveSignature(me, Talent::Gather);
  uint32_t thrown = w.spawnEnemy(300.0f, 0.0f).id;
  uint32_t loaded = w.spawnEnemy(315.0f, 0.0f).id;
  w.combat.applyToEnemy(w.enemy(loaded), EffectType::Poison, 4, P2);
  w.combat.applyToEnemy(w.enemy(loaded), EffectType::Slow, 1, P2);
  // A grab is a displacement: Setup makes it Vulnerable x3 for the crew.
  w.combat.applyToEnemy(w.enemy(thrown), EffectType::Grappled, 1, P1, 2000.0f);
  CHECK(w.enemyStacks(thrown, EffectType::Vulnerable) ==
        Infusions::SETUP_VULNERABLE);
  // Gather: in flight it takes the debuffs off what it touches.
  w.run(250.0f);
  CHECK(w.enemyStacks(thrown, EffectType::Poison) >= 3);
  CHECK(w.enemyStacks(thrown, EffectType::Slow) >= 1);
  CHECK(w.enemyStacks(loaded, EffectType::Poison) == 0);
  CHECK(w.enemyStacks(loaded, EffectType::Slow) == 0);
}

void testCrowdShield() {
  World w(heroOf(Archetype::Playmaker));
  Player &me = w.p(P1);
  giveSignature(me, Talent::CrowdShield);
  for (float x : {100.0f, 150.0f, 200.0f}) {
    w.combat.applyToEnemy(w.spawnEnemy(x, 0.0f), EffectType::Slow, 1, P1,
                          5000.0f);
  }
  // Somebody else's control does not count.
  w.combat.applyToEnemy(w.spawnEnemy(120.0f, 40.0f), EffectType::Slow, 1, P2,
                        5000.0f);
  w.run(300.0f);
  CHECK(w.stacks(P1, EffectType::Fortified) == 3);
  w.run(1000.0f);  // held, not climbing
  CHECK(w.stacks(P1, EffectType::Fortified) == 3);
}

void testLockdown() {
  World w(heroOf(Archetype::Playmaker));
  Player &me = w.p(P1);
  giveSignature(me, Talent::Lockdown, Genus::Venoxarid, Genus::Cerebrian);
  uint32_t stunned = w.spawnEnemy(200.0f, 0.0f).id;
  w.combat.applyToEnemy(w.enemy(stunned), EffectType::Stunned, 1, P2, 1000.0f);
  AbilityContext ctx{w.combat, me, 200.0f, 0.0f, 1.0f, 0.0f, 0.0f};
  Infusions::castCore(ctx);
  const EffectInstance *stun =
      w.effects.getEnemyEffects(stunned).findEffect(EffectType::Stunned);
  CHECK(stun && stun->remainingDuration >= 1499.0f);
  CHECK(w.effects.getEnemyEffects(stunned).hasEffect(EffectType::Doomed));
}

// ---- Winger -------------------------------------------------------------------

void testConduit() {
  World w(heroOf(Archetype::Winger));
  Player &me = w.p(P1);
  Player &ally = w.p(P2);
  giveSignature(me, Talent::Conduit);
  w.combat.applyToPlayer(me, EffectType::Empowered, 2, P1, 8000.0f);
  ally.health = ally.maxHealth * 0.5f;
  w.combat.healPlayer(P1, ally, 10.0f);
  CHECK(w.stacks(P2, EffectType::Empowered) == 1);
  w.combat.healPlayer(P1, ally, 10.0f);
  CHECK(w.stacks(P2, EffectType::Empowered) == 2);
  w.combat.healPlayer(P1, ally, 10.0f);  // never more than you carry
  CHECK(w.stacks(P2, EffectType::Empowered) == 2);
}

void testPurifier() {
  World w(heroOf(Archetype::Winger));
  Player &me = w.p(P1);
  Player &ally = w.p(P2);
  giveSignature(me, Talent::Purifier);
  w.combat.applyToPlayer(ally, EffectType::Slow, 2, 999, 5000.0f);
  w.combat.applyToPlayer(ally, EffectType::Weakened, 1, 999, 5000.0f);
  ally.health = ally.maxHealth * 0.5f;
  w.combat.healPlayer(P1, ally, 10.0f);
  // The heaviest one (Slow x2) becomes its opposite (Haste x2).
  CHECK(w.stacks(P2, EffectType::Slow) == 0);
  CHECK(w.stacks(P2, EffectType::Haste) == 2);
  CHECK(w.stacks(P2, EffectType::Weakened) == 1);
  w.combat.healPlayer(P1, ally, 10.0f);  // gated: once a second per ally
  CHECK(w.stacks(P2, EffectType::Weakened) == 1);
  w.run(Infusions::PURIFIER_GATE_MS + 50.0f);
  w.combat.healPlayer(P1, ally, 10.0f);
  CHECK(w.stacks(P2, EffectType::Weakened) == 0);
}

void testArrival() {
  World w(heroOf(Archetype::Winger));
  Player &me = w.p(P1);
  Player &ally = w.p(P2);
  giveSignature(me, Talent::Arrival);
  ally.health = ally.maxHealth * 0.5f;
  float before = ally.health;
  Infusions::onAbilityUsed(w.combat, me, 3);
  w.run(Infusions::ARRIVAL_CHECK_MS + 50.0f);
  CHECK(w.stacks(P2, EffectType::Haste) >= 2);
  CHECK(ally.health >= before + ally.maxHealth * Infusions::ARRIVAL_HEAL -
                           0.5f);
}

void testLifeblood() {
  World w(heroOf(Archetype::Winger));
  Player &me = w.p(P1);
  Player &ally = w.p(P2);
  // Inversion (Cerebrian) purifies the ally's debuffs: two effects changed.
  giveSignature(me, Talent::Lifeblood, Genus::Venoxarid, Genus::Cerebrian);
  w.combat.applyToPlayer(ally, EffectType::Slow, 1, 999, 5000.0f);
  w.combat.applyToPlayer(ally, EffectType::Weakened, 1, 999, 5000.0f);
  ally.health = ally.maxHealth * 0.5f;
  float before = ally.health;
  AbilityContext ctx{w.combat, me, ally.x, ally.y, 1.0f, 0.0f, 0.0f};
  Infusions::castCore(ctx);
  // Slow and Weakened went, Haste and Empowered came: four changes.
  float heal = ally.health - before;
  CHECK(heal >= ally.maxHealth * Infusions::LIFEBLOOD_HEAL * 4.0f - 0.5f);
  CHECK(heal <= ally.maxHealth * Infusions::LIFEBLOOD_HEAL *
                    Infusions::LIFEBLOOD_MAX_EFFECTS + 0.5f);
}

// ---- Defender -----------------------------------------------------------------

void testRetribution() {
  World w(heroOf(Archetype::Defender));
  Player &me = w.p(P1);
  giveSignature(me, Talent::Retribution);
  w.combat.applyToPlayer(me, EffectType::Fortified, 5, P1, 8000.0f);
  uint32_t foe = w.spawnEnemy(40.0f, 0.0f).id;
  w.combat.damagePlayer(me, 200.0f, foe);
  // Half of 200 kept off, capped at 60.
  CHECK(me.talentTimer[static_cast<int>(Talent::Retribution)] ==
        Infusions::RETRIBUTION_CAP);
  float hp = w.enemy(foe).health;
  w.combat.damageEnemy(P1, w.enemy(foe), 1.0f, DamageFlag::Basic);
  CHECK(hp - w.enemy(foe).health >= Infusions::RETRIBUTION_CAP * 0.5f);
  CHECK(me.talentTimer[static_cast<int>(Talent::Retribution)] == 0.0f);
}

void testLightningRod() {
  World w(heroOf(Archetype::Defender));
  Player &me = w.p(P1);
  giveSignature(me, Talent::LightningRod);
  uint32_t near = w.spawnEnemy(200.0f, 0.0f).id;
  uint32_t far = w.spawnEnemy(900.0f, 0.0f).id;
  Infusions::onAbilityUsed(w.combat, me, 3);
  CHECK(w.stacks(P1, EffectType::Marked) == 1);
  CHECK(w.stacks(P1, EffectType::Fortified) >= 2);
  CHECK(w.enemy(near).tauntedBy == P1);
  CHECK(w.enemy(far).tauntedBy != P1);
}

void testAnchor() {
  World w(heroOf(Archetype::Defender));
  Player &me = w.p(P1);
  giveSignature(me, Talent::Anchor);
  me.vx = me.vy = 0.0f;
  w.run(Infusions::ANCHOR_STILL_MS + 200.0f);
  CHECK(w.stacks(P2, EffectType::Fortified) >= 1);
  CHECK(w.stacks(P2, EffectType::Unbounded) >= 1);
  CHECK(w.stacks(P1, EffectType::Fortified) == 0);  // allies, not you
}

void testBastion() {
  World w(heroOf(Archetype::Defender));
  Player &me = w.p(P1);
  giveSignature(me, Talent::Bastion);
  // Two Hides: +health above base raises the cap.
  w.run(Infusions::BASTION_REGEN_MS + 50.0f);
  CHECK(w.stacks(P1, EffectType::Guard) == 1);
  w.run(Infusions::BASTION_REGEN_MS * 4.0f);
  CHECK(w.stacks(P1, EffectType::Guard) == Infusions::BASTION_BASE_CAP);
  me.maxHealth += 2.0f * Infusions::BASTION_HEALTH_PER_GUARD;
  w.run(Infusions::BASTION_REGEN_MS * 3.0f);
  CHECK(w.stacks(P1, EffectType::Guard) == Infusions::BASTION_BASE_CAP + 2);
}

// ---- Striker ------------------------------------------------------------------

void testOverkill() {
  World w(heroOf(Archetype::Striker));
  Player &me = w.p(P1);
  CHECK(Infusions::critDamageBonus(me, 1.3f) == 0.0f);
  giveSignature(me, Talent::Overkill);
  const float baseChance = Infusions::critChanceBonus(me);  // tier 1's own
  CHECK(std::abs(Infusions::critDamageBonus(me, 1.3f) -
                 Infusions::OVERKILL_CRIT_RATIO *
                     (1.3f - Infusions::OVERKILL_CRIT_LINE)) < 1e-4f);
  CHECK(Infusions::critDamageBonus(me, 0.4f) == 0.0f);
  // Sharpened again while Sharpened: past the cap is crit damage.
  w.combat.applyToPlayer(me, EffectType::Sharpened, 1, P1, 3000.0f);
  w.combat.applyToPlayer(me, EffectType::Sharpened, 1, P1, 3000.0f);
  w.combat.applyToPlayer(me, EffectType::Sharpened, 1, P1, 3000.0f);
  CHECK(std::abs(Infusions::critDamageBonus(me, 0.4f) -
                 2.0f * Infusions::OVERKILL_PER_STACK) < 1e-4f);
  // Each stack is crit chance too (G5 follow-up), so stacking Sharpened is
  // the way past the line; past it, chance turns into crit damage.
  CHECK(std::abs(Infusions::critChanceBonus(me) -
                 (baseChance + 2.0f * Infusions::OVERKILL_STACK_CRIT)) < 1e-4f);
  const float past = Infusions::OVERKILL_CRIT_LINE + 0.25f;
  CHECK(std::abs(Infusions::critDamageBonus(me, past) -
                 (Infusions::OVERKILL_CRIT_RATIO * 0.25f +
                  2.0f * Infusions::OVERKILL_PER_STACK)) < 1e-4f);
  w.run(3500.0f);  // Sharpened runs out: so do the extra stacks
  CHECK(Infusions::critDamageBonus(me, 0.4f) == 0.0f);
  CHECK(std::abs(Infusions::critChanceBonus(me) - baseChance) < 1e-4f);
}

void testOverclock() {
  World w(heroOf(Archetype::Striker));
  Player &me = w.p(P1);
  giveSignature(me, Talent::Overclock);
  w.run(100.0f);
  CHECK(w.stacks(P1, EffectType::Vulnerable) == Infusions::OVERCLOCK_VULNERABLE);
  // Empowered past its cap of 5 counts up to 3 more.
  uint32_t foe = w.spawnEnemy(2000.0f, 0.0f).id;
  float base = Infusions::damageMultiplier(w.combat, me, w.enemy(foe), 0);
  w.combat.applyToPlayer(me, EffectType::Empowered, 5, P1, 8000.0f);
  w.combat.applyToPlayer(me, EffectType::Empowered, 5, P1, 8000.0f);
  float more = Infusions::damageMultiplier(w.combat, me, w.enemy(foe), 0);
  float perStack = EffectRegistry::get(EffectType::Empowered).baseIntensity;
  CHECK(std::abs(more - base - 3.0f * perStack) < 1e-4f);
  // A fresh fight: an enemy close after a quiet spell Empowers you x2.
  World w2(heroOf(Archetype::Striker));
  Player &me2 = w2.p(P1);
  giveSignature(me2, Talent::Overclock);
  w2.run(Infusions::OVERCLOCK_QUIET_MS + 100.0f);
  CHECK(w2.stacks(P1, EffectType::Empowered) == 0);
  w2.spawnEnemy(200.0f, 0.0f);
  w2.run(50.0f);
  CHECK(w2.stacks(P1, EffectType::Empowered) == Infusions::OVERCLOCK_OPENER);
  // Your own Inversion's Fortified holds the Vulnerable off.
  w2.effects.removeEffect(P1, false, EffectType::Vulnerable);
  w2.combat.applyToPlayer(me2, EffectType::Fortified, 2, P1, 2000.0f);
  w2.run(300.0f);
  CHECK(w2.stacks(P1, EffectType::Vulnerable) == 0);
}

void testMomentum() {
  World w(heroOf(Archetype::Striker));
  Player &me = w.p(P1);
  uint32_t foe = w.spawnEnemy(2000.0f, 0.0f).id;
  giveSignature(me, Talent::Momentum, Genus::Cerebrian);
  float still = Infusions::damageMultiplier(w.combat, me, w.enemy(foe), 0);
  w.combat.applyToPlayer(me, EffectType::Haste, 5, P1, 8000.0f);
  float fast = Infusions::damageMultiplier(w.combat, me, w.enemy(foe), 0);
  CHECK(fast > still);
  CHECK(fast - still <= Infusions::MOMENTUM_CAP + 1e-4f);
}

void testOpportunist() {
  World w(heroOf(Archetype::Striker));
  Player &me = w.p(P1);
  giveSignature(me, Talent::Opportunist);
  constexpr int CORE = static_cast<int>(Arena::AbilitySlot::Core);
  // Your own debuff on it: no refund. (The server reports deaths to the
  // combat system; here the test does.)
  Enemy &mine = w.spawnEnemy(100.0f, 0.0f);
  w.combat.applyToEnemy(mine, EffectType::Slow, 1, P1);
  me.cooldownMs[CORE] = 5000.0f;
  w.combat.onEnemyDied(mine, P1);
  CHECK(me.cooldownMs[CORE] == 5000.0f);
  // A crewmate's: a second back.
  Enemy &set = w.spawnEnemy(120.0f, 0.0f);
  w.combat.applyToEnemy(set, EffectType::Slow, 1, P2);
  w.combat.onEnemyDied(set, P1);
  CHECK(me.cooldownMs[CORE] == 5000.0f - Infusions::OPPORTUNIST_MS);
}

// ---- Hybrid Vigor rework ---------------------------------------------------------

void testHybridVigorCountsBuffs() {
  World w(heroOf(Archetype::Striker));
  Player &me = w.p(P1);
  slot(me, Genus::Magnarok, Arena::CORE_NODE, Arena::GRADE_RAW);
  slot(me, Genus::Venoxarid, nodeAt(InfusionTree::Genealogy, 1),
       Arena::GRADE_RAW);
  slot(me, Genus::Venoxarid, static_cast<int>(Talent::HybridVigor),
       Arena::GRADE_RAW);
  uint32_t foe = w.spawnEnemy(2000.0f, 0.0f).id;
  float plain = Infusions::damageMultiplier(w.combat, me, w.enemy(foe), 0);
  w.combat.applyToPlayer(me, EffectType::Haste, 1, P1, 8000.0f);
  w.combat.applyToPlayer(me, EffectType::Fortified, 1, P1, 8000.0f);
  float buffed = Infusions::damageMultiplier(w.combat, me, w.enemy(foe), 0);
  CHECK(std::abs(buffed - plain - 0.08f) < 1e-4f);
}

}  // namespace

int main() {
  Logger::init();
  testLayout();
  testOnlyYourArchetype();
  testSetupAndGather();
  testCrowdShield();
  testLockdown();
  testConduit();
  testPurifier();
  testArrival();
  testLifeblood();
  testRetribution();
  testLightningRod();
  testAnchor();
  testBastion();
  testOverkill();
  testOverclock();
  testMomentum();
  testOpportunist();
  testHybridVigorCountsBuffs();
  std::cout << "SignatureTalents: all tests passed\n";
  return 0;
}
