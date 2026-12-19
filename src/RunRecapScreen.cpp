#include "RunRecapScreen.h"

#include <cmath>
#include <cstdint>
#include <vector>

#include "ArenaData.h"
#include "ArenaDraw.h"
#include "CharacterRegistry.h"
#include "IntroShot.h"
#include "MatchDirector.h"
#include "Text.h"
#include "Texture.h"
#include "TextureManager.h"
#include "TitleScreen.h"

using namespace ArenaDraw;

namespace RunRecapScreen {

namespace {

const ImU32 MUTED = IM_COL32(170, 178, 200, 255);
const ImU32 WHITE = IM_COL32(240, 244, 255, 255);
const ImU32 GOLD = IM_COL32(255, 205, 92, 255);

void panel(ImDrawList* dl, ImVec2 a, ImVec2 b, float alpha) {
  dl->AddRectFilled(a, b, IM_COL32(14, 16, 26, static_cast<int>(255 * alpha)),
                    6.0f);
  dl->AddRect(a, b, IM_COL32(255, 255, 255, 36), 6.0f);
}

// Text no wider than maxW: the size shrinks to fit, never below 11.
void fit(ImDrawList* dl, ImVec2 pos, ImU32 colour, float size,
         const std::string& str, float maxW, bool centered = false) {
  ImFont* font = ImGui::GetFont();
  while (size > 11.0f &&
         font->CalcTextSizeA(size, 10000.0f, 0.0f, str.c_str()).x > maxW) {
    size -= 1.0f;
  }
  text(dl, pos, colour, size, str.c_str(), centered);
}

std::string clockText(float seconds) {
  const int total = static_cast<int>(std::ceil(std::max(0.0f, seconds)));
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "%d:%02d", total / 60, total % 60);
  return buffer;
}

Texture* portraitOf(uint32_t characterId) {
  const CharacterDefinition* def =
      CharacterRegistry::instance().getCharacter(characterId);
  if (!def) return nullptr;
  Texture* tex = TextureManager::instance().get(def->getCharacterPortraitPath());
  return tex && tex->isLoaded() ? tex : nullptr;
}

std::string heroName(uint32_t characterId) {
  const Arena::KitInfo* kit = Arena::kitInfo(characterId);
  return kit ? kit->name : "...";
}

// A small tag in a box: YOU, CPU.
void tag(ImDrawList* dl, ImVec2 at, ImU32 colour, const char* label) {
  ImFont* font = ImGui::GetFont();
  const float size = 12.0f;
  const ImVec2 extent = font->CalcTextSizeA(size, 10000.0f, 0.0f, label);
  dl->AddRectFilled(at, ImVec2(at.x + extent.x + 12.0f, at.y + 18.0f),
                    IM_COL32(8, 9, 16, 230), 3.0f);
  dl->AddRect(at, ImVec2(at.x + extent.x + 12.0f, at.y + 18.0f), colour, 3.0f);
  dl->AddText(font, size, ImVec2(at.x + 6.0f, at.y + 2.0f), colour, label);
}

// A number with the hero's share of the crew's total under it.
void stat(ImDrawList* dl, float x, float y, uint32_t value, uint64_t crew,
          Rgb colour, float width, float height) {
  const std::string str = grouped(value);
  fit(dl, ImVec2(x, y), value == 0 ? MUTED : WHITE, 24.0f, str, width);
  bar(dl, ImVec2(x, y + 32.0f), width, 7.0f, share(value, crew),
      rgba(colour, 1.0f), IM_COL32(255, 255, 255, 30));
  (void)height;
}

}  // namespace

