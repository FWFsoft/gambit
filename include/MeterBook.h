#pragma once

// The meters' numbers (ArenaView::drawMeters): what every hero has done
// this run, by source, and the same cut to the current fight.
//
// Damage, healing, threat and interrupts come from the server's ledger,
// by the button that did them (MeterLedgerPacket, about twice a second).
// Damage taken comes from the combat log, by the enemy that dealt it. A
// fight starts at the first number that moves after QUIET_S of nothing and
// stays on screen, frozen, until the next one starts.

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "NetworkProtocol.h"

namespace Meters {

// What a meter window shows. Add a stat here, in statValue and in the
// window's menu (ArenaHud.cpp); nothing else needs to know.
enum class Stat : uint8_t {
  Damage = 0,
  Dps,
  Healing,
  Hps,
  Taken,
  Threat,
  Interrupts,
  Count
};
constexpr int STAT_COUNT = static_cast<int>(Stat::Count);

enum class Segment : uint8_t { Current = 0, Overall };

constexpr float QUIET_S = 5.0f;  // this long with nothing: the fight ended

// One line of a hero's breakdown: a ledger bucket (slot >= 0: an ability
// slot, METER_SOURCE_OTHER or METER_SOURCE_BREAK) or a named source of
// damage taken (slot -1).
struct Source {
  int slot = -1;
  std::string name;
  float value = 0.0f;
};

struct Row {
  uint32_t heroId = 0;
  float value = 0.0f;
};

class Book {
 public:
  // A hero's run totals from the server. A new run number starts over.
  void setLedger(const MeterLedgerPacket& p, float nowS) {
    if (!haveRun || p.run != run) {
      reset();
      run = p.run;
      haveRun = true;
    }
    const bool known = total.count(p.heroId) > 0;
    Totals next = totalOf(p.heroId);
    for (int i = 0; i < METER_SOURCES; i++) {
      next.damage[i] = static_cast<float>(p.damage[i]);
      next.healing[i] = static_cast<float>(p.healing[i]);
      next.threat[i] = static_cast<float>(p.threat[i]);
      next.interrupts[i] = static_cast<float>(p.interrupts[i]);
    }
    const Totals& was = totalOf(p.heroId);
    bool grew = false;
    for (int i = 0; i < METER_SOURCES; i++) {
      grew = grew || next.damage[i] > was.damage[i] ||
             next.healing[i] > was.healing[i] ||
             next.threat[i] > was.threat[i] ||
             next.interrupts[i] > was.interrupts[i];
    }
    if (!known) {
      // First word of this hero (we joined mid-run): where they stand is
      // the baseline, not a fight.
      total[p.heroId] = next;
      if (anyFight) fightBase[p.heroId] = next;
      return;
    }
    if (grew) moved(nowS);
    total[p.heroId] = next;
  }

  // A hit a hero took (CombatLogPacket), named by what dealt it.
  void addTaken(uint32_t heroId, const std::string& source, float amount,
                float nowS) {
    if (amount <= 0.0f) return;
    moved(nowS);
    total[heroId].taken[source] += amount;
  }

  // Every hero with a number for `stat`, biggest first.
  std::vector<Row> rows(Stat stat, Segment seg, float nowS) const {
    std::vector<Row> out;
    if (seg == Segment::Current && !anyFight) return out;
    for (const auto& [id, t] : total) {
      const float v = value(id, stat, seg, nowS);
      if (v >= 0.5f) out.push_back({id, v});
    }
    std::sort(out.begin(), out.end(), [](const Row& a, const Row& b) {
      return a.value != b.value ? a.value > b.value : a.heroId < b.heroId;
    });
    return out;
  }

  float value(uint32_t heroId, Stat stat, Segment seg, float nowS) const {
    float sum = 0.0f;
    for (const Source& s : sources(heroId, stat, seg, nowS)) sum += s.value;
    return sum;
  }

  // What makes up one hero's number, biggest first.
  std::vector<Source> sources(uint32_t heroId, Stat stat, Segment seg,
                              float nowS) const {
    std::vector<Source> out;
    if (seg == Segment::Current && !anyFight) return out;
    auto t = total.find(heroId);
    if (t == total.end()) return out;
    const Totals* base = nullptr;
    if (seg == Segment::Current) {
      auto b = fightBase.find(heroId);
      if (b != fightBase.end()) base = &b->second;
    }
    const float per = (stat == Stat::Dps || stat == Stat::Hps)
                          ? 1.0f / seconds(seg, nowS)
                          : 1.0f;
    if (stat == Stat::Taken) {
      for (const auto& [name, v] : t->second.taken) {
        float was = 0.0f;
        if (base) {
          auto it = base->taken.find(name);
          if (it != base->taken.end()) was = it->second;
        }
        if (v - was >= 0.5f) out.push_back({-1, name, v - was});
      }
    } else {
      const float* now = column(t->second, stat);
      const float* was = base ? column(*base, stat) : nullptr;
      for (int i = 0; i < METER_SOURCES; i++) {
        const float v = now[i] - (was ? was[i] : 0.0f);
        if (v >= 0.5f) out.push_back({i, std::string(), v * per});
      }
    }
    std::sort(out.begin(), out.end(), [](const Source& a, const Source& b) {
      return a.value != b.value ? a.value > b.value : a.slot < b.slot;
    });
    return out;
  }

  // The segment's length in seconds (at least 1): the current fight, or
  // every fight this run added up (time between fights does not count).
  float seconds(Segment seg, float nowS) const {
    if (!anyFight) return 1.0f;
    const float fight = (live(nowS) ? nowS : lastChangeS) - fightStartS;
    const float s = seg == Segment::Current ? fight : closedS + fight;
    return std::max(1.0f, s);
  }

  bool live(float nowS) const {
    return anyFight && nowS - lastChangeS <= QUIET_S;
  }
  bool any() const { return anyFight; }

 private:
  struct Totals {
    float damage[METER_SOURCES] = {};
    float healing[METER_SOURCES] = {};
    float threat[METER_SOURCES] = {};
    float interrupts[METER_SOURCES] = {};
    std::map<std::string, float> taken;
  };
  std::unordered_map<uint32_t, Totals> total, fightBase;
  uint16_t run = 0;
  bool haveRun = false;
  bool anyFight = false;
  float fightStartS = 0.0f, lastChangeS = 0.0f;
  float closedS = 0.0f;  // fights before the current one, this run

  const Totals& totalOf(uint32_t heroId) const {
    static const Totals none;
    auto it = total.find(heroId);
    return it == total.end() ? none : it->second;
  }

  static const float* column(const Totals& t, Stat stat) {
    switch (stat) {
      case Stat::Damage:
      case Stat::Dps:
        return t.damage;
      case Stat::Healing:
      case Stat::Hps:
        return t.healing;
      case Stat::Threat:
        return t.threat;
      case Stat::Interrupts:
        return t.interrupts;
      case Stat::Taken:
      case Stat::Count:
        break;
    }
    assert(false && "no ledger column for this stat");
    return t.damage;
  }

  // A number grew. After a quiet spell that starts a new fight, counted
  // from the totals just before this change.
  void moved(float nowS) {
    if (!anyFight || nowS - lastChangeS > QUIET_S) {
      if (anyFight) closedS += lastChangeS - fightStartS;
      fightBase = total;
      fightStartS = nowS;
      anyFight = true;
    }
    lastChangeS = nowS;
  }

  void reset() {
    total.clear();
    fightBase.clear();
    anyFight = false;
    fightStartS = lastChangeS = closedS = 0.0f;
  }
};

}  // namespace Meters
