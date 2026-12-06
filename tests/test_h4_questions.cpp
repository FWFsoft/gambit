// The H4 question enemies (issue #126) on the real server systems:
// - the Bruiser goes for whoever cannot stand firm, and its haymaker loads
//   them with Wound, Weakened and Vulnerable; someone who stands firm takes
//   less and only a little Wound;
// - the Hex totem walks in, plants, and keeps its debuff on heroes in its
//   field; a Winger's heal there burns it out, a purify turns it into a
//   buff zone, and damage barely scratches it;
// - the Magnarok Burner burns heroes near it until it reaches the water's
//   edge, where it is quenched and turns Brittle.

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "CollisionSystem.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Logger.h"
#include "TerrainGrid.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;
namespace T = Arena::Tuning;
using Arena::EnemyKind;
namespace C = Arena::CharacterId;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  std::vector<CollisionShape> noShapes;
  TerrainGrid grid;
  std::unique_ptr<CollisionSystem> collision;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  std::unique_ptr<AbilitySystem> combat;

  // withWater: a map whose one row of sea runs along y < -300 (and
  // nowhere else).
  explicit World(bool withWater = false) {
    if (withWater) {
      grid.reset(160, 160, 64, 32);
      for (int ty = 0; ty < 160; ty++) {
        for (int tx = 0; tx < 160; tx++) grid.setCell(tx, ty, 4, 1, false);
      }
      grid.finish();
      // Mark every cell whose centre is north of y = -300 as sea.
      for (int ty = 0; ty < 160; ty++) {
        for (int tx = 0; tx < 160; tx++) {
          float wx, wy;
          grid.cornerToWorld(tx + 0.5f, ty + 0.5f, wx, wy);
          if (wy < -300.0f) grid.setCell(tx, ty, 2, 0, true);
        }
      }
      grid.finish();
      collision = std::make_unique<CollisionSystem>(noShapes, &grid);
    }
    combat = std::make_unique<AbilitySystem>(
        players, &enemies, &effects, collision.get(), 8000.0f, 8000.0f,
        [](const GameEventPacket&) {});
    enemies.setCombat(combat.get());
  }
  Player& add(uint32_t id, uint32_t character, float x, float y) {
    Player p;
    p.id = id;
    p.characterId = character;
    p.health = p.maxHealth = 5000.0f;
    p.x = x;
    p.y = y;
    players[id] = p;
    return players[id];
  }
  Enemy& at(uint32_t id) {
    Enemy* e = enemies.find(id);
    assert(e);
    return *e;
  }
  void tick() {
    combat->update(TICK_MS);
    enemies.update(TICK_MS, players, &effects);
    effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) tick();
  }
  int stacks(uint32_t playerId, EffectType type) {
    return effects.getPlayerEffects(playerId).getStacks(type);
  }
};

// ---- Bruiser ---------------------------------------------------------------

void test_BruiserHuntsWhoeverCannotStandFirm() {
  World w;
  // A Defender and a Winger, the same distance away on either side.
  w.add(1, C::Suds, -150.0f, 0.0f);
  w.add(2, C::Isaac, 150.0f, 0.0f);
  uint32_t b = w.enemies.spawn(EnemyKind::VenoxaridBruiser, 0.0f, 0.0f);
  w.run(400.0f);
  assert(w.at(b).targetPlayerId == 2);  // the Winger
  // Hitting it harder does not draw it off: a Striker's huge threat does
  // not count (they cannot stand firm either).
  w.add(3, C::Gravon, 0.0f, 150.0f);
  w.enemies.addThreat(b, 3, 5000.0f, 5000.0f);
  w.run(400.0f);
  assert(w.at(b).targetPlayerId != 3);
  // Only someone who stands firm pulls it, with real threat.
  w.enemies.addThreat(b, 1, 4.0f * T::BRUISER_PREY_SCORE,
                      4.0f * T::BRUISER_PREY_SCORE);
  w.run(400.0f);
  assert(w.at(b).targetPlayerId == 1);  // the Defender
  std::cout << "  the Bruiser fixates on the squishy until a Defender pulls it\n";
}

