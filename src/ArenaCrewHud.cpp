// The crew at a glance (issue #89, lane D: targeting and clarity):
//
//   D2 (#103) a frame per crewmate down the left of the HUD, clickable.
//   D3 (#104) rolling damage / heal counters by each hero, Isaac's Blessing
//             as a column of light, Lifeline's bond with a channel bar.
//   D4 (#105) an arrow at the screen edge toward a crewmate in trouble, and
//             the one-key help call (G) drawn where it was made.
//
// Pillar: Clarity first (docs/design/PILLARS.md), in service of Comradery:
// you can only help a crewmate you can see is in trouble.

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "ArenaDraw.h"
#include "ArenaView.h"
#include "CharacterRegistry.h"
#include "ClientPrediction.h"
#include "EffectTracker.h"
#include "EventBus.h"
#include "HeroArt.h"
#include "Logger.h"
#include "MilesTerminalUi.h"
#include "PadState.h"
#include "Text.h"
#include "Texture.h"
#include "TextureManager.h"
#include "WadeTrackerUi.h"
#include "config/MinaConfig.h"
#include "config/ScreenConfig.h"
#include "config/WadeConfig.h"

using namespace ArenaDraw;

namespace {

constexpr float SCREEN_W = static_cast<float>(Config::Screen::WIDTH);
constexpr float SCREEN_H = static_cast<float>(Config::Screen::HEIGHT);

// Crew frames: down the left edge, under the top of the screen.
constexpr float FRAME_X = 10.0f;
constexpr float FRAME_TOP = 92.0f;
constexpr float FRAME_W = 214.0f;
constexpr float FRAME_H = 56.0f;
constexpr float FRAME_GAP = 6.0f;
constexpr float PORTRAIT = 48.0f;
constexpr float BIG_HIT_FLASH_MS = 450.0f;

// A crewmate at or under this share of health is "low": their frame bar
// turns red and, off screen, an arrow points to them.
constexpr float LOW_HEALTH = 0.40f;
// Edge arrows sit this far in from the screen's edge.
constexpr float EDGE_INSET = 44.0f;

constexpr float ECHO_SPARKLE_MS = 650.0f;

// Isaac's gold (his rim light, tools/sprite_forge/actors/isaac.py).
constexpr Rgb GOLD = {1.0f, 0.80f, 0.36f};
constexpr Rgb HELP = {1.0f, 0.58f, 0.22f};
// Mina's lit fuse: her C4 ball's Heat (MINA_KIT.md).
constexpr Rgb FUSE = {1.0f, 0.42f, 0.12f};
// Penalty's window on them, and what cashes it in. Never on the floor.
constexpr Rgb PRIMED = {1.0f, 0.10f, 0.08f};

ImU32 healthColour(float fraction) {
  // Red exactly when the crew is told they are low (the edge arrow).
  if (fraction <= 0.40f) return IM_COL32(240, 70, 60, 255);
  if (fraction <= 0.65f) return IM_COL32(240, 200, 70, 255);
  return IM_COL32(90, 220, 110, 255);
}

const CharacterDefinition* heroDef(uint32_t characterId) {
  return CharacterRegistry::instance().getCharacter(characterId);
}

// A four-pointed sparkle.
void sparkle(ImDrawList* dl, ImVec2 c, float r, ImU32 colour) {
  if (r < 0.5f) return;
  float w = r * 0.28f;
  ImVec2 pts[8] = {{c.x, c.y - r},     {c.x + w, c.y - w}, {c.x + r, c.y},
                   {c.x + w, c.y + w}, {c.x, c.y + r},     {c.x - w, c.y + w},
                   {c.x - r, c.y},     {c.x - w, c.y - w}};
  dl->AddConvexPolyFilled(pts, 8, colour);
}

}  // namespace

// ---------------------------------------------------------------------------
// D2: crew frames
// ---------------------------------------------------------------------------