void draw(const RunRecapPacket& recap, uint32_t localId, float shownS,
          ImVec2 windowSize, ImVec2 framebufferScale) {
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const float fade = std::min(1.0f, shownS / 0.35f);
  const float W = windowSize.x;

  // The title's picture, dimmed: the world is dark and quiet; the heroes and
  // their numbers are the bright things.
  Arena::Intro::drawTitlePicture(dl, windowSize, framebufferScale);
  dl->AddRectFilled(ImVec2(0, 0), windowSize,
                    IM_COL32(4, 5, 12, static_cast<int>(212 * fade)));

  const float a = fade;
  auto alpha = [a](ImU32 c) { return withAlpha(c, a); };

  // Header: the run, and its time and deaths.
  text(dl, ImVec2(W * 0.5f, 26.0f), alpha(IM_COL32(140, 255, 160, 255)), 40.0f,
       Text::cstr(Text::Id::RunRecapTitle));
  std::string line = Text::fmt(Text::Id::RunRecapTime,
                               {{"time", clockText(recap.clock)}});
  line += "      ";
  line += recap.deaths == 0
              ? Text::get(Text::Id::RunRecapNoDeaths)
              : Text::fmt(Text::Id::HudInstanceDeaths,
                          {{"deaths", static_cast<int>(recap.deaths)},
                           {"penalty",
                            static_cast<int>(recap.deaths *
                                             Arena::Tuning::Inst::DEATH_PENALTY_S)}});
  fit(dl, ImVec2(W * 0.5f, 78.0f), alpha(WHITE), 22.0f, line, W - 200.0f, true);

  // The table: a panel, a header row, a row per hero, then the crew.
  const float left = 90.0f, right = W - 90.0f;
  const float colDamage = 560.0f, colHealing = 840.0f, colDeaths = right - 56.0f;
  const float colW = 230.0f;
  const float top = 140.0f;
  panel(dl, ImVec2(left, top - 12.0f), ImVec2(right, top + TABLE_H + 62.0f),
        0.70f * a);
  text(dl, ImVec2(colDamage, top - 6.0f), alpha(MUTED), 13.0f,
       Text::cstr(Text::Id::RunRecapColDamage), false);
  text(dl, ImVec2(colHealing, top - 6.0f), alpha(MUTED), 13.0f,
       Text::cstr(Text::Id::RunRecapColHealing), false);
  text(dl, ImVec2(colDeaths, top - 6.0f), alpha(MUTED), 13.0f,
       Text::cstr(Text::Id::RunRecapColDeaths), true);

  // The crew's totals are the server's, over every hero that took part: with
  // more heroes than rows they are more than the rows add up to.
  const uint64_t crewDamage = recap.crewDamage, crewHealing = recap.crewHealing;

  const int n = static_cast<int>(recap.rows.size());
  const float rowH = rowHeight(n);
  const float portrait = std::min(64.0f, rowH - 10.0f);
  for (int i = 0; i < n; i++) {
    const RunRecapRow& r = recap.rows[i];
    const float y = top + 16.0f + i * rowH;
    const Arena::KitInfo* kit = Arena::kitInfo(r.characterId);
    const Rgb role = crewRgb(r.characterId);
    const bool me = r.playerId == localId && !r.cpu;
    // The row's panel, with the role's strip down the left edge.
    dl->AddRectFilled(ImVec2(left + 10.0f, y), ImVec2(right - 10.0f, y + rowH - 6.0f),
                      IM_COL32(20, 23, 36, static_cast<int>(210 * a)), 5.0f);
    dl->AddRectFilled(ImVec2(left + 10.0f, y), ImVec2(left + 14.0f, y + rowH - 6.0f),
                      rgba(role, a), 5.0f, ImDrawFlags_RoundCornersLeft);
    if (me) {
      dl->AddRect(ImVec2(left + 10.0f, y), ImVec2(right - 10.0f, y + rowH - 6.0f),
                  alpha(GOLD), 5.0f, 0, 1.5f);
    }
    // Portrait: head and shoulders, as on the crew frames.
    const ImVec2 pa(left + 24.0f, y + (rowH - 6.0f - portrait) * 0.5f);
    const ImVec2 pb(pa.x + portrait, pa.y + portrait);
    dl->AddRectFilled(pa, pb, IM_COL32(6, 7, 12, 255), 4.0f);
    if (Texture* tex = portraitOf(r.characterId)) {
      dl->AddImageRounded((ImTextureID)(intptr_t)tex->getID(), pa, pb,
                          ImVec2(0.22f, 0.02f), ImVec2(0.78f, 0.50f),
                          alpha(IM_COL32_WHITE), 4.0f);
    }
    dl->AddRect(pa, pb, rgba(role, a), 4.0f, 0, 1.5f);

    // Name, role, and who is behind it.
    const float tx = pb.x + 14.0f;
    const float mid = y + (rowH - 6.0f) * 0.5f;
    const float nameSize = rowH >= 60.0f ? 24.0f : 18.0f;
    fit(dl, ImVec2(tx, mid - nameSize * 0.5f - (rowH >= 60.0f ? 12.0f : 6.0f)),
        alpha(WHITE), nameSize, heroName(r.characterId), colDamage - tx - 24.0f);
    const float lineY = mid + (rowH >= 60.0f ? 8.0f : 2.0f);
    const char* roleName = kit ? Arena::archetypeName(kit->archetype) : "";
    text(dl, ImVec2(tx, lineY), alpha(rgba(role, 1.0f)), 14.0f, roleName, false);
    float tagX = tx + ImGui::GetFont()->CalcTextSizeA(14.0f, 10000.0f, 0.0f, roleName).x + 12.0f;
    if (me) {
      tag(dl, ImVec2(tagX, lineY - 1.0f), alpha(GOLD), Text::cstr(Text::Id::RunRecapYou));
      tagX += 52.0f;
    }
    if (r.cpu) {
      tag(dl, ImVec2(tagX, lineY - 1.0f), alpha(MUTED), Text::cstr(Text::Id::RunRecapCpu));
    }

    const float sy = mid - 20.0f;
    stat(dl, colDamage, sy, r.damage, crewDamage, role, colW, rowH);
    stat(dl, colHealing, sy, r.healing, crewHealing, role, colW, rowH);
    text(dl, ImVec2(colDeaths, sy), alpha(r.deaths == 0 ? MUTED : IM_COL32(255, 140, 120, 255)),
         24.0f, std::to_string(r.deaths).c_str());
  }

  // The crew: what everyone gave together, under a rule.
  const float cy = top + 16.0f + n * rowH + 2.0f;
  dl->AddLine(ImVec2(left + 20.0f, cy), ImVec2(right - 20.0f, cy),
              alpha(IM_COL32(255, 255, 255, 60)));
  text(dl, ImVec2(left + 28.0f, cy + 16.0f), alpha(WHITE), 20.0f,
       Text::cstr(Text::Id::RunRecapCrew), false);
  if (recap.more > 0) {
    const float labelW = ImGui::GetFont()->CalcTextSizeA(
        20.0f, 10000.0f, 0.0f, Text::cstr(Text::Id::RunRecapCrew)).x;
    text(dl, ImVec2(left + 28.0f + labelW + 10.0f, cy + 21.0f), alpha(MUTED), 13.0f,
         Text::fmt(Text::Id::RunRecapMore,
                   {{"count", static_cast<int>(recap.more)}}).c_str(), false);
  }
  text(dl, ImVec2(colDamage, cy + 14.0f), alpha(WHITE), 24.0f,
       grouped(static_cast<uint32_t>(std::min<uint64_t>(crewDamage, UINT32_MAX))).c_str(), false);
  text(dl, ImVec2(colHealing, cy + 14.0f), alpha(WHITE), 24.0f,
       grouped(static_cast<uint32_t>(std::min<uint64_t>(crewHealing, UINT32_MAX))).c_str(), false);
  text(dl, ImVec2(colDeaths, cy + 14.0f), alpha(WHITE), 24.0f,
       std::to_string(recap.deaths).c_str());

  // Each role's moment, only if it happened.
  struct Line {
    std::string str;
    Rgb colour;
  };
  std::vector<Line> lines;
  auto nameOf = [&](uint32_t id) -> std::string {
    for (const RunRecapRow& r : recap.rows) {
      if (r.playerId == id) return heroName(r.characterId);
    }
    return std::string();
  };
  for (const RunRecapMoment& m : recap.moments) {
    const std::string who = nameOf(m.heroId);
    if (who.empty()) continue;
    switch (m.kind) {
      case RoleMoment::Burst:
        lines.push_back({Text::fmt(Text::Id::RunRecapMomentBurst,
                                   {{"name", who}, {"damage", grouped(m.value)}}),
                         archetypeRgb(Arena::Archetype::Striker)});
        break;
      case RoleMoment::Save:
        lines.push_back({Text::fmt(Text::Id::RunRecapMomentSave,
                                   {{"name", who}, {"count", static_cast<int>(m.count)}}),
                         archetypeRgb(Arena::Archetype::Winger)});
        break;
      case RoleMoment::Pull:
        lines.push_back({Text::fmt(Text::Id::RunRecapMomentPull,
                                   {{"name", who},
                                    {"count", static_cast<int>(m.value)},
                                    {"seconds", Text::num(m.tenths / 10.0, 1)}}),
                         archetypeRgb(Arena::Archetype::Defender)});
        break;
      case RoleMoment::Play:
        lines.push_back({Text::fmt(Text::Id::RunRecapMomentPlay,
                                   {{"name", who}, {"count", static_cast<int>(m.count)}}),
                         archetypeRgb(Arena::Archetype::Playmaker)});
        break;
      default:
        break;
    }
  }
  if (!lines.empty()) {
    const float my = top + TABLE_H + 74.0f;
    text(dl, ImVec2(left, my), alpha(MUTED), 13.0f,
         Text::cstr(Text::Id::RunRecapMoments), false);
    const float colWidth = (right - left) * 0.5f - 12.0f;
    for (size_t i = 0; i < lines.size(); i++) {
      const float x = left + (i % 2) * (colWidth + 24.0f);
      const float y = my + 22.0f + (i / 2) * 26.0f;
      dl->AddCircleFilled(ImVec2(x + 6.0f, y + 10.0f), 5.0f, rgba(lines[i].colour, a));
      fit(dl, ImVec2(x + 20.0f, y), alpha(WHITE), 18.0f, lines[i].str, colWidth - 24.0f);
    }
  }

  // "Press any button": once the guard has passed.
  const float guardS = Title::RecapGate::GRACE_MS / 1000.0f;
  if (shownS >= guardS) {
    const float pa = Title::promptAlpha(shownS - guardS) * std::min(1.0f, (shownS - guardS) / 0.4f);
    text(dl, ImVec2(W * 0.5f, windowSize.y - 34.0f),
         withAlpha(IM_COL32(235, 242, 255, 255), pa), 20.0f,
         Text::cstr(Text::Id::MenuPressAnyKey));
  }
}

}  // namespace RunRecapScreen
