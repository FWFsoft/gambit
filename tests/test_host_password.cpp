// The host password (PasswordAuth.h, ENetServerTransport, ENetTransport,
// DirectJoin) over real ENet connections on localhost: a right password
// joins, a wrong one is refused, a silent connection is dropped, nothing the
// server handles or sends reaches a connection that has not been accepted, a
// recorded answer fails on the next connection, repeated misses are slowed,
// no password means no change, and a reconnect does not ask again.
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "DirectJoin.h"
#include "transport/ENetServerTransport.h"
#include "transport/ENetTransport.h"
#include "transport/PasswordAuth.h"
#include "transport/ProbeHello.h"
#include "transport/TryLimiter.h"

namespace {

using PasswordAuth::Problem;
constexpr char PW[] = "placeholder-password";

int64_t nowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// A bare ENet connection, so a test can send exactly what it likes.
struct Raw {
  ENetHost* host = nullptr;
  ENetPeer* peer = nullptr;
  bool connected = false, disconnected = false;
  std::vector<std::vector<uint8_t>> got;

  explicit Raw(uint16_t port, uint32_t data = 0) {
    host = enet_host_create(nullptr, 1, 2, 0, 0);
    ENetAddress a;
    enet_address_set_host(&a, "127.0.0.1");
    a.port = port;
    peer = enet_host_connect(host, &a, 2, data);
  }
  ~Raw() { enet_host_destroy(host); }
  void service() {
    ENetEvent e;
    while (enet_host_service(host, &e, 0) > 0) {
      if (e.type == ENET_EVENT_TYPE_CONNECT) connected = true;
      if (e.type == ENET_EVENT_TYPE_DISCONNECT) disconnected = true;
      if (e.type == ENET_EVENT_TYPE_RECEIVE) {
        got.emplace_back(e.packet->data, e.packet->data + e.packet->dataLength);
        enet_packet_destroy(e.packet);
      }
    }
  }
  void send(const std::vector<uint8_t>& b) {
    enet_peer_send(peer, 0,
                   enet_packet_create(b.data(), b.size(),
                                      ENET_PACKET_FLAG_RELIABLE));
    enet_host_flush(host);
  }
  // The first packet of a kind, or empty.
  std::vector<uint8_t> first(uint8_t kind) const {
    for (const auto& p : got)
      if (!p.empty() && p[0] == kind) return p;
    return {};
  }
};

// Runs the server and the given connections for ms; collects what the
// server reported.
struct World {
  ENetServerTransport server;
  std::vector<TransportEvent> events;
  explicit World(uint16_t port, const char* password = PW,
                 int authTimeoutMs = 5000) {
    assert(enet_initialize() == 0);
    if (password) assert(server.setPassword(password));
    server.setAuthTimeoutMs(authTimeoutMs);
    assert(server.initialize("127.0.0.1", port));
  }
  template <typename... T>
  void run(int ms, T&... raws) {
    const int64_t until = nowMs() + ms;
    while (nowMs() < until) {
      TransportEvent ev;
      while (server.poll(ev)) events.push_back(ev);
      (raws.service(), ...);
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  }
  int count(TransportEventType t) const {
    int n = 0;
    for (const auto& e : events) n += e.type == t;
    return n;
  }
};

// Connects without blocking the thread that must also run the server.
void connectClient(World& w, ENetTransport& client, uint16_t port) {
  assert(client.beginConnect("127.0.0.1", port));
  const int64_t until = nowMs() + 5000;
  while (nowMs() < until) {
    w.run(5);
    if (client.connectStatus() == INetworkTransport::ConnectStatus::Connected)
      return;
  }
  assert(false && "did not connect");
}

// A raw connection that answers the challenge with `password`.
void answerWith(Raw& r, const char* password) {
  const auto chall = r.first(PasswordAuth::CHALLENGE);
  PasswordAuth::Challenge c;
  assert(PasswordAuth::parseChallenge(chall.data(), chall.size(), c));
  uint8_t salt[PasswordAuth::SALT_SIZE], key[PasswordAuth::KEY_SIZE];
  bool have = false;
  std::vector<uint8_t> response;
  assert(PasswordAuth::respond(password, c, salt, have, key, response));
  r.send(response);
}

void testRightPasswordJoins() {
  World w(39101);
  ENetTransport client;
  client.setPassword(PW);
  connectClient(w, client, 39101);
  // Real clients start the loop at once: here a poll loop on both sides.
  const int64_t until = nowMs() + 5000;
  TransportEvent ev;
  while (nowMs() < until && w.count(TransportEventType::CONNECT) == 0) {
    w.run(5);
    client.poll(ev);
  }
  assert(w.count(TransportEventType::CONNECT) == 1);
  assert(w.events[0].clientId == 1);
  assert(client.authProblem() == Problem::None);
  // Game traffic flows both ways after that.
  const std::vector<uint8_t> hi = {7, 7, 7};
  w.server.broadcast(hi.data(), hi.size());
  client.send(hi.data(), hi.size());
  bool heard = false;
  for (int i = 0; i < 200 && !heard; i++) {
    w.run(5);
    heard = client.poll(ev) && ev.type == TransportEventType::RECEIVE &&
            ev.data == hi;
  }
  assert(heard);
  assert(w.count(TransportEventType::RECEIVE) == 1);
}

void testWrongAndMissingPasswordAreRefused() {
  World w(39102);
  {
    ENetTransport client;
    client.setPassword("not the password");
    connectClient(w, client, 39102);
    TransportEvent ev;
    const int64_t until = nowMs() + 5000;
    while (nowMs() < until && client.authProblem() == Problem::None) {
      w.run(5);
      client.poll(ev);
    }
    assert(client.authProblem() == Problem::WrongPassword);
  }
  {
    ENetTransport client;  // no password set
    connectClient(w, client, 39102);
    TransportEvent ev;
    const int64_t until = nowMs() + 5000;
    while (nowMs() < until && client.authProblem() == Problem::None) {
      w.run(5);
      client.poll(ev);
    }
    assert(client.authProblem() == Problem::NeedsPassword);
  }
  w.run(300);
  assert(w.events.empty());  // the game never heard of either
}

void testSilentConnectionIsDropped() {
  World w(39103, PW, 300);
  Raw r(39103);
  w.run(200, r);
  assert(r.connected && !r.disconnected);
  w.run(600, r);
  assert(r.disconnected);
  assert(w.events.empty());
}

void testNothingBeforeThePassword() {
  World w(39104);
  Raw r(39104);
  w.run(150, r);
  assert(r.connected && !r.first(PasswordAuth::CHALLENGE).empty());
  // Game messages (a hello, input, a long one) before the answer.
  r.send({38, 0, 0, 0, 0, 0, 0, 0, 0, 0});
  r.send({1, 2, 3, 4});
  r.send(std::vector<uint8_t>(5000, 9));
  w.run(150, r);
  // The server may be sending to everyone: nothing may reach this one.
  const std::vector<uint8_t> secret = {42, 42, 42};
  w.server.broadcast(secret.data(), secret.size());
  w.run(200, r);
  assert(w.events.empty());  // no player, no seat, no host role
  for (const auto& p : r.got) assert(p != secret);
  assert(r.got.size() == 1);  // only the challenge
  // Once it answers, it is a client like any other and hears broadcasts.
  answerWith(r, PW);
  w.run(200, r);
  assert(w.count(TransportEventType::CONNECT) == 1);
  w.server.broadcast(secret.data(), secret.size());
  w.run(150, r);
  bool heard = false;
  for (const auto& p : r.got) heard |= p == secret;
  assert(heard);
}

void testAnOldAnswerFails() {
  World w(39105);
  Raw first(39105);
  w.run(150, first);
  const auto chall = first.first(PasswordAuth::CHALLENGE);
  answerWith(first, PW);
  w.run(150, first);
  assert(w.count(TransportEventType::CONNECT) == 1);
  // The recorded answer, sent on a new connection (a different nonce).
  uint8_t salt[PasswordAuth::SALT_SIZE], key[PasswordAuth::KEY_SIZE];
  bool have = false;
  PasswordAuth::Challenge c;
  assert(PasswordAuth::parseChallenge(chall.data(), chall.size(), c));
  std::vector<uint8_t> recorded;
  assert(PasswordAuth::respond(PW, c, salt, have, key, recorded));
  Raw second(39105);
  w.run(150, second);
  second.send(recorded);
  w.run(200, second);
  assert(w.count(TransportEventType::CONNECT) == 1);
  assert(second.first(PasswordAuth::OK).empty());
  const auto refused = second.first(PasswordAuth::REFUSED);
  assert(refused.size() == 2 &&
         refused[1] == static_cast<uint8_t>(PasswordAuth::Refusal::WrongPassword));
  // Nor is one nonce good twice on the same connection.
  Raw third(39105);
  w.run(150, third);
  answerWith(third, PW);
  third.send(recorded);
  w.run(200, third);
  assert(w.count(TransportEventType::CONNECT) == 2);
}

void testRepeatedMissesAreSlowed() {
  World w(39106);
  for (int i = 0; i < TryLimiter::FREE_TRIES; i++) {
    Raw r(39106);
    w.run(100, r);
    answerWith(r, "wrong");
    w.run(100, r);
    assert(!r.first(PasswordAuth::REFUSED).empty());
  }
  // The next try, even with the right password, is turned away unheard.
  Raw r(39106);
  w.run(200, r);
  assert(r.first(PasswordAuth::CHALLENGE).empty());
  const auto refused = r.first(PasswordAuth::REFUSED);
  assert(refused.size() == 2 &&
         refused[1] == static_cast<uint8_t>(PasswordAuth::Refusal::TooManyTries));
  assert(w.events.empty());
  // After the wait it works again.
  std::this_thread::sleep_for(
      std::chrono::milliseconds(TryLimiter::FIRST_BLOCK_MS + 200));
  Raw later(39106);
  w.run(150, later);
  answerWith(later, PW);
  w.run(200, later);
  assert(w.count(TransportEventType::CONNECT) == 1);
}

void testNoPasswordBehavesAsToday() {
  World w(39107, nullptr);
  assert(!w.server.locked());
  Raw r(39107);
  w.run(200, r);
  assert(w.count(TransportEventType::CONNECT) == 1);
  assert(r.got.empty());  // not a byte more than before
  // A probe is told the host is open, and is not a player.
  Raw probe(39107, PROBE_HELLO);
  w.run(200, probe);
  assert(!probe.first(PasswordAuth::OPEN).empty());
  assert(w.count(TransportEventType::CONNECT) == 1);
}

void testRejoinDoesNotAskAgain() {
  World w(39108);
  ENetTransport client;
  client.setPassword(PW);
  connectClient(w, client, 39108);
  TransportEvent ev;
  int64_t until = nowMs() + 5000;
  while (nowMs() < until && w.count(TransportEventType::CONNECT) < 1) {
    w.run(5);
    client.poll(ev);
  }
  assert(w.count(TransportEventType::CONNECT) == 1);
  // The way a lost link comes back: begin, ask each frame, poll. No
  // setPassword again.
  assert(client.beginConnect("127.0.0.1", 39108));
  until = nowMs() + 5000;
  while (nowMs() < until && w.count(TransportEventType::CONNECT) < 2) {
    w.run(5);
    client.connectStatus();
    client.poll(ev);
  }
  assert(w.count(TransportEventType::CONNECT) == 2);
  assert(client.authProblem() == Problem::None);
}

void testProbe() {
  using State = DirectJoin::State;
  auto probe = [&](World& w, uint16_t port, const char* pw) {
    DirectJoin join;
    join.start("127.0.0.1", port, 3000, pw);
    const int64_t until = nowMs() + 9000;
    while (join.trying() && nowMs() < until) w.run(5);
    return join.state();
  };
  World locked(39109);
  assert(probe(locked, 39109, "") == State::NeedsPassword);
  assert(probe(locked, 39109, "nope") == State::WrongPassword);
  assert(probe(locked, 39109, PW) == State::Reached);
  assert(locked.events.empty());  // a probe is never a player
  World open(39110, nullptr);
  assert(probe(open, 39110, "") == State::Reached);
  assert(open.events.empty());
}

void testHostPasswordSources() {
  using PasswordAuth::readHostPassword;
  const char* path = "host_password_test_file.txt";
  unsetenv("GAMBIT_SERVER_PASSWORD");
  auto none = readHostPassword("");
  assert(none.ok && !none.locked);

  setenv("GAMBIT_SERVER_PASSWORD", "", 1);
  auto empty = readHostPassword("");
  assert(!empty.ok);  // set but empty is an error, not "no password"

  setenv("GAMBIT_SERVER_PASSWORD", PW, 1);
  auto fromEnv = readHostPassword("");
  assert(fromEnv.ok && fromEnv.locked && fromEnv.password == PW);
  assert(std::getenv("GAMBIT_SERVER_PASSWORD") == nullptr);  // taken out

  std::ofstream(path) << PW << "\n";
  auto fromFile = readHostPassword(path);
  assert(fromFile.ok && fromFile.locked && fromFile.password == PW);

  setenv("GAMBIT_SERVER_PASSWORD", PW, 1);
  assert(!readHostPassword(path).ok);  // two sources
  unsetenv("GAMBIT_SERVER_PASSWORD");

  std::ofstream(path, std::ios::trunc) << "\n";
  assert(!readHostPassword(path).ok);  // empty file
  std::remove(path);
  auto missing = readHostPassword(path);
  assert(!missing.ok && missing.error.find(PW) == std::string::npos);
}

void testTryLimiter() {
  TryLimiter t;
  for (int i = 0; i < TryLimiter::FREE_TRIES - 1; i++) t.failed(1, 0);
  assert(!t.blocked(1, 0));
  t.failed(1, 0);
  assert(t.blocked(1, 500) && !t.blocked(1, 1001) && !t.blocked(2, 500));
  t.failed(1, 2000);
  assert(t.blocked(1, 3999) && !t.blocked(1, 4001));  // doubled
  t.succeeded(1);
  assert(!t.blocked(1, 2001));
}

}  // namespace

// With a name, runs only that test (to see one fail on its own).
int main(int argc, char** argv) {
  const std::string only = argc > 1 ? argv[1] : "";
  auto want = [&](const char* name) { return only.empty() || only == name; };
  if (want("limiter")) testTryLimiter();
  if (want("sources")) testHostPasswordSources();
  if (want("right")) testRightPasswordJoins();
  if (want("refused")) testWrongAndMissingPasswordAreRefused();
  if (want("silent")) testSilentConnectionIsDropped();
  if (want("before")) testNothingBeforeThePassword();
  if (want("replay")) testAnOldAnswerFails();
  if (want("slowed")) testRepeatedMissesAreSlowed();
  if (want("open")) testNoPasswordBehavesAsToday();
  if (want("rejoin")) testRejoinDoesNotAskAgain();
  if (want("probe")) testProbe();
  std::cout << "test_host_password: all passed\n";
  return 0;
}
