// The modes Play can start, their locks and what each one does
// (include/LobbyScreen.h).
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <iostream>

#include "LobbyScreen.h"
#include "Text.h"

using namespace LobbyScreen;

namespace {

const ModeInfo& find(const std::vector<ModeInfo>& m, Mode mode) {
  return *std::find_if(m.begin(), m.end(),
                       [&](const ModeInfo& i) { return i.mode == mode; });
}

void testModeList() {
  const auto m = modes();
  assert(m.size() == 5);
  // Order: what the arrow keys and a pad walk.
  assert(m[0].mode == Mode::Training);
  assert(m[1].mode == Mode::Tutorial);
  assert(m[2].mode == Mode::Direct);
  assert(m[3].mode == Mode::QuickPlay);
  assert(m[4].mode == Mode::Ranked);
  assert(find(m, Mode::Training).live);
  assert(find(m, Mode::Direct).live);
  // Quick play and Ranked: always locked. Tutorial: locked until it exists.
  assert(!find(m, Mode::QuickPlay).live);
  assert(!find(m, Mode::Ranked).live);
  assert(find(m, Mode::Tutorial).live == tutorialReady);
  assert(!tutorialReady);
  for (const ModeInfo& i : m) {
    assert(*Text::cstr(i.label) != '\0');
    assert(*Text::cstr(i.hint) != '\0');
  }
}

void testActions() {
  // Locked modes do nothing, whatever the client is.
  for (Mode locked : {Mode::QuickPlay, Mode::Ranked, Mode::Tutorial}) {
    for (bool embedded : {false, true}) {
      for (bool training : {false, true}) {
        assert(modeAction(locked, embedded, training) == Action::None);
      }
    }
  }
  // Training: only a client already running it in-process goes straight on;
  // everyone else starts a new client that does.
  assert(modeAction(Mode::Training, true, true) == Action::GoToHeroSelect);
  assert(modeAction(Mode::Training, true, false) == Action::RelaunchTraining);
  assert(modeAction(Mode::Training, false, true) == Action::RelaunchTraining);
  assert(modeAction(Mode::Training, false, false) == Action::RelaunchTraining);
  // Direct: hero select when talking to a server (--connect wins over the
  // saved address, saved or not); with only an in-process server, the saved
  // host is tried, and with none saved the lobby says where to set it.
  assert(modeAction(Mode::Direct, false, false) == Action::GoToHeroSelect);
  assert(modeAction(Mode::Direct, false, true) == Action::GoToHeroSelect);
  assert(modeAction(Mode::Direct, false, false, Link::Online, true) ==
         Action::GoToHeroSelect);
  assert(modeAction(Mode::Direct, true, false) == Action::NoAddress);
  assert(modeAction(Mode::Direct, true, false, Link::Online, false) ==
         Action::NoAddress);
  assert(modeAction(Mode::Direct, true, false, Link::Online, true) ==
         Action::JoinHost);
  // An attempt already out: pressing again does not start a second one.
  assert(modeAction(Mode::Direct, true, false, Link::Online, true, true) ==
         Action::Joining);
  // After a failed try the player can pick Direct again (nothing is stuck).
  assert(modeAction(Mode::Direct, true, false, Link::Online, true, false) ==
         Action::JoinHost);
  // A joining flag means nothing to a client that is already connected.
  assert(modeAction(Mode::Direct, false, false, Link::Online, true, true) ==
         Action::GoToHeroSelect);

  // The link: Direct only goes on while it is up.
  assert(modeAction(Mode::Direct, false, false, Link::Online) ==
         Action::GoToHeroSelect);
  assert(modeAction(Mode::Direct, false, false, Link::Retrying) ==
         Action::LinkLost);
  assert(modeAction(Mode::Direct, false, false, Link::GaveUp) ==
         Action::RetryLink);
  // ...and works again once it returns.
  assert(modeAction(Mode::Direct, false, false, Link::Online) ==
         Action::GoToHeroSelect);
  // An in-process server has no link to lose.
  assert(modeAction(Mode::Direct, true, false, Link::Retrying) ==
         Action::NoAddress);
  assert(modeAction(Mode::Direct, true, false, Link::GaveUp, true) ==
         Action::JoinHost);
  // Training and the locked modes ignore the link.
  assert(modeAction(Mode::Training, false, false, Link::Retrying) ==
         Action::RelaunchTraining);
  assert(modeAction(Mode::Ranked, false, false, Link::Retrying) ==
         Action::None);
  // The no-address text says where to fix it, and does not tell anyone to
  // restart: Direct tries again as often as it is picked.
  const std::string noAddress = Text::get(Text::Id::LobbyNoAddress);
  assert(noAddress.find("Settings") != std::string::npos);
  assert(noAddress.find("restart") == std::string::npos);

  // The relaunch for Direct carries the address and goes to hero select.
  const auto direct = directArguments("my-host:1235");
  assert(direct.size() == 3 && direct[0] == "--direct" &&
         direct[1] == "my-host:1235" && direct[2] == "--start-at-heroes");

  const auto args = trainingArguments();
  auto hasArg = [&](const char* a) {
    return std::find(args.begin(), args.end(), a) != args.end();
  };
  assert(hasArg("--embedded") && hasArg("--training") &&
         hasArg("--start-playing"));
  const auto lessons = tutorialArguments();
  assert(std::find(lessons.begin(), lessons.end(), "--hero-tutorial") !=
         lessons.end());
  // Training needs no server or network.
  assert(!hasArg("--connect"));
}

void testPlayerName() {
  // No player name exists in the game yet: a plain default.
  assert(!playerName().empty());
}

}  // namespace

int main() {
  testModeList();
  testActions();
  testPlayerName();
  std::cout << "LobbyScreen tests passed\n";
  return 0;
}
