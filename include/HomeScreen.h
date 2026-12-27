#pragma once

// What the home screen's Play needs to know about this client: the platform,
// and how Solo with AI starts. No window needed, so it is tested. The screen
// itself is include/CampHome.h.

#include <string>
#include <vector>

namespace HomeScreen {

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

// No Quit in the browser (a tab cannot close itself).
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

// The arguments of the new client. --start-playing goes straight into the run
// as the hero at the player's seat: they already pressed Play.
inline std::vector<std::string> soloArguments() {
  return {"--embedded", "--instance", "--start-playing"};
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

}  // namespace HomeScreen
