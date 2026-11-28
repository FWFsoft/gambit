#pragma once

// Kit tests drive the basic attack the way the old LMB worked: hold it and
// aim. LMB is now an auto-attack on a named target (AbilitySystem::
// updateAutoAttack), so holding it here names the living enemy nearest the
// aim point, as a click on that enemy would.

#include <limits>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EnemySystem.h"
#include "NetworkProtocol.h"

inline uint32_t enemyNearest(EnemySystem &enemies, float x, float y) {
  uint32_t best = 0;
  float bestD = std::numeric_limits<float>::max();
  for (const auto &[id, enemy] : enemies.getEnemies()) {
    if (enemy.state == EnemyState::Dead)
      continue;
    float dx = enemy.x - x, dy = enemy.y - y;
    float d = dx * dx + dy * dy;
    if (d < bestD) {
      bestD = d;
      best = id;
    }
  }
  return best;
}

// setInput, plus the auto-attack target LMB stands for. A tap is one whole
// swing: the target stays named until a swing that is winding up has
// released (clearing it sooner would cancel the swing; tests of cancelling
// call setAttackOrder themselves).
inline void setTestInput(AbilitySystem &combat, EnemySystem &enemies,
                         Player &player, uint8_t buttons, float aimX,
                         float aimY, uint8_t controlFlags = 0) {
  combat.setInput(player, buttons, aimX, aimY);
  if (!Arena::hasAutoAttack(player.characterId))
    return;
  uint32_t target = 0;
  if ((buttons & InputButtons::Primary) != 0) {
    target = enemyNearest(enemies, aimX, aimY);
  } else if (player.swingReleaseMs > 0.0f) {
    target = player.swingTarget;
  }
  combat.setAttackOrder(player, target, controlFlags);
}
