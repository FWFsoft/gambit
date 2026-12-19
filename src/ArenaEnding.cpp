// The dungeon exit, drawn (docs/design/DECISIONS.md, "Dungeon exit,
// open-world b-roll and back to the home screen"): the ring in the last room
// where the crew leaves, its mark on the minimap, and the ending's b-roll
// frame (the overworld under the picture of the title).

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "ArenaDraw.h"
#include "ArenaMinimap.h"
#include "ArenaView.h"
#include "CameraMoment.h"
#include "ClientPrediction.h"
#include "IntroShot.h"
#include "PresentationLayer.h"
#include "RunEndingClient.h"
#include "RunExit.h"
#include "Text.h"
#include "config/ScreenConfig.h"

using namespace ArenaDraw;

namespace {
constexpr float SCREEN_W = static_cast<float>(Config::Screen::WIDTH);
constexpr float SCREEN_H = static_cast<float>(Config::Screen::HEIGHT);
// The exit's own colour: the ship's safe green, as the ring around the ship.
constexpr int EXIT_R = 120, EXIT_G = 255, EXIT_B = 170;
}  // namespace

// The way out while it is open: a ring on the ground the size of the circle
// that counts (RunExit::EXIT_RADIUS), a pillar of light above its middle, its
// name, and the countdown once someone is there.
void ArenaView::drawExit(ImDrawList* dl) {
  if (!arena->hasMatch()) return;
  const MatchStatePacket& match = arena->match();
  if (match.exitStage != RunEnding::STAGE_OPEN &&
      match.exitStage != RunEnding::STAGE_LEAVING) {
    return;
  }
  const bool counting = match.exitStage == RunEnding::STAGE_LEAVING;
  const ImVec2 c = toScreen(match.exitX, match.exitY);
  const float r = RunExit::EXIT_RADIUS;
  const float pulse = 0.5f + 0.5f * std::sin(timeSeconds * (counting ? 5.0f : 2.2f));
  const ImVec2 radii(r, r * 0.5f);
  dl->AddEllipseFilled(c, radii, IM_COL32(EXIT_R, EXIT_G, EXIT_B, 18 + static_cast<int>(22 * pulse)), 0.0f, 64);
  dl->AddEllipse(c, radii, IM_COL32(EXIT_R, EXIT_G, EXIT_B, 150 + static_cast<int>(90 * pulse)), 0.0f, 64, 4.0f);
  dl->AddEllipse(c, ImVec2(r * 0.55f, r * 0.275f), IM_COL32(EXIT_R, EXIT_G, EXIT_B, 70 + static_cast<int>(60 * pulse)), 0.0f, 48, 2.0f);
  // A column of light, brighter at its foot: seen from across the room.
  for (int i = 0; i < 6; i++) {
    const float k = i / 6.0f;
    const float h = 160.0f * (1.0f - k);
    dl->AddRectFilledMultiColor(
        ImVec2(c.x - 26.0f + 5.0f * i, c.y - h), ImVec2(c.x + 26.0f - 5.0f * i, c.y),
        IM_COL32(EXIT_R, EXIT_G, EXIT_B, 0), IM_COL32(EXIT_R, EXIT_G, EXIT_B, 0),
        IM_COL32(EXIT_R, EXIT_G, EXIT_B, 26), IM_COL32(EXIT_R, EXIT_G, EXIT_B, 26));
  }
  // The name and the number sit in the ring, held inside the part of the
  // screen below the top bar and the result panel and above the hero bars,
  // so they are readable wherever the ring is when you walk up to it.
  const float lx = std::clamp(c.x, 60.0f, SCREEN_W - 60.0f);
  const float ly = std::clamp(c.y - 56.0f, 176.0f, SCREEN_H - 170.0f);
  text(dl, ImVec2(lx, ly), IM_COL32(EXIT_R, EXIT_G, EXIT_B, 255), 20.0f,
       Text::cstr(Text::Id::HudExitLabel));
  if (counting) {
    const std::string n = std::to_string(static_cast<int>(match.exitCountdown));
    text(dl, ImVec2(lx, ly + 24.0f), IM_COL32(255, 255, 255, 255), 28.0f,
         n.c_str());
  }
}

// A marker on the minimap: a ring in the exit's colour, held on the edge of
// the circle when the exit is further off than it reaches.
void ArenaView::drawExitOnMinimap(ImDrawList* dl) {
  if (!arena->hasMatch()) return;
  const MatchStatePacket& match = arena->match();
  if (match.exitStage != RunEnding::STAGE_OPEN &&
      match.exitStage != RunEnding::STAGE_LEAVING) {
    return;
  }
  const Player& local = prediction->getLocalPlayer();
  const auto map = arenaMinimap(match, local.x, local.y, arena->zones());
  const float radius = ArenaMinimap::RADIUS;
  float dx = map.mapX(match.exitX) - ArenaMinimap::X;
  float dy = map.mapY(match.exitY) - ArenaMinimap::Y;
  const float d = std::sqrt(dx * dx + dy * dy);
  if (d > radius - 6.0f) {
    dx *= (radius - 6.0f) / d;
    dy *= (radius - 6.0f) / d;
  }
  const ImVec2 p(ArenaMinimap::X + dx, ArenaMinimap::Y + dy);
  const float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 3.0f);
  dl->AddCircleFilled(p, 6.0f, IM_COL32(EXIT_R, EXIT_G, EXIT_B, 60), 16);
  dl->AddCircle(p, 5.0f + 1.5f * pulse, IM_COL32(EXIT_R, EXIT_G, EXIT_B, 255), 16, 2.0f);
  dl->AddCircleFilled(p, 2.0f, IM_COL32(EXIT_R, EXIT_G, EXIT_B, 255), 8);
}

// The b-roll owns the frame: RenderSystem drew the overworld under the UI
// (or nothing, if it could not be loaded), and this puts it on the screen,
// then brings the title's picture up over it, pulled in toward the planet and
// settling exactly on the title. No HUD, no world: the crew is held.
bool ArenaView::renderEnding() {
  RunEnding::Scene& scene = RunEnding::scene();
  if (!scene.broll) return false;
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  if (presentation && presentation->sceneOpen() && !presentation->resolveQueued()) {
    dl->AddCallback(
        [](const ImDrawList*, const ImDrawCmd* cmd) {
          static_cast<PresentationLayer*>(cmd->UserCallbackData)->resolve();
        },
        presentation);
    dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
    presentation->markResolveQueued();
  }
  // No overworld to show (the load failed): the void, not the dungeon.
  if (!scene.showing) {
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(SCREEN_W, SCREEN_H), IM_COL32(0, 0, 0, 255));
  }
  const RunEnding::Look look = RunEnding::look(scene.t, scene.duration);
  if (look.pictureAlpha > 0.0f) {
    Arena::Intro::drawTitlePicture(dl, ImGui::GetIO().DisplaySize,
                                   ImGui::GetIO().DisplayFramebufferScale,
                                   look.pictureZoom, look.pictureAlpha);
  } else {
    // The bars close in over the first shot, as in any camera moment, and
    // stay shut at the title's height.
    const float bars = CameraMoments::Viewer::installed
                           ? CameraMoments::Viewer::installed->bars()
                           : 1.0f;
    const float band = Arena::Intro::LETTERBOX_H * bars;
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(SCREEN_W, band), IM_COL32(0, 0, 0, 255));
    dl->AddRectFilled(ImVec2(0, SCREEN_H - band), ImVec2(SCREEN_W, SCREEN_H),
                      IM_COL32(0, 0, 0, 255));
  }
  return true;
}
