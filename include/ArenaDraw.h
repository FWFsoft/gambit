#pragma once

// Small drawing helpers shared by ArenaView's world and HUD code.
// Header-only; include after <imgui.h>.

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "ArenaData.h"
#include "Ground.h"
#include "NetworkProtocol.h"

namespace ArenaDraw {

constexpr float PI = 3.14159265f;

struct Rgb {
  float r, g, b;
};

// One colour per archetype (ARCHETYPES.md roles): the frame's edge strip,
// the portrait ring and the role word. Chosen to stay apart from the
// health colours (green / yellow / red) and from Isaac's gold.
inline Rgb archetypeRgb(Arena::Archetype a) {
  switch (a) {
    case Arena::Archetype::Defender:
      return {0.38f, 0.62f, 1.0f};  // steel blue
    case Arena::Archetype::Striker:
      return {1.0f, 0.42f, 0.30f};  // hot red-orange
    case Arena::Archetype::Winger:
      return {0.36f, 0.92f, 0.80f};  // aqua
    case Arena::Archetype::Playmaker:
      return {0.78f, 0.50f, 1.0f};  // violet
  }
  return {0.8f, 0.8f, 0.8f};
}

// A hero's crew colour: their archetype's (the crew frames, aggro markers).
inline Rgb crewRgb(uint32_t characterId) {
  const Arena::KitInfo* kit = Arena::kitInfo(characterId);
  return kit ? archetypeRgb(Arena::crewRole(*kit)) : Rgb{0.7f, 0.7f, 0.7f};
}

// Core colour of a VFX theme.
inline Rgb themeRgb(VfxTheme theme) {
  switch (theme) {
    case VfxTheme::Brew:
      return {1.00f, 0.74f, 0.22f};
    case VfxTheme::Steel:
      return {0.82f, 0.90f, 1.00f};
    case VfxTheme::Holy:
      return {1.00f, 0.92f, 0.52f};
    case VfxTheme::Wind:
      return {0.50f, 0.95f, 1.00f};
    case VfxTheme::Poison:
      return {0.50f, 0.95f, 0.30f};
    case VfxTheme::Psychic:
      return {0.95f, 0.40f, 0.95f};
    case VfxTheme::Ice:
      return {0.62f, 0.86f, 1.00f};
    case VfxTheme::Fire:
      return {1.00f, 0.52f, 0.14f};
    case VfxTheme::Blood:
      return {0.95f, 0.22f, 0.26f};
    case VfxTheme::Shadow:
      return {0.68f, 0.38f, 1.00f};
    case VfxTheme::Heal:
      return {0.50f, 1.00f, 0.70f};
    case VfxTheme::Danger:
      return {1.00f, 0.20f, 0.16f};
    case VfxTheme::Nanite:
      return {0.93f, 0.24f, 0.64f};
    case VfxTheme::Optic:
      return {0.25f, 0.50f, 1.00f};
    case VfxTheme::Biomass:
      return {0.30f, 1.00f, 0.88f};
    default:
      return {1.00f, 1.00f, 1.00f};
  }
}

inline ImU32 rgba(Rgb c, float alpha) {
  alpha = std::max(0.0f, std::min(1.0f, alpha));
  return IM_COL32(static_cast<int>(c.r * 255), static_cast<int>(c.g * 255),
                  static_cast<int>(c.b * 255), static_cast<int>(alpha * 255));
}

inline ImU32 themeColor(VfxTheme theme, float alpha) {
  return rgba(themeRgb(theme), alpha);
}

// A telegraph's rim: the theme colour lifted a little toward white, so it
// still reads as its colour (danger red) but stands off a floor lit the
// same colour. Drawn over an ink stroke.
inline ImU32 themeRim(VfxTheme theme, float alpha) {
  Rgb c = themeRgb(theme);
  c.r = c.r + (1.0f - c.r) * 0.28f;
  c.g = c.g + (1.0f - c.g) * 0.28f;
  c.b = c.b + (1.0f - c.b) * 0.28f;
  return rgba(c, alpha);
}

// Lighter version of a theme colour, for hot cores and highlights.
inline ImU32 themeHot(VfxTheme theme, float alpha) {
  Rgb c = themeRgb(theme);
  c.r = c.r + (1.0f - c.r) * 0.65f;
  c.g = c.g + (1.0f - c.g) * 0.65f;
  c.b = c.b + (1.0f - c.b) * 0.65f;
  return rgba(c, alpha);
}

inline VfxTheme genusTheme(Arena::Genus genus) {
  switch (genus) {
    case Arena::Genus::Venoxarid:
      return VfxTheme::Poison;
    case Arena::Genus::Cerebrian:
      return VfxTheme::Psychic;
    case Arena::Genus::Frigidariant:
      return VfxTheme::Ice;
    case Arena::Genus::Magnarok:
      return VfxTheme::Fire;
    default:
      return VfxTheme::Neutral;
  }
}

// A genus's mark, drawn in a box of half-size r around c: Venoxarid a
// venom drop, Cerebrian an eye, Frigidariant a snowflake, Magnarok a flame.
// The same mark on a drop, in the pack and on the pickup banner, so an item
// says where it came from at a glance.
inline void drawGenusGlyph(ImDrawList* dl, ImVec2 c, float r,
                           Arena::Genus genus, ImU32 fill, ImU32 ink) {
  auto at = [&](float x, float y) { return ImVec2(c.x + x * r, c.y + y * r); };
  switch (genus) {
    case Arena::Genus::Venoxarid: {
      ImVec2 drop[] = {at(0, -1.0f), at(0.42f, -0.2f), at(0.55f, 0.25f),
                       at(0.38f, 0.72f), at(0, 0.88f), at(-0.38f, 0.72f),
                       at(-0.55f, 0.25f), at(-0.42f, -0.2f)};
      dl->AddConvexPolyFilled(drop, 8, fill);
      dl->AddPolyline(drop, 8, ink, ImDrawFlags_Closed, 1.5f);
      break;
    }
    case Arena::Genus::Cerebrian: {
      ImVec2 eye[12];
      for (int i = 0; i < 12; i++) {
        float t = static_cast<float>(i) / 12.0f * 6.2831853f;
        float x = std::cos(t), y = std::sin(t);
        eye[i] = at(x * 0.95f, y * 0.5f * (0.6f + 0.4f * std::abs(y)));
      }
      dl->AddConvexPolyFilled(eye, 12, fill);
      dl->AddPolyline(eye, 12, ink, ImDrawFlags_Closed, 1.5f);
      dl->AddCircleFilled(c, r * 0.28f, ink, 12);
      break;
    }
    case Arena::Genus::Frigidariant: {
      for (int i = 0; i < 3; i++) {
        float a = static_cast<float>(i) * 1.0471976f;  // 60 degrees
        float x = std::cos(a), y = std::sin(a);
        dl->AddLine(at(-x, -y), at(x, y), ink, 4.0f);
        dl->AddLine(at(-x, -y), at(x, y), fill, 2.0f);
        for (float s : {-0.6f, 0.6f}) {
          // A tick across each arm, near its end.
          float px = -y * 0.25f, py = x * 0.25f;
          dl->AddLine(at(x * s + px, y * s + py), at(x * s - px, y * s - py),
                      fill, 1.5f);
        }
      }
      break;
    }
    case Arena::Genus::Magnarok: {
      ImVec2 flame[] = {at(0.05f, -1.0f), at(0.45f, -0.35f), at(0.62f, 0.25f),
                        at(0.4f, 0.8f),   at(-0.4f, 0.8f),   at(-0.62f, 0.25f),
                        at(-0.35f, -0.2f), at(-0.15f, 0.05f)};
      dl->AddConcavePolyFilled(flame, 8, fill);
      dl->AddPolyline(flame, 8, ink, ImDrawFlags_Closed, 1.5f);
      ImVec2 core[] = {at(0, -0.15f), at(0.25f, 0.35f), at(0, 0.7f),
                       at(-0.25f, 0.35f)};
      dl->AddConvexPolyFilled(core, 4, ink);
      break;
    }
    default:
      dl->AddCircleFilled(c, r * 0.6f, fill, 12);
      break;
  }
}

inline ImU32 withAlpha(ImU32 color, float alpha) {
  alpha = std::max(0.0f, std::min(1.0f, alpha));
  ImU32 a = static_cast<ImU32>(((color >> IM_COL32_A_SHIFT) & 0xFF) * alpha);
  return (color & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
}

// Text with a dark outline so it stays readable over any ground.
inline void text(ImDrawList* dl, ImVec2 pos, ImU32 color, float size,
                 const char* str, bool centered = true) {
  ImFont* font = ImGui::GetFont();
  ImVec2 extent = font->CalcTextSizeA(size, 10000.0f, 0.0f, str);
  if (centered) pos.x -= extent.x * 0.5f;
  pos.x = std::floor(pos.x);
  pos.y = std::floor(pos.y);
  float alpha = ((color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
  ImU32 shadow = IM_COL32(0, 0, 0, static_cast<int>(210 * alpha));
  dl->AddText(font, size, ImVec2(pos.x + 1, pos.y + 1), shadow, str);
  dl->AddText(font, size, ImVec2(pos.x - 1, pos.y), shadow, str);
  dl->AddText(font, size, ImVec2(pos.x, pos.y - 1), shadow, str);
  dl->AddText(font, size, pos, color, str);
}

// Lays everything drawn since vertex `from` flat on the ground around
// centreY. Draw the shape round, with Ground::angle for its direction, then
// call this; not for something already drawn as an oval.
inline void layOnGround(ImDrawList* dl, int from, float centreY) {
  for (int i = from; i < dl->VtxBuffer.Size; i++) {
    float& y = dl->VtxBuffer[i].pos.y;
    y = centreY + (y - centreY) * Ground::SQUASH;
  }
}

// Filled circular sector (pie slice). Angles in radians. For one on the
// ground: Ground::angle, then layOnGround.
inline void sector(ImDrawList* dl, ImVec2 centre, float radius, float angle,
                   float halfArc, ImU32 fill, ImU32 outline,
                   float outlineThickness = 2.0f) {
  if (radius <= 1.0f) return;
  int segments = std::max(6, static_cast<int>(halfArc * 2.0f * radius / 14.0f));
  if ((fill & IM_COL32_A_MASK) != 0) {
    dl->PathLineTo(centre);
    dl->PathArcTo(centre, radius, angle - halfArc, angle + halfArc, segments);
    dl->PathFillConvex(fill);
  }
  if ((outline & IM_COL32_A_MASK) != 0) {
    dl->PathLineTo(centre);
    dl->PathArcTo(centre, radius, angle - halfArc, angle + halfArc, segments);
    dl->PathStroke(outline, ImDrawFlags_Closed, outlineThickness);
  }
}

// Horizontal bar with a dark backing.
inline void bar(ImDrawList* dl, ImVec2 topLeft, float width, float height,
                float fraction, ImU32 fill, ImU32 back = IM_COL32(0, 0, 0, 190)) {
  fraction = std::max(0.0f, std::min(1.0f, fraction));
  dl->AddRectFilled(ImVec2(topLeft.x - 1, topLeft.y - 1),
                    ImVec2(topLeft.x + width + 1, topLeft.y + height + 1), back);
  if (fraction > 0.0f) {
    dl->AddRectFilled(topLeft,
                      ImVec2(topLeft.x + width * fraction, topLeft.y + height),
                      fill);
  }
}

// A shield as bonus health: white, cross-hatched, so it reads as "extra"
// at a glance and never as more of the health colour.
inline void shieldHatch(ImDrawList* dl, ImVec2 a, float width, float height) {
  if (width < 1.0f) return;
  ImVec2 b(a.x + width, a.y + height);
  dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 70));
  dl->PushClipRect(a, b, true);
  const float step = std::max(3.0f, height * 0.5f);
  for (float x = a.x - height; x < b.x; x += step) {
    dl->AddLine(ImVec2(x, b.y), ImVec2(x + height, a.y),
                IM_COL32(255, 255, 255, 230), 1.2f);
  }
  dl->PopClipRect();
  dl->AddRect(a, b, IM_COL32(255, 255, 255, 210));
}

// Health with any shield laid on after it as bonus health (shieldHatch).
// When health plus shield would overflow, the bar's scale grows to hold
// both, so a shield on a full-health hero still shows.
inline void healthBar(ImDrawList* dl, ImVec2 topLeft, float width,
                      float height, float health, float maxHealth,
                      float shield, ImU32 fill,
                      ImU32 back = IM_COL32(0, 0, 0, 190)) {
  maxHealth = std::max(1.0f, maxHealth);
  health = std::max(0.0f, std::min(maxHealth, health));
  shield = std::max(0.0f, shield);
  const float total = std::max(maxHealth, health + shield);
  bar(dl, topLeft, width, height, health / total, fill, back);
  if (shield > 0.5f) {
    shieldHatch(dl, ImVec2(topLeft.x + width * health / total, topLeft.y),
                width * shield / total, height);
  }
}

inline float ease(float t) {
  t = std::max(0.0f, std::min(1.0f, t));
  return 1.0f - (1.0f - t) * (1.0f - t);
}

}  // namespace ArenaDraw
