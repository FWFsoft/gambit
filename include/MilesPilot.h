#pragma once

// The CPU pilot for MILES, the Hacker (docs/design/miles-kit.md). CrewPilot
// walks him; this decides what he types, one key at a time, at a person's
// speed (Config::Miles::CPU_KEYS_PER_S) and with a person's typos. It reads
// only what a player can see and sends only keys, so a CPU MILES has no line
// a player could not have typed.

#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "Enemy.h"
#include "NetworkProtocol.h"
#include "Player.h"

class EffectManager;

class MilesPilot {
 public:
  struct Sense {
    // false: a slow novice, one plain command at a time.
    bool tactics = true;
    // Walking out of danger: he drops the line and runs.
    bool leaving = false;
    // What is on the crew (the party frames show it); null: not looking.
    const EffectManager* effects = nullptr;
  };

  // The keys he presses this tick. `fallen` is an ally a battle rez can
  // raise, `target` the enemy the crew picked; either may be null.
  std::vector<TerminalKeyPacket> decide(
      const Player& me, const std::unordered_map<uint32_t, Player>& players,
      const Enemy* target, const Player* fallen, const Sense& sense,
      std::mt19937& rng, float dtMs);

  // The line being typed, for the sim's log ("" for none).
  const std::string& line() const { return typing; }
  bool startedNow() const { return started; }
  int slot() const { return openedWith; }

 private:
  void start(int slot, uint32_t ally, uint8_t flags, const std::string& text,
             std::mt19937& rng);

  std::deque<uint8_t> keys;
  std::string typing;
  uint32_t hover = 0;
  int openedWith = 0;
  float nextKeyMs = 0.0f;
  float restMs = 0.0f;  // hands off the keyboard: he walks and pings
  uint32_t sequence = 0;
  bool started = false;
  bool lockedIn = false;  // his first line of this Lock In has gone out
};
