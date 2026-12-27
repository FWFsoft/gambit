// MILES, the Hacker (docs/design/miles-kit.md): his kit on the real combat
// systems, typed one key at a time. Numbers: include/config/MilesConfig.h.

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <map>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Logger.h"
#include "MilesPilot.h"
#include "MilesTerminal.h"
#include "NetworkProtocol.h"
#include "config/MilesConfig.h"

namespace {

namespace M = Config::Miles;
using namespace MilesTerm;

constexpr float TICK_MS = 1000.0f / 60.0f;
constexpr uint32_t MILES = 1, ALLY = 2, OTHER = 3;
constexpr int Q = 1, W = 2, E = 3, SHIFT_Q = 5, SHIFT_W = 6, SHIFT_E = 7, R = 8,
              D = 10, F = 11, SHIFT_R = 12, SHIFT_D = 13, SHIFT_F = 14;

bool near(float a, float b, float slop = 0.05f) {
  return std::fabs(a - b) <= slop;
}

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  AbilitySystem combat{players,
                       &enemies,
                       &effects,
                       nullptr,
                       8000.0f,
                       4000.0f,
                       [](const GameEventPacket&) {}};
  TerminalStatePacket shown;
  TerminalNamesPacket names;
  int packets = 0;
  uint32_t hover = 0, attack = 0, sequence = 0;
  uint8_t controls = 0;

  World() {
    enemies.setCombat(&combat);
    combat.setTerminalFn([this](uint32_t, const std::vector<uint8_t>& b) {
      packets++;
      if (b[0] == static_cast<uint8_t>(PacketType::TerminalState)) {
        assert(deserialize(b.data(), b.size(), shown));
      } else {
        assert(deserialize(b.data(), b.size(), names));
      }
    });
    add(MILES, Arena::CharacterId::Miles, 1000.0f, 1000.0f);
    add(ALLY, Arena::CharacterId::Mina, 1150.0f, 1000.0f);
    hover = ALLY;
    run(TICK_MS);
  }
  Player& add(uint32_t id, uint32_t character, float x, float y) {
    Player p;
    p.id = id;
    p.characterId = character;
    p.x = x;
    p.y = y;
    Player& added = players.emplace(id, p).first->second;
    combat.applyKitStats(added);
    return added;
  }
  Player& miles() { return players[MILES]; }
  Player& ally() { return players[ALLY]; }
  uint32_t foe(float x, float y, float health = 50000.0f) {
    const uint32_t id = enemies.spawn(Arena::EnemyKind::VenoxaridGrunt, x, y);
    Enemy& e = enemies.getEnemies().at(id);
    e.health = e.maxHealth = health;
    return id;
  }
  Enemy& enemy(uint32_t id) { return enemies.getEnemies().at(id); }
  float lost(uint32_t id) { return enemy(id).maxHealth - enemy(id).health; }
  int breached(uint32_t id) {
    return effects.getEnemyEffects(id).getStacks(EffectType::Vulnerable);
  }
  void hurt(Player& p, float share) { p.health = p.maxHealth * share; }
  float share(const Player& p) { return p.health / p.maxHealth; }

  void run(float ms) {
    const int ticks = std::max(1, static_cast<int>(std::ceil(ms / TICK_MS)));
    for (int i = 0; i < ticks; i++) {
      combat.setInput(miles(), 0, 1200.0f, 1000.0f);
      combat.setAttackOrder(miles(), attack, controls);
      combat.update(TICK_MS);
      effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
    }
  }
  void key(uint8_t code) {
    TerminalKeyPacket k;
    k.key = code;
    k.sequence = ++sequence;
    k.hoverAllyId = hover;
    combat.terminalKey(miles(), k);
    run(70.0f);
  }
  void slot(int s) { key(static_cast<uint8_t>(SLOT_KEY + s)); }
  void type(const std::string& s) {
    for (char c : s) key(static_cast<uint8_t>(c));
  }
  void line(int channel, const std::string& s) {
    slot(channel);
    type(s);
    key(KEY_ENTER);
  }
  // Every cooldown ready again.
  void fresh() {
    for (float& c : miles().cooldownMs) c = 0.0f;
  }
  float note(const std::string& k) {
    auto it = combat.ledgers().find(MILES);
    if (it == combat.ledgers().end()) return 0.0f;
    auto n = it->second.kit.find(k);
    return n == it->second.kit.end() ? 0.0f : n->second;
  }
};

