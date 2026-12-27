#pragma once

// The CPU pilot for Judas, the Fallen Ronin (docs/design/JUDAS_DOSSIER.md).
// CrewPilot walks him; this decides which buttons he presses, by the
// dossier's 8 s cycle: gold, late, gold, late, then one full cast to cash
// the wounds in. The Shift row answers what is in front of him: shots, swings,
// crowds, ground to leave. It reads only what a player can see (the draw bar, the
// cooldowns) and sends only keys. Its golden timing never misses, so sims
// show him at his best hands.

#include <string>
#include <unordered_map>

#include "Enemy.h"
#include "NetworkProtocol.h"
#include "Player.h"

class JudasPilot {
public:
  // How far off he notices an enemy shot.
  static constexpr float SHOT_SIGHT = 600.0f;

  struct Sense {
    // Walking out of danger, and where to: nothing that dashes at the enemy
    // or roots him in place.
    bool leaving = false;
    float leaveX = 0.0f, leaveY = 0.0f;
    uint32_t bossId = 0;
    // An enemy shot closing on him, within SHOT_SIGHT.
    bool shot = false;
    float shotX = 0.0f, shotY = 0.0f;
  };

  // Fills input.buttons and the aim for this tick.
  void decide(const Player &me,
              const std::unordered_map<uint32_t, Enemy> &enemies,
              const Enemy *target, const Sense &sense,
              ClientInputPacket &input);

  // The rule behind the last press, for the sim's timeline.
  const std::string &lastRule() const { return rule; }
  int lastSlot() const { return slot; }
  bool pressedNow() const { return pressed; }

private:
  enum class Plan { Gold, Late, Full };
  Plan plan = Plan::Gold;
  bool lateNext = false; // Crescent alternates gold and late
  std::string rule;
  int slot = -1;
  bool pressed = false;

  void press(const Player &me, ClientInputPacket &input, int which,
             const char *why);
};
