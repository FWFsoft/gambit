// The in-client reconnect: the retry schedule (ReconnectPolicy) and the
// drive of a lost connection back onto the player's own hero
// (ClientReconnect over NetworkClient). A scripted transport stands in for
// the server and the clock is passed in, so nothing here sleeps.
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "ClientReconnect.h"
#include "Logger.h"
#include "NetworkClient.h"
#include "NetworkProtocol.h"

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__,   \
                   #cond);                                             \
      std::exit(1);                                                    \
    }                                                                  \
  } while (0)

namespace {

// What the server does when a client says hello.
enum class Answer { Down, Rejoin, Fresh };

class ScriptedTransport : public INetworkTransport {
 public:
  Answer answer = Answer::Down;
  uint64_t freshToken = 0xfeed;
  uint32_t hero = 3;
  uint8_t character = 2;
  int connectCalls = 0;
  int disconnectCalls = 0;
  std::vector<uint64_t> helloTokens;

  // async: a connect stays Pending for pendingTicks asks (a dead host
  // that never answers), the way the real transport does across frames.
  bool async = false;
  int pendingTicks = 3;
  int pendingLeft = 0;
  int statusAsks = 0;

  bool connect(const std::string&, uint16_t) override {
    connectCalls++;
    if (answer == Answer::Down) return false;
    bringUp();
    return true;
  }
  bool beginConnect(const std::string& host, uint16_t port) override {
    if (!async) return connect(host, port);
    connectCalls++;
    pendingLeft = pendingTicks;
    return true;
  }
  ConnectStatus connectStatus() override {
    if (!async) return INetworkTransport::connectStatus();
    statusAsks++;
    if (pendingLeft > 0) {
      pendingLeft--;
      return ConnectStatus::Pending;
    }
    if (answer == Answer::Down) return ConnectStatus::Failed;
    if (!up) bringUp();
    return ConnectStatus::Connected;
  }
  void bringUp() {
    up = true;
    MapInfoPacket map;
    map.mode = MapMode::Instance;
    map.path = "assets/maps/instance0.tmx";
    inbox.push_back(serialize(map));
  }
  void disconnect() override {
    disconnectCalls++;
    up = false;
  }
  void send(const uint8_t* data, size_t length, bool) override {
    if (!up || length != HELLO_SIZE) return;
    const HelloPacket hello = deserializeHello(data, length);
    helloTokens.push_back(hello.token);
    if (answer == Answer::Rejoin) {
      RejoinedPacket back;
      back.playerId = hero;
      back.characterId = character;
      back.token = hello.token;
      inbox.push_back(serialize(back));
    } else {
      WelcomePacket welcome;
      welcome.token = freshToken;
      inbox.push_back(serialize(welcome));
    }
  }
  bool poll(TransportEvent& event) override {
    if (inbox.empty()) return false;
    event = TransportEvent{};
    event.type = TransportEventType::RECEIVE;
    event.data = std::move(inbox.front());
    inbox.pop_front();
    return true;
  }
  bool isConnected() const override { return up; }

 private:
  bool up = false;
  std::deque<std::vector<uint8_t>> inbox;
};

void testPolicySchedule() {
  ReconnectPolicy p;
  CHECK(p.state() == ReconnectPolicy::State::Connected);
  CHECK(!p.shouldTry(0));
  p.onLost(10000);
  CHECK(p.state() == ReconnectPolicy::State::Waiting);
  CHECK(!p.shouldTry(10999));
  CHECK(p.shouldTry(11000));
  // Each failed try doubles the wait, up to the cap: 1, 2, 4, 8, 8, ...
  const int64_t expected[] = {2000, 4000, 8000, 8000, 8000, 8000, 8000};
  int64_t now = 11000;
  for (int i = 0; i < ReconnectPolicy::MAX_ATTEMPTS - 1; ++i) {
    p.onAttemptFailed(now);
    CHECK(p.state() == ReconnectPolicy::State::Waiting);
    CHECK(p.msUntilNext(now) == expected[i]);
    CHECK(!p.shouldTry(now + expected[i] - 1));
    CHECK(p.shouldTry(now + expected[i]));
    now += expected[i];
  }
  // The last failed try ends it: no more tries on their own.
  p.onAttemptFailed(now);
  CHECK(p.state() == ReconnectPolicy::State::GaveUp);
  CHECK(!p.shouldTry(now + 1000000));
  // Asked to retry: a fresh run of tries, the first at once.
  p.retry(now + 5);
  CHECK(p.state() == ReconnectPolicy::State::Waiting);
  CHECK(p.shouldTry(now + 5));
  CHECK(p.attempts() == 0);
  p.onConnected();
  CHECK(p.state() == ReconnectPolicy::State::Connected);
}

struct Rig {
  NetworkClient client;
  uint64_t savedToken;
  std::vector<std::string> log;
  ClientReconnect reconnect;
  bool inRun = true;