void test_SaveHealsByKeyAndOnEnter() {
  World w;
  w.hurt(w.ally(), 0.3f);
  w.slot(Q);
  assert(w.shown.open && w.shown.target == "mina" && w.shown.ghost == "save");
  assert(w.miles().kitMode & Arena::MilesMode::TypingBit);
  w.type("save");
  assert(near(w.share(w.ally()), 0.3f + 4 * M::SAVE_KEY_HEAL, 0.002f));
  assert(w.shown.streak == 4);
  w.key(KEY_ENTER);
  assert(near(w.share(w.ally()), 0.3f + 4 * M::SAVE_KEY_HEAL + M::SAVE_HEAL,
              0.002f));
  assert(!w.shown.open && w.miles().cooldownMs[Q] > 0.0f);
  assert(w.shown.ackSequence == w.sequence);
}

void test_TypingRootsHim() {
  World w;
  w.slot(Q);
  assert(w.miles().speedMult == 0.0f);
  w.key(KEY_ESCAPE);
  w.run(50.0f);
  assert(!w.shown.open && w.miles().speedMult > 0.0f);
}

void test_OnlyTheCommandGoesOnCooldown() {
  World w;
  const uint32_t foe = w.foe(1200.0f, 1000.0f);
  w.line(Q, "breach");
  assert(w.breached(foe) == M::BREACH_STACKS);
  assert(w.miles().cooldownMs[Q] == 0.0f && w.miles().cooldownMs[F] > 0.0f);
}

void test_PermissionDenied() {
  World w;
  w.hurt(w.ally(), 0.1f);
  w.line(Q, "save");
  const float after = w.share(w.ally());
  w.line(Q, "save");
  assert(w.shown.message.find("Permission denied") == 0);
  assert(w.shown.open && w.shown.body == "save");
  // Its keys still healed; the payload did not.
  assert(w.share(w.ally()) < after + 5 * M::SAVE_KEY_HEAL);
}

void test_FlowState() {
  World w;
  for (int i = 0; i < 5; i++) {
    w.fresh();
    w.hurt(w.ally(), 0.5f);
    w.line(Q, "save");
  }
  assert(w.shown.streak == 20);
  // Two steps: keys 10% stronger, the payload not.
  w.fresh();
  w.hurt(w.ally(), 0.2f);
  w.slot(Q);
  w.type("s");
  assert(near(w.share(w.ally()), 0.2f + M::SAVE_KEY_HEAL * 1.1f, 0.0005f));
  w.type("z");
  assert(w.shown.streak == 0 && w.shown.fizzled);
  const float healed = w.share(w.ally());
  w.key(KEY_BACKSPACE);
  w.type("ave");
  assert(w.share(w.ally()) == healed);
  w.key(KEY_ENTER);
  assert(near(w.share(w.ally()), healed + M::SAVE_HEAL, 0.0005f));
}

void test_QForSomethingElseBreaksFlow() {
  World w;
  w.foe(1200.0f, 1000.0f);
  w.line(W, "patch");
  assert(w.shown.streak == 5);
  w.line(W, "kill");  // refused or not, the keys count
  w.key(KEY_ESCAPE);
  assert(w.shown.streak == 9);
  w.line(Q, "breach");
  assert(w.shown.streak == 0);
  w.line(F, "ddos");
  assert(w.shown.streak == 4);
}

