#pragma once

#include <enet/enet.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "transport/IServerTransport.h"
#include "transport/PasswordAuth.h"
#include "transport/TryLimiter.h"

class ENetServerTransport : public IServerTransport {
 public:
  ENetServerTransport();
  ~ENetServerTransport() override;

  bool initialize(const std::string& address, uint16_t port) override;
  bool poll(TransportEvent& event) override;
  void send(uint32_t clientId, const uint8_t* data, size_t length) override;
  void broadcast(const uint8_t* data, size_t length) override;
  void stop() override;

  // Locks the server (call before initialize): a connection is reported by
  // poll() only after it answers the password challenge (PasswordAuth.h).
  // Derives the key once, which takes a moment. False if that fails.
  bool setPassword(const std::string& password);
  bool locked() const { return locked_; }
  // How long a connection may take to answer before it is dropped.
  void setAuthTimeoutMs(int ms) { authTimeoutMs_ = ms; }

 private:
  // A connection that has not answered yet: no client id, nothing sent to
  // it but the challenge, nothing from it read but the answer.
  struct Pending {
    PasswordAuth::Challenge challenge;
    int64_t deadline = 0;
    bool probe = false;
    int junk = 0;
  };
  uint32_t accept(ENetPeer* peer);
  void beginChallenge(ENetPeer* peer, bool probe, int64_t now);
  bool answered(ENetPeer* peer, const ENetPacket* packet, int64_t now);
  void dropExpired(int64_t now);
  void sendTo(ENetPeer* peer, const std::vector<uint8_t>& bytes);

  bool locked_ = false;
  uint8_t salt_[PasswordAuth::SALT_SIZE] = {0};
  uint8_t key_[PasswordAuth::KEY_SIZE] = {0};
  int authTimeoutMs_ = 5000;
  std::unordered_map<ENetPeer*, Pending> pending_;
  TryLimiter limiter_;

  ENetHost* server;
  std::unordered_map<uint32_t, ENetPeer*> clientPeers;
  uint32_t nextClientId;
};
