#pragma once

#include <enet/enet.h>
#include <cstdint>
#include <future>
#include <string>
#include <vector>

#include "transport/INetworkTransport.h"

class ENetTransport : public INetworkTransport {
 public:
  ENetTransport();
  ~ENetTransport() override;

  bool connect(const std::string& host, uint16_t port) override;
  void disconnect() override;
  void send(const uint8_t* data, size_t length, bool reliable = true) override;
  bool poll(TransportEvent& event) override;
  bool isConnected() const override;
  void keepAlive() override;
  void setConnectTimeout(int ms) override { connectTimeoutMs = ms; }
  bool beginConnect(const std::string& host, uint16_t port) override;
  ConnectStatus connectStatus() override;
  void setPassword(const std::string& password) override;
  PasswordAuth::Problem authProblem() const override { return problem; }

 private:
  ENetHost* client;
  ENetPeer* peer;
  bool connected;
  int connectTimeoutMs = 5000;
  bool connecting = false;
  int64_t connectStartMs = 0;
  bool open(const std::string& host, uint16_t port);

  // The server's password challenge (PasswordAuth.h). The answer needs
  // Argon2, so it is worked out on a worker thread and sent from poll().
  struct Answer {
    bool ok = false;
    std::vector<uint8_t> response;
    uint8_t salt[PasswordAuth::SALT_SIZE];
    uint8_t key[PasswordAuth::KEY_SIZE];
  };
  bool handleAuthPacket(const uint8_t* data, size_t length);
  void sendAnswerWhenReady();
  std::string password;
  bool haveKey = false;
  uint8_t keySalt[PasswordAuth::SALT_SIZE] = {0};
  uint8_t key[PasswordAuth::KEY_SIZE] = {0};
  std::future<Answer> answering;
  PasswordAuth::Problem problem = PasswordAuth::Problem::None;
};