void test_PipeAfterSaveKeepsFlow() {
  World w;
  w.hurt(w.ally(), 0.2f);
  w.foe(1200.0f, 1000.0f);
  w.slot(Q);
  w.type("save");
  w.slot(SHIFT_F);
  w.type("patch");
  assert(w.shown.streak == 9);
  w.key(KEY_ENTER);
  assert(!w.shown.open);
  assert(w.miles().cooldownMs[Q] > 0.0f && w.miles().cooldownMs[W] > 0.0f &&
         w.miles().cooldownMs[SHIFT_F] > 0.0f);
  assert(w.shown.firewalls.size() == 1 && w.shown.firewalls[0] == ALLY);
}

void test_FlowFadesUnlessHePings() {
  World w;
  const uint32_t foe = w.foe(1200.0f, 1000.0f);
  w.line(W, "patch");
  w.attack = foe;
  w.run(M::FLOW_IDLE_MS + 3000.0f);
  assert(w.shown.streak == 5 && w.lost(foe) > 0.0f);
  w.attack = 0;
  w.run(M::FLOW_IDLE_MS + 1500.0f);
  assert(w.shown.streak == 0);
}

void test_PingHealsAnAlly() {
  World w;
  w.hurt(w.ally(), 0.5f);
  w.attack = ALLY;
  w.controls = ControlFlags::TargetAlly;
  w.run(300.0f);
  assert(near(w.share(w.ally()), 0.5f + M::PING_HEAL, 0.001f));
}

void test_NoPingWhileTyping() {
  World w;
  const uint32_t foe = w.foe(1200.0f, 1000.0f);
  w.slot(Q);
  w.attack = foe;
  w.run(2000.0f);
  assert(w.lost(foe) == 0.0f);
}

void test_PingedEnemyIsOnF() {
  World w;
  w.foe(1190.0f, 1000.0f);  // under the cursor
  const uint32_t far = w.foe(1000.0f, 1350.0f);
  w.attack = far;
  w.run(300.0f);
  w.attack = 0;
  w.slot(F);
  std::string name;
  for (const auto& n : w.names.names) {
    if (n.enemy && n.id == far) name = n.name;
  }
  assert(!name.empty() && w.shown.target == name);
}

void test_PatchShieldsAndEatsTheBigHit() {
  World w;
  const uint32_t foe = w.foe(1200.0f, 1000.0f);
  w.slot(W);
  w.type("patch");
  assert(near(w.ally().shield, 5 * M::PATCH_KEY_SHIELD * w.ally().maxHealth,
              0.5f));
  w.key(KEY_ENTER);
  w.ally().shield = 0.0f;
  w.combat.damagePlayer(w.ally(), 2.0f, foe);  // small: not worth it
  w.run(TICK_MS);
  assert(w.shown.firewalls.size() == 1);
  const float before = w.ally().health;
  w.combat.damagePlayer(w.ally(), w.ally().maxHealth * 0.25f, foe);
  assert(w.ally().health == before);
  w.run(TICK_MS);
  assert(w.shown.firewalls.empty());
}

void test_BombPatchBlowsUpInItsFace() {
  World w;
  const uint32_t foe = w.foe(1300.0f, 1000.0f);
  w.slot(W);
  w.slot(SHIFT_D);
  w.type("patch");
  w.key(KEY_ENTER);
  assert(w.lost(foe) == 0.0f);
  w.combat.damagePlayer(w.ally(), w.ally().maxHealth * 0.4f, foe);
  w.run(50.0f);
  assert(w.lost(foe) > 0.0f);
}

