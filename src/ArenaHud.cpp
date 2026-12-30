// In-game HUD for the arena. World rendering lives in ArenaView.cpp.
//
// Passive HUD elements are drawn straight onto the background draw list (on
// top of the world, under any window). Screens you click on (the suit /
// infusion screen, scoreboard) are regular ImGui windows.

#include <imgui.h>

#include <algorithm>
#include <bitset>
#include <cassert>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "AdminMode.h"
#include "ArenaDraw.h"
#include "ArenaMinimap.h"
#include "ArenaView.h"
#include "CameraMoment.h"
#include "CharacterRegistry.h"
#include "ClientPrediction.h"
#include "Effect.h"
#include "EffectTracker.h"
#include "Enemy.h"
#include "EventBus.h"
#include "HeroTutorial.h"
#include "LobbyStart.h"
#include "MatchDirector.h"
#include "MatchReadiness.h"
#include "PadAim.h"
#include "PadState.h"
#include "PromptsClient.h"
#include "RunEndingClient.h"
#include "SlotKeys.h"
#include "Text.h"
#include "TextureManager.h"
#include "WadeTrackerUi.h"
#include "config/JudasConfig.h"
#include "config/MilesConfig.h"
#include "config/ScreenConfig.h"

using namespace ArenaDraw;
using Arena::Genus;
using Arena::MatchPhase;

namespace {

constexpr float SCREEN_W = static_cast<float>(Config::Screen::WIDTH);
constexpr float SCREEN_H = static_cast<float>(Config::Screen::HEIGHT);

// The order the bar shows the slots in. A twelve-slot bar mirrors the keys:
// the plain row below, the Shift row above it.
const int CLASSIC_BAR[] = {0, 1, 2, 3, 4, 9};
const int TWELVE_BOTTOM[] = {0, 1, 2, 3, 8, 10, 11};
const int TWELVE_TOP[] = {-1, 5, 6, 7, 12, 13, 14};

// An ability's icon, loaded once; nullptr if it has none or the file is
// missing (the tile falls back to its name).
Texture* abilityIcon(const char* path) {
  if (!path) return nullptr;
  static std::unordered_map<std::string, Texture*> cache;
  auto it = cache.find(path);
  if (it != cache.end()) return it->second;
  Texture* tex = std::filesystem::exists(path)
                     ? TextureManager::instance().get(path)
                     : nullptr;
  cache[path] = tex;
  return tex;
}

// The prompt for an ability slot on the device the player is holding (the
// labels are SlotKeys::label, shared with the Heroes page).
const char* slotKey(int slot, bool modern, uint32_t characterId) {
  const Arena::KitInfo* kit = Arena::kitInfo(characterId);
  const SlotKeys::Scheme scheme = PadState::active
                                      ? SlotKeys::Scheme::Controller
                                  : modern ? SlotKeys::Scheme::Modern
                                           : SlotKeys::Scheme::Classic;
  return SlotKeys::label(slot, scheme, kit && kit->twelveSlot,
                         Arena::hasAutoAttack(characterId));
}

const char* characterName(uint32_t characterId) {
  const CharacterDefinition* def =
      CharacterRegistry::instance().getCharacter(characterId);
  return def ? def->name.c_str() : "...";
}

std::string formatTime(float seconds) {
  int total = static_cast<int>(std::ceil(std::max(0.0f, seconds)));
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "%d:%02d", total / 60, total % 60);
  return buffer;
}

ImU32 genusColor(Genus genus, float alpha = 1.0f) {
  return themeColor(genusTheme(genus), alpha);
}

ImVec4 genusColorV(Genus genus, float brightness) {
  Rgb c = themeRgb(genusTheme(genus));
  return ImVec4(c.r * brightness, c.g * brightness, c.b * brightness, 1.0f);
}

void panel(ImDrawList* dl, ImVec2 a, ImVec2 b, float alpha = 0.72f) {
  dl->AddRectFilled(a, b, IM_COL32(14, 16, 26, static_cast<int>(255 * alpha)),
                    6.0f);
  dl->AddRect(a, b, IM_COL32(255, 255, 255, 36), 6.0f);
}

// A keyboard prompt with the controller's buttons named instead: [F]
// (interact) becomes [X], [B] (suit) becomes [BACK]. Writes into `out`.
const char* padPrompt(const char* prompt, char* out, size_t size) {
  // A twelve-slot kit has X on Q: interact is the D-pad's down.
  const char* interact = PadState::twelveSlot ? "[DOWN]" : "[X]";
  std::string result;
  for (const char* c = prompt; *c; c++) {
    if (std::strncmp(c, "[F]", 3) == 0) {
      result += interact;
      c += 2;
    } else if (std::strncmp(c, "[B]", 3) == 0) {
      result += "[BACK]";
      c += 2;
    } else {
      result += *c;
    }
  }
  std::snprintf(out, size, "%s", result.c_str());
  return out;
}

}  // namespace

// ---------------------------------------------------------------------------

bool ArenaView::closeSuitScreen() {
  if (!suitScreenOpen) return false;
  // During intermission at the ship the suit screen is the night itself;
  // Esc then falls through to the pause menu.
  if (arena->hasMatch() && arena->phase() == MatchPhase::Intermission) {
    return false;
  }
  suitScreenOpen = false;
  return true;
}

void ArenaView::renderHud() {
  handleHotkeys();
  // A scripted camera moment shows the scene and nothing else: the HUD
  // steps aside for the letterbox bars (CameraMoment.h).
  if (CameraMoments::Viewer::hudHidden()) {
    drawMomentBars();
    return;
  }
  if (!arena->hasMatch()) {
    text(ImGui::GetBackgroundDrawList(), ImVec2(SCREEN_W * 0.5f, 60.0f),
         IM_COL32(255, 255, 255, 220), 18.0f,
         Text::cstr(Text::Id::HudConnecting));
    return;
  }

  MatchPhase phase = arena->phase();
  if (!trainingRoom) {
    drawStatusBar();
    drawMinimap();
    if (phase != MatchPhase::Lobby) drawScrapTracker();
  }
  // Held O (Tab cycles targets now, #89 D1); a controller's Y.
  if (!trainingRoom) {
    drawScoreboard(ImGui::IsKeyDown(ImGuiKey_O) || PadState::scoreboardHeld);
    if (phase != MatchPhase::Lobby) drawMeters();
  }
  // A twelve-slot hero gets the compact HUD gathered round the middle; the
  // rest keep the plate, bar and frames down the left (MPLUS_SPIKE.md).
  const Arena::KitInfo* myKit = nullptr;
  if (auto me = arena->players().find(localId());
      me != arena->players().end()) {
    myKit = Arena::kitInfo(me->second.state.characterId);
  }
  PadState::twelveSlot = myKit && myKit->twelveSlot;
  tutorialSpots = HeroTutorial::Spots{};
  if (myKit && myKit->twelveSlot) {
    if (phase != MatchPhase::Lobby) drawCompactHud();
    if (phase != MatchPhase::Lobby) drawCrewEdgeCues();
  } else {
    drawTargetPlate();
    drawAbilityBar();
    if (phase != MatchPhase::Lobby) {
      drawCrewFrames();
      drawCrewEdgeCues();
    }
  }
  drawPrompts();
  Prompts::frame();  // one-time tutorial prompts (PromptsClient.h)
  drawCameraHud();
  drawEffectLabPanel();
  if (trainingRoom && !MatchDirector::tutorialMode &&
      phase != MatchPhase::Lobby) {
    drawTrainingMeter();
  }
  drawBanners();

  if (MatchDirector::tutorialMode && myKit) {
    const HeroTutorial::View& lesson = HeroTutorial::view();
    tutorialSpots.target = lesson.target;
    tutorialSpots.aiming = prediction->castArmed();
    // On the body, with the health bar over its head inside the circle.
    tutorialSpots.at =
        toZoomedScreen(lesson.x, lesson.y - ClientPrediction::AIM_HEIGHT);
    tutorialSpots.at.y -= lesson.radius * 0.22f;
    HeroTutorial::frame(
        arena->players().find(localId())->second.state.characterId,
        prediction->modernControls(), tutorialSpots);
  }

  if (phase == MatchPhase::Lobby) drawLobby();
  if (phase == MatchPhase::Victory || phase == MatchPhase::Defeat) {
    drawEndScreen();
  }
  // A new ship tier: step back from the suit for a moment so everyone sees
  // what the scrap built.
  if (arena->hasMatch()) {
    int tier = arena->match().shipTier;
    if (tier > lastShipTier) shipRevealUntil = timeSeconds + 3.5f;
    lastShipTier = tier;
  }
  trackAscensions();
  if (phase == MatchPhase::Intermission) {
    if (!localAtShip() && !localAtFieldStation()) {
      drawCampPanel();
    } else if (timeSeconds >= shipRevealUntil) {
      drawSuitScreen(true);
      suitShownThisFrame = true;
    }
  } else if (suitScreenOpen) {
    drawSuitScreen(false);
    suitShownThisFrame = true;
  }
  // While one of these panels is up, a controller navigates it instead of
  // driving the hero (InputSystem, UISystem).
  PadState::overlayOpen = phase == MatchPhase::Victory ||
                          phase == MatchPhase::Defeat ||
                          phase == MatchPhase::Intermission || suitScreenOpen;
  if (phase == MatchPhase::Round || phase == MatchPhase::BossFight) {
    drawDownedOverlay();
  }
  if (combatLogOpen) drawCombatLog();
  drawRecapPanel();

  drawPadAllyTarget();

  // A controller has no cursor: show where the stick is aiming. With the
  // mouse, the cursor is the system arrow, except over an enemy (or one of
  // Kade's mirrors), where the game draws a sword (a click there attacks
  // it), and while A waits for its click, when it draws the attack-move
  // reticle (drawAttackMoveCursor). Those hide the arrow so only one shows.
  ImGuiIO& io = ImGui::GetIO();
  if (PadState::active) {
    if (!PadState::overlayOpen) {
      ImDrawList* fg = ImGui::GetForegroundDrawList();
      const Player& local = prediction->getLocalPlayer();
      // Drawn at body height like the cursor is, so "reticle on the enemy"
      // means the same on both devices.
      ImVec2 m =
          toZoomedScreen(local.aimX, local.aimY - ClientPrediction::AIM_HEIGHT);
      fg->AddCircle(m, 9.0f, IM_COL32(0, 0, 0, 200), 20, 3.5f);
      fg->AddCircle(m, 9.0f, IM_COL32(255, 255, 255, 235), 20, 1.5f);
      fg->AddCircleFilled(m, 2.0f, IM_COL32(255, 255, 255, 255));
    }
  } else if (!io.WantCaptureMouse) {
    if (prediction->attackMoveArmed()) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    } else if (prediction->hoveredFoe() != 0 ||
               prediction->hoveredMirror() != 0) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_None);
      drawSwordCursor(ImGui::GetForegroundDrawList(), io.MousePos);
    }
  }
}

// Letterbox bars for a scripted camera moment: they close in from the top and
// bottom of the screen and open again as it ends.
void ArenaView::drawMomentBars() {
  const float bars = CameraMoments::Viewer::installed
                         ? CameraMoments::Viewer::installed->bars()
                         : 0.0f;
  if (bars <= 0.0f) return;
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const float band = SCREEN_H * 0.12f * bars;
  dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(SCREEN_W, band),
                    IM_COL32(0, 0, 0, 255));
  dl->AddRectFilled(ImVec2(0.0f, SCREEN_H - band), ImVec2(SCREEN_W, SCREEN_H),
                    IM_COL32(0, 0, 0, 255));
}

// A sword pointing up and left, its tip on the hotspot: inked outline, steel
// blade, red grip so it reads as "attack" over any ground.
void ArenaView::drawSwordCursor(ImDrawList* dl, ImVec2 tip) {
  const ImVec2 dir(0.7071f, 0.7071f);    // from the tip toward the pommel
  const ImVec2 side(-0.7071f, 0.7071f);  // across the blade
  auto at = [&](float along, float across) {
    return ImVec2(tip.x + dir.x * along + side.x * across,
                  tip.y + dir.y * along + side.y * across);
  };
  const ImU32 ink = IM_COL32(10, 8, 14, 235);
  const ImU32 steel = IM_COL32(235, 238, 245, 255);
  const ImU32 red = IM_COL32(230, 70, 60, 255);
  ImVec2 poly[5] = {at(0, 0), at(4, 2.6f), at(17, 2.6f), at(17, -2.6f),
                    at(4, -2.6f)};
  dl->AddConvexPolyFilled(poly, 5, steel);
  dl->AddPolyline(poly, 5, ink, ImDrawFlags_Closed, 2.0f);
  // Crossguard, grip, pommel.
  dl->AddLine(at(17.5f, -7.0f), at(17.5f, 7.0f), ink, 5.5f);
  dl->AddLine(at(17.5f, -6.0f), at(17.5f, 6.0f), red, 3.0f);
  dl->AddLine(at(18.5f, 0), at(25.0f, 0), ink, 5.0f);
  dl->AddLine(at(19.0f, 0), at(24.5f, 0), red, 2.5f);
  dl->AddCircleFilled(at(26.5f, 0), 3.2f, ink);
  dl->AddCircleFilled(at(26.5f, 0), 2.0f, steel);
}

// Controller, playing a hero with an ability that picks an ally: choose the
// ally the stick points at and mark them, so the player can see who will
// get it before pressing the button. ClientPrediction aims at them while
// that button is held.
void ArenaView::drawPadAllyTarget() {
  PadState::allyAimed = false;
  if (!PadState::active || PadState::overlayOpen) return;
  const Player& local = prediction->getLocalPlayer();
  if (local.isDead()) return;
  const PadAim::AllyTargeting targeting =
      PadAim::allyTargeting(local.characterId);
  PadState::allyButtons = targeting.buttons;
  if (targeting.buttons == 0) return;

  std::vector<PadAim::Point> allies;
  const uint32_t me = localId();
  for (const auto& [id, view] : arena->players()) {
    if (id == me || view.state.characterId == 0 || !view.hasPosition) continue;
    if (view.state.health <= 0.0f) continue;
    allies.push_back({view.x, view.y});
  }
  const int picked = PadAim::pickAlly(
      local.x, local.y, PadState::aimDirX, PadState::aimDirY, allies.data(),
      static_cast<int>(allies.size()), targeting.range);
  if (picked < 0) return;

  PadState::allyAimed = true;
  PadState::allyX = allies[picked].x;
  PadState::allyY = allies[picked].y;

  // A ring around the ally at body height, where the reticle would sit.
  ImDrawList* fg = ImGui::GetForegroundDrawList();
  const ImVec2 at = toZoomedScreen(
      allies[picked].x, allies[picked].y - ClientPrediction::AIM_HEIGHT);
  fg->AddCircle(at, 26.0f, IM_COL32(0, 0, 0, 200), 28, 4.5f);
  fg->AddCircle(at, 26.0f, IM_COL32(130, 255, 180, 240), 28, 2.0f);
}

void ArenaView::handleHotkeys() {
  ImGuiIO& io = ImGui::GetIO();
  const bool padSuitToggle = PadState::toggleSuitRequested;
  PadState::toggleSuitRequested = false;
  if (io.WantTextInput) return;

  auto debug = [&](DebugCommandKind kind, uint8_t arg = 0) {
    DebugCommandPacket packet;
    packet.command = static_cast<uint8_t>(kind);
    packet.arg = arg;
    prediction->sendToServer(serialize(packet));
  };

  // R: ready up (intermission and the end screen), or, for the host of a
  // co-op lobby, Start.
  // Not in a fight: R is the ultimate there (MPLUS_SPIKE.md).
  const bool inFight = arena->phase() == Arena::MatchPhase::Round ||
                       arena->phase() == Arena::MatchPhase::BossFight;
  if (!inFight && ImGui::IsKeyPressed(ImGuiKey_R, false)) {
    const MatchPlayerState* me = arena->matchPlayer(localId());
    PlayerReadyPacket packet;
    packet.ready = (me && me->ready) ? 0 : 1;
    packet.admin = AdminMode::enabled() ? 1 : 0;
    prediction->sendToServer(serialize(packet));
  }
  // The suit screen is only yours to open and close during play. In the
  // intermission it is always up, and on the end screen it has no place;
  // a toggle there would leave it open, unseen, to pop up over the next
  // round.
  const MatchPhase phase =
      arena->hasMatch() ? arena->phase() : MatchPhase::Lobby;
  const bool suitIsForced = phase == MatchPhase::Intermission ||
                            phase == MatchPhase::Victory ||
                            phase == MatchPhase::Defeat;
  if (suitIsForced) {
    suitScreenOpen = false;
  } else if (ImGui::IsKeyPressed(ImGuiKey_B, false) || padSuitToggle) {
    suitScreenOpen = !suitScreenOpen;
  }
  // G: "I need help". The server stamps who and where and tells the crew.
  if (ImGui::IsKeyPressed(ImGuiKey_G, false) && arena->hasMatch() &&
      arena->phase() != MatchPhase::Lobby) {
    prediction->sendToServer(serialize(HelpPingPacket()));
  }
  // U: spend the crew's banked scrap on the ship's next tier (intermission).
  if (ImGui::IsKeyPressed(ImGuiKey_U, false) && canUpgradeShip()) {
    prediction->sendToServer(serialize(ShipUpgradePacket()));
  }

  // N: tour the planet. Frees the camera and jumps it to the next
  // landmark, the city, the far places and the four coasts, so the map can be
  // looked at without walking it (for reviewing the scenery; Y takes the camera
  // back).
  if (ImGui::IsKeyPressed(ImGuiKey_N, false) && props) {
    std::vector<std::pair<float, float>> stops;
    float cityX = 0.0f, cityY = 0.0f;
    int city = 0;
    for (const MapProp& p : *props) {
      if (p.kind == "city_block") {
        cityX += p.x;
        cityY += p.y;
        city++;
      } else if (p.kind == "monolith" || p.kind == "spire" ||
                 p.kind == "ribcage" || p.kind == "crater" ||
                 p.kind == "freighter") {
        stops.push_back({p.x, p.y});
      }
    }
    if (city > 0) stops.insert(stops.begin(), {cityX / city, cityY / city});
    // And the coast nearest each edge of the map's grid, to check the land
    // ends in sea and the grid's edge stays out of sight (issue #50).
    if (const TerrainGrid* grid = terrain()) {
      const int w = grid->width(), h = grid->height();
      for (int side = 0; side < 4; side++) {
        int bestInner = w + h, bestX = -1, bestY = -1;
        for (int ty = 0; ty < h; ty += 2) {
          for (int tx = 0; tx < w; tx += 2) {
            if (grid->biomeOf(tx, ty) == 0 || grid->blockedTile(tx, ty)) {
              continue;
            }
            int inner = side == 0   ? tx
                        : side == 1 ? ty
                        : side == 2 ? w - 1 - tx
                                    : h - 1 - ty;
            if (inner < bestInner) {
              bestInner = inner;
              bestX = tx;
              bestY = ty;
            }
          }
        }
        if (bestX < 0) continue;
        float wx, wy;
        grid->cornerToWorld(bestX + 0.5f, bestY + 0.5f, wx, wy);
        stops.push_back({wx, wy});
      }
    }
    if (!stops.empty()) {
      tourStop = (tourStop + 1) % static_cast<int>(stops.size());
      if (camera->isLocked()) camera->toggleMode();
      camera->x = stops[tourStop].first;
      camera->y = stops[tourStop].second -
                  liftAt(stops[tourStop].first, stops[tourStop].second);
    }
  }
  // L: the combat log, to read back what happened.
  if (ImGui::IsKeyPressed(ImGuiKey_L, false) && !ImGui::GetIO().WantTextInput) {
    combatLogOpen = !combatLogOpen;
  }
  // Z: nameplates on / off (saved by UISystem).
  if (ImGui::IsKeyPressed(ImGuiKey_Z, false) && !ImGui::GetIO().WantTextInput) {
    nameplates = !nameplates;
    EventBus::instance().publish(NameplatesToggledEvent{nameplates});
  }
  // F3: fog of war on / off, to compare (Ctrl+F3 spawns a Burner below).
  if (ImGui::IsKeyPressed(ImGuiKey_F3, false) &&
      !ImGui::IsKeyDown(ImGuiKey_LeftCtrl) &&
      !ImGui::IsKeyDown(ImGuiKey_RightCtrl)) {
    fogEnabled = !fogEnabled;
  }
  // F4: the look on / off, to compare with the plain render.
  if (ImGui::IsKeyPressed(ImGuiKey_F4, false) && presentation) {
    presentation->toggle();
  }

  // Playtest shortcuts
  // Ctrl+F1 / F2 / F3: the H4 questions where you aim (#126): a Bruiser,
  // a Hex totem, a Burner.
  const bool ctrl = ImGui::IsKeyDown(ImGuiKey_LeftCtrl) ||
                    ImGui::IsKeyDown(ImGuiKey_RightCtrl);
  if (ctrl) {
    const ImGuiKey keys[3] = {ImGuiKey_F1, ImGuiKey_F2, ImGuiKey_F3};
    const Arena::EnemyKind kinds[3] = {Arena::EnemyKind::VenoxaridBruiser,
                                       Arena::EnemyKind::VenoxaridHexTotem,
                                       Arena::EnemyKind::MagnarokBurner};
    for (int i = 0; i < 3; i++) {
      if (ImGui::IsKeyPressed(keys[i], false)) {
        debug(DebugCommandKind::SpawnQuestion, static_cast<uint8_t>(kinds[i]));
      }
    }
  }
  // F1: a Juggernaut where you aim; Shift+F1: a Behemoth.
  if (!ctrl && ImGui::IsKeyPressed(ImGuiKey_F1, false)) {
    bool shift = ImGui::IsKeyDown(ImGuiKey_LeftShift) ||
                 ImGui::IsKeyDown(ImGuiKey_RightShift);
    debug(shift ? DebugCommandKind::SpawnBehemoth
                : DebugCommandKind::SpawnJuggernaut);
  }
  // F2: the roof turrets; Shift+F2: a Diver where you aim (issue #107).
  if (!ctrl && ImGui::IsKeyPressed(ImGuiKey_F2, false)) {
    bool shift = ImGui::IsKeyDown(ImGuiKey_LeftShift) ||
                 ImGui::IsKeyDown(ImGuiKey_RightShift);
    debug(shift ? DebugCommandKind::SpawnDiver : DebugCommandKind::RoofTurrets);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_F5, false))
    debug(DebugCommandKind::SkipPhase);
  if (ImGui::IsKeyPressed(ImGuiKey_F6, false))
    debug(DebugCommandKind::GiveInfusions);
  // F7: a pack around you; Shift+F7: a Channeler and its pack where you aim.
  if (ImGui::IsKeyPressed(ImGuiKey_F7, false)) {
    bool shift = ImGui::IsKeyDown(ImGuiKey_LeftShift) ||
                 ImGui::IsKeyDown(ImGuiKey_RightShift);
    debug(shift ? DebugCommandKind::SpawnChanneler
                : DebugCommandKind::SpawnWave);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_F8, false))
    debug(DebugCommandKind::ToggleGodMode);
  // F9: kill everything; Shift+F9: the Mythic+ pack trial where you aim
  // (MPLUS_SPIKE.md): the round stops and a fresh pack drops.
  if (ImGui::IsKeyPressed(ImGuiKey_F9, false)) {
    bool shift = ImGui::IsKeyDown(ImGuiKey_LeftShift) ||
                 ImGui::IsKeyDown(ImGuiKey_RightShift);
    debug(shift ? DebugCommandKind::PackTrial : DebugCommandKind::KillAll);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_F10, false))
    debug(DebugCommandKind::SpawnBoss);
  // F11: a Venoxarid swarm; Shift+F11: a Warden and its prisoners where
  // you aim (issue #108).
  if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) {
    bool shift = ImGui::IsKeyDown(ImGuiKey_LeftShift) ||
                 ImGui::IsKeyDown(ImGuiKey_RightShift);
    if (shift) {
      debug(DebugCommandKind::SpawnWarden);
    } else {
      debug(DebugCommandKind::SpawnWave,
            static_cast<uint8_t>(Arena::Genus::Venoxarid));
    }
  }

  // Effect lab (F12): number keys drive each effect verb near the cursor.
  if (ImGui::IsKeyPressed(ImGuiKey_F12, false)) {
    effectLab = !effectLab;
    if (effectLab) {
      debug(DebugCommandKind::EffectLab,
            static_cast<uint8_t>(EffectLabAction::SpawnAllies));
    }
  }
  if (effectLab) {
    static const std::pair<ImGuiKey, EffectLabAction> LAB_KEYS[] = {
        {ImGuiKey_1, EffectLabAction::SpawnCrowd},
        {ImGuiKey_2, EffectLabAction::Poison},
        {ImGuiKey_3, EffectLabAction::AmplifyPoison},
        {ImGuiKey_4, EffectLabAction::SpreadPoison},
        {ImGuiKey_5, EffectLabAction::DetonatePoison},
        {ImGuiKey_6, EffectLabAction::Empower},
        {ImGuiKey_7, EffectLabAction::AmplifyEmpower},
        {ImGuiKey_8, EffectLabAction::SpreadEmpower},
        {ImGuiKey_9, EffectLabAction::EnrageEnemy},
        {ImGuiKey_0, EffectLabAction::Corrupt},
        {ImGuiKey_Minus, EffectLabAction::AfflictAllies},
        {ImGuiKey_Equal, EffectLabAction::Purify},
        {ImGuiKey_Backspace, EffectLabAction::WoundAllies},
        {ImGuiKey_F12, EffectLabAction::SpawnAllies},
    };
    for (const auto& [key, action] : LAB_KEYS) {
      if (key == ImGuiKey_F12) continue;
      if (ImGui::IsKeyPressed(key, false)) {
        debug(DebugCommandKind::EffectLab, static_cast<uint8_t>(action));
      }
    }
  }
}

bool ArenaView::trainingRoom = false;

// Training mode (MPLUS_SPIKE.md): your damage and healing this fight, and
// what each dummy is for. Top right, under the scoreboard.
void ArenaView::drawTrainingMeter() {
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const float W = ImGui::GetIO().DisplaySize.x;
  const float w = 250.0f, x = W - w - 12.0f, y = 12.0f;
  const ArenaClient::Meter* m = arena->meterFor(localId());
  const bool live =
      m && arena->nowMs() - m->lastMs <= ArenaClient::METER_IDLE_MS;
  dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + 112.0f),
                    IM_COL32(10, 12, 18, 200), 4.0f);
  auto line = [&](float ly, ImU32 color, float size, const char* s) {
    text(dl, ImVec2(x + 10.0f, y + ly), color, size, s, false);
  };
  line(6, IM_COL32(235, 225, 200, 255), 14.0f,
       live ? "TRAINING  - in combat" : "TRAINING");
  char buf[96];
  float secs = m ? m->seconds() : 0.0f;
  std::snprintf(buf, sizeof buf, "Damage  %8.0f   DPS %6.0f",
                m ? m->damage : 0.0f, m ? m->damage / secs : 0.0f);
  line(28, IM_COL32(255, 236, 190, 255), 13.0f, buf);
  std::snprintf(buf, sizeof buf, "Healing %8.0f   HPS %6.0f",
                m ? m->healing : 0.0f, m ? m->healing / secs : 0.0f);
  line(46, IM_COL32(150, 235, 150, 255), 13.0f, buf);
  int whole = m ? static_cast<int>(secs) : 0;
  std::snprintf(buf, sizeof buf, "Fight   %d:%02d", whole / 60, whole % 60);
  line(64, IM_COL32(200, 200, 210, 255), 13.0f, buf);
  line(84, IM_COL32(150, 150, 165, 255), 11.0f,
       "One lone dummy, five in a clump; the");
  line(97, IM_COL32(150, 150, 165, 255), 11.0f,
       "dummy apart hits back. 5 s idle: reset");
}

void ArenaView::drawEffectLabPanel() {
  if (!effectLab) return;
  static const char* LINES[] = {
      "EFFECT LAB  (F12 to close)",
      "1  spawn a crowd at the cursor",
      "2  poison    3  amplify x4",
      "4  spread    5  detonate all",
      "6  empower yourself   7  amplify x5",
      "8  share it with allies",
      "9  enrage an enemy   0  corrupt it",
      "-  afflict allies    =  purify them",
      "Backspace  wound allies to 30%",
  };
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  // Below the crew frames down the left (drawCrewFrames).
  float x = 14.0f, y = 372.0f;
  dl->AddRectFilled(ImVec2(x - 6, y - 6), ImVec2(x + 236, y + 9 * 15 + 4),
                    IM_COL32(10, 12, 20, 190), 4.0f);
  for (int i = 0; i < 9; i++) {
    text(dl, ImVec2(x, y + i * 15.0f),
         i == 0 ? IM_COL32(255, 220, 120, 255) : IM_COL32(220, 225, 235, 255),
         12.0f, LINES[i], false);
  }
}

// ---------------------------------------------------------------------------
// Ability bar + own health
// ---------------------------------------------------------------------------

