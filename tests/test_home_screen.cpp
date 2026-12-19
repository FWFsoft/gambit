// The home screen's tile list and Solo with AI decision (include/HomeScreen.h):
// logic that needs no window.
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <iostream>

#include <imgui.h>

#include "HomeScreen.h"
#include "HomeTiles.h"
#include "Text.h"

using namespace HomeScreen;

namespace {

bool has(const std::vector<TileInfo>& t, Tile tile) {
  return std::any_of(t.begin(), t.end(),
                     [&](const TileInfo& i) { return i.tile == tile; });
}

const TileInfo& find(const std::vector<TileInfo>& t, Tile tile) {
  return *std::find_if(t.begin(), t.end(),
                       [&](const TileInfo& i) { return i.tile == tile; });
}

void testDesktopTiles() {
  Platform desktop;
  const auto t = tiles(desktop);
  assert(t.size() == 5);
  // Order: what the arrow keys and a pad walk.
  assert(t[0].tile == Tile::Play);
  assert(t[1].tile == Tile::Solo);
  assert(t[2].tile == Tile::Heroes);
  assert(t[3].tile == Tile::Settings);
  assert(t[4].tile == Tile::Shop);
  // Only the Shop is locked.
  for (const TileInfo& i : t) assert(i.live == (i.tile != Tile::Shop));
  assert(hasQuit(desktop));
}

void testBrowserTiles() {
  Platform browser;
  browser.browser = true;
  const auto t = tiles(browser);
  // Solo needs a second process: hidden. Everything else stays.
  assert(!has(t, Tile::Solo));
  assert(has(t, Tile::Play) && has(t, Tile::Heroes) && has(t, Tile::Settings));
  assert(!find(t, Tile::Shop).live);
  // A tab cannot close itself.
  assert(!hasQuit(browser));
}

void testTextExists() {
  Platform desktop;
  for (const TileInfo& i : tiles(desktop)) {
    assert(*Text::cstr(i.label) != '\0');
    assert(*Text::cstr(i.hint) != '\0');
  }
}

void testSoloAction() {
  // Only a client already running Instance 0 in-process goes straight on.
  assert(soloAction(true, true) == SoloAction::GoToHeroSelect);
  assert(soloAction(true, false) == SoloAction::RelaunchSolo);
  assert(soloAction(false, true) == SoloAction::RelaunchSolo);
  assert(soloAction(false, false) == SoloAction::RelaunchSolo);

  const auto args = soloArguments();
  auto hasArg = [&](const char* a) {
    return std::find(args.begin(), args.end(), a) != args.end();
  };
  assert(hasArg("--embedded") && hasArg("--instance") &&
         hasArg("--start-at-heroes"));
  // The new client never talks to a server on the network.
  assert(!hasArg("--connect"));
}

void testWindowsQuoting() {
  using HomeScreen::quoteWindowsArg;
  assert(quoteWindowsArg("--embedded") == "--embedded");
  assert(quoteWindowsArg("") == "\"\"");
  assert(quoteWindowsArg("C:\\Program Files\\Game\\Client.exe") ==
         "\"C:\\Program Files\\Game\\Client.exe\"");
  // A trailing backslash must not escape the closing quote.
  assert(quoteWindowsArg("C:\\My Dir\\") == "\"C:\\My Dir\\\\\"");
  // Quotes are escaped, and the backslashes before them doubled.
  assert(quoteWindowsArg("a\"b") == "\"a\\\"b\"");
  assert(quoteWindowsArg("a\\\"b c") == "\"a\\\\\\\"b c\"");
  assert(windowsCommandLine("C:\\A B\\Client.exe", {"--embedded", "--instance"}) ==
         "\"C:\\A B\\Client.exe\" --embedded --instance");
}

// ---- Navigation, with a bare ImGui context (no window, no backend) ----

struct Harness {
  ImGuiContext* ctx;
  std::vector<TileInfo> tiles = HomeScreen::tiles(Platform{});
  std::optional<Tile> focusNext;
  int focusFrames = 0;  // UISystem asks for two frames: ImGui applies it on the next
  void requestFocus(Tile t) {
    focusNext = t;
    focusFrames = 1;
  }
  TilesResult last;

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

