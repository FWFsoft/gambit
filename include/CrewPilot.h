#pragma once

#include <memory>
#include <random>
#include <unordered_map>

#include "ClickOrders.h"
#include "Enemy.h"
#include "NetworkProtocol.h"
#include "Player.h"
#include "WalkBlocker.h"

class CrewPilot {
public:
  ClientInputPacket drive(const Player &me,
                          const std::unordered_map<uint32_t, Player> &players,
                          const std::unordered_map<uint32_t, Enemy> &enemies,
                          const MatchStatePacket &match,
                          const CollisionSystem *collision, std::mt19937 &rng,
                          float dtMs, uint64_t tick, bool idle = false);

private:
  uint32_t inputSequence = 1;
  float chargeHeldMs = 0.0f;
  float wanderAngle = 0.0f;
  float wanderTimerMs = 0.0f;
  Orders::Order order;
  std::unique_ptr<WalkBlocker> walkBlocker;
};