void ArenaView::drawTargetPlate() {
  const ClientPrediction::Selection& sel = prediction->selected();
  if (sel.id != plateTargetId || sel.isEnemy != plateTargetIsEnemy) {
    plateTargetId = sel.id;
    plateTargetIsEnemy = sel.isEnemy;
    plateEffectMs.clear();
  }
  if (sel.id == 0) return;

  // What to show: a name, a line under it, health and shield.
  char name[64];
  const char* detail = "";
  float health = 0.0f, maxHealth = 1.0f, shield = 0.0f;
  ImU32 accent = IM_COL32(255, 80, 70, 255);  // enemies: the attack red
  if (sel.isEnemy) {
    auto it = arena->enemies().find(sel.id);
    if (it == arena->enemies().end()) return;
    const NetworkEnemyState& st = it->second.state;
    auto kind = static_cast<Arena::EnemyKind>(st.type);
    bool elite = (st.flags & EnemyFlags::Elite) != 0;
    std::snprintf(name, sizeof(name), "%s",
                  elite ? Text::fmt(Text::Id::HudEliteName,
                                    {{"name", Arena::enemyName(kind)}})
                              .c_str()
                        : Arena::enemyName(kind));
    if (st.dummy != 0) {
      std::snprintf(name, sizeof(name), "%s",
                    Text::cstr(st.dummy == 2 ? Text::Id::HudTankDummy
                                             : Text::Id::HudTrainingDummy));
    }
    detail = Arena::genusName(Arena::enemyDef(kind).genus);
    health = st.health;
    maxHealth = std::max(1.0f, st.maxHealth);
  } else {
    auto it = arena->players().find(sel.id);
    if (it == arena->players().end()) return;
    const PlayerState& st = it->second.state;
    const Arena::KitInfo* kit = Arena::kitInfo(st.characterId);
    std::snprintf(name, sizeof(name), "%s",
                  kit ? kit->name : Text::cstr(Text::Id::HudCrewmate));
    detail = kit ? Arena::archetypeName(Arena::crewRole(*kit)) : "";
    health = st.health;
    maxHealth = std::max(1.0f, st.maxHealth);
    shield = st.shield;
    accent = IM_COL32(110, 255, 160, 255);  // allies: the move green
  }

  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const float w = 300.0f;
  ImVec2 a(SCREEN_W * 0.5f - w * 0.5f, 78.0f);
  const std::vector<EffectInstance>& fx =
      effects ? effects->getEffects(sel.id, sel.isEnemy)
              : std::vector<EffectInstance>{};
  const float iconSize = 26.0f, iconGap = 4.0f;
  const int perRow =
      static_cast<int>((w - 16.0f + iconGap) / (iconSize + iconGap));
  int rows =
      fx.empty() ? 0 : (static_cast<int>(fx.size()) + perRow - 1) / perRow;
  // Enemies get an aggro row (#118 E2): who it is on, and your threat.
  const float aggroRow = sel.isEnemy ? 22.0f : 0.0f;
  const float fxTop = 50.0f + aggroRow;
  ImVec2 b(a.x + w, a.y + fxTop + rows * (iconSize + iconGap));
  dl->AddRectFilled(a, b, IM_COL32(12, 10, 18, 215), 6.0f);
  dl->AddRect(a, b, withAlpha(accent, 0.8f), 6.0f, 0, 1.5f);

  text(dl, ImVec2(a.x + 10.0f, a.y + 6.0f), IM_COL32(240, 240, 248, 255), 15.0f,
       name, false);
  text(dl,
       ImVec2(b.x - 10.0f -
                  ImGui::GetFont()->CalcTextSizeA(11.0f, 1e4f, 0.0f, detail).x,
              a.y + 9.0f),
       IM_COL32(170, 170, 185, 255), 11.0f, detail, false);

  // Health, with any shield laid over its end.
  ImVec2 barA(a.x + 10.0f, a.y + 27.0f), barB(b.x - 10.0f, a.y + 41.0f);
  healthBar(
      dl, barA, barB.x - barA.x, barB.y - barA.y, health, maxHealth, shield,
      sel.isEnemy ? IM_COL32(210, 60, 55, 255) : IM_COL32(80, 200, 120, 255),
      IM_COL32(40, 36, 48, 255));
  char hp[32];
  std::snprintf(hp, sizeof(hp), "%d / %d", static_cast<int>(std::ceil(health)),
                static_cast<int>(maxHealth));
  text(dl, ImVec2((barA.x + barB.x) * 0.5f, barA.y),
       IM_COL32(255, 255, 255, 255), 11.0f, hp);

  if (sel.isEnemy)
    drawPlateAggro(dl, sel.id, ImVec2(a.x + 10.0f, a.y + 47.0f), w - 20.0f);

  // Effects: icon, stacks, and the clock (its full turn is the longest time
  // left we have seen for it, so a refresh winds it back up).
  for (size_t k = 0; k < fx.size(); k++) {
    const EffectInstance& e = fx[k];
    float& full = plateEffectMs[static_cast<uint8_t>(e.type)];
    float base = EffectRegistry::get(e.type).baseDuration;
    if (full <= 0.0f) full = std::max(base, e.remainingDuration);
    if (e.remainingDuration > full) full = e.remainingDuration;
    float left = full > 0.0f && e.remainingDuration > 0.0f
                     ? e.remainingDuration / full
                     : -1.0f;
    int row = static_cast<int>(k) / perRow, col = static_cast<int>(k) % perRow;
    ImVec2 c(a.x + 10.0f + iconSize * 0.5f + col * (iconSize + iconGap),
             a.y + fxTop + iconSize * 0.5f + row * (iconSize + iconGap));
    effectFx.drawEffect(dl, c, iconSize, e, left);
    ImVec2 m = ImGui::GetIO().MousePos;
    if (std::abs(m.x - c.x) <= iconSize * 0.5f &&
        std::abs(m.y - c.y) <= iconSize * 0.5f) {
      if (e.mark == EffectMark::Gore) {
        const Arena::KitInfo* v = Arena::kitInfo(Arena::CharacterId::Volgore);
        ImGui::SetTooltip("%s  %.1fs", Arena::slotAbility(*v, 10)->name,
                          e.markMs / 1000.0f);
      } else {
        ImGui::SetTooltip("%s x%d  %.1fs", EffectRegistry::get(e.type).name,
                          e.stacks, e.remainingDuration / 1000.0f);
      }
    }
  }
  // Effects that ended let go of their clocks.
  for (auto it = plateEffectMs.begin(); it != plateEffectMs.end();) {
    bool still = false;
    for (const EffectInstance& e : fx) {
      still |= static_cast<uint8_t>(e.type) == it->first;
    }
    it = still ? std::next(it) : plateEffectMs.erase(it);
  }
}

// The target plate's aggro row (#118 E2): "ON <hero>" in that hero's crew
// colour (red "ON YOU" when it is you), and your threat on it as a bar. The
// bar fills toward what it takes to pull it (its holder's threat x the
// switch margin, the tick); when you hold it the tick is the runner-up.
void ArenaView::drawPlateAggro(ImDrawList* dl, uint32_t enemyId, ImVec2 at,
                               float width) {
  auto it = arena->enemies().find(enemyId);
  if (it == arena->enemies().end()) return;
  const NetworkEnemyState& st = it->second.state;
  uint32_t me = localId();
  bool fighting = st.state == static_cast<uint8_t>(EnemyState::Chase) ||
                  st.state == static_cast<uint8_t>(EnemyState::Attack);
  bool confused = (st.flags & EnemyFlags::Confused) != 0;

  char on[48];
  ImU32 onColour = IM_COL32(170, 170, 185, 255);
  if (!fighting) {
    std::snprintf(on, sizeof(on), "%s", Text::cstr(Text::Id::HudAggroIdle));
  } else if (st.targetId == me) {
    std::snprintf(on, sizeof(on), "%s",
                  Text::cstr((st.flags2 & EnemyFlags2::Taunted)
                                 ? Text::Id::HudAggroTauntedByYou
                                 : Text::Id::HudAggroOnYou));
    onColour = IM_COL32(255, 90, 70, 255);
  } else if (st.targetId != 0) {
    auto p = arena->players().find(st.targetId);
    uint32_t character =
        p != arena->players().end() ? p->second.state.characterId : 0;
    const Arena::KitInfo* kit = Arena::kitInfo(character);
    const char* hero =
        kit ? kit->name : Text::cstr(Text::Id::HudAggroACrewmate);
    std::snprintf(on, sizeof(on), "%s",
                  Text::fmt((st.flags2 & EnemyFlags2::Taunted)
                                ? Text::Id::HudAggroTauntedBy
                                : Text::Id::HudAggroOn,
                            {{"hero", hero}})
                      .c_str());
    for (char* c = on; *c; c++) *c = static_cast<char>(std::toupper(*c));
    onColour = rgba(crewRgb(character), 1.0f);
  } else if (confused) {
    std::snprintf(on, sizeof(on), "%s", Text::cstr(Text::Id::HudAggroConfused));
  } else if ((st.flags2 & EnemyFlags2::OnShip) != 0) {
    std::snprintf(on, sizeof(on), "%s", Text::cstr(Text::Id::HudAggroOnShip));
  } else if ((st.flags2 & EnemyFlags2::Channeling) != 0) {
    std::snprintf(on, sizeof(on), "%s", Text::cstr(Text::Id::HudAggroCasting));
    onColour = IM_COL32(255, 215, 110, 255);
  } else {
    std::snprintf(on, sizeof(on), "%s", Text::cstr(Text::Id::HudAggroNoHero));
  }
  const float labelW = 140.0f;  // fits "TAUNTED BY VOLGORE"
  if (fighting && st.targetId != 0) {
    // A chip in the holder's colour, as over the enemy.
    ImVec2 c(at.x + 5.0f, at.y + 7.0f);
    dl->AddQuadFilled(ImVec2(c.x, c.y - 5), ImVec2(c.x + 5, c.y),
                      ImVec2(c.x, c.y + 5), ImVec2(c.x - 5, c.y), onColour);
  }
  text(dl, ImVec2(at.x + (fighting && st.targetId != 0 ? 14.0f : 0.0f), at.y),
       onColour, 12.0f, on, false);

  // Your threat.
  float mine = st.threatOf(me);
  bool holding = fighting && st.targetId == me;
  float holder = st.targetId != 0 ? st.threatOf(st.targetId) : 0.0f;
  float runnerUp = 0.0f;
  for (int i = 0; i < st.threatCount; i++) {
    if (st.threatPlayer[i] != me)
      runnerUp = std::max(runnerUp, static_cast<float>(st.threat[i]));
  }
  float pull = holding ? runnerUp : holder * Arena::Tuning::THREAT_SWITCH;
  float scale = std::max({mine, pull, 1.0f});
  ImVec2 barA(at.x + labelW, at.y + 1.0f), barB(at.x + width, at.y + 13.0f);
  const PlayerState* local = nullptr;
  if (auto p = arena->players().find(me); p != arena->players().end()) {
    local = &p->second.state;
  }
  // Your crew colour, dimmed so the label on the bar stays readable.
  Rgb mineRgb = crewRgb(local ? local->characterId : 0);
  ImU32 mineColour =
      rgba(Rgb{mineRgb.r * 0.62f, mineRgb.g * 0.62f, mineRgb.b * 0.62f}, 1.0f);
  dl->AddRectFilled(barA, barB, IM_COL32(40, 36, 48, 255), 2.0f);
  if (mine > 0.0f) {
    dl->AddRectFilled(barA,
                      ImVec2(barA.x + (barB.x - barA.x) * mine / scale, barB.y),
                      mineColour, 2.0f);
  }
  if (pull > 0.0f) {
    float x = barA.x + (barB.x - barA.x) * pull / scale;
    dl->AddLine(ImVec2(x, barA.y - 3.0f), ImVec2(x, barB.y + 3.0f),
                IM_COL32(255, 255, 255, 230), 2.0f);
  }
  // Said on the bar. Held with no threat means it is on you because you
  // are the nearest: one hit from anyone takes it.
  Text::Id labelId = holding ? (mine <= 0.0f ? Text::Id::HudThreatNearestYou
                                             : Text::Id::HudThreatYouHold)
                     : mine <= 0.0f ? Text::Id::HudThreatNone
                                    : Text::Id::HudThreatYours;
  if (!holding && mine > 0.0f && pull > 0.0f && mine >= pull) {
    labelId = Text::Id::HudThreatPulling;
  }
  const char* label = Text::cstr(labelId);
  text(dl, ImVec2((barA.x + barB.x) * 0.5f + 1.0f, barA.y),
       IM_COL32(0, 0, 0, 220), 10.0f, label);
  text(dl, ImVec2((barA.x + barB.x) * 0.5f, barA.y - 1.0f),
       IM_COL32(255, 255, 255, 255), 10.0f, label);
}

void ArenaView::drawAbilityBar() {
  auto it = arena->players().find(localId());
  if (it == arena->players().end()) return;
  const PlayerState& state = it->second.state;
  const Arena::KitInfo* kit = Arena::kitInfo(state.characterId);
  if (!kit) return;
  const MatchPlayerState* me = arena->matchPlayer(localId());
  Genus core = me ? static_cast<Genus>(me->coreGenus) : Genus::None;

  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const float slotBox = 58.0f, gap = 10.0f;
  const bool twelve = kit->twelveSlot;
  const int barCount = twelve ? 7 : 6;
  const float totalWidth = barCount * slotBox + (barCount - 1) * gap;
  const float left = (SCREEN_W - totalWidth) * 0.5f;
  const float top = SCREEN_H - slotBox - 30.0f;
  // The Shift row sits above the plain row; everything else moves up.
  const float shiftBox = 46.0f;
  const float rowLift = twelve ? shiftBox + 8.0f : 0.0f;
  struct Tile {
    int slot;
    float x, y, size;
  };
  std::vector<Tile> tiles;
  for (int i = 0; i < barCount; i++) {
    const float x = left + i * (slotBox + gap);
    if (!twelve) {
      tiles.push_back({CLASSIC_BAR[i], x, top, slotBox});
      continue;
    }
    tiles.push_back({TWELVE_BOTTOM[i], x, top, slotBox});
    if (TWELVE_TOP[i] >= 0) {
      tiles.push_back({TWELVE_TOP[i], x + (slotBox - shiftBox) * 0.5f,
                       top - shiftBox - 8.0f, shiftBox});
    }
  }

  // Health
  {
    const float width = totalWidth, height = 16.0f;
    ImVec2 at(left, top - rowLift - 30.0f);
    float fraction = state.health / std::max(1.0f, state.maxHealth);
    ImU32 fill = fraction > 0.35f ? IM_COL32(70, 210, 100, 255)
                                  : IM_COL32(230, 70, 60, 255);
    healthBar(dl, at, width, height, state.health, state.maxHealth,
              state.shield, fill, IM_COL32(10, 12, 20, 220));
    const bool volgore = state.characterId == Arena::CharacterId::Volgore;
    if (volgore && state.kitY > 0.0f) {
      // In the red (Death Refused): the bar is his way back, filling from
      // the left; the clock to fill it is on the buff over his head.
      dl->AddRectFilled(at, ImVec2(at.x + width, at.y + height),
                        IM_COL32(40, 0, 0, 240), 3.0f);
      dl->AddRectFilled(at, ImVec2(at.x + width * state.kitX, at.y + height),
                        IM_COL32(220, 20, 30, 255), 3.0f);
    }
    char buffer[48];
    if (state.shield > 0.5f) {
      std::snprintf(buffer, sizeof(buffer), "%.0f / %.0f  (+%.0f)",
                    state.health, state.maxHealth, state.shield);
    } else {
      std::snprintf(buffer, sizeof(buffer), "%.0f / %.0f", state.health,
                    state.maxHealth);
    }
    text(dl, ImVec2(left + width * 0.5f, at.y + 1.0f),
         IM_COL32(255, 255, 255, 255), 13.0f, buffer);
    text(dl, ImVec2(left, at.y - 20.0f), IM_COL32(255, 255, 255, 230), 14.0f,
         Text::fmt(Text::Id::HudHeroAndRole,
                   {{"hero", kit->name},
                    {"role", Arena::archetypeName(Arena::shownRole(
                                 *kit, state.resource))}})
             .c_str(),
         false);
  }

  if (state.characterId == Arena::CharacterId::Fagan && state.chargeSlot == 1) {
    text(dl, ImVec2(SCREEN_W * 0.5f, top - 78.0f), IM_COL32(255, 226, 155, 255),
         13.0f, Text::cstr(Text::Id::HudFaganRelicChords));
  }

  // Own effects, as chips above the health bar
  if (effects) {
    float x = left + totalWidth;
    char buffer[40];
    for (const EffectInstance& effect : effects->getEffects(localId(), false)) {
      bool buff =
          EffectRegistry::getCategory(effect.type) == EffectCategory::Buff;
      if (effect.stacks > 1) {
        std::snprintf(buffer, sizeof(buffer), "%s x%d",
                      EffectRegistry::getName(effect.type), effect.stacks);
      } else {
        std::snprintf(buffer, sizeof(buffer), "%s",
                      EffectRegistry::getName(effect.type));
      }
      ImVec2 size =
          ImGui::GetFont()->CalcTextSizeA(13.0f, 1000.0f, 0.0f, buffer);
      x -= size.x + 14.0f;
      ImVec2 a(x, top - rowLift - 56.0f),
          b(x + size.x + 10.0f, top - rowLift - 37.0f);
      dl->AddRectFilled(
          a, b, buff ? IM_COL32(70, 60, 20, 220) : IM_COL32(80, 24, 60, 220),
          4.0f);
      dl->AddRect(
          a, b,
          buff ? IM_COL32(255, 220, 110, 255) : IM_COL32(255, 130, 200, 255),
          4.0f);
      text(dl, ImVec2(a.x + 5.0f, a.y + 3.0f), IM_COL32(255, 255, 255, 255),
           13.0f, buffer, false);
    }
  }

  // Slots
  ImVec2 mouse = ImGui::GetIO().MousePos;
  for (const Tile& tile : tiles) {
    const int slot = tile.slot;
    const float box = tile.size;
    bool isCore = slot == static_cast<int>(Arena::AbilitySlot::Core);
    // A hero's alternate forms (El Presidente holding a foe) show their own
    // name and description.
    const Arena::AbilityInfo* alternate =
        isCore
            ? nullptr
            : Arena::alternateAbility(state.characterId, slot, state.resource);
    if (!isCore && !alternate &&
        state.characterId == Arena::CharacterId::Zephyr)
      alternate = Arena::zephyrAlternate(slot, state.kitMode);
    const Arena::AbilityInfo* inSlot = Arena::slotAbility(*kit, slot);
    if (!isCore && !alternate && !inSlot) continue;
    const Arena::AbilityInfo& ability =
        isCore ? Arena::coreAbility(core) : (alternate ? *alternate : *inSlot);
    bool available = !isCore || core != Genus::None;

    ImVec2 a(tile.x, tile.y);
    ImVec2 b(a.x + box, a.y + box);
    ImU32 accent = isCore ? genusColor(core) : IM_COL32(255, 255, 255, 255);
    if (isCore && core == Genus::None) accent = IM_COL32(120, 120, 130, 255);

    dl->AddRectFilled(a, b, IM_COL32(18, 20, 32, 230), 6.0f);

    // The icon, if it has one; otherwise its name inside the box, wrapped
    // to two short lines. Both rows are equally bright: a dark tile
    // means the ability is not ready.
    Texture* icon = available ? abilityIcon(ability.icon) : nullptr;
    if (icon) {
      dl->AddImageRounded((ImTextureID)(intptr_t)icon->getID(), a, b,
                          ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                          IM_COL32_WHITE, 6.0f);
    } else if (available) {
      std::string name = ability.shortName ? ability.shortName : ability.name;
      size_t split = name.find(' ', name.size() / 3);
      std::string line1 =
          split == std::string::npos ? name : name.substr(0, split);
      std::string line2 =
          split == std::string::npos ? "" : name.substr(split + 1);
      if (line1.size() > 9) line1 = line1.substr(0, 8) + ".";
      if (line2.size() > 9) line2 = line2.substr(0, 8) + ".";
      text(dl, ImVec2(a.x + box * 0.5f, a.y + 18.0f), withAlpha(accent, 0.95f),
           11.0f, line1.c_str());
      if (!line2.empty()) {
        text(dl, ImVec2(a.x + box * 0.5f, a.y + 30.0f),
             withAlpha(accent, 0.95f), 11.0f, line2.c_str());
      }
    } else {
      text(dl, ImVec2(a.x + box * 0.5f, a.y + 22.0f),
           IM_COL32(150, 150, 160, 255), 11.0f,
           Text::cstr(Text::Id::HudNoCore));
    }

    // Cooldown shade drains from the top.
    float remaining = state.cooldowns[slot] * 10.0f;
    if (available && remaining > 0.0f && ability.cooldownMs > 0.0f) {
      float fraction = std::min(1.0f, remaining / ability.cooldownMs);
      dl->AddRectFilled(a, ImVec2(b.x, a.y + box * fraction),
                        IM_COL32(0, 0, 0, 170), 6.0f);
      if (remaining >= 950.0f) {
        char buffer[8];
        std::snprintf(buffer, sizeof(buffer), "%.0f",
                      std::ceil(remaining / 1000.0f));
        text(dl, ImVec2(a.x + box * 0.5f, a.y + 38.0f),
             IM_COL32(255, 255, 255, 255), 16.0f, buffer);
      }
    }

    bool charging = state.chargeSlot == slot;
    const bool kade = state.characterId == Arena::CharacterId::Kade;
    if (kade && slot == 0) {
      // Prismatic Advantage: his mirror charges, on the box's top edge.
      // Lit for a charge ready; the next one fills from the bottom as it
      // comes back.
      const int ready = Arena::KadeMode::charges(state.resource);
      const float progress = Arena::KadeMode::rechargeProgress(state.resource);
      const float pw = 9.0f, ph = 13.0f, pg = 5.0f;
      float x0 = a.x + box * 0.5f - (3.0f * pw + 2.0f * pg) * 0.5f;
      for (int i = 0; i < Arena::KadeMode::MAX_MIRRORS; i++) {
        ImVec2 p0(x0 + i * (pw + pg), a.y - ph * 0.5f);
        ImVec2 p1(p0.x + pw, p0.y + ph);
        dl->AddRectFilled(p0, p1, IM_COL32(10, 12, 24, 240), 2.0f);
        float fill = i < ready ? 1.0f : (i == ready ? progress : 0.0f);
        if (fill > 0.0f) {
          float top = p1.y - 1.5f - (ph - 3.0f) * fill;
          dl->AddRectFilled(ImVec2(p0.x + 1.5f, top),
                            ImVec2(p1.x - 1.5f, p1.y - 1.5f),
                            i < ready ? IM_COL32(90, 160, 255, 255)
                                      : IM_COL32(60, 100, 170, 200),
                            1.5f);
        }
        dl->AddRect(p0, p1, IM_COL32(220, 214, 200, 255), 2.0f, 0, 1.5f);
      }
      if (ready == 0 && progress < 1.0f) {
        // Out of charges: the box reads as cooling down.
        float left = (1.0f - progress) * Arena::KadeMode::CHARGE_MS;
        dl->AddRectFilled(a, ImVec2(b.x, a.y + box * (1.0f - progress)),
                          IM_COL32(0, 0, 0, 170), 6.0f);
        char secs[8];
        std::snprintf(secs, sizeof(secs), "%.0f", std::ceil(left / 1000.0f));
        text(dl, ImVec2(a.x + box * 0.5f, a.y + 38.0f),
             IM_COL32(255, 255, 255, 255), 16.0f, secs);
      }
    }
    if (state.characterId == Arena::CharacterId::Mordryn && slot == 0) {
      const float rage = state.resource / 255.0f;
      const ImVec2 meterStart(a.x + 4.0f, a.y - 5.0f);
      const ImVec2 meterEnd(b.x - 4.0f, a.y + 1.0f);
      dl->AddRectFilled(meterStart, meterEnd, IM_COL32(10, 12, 24, 240), 2.0f);
      dl->AddRectFilled(
          meterStart,
          ImVec2(meterStart.x + (meterEnd.x - meterStart.x) * rage, meterEnd.y),
          state.resource == 255 ? IM_COL32(255, 120, 50, 255)
                                : IM_COL32(164, 78, 207, 255),
          2.0f);
    }
    if (state.characterId == Arena::CharacterId::Jeff && slot == 0) {
      // Biomass Reactor: the beam's heat along the box's top edge. Venting,
      // it blinks red and the box reads as a reload.
      const float heat = state.resource / 255.0f;
      const bool venting = Arena::JeffMode::overheated(state.kitMode);
      ImVec2 h0(a.x + 4.0f, a.y - 5.0f), h1(b.x - 4.0f, a.y + 1.0f);
      dl->AddRectFilled(h0, h1, IM_COL32(10, 12, 24, 240), 2.0f);
      if (heat > 0.0f) {
        bool blink = venting && std::fmod(ImGui::GetTime(), 0.25) < 0.125;
        ImU32 fill = venting ? (blink ? IM_COL32(255, 70, 50, 255)
                                      : IM_COL32(150, 30, 20, 255))
                             : IM_COL32(255, static_cast<int>(200 - 130 * heat),
                                        static_cast<int>(60 - 40 * heat), 255);
        dl->AddRectFilled(
            ImVec2(h0.x + 1.0f, h0.y + 1.0f),
            ImVec2(h0.x + 1.0f + (h1.x - h0.x - 2.0f) * heat, h1.y - 1.0f),
            fill, 1.5f);
      }
      dl->AddRect(h0, h1, IM_COL32(220, 214, 200, 255), 2.0f, 0, 1.0f);
      if (venting) {
        dl->AddRectFilled(a, ImVec2(b.x, a.y + box * heat),
                          IM_COL32(0, 0, 0, 150), 6.0f);
        text(dl, ImVec2(a.x + box * 0.5f, a.y + 38.0f),
             IM_COL32(255, 120, 90, 255), 12.0f, Text::cstr(Text::Id::HudVent));
      }
    }
    if (state.characterId == Arena::CharacterId::Volgore && slot == 6) {
      // Scar Tissue's charges, in the corner.
      char charges[8];
      std::snprintf(charges, sizeof(charges), "%d",
                    static_cast<int>(state.propX + 0.5f));
      dl->AddRectFilled(ImVec2(b.x - 15.0f, b.y - 15.0f), b,
                        IM_COL32(10, 12, 24, 230), 3.0f);
      text(dl, ImVec2(b.x - 7.5f, b.y - 14.0f), IM_COL32(255, 255, 255, 255),
           12.0f, charges);
    }
    if (state.characterId == Arena::CharacterId::Volgore && slot == 3) {
      // Fury, along the top of Reaver's Cleave.
      const float fury = (state.kitMode & 0x7F) /
                         static_cast<float>(Arena::Tuning::VOLGORE_FURY_MAX);
      const ImVec2 m0(a.x + 4.0f, a.y - 5.0f), m1(b.x - 4.0f, a.y + 1.0f);
      dl->AddRectFilled(m0, m1, IM_COL32(10, 12, 24, 240), 2.0f);
      dl->AddRectFilled(m0, ImVec2(m0.x + (m1.x - m0.x) * fury, m1.y),
                        IM_COL32(230, 60, 40, 255), 2.0f);
    }
    if (state.characterId == Arena::CharacterId::Jeff && slot == 1 &&
        Arena::JeffMode::treads(state.kitMode)) {
      // Usable on treads: it stands him up first.
      text(dl, ImVec2(a.x + box * 0.5f, a.y + 38.0f),
           IM_COL32(200, 200, 210, 255), 11.0f, Text::cstr(Text::Id::HudLegs));
    }
    if (charging && !(kade && slot == 0)) {
      float progress = state.charge / 255.0f;
      dl->AddRectFilled(ImVec2(a.x, b.y - 6.0f),
                        ImVec2(a.x + box * progress, b.y),
                        IM_COL32(255, 210, 90, 255), 3.0f);
    }
    bool ready = available && remaining <= 0.0f;
    dl->AddRect(a, b,
                charging ? IM_COL32(255, 210, 90, 255)
                         : (ready ? withAlpha(accent, 0.9f)
                                  : IM_COL32(90, 90, 100, 255)),
                6.0f, 0, charging ? 3.0f : 2.0f);

    // Key cap: under the tile; for the smaller Shift row, inside its
    // top-left corner (under it is the plain row).
    const char* key =
        slotKey(slot, prediction->modernControls(), state.characterId);
    if (box < slotBox) {
      ImVec2 size = ImGui::GetFont()->CalcTextSizeA(10.0f, 100.0f, 0.0f, key);
      dl->AddRectFilled(a, ImVec2(a.x + size.x + 6.0f, a.y + 13.0f),
                        IM_COL32(8, 10, 18, 220), 4.0f);
      text(dl, ImVec2(a.x + 3.0f, a.y + 1.0f), IM_COL32(230, 230, 240, 255),
           10.0f, key, false);
    } else {
      text(dl, ImVec2(a.x + box * 0.5f, b.y + 4.0f),
           IM_COL32(230, 230, 240, 255), 12.0f, key);
    }

    if (mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y) {
      ImGui::BeginTooltip();
      ImGui::PushTextWrapPos(320.0f);
      ImGui::TextColored(
          ImVec4(1.0f, 0.86f, 0.5f, 1.0f), "%s  [%s]", ability.name,
          slotKey(slot, prediction->modernControls(), state.characterId));
      ImGui::TextUnformatted(ability.description);
      if (ability.cooldownMs > 0.0f) {
        ImGui::TextDisabled(
            "%s",
            Text::fmt(Text::Id::HudCooldown,
                      {{"seconds", Text::num(ability.cooldownMs / 1000.0f, 1)}})
                .c_str());
      }
      ImGui::PopTextWrapPos();
      ImGui::EndTooltip();
    }
  }

  // Passive, left of the bar
  {
    ImVec2 a(left - 190.0f, top + 4.0f), b(left - 14.0f, top + slotBox - 4.0f);
    panel(dl, a, b, 0.6f);
    // Long names are cut to the panel; the tooltip has the whole thing.
    std::string passive =
        Text::fmt(Text::Id::HudPassive, {{"name", kit->passiveName}});
    const float room = b.x - a.x - 16.0f;
    ImFont* font = ImGui::GetFont();
    if (font->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, passive.c_str()).x > room) {
      while (
          passive.size() > 12 &&
          font->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, (passive + "...").c_str())
                  .x > room) {
        passive.pop_back();
      }
      passive += "...";
    }
    text(dl, ImVec2(a.x + 8.0f, a.y + 5.0f), IM_COL32(255, 220, 128, 255),
         12.0f, passive.c_str(), false);
    if (mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y) {
      ImGui::BeginTooltip();
      ImGui::PushTextWrapPos(320.0f);
      ImGui::TextColored(ImVec4(1.0f, 0.86f, 0.5f, 1.0f), "%s",
                         kit->passiveName);
      ImGui::TextUnformatted(kit->passiveDescription);
      ImGui::PopTextWrapPos();
      ImGui::EndTooltip();
    }
    // Infusions summary
    if (me) {
      int unslotted = 0;
      for (const auto& genusRow : me->inventory) {
        for (const auto& partRow : genusRow) {
          for (uint8_t n : partRow) unslotted += n;
        }
      }
      char buffer[64];
      std::snprintf(
          buffer, sizeof(buffer), "%s",
          Text::fmt(Text::Id::HudInfusionsInPack, {{"count", unslotted}})
              .c_str());
      text(dl, ImVec2(a.x + 8.0f, a.y + 22.0f),
           unslotted > 0 ? IM_COL32(150, 255, 190, 255)
                         : IM_COL32(170, 170, 180, 255),
           12.0f, buffer, false);
      text(dl, ImVec2(a.x + 8.0f, a.y + 36.0f), IM_COL32(150, 150, 165, 255),
           11.0f,
           Text::cstr(PadState::active ? (PadState::twelveSlot
                                              ? Text::Id::HudSuitScoresPadTwelve
                                              : Text::Id::HudSuitScoresPad)
                                       : Text::Id::HudSuitScores),
           false);
    }
  }
}

// ---------------------------------------------------------------------------
// Round / zone / ship
// ---------------------------------------------------------------------------

// An instance run (INSTANCE_0.md): the run clock (shown; no stakes yet),
// the enemy forces bar, deaths. In place of the round, ship and scrap.
void ArenaView::drawInstanceBar() {
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const MatchStatePacket& match = arena->match();
  ImVec2 a(SCREEN_W * 0.5f - 190.0f, 8.0f), b(SCREEN_W * 0.5f + 190.0f, 78.0f);
  panel(dl, a, b);
  const std::string clock = formatTime(match.runClock);
  // finished: 1 won (the last boss down), 2 the crew wiped.
  const bool done = match.finished == 1;
  const bool wiped = match.finished == 2;
  // The segment from the doors opened: door 1 opens the Juggernaut's room,
  // 2 the Brood Pens (after it), 3 the Altar approach (after the Overlord).
  const int doors = static_cast<int>(std::bitset<32>(match.doorsOpen).count());
  const Text::Id place = doors < 2    ? Text::Id::HudInstanceYard
                         : doors == 2 ? Text::Id::HudInstanceBroodPens
                                      : Text::Id::HudInstanceAltar;
  // The result lines take only the time; the live title also names the place.
  const std::string title =
      done    ? Text::fmt(Text::Id::HudInstanceDone, {{"time", clock}})
      : wiped ? Text::fmt(Text::Id::HudInstanceWiped, {{"time", clock}})
              : Text::fmt(Text::Id::HudInstanceTitle,
                          {{"place", Text::get(place)}, {"time", clock}});
  text(dl, ImVec2(SCREEN_W * 0.5f, a.y + 6.0f),
       done    ? IM_COL32(140, 255, 160, 255)
       : wiped ? IM_COL32(255, 120, 110, 255)
               : IM_COL32(255, 255, 255, 255),
       20.0f, title.c_str());
  if (match.finished != 0) {
    // The result holds the screen, then a fresh run starts at the entrance.
    // A won run leaves by its exit: the line says where to go.
    const std::string restart =
        match.exitStage != 0
            ? RunEnding::hintLine(match)
            : Text::fmt(Text::Id::HudInstanceRestart,
                        {{"seconds", static_cast<int>(match.restartIn)}});
    // Under the top bar, not mid-screen: while a won run's exit is open the
    // ring (and its name and countdown) must stay clear of the panel.
    const float panelY = match.exitStage != 0 ? 92.0f : SCREEN_H * 0.32f;
    ImVec2 ra(SCREEN_W * 0.5f - 170.0f, panelY);
    ImVec2 rb(SCREEN_W * 0.5f + 170.0f, panelY + 64.0f);
    panel(dl, ra, rb);
    text(dl, ImVec2(SCREEN_W * 0.5f, ra.y + 8.0f),
         done ? IM_COL32(140, 255, 160, 255) : IM_COL32(255, 120, 110, 255),
         24.0f, title.c_str());
    text(dl, ImVec2(SCREEN_W * 0.5f, ra.y + 40.0f),
         IM_COL32(240, 225, 200, 255), 14.0f, restart.c_str());
  }
  const int required = std::max<int>(1, match.forcesRequired);
  const float fraction =
      std::min(1.0f, match.forces / static_cast<float>(required));
  const int pct =
      static_cast<int>(std::floor(100.0f * match.forces / required));
  // The forces bar: amber filling, green once the count is met.
  bar(dl, ImVec2(a.x + 14.0f, a.y + 34.0f), 352.0f, 12.0f, fraction,
      fraction >= 1.0f ? IM_COL32(120, 230, 140, 255)
                       : IM_COL32(240, 180, 70, 255));
  const std::string forces = Text::fmt(
      Text::Id::HudInstanceForces, {{"forces", static_cast<int>(match.forces)},
                                    {"required", required},
                                    {"pct", pct}});
  text(dl, ImVec2(SCREEN_W * 0.5f, a.y + 48.0f), IM_COL32(240, 225, 200, 255),
       13.0f, forces.c_str());
  if (match.deaths > 0) {
    const std::string deaths = Text::fmt(
        Text::Id::HudInstanceDeaths,
        {{"deaths", static_cast<int>(match.deaths)},
         {"penalty", static_cast<int>(match.deaths *
                                      Arena::Tuning::Inst::DEATH_PENALTY_S)}});
    text(dl, ImVec2(SCREEN_W * 0.5f, b.y + 4.0f), IM_COL32(255, 140, 120, 230),
         13.0f, deaths.c_str());
  }
}

