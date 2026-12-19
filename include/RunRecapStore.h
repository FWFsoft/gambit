#pragma once

#include <optional>

#include "NetworkProtocol.h"

// The client's own copy of the run recap (docs/design/DECISIONS.md, "Run
// recap"). The server sends it once when the run is won; the client keeps it
// here, so the recap still shows after the server has gone back to its
// lobby (the press on the title sends AbandonMatch, and the others may start
// a new run meanwhile). Header-only, so the input rules can be tested with
// no client around.
namespace RunRecap {

struct Store {
  std::optional<RunRecapPacket> packet;  // the last recap heard, until shown
  bool endingTitle = false;              // the title on screen is the ending's
  // The run last shown: the server's epoch (random per server process) with
  // its run number, which restarts with every process. Compared together, a
  // run on another host, or on this one after a restart, is a new run.
  uint32_t shownEpoch = 0;
  uint16_t shownRun = 0;
  bool hasShown = false;
};

inline Store& store() {
  static Store s;
  return s;
}

inline void reset() { store() = Store{}; }

// The connection was lost or made again, or the match was left: a recap not
// yet shown is dropped (a server at its ending sends it again to a client
// that comes back; a server that has moved on does not). What was shown stays
// shown, so hearing the same recap again does not show it twice.
inline void connectionChanged() { store().packet.reset(); }

// A recap arrived (or arrived again: a rejoin hears it a second time). The
// one already shown is not shown twice.
inline void received(const RunRecapPacket& packet) {
  Store& s = store();
  if (s.hasShown && s.shownEpoch == packet.epoch && s.shownRun == packet.run) {
    return;
  }
  s.packet = packet;
}

// A press on the ending's title goes to the recap, if this client has one.
inline bool recapNext() {
  const Store& s = store();
  return s.endingTitle && s.packet.has_value();
}

// The recap screen was left: it has been shown.
inline void shown() {
  Store& s = store();
  if (s.packet) {
    s.shownEpoch = s.packet->epoch;
    s.shownRun = s.packet->run;
    s.hasShown = true;
  }
  s.packet.reset();
}

}  // namespace RunRecap
