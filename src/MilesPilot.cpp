#include "MilesPilot.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "ArenaData.h"
#include "EffectManager.h"
#include "MilesTerminal.h"
#include "config/MilesConfig.h"

namespace M = Config::Miles;
using namespace MilesTerm;

namespace {
constexpr float REST_MS = 450.0f;  // between two lines
constexpr int Q = 1, W = 2, E = 3, R = 8, D = 10, F = 11;

float fraction(const Player& p) {
  return p.health / std::max(1.0f, p.maxHealth);
}
// How badly someone wants a cleanse: their stacks of what eats health, one
// more for anything else.
int cleanseWorth(const EffectManager& effects, uint32_t playerId) {
  int worth = 0;
  for (const EffectInstance& e : effects.getPlayerEffects(playerId).effects) {
    if (EffectRegistry::getCategory(e.type) != EffectCategory::Debuff) continue;
    const bool eats =
        e.type == EffectType::Wound || e.type == EffectType::Poison;
    worth += eats ? e.stacks : 1;
  }
  return worth;
}
float gap(const Player& a, float x, float y) {
  return std::hypot(a.x - x, a.y - y);
}
}  // namespace

void MilesPilot::start(int slot, uint32_t ally, uint8_t flags,
                       const std::string& text, std::mt19937& rng) {
  assert(keys.empty());
  std::uniform_real_distribution<float> roll(0.0f, 1.0f);
  keys.push_back(static_cast<uint8_t>(SLOT_KEY + slot));
  for (uint8_t f :
       {FLAG_SUDO, FLAG_FORCE, FLAG_RECURSIVE, FLAG_LOOP, FLAG_BOMB}) {
    if (flags & f) {
      keys.push_back(static_cast<uint8_t>(SLOT_KEY + slotForFlag(f)));
    }
  }
  for (char c : text) {
    if (roll(rng) < M::CPU_TYPO_CHANCE) {
      keys.push_back('z');  // in no command
      keys.push_back(KEY_BACKSPACE);
    }
    keys.push_back(static_cast<uint8_t>(c));
  }
  keys.push_back(KEY_ENTER);
  hover = ally;
  typing = text;
  openedWith = slot;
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
  if (!lockIn) lockedIn = false;

  if (sense.leaving && !lockIn) {
    keys.clear();
    if (open) press(KEY_ESCAPE);
    restMs = REST_MS;
    return out;
  }
  if (keys.empty()) {
    // A line that was refused is still on the screen.
    if (open && !lockIn) {
      press(KEY_ESCAPE);
      restMs = REST_MS;
      return out;
    }
    restMs = lockIn ? 0.0f : std::max(0.0f, restMs - dtMs);
    if (restMs > 0.0f) return out;

    const Player* worst = nullptr;
    int hurt = 0;
    std::vector<const Player*> crew;
    for (const auto& [id, p] : players) {
      if (p.characterId != 0 && p.isAlive()) crew.push_back(&p);
    }
    std::sort(crew.begin(), crew.end(),
              [](const Player* a, const Player* b) { return a->id < b->id; });
    for (const Player* p : crew) {
      if (fraction(*p) < 0.6f) hurt++;
      // A healer who falls heals nobody: his own trouble counts double.
      const auto need = [&](const Player& q) {
        return fraction(q) - (q.id == me.id ? 0.15f : 0.0f);
      };
      if (!worst || need(*p) < need(*worst)) worst = p;
    }
    if (!worst) return out;
    const float low = fraction(*worst);
    auto ready = [&](int slot) { return me.cooldownMs[slot] <= 0.0f; };
    const bool inReach =
        target && gap(me, target->x, target->y) <= M::SHORT_RANGE;

    const bool sudo =
        sense.tactics && low < 0.35f && ready(slotForFlag(FLAG_SUDO));

    if (lockIn) {
      // One save by hand, then the arrow and Enter for all he is worth.
      hover = worst->id;
      if (!lockedIn) {
        for (char c : std::string("save")) {
          keys.push_back(static_cast<uint8_t>(c));
        }
        lockedIn = true;
      } else {
        keys.push_back(KEY_UP);
        keys.push_back(KEY_ENTER);
      }
      typing = "save";
    } else if (fallen && me.kitY <= 0.0f &&
               gap(me, fallen->x, fallen->y) <= M::SHORT_RANGE) {
      start(D, fallen->id, 0, "restore", rng);
    } else if (sense.tactics && target && ready(R) &&
               (hurt >= 2 || (low < 0.3f && !ready(Q)))) {
      hover = worst->id;
      typing = "lock in";
      openedWith = R;
      started = true;
      keys.push_back(SLOT_KEY + R);
    } else if (low < 0.7f && (ready(Q) || sudo)) {
      uint8_t flags = 0;
      if (sense.tactics) {
        if (!ready(Q)) flags |= FLAG_SUDO;
        if (low < 0.5f && ready(slotForFlag(FLAG_FORCE))) flags |= FLAG_FORCE;
        if (ready(slotForFlag(FLAG_LOOP))) flags |= FLAG_LOOP;
        if (hurt >= 2 && ready(slotForFlag(FLAG_RECURSIVE))) {
          flags |= FLAG_RECURSIVE;
        }
      }
      const bool pipe = sense.tactics && low < 0.55f && ready(W) &&
                        ready(slotForFlag(FLAG_PIPE)) &&
                        gap(me, worst->x, worst->y) <= M::SHORT_RANGE;
      start(Q, worst->id, flags, pipe ? "save|patch" : "save", rng);
    } else {
      // Who in reach wants a cleanse, a shield, a firewall.
      const Player *ill = nullptr, *weak = nullptr, *front = nullptr;
      int worth = 1, ills = 0;
      for (const Player* p : crew) {
        if (gap(me, p->x, p->y) > M::SHORT_RANGE) continue;
        if (sense.effects && sense.tactics) {
          int w = cleanseWorth(*sense.effects, p->id);
          // Volgore bleeds on purpose: leave him to it while he is well.
          if (p->characterId == Arena::CharacterId::Volgore &&
              fraction(*p) > 0.5f) {
            w = 0;
          }
          if (w > 1) ills++;
          // Whoever is nearest to dying of it first.
          w = static_cast<int>(std::lround(w * (1.5f - fraction(*p))));
          if (w > worth) {
            worth = w;
            ill = p;
          }
        }
        if (!weak || fraction(*p) < fraction(*weak)) weak = p;
        if (target && p->id == target->targetPlayerId) front = p;
      }
      const uint8_t bomb =
          sense.tactics && ready(slotForFlag(FLAG_BOMB)) ? FLAG_BOMB : 0;
      if (ill && (ready(E) || worth >= 4)) {
        // Every key takes time off the debuff, cooldown or not.
        const bool all =
            ills >= 2 && ready(E) && ready(slotForFlag(FLAG_RECURSIVE));
        start(E, ill->id, all ? FLAG_RECURSIVE : uint8_t{0}, "kill", rng);
        if (!ready(E)) keys.back() = KEY_ESCAPE;
      } else if (weak && fraction(*weak) < 0.75f) {
        // The keys shield whether or not the firewall is ready.
        start(W, weak->id, 0, "patch", rng);
        if (!ready(W)) keys.back() = KEY_ESCAPE;
      } else if (front && ready(W)) {
        start(W, front->id, 0, "patch", rng);
      } else if (inReach && ready(F)) {
        const uint8_t deep =
            sense.tactics && low > 0.7f && ready(slotForFlag(FLAG_FORCE))
                ? FLAG_FORCE
                : 0;
        start(F, 0, bomb | deep, "breach", rng);
      } else if (inReach) {
        start(F, 0, bomb, "ddos", rng);
      }
    }
  }
  // Mashing two keys is quicker than typing.
  const float everyMs =
      1000.0f / (lockIn ? M::CPU_KEYS_PER_S * 1.6f : M::CPU_KEYS_PER_S);
  if (!keys.empty() && nextKeyMs <= 0.0f) {
    press(keys.front());
    keys.pop_front();
    nextKeyMs = everyMs;
    if (keys.empty()) restMs = lockIn ? 0.0f : REST_MS;
  }
  return out;
}
