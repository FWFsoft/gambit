#include "PromptsClient.h"

#include <SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cstdlib>

#include "ArenaClient.h"
#include "ArenaData.h"
#include "CameraMoment.h"
#include "ClientPrediction.h"
#include "Enemy.h"
#include "EventBus.h"
#include "GameState.h"
#include "GameStateManager.h"
#include "Logger.h"
#include "PadState.h"
#include "PlayerProfile.h"
#include "Text.h"
#include "config/ScreenConfig.h"

namespace Prompts {

namespace {

struct State {
  ArenaClient* arena = nullptr;
  ClientPrediction* prediction = nullptr;
  Table table;
  Seen seen;
  Director* director = nullptr;
  bool padDismiss = false;
  // The last look at the match, so a trigger fires on a change and not
  // because the run was joined part way through.
  bool baselined = false;
  uint32_t baselineId = 0;
  int lastSuitCount = 0;
  bool lastBoss = false;
  bool lastChased = false;
};

State& st() {
  static State s;
  return s;
}

Scheme currentScheme() {
  State& s = st();
  Scheme scheme;
  scheme.pad = PadState::active;
  scheme.modern = s.prediction ? s.prediction->modernControls() : false;
  scheme.twelveSlot = PadState::twelveSlot;
  return scheme;
}

int suitCount(const MatchPlayerState& p) {
  int n = p.coreGenus != 0 ? 1 : 0;
  for (int i = 0; i < Arena::MAX_SUIT_NODES; i++) {
    if (p.nodeGenus[i] != 0) n++;
  }
  return n;
}

void save() {
  State& s = st();
  if (!s.director || !s.director->dirty()) return;
  // A browser or a locked disk may refuse: the prompt may come again, and
  // that is all.
  PlayerProfile::Profile& profile = PlayerProfile::store().get();
  profile.promptsSeen = s.seen.all();
  PlayerProfile::store().save();  // logs its own failure
  s.director->saved();
}

// Looks at the match for the moments the packets do not announce.
void watch() {
  State& s = st();
  ArenaClient& arena = *s.arena;
  if (!arena.hasMatch()) {
    s.baselined = false;
    return;
  }
  const uint32_t me = s.prediction->getLocalPlayerId();
  const MatchPlayerState* mine = arena.matchPlayer(me);
  const Arena::MatchPhase phase = arena.phase();
  const bool boss = phase == Arena::MatchPhase::BossFight;
  const bool fighting = phase == Arena::MatchPhase::Round || boss;

  bool chased = false;
  if (fighting) {
    for (const auto& [id, view] : arena.enemies()) {
      const NetworkEnemyState& e = view.state;
      if (e.dummy != 0 || e.health <= 0.0f || view.dying) continue;
      if (e.state == static_cast<uint8_t>(EnemyState::Chase) ||
          e.state == static_cast<uint8_t>(EnemyState::Attack)) {
        chased = true;
        break;
      }
    }
  }
  const int suit = mine ? suitCount(*mine) : 0;

  if (!s.baselined || s.baselineId != me || !mine) {
    // First look (or a new hero): remember, fire nothing.
    s.baselined = mine != nullptr;
    s.baselineId = me;
    s.lastSuitCount = suit;
    s.lastBoss = boss;
    s.lastChased = chased;
    return;
  }
  auto raise = [](Trigger t) {
    EventBus::instance().publish(PromptTriggerEvent{t});
  };
  if (chased && !s.lastChased) raise(Trigger::FirstPull);
  if (boss && !s.lastBoss) raise(Trigger::FirstBoss);
  if (suit > s.lastSuitCount) raise(Trigger::FirstSuitSlot);
  s.lastChased = chased;
  s.lastBoss = boss;
  s.lastSuitCount = suit;
}

// Anything that has the player's eyes or cannot be read: a camera moment
// (the HUD is hidden), pause and menus, no match yet, the hero down, the
// reconnect panel. Prompts wait, and their clocks stop.
bool isHeld() {
  State& s = st();
  return CameraMoments::Viewer::hudHidden() ||
         GameStateManager::instance().getCurrentState() != GameState::Playing ||
         !s.arena->hasMatch() || s.prediction->getLocalPlayer().isDead() ||
         PadState::reconnectPanel != 0;
}

// ---- drawing ----------------------------------------------------------------

ImU32 alphaOf(ImU32 color, float a) {
  const float base = ((color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
  return (color & ~IM_COL32_A_MASK) |
         (static_cast<ImU32>(std::clamp(base * a, 0.0f, 1.0f) * 255.0f)
          << IM_COL32_A_SHIFT);
}

void draw(const Director::Shown& shown) {
  State& s = st();
  const Scheme scheme = currentScheme();
  const std::string body =
      expand(Text::raw(shown.def->textKey), scheme, nullptr);
  const std::string hint = expand(Text::raw(HINT_KEY), scheme, nullptr);

  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  ImFont* font = ImGui::GetFont();
  const float a = shown.alpha;
  const float bodySize = 16.0f, hintSize = 12.0f;
  const float maxW = 410.0f, pad = 11.0f;

  const ImVec2 bodyExtent =
      font->CalcTextSizeA(bodySize, 10000.0f, maxW, body.c_str());
  const ImVec2 hintExtent =
      font->CalcTextSizeA(hintSize, 10000.0f, 0.0f, hint.c_str());
  const float w = std::max(bodyExtent.x, hintExtent.x) + pad * 2.0f;
  const float h = bodyExtent.y + hintExtent.y + pad * 2.0f + 4.0f;
  // A fixed place: the top-left corner. Banners and the round panel take the
  // top middle, the scoreboard and meters the top right, the ability bar and
  // crew frames the bottom; the hero is at the middle of the screen.
  const float x0 = 16.0f;
  const float y0 = 8.0f;
  const ImVec2 a0(x0, y0), a1(x0 + w, y0 + h);

  // Solid ink panel with a gold edge: readable over bright ground.
  dl->AddRectFilled(a0, a1, alphaOf(IM_COL32(10, 12, 20, 235), a), 6.0f);
  dl->AddRect(a0, a1, alphaOf(IM_COL32(255, 205, 90, 255), a), 6.0f, 0, 2.0f);
  // How long it has left, a thin line along the bottom edge.
  const float left =
      std::clamp(1.0f - shown.shownFor / shown.def->seconds, 0.0f, 1.0f);
  dl->AddRectFilled(ImVec2(a0.x + 6.0f, a1.y - 4.0f),
                    ImVec2(a0.x + 6.0f + (w - 12.0f) * left, a1.y - 2.0f),
                    alphaOf(IM_COL32(255, 205, 90, 200), a));
  dl->AddText(font, bodySize, ImVec2(a0.x + pad, a0.y + pad),
              alphaOf(IM_COL32(255, 255, 255, 255), a), body.c_str(), nullptr,
              maxW);
  dl->AddText(
      font, hintSize,
      ImVec2(a1.x - pad - hintExtent.x, a0.y + pad + bodyExtent.y + 3.0f),
      alphaOf(IM_COL32(190, 195, 210, 255), a), hint.c_str());
  (void)s;
}

}  // namespace

std::string seenFilePath(int couchSlot) {
  const char* home = std::getenv("HOME");
  const std::string dir = std::string(home ? home : ".") + "/.gambit";
  const std::string slot =
      couchSlot >= 0 ? "_slot" + std::to_string(couchSlot) : "";
  return dir + "/prompts_seen" + slot;
}

void setEnabled(bool on) {
  State& s = st();
  if (s.director) s.director->setEnabled(on);
}

void setUpClient(ArenaClient& arena, ClientPrediction& prediction,
                 int couchSlot, bool enabled, bool reset) {
  State& s = st();
  loadGlobalOrDie("assets/prompts.csv");
  s.arena = &arena;
  s.prediction = &prediction;
  s.table = table();
  PlayerProfile::Store& store = PlayerProfile::store();
  s.seen.assign(store.get().promptsSeen);
#ifndef __EMSCRIPTEN__
  if (!reset && store.isNew() && s.seen.size() == 0) {
    // The first launch after the player save: bring the old file along.
    const std::string legacy = seenFilePath(couchSlot);
    if (s.seen.load(legacy)) {
      store.get().promptsSeen = s.seen.all();
      store.save();
      Logger::info("Prompts: imported the old seen file " + legacy);
    }
  }
#endif
  static Director director(&s.table, &s.seen);
  s.director = &director;
  director.setEnabled(enabled);
  if (reset) {
    director.reset();
    save();
  }

  EventBus::instance().subscribe<PromptTriggerEvent>(
      [](const PromptTriggerEvent& e) {
        if (st().director) st().director->raise(e.trigger);
      });
  // Doing what an infusion prompt teaches starts with picking one up.
  EventBus::instance().subscribe<ItemPickedUpEvent>(
      [](const ItemPickedUpEvent& e) {
        if (Arena::PickupId::isInfusion(e.itemId)) {
          EventBus::instance().publish(PromptTriggerEvent{Trigger::FirstGear});
        }
      });
  EventBus::instance().subscribe<ControllerButtonEvent>(
      [](const ControllerButtonEvent& e) {
        if (e.down && e.button == SDL_CONTROLLER_BUTTON_LEFTSTICK) {
          st().padDismiss = true;
        }
      });
  // The game's own clock (the fixed update step), so a prompt's time runs
  // with the fight, not with the frames drawn.
  EventBus::instance().subscribe<UpdateEvent>([](const UpdateEvent& e) {
    State& s = st();
    if (!s.director || !s.director->enabled()) return;
    watch();
    Context ctx;
    ctx.held = isHeld();
    s.director->update(e.deltaTime / 1000.0f, ctx);
    save();
  });
}

void frame() {
  State& s = st();
  if (!s.director || !s.director->enabled()) return;
  const bool padPressed = s.padDismiss;
  s.padDismiss = false;
  if (isHeld() || !s.director->active()) return;

  const ImGuiIO& io = ImGui::GetIO();
  if (padPressed ||
      (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_H, false))) {
    s.director->dismiss();
  }
  save();
  if (const Director::Shown* shown = s.director->active()) {
    static const Def* logged = nullptr;
    if (logged != shown->def) {
      logged = shown->def;
      Logger::info("Prompts: showing " + shown->def->id);
    }
    draw(*shown);
  }
}

}  // namespace Prompts
