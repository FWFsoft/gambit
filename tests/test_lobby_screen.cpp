// The lobby's mode list, locks, what each mode does, the player boxes and
// keyboard / pad navigation (include/LobbyScreen.h), with a bare ImGui
// context and no window.
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <iostream>

#include <imgui.h>

#include "HomeTiles.h"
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
         hasArg("--start-at-heroes"));
  // Training needs no server or network.
  assert(!hasArg("--connect"));
}

void testStartingMode() {
  assert(startingMode(false) == Mode::Direct);  // a host answered
  assert(startingMode(true) == Mode::Training);
  assert(startingMode(true, true) == Mode::Direct);  // an address is saved
  assert(startingMode(false, true) == Mode::Direct);
  assert(isLive(startingMode(true)) && isLive(startingMode(false)));
}

void testBrowser() {
  HomeScreen::Platform desktop, browser;
  browser.browser = true;
  assert(playOpensLobby(desktop));
  assert(!playOpensLobby(browser));  // the dungeon, straight to hero select
}

void testSlots() {
  // Alone: you, then three empty boxes.
  auto s = slots("You", {}, Mode::Direct);
  assert(s.size() == 4);
  assert(s[0].you && s[0].name == "You");
  for (int i = 1; i < 4; i++) {
    assert(!s[i].you && s[i].name.empty() && !s[i].unused);
  }
  // Others on the server fill the next boxes; extras are dropped.
  s = slots("You", {"Player 7", "Player 9"}, Mode::Direct);
  assert(s[1].name == "Player 7" && s[2].name == "Player 9" &&
         s[3].name.empty());
  s = slots("You", {"a", "b", "c", "d"}, Mode::Direct);
  assert(s[3].name == "c");
  // Training is one player: the other boxes are marked unused.
  s = slots("You", {"Player 7"}, Mode::Training);
  assert(!s[0].unused && s[0].name == "You");
  for (int i = 1; i < 4; i++) assert(s[i].unused && s[i].name.empty());
  assert(maxPlayers(Mode::Training) == 1 && maxPlayers(Mode::Tutorial) == 1);
  assert(maxPlayers(Mode::Direct) == 4);
}

void testPlayerName() {
  // No player name exists in the game yet: a plain default.
  assert(!playerName().empty());
}

// ---- Navigation, with a bare ImGui context (no window, no backend) ----

struct Harness {
  ImGuiContext* ctx;
  std::vector<ModeInfo> list = modes();
  std::optional<Mode> focusNext;
  int focusFrames = 0;
  HomeScreen::LobbyModesResult last;

  Harness() {
    ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 720);
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard |
                      ImGuiConfigFlags_NavEnableGamepad;
    unsigned char* px;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
  }
  ~Harness() { ImGui::DestroyContext(ctx); }

  void requestFocus(Mode m) {
    focusNext = m;
    focusFrames = 1;
  }
  void frame() {
    ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(40, 300));
    ImGui::SetNextWindowSize(ImVec2(1200, 200));
    ImGui::Begin("modes", nullptr, ImGuiWindowFlags_NoTitleBar);
    last = HomeScreen::drawModeTiles(list, 200, 150, 12, 1.0f, focusNext);
    if (focusFrames > 0 && --focusFrames == 0) focusNext.reset();
    ImGui::End();
    ImGui::Render();
  }
  void frames(int n) {
    for (int i = 0; i < n; i++) frame();
  }
  void press(ImGuiKey key) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(key, true);
    frames(3);
    io.AddKeyEvent(key, false);
    frames(3);
  }
  // Hold a key down and report what was activated.
  std::optional<Mode> activate(ImGuiKey key) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(key, true);
    std::optional<Mode> got;
    for (int i = 0; i < 4; i++) {
      frame();
      if (last.activated) got = last.activated;
    }
    io.AddKeyEvent(key, false);
    frames(3);
    return got;
  }
};

void testStartingFocusAndWalk() {
  Harness h;
  h.requestFocus(Mode::Direct);
  h.frames(4);
  // A visible starting focus.
  assert(h.last.focused && *h.last.focused == Mode::Direct);
  // Right of Direct is locked: focus stays.
  h.press(ImGuiKey_RightArrow);
  assert(*h.last.focused == Mode::Direct);
  // Left of Direct is the locked Tutorial: skipped, lands on Training.
  h.press(ImGuiKey_LeftArrow);
  assert(h.last.focused && *h.last.focused == Mode::Training);
  h.press(ImGuiKey_RightArrow);
  assert(*h.last.focused == Mode::Direct);
}

void testActivation() {
  Harness h;
  h.requestFocus(Mode::Training);
  h.frames(4);
  assert(*h.last.focused == Mode::Training);
  auto got = h.activate(ImGuiKey_Enter);
  assert(got && *got == Mode::Training);

  // A pad: D-pad walks, A activates.
  Harness p;
  p.requestFocus(Mode::Training);
  p.frames(4);
  p.press(ImGuiKey_GamepadDpadRight);
  assert(*p.last.focused == Mode::Direct);
  got = p.activate(ImGuiKey_GamepadFaceDown);
  assert(got && *got == Mode::Direct);
}

void testFocusReturns() {
  // Coming back from hero select: focus goes to the mode that was chosen.
  Harness h;
  h.requestFocus(Mode::Training);
  h.frames(4);
  h.requestFocus(Mode::Direct);
  h.frames(3);
  assert(*h.last.focused == Mode::Direct);
}

void testLockedInert() {
  Harness h;
  h.frames(3);
  assert(!h.last.activated);
  // Locked modes never take focus.
  for (int i = 0; i < 6; i++) {
    h.press(ImGuiKey_RightArrow);
    assert(!h.last.focused ||
           (*h.last.focused != Mode::QuickPlay &&
            *h.last.focused != Mode::Ranked &&
            *h.last.focused != Mode::Tutorial));
  }
}

}  // namespace

int main() {
  testModeList();
  testActions();
  testStartingMode();
  testBrowser();
  testSlots();
  testPlayerName();
  testStartingFocusAndWalk();
  testActivation();
  testFocusReturns();
  testLockedInert();
  std::cout << "LobbyScreen tests passed\n";
  return 0;
}
