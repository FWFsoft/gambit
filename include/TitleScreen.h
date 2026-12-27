#pragma once

// The title screen: the crash intro's planet shot with "Press any button to
// continue" (docs/design/DECISIONS.md, "First boot: the planet title").
// What a press does, and what the prompt looks like, without any window or
// audio, so the rules can be tested.

#include <SDL.h>

#include "GameState.h"

namespace Title {

// Where a press on the title screen goes.
enum class Destination {
  HomeScreen,  // later boots
  CrashIntro,  // first boot: the shot rolls on into the crash
};

// The one place that decides where a press goes.
Destination pressDestination(bool firstBoot);

// A first boot: the player has not finished the tutorial, and was started
// with nothing that says where to go (no --connect, --embedded, --map...).
// The client then runs the tutorial's server itself from the start, so the
// press rolls into the crash in this window, with the song still playing.
bool opensOnTutorial(bool tutorialDone, bool toldWhereToGo);

// Set once at startup when opensOnTutorial() says so. True until the press
// that starts the crash: a title shown later (a run's ending) goes home.
void setFirstBoot(bool first);
bool firstBoot();

// The press on a first boot: the crash and the tutorial run start.
void startTutorial();
// This session is playing the opening tutorial (from the press on).
bool tutorialRunning();
// The tutorial's end. Returns true once, if it was running: the caller marks
// the profile's tutorialCompleted.
bool finishTutorial();

// The screen the game opens on: the title until the player has finished the
// tutorial (the player profile's tutorialCompleted), the home screen on every
// launch after. A run's ending also lands on the title (RunEndingClient.h).
GameState launchState(bool tutorialDone);

// Keys that are not "any key": a modifier or lock pressed on its own
// (Shift to type, Caps Lock, a held Cmd) must not skip the title.
bool isModifierKey(SDL_Keycode key);

// Presses in the first moments of the title are ignored: a key still down
// from launching the game (Enter in a terminal, a double-clicked Space)
// arrives as a fresh key-down once the window opens.
class PressGate {
 public:
  static constexpr float GRACE_MS = 350.0f;

  void reset() { sinceShown = 0.0f; }
  void tick(float dtMs) { sinceShown += dtMs; }
  bool accepts(SDL_Keycode key) const {
    return sinceShown >= GRACE_MS && !isModifierKey(key);
  }

 private:
  float sinceShown = 0.0f;
};

// The run recap after an ending: a button there goes home, unless it is the
// press that left the title (a key repeat, a double tap, a button held for a
// moment). Longer than the title's own grace, since the recap is read.
class RecapGate {
 public:
  static constexpr float GRACE_MS = 700.0f;

  void reset() { sinceShown = 0.0f; }
  void tick(float dtMs) { sinceShown += dtMs; }
  bool accepts(SDL_Keycode key) const {
    return sinceShown >= GRACE_MS && !isModifierKey(key);
  }

 private:
  float sinceShown = 0.0f;
};

// Buttons on the home screen do nothing for the first moments after launch:
// the Enter that started the game must not also press Play.
inline bool homeAccepts(float secondsSinceLaunch) {
  return secondsSinceLaunch * 1000.0f >= PressGate::GRACE_MS;
}

// Whether a mouse click on the title is a press, `focusedSeconds` after the
// window got focus: the click that focused it is not one.
constexpr float CLICK_FOCUS_S = 0.25f;
inline bool clickCounts(float focusedSeconds) {
  return focusedSeconds >= CLICK_FOCUS_S;
}

// The prompt's brightness, 0..1, `seconds` into the title: a slow swell at
// about 1 Hz between PROMPT_MIN and 1, no hard on/off.
constexpr float PROMPT_HZ = 1.0f;
constexpr float PROMPT_MIN = 0.4f;
// The shot comes up from black over this long.
constexpr float FADE_IN_S = 0.8f;
float promptAlpha(float seconds);

}  // namespace Title
