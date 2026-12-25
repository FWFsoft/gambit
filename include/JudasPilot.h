#pragma once

// The CPU pilot for Judas, the Fallen Ronin (docs/design/JUDAS_DOSSIER.md).
// CrewPilot walks him; this decides which buttons he presses, by the
// dossier's 8 s cycle: gold, late, gold, late, then one full cast to cash
// the wounds in. It reads only what a player can see (the draw bar, the
// cooldowns) and sends only keys. Its golden timing never misses, so sims
// show him at his best hands.

#include <string>
#include <unordered_map>

#include "Enemy.h"
#include "NetworkProtocol.h"
#include "Player.h"

class JudasPilot {
public:
  // Fills input.buttons and the aim for this tick. `leaving`: he is walking
  // out of danger, so nothing that dashes or roots him in place.
  void decide(const Player &me,
              const std::unordered_map<uint32_t, Enemy> &enemies,
              const Enemy *target, bool leaving, uint32_t bossId,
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
