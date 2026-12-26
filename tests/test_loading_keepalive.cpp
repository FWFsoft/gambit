// A client that is busy loading (a run's art, many seconds on its main
// thread) keeps its place on the server by calling keepAlive(), and hears
// everything it missed afterwards, in order. One that says nothing is dropped.
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <set>
#include <thread>

#include "transport/ENetServerTransport.h"
#include "transport/ENetTransport.h"

namespace {
constexpr uint16_t PORT = 39021;
// Longer than ENet's 5 s before it drops a silent peer.
constexpr int LOADING_MS = 9000;

int64_t nowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
}  // namespace

int main() {
  ENetServerTransport server;
  assert(server.initialize("127.0.0.1", PORT));

  std::set<uint32_t> here;
  int drops = 0;
  uint32_t sent = 0;
  auto serve = [&] {
    TransportEvent ev;
    while (server.poll(ev)) {
      if (ev.type == TransportEventType::CONNECT) here.insert(ev.clientId);
      if (ev.type == TransportEventType::DISCONNECT) {
        here.erase(ev.clientId);
        drops++;
      }
    }
  };

  ENetTransport loading, silent;
  for (ENetTransport* t : {&loading, &silent}) {
    assert(t->beginConnect("127.0.0.1", PORT));
    const int64_t until = nowMs() + 3000;
    while (t->connectStatus() == INetworkTransport::ConnectStatus::Pending &&
           nowMs() < until) {
      serve();
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(t->isConnected());
  }
  // The server counts a client once it has heard its last handshake answer.
  for (const int64_t until = nowMs() + 3000; here.size() < 2 && nowMs() < until;) {
    loading.keepAlive();
    silent.keepAlive();
    serve();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  assert(here.size() == 2);

  // The server runs on, 60 messages a second, while both clients load. One
  // answers between sheets (every 300 ms); the other says nothing.
  const int64_t start = nowMs();
  int64_t nextSheet = start;
  while (nowMs() - start < LOADING_MS) {
    serve();
    // [game packet type 1][counter]: the first byte is a game's, never one
    // of the password exchange's (0xA0 to 0xA4), as a bare counter's would be.
    uint8_t message[1 + sizeof(sent)] = {1};
    std::memcpy(message + 1, &sent, sizeof(sent));
    server.broadcast(message, sizeof(message));
    sent++;
    if (nowMs() >= nextSheet) {
      loading.keepAlive();
      nextSheet = nowMs() + 300;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(16));
  }
  assert(drops == 1);
  assert(here.size() == 1);

  // Loaded: every message is there, in order, and the connection is up.
  uint32_t heard = 0;
  const int64_t until = nowMs() + 3000;
  while (heard < sent && nowMs() < until) {
    serve();
    TransportEvent ev;
    while (loading.poll(ev)) {
      assert(ev.type == TransportEventType::RECEIVE);
      assert(ev.data.size() == 1 + sizeof(uint32_t));
      uint32_t got = 0;
      std::memcpy(&got, ev.data.data() + 1, sizeof(got));
      assert(got == heard);
      heard++;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  assert(heard == sent);
  assert(loading.isConnected());

  std::cout << "Loading keep-alive: all tests passed\n";
  return 0;
}
