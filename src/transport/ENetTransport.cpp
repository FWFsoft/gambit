#include "transport/ENetTransport.h"

#include <chrono>

#include "Logger.h"

ENetTransport::ENetTransport()
    : client(nullptr), peer(nullptr), connected(false) {}

ENetTransport::~ENetTransport() {
  if (client) {
    enet_host_destroy(client);
    enet_deinitialize();
  }
}

namespace {
int64_t nowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
}  // namespace

// Starts a connection: a host and a peer, nothing waited for.
bool ENetTransport::open(const std::string& host, uint16_t port) {
  // A reconnect starts from nothing: drop the host of the lost connection.
  if (client) {
    enet_host_destroy(client);
    client = nullptr;
    peer = nullptr;
    connected = false;
    connecting = false;
    enet_deinitialize();
  }
  if (enet_initialize() != 0) {
    Logger::error("An error occurred while initializing ENet.");
    return false;
  }

  client = enet_host_create(nullptr, 1, 2, 0, 0);
  if (!client) {
    Logger::error(
        "An error occurred while trying to create an ENet client host.");
    enet_deinitialize();
    return false;
  }

  ENetAddress address;
  // An unknown name is a failed try, not an uninitialised address.
  if (enet_address_set_host(&address, host.c_str()) != 0) {
    Logger::error("Could not find the host " + host);
    return false;
  }
  address.port = port;

  peer = enet_host_connect(client, &address, 2, 0);
  if (!peer) {
    Logger::error("No available peers for initiating an ENet connection.");
    return false;
  }
  return true;
}

bool ENetTransport::connect(const std::string& host, uint16_t port) {
  if (!open(host, port)) return false;

  ENetEvent event;
  if (enet_host_service(client, &event, connectTimeoutMs) > 0 &&
      event.type == ENET_EVENT_TYPE_CONNECT) {
    Logger::info("Connected to " + host + ":" + std::to_string(port));
    connected = true;
    return true;
  } else {
    Logger::error("Connection to " + host + ":" + std::to_string(port) +
                  " failed.");
    enet_peer_reset(peer);
    return false;
  }
}

bool ENetTransport::beginConnect(const std::string& host, uint16_t port) {
  if (!open(host, port)) return false;
  connecting = true;
  connectStartMs = nowMs();
  return true;
}

INetworkTransport::ConnectStatus ENetTransport::connectStatus() {
  if (connected) return ConnectStatus::Connected;
  if (!connecting || !client) return ConnectStatus::Failed;
  ENetEvent event;
  while (enet_host_service(client, &event, 0) > 0) {
    if (event.type == ENET_EVENT_TYPE_CONNECT) {
      connecting = false;
      connected = true;
      return ConnectStatus::Connected;
    }
    if (event.type == ENET_EVENT_TYPE_RECEIVE) {
      enet_packet_destroy(event.packet);
    } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
      connecting = false;
      return ConnectStatus::Failed;
    }
  }
  if (nowMs() - connectStartMs >= connectTimeoutMs) {
    Logger::info("Reconnect: no answer from the server.");
    enet_peer_reset(peer);
    connecting = false;
    return ConnectStatus::Failed;
  }
  return ConnectStatus::Pending;
}

void ENetTransport::disconnect() {
  if (connected && peer) {
    enet_peer_disconnect(peer, 0);

    ENetEvent event;
    while (enet_host_service(client, &event, 3000) > 0) {
      if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
        Logger::info("Disconnected from server.");
        connected = false;
        break;
      }
    }

    if (connected) {
      enet_peer_reset(peer);
      connected = false;
    }
  }
}

void ENetTransport::send(const uint8_t* data, size_t length, bool reliable) {
  if (!connected) return;

  ENetPacket* packet = enet_packet_create(
      data, length, reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
  enet_peer_send(peer, 0, packet);
  enet_host_flush(client);
}

bool ENetTransport::poll(TransportEvent& event) {
  if (!client) return false;

  ENetEvent enetEvent;
  if (enet_host_service(client, &enetEvent, 0) > 0) {
    if (enetEvent.type == ENET_EVENT_TYPE_RECEIVE) {
      event.type = TransportEventType::RECEIVE;
      event.data.assign(enetEvent.packet->data,
                        enetEvent.packet->data + enetEvent.packet->dataLength);
      enet_packet_destroy(enetEvent.packet);
      return true;
    }
    if (enetEvent.type == ENET_EVENT_TYPE_DISCONNECT) {
      // The server went away (or timed us out): say so, so the client can
      // try to come back.
      Logger::info("Connection to the server lost.");
      connected = false;
      event.type = TransportEventType::DISCONNECT;
      event.data.clear();
      return true;
    }
  }

  return false;
}

bool ENetTransport::isConnected() const { return connected; }

void ENetTransport::keepAlive() {
  if (!client || !connected) return;
  // No event: ENet sends, receives and acknowledges, and keeps what came in
  // (a disconnect too) for the next poll().
  enet_host_service(client, nullptr, 0);
}