void test_KillRemovesADebuff() {
  World w;
  w.combat.applyToPlayer(w.ally(), EffectType::Weakened, 1, 0, 20000.0f);
  w.slot(E);
  w.type("kill");
  const EffectInstance* weak =
      w.effects.getPlayerEffects(ALLY).findEffect(EffectType::Weakened);
  assert(weak && weak->remainingDuration < 20000.0f - 4 * M::KILL_KEY_MS);
  w.key(KEY_ENTER);
  assert(!w.effects.getPlayerEffects(ALLY).hasEffect(EffectType::Weakened));
  w.fresh();
  w.line(E, "kill");
  assert(w.shown.message == "No such process");
  assert(w.miles().cooldownMs[E] == 0.0f);
}

void test_SshGoesThere() {
  World w;
  w.ally().x = 1400.0f;
  w.slot(D);
  w.type("ssh");
  assert(w.ally().speedBoost > 0.0f && w.miles().speedBoost > 0.0f);
  w.key(KEY_ENTER);
  assert(std::hypot(w.miles().x - 1400.0f, w.miles().y - 1000.0f) < 100.0f);
}

void test_RangeIsTheKeys() {
  World w;
  w.ally().x = 2500.0f;
  w.hurt(w.ally(), 0.3f);
  w.line(E, "save");  // E reaches only near him
  assert(w.shown.message == "No route to host");
  assert(near(w.share(w.ally()), 0.3f, 0.001f));
  w.key(KEY_ESCAPE);
  w.line(Q, "save");
  assert(w.share(w.ally()) > 0.55f);
}

// The F button shows ddos exactly while F suggests ddos, and every icon the
// kit names is on disk.
void test_Icons() {
  const uint8_t lockIn = Arena::MilesMode::LockInBit;
  assert(!Arena::milesSlotIcon(11, 0.0f, 0));
  assert(Arena::milesSlotIcon(11, 10.0f, 0));
  assert(!Arena::milesSlotIcon(11, 10.0f, lockIn));
  assert(!Arena::milesSlotIcon(10, 10.0f, 0));

  auto onDisk = [](const char* path) {
    return path && std::filesystem::exists(std::string(GAMBIT_SOURCE_DIR) +
                                           "/" + path);
  };
  const Arena::KitInfo* kit = Arena::kitInfo(Arena::CharacterId::Miles);
  assert(kit && onDisk(kit->passiveIcon));
  assert(onDisk(Arena::milesSlotIcon(11, 10.0f, 0)));
  for (int slot = 0; slot < Arena::SLOT_COUNT; slot++) {
    const Arena::AbilityInfo* ability = Arena::slotAbility(*kit, slot);
    // The core and Flash are not on this layout.
    if (!ability || slot == 4 || slot == 9) continue;
    assert(onDisk(ability->icon));
  }
}

void test_BreachCracksAndDdosNeedsNoCooldown() {
  World w;
  const uint32_t foe = w.foe(1200.0f, 1000.0f);
  w.slot(F);
  assert(w.shown.ghost == "breach");
  w.type("breach");
  const float keys = w.lost(foe);
  assert(keys > 6 * M::BREACH_KEY_DAMAGE - 0.5f &&
         keys < 6 * M::BREACH_KEY_DAMAGE * 1.1f);
  w.key(KEY_ENTER);
  assert(w.breached(foe) == M::BREACH_STACKS);
  w.slot(F);
  assert(w.shown.ghost == "ddos");
  w.type("ddos");
  const float before = w.lost(foe);
  w.key(KEY_ENTER);
  assert(w.lost(foe) >= before + M::DDOS_DAMAGE);
  w.line(F, "ddos");
  assert(!w.shown.open);  // again at once
  // Breaching twice does not pile up.
  w.fresh();
  w.line(F, "breach");
  assert(w.breached(foe) == M::BREACH_STACKS);
}

