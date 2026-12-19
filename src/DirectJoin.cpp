#include "DirectJoin.h"

#include <enet/enet.h>

#include <thread>

#include "Logger.h"
#include "transport/ProbeHello.h"

namespace {

void attempt(std::shared_ptr<std::atomic<int>> out, std::string host,
             uint16_t port, int timeoutMs) {
  using State = DirectJoin::State;
  auto finish = [&](State s) { out->store(static_cast<int>(s)); };

  if (enet_initialize() != 0) return finish(State::NoAnswer);
  // The name first, on its own, to tell "no such host" from "no answer".
  ENetAddress address;
  if (enet_address_set_host(&address, host.c_str()) != 0) {
    enet_deinitialize();
    Logger::info("Direct: could not find " + host);
    return finish(State::NotFound);
  }
  address.port = port;

  bool answered = false;
  if (ENetHost* self = enet_host_create(nullptr, 1, 2, 0, 0)) {
    if (ENetPeer* peer = enet_host_connect(self, &address, 2, PROBE_HELLO)) {
      ENetEvent event;
      answered = enet_host_service(self, &event, timeoutMs) > 0 &&
                 event.type == ENET_EVENT_TYPE_CONNECT;
      // Leave at once, without waiting for a reply: this process may be
      // about to close.
      if (answered) {
        enet_peer_disconnect_now(peer, 0);
      } else {
        enet_peer_reset(peer);
      }
    }
    enet_host_destroy(self);
  }
  enet_deinitialize();
  Logger::info("Direct: " + host + (answered ? " answered" : " did not answer"));
  finish(answered ? State::Reached : State::NoAnswer);  // last: see start()
}

}  // namespace

void DirectJoin::start(const std::string& host, uint16_t port, int timeoutMs) {
  cancel();
  // A fresh slot per attempt: a cancelled attempt writes to the old one.
  shared_ = std::make_shared<Shared>();
  shared_->state.store(static_cast<int>(State::Trying));
  // The thread owns a share of the slot's state, so it can outlive us.
  auto slot = std::shared_ptr<std::atomic<int>>(shared_, &shared_->state);
  std::thread(attempt, slot, host, port, timeoutMs).detach();
}

void DirectJoin::cancel() { shared_.reset(); }

DirectJoin::State DirectJoin::state() const {
  return shared_ ? static_cast<State>(shared_->state.load()) : State::Idle;
}
