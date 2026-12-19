// The home screen's tile list and Solo with AI decision (include/HomeScreen.h):
// logic that needs no window.
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <iostream>

#include "HomeScreen.h"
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

}  // namespace

int main() {
  testDesktopTiles();
  testBrowserTiles();
  testTextExists();
  testSoloAction();
  std::cout << "HomeScreen tests passed\n";
  return 0;
}
