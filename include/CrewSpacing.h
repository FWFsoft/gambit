#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ArenaData.h"
#include "Player.h"

// Personal space (playtest: the crew bunched into one blob). Living heroes
// closer than CREW_SPACING_PX are eased apart, each moved at most
// CREW_SPACING_PUSH_PX_S. `isCpu` decides who gives way: a CPU gives way
// to a human, so a human's prediction is not fought; two humans (or two
// CPUs) share it. `canMove` holds a stunned or grabbed hero still, and
// `placeOk` may adjust a destination (clamp to the world) and refuses one
// inside a wall.
template <typename IsCpu, typename CanMove, typename PlaceOk>
void spaceCrew(std::unordered_map<uint32_t, Player>& players, float dtMs,
               IsCpu isCpu, CanMove canMove, PlaceOk placeOk) {
  namespace T = Arena::Tuning;
  const float maxStep = T::CREW_SPACING_PUSH_PX_S * dtMs / 1000.0f;
  std::vector<Player*> crew;
  for (auto& [id, player] : players) {
    if (player.characterId == 0 || player.isDead()) continue;
    crew.push_back(&player);
  }
  std::unordered_map<uint32_t, std::pair<float, float>> push;
  for (size_t i = 0; i < crew.size(); i++) {
    for (size_t j = i + 1; j < crew.size(); j++) {
      Player& a = *crew[i];
      Player& b = *crew[j];
      float dx = b.x - a.x;
      float dy = b.y - a.y;
      float d = std::sqrt(dx * dx + dy * dy);
      if (d >= T::CREW_SPACING_PX) continue;
      if (d < 0.01f) {
        // Exactly stacked: split along a stable direction.
        dx = (a.id < b.id) ? 1.0f : -1.0f;
        dy = 0.5f;
        d = std::sqrt(dx * dx + dy * dy);
      }
      const float gap = T::CREW_SPACING_PX - d;
      const bool aCpu = isCpu(a.id);
      const bool bCpu = isCpu(b.id);
      float shareA = 0.5f, shareB = 0.5f;
      if (aCpu != bCpu) {
        shareA = aCpu ? 1.0f : 0.0f;
        shareB = bCpu ? 1.0f : 0.0f;
      }
      push[a.id].first -= dx / d * gap * shareA;
      push[a.id].second -= dy / d * gap * shareA;
      push[b.id].first += dx / d * gap * shareB;
      push[b.id].second += dy / d * gap * shareB;
    }
  }
  for (auto& [id, offset] : push) {
    Player& player = players.at(id);
    if (!canMove(player)) continue;
    const float len = std::hypot(offset.first, offset.second);
    if (len < 0.01f) continue;
    const float scale = std::min(1.0f, maxStep / len);
    float nx = player.x + offset.first * scale;
    float ny = player.y + offset.second * scale;
    if (!placeOk(nx, ny)) continue;
    player.x = nx;
    player.y = ny;
  }
}