// The scrap you carry, as a resource tracker in the top left corner (above
// the crew frames, which start at y=92): an icon and a number, hidden at
// zero. The count used to float over the hero's head.
void ArenaView::drawScrapTracker() {
  const MatchPlayerState* mp = arena->matchPlayer(localId());
  if (!mp || mp->scrapCarried == 0) return;
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const ImVec2 a(10.0f, 10.0f), b(104.0f, 38.0f);
  panel(dl, a, b);
  // A chunk of scrap: a copper plate with a dark outline and a bright edge.
  const float cx = a.x + 18.0f, cy = (a.y + b.y) * 0.5f;
  const ImVec2 hull[5] = {{cx - 9.0f, cy - 3.0f},
                          {cx - 3.0f, cy - 8.0f},
                          {cx + 8.0f, cy - 5.0f},
                          {cx + 9.0f, cy + 5.0f},
                          {cx - 6.0f, cy + 8.0f}};
  dl->AddConvexPolyFilled(hull, 5, IM_COL32(176, 112, 54, 255));
  dl->AddPolyline(hull, 5, IM_COL32(255, 200, 110, 255), ImDrawFlags_Closed,
                  1.5f);
  dl->AddLine(ImVec2(cx - 4.0f, cy - 2.0f), ImVec2(cx + 5.0f, cy - 1.0f),
              IM_COL32(255, 220, 160, 200), 1.5f);
  const std::string count =
      Text::fmt(Text::Id::HudScrapCarried,
                {{"scrap", static_cast<int>(mp->scrapCarried)}});
  text(dl, ImVec2(a.x + 36.0f, a.y + 5.0f), IM_COL32(255, 200, 110, 255), 16.0f,
       count.c_str(), false);
}

void ArenaView::drawStatusBar() {
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const MatchStatePacket& match = arena->match();
  MatchPhase phase = arena->phase();
  if (match.instance && phase != MatchPhase::Lobby) {
    drawInstanceBar();
    return;
  }

  ImVec2 a(SCREEN_W * 0.5f - 190.0f, 8.0f), b(SCREEN_W * 0.5f + 190.0f, 70.0f);
  panel(dl, a, b);

  std::string title;
  ImU32 titleColor = IM_COL32(255, 255, 255, 255);
  switch (phase) {
    case MatchPhase::Lobby:
    case MatchPhase::Intro:  // the HUD is hidden under the intro
      title = Text::get(Text::Id::HudTitleCrashSite);
      break;
    case MatchPhase::Round:
      title = Text::fmt(Text::Id::HudTitleRound,
                        {{"round", static_cast<int>(match.round)},
                         {"rounds", static_cast<int>(match.roundCount)},
                         {"time", formatTime(match.timeRemaining)}});
      if (match.timeRemaining < 25.0f) titleColor = IM_COL32(255, 120, 90, 255);
      break;
    case MatchPhase::Intermission:
      title = Text::fmt(Text::Id::HudTitleNight,
                        {{"night", static_cast<int>(match.round)},
                         {"time", formatTime(match.timeRemaining)}});
      titleColor = IM_COL32(160, 200, 255, 255);
      break;
    case MatchPhase::BossFight:
      title = Text::get(Text::Id::HudTitleFinalStand);
      titleColor = IM_COL32(255, 110, 110, 255);
      break;
    case MatchPhase::Victory:
      title = Text::get(Text::Id::HudTitleVictory);
      titleColor = IM_COL32(140, 255, 160, 255);
      break;
    case MatchPhase::Defeat:
      title = Text::get(Text::Id::HudTitleDefeat);
      titleColor = IM_COL32(255, 110, 110, 255);
      break;
  }
  text(dl, ImVec2(SCREEN_W * 0.5f, a.y + 6.0f), titleColor, 20.0f,
       title.c_str());

  // Ship
  float shipFraction = match.shipHealth / std::max(1.0f, match.shipMaxHealth);
  bar(dl, ImVec2(a.x + 60.0f, a.y + 34.0f), 200.0f, 10.0f, shipFraction,
      shipFraction > 0.4f ? IM_COL32(110, 190, 255, 255)
                          : IM_COL32(255, 110, 80, 255));
  text(dl, ImVec2(a.x + 12.0f, a.y + 32.0f), IM_COL32(220, 230, 255, 255),
       13.0f, Text::cstr(Text::Id::HudShipLabel), false);
  // Banked scrap against the next tier's price; green when it can be bought
  // (between rounds).
  char scrap[64];
  int tier = std::min<int>(match.shipTier, Arena::Tuning::SHIP_TIER_COUNT - 1);
  bool upgradable = canUpgradeShip();
  if (tier + 1 >= Arena::Tuning::SHIP_TIER_COUNT) {
    std::snprintf(scrap, sizeof(scrap), "%s",
                  Text::fmt(Text::Id::HudScrapMaxed,
                            {{"scrap", static_cast<int>(match.scrapBanked)}})
                      .c_str());
  } else if (upgradable) {
    std::snprintf(scrap, sizeof(scrap), "%s",
                  Text::fmt(Text::Id::HudScrapUpgrade,
                            {{"scrap", static_cast<int>(match.scrapBanked)},
                             {"cost", Arena::Tuning::SHIP_TIER_COST[tier + 1]}})
                      .c_str());
  } else {
    std::snprintf(scrap, sizeof(scrap), "%s",
                  Text::fmt(Text::Id::HudScrap,
                            {{"scrap", static_cast<int>(match.scrapBanked)},
                             {"cost", Arena::Tuning::SHIP_TIER_COST[tier + 1]}})
                      .c_str());
  }
  text(dl, ImVec2(a.x + 272.0f, a.y + 32.0f),
       upgradable ? IM_COL32(150, 255, 190, 255) : IM_COL32(255, 220, 150, 255),
       13.0f, scrap, false);

  // Distance to the ship and whether we are inside the zone
  float px, py;
  localPosition(px, py);
  float dx = match.shipX - px, dy = match.shipY - py;
  float shipDistance = std::sqrt(dx * dx + dy * dy);
  const float shieldDistance = Ground::dist(px, py, match.shipX, match.shipY);
  bool fighting = phase == MatchPhase::Round || phase == MatchPhase::BossFight;
  if (fighting) {
    const bool finale = phase == MatchPhase::BossFight;
    char line[64];
    if (finale) {
      std::snprintf(
          line, sizeof(line), "%s",
          Text::fmt(Text::Id::HudShipAndShield,
                    {{"ship", Text::num(shipDistance / 10.0f, 0)},
                     {"edge", Text::num(std::max(0.0f, match.zoneRadius -
                                                           shieldDistance) /
                                            10.0f,
                                        0)}})
              .c_str());
    } else {
      std::snprintf(line, sizeof(line), "%s",
                    Text::fmt(Text::Id::HudShipDistance,
                              {{"ship", Text::num(shipDistance / 10.0f, 0)}})
                        .c_str());
    }
    text(dl, ImVec2(SCREEN_W * 0.5f, a.y + 48.0f), IM_COL32(190, 200, 220, 255),
         12.0f, line);

    if (finale && shieldDistance > match.zoneRadius) {
      float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 8.0f);
      text(dl, ImVec2(SCREEN_W * 0.5f, 120.0f),
           IM_COL32(255, 90, 80, static_cast<int>(170 + 85 * pulse)), 24.0f,
           Text::cstr(Text::Id::HudOutsideZone));
    }

    // Arrow at the screen edge pointing home when the ship is off screen.
    ImVec2 shipScreen = toZoomedScreen(match.shipX, match.shipY);
    if (shipScreen.x < 0 || shipScreen.x > SCREEN_W || shipScreen.y < 0 ||
        shipScreen.y > SCREEN_H) {
      // From what the screen is centred on, which is not always the hero.
      float angle =
          std::atan2(match.shipY - camera->y, match.shipX - camera->x);
      ImVec2 centre(SCREEN_W * 0.5f, SCREEN_H * 0.5f);
      float rx = SCREEN_W * 0.5f - 60.0f, ry = SCREEN_H * 0.5f - 110.0f;
      ImVec2 tip(centre.x + std::cos(angle) * rx,
                 centre.y + std::sin(angle) * ry);
      ImVec2 left(tip.x + std::cos(angle + 2.6f) * 18.0f,
                  tip.y + std::sin(angle + 2.6f) * 18.0f);
      ImVec2 right(tip.x + std::cos(angle - 2.6f) * 18.0f,
                   tip.y + std::sin(angle - 2.6f) * 18.0f);
      dl->AddTriangleFilled(tip, left, right, IM_COL32(130, 220, 255, 230));
      dl->AddTriangle(tip, left, right, IM_COL32(10, 20, 40, 255), 2.0f);
      text(dl,
           ImVec2(tip.x - std::cos(angle) * 34.0f,
                  tip.y - std::sin(angle) * 34.0f - 7.0f),
           IM_COL32(170, 230, 255, 255), 12.0f,
           Text::cstr(Text::Id::HudShipArrow));
    }
  }

  // Boss health
  if (match.bossId != 0) {
    auto it = arena->enemies().find(match.bossId);
    if (it != arena->enemies().end() && !it->second.dying) {
      const NetworkEnemyState& boss = it->second.state;
      float fraction = boss.health / std::max(1.0f, boss.maxHealth);
      ImVec2 at(SCREEN_W * 0.5f - 260.0f, 84.0f);
      bar(dl, at, 520.0f, 14.0f, fraction, IM_COL32(190, 70, 230, 255));
      text(dl, ImVec2(SCREEN_W * 0.5f, at.y + 16.0f),
           IM_COL32(230, 180, 255, 255), 14.0f,
           Arena::enemyName(Arena::EnemyKind::Boss));
    }
  }
}

// ---------------------------------------------------------------------------
// Scoreboard
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Live meters: damage and healing this fight
// ---------------------------------------------------------------------------

namespace {

// A meter bar takes the hero's frame colour (the party plates).
ImU32 meterColour(uint32_t characterId) {
  switch (characterId) {
    case Arena::CharacterId::Volgore:
      return IM_COL32(96, 150, 240, 255);
    case Arena::CharacterId::Zephyr:
      return IM_COL32(176, 122, 236, 255);
    case Arena::CharacterId::Mina:
      return IM_COL32(240, 122, 92, 255);
    case Arena::CharacterId::Isaac:
      return IM_COL32(96, 214, 196, 255);
    default:
      return IM_COL32(170, 176, 190, 255);
  }
}

void meterNumber(char* out, size_t n, float v) {
  if (v >= 10000.0f) {
    std::snprintf(out, n, "%.1fk", v / 1000.0f);
  } else {
    std::snprintf(out, n, "%.0f", v);
  }
}

}  // namespace

namespace {

Text::Id meterStatName(Meters::Stat stat) {
  switch (stat) {
    case Meters::Stat::Damage:
      return Text::Id::MeterStatDamage;
    case Meters::Stat::Dps:
      return Text::Id::MeterStatDps;
    case Meters::Stat::Healing:
      return Text::Id::MeterStatHealing;
    case Meters::Stat::Hps:
      return Text::Id::MeterStatHps;
    case Meters::Stat::Taken:
      return Text::Id::MeterStatTaken;
    case Meters::Stat::Threat:
      return Text::Id::MeterStatThreat;
    case Meters::Stat::Interrupts:
      return Text::Id::MeterStatInterrupts;
    case Meters::Stat::Count:
      break;
  }
  assert(false && "a meter stat without a name");
  return Text::Id::MeterStatDamage;
}

// A number as the meter shows it: a total, and its rate where that helps.
void meterValue(char* out, size_t n, Meters::Stat stat, float value,
                float seconds) {
  char total[16], rate[16];
  meterNumber(total, sizeof total, value);
  switch (stat) {
    case Meters::Stat::Damage:
    case Meters::Stat::Healing:
      meterNumber(rate, sizeof rate, value / seconds);
      std::snprintf(out, n, "%s  (%s/s)", total, rate);
      return;
    case Meters::Stat::Dps:
    case Meters::Stat::Hps:
      std::snprintf(out, n, "%s/s", total);
      return;
    default:
      std::snprintf(out, n, "%s", total);
      return;
  }
}

}  // namespace

std::string ArenaView::meterSourceName(uint32_t heroId,
                                       const Meters::Source& s) const {
  if (s.slot < 0) return s.name;
  if (s.slot == METER_SOURCE_OTHER)
    return Text::cstr(Text::Id::MeterSourceOther);
  if (s.slot == METER_SOURCE_BREAK)
    return Text::cstr(Text::Id::MeterSourceBreak);
  if (s.slot == static_cast<int>(Arena::AbilitySlot::Flash))
    return Arena::flashAbility().name;
  const MatchPlayerState* hero = nullptr;
  for (const auto& p : arena->match().players) {
    if (p.playerId == heroId) hero = &p;
  }
  if (hero && s.slot == static_cast<int>(Arena::AbilitySlot::Core) &&
      hero->coreGenus != 0) {
    return Arena::coreAbility(static_cast<Arena::Genus>(hero->coreGenus)).name;
  }
  if (hero) {
    if (const Arena::KitInfo* kit = Arena::kitInfo(hero->characterId)) {
      if (const Arena::AbilityInfo* a = Arena::slotAbility(*kit, s.slot)) {
        return a->name;
      }
    }
  }
  return Text::fmt(Text::Id::MeterSourceSlot, {{"slot", s.slot + 1}});
}

void ArenaView::drawMeters() {
  // Docked windows stack under the compact scoreboard, on its right edge;
  // a window that was moved stays where it was put.
  size_t scoreRows = 0;
  for (const auto& p : arena->match().players) {
    if (p.characterId != 0) scoreRows++;
  }
  float stackY = 8.0f + 10.0f + 18.0f * scoreRows + 6.0f;
  size_t duplicate = meterWindows.size(), close = meterWindows.size();
  for (size_t i = 0; i < meterWindows.size(); i++) {
    const MeterAsk ask = drawMeterWindow(i, stackY);
    if (meterWindows[i].docked) stackY = ask.bottom + 6.0f;
    if (ask.duplicate) duplicate = i;
    if (ask.close) close = i;
  }
  if (duplicate < meterWindows.size()) {
    // The copy goes right after it: in the stack if the original is
    // docked, else just below it.
    MeterWindow copy = meterWindows[duplicate];
    copy.id = nextMeterWindowId++;
    if (!copy.docked) {
      const float tall = copy.h > 0.0f ? copy.h : 60.0f;
      copy.y = std::min(copy.y + tall + 6.0f, SCREEN_H - tall);
      copy.place = true;
    }
    meterWindows.insert(meterWindows.begin() + duplicate + 1, copy);
  } else if (close < meterWindows.size() && meterWindows.size() > 1) {
    meterWindows.erase(meterWindows.begin() + close);
  }
  assert(!meterWindows.empty());
  keepMeterLayout();
}

ArenaView::MeterAsk ArenaView::drawMeterWindow(size_t index, float stackY) {
  assert(index < meterWindows.size());
  MeterWindow& w = meterWindows[index];
  MeterAsk ask;
  const Meters::Book& book = arena->meterBook();
  const float now = arena->nowSeconds();
  const MatchStatePacket& match = arena->match();
  const uint32_t me = localId();

  struct Row {
    uint32_t heroId;
    uint32_t characterId;
    float value;
  };
  std::vector<Row> rows;
  for (const Meters::Row& r : book.rows(w.stat, w.segment, now)) {
    for (const auto& p : match.players) {
      if (p.playerId == r.heroId && p.characterId != 0) {
        rows.push_back({r.heroId, p.characterId, r.value});
      }
    }
  }
  const float seconds = book.seconds(w.segment, now);
  const bool live = book.live(now);

  const float rowH = 16.0f, headH = 19.0f;
  const float headOnly = 4.0f + headH;
  const float fit =
      4.0f + headH + rowH * std::max<size_t>(1, rows.size()) + 4.0f;
  const float wantH = w.collapsed ? headOnly : (w.h > 0.0f ? w.h : fit);
  if (w.docked) {
    w.x = SCREEN_W - w.w - 10.0f;
    w.y = stackY;
  }
  char id[24];
  std::snprintf(id, sizeof id, "##meter%u", w.id);
  ImGui::SetNextWindowSizeConstraints(
      ImVec2(170.0f, w.collapsed ? headOnly : headOnly + rowH + 4.0f),
      ImVec2(600.0f, w.collapsed ? headOnly : 520.0f));
  if (w.locked || w.place || w.collapsed) {
    ImGui::SetNextWindowPos(ImVec2(w.x, w.y));
    ImGui::SetNextWindowSize(ImVec2(w.w, wantH));
    w.place = false;
  }
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
  ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0));
  ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar |
      ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
      ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
  if (w.locked) flags |= ImGuiWindowFlags_NoMove;
  if (w.locked || w.collapsed) flags |= ImGuiWindowFlags_NoResize;
  ImGui::Begin(id, nullptr, flags);
  // Where it really is (an unlocked window was maybe dragged or resized).
  const ImVec2 at = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
  if (!w.locked) {
    w.x = at.x;
    w.y = at.y;
    w.w = size.x;
    if (!w.collapsed) w.h = size.y;
  }
  const float x0 = at.x, y0 = at.y, width = size.x, height = size.y;
  ask.bottom = y0 + height;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 a(x0, y0), b(x0 + width, y0 + height);
  panel(dl, a, b);
  if (!w.locked) {
    // Unlocked: a dashed edge and a grip, so it reads as movable.
    const ImU32 edge = IM_COL32(255, 220, 120, 200);
    for (float x = a.x; x < b.x; x += 8.0f) {
      dl->AddLine(ImVec2(x, a.y), ImVec2(std::min(x + 4.0f, b.x), a.y), edge);
      dl->AddLine(ImVec2(x, b.y - 1), ImVec2(std::min(x + 4.0f, b.x), b.y - 1),
                  edge);
    }
    for (float y = a.y; y < b.y; y += 8.0f) {
      dl->AddLine(ImVec2(a.x, y), ImVec2(a.x, std::min(y + 4.0f, b.y)), edge);
      dl->AddLine(ImVec2(b.x - 1, y), ImVec2(b.x - 1, std::min(y + 4.0f, b.y)),
                  edge);
    }
    if (!w.collapsed) {
      dl->AddTriangleFilled(ImVec2(b.x - 2, b.y - 12), ImVec2(b.x - 2, b.y - 2),
                            ImVec2(b.x - 12, b.y - 2), edge);
    }
  }
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  auto over = [&](ImVec2 p, ImVec2 q) {
    return ImGui::IsWindowHovered() && mouse.x >= p.x && mouse.x < q.x &&
           mouse.y >= p.y && mouse.y < q.y;
  };
  auto clicked = [&](ImVec2 p, ImVec2 q) {
    // A click, not the end of a drag that moved the window.
    return over(p, q) && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
           ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x == 0.0f &&
           ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).y == 0.0f;
  };

  // Header: collapse, the stat (click for the menu), the segment with its
  // clock (click: this fight or the whole run), and the window menu.
  float y = y0 + 4.0f;
  const ImU32 iconInk = IM_COL32(200, 205, 220, 200);
  const ImVec2 ca(x0 + 3.0f, y - 2.0f), cb(x0 + 17.0f, y + headH - 3.0f);
  const bool collapseHot = over(ca, cb);
  if (collapseHot) {
    dl->AddRectFilled(ca, cb, IM_COL32(255, 255, 255, 30), 3.0f);
    ImGui::SetTooltip("%s", Text::cstr(w.collapsed ? Text::Id::MeterExpand
                                                   : Text::Id::MeterCollapse));
  }
  if (w.collapsed) {
    dl->AddTriangleFilled(ImVec2(x0 + 7.0f, y + 2.0f),
                          ImVec2(x0 + 7.0f, y + 11.0f),
                          ImVec2(x0 + 12.0f, y + 6.5f), iconInk);
  } else {
    dl->AddTriangleFilled(ImVec2(x0 + 5.5f, y + 4.0f),
                          ImVec2(x0 + 14.5f, y + 4.0f),
                          ImVec2(x0 + 10.0f, y + 9.0f), iconInk);
  }
  bool toggleCollapse = clicked(ca, cb);

  const float sx = x0 + 18.0f;
  const char* statName = Text::cstr(meterStatName(w.stat));
  const ImVec2 sSize =
      ImGui::GetFont()->CalcTextSizeA(12.0f, 1000.0f, 0.0f, statName);
  const ImVec2 sa(sx, y - 2.0f), sb(sx + 18.0f + sSize.x, y + headH - 3.0f);
  const bool statHot = over(sa, sb);
  if (statHot) dl->AddRectFilled(sa, sb, IM_COL32(255, 255, 255, 30), 3.0f);
  text(dl, ImVec2(sx + 3.0f, y), IM_COL32(220, 225, 240, 240), 12.0f, statName,
       false);
  {
    // A small arrow: this opens a menu.
    const float ax = sx + 8.0f + sSize.x, ay = y + 5.0f;
    dl->AddTriangleFilled(ImVec2(ax, ay), ImVec2(ax + 7.0f, ay),
                          ImVec2(ax + 3.5f, ay + 4.0f),
                          IM_COL32(200, 205, 220, statHot ? 255 : 170));
  }
  char popup[32];
  std::snprintf(popup, sizeof popup, "meterstat%u", w.id);
  if (statHot) ImGui::SetTooltip("%s", Text::cstr(Text::Id::MeterStatTip));
  if (clicked(sa, sb)) ImGui::OpenPopup(popup);
  ImGui::SetNextWindowPos(ImVec2(sa.x, sb.y + 2.0f), ImGuiCond_Appearing);
  if (ImGui::BeginPopup(popup)) {
    for (int s = 0; s < Meters::STAT_COUNT; s++) {
      const auto stat = static_cast<Meters::Stat>(s);
      if (ImGui::Selectable(Text::cstr(meterStatName(stat)), stat == w.stat)) {
        w.stat = stat;
      }
    }
    ImGui::EndPopup();
  }

  // The window menu (also on a right click anywhere on the window).
  const ImVec2 ma(x0 + width - 18.0f, y - 2.0f),
      mb(x0 + width - 3.0f, y + headH - 3.0f);
  const bool menuHot = over(ma, mb);
  if (menuHot) {
    dl->AddRectFilled(ma, mb, IM_COL32(255, 255, 255, 30), 3.0f);
    ImGui::SetTooltip("%s", Text::cstr(Text::Id::MeterMenuTip));
  }
  for (int d = 0; d < 3; d++) {
    dl->AddCircleFilled(ImVec2(ma.x + 7.5f, y + 2.5f + d * 4.0f), 1.4f,
                        menuHot ? IM_COL32(255, 255, 255, 255) : iconInk);
  }
  char wmenu[32];
  std::snprintf(wmenu, sizeof wmenu, "meterwin%u", w.id);
  if (clicked(ma, mb) || (ImGui::IsWindowHovered() &&
                          ImGui::IsMouseClicked(ImGuiMouseButton_Right))) {
    ImGui::OpenPopup(wmenu);
  }
  if (ImGui::BeginPopup(wmenu)) {
    if (ImGui::MenuItem(Text::cstr(Text::Id::MeterDuplicate)))
      ask.duplicate = true;
    if (ImGui::MenuItem(Text::cstr(w.collapsed ? Text::Id::MeterExpand
                                               : Text::Id::MeterCollapse))) {
      toggleCollapse = true;
    }
    if (ImGui::MenuItem(Text::cstr(w.locked ? Text::Id::MeterUnlock
                                            : Text::Id::MeterLock))) {
      if (w.locked) {
        // Free it where it stands, at the size it has.
        w.docked = false;
        w.x = x0;
        w.y = y0;
        w.w = width;
        if (!w.collapsed) w.h = height;
      }
      w.locked = !w.locked;
      w.place = true;
    }
    const bool last = meterWindows.size() <= 1;
    if (ImGui::MenuItem(Text::cstr(Text::Id::MeterClose), nullptr, false,
                        !last)) {
      ask.close = true;
    }
    if (last && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip("%s", Text::cstr(Text::Id::MeterCloseLast));
    }
    ImGui::EndPopup();
  }
  if (toggleCollapse) {
    w.collapsed = !w.collapsed;
    w.place = true;
  }

  char seg[48];
  const int whole = static_cast<int>(seconds);
  std::snprintf(seg, sizeof seg, "%s %d:%02d",
                Text::cstr(w.segment == Meters::Segment::Current
                               ? Text::Id::MeterSegCurrentShort
                               : Text::Id::MeterSegOverall),
                whole / 60, whole % 60);
  const ImVec2 gSize =
      ImGui::GetFont()->CalcTextSizeA(12.0f, 1000.0f, 0.0f, seg);
  const ImVec2 ga(ma.x - 8.0f - gSize.x, y - 2.0f),
      gb(ma.x - 2.0f, y + headH - 3.0f);
  const bool segHot = over(ga, gb);
  if (segHot) {
    dl->AddRectFilled(ga, gb, IM_COL32(255, 255, 255, 30), 3.0f);
    ImGui::SetTooltip("%s", Text::cstr(Text::Id::MeterSegTip));
  }
  if (clicked(ga, gb)) {
    w.segment = w.segment == Meters::Segment::Current
                    ? Meters::Segment::Overall
                    : Meters::Segment::Current;
  }
  const bool ticking = live && w.segment == Meters::Segment::Current;
  text(dl, ImVec2(ga.x + 4.0f, y),
       ticking ? IM_COL32(255, 220, 120, 230) : IM_COL32(150, 155, 170, 220),
       12.0f, seg, false);
  y += headH;
  if (w.collapsed) rows.clear();
  dl->PushClipRect(a, b, true);

  if (rows.empty() && !w.collapsed) {
    text(dl, ImVec2(x0 + 10.0f, y), IM_COL32(150, 155, 170, 200), 12.0f,
         Text::cstr(Text::Id::MeterNoFight), false);
  }
  const float top = rows.empty() ? 1.0f : std::max(1.0f, rows.front().value);
  for (const Row& r : rows) {
    const ImVec2 ra(x0 + 6.0f, y), rb(x0 + width - 6.0f, y + rowH - 2.0f);
    const bool hot = over(ra, ImVec2(rb.x, y + rowH));
    const float fx = (width - 12.0f) * (r.value / top);
    dl->AddRectFilled(ra, rb, IM_COL32(255, 255, 255, hot ? 40 : 18), 2.0f);
    dl->AddRectFilled(ra, ImVec2(ra.x + fx, rb.y),
                      withAlpha(meterColour(r.characterId), hot ? 0.9f : 0.72f),
                      2.0f);
    const ImU32 ink = r.heroId == me ? IM_COL32(255, 236, 160, 255)
                                     : IM_COL32(245, 247, 252, 255);
    text(dl, ImVec2(x0 + 10.0f, y), ink, 12.0f, characterName(r.characterId),
         false);
    char value[40];
    meterValue(value, sizeof value, w.stat, r.value, seconds);
    ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(12.0f, 1000.0f, 0.0f, value);
    text(dl, ImVec2(x0 + width - 10.0f - ts.x, y), ink, 12.0f, value, false);

    if (hot && y + rowH <= y0 + height) {
      // What the number is made of.
      const auto sources = book.sources(r.heroId, w.stat, w.segment, now);
      // Left of the meters, so the screen edge never cuts it.
      ImGui::SetNextWindowPos(ImVec2(x0 - 8.0f, y), ImGuiCond_Always,
                              ImVec2(1.0f, 0.0f));
      ImGui::BeginTooltip();
      ImGui::TextColored(
          ImVec4(1.0f, 0.86f, 0.5f, 1.0f), "%s",
          Text::fmt(Text::Id::MeterTipTotal,
                    {{"hero", characterName(r.characterId)},
                     {"stat", Text::cstr(meterStatName(w.stat))}})
              .c_str());
      ImGui::SameLine();
      ImGui::TextDisabled("%s", Text::cstr(w.segment == Meters::Segment::Current
                                               ? Text::Id::MeterSegCurrent
                                               : Text::Id::MeterSegOverall));
      constexpr size_t SHOWN = 10;
      if (ImGui::BeginTable("sources", 3, ImGuiTableFlags_SizingFixedFit)) {
        for (size_t i = 0; i < sources.size() && i < SHOWN; i++) {
          const Meters::Source& src = sources[i];
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(meterSourceName(r.heroId, src).c_str());
          ImGui::TableNextColumn();
          // A source's total (its rate where the stat is a rate).
          char v[40];
          if (w.stat == Meters::Stat::Dps || w.stat == Meters::Stat::Hps) {
            meterValue(v, sizeof v, w.stat, src.value, seconds);
          } else {
            meterNumber(v, sizeof v, src.value);
          }
          ImGui::TextUnformatted(v);
          ImGui::TableNextColumn();
          ImGui::TextDisabled("%.0f%%", 100.0f * src.value / r.value);
        }
        ImGui::EndTable();
      }
      if (sources.size() > SHOWN) {
        float rest = 0.0f;
        for (size_t i = SHOWN; i < sources.size(); i++)
          rest += sources[i].value;
        ImGui::TextDisabled("+%zu more (%.0f%%)", sources.size() - SHOWN,
                            100.0f * rest / r.value);
      }
      ImGui::EndTooltip();
    }
    y += rowH;
  }
  dl->PopClipRect();
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(3);
  return ask;
}

