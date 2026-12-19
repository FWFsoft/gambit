#include "HomeTiles.h"

#include <imgui.h>

#include <cmath>

#include "Text.h"

namespace HomeScreen {

namespace {

// The cyan of the BLUE ZONE logo: the one accent on this screen.
constexpr ImU32 ACCENT = IM_COL32(70, 200, 255, 255);

ImU32 withAlpha(ImU32 c, int a) {
  return (c & 0x00FFFFFF) | (static_cast<ImU32>(a) << 24);
}

// A padlock: body and shackle.
void drawLock(ImDrawList* dl, ImVec2 topRight, float s, ImU32 col) {
  const float w = 16.0f * s, h = 12.0f * s;
  const ImVec2 bodyMin(topRight.x - w, topRight.y + 8.0f * s);
  const ImVec2 bodyMax(topRight.x, topRight.y + 8.0f * s + h);
  dl->AddRectFilled(bodyMin, bodyMax, col, 2.0f * s);
  const ImVec2 c(topRight.x - w * 0.5f, bodyMin.y);
  dl->PathArcTo(c, w * 0.3f, 3.14159f, 6.28318f, 12);
  dl->PathStroke(col, 0, 2.0f * s);
}

}  // namespace

TilesResult drawTiles(const std::vector<TileInfo>& tiles, float tileW,
                      float tileH, float gap, float scale,
                      std::optional<Tile> focusRequest) {
  TilesResult out;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImFont* font = ImGui::GetFont();
  const float base = ImGui::GetFontSize();

  // The starting focus must be live: Enter or A act on it at once, not
  // only after the first arrow press.
  if (focusRequest) ImGui::SetNavCursorVisible(true);

  bool first = true;
  for (const TileInfo& t : tiles) {
    if (!first) ImGui::SameLine(0.0f, gap);
    first = false;
    ImGui::PushID(static_cast<int>(t.tile));
    if (!t.live) ImGui::BeginDisabled();
    if (t.live && focusRequest && *focusRequest == t.tile) {
      ImGui::SetKeyboardFocusHere();
    }
    const bool pressed = ImGui::InvisibleButton("##tile", ImVec2(tileW, tileH),
                                                 ImGuiButtonFlags_EnableNav);
    if (!t.live) ImGui::EndDisabled();
    // A newly appearing window takes this item as its focus; an open one
    // is told to above (SetKeyboardFocusHere).
    if (t.live && focusRequest && *focusRequest == t.tile) {
      ImGui::SetItemDefaultFocus();
    }

    const bool hovered =
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    const bool focused = t.live && ImGui::IsItemFocused();
    const bool lit = t.live && (hovered || focused);
    const ImVec2 lo = ImGui::GetItemRectMin();
    const ImVec2 hi = ImGui::GetItemRectMax();

    // Dark, translucent, inked: the HUD's own panel look.
    const ImU32 fill = !t.live  ? IM_COL32(10, 11, 16, 170)
                       : lit    ? IM_COL32(18, 34, 52, 235)
                                : IM_COL32(8, 12, 20, 190);
    dl->AddRectFilled(lo, hi, fill, 3.0f);
    if (lit) {
      // Glow outside, then a bright frame.
      dl->AddRect(ImVec2(lo.x - 3, lo.y - 3), ImVec2(hi.x + 3, hi.y + 3),
                  withAlpha(ACCENT, 70), 5.0f, 0, 3.0f);
      dl->AddRect(lo, hi, ACCENT, 3.0f, 0, 2.0f);
    } else {
      dl->AddRect(lo, hi, t.live ? withAlpha(ACCENT, 80) : IM_COL32(80, 84, 96, 120),
                  3.0f, 0, 1.0f);
    }
    // The accent bar along the top edge.
    dl->AddRectFilled(lo, ImVec2(hi.x, lo.y + 4.0f * scale),
                      t.live ? (lit ? ACCENT : withAlpha(ACCENT, 170))
                             : IM_COL32(90, 94, 106, 200),
                      3.0f, ImDrawFlags_RoundCornersTop);

    const float pad = 14.0f * scale;
    const float labelSize = base * 1.6f * scale;
    const ImU32 labelCol =
        t.live ? IM_COL32(245, 248, 255, 255) : IM_COL32(120, 124, 136, 255);
    dl->AddText(font, labelSize, ImVec2(lo.x + pad, lo.y + tileH * 0.24f),
                labelCol, Text::cstr(t.label));
    dl->AddText(font, base * 0.95f * scale,
                ImVec2(lo.x + pad, lo.y + tileH * 0.24f + labelSize + 8.0f * scale),
                t.live ? IM_COL32(170, 184, 205, 255) : IM_COL32(110, 114, 126, 255),
                Text::cstr(t.hint), nullptr, tileW - pad * 2.0f);
    if (!t.live) {
      drawLock(dl, ImVec2(hi.x - pad, lo.y + 12.0f * scale), scale,
               IM_COL32(150, 154, 166, 255));
    }

    if (pressed) out.activated = t.tile;
    if (focused) out.focused = t.tile;
    if (!t.live && hovered) out.hoveredLocked = t.tile;
    ImGui::PopID();
  }
  return out;
}

}  // namespace HomeScreen