void test_RestoreRaisesTheDead() {
  World w;
  w.add(OTHER, Arena::CharacterId::Isaac, 900.0f, 1000.0f);  // no wipe
  w.ally().health = 0.0f;
  w.run(TICK_MS);
  w.slot(W);
  assert(w.shown.ghost == "restore" && w.shown.target == "mina");
  w.type("restore");
  w.key(KEY_ENTER);
  assert(w.ally().isAlive());
  assert(
      near(w.share(w.ally()), M::RESTORE_HEALTH + 7 * M::RESTORE_KEY, 0.02f));
  assert(w.miles().kitY > 0.0f);
  assert(w.miles().cooldownMs[W] == 0.0f && w.miles().cooldownMs[Q] == 0.0f);
  // Once per hero per run.
  w.ally().health = 0.0f;
  w.run(M::RESTORE_COOLDOWN_MS + 100.0f);
  w.line(Q, "restore");
  assert(!w.ally().isAlive() && w.shown.message == "Host is gone for this run");
  w.key(KEY_ESCAPE);
  w.line(Q, "save");
  assert(w.shown.message == "Host is down");
}

void test_ForceRecursiveLoop() {
  World w;
  Player& other = w.add(OTHER, Arena::CharacterId::Isaac, 1150.0f, 1100.0f);
  w.hurt(w.ally(), 0.1f);
  w.hurt(other, 0.1f);
  w.slot(Q);
  w.slot(SHIFT_Q);
  w.slot(SHIFT_W);
  w.slot(SHIFT_E);
  assert(w.shown.flags == (FLAG_FORCE | FLAG_RECURSIVE | FLAG_LOOP));
  w.type("save");
  w.key(KEY_ENTER);
  const float first = w.share(w.ally());
  assert(near(first, 0.1f + 4 * M::SAVE_KEY_HEAL + M::SAVE_HEAL * M::FORCE,
              0.003f));
  assert(
      near(w.share(other), 0.1f + M::SAVE_HEAL * M::FORCE * M::SPREAD, 0.003f));
  w.run(M::LOOP_DELAY_MS + 100.0f);
  assert(near(w.share(w.ally()), first + M::SAVE_HEAL * M::FORCE * M::LOOP,
              0.003f));
  for (int s : {SHIFT_Q, SHIFT_W, SHIFT_E}) assert(w.miles().cooldownMs[s] > 0);
}

void test_BombHitsEachEnemyOnce() {
  World w;
  w.add(OTHER, Arena::CharacterId::Isaac, 1160.0f, 1000.0f);
  const uint32_t foe = w.foe(1155.0f, 1040.0f);
  w.slot(Q);
  w.slot(SHIFT_W);
  w.slot(SHIFT_D);
  w.type("save");
  w.key(KEY_ENTER);
  assert(near(w.lost(foe), M::BOMB_DAMAGE, 1.0f));
}

void test_SudoSkipsTheCooldown() {
  World w;
  w.hurt(w.ally(), 0.1f);
  w.line(Q, "save");
  w.line(Q, "save");
  assert(w.shown.open);  // refused, still there
  const float before = w.share(w.ally());
  w.slot(SHIFT_R);
  w.key(KEY_ENTER);
  assert(!w.shown.open);
  assert(near(w.share(w.ally()), before + M::SAVE_HEAL, 0.003f));
  assert(w.miles().cooldownMs[Q] > M::SAVE_COOLDOWN_MS - 200.0f);
  assert(w.miles().cooldownMs[SHIFT_R] > 0.0f);
}

