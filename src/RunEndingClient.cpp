#include "RunEndingClient.h"

#include <algorithm>
#include <cmath>

#include "ArenaClient.h"
#include "CameraMoment.h"
#include "CharacterSelectionState.h"
#include "ClientPrediction.h"
#include "EventBus.h"
#include "GameState.h"
#include "GameStateManager.h"
#include "Logger.h"
#include "Text.h"

namespace RunEnding {

namespace {
bool g_titleFromEnding = false;
bool g_onEndingTitle = false;

}  // namespace

Scene& scene() {
  static Scene s;
  return s;
}

Region regionOf(const std::string& name) {
  Region r;
  const CameraMoments::Table& table = CameraMoments::table();
  const CameraMoments::Moment* m = table.byIndex(table.indexOf(name));
  if (!m) return r;
  float minZoom = 4.0f;
  bool any = false;
  for (const CameraMoments::Point& p : m->points) {
    if (p.target != CameraMoments::Target::Pos) continue;
    if (p.zoom > 0.0f) minZoom = std::min(minZoom, p.zoom);
    r.minX = any ? std::min(r.minX, p.x) : p.x;
    r.maxX = any ? std::max(r.maxX, p.x) : p.x;
    r.minY = any ? std::min(r.minY, p.y) : p.y;
    r.maxY = any ? std::max(r.maxY, p.y) : p.y;
    any = true;
  }
  if (!any) return r;
  // Half the screen at the widest zoom, and a margin for the terrain's lift.
  const float halfW = 640.0f / minZoom + 400.0f;
  const float halfH = 360.0f / minZoom + 400.0f;
  r.minX -= halfW;
  r.maxX += halfW;
  r.minY -= halfH;
  r.maxY += halfH;
  r.valid = true;
  return r;
}

bool takeTitleFromEnding() {
  const bool was = g_titleFromEnding;
  g_titleFromEnding = false;
  return was;
}

bool onEndingTitle() { return g_onEndingTitle; }

AfterPress afterPress() {
  // The recap screen is the next card ("Run recap screen when the party
  // exits"). When it exists, this returns Recap and the screen shows the
  // run's numbers before the home screen. Until then: straight home.
  return AfterPress::Home;
}

void onTitlePressed(ClientPrediction& prediction) {
  if (!g_onEndingTitle) return;
  g_onEndingTitle = false;
  // This player is out of the run: the server puts the run back in its
  // lobby once everyone is (or after a timeout), whatever mode this client
  // joined by. Home is the home screen either way, and picking a mode again
  // starts from hero select as it does after any run.
  prediction.sendToServer(serialize(AbandonMatchPacket()));
  CharacterSelectionState::instance().reset();
  prediction.resetCharacterSelection();
  Logger::info("Run ending: left the run, home");
  if (afterPress() == AfterPress::Recap) {
    // The recap card's screen goes here, then the home screen.
  }
}

std::string hintLine(const MatchStatePacket& match) {
  if (match.exitStage == STAGE_LEAVING) {
    return Text::fmt(Text::Id::HudExitLeaving,
                     {{"seconds", static_cast<int>(match.exitCountdown)},
                      {"here", static_cast<int>(match.exitHere)},
                      {"counted", static_cast<int>(match.exitCounted)}});
  }
  return Text::get(Text::Id::HudExitOpen);
}

void setUpClient(ClientPrediction& prediction, ArenaClient& arena) {
  EventBus::instance().subscribe<UpdateEvent>([&arena, &prediction](const UpdateEvent&) {
    Scene& sc = scene();
    const uint8_t stage = arena.hasMatch() ? arena.match().exitStage : 0;
    GameStateManager& gsm = GameStateManager::instance();
    const bool inWorld = showsMatchWorld(gsm.getCurrentState());

    // The exit opened: fetch the overworld now, while the crew walks there.
    if (stage >= STAGE_OPEN && stage <= STAGE_BROLL) sc.overworld.startLoad();
    sc.overworld.ready();

    sc.broll = inWorld && stage == STAGE_BROLL;
    sc.showing = sc.broll && sc.overworld.map() != nullptr;
    if (sc.broll) {
      const CameraMoments::Viewer* v = CameraMoments::Viewer::installed;
      sc.t = v && v->active() ? v->elapsed() : 0.0f;
      sc.duration = v && v->moment() ? v->moment()->duration() : 10.0f;
    }

    // The b-roll is over: the title picture, on every screen. Also for a
    // client that was away from the world, or rejoined into it late.
    const MatchPlayerState* me = arena.hasMatch()
        ? arena.matchPlayer(prediction.getLocalPlayerId()) : nullptr;
    if (landsOnTitle(inWorld, stage, me != nullptr,
                     me ? me->characterId : 0)) {
      g_titleFromEnding = true;
      g_onEndingTitle = true;
      Logger::info("Run ending: the title");
      gsm.transitionTo(GameState::TitleScreen);
    }
    // The server went back to its lobby: the memory goes back too.
    if (stage == 0 && !sc.broll) sc.overworld.release();
  });
}

}  // namespace RunEnding
