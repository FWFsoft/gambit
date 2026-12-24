#pragma once

#include <enet/enet.h>
#include <cstdint>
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

 private:
  ENetHost* client;
  ENetPeer* peer;
  bool connected;
  int connectTimeoutMs = 5000;
  bool connecting = false;
  int64_t connectStartMs = 0;
  bool open(const std::string& host, uint16_t port);
};