void ArenaView::drawScoreboard(bool expanded) {
  const MatchStatePacket& match = arena->match();
  std::vector<const MatchPlayerState*> rows;
  for (const auto& p : match.players) {
    if (p.characterId != 0) rows.push_back(&p);
  }
  std::sort(rows.begin(), rows.end(),
            [](const MatchPlayerState* a, const MatchPlayerState* b) {
              return a->score > b->score;
            });
  if (rows.empty()) return;

  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  uint32_t me = localId();

  if (!expanded) {
    // Compact: top right
    const float width = 190.0f, rowH = 18.0f;
    ImVec2 a(SCREEN_W - width - 10.0f, 8.0f);
    ImVec2 b(SCREEN_W - 10.0f, a.y + 10.0f + rowH * rows.size());
    panel(dl, a, b);
    for (size_t i = 0; i < rows.size(); i++) {
      const MatchPlayerState* p = rows[i];
      ImU32 colour = p->playerId == me ? IM_COL32(255, 230, 140, 255)
                                       : IM_COL32(225, 230, 245, 255);
      float y = a.y + 5.0f + rowH * i;
      char rank[8];
      std::snprintf(rank, sizeof(rank), "%zu", i + 1);
      text(dl, ImVec2(a.x + 8.0f, y), colour, 13.0f, rank, false);
      text(dl, ImVec2(a.x + 24.0f, y), colour, 13.0f,
           characterName(p->characterId), false);
      char score[16];
      std::snprintf(score, sizeof(score), "%d", p->score);
      ImVec2 size =
          ImGui::GetFont()->CalcTextSizeA(13.0f, 1000.0f, 0.0f, score);
      text(dl, ImVec2(b.x - 8.0f - size.x, y), colour, 13.0f, score, false);
      if (p->setupScore > 0) {
        // Setup credit (#120): the part of the score the crew cashed in.
        char setup[16];
        std::snprintf(setup, sizeof(setup), "+%d", p->setupScore);
        ImVec2 setupSize =
            ImGui::GetFont()->CalcTextSizeA(11.0f, 1000.0f, 0.0f, setup);
        text(dl, ImVec2(b.x - 14.0f - size.x - setupSize.x, y + 1.0f),
             IM_COL32(255, 216, 96, 230), 11.0f, setup, false);
      }
    }
    return;
  }

  // Expanded (hold O)
  ImGui::SetNextWindowPos(ImVec2(SCREEN_W * 0.5f, SCREEN_H * 0.5f),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowBgAlpha(0.92f);
  ImGui::Begin("Scoreboard", nullptr,
               ImGuiWindowFlags_NoDecoration |
                   ImGuiWindowFlags_AlwaysAutoResize |
                   ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove);
  ImGui::TextUnformatted(Text::cstr(Text::Id::ScoreTitle));
  ImGui::Separator();
  if (ImGui::BeginTable("scores", 11, ImGuiTableFlags_SizingFixedFit)) {
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColCharacter), 0, 110.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColScore), 0, 70.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColRating), 0, 60.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColSetup), 0, 55.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColPlays), 0, 45.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColPrevented), 0, 75.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColSaves), 0, 45.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColKills), 0, 50.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColDeaths), 0, 55.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColCore), 0, 170.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColInfusions), 0, 300.0f);
    ImGui::TableHeadersRow();
    for (const MatchPlayerState* p : rows) {
      ImGui::TableNextRow();
      ImVec4 colour = p->playerId == me ? ImVec4(1.0f, 0.9f, 0.55f, 1.0f)
                                        : ImVec4(0.9f, 0.92f, 0.98f, 1.0f);
      ImGui::TableNextColumn();
      ImGui::TextColored(colour, "%s", characterName(p->characterId));
      ImGui::TableNextColumn();
      ImGui::TextColored(colour, "%d", p->score);
      ImGui::TableNextColumn();
      ImGui::TextColored(colour, "%d%%", p->rating);
      ImGui::TableNextColumn();
      if (p->setupScore > 0) {
        ImGui::Text("%d", p->setupScore);
      } else {
        ImGui::TextDisabled("-");
      }
      ImGui::TableNextColumn();
      if (p->plays > 0) {
        ImGui::Text("%d", p->plays);
      } else {
        ImGui::TextDisabled("-");
      }
      // Damage prevented: points for enemy damage kept off the crew, saves.
      ImGui::TableNextColumn();
      if (p->preventedScore > 0) {
        ImGui::Text("%d", p->preventedScore);
      } else {
        ImGui::TextDisabled("-");
      }
      ImGui::TableNextColumn();
      if (p->saves > 0) {
        ImGui::Text("%d", p->saves);
      } else {
        ImGui::TextDisabled("-");
      }
      ImGui::TableNextColumn();
      ImGui::Text("%d", p->kills);
      ImGui::TableNextColumn();
      ImGui::Text("%d", p->deaths);
      ImGui::TableNextColumn();
      Genus core = static_cast<Genus>(p->coreGenus);
      Genus genusBuffer[Arena::MAX_SUIT_NODES];
      Genus ascended = Arena::ascendedGenus(p->suitSlots(genusBuffer));
      if (ascended != Genus::None) {
        // The Ascendant title shows off the build to the crew.
        ImGui::TextColored(genusColorV(ascended, 1.0f), "%s",
                           Text::fmt(Text::Id::SuitAscendantName,
                                     {{"genus", Arena::genusName(ascended)}})
                               .c_str());
      } else if (core == Genus::None) {
        ImGui::TextDisabled("-");
      } else {
        ImGui::TextColored(genusColorV(core, 1.0f), "%s",
                           Arena::genusName(core));
      }
      ImGui::TableNextColumn();
      // Genus effects by level, and the best grade's effect (Apex
      // Mutation's bonus is not shown here).
      bool any = false;
      for (int t = 0; t < Arena::TREE_COUNT; t++) {
        for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
          int level = 0, grade = 0;
          for (int n = 0; n < Arena::suitNodeCount(); n++) {
            if (p->nodeGenus[n] == g &&
                static_cast<int>(Arena::suitNode(n).tree) == t) {
              level++;
              grade = std::max<int>(grade, p->nodeGrade[n]);
            }
          }
          if (level == 0) continue;
          if (any) ImGui::SameLine();
          Genus genus = static_cast<Genus>(g);
          Arena::InfusionTree tree = static_cast<Arena::InfusionTree>(t);
          if (grade > Arena::GRADE_RAW) {
            const Arena::InfusionText& top =
                Arena::infusionText(genus, tree, grade);
            ImGui::TextColored(
                genusColorV(genus, 1.0f), "%s",
                Text::fmt(top.built ? Text::Id::ScoreEffectGraded
                                    : Text::Id::ScoreEffectGradedSoon,
                          {{"effect", Arena::infusionText(genus, tree).name},
                           {"level", level},
                           {"top", top.name}})
                    .c_str());
          } else {
            ImGui::TextColored(genusColorV(genus, 1.0f), "%s %d",
                               Arena::infusionText(genus, tree).name, level);
          }
          any = true;
        }
      }
      if (!any) ImGui::TextDisabled("-");
    }
    ImGui::EndTable();
  }
  ImGui::End();
}

// ---------------------------------------------------------------------------
// Banners
// ---------------------------------------------------------------------------

void ArenaView::drawBanners() {
  // The tutorial's panel is where they go, and a planet's name is no lesson.
  if (HeroTutorial::view().phase != HeroTutorial::Phase::Off) return;
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  float y = 150.0f;
  for (const ArenaClient::Banner& banner : arena->banners()) {
    float in = std::min(1.0f, banner.ageMs / 180.0f);
    float out = std::min(1.0f, (banner.lifeMs - banner.ageMs) / 500.0f);
    float alpha = std::max(0.0f, std::min(in, out));
    float size = 34.0f + 8.0f * (1.0f - ease(in));
    ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(size, 2000.0f, 0.0f,
                                                    banner.title.c_str());
    float half = std::max(extent.x * 0.5f + 40.0f, 220.0f);
    dl->AddRectFilledMultiColor(
        ImVec2(SCREEN_W * 0.5f - half, y - 6.0f),
        ImVec2(SCREEN_W * 0.5f, y + 62.0f), IM_COL32(0, 0, 0, 0),
        IM_COL32(0, 0, 0, static_cast<int>(150 * alpha)),
        IM_COL32(0, 0, 0, static_cast<int>(150 * alpha)), IM_COL32(0, 0, 0, 0));
    dl->AddRectFilledMultiColor(
        ImVec2(SCREEN_W * 0.5f, y - 6.0f),
        ImVec2(SCREEN_W * 0.5f + half, y + 62.0f),
        IM_COL32(0, 0, 0, static_cast<int>(150 * alpha)), IM_COL32(0, 0, 0, 0),
        IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, static_cast<int>(150 * alpha)));
    text(dl, ImVec2(SCREEN_W * 0.5f, y), withAlpha(banner.color, alpha), size,
         banner.title.c_str());
    if (!banner.subtitle.empty()) {
      text(dl, ImVec2(SCREEN_W * 0.5f, y + 40.0f),
           IM_COL32(235, 235, 245, static_cast<int>(255 * alpha)), 15.0f,
           banner.subtitle.c_str());
    }
    y += 76.0f;
  }
}

// ---------------------------------------------------------------------------
// Minimap
// ---------------------------------------------------------------------------

void ArenaView::drawMinimap() {
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const MatchStatePacket& match = arena->match();
  const Player& local = prediction->getLocalPlayer();
  const auto map = arenaMinimap(match, local.x, local.y, arena->zones());
  const float radius = ArenaMinimap::RADIUS;
  ImVec2 centre(ArenaMinimap::X, ArenaMinimap::Y);
  float scale = map.scale();
  auto toMap = [&](float wx, float wy, bool clampToEdge) {
    float dx = map.mapX(wx) - centre.x;
    float dy = map.mapY(wy) - centre.y;
    float d = std::sqrt(dx * dx + dy * dy);
    if (clampToEdge && d > radius - 4.0f) {
      dx *= (radius - 4.0f) / d;
      dy *= (radius - 4.0f) / d;
    }
    return ImVec2(centre.x + dx, centre.y + dy);
  };
  auto inside = [&](ImVec2 p) {
    float dx = p.x - centre.x, dy = p.y - centre.y;
    return dx * dx + dy * dy <= radius * radius;
  };

  dl->AddCircleFilled(centre, radius, IM_COL32(12, 14, 24, 200), 48);

  const TerrainGrid* grid = terrain();
  const bool planet = grid && grid->active();
  const bool dungeon = planet && match.instance;
  if (dungeon) {
    // The instance's corridors, all of it (the route is known; there is
    // nothing to discover): floor where the crew has been is lit, the rest
    // is dim. Walls and the void around are left dark (2026-12-14 demo
    // review: "the mini-map just looks black").
    // Whole-pixel cells on whole-pixel corners: no seams between them.
    const int cells = 43;
    const float step = 4.0f;
    const float x0 = std::floor(centre.x - cells * step * 0.5f);
    const float y0 = std::floor(centre.y - cells * step * 0.5f);
    for (int j = 0; j < cells; j++) {
      for (int i = 0; i < cells; i++) {
        ImVec2 p(x0 + (i + 0.5f) * step, y0 + (j + 0.5f) * step);
        if (!inside(p)) continue;
        const float wx = map.worldX(p.x);
        const float wy = map.worldY(p.y);
        if (grid->blockedAt(wx, wy)) continue;
        const ImU32 col = wasSeen(wx, wy) ? IM_COL32(112, 124, 152, 215)
                                          : IM_COL32(64, 72, 94, 170);
        dl->AddRectFilled(ImVec2(p.x - step * 0.5f, p.y - step * 0.5f),
                          ImVec2(p.x + step * 0.5f, p.y + step * 0.5f), col);
      }
    }
  } else if (planet) {
    // The planet as the crew has seen it: explored land, tinted by the
    // genus that holds it this match. Unexplored is blank: what lives out
    // there is found by going (Clarity once seen, discovery before).
    const int cells = 30;
    const float step = 2.0f * radius / cells;
    for (int j = 0; j < cells; j++) {
      for (int i = 0; i < cells; i++) {
        ImVec2 p(centre.x - radius + (i + 0.5f) * step,
                 centre.y - radius + (j + 0.5f) * step);
        if (!inside(p)) continue;
        float wx = map.worldX(p.x);
        float wy = map.worldY(p.y);
        if (!wasSeen(wx, wy)) continue;
        if (grid->regionAt(wx, wy) == 0) continue;  // sea
        Arena::Genus genus = regionGenusAt(wx, wy);
        ImU32 col = grid->blockedAt(wx, wy)
                        ? IM_COL32(70, 72, 86, 200)
                        : (genus == Arena::Genus::None
                               ? IM_COL32(60, 64, 76, 170)
                               : themeColor(genusTheme(genus), 0.30f));
        dl->AddRectFilled(ImVec2(p.x - step * 0.5f, p.y - step * 0.5f),
                          ImVec2(p.x + step * 0.5f, p.y + step * 0.5f), col);
      }
    }
  } else {
    // The prototype arena: faint quadrant tints teach which genus lives
    // where.
    static const VfxTheme QUADS[4] = {VfxTheme::Fire, VfxTheme::Poison,
                                      VfxTheme::Psychic, VfxTheme::Ice};
    for (int i = 0; i < 4; i++) {
      float mid = i * PI * 0.5f;  // east, south, west, north
      sector(dl, centre, radius - 1.0f, mid, PI * 0.25f,
             themeColor(QUADS[i], 0.10f), 0);
    }
  }

  // Zone: the finale's shield only (a round has none).
  MatchPhase phase = arena->phase();
  if (phase == MatchPhase::BossFight) {
    const float r = std::min(radius, match.zoneRadius * scale);
    dl->AddEllipse(centre, ImVec2(r, r * Ground::SQUASH),
                   IM_COL32(90, 170, 255, 255), 0.0f, 48, 2.0f);
  }
  dl->AddCircle(centre, radius, IM_COL32(255, 255, 255, 70), 48, 2.0f);

  // Objectives
  // Only places the crew has seen: the rest of the map is for discovering.
  for (const auto& [id, objective] : prediction->getObjectives()) {
    if (!wasSeen(objective.x, objective.y)) continue;
    ImVec2 p = toMap(objective.x, objective.y, false);
    if (!inside(p)) continue;
    ImU32 colour = objective.state == ObjectiveState::Completed
                       ? IM_COL32(110, 200, 130, 120)
                       : IM_COL32(255, 220, 90, 255);
    ImVec2 diamond[4] = {ImVec2(p.x, p.y - 4), ImVec2(p.x + 4, p.y),
                         ImVec2(p.x, p.y + 4), ImVec2(p.x - 4, p.y)};
    dl->AddConvexPolyFilled(diamond, 4, colour);
  }

  drawExitOnMinimap(dl);

  // Pickups
  for (const auto& [id, item] : prediction->getWorldItems()) {
    if (!wasSeen(item.x, item.y)) continue;
    ImVec2 p = toMap(item.x, item.y, false);
    if (!inside(p)) continue;
    ImU32 colour = IM_COL32(220, 220, 230, 255);
    if (Arena::PickupId::isInfusion(item.itemId)) {
      colour = genusColor(Arena::PickupId::infusionGenus(item.itemId));
    }
    dl->AddRectFilled(ImVec2(p.x - 1.5f, p.y - 1.5f),
                      ImVec2(p.x + 1.5f, p.y + 1.5f), colour);
  }

  // Enemies
  for (const auto& [id, view] : arena->enemies()) {
    if (view.dying) continue;
    // An instance's bosses are known from the start: a marker at the map's
    // edge points the way to the next one.
    const auto mob = static_cast<Arena::InstanceMob>(view.state.mob);
    const bool instanceBoss =
        match.instance && (mob == Arena::InstanceMob::IronJuggernaut ||
                           mob == Arena::InstanceMob::BroodOverlord ||
                           mob == Arena::InstanceMob::AltarFiend);
    if (instanceBoss) {
      ImVec2 p = toMap(view.x, view.y, true);
      dl->AddCircleFilled(p, 5.0f, IM_COL32(210, 90, 255, 255));
      dl->AddCircle(p, 7.0f, IM_COL32(255, 255, 255, 160), 16, 1.5f);
      continue;
    }
    if (!inSight(view.x, view.y)) continue;  // fog of war
    ImVec2 p = toMap(view.x, view.y, false);
    if (!inside(p)) continue;
    bool boss = static_cast<Arena::EnemyKind>(view.state.type) ==
                Arena::EnemyKind::Boss;
    bool raider = (view.state.flags & EnemyFlags::AttackingShip) != 0;
    dl->AddCircleFilled(p, boss ? 5.0f : 2.0f,
                        boss ? IM_COL32(210, 90, 255, 255)
                             : (raider ? IM_COL32(255, 170, 60, 255)
                                       : IM_COL32(240, 70, 70, 255)));
  }

  // Mirrors are persistent team navigation targets, including outside sight.
  // Hollow cyan panes distinguish them from solid pickup/objective markers.
  for (const auto& zone : arena->zones()) {
    if (zone.variant != Arena::KadeMode::MirrorZone) continue;
    ImVec2 p = toMap(zone.x, zone.y, false);
    dl->AddRect(ImVec2(p.x - 3, p.y - 5), ImVec2(p.x + 3, p.y + 5),
                IM_COL32(100, 225, 255, 255), 0.0f, 0, 2.0f);
  }

  // Ship (the map's centre, except in an instance, where it is left
  // behind at the route's start).
  {
    ImVec2 s = toMap(match.shipX, match.shipY, true);
    dl->AddRectFilled(ImVec2(s.x - 4, s.y - 3), ImVec2(s.x + 4, s.y + 3),
                      IM_COL32(170, 225, 255, 255));
  }

  // Players
  uint32_t me = localId();
  for (const auto& [id, view] : arena->players()) {
    if (view.state.characterId == 0) continue;
    float x = id == me ? local.x : view.x;
    float y = id == me ? local.y : view.y;
    ImVec2 p = toMap(x, y, true);
    bool dead = view.state.health <= 0.0f;
    ImU32 colour = dead ? IM_COL32(255, 90, 90, 255)
                        : (id == me ? IM_COL32(255, 255, 255, 255)
                                    : IM_COL32(110, 200, 255, 255));
    dl->AddCircleFilled(p, id == me ? 4.0f : 3.5f, colour);
    dl->AddCircle(p, id == me ? 4.0f : 3.5f, IM_COL32(0, 0, 0, 255), 12, 1.0f);
  }
  // Calls for help (G): rings on the map where the caller stood.
  for (const ArenaClient::HelpPing& ping : arena->helpPings()) {
    ImVec2 p = toMap(ping.x, ping.y, true);
    float t = std::fmod(ping.ageMs / 900.0f, 1.0f);
    float fade = 1.0f - ping.ageMs / ArenaClient::HELP_PING_LIFE_MS;
    dl->AddCircle(
        p, 4.0f + 10.0f * t,
        IM_COL32(255, 150, 60, static_cast<int>(255 * fade * (1.0f - t))), 16,
        2.0f);
    dl->AddCircleFilled(p, 2.5f,
                        IM_COL32(255, 170, 70, static_cast<int>(255 * fade)));
  }

  // Compass labels: which genus lives in which direction (the prototype
  // arena only; on the planet it changes every match).
  if (planet) return;
  text(dl, ImVec2(centre.x, centre.y - radius + 6.0f),
       themeHot(VfxTheme::Ice, 0.9f), 10.0f, "ICE");
  text(dl, ImVec2(centre.x + radius - 20.0f, centre.y - 5.0f),
       themeHot(VfxTheme::Fire, 0.9f), 10.0f, "FIRE");
  text(dl, ImVec2(centre.x, centre.y + radius - 16.0f),
       themeHot(VfxTheme::Poison, 0.9f), 10.0f, "POISON");
  text(dl, ImVec2(centre.x - radius + 24.0f, centre.y - 5.0f),
       themeHot(VfxTheme::Psychic, 0.9f), 10.0f, "PSYCHIC");
}

// ---------------------------------------------------------------------------
// Camera: which mode it is in, and where you are when it has left you
// ---------------------------------------------------------------------------

void ArenaView::drawCameraHud() {
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const bool locked = camera->isLocked();
  text(dl, ImVec2(16.0f, SCREEN_H - 22.0f),
       locked ? IM_COL32(150, 160, 180, 200) : IM_COL32(255, 228, 130, 255),
       12.0f,
       Text::cstr(locked ? Text::Id::HudCameraLocked : Text::Id::HudCameraFree),
       false);

  // You never lose your hero: when the free camera has left them behind,
  // an arrow at the screen edge points back.
  float px, py;
  localPosition(px, py);
  ImVec2 hero = toZoomedScreen(px, py);
  if (hero.x >= 0 && hero.x <= SCREEN_W && hero.y >= 0 && hero.y <= SCREEN_H) {
    return;
  }
  float angle = std::atan2(py - camera->y, px - camera->x);
  ImVec2 centre(SCREEN_W * 0.5f, SCREEN_H * 0.5f);
  // Inside the ship arrow's ring, so the two never sit on top of each other.
  float rx = SCREEN_W * 0.5f - 110.0f, ry = SCREEN_H * 0.5f - 160.0f;
  ImVec2 tip(centre.x + std::cos(angle) * rx, centre.y + std::sin(angle) * ry);
  ImVec2 left(tip.x + std::cos(angle + 2.6f) * 20.0f,
              tip.y + std::sin(angle + 2.6f) * 20.0f);
  ImVec2 right(tip.x + std::cos(angle - 2.6f) * 20.0f,
               tip.y + std::sin(angle - 2.6f) * 20.0f);
  dl->AddTriangleFilled(tip, left, right, IM_COL32(255, 255, 255, 240));
  dl->AddTriangle(tip, left, right, IM_COL32(10, 20, 40, 255), 2.0f);
  text(dl,
       ImVec2(tip.x - std::cos(angle) * 36.0f,
              tip.y - std::sin(angle) * 36.0f - 7.0f),
       IM_COL32(255, 255, 255, 255), 12.0f, Text::cstr(Text::Id::HudCameraYou));
}

// ---------------------------------------------------------------------------
// Suit screen (infusions)
// ---------------------------------------------------------------------------
//
// Laid out like the paper sketch in the Genera and Infusion doc: the core in
// the middle, each tree growing out from it into its own corner (Offense top
// left, Defense top right, Genealogy bottom left, Mobility bottom right),
// one row of nodes per tier. The pack is on the left, a summary of what the
// suit gives on the right. Details are in hover tooltips.

namespace {

using Arena::InfusionPart;
using Arena::InfusionTree;
using Arena::NodeState;

// Which way each tree grows from the core (screen space, y down).
ImVec2 treeDirection(InfusionTree tree) {
  const float d = 0.70710678f;
  switch (tree) {
    case InfusionTree::Offense:
      return ImVec2(-d, -d);
    case InfusionTree::Defense:
      return ImVec2(d, -d);
    case InfusionTree::Genealogy:
      return ImVec2(-d, d);
    case InfusionTree::Mobility:
      return ImVec2(d, d);
  }
  return ImVec2(0.0f, 0.0f);
}

struct SuitView {
  Genus core = Genus::None;
  InfusionPart corePart = InfusionPart::Talon;
  int coreGrade = Arena::GRADE_RAW;
  Genus nodes[Arena::MAX_SUIT_NODES] = {};
  InfusionPart parts[Arena::MAX_SUIT_NODES] = {};
  uint8_t grades[Arena::MAX_SUIT_NODES] = {};
  int maxTier = 4;
  Genus ascended = Genus::None;
  Genus attuned[Arena::TREE_COUNT] = {};
  uint32_t characterId = 0;

  SuitView(const MatchPlayerState& p, int round)
      : maxTier(Arena::suitTierCap(round)), characterId(p.characterId) {
    core = static_cast<Genus>(p.coreGenus);
    corePart = static_cast<InfusionPart>(p.corePart);
    coreGrade = Arena::validGrade(p.coreGrade) ? p.coreGrade : 1;
    for (int i = 0; i < Arena::MAX_SUIT_NODES; i++) {
      nodes[i] = static_cast<Genus>(p.nodeGenus[i]);
      parts[i] = static_cast<InfusionPart>(p.nodePart[i]);
      grades[i] = p.nodeGrade[i];
    }
    ascended = Arena::ascendedGenus(slots());
    for (int t = 0; t < Arena::TREE_COUNT; t++) {
      attuned[t] = Arena::treeAttunement(slots(), static_cast<InfusionTree>(t));
    }
  }
  Arena::SuitSlots slots() const {
    Arena::SuitSlots suit;
    suit.core = core;
    suit.coreGrade = coreGrade;
    suit.nodeGenus = nodes;
    suit.nodeGrade = grades;
    suit.archetype = Arena::suitArchetype(characterId);
    return suit;
  }
  // Another archetype's signature node is not drawn at all.
  bool visible(int node) const {
    return Arena::nodeOpenTo(node, Arena::suitArchetype(characterId));
  }
  // A part's own effect, in this hero's numbers.
  std::string partText(InfusionPart part) const {
    return Arena::partDescription(part, characterId);
  }
  // One item's own effect: a Crown's depends on its genus and grade.
  std::string partText(InfusionPart part, Genus genus, int grade) const {
    if (part == InfusionPart::Crown) return Arena::crownText(genus, grade);
    return partText(part);
  }
  bool has(Arena::Talent talent) const {
    return nodes[static_cast<int>(talent)] != Genus::None;
  }
  NodeState state(int node) const {
    return Arena::nodeState(nodes, core != Genus::None, node, maxTier);
  }
  Arena::SlotBlock block(int node, Genus genus, int grade) const {
    return Arena::slotBlock(slots(), node, genus, grade, maxTier);
  }
  // Same rule as Player::infusionLevel, with `extra` more of `genus` in the
  // tree (to preview a slot).
  int level(Genus genus, InfusionTree tree, int extra = 0) const {
    int count = extra;
    for (int i = 0; i < Arena::suitNodeCount(); i++) {
      if (nodes[i] == genus && Arena::suitNode(i).tree == tree) count++;
    }
    if (count > 0 && genus == core && has(Arena::Talent::ApexMutation)) count++;
    return count;
  }
  // Same rule as Player::infusionGrade (0 = none of `genus` in the tree).
  int grade(Genus genus, InfusionTree tree) const {
    int best = 0;
    for (int i = 0; i < Arena::suitNodeCount(); i++) {
      if (nodes[i] == genus && Arena::suitNode(i).tree == tree) {
        best = std::max<int>(best, grades[i]);
      }
    }
    return best;
  }
  // Copies of a part's stat in the suit: each item counts its Raw inside.
  int partCount(InfusionPart part) const {
    int count = core != Genus::None && corePart == part
                    ? Arena::gradeRawCount(coreGrade)
                    : 0;
    for (int i = 0; i < Arena::suitNodeCount(); i++) {
      if (nodes[i] != Genus::None && parts[i] == part) {
        count += Arena::gradeRawCount(grades[i]);
      }
    }
    return count;
  }
};

// "Venoxarid Talon", "Refined Venoxarid Talon", "Exalted ...".
std::string itemName(Genus genus, InfusionPart part,
                     int grade = Arena::GRADE_RAW) {
  if (grade > Arena::GRADE_RAW) {
    return Text::fmt(Text::Id::SuitItemNameGraded,
                     {{"grade", Arena::gradeName(grade)},
                      {"genus", Arena::genusName(genus)},
                      {"part", Arena::partInfo(part).name}});
  }
  return Text::fmt(Text::Id::SuitItemName,
                   {{"genus", Arena::genusName(genus)},
                    {"part", Arena::partInfo(part).name}});
}

// The grade pips: one dot per grade, centred on `at`. Hollow pips show
// what a node needs; filled pips show what an item is. Same everywhere.
void gradePips(ImDrawList* dl, ImVec2 at, int count, ImU32 color, bool hollow,
               float radius = 2.6f) {
  float gap = radius * 2.6f;
  float x = at.x - (count - 1) * gap * 0.5f;
  for (int k = 0; k < count; k++) {
    ImVec2 c(x + k * gap, at.y);
    if (hollow) {
      dl->AddCircle(c, radius, color, 10, 1.3f);
    } else {
      dl->AddCircleFilled(c, radius, color, 10);
    }
  }
}

// What `genus` gives in `tree` with its best item there at `grade` and the
// Raw effect at `level`: every grade up to `grade`.
void genusEffectLines(Genus genus, InfusionTree tree, int level, int grade) {
  for (int g = Arena::GRADE_RAW; g <= grade; g++) {
    const Arena::InfusionText& info = Arena::infusionText(genus, tree, g);
    if (g == Arena::GRADE_RAW) {
      ImGui::TextColored(
          genusColorV(genus, 1.0f), "%s",
          Text::fmt(Text::Id::SuitEffectLevel, {{"tree", Arena::treeName(tree)},
                                                {"effect", info.name},
                                                {"level", level}})
              .c_str());
    } else {
      ImGui::TextColored(
          genusColorV(genus, 1.0f), "%s",
          Text::fmt(Text::Id::SuitEffectGrade, {{"tree", Arena::treeName(tree)},
                                                {"effect", info.name},
                                                {"grade", Arena::gradeName(g)}})
              .c_str());
    }
    ImGui::TextUnformatted(info.description);
    if (!info.built) {
      ImGui::TextColored(ImVec4(0.65f, 0.65f, 0.7f, 1.0f), "%s",
                         Text::cstr(Text::Id::SuitNotBuilt));
    }
  }
}

// Why the picked item cannot go into a node, in words.
std::string blockReason(Arena::SlotBlock block, const SuitView& suit, int node,
                        int grade) {
  switch (block) {
    case Arena::SlotBlock::None:
      return "";
    case Arena::SlotBlock::NodeNotOpen:
      return Text::get(Text::Id::SuitBlockNotOpen);
    case Arena::SlotBlock::GradeTooLow: {
      int need = Arena::tierMinGrade(Arena::suitNode(node).tier);
      return Text::fmt(Text::Id::SuitBlockGrade,
                       {{"tier", static_cast<int>(Arena::suitNode(node).tier)},
                        {"need", Arena::gradeName(need)},
                        {"have", Arena::gradeName(grade)}});
    }
    case Arena::SlotBlock::Attuned: {
      InfusionTree tree = Arena::suitNode(node).tree;
      return Text::fmt(
          Text::Id::SuitBlockAttuned,
          {{"tree", Arena::treeName(tree)},
           {"genus", Arena::genusName(suit.attuned[static_cast<int>(tree)])}});
    }
    case Arena::SlotBlock::Ascended:
      return Text::fmt(Text::Id::SuitBlockAscended,
                       {{"genus", Arena::genusName(suit.ascended)}});
  }
  return "";
}

// The tooltip for one pack item (the suit's pack and the I quick view): the
// item's own effect, then what its genus does in each place it could go.
void packItemTooltip(const SuitView& suit, Genus genus, InfusionPart part,
                     int grade, bool deadWeight) {
  ImGui::BeginTooltip();
  ImGui::PushTextWrapPos(380.0f);
  ImGui::TextColored(genusColorV(genus, 1.0f), "%s",
                     itemName(genus, part, grade).c_str());
  if (grade > Arena::GRADE_RAW) {
    ImGui::TextUnformatted(
        Text::fmt(Text::Id::SuitAlwaysGraded,
                  {{"effect", suit.partText(part, genus, grade)},
                   {"raw", Arena::gradeRawCount(grade)}})
            .c_str());
  } else {
    ImGui::TextUnformatted(
        Text::fmt(Text::Id::SuitAlways,
                  {{"effect", suit.partText(part, genus, grade)}})
            .c_str());
  }
  ImGui::Separator();
  if (suit.core == Genus::None) {
    const Arena::AbilityInfo& ability = Arena::coreAbility(genus);
    ImGui::TextColored(
        genusColorV(genus, 1.0f), "%s",
        Text::fmt(Text::Id::SuitInTheCore, {{"ability", ability.name}})
            .c_str());
    ImGui::TextUnformatted(ability.description);
  } else {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitInATree));
    for (int t = 0; t < Arena::TREE_COUNT; t++) {
      InfusionTree tree = static_cast<InfusionTree>(t);
      Genus attuned = suit.attuned[t];
      if (attuned != Genus::None && attuned != genus) {
        ImGui::TextDisabled("%s",
                            Text::fmt(Text::Id::SuitTreeAttunedTo,
                                      {{"tree", Arena::treeName(tree)},
                                       {"genus", Arena::genusName(attuned)}})
                                .c_str());
        continue;
      }
      genusEffectLines(genus, tree, suit.level(genus, tree, 1),
                       std::max(grade, suit.grade(genus, tree)));
    }
  }
  if (deadWeight) {
    ImGui::Separator();
    ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s",
                       Text::fmt(Text::Id::SuitDeadWeight,
                                 {{"genus", Arena::genusName(suit.ascended)}})
                           .c_str());
  }
  if (grade < Arena::GRADE_EXALTED) {
    ImGui::Separator();
    if (Arena::canCombine(suit.ascended, genus, grade)) {
      ImGui::TextDisabled("%s",
                          Text::fmt(Text::Id::SuitCombineHint,
                                    {{"grade", Arena::gradeName(grade + 1)},
                                     {"genus", Arena::genusName(genus)}})
                              .c_str());
    } else {
      ImGui::TextDisabled(
          "%s", Text::fmt(Text::Id::SuitCannotExalt,
                          {{"genus", Arena::genusName(suit.ascended)}})
                    .c_str());
    }
  }
  ImGui::PopTextWrapPos();
  ImGui::EndTooltip();
}

// A pack item being dragged onto another to combine them.
struct PackPayload {
  int genus, part, grade;
};

}  // namespace