void test_LockIn() {
  World w;
  Player& other = w.add(OTHER, Arena::CharacterId::Isaac, 3000.0f, 1000.0f);
  w.line(Q, "save");
  w.fresh();
  w.hurt(w.ally(), 0.1f);
  w.hurt(other, 0.1f);
  w.slot(R);
  assert(w.shown.open && (w.miles().kitMode & Arena::MilesMode::LockInBit));
  // Whatever the key, everyone, anywhere.
  w.type("zz");
  assert(w.share(other) > 0.1f + 1.9f * M::LOCK_IN_KEY_HEAL);
  assert(w.shown.streak == 6);
  w.key(KEY_BACKSPACE);
  w.key(KEY_BACKSPACE);
  // Goes off by itself, with no cooldown.
  const float before = w.share(w.ally());
  w.type("save");
  assert(w.share(w.ally()) > before + M::SAVE_HEAL);
  assert(w.shown.open && w.shown.body.empty());
  assert(w.miles().cooldownMs[Q] == 0.0f);
  // And again: up, Enter.
  w.hurt(w.ally(), 0.1f);
  w.key(KEY_UP);
  assert(w.shown.body == "save");
  w.key(KEY_ENTER);
  assert(w.share(w.ally()) > 0.1f + M::SAVE_HEAL);
  w.run(M::LOCK_IN_MS);
  assert(!w.shown.open && w.miles().cooldownMs[R] > 0.0f);
}

void test_LockInRunsAPipedLineFromHistory() {
  World w;
  w.hurt(w.ally(), 0.1f);
  w.slot(Q);
  w.slot(SHIFT_Q);
  w.type("save");
  w.slot(SHIFT_F);
  w.type("patch");
  w.key(KEY_ENTER);
  assert(w.note("cmd.patch") == 1.0f);
  w.slot(R);
  w.key(KEY_SEARCH);
  w.type("pat");
  assert(w.shown.searching && w.shown.body == "save | patch");
  w.key(KEY_ENTER);
  assert(w.note("cmd.patch") == 2.0f && w.note("cmd.save") == 2.0f);
}

void test_NobodyTypesFasterThanTheCap() {
  World w;
  w.hurt(w.ally(), 0.01f);
  w.slot(R);
  const float before = w.share(w.ally());
  for (int i = 0; i < 300; i++) {
    TerminalKeyPacket k;
    k.key = 'z';
    k.sequence = ++w.sequence;
    w.combat.terminalKey(w.miles(), k);
  }
  assert(w.share(w.ally()) <=
         before + M::MAX_KEYS_PER_S * M::LOCK_IN_KEY_HEAL * 1.25f);
}

void test_DeathClosesTheTerminal() {
  World w;
  const uint32_t foe = w.foe(1200.0f, 1000.0f);
  w.slot(Q);
  w.type("sa");
  w.miles().shield = 0.0f;
  w.combat.damagePlayer(w.miles(), 100000.0f, foe);
  assert(!w.miles().isAlive() && !w.shown.open);
  w.slot(Q);
  assert(!w.shown.open && w.shown.ackSequence == w.sequence);
}

void test_BadKeysDoNothing() {
  World w;
  for (int k = 0; k < 256; k++) w.key(static_cast<uint8_t>(k));
  for (int k = 255; k >= 0; k--) w.key(static_cast<uint8_t>(k));
}

void test_QuietWhenNothingHappens() {
  World w;
  w.run(100.0f);
  const int before = w.packets;
  w.run(5000.0f);
  assert(w.packets == before);
}

