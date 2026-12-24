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

  // The death recap (the card's test): a known run of hits on Isaac
  // (hero 1, 200 health) and the down; the recap names the killing blow,
  // the top source, the biggest hit, his health over the last 5 s and the
  // cooldowns he had ready, all from the combat log.
  {
    auto logHit = [&](float amount, float healthAfter, const char *who,
                      const char *what) {
      CombatLogPacket hit;
      hit.heroId = 1;
      hit.sourceId = 500;
      hit.amount = amount;
      hit.healthAfter = healthAfter;
      setCombatLogName(hit.who, who);
      setCombatLogName(hit.what, what);
      deliver(serialize(hit));
    };
    addPlayer(1, 200.0f, 200.0f);
    logHit(60.0f, 140.0f, "Iron Juggernaut", "Piston Stomp"); // T
    tick(400.0f);
    logHit(60.0f, 80.0f, "Iron Juggernaut", "Piston Stomp"); // T+0.4
    tick(1300.0f);
    logHit(30.0f, 50.0f, "Gutter Thug", "swing"); // T+1.7
    // Isaac as the server last saw him: Last Light, Answered Prayer and
    // Kindle (2.5 s, under the 3 s line) off cooldown; the rest cooling.
    // (The server sends it every tick; the client forgets a player it has
    // not heard of for a while.)
    auto sendState = [&]() {
      StateUpdatePacket state;
      state.serverTick = 2;
      PlayerState p{};
      p.playerId = 1;
      p.health = 50.0f;
      p.maxHealth = 200.0f;
      p.characterId = 4;
      p.cooldowns[0] = 50;    // Palm of Light (auto-attack: never listed)
      p.cooldowns[5] = 450;   // Rekindle, in 10 ms units
      p.cooldowns[6] = 1;     // Sanctuary, 10 ms left: not ready
      p.cooldowns[7] = 100;   // Martyr's Vow
      p.cooldowns[8] = 3000;  // Dawn
      p.cooldowns[11] = 100;  // Lantern (1.5 s: never listed)
      p.cooldowns[14] = 2000; // Intercession
      state.players.push_back(p);
      deliver(serialize(state));
    };
    sendState();
    assert(!client.recapOf(1).down); // not down yet
    for (int k = 0; k < 3; k++) {
      tick(500.0f);
      sendState();
    }
    logHit(50.0f, 0.0f, "Iron Juggernaut", "Rivet Spray"); // T+3.2: down
    assert(client.combatLog().back().kind == ArenaClient::LOG_DOWN);

    const ArenaClient::Recap r = client.recapOf(1);
    assert(r.down);
    assert(r.killingBlow == "Iron Juggernaut: Rivet Spray");
    assert(r.killingAmount == 50.0f);
    // Top source: the two Stomps (120) over the Spray that finished it.
    assert(r.sources.size() == 3);
    assert(r.sources[0].first == "Iron Juggernaut: Piston Stomp");
    assert(r.sources[0].second == 120.0f);
    assert(r.sources[1].first == "Iron Juggernaut: Rivet Spray");
    assert(r.sources[2].first == "Gutter Thug: swing");
    assert(r.biggest == 60.0f &&
           r.biggestFrom == "Iron Juggernaut: Piston Stomp");
    // Health 5 s .. 0 s before: full, full, after the first Stomp, after
    // the second, after the swing, down.
    const float trail[6] = {1.0f, 1.0f, 0.7f, 0.4f, 0.25f, 0.0f};
    for (int k = 0; k < 6; k++)
      assert(std::fabs(r.hpTrail[k] - trail[k]) < 1e-4f);
    // His own cooldowns of 3 s or more: ready ones first (kit order), then
    // by time left; Palm of Light, Kindle and the Lantern are not listed.
    std::vector<std::string> ready, cooling;
    for (const auto &c : r.cooldowns) {
      assert(c.name != std::string("Palm of Light") &&
             c.name != std::string("Kindle") &&
             c.name != std::string("Lantern"));
      (c.leftMs <= 0.0f ? ready : cooling).push_back(c.name);
    }
    assert(
        (ready == std::vector<std::string>{"Last Light", "Answered Prayer"}));
    assert((cooling == std::vector<std::string>{"Sanctuary", "Martyr's Vow",
                                                "Rekindle", "Intercession",
                                                "Dawn"}));
    assert(std::fabs(r.cooldowns.back().leftMs - 30000.0f) < 1.0f);
    // The hits in the window, oldest first, for the log's view of it.
    const auto lines = client.deathRecap(1);
    assert(lines.size() == 4 && lines[3].what == "Rivet Spray");
    // Someone who has not gone down has no recap.
    assert(!client.recapOf(3).down);
    assert(client.deathRecap(3).empty() && client.cooldownsAtDown(3).empty());
  }

  std::cout << "Crew clarity passed\n";
  return 0;
}