void test_BruiserHaymakerLoadsDebuffs() {
  // On a hero who cannot stand firm: the full hit and every debuff.
  float soft = 0.0f;
  {
    World w;
    Player& isaac = w.add(2, C::Isaac, 60.0f, 0.0f);
    uint32_t b = w.enemies.spawn(EnemyKind::VenoxaridBruiser, 0.0f, 0.0f);
    w.at(b).cooldownMs = 0.0f;
    for (int i = 0; i < 400 && w.stacks(2, EffectType::Vulnerable) == 0; i++) {
      w.tick();
    }
    assert(w.stacks(2, EffectType::Wound) >= T::BRUISER_WOUND);
    assert(w.stacks(2, EffectType::Weakened) >= T::BRUISER_WEAKENED);
    assert(w.stacks(2, EffectType::Vulnerable) >= T::BRUISER_VULNERABLE);
    soft = isaac.maxHealth - isaac.health;
  }
  // On a Defender: less of the hit, a little Wound, nothing else.
  {
    World w;
    Player& suds = w.add(1, C::Suds, 60.0f, 0.0f);
    uint32_t b = w.enemies.spawn(EnemyKind::VenoxaridBruiser, 0.0f, 0.0f);
    w.at(b).cooldownMs = 0.0f;
    for (int i = 0; i < 400 && w.stacks(1, EffectType::Wound) == 0; i++) {
      w.tick();
    }
    assert(w.stacks(1, EffectType::Wound) == T::BRUISER_FIRM_WOUND);
    assert(w.stacks(1, EffectType::Weakened) == 0);
    assert(w.stacks(1, EffectType::Vulnerable) == 0);
    float firm = suds.maxHealth - suds.health;
    assert(firm > 0.0f && firm < soft);
  }
  std::cout << "  the haymaker loads the soft target and glances off the firm\n";
}

// ---- Hex totem -------------------------------------------------------------

uint32_t plantedTotem(World& w, Enemy::HexDebuff debuff) {
  uint32_t t = w.enemies.spawn(EnemyKind::VenoxaridHexTotem, 0.0f, 0.0f);
  w.at(t).hexDebuff = debuff;
  w.at(t).cooldownMs = 0.0f;
  for (int i = 0; i < 300 && !w.at(t).hexPlanted; i++) w.tick();
  assert(w.at(t).hexPlanted);
  return t;
}

void test_HexTotemPlantsNearTheCrewAndStays() {
  World w;
  w.add(2, C::Isaac, 600.0f, 0.0f);
  uint32_t t = w.enemies.spawn(EnemyKind::VenoxaridHexTotem, 0.0f, 0.0f);
  w.run(200.0f);
  assert(!w.at(t).hexPlanted);  // too far: it walks in first
  for (int i = 0; i < 600 && !w.at(t).hexPlanted; i++) w.tick();
  assert(w.at(t).hexPlanted);
  float d = std::hypot(w.at(t).x - 600.0f, w.at(t).y);
  assert(d <= T::HEX_PLANT_RANGE + T::PLAYER_RADIUS + 5.0f);
  // Planted, it never moves: not by shoves, not by the crew walking off.
  float x = w.at(t).x, y = w.at(t).y;
  w.enemies.pushEnemy(w.at(t), 1.0f, 0.0f, 300.0f, 200.0f);
  w.players[2].x = -900.0f;
  w.run(1500.0f);
  assert(w.at(t).x == x && w.at(t).y == y);
  std::cout << "  the totem walks in, plants beside the crew and stays put\n";
}

void test_HexFieldKeepsItsDebuffOnHeroesInside() {
  World w;
  w.add(2, C::Isaac, 100.0f, 0.0f);   // inside the field
  w.add(3, C::Gravon, 100.0f, 0.0f);  // inside, then walks out
  plantedTotem(w, Enemy::HexDebuff::Slow);
  w.players[3].x = T::HEX_FIELD_RADIUS + 200.0f;
  w.run(3000.0f);  // twice the debuff's life: it is being kept on
  assert(w.stacks(2, EffectType::Slow) == T::HEX_SLOW_STACKS);
  assert(w.stacks(3, EffectType::Slow) == 0);
  std::cout << "  the field keeps its debuff on whoever stands in it\n";
}

void test_WingerHealBurnsItOut() {
  World w;
  Player& isaac = w.add(2, C::Isaac, 400.0f, 0.0f);
  Player& gravon = w.add(3, C::Gravon, 100.0f, 0.0f);
  uint32_t t = plantedTotem(w, Enemy::HexDebuff::Weakened);
  // A Striker's heal does nothing to it...
  w.combat->healPlayer(3, gravon, 10.0f);
  assert(w.at(t).state != EnemyState::Dead);
  // ... a Winger's heal on someone in the field burns it out, even from
  // outside the field and at full health.
  (void)isaac;
  w.combat->healPlayer(2, gravon, 10.0f);
  assert(w.at(t).state == EnemyState::Dead);
  assert(w.at(t).hexEnd == Enemy::HexEnd::Cleansed);
  bool credited = false;
  for (const auto& death : w.enemies.takeDeaths()) {
    if (death.enemyId == t) credited = death.killerId == 2;
  }
  assert(credited);
  std::cout << "  a Winger's heal in the field burns the totem out\n";
}

void test_PurifyTurnsItIntoABuffZone() {
  World w;
  w.add(2, C::Isaac, 100.0f, 0.0f);
  uint32_t t = plantedTotem(w, Enemy::HexDebuff::Slow);
  w.run(600.0f);
  assert(w.stacks(2, EffectType::Slow) > 0);
  w.combat->purifyDebuffs(2, 2, false);
  assert(w.at(t).state == EnemyState::Dead);
  assert(w.at(t).hexEnd == Enemy::HexEnd::Purified);
  w.run(3000.0f);
  assert(w.stacks(2, EffectType::Slow) == 0);
  assert(w.stacks(2, EffectType::Haste) > 0);  // the field, flipped
  std::cout << "  a purify in the field turns it into a Haste zone\n";
}