void ArenaView::drawCrewFrames() {
  crewFramesBottom = 0.0f;
  const uint32_t me = localId();
  // You first (your own frame lets you pick yourself, as ally abilities
  // can), then the crew in join order, so frames never swap places.
  std::vector<uint32_t> crew;
  for (const auto& [id, view] : arena->players()) {
    if (view.state.characterId != 0) crew.push_back(id);
  }
  if (crew.empty()) return;
  std::sort(crew.begin(), crew.end(), [me](uint32_t a, uint32_t b) {
    if ((a == me) != (b == me)) return a == me;
    return a < b;
  });
  if (crew.size() > static_cast<size_t>(MATCH_MAX_PLAYERS)) {
    crew.resize(MATCH_MAX_PLAYERS);
  }

  // Who carries an Isaac's lantern (any Isaac in the crew), not himself.
  std::vector<uint32_t> blessed;
  for (const auto& [id, view] : arena->players()) {
    if (view.state.characterId == Arena::CharacterId::Isaac &&
        view.state.linkId != 0 && view.state.linkId != id) {
      blessed.push_back(view.state.linkId);
    }
  }

  const float height = crew.size() * (FRAME_H + FRAME_GAP);
  crewFramesBottom = FRAME_TOP + height;
  // A borderless window only as big as the frames, so a click on a frame
  // is the HUD's (Window.cpp keeps it from the game) and a click anywhere
  // else still reaches the world.
  ImGui::SetNextWindowPos(ImVec2(FRAME_X - 2.0f, FRAME_TOP - 2.0f));
  ImGui::SetNextWindowSize(ImVec2(FRAME_W + 4.0f, height + 4.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::Begin("##crewframes", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoFocusOnAppearing |
                   ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
  ImDrawList* dl = ImGui::GetWindowDrawList();

  for (size_t i = 0; i < crew.size(); i++) {
    const uint32_t id = crew[i];
    const ArenaClient::PlayerView& view = arena->players().at(id);
    const PlayerState& state = view.state;
    const Arena::KitInfo* kit = Arena::kitInfo(state.characterId);
    const CharacterDefinition* def = heroDef(state.characterId);
    const auto archetype = kit ? Arena::shownRole(*kit, state.resource)
                               : Arena::Archetype::Playmaker;
    const Rgb role = kit ? archetypeRgb(archetype) : Rgb{0.7f, 0.7f, 0.7f};
    const bool dead =
        state.health <= 0.0f || (state.flags & PlayerFlags::Dead) != 0;
    const float fraction =
        std::max(0.0f, state.health) / std::max(1.0f, state.maxHealth);
    const bool isBlessed =
        std::find(blessed.begin(), blessed.end(), id) != blessed.end();
    const ArenaClient::HelpPing* ping = arena->helpPingFrom(id);

    ImVec2 a(FRAME_X, FRAME_TOP + i * (FRAME_H + FRAME_GAP));
    ImVec2 b(a.x + FRAME_W, a.y + FRAME_H);
    ImGui::SetCursorScreenPos(a);
    ImGui::PushID(static_cast<int>(id));
    if (ImGui::InvisibleButton("frame", ImVec2(FRAME_W, FRAME_H))) {
      // Selection itself is issue #102's: the HUD reports the click.
      EventBus::instance().publish(AllyFrameClickedEvent{id});
      Logger::info("Crew frame clicked: player " + std::to_string(id));
      frameClickedId = id;
      frameClickedAt = timeSeconds;
      // A dead crewmate's frame opens their death recap (again: shuts it).
      if (dead)
        recapHeroId = recapHeroId == id ? 0 : id;
    }
    const bool hovered = ImGui::IsItemHovered();
    if (hovered && dead) {
      ImGui::SetTooltip("%s", Text::cstr(Text::Id::RecapOpenHint));
    }
    if (hovered && prediction) prediction->noteFrameHover(id);
    ImGui::PopID();

    // Panel, with the archetype's strip down its left edge.
    dl->AddRectFilled(a, b, IM_COL32(14, 16, 26, hovered ? 225 : 195), 5.0f);
    dl->AddRectFilled(a, ImVec2(a.x + 4.0f, b.y),
                      rgba(role, dead ? 0.4f : 1.0f), 5.0f,
                      ImDrawFlags_RoundCornersLeft);

    // The hero's face.
    const ImVec2 pa = HeroArt::snap(ImVec2(a.x + 9.0f, a.y + 4.0f));
    ImVec2 pb(pa.x + PORTRAIT, pa.y + PORTRAIT);
    dl->AddRectFilled(pa, pb, IM_COL32(6, 7, 12, 255), 4.0f);
    const ImU32 tint = dead ? IM_COL32(95, 95, 105, 255) : IM_COL32_WHITE;
    if (def && !HeroArt::drawFace(dl, def->name, pa, PORTRAIT, tint, 4.0f)) {
      text(dl, ImVec2(pa.x + PORTRAIT * 0.5f, pa.y + 16.0f), rgba(role, 1.0f),
           18.0f, def->name.substr(0, 1).c_str());
    }
    dl->AddRect(pa, pb, isBlessed ? rgba(GOLD, 1.0f) : rgba(role, 0.9f), 4.0f,
                0, isBlessed ? 2.5f : 1.5f);
    if (isBlessed) {
      // The Blessing: a gold star on the portrait's corner, and a sparkle
      // each time a heal echoes to them.
      sparkle(dl, ImVec2(pb.x - 4.0f, pa.y + 4.0f), 7.0f, rgba(GOLD, 1.0f));
      if (view.echoMs < ECHO_SPARKLE_MS) {
        float u = view.echoMs / ECHO_SPARKLE_MS;
        for (int k = 0; k < 5; k++) {
          float ang = k * 1.2566f + 0.4f;
          ImVec2 c(pa.x + PORTRAIT * 0.5f + std::cos(ang) * 30.0f * ease(u),
                   pa.y + PORTRAIT * 0.5f + std::sin(ang) * 30.0f * ease(u));
          sparkle(dl, c, 5.0f * (1.0f - u) + 1.0f, rgba(GOLD, 1.0f - u));
        }
      }
    }

    // Name, and the role in its colour.
    const float tx = pb.x + 8.0f;
    std::string name = def ? def->name : "...";
    text(dl, ImVec2(tx, a.y + 4.0f),
         id == me ? IM_COL32(255, 230, 140, 255) : IM_COL32(235, 238, 248, 255),
         13.0f, name.c_str(), false);
    if (kit) {
      const char* roleName = Arena::archetypeName(archetype);
      ImVec2 size =
          ImGui::GetFont()->CalcTextSizeA(10.0f, 1000.0f, 0.0f, roleName);
      text(dl, ImVec2(b.x - 8.0f - size.x, a.y + 6.0f), rgba(role, 1.0f), 10.0f,
           roleName, false);
    }

    // Health, with any shield as hatched bonus health after it.
    const float barW = b.x - 8.0f - tx;
    ImVec2 barAt(tx, a.y + 22.0f);
    healthBar(dl, barAt, barW, 11.0f, dead ? 0.0f : state.health,
              state.maxHealth, dead ? 0.0f : state.shield,
              healthColour(fraction));
    // Permadeath: dead for the run; a battle rez can raise them once
    // (Soul Spent: already raised, so dead is gone for good).
    const bool spent = (state.flags & PlayerFlags::SoulSpent) != 0;
    char hp[32];
    if (dead) {
      std::snprintf(hp, sizeof hp, spent ? "GONE" : "DEAD - can be raised");
    } else {
      std::snprintf(hp, sizeof hp, spent ? "%.0f / %.0f  spent" : "%.0f / %.0f",
                    std::ceil(state.health), state.maxHealth);
    }
    text(dl, ImVec2(barAt.x + barW * 0.5f, barAt.y - 1.0f),
         dead ? IM_COL32(255, 110, 100, 255) : IM_COL32(255, 255, 255, 235),
         11.0f, hp);
    if (dead) {
      if (const MatchPlayerState* mp = arena->matchPlayer(id)) {
        if (mp->reviveProgress > 0.0f) {
          bar(dl, ImVec2(barAt.x, barAt.y + 13.0f), barW, 3.0f,
              mp->reviveProgress, IM_COL32(120, 255, 170, 255));
        }
      }
    }

    // Effects on them, left to right by how much they matter.
    if (effects && !dead) {
      effectFx.drawBadges(dl, id, false, ImVec2(tx, a.y + 44.0f),
                          effects->getEffects(id, false), 7, true);
    }

    // A big hit: the frame flashes red and fades.
    if (view.bigHitMs < BIG_HIT_FLASH_MS) {
      float k = 1.0f - view.bigHitMs / BIG_HIT_FLASH_MS;
      dl->AddRectFilled(a, b, IM_COL32(230, 40, 30, static_cast<int>(120 * k)),
                        5.0f);
      dl->AddRect(a, b, IM_COL32(255, 70, 50, static_cast<int>(255 * k)), 5.0f,
                  0, 2.5f);
    }
    // Calling for help: a pulsing orange outline and the word on the card.
    if (ping) {
      float pulse = 0.5f + 0.5f * std::sin(ping->ageMs / 1000.0f * 9.0f);
      float fade = 1.0f - ping->ageMs / ArenaClient::HELP_PING_LIFE_MS;
      dl->AddRect(ImVec2(a.x - 1, a.y - 1), ImVec2(b.x + 1, b.y + 1),
                  rgba(HELP, (0.45f + 0.55f * pulse) * fade), 6.0f, 0, 2.5f);
      text(dl, ImVec2(pa.x + PORTRAIT * 0.5f, pb.y - 12.0f),
           rgba(HELP, std::min(1.0f, 0.5f + fade)), 11.0f, "HELP!");
    }
    // Hover, and a brief confirmation that the click was taken.
    if (hovered) {
      dl->AddRect(a, b, IM_COL32(255, 255, 255, 110), 5.0f, 0, 1.5f);
    }
    if (frameClickedId == id && timeSeconds - frameClickedAt < 0.35f) {
      float k = 1.0f - (timeSeconds - frameClickedAt) / 0.35f;
      dl->AddRect(ImVec2(a.x - 2, a.y - 2), ImVec2(b.x + 2, b.y + 2),
                  IM_COL32(255, 255, 255, static_cast<int>(230 * k)), 6.0f, 0,
                  2.0f);
    }
  }
  ImGui::End();
  ImGui::PopStyleVar(2);
}

// ---------------------------------------------------------------------------
// D4: crewmates in trouble off screen
// ---------------------------------------------------------------------------

void ArenaView::drawCrewEdgeCues() {
  const uint32_t me = localId();
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const ImVec2 centre(SCREEN_W * 0.5f, SCREEN_H * 0.5f);
  // Cards already placed this frame: two crewmates the same way must not
  // hide each other.
  std::vector<ImVec4> placed;

  for (const auto& [id, view] : arena->players()) {
    if (id == me || view.state.characterId == 0) continue;
    const PlayerState& state = view.state;
    const bool dead =
        state.health <= 0.0f || (state.flags & PlayerFlags::Dead) != 0;
    const float fraction =
        std::max(0.0f, state.health) / std::max(1.0f, state.maxHealth);
    const ArenaClient::HelpPing* ping = arena->helpPingFrom(id);
    const bool low = !dead && fraction <= LOW_HEALTH;
    if (!low && !dead && !ping) continue;

    ImVec2 at = toZoomedScreen(view.x, view.y);
    // On screen they speak for themselves (bar, badges, HELP! overhead).
    if (at.x > 0.0f && at.x < SCREEN_W && at.y > 30.0f && at.y < SCREEN_H) {
      continue;
    }
    float dx = at.x - centre.x, dy = at.y - centre.y;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0f) continue;
    dx /= len;
    dy /= len;
    // Where the line from the centre toward them leaves the inset screen.
    float tx = std::fabs(dx) > 1e-4f
                   ? (SCREEN_W * 0.5f - EDGE_INSET) / std::fabs(dx)
                   : 1e9f;
    float ty = std::fabs(dy) > 1e-4f
                   ? (SCREEN_H * 0.5f - EDGE_INSET) / std::fabs(dy)
                   : 1e9f;
    float t = std::min(tx, ty);
    ImVec2 tip(centre.x + dx * t, centre.y + dy * t);
    // Never under the crew frames: slide out to their right.
    if (crewFramesBottom > 0.0f && tip.x < FRAME_X + FRAME_W + 30.0f &&
        tip.y < crewFramesBottom + 20.0f) {
      tip.x = FRAME_X + FRAME_W + 30.0f;
    }

    // Colour says why: orange = called for help, red = low or down.
    const float pulse =
        0.5f + 0.5f * std::sin(timeSeconds * (ping ? 9.0f : 5.0f));
    Rgb why = ping ? HELP : Rgb{1.0f, 0.30f, 0.25f};
    ImU32 colour = rgba(why, 0.75f + 0.25f * pulse);

    // The card beside it, on the side toward the middle of the screen.
    const float cw = 112.0f, ch = 44.0f;
    ImVec2 ca(tip.x - dx * 14.0f - cw * 0.5f - dx * cw * 0.5f,
              tip.y - dy * 14.0f - ch * 0.5f - dy * ch * 0.5f);
    // Slide along the edge (down a side, across the top or bottom) past
    // any card already there.
    const bool sideEdge = tx <= ty;
    for (int tries = 0; tries < 8; tries++) {
      bool clash = false;
      for (const ImVec4& o : placed) {
        if (ca.x < o.z + 4 && ca.x + cw + 4 > o.x && ca.y < o.w + 4 &&
            ca.y + ch + 4 > o.y) {
          clash = true;
          if (sideEdge) {
            ca.y = o.w + 6.0f;
          } else {
            ca.x = o.z + 6.0f;
          }
        }
      }
      if (!clash) break;
    }
    ca.x = std::max(4.0f, std::min(SCREEN_W - cw - 4.0f, ca.x));
    ca.y = std::max(4.0f, std::min(SCREEN_H - ch - 4.0f, ca.y));
    ImVec2 cb(ca.x + cw, ca.y + ch);
    placed.push_back(ImVec4(ca.x, ca.y, cb.x, cb.y));
    // The arrow stays beside its card when the card had to slide.
    if (sideEdge) {
      tip.y = ca.y + ch * 0.5f;
    } else {
      tip.x = ca.x + cw * 0.5f;
    }
    // The arrow.
    const float size = 16.0f + 3.0f * pulse;
    ImVec2 nx(-dy, dx);
    ImVec2 head(tip.x + dx * size, tip.y + dy * size);
    ImVec2 l(tip.x + nx.x * size * 0.7f, tip.y + nx.y * size * 0.7f);
    ImVec2 r(tip.x - nx.x * size * 0.7f, tip.y - nx.y * size * 0.7f);
    dl->AddTriangleFilled(
        ImVec2(head.x + 1.5f, head.y + 1.5f), ImVec2(l.x + 1.5f, l.y + 1.5f),
        ImVec2(r.x + 1.5f, r.y + 1.5f), IM_COL32(0, 0, 0, 200));
    dl->AddTriangleFilled(head, l, r, colour);
    dl->AddTriangle(head, l, r, IM_COL32(0, 0, 0, 230), 1.5f);

    dl->AddRectFilled(ca, cb, IM_COL32(14, 16, 26, 215), 5.0f);
    dl->AddRect(ca, cb, colour, 5.0f, 0, 2.0f);
    const CharacterDefinition* def = heroDef(state.characterId);
    const char* status = Text::cstr(dead ? Text::Id::CrewDown
                                    : (ping ? Text::Id::CrewHelp
                                            : Text::Id::CrewLow));
    char line[48];
    std::snprintf(line, sizeof line, "%s",
                  Text::fmt(Text::Id::CrewCardLine,
                            {{"hero", def ? def->name.c_str() : "?"},
                             {"status", status}})
                      .c_str());
    text(dl, ImVec2(ca.x + 6.0f, ca.y + 3.0f), IM_COL32(240, 242, 250, 255),
         12.0f, line, false);
    bar(dl, ImVec2(ca.x + 6.0f, ca.y + 19.0f), cw - 12.0f, 6.0f,
        dead ? 0.0f : fraction, healthColour(fraction));
    if (effects && !dead) {
      effectFx.drawBadges(dl, id, false, ImVec2(ca.x + 6.0f, ca.y + 35.0f),
                          effects->getEffects(id, false), 5, true);
    }
  }
}

// ---------------------------------------------------------------------------
// D3 + D4 in the world: Blessing, Lifeline, help calls
// ---------------------------------------------------------------------------

namespace {
// How tall a hero stands in 1x layout pixels (as the overhead bar uses).
float standHeight(float pivotY, bool hasActor) {
  return hasActor ? pivotY * 0.82f : 60.0f;
}
}  // namespace

void ArenaView::drawCrewWorld(ImDrawList* dl) {
  const uint32_t me = localId();
  auto positionOf = [&](uint32_t id, float& x, float& y) {
    if (id == me) return localPosition(x, y);
    auto it = arena->players().find(id);
    if (it == arena->players().end()) return false;
    x = it->second.x;
    y = it->second.y;
    return true;
  };
  auto heightOf = [&](uint32_t characterId) {
    const CharacterDefinition* def = heroDef(characterId);
    const ActorSheet* actor = def ? actorFor(def->name) : nullptr;
    return standHeight(actor ? static_cast<float>(actor->pivotY) : 0.0f,
                       actor != nullptr);
  };

  for (const auto& [id, view] : arena->players()) {
    if (view.state.characterId != Arena::CharacterId::Isaac) continue;
    const PlayerState& isaac = view.state;

    if (isaac.health <= 0.0f) continue;
    // The lantern (ISAAC_KIT.md): a pool of light on the floor where it
    // reaches, the canister itself (on its bearer's shoulder, or standing on
    // the ground), filled as high as its Light. A stored Sanctuary rings it;
    // a stored Last Light stands over it as a thin white shaft.
    float lx = isaac.kitX, ly = isaac.kitY;
    float lift = 0.0f;
    if (isaac.linkId != 0) {
      auto bearer = arena->players().find(isaac.linkId);
      if (bearer == arena->players().end() ||
          !positionOf(isaac.linkId, lx, ly)) {
        continue;
      }
      lift = heightOf(bearer->second.state.characterId) * 1.05f;
    }
    if (!inSight(lx, ly)) continue;
    const bool dawn = (isaac.kitMode & Arena::Tuning::ISAAC_DAWN_BIT) != 0;
    const float full =
        std::clamp(isaac.propX / Arena::Tuning::ISAAC_LIGHT_MAX, 0.0f, 1.0f);
    const float breathe = 0.85f + 0.15f * std::sin(timeSeconds * 2.4f);
    ImVec2 feet = toScreen(lx, ly);
    const float r = Arena::Tuning::ISAAC_LANTERN_RADIUS;
    dl->AddEllipseFilled(
        feet, ImVec2(r, r * 0.5f),
        rgba(GOLD, (0.05f + 0.10f * full + (dawn ? 0.08f : 0.0f)) * breathe),
        0.0f, 48);
    dl->AddEllipse(feet, ImVec2(r, r * 0.5f), rgba(GOLD, 0.35f + 0.3f * full),
                   0.0f, 48, dawn ? 2.5f : 1.5f);
    // The canister.
    ImVec2 c(feet.x, feet.y - lift - 14.0f);
    const ImVec2 half(7.0f, 12.0f);
    dl->AddCircleFilled(c, 16.0f + 10.0f * full,
                        rgba(GOLD, (0.10f + 0.25f * full) * breathe));
    dl->AddRectFilled(ImVec2(c.x - half.x, c.y - half.y),
                      ImVec2(c.x + half.x, c.y + half.y),
                      IM_COL32(40, 28, 18, 235), 3.0f);
    const float level = (2.0f * half.y - 4.0f) * full;
    if (level > 0.5f) {
      dl->AddRectFilled(
          ImVec2(c.x - half.x + 2.0f, c.y + half.y - 2.0f - level),
          ImVec2(c.x + half.x - 2.0f, c.y + half.y - 2.0f), rgba(GOLD, 0.95f),
          2.0f);
    }
    dl->AddRect(ImVec2(c.x - half.x, c.y - half.y),
                ImVec2(c.x + half.x, c.y + half.y), IM_COL32(15, 10, 8, 255),
                3.0f, 0, 2.0f);
    if (isaac.kitMode & Arena::Tuning::ISAAC_STORED_SANCTUARY_BIT) {
      dl->AddCircle(c, 20.0f, rgba(GOLD, 0.9f * breathe), 24, 2.5f);
    }
    if (isaac.kitMode & Arena::Tuning::ISAAC_STORED_LAST_LIGHT_BIT) {
      dl->AddRectFilledMultiColor(ImVec2(c.x - 3.0f, c.y - 70.0f),
                                  ImVec2(c.x + 3.0f, c.y - half.y),
                                  IM_COL32(255, 250, 230, 0),
                                  IM_COL32(255, 250, 230, 0),
                                  IM_COL32(255, 250, 230, 220),
                                  IM_COL32(255, 250, 230, 220));
    }
  }

  for (const auto& [id, view] : arena->players()) {
    if (view.state.characterId != Arena::CharacterId::Mina) continue;
    const PlayerState& mina = view.state;
    if (mina.health <= 0.0f) continue;
    // Mina's ball (MINA_KIT.md). Away from her it shows the blast Detonate
    // would make there; at her feet it sits at her instep. The fuse burns
    // brighter with Heat, a pip per point over it. Coming back, a ring
    // closes on her feet and turns white when a Kick now is Perfect.
    using namespace Arena::Tuning;
    namespace M = Config::Mina;
    const uint8_t ball = mina.kitMode & MINA_BALL_MASK;
    const int heat = minaHeat(mina.resource);
    const float full = static_cast<float>(heat) / MINA_HEAT_MAX;
    const bool perfect = (mina.kitMode & MINA_PERFECT_BIT) != 0;
    const bool zone = (mina.kitMode & MINA_ZONE_BIT) != 0;
    float fx = mina.x, fy = mina.y;
    positionOf(id, fx, fy);
    const ImVec2 feet = toScreen(fx, fy);
    auto pips = [&](ImVec2 c, int n, float r) {
      for (int i = 0; i < MINA_HEAT_MAX; i++) {
        const int row = i / 5, col = i % 5;
        const ImVec2 pc(c.x + (col - 2) * (r * 2.6f), c.y - row * (r * 2.6f));
        dl->AddCircleFilled(pc, r, IM_COL32(20, 16, 14, 200));
        if (i < n) dl->AddCircleFilled(pc, r * 0.8f, rgba(FUSE, 1.0f));
      }
    };
    // `lift`: how high over its spot on the ground (its shadow stays there).
    auto drawBall = [&](ImVec2 at, float lift, float br, float glow, int n,
                        bool big, float dx, float dy, bool rolling) {
      const float flicker =
          0.5f + 0.5f * std::sin(timeSeconds * (10.0f + 30.0f * glow));
      const ImVec2 c(at.x, at.y - br - lift);
      const float sr = br * (1.0f - 0.4f * std::min(1.0f, lift / 150.0f));
      dl->AddEllipseFilled(ImVec2(at.x, at.y + 1.0f), ImVec2(sr, sr * 0.4f),
                           IM_COL32(0, 0, 0, 140), 0.0f, 16);
      dl->AddCircleFilled(c, br + 4.0f + 6.0f * glow,
                          rgba(FUSE, (0.15f + 0.35f * glow) *
                                         (0.7f + 0.3f * flicker)));
      drawMinaBomb(dl, c, br, big, dx, dy, rolling ? timeSeconds : -1.0f);
      dl->AddCircleFilled(ImVec2(c.x + br * 0.35f, c.y - br * 0.85f),
                          2.0f + 2.5f * glow * flicker, rgba(FUSE, 1.0f));
      pips(ImVec2(c.x, c.y - br - 8.0f), n, 3.0f);
    };
    // Penalty's window: the enemy it primed wears a red ring that drains, and
    // the bombs that would catch that enemy count it down, flashing faster as
    // it runs out. One that would not shows nothing.
    const ArenaClient::EnemyView *prey = nullptr;
    if (view.primedMs > 0.0f) {
      auto it = arena->enemies().find(view.primedId);
      if (it != arena->enemies().end() && it->second.hasPosition &&
          !it->second.dying && it->second.state.health > 0.0f)
        prey = &it->second;
    }
    const float primedSeconds = view.primedMs / 1000.0f;
    const float blink =
        0.5f +
        0.5f * std::sin(primedSeconds * (primedSeconds > 1.5f ? 14.0f : 30.0f));
    auto countdown = [&](float wx, float wy, float reach, ImVec2 over) {
      if (!prey || !Ground::inCircle(wx, wy, reach, prey->state.x,
                                     prey->state.y, view.primedRadius))
        return;
      char left[8];
      std::snprintf(left, sizeof(left), "%d",
                    static_cast<int>(std::ceil(primedSeconds)));
      const float size = 38.0f;
      const ImVec2 at(over.x, over.y - size);
      const ImU32 ink = IM_COL32(10, 4, 6, 255);
      for (const ImVec2 d :
           {ImVec2(-3, 0), ImVec2(3, 0), ImVec2(0, -3), ImVec2(0, 3)})
        text(dl, ImVec2(at.x + d.x, at.y + d.y), ink, size, left);
      const Rgb lit = {1.0f, PRIMED.g + 0.75f * blink,
                       PRIMED.b + 0.70f * blink};
      text(dl, at, rgba(lit, 1.0f), size, left);
    };
    if (prey && inSight(prey->x, prey->y)) {
      const ImVec2 p = toScreen(prey->x, prey->y);
      const ImVec2 c(p.x, p.y - 34.0f);
      const float r = 31.0f + 2.0f * blink;
      const float span =
          6.2831853f * std::min(1.0f, view.primedMs / M::PRIME_MS);
      for (int pass = 0; pass < 2; pass++) {
        dl->PathArcTo(c, r, -1.5707963f, -1.5707963f + span, 40);
        dl->PathStroke(pass == 0 ? IM_COL32(10, 4, 6, 220)
                                 : rgba(PRIMED, 0.75f + 0.25f * blink),
                       0, pass == 0 ? 6.0f : 3.0f);
      }
    }
    auto blastRing = [&](ImVec2 at, float r, float glow, bool maxed) {
      dl->AddEllipseFilled(at, ImVec2(r, r * 0.5f),
                           rgba(FUSE, 0.03f + 0.06f * glow), 0.0f, 40);
      dl->AddEllipse(at, ImVec2(r, r * 0.5f), rgba(FUSE, 0.2f + 0.4f * glow),
                     0.0f, 40, maxed ? 3.0f : 1.5f);
    };

    // What just happened to her balls: her foot on one (100 ms after the
    // key), a Perfect, a head. Her own player feels them in the camera.
    MinaView &mv = minaViews[id];
    const bool mine = id == localId();
    if (view.castCount != mv.castCount) {
      mv.castCount = view.castCount;
      if (view.castSlot ==
              static_cast<uint8_t>(Arena::AbilitySlot::Secondary) &&
          view.castVariant > 0) {
        mv.contactAt = timeSeconds + M::KICK_CONTACT_MS / 1000.0f;
        mv.perfect = view.castVariant == 2;
      }
    }
    if (mv.contactAt >= 0.0f && timeSeconds >= mv.contactAt) {
      mv.contactAt = -1.0f;
      if (mine)
        effectFx.kick(mv.perfect ? M::PERFECT_SHAKE : M::KICK_SHAKE);
    }
    // How high a ball is, and its trail (what it does to a head: HeroFx).
    // Returns the lift.
    auto track = [&](MinaBallView &bv, float wx, float wy, bool out,
                     uint8_t trip, float br) {
      const float arc = minaArc(trip);
      float want = out ? M::HEAD_LIFT_PX : 0.0f;
      if (arc >= 0.0f) {
        want = M::HEAD_LIFT_PX * (1.0f - arc) +
               M::ARC_HEIGHT_PX * 4.0f * arc * (1.0f - arc);
      }
      const float dt = ImGui::GetIO().DeltaTime;
      bv.lift += (want - bv.lift) * (1.0f - std::exp(-dt * 30.0f));
      const bool stopped = minaStopped(trip);
      if (stopped && !bv.stopped) {
        bv.stoppedAt = timeSeconds;
        if (mine)
          effectFx.kick(M::HEAD_SHAKE);
      }
      bv.stopped = stopped;
      if (!out && arc < 0.0f) {
        bv.trail.clear();
        return bv.lift;
      }
      bv.trail.push_back({wx, wy, bv.lift, timeSeconds});
      while (!bv.trail.empty() &&
             timeSeconds - bv.trail.front().at > M::TRAIL_SECONDS) {
        bv.trail.pop_front();
      }
      for (size_t i = 1; i < bv.trail.size(); i++) {
        const auto &p = bv.trail[i - 1], &q = bv.trail[i];
        const float fresh = 1.0f - (timeSeconds - q.at) / M::TRAIL_SECONDS;
        ImVec2 a = toScreen(p.x, p.y), b = toScreen(q.x, q.y);
        a.y -= p.lift + br;
        b.y -= q.lift + br;
        dl->AddLine(a, b, rgba(FUSE, 0.65f * fresh), br * 1.6f * fresh);
        dl->AddLine(a, b,
                    IM_COL32(255, 240, 210, static_cast<int>(200 * fresh)),
                    br * 0.6f * fresh);
      }
      return bv.lift;
    };
    // Timing the Kick: a band on the ground around her, the Perfect window
    // drawn to scale, and a ring that closes through it. Kick while the ring
    // is in the band, which lights up white. Once the ring is in the open
    // middle it is too late: the band goes out and the ring dies away grey.
    // `home`: the ball is at her feet, not yet Kicked.
    auto timingZone = [&](MinaBallView &bv, ImVec2 at, uint8_t trip, bool lob,
                          bool home, bool now, const Rgb &colour) {
      const float arc = lob ? minaArc(trip) : -1.0f;
      if (arc >= 0.0f) {
        // A new lob: how long this one takes.
        if (bv.arc < 0.0f || arc < bv.arc) {
          bv.lobMs = M::returnMs(minaRecalled(trip), zone);
        }
        bv.landedAt = -1.0f;
      } else if (now && bv.landedAt < 0.0f) {
        bv.landedAt = timeSeconds;
      }
      bv.arc = arc;
      // Landed and not Kicked: the ring runs on into the hole.
      const bool late = arc < 0.0f && !now && home && mv.contactAt < 0.0f &&
                        bv.landedAt >= 0.0f;
      if (arc < 0.0f && !now && !late) {
        bv.landedAt = -1.0f;
        return;
      }
      const float etaMs = arc >= 0.0f ? (1.0f - arc) * bv.lobMs
                                      : (bv.landedAt - timeSeconds) * 1000.0f;
      const float zr = M::zonePx(zone);
      const float r = std::max(0.0f, M::ringPx(etaMs, zone));
      const float hole = M::ZONE_HOLE_PX;
      if (late) {
        if (r <= 3.0f) {
          bv.landedAt = -1.0f;
          return;
        }
        const float left = std::min(1.0f, r / hole);
        const ImU32 grey =
            IM_COL32(165, 165, 178, static_cast<int>(235 * left));
        dl->AddEllipse(at, ImVec2(zr, zr * 0.45f), grey, 0.0f, 48, 1.5f);
        dl->AddEllipse(at, ImVec2(hole, hole * 0.45f), grey, 0.0f, 48, 1.5f);
        dl->AddEllipse(at, ImVec2(r, r * 0.45f), grey, 0.0f, 32, 3.5f);
        return;
      }
      const ImU32 white = IM_COL32(255, 255, 255, 245);
      // The band's fill, as a strip: its middle stays open.
      const ImU32 fill =
          now ? IM_COL32(255, 255, 255, 90) : rgba(colour, 0.26f);
      constexpr int SEGMENTS = 48;
      for (int i = 0; i < SEGMENTS; i++) {
        const float a = 6.2831853f * static_cast<float>(i) / SEGMENTS;
        const float b = 6.2831853f * static_cast<float>(i + 1) / SEGMENTS;
        auto on = [&](float angle, float radius) {
          return ImVec2(at.x + std::cos(angle) * radius,
                        at.y + std::sin(angle) * radius * 0.45f);
        };
        dl->AddQuadFilled(on(a, hole), on(a, zr), on(b, zr), on(b, hole), fill);
      }
      const ImU32 edge = now ? white : rgba(colour, 0.9f);
      dl->AddEllipse(at, ImVec2(zr, zr * 0.45f), edge, 0.0f, 48, 2.0f);
      dl->AddEllipse(at, ImVec2(hole, hole * 0.45f), edge, 0.0f, 48, 2.0f);
      dl->AddEllipse(at, ImVec2(r, r * 0.45f), now ? white : rgba(colour, 0.9f),
                     0.0f, 48, now ? 4.5f : 3.0f);
    };

    // The Big One: its own ball, Heat and blast.
    if (mina.kitMode & MINA_BIG_BIT) {
      const int bh = minaBigHeat(mina.resource);
      const float bg = static_cast<float>(bh) / MINA_HEAT_MAX;
      // A second ball: at her feet (the side away from her own) until
      // Kicked, then out among them and back like hers.
      const bool atFeet =
          std::hypot(mina.propX - mina.x, mina.propY - mina.y) <= 1.0f;
      const bool bigPerfect = (mina.kitMode & MINA_BIG_PERFECT_BIT) != 0;
      const uint8_t trip = minaTripOf(mina.kitDetail, true);
      const float bigLift =
          track(mv.big, mina.propX, mina.propY, !atFeet, trip, 20.0f);
      // Gold, and on its own side, so the two landings read apart.
      timingZone(mv.big, ImVec2(feet.x - 18.0f, feet.y + 2.0f), trip, !atFeet,
                 atFeet, bigPerfect, GOLD);
      if (inSight(mina.propX, mina.propY)) {
        ImVec2 at = toScreen(mina.propX, mina.propY);
        if (atFeet) {
          at = ImVec2(feet.x - 18.0f, feet.y + 2.0f);
        } else {
          blastRing(at, MINA_BIG_RADIUS + MINA_BIG_RADIUS_PER_HEAT * bh, bg,
                    bh >= MINA_HEAT_MAX);
        }
        drawBall(at, bigLift, atFeet ? 13.0f : 20.0f, bg, bh, true,
                 mina.propX - fx, mina.propY - fy, !atFeet && !mv.big.stopped);
        countdown(mina.propX, mina.propY,
                  MINA_BIG_RADIUS + MINA_BIG_RADIUS_PER_HEAT * bh,
                  ImVec2(at.x, at.y - bigLift - (atFeet ? 44.0f : 58.0f)));
      }
    }
    // Her mark: a bounty reticle over it.
    if (mina.linkId != 0) {
      auto it = arena->enemies().find(mina.linkId);
      if (it != arena->enemies().end() && it->second.hasPosition &&
          inSight(it->second.x, it->second.y)) {
        const ImVec2 m = toScreen(it->second.x, it->second.y);
        const float r = 26.0f + 3.0f * std::sin(timeSeconds * 4.0f);
        dl->AddCircle(ImVec2(m.x, m.y - 30.0f), r, rgba(FUSE, 0.9f), 24, 2.0f);
        for (int k = 0; k < 4; k++) {
          const float a = k * 1.5708f;
          const ImVec2 d(std::cos(a), std::sin(a));
          dl->AddLine(ImVec2(m.x + d.x * (r - 6.0f), m.y - 30.0f + d.y * (r - 6.0f)),
                      ImVec2(m.x + d.x * (r + 8.0f), m.y - 30.0f + d.y * (r + 8.0f)),
                      rgba(FUSE, 0.9f), 2.0f);
        }
      }
    }
    if (zone) {
      dl->AddEllipse(feet, ImVec2(30.0f, 13.0f), rgba(GOLD, 0.7f), 0.0f, 24,
                     2.0f);
    }
    if (ball == MINA_BALL_GONE) continue;  // a new one is forming
    // Coming back: when to Kick it.
    const uint8_t trip = minaTripOf(mina.kitDetail, false);
    const bool moving = ball == MINA_BALL_FLYING || ball == MINA_BALL_RETURNING;
    timingZone(mv.ball, feet, trip, ball == MINA_BALL_RETURNING,
               ball == MINA_BALL_FEET, perfect, FUSE);
    const float lift = track(mv.ball, mina.kitX, mina.kitY,
                             ball == MINA_BALL_FLYING, trip, 11.0f);
    if (ball == MINA_BALL_FEET) {
      if (!inSight(fx, fy)) continue;
      if (mina.chargeSlot == static_cast<uint8_t>(Arena::AbilitySlot::ShiftQ)) {
        // Penalty's cast bar, over her: it fills until her foot lands.
        const float w = 72.0f, h = 7.0f;
        const ImVec2 p(feet.x - w * 0.5f,
                       feet.y - heightOf(mina.characterId) - 18.0f);
        dl->AddRectFilled(ImVec2(p.x - 2.0f, p.y - 2.0f),
                          ImVec2(p.x + w + 2.0f, p.y + h + 2.0f),
                          IM_COL32(8, 6, 10, 235), 2.0f);
        dl->AddRectFilled(p, ImVec2(p.x + w * mina.charge / 255.0f, p.y + h),
                          rgba(FUSE, 1.0f), 1.0f);
        // Penalty: knocked ahead from her instep, waiting for her foot.
        const float roll =
            std::min(1.0f, mina.charge / 255.0f / M::PENALTY_ROLL);
        ImVec2 at = toScreen(mina.kitX, mina.kitY);
        at.x += 14.0f * (1.0f - roll);
        at.y += 2.0f;
        drawBall(at, 0.0f, 9.0f, full, heat, false, mina.kitX - fx,
                 mina.kitY - fy, roll < 1.0f);
        // Up the screen the ball is behind her: her body goes over it.
        for (LiveHeroes::Draw run : minaRuns) {
          if (at.y >= feet.y || std::fabs(run.feet.x - feet.x) > 2.0f ||
              std::fabs(run.feet.y - feet.y) > 2.0f)
            continue;
          run.shadow = false;
          liveHeroes.queue(dl, run);
        }
        continue;
      }
      drawBall(ImVec2(feet.x + 14.0f, feet.y + 2.0f), lift, 9.0f, full, heat,
               false, 0.0f, 1.0f, false);
      countdown(mina.x, mina.y,
                MINA_BLAST_RADIUS + MINA_BLAST_RADIUS_PER_HEAT * heat,
                ImVec2(feet.x + 14.0f, feet.y - 34.0f - lift));
      continue;
    }
    if (!inSight(mina.kitX, mina.kitY)) continue;
    ImVec2 at = toScreen(mina.kitX, mina.kitY);
    if (ball == MINA_BALL_STUCK) at.y -= 34.0f;  // on its rider's head
    blastRing(toScreen(mina.kitX, mina.kitY),
              MINA_BLAST_RADIUS + MINA_BLAST_RADIUS_PER_HEAT * heat, full,
              heat >= MINA_HEAT_MAX);
    // Rolls away from her on the way out, toward her on the way back.
    const float away = ball == MINA_BALL_RETURNING ? -1.0f : 1.0f;
    drawBall(at, lift, 11.0f, full, heat, false, (mina.kitX - fx) * away,
             (mina.kitY - fy) * away, moving && !mv.ball.stopped);
    countdown(
        mina.kitX, mina.kitY,
        MINA_BLAST_RADIUS + MINA_BLAST_RADIUS_PER_HEAT * heat,
        // Riding an enemy: clear of its head and health bar.
        ImVec2(at.x, at.y - lift - (ball == MINA_BALL_STUCK ? 66.0f : 40.0f)));
  }

  // Judas's draw bar (docs/design/JUDAS_DOSSIER.md), for everyone: white
  // while the Owl blade would cut, a gold window, red once it is the Dark
  // blade. The sheathe and Moment of Silence count down to the click.
  for (const auto &[id, view] : arena->players()) {
    const PlayerState &judas = view.state;
    if (judas.characterId != Arena::CharacterId::Judas ||
        judas.health <= 0.0f)
      continue;
    using Arena::Tuning::JudasPhase;
    const JudasPhase phase = Arena::Tuning::judasPhase(judas.kitMode);
    if (phase == JudasPhase::Idle)
      continue;
    float fx = judas.x, fy = judas.y;
    positionOf(id, fx, fy);
    if (!inSight(fx, fy))
      continue;
    const ImVec2 feet = toScreen(fx, fy);
    const float w = 84.0f, h = 9.0f;
    const ImVec2 p(feet.x - w * 0.5f,
                   feet.y - heightOf(judas.characterId) - 24.0f);
    const float at = judas.kitMeter / 200.0f;
    dl->AddRectFilled(ImVec2(p.x - 2.0f, p.y - 2.0f),
                      ImVec2(p.x + w + 2.0f, p.y + h + 2.0f),
                      IM_COL32(8, 6, 10, 235), 2.0f);
    ImU32 fill = IM_COL32(215, 45, 50, 255);
    if (phase == JudasPhase::Preparing) {
      const float x0 = p.x + w * judas.kitX, x1 = p.x + w * judas.kitY;
      const bool golden = at >= judas.kitX && at < judas.kitY;
      dl->AddRectFilled(ImVec2(x0, p.y), ImVec2(x1, p.y + h),
                        IM_COL32(150, 110, 30, 255));
      dl->AddRectFilled(ImVec2(x1, p.y), ImVec2(p.x + w, p.y + h),
                        IM_COL32(60, 14, 18, 255));
      fill = golden             ? IM_COL32(255, 215, 90, 255)
             : at < judas.kitX ? IM_COL32(235, 235, 240, 255)
                                : fill;
      dl->AddRectFilled(p, ImVec2(p.x + w * at, p.y + h), fill);
      // The window stays marked after the fill has passed it.
      for (float x : {x0, x1})
        dl->AddLine(ImVec2(x, p.y - 3.0f), ImVec2(x, p.y + h + 3.0f),
                    IM_COL32(255, 215, 90, 255), 1.5f);
      if (golden)
        dl->AddRect(ImVec2(p.x - 3.0f, p.y - 3.0f),
                    ImVec2(p.x + w + 3.0f, p.y + h + 3.0f),
                    IM_COL32(255, 225, 120, 255), 2.0f, 0, 2.0f);
    } else {
      dl->AddRectFilled(p, ImVec2(p.x + w * (1.0f - at), p.y + h), fill);
    }
  }

  // Valthor (docs/design/valthor-kit.md), for everyone: his sigils turning
  // around him, Aegis up, The Whisper, and how far his ritual has grown. A
  // shape for each source, so they do not rest on colour: a block, a drop, a
  // star. (His relic is worn: ArenaView.)
  for (const auto& [id, view] : arena->players()) {
    const PlayerState& lord = view.state;
    if (lord.characterId != Arena::CharacterId::Valthor || lord.health <= 0.0f)
      continue;
    using namespace Arena::Tuning;
    float fx = lord.x, fy = lord.y;
    positionOf(id, fx, fy);
    if (inSight(fx, fy) && !(lord.kitMode & VALTHOR_RETURNING_BIT)) {
      const ImVec2 feet = toScreen(fx, fy);
      const ImVec2 mid(feet.x, feet.y - heightOf(lord.characterId) * 0.55f);
      if (lord.kitMode & VALTHOR_AEGIS_BIT) {
        const ImVec2 r(34.0f, heightOf(lord.characterId) * 0.62f);
        dl->AddEllipse(mid, r, IM_COL32(8, 6, 12, 200), 0.0f, 32, 5.0f);
        dl->AddEllipse(mid, r, IM_COL32(214, 206, 196, 235), 0.0f, 32, 2.0f);
      }
      const auto symbol = [&](ImVec2 c, ValthorSource source) {
        dl->AddCircleFilled(c, 12.0f, IM_COL32(8, 6, 12, 225));
        if (source == ValthorSource::Iron) {
          dl->AddCircle(c, 11.0f, IM_COL32(176, 170, 166, 255), 0, 2.0f);
          dl->AddRectFilled(ImVec2(c.x - 5.0f, c.y - 5.0f),
                            ImVec2(c.x + 5.0f, c.y + 5.0f),
                            IM_COL32(204, 198, 192, 255), 1.0f);
        } else if (source == ValthorSource::Blood) {
          const ImU32 red = IM_COL32(178, 26, 44, 255);
          dl->AddCircle(c, 11.0f, red, 0, 2.0f);
          dl->AddCircleFilled(ImVec2(c.x, c.y + 2.0f), 4.5f, red);
          dl->AddTriangleFilled(ImVec2(c.x, c.y - 8.0f),
                                ImVec2(c.x + 4.0f, c.y + 0.5f),
                                ImVec2(c.x - 4.0f, c.y + 0.5f), red);
        } else {
          const ImU32 star = IM_COL32(150, 186, 255, 255);
          dl->AddCircle(c, 11.0f, IM_COL32(64, 92, 190, 255), 0, 2.0f);
          dl->AddQuadFilled(ImVec2(c.x, c.y - 8.0f), ImVec2(c.x + 2.0f, c.y),
                            ImVec2(c.x, c.y + 8.0f), ImVec2(c.x - 2.0f, c.y),
                            star);
          dl->AddQuadFilled(ImVec2(c.x - 8.0f, c.y), ImVec2(c.x, c.y - 2.0f),
                            ImVec2(c.x + 8.0f, c.y), ImVec2(c.x, c.y + 2.0f),
                            star);
        }
      };
      // The Whisper: one source burns over his head until he uses it.
      const ValthorSource whisper = valthorWhisper(lord.kitDetail);
      if (whisper != ValthorSource::None) {
        const ImVec2 c(mid.x, feet.y - heightOf(lord.characterId) - 26.0f);
        const float beat = 0.5f + 0.5f * std::sin(timeSeconds * 5.0f);
        for (int ring = 3; ring > 0; ring--) {
          dl->AddCircleFilled(c, 12.0f + ring * (4.0f + 2.0f * beat),
                              IM_COL32(255, 222, 140, 34));
        }
        symbol(c, whisper);
        dl->AddCircle(c, 15.0f, IM_COL32(255, 222, 140, 255), 0, 2.0f);
      }
      // A ritual: a ring at his feet that fills as it grows, gold when full.
      if (valthorRitual(lord.kitDetail) != ValthorSpell::None) {
        const float size = lord.resource / 255.0f;
        const auto arc = [&](float share, ImU32 color, float width) {
          for (int i = 0; i <= 48; i++) {
            const float t = -PI * 0.5f + 2.0f * PI * share * i / 48.0f;
            dl->PathLineTo(ImVec2(feet.x + std::cos(t) * 62.0f,
                                  feet.y + std::sin(t) * 31.0f));
          }
          dl->PathStroke(color, 0, width);
        };
        arc(1.0f, IM_COL32(8, 6, 12, 200), 8.0f);
        arc(size,
            lord.resource == 255 ? IM_COL32(255, 206, 92, 255)
                                 : IM_COL32(112, 146, 235, 255),
            4.0f);
      }
      for (int i = 0; i < VALTHOR_SIGILS; i++) {
        const ValthorSource source = valthorSigil(lord.kitMode, i);
        if (source == ValthorSource::None)
          continue;
        const float a = timeSeconds * 1.3f + i * 2.0944f;
        symbol(ImVec2(mid.x + std::cos(a) * 46.0f, mid.y + std::sin(a) * 15.0f),
               source);
      }
    }
  }

  // Wade (docs/design/wade-kit.md), for everyone: down and counting (the
  // ref's number over him, big, so the crew comes to shout him up), on the
  // stool (the bucket's ring), and on top (a gold ring at his feet).
  for (const auto &[id, view] : arena->players()) {
    if (view.state.characterId != Arena::CharacterId::Wade)
      continue;
    const PlayerState &wade = view.state;
    if (wade.health <= 0.0f)
      continue;
    using namespace Arena::Tuning;
    float fx = wade.x, fy = wade.y;
    positionOf(id, fx, fy);
    if (!inSight(fx, fy))
      continue;
    const ImVec2 feet = toScreen(fx, fy);
    const float head = heightOf(wade.characterId);
    if (wade.kitMode & WADE_DOWN_BIT) {
      const int count = std::clamp(static_cast<int>(wade.propY) + 1, 1, 9);
      char n[4];
      std::snprintf(n, sizeof(n), "%d", count);
      const float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 6.0f);
      const ImVec2 c(feet.x, feet.y - head - 26.0f);
      dl->AddCircleFilled(c, 20.0f, IM_COL32(10, 8, 12, 220));
      dl->AddCircle(c, 20.0f + 3.0f * pulse, IM_COL32(255, 240, 200, 230), 0,
                    2.5f);
      text(dl, ImVec2(c.x, c.y - 14.0f), IM_COL32(255, 245, 220, 255), 26.0f,
           n);
      // The reach allies shout him up from.
      const float r = Config::Wade::COUNT_ALLY_REACH;
      dl->AddEllipse(feet, ImVec2(r, r * 0.5f),
                     IM_COL32(255, 240, 200, static_cast<int>(60 + 60 * pulse)),
                     0.0f, 48, 2.0f);
      continue;
    }
    if (wade.kitMode & WADE_SITTING_BIT) {
      dl->AddEllipse(feet, ImVec2(30.0f, 13.0f), IM_COL32(120, 220, 255, 200),
                     0.0f, 24, 2.0f);
    }
    const float m = wadeMomentum(wade.kitMeter);
    if (m >= 40.0f || (wade.kitMode & WADE_FINAL_BIT)) {
      const float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 4.0f);
      dl->AddEllipse(feet, ImVec2(26.0f, 11.0f),
                     IM_COL32(255, 210, 90, static_cast<int>(150 + 90 * pulse)),
                     0.0f, 24, 2.5f);
    }
  }

  // Help calls: rings spreading from where the caller stood.
  for (const ArenaClient::HelpPing& ping : arena->helpPings()) {
    if (!wasSeen(ping.x, ping.y) && !inSight(ping.x, ping.y)) continue;
    ImVec2 c = toScreen(ping.x, ping.y);
    float fade = 1.0f - ping.ageMs / ArenaClient::HELP_PING_LIFE_MS;
    for (int k = 0; k < 3; k++) {
      float u = std::fmod(ping.ageMs / 1100.0f + k / 3.0f, 1.0f);
      dl->AddEllipse(c, ImVec2(18.0f + 70.0f * u, (18.0f + 70.0f * u) * 0.45f),
                     rgba(HELP, fade * (1.0f - u)), 0.0f, 0, 3.0f);
    }
  }
}

