#pragma once

#include <string>

struct SDL_Window;

// The hero look lab's scene, rebuilt in the engine (`Client --look-lab`):
// the hero in the lab's room, lit through the blinds, from the splash
// framing, through the film finish, with every technique on a switch (F3).
// For checking the engine against the lab artifact side by side.
namespace LookLab {

struct Options {
  std::string hero = "Wade";
  std::string clip = "idle";
  float frame = 0.3f;  // the lab's Frame slider, 0..1 through the clip
  float yawDeg = 7.0f; // the lab's "Wade's facing"
  int width = 1200, height = 1350; // the lab's frame shape
  std::string screenshot;          // saved after screenshotFrame frames, if set
  int screenshotFrame = 30;
  bool quitAfterShot = false;
  bool panel = true;
};

// Runs until the window closes or Escape (or after the screenshot when
// quitAfterShot). Needs the GL context and ImGui made by Window.
int run(SDL_Window *window, const Options &options);

} // namespace LookLab
