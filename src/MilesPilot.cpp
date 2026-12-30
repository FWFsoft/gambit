#include "MilesPilot.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "ArenaData.h"
#include "EffectManager.h"
#include "MilesTerminal.h"
#include "config/EffectConfig.h"
#include "config/MilesConfig.h"

namespace M = Config::Miles;
using namespace MilesTerm;

namespace {
constexpr int Q = 1, W = 2, E = 3, R = 8, D = 10, F = 11;
constexpr float REST_MS = 450.0f;         // between two lines
constexpr float URGENT_REST_MS = 120.0f;  // when someone is dying
constexpr float AHEAD_S = 3.0f;           // how far ahead he looks
constexpr float DYING = 0.15f;            // `ahead` below this is an emergency
// Without him nobody is healed for the rest of the run. In the sim 2 beat
// both 1.4 (he died first) and 3 (everyone else did).
constexpr float SELF = 2.0f;
constexpr float LOSS_MEMORY_MS = 2000.0f;
// The longest command: the most keystrokes one line can pay for. Typed on E
// or W and dropped with Escape when the real command is on cooldown.
const std::string LONG_WORD = "restore";
// What hurting enemies is worth, against points of health saved.
constexpr float DDOS_WORTH = 22.0f, BREACH_WORTH = 60.0f;
// Tools for the whole crew are kept for trouble that is not one hero's: on
// the Brood Overlord he had spent them on Volgore when all four were
// poisoned.
constexpr int LOCK_IN_FOR = 3;    // in trouble, him included
constexpr int RECURSIVE_FOR = 2;  // others in reach of -r
constexpr float MASH = 1.6f;      // two keys over and over: quicker than typing

float gap(const Player& a, float x, float y) {
  return std::hypot(a.x - x, a.y - y);
}
int count(uint8_t flags) {
  int n = 0;
  for (; flags; flags &= flags - 1) n++;
  return n;
}
}  // namespace

void MilesPilot::watch(const std::unordered_map<uint32_t, Player>& players,
                       float dtMs) {
  for (const auto& [id, p] : players) {
    if (p.characterId == 0) continue;
    const float now = p.health + p.shield;
    const auto [it, fresh] = losses.try_emplace(id, Loss{now, 0.0f});
    if (fresh || dtMs <= 0.0f) continue;
    Loss& l = it->second;
    const float lost = std::max(0.0f, l.health - now) * 1000.0f / dtMs;
    l.perS += (lost - l.perS) * std::min(1.0f, dtMs / LOSS_MEMORY_MS);
    l.health = now;
  }
}

std::vector<MilesPilot::Patient> MilesPilot::readCrew(
    const Player& me, const std::unordered_map<uint32_t, Player>& players,
    const Sense& sense) const {
  std::vector<Patient> crew;
  for (const auto& [id, p] : players) {
    if (p.characterId == 0 || !p.isAlive()) continue;
    Patient one;
    one.p = &p;
    one.near = gap(me, p.x, p.y) <= M::SHORT_RANGE;
    float soon = 0.0f;
    if (sense.effects && sense.tactics) {
      for (const EffectInstance& e :
           sense.effects->getPlayerEffects(id).effects) {
        if (EffectRegistry::getCategory(e.type) != EffectCategory::Debuff) {
          continue;
        }
        float tick = 0.0f;
        if (e.type == EffectType::Wound)
          tick = Config::Effects::WOUND_INTENSITY;
        if (e.type == EffectType::Poison) {
          tick = Config::Effects::POISON_INTENSITY;
        }
        tick *= e.stacks;
        const float left = e.remainingDuration / 1000.0f;
        soon += tick * std::min(left, AHEAD_S);
        // Volgore's own bleed is his fuel: it hurts him, but leave it on.
        if (tick > 0.0f && e.sourceId == id) continue;
        one.dotPerS += tick;
        one.dotLeft += tick * left;
        one.debuffs++;
      }
    }
    const auto lost = losses.find(id);
    if (lost != losses.end()) {
      one.hitsPerS = std::max(0.0f, lost->second.perS - soon / AHEAD_S);
    }
    const float full = std::max(1.0f, p.maxHealth);
    one.ahead = (p.health + p.shield - soon - one.hitsPerS * AHEAD_S) / full;
    // Steeper the nearer they are to dying.
    const float trouble = std::clamp(0.95f - one.ahead, 0.0f, 1.0f);
    one.worth = (0.1f + 3.0f * trouble * std::sqrt(trouble)) *
                (id == me.id ? SELF : 1.0f);
    crew.push_back(one);
  }
  std::sort(crew.begin(), crew.end(), [](const Patient& a, const Patient& b) {
    return a.p->id < b.p->id;
  });
  return crew;
}

