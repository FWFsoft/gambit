#include "DirectJoin.h"

#include <enet/enet.h>

#include <thread>

#include "Logger.h"
#include "transport/PasswordAuth.h"
#include "transport/ProbeHello.h"

namespace {

// After the host answered: what it says about its password. Reached for an
// open host, or one that takes the password given.
DirectJoin::State askPassword(ENetHost* self, ENetPeer* peer,
                              const std::string& password) {
  using State = DirectJoin::State;
  using namespace PasswordAuth;
  ENetEvent event;
  int waitMs = DirectJoin::PASSWORD_PEEK_MS;
  bool answered = false;
  uint8_t salt[SALT_SIZE];
  uint8_t key[KEY_SIZE];
  bool haveKey = false;
  while (enet_host_service(self, &event, waitMs) > 0) {
    if (event.type == ENET_EVENT_TYPE_DISCONNECT) return State::NoAnswer;
    if (event.type != ENET_EVENT_TYPE_RECEIVE) continue;
    const uint8_t* data = event.packet->data;
    const size_t length = event.packet->dataLength;
    State result = State::Idle;  // Idle: keep listening
    Challenge c;
    if (length >= 1 && data[0] == OPEN) {
      result = State::Reached;
    } else if (length >= 1 && data[0] == OK && answered) {
      result = State::Reached;
    } else if (length >= 1 && data[0] == REFUSED) {
      result = length >= 2 && data[1] == static_cast<uint8_t>(
                                             Refusal::TooManyTries)
                   ? State::TooManyTries
                   : State::WrongPassword;
    } else if (parseChallenge(data, length, c)) {
      std::vector<uint8_t> response;
      if (password.empty()) {
        result = State::NeedsPassword;
      } else if (!respond(password, c, salt, haveKey, key, response)) {
        result = State::NeedsPassword;
      } else {
        ENetPacket* packet = enet_packet_create(
            response.data(), response.size(), ENET_PACKET_FLAG_RELIABLE);
        enet_peer_send(peer, 0, packet);
        enet_host_flush(self);
        answered = true;
        waitMs = DirectJoin::PASSWORD_VERDICT_MS;
      }
    }
    enet_packet_destroy(event.packet);
    if (result != State::Idle) {
      wipe(key, sizeof(key));
      return result;
    }
  }
  wipe(key, sizeof(key));
  // Silence: before the verdict is a host without passwords (an older
  // one); after our answer it is no answer.
  return answered ? State::NoAnswer : State::Reached;
}

void attempt(std::shared_ptr<std::atomic<int>> out, std::string host,
             uint16_t port, int timeoutMs, std::string password) {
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
  State verdict = State::Reached;
  if (ENetHost* self = enet_host_create(nullptr, 1, 2, 0, 0)) {
    if (ENetPeer* peer = enet_host_connect(self, &address, 2, PROBE_HELLO)) {
      ENetEvent event;
      answered = enet_host_service(self, &event, timeoutMs) > 0 &&
                 event.type == ENET_EVENT_TYPE_CONNECT;
      if (answered) verdict = askPassword(self, peer, password);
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
  PasswordAuth::wipe(password);
  Logger::info("Direct: " + host + (answered ? " answered" : " did not answer"));
  finish(answered ? verdict : State::NoAnswer);  // last: see start()
}

}  // namespace

void DirectJoin::start(const std::string& host, uint16_t port, int timeoutMs,
                       const std::string& password) {
  cancel();
  // A fresh slot per attempt: a cancelled attempt writes to the old one.
  shared_ = std::make_shared<Shared>();
  shared_->state.store(static_cast<int>(State::Trying));
  // The thread owns a share of the slot's state, so it can outlive us.
  auto slot = std::shared_ptr<std::atomic<int>>(shared_, &shared_->state);
  std::thread(attempt, slot, host, port, timeoutMs, password).detach();
}

void DirectJoin::cancel() { shared_.reset(); }

DirectJoin::State DirectJoin::state() const {
  return shared_ ? static_cast<State>(shared_->state.load()) : State::Idle;
}
