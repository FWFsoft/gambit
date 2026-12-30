// MILES, the Hacker (Winger): docs/design/miles-kit.md. Numbers in
// include/config/MilesConfig.h, the command line in MilesTerminal.h.
//
// An ability key opens a terminal over his head. The key is a channel: it
// sets how far the line reaches and what every correct key does. The command
// is the payload, on Enter. So nothing here is cast by a button press: keys
// arrive one at a time (onTerminalKey) and a submitted line casts its
// commands through AbilitySystem::castFromKit.
//
// Kits are shared per character type, so his state lives in `states`, keyed
// by his player id. What his HUD needs is in the TerminalState packet and:
// resource, the streak; kitX, ms left of Lock In; kitY, ms until restore is
// back; kitMode, MilesMode bits.

#include <algorithm>
#include <cassert>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "CollisionSystem.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Ground.h"
#include "MilesTerminal.h"
#include "config/MilesConfig.h"

namespace {

namespace M = Config::Miles;
using namespace MilesTerm;
namespace Mode = Arena::MilesMode;

float dist(float x0, float y0, float x1, float y1) {
  return std::hypot(x1 - x0, y1 - y0);
}

constexpr int SAVE = 1, PATCH = 2, KILL = 3, ULT = 8, SSH = 10, BREACH = 11;

int homeSlot(Cmd cmd) {
  switch (cmd) {
    case Cmd::Save:
      return SAVE;
    case Cmd::Patch:
      return PATCH;
    case Cmd::Kill:
      return KILL;
    case Cmd::Ssh:
      return SSH;
    case Cmd::Breach:
    case Cmd::Ddos:
      return BREACH;
    case Cmd::Restore:
      return SAVE;  // its cooldown is its own (restoreMs)
    default:
      break;
  }
  assert(false && "a real command has a slot");
  return SAVE;
}

// The last word of a name, in lowercase letters: "Yard Hulk" is hulk.
std::string slug(const std::string& name) {
  const size_t space = name.find_last_of(' ');
  std::string out;
  for (char c : space == std::string::npos ? name : name.substr(space + 1)) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (c >= 'a' && c <= 'z') out += c;
  }
  return out.empty() ? "host" : out;
}

class MilesKit : public Kit {
 public:
  struct Firewall {
    uint32_t ally = 0;
    float cap = 0.0f, leftMs = 0.0f;
    bool bomb = false;
  };
  struct Crack {
    float amount = 0.0f, leftMs = 0.0f;
  };
  // A command being cast: castFromKit calls back into cast() with it.
  struct Running {
    Cmd cmd = Cmd::None;
    uint32_t target = 0;
    uint8_t flags = 0;
  };
  struct State {
    Terminal term;
    int streak = 0;
    float idleMs = 0.0f;  // since the last key or ping
    float fadeMs = 0.0f;
    float lockInMs = 0.0f;
    float restoreMs = 0.0f;    // cooldown
    float restoreBank = 0.0f;  // health the keys have added to the dead ally
    float messageMs = 0.0f;
    float keyBudget = M::MAX_KEYS_PER_S;
    uint32_t allyId = 0, enemyId = 0;  // who the keys (and the wrong-side
                                       // commands) go to
    uint32_t pingedAlly = 0, pingedEnemy = 0;
    bool outOfRange = false;
    uint32_t ack = 0;
    Running running;
    std::vector<Firewall> firewalls;
    std::map<uint32_t, Crack> cracks;
    std::unordered_map<uint32_t, uint32_t> attacker;  // ally -> last enemy
    std::map<uint32_t, std::string> enemyNames;
    std::vector<uint8_t> sentState, sentNames;
  };
  std::unordered_map<uint32_t, State> states;
  State& of(uint32_t id) { return states[id]; }

  // ---- who can be named ---------------------------------------------------
  static bool nameable(const Enemy& e) {
    return e.state != EnemyState::Dead && !Arena::isCivilian(e.type) &&
           !e.isPrisoner();
  }

