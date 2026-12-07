#pragma once

// ArenaSim's run metrics (ArenaSim --instance): what every hero's every
// button did, per second of fight, and why each hero died. Read with
// docs/design/SIM_METRICS.md. Built on AbilitySystem's combat ledger and
// HealthLedger's hit stream; nothing in the game reads any of it.
//
// The point is to tell, from a headless run, whether the bots are playing
// their heroes properly and whether the content is tuned right: a crew that
// never dies while Isaac leaves most of his buttons unpressed is under-
// tuned; deaths with saves cast on the wrong ally at the wrong time are a
// pilot problem, not a tuning one.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "HealthLedger.h"
#include "Player.h"

namespace SimMetrics {

constexpr int SLOTS = Arena::SLOT_COUNT;
constexpr int HZ = 60;
constexpr int RECAP_TICKS = 5 * HZ;  // a death recap looks back 5 s
constexpr int SAVE_WATCH_TICKS = 4 * HZ;

inline std::string jsonEscape(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    if (static_cast<unsigned char>(c) < 0x20) continue;
    out += c;
  }
  return out;
}

inline std::string slotName(uint32_t characterId, int slot) {
  if (slot == static_cast<int>(Arena::AbilitySlot::Core)) return "";
  const Arena::KitInfo* kit = Arena::kitInfo(characterId);
  if (!kit) return "";
  const Arena::AbilityInfo* a = Arena::slotAbility(*kit, slot);
  return a && a->name ? a->name : "";
}

// Isaac's saves: Sanctuary, Martyr's Vow, Last Light, Answered Prayer,
// Intercession (assets/ai/crew/Isaac.xml).
inline bool isIsaacSave(int slot) {
  return slot == 6 || slot == 7 || slot == 12 || slot == 13 || slot == 14;
}

struct Hit {
  int tick = 0;
  uint32_t playerId = 0;
  float amount = 0.0f;
  std::string source;  // mob name and cause
};

struct SaveWatch {
  uint32_t by = 0, target = 0;
  int slot = -1, tick = 0, pull = 0;
  float hpAtCast = 0.0f;  // target's health fraction when it was cast
  float takenAfter = 0.0f;
  bool died = false;
};

struct Recap {
  std::string hero;
  int pull = 0;
  float second = 0.0f;  // into the pull
  std::vector<std::pair<std::string, float>> sources;  // last 5 s, most first
  float biggest = 0.0f;
  std::string biggestFrom;
  float hpTrail[6] = {};  // health fraction 5, 4, ... 0 s before
  std::vector<std::string> readyOwn;      // own buttons ready at death
  std::vector<std::string> isaacSaves;    // "Last Light 12s", "Sanctuary ready"
  std::string lastSave;                   // Isaac's last save before it
  float healerDistance = -1.0f;
};

struct Hero {
  std::string name;
  uint32_t characterId = 0;
  int fightTicks = 0;  // alive, during a pull
  std::array<int, SLOTS> readyTicks{};  // off cooldown and alive in a fight
  std::array<bool, SLOTS> exists{};
  std::array<bool, SLOTS> timed{};  // a cooldown of 3 s or more: idle counts
  std::array<std::string, SLOTS> names;
  int lastCastSlot = -1;
  std::array<uint32_t, SLOTS> lastUses{};
  int fizzled = 0, cancelledByCc = 0;
  std::deque<float> hp;  // health fraction per tick, last 5 s
  // Mina: Heat on the ball and the Big One when they were spent.
  int lastHeat = 0, lastBig = 0;
  std::vector<int> heatAtSpend, bigAtSpend;
  // Zephyr: Storm Cells and what came with them.
  int lastCalmTick = -100000, lastHurricaneTick = -100000;
  int lastCellTick = -100000;
  int cells = 0, cellsAfterCalm = 0, cellsWithHurricane = 0;
  std::vector<float> calmToCell;  // seconds
  // Isaac.
  int saves = 0, savesWasted = 0, savesEarly = 0, savesThenDied = 0;
};