  void frame() {
    ImGuiIO& io = ImGui::GetIO();
    io.DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(100, 300));
    ImGui::SetNextWindowSize(ImVec2(1100, 200));
    ImGui::Begin("tiles", nullptr, ImGuiWindowFlags_NoTitleBar);
    last = drawTiles(tiles, 200, 150, 12, 1.0f, focusNext);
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
};

void testKeyboardNavigation() {
  Harness h;
  h.requestFocus(Tile::Play);  // what UISystem asks for on arrival
  h.frames(4);
  // A visible starting focus: Play.
  assert(h.last.focused && *h.last.focused == Tile::Play);

  h.press(ImGuiKey_RightArrow);
  assert(h.last.focused && *h.last.focused == Tile::Solo);
  h.press(ImGuiKey_RightArrow);
  assert(*h.last.focused == Tile::Heroes);
  h.press(ImGuiKey_RightArrow);
  assert(*h.last.focused == Tile::Settings);
  // The locked Shop cannot be reached.
  h.press(ImGuiKey_RightArrow);
  assert(h.last.focused && *h.last.focused == Tile::Settings);
  h.press(ImGuiKey_LeftArrow);
  assert(*h.last.focused == Tile::Heroes);

  // Enter activates the focused tile.
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiKey_Enter, true);
  bool activated = false;
  for (int i = 0; i < 4; i++) {
    h.frame();
    if (h.last.activated) {
      assert(*h.last.activated == Tile::Heroes);
      activated = true;
    }
  }
  io.AddKeyEvent(ImGuiKey_Enter, false);
  h.frames(3);
  assert(activated);

  // Coming back from a panel: focus is handed back to its tile.
  h.requestFocus(Tile::Heroes);
  h.frames(3);
  assert(*h.last.focused == Tile::Heroes);
}

void testEnterOnStartingFocus() {
  // Straight from arriving: Enter on the focused Play tile.
  Harness h;
  h.requestFocus(Tile::Play);
  h.frames(60);
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiKey_Enter, true);
  bool activated = false;
  for (int i = 0; i < 4; i++) {
    h.frame();
    if (h.last.activated && *h.last.activated == Tile::Play) activated = true;
  }
  io.AddKeyEvent(ImGuiKey_Enter, false);
  h.frames(3);
  assert(activated);
}

void testPadNavigation() {
  Harness h;
  h.requestFocus(Tile::Play);
  h.frames(4);
  assert(*h.last.focused == Tile::Play);
  // The SDL backend maps D-pad and A to these keys.
  h.press(ImGuiKey_GamepadDpadRight);
  assert(*h.last.focused == Tile::Solo);
  h.press(ImGuiKey_GamepadDpadLeft);
  assert(*h.last.focused == Tile::Play);

  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiKey_GamepadFaceDown, true);  // A
  bool activated = false;
  for (int i = 0; i < 4; i++) {
    h.frame();
    if (h.last.activated && *h.last.activated == Tile::Play) activated = true;
  }
  io.AddKeyEvent(ImGuiKey_GamepadFaceDown, false);
  h.frames(3);
  assert(activated);
}

void testLockedShopIsInert() {
  Harness h;
  h.frames(3);
  // No focus of its own, and never activated.
  assert(!h.last.activated);
  assert(!h.last.focused || *h.last.focused != Tile::Shop);
}

}  // namespace

int main() {
  testWindowsQuoting();
  testKeyboardNavigation();
  testEnterOnStartingFocus();
  testPadNavigation();
  testLockedShopIsInert();
  testDesktopTiles();
  testBrowserTiles();
  testTextExists();
  testSoloAction();
  std::cout << "HomeScreen tests passed\n";
  return 0;
}
