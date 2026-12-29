#pragma once

// What the menus over the camp share: their colours, and the slab with a cut
// corner that is the one thing to press (CampMenu, CampPick).

#include <imgui.h>
#include <imgui_internal.h>  // ShadeVertsLinearUV

#include "ArenaData.h"
#include "UiFonts.h"

namespace CampStyle {

// Firelight on cream, ember orange for the one thing to press.
constexpr ImU32 CREAM = IM_COL32(246, 231, 204, 255);
constexpr ImU32 WHITE = IM_COL32(255, 255, 255, 255);
constexpr ImU32 SAND = IM_COL32(217, 198, 172, 255);
constexpr ImU32 FADED = IM_COL32(217, 198, 172, 190);
constexpr ImU32 EMBER = IM_COL32(242, 118, 46, 255);
constexpr ImU32 EMBER_LIT = IM_COL32(255, 152, 74, 255);
constexpr ImU32 INK = IM_COL32(27, 11, 5, 255);
constexpr ImU32 WARNING = IM_COL32(255, 170, 140, 255);

constexpr float LEFT = 58.0f, RIGHT = 48.0f;
constexpr float SLAB_W = 206.0f, SLAB_H = 68.0f;

inline ImU32 roleColour(Arena::Archetype role) {
  switch (role) {
    case Arena::Archetype::Winger:
      return IM_COL32(111, 240, 214, 255);
    case Arena::Archetype::Defender:
      return IM_COL32(141, 182, 255, 255);
    case Arena::Archetype::Striker:
      return IM_COL32(255, 138, 112, 255);
    case Arena::Archetype::Playmaker:
      return IM_COL32(207, 160, 255, 255);
  }
  return CREAM;
}

inline ImU32 withAlpha(ImU32 colour, int alpha) {
  return (colour & ~IM_COL32_A_MASK) |
         (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
}

// A rectangle with its lower right corner cut off.
inline void cutRect(ImDrawList* dl, ImVec2 a, ImVec2 b, float cut,
                    ImU32 colour) {
  const ImVec2 shape[] = {
      a, {b.x, a.y}, {b.x, b.y - cut}, {b.x - cut, b.y}, {a.x, b.y}};
  dl->AddConvexPolyFilled(shape, 5, colour);
}

// The same shape cut out of a picture.
inline void cutImage(ImDrawList* dl, ImTextureID picture, ImVec2 a, ImVec2 b,
                     float cut) {
  dl->PushTextureID(picture);
  const int from = dl->VtxBuffer.Size;
  cutRect(dl, a, b, cut, IM_COL32_WHITE);
  ImGui::ShadeVertsLinearUV(dl, from, dl->VtxBuffer.Size, a, b, ImVec2(0, 0),
                            ImVec2(1, 1), true);
  dl->PopTextureID();
}

inline void slab(ImDrawList* dl, ImVec2 at, ImVec2 size, float letters,
                 const char* words, bool lit, bool ringed) {
  const ImVec2 end(at.x + size.x, at.y + size.y);
  const float cut = size.y * 0.2f;
  cutRect(dl, at, end, cut, lit ? EMBER_LIT : EMBER);
  if (ringed) {
    const float o = 4.0f;
    const ImVec2 ring[] = {{at.x - o, at.y - o},
                           {end.x + o, at.y - o},
                           {end.x + o, end.y - cut + 2.0f},
                           {end.x - cut + 2.0f, end.y + o},
                           {at.x - o, end.y + o}};
    dl->AddPolyline(ring, 5, CREAM, ImDrawFlags_Closed, 2.0f);
  }
  ImFont* font = UiFonts::pick(UiFonts::Face::Heading, letters);
  const ImVec2 room = font->CalcTextSizeA(letters, FLT_MAX, 0.0f, words);
  dl->AddText(
      font, letters,
      ImVec2(at.x + (size.x - room.x) * 0.5f, at.y + (size.y - room.y) * 0.5f),
      INK, words);
}

}  // namespace CampStyle