class Run {
 public:
  Run(AbilitySystem& abilities, EnemySystem& enemies,
      std::unordered_map<uint32_t, Player>& players)
      : abilities(abilities), enemies(enemies), players(players) {
    HealthLedger::sink() = [this](const HealthLedger::Entry& e) {
      Hit h;
      h.tick = tick;
      h.playerId = e.playerId;
      h.amount = e.amount;
      const Enemy* src = this->enemies.find(e.sourceId);
      std::string who = src && src->mob != Arena::InstanceMob::None
                            ? Arena::instanceMobDef(src->mob).key
                            : (e.sourceId ? "enemy" : "world");
      h.source = who + " (" + HealthLedger::causeName(e.cause) + ")";
      hits.push_back(h);
      for (SaveWatch& w : watching) {
        if (w.target == e.playerId) w.takenAfter += e.amount;
      }
    };
  }
  ~Run() { HealthLedger::sink() = nullptr; }
  Run(const Run&) = delete;
  Run& operator=(const Run&) = delete;

  void addHero(uint32_t id, const std::string& name) {
    Hero& h = heroes[id];
    h.name = name;
    h.characterId = players.at(id).characterId;
    for (int s = 0; s < SLOTS; s++) {
      h.names[s] = slotName(h.characterId, s);
      h.exists[s] = !h.names[s].empty();
      const Arena::KitInfo* kit = Arena::kitInfo(h.characterId);
      const Arena::AbilityInfo* a = kit ? Arena::slotAbility(*kit, s) : nullptr;
      h.timed[s] = h.exists[s] && a && a->cooldownMs >= 3000.0f;
    }
    auto it = abilities.slotUses.find(id);
    if (it != abilities.slotUses.end()) h.lastUses = it->second;
    order.push_back(id);
  }

  void startPull(int pullIndex) {
    pull = pullIndex;
    pullTick = 0;
    for (auto& [id, h] : heroes) {
      h.hp.clear();
      h.lastCastSlot = -1;
    }
  }

  // After every sim.step() of a pull.
  void step() {
    tick++;
    pullTick++;
    for (uint32_t id : order) {
      Hero& h = heroes[id];
      const Player& p = players.at(id);
      const auto& uses = abilities.slotUses[id];
      std::array<bool, SLOTS> pressed{};
      for (int s = 0; s < SLOTS; s++) pressed[s] = uses[s] != h.lastUses[s];
      // A cast that ended without firing: stopped by crowd control, or it
      // fizzled (target gone or out of reach, or no mana). Casts root.
      if (h.lastCastSlot >= 0 && p.castSlot != h.lastCastSlot &&
          !pressed[h.lastCastSlot] && !p.isDead()) {
        const ActiveEffects& fx = abilities.effects().getPlayerEffects(id);
        if (fx.hasEffect(EffectType::Stunned) ||
            fx.hasEffect(EffectType::Silenced) || p.forcedMs > 0.0f) {
          h.cancelledByCc++;
        } else {
          h.fizzled++;
        }
      }
      h.lastCastSlot = p.castSlot;
      h.lastUses = uses;
      h.hp.push_back(p.isDead() ? 0.0f : p.health / std::max(1.0f, p.maxHealth));
      while (static_cast<int>(h.hp.size()) > RECAP_TICKS + 1) h.hp.pop_front();
      if (p.isDead()) continue;
      h.fightTicks++;
      for (int s = 1; s < SLOTS; s++) {
        if (h.timed[s] && p.cooldownMs[s] <= 0.0f) h.readyTicks[s]++;
      }
      namespace CI = Arena::CharacterId;
      if (p.characterId == CI::Mina) {
        const int heat = Arena::Tuning::minaHeat(p.resource);
        const int big = Arena::Tuning::minaBigHeat(p.resource);
        if (heat == 0 && h.lastHeat > 0) h.heatAtSpend.push_back(h.lastHeat);
        if (big == 0 && h.lastBig > 0) h.bigAtSpend.push_back(h.lastBig);
        h.lastHeat = heat;
        h.lastBig = big;
      } else if (p.characterId == CI::Zephyr) {
        if (pressed[12]) h.lastCalmTick = tick;
        if (pressed[8]) {
          h.lastHurricaneTick = tick;
          if (tick - h.lastCellTick < 8 * HZ) h.cellsWithHurricane++;
        }
        if (pressed[11]) {
          h.cells++;
          h.lastCellTick = tick;
          const int since = tick - h.lastCalmTick;
          if (since < 10 * HZ) {
            h.cellsAfterCalm++;
            h.calmToCell.push_back(since / static_cast<float>(HZ));
          }
          if (tick - h.lastHurricaneTick < 8 * HZ) h.cellsWithHurricane++;
        }
      } else if (p.characterId == CI::Isaac) {
        for (int s = 0; s < SLOTS; s++) {
          if (!pressed[s] || !isIsaacSave(s)) continue;
          // The ally it went to, as the kit reports it (0: into the
          // lantern, or it found no one).
          auto ct = abilities.castTarget.find(id);
          const uint32_t best = ct == abilities.castTarget.end() ? 0 : ct->second;
          if (!best || !players.count(best)) continue;
          const Player& q = players.at(best);
          const float bestFrac = q.health / std::max(1.0f, q.maxHealth);
          SaveWatch w;
          w.by = id;
          w.target = best;
          w.slot = s;
          w.tick = tick;
          w.pull = pull;
          w.hpAtCast = bestFrac;
          watching.push_back(w);
          h.saves++;
          lastSave[id] = w;
        }
      }
    }
    // Saves whose 4 s are up: judge them.
    for (auto it = watching.begin(); it != watching.end();) {
      if (tick - it->tick < SAVE_WATCH_TICKS) {
        ++it;
        continue;
      }
      finishSave(*it);
      it = watching.erase(it);
    }
    while (!hits.empty() && tick - hits.front().tick > RECAP_TICKS) hits.pop_front();
  }

