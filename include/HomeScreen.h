#pragma once

// The home screen: the tiles a player lands on after the title (and, later,
// after the first-boot crash and tutorial). This header is the part that
// can be tested without a window: which tiles exist, which are live on this
// platform, and how Solo with AI starts. UISystem::renderHomeScreen draws it.

#include <string>
#include <vector>

#include "Text.h"

namespace HomeScreen {

enum class Tile { Play, Solo, Heroes, Settings, Shop };

struct TileInfo {
  Tile tile;
  Text::Id label;
  Text::Id hint;
  bool live;  // false: shown locked, "coming later"
};

// What this build can do. The browser has no second process to start and
// no window of its own to close.
struct Platform {
  bool browser = false;
};

inline Platform thisPlatform() {
  Platform p;
#ifdef __EMSCRIPTEN__
  p.browser = true;
#endif
  return p;
}

// The tiles in the order they are laid out left to right (and the order a
// controller or the arrow keys walk them). Solo needs a second process
// (below), so the browser build hides it. The Shop is always shown, locked.
inline std::vector<TileInfo> tiles(const Platform& platform) {
  std::vector<TileInfo> out;
  out.push_back({Tile::Play, Text::Id::HomePlay, Text::Id::HomePlayHint, true});
  if (!platform.browser) {
    out.push_back(
        {Tile::Solo, Text::Id::HomeSolo, Text::Id::HomeSoloHint, true});
  }
  out.push_back(
      {Tile::Heroes, Text::Id::HomeHeroes, Text::Id::HomeHeroesHint, true});
  out.push_back({Tile::Settings, Text::Id::MenuSettings,
                 Text::Id::HomeSettingsHint, true});
  out.push_back(
      {Tile::Shop, Text::Id::HomeShop, Text::Id::HomeShopHint, false});
  return out;
}

// Quit is a button apart from the tiles, and not in the browser (a tab
// cannot close itself).
inline bool hasQuit(const Platform& platform) { return !platform.browser; }

// What Solo with AI does. The server that runs a client's game is chosen
// when the process starts (--embedded runs one in-process; otherwise the
// client connects to one), so a client that is not already running its own
// Instance 0 server starts a new client that is, and closes itself.
enum class SoloAction {
  GoToHeroSelect,  // already running Instance 0 in-process
  RelaunchSolo,    // start `--embedded --instance` and close this window
};

inline SoloAction soloAction(bool embeddedServer, bool instanceMode) {
  return embeddedServer && instanceMode ? SoloAction::GoToHeroSelect
                                        : SoloAction::RelaunchSolo;
}

// The arguments of the new client. --start-at-heroes skips the title and
// home screens: the player already pressed Solo.
inline std::vector<std::string> soloArguments() {
  return {"--embedded", "--instance", "--start-at-heroes"};
}

// One argument as the Windows C runtime reads it back (CommandLineToArgvW
// rules): quoted when empty or holding a space, tab or quote; backslashes
// before a quote doubled, and the quote escaped.
inline std::string quoteWindowsArg(const std::string& arg) {
  if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) {
    return arg;
  }
  std::string out = "\"";
  size_t backslashes = 0;
  for (char c : arg) {
    if (c == '\\') {
      backslashes++;
      continue;
    }
    if (c == '"') {
      out.append(backslashes * 2 + 1, '\\');
      out += '"';
    } else {
      out.append(backslashes, '\\');
      out += c;
    }
    backslashes = 0;
  }
  // Backslashes before the closing quote must not escape it.
  out.append(backslashes * 2, '\\');
  out += '"';
  return out;
}

// The whole Windows command line: the program, then its arguments.
inline std::string windowsCommandLine(const std::string& exe,
                                      const std::vector<std::string>& args) {
  std::string line = quoteWindowsArg(exe);
  for (const std::string& a : args) line += " " + quoteWindowsArg(a);
  return line;
}

// Set by client_main at startup.
inline std::string selfPath;  // argv[0]: how to start another client
inline bool embeddedServer = false;
// No server was reachable and none was named: this client runs its own, so
// "Play with others" would be alone. The home screen says so.
inline bool offline = false;

}  // namespace HomeScreen
