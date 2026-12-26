// Bad messages: no client message can stop the server, hurt another player's
// game, or run a debug command on a server that locked them. The real
// ServerGameState gets many random and cut-short messages of every client
// message type (fixed seed, so a failure repeats), with extreme floats and
// out-of-range ids, and keeps running. Asserts inside the server stay on: the
// fix is to turn bad values away where they come in, never to loosen one.
#undef NDEBUG
#include <cassert>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "AbilitySystem.h"
#include "MapSelectionState.h"
#include "CollisionSystem.h"
#include "EventBus.h"
#include "InMemoryChannel.h"
#include "ItemRegistry.h"
#include "Logger.h"
#include "MatchDirector.h"
#include "NetworkProtocol.h"
#include "NetworkServer.h"
#include "ServerGameState.h"
#include "TiledMap.h"
#include "WorldConfig.h"
#include "config/TimingConfig.h"
#include "transport/InMemoryServerTransport.h"

namespace {

void send(uint32_t client, const std::vector<uint8_t>& data) {
  EventBus::instance().publish(
      NetworkPacketReceivedEvent{client, data.data(), data.size()});
}

struct Harness {
  std::shared_ptr<InMemoryChannel> channel = createInMemoryChannel();
  std::unique_ptr<NetworkServer> server;
  TiledMap map;
  std::unique_ptr<CollisionSystem> collision;
  std::unique_ptr<ServerGameState> game;
  uint64_t frame = 0;