  // A hero just went down.
  void death(uint32_t id) {
    Hero& h = heroes[id];
    const Player& p = players.at(id);
    Recap r;
    r.hero = h.name;
    r.pull = pull;
    r.second = pullTick / static_cast<float>(HZ);
    std::map<std::string, float> by;
    for (const Hit& hit : hits) {
      if (hit.playerId != id) continue;
      by[hit.source] += hit.amount;
      if (hit.amount > r.biggest) {
        r.biggest = hit.amount;
        r.biggestFrom = hit.source;
      }
    }
    for (auto& kv : by) r.sources.push_back(kv);
    std::sort(r.sources.begin(), r.sources.end(),
              [](auto& a, auto& b) { return a.second > b.second; });
    for (int k = 0; k <= 5; k++) {
      const int back = (5 - k) * HZ;
      const int idx = static_cast<int>(h.hp.size()) - 1 - back;
      r.hpTrail[k] = idx >= 0 && idx < static_cast<int>(h.hp.size())
                         ? h.hp[idx] : (h.hp.empty() ? 1.0f : h.hp.front());
    }
    for (int s = 1; s < SLOTS; s++) {
      if (h.timed[s] && p.cooldownMs[s] <= 0.0f) r.readyOwn.push_back(h.names[s]);
    }
    for (uint32_t other : order) {
      const Player& q = players.at(other);
      if (q.characterId != Arena::CharacterId::Isaac) continue;
      const Hero& isaac = heroes[other];
      if (q.isDead()) {
        r.isaacSaves.push_back("(Isaac is down)");
      } else {
        r.healerDistance = std::hypot(q.x - p.x, q.y - p.y);
        for (int s = 0; s < SLOTS; s++) {
          if (!isIsaacSave(s) || !isaac.exists[s]) continue;
          char buf[96];
          if (q.cooldownMs[s] <= 0.0f) {
            std::snprintf(buf, sizeof buf, "%s ready", isaac.names[s].c_str());
          } else {
            std::snprintf(buf, sizeof buf, "%s %.0fs", isaac.names[s].c_str(),
                          q.cooldownMs[s] / 1000.0f);
          }
          r.isaacSaves.push_back(buf);
        }
      }
      auto ls = lastSave.find(other);
      if (ls != lastSave.end()) {
        char buf[160];
        std::snprintf(buf, sizeof buf, "%s on %s (at %.0f%%) %.1fs before",
                      isaac.names[ls->second.slot].c_str(),
                      heroes[ls->second.target].name.c_str(),
                      100.0f * ls->second.hpAtCast,
                      (tick - ls->second.tick) / static_cast<float>(HZ));
        r.lastSave = buf;
      }
    }
    for (SaveWatch& w : watching) {
      if (w.target == id) w.died = true;
    }
    recaps.push_back(r);
  }

