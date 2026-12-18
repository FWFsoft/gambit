// The client side of the crew clarity cues (issue #89, lane D): rolling
// damage / heal counters per hero, the big-hit flag behind the crew
// frame's red flash, the Blessing's echo sparkle, and help calls, all
// built from server packets by ArenaClient (no rendering).

#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "ArenaClient.h"
#include "EventBus.h"
#include "Logger.h"
#include "NetworkProtocol.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;

void deliver(const std::vector<uint8_t>& bytes) {
  EventBus::instance().publish(
      NetworkPacketReceivedEvent{0, bytes.data(), bytes.size()});
}

void tick(float ms) {
  for (float t = 0.0f; t < ms; t += TICK_MS) {
    EventBus::instance().publish(UpdateEvent{TICK_MS, 0});
  }
}

void addPlayer(uint32_t id, float health, float maxHealth) {
  StateUpdatePacket state;
  state.serverTick = 1;
  PlayerState p{};
  p.playerId = id;
  p.health = health;
  p.maxHealth = maxHealth;
  p.characterId = 4;
  state.players.push_back(p);
  deliver(serialize(state));
}

void hurt(uint32_t id, float amount, bool dot = false) {
  GameEventPacket e;
  e.kind = GameEventKind::Damage;
  e.sourceId = id;
  e.value = amount;
  e.param = static_cast<uint8_t>(2 | (dot ? 4 : 0));
  deliver(serialize(e));
}

void heal(uint32_t id, float amount, bool echo) {
  GameEventPacket e;
  e.kind = GameEventKind::Heal;
  e.sourceId = id;
  e.value = amount;
  e.param = echo ? 1 : 0;
  e.extraId = 7;
  deliver(serialize(e));
}

}  // namespace

int main() {
  Logger::init();
  ArenaClient client;
  addPlayer(1, 200.0f, 200.0f);
  const auto& view = [&]() -> const ArenaClient::PlayerView& {
    return client.players().at(1);
  };

  // Hits add up while the fight goes on; the shown number counts up to it.
  hurt(1, 10.0f);
  tick(300.0f);
  hurt(1, 15.0f, true);
  assert(view().rollTaken == 25.0f);
  tick(600.0f);
  assert(std::fabs(view().rollTakenShown - 25.0f) < 0.01f);
  // Small hits never flag the frame; one big hit (12% of max) does.
  assert(view().bigHitMs > 1000.0f);
  hurt(1, 30.0f);
  assert(view().bigHitMs == 0.0f);
  assert(view().rollTaken == 55.0f);

  // Heals: echoed ones (the Blessing) mark the sparkle, plain ones do not.
  heal(1, 8.0f, false);
  assert(view().echoMs > 1000.0f);
  heal(1, 4.0f, true);
  assert(view().echoMs == 0.0f);
  assert(view().rollHealed == 12.0f);

  // Quiet for the window plus the fade: both counters reset. (The server
  // keeps sending state meanwhile, or the client would forget the player.)
  for (float t = 0.0f;
       t < ArenaClient::ROLL_QUIET_MS + ArenaClient::ROLL_FADE_MS + 50.0f;
       t += 500.0f) {
    addPlayer(1, 200.0f, 200.0f);
    tick(500.0f);
  }
  assert(view().rollTaken == 0.0f && view().rollTakenShown == 0.0f);
  assert(view().rollHealed == 0.0f);

  // Help calls: one per player (a new call replaces the old), gone after
  // their life.
  HelpPingPacket ping;
  ping.playerId = 3;
  ping.x = 10.0f;
  ping.y = 20.0f;
  deliver(serialize(ping));
  assert(client.helpPings().size() == 1);
  assert(client.helpPingFrom(3) && client.helpPingFrom(3)->x == 10.0f);
  assert(client.helpPingFrom(1) == nullptr);
  ping.x = 50.0f;
  deliver(serialize(ping));
  assert(client.helpPings().size() == 1);
  assert(client.helpPingFrom(3)->x == 50.0f);
  tick(ArenaClient::HELP_PING_LIFE_MS + 50.0f);
  assert(client.helpPings().empty());

  // The combat log: named hits, heals, and the down the recap reads back.
  {
    CombatLogPacket hit;
    hit.heroId = 1;
    hit.sourceId = 500;
    hit.amount = 60.0f;
    hit.healthAfter = 40.0f;
    setCombatLogName(hit.who, "Iron Juggernaut");
    setCombatLogName(hit.what, "Piston Stomp");
    deliver(serialize(hit));
    tick(1000.0f);
    // Isaac (hero 1) as the server last saw him: Last Light and Answered
    // Prayer ready, Dawn 30 s from ready, Rekindle 4.5 s; Palm of Light and
    // Kindle are short and never listed.
    {
      StateUpdatePacket state;
      state.serverTick = 2;
      PlayerState p{};
      p.playerId = 1;
      p.health = 40.0f;
      p.maxHealth = 100.0f;
      p.characterId = 4;
      p.cooldowns[8] = 3000;  // Dawn, in 10 ms units
      p.cooldowns[5] = 450;   // Rekindle
      p.cooldowns[6] = 1;     // Sanctuary, 10 ms left: not ready
      p.cooldowns[14] = 2000; // Intercession
      p.cooldowns[7] = 100;   // Martyr's Vow
      p.cooldowns[10] = 200;  // Kindle (short: not listed)
      state.players.push_back(p);
      deliver(serialize(state));
    }
    assert(client.cooldownsAtDown(1).empty()); // not down yet
    hit.amount = 98.0f;
    hit.healthAfter = 0.0f;
    setCombatLogName(hit.what, "Rivet Spray");
    deliver(serialize(hit));
    // Hit, hit, and the down.
    assert(client.combatLog().size() >= 3);
    assert(client.combatLog().back().kind == ArenaClient::LOG_DOWN);
    assert(client.combatLog().back().what == "Rivet Spray");
    const auto recap = client.deathRecap(1);
    assert(recap.size() == 2);
    assert(recap[0].what == "Piston Stomp" && recap[1].what == "Rivet Spray");
    assert(recap[1].who == "Iron Juggernaut");
    // What he still had: ready ones first, then by time left, and only
    // cooldowns of RECAP_COOLDOWN_MS or more.
    const auto cds = client.cooldownsAtDown(1);
    std::vector<std::string> ready, cooling;
    for (const auto &c : cds) {
      assert(c.name != std::string("Palm of Light") &&
             c.name != std::string("Kindle"));
      (c.leftMs <= 0.0f ? ready : cooling).push_back(c.name);
    }
    assert(
        (ready == std::vector<std::string>{"Last Light", "Answered Prayer"}));
    assert((cooling == std::vector<std::string>{"Sanctuary", "Martyr's Vow",
                                                "Rekindle", "Intercession",
                                                "Dawn"}));
    assert(std::fabs(cds.back().leftMs - 30000.0f) < 1.0f);
    // Someone who has not gone down has no recap.
    assert(client.deathRecap(3).empty());
    assert(client.cooldownsAtDown(3).empty());
  }

  std::cout << "Crew clarity passed\n";
  return 0;
}
