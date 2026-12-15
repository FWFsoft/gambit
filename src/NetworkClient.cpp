#include "NetworkClient.h"

#include "EventBus.h"
#include "Logger.h"
#include "NetworkProtocol.h"

#include <chrono>
#include <thread>

NetworkClient::NetworkClient(std::unique_ptr<INetworkTransport> transport)
    : transport(std::move(transport)) {}

NetworkClient::~NetworkClient() {
  if (transport && transport->isConnected()) {
    transport->disconnect();
  }
}

bool NetworkClient::connect(const std::string& host, uint16_t port) {
  return transport->connect(host, port);
}

void NetworkClient::disconnect() {
  if (transport) {
    transport->disconnect();
  }
}

void NetworkClient::run() {
  if (!transport || !transport->isConnected()) return;

  while (!held.empty()) {
    const std::vector<uint8_t> data = std::move(held.front());
    held.pop_front();
    EventBus::instance().publish(
        NetworkPacketReceivedEvent{0, data.data(), data.size()});
  }
  TransportEvent event;
  while (transport->poll(event)) {
    if (event.type == TransportEventType::RECEIVE) {
      EventBus::instance().publish(NetworkPacketReceivedEvent{
          0, event.data.data(), event.data.size()});
    }
  }
}

void NetworkClient::send(const std::string& message) {
  if (!transport || !transport->isConnected()) return;
  transport->send(reinterpret_cast<const uint8_t*>(message.c_str()),
                  message.length() + 1, true);
}

void NetworkClient::send(const std::vector<uint8_t>& data) {
  if (!transport || !transport->isConnected()) return;
  transport->send(data.data(), data.size(), true);
}

bool NetworkClient::awaitMapInfo(int timeoutMs, std::string& path,
                                 uint8_t& mode) {
  if (!transport || !transport->isConnected()) return false;
  const auto until =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  while (std::chrono::steady_clock::now() < until) {
    TransportEvent event;
    while (transport->poll(event)) {
      if (event.type != TransportEventType::RECEIVE || event.data.empty()) {
        continue;
      }
      if (event.data[0] == static_cast<uint8_t>(PacketType::MapInfo)) {
        const MapInfoPacket info =
            deserializeMapInfo(event.data.data(), event.data.size());
        path = info.path;
        mode = info.mode;
        return true;
      }
      held.push_back(std::move(event.data));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return false;
}