void test_TotemIsSlowToBreakByDamage() {
  World w;
  w.add(3, C::Gravon, 100.0f, 0.0f);
  uint32_t t = plantedTotem(w, Enemy::HexDebuff::Slow);
  float before = w.at(t).health;
  w.combat->damageEnemy(0, w.at(t), 100.0f);
  float taken = before - w.at(t).health;
  assert(std::abs(taken - 100.0f * T::HEX_DAMAGE_TAKEN) < 0.5f);
  // Broken by damage, it says so.
  w.combat->damageEnemy(0, w.at(t), 100000.0f);
  assert(w.at(t).state == EnemyState::Dead);
  assert(w.at(t).hexEnd == Enemy::HexEnd::Broken);
  std::cout << "  damage barely scratches it\n";
}

// ---- Burner ----------------------------------------------------------------

void test_BurnerBurnsHeroesNearIt() {
  World w;
  Player& close = w.add(2, C::Isaac, 60.0f, 0.0f);
  Player& far = w.add(3, C::Gravon, 900.0f, 0.0f);
  uint32_t b = w.enemies.spawn(EnemyKind::MagnarokBurner, 0.0f, 0.0f);
  w.at(b).cooldownMs = 1e9f;  // no claws: only the fire
  w.run(2000.0f);
  assert(close.health < close.maxHealth);
  assert(far.health == far.maxHealth);
  assert(w.at(b).burned > 0.0f);
  assert(!w.at(b).quenched);
  std::cout << "  the Burner's fire burns heroes near it\n";
}

void test_WaterQuenchesItAndItTurnsBrittle() {
  World w(true);
  // On the sea's edge: north of y = -300 is water.
  Player& close = w.add(2, C::Isaac, 0.0f, -230.0f);
  uint32_t b = w.enemies.spawn(EnemyKind::MagnarokBurner, 0.0f, -280.0f);
  w.at(b).cooldownMs = 1e9f;
  w.tick();
  assert(w.at(b).quenched);
  float hp = close.health;
  w.run(2000.0f);
  assert(close.health == hp);  // the fire is out
  // Brittle: hits land harder than on a burning one.
  World dry;
  dry.add(3, C::Gravon, 900.0f, 0.0f);
  uint32_t d = dry.enemies.spawn(EnemyKind::MagnarokBurner, 0.0f, 0.0f);
  float before = w.at(b).health, dryBefore = dry.at(d).health;
  w.combat->damageEnemy(0, w.at(b), 100.0f);
  dry.combat->damageEnemy(0, dry.at(d), 100.0f);
  float wet = before - w.at(b).health, burning = dryBefore - dry.at(d).health;
  assert(std::abs(wet - burning * T::BURNER_BRITTLE_DAMAGE_TAKEN) < 0.5f);
  // Far from the water it never quenches.
  assert(!dry.at(d).quenched);
  std::cout << "  at the water's edge it is quenched and Brittle\n";
}

// ---- The question table ----------------------------------------------------

void test_TheyAreQuestions() {
  assert(Arena::questionFor(EnemyKind::VenoxaridBruiser)->answeredBy ==
         Arena::Archetype::Defender);
  assert(Arena::questionFor(EnemyKind::VenoxaridHexTotem)->answeredBy ==
         Arena::Archetype::Winger);
  assert(Arena::questionFor(EnemyKind::MagnarokBurner)->answeredBy ==
         Arena::Archetype::Playmaker);
  // The question multiplier reaches them like the others.
  World w;
  uint32_t b = w.enemies.spawn(EnemyKind::VenoxaridBruiser, 0.0f, 0.0f);
  assert(std::abs(w.at(b).damage -
                  Arena::enemyDef(EnemyKind::VenoxaridBruiser).damage *
                      T::QUESTION_DAMAGE_MULT) < 0.01f);
  std::cout << "  all three are in the question table\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "H4 question enemies (#126):\n";
  test_BruiserHuntsWhoeverCannotStandFirm();
  test_BruiserHaymakerLoadsDebuffs();
  test_HexTotemPlantsNearTheCrewAndStays();
  test_HexFieldKeepsItsDebuffOnHeroesInside();
  test_WingerHealBurnsItOut();
  test_PurifyTurnsItIntoABuffZone();
  test_TotemIsSlowToBreakByDamage();
  test_BurnerBurnsHeroesNearIt();
  test_WaterQuenchesItAndItTurnsBrittle();
  test_TheyAreQuestions();
  std::cout << "All H4 question tests passed\n";
  return 0;
}
