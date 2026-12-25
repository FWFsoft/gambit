#pragma once

// The CPU pilot for MILES, the Hacker (docs/design/miles-kit.md). CrewPilot
// walks him; this decides what he types, one key at a time, at a person's
// speed (Config::Miles::CPU_KEYS_PER_S) and with a person's typos. It reads
// only what a player can see and sends only keys, so a CPU MILES has no line
// a player could not have typed.
//
// How he chooses: for everyone alive he guesses their health a few seconds
// from now (what is ticking on them, how fast they have been losing health).
// Every line he could type is worth the health it saves, more for whoever is
// closer to dying, over the time it takes to type. The best one wins.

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
  // Someone in the crew, as he reads them.
  struct Patient {
    const Player* p = nullptr;
    float dotPerS = 0.0f;   // Wound and Poison ticking now
    float dotLeft = 0.0f;   // what they still have to tick
    int debuffs = 0;        // kinds he could end
    float hitsPerS = 0.0f;  // everything else, lately
    float ahead = 1.0f;     // their health soon, as a share; below 0: dead
    float worth = 0.0f;     // what one point of their health is worth
    bool near = false;      // W and E reach them
  };
  // A line he could type, and what it is worth a second.
  struct Plan {
    float score = 0.0f;
    int slot = 0;
    uint32_t ally = 0;
    uint8_t flags = 0;
    std::string text;
    bool enter = true;  // false: only the keystrokes, then Escape
  };
  void watch(const std::unordered_map<uint32_t, Player>& players, float dtMs);
  std::vector<Patient> readCrew(
      const Player& me, const std::unordered_map<uint32_t, Player>& players,
      const Sense& sense) const;
  Plan choose(const Player& me, const std::vector<Patient>& crew,
              const Enemy* target, const Player* fallen, const Sense& sense,
              bool lockIn) const;
  void start(const Plan& plan, std::mt19937& rng);

  struct Loss {
    float health = 0.0f;  // with shields, last tick
    float perS = 0.0f;    // smoothed
  };
  std::unordered_map<uint32_t, Loss> losses;

  std::deque<uint8_t> keys;
  std::string typing;
  uint32_t hover = 0;
  int openedWith = 0;
  float nextKeyMs = 0.0f;
  float restMs = 0.0f;  // hands off the keyboard: he walks and pings
  uint32_t sequence = 0;
  bool started = false;
  bool urgent = false;    // the line being typed is for someone's life
  bool mashing = false;   // Up and Enter
  uint32_t lockAlly = 0;  // the last Lock In line, for the arrow key
  std::string lockText;
};