  explicit Rig(std::unique_ptr<ScriptedTransport> t, uint64_t token)
      : client(std::move(t)),
        savedToken(token),
        reconnect(client, {"host", 1234, 5, 35000}, token,
                  [this](uint64_t v) { savedToken = v; }) {
    reconnect.expectRejoin = [this] { return inRun; };
    reconnect.onReset = [this] { log.push_back("reset"); };
    reconnect.onBack = [this](bool rejoined, uint32_t hero, uint8_t) {
      log.push_back(rejoined ? "rejoined:" + std::to_string(hero) : "fresh");
    };
  }
};

// NetworkClient only sees a drop through the transport's DISCONNECT event.
class DroppingTransport : public ScriptedTransport {
 public:
  bool poll(TransportEvent& event) override {
    if (dropNext) {
      dropNext = false;
      event = TransportEvent{};
      event.type = TransportEventType::DISCONNECT;
      return true;
    }
    return ScriptedTransport::poll(event);
  }
  bool isConnected() const override { return !dropped && ScriptedTransport::isConnected(); }
  void cut() {
    dropNext = true;
  }
  bool dropNext = false;
  bool dropped = false;
};

void testDropRetryGiveUpAndReturn() {
  auto transport = std::make_unique<DroppingTransport>();
  DroppingTransport* t = transport.get();
  // Start connected (the launch handshake).
  t->answer = Answer::Rejoin;
  CHECK(t->connect("host", 1234));
  Rig rig(std::move(transport), 0x1111);
  CHECK(rig.client.isConnected());
  CHECK(rig.reconnect.phase() == ClientReconnect::Phase::Online);

  // The connection drops. Nothing happens until the client hears of it.
  t->cut();
  rig.client.run();
  CHECK(rig.client.connectionLost());
  t->dropped = true;
  t->answer = Answer::Down;
  int64_t now = 100000;
  rig.reconnect.tick(now);
  CHECK(rig.reconnect.phase() == ClientReconnect::Phase::Retrying);
  const int callsBefore = t->connectCalls;

  // The server stays down: tries come at 1, 2, 4, 8, 8, 8, 8, 8 s.
  const int64_t gaps[] = {1000, 2000, 4000, 8000, 8000, 8000, 8000, 8000};
  for (int i = 0; i < ReconnectPolicy::MAX_ATTEMPTS; ++i) {
    CHECK(rig.reconnect.phase() == ClientReconnect::Phase::Retrying);
    rig.reconnect.tick(now + gaps[i] - 1);  // too early
    CHECK(t->connectCalls == callsBefore + i);
    now += gaps[i];
    rig.reconnect.tick(now);
    CHECK(t->connectCalls == callsBefore + i + 1);
  }
  CHECK(rig.reconnect.phase() == ClientReconnect::Phase::GaveUp);
  rig.reconnect.tick(now + 600000);  // it stays given up
  CHECK(t->connectCalls == callsBefore + ReconnectPolicy::MAX_ATTEMPTS);
  CHECK(rig.log.empty());

  // The player asks to try again; the server is back and holds the hero.
  t->answer = Answer::Rejoin;
  t->dropped = false;
  rig.reconnect.retry(now + 700000);
  rig.reconnect.tick(now + 700000);
  CHECK(rig.reconnect.phase() == ClientReconnect::Phase::Online);
  CHECK(rig.client.isConnected());
  CHECK(!rig.client.connectionLost());
  // The stale state is cleared first, then the player is on their hero.
  CHECK(rig.log.size() == 2 && rig.log[0] == "reset" && rig.log[1] == "rejoined:3");
  // The token it showed the server was the one it kept.
  CHECK(t->helloTokens.back() == 0x1111);
}

void testFreshAnswerIsNotBelievedWhileTheServerCatchesUp() {
  auto transport = std::make_unique<DroppingTransport>();
  DroppingTransport* t = transport.get();
  t->answer = Answer::Rejoin;
  CHECK(t->connect("host", 1234));
  Rig rig(std::move(transport), 0x2222);
  t->cut();
  rig.client.run();
  t->dropped = true;
  int64_t now = 0;
  rig.reconnect.tick(now);
  // The server has not noticed the old connection is gone: it deals a new
  // player. That is not taken (it would be a second hero).
  t->answer = Answer::Fresh;
  t->dropped = false;
  now += 1000;
  rig.reconnect.tick(now);
  CHECK(rig.reconnect.phase() == ClientReconnect::Phase::Retrying);
  CHECK(rig.log.empty());
  CHECK(rig.savedToken == 0x2222);  // the fresh token was not kept
  CHECK(!rig.client.isConnected());
  // The server lets go of the old connection and holds the hero.
  t->answer = Answer::Rejoin;
  now += 2000;
  rig.reconnect.tick(now);
  CHECK(rig.reconnect.phase() == ClientReconnect::Phase::Online);
  CHECK(rig.log.size() == 2 && rig.log[1] == "rejoined:3");
  CHECK(rig.savedToken == 0x2222);
}

void testFreshAnswerAcceptedAfterPatienceOrOutsideARun() {
  // Past the patience: the old hero is gone (server restarted, or it let
  // the hero go), so a new player is the honest answer.
  {
    auto transport = std::make_unique<DroppingTransport>();
    DroppingTransport* t = transport.get();
    t->answer = Answer::Rejoin;
    CHECK(t->connect("host", 1234));
    Rig rig(std::move(transport), 0x3333);
    t->cut();
    rig.client.run();
    t->dropped = true;
    rig.reconnect.tick(0);
    t->answer = Answer::Fresh;
    t->dropped = false;
    rig.reconnect.retry(0);  // no-op: not given up
    rig.reconnect.tick(1000);
    CHECK(rig.log.empty());
    // Keep failing the same way until the patience (35 s) has gone by.
    int64_t now = 1000;
    while (rig.reconnect.phase() == ClientReconnect::Phase::Retrying &&
           rig.log.empty() && now < 200000) {
      now += 1000;
      rig.reconnect.tick(now);
    }
    CHECK(rig.reconnect.phase() == ClientReconnect::Phase::Online);
    CHECK(rig.log.size() == 2 && rig.log[1] == "fresh");
    CHECK(rig.savedToken == 0xfeed);
    CHECK(now >= 35000);
  }
  // Not in a run (the menu, the lobby): there is no hero to wait for.
  {
    auto transport = std::make_unique<DroppingTransport>();
    DroppingTransport* t = transport.get();
    t->answer = Answer::Rejoin;
    CHECK(t->connect("host", 1234));
    Rig rig(std::move(transport), 0x4444);
    rig.inRun = false;
    t->cut();
    rig.client.run();
    t->dropped = true;
    rig.reconnect.tick(0);
    t->answer = Answer::Fresh;
    t->dropped = false;
    rig.reconnect.tick(1000);
    CHECK(rig.reconnect.phase() == ClientReconnect::Phase::Online);
    CHECK(rig.log.size() == 2 && rig.log[1] == "fresh");
  }
}

// A dead host never answers: the try stays pending across frames, and the
// panel's clock and the player's choices keep working meanwhile.
void testPendingConnectDoesNotBlock() {
  auto transport = std::make_unique<DroppingTransport>();
  DroppingTransport* t = transport.get();
  t->answer = Answer::Rejoin;
  CHECK(t->connect("host", 1234));
  Rig rig(std::move(transport), 0x5555);
  t->cut();
  rig.client.run();
  t->dropped = true;
  t->answer = Answer::Down;
  t->async = true;
  t->pendingTicks = 3;
  int64_t now = 0;
  rig.reconnect.tick(now);
  now += 1000;
  rig.reconnect.tick(now);  // the first try starts and is pending
  CHECK(t->connectCalls == 2);
  CHECK(rig.reconnect.phase() == ClientReconnect::Phase::Retrying);
  CHECK(rig.reconnect.trying());
  // Frames go by with the try pending: nothing blocks, nothing else starts.
  rig.reconnect.tick(now + 16);
  rig.reconnect.tick(now + 32);
  CHECK(rig.reconnect.trying());
  CHECK(t->connectCalls == 2);
  // It fails after its wait; the next try keeps the schedule (2 s on).
  rig.reconnect.tick(now + 48);
  rig.reconnect.tick(now + 64);
  CHECK(!rig.reconnect.trying());
  CHECK(rig.reconnect.attempt() == 2);
  CHECK(rig.reconnect.msUntilNext(now + 64) > 1900);
  // The server comes back; the next try gets through and rejoins.
  t->answer = Answer::Rejoin;
  t->dropped = false;
  now += 2100;
  rig.reconnect.tick(now);
  for (int i = 0; i < 6; ++i) rig.reconnect.tick(now + 16 * (i + 1));
  CHECK(rig.reconnect.phase() == ClientReconnect::Phase::Online);
  CHECK(rig.log.size() == 2 && rig.log[1] == "rejoined:3");
}

}  // namespace

int main() {
  Logger::init();
  testPolicySchedule();
  testDropRetryGiveUpAndReturn();
  testFreshAnswerIsNotBelievedWhileTheServerCatchesUp();
  testFreshAnswerAcceptedAfterPatienceOrOutsideARun();
  testPendingConnectDoesNotBlock();
  std::printf("test_reconnect: all passed\n");
  return 0;
}
