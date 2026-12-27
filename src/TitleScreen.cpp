#include "TitleScreen.h"

#include <cassert>
#include <cmath>

namespace Title {

namespace {
bool g_firstBoot = false;
bool g_tutorialRunning = false;
}  // namespace

Destination pressDestination(bool firstBoot) {
  return firstBoot ? Destination::CrashIntro : Destination::HomeScreen;
}

bool opensOnTutorial(bool tutorialDone, bool toldWhereToGo) {
  return !tutorialDone && !toldWhereToGo;
}

void setFirstBoot(bool first) { g_firstBoot = first; }
bool firstBoot() { return g_firstBoot; }

void startTutorial() {
  assert(g_firstBoot && !g_tutorialRunning);
  g_firstBoot = false;
  g_tutorialRunning = true;
}

bool tutorialRunning() { return g_tutorialRunning; }

bool finishTutorial() {
  const bool was = g_tutorialRunning;
  g_tutorialRunning = false;
  return was;
}

GameState launchState(bool tutorialDone) {
  return tutorialDone ? GameState::MainMenu : GameState::TitleScreen;
}

bool isModifierKey(SDL_Keycode key) {
  switch (key) {
    case SDLK_LSHIFT:
    case SDLK_RSHIFT:
    case SDLK_LCTRL:
    case SDLK_RCTRL:
    case SDLK_LALT:
    case SDLK_RALT:
    case SDLK_LGUI:
    case SDLK_RGUI:
    case SDLK_CAPSLOCK:
    case SDLK_NUMLOCKCLEAR:
    case SDLK_SCROLLLOCK:
    case SDLK_MODE:
      return true;
    default:
      return false;
  }
}

float promptAlpha(float seconds) {
  assert(seconds >= 0.0f);
  const float swell =
      0.5f - 0.5f * std::cos(seconds * PROMPT_HZ * 2.0f * 3.14159265f);
  return PROMPT_MIN + (1.0f - PROMPT_MIN) * swell;
}

}  // namespace Title
