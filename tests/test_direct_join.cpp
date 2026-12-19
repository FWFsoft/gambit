// Direct's attempt (DirectJoin): it never blocks the caller, an answer is
// heard, a silent or unknown host is reported as such, and cancel drops an
// attempt. Uses the loopback and ENet's own server transport.
#undef NDEBUG
#include <atomic>
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>

#include "DirectJoin.h"
#include "transport/ENetServerTransport.h"
#include "transport/ENetTransport.h"
#include "transport/ProbeHello.h"

namespace {

using State = DirectJoin::State;

int64_t nowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// Poll like the lobby does, once a frame, until it is not Trying.
State waitFor(DirectJoin& join, int limitMs) {
  const int64_t until = nowMs() + limitMs;
  while (join.trying() && nowMs() < until) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return join.state();
}

void testIdle() {
  DirectJoin join;
  assert(join.state() == State::Idle && !join.trying());
}

void testStartReturnsAtOnce() {
  DirectJoin join;
  const int64_t t0 = nowMs();
  join.start("127.0.0.1", 39001, 300);  // nobody home
  assert(nowMs() - t0 < 200);           // the caller was not held up
  assert(join.state() == State::Trying);
  waitFor(join, 5000);  // let the thread finish before the test ends
}

void testNoAnswer() {
  DirectJoin join;
  join.start("127.0.0.1", 39002, 300);
  assert(waitFor(join, 5000) == State::NoAnswer);
  join.cancel();
  assert(join.state() == State::Idle);
}

void testNotFound() {
  DirectJoin join;
  // .invalid is reserved: it never resolves.
  join.start("no-such-host.invalid", 1234, 300);
  assert(waitFor(join, 15000) == State::NotFound);
}

void testCancelledAttemptIsDropped() {
  DirectJoin join;
  join.start("127.0.0.1", 39003, 300);
  join.cancel();
  assert(join.state() == State::Idle);
  // Starting again works, and is its own attempt.
  join.start("127.0.0.1", 39003, 300);
  assert(join.state() == State::Trying);
  assert(waitFor(join, 5000) == State::NoAnswer);
  std::this_thread::sleep_for(std::chrono::milliseconds(500));  // the dropped one
}

void testReachedWithoutJoining() {
  ENetServerTransport server;
  assert(server.initialize("127.0.0.1", 39004));
  DirectJoin join;
  join.start("127.0.0.1", 39004, 3000);
  // The server must be serviced for the handshake to complete. It hears
  // nothing of the check: no player joins, and none leaves.
  auto service = [&](int ms) {
    int events = 0;
    const int64_t until = nowMs() + ms;
    while (nowMs() < until) {
      TransportEvent ev;
      while (server.poll(ev)) events++;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return events;
  };
  int events = 0;
  const int64_t until = nowMs() + 5000;
  while (join.trying() && nowMs() < until) events += service(10);
  assert(join.state() == State::Reached);
  events += service(300);
  assert(events == 0);

  // Nor when the probe stays a while, so that the server sees it connected.
  ENetHost* self = enet_host_create(nullptr, 1, 2, 0, 0);
  ENetAddress address;
  enet_address_set_host(&address, "127.0.0.1");
  address.port = 39004;
  ENetPeer* peer = enet_host_connect(self, &address, 2, PROBE_HELLO);
  bool heard = false;
  for (int i = 0; i < 60; i++) {
    ENetEvent e;
    while (enet_host_service(self, &e, 0) > 0) {
      if (e.type == ENET_EVENT_TYPE_CONNECT) heard = true;
    }
    events += service(5);
  }
  assert(heard);
  enet_peer_disconnect_now(peer, 0);
  events += service(200);
  enet_host_destroy(self);
  assert(events == 0);

  // A real client afterwards is the first client, as if nobody had asked.
  std::atomic<bool> done{false};
  std::thread real([&] {
    ENetTransport client;
    assert(client.connect("127.0.0.1", 39004));
    const int64_t stay = nowMs() + 200;
    TransportEvent ev;
    while (nowMs() < stay) {
      client.poll(ev);
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    client.disconnect();
    done = true;
  });
  int joined = 0, left = 0;
  const int64_t end = nowMs() + 8000;
  while ((!done || left == 0) && nowMs() < end) {
    TransportEvent ev;
    while (server.poll(ev)) {
      assert(ev.clientId == 1);
      if (ev.type == TransportEventType::CONNECT) joined++;
      if (ev.type == TransportEventType::DISCONNECT) left++;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  real.join();
  assert(joined == 1 && left == 1);
}

}  // namespace

int main() {
  testIdle();
  testStartReturnsAtOnce();
  testNoAnswer();
  testNotFound();
  testCancelledAttemptIsDropped();
  testReachedWithoutJoining();
  std::cout << "test_direct_join: all passed\n";
  return 0;
}