  std::vector<Host> hosts(AbilitySystem& sys, const Player& self, State& s) {
    std::vector<Host> out;
    std::set<std::string> used;
    auto unique = [&](const std::string& base) {
      std::string name = base;
      for (int n = 2; !used.insert(name).second; n++) {
        name = base + std::to_string(n);
      }
      return name;
    };
    std::map<uint32_t, const Player*> crew;
    for (const auto& [id, p] : sys.allPlayers()) {
      if (p.characterId != 0) crew[id] = &p;
    }
    for (const auto& [id, p] : crew) {
      if (out.size() >= 12) break;
      out.push_back({id, false, p->isDead(),
                     unique(slug(Arena::kitInfo(p->characterId)->name))});
    }
    std::vector<std::pair<float, const Enemy*>> near;
    for (const auto& [id, e] : sys.enemySystem().getEnemies()) {
      const float d = dist(self.x, self.y, e.x, e.y);
      if (nameable(e) && d <= M::NAME_RANGE) near.emplace_back(d, &e);
    }
    std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) {
      return a.first != b.first ? a.first < b.first
                                : a.second->id < b.second->id;
    });
    if (near.size() > M::NAMED_ENEMIES) near.resize(M::NAMED_ENEMIES);
    // An enemy keeps its name while it is around; a dead one's is free for
    // the next of its kind.
    std::map<uint32_t, std::string> names;
    for (const auto& [d, e] : near) {
      const auto had = s.enemyNames.find(e->id);
      if (had != s.enemyNames.end() && used.insert(had->second).second) {
        names[e->id] = had->second;
      }
    }
    for (const auto& [d, e] : near) {
      std::string& name = names[e->id];
      if (name.empty()) {
        name = unique(slug(e->mob != Arena::InstanceMob::None
                               ? Arena::instanceMobDef(e->mob).name
                               : Arena::enemyName(e->type)));
      }
      out.push_back({e->id, true, false, name});
    }
    s.enemyNames = std::move(names);
    return out;
  }
  static const Host* hostById(const std::vector<Host>& all, uint32_t id,
                              bool enemy) {
    for (const Host& h : all) {
      if (h.id == id && h.enemy == enemy) return &h;
    }
    return nullptr;
  }

  // ---- targets ------------------------------------------------------------
  static bool hostileKey(int channel) { return channel == BREACH; }
  static bool reaches(const State& s, const Player& self, float x, float y) {
    return s.term.channel() == SAVE || s.lockInMs > 0.0f ||
           dist(self.x, self.y, x, y) <= M::SHORT_RANGE;
  }

  // The ally an ability key starts on: under the cursor (dead ones too), the
  // selected one, the last one pinged, himself.
  static uint32_t allyPrefill(AbilitySystem& sys, const Player& self,
                              const State& s) {
    const uint32_t hovered = self.hoverAllyId & ~HOVER_ALLY_SELECTED;
    if (Player* p = hovered ? sys.findPlayer(hovered) : nullptr;
        p && p->characterId != 0) {
      return hovered;
    }
    if (Player* p = s.pingedAlly ? sys.findPlayer(s.pingedAlly) : nullptr;
        p && p->isAlive() && p->characterId != 0) {
      return s.pingedAlly;
    }
    return self.id;
  }
  // The enemy F starts on: the last one pinged, else the one nearest the
  // cursor among those in reach.
  static uint32_t enemyPrefill(AbilitySystem& sys, const Player& self,
                               const State& s) {
    auto inReach = [&](const Enemy& e) {
      return nameable(e) &&
             dist(self.x, self.y, e.x, e.y) <= M::SHORT_RANGE + e.radius;
    };
    if (Enemy* e = s.pingedEnemy ? sys.findEnemy(s.pingedEnemy) : nullptr;
        e && inReach(*e)) {
      return e->id;
    }
    uint32_t best = 0;
    float bestD = 1e18f;
    for (const auto& [id, e] : sys.enemySystem().getEnemies()) {
      const float d = dist(self.aimX, self.aimY, e.x, e.y);
      if (inReach(e) && (d < bestD || (d == bestD && id < best))) {
        best = id;
        bestD = d;
      }
    }
    return best;
  }

  static bool isDeadAlly(AbilitySystem& sys, uint32_t id) {
    Player* p = id ? sys.findPlayer(id) : nullptr;
    return p && p->characterId != 0 && p->isDead();
  }

  // The command the open key suggests.
  static Cmd ghost(AbilitySystem& sys, const Player& self, const State& s,
                   const std::vector<Host>& all) {
    const Host* named = findHost(all, s.term.target());
    if (named && !named->enemy && isDeadAlly(sys, named->id)) {
      return Cmd::Restore;
    }
    switch (s.term.channel()) {
      case SAVE:
        return Cmd::Save;
      case PATCH:
        return Cmd::Patch;
      case KILL:
        return Cmd::Kill;
      case SSH:
        return Cmd::Ssh;
      default:
        return self.cooldownMs[BREACH] > 0.0f && s.lockInMs <= 0.0f
                   ? Cmd::Ddos
                   : Cmd::Breach;
    }
  }

  // ---- keys ---------------------------------------------------------------
  static float flow(const State& s) {
    return 1.0f +
           M::FLOW_PER_STEP * std::min(M::FLOW_STEPS, s.streak / M::FLOW_STEP);
  }

  void say(State& s, const std::string& text) {
    s.term.say(text);
    s.messageMs = M::MESSAGE_MS;
  }

  void openTerminal(AbilitySystem& sys, Player& self, State& s, int channel) {
    s.allyId = allyPrefill(sys, self, s);
    s.enemyId = enemyPrefill(sys, self, s);
    s.restoreBank = 0.0f;
    const std::vector<Host> all = hosts(sys, self, s);
    // The keys do nothing useful on a corpse but one thing, on any key.
    const bool enemy =
        hostileKey(channel) && !(isDeadAlly(sys, s.allyId) &&
                                 !(self.hoverAllyId & HOVER_ALLY_SELECTED));
    const Host* host = hostById(all, enemy ? s.enemyId : s.allyId, enemy);
    s.term.open(channel, host ? host->name : "");
    self.vx = self.vy = 0.0f;
  }

  // Turns a Shift key's flag on or off, or says why not.
  void pressFlag(Player& self, State& s, uint8_t key) {
    const uint8_t flag = flagForSlotKey(key);
    const int slot = slotForFlag(flag);
    const bool on = (s.term.flags() & flag) == 0;
    if (on && s.lockInMs <= 0.0f && self.cooldownMs[slot] > 0.0f) {
      say(s, wait(self.cooldownMs[slot]));
      return;
    }
    if (s.term.isOpen()) {
      s.term.press(key, {}, Cmd::None, false);
      if (!s.term.message().empty()) s.messageMs = M::MESSAGE_MS;
    } else if (flag != FLAG_PIPE) {
      s.term.toggleFlag(flag);  // armed for the next line
    }
  }
  static std::string wait(float ms) {
    return "ready in " +
           std::to_string(static_cast<int>(std::ceil(ms / 1000.0f))) + "s";
  }

  void onTerminalKey(AbilitySystem& sys, Player& self,
                     const TerminalKeyPacket& in) override {
    State& s = of(self.id);
    s.ack = in.sequence;
    if (validKey(in.key) && self.isAlive()) {
      self.hoverAllyId = in.hoverAllyId;
      handleKey(sys, self, s, in.key, in.walkKeys != 0);
    }
    mirror(self, s);
    send(sys, self, s);
  }

  void handleKey(AbilitySystem& sys, Player& self, State& s, uint8_t key,
                 bool walkKeys) {
    const bool able = sys.canUseAbilities(self);
    const bool locked = s.lockInMs > 0.0f;
    bool counts = s.keyBudget >= 1.0f;
    if (counts) s.keyBudget -= 1.0f;
    s.idleMs = 0.0f;

    if (!s.term.isOpen()) {
      if (key < SLOT_KEY) {
        // A letter typed as the last line closed: it opens the next one.
        if (walkKeys && (key == 'w' || key == 'd')) return;
        key = slotKeyForLetter(static_cast<char>(key));
        if (key == 0) return;
      }
      if (flagForSlotKey(key) != 0) {
        pressFlag(self, s, key);
        return;
      }
      const int slot = key - SLOT_KEY;
      if (!able) return;
      if (slot == ULT) {
        if (self.cooldownMs[ULT] <= 0.0f) sys.castFromKit(self, ULT);
        return;
      }
      openTerminal(sys, self, s, slot);
      if (locked && counts) lockInKey(sys, self, s);
      return;
    }

    if (locked && counts && able && key != KEY_ESCAPE) lockInKey(sys, self, s);
    if (flagForSlotKey(key) != 0) {
      pressFlag(self, s, key);
      return;
    }
    const std::vector<Host> all = hosts(sys, self, s);
    const Cmd suggested = ghost(sys, self, s, all);
    const KeyResult did = s.term.press(key, all, suggested, locked);
    if (!s.term.message().empty()) s.messageMs = M::MESSAGE_MS;
    if (did.closed) {
      s.restoreBank = 0.0f;
      return;
    }
    if (did.named) retarget(sys, s, all);
    if (!locked) {
      if (did.typo) {
        if (s.streak > 0) sys.kitNote(self.id, "flow.lostToTypo");
        s.streak = 0;
        sys.kitNote(self.id, "terminal.typos");
      }
      if (did.wentOff && s.term.channel() == SAVE) {
        if (s.streak > 0) sys.kitNote(self.id, "flow.lostToQ");
        s.streak = 0;
      }
      if (did.correct && counts) {
        sys.kitNote(self.id, "terminal.keys");
        if (!(s.term.offGhost() && s.term.channel() == SAVE)) s.streak++;
        if (able) keyEffect(sys, self, s);
      }
    }
    const bool now = locked && did.finished;
    if (did.submit || now) submit(sys, self, s, all, suggested, able);
  }

  // The line names someone new: the keys follow, if they work on them.
  void retarget(AbilitySystem& sys, State& s, const std::vector<Host>& all) {
    const Host* h = findHost(all, s.term.target());
    if (!h) return;
    if (h->enemy) {
      s.enemyId = h->id;
    } else {
      if (h->id != s.allyId) s.restoreBank = 0.0f;
      s.allyId = h->id;
    }
    (void)sys;
  }

  // One correct key.
  void keyEffect(AbilitySystem& sys, Player& self, State& s) {
    const int channel = s.term.channel();
    AbilitySystem::CreditSlot credit(sys, self.id, channel);
    const float power = flow(s);
    s.outOfRange = false;
    const Host* named = nullptr;
    const std::vector<Host> all = hosts(sys, self, s);
    named = findHost(all, s.term.target());
    // A dead ally: whatever the key, it builds the health they rise with.
    if (named && !named->enemy && named->dead) {
      Player* p = sys.findPlayer(named->id);
      assert(p);
      if (!sys.canBattleRez(*p)) return;
      if (!reaches(s, self, p->x, p->y)) {
        s.outOfRange = true;
        return;
      }
      s.allyId = p->id;
      s.restoreBank +=
          power * (channel == SAVE ? M::RESTORE_KEY_Q : M::RESTORE_KEY);
      sys.fxTether(self.x, self.y, p->x, p->y, 160.0f, VfxTheme::Heal);
      return;
    }
    if (hostileKey(channel)) {
      Enemy* e = sys.findEnemy(s.enemyId);
      if (!e || !nameable(*e)) {
        s.enemyId = enemyPrefill(sys, self, s);
        e = sys.findEnemy(s.enemyId);
      }
      if (!e || !reaches(s, self, e->x, e->y)) {
        s.outOfRange = true;
        return;
      }
      Crack& crack = s.cracks[e->id];
      crack.amount =
          std::min(M::CRACK_MAX, crack.amount + M::CRACK_PER_KEY * power);
      crack.leftMs = M::CRACK_MS;
      sys.fxTether(self.x, self.y, e->x, e->y, 120.0f, VfxTheme::Psychic);
      sys.damageEnemy(self.id, *e, M::BREACH_KEY_DAMAGE * power);
      return;
    }
    Player* p = sys.findPlayer(s.allyId);
    if (!p || !p->isAlive() || !reaches(s, self, p->x, p->y)) {
      s.outOfRange = true;
      return;
    }
    switch (channel) {
      case SAVE:
        sys.healPlayer(self.id, *p, M::SAVE_KEY_HEAL * power * p->maxHealth);
        break;
      case PATCH:
        sys.grantShield(
            *p,
            std::max(p->shield, std::min(M::KEY_SHIELD_MAX * p->maxHealth,
                                         p->shield + M::PATCH_KEY_SHIELD *
                                                         power * p->maxHealth)),
            M::KEY_SHIELD_MS);
        break;
      case KILL: {
        auto& fx = sys.effects().mutableEffects(p->id, false);
        if (EffectInstance* e = worstDebuff(fx)) {
          e->remainingDuration =
              std::max(1.0f, e->remainingDuration - M::KILL_KEY_MS * power);
        }
        sys.healPlayer(self.id, *p, M::KILL_KEY_HEAL * power * p->maxHealth);
        break;
      }
      case SSH:
        sys.boostSpeed(self, M::SSH_KEY_SPEED * power, M::SSH_SPEED_MAX,
                       M::SSH_SPEED_MS);
        if (p->id != self.id) {
          sys.boostSpeed(*p, M::SSH_KEY_SPEED * power, M::SSH_SPEED_MAX,
                         M::SSH_SPEED_MS);
        }
        break;
      default:
        assert(false && "every channel has a keystroke effect");
    }
    if (p->id != self.id) {
      sys.fxTether(self.x, self.y, p->x, p->y, 120.0f,
                   channel == PATCH ? VfxTheme::Ice
                   : channel == SSH ? VfxTheme::Wind
                                    : VfxTheme::Heal);
    }
  }

  // Lock In: any key, right or wrong, heals every ally and builds the streak.
  void lockInKey(AbilitySystem& sys, Player& self, State& s) {
    AbilitySystem::CreditSlot credit(sys, self.id, ULT);
    s.streak++;
    sys.kitNote(self.id, "lockIn.keys");
    const float power = flow(s);
    for (uint32_t id : crewIds(sys)) {
      if (Player* p = sys.findPlayer(id); p && p->isAlive()) {
        sys.healPlayer(self.id, *p, M::LOCK_IN_KEY_HEAL * power * p->maxHealth);
      }
    }
  }

  static std::vector<uint32_t> crewIds(AbilitySystem& sys) {
    std::vector<uint32_t> ids;
    for (const auto& [id, p] : sys.allPlayers()) {
      if (p.characterId != 0) ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
  }

  // The debuff kill goes for: the one with the most stacks, then the longest
  // left. Not Doomed, and nothing Doomed protects.
  static EffectInstance* worstDebuff(ActiveEffects& fx) {
    if (fx.hasEffect(EffectType::Doomed)) return nullptr;
    EffectInstance* worst = nullptr;
    for (EffectInstance& e : fx.effects) {
      if (EffectRegistry::getCategory(e.type) != EffectCategory::Debuff) {
        continue;
      }
      if (!worst || e.stacks > worst->stacks ||
          (e.stacks == worst->stacks &&
           e.remainingDuration > worst->remainingDuration)) {
        worst = &e;
      }
    }
    return worst;
  }

  // ---- Enter --------------------------------------------------------------
  // Who a command goes to: the name on the line if it is the right kind,
  // else whoever the keys last worked on there.
  const Host* recipient(AbilitySystem& sys, const Player& self, State& s,
                        const std::vector<Host>& all, const std::string& name,
                        Cmd cmd) {
    const bool enemy = cmdHostile(cmd);
    const Host* named = findHost(all, name);
    if (named && named->enemy == enemy) return named;
    const Host* kept = hostById(all, enemy ? s.enemyId : s.allyId, enemy);
    if (kept) return kept;
    return hostById(
        all, enemy ? enemyPrefill(sys, self, s) : allyPrefill(sys, self, s),
        enemy);
  }

  // Why this command cannot run on them ("" if it can).
  std::string refusal(AbilitySystem& sys, const Player& self, const State& s,
                      Cmd cmd, const Host* to, bool sudo) {
    if (!to) return "No route to host";
    if (to->enemy) {
      const Enemy* e = sys.findEnemy(to->id);
      assert(e);
      if (!reaches(s, self, e->x, e->y)) return "No route to host";
    } else {
      const Player* p = sys.findPlayer(to->id);
      assert(p);
      if (cmd == Cmd::Restore) {
        if (!p->isDead()) return "Host is already up";
        if (!sys.canBattleRez(*p)) return "Host is gone for this run";
      } else if (p->isDead()) {
        return "Host is down";
      }
      if (!reaches(s, self, p->x, p->y)) return "No route to host";
      if (cmd == Cmd::Ssh && p->id == self.id) return "Already on this host";
      if (cmd == Cmd::Kill &&
          !worstDebuff(sys.effects().mutableEffects(p->id, false))) {
        return "No such process";
      }
    }
    if (s.lockInMs > 0.0f || sudo || cmd == Cmd::Ddos) return "";
    const float left =
        cmd == Cmd::Restore ? s.restoreMs : self.cooldownMs[homeSlot(cmd)];
    return left > 0.0f ? "Permission denied: " + wait(left) : "";
  }

  void submit(AbilitySystem& sys, Player& self, State& s,
              const std::vector<Host>& all, Cmd suggested, bool able) {
    const Line line = s.term.line(all, suggested);
    assert(line.complete);
    const uint8_t flags = line.flags | s.term.flags();
    const bool free = s.lockInMs > 0.0f;
    auto refuse = [&](const std::string& why) {
      sys.kitNote(self.id, "terminal.refused");
      say(s, why);
    };
    if (!able) {
      refuse("Connection lost");
      return;
    }
    for (uint8_t f : {FLAG_FORCE, FLAG_RECURSIVE, FLAG_LOOP, FLAG_BOMB,
                      FLAG_PIPE, FLAG_SUDO}) {
      const float left = self.cooldownMs[slotForFlag(f)];
      if ((flags & f) != 0 && !free && left > 0.0f) {
        refuse(std::string(f == FLAG_PIPE        ? "|"
                           : f == FLAG_SUDO      ? "sudo"
                           : f == FLAG_FORCE     ? "-f"
                           : f == FLAG_RECURSIVE ? "-r"
                           : f == FLAG_LOOP      ? "-l"
                                                 : "-b") +
               " " + wait(left));
        return;
      }
    }
    // Both commands must be able to run, or neither does.
    std::vector<Running> runs;
    std::string name = s.term.target(), firstName;
    for (const Segment& seg : line.segments) {
      if (!seg.name.empty()) name = seg.name;
      if (!name.empty() && !findHost(all, name)) {
        refuse("Unknown host " + name);
        return;
      }
      const Host* to = recipient(sys, self, s, all, name, seg.cmd);
      const std::string why =
          refusal(sys, self, s, seg.cmd, to, (flags & FLAG_SUDO) != 0);
      if (!why.empty()) {
        refuse(line.segments.size() > 1
                   ? std::string(cmdName(seg.cmd)) + ": " + why
                   : why);
        return;
      }
      if (runs.empty()) firstName = to->name;
      runs.push_back({seg.cmd, to->id, flags});
    }
    const bool twice = runs.size() == 2 && runs[0].cmd == runs[1].cmd &&
                       runs[0].cmd != Cmd::Ddos;
    if (twice && !free) {
      refuse(std::string(cmdName(runs[0].cmd)) + ": Permission denied");
      return;
    }

    for (const Running& run : runs) {
      (cmdHostile(run.cmd) ? s.enemyId : s.allyId) = run.target;
      s.running = run;
      const int slot = homeSlot(run.cmd);
      const float before = self.cooldownMs[slot];
      sys.kitNote(self.id, std::string("cmd.") + cmdName(run.cmd));
      sys.pressNote(self.id, slot, describe(sys, run));
      sys.castFromKit(self, slot);
      s.running = Running{};
      // The cooldown is the command's, so ddos and restore leave their
      // slot's alone, a forced command starts over, and Lock In has none.
      const bool own = run.cmd != Cmd::Ddos && run.cmd != Cmd::Restore;
      self.cooldownMs[slot] =
          own && !free
              ? Arena::slotAbility(*Arena::kitInfo(self.characterId), slot)
                    ->cooldownMs
              : before;
      if (run.cmd == Cmd::Restore && !free)
        s.restoreMs = M::RESTORE_COOLDOWN_MS;
    }
    if (!free) {
      for (uint8_t f : {FLAG_FORCE, FLAG_RECURSIVE, FLAG_LOOP, FLAG_BOMB,
                        FLAG_PIPE, FLAG_SUDO}) {
        if ((flags & f) == 0) continue;
        const int slot = slotForFlag(f);
        self.cooldownMs[slot] =
            Arena::slotAbility(*Arena::kitInfo(self.characterId), slot)
                ->cooldownMs;
        sys.slotUses[self.id][slot]++;
      }
    }
    s.restoreBank = 0.0f;
    // In Lock In the prompt stays, on the same target, for the next line.
    s.term.ran(firstName, free);
    if (free) s.term.setTarget(firstName);
  }

  static std::string describe(AbilitySystem& sys, const Running& run) {
    std::string out = cmdName(run.cmd);
    for (auto [f, text] : {std::pair<uint8_t, const char*>{FLAG_FORCE, " -f"},
                           {FLAG_RECURSIVE, " -r"},
                           {FLAG_LOOP, " -l"},
                           {FLAG_BOMB, " -b"},
                           {FLAG_PIPE, " (piped)"},
                           {FLAG_SUDO, " (sudo)"}}) {
      if (run.flags & f) out += text;
    }
    if (!cmdHostile(run.cmd)) {
      const Player* p = sys.findPlayer(run.target);
      const Arena::KitInfo* k = p ? Arena::kitInfo(p->characterId) : nullptr;
      if (k) out += std::string(" on ") + k->name;
    }
    return out;
  }

  // ---- payloads -----------------------------------------------------------
  bool canCast(AbilitySystem&, const Player& self, int slot) override {
    // Only the ping answers to a button, and not while he types.
    return slot == 0 && !of(self.id).term.isOpen();
  }

  void cast(AbilityContext& ctx, int slot) override {
    AbilitySystem& sys = ctx.sys;
    Player& self = ctx.self;
    State& s = of(self.id);
    if (slot == 0) {
      ping(sys, self, s);
      return;
    }
    if (slot == ULT) {
      s.lockInMs = M::LOCK_IN_MS;
      sys.fxRing(self.x, self.y, 120.0f, VfxTheme::Heal);
      sys.fxBurst(self.x, self.y, 80.0f, VfxTheme::Holy);
      if (!s.term.isOpen()) openTerminal(sys, self, s, SAVE);
      return;
    }
    const Running run = s.running;
    assert(run.cmd != Cmd::None);
    if (!cmdHostile(run.cmd)) sys.noteCastTarget(self.id, run.target);
    apply(sys, self, s, run, 1.0f);
  }

  void ping(AbilitySystem& sys, Player& self, State& s) {
    s.idleMs = 0.0f;
    if (self.controlFlags & ControlFlags::TargetAlly) {
      Player* p = sys.findPlayer(self.castTargetId);
      if (!p || !p->isAlive()) return;
      s.pingedAlly = p->id;
      sys.noteCastTarget(self.id, p->id);
      sys.fxTether(self.x, self.y, p->x, p->y, 160.0f, VfxTheme::Heal);
      sys.healPlayer(self.id, *p, M::PING_HEAL * p->maxHealth);
    } else if (Enemy* e = sys.findEnemy(self.castTargetId)) {
      s.pingedEnemy = e->id;
      sys.fxTether(self.x, self.y, e->x, e->y, 160.0f, VfxTheme::Neutral);
      sys.damageEnemy(self.id, *e, M::PING_DAMAGE, DamageFlag::Basic);
    }
  }

  // Runs one command, at `scale` of its size (a -l repeat is weaker and does
  // not loop again).
  void apply(AbilitySystem& sys, Player& self, State& s, const Running& run,
             float scale) {
    const bool wide = (run.flags & FLAG_RECURSIVE) != 0;
    const bool bomb = (run.flags & FLAG_BOMB) != 0;
    const bool force = (run.flags & FLAG_FORCE) != 0;
    const float power = scale * (force ? M::FORCE : 1.0f);
    std::set<uint32_t> blasted;  // once per command, however many blasts
    if (cmdHostile(run.cmd)) {
      Enemy* first = sys.findEnemy(run.target);
      if (!first || !nameable(*first)) return;
      const float x = first->x, y = first->y;
      std::vector<std::pair<uint32_t, float>> hit = {{first->id, power}};
      if (wide) {
        sys.enemiesInCircle(x, y, M::SPREAD_RADIUS, [&](Enemy& e) {
          if (e.id != run.target && nameable(e)) {
            hit.emplace_back(e.id, power * M::SPREAD);
          }
        });
        sys.fxRing(x, y, M::SPREAD_RADIUS, VfxTheme::Psychic);
      }
      for (const auto& [id, share] : hit) {
        Enemy* e = sys.findEnemy(id);
        if (!e || e->state == EnemyState::Dead) continue;
        sys.fxTether(self.x, self.y, e->x, e->y, 260.0f, VfxTheme::Psychic);
        sys.fxBurst(e->x, e->y, 46.0f, VfxTheme::Psychic);
        if (run.cmd == Cmd::Ddos) {
          sys.damageEnemy(self.id, *e, M::DDOS_DAMAGE * share);
        } else {
          const int full = force ? M::FORCE_BREACH_STACKS : M::BREACH_STACKS;
          breach(sys, self, *e, share < power || scale < 1.0f ? 1 : full);
        }
      }
      if (bomb) blast(sys, self, x, y, scale, blasted);
    } else if (run.cmd == Cmd::Ssh) {
      ssh(sys, self, run, force, wide, bomb, blasted);
    } else {
      Player* first = sys.findPlayer(run.target);
      if (!first) return;
      const float x = first->x, y = first->y;
      std::vector<std::pair<uint32_t, float>> to = {{first->id, power}};
      if (wide) {
        for (uint32_t id : crewIds(sys)) {
          const Player* p = sys.findPlayer(id);
          if (id != run.target &&
              Ground::dist(p->x, p->y, x, y) <= M::SPREAD_RADIUS &&
              p->isDead() == (run.cmd == Cmd::Restore)) {
            to.emplace_back(id, power * M::SPREAD);
          }
        }
        sys.fxRing(x, y, M::SPREAD_RADIUS, VfxTheme::Heal);
      }
      for (const auto& [id, share] : to) {
        Player* p = sys.findPlayer(id);
        if (!p) continue;
        payAlly(sys, self, s, *p, run, share, scale, bomb, force, blasted);
      }
    }
    if ((run.flags & FLAG_LOOP) != 0) loop(sys, self, run);
  }

  void loop(AbilitySystem& sys, Player& self, Running run) {
    run.flags &= static_cast<uint8_t>(~FLAG_LOOP);
    const uint32_t id = self.id;
    if (run.cmd == Cmd::Ssh) return;  // ssh hops back by itself
    AbilitySystem* sysPtr = &sys;
    sys.schedule(M::LOOP_DELAY_MS, [this, sysPtr, id, run]() {
      Player* me = sysPtr->findPlayer(id);
      if (!me || !me->isAlive()) return;
      Running again = run;
      // The one it raised is up now: heal them again.
      if (again.cmd == Cmd::Restore) again.cmd = Cmd::Save;
      apply(*sysPtr, *me, of(id), again, M::LOOP);
    });
  }

  void payAlly(AbilitySystem& sys, Player& self, State& s, Player& p,
               const Running& run, float share, float scale, bool bomb,
               bool force, std::set<uint32_t>& blasted) {
    if (run.cmd == Cmd::Restore) {
      if (!sys.canBattleRez(p)) return;
      const float part =
          std::min(1.0f, M::RESTORE_HEALTH * share + s.restoreBank);
      sys.battleRez(self, p, part * p.maxHealth);
      sys.kitNote(self.id, "restore.health", part);
    } else if (p.isDead()) {
      return;
    }
    switch (run.cmd) {
      case Cmd::Save:
        sys.healPlayer(self.id, p, M::SAVE_HEAL * share * p.maxHealth);
        sys.fxBurst(p.x, p.y, 60.0f, VfxTheme::Heal);
        break;
      case Cmd::Patch:
        s.firewalls.push_back(
            {p.id, M::FIREWALL * share * p.maxHealth, M::FIREWALL_MS, bomb});
        sys.fxRing(p.x, p.y, 60.0f, VfxTheme::Ice);
        return;  // its blast waits for the hit it eats
      case Cmd::Kill:
        for (int n = force ? 2 : 1; n > 0; n--) kill(sys, self, p, bomb);
        sys.fxBurst(p.x, p.y, 44.0f, VfxTheme::Heal);
        return;  // its blast is the debuff itself
      default:
        break;
    }
    if (bomb) blast(sys, self, p.x, p.y, scale, blasted);
  }

  void kill(AbilitySystem& sys, Player& self, Player& p, bool thrown) {
    const EffectInstance* worst =
        worstDebuff(sys.effects().mutableEffects(p.id, false));
    if (!worst) return;
    const EffectType type = worst->type;
    const int stacks = worst->stacks;
    sys.creditCleanse(self.id, p.id, type);
    sys.effects().removeEffect(p.id, false, type);
    sys.kitNote(self.id, "kill.removed");
    if (!thrown) return;
    sys.fxRing(p.x, p.y, M::BOMB_RADIUS, VfxTheme::Shadow);
    std::vector<uint32_t> near;
    sys.enemiesInCircle(p.x, p.y, M::BOMB_RADIUS,
                        [&](Enemy& e) { near.push_back(e.id); });
    for (uint32_t id : near) {
      if (Enemy* e = sys.findEnemy(id); e && nameable(*e)) {
        sys.applyToEnemy(*e, type, stacks, self.id);
      }
    }
  }

  // Breached is Vulnerable up to `stacks`: another breach refreshes it and
  // never piles higher.
  static void breach(AbilitySystem& sys, Player& self, Enemy& e, int stacks) {
    const int have =
        sys.effects().getEnemyEffects(e.id).getStacks(EffectType::Vulnerable);
    if (have < stacks) {
      sys.applyToEnemy(e, EffectType::Vulnerable, stacks - have, self.id,
                       M::BREACH_MS);
    } else if (EffectInstance* fx = sys.effects()
                                        .mutableEffects(e.id, true)
                                        .findEffect(EffectType::Vulnerable)) {
      fx->remainingDuration = std::max(fx->remainingDuration, M::BREACH_MS);
    }
  }

  void ssh(AbilitySystem& sys, Player& self, const Running& run, bool force,
           bool wide, bool bomb, std::set<uint32_t>& blasted) {
    Player* to = sys.findPlayer(run.target);
    if (!to || to->isDead()) return;
    const float fromX = self.x, fromY = self.y;
    if (!landNear(sys, self, to->x, to->y)) return;
    sys.fxDashTrail(fromX, fromY, self.x, self.y, VfxTheme::Wind);
    if (force) {
      sys.healPlayer(self.id, *to, M::FORCE_SSH_HEAL * to->maxHealth);
    }
    if (wide) {
      for (uint32_t id : crewIds(sys)) {
        Player* p = sys.findPlayer(id);
        if (p->isAlive() &&
            Ground::dist(p->x, p->y, self.x, self.y) <= M::SPREAD_RADIUS) {
          sys.boostSpeed(*p, M::SPREAD_SSH_SPEED, M::SPREAD_SSH_SPEED,
                         M::SSH_SPEED_MS);
        }
      }
      sys.fxRing(self.x, self.y, M::SPREAD_RADIUS, VfxTheme::Wind);
    }
    if (bomb) blast(sys, self, self.x, self.y, 1.0f, blasted);
    if (run.flags & FLAG_LOOP) {
      AbilitySystem* sysPtr = &sys;
      const uint32_t id = self.id;
      sys.schedule(M::LOOP_DELAY_MS, [sysPtr, id, fromX, fromY]() {
        Player* me = sysPtr->findPlayer(id);
        if (!me || !me->isAlive()) return;
        const float x = me->x, y = me->y;
        sysPtr->blinkPlayer(*me, fromX, fromY);
        sysPtr->fxDashTrail(x, y, me->x, me->y, VfxTheme::Wind);
      });
    }
  }

  static bool landNear(AbilitySystem& sys, Player& self, float x, float y) {
    constexpr float radius = Arena::Tuning::PLAYER_RADIUS;
    constexpr float around[][2] = {{1, 0},  {-1, 0}, {0, 1},   {0, -1}, {1, 1},
                                   {-1, 1}, {1, -1}, {-1, -1}, {0, 0}};
    for (const auto& o : around) {
      float tx = x + o[0] * radius * 2.5f, ty = y + o[1] * radius * 2.5f;
      sys.clampToWorld(tx, ty);
      const CollisionSystem* walls = sys.collisionSystem();
      if (walls && !walls->isPositionValid(tx, ty, radius)) continue;
      sys.blinkPlayer(self, tx, ty);
      return true;
    }
    return false;
  }

  static void blast(AbilitySystem& sys, Player& self, float x, float y,
                    float scale, std::set<uint32_t>& blasted) {
    AbilitySystem::CreditSlot credit(sys, self.id, slotForFlag(FLAG_BOMB));
    sys.fxRing(x, y, M::BOMB_RADIUS, VfxTheme::Fire);
    sys.fxBurst(x, y, M::BOMB_RADIUS * 0.6f, VfxTheme::Fire);
    sys.enemiesInCircle(x, y, M::BOMB_RADIUS, [&](Enemy& e) {
      if (nameable(e) && blasted.insert(e.id).second) {
        sys.damageEnemy(self.id, e, M::BOMB_DAMAGE * scale,
                        DamageFlag::Explosion);
      }
    });
  }

  // ---- what others do -----------------------------------------------------
  // A firewall eats the next big hit on whoever has it.
  float eat(AbilitySystem& sys, Player& self, uint32_t allyId, float damage) {
    State& s = of(self.id);
    const Player* ally = sys.findPlayer(allyId);
    if (!ally || damage < M::BIG_HIT * ally->maxHealth) return damage;
    for (size_t i = 0; i < s.firewalls.size(); i++) {
      if (s.firewalls[i].ally != allyId) continue;
      const Firewall wall = s.firewalls[i];
      s.firewalls.erase(s.firewalls.begin() + static_cast<long>(i));
      sys.noteGuardSlot(PATCH);
      sys.fxBurst(ally->x, ally->y, 70.0f, VfxTheme::Ice);
      const float eaten = std::min(damage, wall.cap);
      sys.kitNote(self.id, "firewall.ate", eaten);
      if (wall.bomb) {
        // After this hit is settled: a blast can kill whoever dealt it.
        const auto by = s.attacker.find(allyId);
        const uint32_t enemyId = by == s.attacker.end() ? 0 : by->second;
        const float x = ally->x, y = ally->y;
        AbilitySystem* sysPtr = &sys;
        const uint32_t id = self.id;
        sys.schedule(0.0f, [sysPtr, id, enemyId, x, y]() {
          Player* me = sysPtr->findPlayer(id);
          const Enemy* e = sysPtr->findEnemy(enemyId);
          std::set<uint32_t> once;
          if (me) blast(*sysPtr, *me, e ? e->x : x, e ? e->y : y, 1.0f, once);
        });
      }
      return damage - eaten;
    }
    return damage;
  }
  float onAllyAttacked(AbilitySystem&, Player& self, Player& ally, Enemy& enemy,
                       float damage) override {
    of(self.id).attacker[ally.id] = enemy.id;
    return damage;
  }
  float onTakeDamage(AbilitySystem& sys, Player& self, float damage,
                     uint32_t enemyId) override {
    if (enemyId != 0) of(self.id).attacker[self.id] = enemyId;
    return eat(sys, self, self.id, damage);
  }
  float onCreatureDamaged(AbilitySystem& sys, Player& self, bool isEnemy,
                          uint32_t targetId, float damage) override {
    if (!isEnemy) return eat(sys, self, targetId, damage);
    State& s = of(self.id);
    const auto crack = s.cracks.find(targetId);
    if (crack == s.cracks.end()) return damage;
    sys.kitNote(self.id, "crack.damage", damage * crack->second.amount);
    return damage * (1.0f + crack->second.amount);
  }

  // ---- upkeep -------------------------------------------------------------
  float speedMultiplier(const Player& self) const override {
    const auto it = states.find(self.id);
    return it != states.end() && it->second.term.isOpen() ? 0.0f : 1.0f;
  }

  bool onLethal(AbilitySystem& sys, Player& self) override {
    State& s = of(self.id);
    s.term.close();
    s.lockInMs = 0.0f;
    s.streak = 0;
    s.restoreBank = 0.0f;
    mirror(self, s);
    send(sys, self, s);
    return false;
  }

  void tutorialSet(AbilitySystem& sys, Player& self, const std::string& what,
                   float value, uint32_t entity) override {
    (void)sys;
    (void)entity;
    State& s = of(self.id);
    if (what == "keys") {  // the fight is held: keep the prompt answering
      s.keyBudget = M::MAX_KEYS_PER_S;
      return;
    }
    assert(false && "unknown tutorial value");
  }

  void onRoundStart(Player& self) override {
    // A new run: the history goes with everything else. What was last sent
    // and seen stays, so the client's prompt closes too.
    State& s = of(self.id);
    const uint32_t ack = s.ack;
    std::vector<uint8_t> sentState = std::move(s.sentState);
    s = State{};
    s.ack = ack;
    s.sentState = std::move(sentState);
  }

  void tick(AbilitySystem& sys, Player& self, float dtMs) override {
    State& s = of(self.id);
    s.keyBudget = std::min(M::MAX_KEYS_PER_S,
                           s.keyBudget + M::MAX_KEYS_PER_S * dtMs / 1000.0f);
    s.restoreMs = std::max(0.0f, s.restoreMs - dtMs);
    if (s.lockInMs > 0.0f) {
      s.lockInMs = std::max(0.0f, s.lockInMs - dtMs);
      if (s.lockInMs <= 0.0f && s.term.isOpen()) s.term.close();
    }
    if (s.messageMs > 0.0f) {
      s.messageMs -= dtMs;
      if (s.messageMs <= 0.0f) s.term.say("");
    }
    s.idleMs += dtMs;
    if (s.idleMs > M::FLOW_IDLE_MS && s.streak > 0 && s.lockInMs <= 0.0f) {
      s.fadeMs += dtMs;
      while (s.fadeMs >= M::FLOW_FADE_MS && s.streak > 0) {
        s.fadeMs -= M::FLOW_FADE_MS;
        s.streak--;
      }
    } else {
      s.fadeMs = 0.0f;
    }
    for (Firewall& w : s.firewalls) {
      w.leftMs -= dtMs;
      const Player* p = sys.findPlayer(w.ally);
      if (!p || p->isDead()) w.leftMs = 0.0f;
    }
    s.firewalls.erase(
        std::remove_if(s.firewalls.begin(), s.firewalls.end(),
                       [](const Firewall& w) { return w.leftMs <= 0.0f; }),
        s.firewalls.end());
    for (auto it = s.cracks.begin(); it != s.cracks.end();) {
      it->second.leftMs -= dtMs;
      it = it->second.leftMs <= 0.0f ? s.cracks.erase(it) : std::next(it);
    }
    mirror(self, s);
    send(sys, self, s);
  }

  static void mirror(Player& self, const State& s) {
    self.resource = static_cast<uint8_t>(std::min(255, s.streak));
    self.kitX = s.lockInMs;
    self.kitY = s.restoreMs;
    self.kitMode =
        static_cast<uint8_t>((s.term.isOpen() ? Mode::TypingBit : 0) |
                             (s.lockInMs > 0.0f ? Mode::LockInBit : 0) |
                             (s.term.fizzled() ? Mode::FizzledBit : 0));
  }

  // Tells the clients what the terminal shows, when that changed.
  void send(AbilitySystem& sys, const Player& self, State& s) {
    TerminalStatePacket out;
    out.playerId = self.id;
    out.ackSequence = s.ack;
    out.open = s.term.isOpen() ? 1 : 0;
    out.flags = s.term.flags();
    // A step at a time while closed: the fade alone is not worth a packet
    // every tenth of a second.
    out.streak = static_cast<uint16_t>(std::min(65535, s.streak));
    out.message = s.term.message();
    if (s.term.isOpen()) {
      const std::vector<Host> all = hosts(sys, self, s);
      const Cmd suggested = ghost(sys, self, s, all);
      const Line line = s.term.line(all, suggested);
      out.channel = static_cast<uint8_t>(s.term.channel());
      out.searching = s.term.searching() ? 1 : 0;
      out.fizzled = s.term.fizzled() ? 1 : 0;
      out.offGhost =
          s.term.offGhost() && s.term.channel() == SAVE && s.lockInMs <= 0.0f
              ? 1
              : 0;
      out.validLength = static_cast<uint8_t>(line.validLen);
      out.outOfRange = s.outOfRange ? 1 : 0;
      out.target = s.term.target();
      out.body = s.term.body();
      out.ghost = line.rest;
      out.query = s.term.query();
      const Segment& last = line.segments.back();
      if (last.cmd != Cmd::None) {
        std::string name = s.term.target();
        for (const Segment& seg : line.segments) {
          if (!seg.name.empty()) name = seg.name;
        }
        const Host* to = recipient(sys, self, s, all, name, last.cmd);
        if (to && to->name != name) out.goesTo = to->name;
      }
      TerminalNamesPacket names;
      for (const Host& h : all) {
        names.names.push_back(
            {h.id, static_cast<uint8_t>(h.enemy ? 1 : 0), h.name});
      }
      std::vector<uint8_t> bytes = serialize(names);
      if (bytes != s.sentNames) {
        sys.sendTerminal(self.id, bytes);
        s.sentNames = std::move(bytes);
      }
    } else {
      s.outOfRange = false;
    }
    for (const Firewall& w : s.firewalls) {
      if (out.firewalls.size() < TERMINAL_FIREWALLS_MAX) {
        out.firewalls.push_back(w.ally);
      }
    }
    std::vector<uint8_t> bytes = serialize(out);
    if (bytes == s.sentState) return;
    sys.sendTerminal(0, bytes);
    s.sentState = std::move(bytes);
  }
};

static_assert(M::NAMED_ENEMIES + 12 <= static_cast<int>(TERMINAL_NAMES_MAX));

}  // namespace

std::unique_ptr<Kit> makeMilesKit() { return std::make_unique<MilesKit>(); }
