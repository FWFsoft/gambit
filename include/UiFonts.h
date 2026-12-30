#pragma once

// The typefaces of the screens outside a run and of the cards over one
// (assets/fonts, SIL Open Font License). Loaded with ImGui's own font, which
// stays the default for the HUD and the debug panels.

#include <imgui.h>

namespace UiFonts {

enum class Face {
  Heading,  // Big Shoulders Display: names, menus, buttons
  Body,     // Barlow: sentences and small labels
  Card,     // Liberation Serif: the quiet cards over a run
};

// Adds them to ImGui's atlas. Once, after ImGui::CreateContext and before the
// first frame. A file that cannot be read is logged and leaves ImGui's font.
void load();

// The font to draw `size` (in the UI's 1280 x 720 units) with: the smallest
// baked one that is not blown up on this window. ImGui's own when not loaded
// (a test with no window).
ImFont* pick(Face face, float size);

// Text with a soft dark edge, so it reads over a picture. `align` 0 puts its
// left edge at x, 0.5 its middle, 1 its right edge. Returns its size.
ImVec2 text(ImDrawList* list, Face face, float size, ImVec2 at, ImU32 colour,
            const char* words, float align = 0.0f, float wrap = 0.0f);
ImVec2 measure(Face face, float size, const char* words, float wrap = 0.0f);

}  // namespace UiFonts