  void finish() {
    for (SaveWatch& w : watching) finishSave(w);
    watching.clear();
  }

  // The text report.
  void print() const {
    std::printf("\n  per hero, per second alive in a fight:\n");
    std::printf("    %-8s %6s %6s %5s %6s %5s %5s %7s %6s %6s %6s %5s %9s %7s %8s\n",
                "hero", "fight", "DPS", "open%", "HPS", "over%", "eaten",
                "prev/s", "self/s", "taken", "poise", "brk", "kick h/s",
                "buttons", "fizzle/cc");
    for (uint32_t id : order) {
      const Hero& h = heroes.at(id);
      const AbilitySystem::Ledger L = ledgerOf(id);
      const float secs = std::max(1.0f, h.fightTicks / static_cast<float>(HZ));
      float dmg = 0, open = 0, heal = 0, over = 0, eaten = 0, prev = 0, poise = 0;
      int brk = 0, hard = 0, soft = 0;
      for (int s = 0; s <= SLOTS; s++) {
        dmg += L.damage[s];
        open += L.intoOpening[s];
        heal += L.heal[s];
        over += L.overheal[s];
        eaten += L.healEaten[s];
        prev += L.prevented[s];
        poise += L.poise[s];
        brk += L.breaks[s];
        hard += L.kicksHard[s];
        soft += L.kicksSoft[s];
      }
      const auto [used, total] = buttons(id);
      std::printf("    %-8s %5.0fs %6.0f %4.0f%% %6.0f %4.0f%% %5.0f %7.0f %6.0f "
                  "%6.0f %6.0f %5d %4d/%-4d %3d/%-3d %3d/%-3d\n",
                  h.name.c_str(), secs, dmg / secs,
                  dmg > 0 ? 100.0f * open / dmg : 0.0f, heal / secs,
                  heal + over > 0 ? 100.0f * over / (heal + over) : 0.0f,
                  eaten, prev / secs, L.selfPrevented / secs, L.taken / secs,
                  poise / secs, brk, hard, soft, used, total, h.fizzled,
                  h.cancelledByCc);
    }
    std::printf("    (open%%: damage into a stunned, airborne, grappled or Off "
                "Balance enemy; prev/s: kept off allies;\n"
                "     self/s: own defences; kick h/s: hard (lockout) / soft; "
                "fizzle/cc: casts that found no target or mana / stopped by CC)\n");
    std::printf("  damage by target (thug enforcer hexer hulk ringleader pylon):\n");
    for (uint32_t id : order) {
      const AbilitySystem::Ledger L = ledgerOf(id);
      float sum = 0;
      for (int m = 1; m < Arena::INSTANCE_MOB_COUNT; m++) sum += L.damageToMob[m];
      std::printf("    %-8s", heroes.at(id).name.c_str());
      for (int m = 1; m < Arena::INSTANCE_MOB_COUNT; m++) {
        std::printf(" %4.0f%%", sum > 0 ? 100.0f * L.damageToMob[m] / sum : 0.0f);
      }
      std::printf("\n");
    }
    std::printf("  abilities (uses, then what they did; idle: share of fight time "
                "it sat off cooldown):\n");
    for (uint32_t id : order) {
      const Hero& h = heroes.at(id);
      const AbilitySystem::Ledger L = ledgerOf(id);
      const auto& uses = usesOf(id);
      std::printf("    %s\n", h.name.c_str());
      for (int s = 0; s <= SLOTS; s++) {
        const bool other = s == SLOTS;
        if (!other && !h.exists[s]) continue;
        const uint32_t n = other ? 0 : uses[s];
        std::string what;
        char buf[96];
        auto add = [&](const char* fmt, double v) {
          if (v <= 0.5) return;
          std::snprintf(buf, sizeof buf, fmt, v);
          what += buf;
        };
        add(" dmg %.0f", L.damage[s]);
        add(" heal %.0f", L.heal[s]);
        add(" overheal %.0f", L.overheal[s]);
        add(" eaten %.0f", L.healEaten[s]);
        add(" prevented %.0f", L.prevented[s]);
        add(" poise %.0f", L.poise[s]);
        add(" breaks %.0f", L.breaks[s]);
        add(" hard kicks %.0f", L.kicksHard[s]);
        add(" soft kicks %.0f", L.kicksSoft[s]);
        if (other && what.empty()) continue;
        const float idle = !other && h.timed[s] && h.fightTicks
                               ? 100.0f * h.readyTicks[s] / h.fightTicks : -1.0f;
        if (other) {
          std::printf("      %-22s %5s %8s%s\n", "(passive, guards)", "", "",
                      what.c_str());
        } else if (idle >= 0.0f) {
          std::printf("      %-22s %5u  idle %3.0f%%%s\n", h.names[s].c_str(), n,
                      idle, what.c_str());
        } else {
          std::printf("      %-22s %5u %10s%s\n", h.names[s].c_str(), n, "",
                      what.c_str());
        }
      }
    }
    printSignals();
    if (!recaps.empty()) std::printf("  deaths:\n");
    for (const Recap& r : recaps) {
      std::printf("    %s, pull %d at %.1fs. Health 5s..0s:", r.hero.c_str(),
                  r.pull, r.second);
      for (float f : r.hpTrail) std::printf(" %.0f%%", 100.0f * f);
      std::printf("\n      last 5s:");
      for (size_t k = 0; k < r.sources.size() && k < 4; k++) {
        std::printf(" %s %.0f;", r.sources[k].first.c_str(), r.sources[k].second);
      }
      std::printf(" biggest %.0f from %s\n", r.biggest, r.biggestFrom.c_str());
      std::printf("      own ready:");
      for (const std::string& s : r.readyOwn) std::printf(" %s,", s.c_str());
      std::printf("\n      Isaac (%.0f px):", r.healerDistance);
      for (const std::string& s : r.isaacSaves) std::printf(" %s,", s.c_str());
      if (!r.lastSave.empty()) std::printf(" last save %s", r.lastSave.c_str());
      std::printf("\n");
    }
  }

