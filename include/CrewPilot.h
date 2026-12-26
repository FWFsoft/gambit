#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <unordered_map>

#include "ClickOrders.h"
#include "Enemy.h"
#include "MilesPilot.h"
#include "NetworkProtocol.h"
#include "Player.h"
#include "JudasPilot.h"
#include "WadePilot.h"
#include "WalkBlocker.h"

class CrewBrain;

class CrewPilot {
 public:
  // What a CPU MILES typed in the last drive(), for his terminal.
  const std::vector<TerminalKeyPacket>& terminalKeys() const { return typed; }
  // 0 is a slow novice, 100 is the default live pilot.
  void setSkill(int value) { skill = std::clamp(value, 0, 100); }
  // The crew's shared brain (CrewBrain.h): when set and it drives this
  // hero, the brain's orders, crowd steering and rotation trees replace the
  // pilot's own follow / wait-for-tank / approach rules. Special duties
  // (revive, back to the ship, block a Behemoth, free a prisoner) stay
  // here. Not owned.
  void setBrain(CrewBrain* value) { brain = value; }
  // After drive(): the objective this CPU wants to interact with now (the
  // crew brain sent it to work one and it is in reach), else 0. The caller
  // starts the interaction the way a player's ObjectiveInteract would.
  uint32_t interactRequest() const { return interactWanted; }
  // Who counts as a CPU (and so follows a human). Default: isCpuPlayer.
  void setCpuCheck(std::function<bool(uint32_t)> check) {
    isCpu = std::move(check);
  }
  // Wade's presses and why he held back, for the sim's metrics.
  const WadePilot& wadePilot() const { return wade; }

  ClientInputPacket drive(const Player& me,
                          const std::unordered_map<uint32_t, Player>& players,
                          const std::unordered_map<uint32_t, Enemy>& enemies,
                          const MatchStatePacket& match,
                          const CollisionSystem* collision, std::mt19937& rng,
                          float dtMs, uint64_t tick, bool idle = false);

 private:
  int skill = 100;
  float decisionMs = 0.0f;
  bool useTactics = true;
  uint32_t focusId = 0;
  uint32_t aidId = 0;
  uint32_t groupId = 0;
  uint32_t inputSequence = 1;
  float chargeHeldMs = 0.0f;
  float wanderAngle = 0.0f;
  float wanderTimerMs = 0.0f;
  // Leading a Magnarok Burner to water (#126): the shore found for it, kept
  // until it moves away or a second passes (the search walks many tiles).
  uint32_t lureBurnerId = 0;
  bool lureHasShore = false;
  float lureShoreX = 0.0f, lureShoreY = 0.0f;
  float lureBurnerX = 0.0f, lureBurnerY = 0.0f;
  float lureRecheckMs = 0.0f;
  Orders::Order order;
  std::unique_ptr<WalkBlocker> walkBlocker;
  CrewBrain* brain = nullptr;
  JudasPilot judas;  // Judas's presses (JudasPilot.h)
  WadePilot wade;  // Wade's presses (WadePilot.h); the walking stays here
  MilesPilot miles;  // MILES' typing (MilesPilot.h)
  std::vector<TerminalKeyPacket> typed;
  uint32_t interactWanted = 0;
  float interactCooldownMs = 0.0f;  // between interact presses
  std::function<bool(uint32_t)> isCpu = isCpuPlayer;
};
