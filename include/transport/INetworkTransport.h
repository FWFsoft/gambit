#pragma once

#include <cstdint>
#include <string>

#include "transport/TransportEvent.h"

class INetworkTransport {
 public:
  virtual ~INetworkTransport() = default;

  virtual bool connect(const std::string& host, uint16_t port) = 0;
  virtual void disconnect() = 0;
  virtual void send(const uint8_t* data, size_t length,
                    bool reliable = true) = 0;
  virtual bool poll(TransportEvent& event) = 0;
  virtual bool isConnected() const = 0;
  // How long connect() may wait for the server, in ms. A reconnect inside
  // a running client uses a short wait so the window does not freeze.
  virtual void setConnectTimeout(int /*ms*/) {}

  // Connect without waiting: beginConnect starts it (false: it failed at
  // once), and connectStatus is asked every frame until it is not Pending.
  // The defaults connect in one blocking call.
  enum class ConnectStatus { Pending, Connected, Failed };
  virtual bool beginConnect(const std::string& host, uint16_t port) {
    return connect(host, port);
  }
  virtual ConnectStatus connectStatus() {
    return isConnected() ? ConnectStatus::Connected : ConnectStatus::Failed;
  }
};
