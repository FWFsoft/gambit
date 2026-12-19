#pragma once

#include <cstdint>

// What Direct's "is the host there?" check (DirectJoin) sends as ENet's
// connect data. ENetServerTransport answers the handshake and never reports
// such a connection, so a check is not a player: it takes no seat and no
// host role. Everyone else connects with 0.
constexpr uint32_t PROBE_HELLO = 0x50524F42;  // "PROB"
