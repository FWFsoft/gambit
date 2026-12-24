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

// The title screen's picture: drawOpeningShot at rest plus the bars, fitted
// to the window (windowSize in UI units, fb the framebuffer scale, as ImGui
// reports them). zoom pulls it in toward the planet (1 = at rest) and alpha
// fades it over what is below (1 = opaque). zoom 1 and alpha 1 is exactly the
// title; the dungeon exit's ending arrives there from the overworld.
void drawTitlePicture(ImDrawList* dl, ImVec2 windowSize, ImVec2 fb,
                      float zoom = 1.0f, float alpha = 1.0f);

// The letterbox bars. Draw them after everything the intro's camera moves.
void drawLetterbox(ImDrawList* dl);

}  // namespace Arena::Intro
