#include "MilesTerminalUi.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "ArenaClient.h"
#include "ArenaDraw.h"
#include "CameraMoment.h"
#include "ClientPrediction.h"
#include "EventBus.h"
#include "GameStateManager.h"
#include "KeyCapture.h"
#include "MilesTerminal.h"
#include "PadState.h"
#include "TerminalClient.h"
#include "Text.h"
#include "config/MilesConfig.h"
#include "config/ScreenConfig.h"

using namespace ArenaDraw;

namespace MilesTerminalUi {
namespace {

ArenaClient* arena = nullptr;
ClientPrediction* prediction = nullptr;
std::unique_ptr<TerminalClient> keyboard;
bool rightClickCancels = false;

constexpr ImU32 PROMPT = IM_COL32(120, 235, 205, 255);  // the Winger's aqua
constexpr ImU32 TYPED = IM_COL32(245, 255, 250, 255);
constexpr ImU32 GHOST = IM_COL32(150, 165, 172, 190);
constexpr ImU32 TYPO = IM_COL32(255, 92, 84, 255);
constexpr ImU32 ARMED = IM_COL32(255, 206, 92, 255);
constexpr ImU32 PANEL = IM_COL32(7, 11, 14, 232);
constexpr float SIZE = 17.0f, SMALL = 13.0f;

float width(const std::string& s, float size) {
  return ImGui::GetFont()->CalcTextSizeA(size, 10000.0f, 0.0f, s.c_str()).x;
}

const TerminalStatePacket* stateOf(uint32_t id) {
  return arena ? arena->terminalOf(id) : nullptr;
}

bool ready() {
  const Player& me = prediction->getLocalPlayer();
  return GameStateManager::instance().getCurrentState() == GameState::Playing &&
         me.characterId == Arena::CharacterId::Miles && me.isAlive() &&
         !PadState::overlayOpen && !CameraMoments::Viewer::inputHeld() &&
         !(ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput);
}

}  // namespace

void setRightClickCancels(bool on) { rightClickCancels = on; }

void setUpClient(ArenaClient& arenaClient, ClientPrediction& clientPrediction) {
  assert(!keyboard && "one terminal per client");
  arena = &arenaClient;
  prediction = &clientPrediction;
  keyboard = std::make_unique<TerminalClient>(
      [](const std::vector<uint8_t>& bytes) {
        prediction->sendToServer(bytes);
      },
      ready);
  KeyCapture::onKey = [](SDL_Keycode key, uint16_t mod, bool repeat) {
    return keyboard->onKey(key, mod, repeat);
  };
  KeyCapture::onRightClick = [] { return keyboard->onRightClick(); };
  EventBus::instance().subscribe<UpdateEvent>([](const UpdateEvent&) {
    const uint32_t id = prediction->getLocalPlayer().id;
    keyboard->setServerState(stateOf(id));
    keyboard->setModern(prediction->modernControls());
    keyboard->setRightClickCancels(rightClickCancels);
    keyboard->setHoverAlly(prediction->hoverAllyId());
    keyboard->update();
    KeyCapture::holdsHero = keyboard->typing();
  });
}

bool hasFirewall(uint32_t playerId) {
  if (!arena) return false;
  for (const auto& [id, state] : arena->terminals()) {
    if (std::find(state.firewalls.begin(), state.firewalls.end(), playerId) !=
        state.firewalls.end()) {
      return true;
    }
  }
  return false;
}

void drawName(ImDrawList* dl, ImVec2 at, uint32_t id, bool enemy) {
  if (!keyboard || !keyboard->typing()) return;
  for (const TerminalNamesPacket::Name& n : arena->terminalNames().names) {
    if (n.id != id || (n.enemy != 0) != enemy) continue;
    const TerminalStatePacket* mine = stateOf(prediction->getLocalPlayer().id);
    const bool aimed = mine && mine->target == n.name;
    const float w = width(n.name, SMALL);
    dl->AddRectFilled(ImVec2(at.x - w * 0.5f - 4.0f, at.y - 1.0f),
                      ImVec2(at.x + w * 0.5f + 4.0f, at.y + SMALL + 2.0f),
                      PANEL, 2.0f);
    text(dl, at,
         aimed ? TYPED : (enemy ? IM_COL32(255, 176, 160, 255) : PROMPT), SMALL,
         n.name.c_str());
    return;
  }
}

void drawPrompt(ImDrawList* dl, ImVec2 at, uint32_t playerId, bool local) {
  const TerminalStatePacket* s = stateOf(playerId);
  const bool typing = local && keyboard && keyboard->typing();
  if (!s) return;
  const bool open = local ? typing : s->open != 0;
  if (!open && s->message.empty() && s->flags == 0) return;

  struct Run {
    std::string str;
    ImU32 colour;
  };
  std::vector<Run> runs;
  TerminalClient::View view;
  if (open) {
    if (local) {
      view = keyboard->view();
    } else {
      view.body = s->body;
    }
    if (s->open && s->searching) {
      runs.push_back({"(reverse-i-search)`" + s->query + "': ", GHOST});
    }
    if (s->open && !s->target.empty()) runs.push_back({s->target, PROMPT});
    runs.push_back({"> ", PROMPT});
    // Letters the server has not judged yet show as good ones.
    const size_t judged = view.body.size() - view.pending;
    const size_t good = std::min<size_t>(s->validLength, judged);
    if (view.body.size() > 0) {
      runs.push_back({view.body.substr(0, good), TYPED});
      runs.push_back({view.body.substr(good, judged - good), TYPO});
      runs.push_back({view.body.substr(judged), good == judged ? TYPED : TYPO});
    }
  }
  // The ghost text gives way letter by letter as he types over it.
  std::string ghost = open && s->open ? s->ghost : "";
  if (view.pending > 0) {
    const std::string ahead = view.body.substr(view.body.size() - view.pending);
    ghost = ghost.compare(0, ahead.size(), ahead) == 0
                ? ghost.substr(ahead.size())
                : "";
  }

  std::string armed;
  auto add = [&](uint8_t flag, const char* name) {
    if (s->flags & flag) armed += std::string(armed.empty() ? "" : " ") + name;
  };
  add(MilesTerm::FLAG_SUDO, "sudo");
  add(MilesTerm::FLAG_FORCE, "-f");
  add(MilesTerm::FLAG_RECURSIVE, "-r");
  add(MilesTerm::FLAG_LOOP, "-l");
  add(MilesTerm::FLAG_BOMB, "-b");

  float w = 0.0f;
  for (const Run& r : runs) w += width(r.str, SIZE);
  const float typedW = w;
  w += width(ghost, SIZE);
  const std::string arrow =
      open && s->open && !s->goesTo.empty() ? "  -> " + s->goesTo : "";
  w += width(arrow, SMALL);
  const std::string streak =
      s->streak > 0 ? "x" + std::to_string(s->streak) : "";
  const float streakW = streak.empty() ? 0.0f : width(streak, SMALL) + 12.0f;
  if (!open) w = 0.0f;

  float y = at.y;
  // What it answered, under the line it answered.
  if (!s->message.empty()) {
    const float mw = width(s->message, SMALL);
    y -= SMALL + 5.0f;
    dl->AddRectFilled(ImVec2(at.x - mw * 0.5f - 6.0f, y),
                      ImVec2(at.x + mw * 0.5f + 6.0f, y + SMALL + 4.0f), PANEL,
                      2.0f);
    text(dl, ImVec2(at.x, y + 1.0f), IM_COL32(255, 150, 120, 255), SMALL,
         s->message.c_str());
    y -= 2.0f;
  }
  float left = at.x - (w + streakW) * 0.5f;
  if (open) {
    const float h = SIZE + 9.0f;
    y -= h;
    // Keep a long line on the screen.
    const float full = w + streakW + 16.0f;
    left = std::clamp(at.x - full * 0.5f, 6.0f,
                      std::max(6.0f, Config::Screen::WIDTH - full - 6.0f)) +
           8.0f;
    const auto hero = arena->players().find(playerId);
    const bool lockIn =
        hero != arena->players().end() && hero->second.state.kitX > 0.0f;
    const ImU32 edge = s->fizzled      ? TYPO
                       : s->outOfRange ? IM_COL32(150, 150, 160, 255)
                       : lockIn        ? ARMED
                                       : withAlpha(PROMPT, 0.75f);
    dl->AddRectFilled(ImVec2(left - 8.0f, y),
                      ImVec2(left + w + streakW + 8.0f, y + h), PANEL, 3.0f);
    dl->AddRect(ImVec2(left - 8.0f, y),
                ImVec2(left + w + streakW + 8.0f, y + h), edge, 3.0f, 0,
                local ? 1.8f : 1.0f);
    float x = left;
    for (const Run& r : runs) {
      if (r.str.empty()) continue;
      text(dl, ImVec2(x, y + 3.0f), r.colour, SIZE, r.str.c_str(), false);
      x += width(r.str, SIZE);
    }
    assert(std::abs(x - (left + typedW)) < 4.0f);
    // The cursor, blinking like one.
    if (std::fmod(ImGui::GetTime(), 1.0) < 0.6) {
      dl->AddRectFilled(ImVec2(x, y + 4.0f), ImVec2(x + 2.0f, y + h - 4.0f),
                        TYPED);
    }
    if (!ghost.empty()) {
      text(dl, ImVec2(x, y + 3.0f), GHOST, SIZE, ghost.c_str(), false);
      x += width(ghost, SIZE);
    }
    if (!arrow.empty()) {
      text(dl, ImVec2(x, y + 6.0f), PROMPT, SMALL, arrow.c_str(), false);
      x += width(arrow, SMALL);
    }
    if (!streak.empty()) {
      // Brighter with each step it makes the keys stronger.
      const int step = std::min(Config::Miles::FLOW_STEPS,
                                s->streak / Config::Miles::FLOW_STEP);
      const ImU32 colour = s->offGhost ? TYPO
                           : step == 0 ? GHOST
                                       : withAlpha(ARMED, 0.55f + 0.09f * step);
      text(dl, ImVec2(x + 12.0f, y + 6.0f), colour, SMALL, streak.c_str(),
           false);
    }
    y -= 2.0f;
  }
  if (!armed.empty()) {
    const float aw = width(armed, SMALL);
    const float ax = open ? left - 8.0f : at.x - aw * 0.5f - 5.0f;
    y -= SMALL + 5.0f;
    dl->AddRectFilled(ImVec2(ax, y), ImVec2(ax + aw + 10.0f, y + SMALL + 4.0f),
                      IM_COL32(48, 36, 8, 235), 2.0f);
    text(dl, ImVec2(ax + 5.0f, y + 1.0f), ARMED, SMALL, armed.c_str(), false);
  }
}

}  // namespace MilesTerminalUi
