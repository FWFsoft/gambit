#pragma once

// The modes the home screen's Play can start and what each one does. No
// window needed, so it is tested (tests/test_lobby_screen.cpp).

#include <string>
#include <vector>

#include "HomeScreen.h"
#include "Text.h"

namespace LobbyScreen {

enum class Mode { Training, Tutorial, Direct, QuickPlay, Ranked };

struct ModeInfo {
  Mode mode;
  Text::Id label;
  Text::Id hint;
  bool live;  // false: shown locked, "coming later"
};

// The tutorial card flips this and adds its start to modeAction below.
// Until then the tile is locked and says so: there is no tutorial to start.
constexpr bool tutorialReady = false;

// Quick play and Ranked are always listed, locked (matchmaking is not built).
inline std::vector<ModeInfo> modes() {
  return {
      {Mode::Training, Text::Id::LobbyTraining, Text::Id::LobbyTrainingHint,
       true},
      {Mode::Tutorial, Text::Id::LobbyTutorial, Text::Id::LobbyTutorialHint,
       tutorialReady},
      {Mode::Direct, Text::Id::LobbyDirect, Text::Id::LobbyDirectHint, true},
      {Mode::QuickPlay, Text::Id::LobbyQuickPlay, Text::Id::LobbyLaterHint,
       false},
      {Mode::Ranked, Text::Id::LobbyRanked, Text::Id::LobbyLaterHint, false},
  };
}

inline bool isLive(Mode mode) {
  for (const ModeInfo& m : modes()) {
    if (m.mode == mode) return m.live;
  }
  return false;
}

// What activating a mode does.
enum class Action {
  None,              // locked: nothing happens
  RelaunchTraining,  // start `--embedded --training` and close this window
  GoToHeroSelect,    // go on to hero select in this process
  NoAddress,         // Direct with no host address saved: say where to set it
  JoinHost,          // Direct: try the saved host, and join it if it answers
  Joining,           // Direct while an attempt is out: nothing new, say so
  LinkLost,          // Direct while the link is down and retrying: say so
  RetryLink,         // Direct after the link gave up: try again, say so
};

// The client's link to its server (ClientReconnect::Phase, without the
// dependency). Always Online for a client with no network link.
enum class Link { Online, Retrying, GaveUp };

// Training runs on a server inside the client process (--embedded
// --training); a client that is not already that starts one, as Solo does.
//
// Direct has three ways in, by what this client already is:
//  - Talking to a server over the network (started with --connect, or a
//    server answered at startup): it is connected, so go on to hero select.
//    --connect wins over the saved address for that launch.
//  - Running its own in-process server (no flags, no server found), with a
//    host address saved in Settings: try that host without freezing the
//    window (DirectJoin). If it answers, a new client joins it
//    (directArguments) and this window closes. `joining`: an attempt is
//    already out, so a second press does nothing.
//  - Running its own server and no address saved: say where to set it.
inline Action modeAction(Mode mode, bool embeddedServer, bool trainingMode,
                         Link link = Link::Online, bool hostSaved = false,
                         bool joining = false) {
  if (!isLive(mode)) return Action::None;
  switch (mode) {
    case Mode::Training:
      return embeddedServer && trainingMode ? Action::GoToHeroSelect
                                            : Action::RelaunchTraining;
    case Mode::Direct:
      if (embeddedServer) {
        if (joining) return Action::Joining;
        return hostSaved ? Action::JoinHost : Action::NoAddress;
      }
      if (link == Link::Retrying) return Action::LinkLost;
      if (link == Link::GaveUp) return Action::RetryLink;
      return Action::GoToHeroSelect;
    default:
      return Action::None;
  }
}

// The arguments of the new client for Training. --start-at-heroes skips the
// title, home screen and lobby: the player already chose.
inline std::vector<std::string> trainingArguments() {
  return {"--embedded", "--training", "--start-playing"};
}

// And for a hero's tutorial (HeroTutorial.h): Training's room, with lessons.
inline std::vector<std::string> tutorialArguments() {
  return {"--embedded", "--hero-tutorial", "--start-playing"};
}

// The arguments of the new client for Direct: --direct joins that host (like
// --connect) but, if the host has vanished since it answered, falls back to
// the home screen and its lobby with a note instead of exiting.
inline std::vector<std::string> directArguments(const std::string& address) {
  return {"--direct", address, "--start-at-heroes"};
}

// No player name exists in the game yet (no accounts, no setting): your
// seat says "You". A name setting would be read here.
inline std::string playerName() { return Text::get(Text::Id::LobbyYou); }

}  // namespace LobbyScreen
