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

  // The rejoin handshake (HelloPacket), right after awaitMapInfo: say our
  // token and wait up to timeoutMs for the server's answer. `token` comes
  // back as the one to keep. Rejoined: this client is back on a hero held
  // for it; `heroId` and `characterId` say which, and what the client had
  // heard before is dropped (the server tells it again, as that hero).
  // False if no answer came (an older server).
  struct Greeting {
    bool answered = false;
    bool rejoined = false;
    uint64_t token = 0;
    uint32_t heroId = 0;
    uint8_t characterId = 0;
  };
  Greeting greet(uint64_t token, int timeoutMs);

 private:
  std::unique_ptr<INetworkTransport> transport;
  std::deque<std::vector<uint8_t>> held;
};
