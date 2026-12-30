#pragma once

#include <functional>

#include "AimedCast.h"
#include "CollisionDebugRenderer.h"
#include "EventBus.h"
#include "GameState.h"
#include "MusicZoneDebugRenderer.h"
#include "ObjectiveDebugRenderer.h"
#include "TitleScreen.h"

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
  // Called every update with whether the cursor should be kept inside the
  // window: playing with the camera unlocked (the screen edges scroll it),
  // not in a menu, not paused. The window applies it only while focused.
  // Optional (tests and headless have no window).
  void setMouseConfine(std::function<void(bool)> confine) {
    mouseConfine = std::move(confine);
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
  AimedCast aimedCast;  // an ability showing its shape until a click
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
  std::function<void(bool)> mouseConfine;

  void onKeyDown(const KeyDownEvent& e);
  void onKeyUp(const KeyUpEvent& e);
  void onMouseMove(const MouseMoveEvent& e);
  void onMouseButton(const MouseButtonEvent& e);
  void onUpdate(const UpdateEvent& e);

  // --- Game controller -------------------------------------------------
  //
  //   Left stick / D-pad   move (8-way)
  //   Right stick          aim (aim follows movement while it is at rest)
  //   RT  LT               Primary, Secondary        (LMB, RMB)
  //   RB  LB               Special, Core             (Q, E)
  //   A                    Mobility                  (SHIFT)
  //   X                    Interact                  (F)
  //   Start                Pause                     (ESC)
  //   Back                 Suit infusions            (B)
  //   Y (hold)             Scoreboard                (TAB)
  // A twelve-slot hero (PadState::twelveSlot) has this instead:
  //   RT                   auto-attack
  //   LT (held)            Shift: every button below gives its Shift version
  //   X Y B                Q W E        A  D        RB  R        LB  F
  //   D-pad down           Interact (the D-pad's other three still walk)
  //   Back (tap / hold)    Suit infusions / Scoreboard
  //   Right stick click    Inventory                 (I)
  //
  // In menus the controller navigates instead (D-pad / stick, A, B).
  Title::RecapGate recapGate;  // ... and the recap after an ending
  Title::PressGate titleGate;  // when the title may be pressed through
  uint32_t padHeld = 0;        // PadBit mask of buttons / triggers held now
  uint32_t padStale = 0;       // held since a menu: ignored until released
  float padLeftX = 0.0f, padLeftY = 0.0f;
  float padRightX = 0.0f, padRightY = 0.0f;
  int padMenuX = 0, padMenuY = 0;  // left stick as a D-pad, for menus
  // Twelve-slot kits: Back is a tap (suit screen) or a hold (scoreboard).
  bool padBackPending = false;
  float padBackHeldMs = 0.0f;
  float padAimX = 0.0f;  // aim offset from the hero, world px
  float padAimY = 0.0f;

  void onControllerButton(const ControllerButtonEvent& e);
  void onControllerAxis(const ControllerAxisEvent& e);
  void padPress(uint32_t bit);
  void padMenuKey(SDL_Keycode key);
  bool padGameplayActive() const;
  void padMoveDirection(float& x, float& y) const;
};
