#include "UiFonts.h"

#include <array>
#include <filesystem>
#include <string>

#include "Logger.h"

namespace UiFonts {

namespace {

struct Baked {
  Face face;
  const char* file;
  float pixels;
  ImFont* font = nullptr;
};

// Smallest first within a face.
std::array<Baked, 7> baked = {{
    {Face::Heading, "assets/fonts/BigShouldersDisplay-ExtraBold.ttf", 30.0f},
    {Face::Heading, "assets/fonts/BigShouldersDisplay-ExtraBold.ttf", 56.0f},
    {Face::Heading, "assets/fonts/BigShouldersDisplay-ExtraBold.ttf", 104.0f},
    {Face::Body, "assets/fonts/Barlow-Medium.ttf", 20.0f},
    {Face::Body, "assets/fonts/Barlow-Medium.ttf", 36.0f},
    {Face::Card, "assets/fonts/LiberationSerif-Regular.ttf", 22.0f},
    {Face::Card, "assets/fonts/LiberationSerif-Regular.ttf", 40.0f},
}};

}  // namespace

void load() {
  ImFontAtlas* atlas = ImGui::GetIO().Fonts;
  if (atlas->Fonts.empty()) atlas->AddFontDefault();
  for (Baked& b : baked) {
    if (!std::filesystem::exists(b.file)) {
      Logger::error(std::string("Font not found: ") + b.file);
      continue;
    }
    b.font = atlas->AddFontFromFileTTF(b.file, b.pixels, nullptr,
                                       atlas->GetGlyphRangesDefault());
  }
}

ImFont* pick(Face face, float size) {
  const float pixels = size * ImGui::GetIO().DisplayFramebufferScale.y;
  ImFont* best = nullptr;
  for (const Baked& b : baked) {
    if (b.face != face || !b.font) continue;
    best = b.font;
    if (b.pixels >= pixels * 0.95f) break;
  }
  return best ? best : ImGui::GetFont();
}

ImVec2 measure(Face face, float size, const char* words, float wrap) {
  return pick(face, size)->CalcTextSizeA(size, FLT_MAX, wrap, words);
}

ImVec2 text(ImDrawList* list, Face face, float size, ImVec2 at, ImU32 colour,
            const char* words, float align, float wrap) {
  ImFont* font = pick(face, size);
  const ImVec2 room = font->CalcTextSizeA(size, FLT_MAX, wrap, words);
  at.x -= room.x * align;
  const int alpha = static_cast<int>((colour >> IM_COL32_A_SHIFT) & 0xFF);
  const ImU32 dark = IM_COL32(8, 5, 10, alpha * 5 / 12);
  const float d = 1.0f;
  for (const ImVec2 off : {ImVec2(-d, 0), ImVec2(d, 0), ImVec2(0, -d),
                           ImVec2(0, d), ImVec2(0, d * 2)}) {
    list->AddText(font, size, ImVec2(at.x + off.x, at.y + off.y), dark, words,
                  nullptr, wrap);
  }
  list->AddText(font, size, at, colour, words, nullptr, wrap);
  return room;
}

}  // namespace UiFonts
