#include "transport/ENetServerTransport.h"

#include <chrono>
#include <cstdint>
#include <cstring>

#include "Logger.h"
#include "transport/ProbeHello.h"

namespace {
int64_t nowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
// The most one packet may be, accepted or not. ENet would otherwise buffer
// up to 32 MB of fragments from a connection that has not given a password.
constexpr size_t MAX_PACKET = 1 << 20;
constexpr int MAX_PENDING_PER_ADDRESS = 4;
constexpr int MAX_JUNK = 8;
}  // namespace

ENetServerTransport::ENetServerTransport()
    : server(nullptr), nextClientId(1) {}

ENetServerTransport::~ENetServerTransport() {
  if (server != nullptr) {
    enet_host_destroy(server);
    server = nullptr;
  }
  enet_deinitialize();
}

bool ENetServerTransport::initialize(const std::string& address,
                                     uint16_t port) {
  if (enet_initialize() != 0) {
    Logger::error("Failed to initialize ENet");
    return false;
  }

  ENetAddress addr;
  enet_address_set_host(&addr, address.c_str());
  addr.port = port;

  server = enet_host_create(&addr, 32, 2, 0, 0);
  if (server == nullptr) {
    Logger::error("Failed to create ENet server host on " + address + ":" +
                   std::to_string(port));
    enet_deinitialize();
    return false;
  }

  server->maximumPacketSize = MAX_PACKET;
  Logger::info("ENet server transport initialized on " + address + ":" +
               std::to_string(port));
  return true;
}

bool ENetServerTransport::setPassword(const std::string& password) {
  if (!PasswordAuth::init() || password.empty()) return false;
  PasswordAuth::randomBytes(salt_, sizeof(salt_));
  if (!PasswordAuth::deriveKey(password, salt_, key_)) return false;
  locked_ = true;
  return true;
}

uint32_t ENetServerTransport::accept(ENetPeer* peer) {
  const uint32_t clientId = nextClientId++;
  clientPeers[clientId] = peer;
  peer->data = (void*)(uintptr_t)clientId;
  Logger::info("Client " + std::to_string(clientId) + " connected");
  return clientId;
}

void ENetServerTransport::sendTo(ENetPeer* peer,
                                 const std::vector<uint8_t>& bytes) {
  enet_peer_send(peer, 0,
                 enet_packet_create(bytes.data(), bytes.size(),
                                    ENET_PACKET_FLAG_RELIABLE));
  enet_host_flush(server);
}

void ENetServerTransport::beginChallenge(ENetPeer* peer, bool probe,
                                         int64_t now) {
  const uint32_t address = peer->address.host;
  int sameAddress = 0;
  for (const auto& entry : pending_) {
    if (entry.first->address.host == address) sameAddress++;
  }
  if (limiter_.blocked(address, now) || sameAddress >= MAX_PENDING_PER_ADDRESS) {
    sendTo(peer, PasswordAuth::makeRefused(PasswordAuth::Refusal::TooManyTries));
    enet_peer_disconnect_later(peer, 0);
    return;
  }
  Pending p;
  std::memcpy(p.challenge.salt, salt_, sizeof(salt_));
  PasswordAuth::randomBytes(p.challenge.nonce, sizeof(p.challenge.nonce));
  p.deadline = now + authTimeoutMs_;
  p.probe = probe;
  pending_[peer] = p;
  sendTo(peer, PasswordAuth::makeChallenge(p.challenge));
}

// A packet from a connection that has not been accepted. True when this
// answer was right and the connection is a real client (not a probe).
bool ENetServerTransport::answered(ENetPeer* peer, const ENetPacket* packet,
                                   int64_t now) {
  const auto it = pending_.find(peer);
  if (it == pending_.end()) return false;  // refused, or an open server's probe
  Pending& p = it->second;
  if (packet->dataLength != PasswordAuth::RESPONSE_SIZE ||
      packet->data[0] != PasswordAuth::RESPONSE) {
    // Anything but the answer is ignored; a connection that keeps sending
    // other things is cut off.
    if (++p.junk >= MAX_JUNK) {
      pending_.erase(it);
      enet_peer_disconnect_now(peer, 0);
    }
    return false;
  }
  const Pending taken = p;  // the nonce is spent whatever the answer
  pending_.erase(it);
  const uint32_t address = peer->address.host;
  if (!PasswordAuth::verify(key_, taken.challenge, packet->data + 1)) {
    limiter_.failed(address, now);
    Logger::info("A connection gave a wrong password");
    sendTo(peer,
           PasswordAuth::makeRefused(PasswordAuth::Refusal::WrongPassword));
    enet_peer_disconnect_later(peer, 0);
    return false;
  }
  limiter_.succeeded(address);
  sendTo(peer, {PasswordAuth::OK});
  if (taken.probe) {
    enet_peer_disconnect_later(peer, 0);
    return false;
  }
  return true;
}

