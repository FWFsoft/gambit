#pragma once

#include <SDL2/SDL.h>

#include <functional>

// Something that takes keys before anything else sees them: MILES' terminal
// (TerminalClient.h). A key it takes reaches neither the HUD's shortcuts
// (ImGui) nor the event bus; releases always go through, so nothing can
// stay held.
namespace KeyCapture {

// True if the press was taken. `mod` is an SDL_Keymod mask.
inline std::function<bool(SDL_Keycode key, uint16_t mod, bool repeat)> onKey;
// A right-click on the world: true if it was taken.
inline std::function<bool()> onRightClick;
// The hero stands still for it (typing). Set every frame.
inline bool holdsHero = false;

inline bool key(SDL_Keycode code, uint16_t mod, bool repeat) {
  return onKey && onKey(code, mod, repeat);
}

}  // namespace KeyCapture
