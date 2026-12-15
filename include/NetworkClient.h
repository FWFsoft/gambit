#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "transport/INetworkTransport.h"

class NetworkClient {
 public:
  // Takes ownership of the transport
  explicit NetworkClient(std::unique_ptr<INetworkTransport> transport);
  ~NetworkClient();

  bool connect(const std::string& host, uint16_t port);
  void disconnect();
  void run();
  void send(const std::string& message);
  void send(const std::vector<uint8_t>& data);

  // Right after connect: wait up to timeoutMs for the server's MapInfo
  // packet (the map it hosts). Anything else that arrives meanwhile is
  // held, and run() publishes it first, in order, once the game is
  // listening. False if none came (an older server): keep the local map.
  bool awaitMapInfo(int timeoutMs, std::string& path, uint8_t& mode);

 private:
  std::unique_ptr<INetworkTransport> transport;
  std::deque<std::vector<uint8_t>> held;
};
