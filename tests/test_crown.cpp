// The Crown part (G4, #125): a listener that gives the wearer its genus buff
// when an enemy nearby gets the genus status from anyone.

#include <cstdlib>
#include <iostream>
#include <string>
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

using Arena::Genus;
using Arena::InfusionPart;
using Arena::Talent;

constexpr uint32_t P1 = 1, P2 = 2, P3 = 3;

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

  World() {
    enemies.setCombat(&combat);
    // P1 wears the Crown at the origin, P2 stands beside it, P3 far away.
    const float xs[] = {0.0f, 60.0f, 2000.0f};
    for (uint32_t id : {P1, P2, P3}) {
      Player p;
      p.id = id;
      p.characterId = Arena::CharacterId::Wade;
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
  int stacks(uint32_t id, EffectType type) {
    return effects.getPlayerEffects(id).getStacks(type);
  }
  // Long enough for every Crown gate, short of any buff running out.
  void passGate() {
    for (int i = 0; i < 20; i++) combat.update(16.0f);
  }
};

void slot(Player &player, Genus genus, InfusionPart part, int where,
          int grade) {
  bool ok = Infusions::addToInventory(player, genus, part, grade) &&
            Infusions::slotInfusion(player, genus, part, grade, where);
  if (!ok) {
    std::cerr << "slot refused: node " << where << "\n";
    std::abort();
  }
}

void testData() {
  CHECK(Arena::PART_COUNT == 5);
  CHECK(std::string(Arena::partInfo(InfusionPart::Crown).name) == "Crown");
  // No stat line: a Crown adds nothing on its own.
  const Arena::InfusionPartInfo &crown = Arena::partInfo(InfusionPart::Crown);
  CHECK(crown.damageBonus == 0.0f && crown.maxHealthBonus == 0.0f &&
        crown.rechargeBonus == 0.0f && crown.speedBonus == 0.0f);
  CHECK(Arena::crownStatus(Genus::Venoxarid) == EffectType::Poison);
  CHECK(Arena::crownBuff(Genus::Venoxarid) == EffectType::Haste);
  CHECK(Arena::crownStatus(Genus::Cerebrian) == EffectType::Expose);
  CHECK(Arena::crownBuff(Genus::Cerebrian) == EffectType::Sharpened);
  CHECK(Arena::crownStatus(Genus::Frigidariant) == EffectType::Slow);
  CHECK(Arena::crownBuff(Genus::Frigidariant) == EffectType::Fortified);
  CHECK(Arena::crownStatus(Genus::Magnarok) == EffectType::Wound);
  CHECK(Arena::crownBuff(Genus::Magnarok) == EffectType::Empowered);
  // Crowns drop: the pickup id carries the part.
  for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
    Genus genus = static_cast<Genus>(g);
    uint32_t id = Arena::PickupId::infusion(genus, InfusionPart::Crown);
    CHECK(Arena::PickupId::isInfusion(id));
    CHECK(Arena::PickupId::infusionGenus(id) == genus);
    CHECK(Arena::PickupId::infusionPart(id) == InfusionPart::Crown);
  }
  // Tooltips grow with the grade.
  std::string raw = Arena::crownText(Genus::Magnarok, Arena::GRADE_RAW);
  std::string exalted =
      Arena::crownText(Genus::Magnarok, Arena::GRADE_EXALTED);
  CHECK(raw.find("Wound") != std::string::npos &&
        raw.find("Empowered") != std::string::npos);
  CHECK(raw.find("Share") == std::string::npos);
  CHECK(exalted.find("Share") != std::string::npos &&
        exalted.find("Throne") != std::string::npos);
  std::cout << "  data ok\n";
}

// Raw: an enemy within 300 getting the status from anyone (here a
// crewmate) gives the wearer the buff; too far, or the wrong status, does
// nothing; a pack hit at once is one firing.
void testRawListener() {
  World w;
  slot(w.p(P1), Genus::Magnarok, InfusionPart::Crown, Arena::CORE_NODE,
       Arena::GRADE_RAW);
  CHECK(w.p(P1).crownCount[static_cast<int>(Genus::Magnarok)] == 1);

  Enemy &far = w.spawnEnemy(500.0f, 0.0f);
  w.combat.applyToEnemy(far, EffectType::Wound, 1, P2);
  CHECK(w.stacks(P1, EffectType::Empowered) == 0);

  Enemy &near = w.spawnEnemy(200.0f, 0.0f);
  w.combat.applyToEnemy(near, EffectType::Poison, 1, P2);
  CHECK(w.stacks(P1, EffectType::Empowered) == 0);

  w.combat.applyToEnemy(near, EffectType::Wound, 1, P2);
  CHECK(w.stacks(P1, EffectType::Empowered) == 1);
  // The applier gets nothing from a Raw Crown.
  CHECK(w.stacks(P2, EffectType::Empowered) == 0);

  // The gate: a second enemy wounded in the same instant does not fire.
  Enemy &other = w.spawnEnemy(-200.0f, 0.0f);
  w.combat.applyToEnemy(other, EffectType::Wound, 1, P2);
  CHECK(w.stacks(P1, EffectType::Empowered) == 1);
  w.passGate();
  w.combat.applyToEnemy(other, EffectType::Wound, 1, P2);
  CHECK(w.stacks(P1, EffectType::Empowered) == 2);

  // A dead wearer listens to nothing.
  w.p(P1).health = 0.0f;
  w.passGate();
  int before = w.stacks(P1, EffectType::Empowered);
  w.combat.applyToEnemy(near, EffectType::Wound, 1, P2);
  CHECK(w.stacks(P1, EffectType::Empowered) <= before);
  std::cout << "  raw listener ok\n";
}

