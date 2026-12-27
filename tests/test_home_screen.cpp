// What the home screen knows about this client, and the Solo with AI decision
// (include/HomeScreen.h): logic that needs no window.
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <iostream>

#include "HomeScreen.h"

using namespace HomeScreen;

namespace {

void testPlatform() {
  Platform browser;
  browser.browser = true;
  assert(hasQuit(Platform{}));
  assert(!hasQuit(browser));  // a tab cannot close itself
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
  assert(
      windowsCommandLine("C:\\A B\\Client.exe", {"--embedded", "--instance"}) ==
      "\"C:\\A B\\Client.exe\" --embedded --instance");
}

}  // namespace

int main() {
  testWindowsQuoting();
  testPlatform();
  testSoloAction();
  std::cout << "HomeScreen tests passed\n";
  return 0;
}
