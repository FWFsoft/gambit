#pragma once

#include "CameraMoment.h"

struct Camera;
class TiledMap;
class ClientPrediction;
class ArenaClient;

namespace CameraMoments {

// Everything a client needs to play the server's camera moments, in one
// place so the native and browser clients cannot drift apart: loads and
// checks assets/camera_moments.csv against the map (exits on bad data), makes
// the Viewer (installed for the HUD and input hooks), listens for
// CameraMomentPacket, and advances the viewer and applies it to the camera
// every update tick. Call once, after the map, camera, prediction and arena
// client exist; they must outlive the game loop.
void setUpClient(Camera& camera, const TiledMap& map,
                 ClientPrediction& prediction, ArenaClient& arena);

}  // namespace CameraMoments