void ArenaView::trackAscensions() {
  if (!arena->hasMatch()) return;
  for (const MatchPlayerState& p : arena->match().players) {
    Genus genusBuffer[Arena::MAX_SUIT_NODES];
    Genus now = Arena::ascendedGenus(p.suitSlots(genusBuffer));
    auto known = knownAscended.find(p.playerId);
    bool seen = known != knownAscended.end();
    uint8_t before = seen ? known->second : 0;
    knownAscended[p.playerId] = static_cast<uint8_t>(now);
    // A new match resets suits; joining mid-match is not an Ascension.
    if (!seen || now == Genus::None || before != 0) continue;
    std::string title = Text::fmt(Text::Id::BannerAscendantTitle,
                                  {{"genus", Arena::genusName(now)}});
    for (char& c : title) c = static_cast<char>(std::toupper(c));
    bool mine = p.playerId == localId();
    std::string sub = mine ? Text::fmt(Text::Id::BannerAscendantYou,
                                       {{"genus", Arena::genusName(now)}})
                           : Text::fmt(Text::Id::BannerAscendantOther,
                                       {{"hero", characterName(p.characterId)},
                                        {"genus", Arena::genusName(now)}});
    arena->pushBanner(title, sub, genusColor(now, 1.0f), 4000.0f);
    if (mine) {
      ascendFlashUntil = timeSeconds + 2.5f;
      ascendFlashGenus = now;
    }
  }
}

void ArenaView::drawSuitScreen(bool intermission) {
  const MatchPlayerState* me = arena->matchPlayer(localId());
  if (!me) return;
  const MatchStatePacket& match = arena->match();
  const SuitView suit(*me, match.round);

  auto sendSlot = [&](int genus, int part, int grade, int node) {
    InfusionSlotPacket packet;
    packet.genus = static_cast<uint8_t>(genus);
    packet.part = static_cast<uint8_t>(part);
    packet.grade = static_cast<uint8_t>(grade);
    packet.node = static_cast<uint8_t>(node);
    prediction->sendToServer(serialize(packet));
  };
  auto sendCombine = [&](int genus, int grade, int targetPart, int otherPart) {
    InfusionCombinePacket packet;
    packet.genus = static_cast<uint8_t>(genus);
    packet.grade = static_cast<uint8_t>(grade);
    packet.targetPart = static_cast<uint8_t>(targetPart);
    packet.otherPart = static_cast<uint8_t>(otherPart);
    prediction->sendToServer(serialize(packet));
  };

  // Pack counts by genus (1-based), part and grade.
  auto count = [&](int genus, int part, int grade) {
    if (genus < 1 || genus > Arena::GENUS_COUNT || !Arena::validGrade(grade)) {
      return 0;
    }
    return static_cast<int>(me->inventory[genus - 1][part][grade - 1]);
  };
  // Keep the selection on an item we still have.
  if (count(selectedGenus, selectedPart, selectedGrade) == 0) {
    selectedGenus = 0;
    for (int g = 1; g <= Arena::GENUS_COUNT && selectedGenus == 0; g++) {
      for (int p = 0; p < Arena::PART_COUNT && selectedGenus == 0; p++) {
        for (int grade = 1; grade <= Arena::GRADE_COUNT; grade++) {
          if (count(g, p, grade) > 0) {
            selectedGenus = g;
            selectedPart = p;
            selectedGrade = grade;
            break;
          }
        }
      }
    }
  }
  const bool havePick = selectedGenus != 0;
  const Genus picked = static_cast<Genus>(selectedGenus);
  const InfusionPart pickedPart = static_cast<InfusionPart>(selectedPart);
  const int pickedGrade = selectedGrade;

  // The selected item's combine partner: the same part if there are two,
  // else the first other part of the same genus and grade (-1 = none).
  int partner = -1;
  if (havePick && Arena::canCombine(suit.ascended, picked, pickedGrade)) {
    if (count(selectedGenus, selectedPart, pickedGrade) >= 2) {
      partner = selectedPart;
    } else {
      for (int p = 0; p < Arena::PART_COUNT && partner < 0; p++) {
        if (p != selectedPart && count(selectedGenus, p, pickedGrade) > 0) {
          partner = p;
        }
      }
    }
  }
  // Installing and combining work only beside the ship during play, or at
  // night at the ship or a field station (MatchDirector::canWorkOnSuit).
  // Away from them the suit is for looking: the controls go dim and say why
  // rather than doing nothing (#82).
  const bool canWork =
      intermission ? (localAtShip() || localAtFieldStation()) : localAtShip();
  auto combineSelected = [&]() {
    if (partner < 0 || !canWork) return;
    sendCombine(selectedGenus, pickedGrade, selectedPart, partner);
    // Follow the item to its new grade.
    selectedGrade = pickedGrade + 1;
  };

  // Slot the picked item, asking first when it would Ascend the player.
  auto trySlot = [&](int node) {
    if (!canWork) return;
    if (pickedGrade >= Arena::GRADE_EXALTED && suit.ascended == Genus::None) {
      pendingAscendNode = node;
      pendingAscendGenus = selectedGenus;
      pendingAscendPart = selectedPart;
      openAscendPopup = true;
      return;
    }
    sendSlot(selectedGenus, selectedPart, pickedGrade, node);
  };

  const float width = 1240.0f, height = 690.0f;
  ImGui::SetNextWindowPos(ImVec2(SCREEN_W * 0.5f, SCREEN_H * 0.5f),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(1.0f);
  ImGui::Begin("Suit", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoSavedSettings);

  if (ImGui::IsKeyPressed(ImGuiKey_C, false) && pendingAscendNode < 0) {
    combineSelected();
  }

  // --- header ---------------------------------------------------------------
  ImGui::SetWindowFontScale(1.5f);
  ImGui::TextUnformatted(Text::cstr(Text::Id::SuitTitle));
  ImGui::SetWindowFontScale(1.0f);
  if (intermission && !localAtShip()) {
    // At a field station: the suit, but the ship is far away.
    ImGui::SameLine(520.0f);
    ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.75f, 1.0f), "%s",
                       Text::cstr(Text::Id::SuitFieldStation));
  } else if (intermission) {
    // The crew's scrap builds the ship's next tier: anyone can spend it.
    int tier =
        std::min<int>(match.shipTier, Arena::Tuning::SHIP_TIER_COUNT - 1);
    ImGui::SameLine(520.0f);
    if (tier + 1 < Arena::Tuning::SHIP_TIER_COUNT) {
      char label[64];
      std::snprintf(
          label, sizeof(label), "%s",
          Text::fmt(Text::Id::SuitUpgradeShip,
                    {{"scrap", static_cast<int>(match.scrapBanked)},
                     {"cost", Arena::Tuning::SHIP_TIER_COST[tier + 1]}})
              .c_str());
      ImGui::BeginDisabled(!canUpgradeShip());
      if (ImGui::Button(label, ImVec2(260.0f, 28.0f))) {
        prediction->sendToServer(serialize(ShipUpgradePacket()));
      }
      ImGui::EndDisabled();
    } else {
      ImGui::TextDisabled(
          "%s", Text::fmt(Text::Id::SuitShipMaxed,
                          {{"scrap", static_cast<int>(match.scrapBanked)}})
                    .c_str());
    }
  }
  ImGui::SameLine(860.0f);
  if (intermission) {
    ImGui::TextUnformatted(
        Text::fmt(Text::Id::SuitNextRound,
                  {{"time", formatTime(match.timeRemaining)}})
            .c_str());
    ImGui::SameLine(1100.0f);
    bool ready = me->ready != 0;
    ImGui::PushStyleColor(ImGuiCol_Button,
                          ready ? ImVec4(0.2f, 0.55f, 0.3f, 1.0f)
                                : ImVec4(0.6f, 0.4f, 0.1f, 1.0f));
    if (ImGui::Button(
            Text::cstr(ready ? Text::Id::ReadyOn : Text::Id::ReadyOff),
            ImVec2(124.0f, 28.0f))) {
      PlayerReadyPacket packet;
      packet.ready = ready ? 0 : 1;
      prediction->sendToServer(serialize(packet));
    }
    ImGui::PopStyleColor();
    const auto crew = matchReadiness(match);
    ImGui::TextUnformatted(
        Text::fmt(Text::Id::SuitReadyCount,
                  {{"ready", crew.ready}, {"crew", crew.participants}})
            .c_str());
  } else if (canWork) {
    ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.75f, 1.0f), "%s",
                       Text::cstr(Text::Id::SuitAtShip));
  } else {
    ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.4f, 1.0f), "%s",
                       Text::cstr(Text::Id::SuitAwayFromShip));
  }
  if (!canWork) {
    ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.4f, 1.0f), "%s",
                       Text::cstr(Text::Id::SuitLookOnly));
  }
  ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitHowTo));
  ImGui::Separator();

  const float top = ImGui::GetCursorPosY();
  const float bodyHeight = height - top - 12.0f;

  // --- pack (left)
  // ------------------------------------------------------------
  ImGui::BeginChild("pack", ImVec2(230.0f, bodyHeight), true);
  ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s",
                     Text::cstr(Text::Id::SuitPack));
  ImGui::Separator();
  float pulse =
      0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 5.0f);
  const ImGuiPayload* dragging = ImGui::GetDragDropPayload();
  const PackPayload* held =
      dragging && dragging->IsDataType("PACK_ITEM")
          ? static_cast<const PackPayload*>(dragging->Data)
          : nullptr;
  ImDrawList* packDl = ImGui::GetWindowDrawList();
  bool anyItem = false;
  for (int g = 0; g < Arena::GENUS_COUNT; g++) {
    Genus genus = static_cast<Genus>(g + 1);
    for (int grade = Arena::GRADE_RAW; grade <= Arena::GRADE_EXALTED; grade++) {
      for (int p = 0; p < Arena::PART_COUNT; p++) {
        int n = count(g + 1, p, grade);
        if (n == 0) continue;
        anyItem = true;
        InfusionPart part = static_cast<InfusionPart>(p);
        bool selected = selectedGenus == g + 1 && selectedPart == p &&
                        selectedGrade == grade;
        // Another genus's Exalted can never be slotted once Ascendant.
        bool deadWeight = grade >= Arena::GRADE_EXALTED &&
                          suit.ascended != Genus::None &&
                          suit.ascended != genus;
        ImGui::PushID((g * 16 + p) * 4 + grade);
        ImGui::PushStyleColor(ImGuiCol_Button,
                              genusColorV(genus, deadWeight ? 0.12f
                                                 : selected ? 0.8f
                                                            : 0.3f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, genusColorV(genus, 0.9f));
        std::string label =
            Text::fmt(Text::Id::SuitPackItem,
                      {{"item", itemName(genus, part)}, {"count", n}});
        if (ImGui::Button(label.c_str(), ImVec2(206.0f, 30.0f))) {
          selectedGenus = g + 1;
          selectedPart = p;
          selectedGrade = grade;
        }
        ImGui::PopStyleColor(2);
        ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        gradePips(packDl, ImVec2(b.x - 18.0f, (a.y + b.y) * 0.5f), grade,
                  IM_COL32(255, 255, 255, 235), false);

        // Drag one item onto another of the same genus and grade to combine;
        // the one dropped onto keeps its part.
        if (ImGui::BeginDragDropSource()) {
          PackPayload payload{g + 1, p, grade};
          ImGui::SetDragDropPayload("PACK_ITEM", &payload, sizeof(payload));
          ImGui::TextUnformatted(
              Text::fmt(Text::Id::SuitCombineWith,
                        {{"item", itemName(genus, part, grade)}})
                  .c_str());
          ImGui::EndDragDropSource();
        }
        bool combinable = canWork && held && held->genus == g + 1 &&
                          held->grade == grade &&
                          Arena::canCombine(suit.ascended, genus, grade) &&
                          (held->part != p || n >= 2);
        if (combinable) {
          packDl->AddRect(
              ImVec2(a.x - 2.0f, a.y - 2.0f), ImVec2(b.x + 2.0f, b.y + 2.0f),
              genusColor(genus, 0.5f + 0.5f * pulse), 4.0f, 0, 2.5f);
          if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* drop =
                    ImGui::AcceptDragDropPayload("PACK_ITEM")) {
              const PackPayload* from =
                  static_cast<const PackPayload*>(drop->Data);
              sendCombine(g + 1, grade, p, from->part);
              selectedGenus = g + 1;
              selectedPart = p;
              selectedGrade = grade + 1;
            }
            ImGui::EndDragDropTarget();
          }
        }

        if (ImGui::IsItemHovered() && !held) {
          packItemTooltip(suit, genus, part, grade, deadWeight);
        }
        ImGui::PopID();
      }
    }
  }
  if (!anyItem) {
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitPackEmpty));
    ImGui::PopTextWrapPos();
  }
  if (havePick && pickedGrade < Arena::GRADE_EXALTED) {
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::BeginDisabled(partner < 0 || !canWork);
    char combineLabel[64];
    std::snprintf(combineLabel, sizeof(combineLabel), "%s",
                  Text::fmt(Text::Id::SuitCombineButton,
                            {{"grade", Arena::gradeName(pickedGrade + 1)}})
                      .c_str());
    if (ImGui::Button(combineLabel, ImVec2(206.0f, 28.0f))) combineSelected();
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::BeginTooltip();
      ImGui::PushTextWrapPos(340.0f);
      if (!canWork) {
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.4f, 1.0f), "%s",
                           Text::cstr(Text::Id::SuitReturnToCombine));
      }
      if (partner >= 0) {
        ImGui::TextUnformatted(
            Text::fmt(
                Text::Id::SuitCombineUses,
                {{"first", itemName(picked, pickedPart, pickedGrade)},
                 {"second", itemName(picked, static_cast<InfusionPart>(partner),
                                     pickedGrade)},
                 {"result", itemName(picked, pickedPart, pickedGrade + 1)}})
                .c_str());
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s",
                           Text::cstr(Text::Id::SuitCombinePermanent));
      } else if (!Arena::canCombine(suit.ascended, picked, pickedGrade)) {
        ImGui::TextUnformatted(
            Text::fmt(Text::Id::SuitCombineAscended,
                      {{"genus", Arena::genusName(suit.ascended)}})
                .c_str());
      } else {
        ImGui::TextUnformatted(
            Text::fmt(Text::Id::SuitCombineNeedsSecond,
                      {{"grade", Arena::gradeName(pickedGrade)},
                       {"genus", Arena::genusName(picked)}})
                .c_str());
      }
      ImGui::PopTextWrapPos();
      ImGui::EndTooltip();
    }
  }
  ImGui::EndChild();

  // --- suit (middle) -------------------------------------------------------
  ImGui::SameLine();
  const float suitWidth = 620.0f;
  ImGui::BeginChild("suit", ImVec2(suitWidth, bodyHeight), true,
                    ImGuiWindowFlags_NoScrollbar);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const ImVec2 centre(origin.x + suitWidth * 0.5f - 8.0f,
                      origin.y + bodyHeight * 0.5f - 8.0f);
  const float coreRadius = 38.0f, nodeRadius = 20.0f;
  const float firstStep = 92.0f, tierStep = 78.0f, optionGap = 92.0f;

  // Quadrant guides and tree names, as on the sketch.
  ImU32 guide = IM_COL32(255, 255, 255, 26);
  dl->AddLine(ImVec2(centre.x, origin.y),
              ImVec2(centre.x, origin.y + bodyHeight), guide);
  dl->AddLine(ImVec2(origin.x, centre.y),
              ImVec2(origin.x + suitWidth, centre.y), guide);
  for (int t = 0; t < Arena::TREE_COUNT; t++) {
    InfusionTree tree = static_cast<InfusionTree>(t);
    ImVec2 dir = treeDirection(tree);
    // In the quadrant's outer corner, clear of the branch.
    ImVec2 at(dir.x < 0.0f ? origin.x + 12.0f : origin.x + suitWidth - 112.0f,
              dir.y < 0.0f ? origin.y + 8.0f : origin.y + bodyHeight - 34.0f);
    // An attuned tree's name takes its genus colour (and so do its deep
    // slots, below).
    ImU32 nameColor = suit.attuned[t] != Genus::None
                          ? genusColor(suit.attuned[t], 1.0f)
                          : IM_COL32(255, 220, 140, 220);
    text(dl, at, nameColor, 17.0f, Arena::treeName(tree), false);
  }

  // Node positions: each tier is a row across the tree's branch.
  ImVec2 nodePos[Arena::MAX_SUIT_NODES];
  for (int t = 0; t < Arena::TREE_COUNT; t++) {
    InfusionTree tree = static_cast<InfusionTree>(t);
    ImVec2 dir = treeDirection(tree);
    ImVec2 side(-dir.y, dir.x);
    for (int tier = 1; tier <= Arena::treeTierCount(tree); tier++) {
      std::vector<int> row;
      for (int i = 0; i < Arena::suitNodeCount(); i++) {
        const Arena::SuitNode& node = Arena::suitNode(i);
        if (node.tree == tree && node.tier == tier && suit.visible(i)) {
          row.push_back(i);
        }
      }
      float along = firstStep + tierStep * (tier - 1);
      for (size_t k = 0; k < row.size(); k++) {
        float across =
            (static_cast<float>(k) - (row.size() - 1) * 0.5f) * optionGap;
        nodePos[row[k]] = ImVec2(centre.x + dir.x * along + side.x * across,
                                 centre.y + dir.y * along + side.y * across);
      }
    }
  }

  // Links: a spine runs down each branch through the middle of every row,
  // and a stub joins each option to the spine. The spine lights up as far
  // as the tree is filled, in the colour of the deepest infusion; a stub
  // lights up when its node is filled.
  ImU32 dim = IM_COL32(255, 255, 255, 40);
  for (int t = 0; t < Arena::TREE_COUNT; t++) {
    InfusionTree tree = static_cast<InfusionTree>(t);
    ImVec2 dir = treeDirection(tree);
    ImVec2 from = centre;
    for (int tier = 1; tier <= Arena::treeTierCount(tree); tier++) {
      float along = firstStep + tierStep * (tier - 1);
      ImVec2 mid(centre.x + dir.x * along, centre.y + dir.y * along);
      Genus filledHere = Genus::None;
      for (int i = 0; i < Arena::suitNodeCount(); i++) {
        const Arena::SuitNode& node = Arena::suitNode(i);
        if (node.tree != tree || node.tier != tier) continue;
        if (suit.nodes[i] != Genus::None) filledHere = suit.nodes[i];
      }
      bool lit = filledHere != Genus::None;
      dl->AddLine(from, mid, lit ? genusColor(filledHere, 0.9f) : dim,
                  lit ? 3.0f : 1.5f);
      for (int i = 0; i < Arena::suitNodeCount(); i++) {
        const Arena::SuitNode& node = Arena::suitNode(i);
        if (node.tree != tree || node.tier != tier || !suit.visible(i)) {
          continue;
        }
        bool filled = suit.nodes[i] != Genus::None;
        dl->AddLine(mid, nodePos[i],
                    filled ? genusColor(suit.nodes[i], 0.9f) : dim,
                    filled ? 3.0f : 1.5f);
      }
      from = mid;
    }
  }

  // Core.
  {
    ImGui::SetCursorScreenPos(
        ImVec2(centre.x - coreRadius, centre.y - coreRadius));
    ImGui::InvisibleButton("core",
                           ImVec2(coreRadius * 2.0f, coreRadius * 2.0f));
    bool hovered = ImGui::IsItemHovered();
    bool canSlot = canWork && havePick &&
                   suit.block(Arena::CORE_NODE, picked, pickedGrade) ==
                       Arena::SlotBlock::None;
    if (ImGui::IsItemClicked() && canSlot) trySlot(Arena::CORE_NODE);
    if (suit.core != Genus::None) {
      dl->AddCircleFilled(centre, coreRadius, genusColor(suit.core, 0.85f), 40);
      text(dl, ImVec2(centre.x, centre.y - 14.0f), IM_COL32(255, 255, 255, 255),
           13.0f, Text::cstr(Text::Id::SuitCore));
      text(dl, ImVec2(centre.x, centre.y + 1.0f), IM_COL32(255, 255, 255, 255),
           11.0f, Arena::coreAbility(suit.core).name);
      gradePips(dl, ImVec2(centre.x, centre.y + 22.0f), suit.coreGrade,
                IM_COL32(255, 255, 255, 235), false);
    } else {
      dl->AddCircleFilled(centre, coreRadius, IM_COL32(24, 26, 38, 255), 40);
      text(dl, ImVec2(centre.x, centre.y - 7.0f), IM_COL32(255, 220, 140, 255),
           14.0f, Text::cstr(Text::Id::SuitCore));
      if (canSlot) {
        dl->AddCircle(centre, coreRadius + 3.0f + 3.0f * pulse,
                      genusColor(picked, 0.9f), 40, 3.0f);
      }
    }
    dl->AddCircle(centre, coreRadius, IM_COL32(255, 255, 255, 160), 40, 2.0f);
    if (hovered) {
      ImGui::BeginTooltip();
      ImGui::PushTextWrapPos(380.0f);
      if (suit.core != Genus::None) {
        const Arena::AbilityInfo& ability = Arena::coreAbility(suit.core);
        ImGui::TextColored(
            genusColorV(suit.core, 1.0f), "%s",
            Text::fmt(Text::Id::SuitCoreTooltip, {{"ability", ability.name}})
                .c_str());
        ImGui::TextUnformatted(ability.description);
        ImGui::TextDisabled(
            "%s",
            Text::fmt(
                Text::Id::SuitItemAndEffect,
                {{"item", itemName(suit.core, suit.corePart, suit.coreGrade)},
                 {"effect",
                  suit.partText(suit.corePart, suit.core, suit.coreGrade)}})
                .c_str());
      } else if (havePick) {
        const Arena::AbilityInfo& ability = Arena::coreAbility(picked);
        if (canWork) {
          ImGui::TextUnformatted(
              Text::fmt(Text::Id::SuitClickToSlotCore,
                        {{"item", itemName(picked, pickedPart, pickedGrade)}})
                  .c_str());
        } else {
          ImGui::TextColored(
              ImVec4(1.0f, 0.55f, 0.4f, 1.0f), "%s",
              Text::fmt(Text::Id::SuitReturnToSlotCore,
                        {{"item", itemName(picked, pickedPart, pickedGrade)}})
                  .c_str());
        }
        ImGui::TextColored(
            genusColorV(picked, 1.0f), "%s",
            Text::fmt(Text::Id::SuitCoreAbility, {{"ability", ability.name}})
                .c_str());
        ImGui::TextUnformatted(ability.description);
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s",
                           Text::cstr(Text::Id::SuitCorePermanent));
        if (pickedGrade > Arena::GRADE_RAW) {
          ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s",
                             Text::cstr(Text::Id::SuitCoreGradeNote));
        }
      } else {
        ImGui::TextUnformatted(Text::cstr(Text::Id::SuitCoreEmpty));
      }
      ImGui::PopTextWrapPos();
      ImGui::EndTooltip();
    }
  }

  // Tree nodes.
  for (int i = 0; i < Arena::suitNodeCount(); i++) {
    if (!suit.visible(i)) continue;
    const Arena::SuitNode& node = Arena::suitNode(i);
    ImVec2 at = nodePos[i];
    NodeState state = suit.state(i);
    Arena::SlotBlock block =
        havePick ? suit.block(i, picked, pickedGrade) : Arena::SlotBlock::None;
    ImGui::PushID(1000 + i);
    ImGui::SetCursorScreenPos(ImVec2(at.x - nodeRadius, at.y - nodeRadius));
    ImGui::InvisibleButton("node",
                           ImVec2(nodeRadius * 2.0f, nodeRadius * 2.0f));
    bool hovered = ImGui::IsItemHovered();
    bool canSlot = canWork && havePick && block == Arena::SlotBlock::None;
    if (ImGui::IsItemClicked() && canSlot) trySlot(i);
    ImGui::PopID();

    ImU32 fill = IM_COL32(24, 26, 38, 255);
    ImU32 ring = IM_COL32(255, 255, 255, 60);
    ImU32 label = IM_COL32(150, 150, 165, 200);
    switch (state) {
      case NodeState::Filled:
        fill = genusColor(suit.nodes[i], 0.85f);
        ring = IM_COL32(255, 255, 255, 220);
        label = IM_COL32(255, 255, 255, 255);
        break;
      case NodeState::Open:
        ring = IM_COL32(255, 220, 140, 220);
        label = IM_COL32(255, 230, 180, 255);
        break;
      case NodeState::Closed:
      case NodeState::Capped:  // the suit's tier-3 talents are all taken
        fill = IM_COL32(14, 15, 22, 255);
        ring = IM_COL32(255, 255, 255, 18);
        label = IM_COL32(110, 110, 120, 120);
        break;
      case NodeState::Locked:
        break;
      case NodeState::Later:
        fill = IM_COL32(18, 18, 28, 255);
        ring = IM_COL32(150, 170, 255, 70);
        label = IM_COL32(140, 150, 190, 170);
        break;
    }
    // An attuned tree's deep slots wear its genus.
    Genus attuned = suit.attuned[static_cast<int>(node.tree)];
    const bool shut = state == NodeState::Closed || state == NodeState::Capped;
    if (attuned != Genus::None && state != NodeState::Filled && !shut &&
        node.tier >= 3) {
      ring = genusColor(attuned, 0.9f);
    }
    dl->AddCircleFilled(at, nodeRadius, fill, 28);
    dl->AddCircle(at, nodeRadius, ring, 28,
                  state == NodeState::Filled ? 2.5f : 1.5f);
    if (node.archetype != Arena::ANY_ARCHETYPE) {
      // A signature talent: a second, gold ring marks it as your
      // archetype's own.
      dl->AddCircle(at, nodeRadius + 4.0f, IM_COL32(255, 205, 90, 200), 28,
                    1.5f);
    }
    if (canSlot) {
      dl->AddCircle(at, nodeRadius + 2.0f + 3.0f * pulse,
                    genusColor(picked, 0.9f), 28, 2.5f);
    }
    if (state == NodeState::Filled) {
      // The part, as a letter: T(alon), H(ide), E(ye), S(inew).
      char letter[2] = {Arena::partInfo(suit.parts[i]).name[0], 0};
      text(dl, ImVec2(at.x, at.y - 10.0f), IM_COL32(255, 255, 255, 255), 14.0f,
           letter);
      gradePips(dl, ImVec2(at.x, at.y + 9.0f), suit.grades[i],
                IM_COL32(255, 255, 255, 235), false, 2.2f);
    } else if (!shut && node.tier >= 3) {
      // What the slot needs: two hollow dots for Refined, three for
      // Exalted.
      gradePips(dl, at, Arena::tierMinGrade(node.tier),
                IM_COL32(255, 255, 255, 150), true, 2.4f);
    }
    text(dl, ImVec2(at.x, at.y + nodeRadius + 2.0f), label, 11.0f, node.name);

    if (hovered) {
      ImGui::BeginTooltip();
      ImGui::PushTextWrapPos(380.0f);
      ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s",
                         Text::fmt(Text::Id::SuitNodeTitle,
                                   {{"talent", node.name},
                                    {"tree", Arena::treeName(node.tree)},
                                    {"tier", static_cast<int>(node.tier)}})
                             .c_str());
      ImGui::TextUnformatted(node.description);
      if (node.archetype != Arena::ANY_ARCHETYPE) {
        ImGui::TextColored(
            ImVec4(1.0f, 0.8f, 0.35f, 1.0f), "%s",
            Text::fmt(
                Text::Id::SuitNodeSignature,
                {{"role", Arena::archetypeName(
                              static_cast<Arena::Archetype>(node.archetype))}})
                .c_str());
      }
      if (node.tier >= 3) {
        ImGui::TextDisabled(
            "%s",
            Text::fmt(
                Text::Id::SuitNodeNeedsGrade,
                {{"grade", Arena::gradeName(Arena::tierMinGrade(node.tier))}})
                .c_str());
      }
      ImGui::Separator();
      if (state == NodeState::Filled) {
        Genus genus = suit.nodes[i];
        ImGui::TextUnformatted(
            Text::fmt(Text::Id::SuitNodeHolds,
                      {{"item", itemName(genus, suit.parts[i], suit.grades[i])},
                       {"effect",
                        suit.partText(suit.parts[i], genus, suit.grades[i])}})
                .c_str());
        genusEffectLines(genus, node.tree, suit.level(genus, node.tree),
                         suit.grades[i]);
      } else if (state == NodeState::Later) {
        ImGui::TextColored(ImVec4(0.65f, 0.72f, 1.0f, 1.0f), "%s",
                           Text::fmt(Text::Id::SuitNodeOpensLater,
                                     {{"tier", static_cast<int>(node.tier)},
                                      {"night", node.tier == 3 ? 2 : 3}})
                               .c_str());
      } else if (canSlot) {
        ImGui::TextUnformatted(
            Text::fmt(Text::Id::SuitNodeClickToSlot,
                      {{"item", itemName(picked, pickedPart, pickedGrade)}})
                .c_str());
        ImGui::BulletText("%s", node.name);
        ImGui::BulletText(
            "%s", suit.partText(pickedPart, picked, pickedGrade).c_str());
        genusEffectLines(picked, node.tree, suit.level(picked, node.tree, 1),
                         std::max(pickedGrade, suit.grade(picked, node.tree)));
        if (node.tier > 1) {
          ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s",
                             Text::cstr(Text::Id::SuitNodeClosesRow));
        }
        if (node.tier == 3 && Arena::suitTier3Cap() > 0) {
          ImGui::TextColored(
              ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s",
              Text::fmt(Text::Id::SuitNodeTier3Count,
                        {{"n", Arena::filledTier3(suit.nodes) + 1},
                         {"cap", Arena::suitTier3Cap()}})
                  .c_str());
        }
        if (pickedGrade >= Arena::GRADE_REFINED && attuned == Genus::None) {
          ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s",
                             Text::fmt(Text::Id::SuitNodeAttunes,
                                       {{"tree", Arena::treeName(node.tree)},
                                        {"genus", Arena::genusName(picked)}})
                                 .c_str());
        }
        if (pickedGrade >= Arena::GRADE_EXALTED &&
            suit.ascended == Genus::None) {
          ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s",
                             Text::fmt(Text::Id::SuitNodeMakesAscendant,
                                       {{"genus", Arena::genusName(picked)}})
                                 .c_str());
        }
      } else if (state == NodeState::Open && havePick && !canWork &&
                 block == Arena::SlotBlock::None) {
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.4f, 1.0f), "%s",
                           Text::cstr(Text::Id::SuitNodeReturnToSlot));
      } else if (state == NodeState::Open && havePick) {
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s",
                           blockReason(block, suit, i, pickedGrade).c_str());
      } else if (state == NodeState::Open) {
        ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitNodeOpen));
      } else if (state == NodeState::Closed) {
        ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitNodeClosed));
      } else if (state == NodeState::Capped) {
        ImGui::TextDisabled("%s", Text::fmt(Text::Id::SuitNodeCapped,
                                            {{"cap", Arena::suitTier3Cap()}})
                                      .c_str());
      } else {
        ImGui::TextDisabled("%s",
                            Text::cstr(suit.core == Genus::None
                                           ? Text::Id::SuitNodeFillCore
                                           : Text::Id::SuitNodeFillRowAbove));
      }
      ImGui::PopTextWrapPos();
      ImGui::EndTooltip();
    }
  }
  ImGui::EndChild();

  // --- summary (right)
  // --------------------------------------------------------
  ImGui::SameLine();
  ImGui::BeginChild("summary", ImVec2(0.0f, bodyHeight), true);
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s",
                     Text::cstr(Text::Id::SuitYourSuit));
  ImGui::Separator();
  if (suit.ascended != Genus::None) {
    ImGui::TextColored(genusColorV(suit.ascended, 1.0f), "%s",
                       Text::fmt(Text::Id::SuitAscendantName,
                                 {{"genus", Arena::genusName(suit.ascended)}})
                           .c_str());
  }
  if (suit.core != Genus::None) {
    ImGui::TextColored(
        genusColorV(suit.core, 1.0f), "%s",
        Text::fmt(Text::Id::SuitSummaryCore,
                  {{"ability", Arena::coreAbility(suit.core).name}})
            .c_str());
  } else {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitSummaryCoreEmpty));
  }
  for (int t = 0; t < Arena::TREE_COUNT; t++) {
    if (suit.attuned[t] == Genus::None) continue;
    ImGui::TextColored(
        genusColorV(suit.attuned[t], 1.0f), "%s",
        Text::fmt(Text::Id::SuitSummaryAttuned,
                  {{"tree", Arena::treeName(static_cast<InfusionTree>(t))},
                   {"genus", Arena::genusName(suit.attuned[t])}})
            .c_str());
  }
  ImGui::Spacing();
  ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitSummaryEffects));
  bool anyEffect = false;
  for (int t = 0; t < Arena::TREE_COUNT; t++) {
    InfusionTree tree = static_cast<InfusionTree>(t);
    for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
      Genus genus = static_cast<Genus>(g);
      int level = suit.level(genus, tree);
      if (level == 0) continue;
      int grade = suit.grade(genus, tree);
      anyEffect = true;
      ImGui::TextColored(
          genusColorV(genus, 1.0f), "%s",
          Text::fmt(Text::Id::SuitEffectAndLevel,
                    {{"effect", Arena::infusionText(genus, tree).name},
                     {"level", level}})
              .c_str());
      for (int up = Arena::GRADE_REFINED; up <= grade; up++) {
        const Arena::InfusionText& info = Arena::infusionText(genus, tree, up);
        ImGui::TextColored(
            genusColorV(genus, info.built ? 1.0f : 0.6f), "%s",
            Text::fmt(info.built ? Text::Id::SuitSummaryGraded
                                 : Text::Id::SuitSummaryGradedSoon,
                      {{"effect", info.name}})
                .c_str());
      }
      if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(380.0f);
        genusEffectLines(genus, tree, level, grade);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
      }
    }
  }
  if (!anyEffect) ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitNoneYet));
  ImGui::Spacing();
  ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitSummaryTalents));
  bool anyTalent = false;
  for (int i = 0; i < Arena::suitNodeCount(); i++) {
    if (suit.nodes[i] == Genus::None) continue;
    anyTalent = true;
    const Arena::SuitNode& node = Arena::suitNode(i);
    ImGui::Text("%s", node.name);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", node.description);
  }
  if (!anyTalent) ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitNoneYet));
  ImGui::Spacing();
  ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitSummaryParts));
  bool anyPart = false;
  for (int p = 0; p < Arena::PART_COUNT; p++) {
    InfusionPart part = static_cast<InfusionPart>(p);
    int n = suit.partCount(part);
    if (n == 0) continue;
    anyPart = true;
    ImGui::TextUnformatted(Text::fmt(Text::Id::SuitSummaryPartLine,
                                     {{"count", n},
                                      {"part", Arena::partInfo(part).name},
                                      {"effect", suit.partText(part)}})
                               .c_str());
  }
  if (!anyPart) ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitNoneYet));
  ImGui::PopTextWrapPos();
  ImGui::EndChild();

  // --- Ascension: confirm before the one-way door
  // -----------------------------
  if (openAscendPopup) {
    ImGui::OpenPopup("Ascend?");
    openAscendPopup = false;
  }
  ImGui::SetNextWindowPos(ImVec2(SCREEN_W * 0.5f, SCREEN_H * 0.5f),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  if (ImGui::BeginPopupModal(
          "Ascend?", nullptr,
          ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
    Genus genus = static_cast<Genus>(pendingAscendGenus);
    ImGui::PushTextWrapPos(420.0f);
    if (genus != Genus::None) {
      ImGui::SetWindowFontScale(1.3f);
      ImGui::TextColored(
          genusColorV(genus, 1.0f), "%s",
          Text::fmt(Text::Id::AscendTitle, {{"genus", Arena::genusName(genus)}})
              .c_str());
      ImGui::SetWindowFontScale(1.0f);
      ImGui::TextUnformatted(
          Text::fmt(Text::Id::AscendBody, {{"genus", Arena::genusName(genus)}})
              .c_str());
    }
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    bool still =
        genus != Genus::None &&
        count(pendingAscendGenus, pendingAscendPart, Arena::GRADE_EXALTED) > 0;
    ImGui::BeginDisabled(!still);
    if (ImGui::Button(Text::cstr(Text::Id::AscendConfirm),
                      ImVec2(140.0f, 30.0f))) {
      sendSlot(pendingAscendGenus, pendingAscendPart, Arena::GRADE_EXALTED,
               pendingAscendNode);
      pendingAscendNode = -1;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(Text::cstr(Text::Id::AscendCancel),
                      ImVec2(140.0f, 30.0f)) ||
        ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      pendingAscendNode = -1;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  } else {
    pendingAscendNode = -1;
  }

  // The moment of Ascension: the suit flashes the genus colour.
  if (timeSeconds < ascendFlashUntil && ascendFlashGenus != Genus::None) {
    float left = (ascendFlashUntil - timeSeconds) / 2.5f;
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    ImVec2 wa = ImGui::GetWindowPos();
    ImVec2 wb(wa.x + width, wa.y + height);
    fg->AddRectFilled(wa, wb, genusColor(ascendFlashGenus, 0.35f * left));
    std::string title =
        Text::fmt(Text::Id::BannerAscendantTitle,
                  {{"genus", Arena::genusName(ascendFlashGenus)}});
    for (char& c : title) c = static_cast<char>(std::toupper(c));
    text(fg, ImVec2(SCREEN_W * 0.5f, SCREEN_H * 0.5f - 30.0f),
         withAlpha(genusColor(ascendFlashGenus, 1.0f),
                   std::min(1.0f, left * 2.0f)),
         54.0f, title.c_str());
  }

  ImGui::End();
}

// ---------------------------------------------------------------------------
// Lobby / end / downed / prompts
// ---------------------------------------------------------------------------

// The quick view behind I (issue #41): the same infusions the suit uses, as
// small squares to glance at between fights. Hover a square to read it; the
// suit (B) is where they are installed. There is no second item system.
bool ArenaView::drawPackScreen() {
  const MatchPlayerState* me =
      arena->hasMatch() ? arena->matchPlayer(localId()) : nullptr;
  constexpr float CELL = 44.0f, GAP = 6.0f;
  constexpr int COLUMNS = 8;
  const float gridWidth = COLUMNS * CELL + (COLUMNS - 1) * GAP;

  ImGui::SetNextWindowPos(ImVec2(SCREEN_W * 0.5f, SCREEN_H * 0.5f),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowBgAlpha(0.94f);
  ImGui::Begin("Pack##quick", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_AlwaysAutoResize |
                   ImGuiWindowFlags_NoSavedSettings);
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + gridWidth);
  ImGui::Dummy(ImVec2(gridWidth, 0.0f));  // fixes the window width

  ImGui::SetWindowFontScale(1.3f);
  ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s",
                     Text::cstr(Text::Id::SuitPack));
  ImGui::SetWindowFontScale(1.0f);
  ImGui::SameLine();
  ImGui::TextDisabled("%s", Text::cstr(Text::Id::PackQuickHint));
  ImGui::Separator();

  bool openSuit = false;
  if (!me) {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::PackNoMatch));
    ImGui::PopTextWrapPos();
    ImGui::End();
    return false;
  }
  const SuitView suit(*me, arena->match().round);
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // One square per item: genus colour, part initial, grade pips, count.
  auto square = [&](int slot, Genus genus, InfusionPart part, int grade,
                    int count, bool dim) {
    if (slot % COLUMNS != 0) ImGui::SameLine(0.0f, GAP);
    ImGui::PushID(slot);
    ImGui::InvisibleButton("item", ImVec2(CELL, CELL));
    bool hovered = ImGui::IsItemHovered();
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    float fill = dim ? 0.12f : hovered ? 0.75f : 0.4f;
    dl->AddRectFilled(a, b, ImGui::GetColorU32(genusColorV(genus, fill)), 4.0f);
    dl->AddRect(a, b,
                hovered ? genusColor(genus, 1.0f) : IM_COL32(255, 255, 255, 50),
                4.0f, 0, hovered ? 2.0f : 1.0f);
    char initial[2] = {Arena::partInfo(part).name[0], '\0'};
    ImVec2 size = ImGui::CalcTextSize(initial);
    dl->AddText(
        ImVec2((a.x + b.x - size.x) * 0.5f, (a.y + b.y - size.y) * 0.5f - 3.0f),
        IM_COL32(255, 255, 255, dim ? 120 : 240), initial);
    gradePips(dl, ImVec2((a.x + b.x) * 0.5f, b.y - 7.0f), grade,
              IM_COL32(255, 255, 255, 235), false, 2.2f);
    if (count > 1) {
      char badge[8];
      std::snprintf(badge, sizeof(badge), "x%d", count);
      ImVec2 badgeSize = ImGui::CalcTextSize(badge);
      dl->AddText(ImVec2(b.x - badgeSize.x - 3.0f, a.y + 1.0f),
                  IM_COL32(255, 255, 255, 230), badge);
    }
    ImGui::PopID();
    return hovered;
  };

  // --- pack: same order as the suit screen's pack list.
  int index = 0;
  for (int g = 0; g < Arena::GENUS_COUNT; g++) {
    Genus genus = static_cast<Genus>(g + 1);
    for (int grade = Arena::GRADE_RAW; grade <= Arena::GRADE_EXALTED; grade++) {
      for (int p = 0; p < Arena::PART_COUNT; p++) {
        int n = me->inventory[g][p][grade - 1];
        if (n == 0) continue;
        InfusionPart part = static_cast<InfusionPart>(p);
        bool deadWeight = grade >= Arena::GRADE_EXALTED &&
                          suit.ascended != Genus::None &&
                          suit.ascended != genus;
        if (square(index++, genus, part, grade, n, deadWeight)) {
          packItemTooltip(suit, genus, part, grade, deadWeight);
        }
      }
    }
  }
  if (index == 0) {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::SuitPackEmpty));
  }

  // --- what is already installed, so the quick look shows the whole build.
  ImGui::Spacing();
  ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s",
                     Text::cstr(Text::Id::PackInYourSuit));
  ImGui::Separator();
  ImGui::PushID("suit");
  int installed = 0;
  auto installedTooltip = [&](Genus genus, InfusionPart part, int grade,
                              const std::string& where) {
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(380.0f);
    ImGui::TextColored(genusColorV(genus, 1.0f), "%s",
                       itemName(genus, part, grade).c_str());
    ImGui::TextDisabled("%s", where.c_str());
    ImGui::TextWrapped(
        "%s", Text::fmt(Text::Id::SuitAlways,
                        {{"effect", suit.partText(part, genus, grade)}})
                  .c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
  };
  if (suit.core != Genus::None) {
    if (square(installed++, suit.core, suit.corePart, suit.coreGrade, 1,
               false)) {
      installedTooltip(
          suit.core, suit.corePart, suit.coreGrade,
          Text::fmt(Text::Id::SuitSummaryCore,
                    {{"ability", Arena::coreAbility(suit.core).name}}));
    }
  }
  for (int i = 0; i < Arena::suitNodeCount(); i++) {
    if (suit.nodes[i] == Genus::None) continue;
    const Arena::SuitNode& node = Arena::suitNode(i);
    int grade = Arena::validGrade(suit.grades[i]) ? suit.grades[i] : 1;
    if (square(installed++, suit.nodes[i], suit.parts[i], grade, 1, false)) {
      installedTooltip(suit.nodes[i], suit.parts[i], grade,
                       Text::fmt(Text::Id::PackInstalledWhere,
                                 {{"tree", Arena::treeName(node.tree)},
                                  {"tier", static_cast<int>(node.tier)},
                                  {"talent", node.name}}));
    }
  }
  ImGui::PopID();
  if (installed == 0) {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::PackNothingInstalled));
  }

  ImGui::Spacing();
  ImGui::Separator();
  if (ImGui::Button(Text::cstr(Text::Id::PackOpenSuit),
                    ImVec2(gridWidth, 30.0f))) {
    openSuit = true;
  }
  if (!localAtShip()) {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::PackWhereToInstall));
  }
  ImGui::PopTextWrapPos();
  ImGui::End();
  return openSuit;
}

