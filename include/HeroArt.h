#pragma once

// A hero's face (assets/home/icons/<Name>.jpg) and splash
// (assets/home/splash/<Name>.jpg) as the UI shows them: each made at exactly
// the size it covers on this window, so nothing is shrunk by the graphics
// card. Shrinking big inked art there in one step drops lines and makes it
// look pixelated. Needs an OpenGL context.

#include <imgui.h>

#include <string>

namespace HeroArt {

// A picture at `w` x `h` of the UI's units, or 0 when there is none. Made the
// first time that size is asked for, then kept.
ImTextureID icon(const std::string &hero, float side);
ImTextureID splash(const std::string &hero, float w, float h);
bool hasIcon(const std::string &hero);
// The same for any other picture that is much larger than it is shown.
ImTextureID picture(const std::string &path, float w, float h);

// Where a w x h picture asked for at `at` lands so its pixels are the screen's.
ImVec2 snap(ImVec2 at);

// The hero's face in a square: the icon, or for a hero who has none yet the
// head from their portrait card. False, drawing nothing, when they have
// neither.
bool drawFace(ImDrawList *list, const std::string &hero, ImVec2 at, float side,
              ImU32 tint = IM_COL32_WHITE, float rounding = 0.0f);

}  // namespace HeroArt