  Harness() {
    MatchDirector::instanceMode = true;
    server = std::make_unique<NetworkServer>(
        std::make_unique<InMemoryServerTransport>(channel));
    server->initialize("test", 0);
    const bool loaded = map.load(INSTANCE_MAP);
    assert(loaded);
    collision = std::make_unique<CollisionSystem>(map.getCollisionShapes(),
                                                  &map.terrain());
    WorldConfig world(map.getWorldWidth(), map.getWorldHeight(),
                      collision.get(), &map);
    game = std::make_unique<ServerGameState>(server.get(), world, false, 7u);
  }
  ~Harness() { MatchDirector::instanceMode = false; }
  void tick(int n = 1) {
    for (int i = 0; i < n; i++) {
      // Keep heroes on their feet so the run goes on while it is shaken.
      for (auto& [id, p] : game->getPlayers()) {
        if (p.characterId != 0 && p.health > 0.0f) p.health = p.maxHealth;
      }
      EventBus::instance().publish(
          UpdateEvent{Config::Timing::TARGET_DELTA_MS, frame++});
    }
  }
  std::vector<std::vector<uint8_t>> drain() {
    std::vector<std::vector<uint8_t>> out;
    while (channel->hasServerToClient()) {
      auto m = channel->popServerToClient();
      if (m.empty()) break;
      out.push_back(std::move(m));
    }
    return out;
  }
  MatchDirector& director() { return *game->getMatchDirector(); }
  void join(uint32_t id, uint32_t character) {
    EventBus::instance().publish(ClientConnectedEvent{id});
    CharacterSelectedPacket pick;
    pick.characterId = character;
    send(id, serialize(pick));
  }
  void debug(uint32_t id, DebugCommandKind kind, uint8_t arg = 0) {
    DebugCommandPacket packet;
    packet.command = static_cast<uint8_t>(kind);
    packet.arg = arg;
    send(id, serialize(packet));
  }
};

constexpr uint32_t ANN = 3, BEN = 4;

const float NASTY[] = {std::numeric_limits<float>::quiet_NaN(),
                       -std::numeric_limits<float>::quiet_NaN(),
                       std::numeric_limits<float>::signaling_NaN(),
                       std::numeric_limits<float>::infinity(),
                       -std::numeric_limits<float>::infinity(),
                       FLT_MAX,
                       -FLT_MAX,
                       1e30f,
                       -1e30f,
                       1e10f,
                       -1e10f,
                       std::numeric_limits<float>::denorm_min(),
                       -std::numeric_limits<float>::denorm_min(),
                       FLT_MIN,
                       -0.0f,
                       0.0f,
                       1.0f,
                       -1.0f,
                       123456.0f};
constexpr size_t NASTY_COUNT = sizeof(NASTY) / sizeof(NASTY[0]);

// Every packet type a client may send, and some nobody does.
const PacketType CLIENT_TYPES[] = {
    PacketType::ClientInput,       PacketType::AttackEnemy,
    PacketType::UseItem,           PacketType::EquipItem,
    PacketType::ItemPickupRequest, PacketType::CharacterSelected,
    PacketType::ObjectiveInteract, PacketType::InfusionSlot,
    PacketType::PlayerReady,       PacketType::DebugCommand,
    PacketType::ShipUpgrade,       PacketType::InfusionCombine,
    PacketType::AbandonMatch,      PacketType::BuildFieldStation,
    PacketType::HelpPing,          PacketType::LobbyCursor,
    PacketType::TerminalKey,       PacketType::Hello,
    PacketType::RestartRun};

void putFloat(std::vector<uint8_t>& bytes, size_t at, float v) {
  if (at + 4 <= bytes.size()) std::memcpy(&bytes[at], &v, 4);
}

// Whatever the harness's players look like, nothing in them may be unreal.
void assertWorldIsReal(Harness& h) {
  for (auto& [id, p] : h.game->getPlayers()) {
    assert(std::isfinite(p.x) && std::isfinite(p.y));
    assert(std::isfinite(p.aimX) && std::isfinite(p.aimY));
    assert(std::isfinite(p.health));
  }
  // Nothing a client would be sent is unreal: positions in game events (the
  // light pools of other clients are drawn from them).
  for (const auto& m : h.drain()) {
    if (m.empty() || m[0] != static_cast<uint8_t>(PacketType::GameEvent)) {
      continue;
    }
    const GameEventPacket e = deserializeGameEvent(m.data(), m.size());
    assert(std::isfinite(e.x) && std::isfinite(e.y));
    assert(std::isfinite(e.x2) && std::isfinite(e.y2));
  }
}

void startRun(Harness& h) { assert(h.director().inCombat()); }

// A NaN or infinite aim, with the buttons that read it held, must not move a
// hero to nowhere or put nonsense into what other clients are sent.
void testUnrealAim(Harness& h) {
  for (float bad : {NASTY[0], NASTY[3], NASTY[4], FLT_MAX, -FLT_MAX, 1e30f}) {
    ClientInputPacket in;
    static uint32_t seq = 1000;
    in.inputSequence = ++seq;
    in.moveLeft = in.moveRight = in.moveUp = in.moveDown = false;
    in.buttons = 0xFF;  // every ability, flash included
    in.aimX = bad;
    in.aimY = bad;
    send(ANN, serialize(in));
    h.tick(30);
    assertWorldIsReal(h);
    const Player& ann = h.game->getPlayers().at(ANN);
    const float bound = std::max(h.map.getWorldWidth(), h.map.getWorldHeight());
    assert(std::fabs(ann.aimX) <= bound && std::fabs(ann.aimY) <= bound);
  }
  std::cout << "unreal aim ok\n";
}

// Random messages send heroes home and end the run. Bring both back, so the
// rest of the messages reach a live fight and not an empty lobby.
void keepRunGoing(Harness& h) {
  for (int tries = 0; tries < 8; tries++) {
    const auto& players = h.game->getPlayers();
    const bool ann = players.at(ANN).characterId != 0;
    const bool ben = players.at(BEN).characterId != 0;
    if (ann && ben && h.director().inCombat()) return;
    CharacterSelectedPacket pick;
    pick.characterId = Arena::CharacterId::Volgore;
    if (!ann) send(ANN, serialize(pick));
    pick.characterId = Arena::CharacterId::Zephyr;
    if (!ben) send(BEN, serialize(pick));
    if (!h.director().inCombat()) h.debug(ANN, DebugCommandKind::SkipPhase);
    h.tick(2);
  }
}

void testFuzz(Harness& h, uint32_t seed, int count) {
  std::mt19937 rng(seed);
  auto pick = [&rng](size_t n) { return static_cast<size_t>(rng() % n); };
  static uint32_t seq = 100000;
  int live = 0;  // messages that reached a fight with a hero in it
  for (int i = 0; i < count; i++) {
    // The sender: a player, the other player, someone unknown, the extremes.
    const uint32_t ids[] = {ANN, BEN, ANN, BEN, 0u, 1u, 99u, 0xFFFFFFFFu,
                            0x80000000u};
    const uint32_t from = ids[pick(sizeof(ids) / sizeof(ids[0]))];
    std::vector<uint8_t> bytes;
    switch (pick(5)) {
      case 0: {  // a real ClientInput with unreal numbers
        ClientInputPacket in;
        in.inputSequence = ++seq;
        in.moveLeft = rng() & 1;
        in.moveRight = rng() & 1;
        in.moveUp = rng() & 1;
        in.moveDown = rng() & 1;
        in.buttons = static_cast<uint8_t>(rng());
        in.aimX = NASTY[pick(NASTY_COUNT)];
        in.aimY = NASTY[pick(NASTY_COUNT)];
        in.moveX = static_cast<int8_t>(rng());
        in.moveY = static_cast<int8_t>(rng());
        in.attackTargetId = (rng() & 1) ? static_cast<uint32_t>(rng()) : 0;
        in.controlFlags = static_cast<uint8_t>(rng());
        in.hoverAllyId = (rng() & 1) ? static_cast<uint32_t>(rng()) : 0;
        bytes = serialize(in);
        break;
      }
      case 1: {  // a real message of any type, bytes thrown in, then cut short
        const PacketType t = CLIENT_TYPES[pick(sizeof(CLIENT_TYPES) /
                                               sizeof(CLIENT_TYPES[0]))];
        bytes.resize(1 + pick(40));
        for (auto& b : bytes) b = static_cast<uint8_t>(rng());
        bytes[0] = static_cast<uint8_t>(t);
        break;
      }
      case 2: {  // any first byte at all
        bytes.resize(1 + pick(64));
        for (auto& b : bytes) b = static_cast<uint8_t>(rng());
        break;
      }
      case 3: {  // a full-size ClientInput with floats written anywhere
        bytes.assign(CLIENT_INPUT_BYTES + pick(8), 0);
        for (auto& b : bytes) b = static_cast<uint8_t>(rng());
        bytes[0] = static_cast<uint8_t>(PacketType::ClientInput);
        const uint32_t s = ++seq;
        std::memcpy(&bytes[1], &s, 4);
        for (size_t at = 5; at + 4 <= bytes.size(); at += 1 + pick(4)) {
          putFloat(bytes, at, NASTY[pick(NASTY_COUNT)]);
        }
        break;
      }
      default: {  // a valid message of a type, cut to any length
        const PacketType t = CLIENT_TYPES[pick(sizeof(CLIENT_TYPES) /
                                               sizeof(CLIENT_TYPES[0]))];
        std::vector<uint8_t> full;
        switch (t) {
          case PacketType::ClientInput:
            full = serialize(ClientInputPacket{});
            break;
          case PacketType::UseItem:
            full = serialize(UseItemPacket{});
            break;
          case PacketType::EquipItem:
            full = serialize(EquipItemPacket{});
            break;
          case PacketType::ItemPickupRequest:
            full = serialize(ItemPickupRequestPacket{});
            break;
          case PacketType::CharacterSelected:
            full = serialize(CharacterSelectedPacket{});
            break;
          case PacketType::ObjectiveInteract:
            full = serialize(ObjectiveInteractPacket{});
            break;
          case PacketType::InfusionSlot:
            full = serialize(InfusionSlotPacket{});
            break;
          case PacketType::InfusionCombine:
            full = serialize(InfusionCombinePacket{});
            break;
          case PacketType::PlayerReady:
            full = serialize(PlayerReadyPacket{});
            break;
          case PacketType::DebugCommand:
            full = serialize(DebugCommandPacket{});
            break;
          case PacketType::LobbyCursor:
            full = serialize(LobbyCursorPacket{});
            break;
          case PacketType::TerminalKey:
            full = serialize(TerminalKeyPacket{});
            break;
          case PacketType::HelpPing:
            full = serialize(HelpPingPacket{});
            break;
          case PacketType::RestartRun:
            full = serialize(RestartRunPacket{});
            break;
          case PacketType::ShipUpgrade:
            full = serialize(ShipUpgradePacket{});
            break;
          case PacketType::Hello:
            full = serialize(HelloPacket{});
            break;
          default:
            full = {static_cast<uint8_t>(t)};
            break;
        }
        for (size_t k = 1; k < full.size(); k++) {
          if (pick(3) == 0) full[k] = static_cast<uint8_t>(rng());
        }
        full.resize(1 + pick(full.size()));
        bytes = full;
        break;
      }
    }
    if (h.director().inCombat() &&
        (h.game->getPlayers().at(ANN).characterId != 0 ||
         h.game->getPlayers().at(BEN).characterId != 0)) {
      live++;
    }
    // Debug commands are allowed here: they are noise too, and reach more of
    // the server than a locked one would (the lock has its own test).
    send(from, bytes);
    if (i % 25 == 0) {
      h.tick(1 + pick(4));
      keepRunGoing(h);
    }
    if (i % 1000 == 0) assertWorldIsReal(h);
  }
  h.tick(120);
  assertWorldIsReal(h);
  std::cout << "  " << live << " of " << count << " in a live run\n";
  assert(live > count / 2);  // or this test is only shaking an empty lobby
}

// A server that locked debug commands ignores them all; an open one obeys.
void testDebugLock(Harness& h) {
  h.join(ANN, Arena::CharacterId::Volgore);
  h.join(BEN, Arena::CharacterId::Zephyr);
  assert(!h.director().inCombat());
  ServerGameState::debugCommandsAllowed = false;
  for (int i = 0; i < 5; i++) {  // many, from both: refused each time
    h.debug(ANN, DebugCommandKind::SkipPhase);
    h.debug(BEN, DebugCommandKind::GiveInfusions);
    h.debug(ANN, DebugCommandKind::ToggleGodMode);
    h.debug(BEN, DebugCommandKind::EffectLab,
            static_cast<uint8_t>(EffectLabAction::SpawnAllies));
  }
  const size_t playersBefore = h.game->getPlayers().size();
  h.tick(10);
  assert(!h.director().inCombat());
  assert(h.game->getPlayers().size() == playersBefore);  // no allies came
  ServerGameState::debugCommandsAllowed = true;  // the default again
  h.debug(ANN, DebugCommandKind::SkipPhase);
  h.tick(3);
  assert(h.director().inCombat());
  std::cout << "debug lock ok\n";
}

}  // namespace

int main() {
  Logger::init();
  ItemRegistry::instance().loadFromCSV("assets/items.csv");
  // One server for all of it: a ServerGameState stays subscribed to the
  // event bus for the life of the process.
  Harness h;
  h.join(ANN, Arena::CharacterId::Volgore);
  h.join(BEN, Arena::CharacterId::Zephyr);
  testDebugLock(h);
  startRun(h);
  testUnrealAim(h);
  for (uint32_t seed : {1u, 2u, 3u, 1234u}) {
    testFuzz(h, seed, 6000);
    std::cout << "fuzz seed " << seed << " ok\n";
  }
  // Still a server: both players are there and the run goes on.
  assert(h.game->getPlayers().count(ANN) == 1);
  h.tick(60);
  std::cout << "all bad message tests passed\n";
  return 0;
}