void ArenaView::drawLobby() {
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const MatchStatePacket& match = arena->match();
  int total = static_cast<int>(match.players.size());
  int picked = 0;
  int humans = 0;
  bool mePicked = false;
  uint32_t hostCharacter = 0;
  for (const auto& p : match.players) {
    if (p.characterId != 0) picked++;
    if (!isCpuPlayer(p.playerId)) humans++;
    if (p.playerId == localId()) mePicked = p.characterId != 0;
    if (p.playerId == match.hostId) hostCharacter = p.characterId;
  }
  // Co-op (MatchDirector::updateLobby): the host launches the run. Alone,
  // it starts as soon as you pick.
  // A hosted run (MatchDirector::fullCrewHumans) waits for the crew even with
  // one person in, and only an admin client starts it early.
  const bool hosted = match.crewNeeded > 0;
  int humansLocked = 0;
  for (const auto& p : match.players) {
    if (!isCpuPlayer(p.playerId) && p.characterId != 0) humansLocked++;
  }
  const LobbyStart::View startView =
      LobbyStart::view(match.crewNeeded, AdminMode::enabled(), humans,
                       match.hostId == localId());
  const bool coop = startView.coop;
  const bool isHost = coop && startView.canStart;
  ImVec2 a(SCREEN_W * 0.5f - 260.0f, 200.0f);
  ImVec2 b(SCREEN_W * 0.5f + 260.0f, isHost ? 372.0f : coop ? 340.0f : 300.0f);
  panel(dl, a, b, 0.8f);
  const float cx = SCREEN_W * 0.5f;
  if (!coop && picked == total && match.timeRemaining > 0.0f) {
    char line[48];
    std::snprintf(
        line, sizeof(line), "%s",
        Text::fmt(Text::Id::LobbyDeploying,
                  {{"seconds", Text::num(std::ceil(match.timeRemaining), 0)}})
            .c_str());
    text(dl, ImVec2(cx, a.y + 18.0f), IM_COL32(255, 230, 150, 255), 30.0f,
         line);
  } else {
    Text::Id title = !coop    ? Text::Id::LobbyWaiting
                     : isHost ? (mePicked ? (hosted ? Text::Id::LobbyAdminReady
                                                    : Text::Id::LobbyHostReady)
                                          : Text::Id::LobbyHostPick)
                     : hosted ? Text::Id::LobbyWaiting
                              : Text::Id::LobbyWaitingHost;
    text(dl, ImVec2(cx, a.y + 18.0f), IM_COL32(255, 255, 255, 255), 24.0f,
         Text::cstr(title));
  }
  char line[64];
  std::snprintf(
      line, sizeof(line), "%s",
      Text::fmt(Text::Id::LobbyPicked, {{"picked", picked}, {"total", total}})
          .c_str());
  text(dl, ImVec2(cx, a.y + 62.0f), IM_COL32(200, 210, 230, 255), 14.0f, line);
  if (!coop) return;

  if (!isHost && hosted) {
    text(dl, ImVec2(cx, a.y + 96.0f), IM_COL32(255, 230, 150, 255), 16.0f,
         Text::fmt(Text::Id::LobbyWaitingCrew,
                   {{"locked", humansLocked}, {"needed", match.crewNeeded}})
             .c_str());
    return;
  }
  if (!isHost) {
    const std::string who =
        hostCharacter != 0
            ? Text::fmt(Text::Id::LobbyHostStarts,
                        {{"name", characterName(hostCharacter)}})
            : std::string(Text::cstr(Text::Id::LobbyHostStartsPlain));
    text(dl, ImVec2(cx, a.y + 96.0f), IM_COL32(255, 230, 150, 255), 16.0f,
         who.c_str());
    return;
  }
  // The host's Start: the same message as ready (R starts it too).
  const ImVec2 size(240.0f, 38.0f);
  ImGui::SetNextWindowPos(ImVec2(cx, a.y + 84.0f), ImGuiCond_Always,
                          ImVec2(0.5f, 0.0f));
  ImGui::SetNextWindowBgAlpha(0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::Begin("LobbyStart", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_AlwaysAutoResize |
                   ImGuiWindowFlags_NoSavedSettings);
  ImGui::BeginDisabled(!mePicked);
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.55f, 0.3f, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                        ImVec4(0.28f, 0.68f, 0.38f, 1.0f));
  ImGui::SetWindowFontScale(1.5f);
  if (ImGui::Button(Text::cstr(Text::Id::LobbyStart), size)) {
    PlayerReadyPacket packet;
    packet.ready = 1;
    packet.admin = AdminMode::enabled() ? 1 : 0;
    prediction->sendToServer(serialize(packet));
  }
  ImGui::SetWindowFontScale(1.0f);
  ImGui::PopStyleColor(2);
  ImGui::EndDisabled();
  ImGui::End();
  ImGui::PopStyleVar();
  text(dl, ImVec2(cx, a.y + 142.0f), IM_COL32(170, 180, 200, 255), 13.0f,
       Text::cstr(picked < total ? Text::Id::LobbyStartLate
                                 : Text::Id::LobbyStartHint));
}

void ArenaView::drawEndScreen() {
  const MatchStatePacket& match = arena->match();
  bool victory = arena->phase() == MatchPhase::Victory;
  const MatchPlayerState* me = arena->matchPlayer(localId());

  std::vector<const MatchPlayerState*> rows;
  for (const auto& p : match.players) {
    if (p.characterId != 0) rows.push_back(&p);
  }
  std::sort(rows.begin(), rows.end(),
            [](const MatchPlayerState* a, const MatchPlayerState* b) {
              // Ranked by rating (score against par for their role); the
              // crew's score is the sum of the raw scores, as ever.
              if (a->rating != b->rating) return a->rating > b->rating;
              return a->score > b->score;
            });

  ImGui::SetNextWindowPos(ImVec2(SCREEN_W * 0.5f, SCREEN_H * 0.5f),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(520.0f, 0.0f));
  ImGui::SetNextWindowBgAlpha(0.94f);
  ImGui::Begin("End", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_AlwaysAutoResize);
  ImGui::SetWindowFontScale(2.4f);
  ImGui::TextColored(
      victory ? ImVec4(0.55f, 1.0f, 0.62f, 1.0f)
              : ImVec4(1.0f, 0.42f, 0.42f, 1.0f),
      "%s", Text::cstr(victory ? Text::Id::EndVictory : Text::Id::EndDefeat));
  ImGui::SetWindowFontScale(1.0f);
  ImGui::TextDisabled("%s",
                      Text::cstr(victory ? Text::Id::EndVictoryLine
                                         : (match.shipHealth <= 0.0f
                                                ? Text::Id::EndShipDestroyed
                                                : Text::Id::EndCrewDown)));
  ImGui::Separator();
  if (ImGui::BeginTable("final", 10, ImGuiTableFlags_SizingFixedFit)) {
    ImGui::TableSetupColumn("#", 0, 24.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColCharacter), 0, 150.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColScore), 0, 90.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColRating), 0, 70.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColSetup), 0, 70.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColPlays), 0, 55.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColPrevented), 0, 80.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColSaves), 0, 55.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColKills), 0, 70.0f);
    ImGui::TableSetupColumn(Text::cstr(Text::Id::ScoreColDeaths), 0, 70.0f);
    ImGui::TableHeadersRow();
    for (size_t i = 0; i < rows.size(); i++) {
      const MatchPlayerState* p = rows[i];
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::Text("%zu", i + 1);
      ImGui::TableNextColumn();
      ImGui::TextColored(
          p->playerId == localId() ? ImVec4(1.0f, 0.9f, 0.55f, 1.0f)
                                   : ImVec4(0.9f, 0.92f, 0.98f, 1.0f),
          "%s%s%s", characterName(p->characterId),
          isCpuPlayer(p->playerId) ? Text::cstr(Text::Id::EndTagCpu)
          : p->ready               ? Text::cstr(Text::Id::EndTagReady)
                                   : "",
          i == 0 ? Text::cstr(Text::Id::EndTagTop) : "");
      ImGui::TableNextColumn();
      ImGui::Text("%d", p->score);
      ImGui::TableNextColumn();
      ImGui::Text("%d%%", p->rating);
      ImGui::TableNextColumn();
      if (p->setupScore > 0) {
        ImGui::Text("%d", p->setupScore);
      } else {
        ImGui::TextDisabled("-");
      }
      ImGui::TableNextColumn();
      if (p->plays > 0) {
        ImGui::Text("%d", p->plays);
      } else {
        ImGui::TextDisabled("-");
      }
      // Damage prevented: points for enemy damage kept off the crew, saves.
      ImGui::TableNextColumn();
      if (p->preventedScore > 0) {
        ImGui::Text("%d", p->preventedScore);
      } else {
        ImGui::TextDisabled("-");
      }
      ImGui::TableNextColumn();
      if (p->saves > 0) {
        ImGui::Text("%d", p->saves);
      } else {
        ImGui::TextDisabled("-");
      }
      ImGui::TableNextColumn();
      ImGui::Text("%d", p->kills);
      ImGui::TableNextColumn();
      ImGui::Text("%d", p->deaths);
    }
    ImGui::EndTable();
  }
  ImGui::Spacing();
  bool ready = me && me->ready;
  if (ImGui::Button(
          Text::cstr(ready ? Text::Id::EndWaiting : Text::Id::EndPlayAgain),
          ImVec2(500.0f, 34.0f))) {
    PlayerReadyPacket packet;
    packet.ready = ready ? 0 : 1;
    prediction->sendToServer(serialize(packet));
  }
  ImGui::End();
}

void ArenaView::drawDownedOverlay() {
  auto it = arena->players().find(localId());
  if (it == arena->players().end()) return;
  if (it->second.state.characterId == 0 || it->second.state.health > 0.0f)
    return;

  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  dl->AddRectFilled(ImVec2(0, 0), ImVec2(SCREEN_W, SCREEN_H),
                    IM_COL32(60, 0, 0, 70));
  text(dl, ImVec2(SCREEN_W * 0.5f, SCREEN_H * 0.5f - 120.0f),
       IM_COL32(255, 110, 110, 255), 40.0f, Text::cstr(Text::Id::DownTitle));
  const MatchPlayerState* me = arena->matchPlayer(localId());
  if (me && me->reviveProgress > 0.0f) {
    bar(dl, ImVec2(SCREEN_W * 0.5f - 120.0f, SCREEN_H * 0.5f - 66.0f), 240.0f,
        12.0f, me->reviveProgress, IM_COL32(120, 255, 170, 255));
    text(dl, ImVec2(SCREEN_W * 0.5f, SCREEN_H * 0.5f - 50.0f),
         IM_COL32(180, 255, 200, 255), 15.0f,
         Text::cstr(Text::Id::DownReviving));
  } else {
    // Rekindle is Isaac's: a downed Isaac has no one to raise him.
    const Arena::KitInfo* kit = Arena::kitInfo(it->second.state.characterId);
    const bool isaac = kit && std::string(kit->name) == "Isaac";
    text(dl, ImVec2(SCREEN_W * 0.5f, SCREEN_H * 0.5f - 70.0f),
         IM_COL32(235, 235, 245, 255), 15.0f,
         Text::cstr(isaac ? Text::Id::DownNoReviver
                          : Text::Id::DownHowToRevive));
  }
  // Below the body, so a crewmate coming to raise you stays in sight.
  drawDeathRecap(SCREEN_H * 0.5f + 70.0f);
}

// A line of the combat log: "-98  Rivet Spray (Iron Juggernaut)  56% left".
std::string ArenaView::logLineText(const ArenaClient::LogLine& l) const {
  auto heroName = [&](uint32_t id) -> std::string {
    auto it = arena->players().find(id);
    return it == arena->players().end()
               ? std::string("?")
               : std::string(characterName(it->second.state.characterId));
  };
  char amount[24];
  std::string out;
  if (l.kind == ArenaClient::LOG_HEAL) {
    std::snprintf(amount, sizeof amount, "+%.0f  ", l.amount);
    out = amount;
    out +=
        l.otherId != 0 && l.otherId != l.heroId
            ? Text::fmt(Text::Id::LogHealedBy, {{"name", heroName(l.otherId)}})
            : std::string(Text::cstr(Text::Id::LogHealed));
    return out;
  }
  if (l.kind == ArenaClient::LOG_DOWN) {
    out = Text::cstr(Text::Id::LogDown);
  } else {
    std::snprintf(amount, sizeof amount, "-%.0f  ", l.amount);
    out = amount;
  }
  if (l.kind == CombatLogKind::Shared) {
    out += Text::cstr(Text::Id::LogShared);
  } else if (l.kind == CombatLogKind::Other) {
    out += Text::cstr(Text::Id::LogOther);
  } else {
    if (l.kind == ArenaClient::LOG_DOWN) out += "  ";
    out += l.what.empty() ? Text::cstr(Text::Id::LogHit) : l.what;
    if (!l.who.empty()) out += " (" + l.who + ")";
  }
  if (l.kind != ArenaClient::LOG_DOWN && l.healthAfter >= 0.0f) {
    auto it = arena->players().find(l.heroId);
    const float maxHealth =
        it == arena->players().end() ? 0.0f : it->second.state.maxHealth;
    if (maxHealth > 0.0f) {
      out += "   " +
             Text::fmt(Text::Id::LogLeft,
                       {{"percent", static_cast<int>(std::round(
                                        100.0f * l.healthAfter / maxHealth))}});
    }
  }
  return out;
}

// A death recap as lines of text: the killing blow, health over the last
// 5 s, damage by source, the biggest hit and their own cooldowns (the sim's
// recap fields, SIM_METRICS.md "Death recaps"). The downed box and the crew
// frame's panel both draw these (Clarity: a death you can read is one you
// can learn from).
namespace {
struct RecapLine {
  std::string text;
  ImU32 colour;
  float size;
};
std::vector<RecapLine> recapLines(const ArenaClient::Recap& r) {
  std::vector<RecapLine> out;
  if (!r.down) return out;
  const ImU32 plain = IM_COL32(235, 225, 225, 255);
  const ImU32 dim = IM_COL32(170, 170, 185, 255);
  auto amount = [](float v) { return static_cast<int>(std::round(v)); };
  out.push_back({Text::fmt(Text::Id::RecapKillingBlow,
                           {{"source", r.killingBlow},
                            {"amount", amount(r.killingAmount)}}),
                 IM_COL32(255, 120, 110, 255), 17.0f});
  std::string trail;
  for (float f : r.hpTrail) {
    trail += (trail.empty() ? "" : " ") +
             std::to_string(static_cast<int>(std::round(100.0f * f))) + "%";
  }
  out.push_back(
      {Text::fmt(Text::Id::RecapHealth, {{"trail", trail}}), plain, 13.0f});
  out.push_back({Text::cstr(Text::Id::RecapLast5), dim, 12.0f});
  for (size_t k = 0; k < r.sources.size() && k < 3; k++) {
    out.push_back({r.sources[k].first + "   " +
                       std::to_string(amount(r.sources[k].second)),
                   plain, 13.0f});
  }
  if (r.biggest > 0.0f) {
    out.push_back(
        {Text::fmt(Text::Id::RecapBiggest,
                   {{"amount", amount(r.biggest)}, {"source", r.biggestFrom}}),
         plain, 13.0f});
  }
  auto list = [](const std::vector<std::string>& items) {
    const size_t most = 4;
    std::string text;
    for (size_t i = 0; i < items.size() && i < most; i++) {
      if (i) text += ", ";
      text += items[i];
    }
    if (items.size() > most) {
      text +=
          " " + Text::fmt(Text::Id::RecapMore,
                          {{"count", static_cast<int>(items.size() - most)}});
    }
    return text;
  };
  std::vector<std::string> ready, cooling;
  for (const auto& c : r.cooldowns) {
    if (c.leftMs <= 0.0f) {
      ready.push_back(c.name);
    } else {
      cooling.push_back(
          c.name + " " +
          std::to_string(static_cast<int>(std::ceil(c.leftMs / 1000.0f))) +
          "s");
    }
  }
  out.push_back({ready.empty()
                     ? std::string(Text::cstr(Text::Id::RecapNoneReady))
                     : Text::fmt(Text::Id::RecapReady, {{"list", list(ready)}}),
                 IM_COL32(255, 215, 120, 255), 13.0f});
  if (!cooling.empty()) {
    out.push_back({Text::fmt(Text::Id::RecapCooling, {{"list", list(cooling)}}),
                   dim, 12.0f});
  }
  return out;
}
}  // namespace

// Under "YOU ARE DOWN": your own recap.
void ArenaView::drawDeathRecap(float top) {
  const std::vector<RecapLine> lines = recapLines(arena->recapOf(localId()));
  if (lines.empty()) return;
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const float cx = SCREEN_W * 0.5f;
  const float w = 560.0f;
  float h = 50.0f;
  for (const auto& l : lines) h += l.size + 5.0f;
  // Clear of the ability bar and the party frames above it (a dead player
  // clicks those to open a crewmate's recap), however many lines it has.
  top = std::min(top, SCREEN_H - 140.0f - h);
  dl->AddRectFilled(ImVec2(cx - w * 0.5f, top), ImVec2(cx + w * 0.5f, top + h),
                    IM_COL32(10, 6, 8, 200), 6.0f);
  text(dl, ImVec2(cx, top + 14.0f), IM_COL32(255, 200, 170, 255), 13.0f,
       Text::cstr(Text::Id::RecapTitle));
  float y = top + 32.0f;
  for (const auto& l : lines) {
    y += l.size * 0.5f;
    text(dl, ImVec2(cx, y), l.colour, l.size, l.text.c_str());
    y += l.size * 0.5f + 5.0f;
  }
  text(dl, ImVec2(cx, top + h - 8.0f), IM_COL32(170, 170, 185, 255), 11.0f,
       Text::cstr(Text::Id::RecapHint));
}