int ArenaView::wadeTargetStacks(float x, float y) const {
  // As the kit picks (WadeKit punchTarget): under the cursor, else selected.
  const ClientPrediction::Selection& chosen = prediction->selected();
  uint32_t aimed = prediction->hoveredFoe();
  if (aimed == 0 && chosen.isEnemy) aimed = chosen.id;
  int most = 0;
  for (const auto& [id, view] : arena->enemies()) {
    if (view.dying || view.state.health <= 0.0f) continue;
    const int stacks = Arena::Tuning::wadeWornStacks(view.state.worn);
    if (aimed == id) return stacks;
    if (std::hypot(view.x - x, view.y - y) <= 2.0f * Config::Wade::LIVER_REACH)
      most = std::max(most, stacks);
  }
  return most;
}

void ArenaView::drawCrewOverhead(ImDrawList* dl) {
  const uint32_t me = localId();
  for (const auto& [id, view] : arena->enemies()) {
    if (!view.hasPosition || view.dying || view.state.health <= 0.0f ||
        !inSight(view.x, view.y)) {
      continue;
    }
    const ImVec2 feet = toZoomedScreen(view.x, view.y);
    MilesTerminalUi::drawName(dl, ImVec2(feet.x, feet.y + 8.0f), id, true);
  }
  for (const auto& [id, view] : arena->players()) {
    const PlayerState& state = view.state;
    if (state.characterId == 0) continue;
    float x = view.x, y = view.y;
    if (id == me) localPosition(x, y);
    ImVec2 feet = toZoomedScreen(x, y);
    if (feet.x < -80 || feet.x > SCREEN_W + 80 || feet.y < -40 ||
        feet.y > SCREEN_H + 200) {
      continue;
    }
    if (id != me && !inSight(x, y)) continue;
    const CharacterDefinition* def = heroDef(state.characterId);
    const ActorSheet* actor = def ? actorFor(def->name) : nullptr;
    const CharacterSprite* sprite = characterSprite(state.characterId);
    float height =
        (actor ? actor->pivotY * 0.82f : (sprite ? sprite->cellH : 60.0f)) *
        camera->zoom;
    float top = feet.y - height - 12.0f;  // the overhead health bar
    const bool dead = state.health <= 0.0f;

    // Rolling counters, just right of the health bar: taken above, healed
    // below. They stay while the fight goes on and fade once it is quiet.
    // Hidden with the rest of the overhead detail unless Alt is held.
    if (!dead && overheadDetail) {
      auto alphaOf = [](float quietMs) {
        float over = quietMs - ArenaClient::ROLL_QUIET_MS;
        return over <= 0.0f
                   ? 1.0f
                   : std::max(0.0f, 1.0f - over / ArenaClient::ROLL_FADE_MS);
      };
      float cx = feet.x + 23.0f + 6.0f;
      char n[24];
      if (view.rollTakenShown >= 0.5f) {
        std::snprintf(n, sizeof n, "-%.0f", view.rollTakenShown);
        text(dl, ImVec2(cx, top - 10.0f),
             withAlpha(IM_COL32(255, 85, 75, 255),
                       alphaOf(view.rollTakenQuietMs)),
             14.0f, n, false);
      }
      if (view.rollHealedShown >= 0.5f) {
        std::snprintf(n, sizeof n, "+%.0f", view.rollHealedShown);
        text(dl, ImVec2(cx, top + 4.0f),
             withAlpha(IM_COL32(110, 255, 130, 255),
                       alphaOf(view.rollHealedQuietMs)),
             14.0f, n, false);
      }
    }

    // A crewmate calling for help: the word over their head.
    if (const ArenaClient::HelpPing* ping = arena->helpPingFrom(id)) {
      float pulse = 0.5f + 0.5f * std::sin(ping->ageMs / 1000.0f * 9.0f);
      float fade = std::min(
          1.0f, 2.0f * (1.0f - ping->ageMs / ArenaClient::HELP_PING_LIFE_MS));
      text(dl, ImVec2(feet.x, top - (id == me ? 30.0f : 44.0f) - 4.0f * pulse),
           rgba(HELP, fade), 16.0f + 2.0f * pulse,
           Text::cstr(id == me ? Text::Id::CrewHelpCalled : Text::Id::CrewHelp));
    }

    // MILES (docs/design/miles-kit.md): the names he can type while his
    // terminal is open, a firewall's shell, and the terminal over his head.
    MilesTerminalUi::drawName(dl, ImVec2(feet.x, feet.y + 8.0f), id, false);
    if (!dead && MilesTerminalUi::hasFirewall(id)) {
      const ImVec2 mid(feet.x, feet.y - height * 0.45f);
      const float r = height * 0.62f;
      dl->AddNgon(mid, r, IM_COL32(120, 220, 255, 210), 6, 2.5f);
      dl->AddNgon(mid, r - 4.0f, IM_COL32(120, 220, 255, 90), 6, 1.5f);
    }
    if (!dead && state.characterId == Arena::CharacterId::Miles) {
      MilesTerminalUi::drawPrompt(dl, ImVec2(feet.x, top - 8.0f), id, id == me);
    }
    // Wade: his combination and finishers round him, for the one playing him.
    if (id == me && state.characterId == Arena::CharacterId::Wade) {
      const SlotKeys::Scheme scheme =
          PadState::active               ? SlotKeys::Scheme::Controller
          : prediction->modernControls() ? SlotKeys::Scheme::Modern
                                         : SlotKeys::Scheme::Classic;
      WadeTrackerUi::drawAround(dl, feet, height, state, scheme,
                                wadeTargetStacks(x, y), timeSeconds);
    }
  }
}
