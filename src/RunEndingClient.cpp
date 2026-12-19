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
#include "RunRecapStore.h"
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
  // The recap (docs/design/DECISIONS.md, "Run recap") shows the run's numbers
  // before the home screen. A client with none, or one not on the ending's
  // title, goes straight home.
  return RunRecap::recapNext() ? AfterPress::Recap : AfterPress::Home;
}

void onTitlePressed(ClientPrediction& prediction) {
  if (!g_onEndingTitle) return;
  g_onEndingTitle = false;
  RunRecap::store().endingTitle = false;
  // This player is out of the run: the server puts the run back in its
  // lobby once everyone is (or after a timeout), whatever mode this client
  // joined by. Home is the home screen either way, and picking a mode again
  // starts from hero select as it does after any run.
  prediction.sendToServer(serialize(AbandonMatchPacket()));
  CharacterSelectionState::instance().reset();
  prediction.resetCharacterSelection();
  Logger::info("Run ending: left the run, " +
               std::string(GameStateManager::instance().getCurrentState() ==
                                   GameState::RunRecap
                               ? "to the recap"
                               : "home"));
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
  // The server's recap, once, when the run is won (and again to a client that
  // joins or rejoins at the ending). Kept here, whatever the server does next.
  EventBus::instance().subscribe<NetworkPacketReceivedEvent>(
      [](const NetworkPacketReceivedEvent& e) {
        if (e.size >= RUN_RECAP_HEAD &&
            e.data[0] == static_cast<uint8_t>(PacketType::RunRecap)) {
          RunRecap::received(deserializeRunRecap(e.data, e.size));
        }
      });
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
      RunRecap::store().endingTitle = true;
      Logger::info("Run ending: the title");
      gsm.transitionTo(GameState::TitleScreen);
    }
    // At the home screen with a recap that was never shown (the player left
    // the run some other way): it is not kept for a later run.
    if (gsm.getCurrentState() == GameState::MainMenu && !g_onEndingTitle) {
      RunRecap::connectionChanged();
    }
    // A run is on again after a result (a restart, or the lobby): a recap
    // that was never shown is not kept into it. Seen as the result going
    // away, not as "no result yet": the recap can arrive a tick before the
    // MatchState that says the run is won.
    if (arena.hasMatch() && arena.match().instance) {
      static bool sawResult = false;
      if (arena.match().finished != 0) {
        sawResult = true;
      } else if (sawResult && !g_onEndingTitle &&
                 gsm.getCurrentState() != GameState::RunRecap) {
        sawResult = false;
        RunRecap::store().packet.reset();
      }
    }
    // The server went back to its lobby: the memory goes back too.
    if (stage == 0 && !sc.broll) sc.overworld.release();
  });
}

}  // namespace RunEnding