// The CPU's hands: whole lines, at its speed, through the same keys.
void test_PilotTypes() {
  World w;
  w.foe(1200.0f, 1000.0f);
  w.hurt(w.ally(), 0.3f);
  MilesPilot pilot;
  std::mt19937 rng(7);
  int keys = 0;
  const Enemy* target = &w.enemies.getEnemies().begin()->second;
  for (int i = 0; i < 60 * 30; i++) {
    for (const TerminalKeyPacket& k : pilot.decide(w.miles(), w.players, target,
                                                   nullptr, {}, rng, TICK_MS)) {
      w.combat.terminalKey(w.miles(), k);
      keys++;
    }
    w.run(TICK_MS);
  }
  assert(w.note("cmd.save") >= 1.0f && w.note("cmd.breach") >= 1.0f &&
         w.note("cmd.ddos") >= 1.0f);
  assert(keys < 30 * M::CPU_KEYS_PER_S * 1.7f && keys > 60);
  // The crew in trouble: Lock In, and then he mashes.
  w.hurt(w.ally(), 0.3f);
  w.hurt(w.miles(), 0.3f);
  for (int i = 0; i < 60 * 12; i++) {
    for (const TerminalKeyPacket& k : pilot.decide(w.miles(), w.players, target,
                                                   nullptr, {}, rng, TICK_MS)) {
      w.combat.terminalKey(w.miles(), k);
    }
    w.run(TICK_MS);
  }
  assert(w.note("lockIn.keys") > 40.0f && w.share(w.ally()) > 0.9f);
  // Danger: he lets go of the line.
  MilesPilot::Sense run;
  run.leaving = true;
  for (int i = 0; i < 60; i++) {
    for (const TerminalKeyPacket& k : pilot.decide(
             w.miles(), w.players, target, nullptr, run, rng, TICK_MS)) {
      w.combat.terminalKey(w.miles(), k);
    }
    w.run(TICK_MS);
  }
  assert(!w.shown.open);
}

// Bleeding to death with kill ready, he used to type for somebody else.
void test_PilotSavesHimself() {
  for (const bool cooling : {false, true}) {
    World w;
    w.foe(1200.0f, 1000.0f);
    const uint32_t me = w.miles().id;
    w.effects.applyEffect(me, EffectType::Wound, 10, 6000.0f, 0, w.players);
    // On cooldown the keys alone have to do it.
    if (cooling) w.miles().cooldownMs[3] = 60000.0f;
    MilesPilot pilot;
    MilesPilot::Sense sense;
    sense.effects = &w.effects;
    std::mt19937 rng(3);
    const Enemy* target = &w.enemies.getEnemies().begin()->second;
    for (int i = 0; i < 60 * 2; i++) {
      for (const TerminalKeyPacket& k : pilot.decide(
               w.miles(), w.players, target, nullptr, sense, rng, TICK_MS)) {
        w.combat.terminalKey(w.miles(), k);
      }
      w.run(TICK_MS);
    }
    assert(!w.effects.getPlayerEffects(me).hasEffect(EffectType::Wound));
  }
}

}  // namespace

int main() {
  Logger::init();
#define RUN(t) \
  t();         \
  std::cout << "  " #t " ok" << std::endl
  RUN(test_SaveHealsByKeyAndOnEnter);
  RUN(test_TypingRootsHim);
  RUN(test_OnlyTheCommandGoesOnCooldown);
  RUN(test_PermissionDenied);
  RUN(test_FlowState);
  RUN(test_QForSomethingElseBreaksFlow);
  RUN(test_PipeAfterSaveKeepsFlow);
  RUN(test_FlowFadesUnlessHePings);
  RUN(test_PingHealsAnAlly);
  RUN(test_NoPingWhileTyping);
  RUN(test_PingedEnemyIsOnF);
  RUN(test_PatchShieldsAndEatsTheBigHit);
  RUN(test_BombPatchBlowsUpInItsFace);
  RUN(test_KillRemovesADebuff);
  RUN(test_SshGoesThere);
  RUN(test_RangeIsTheKeys);
  RUN(test_Icons);
  RUN(test_BreachCracksAndDdosNeedsNoCooldown);
  RUN(test_RestoreRaisesTheDead);
  RUN(test_ForceRecursiveLoop);
  RUN(test_BombHitsEachEnemyOnce);
  RUN(test_SudoSkipsTheCooldown);
  RUN(test_LockIn);
  RUN(test_LockInRunsAPipedLineFromHistory);
  RUN(test_NobodyTypesFasterThanTheCap);
  RUN(test_DeathClosesTheTerminal);
  RUN(test_BadKeysDoNothing);
  RUN(test_QuietWhenNothingHappens);
  RUN(test_PilotTypes);
  RUN(test_PilotSavesHimself);
  std::cout << "All MILES kit tests passed\n";
  return 0;
}