  // The same, for scripts: --metrics FILE.
  void writeJson(FILE* f) const {
    std::fprintf(f, "\"heroes\": [\n");
    for (size_t i = 0; i < order.size(); i++) {
      const uint32_t id = order[i];
      const Hero& h = heroes.at(id);
      const AbilitySystem::Ledger L = ledgerOf(id);
      const auto& uses = usesOf(id);
      const auto [used, total] = buttons(id);
      std::fprintf(f,
                   "  {\"name\": \"%s\", \"fightSeconds\": %.1f, \"taken\": %.0f, "
                   "\"selfPrevented\": %.0f, \"shieldedOnMe\": %.0f, "
                   "\"buttonsUsed\": %d, \"buttons\": %d, \"castsFizzled\": %d, "
                   "\"castsCancelledByCc\": %d, \"damageToMob\": {",
                   jsonEscape(h.name).c_str(), h.fightTicks / static_cast<float>(HZ),
                   L.taken, L.selfPrevented, L.shieldedOnMe, used, total,
                   h.fizzled, h.cancelledByCc);
      for (int m = 1; m < Arena::INSTANCE_MOB_COUNT; m++) {
        std::fprintf(f, "%s\"%s\": %.0f", m > 1 ? ", " : "",
                     Arena::instanceMobDef(static_cast<Arena::InstanceMob>(m)).key,
                     L.damageToMob[m]);
      }
      std::fprintf(f, "},\n   \"signals\": {");
      writeSignals(f, h);
      std::fprintf(f, "},\n   \"abilities\": [");
      bool first = true;
      for (int s = 0; s <= SLOTS; s++) {
        const bool other = s == SLOTS;
        if (!other && !h.exists[s]) continue;
        std::fprintf(f,
                     "%s\n    {\"slot\": %d, \"name\": \"%s\", \"uses\": %u, "
                     "\"readySeconds\": %.1f, \"damage\": %.0f, \"intoOpening\": %.0f, "
                     "\"heal\": %.0f, \"overheal\": %.0f, \"healEaten\": %.0f, "
                     "\"prevented\": %.0f, \"poise\": %.0f, \"breaks\": %d, "
                     "\"kicksHard\": %d, \"kicksSoft\": %d}",
                     first ? "" : ",", other ? -1 : s,
                     other ? "(passive)" : jsonEscape(h.names[s]).c_str(),
                     other ? 0u : uses[s],
                     other ? 0.0f : h.readyTicks[s] / static_cast<float>(HZ),
                     L.damage[s], L.intoOpening[s], L.heal[s], L.overheal[s],
                     L.healEaten[s], L.prevented[s], L.poise[s], L.breaks[s],
                     L.kicksHard[s], L.kicksSoft[s]);
        first = false;
      }
      std::fprintf(f, "]}%s\n", i + 1 < order.size() ? "," : "");
    }
    std::fprintf(f, "],\n\"deaths\": [");
    for (size_t i = 0; i < recaps.size(); i++) {
      const Recap& r = recaps[i];
      std::fprintf(f, "%s\n  {\"hero\": \"%s\", \"pull\": %d, \"second\": %.1f, "
                   "\"biggest\": %.0f, \"biggestFrom\": \"%s\", \"hpTrail\": [",
                   i ? "," : "", jsonEscape(r.hero).c_str(), r.pull, r.second,
                   r.biggest, jsonEscape(r.biggestFrom).c_str());
      for (int k = 0; k < 6; k++) std::fprintf(f, "%s%.2f", k ? ", " : "", r.hpTrail[k]);
      std::fprintf(f, "], \"sources\": {");
      for (size_t k = 0; k < r.sources.size(); k++) {
        std::fprintf(f, "%s\"%s\": %.0f", k ? ", " : "",
                     jsonEscape(r.sources[k].first).c_str(), r.sources[k].second);
      }
      std::fprintf(f, "}, \"readyOwn\": [");
      for (size_t k = 0; k < r.readyOwn.size(); k++) {
        std::fprintf(f, "%s\"%s\"", k ? ", " : "", jsonEscape(r.readyOwn[k]).c_str());
      }
      std::fprintf(f, "], \"isaac\": [");
      for (size_t k = 0; k < r.isaacSaves.size(); k++) {
        std::fprintf(f, "%s\"%s\"", k ? ", " : "", jsonEscape(r.isaacSaves[k]).c_str());
      }
      std::fprintf(f, "], \"isaacDistance\": %.0f, \"lastSave\": \"%s\"}",
                   r.healerDistance, jsonEscape(r.lastSave).c_str());
    }
    std::fprintf(f, "]\n");
  }