// Any crewmate's recap, opened from their dead frame (click it again, or
// the window's close box, to shut it; it shuts when they are raised).
void ArenaView::drawRecapPanel() {
  if (recapHeroId == 0) return;
  auto hero = arena->players().find(recapHeroId);
  const ArenaClient::Recap recap = arena->recapOf(recapHeroId);
  if (hero == arena->players().end() || !recap.down ||
      hero->second.state.health > 0.0f) {
    recapHeroId = 0;
    return;
  }
  const Arena::KitInfo* kit = Arena::kitInfo(hero->second.state.characterId);
  const std::string title =
      Text::fmt(Text::Id::RecapPanelTitle,
                {{"name", kit ? std::string(kit->name) : std::string("?")}}) +
      "###deathrecap";
  ImGui::SetNextWindowPos(ImVec2(300.0f, 120.0f), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize(ImVec2(440.0f, 0.0f), ImGuiCond_Always);
  bool open = true;
  if (ImGui::Begin(
          title.c_str(), &open,
          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse)) {
    for (const auto& l : recapLines(recap)) {
      ImGui::PushStyleColor(ImGuiCol_Text, l.colour);
      ImGui::TextWrapped("%s", l.text.c_str());
      ImGui::PopStyleColor();
    }
  }
  ImGui::End();
  if (!open) recapHeroId = 0;
}

// The combat log (L): scroll back through what happened to you (or the
// whole crew), newest at the bottom.
void ArenaView::drawCombatLog() {
  ImGui::SetNextWindowSize(ImVec2(520.0f, 300.0f), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos(ImVec2(SCREEN_W - 540.0f, SCREEN_H - 480.0f),
                          ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowBgAlpha(0.82f);
  if (!ImGui::Begin(Text::cstr(Text::Id::LogTitle), &combatLogOpen,
                    ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }
  ImGui::Checkbox(Text::cstr(Text::Id::LogOnlyMe), &logOnlyMe);
  ImGui::SameLine();
  ImGui::Checkbox(Text::cstr(Text::Id::LogHeals), &logHeals);
  ImGui::Separator();
  ImGui::BeginChild("lines", ImVec2(0, 0), false,
                    ImGuiWindowFlags_HorizontalScrollbar);
  // Stay at the bottom unless the reader has scrolled up.
  const bool follow = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f;
  const uint32_t me = localId();
  int drawn = 0;
  for (const ArenaClient::LogLine& l : arena->combatLog()) {
    if (logOnlyMe && l.heroId != me && l.otherId != me) continue;
    if (!logHeals && l.kind == ArenaClient::LOG_HEAL) continue;
    const int s = static_cast<int>(l.atMs / 1000.0f);
    std::string hero = "?";
    if (auto it = arena->players().find(l.heroId);
        it != arena->players().end()) {
      hero = characterName(it->second.state.characterId);
    }
    const ImVec4 colour =
        l.kind == ArenaClient::LOG_DOWN   ? ImVec4(1.0f, 0.4f, 0.35f, 1.0f)
        : l.kind == ArenaClient::LOG_HEAL ? ImVec4(0.55f, 0.94f, 0.67f, 1.0f)
        : l.heroId == me                  ? ImVec4(0.95f, 0.88f, 0.86f, 1.0f)
                                          : ImVec4(0.75f, 0.75f, 0.8f, 1.0f);
    ImGui::TextColored(colour, "%d:%02d  %-8s %s", s / 60, s % 60, hero.c_str(),
                       logLineText(l).c_str());
    drawn++;
  }
  if (drawn == 0) ImGui::TextDisabled("%s", Text::cstr(Text::Id::LogEmpty));
  if (follow) ImGui::SetScrollHereY(1.0f);
  ImGui::EndChild();
  ImGui::End();
}

void ArenaView::drawPrompts() {
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  MatchPhase phase = arena->phase();
  if (phase != MatchPhase::Round && phase != MatchPhase::BossFight) return;
  const MatchStatePacket& match = arena->match();
  const MatchPlayerState* me = arena->matchPlayer(localId());
  float px, py;
  localPosition(px, py);
  // The compact HUD fills the bottom middle: there the prompt goes under
  // the round panel at the top instead.
  bool compact = false;
  if (auto mine = arena->players().find(localId());
      mine != arena->players().end()) {
    const Arena::KitInfo* k = Arena::kitInfo(mine->second.state.characterId);
    compact = k && k->twelveSlot;
  }
  const float y = compact ? 80.0f : SCREEN_H - 176.0f;

  const char* prompt = nullptr;
  static char line[160];
  const bool pad = PadState::active;  // show the button they are holding
  ImU32 colour = IM_COL32(255, 235, 150, 255);
  const ImU32 todo = IM_COL32(255, 190, 110, 255);
  const ImU32 working = IM_COL32(150, 220, 255, 255);
  for (const auto& [id, objective] : prediction->getObjectives()) {
    bool inRange =
        Ground::dist(px, py, objective.x, objective.y) <= objective.radius;
    const ObjectiveState state = objective.state;
    const int done = objective.enemiesKilled, need = objective.enemiesRequired;
    if (state == ObjectiveState::Completed) continue;

    // Each objective says what it wants in its own words (Clarity): a
    // generic "start objective" left players stuck at camps, gates and frogs.
    switch (objective.type) {
      case ObjectiveType::CaptureOutpost:
        if (!inRange) break;
        std::snprintf(
            line, sizeof line, "%s",
            Text::fmt(Text::Id::PromptOutpost, {{"done", done}, {"need", need}})
                .c_str());
        prompt = line;
        colour = todo;
        continue;
      case ObjectiveType::SalvageMedpacks:
        if (!inRange) break;
        if (done >= need && state == ObjectiveState::InProgress) {
          prompt = Text::cstr(Text::Id::PromptMedPodOpen);
        } else {
          std::snprintf(line, sizeof line, "%s",
                        Text::fmt(Text::Id::PromptMedPodLocked,
                                  {{"done", done}, {"need", need}})
                            .c_str());
          prompt = line;
          colour = todo;
        }
        continue;
      case ObjectiveType::LittleJohn:
        if (!inRange) break;
        prompt = Text::cstr(Text::Id::PromptGate);
        continue;
      case ObjectiveType::SaveTheFrogs:
        if (state == ObjectiveState::ReadyToDeposit) {
          if (Ground::dist(px, py, objective.depositX, objective.depositY) <=
              objective.radius) {
            std::snprintf(line, sizeof line, "%s",
                          Text::fmt(Text::Id::PromptFrogRelease,
                                    {{"done", done}, {"need", need}})
                              .c_str());
            prompt = line;
          } else if (!prompt) {
            std::snprintf(line, sizeof line, "%s",
                          Text::fmt(Text::Id::PromptFrogCarry,
                                    {{"done", done}, {"need", need}})
                              .c_str());
            prompt = line;
            colour = todo;
          }
        } else if (inRange) {
          // progress is frogs saved, not the catch timer, so one line
          // covers both catching and idle.
          std::snprintf(line, sizeof line, "%s",
                        Text::fmt(Text::Id::PromptFrogCatch,
                                  {{"done", done}, {"need", need}})
                            .c_str());
          prompt = line;
        }
        continue;
      default:
        break;
    }

    bool scrapyard = objective.type == ObjectiveType::AlienScrapyard;
    bool probe = objective.type == ObjectiveType::RecoverProbe;
    bool turret = objective.type == ObjectiveType::DerelictTurret;
    if (state == ObjectiveState::Inactive && inRange) {
      int carried = me ? me->scrapCarried : 0;
      if (scrapyard) {
        std::snprintf(line, sizeof line, "%s",
                      Text::fmt(Text::Id::PromptSalvage,
                                {{"scrap", Arena::Tuning::SCRAP_BUNDLE}})
                          .c_str());
        prompt = line;
      } else if (turret && carried < Arena::Tuning::TURRET_REPAIR_SCRAP) {
        std::snprintf(line, sizeof line, "%s",
                      Text::fmt(Text::Id::PromptTurretShort,
                                {{"cost", Arena::Tuning::TURRET_REPAIR_SCRAP},
                                 {"carried", carried}})
                          .c_str());
        prompt = line;
        colour = todo;
      } else if (turret) {
        std::snprintf(line, sizeof line, "%s",
                      Text::fmt(Text::Id::PromptTurretRepair,
                                {{"cost", Arena::Tuning::TURRET_REPAIR_SCRAP},
                                 {"carried", carried}})
                          .c_str());
        prompt = line;
      } else if (probe) {
        prompt = Text::cstr(Text::Id::PromptProbeDig);
      } else {
        prompt = Text::cstr(Text::Id::PromptStartObjective);
      }
    } else if (state == ObjectiveState::InProgress && inRange) {
      prompt = Text::cstr(Text::Id::PromptWorking);
      colour = working;
    } else if (state == ObjectiveState::ReadyToDeposit && probe) {
      // Delivered by walking into the ship's ring.
      if (!prompt) {
        prompt = Text::cstr(Text::Id::PromptProbeCarry);
        colour = todo;
      }
    } else if (state == ObjectiveState::ReadyToDeposit) {
      float sx = px - objective.depositX, sy = py - objective.depositY;
      if (sx * sx + sy * sy <= objective.radius * objective.radius) {
        prompt = Text::cstr(Text::Id::PromptDropOff);
      } else if (!prompt) {
        prompt = Text::cstr(Text::Id::PromptCarryToDropOff);
        colour = todo;
      }
    }
  }
  // No scrap banking in an instance run (INSTANCE_0.md, "Off for now").
  if (!prompt && me && me->scrapCarried > 0 && arena->match().instance == 0) {
    // What you carry, and what it buys once banked.
    const MatchStatePacket& match = arena->match();
    int tier =
        std::min<int>(match.shipTier, Arena::Tuning::SHIP_TIER_COUNT - 1);
    bool heavy = me->scrapCarried >= Arena::Tuning::SCRAP_HEAVY_LOAD;
    if (tier + 1 < Arena::Tuning::SHIP_TIER_COUNT) {
      std::snprintf(
          line, sizeof line, "%s",
          Text::fmt(Text::Id::PromptScrapBank,
                    {{"scrap", static_cast<int>(me->scrapCarried)},
                     {"heavy", heavy ? Text::get(Text::Id::PromptScrapHeavy)
                                     : std::string()},
                     {"total",
                      static_cast<int>(match.scrapBanked + me->scrapCarried)},
                     {"cost", Arena::Tuning::SHIP_TIER_COST[tier + 1]}})
              .c_str());
    } else {
      std::snprintf(
          line, sizeof line, "%s",
          Text::fmt(Text::Id::PromptScrapPatch,
                    {{"scrap", static_cast<int>(me->scrapCarried)},
                     {"heavy", heavy ? Text::get(Text::Id::PromptScrapHeavy)
                                     : std::string()}})
              .c_str());
    }
    prompt = line;
    colour =
        heavy ? IM_COL32(255, 190, 110, 255) : IM_COL32(225, 220, 205, 230);
  }
  if (!prompt && me && me->coreGenus == 0) {
    int unslotted = 0;
    for (const auto& genusRow : me->inventory) {
      for (const auto& partRow : genusRow) {
        for (uint8_t n : partRow) unslotted += n;
      }
    }
    if (unslotted > 0 &&
        Ground::dist(px, py, match.shipX, match.shipY) <= shipSafeRadius()) {
      prompt = Text::cstr(Text::Id::PromptOpenSuit);
      colour = IM_COL32(150, 255, 190, 255);
    }
  }
  if (!prompt) return;
  // On a controller, name the pad buttons: Interact is X, the suit is Back.
  static char padLine[200];
  if (pad) prompt = padPrompt(prompt, padLine, sizeof padLine);
  text(dl, ImVec2(SCREEN_W * 0.5f, y), colour, 16.0f, prompt);
}

bool ArenaView::localAtFieldStation() const {
  if (!arena->hasMatch()) return false;
  const MatchStatePacket& match = arena->match();
  if (match.phase != static_cast<uint8_t>(Arena::MatchPhase::Intermission)) {
    return false;
  }
  const Player& local = prediction->getLocalPlayer();
  const float r = Arena::Tuning::FIELD_STATION_RADIUS;  // same as the server
  for (const FieldStationState& s : match.stations) {
    if (Ground::dist(local.x, local.y, s.x, s.y) <= r) return true;
  }
  return false;
}

bool ArenaView::localAtShip() const {
  if (!arena->hasMatch()) return true;
  const MatchStatePacket& match = arena->match();
  float px, py;
  // localPosition is not const; the predicted player is the same thing.
  const Player& local = prediction->getLocalPlayer();
  px = local.x;
  py = local.y;
  return Ground::dist(px, py, match.shipX, match.shipY) <= shipSafeRadius();
}

void ArenaView::drawCampPanel() {
  const MatchStatePacket& match = arena->match();
  const MatchPlayerState* me = arena->matchPlayer(localId());
  if (!me) return;
  const Player& local = prediction->getLocalPlayer();

  // Who shares this camp (the server uses the same radius).
  int allies = 0;
  for (const auto& [id, view] : arena->players()) {
    if (id == localId() || view.state.characterId == 0) continue;
    if (view.state.health <= 0.0f) continue;
    float dx = view.x - local.x, dy = view.y - local.y;
    float r = Arena::Tuning::CAMP_SHARE_RADIUS;
    if (dx * dx + dy * dy <= r * r) allies++;
  }

  ImGui::SetNextWindowPos(ImVec2(SCREEN_W * 0.5f, SCREEN_H * 0.30f),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(560.0f, 0.0f), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.88f);
  ImGui::Begin("Camp", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoSavedSettings);
  ImGui::SetWindowFontScale(1.5f);
  ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.4f, 1.0f), "%s",
                     Text::cstr(Text::Id::CampTitle));
  ImGui::SetWindowFontScale(1.0f);
  ImGui::Separator();
  if (allies > 0) {
    ImGui::TextUnformatted(Text::fmt(allies == 1 ? Text::Id::CampAlliesOne
                                                 : Text::Id::CampAlliesMany,
                                     {{"count", allies}})
                               .c_str());
  } else {
    ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.5f, 1.0f), "%s",
                       Text::cstr(Text::Id::CampAlone));
  }
  ImGui::BulletText(
      "%s",
      Text::fmt(
          Text::Id::CampHealed,
          {{"pct",
            Text::num(
                100.0f * std::min(1.0f, Arena::Tuning::CAMP_HEAL_FRACTION +
                                            Arena::Tuning::CAMP_HEAL_PER_ALLY *
                                                static_cast<float>(allies)),
                0)}})
          .c_str());
  // The suit: the ship, or a field station set up here (issue #45).
  ImGui::BulletText("%s", Text::cstr(Text::Id::CampSuitWhere));
  {
    const int cost = Arena::Tuning::FIELD_STATION_SCRAP;
    const bool canAfford = me->scrapCarried >= cost;
    char label[96];
    std::snprintf(label, sizeof(label), "%s",
                  Text::fmt(Text::Id::CampFieldStationButton,
                            {{"cost", cost},
                             {"carried", static_cast<int>(me->scrapCarried)}})
                      .c_str());
    ImGui::BeginDisabled(!canAfford);
    bool build = ImGui::Button(label, ImVec2(-1.0f, 30.0f));
    ImGui::EndDisabled();
    if (canAfford && ImGui::IsKeyPressed(ImGuiKey_V, false)) build = true;
    if (build) prediction->sendToServer(serialize(BuildFieldStationPacket()));
    if (canAfford) {
      ImGui::TextDisabled(
          "%s",
          Text::fmt(
              Text::Id::CampFieldStationHint,
              {{"metres",
                Text::num(Arena::Tuning::FIELD_STATION_RADIUS / 55.0f, 0)}})
              .c_str());
    } else {
      ImGui::TextColored(
          ImVec4(1.0f, 0.6f, 0.5f, 1.0f), "%s",
          Text::fmt(Text::Id::CampNotEnoughScrap, {{"cost", cost}}).c_str());
    }
  }
  if (me->scrapCarried > 0) {
    ImGui::BulletText("%s",
                      Text::fmt(Text::Id::CampScrapStays,
                                {{"scrap", static_cast<int>(me->scrapCarried)}})
                          .c_str());
  }
  int round = std::min<int>(match.round + 1, Arena::Tuning::ROUND_COUNT);
  if (match.round < Arena::Tuning::ROUND_COUNT &&
      Arena::Tuning::DAWN_AMBUSH_SIZE[round - 1] > 0) {
    ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s",
                       Text::cstr(Text::Id::CampAmbushWarning));
  } else if (match.round >= Arena::Tuning::ROUND_COUNT) {
    ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s",
                       Text::cstr(Text::Id::CampFinaleWarning));
  }
  ImGui::Spacing();
  const auto crew = matchReadiness(match);
  ImGui::TextUnformatted(
      Text::fmt(Text::Id::CampReadyCount,
                {{"ready", crew.ready}, {"crew", crew.participants}})
          .c_str());
  ImGui::TextUnformatted(Text::fmt(Text::Id::CampDawnIn,
                                   {{"time", formatTime(match.timeRemaining)}})
                             .c_str());
  ImGui::SameLine(400.0f);
  bool ready = me->ready != 0;
  if (ImGui::Button(Text::cstr(ready ? Text::Id::ReadyOn : Text::Id::ReadyOff),
                    ImVec2(140.0f, 28.0f))) {
    PlayerReadyPacket packet;
    packet.ready = ready ? 0 : 1;
    prediction->sendToServer(serialize(packet));
  }
  ImGui::End();
}

bool ArenaView::canUpgradeShip() const {
  if (!arena->hasMatch()) return false;
  const MatchStatePacket& match = arena->match();
  int tier = match.shipTier;
  return localAtShip() &&
         match.phase == static_cast<uint8_t>(Arena::MatchPhase::Intermission) &&
         tier + 1 < Arena::Tuning::SHIP_TIER_COUNT &&
         match.scrapBanked >= Arena::Tuning::SHIP_TIER_COST[tier + 1];
}

float ArenaView::shipSafeRadius() const {
  int tier = arena->hasMatch() ? arena->match().shipTier : 0;
  return Arena::Tuning::SHIP_TIER_SAFE_RADIUS[std::min<int>(
      tier, Arena::Tuning::SHIP_TIER_COUNT - 1)];
}

