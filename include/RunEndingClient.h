#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

#include "NetworkProtocol.h"
#include "OverworldBroll.h"

struct Camera;
class TiledMap;
class ClientPrediction;
class ArenaClient;

// What a client does with the dungeon exit's ending (docs/design/DECISIONS.md,
// "Dungeon exit, open-world b-roll and back to the home screen"). The server
// owns the clock (MatchStatePacket::exitStage, and the "exit_broll" camera
// moment); the client only draws what it is told, so every screen is in step
// and a late joiner catches up.
namespace RunEnding {

// MatchStatePacket::exitStage (RunExit::Stage on the server).
constexpr uint8_t STAGE_OPEN = 1, STAGE_LEAVING = 2, STAGE_BROLL = 3,
                  STAGE_TITLE = 4;

// Does this client land on the ending's title? Only while it is in the world,
// the server says the ending is at its title stage, and the server lists this
// player in the run with a hero. A player who pressed (AbandonMatch) or went
// home and picked again has no hero in the server's list until it has handled
// the new pick, and by then the stage is reset: a stale last MatchState must
// not throw them back. A dead player or a rejoiner still holds a hero.
inline bool landsOnTitle(bool inWorld, uint8_t stage, bool listed,
                         uint8_t characterId) {
  return inWorld && stage == STAGE_TITLE && listed && characterId != 0;
}

// The last seconds of the b-roll: the picture of the title comes up over the
// overworld, pulled in toward the planet, and settles on the title exactly.
constexpr float ZOOM_OFF_S = 3.0f;
// It is fully up this long before the moment ends (the picture rests).
constexpr float REST_S = 0.4f;
constexpr float PICTURE_ZOOM_FROM = 2.4f;

struct Look {
  float pictureAlpha = 0.0f;  // 0: just the overworld; 1: just the title
  float pictureZoom = 1.0f;   // pulled in toward the planet; 1 at the end
};
// The look t seconds into a b-roll `duration` seconds long. Pure.
inline Look look(float t, float duration) {
  Look out;
  const float start = duration - ZOOM_OFF_S;
  const float end = duration - REST_S;
  const float u =
      std::clamp((t - start) / std::max(0.01f, end - start), 0.0f, 1.0f);
  out.pictureAlpha = u * u * (3.0f - 2.0f * u);
  // Eased out: it comes in fast and settles slowly onto the title.
  const float settle = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
  out.pictureZoom = PICTURE_ZOOM_FROM + (1.0f - PICTURE_ZOOM_FROM) * settle;
  if (u >= 1.0f) {
    out.pictureAlpha = 1.0f;
    out.pictureZoom = 1.0f;
  }
  return out;
}

// The overworld b-roll scene and what is shown, read by RenderSystem (the
// ground), ArenaView (the picture over it) and the HUD.
struct Scene {
  OverworldBroll overworld;
  bool broll = false;    // the ending's b-roll owns the frame
  bool showing = false;  // ... and the overworld is loaded to draw
  float t = 0.0f;        // seconds into the moment
  float duration = 0.0f;
};
Scene& scene();

// The b-roll's world rectangle (min x, max x, min y, max y), from the
// moment's own points and the zoom it ends at, with a margin.
struct Region {
  float minX = 0, maxX = 0, minY = 0, maxY = 0;
  bool valid = false;
};
Region regionOf(const std::string& momentName);

// The title the ending lands on: set when the client enters it, read once by
// the title screen so it does not fade up from black (the picture is already
// there) and its prompt fades in instead.
bool takeTitleFromEnding();
// The press that leaves the title after an ending. Tells the server this
// player has left the run, then goes where the recap card will go.
enum class AfterPress { Home, Recap };
// The hook for the card "Run recap screen when the party exits": it returns
// Recap once there is a recap screen to show. Until then, home.
AfterPress afterPress();
void onTitlePressed(ClientPrediction& prediction);
// True between landing on the ending's title and leaving it.
bool onEndingTitle();

// The short line under the run result while the exit is open.
std::string hintLine(const MatchStatePacket& match);

// Wires the client: preloads the overworld when the exit opens, shows the
// b-roll while the server says so, and lands on the title. Call once, after
// CameraMoments::setUpClient; the arguments must outlive the game loop.
void setUpClient(ClientPrediction& prediction, ArenaClient& arena);

}  // namespace RunEnding