 private:
  AbilitySystem& abilities;
  EnemySystem& enemies;
  std::unordered_map<uint32_t, Player>& players;
  std::map<uint32_t, Hero> heroes;
  std::vector<uint32_t> order;
  std::deque<Hit> hits;
  std::vector<SaveWatch> watching;
  std::map<uint32_t, SaveWatch> lastSave;
  std::vector<Recap> recaps;
  int tick = 0, pull = 0, pullTick = 0;

  AbilitySystem::Ledger ledgerOf(uint32_t id) const {
    auto it = abilities.ledgers().find(id);
    return it == abilities.ledgers().end() ? AbilitySystem::Ledger{} : it->second;
  }
  std::array<uint32_t, SLOTS> usesOf(uint32_t id) const {
    auto it = abilities.slotUses.find(id);
    return it == abilities.slotUses.end() ? std::array<uint32_t, SLOTS>{}
                                          : it->second;
  }
  // Buttons pressed at least once, of the kit's buttons (auto-attack and
  // Flash left out: everyone has them).
  std::pair<int, int> buttons(uint32_t id) const {
    const Hero& h = heroes.at(id);
    const auto uses = usesOf(id);
    int used = 0, total = 0;
    for (int s = 1; s < SLOTS; s++) {
      if (!h.exists[s] || s == static_cast<int>(Arena::AbilitySlot::Flash)) continue;
      total++;
      used += uses[s] > 0;
    }
    return {used, total};
  }