// ---------------------------------------------------------------------------
// The compact HUD (twelve-slot heroes), laid out after a human's Fellowship
// reference: everything gathered around the hero in the middle of the
// screen. Your effects left of you, your cast bar below them; the target to
// the right; the crew's health in a row above a tight two-row bar; the
// ultimate big on the bar's left, the passive on its right.
// ---------------------------------------------------------------------------
void ArenaView::drawCompactHud() {
  auto self = arena->players().find(localId());
  if (self == arena->players().end()) return;
  const PlayerState& state = self->second.state;
  const Arena::KitInfo* kit = Arena::kitInfo(state.characterId);
  if (!kit) return;
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const float cx = SCREEN_W * 0.5f;
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  const bool modern = prediction->modernControls();
  auto inside = [&](ImVec2 a, ImVec2 b) {
    return mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y;
  };
  auto tooltip = [&](const char* title, const char* key, const char* body,
                     float cooldownMs) {
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(320.0f);
    if (key && key[0]) {
      ImGui::TextColored(ImVec4(1.0f, 0.86f, 0.5f, 1.0f), "%s  [%s]", title,
                         key);
    } else {
      ImGui::TextColored(ImVec4(1.0f, 0.86f, 0.5f, 1.0f), "%s", title);
    }
    ImGui::TextUnformatted(body);
    if (cooldownMs > 0.0f) {
      ImGui::TextDisabled(
          "%s", Text::fmt(Text::Id::HudCooldown,
                          {{"seconds", Text::num(cooldownMs / 1000.0f, 1)}})
                    .c_str());
    }
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
  };

  // ---- The ability bar: two tight rows mirroring the keys ---------------
  const float tile = 30.0f, gap = 2.0f;
  const int cols = 6;
  const float barW = cols * tile + (cols - 1) * gap;
  const float barX = cx - barW * 0.5f;
  const float rowB = SCREEN_H - 14.0f - tile;
  const float rowT = rowB - tile - gap;
  static const int TOP[cols] = {5, 6, 7, 12, 13, 14};     // Shift+Q W E R D F
  static const int BOTTOM[cols] = {1, 2, 3, -1, 10, 11};  // Q W E (R) D F

  auto drawTile = [&](int slot, ImVec2 a, float size) {
    ImVec2 b(a.x + size, a.y + size);
    if (slot > 0 && slot == HeroTutorial::view().slot) {
      tutorialSpots.tile = true;
      tutorialSpots.tileMin = a;
      tutorialSpots.tileMax = b;
    }
    const Arena::AbilityInfo* ability =
        slot >= 0 ? Arena::slotAbility(*kit, slot) : nullptr;
    dl->AddRectFilled(a, b, IM_COL32(10, 11, 18, 235), 2.0f);
    if (!ability) {
      dl->AddRect(a, b, IM_COL32(60, 62, 75, 200), 2.0f);
      return;
    }
    const float remaining = state.cooldowns[slot] * 10.0f;
    // Valthor: the spell this button would cast now (0: none, or not one of
    // his spell buttons).
    int spell = 0;
    if (state.characterId == Arena::CharacterId::Valthor) {
      using namespace Arena::Tuning;
      using Slot = Arena::AbilitySlot;
      const Slot s = static_cast<Slot>(slot);
      spell = static_cast<int>(
          s == Slot::KitF     ? valthorSpell(state.kitMode)
          : s == Slot::KitD   ? valthorLastSpell(state.propX)
          : s == Slot::ShiftE ? valthorScheme(state.kitDetail)
          : s == Slot::ShiftF ? valthorContingency(state.kitDetail)
                              : ValthorSpell::None);
    }
    // MILES' F while breach cools down: the key runs ddos, which is ready.
    const char* swapIcon =
        state.characterId == Arena::CharacterId::Miles
            ? Arena::milesSlotIcon(slot, remaining, state.kitMode)
            : nullptr;
    if (Texture* icon = abilityIcon(swapIcon ? swapIcon : ability->icon)) {
      dl->AddImage((ImTextureID)(intptr_t)icon->getID(), a, b);
    } else {
      text(dl, ImVec2(a.x + size * 0.5f, a.y + size * 0.3f),
           IM_COL32(230, 230, 240, 255), 9.0f,
           spell > 0            ? Arena::valthorSpellText(spell).shortName
           : ability->shortName ? ability->shortName
                                : ability->name);
    }
    // Wade's buff-stack badge (top-right corner) on this slot, 0 for none;
    // the cooldown number below steps aside for it.
    int badgeStacks = 0;
    if (state.characterId == Arena::CharacterId::Wade &&
        (slot == 11 || slot == 7)) {
      badgeStacks = slot == 11 ? Arena::Tuning::wadeHudHeadStacks(state.propX)
                               : Arena::Tuning::wadeHudBodyStacks(state.propX);
    }
    // The global cooldown: a clock sweep over every spell that waits on it
    // (unless its own cooldown is longer and already shown).
    const float gcdLeft = state.gcd * Arena::GCD_STEP_MS;
    if (ability->onGcd && gcdLeft > 0.0f && remaining < gcdLeft) {
      const float f = std::min(1.0f, gcdLeft / self->second.gcdTotalMs);
      const ImVec2 c(a.x + size * 0.5f, a.y + size * 0.5f);
      const float r = size * 0.75f;  // past the corners; clipped to the tile
      const float start = -1.5708f;
      const float sweep = 6.28318f * f;
      dl->PushClipRect(a, b, true);
      const int pieces = 4;  // each under a quarter turn, so each is convex
      for (int k = 0; k < pieces; k++) {
        float t0 = start + sweep * k / pieces;
        float t1 = start + sweep * (k + 1) / pieces;
        dl->PathLineTo(c);
        dl->PathArcTo(c, r, t0, t1, 12);
        dl->PathFillConvex(IM_COL32(0, 0, 0, 150));
      }
      dl->PopClipRect();
    }
    if (swapIcon) {
      // No shade: what the key runs is ready. Breach's clock goes small in
      // the corner, so the icon stays readable.
      char secs[8];
      std::snprintf(secs, sizeof(secs), "%.0f", std::ceil(remaining / 1000.0f));
      const ImVec2 ss =
          ImGui::GetFont()->CalcTextSizeA(11.0f, 100.0f, 0.0f, secs);
      dl->AddRectFilled(ImVec2(b.x - ss.x - 4.0f, a.y),
                        ImVec2(b.x, a.y + 12.0f), IM_COL32(6, 7, 12, 210),
                        2.0f);
      text(dl, ImVec2(b.x - ss.x - 2.0f, a.y), IM_COL32(200, 205, 220, 255),
           11.0f, secs, false);
    } else if (remaining > 0.0f && ability->cooldownMs > 0.0f) {
      float fraction = std::min(1.0f, remaining / ability->cooldownMs);
      dl->AddRectFilled(a, ImVec2(b.x, a.y + size * fraction),
                        IM_COL32(0, 0, 0, 165), 2.0f);
      char secs[8];
      if (remaining >= 9950.0f) {
        std::snprintf(secs, sizeof(secs), "%.0f", remaining / 1000.0f);
      } else {
        std::snprintf(secs, sizeof(secs), "%.1f", remaining / 1000.0f);
      }
      const float secsSize = size > 40.0f ? 16.0f : 12.0f;
      if (badgeStacks > 0) {
        // Under the badge, right-aligned: clear of the badge above and the
        // key label at the bottom-left.
        const ImVec2 ss =
            ImGui::GetFont()->CalcTextSizeA(secsSize, 100.0f, 0.0f, secs);
        text(dl, ImVec2(b.x - ss.x * 0.5f - 2.0f, a.y + 14.0f),
             IM_COL32(255, 255, 255, 255), secsSize, secs);
      } else {
        text(dl, ImVec2(a.x + size * 0.5f, a.y + size * 0.5f - 7.0f),
             IM_COL32(255, 255, 255, 255), secsSize, secs);
      }
    }
    const char* key = slotKey(slot, modern, state.characterId);
    if (key && key[0]) {
      ImVec2 ks = ImGui::GetFont()->CalcTextSizeA(9.0f, 100.0f, 0.0f, key);
      dl->AddRectFilled(ImVec2(a.x, b.y - 11.0f),
                        ImVec2(a.x + ks.x + 4.0f, b.y), IM_COL32(6, 7, 12, 210),
                        2.0f);
      text(dl, ImVec2(a.x + 2.0f, b.y - 11.0f), IM_COL32(235, 235, 245, 255),
           9.0f, key, false);
    }
    if (state.characterId == Arena::CharacterId::Volgore && slot == 6) {
      char charges[4];
      std::snprintf(charges, sizeof(charges), "%d",
                    static_cast<int>(state.propX + 0.5f));
      text(dl, ImVec2(b.x - 5.0f, a.y), IM_COL32(255, 255, 255, 255), 11.0f,
           charges);
    }
    // Wade: Power Shot (F) and Liver Shot (Shift+E) light up while a proc
    // for them waits, and each shows its buff stacks (head on the Power
    // Shot, body on the Liver Shot) until the corner.
    bool procLit = false;
    if (state.characterId == Arena::CharacterId::Wade &&
        (slot == 11 || slot == 7)) {
      using namespace Arena::Tuning;
      const int procs = wadeHudProcs(state.propX);
      const int stacks = badgeStacks;
      procLit =
          (procs &
           (slot == 11 ? (WADE_PROC_POWER_HARD | WADE_PROC_POWER_FREE)
                       : (WADE_PROC_LIVER_HARD | WADE_PROC_LIVER_HALF))) != 0;
      if (procLit) {
        dl->AddRectFilled(a, b, IM_COL32(255, 200, 60, 60), 2.0f);
        dl->AddRect(ImVec2(a.x - 1.0f, a.y - 1.0f),
                    ImVec2(b.x + 1.0f, b.y + 1.0f), IM_COL32(255, 215, 80, 255),
                    2.0f, 0, 2.5f);
      }
      if (stacks > 0) {
        char count[8];
        std::snprintf(count, sizeof(count), "x%d", stacks);
        const ImVec2 ts =
            ImGui::GetFont()->CalcTextSizeA(11.0f, 100.0f, 0.0f, count);
        dl->AddRectFilled(ImVec2(b.x - ts.x - 5.0f, a.y),
                          ImVec2(b.x, a.y + 13.0f), IM_COL32(40, 30, 6, 235),
                          2.0f);
        text(dl, ImVec2(b.x - ts.x - 3.0f, a.y), IM_COL32(255, 225, 120, 255),
             11.0f, count, false);
      }
    }
    dl->AddRect(a, b,
                state.chargeSlot == slot || spell > 0
                    ? IM_COL32(255, 210, 90, 255)
                : procLit ? IM_COL32(255, 215, 80, 255)
                          : IM_COL32(70, 72, 88, 255),
                2.0f, 0, 1.0f);
    if (inside(a, b)) {
      if (spell > 0) {
        const auto made = Arena::valthorSpellText(spell);
        tooltip((std::string(ability->name) + ": " + made.name).c_str(), key,
                made.description, ability->cooldownMs);
      } else {
        tooltip(ability->name, key, ability->description, ability->cooldownMs);
      }
    }
  };
  for (int i = 0; i < cols; i++) {
    const float x = barX + i * (tile + gap);
    drawTile(TOP[i], ImVec2(x, rowT), tile);
    drawTile(BOTTOM[i], ImVec2(x, rowB), tile);
  }
  // The ultimate, big, on the bar's left.
  const float big = 48.0f;
  const float bigY = rowT + (2.0f * tile + gap - big) * 0.5f;
  const ImVec2 ultA(barX - 8.0f - big, bigY);
  drawTile(static_cast<int>(Arena::AbilitySlot::Ultimate), ultA, big);
  // The passive on its right.
  {
    ImVec2 a(barX + barW + 8.0f, bigY), b(a.x + big, a.y + big);
    dl->AddRectFilled(a, b, IM_COL32(10, 11, 18, 235), 2.0f);
    if (Texture* icon = abilityIcon(kit->passiveIcon)) {
      dl->AddImage((ImTextureID)(intptr_t)icon->getID(), a, b);
    }
    dl->AddRect(a, b, IM_COL32(110, 95, 60, 255), 2.0f, 0, 1.0f);
    if (inside(a, b)) {
      tooltip(kit->passiveName, Text::cstr(Text::Id::HudPassiveKey),
              kit->passiveDescription, 0.0f);
    }
  }

  // ---- Party frames: the crew's health in a row above the bar ------------
  {
    const uint32_t me = localId();
    std::vector<uint32_t> crew;
    for (const auto& [id, view] : arena->players()) {
      if (view.state.characterId != 0) crew.push_back(id);
    }
    std::sort(crew.begin(), crew.end(), [me](uint32_t a, uint32_t b) {
      if ((a == me) != (b == me)) return a == me;
      return a < b;
    });
    if (crew.size() > static_cast<size_t>(MATCH_MAX_PLAYERS)) {
      crew.resize(MATCH_MAX_PLAYERS);
    }
    const float fw = 78.0f, fh = 26.0f, fgap = 2.0f;
    const float total = crew.size() * fw + (crew.size() - 1) * fgap;
    const float fx0 = cx - total * 0.5f;
    const float fy = rowT - 22.0f - fh;
    // A borderless window over the frames, so clicking one selects that
    // ally (as the old frames down the left did).
    ImGui::SetNextWindowPos(ImVec2(fx0 - 2.0f, fy - 2.0f));
    ImGui::SetNextWindowSize(ImVec2(total + 4.0f, fh + 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin(
        "##compactparty", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoFocusOnAppearing |
            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoScrollWithMouse);
    const ClientPrediction::Selection& sel = prediction->selected();
    for (size_t i = 0; i < crew.size(); i++) {
      const uint32_t id = crew[i];
      const PlayerState& ps = arena->players().at(id).state;
      const Arena::KitInfo* pk = Arena::kitInfo(ps.characterId);
      const bool dead =
          ps.health <= 0.0f || (ps.flags & PlayerFlags::Dead) != 0;
      ImVec2 a(fx0 + i * (fw + fgap), fy), b(a.x + fw, a.y + fh);
      ImGui::SetCursorScreenPos(a);
      ImGui::PushID(static_cast<int>(id));
      if (ImGui::InvisibleButton("frame", ImVec2(fw, fh))) {
        EventBus::instance().publish(AllyFrameClickedEvent{id});
        // A dead crewmate's frame opens their death recap (again: shuts it).
        if (dead) recapHeroId = recapHeroId == id ? 0 : id;
      }
      if (ImGui::IsItemHovered()) {
        prediction->noteFrameHover(id);
        if (dead) ImGui::SetTooltip("%s", Text::cstr(Text::Id::RecapOpenHint));
      }
      ImGui::PopID();
      const Rgb role =
          pk ? archetypeRgb(Arena::shownRole(*pk, ps.resource))
             : Rgb{0.6f, 0.6f, 0.6f};
      float fraction =
          std::clamp(ps.health / std::max(1.0f, ps.maxHealth), 0.0f, 1.0f);
      ImU32 fill = dead ? IM_COL32(70, 70, 76, 255) : rgba(role, 0.9f);
      // Volgore in the red: the frame is his red bar, filling back up.
      if (ps.characterId == Arena::CharacterId::Volgore && ps.kitY > 0.0f) {
        fraction = ps.kitX;
        fill = IM_COL32(220, 25, 30, 255);
      }
      dl->AddRectFilled(a, b, IM_COL32(12, 13, 20, 235));
      if (dead ||
          (ps.characterId == Arena::CharacterId::Volgore && ps.kitY > 0.0f)) {
        dl->AddRectFilled(a, ImVec2(a.x + fw * fraction, b.y), fill);
      } else {
        healthBar(dl, a, fw, b.y - a.y, ps.health, ps.maxHealth, ps.shield,
                  fill, IM_COL32(12, 13, 20, 235));
      }
      text(dl, ImVec2(a.x + 3.0f, a.y + 1.0f), IM_COL32(255, 255, 255, 255),
           10.0f, pk ? pk->name : "?", false);
      char hp[16];
      std::snprintf(hp, sizeof(hp), "%.0f", std::max(0.0f, ps.health));
      ImVec2 hs = ImGui::GetFont()->CalcTextSizeA(10.0f, 100.0f, 0.0f, hp);
      text(dl, ImVec2(b.x - hs.x - 3.0f, b.y - 12.0f),
           IM_COL32(255, 255, 255, 230), 10.0f, hp, false);
      const bool selected = !sel.isEnemy && sel.id == id;
      dl->AddRect(a, b,
                  selected ? IM_COL32(110, 255, 160, 255)
                           : (id == me ? IM_COL32(235, 235, 245, 255)
                                       : IM_COL32(40, 42, 55, 255)),
                  0.0f, 0, selected ? 2.0f : 1.0f);
      // Their effects, small, along the frame's top edge.
      if (effects) {
        const auto& fx = effects->getEffects(id, false);
        for (size_t k = 0; k < fx.size() && k < 6; k++) {
          effectFx.drawEffect(dl, ImVec2(a.x + 6.0f + k * 13.0f, a.y - 8.0f),
                              12.0f, fx[k], -1.0f);
        }
      }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
  }

  // ---- Your effects: large, left of the hero -----------------------------
  if (effects) {
    const auto& fx = effects->getEffects(localId(), false);
    const float icon = 34.0f, igap = 3.0f;
    const float right = cx - 162.0f, y0 = SCREEN_H * 0.60f;
    const auto spotOf = [&](size_t n) {
      const int row = static_cast<int>(n) / 5, col = static_cast<int>(n) % 5;
      return ImVec2(right - icon * 0.5f - col * (icon + igap),
                    y0 + icon * 0.5f + row * (icon + igap + 10.0f));
    };
    // Volgore's ultimate is a buff on him like any other: first in the row.
    size_t before = 0;
    if (float ms = volgoreUltMs(state); ms > 0.0f) {
      const ImVec2 c = spotOf(before++);
      effectFx.drawAbility(dl, c, icon, EffectVisuals::INTO_THE_RED_ICON,
                           ms / Arena::Tuning::VOLGORE_INTO_RED_MS);
      char secs[8];
      std::snprintf(secs, sizeof(secs), "%.0f", std::ceil(ms / 1000.0f));
      text(dl, ImVec2(c.x, c.y + icon * 0.5f + 1.0f),
           IM_COL32(235, 235, 245, 255), 10.0f, secs);
    }
    for (size_t k = 0; k < fx.size() && k + before < 10; k++) {
      const ImVec2 c = spotOf(k + before);
      float base = EffectRegistry::get(fx[k].type).baseDuration;
      float left = base > 0.0f && fx[k].remainingDuration > 0.0f
                       ? std::min(1.0f, fx[k].remainingDuration / base)
                       : -1.0f;
      effectFx.drawEffect(dl, c, icon, fx[k], left);
      if (fx[k].remainingDuration > 0.0f) {
        char secs[8];
        std::snprintf(secs, sizeof(secs), "%.0f",
                      std::ceil(fx[k].remainingDuration / 1000.0f));
        text(dl, ImVec2(c.x, c.y + icon * 0.5f + 1.0f),
             IM_COL32(235, 235, 245, 255), 10.0f, secs);
      }
    }
  }

  // ---- Your frame: left of the hero, your cast as a strip under it --------
  // (The reference's gold "player" bar; the target mirrors it on the right.)
  const float frameW = 108.0f, frameH = 22.0f;
  const float frameY = SCREEN_H * 0.705f;
  {
    ImVec2 a(cx - 162.0f - frameW, frameY);
    float fraction =
        std::clamp(state.health / std::max(1.0f, state.maxHealth), 0.0f, 1.0f);
    ImU32 fill =
        rgba(archetypeRgb(Arena::shownRole(*kit, state.resource)), 0.95f);
    const bool red =
        state.characterId == Arena::CharacterId::Volgore && state.kitY > 0.0f;
    if (red) {
      fraction = state.kitX;
      fill = IM_COL32(220, 25, 30, 255);
    }
    if (red) {
      bar(dl, a, frameW, frameH, fraction, fill, IM_COL32(18, 18, 26, 235));
    } else {
      healthBar(dl, a, frameW, frameH, state.health, state.maxHealth,
                state.shield, fill, IM_COL32(18, 18, 26, 235));
    }
    dl->AddRect(a, ImVec2(a.x + frameW, a.y + frameH),
                IM_COL32(235, 235, 245, 200), 2.0f);
    // Volgore's Fury: a resource bar right under his health.
    float under = frameH;
    if (state.characterId == Arena::CharacterId::Volgore) {
      const int fury = state.kitMode & 0x7F;
      const float furyH = 9.0f;
      ImVec2 f0(a.x, a.y + frameH + 3.0f);
      bar(dl, f0, frameW, furyH,
          fury / static_cast<float>(Arena::Tuning::VOLGORE_FURY_MAX),
          fury >= 40 ? IM_COL32(255, 120, 40, 255) : IM_COL32(190, 80, 40, 255),
          IM_COL32(18, 12, 10, 235));
      // The Reaver's Cleave threshold.
      const float tick =
          f0.x + frameW * 40.0f / Arena::Tuning::VOLGORE_FURY_MAX;
      dl->AddLine(ImVec2(tick, f0.y), ImVec2(tick, f0.y + furyH),
                  IM_COL32(255, 230, 200, 200), 1.0f);
      char furyText[8];
      std::snprintf(furyText, sizeof(furyText), "%d", fury);
      text(dl, ImVec2(f0.x + frameW * 0.5f, f0.y - 2.0f),
           IM_COL32(255, 240, 225, 255), 9.0f, furyText);
      under += 3.0f + furyH;
    }
    // Zephyr (ZEPHYR_KIT.md): mana (his breath) under his health, his Static
    // as four pips on it, and the crew's Tailwind beside it.
    if (state.characterId == Arena::CharacterId::Zephyr) {
      using namespace Arena::Tuning;
      const float manaH = 9.0f;
      ImVec2 m0(a.x, a.y + frameH + 3.0f);
      const bool frontUp = (state.kitMode & ZEPHYR_FRONT_BIT) != 0;
      bar(dl, m0, frameW, manaH,
          static_cast<float>(state.resource) / ZEPHYR_MANA_MAX,
          frontUp ? IM_COL32(150, 210, 255, 255) : IM_COL32(70, 140, 255, 255),
          IM_COL32(10, 14, 26, 235));
      char manaText[8];
      std::snprintf(manaText, sizeof(manaText), "%d", state.resource);
      text(dl, ImVec2(m0.x + frameW * 0.5f, m0.y - 2.0f),
           IM_COL32(230, 240, 255, 255), 9.0f, manaText);
      under += 3.0f + manaH;
      // Static: four pips; at four they glow (Thunderbolt is ready).
      const int st = state.kitMode & ZEPHYR_STATIC_MASK;
      const float pip = 12.0f, gap = 4.0f;
      ImVec2 p0(a.x, a.y + under + 3.0f);
      for (int i = 0; i < ZEPHYR_STATIC_MAX; i++) {
        ImVec2 q(p0.x + i * (pip + gap), p0.y);
        const bool lit = i < st;
        dl->AddRectFilled(
            q, ImVec2(q.x + pip, q.y + 6.0f),
            lit ? (st >= ZEPHYR_STATIC_MAX ? IM_COL32(200, 240, 255, 255)
                                           : IM_COL32(110, 200, 255, 255))
                : IM_COL32(25, 32, 48, 220),
            1.5f);
      }
      const int tailwind =
          (state.kitMode & ZEPHYR_TAILWIND_MASK) >> ZEPHYR_TAILWIND_SHIFT;
      if (tailwind > 0) {
        char tw[24];
        std::snprintf(tw, sizeof(tw), "Tailwind %d", tailwind);
        text(dl,
             ImVec2(p0.x + ZEPHYR_STATIC_MAX * (pip + gap) + 2.0f, p0.y - 3.0f),
             IM_COL32(170, 235, 255, 255), 9.0f, tw, false);
      }
      under += 3.0f + 6.0f;
    }
    // Isaac (ISAAC_KIT.md): mana under his health, Devotion as five pips
    // (full: Benediction is instant), and the Light in his lantern.
    if (state.characterId == Arena::CharacterId::Isaac) {
      using namespace Arena::Tuning;
      const float manaH = 9.0f;
      ImVec2 m0(a.x, a.y + under + 3.0f);
      const bool dawn = (state.kitMode & ISAAC_DAWN_BIT) != 0;
      bar(dl, m0, frameW, manaH,
          static_cast<float>(state.resource) / ISAAC_MANA_MAX,
          IM_COL32(70, 140, 255, 255), IM_COL32(10, 14, 26, 235));
      char manaText[8];
      std::snprintf(manaText, sizeof(manaText), "%d", state.resource);
      text(dl, ImVec2(m0.x + frameW * 0.5f, m0.y - 2.0f),
           IM_COL32(230, 240, 255, 255), 9.0f, manaText);
      under += 3.0f + manaH;
      const float devotion = state.propY;
      const float pip = 12.0f, gap = 4.0f;
      ImVec2 p0(a.x, a.y + under + 3.0f);
      const int pips = static_cast<int>(ISAAC_DEVOTION_MAX);
      for (int i = 0; i < pips; i++) {
        ImVec2 q(p0.x + i * (pip + gap), p0.y);
        const float fill =
            std::clamp(devotion - static_cast<float>(i), 0.0f, 1.0f);
        dl->AddRectFilled(q, ImVec2(q.x + pip, q.y + 6.0f),
                          IM_COL32(25, 22, 18, 220), 1.5f);
        if (fill > 0.0f) {
          dl->AddRectFilled(q, ImVec2(q.x + pip * fill, q.y + 6.0f),
                            devotion >= ISAAC_DEVOTION_MAX || dawn
                                ? IM_COL32(255, 240, 190, 255)
                                : IM_COL32(255, 190, 80, 255),
                            1.5f);
        }
      }
      char lightText[72];
      std::snprintf(
          lightText, sizeof(lightText), "Hallowing x%d   Light %d%s%s%s",
          (state.kitMode & ISAAC_HALLOW_MASK) >> ISAAC_HALLOW_SHIFT,
          static_cast<int>(state.propX),
          (state.kitMode & ISAAC_STORED_SANCTUARY_BIT) ? " +Sanctuary" : "",
          (state.kitMode & ISAAC_STORED_LAST_LIGHT_BIT) ? " +Last Light" : "",
          (state.kitMode & ISAAC_STORED_CLEANSE_BIT) ? " +Cleanse" : "");
      text(dl, ImVec2(p0.x + pips * (pip + gap) + 2.0f, p0.y - 3.0f),
           IM_COL32(255, 215, 130, 255), 9.0f, lightText, false);
      under += 3.0f + 6.0f;
    }
    // Judas (docs/design/JUDAS_DOSSIER.md): Mastery stacks in gold, then the
    // Passing Cut charges in red. The draw bar is over his head
    // (ArenaCrewHud), where the eyes are.
    if (state.characterId == Arena::CharacterId::Judas) {
      const float pip = 14.0f, gap = 4.0f, h = 7.0f;
      const ImVec2 p0(a.x, a.y + frameH + 4.0f);
      float x = p0.x;
      const auto pips = [&](int have, int most, ImU32 lit) {
        for (int i = 0; i < most; i++, x += pip + gap) {
          dl->AddRectFilled(ImVec2(x, p0.y), ImVec2(x + pip, p0.y + h),
                            i < have ? lit : IM_COL32(25, 20, 22, 225), 1.5f);
        }
      };
      pips(state.resource, Config::Judas::MASTERY_MAX,
           IM_COL32(255, 200, 80, 255));
      x += 10.0f;
      pips(static_cast<int>(state.propY), Config::Judas::PASSING_CHARGES,
           IM_COL32(225, 60, 60, 255));
      under += 4.0f + h;
    }
    // Wade (docs/design/wade-kit.md): gas under his health, the momentum
    // as a tug-of-war bar (back foot left, on top right), and the round,
    // how tired he is and the corner's call beside it. On the stool, the
    // three calls to take with Q, W or E, over his head.
    if (state.characterId == Arena::CharacterId::Wade) {
      using namespace Arena::Tuning;
      const float gasH = 9.0f;
      ImVec2 g0(a.x, a.y + frameH + 3.0f);
      bar(dl, g0, frameW, gasH, state.resource / 100.0f,
          state.resource >= 25 ? IM_COL32(240, 200, 90, 255)
                               : IM_COL32(200, 110, 60, 255),
          IM_COL32(22, 18, 10, 235));
      char gasText[8];
      std::snprintf(gasText, sizeof(gasText), "%d", state.resource);
      text(dl, ImVec2(g0.x + frameW * 0.5f, g0.y - 2.0f),
           IM_COL32(255, 245, 220, 255), 9.0f, gasText);
      under += 3.0f + gasH;
      // Momentum: from the middle out, red to the back foot, gold on top.
      const float m = Arena::Tuning::wadeMomentum(state.kitMeter);
      const float mH = 7.0f;
      ImVec2 m0(a.x, a.y + under + 3.0f);
      dl->AddRectFilled(m0, ImVec2(m0.x + frameW, m0.y + mH),
                        IM_COL32(18, 14, 16, 235), 1.5f);
      const float mid = m0.x + frameW * 0.5f;
      const float end = mid + frameW * 0.5f * (m / 100.0f);
      const bool top = m >= 40.0f, back = m <= -40.0f;
      dl->AddRectFilled(ImVec2(std::min(mid, end), m0.y),
                        ImVec2(std::max(mid, end), m0.y + mH),
                        top         ? IM_COL32(255, 214, 90, 255)
                        : back      ? IM_COL32(220, 70, 60, 255)
                        : m >= 0.0f ? IM_COL32(200, 170, 110, 255)
                                    : IM_COL32(170, 100, 90, 255),
                        1.5f);
      for (float t : {-0.4f, 0.4f}) {
        const float x = mid + frameW * 0.5f * t;
        dl->AddLine(ImVec2(x, m0.y), ImVec2(x, m0.y + mH),
                    IM_COL32(255, 240, 220, 170), 1.0f);
      }
      dl->AddLine(ImVec2(mid, m0.y - 1.0f), ImVec2(mid, m0.y + mH + 1.0f),
                  IM_COL32(255, 255, 255, 220), 1.0f);
      under += 3.0f + mH;
      // The round, how tired, and what he is.
      std::string line = Text::fmt(Text::Id::HudWadeRound,
                                   {{"round", static_cast<int>(state.kitY)}});
      const int tired = static_cast<int>(std::lround(state.kitX * 100.0f));
      if (tired > 0) {
        line += "  " + Text::fmt(Text::Id::HudWadeTired, {{"percent", tired}});
      }
      const uint8_t mode = state.kitMode;
      if (mode & WADE_FINAL_BIT) {
        line += std::string("  ") + Text::cstr(Text::Id::HudWadeFinal);
      } else if (mode & WADE_SPENT_BIT) {
        line += std::string("  ") + Text::cstr(Text::Id::HudWadeSpent);
      } else if (top) {
        line += std::string("  ") + Text::cstr(Text::Id::HudWadeOnTop);
      } else if (back) {
        line += std::string("  ") + Text::cstr(Text::Id::HudWadeBackFoot);
      }
      if (mode & WADE_COUNTER_BIT) {
        line += std::string("  ") + Text::cstr(Text::Id::HudWadeCounter);
      }
      if (mode & WADE_CLINCH_BIT) {
        line += std::string("  ") + Text::cstr(Text::Id::HudWadeClinch);
      }
      text(dl, ImVec2(a.x, a.y + under + 2.0f),
           top    ? IM_COL32(255, 220, 120, 255)
           : back ? IM_COL32(255, 140, 120, 255)
                  : IM_COL32(235, 225, 210, 255),
           10.0f, line.c_str(), false);
      under += 2.0f + 11.0f;
      // The call he took for this round, and how much of it has landed.
      const WadeCall taken = wadeCall(state.propX);
      if (taken != WadeCall::None && !(mode & WADE_SITTING_BIT)) {
        // The calls' lengths, by Arena::Tuning::WadeCall.
        static const int LENGTHS[] = {0, 3, 3, 3, 3, 2, 3, 3};
        static_assert(sizeof(LENGTHS) / sizeof(LENGTHS[0]) ==
                          static_cast<size_t>(WadeCall::Count),
                      "one length per call");
        const int idx = static_cast<int>(taken);
        const std::string callName = Text::cstr(static_cast<Text::Id>(
            static_cast<int>(Text::Id::HudWadeCall1) + idx - 1));
        const std::string callLine =
            Text::fmt(Text::Id::HudWadeCallNow,
                      {{"call", callName},
                       {"landed", static_cast<int>(state.propY)},
                       {"total", LENGTHS[idx]}});
        text(dl, ImVec2(a.x, a.y + under + 2.0f), IM_COL32(170, 220, 255, 255),
             10.0f, callLine.c_str(), false);
        under += 2.0f + 11.0f;
      }
      if (mode & WADE_SITTING_BIT) {
        // The corner talks: three calls over his head.
        static const char* KEYS[3] = {"Q", "W", "E"};
        const float px = cx, py = SCREEN_H * 0.30f;
        const float boxW = 300.0f, boxH = 18.0f + 3 * 18.0f + 14.0f;
        ImVec2 b0(px - boxW * 0.5f, py), b1(px + boxW * 0.5f, py + boxH);
        dl->AddRectFilled(b0, b1, IM_COL32(12, 10, 14, 225), 5.0f);
        dl->AddRect(b0, b1, IM_COL32(255, 220, 140, 220), 5.0f);
        text(dl, ImVec2(px, py + 4.0f), IM_COL32(255, 230, 170, 255), 13.0f,
             Text::cstr(Text::Id::HudWadeCorner));
        const int pick = wadeTaken(state.propX);
        for (int i = 0; i < 3; i++) {
          const int idx = static_cast<int>(wadeOffered(state.propX, i));
          if (idx <= 0) continue;
          const std::string callName = Text::cstr(static_cast<Text::Id>(
              static_cast<int>(Text::Id::HudWadeCall1) + idx - 1));
          const std::string opt =
              Text::fmt(Text::Id::HudWadeCallOption,
                        {{"key", KEYS[i]}, {"call", callName}});
          text(dl, ImVec2(b0.x + 16.0f, py + 22.0f + i * 18.0f),
               pick == i + 1 ? IM_COL32(255, 220, 110, 255)
                             : IM_COL32(230, 230, 240, 255),
               13.0f, opt.c_str(), false);
        }
        // The stool's ticks left.
        const int left = static_cast<int>(state.propY);
        for (int i = 0; i < 8; i++) {
          ImVec2 q(b0.x + 16.0f + i * 14.0f, b1.y - 10.0f);
          dl->AddRectFilled(q, ImVec2(q.x + 10.0f, q.y + 5.0f),
                            i < left ? IM_COL32(120, 220, 255, 255)
                                     : IM_COL32(40, 40, 50, 220),
                            1.5f);
        }
      }
    }
    // MILES (docs/design/miles-kit.md): Flow State toward its last step, and
    // Lock In's or restore's clock beside it.
    if (state.characterId == Arena::CharacterId::Miles) {
      namespace M = Config::Miles;
      const int streak = state.resource;
      const int step = std::min(M::FLOW_STEPS, streak / M::FLOW_STEP);
      const float barH = 9.0f;
      ImVec2 f0(a.x, a.y + under + 3.0f);
      bar(dl, f0, frameW, barH,
          std::min(1.0f,
                   static_cast<float>(streak) / (M::FLOW_STEP * M::FLOW_STEPS)),
          step == M::FLOW_STEPS ? IM_COL32(255, 206, 92, 255)
                                : IM_COL32(92, 214, 186, 255),
          IM_COL32(10, 18, 20, 235));
      for (int i = 1; i < M::FLOW_STEPS; i++) {
        const float x = f0.x + frameW * i / M::FLOW_STEPS;
        dl->AddLine(ImVec2(x, f0.y), ImVec2(x, f0.y + barH),
                    IM_COL32(0, 0, 0, 150), 1.0f);
      }
      const std::string flow = Text::fmt(
          Text::Id::HudMilesFlow,
          {{"keys", streak},
           {"percent",
            static_cast<int>(std::lround(step * M::FLOW_PER_STEP * 100.0f))}});
      text(dl, ImVec2(f0.x + frameW * 0.5f, f0.y - 2.0f),
           IM_COL32(240, 255, 250, 255), 9.0f, flow.c_str());
      under += 3.0f + barH;
      const bool lockIn = state.kitX > 0.0f;
      const std::string line =
          lockIn ? Text::fmt(Text::Id::HudMilesLockIn,
                             {{"seconds", Text::num(state.kitX / 1000.0f, 1)}})
          : state.kitY > 0.0f
              ? Text::fmt(Text::Id::HudMilesRestoreWait,
                          {{"seconds",
                            static_cast<int>(std::ceil(state.kitY / 1000.0f))}})
              : std::string(Text::cstr(Text::Id::HudMilesRestoreReady));
      text(dl, ImVec2(a.x, a.y + under + 2.0f),
           lockIn ? IM_COL32(255, 206, 92, 255) : IM_COL32(200, 225, 220, 255),
           10.0f, line.c_str(), false);
      under += 2.0f + 11.0f;
    }
    // Valthor (valthor-kit.md): the ritual he is performing and how far it
    // has grown.
    if (state.characterId == Arena::CharacterId::Valthor) {
      const auto ritual = Arena::Tuning::valthorRitual(state.kitDetail);
      if (ritual != Arena::Tuning::ValthorSpell::None) {
        const float size = state.resource / 255.0f;
        ImVec2 r0(a.x, a.y + under + 3.0f);
        bar(dl, r0, frameW, 9.0f, size,
            state.resource == 255 ? IM_COL32(255, 206, 92, 255)
                                  : IM_COL32(112, 146, 235, 255),
            IM_COL32(10, 12, 24, 235));
        text(dl, ImVec2(r0.x + frameW * 0.5f, r0.y - 2.0f),
             IM_COL32(240, 244, 255, 255), 9.0f,
             Arena::valthorSpellText(static_cast<int>(ritual)).name);
        under += 12.0f;
      }
    }
    // Mina (MINA_KIT.md): her ball's Heat as ten pips, and where it is.
    if (state.characterId == Arena::CharacterId::Mina) {
      using namespace Arena::Tuning;
      const int heat = minaHeat(state.resource);
      const float pip = 7.0f, gap = 2.0f;
      ImVec2 p0(a.x, a.y + under + 3.0f);
      for (int i = 0; i < MINA_HEAT_MAX; i++) {
        ImVec2 q(p0.x + i * (pip + gap) + (i >= 5 ? 3.0f : 0.0f), p0.y);
        dl->AddRectFilled(q, ImVec2(q.x + pip, q.y + 6.0f),
                          IM_COL32(25, 18, 14, 220), 1.5f);
        if (i < heat) {
          dl->AddRectFilled(q, ImVec2(q.x + pip, q.y + 6.0f),
                            heat >= MINA_HEAT_MAX ? IM_COL32(255, 230, 160, 255)
                                                  : IM_COL32(255, 110, 40, 255),
                            1.5f);
        }
      }
      const uint8_t ball = state.kitMode & MINA_BALL_MASK;
      const char* where = (state.kitMode & MINA_PERFECT_BIT) ? "KICK NOW"
                          : ball == MINA_BALL_FEET           ? "at your feet"
                          : ball == MINA_BALL_FLYING         ? "bouncing"
                          : ball == MINA_BALL_RETURNING      ? "coming back"
                          : ball == MINA_BALL_STUCK          ? "stuck on"
                          : ball == MINA_BALL_GROUND         ? "planted"
                                                             : "forming";
      char ballText[96];
      if (state.kitMode & MINA_BIG_BIT) {
        std::snprintf(
            ballText, sizeof(ballText),
            "Heat %d, %s | Big One %d%s | Energy %d", heat, where,
            minaBigHeat(state.resource),
            (state.kitMode & MINA_BIG_PERFECT_BIT) ? ", KICK NOW" : "",
            state.kitMeter);
      } else {
        std::snprintf(ballText, sizeof(ballText), "Heat %d, %s%s | Energy %d",
                      heat, where,
                      (state.kitMode & MINA_ZONE_BIT) ? ", In the Zone" : "",
                      state.kitMeter);
      }
      text(dl, ImVec2(p0.x + MINA_HEAT_MAX * (pip + gap) + 6.0f, p0.y - 3.0f),
           IM_COL32(255, 170, 110, 255), 9.0f, ballText, false);
      under += 3.0f + 6.0f;
    }
    // Some have words or pips that run on past their bars.
    const float beside =
        state.characterId == Arena::CharacterId::Mina    ? 158.0f
        : state.characterId == Arena::CharacterId::Isaac ? 96.0f
        : state.characterId == Arena::CharacterId::Judas ? 44.0f
                                                         : 5.0f;
    tutorialSpots.gauge = true;
    tutorialSpots.gaugeMin = ImVec2(a.x - 5.0f, a.y - 5.0f);
    tutorialSpots.gaugeMax = ImVec2(a.x + frameW + beside, a.y + under + 5.0f);
    text(dl, ImVec2(a.x + 3.0f, a.y + 4.0f), IM_COL32(20, 14, 10, 255), 11.0f,
         kit->name, false);
    char hp[16];
    std::snprintf(hp, sizeof(hp), "%.0f", red ? 0.0f : state.health);
    ImVec2 hs = ImGui::GetFont()->CalcTextSizeA(11.0f, 100.0f, 0.0f, hp);
    text(dl, ImVec2(a.x + frameW - hs.x - 3.0f, a.y + 4.0f),
         IM_COL32(20, 14, 10, 255), 11.0f, hp, false);

    // The cast strip under it.
    const char* label = nullptr;
    float cast = 0.0f;
    const ImU32 castFill = IM_COL32(240, 190, 70, 255);
    if (state.chargeSlot != 255) {  // 255: not charging
      const Arena::AbilityInfo* charging =
          Arena::slotAbility(*kit, state.chargeSlot);
      label = charging ? charging->name : nullptr;
      cast = state.charge / 255.0f;
    }
    if (label) {
      ImVec2 c(a.x, a.y + under + 3.0f);
      bar(dl, c, frameW, 11.0f, cast, castFill, IM_COL32(12, 12, 18, 220));
      text(dl, ImVec2(c.x + 3.0f, c.y), IM_COL32(20, 14, 10, 255), 9.0f, label,
           false);
    }
  }

  // ---- The target: right of the hero, level with your frame --------------
  {
    const ClientPrediction::Selection& sel = prediction->selected();
    const float x0 = cx + 162.0f;
    char name[64] = "";
    float health = 0.0f, maxHealth = 1.0f;
    const NetworkEnemyState* foe = nullptr;
    if (sel.id != 0 && sel.isEnemy) {
      auto it = arena->enemies().find(sel.id);
      if (it != arena->enemies().end()) {
        foe = &it->second.state;
        auto kind = static_cast<Arena::EnemyKind>(foe->type);
        // Without the genus: the art and colour already say it.
        const char* full = Arena::enemyName(kind);
        const char* genus = Arena::genusName(Arena::enemyDef(kind).genus);
        const size_t g = std::strlen(genus);
        if (std::strncmp(full, genus, g) == 0 && full[g] == ' ') full += g + 1;
        if (foe->dummy != 0) {
          full = Text::cstr(foe->dummy == 2 ? Text::Id::HudTankDummy
                                            : Text::Id::HudTrainingDummy);
        }
        std::snprintf(name, sizeof(name), "%s", full);
        health = foe->health;
        maxHealth = std::max(1.0f, foe->maxHealth);
      }
    } else if (sel.id != 0) {
      auto it = arena->players().find(sel.id);
      if (it != arena->players().end()) {
        const Arena::KitInfo* tk = Arena::kitInfo(it->second.state.characterId);
        std::snprintf(name, sizeof(name), "%s",
                      tk ? tk->name : Text::cstr(Text::Id::HudCrewmate));
        health = it->second.state.health;
        maxHealth = std::max(1.0f, it->second.state.maxHealth);
      }
    }
    if (name[0]) {
      // Its effects, large, above the frame.
      if (effects) {
        const auto& fx = effects->getEffects(sel.id, sel.isEnemy);
        const float icon = 30.0f;
        for (size_t k = 0; k < fx.size() && k < 6; k++) {
          ImVec2 c(x0 + icon * 0.5f + (k % 3) * (icon + 3.0f),
                   frameY - icon * 0.5f - 6.0f - (k / 3) * (icon + 3.0f));
          const float base = EffectRegistry::get(fx[k].type).baseDuration;
          effectFx.drawEffect(
              dl, c, icon, fx[k],
              base > 0.0f && fx[k].remainingDuration > 0.0f
                  ? std::min(1.0f, fx[k].remainingDuration / base)
                  : -1.0f);
        }
      }
      ImVec2 a(x0, frameY);
      const float frac = std::clamp(health / maxHealth, 0.0f, 1.0f);
      bar(dl, a, frameW, frameH, frac,
          sel.isEnemy ? IM_COL32(205, 35, 35, 255)
                      : IM_COL32(80, 200, 120, 255),
          IM_COL32(30, 30, 40, 235));
      dl->AddRect(a, ImVec2(a.x + frameW, a.y + frameH),
                  IM_COL32(235, 235, 245, 200), 2.0f);
      text(dl, ImVec2(a.x + 3.0f, a.y + 4.0f), IM_COL32(255, 255, 255, 255),
           11.0f, name, false);
      if (foe && foe->dummy != 0 && health < maxHealth - 0.5f) {
        // A dummy says what it has taken since it was last full.
        char taken[24];
        std::snprintf(taken, sizeof(taken), "-%.0f", maxHealth - health);
        text(dl, ImVec2(a.x + frameW - 44.0f, a.y + 4.0f),
             IM_COL32(255, 230, 200, 255), 11.0f, taken, false);
      }
      if (foe && foe->worn != 0 &&
          state.characterId == Arena::CharacterId::Wade) {
        // Wade's Worn Down on it, under its frame and its cast bar.
        const float y = a.y + frameH + 18.0f;
        text(dl, ImVec2(a.x + 3.0f, y), IM_COL32(245, 190, 225, 255), 11.0f,
             Text::cstr(Text::Id::HudTargetWorn), false);
        WadeTrackerUi::drawWorn(dl, ImVec2(a.x + frameW - 12.0f, y + 6.0f),
                                8.0f, foe->worn, timeSeconds);
      }
      if (foe) {
        // Target of target: who it is on, as a small bar in their colour.
        if (foe->targetId != 0) {
          auto on = arena->players().find(foe->targetId);
          if (on != arena->players().end()) {
            const PlayerState& os = on->second.state;
            const Arena::KitInfo* ok = Arena::kitInfo(os.characterId);
            const bool you = foe->targetId == localId();
            ImVec2 t(a.x + frameW + 5.0f, a.y + 8.0f);
            const float tw = 72.0f, th = 14.0f;
            float of = std::clamp(os.health / std::max(1.0f, os.maxHealth),
                                  0.0f, 1.0f);
            bar(dl, t, tw, th, of, rgba(crewRgb(os.characterId), 0.9f),
                IM_COL32(18, 18, 26, 235));
            dl->AddRect(
                t, ImVec2(t.x + tw, t.y + th),
                you ? IM_COL32(255, 80, 70, 255) : IM_COL32(150, 150, 165, 200),
                2.0f, 0, you ? 2.0f : 1.0f);
            text(
                dl, ImVec2(t.x + 3.0f, t.y + 1.0f), IM_COL32(20, 14, 10, 255),
                10.0f,
                you ? Text::cstr(Text::Id::HudYouShort) : (ok ? ok->name : "?"),
                false);
          }
        }
        // Its cast, under the frame, framed when only an Interrupt stops it.
        if ((foe->flags2 & EnemyFlags2::Channeling) != 0) {
          const bool atrophy =
              foe->mob ==
              static_cast<uint8_t>(Arena::InstanceMob::BroodOverlord);
          const bool hard = atrophy || (foe->flags2 & EnemyFlags2::Hexer) != 0;
          ImVec2 c(a.x, a.y + frameH + 3.0f);
          if (hard) {
            dl->AddRectFilled(ImVec2(c.x - 2.0f, c.y - 2.0f),
                              ImVec2(c.x + frameW + 2.0f, c.y + 13.0f),
                              IM_COL32(225, 230, 245, 255), 2.0f);
          }
          bar(dl, c, frameW, 11.0f, foe->windup / 255.0f,
              hard ? IM_COL32(190, 110, 255, 255) : IM_COL32(255, 205, 70, 255),
              IM_COL32(20, 16, 10, 235));
          text(dl, ImVec2(c.x + 3.0f, c.y), IM_COL32(20, 12, 30, 255), 9.0f,
               Text::cstr(atrophy ? Text::Id::WorldCastAtrophy
                          : hard  ? Text::Id::HudCastVolley
                                  : Text::Id::HudCastRally),
               false);
        }
      }
    }
  }
}
