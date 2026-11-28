#pragma once

#include <functional>

#include "CollisionDebugRenderer.h"
#include "EventBus.h"
#include "GameState.h"
#include "MusicZoneDebugRenderer.h"
#include "ObjectiveDebugRenderer.h"

struct Camera;
class ClientPrediction;

class InputSystem {
 public:
  InputSystem(ClientPrediction* clientPrediction,
              CollisionDebugRenderer* collisionDebugRenderer = nullptr,
              MusicZoneDebugRenderer* musicZoneDebugRenderer = nullptr,
              ObjectiveDebugRenderer* objectiveDebugRenderer = nullptr);

  // The camera this input drives: Y locks / unlocks it, the cursor pans it
  // from the screen edges while unlocked, and Space then recentres it
  // instead of attacking. Optional (tests and the headless client have none).
  void setCamera(Camera* camera) { this->camera = camera; }

  // Esc always closes whatever is on top of the screen first. Overlays this
  // system can't see (the settings panel, the suit screen) are closed by
  // this callback: it closes the top-most one open in `state` and returns
  // true, or returns false when none is. Only then does Esc fall through to
  // leaving the inventory, resuming or pausing. Optional (tests, headless).
  using OverlayCloser = std::function<bool(GameState state)>;
  void setOverlayCloser(OverlayCloser closer) {
    overlayCloser = std::move(closer);
  }

  // Classic (the default): League-style click-to-move. RMB moves, or attacks
  // the enemy under the cursor; A then LMB attack-moves; S stops; W casts
  // the ability that used to be on RMB; WASD does not walk.
  // Modern: WASD walks, LMB auto-attacks, RMB is the second ability.
  // Follows ControlSchemeChangedEvent; tests and the headless client set it.
  void setModernControls(bool modern);

  // True while the mouse is over the HUD (ImGui wants it): a click there is
  // not an order in the world. Optional (tests and headless have no HUD).
  void setMouseOverHud(std::function<bool()> overHud) {
    mouseOverHud = std::move(overHud);
  }
  bool modernControls() const { return modern; }

 private:
  bool moveLeft;
  bool moveRight;
  bool moveUp;
  bool moveDown;
  bool interactHeld;    // F key held for objective interaction
  uint8_t buttons = 0;  // InputButtons bitmask: LMB, RMB, Q, LSHIFT, E
  bool modern = false;
  // Classic: the click to report on the next update (Orders::Click), RMB
  // held (the move point follows the cursor), and A waiting for its click.
  uint8_t pendingOrder = 0;
  bool rmbHeld = false;
  bool attackMoveArmed = false;
  bool lmbHeld = false;
  void clearHeld();
  int mouseX = 0;
  int mouseY = 0;
  uint32_t inputSequence;
  ClientPrediction* clientPrediction;
  CollisionDebugRenderer* collisionDebugRenderer;
  MusicZoneDebugRenderer* musicZoneDebugRenderer;
  ObjectiveDebugRenderer* objectiveDebugRenderer;
  Camera* camera = nullptr;
  OverlayCloser overlayCloser;
  std::function<bool()> mouseOverHud;

  void onKeyDown(const KeyDownEvent& e);
  void onKeyUp(const KeyUpEvent& e);
  void onMouseMove(const MouseMoveEvent& e);
  void onMouseButton(const MouseButtonEvent& e);
  void onUpdate(const UpdateEvent& e);
};
