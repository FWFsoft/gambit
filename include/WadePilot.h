#pragma once

// The CPU pilot for Wade, the Boxer (docs/design/wade-kit.md). CrewPilot
// walks him (the crew brain's orders, crowd steering, dodging); this decides
// which buttons he presses. It reads only what a player can see (the HUD's
// gas, momentum, fatigue, round, calls and counter; the enemies' wind-ups)
// and sends only keys, one press an edge, like the other pilots.
//
// It is a class rather than a tree because a combination is a plan over
// several presses (what was thrown, when, which stacks of Worn Down he has
// put on whom), and a behaviour tree here has no memory between ticks.
//
// Noah's Dec 23 design: the corner's call is the filler, and the finishers
// (Liver Shot, Power Shot) go only by their rules: on a proc, for max
// damage, or against overcapping. Every press names the rule that made it
// (lastRule), which the sim logs as it does the trees' presses.

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Enemy.h"
#include "NetworkProtocol.h"
#include "Player.h"

class WadePilot {
 public:
  // What CrewPilot knows that the kit does not show.
  struct Sense {
    // false: a slow novice. No reactions (slip, guard, footwork), no
    // planned combinations and no corner; just the free jab and the odd
    // punch.
    bool tactics = true;
    // The party is waiting (the tank has not pulled): a good time to sit.
    bool lull = false;
    // Walking out of a telegraph or a ground zone toward (leaveX, leaveY).
    bool leaving = false;
    float leaveX = 0.0f, leaveY = 0.0f;
    uint32_t bossId = 0;
  };

  // The punches, as a combination remembers them.
  enum Punch : uint8_t { None = 0, J, C, H, BJ, BC, L };

  // Fills input.buttons (and the aim) for this tick. `target` is the enemy
  // the crew picked, or null. When he cannot act (on the canvas, on the
  // stool) it also stops his walking.
  void decide(const Player& me,
              const std::unordered_map<uint32_t, Enemy>& enemies,
              const Enemy* target, const Sense& sense, float dtMs,
              ClientInputPacket& input);

  // For tests and debugging: the kit slot of the last press this pilot
  // sent (-1 before any), and what it thinks it has put on an enemy.
  int lastSlot() const { return lastSlotPressed; }
  // The rule behind the last press ("finisher: proc", "combo: 1-1-2"...),
  // and whether this tick's decide() pressed something.
  const std::string& lastRule() const { return lastRuleName; }
  bool pressedNow() const { return pressedThisTick; }
  int wornOn(uint32_t enemyId) const;
  const std::vector<Punch>& plan() const { return planSeq; }
  // Punches thrown (seen to start their cooldown), oldest first.
  const std::vector<Punch>& thrown() const { return history; }

 private:
  struct Worn {
    int stacks = 0;
    float untilMs = 0.0f;
  };

  float nowMs = 0.0f;
  int lastSlotPressed = -1;
  std::string lastRuleName;
  bool pressedThisTick = false;

  // A punch pressed and not yet seen to start its cooldown.
  int pendingSlot = -1;
  Punch pendingPunch = None;
  uint32_t pendingTarget = 0;
  float pendingMs = 0.0f;
  int pendingProcs = 0;  // the procs waiting when it was pressed

  std::vector<Punch> history;
  std::unordered_map<uint32_t, Worn> worn;

  // The plan: punches to throw in order, and how far along it is.
  std::vector<Punch> planSeq;
  size_t planIdx = 0;
  bool planIsCall = false;
  float planLastMs = -1e9f;   // when the last punch of it was thrown
  float planWindowMs = 0.0f;  // when the combination lapses unless extended

  float slipLockUntilMs = 0.0f;
  float stepLockUntilMs = 0.0f;
  float pressLockUntilMs = 0.0f;  // after a one-off button, let it land
  bool guardHold = false;
  float guardStartMs = 0.0f;
  float lastThreatMs = -1e9f;
  float toughSeenMs = -1e9f;  // a tough target last on his hands
  int defaultRotation = 0;    // which of his own combinations is next

  void resolvePending(const Player& me,
                      const std::unordered_map<uint32_t, Enemy>& enemies);
  void clearPlan();
  void extendWindow();
};
