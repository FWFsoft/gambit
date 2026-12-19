#pragma once

// What a client's lobby shows about starting the run (UISystem hero select,
// ArenaView::drawLobby). The server decides who may start
// (MatchDirector::onReady); this only says what to draw, from what the
// server sent (MatchStatePacket::crewNeeded, hostId) and the local admin
// switch (AdminMode.h).
namespace LobbyStart {

struct View {
  // Stay on hero select after locking in, with the crew row (two or more
  // people, or a hosted run that waits for four).
  bool coop = false;
  // This client gets a Start button.
  bool canStart = false;
  // No Start: show how many players the run is still waiting for.
  bool waitingForCrew = false;
  // The screen may say CPU heroes fill empty roles.
  bool mentionCpu = true;
};

// crewNeeded: MatchStatePacket::crewNeeded (0 = not a hosted run).
// humans: people in the lobby. iAmHost: this client is MatchStatePacket::hostId.
inline View view(int crewNeeded, bool admin, int humans, bool iAmHost) {
  View v;
  const bool hosted = crewNeeded > 0;
  v.coop = humans >= 2 || hosted;
  if (hosted) {
    // Only an admin client may start early, host or not; testers see how
    // many players are still needed and hear nothing about CPU heroes.
    v.canStart = admin;
    v.waitingForCrew = !admin;
    v.mentionCpu = admin;
  } else {
    v.canStart = v.coop && iAmHost;
  }
  return v;
}

}  // namespace LobbyStart