// Each Crown of the genus adds a stack per firing.
void testCopiesStack() {
  World w;
  slot(w.p(P1), Genus::Frigidariant, InfusionPart::Crown, Arena::CORE_NODE,
       Arena::GRADE_RAW);
  slot(w.p(P1), Genus::Frigidariant, InfusionPart::Crown,
       static_cast<int>(Talent::KillerInstinct), Arena::GRADE_RAW);
  CHECK(w.p(P1).crownCount[static_cast<int>(Genus::Frigidariant)] == 2);
  Enemy &enemy = w.spawnEnemy(100.0f, 0.0f);
  w.combat.applyToEnemy(enemy, EffectType::Slow, 1, P2);
  CHECK(w.stacks(P1, EffectType::Fortified) == 2);
  // The wearer's own statuses count too ("from anyone").
  w.passGate();
  w.combat.applyToEnemy(enemy, EffectType::Slow, 1, P1);
  CHECK(w.stacks(P1, EffectType::Fortified) == 4);
  std::cout << "  copies stack ok\n";
}

// Refined (Share): the ally who applied the status gets the buff too, not
// when the wearer applied it.
void testShare() {
  World w;
  slot(w.p(P1), Genus::Magnarok, InfusionPart::Crown, Arena::CORE_NODE,
       Arena::GRADE_REFINED);
  Enemy &enemy = w.spawnEnemy(150.0f, 0.0f);
  // P3 is far from the wearer but still gets the share: it applied it.
  w.combat.applyToEnemy(enemy, EffectType::Wound, 1, P3);
  CHECK(w.stacks(P1, EffectType::Empowered) == 1);
  CHECK(w.stacks(P3, EffectType::Empowered) == 1);
  CHECK(w.stacks(P2, EffectType::Empowered) == 0);
  w.passGate();
  w.combat.applyToEnemy(enemy, EffectType::Wound, 1, P1);
  CHECK(w.stacks(P1, EffectType::Empowered) == 2);
  std::cout << "  share ok\n";
}

// Exalted (Throne): every 2 s, allies within 250 are raised to the
// wearer's stacks of the buff.
void testThrone() {
  World w;
  slot(w.p(P1), Genus::Frigidariant, InfusionPart::Crown, Arena::CORE_NODE,
       Arena::GRADE_EXALTED);
  w.combat.applyToPlayer(w.p(P1), EffectType::Fortified, 3, P1);
  CHECK(w.stacks(P2, EffectType::Fortified) == 0);
  for (int i = 0; i < 130; i++) w.combat.update(16.0f);  // 2.08 s
  CHECK(w.stacks(P2, EffectType::Fortified) >= 1);
  CHECK(w.stacks(P2, EffectType::Fortified) <=
        w.stacks(P1, EffectType::Fortified));
  CHECK(w.stacks(P3, EffectType::Fortified) == 0);  // out of range
  std::cout << "  throne ok\n";
}

// A Crown in the pack survives the match-state packet.
void testNetwork() {
  MatchStatePacket packet;
  MatchPlayerState p;
  p.playerId = 7;
  p.corePart = static_cast<uint8_t>(InfusionPart::Crown);
  p.coreGenus = static_cast<uint8_t>(Genus::Cerebrian);
  p.inventory[static_cast<int>(Genus::Magnarok) - 1]
             [static_cast<int>(InfusionPart::Crown)][Arena::GRADE_EXALTED - 1] =
      3;
  packet.players.push_back(p);
  std::vector<uint8_t> bytes = serialize(packet);
  MatchStatePacket out = deserializeMatchState(bytes.data(), bytes.size());
  CHECK(out.players.size() == 1);
  CHECK(out.players[0].corePart == static_cast<uint8_t>(InfusionPart::Crown));
  CHECK(out.players[0].inventory[static_cast<int>(Genus::Magnarok) - 1]
                               [static_cast<int>(InfusionPart::Crown)]
                               [Arena::GRADE_EXALTED - 1] == 3);
  std::cout << "  network ok\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Crown:\n";
  testData();
  testRawListener();
  testCopiesStack();
  testShare();
  testThrone();
  testNetwork();
  std::cout << "All Crown tests passed\n";
  return 0;
}