MilesPilot::Plan MilesPilot::choose(const Player& me,
                                    const std::vector<Patient>& crew,
                                    const Enemy* target, const Player* fallen,
                                    const Sense& sense, bool lockIn) const {
  Plan best;
  auto ready = [&](int slot) { return lockIn || me.cooldownMs[slot] <= 0.0f; };
  auto flag = [&](uint8_t f) {
    return !lockIn && sense.tactics && ready(slotForFlag(f)) ? f : uint8_t{0};
  };
  // `worth` points of health for typing this.
  auto offer = [&](float worth, int slot, uint32_t ally, uint8_t flags,
                   const std::string& text, bool enter = true) {
    const float presses = 2.0f + count(flags) + static_cast<float>(text.size());
    const float seconds =
        presses / M::CPU_KEYS_PER_S + URGENT_REST_MS / 1000.0f;
    const float score = worth / seconds;
    if (score > best.score) best = {score, slot, ally, flags, text, enter};
  };

  int inTrouble = 0;
  bool dying = false;
  for (const Patient& a : crew) {
    if (a.ahead < 0.45f) inTrouble++;
    if (a.ahead < DYING) dying = true;
  }
  auto othersNear = [&](const Patient& a, auto&& wants) {
    int n = 0;
    for (const Patient& b : crew) {
      n += b.p != a.p && wants(b) &&
           gap(*a.p, b.p->x, b.p->y) <= M::SPREAD_RADIUS;
    }
    return n;
  };

  for (const Patient& a : crew) {
    const uint32_t id = a.p->id;
    const float full = a.p->maxHealth;
    const float coming = a.dotLeft + a.hitsPerS * AHEAD_S;
    // Healing past full is wasted, but health lost while he types is not.
    const float room = full - a.p->health + a.hitsPerS + a.dotPerS;
    auto heal = [&](float amount) { return a.worth * std::min(amount, room); };

    // (The "rule:" tags name each rule for its lesson, as in CrewPilot.cpp.)
    // save: Lock In's keys already heal everyone, so there it is the payload.
    const float typed = lockIn ? 0.0f : 4.0f * M::SAVE_KEY_HEAL;
    if (ready(Q) || (a.ahead < DYING && flag(FLAG_SUDO))) {
      uint8_t flags = ready(Q) ? 0 : FLAG_SUDO;  // rule: save: sudo
      float share = M::SAVE_HEAL;
      if (a.ahead < 0.35f && flag(FLAG_FORCE)) {
        flags |= FLAG_FORCE;
        share *= M::FORCE;  // rule: save: -f
      }
      if (a.ahead < 0.6f) flags |= flag(FLAG_LOOP);  // rule: save: -l
      float worth = heal((share + typed) * full);
      if (flag(FLAG_RECURSIVE) && othersNear(a, [](const Patient& b) {
                                    return b.ahead < 0.5f;
                                  }) >= RECURSIVE_FOR) {
        flags |= FLAG_RECURSIVE;
        worth *= 1.4f;  // rule: save: -r
      }
      if (a.ahead < 0.3f && a.near && flag(FLAG_PIPE) && ready(W)) {
        offer(worth + a.worth * M::FIREWALL * full * 0.7f, Q, id, flags,
              "save|patch");  // rule: save | patch
      }
      offer(worth, Q, id, flags, "save");  // rule: save
    }
    if (!a.near) continue;

    // kill: the ticks it stops, and the stacks later hits would pile onto.
    if (a.debuffs > 0) {
      const float stops = a.worth * (a.dotLeft * 1.3f + 0.05f * full);
      if (ready(E)) {
        uint8_t flags = a.debuffs > 1 && a.dotPerS >= 20.0f && a.ahead < 0.5f
                            ? flag(FLAG_FORCE)
                            : 0;  // rule: kill: -f
        float worth = stops + heal(4.0f * M::KILL_KEY_HEAL * full);
        const int more =
            othersNear(a, [](const Patient& b) { return b.dotPerS >= 10.0f; });
        if (more >= RECURSIVE_FOR && flag(FLAG_RECURSIVE)) {
          flags |= FLAG_RECURSIVE;
          worth *= 1.0f + 0.5f * static_cast<float>(more);  // rule: kill: -r
        }
        offer(worth, E, id, flags, "kill");  // rule: kill
      }
    }
    if (lockIn) continue;
    if (sense.tactics) {
      // On cooldown the keys still work: each takes a second off the worst
      // debuff and heals a little.
      const float letters = static_cast<float>(LONG_WORD.size());
      offer((a.debuffs > 0 ? a.worth * a.dotLeft * 1.1f : 0.0f) +
                heal(letters * M::KILL_KEY_HEAL * full),
            E, id, 0, LONG_WORD, false);  // rule: long words on cooldown
    }
    // patch: worth what is about to hit them.
    const bool front = target && id == target->targetPlayerId;
    const float expect = std::max(coming, front ? 0.35f * full : 0.0f);
    const float space = std::max(0.0f, M::KEY_SHIELD_MAX * full - a.p->shield);
    if (ready(W)) {
      offer(a.worth *
                std::min(expect,
                         std::min(space, 5.0f * M::PATCH_KEY_SHIELD * full) +
                             M::FIREWALL * full * 0.7f),
            W, id, 0, "patch");  // rule: patch
    } else if (sense.tactics) {
      offer(a.worth * std::min({expect, space,
                                static_cast<float>(LONG_WORD.size()) *
                                    M::PATCH_KEY_SHIELD * full}),
            W, id, 0, LONG_WORD, false);
    }
  }
  if (lockIn) return best;

  if (sense.tactics && target && me.cooldownMs[R] <= 0.0f &&
      inTrouble >= std::min(LOCK_IN_FOR, static_cast<int>(crew.size()))) {
    return {1e6f, R, 0, 0, "", true};  // rule: lock in
  }
  if (fallen && me.kitY <= 0.0f && !dying &&
      gap(me, fallen->x, fallen->y) <= M::SHORT_RANGE) {
    return {1e5f, D, fallen->id, 0, "restore", true};  // rule: restore
  }
  if (target && gap(me, target->x, target->y) <= M::SHORT_RANGE) {
    const uint8_t bomb = flag(FLAG_BOMB);  // rule: breach: -b and -f
    if (ready(F)) {
      offer(BREACH_WORTH, F, 0,
            bomb | (inTrouble == 0 ? flag(FLAG_FORCE) : uint8_t{0}),
            "breach");  // rule: breach
    } else {
      offer(DDOS_WORTH, F, 0, bomb, "ddos");  // rule: ddos
    }
  }
  return best;
}

