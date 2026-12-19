#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <vector>

#include "NetworkProtocol.h"

// The run recap's server side (docs/design/DECISIONS.md, "Run recap"): what
// each role's moment was this run, kept from the same events the banners are
// made from, so the recap names exactly what the crew saw. No world, no
// network: it can be tested alone.
namespace RunRecap {

// One role's moment, over a run. What counts as the recap's moment:
//   Burst (Striker)    the biggest OPENING BURST of the run: whose, how much
//   Pull (Defender)    the CLEAN PULL that held the most enemies (the faster
//                      one if tied): whose, how many, how fast
//   Save (Winger)      the hero with the most SAVES (the lower id if tied),
//                      and how many
//   Play (Playmaker)   the hero with the most PLAYS MADE, and how many
// Each is shown only if it happened. Nothing here is scored or ranked
// against the other roles; the count is the hero's own.
class Moments {
 public:
  void reset() { *this = Moments{}; }

  // A moment happened. value / value2: Burst damage; Pull enemies and
  // seconds; Save and Play have none.
  void note(uint8_t kind, uint32_t heroId, float value = 0.0f,
            float value2 = 0.0f) {
    if (kind < RoleMoment::Burst || kind > RoleMoment::Play) return;
    Kind& k = kinds[kind - 1];
    k.count[heroId]++;
    const bool counts = kind == RoleMoment::Save || kind == RoleMoment::Play;
    if (counts) return;  // the top count is read at the end
    const bool better =
        !k.any || value > k.value ||
        (kind == RoleMoment::Pull && value == k.value && value2 < k.value2);
    if (better) {
      k.any = true;
      k.hero = heroId;
      k.value = value;
      k.value2 = value2;
    }
  }

  // The moments that happened, in role order (Burst, Save, Pull, Play).
  std::vector<RunRecapMoment> best() const {
    std::vector<RunRecapMoment> out;
    for (uint8_t kind = RoleMoment::Burst; kind <= RoleMoment::Play; kind++) {
      const Kind& k = kinds[kind - 1];
      if (k.count.empty()) continue;
      RunRecapMoment m;
      m.kind = kind;
      if (kind == RoleMoment::Save || kind == RoleMoment::Play) {
        uint32_t hero = 0;
        uint16_t top = 0;
        for (const auto& [id, n] : k.count) {  // ids ascend: lower wins ties
          if (n > top) {
            top = n;
            hero = id;
          }
        }
        m.heroId = hero;
        m.count = top;
      } else {
        m.heroId = k.hero;
        m.count = k.count.at(k.hero);
        m.value = clamp16(k.value);
        m.tenths = clamp16(k.value2 * 10.0f);
      }
      out.push_back(m);
    }
    return out;
  }

 private:
  struct Kind {
    std::map<uint32_t, uint16_t> count;  // per hero, this run
    bool any = false;
    uint32_t hero = 0;
    float value = 0.0f, value2 = 0.0f;
  };
  Kind kinds[RoleMoment::Play];
  static uint16_t clamp16(float v) {
    return static_cast<uint16_t>(std::clamp(v, 0.0f, 65535.0f));
  }
};

// What a hero did since the run began: the ledger now, less the ledger
// when the run began (never below zero). The same subtraction the live
// meters use (ServerGameState::broadcastMeters), so a hero's recap number
// is the meters' Overall number.
inline uint32_t since(uint32_t now, uint32_t atStart) {
  return now > atStart ? now - atStart : 0;
}

}  // namespace RunRecap