void ENetServerTransport::dropExpired(int64_t now) {
  for (auto it = pending_.begin(); it != pending_.end();) {
    if (now >= it->second.deadline) {
      Logger::info("A connection never answered the password: dropped");
      enet_peer_disconnect_now(it->first, 0);
      it = pending_.erase(it);
    } else {
      ++it;
    }
  }
}

bool ENetServerTransport::poll(TransportEvent& event) {
  ENetEvent enetEvent;
  const int64_t now = nowMs();
  dropExpired(now);
  // A connection is reported only once it is a client. Probes
  // (ProbeHello.h) are answered by ENet and never reported; on a locked
  // server nothing is reported before the password is accepted. Both have
  // no client id (peer->data null), and no client has id 0.
  while (true) {
    if (enet_host_service(server, &enetEvent, 0) <= 0) return false;
    ENetPeer* peer = enetEvent.peer;
    switch (enetEvent.type) {
      case ENET_EVENT_TYPE_CONNECT: {
        const bool probe = enetEvent.data == PROBE_HELLO;
        peer->data = nullptr;
        if (locked_) {
          beginChallenge(peer, probe, now);
        } else if (probe) {
          sendTo(peer, {PasswordAuth::OPEN});
        } else {
          event.type = TransportEventType::CONNECT;
          event.clientId = accept(peer);
          event.data.clear();
          return true;
        }
        continue;
      }
      case ENET_EVENT_TYPE_RECEIVE: {
        if (peer->data != nullptr) {
          event.type = TransportEventType::RECEIVE;
          event.clientId = (uint32_t)(uintptr_t)peer->data;
          event.data.assign(enetEvent.packet->data,
                            enetEvent.packet->data +
                                enetEvent.packet->dataLength);
          enet_packet_destroy(enetEvent.packet);
          return true;
        }
        const bool in = answered(peer, enetEvent.packet, now);
        enet_packet_destroy(enetEvent.packet);
        if (in) {
          event.type = TransportEventType::CONNECT;
          event.clientId = accept(peer);
          event.data.clear();
          return true;
        }
        continue;
      }
      case ENET_EVENT_TYPE_DISCONNECT: {
        if (peer->data == nullptr) {
          pending_.erase(peer);
          continue;
        }
        const uint32_t clientId = (uint32_t)(uintptr_t)peer->data;
        event.type = TransportEventType::DISCONNECT;
        event.clientId = clientId;
        event.data.clear();
        clientPeers.erase(clientId);
        peer->data = nullptr;
        Logger::info("Client " + std::to_string(clientId) + " disconnected");
        return true;
      }
      default:
        continue;
    }
  }
}

void ENetServerTransport::send(uint32_t clientId, const uint8_t* data,
                               size_t length) {
  auto it = clientPeers.find(clientId);
  if (it == clientPeers.end()) {
    Logger::error("Cannot send to unknown client " +
                   std::to_string(clientId));
    return;
  }

  ENetPacket* packet =
      enet_packet_create(data, length, ENET_PACKET_FLAG_RELIABLE);
  enet_peer_send(it->second, 0, packet);
  enet_host_flush(server);
}

void ENetServerTransport::broadcast(const uint8_t* data, size_t length) {
  // To accepted clients only: enet_host_broadcast would also reach a
  // connection that is still answering the password.
  ENetPacket* packet =
      enet_packet_create(data, length, ENET_PACKET_FLAG_RELIABLE);
  for (const auto& entry : clientPeers) {
    enet_peer_send(entry.second, 0, packet);
  }
  if (packet->referenceCount == 0) enet_packet_destroy(packet);
  enet_host_flush(server);
}

void ENetServerTransport::stop() {
  if (server != nullptr) {
    enet_host_destroy(server);
    server = nullptr;
  }
  Logger::info("ENet server transport stopped");
}