void MilesPilot::start(const Plan& plan, std::mt19937& rng) {
  assert(keys.empty() && plan.slot > 0);
  std::uniform_real_distribution<float> roll(0.0f, 1.0f);
  keys.push_back(static_cast<uint8_t>(SLOT_KEY + plan.slot));
  for (uint8_t f :
       {FLAG_SUDO, FLAG_FORCE, FLAG_RECURSIVE, FLAG_LOOP, FLAG_BOMB}) {
    if (plan.flags & f) {
      keys.push_back(static_cast<uint8_t>(SLOT_KEY + slotForFlag(f)));
    }
  }
  for (char c : plan.text) {
    if (roll(rng) < M::CPU_TYPO_CHANCE) {
      keys.push_back('z');  // in no command
      keys.push_back(KEY_BACKSPACE);
    }
    keys.push_back(static_cast<uint8_t>(c));
  }
  if (plan.slot != R) keys.push_back(plan.enter ? KEY_ENTER : KEY_ESCAPE);
  hover = plan.ally;
  typing = plan.slot == R ? "lock in"
                          : plan.text + (plan.enter ? "" : " (keys only)");
  openedWith = plan.slot;
  started = true;
}

std::vector<TerminalKeyPacket> MilesPilot::decide(
    const Player& me, const std::unordered_map<uint32_t, Player>& players,
    const Enemy* target, const Player* fallen, const Sense& sense,
    std::mt19937& rng, float dtMs) {
  std::vector<TerminalKeyPacket> out;
  started = false;
  auto press = [&](uint8_t key) {
    TerminalKeyPacket packet;
    packet.key = key;
    packet.sequence = ++sequence;
    packet.hoverAllyId = hover;
    out.push_back(packet);
  };
  const bool open = (me.kitMode & Arena::MilesMode::TypingBit) != 0;
  const bool lockIn = (me.kitMode & Arena::MilesMode::LockInBit) != 0;
  nextKeyMs = std::max(0.0f, nextKeyMs - dtMs);
  restMs = std::max(0.0f, restMs - dtMs);
  if (!lockIn) {
    lockText.clear();
    mashing = false;
  }
  watch(players, dtMs);

  const std::vector<Patient> crew = readCrew(me, players, sense);
  const Patient* self = nullptr;
  bool dying = false;
  for (const Patient& a : crew) {
    if (a.p->id == me.id) self = &a;
    dying |= a.ahead < DYING;
  }
  if (!self) {
    keys.clear();
    return out;
  }

  // Getting out of the way, unless what is already on him will kill him
  // first: then he stands and types.
  const bool bleedingOut =
      sense.tactics && self->dotPerS * AHEAD_S >= me.health + me.shield;
  if (sense.leaving && !lockIn && !bleedingOut) {
    keys.clear();
    if (open) press(KEY_ESCAPE);
    restMs = URGENT_REST_MS;
    return out;
  }
  // Someone is suddenly dying: drop a line that was not for a life.
  if (sense.tactics && dying && !urgent && !lockIn && open &&
      keys.size() > 2) {  // rule: drop the line
    keys.clear();
  }

  if (keys.empty()) {
    // A line that was refused, or dropped, is still on the screen.
    if (open && !lockIn) {
      press(KEY_ESCAPE);
      restMs = dying ? URGENT_REST_MS : REST_MS;
      return out;
    }
    if (!lockIn && restMs > 0.0f) return out;
    const Plan plan = choose(me, crew, target, fallen, sense, lockIn);
    if (plan.slot == 0) return out;
    urgent = dying;
    if (!lockIn) {
      start(plan, rng);
    } else if (plan.text == lockText && plan.ally == lockAlly) {
      keys.push_back(KEY_UP);  // rule: lock in: repeat the line
      keys.push_back(KEY_ENTER);
      mashing = true;
    } else {
      // Aim again: close, and reopen on whoever needs it. The line runs on
      // its last letter.
      start(plan, rng);
      keys.pop_back();
      if (open) keys.push_front(KEY_ESCAPE);
      lockText = plan.text;
      lockAlly = plan.ally;
      mashing = false;
    }
  }
  const float everyMs = 1000.0f / (M::CPU_KEYS_PER_S * (mashing ? MASH : 1.0f));
  if (!keys.empty() && nextKeyMs <= 0.0f) {
    press(keys.front());
    keys.pop_front();
    nextKeyMs = everyMs;
    if (keys.empty()) restMs = dying ? URGENT_REST_MS : REST_MS;
  }
  return out;
}
