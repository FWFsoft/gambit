#pragma once

#include "NetworkProtocol.h"

// Only human players with a selected character vote to advance.
struct MatchReadiness {
  int ready = 0;
  int participants = 0;
};

inline MatchReadiness matchReadiness(const MatchStatePacket& match) {
  MatchReadiness count;
  for (const auto& player : match.players) {
    if (player.characterId == 0 || isCpuPlayer(player.playerId)) continue;
    count.participants++;
    if (player.ready) count.ready++;
  }
  return count;
}