  void finishSave(const SaveWatch& w) {
    Hero& h = heroes[w.by];
    const float maxHp = std::max(1.0f, players.at(w.target).maxHealth);
    if (w.died) {
      h.savesThenDied++;
    } else if (w.takenAfter < 0.15f * maxHp) {
      h.savesWasted++;  // the ally took little in the next 4 s
    }
    // Martyr's Vow and Intercession go out ahead of the damage by design;
    // early only counts for the emergency saves.
    const bool emergency = w.slot == 6 || w.slot == 12 || w.slot == 13;
    if (emergency && w.hpAtCast > 0.6f) h.savesEarly++;
  }

  static float mean(const std::vector<int>& v) {
    if (v.empty()) return 0.0f;
    float s = 0;
    for (int x : v) s += x;
    return s / v.size();
  }
  static float meanF(const std::vector<float>& v) {
    if (v.empty()) return 0.0f;
    float s = 0;
    for (float x : v) s += x;
    return s / v.size();
  }

  void printSignals() const {
    std::printf("  play signals:\n");
    for (uint32_t id : order) {
      const Hero& h = heroes.at(id);
      namespace CI = Arena::CharacterId;
      if (h.characterId == CI::Mina) {
        int full = 0;
        for (int x : h.heatAtSpend) full += x >= 5;
        std::printf("    Mina: ball spent %zu times at %.1f Heat (%d at 5+), Big One "
                    "%zu times at %.1f\n",
                    h.heatAtSpend.size(), mean(h.heatAtSpend), full,
                    h.bigAtSpend.size(), mean(h.bigAtSpend));
      } else if (h.characterId == CI::Zephyr) {
        std::printf("    Zephyr: %d Storm Cells, %d after a Calm (%.1fs from Calm), "
                    "%d with a Hurricane; casts fizzled %d, stopped by CC %d\n",
                    h.cells, h.cellsAfterCalm, meanF(h.calmToCell),
                    h.cellsWithHurricane, h.fizzled, h.cancelledByCc);
      } else if (h.characterId == CI::Isaac) {
        std::printf("    Isaac: %d saves; %d on an ally above 60%%, %d where the "
                    "ally then took under 15%% in 4s, %d where the ally died anyway "
                    "\n",
                    h.saves, h.savesEarly, h.savesWasted, h.savesThenDied);
      }
    }
  }

  void writeSignals(FILE* f, const Hero& h) const {
    namespace CI = Arena::CharacterId;
    if (h.characterId == CI::Mina) {
      std::fprintf(f, "\"ballSpends\": %zu, \"heatAtSpend\": %.2f, \"bigSpends\": %zu, "
                   "\"bigHeatAtSpend\": %.2f",
                   h.heatAtSpend.size(), mean(h.heatAtSpend), h.bigAtSpend.size(),
                   mean(h.bigAtSpend));
    } else if (h.characterId == CI::Zephyr) {
      std::fprintf(f, "\"stormCells\": %d, \"cellsAfterCalm\": %d, \"calmToCell\": %.2f, "
                   "\"cellsWithHurricane\": %d",
                   h.cells, h.cellsAfterCalm, meanF(h.calmToCell),
                   h.cellsWithHurricane);
    } else if (h.characterId == CI::Isaac) {
      std::fprintf(f, "\"saves\": %d, \"savesEarly\": %d, \"savesWasted\": %d, "
                   "\"savesThenDied\": %d",
                   h.saves, h.savesEarly, h.savesWasted, h.savesThenDied);
    }
  }
};

}  // namespace SimMetrics
