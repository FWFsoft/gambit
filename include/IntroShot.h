#pragma once

// The crash intro's opening shot (ArenaIntro.cpp), drawn by the intro and by
// the title screen, so the title is the intro's first frame and the next
// step can roll from one into the other without a visible jump.

#include <imgui.h>

namespace Arena::Intro {

// The bars of a cutscene, top and bottom, in screen pixels.
constexpr float LETTERBOX_H = 54.0f;

// The sky and the planet as they are `elapsed` seconds into the intro, on
// black, at the game's fixed 1280x720 layout. The sky drifts very slowly
// with the intro's clock; elapsed = 0 is the shot at rest. Does not fade
// from black (the caller does) and does not draw the bars.
void drawOpeningShot(ImDrawList* dl, float elapsed);

// The letterbox bars. Draw them after everything the intro's camera moves.
void drawLetterbox(ImDrawList* dl);

}  // namespace Arena::Intro
