#pragma once

#include <cstdint>
#include <string>

#include "transport/PasswordAuth.h"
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
  // Answer the server without handing anything to the game: what arrives
  // waits for the next poll(). For long work that cannot return to the game
  // loop (loading art), or the server hears nothing and drops the client.
  virtual void keepAlive() {}
  // How long connect() may wait for the server, in ms. A reconnect inside
  // a running client uses a short wait so the window does not freeze.
  virtual void setConnectTimeout(int /*ms*/) {}

  // Connect without waiting: beginConnect starts it (false: it failed at
  // once), and connectStatus is asked every frame until it is not Pending.
  // The defaults connect in one blocking call.
  enum class ConnectStatus { Pending, Connected, Failed };
  // The password for a host that has one (PasswordAuth.h), kept for every
  // connect after this, so a reconnect does not ask again.
  virtual void setPassword(const std::string& /*password*/) {}
  // Why the server turned this connection away, if it did: it needs a
  // password and none was set, the one set is wrong, or too many tries.
  virtual PasswordAuth::Problem authProblem() const {
    return PasswordAuth::Problem::None;
  }
  virtual bool beginConnect(const std::string& host, uint16_t port) {
    return connect(host, port);
  }
  virtual ConnectStatus connectStatus() {
    return isConnected() ? ConnectStatus::Connected : ConnectStatus::Failed;
  }
};
