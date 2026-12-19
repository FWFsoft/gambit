#pragma once

// Admin mode: a local switch for the team (Noah, Matt) to start a hosted run
// with fewer than four humans, CPU heroes in the empty roles. On with
// `admin=true` in settings.ini or `--admin` on the client; off by default and
// never shown to testers (no control for it in the game).
//
// This is a convenience, not security: the client only tells the server "I am
// an admin" in the Start message (PlayerReadyPacket::admin), and the server
// believes it. Everyone on a run already has the same build.
namespace AdminMode {

inline bool& flag() {
  static bool on = false;
  return on;
}
inline bool enabled() { return flag(); }
// Turning it on is all anything does; there is no way to turn it off again
// in a running client.
inline void enable() { flag() = true; }

}  // namespace AdminMode
