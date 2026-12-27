// The title screen's rules without a window: where a press goes, which keys
// count, how long a press is ignored, and the prompt's pulse.

#include <cassert>
#include <algorithm>
#include <cmath>
#include <iostream>

#include "TitleScreen.h"

namespace {

void testDestination() {
  // Later boots go home; first boot goes into the crash intro.
  assert(Title::pressDestination(false) == Title::Destination::HomeScreen);
  assert(Title::pressDestination(true) == Title::Destination::CrashIntro);
  // Only a client that was not told where to go, before the tutorial is done.
  assert(Title::opensOnTutorial(false, false));
  assert(!Title::opensOnTutorial(false, true));
  assert(!Title::opensOnTutorial(true, false));
  assert(!Title::opensOnTutorial(true, true));
  // One press starts the tutorial; the title after its ending goes home, and
  // its end is reported once.
  assert(!Title::firstBoot() && !Title::tutorialRunning());
  assert(!Title::finishTutorial());
  Title::setFirstBoot(true);
  assert(Title::firstBoot() && !Title::tutorialRunning());
  Title::startTutorial();
  assert(!Title::firstBoot() && Title::tutorialRunning());
  assert(Title::finishTutorial());
  assert(!Title::tutorialRunning() && !Title::finishTutorial());
  // The game opens on the title until the tutorial is finished, then home.
  assert(Title::launchState(false) == GameState::TitleScreen);
  assert(Title::launchState(true) == GameState::MainMenu);
}

void testHomeAccepts() {
  // The Enter that launched the game does not also press Play.
  assert(!Title::homeAccepts(0.0f));
  assert(!Title::homeAccepts(Title::PressGate::GRACE_MS / 1000.0f - 0.01f));
  assert(Title::homeAccepts(Title::PressGate::GRACE_MS / 1000.0f + 0.01f));
}

void testKeys() {
  for (SDL_Keycode k : {SDLK_LSHIFT, SDLK_RSHIFT, SDLK_LCTRL, SDLK_RCTRL,
                        SDLK_LALT, SDLK_RALT, SDLK_LGUI, SDLK_RGUI,
                        SDLK_CAPSLOCK, SDLK_NUMLOCKCLEAR, SDLK_MODE}) {
    assert(Title::isModifierKey(k));
  }
  for (SDL_Keycode k : {SDLK_a, SDLK_SPACE, SDLK_RETURN, SDLK_ESCAPE,
                        SDLK_F1, SDLK_UP, SDLK_TAB}) {
    assert(!Title::isModifierKey(k));
  }
}

void testGate() {
  Title::PressGate gate;
  assert(!gate.accepts(SDLK_a));  // the moment it shows
  gate.tick(Title::PressGate::GRACE_MS - 1.0f);
  assert(!gate.accepts(SDLK_a));  // a key held from launch
  gate.tick(1.0f);
  assert(gate.accepts(SDLK_a));
  assert(!gate.accepts(SDLK_LSHIFT));  // never a modifier alone
  gate.reset();                        // the title shows again
  assert(!gate.accepts(SDLK_a));
}

void testPulse() {
  // About once a second, gentle: never fully off, never a hard step.
  assert(Title::PROMPT_HZ == 1.0f);
  float lo = 1.0f, hi = 0.0f, biggestStep = 0.0f, last = Title::promptAlpha(0);
  for (int i = 1; i <= 600; i++) {  // ten seconds at 60 updates a second
    const float a = Title::promptAlpha(i / 60.0f);
    lo = std::min(lo, a);
    hi = std::max(hi, a);
    biggestStep = std::max(biggestStep, std::abs(a - last));
    last = a;
  }
  assert(lo >= Title::PROMPT_MIN - 0.001f && lo < Title::PROMPT_MIN + 0.01f);
  assert(hi > 0.99f && hi <= 1.0f);
  assert(biggestStep < 0.05f);  // no flash from one frame to the next
  // One full swell takes one second: dimmest at 0 s, brightest at 0.5 s.
  assert(Title::promptAlpha(0.0f) < Title::PROMPT_MIN + 0.001f);
  assert(Title::promptAlpha(0.5f) > 0.999f);
  assert(Title::promptAlpha(1.0f) < Title::PROMPT_MIN + 0.001f);
}

}  // namespace

void testRecapGate() {
  // The press that left the title must not also leave the recap: longer
  // than the title's own wait, and modifiers never count.
  Title::RecapGate gate;
  assert(!gate.accepts(SDLK_RETURN));
  gate.tick(Title::RecapGate::GRACE_MS - 1.0f);
  assert(!gate.accepts(SDLK_RETURN));
  gate.tick(1.0f);
  assert(gate.accepts(SDLK_RETURN) && gate.accepts(SDLK_a));
  assert(!gate.accepts(SDLK_LSHIFT) && !gate.accepts(SDLK_CAPSLOCK));
  gate.reset();
  assert(!gate.accepts(SDLK_RETURN));
  assert(Title::RecapGate::GRACE_MS > Title::PressGate::GRACE_MS);
}

void testClicks() {
  assert(!Title::clickCounts(0.0f));  // the click that focused the window
  assert(!Title::clickCounts(0.05f));
  assert(Title::clickCounts(Title::CLICK_FOCUS_S));
}

int main() {
  testClicks();
  testDestination();
  testHomeAccepts();
  testKeys();
  testGate();
  testPulse();
  testRecapGate();
  std::cout << "TitleScreen: all rules hold\n";
  return 0;
}
