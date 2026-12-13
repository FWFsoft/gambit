// Regression: a hero's Wound tick goes through the owner's damage path, which
// can kill the hero and make a kit clear that hero's effects (Gravon's blade
// form does) or add effects for other ids. EffectManager::update used to
// erase / insert into the map it was iterating: a use-after-free that crashed
// ArenaSim with Gravon in the crew.

#include <cassert>
#include <iostream>
#include <unordered_map>

#include "ArenaData.h"
#include "Effect.h"
#include "EffectManager.h"
#include "Enemy.h"
#include "Logger.h"
#include "Player.h"

namespace {
constexpr float TICK_MS = 1000.0f / 60.0f;

Player makePlayer(uint32_t id) {
  Player p;
  p.id = id;
  p.health = p.maxHealth = 1000.0f;
  return p;
}
}  // namespace

int main() {
  Logger::init();
  std::unordered_map<uint32_t, Player> players;
  std::unordered_map<uint32_t, Enemy> enemies;
  constexpr uint32_t COUNT = 64;  // enough nodes and buckets to force a rehash
  for (uint32_t id = 1; id <= COUNT; ++id) players[id] = makePlayer(id);

  EffectManager fx;
  for (uint32_t id = 1; id <= COUNT; ++id) {
    fx.applyEffect(id, EffectType::Wound, 1, 5000.0f, 0, players);
  }

  int ticks = 0;
  uint32_t nextNew = 1000;
  fx.setPlayerDotHandler([&](uint32_t id, float, uint32_t, EffectType) {
    ++ticks;
    // The kit clears the hero it just downed, and a ripple adds a new id.
    fx.clearEntity(id, false);
    fx.applyEffect(nextNew++, EffectType::Guard, 1, 1000.0f, 0, players);
    return 1.0f;
  });

  for (int i = 0; i < 180; ++i) fx.update(TICK_MS, players, enemies, nullptr);

  assert(ticks > 0 && "the handler ran");
  for (uint32_t id = 1; id <= COUNT; ++id) {
    assert(!fx.getPlayerEffects(id).hasEffect(EffectType::Wound) &&
           "a cleared hero keeps no Wound");
  }
  std::cout << "EffectReentrancy: ok (" << ticks << " ticks)\n";
  return 0;
}
