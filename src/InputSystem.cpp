#include "InputSystem.h"

#include <algorithm>
#include <cmath>

#include "Camera.h"
#include "CameraMoment.h"
#include "CharacterSelectionState.h"
#include "ClickOrders.h"
#include "ClientPrediction.h"
#include "GameStateManager.h"
#include "HeroTutorial.h"
#include "KeyCapture.h"
#include "Logger.h"
#include "NetworkProtocol.h"
#include "PadState.h"
#include "Player.h"
#include "RunRecapStore.h"
#include "TitleScreen.h"

namespace {

// Controller buttons and triggers as one held-state mask.
namespace PadBit {
constexpr uint32_t A = 1u << 0;
constexpr uint32_t B = 1u << 1;
constexpr uint32_t X = 1u << 2;
constexpr uint32_t Y = 1u << 3;
constexpr uint32_t LB = 1u << 4;
constexpr uint32_t RB = 1u << 5;
constexpr uint32_t LT = 1u << 6;
constexpr uint32_t RT = 1u << 7;
constexpr uint32_t Start = 1u << 8;
constexpr uint32_t Back = 1u << 9;
constexpr uint32_t Up = 1u << 10;
constexpr uint32_t Down = 1u << 11;
constexpr uint32_t Left = 1u << 12;
constexpr uint32_t Right = 1u << 13;
constexpr uint32_t R3 = 1u << 14;  // right stick click
}  // namespace PadBit

constexpr float PAD_MOVE_DEADZONE = 0.40f;    // left stick, to start moving
constexpr float PAD_AIM_DEADZONE = 0.30f;     // right stick, to take the aim
constexpr float PAD_TRIGGER_PRESSED = 0.50f;  // trigger travel that counts
constexpr float PAD_MENU_FLICK = 0.60f;       // left stick as a menu D-pad
// How far from the hero the aim point sits (world pixels): the right stick
// reaches from MIN at the deadzone to the hero's own reach at full tilt
// (PadState::aimReach); aiming by moving uses a fixed distance.
constexpr float PAD_AIM_MIN = 110.0f;
constexpr float PAD_AIM_MOVING = 200.0f;
// Twelve-slot kits: Back held this long is the scoreboard, a shorter tap is
// the suit screen.
constexpr float PAD_BACK_HOLD_MS = 250.0f;
// sin(22.5 deg): splits the stick circle into eight equal move sectors.
constexpr float PAD_SECTOR = 0.3827f;

uint32_t padBitForButton(uint8_t button) {
  switch (button) {
    case SDL_CONTROLLER_BUTTON_A:
      return PadBit::A;
    case SDL_CONTROLLER_BUTTON_B:
      return PadBit::B;
    case SDL_CONTROLLER_BUTTON_X:
      return PadBit::X;
    case SDL_CONTROLLER_BUTTON_Y:
      return PadBit::Y;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
      return PadBit::LB;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
      return PadBit::RB;
    case SDL_CONTROLLER_BUTTON_START:
      return PadBit::Start;
    case SDL_CONTROLLER_BUTTON_BACK:
      return PadBit::Back;
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
      return PadBit::Up;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
      return PadBit::Down;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
      return PadBit::Left;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
      return PadBit::Right;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK:
      return PadBit::R3;
    default:
      return 0;
  }
}

}  // namespace

InputSystem::InputSystem(ClientPrediction* clientPrediction,
                         CollisionDebugRenderer* collisionDebugRenderer,
                         MusicZoneDebugRenderer* musicZoneDebugRenderer,
                         ObjectiveDebugRenderer* objectiveDebugRenderer)
    : moveLeft(false),
      moveRight(false),
      moveUp(false),
      moveDown(false),
      interactHeld(false),
      inputSequence(0),
      clientPrediction(clientPrediction),
      collisionDebugRenderer(collisionDebugRenderer),
      musicZoneDebugRenderer(musicZoneDebugRenderer),
      objectiveDebugRenderer(objectiveDebugRenderer) {
  // Subscribe to key events
  EventBus::instance().subscribe<KeyDownEvent>(
      [this](const KeyDownEvent& e) { onKeyDown(e); });

  EventBus::instance().subscribe<KeyUpEvent>(
      [this](const KeyUpEvent& e) { onKeyUp(e); });

  EventBus::instance().subscribe<MouseMoveEvent>(
      [this](const MouseMoveEvent& e) { onMouseMove(e); });
  EventBus::instance().subscribe<MouseButtonEvent>(
      [this](const MouseButtonEvent& e) { onMouseButton(e); });

  EventBus::instance().subscribe<ControllerButtonEvent>(
      [this](const ControllerButtonEvent& e) { onControllerButton(e); });
  EventBus::instance().subscribe<ControllerAxisEvent>(
      [this](const ControllerAxisEvent& e) { onControllerAxis(e); });
  EventBus::instance().subscribe<ControllerDisconnectedEvent>(
      [this](const ControllerDisconnectedEvent&) {
        // Unplugged mid-press: nothing stays held.
        padHeld = 0;
        padStale = 0;
        padLeftX = padLeftY = padRightX = padRightY = 0.0f;
        padMenuX = padMenuY = 0;
        PadState::holding = false;
        PadState::scoreboardHeld = false;
        PadState::ltHeld = false;
        padBackPending = false;
        padBackHeldMs = 0.0f;
      });

  // Subscribe to update events to publish input state
  EventBus::instance().subscribe<UpdateEvent>(
      [this](const UpdateEvent& e) { onUpdate(e); });

  EventBus::instance().subscribe<ControlSchemeChangedEvent>(
      [this](const ControlSchemeChangedEvent& e) {
        setModernControls(e.modern);
      });
}

void InputSystem::setModernControls(bool modernControls) {
  if (modern == modernControls) return;
  modern = modernControls;
  clearHeld();
  pendingOrder = static_cast<uint8_t>(Orders::Click::Stop);
  Logger::info(std::string("Controls: ") +
               (modern ? "modern (WASD)" : "classic (click to move)"));
}

void InputSystem::clearHeld() {
  moveLeft = moveRight = moveUp = moveDown = false;
  buttons = 0;
  rmbHeld = false;
  lmbHeld = false;
  attackMoveArmed = false;
  aimedCast.cancel();
  if (camera) camera->recentreHeld = false;
}

void InputSystem::onKeyDown(const KeyDownEvent& e) {
  GameStateManager& gsm = GameStateManager::instance();
  GameState currentState = gsm.getCurrentState();

  // Esc closes the top-most overlay before it means anything else.
  if (e.key == SDLK_ESCAPE && overlayCloser && overlayCloser(currentState)) {
    return;
  }
  // ...then puts away an attack-move that is waiting for its click.
  if (e.key == SDLK_ESCAPE && attackMoveArmed &&
      currentState == GameState::Playing) {
    attackMoveArmed = false;
    return;
  }
  // ...or an aimed ability.
  if (e.key == SDLK_ESCAPE && aimedCast.armed &&
      currentState == GameState::Playing) {
    aimedCast.cancel();
    return;
  }

  // TitleScreen: any key (or pad button, which arrives as Enter) moves on.
  // Not a modifier on its own, and not in the first moments: a key still
  // down from launching the game.
  if (currentState == GameState::TitleScreen) {
    if (!titleGate.accepts(e.key)) return;
    switch (Title::pressDestination(Title::firstBoot())) {
      case Title::Destination::HomeScreen:
        // The ending's title goes to the run recap first, if this client
        // has one; everything else goes home.
        gsm.transitionTo(RunRecap::recapNext() ? GameState::RunRecap
                                               : GameState::MainMenu);
        break;
      case Title::Destination::CrashIntro:
        // First boot: no menus. The pick starts the match on the server in
        // this process, which opens with the crash (MatchDirector).
        Title::startTutorial();
        CharacterSelectionState::instance().setSelectedCharacter(
            Arena::CharacterId::Wade);
        gsm.transitionTo(GameState::Playing);
        break;
    }
    return;
  }

  // RunRecap: any button goes home, after the guard. The server has been told
  // already (the press on the title); this screen only reads.
  if (currentState == GameState::RunRecap) {
    if (!recapGate.accepts(e.key)) return;
    RunRecap::shown();
    gsm.transitionTo(GameState::MainMenu);
    return;
  }

  // CharacterSelect: ESC returns to the home screen
  if (currentState == GameState::CharacterSelect) {
    if (e.key == SDLK_ESCAPE) {
      gsm.transitionTo(GameState::MainMenu);
    }
    return;  // All other input handled by ImGui clicks
  }

  // ESC: Toggle pause (Playing <-> Paused); also closes the inventory
  if (e.key == SDLK_ESCAPE) {
    if (currentState == GameState::Playing) {
      // Clear movement state and reset animation to idle when pausing
      clearHeld();
      if (clientPrediction) {
        Player& localPlayer = clientPrediction->getLocalPlayerMutable();
        localPlayer.getAnimationController()->updateAnimationState(0.0f, 0.0f);
      }
      gsm.transitionTo(GameState::Paused);
    } else if (currentState == GameState::Paused ||
               currentState == GameState::Inventory) {
      gsm.transitionTo(GameState::Playing);
    }
    return;
  }

  // I: Toggle inventory (Playing/Paused <-> Inventory)
  if (e.key == SDLK_i) {
    if (currentState == GameState::Inventory) {
      gsm.transitionTo(GameState::Playing);
    } else if (currentState == GameState::Playing ||
               currentState == GameState::Paused) {
      // Clear movement state and reset animation to idle when opening inventory
      clearHeld();
      if (clientPrediction) {
        Player& localPlayer = clientPrediction->getLocalPlayerMutable();
        localPlayer.getAnimationController()->updateAnimationState(0.0f, 0.0f);
      }
      gsm.transitionTo(GameState::Inventory);
    }
    return;
  }

  // Toggle all debug renderers with F1
  if (e.key == SDLK_F1) {
    if (collisionDebugRenderer) {
      collisionDebugRenderer->toggle();
      Logger::info(
          "Collision debug: " +
          std::string(collisionDebugRenderer->isEnabled() ? "ON" : "OFF"));
    }
    if (musicZoneDebugRenderer) {
      musicZoneDebugRenderer->toggle();
      Logger::info(
          "Music zone debug: " +
          std::string(musicZoneDebugRenderer->isEnabled() ? "ON" : "OFF"));
    }
    if (objectiveDebugRenderer) {
      objectiveDebugRenderer->toggle();
      Logger::info(
          "Objective debug: " +
          std::string(objectiveDebugRenderer->isEnabled() ? "ON" : "OFF"));
    }
  }

  // Toggle mute with M or F2
  if (e.key == SDLK_m || e.key == SDLK_F2) {
    EventBus::instance().publish(ToggleMuteEvent{});
  }

  // Only process game input during Playing state
  if (currentState != GameState::Playing) {
    return;
  }

  // Playing on the keyboard hands the aim back to the mouse.
  PadState::active = false;

  // Y: lock / unlock the camera.
  if (e.key == SDLK_y && camera) {
    camera->toggleMode();
    buttons &= ~InputButtons::Primary;  // Space may have been attacking
    Logger::info(std::string("Camera: ") +
                 (camera->isLocked() ? "locked" : "unlocked"));
  }

  // Abilities: LMB / RMB come from the mouse; these are the keyboard ones.
  if (e.key == SDLK_q) buttons |= InputButtons::Special;
  if (e.key == SDLK_LSHIFT) buttons |= InputButtons::Mobility;
  if (e.key == SDLK_e) buttons |= InputButtons::Core;
  // MPLUS_SPIKE.md: R is the ultimate, F a nine-slot kit's core (F also
  // still interacts), D Flash (classic only: D walks in modern).
  if (e.key == SDLK_r) buttons |= InputButtons::Ultimate;
  if (e.key == SDLK_f) buttons |= InputButtons::CoreF;
  if (e.key == SDLK_d && !modern) buttons |= InputButtons::Flash;
  // Space: with the camera locked it doubles as the basic attack (for
  // trackpads); with the camera unlocked it brings the camera back to your
  // hero for as long as it is held (Controls/HUD doc).
  if (e.key == SDLK_SPACE) {
    if (camera && !camera->isLocked()) {
      camera->recentreHeld = true;
    } else {
      buttons |= InputButtons::Primary;
    }
  }

  // Tab: select the next enemy near you (both schemes).
  if (e.key == SDLK_TAB) {
    pendingOrder = static_cast<uint8_t>(Orders::Click::CycleTarget);
  }

  // Interact input (F key) - for objectives
  if (e.key == SDLK_f) {
    if (!interactHeld) {
      interactHeld = true;
      // A camera moment holds the crew: this press is not kept for later.
      if (!CameraMoments::Viewer::inputHeld()) {
        EventBus::instance().publish(InteractInputEvent{});
      }
    }
  }

  if (!modern) {
    // Classic: the mouse walks. A waits for the click that aims an
    // attack-move, S stops, W is the ability RMB used to cast.
    if (e.key == SDLK_a) attackMoveArmed = true;
    if (e.key == SDLK_a || e.key == SDLK_s) aimedCast.cancel();
    if (e.key == SDLK_s) {
      attackMoveArmed = false;
      pendingOrder = static_cast<uint8_t>(Orders::Click::Stop);
    }
    if (e.key == SDLK_w) buttons |= InputButtons::Secondary;
    return;
  }

  if (e.key == SDLK_a || e.key == SDLK_LEFT) moveLeft = true;
  if (e.key == SDLK_d || e.key == SDLK_RIGHT) moveRight = true;
  if (e.key == SDLK_w || e.key == SDLK_UP) moveUp = true;
  if (e.key == SDLK_s || e.key == SDLK_DOWN) moveDown = true;
}

void InputSystem::onKeyUp(const KeyUpEvent& e) {
  // Only process game input during Playing state
  if (GameStateManager::instance().getCurrentState() != GameState::Playing) {
    return;
  }

  if (modern) {
    if (e.key == SDLK_a || e.key == SDLK_LEFT) moveLeft = false;
    if (e.key == SDLK_d || e.key == SDLK_RIGHT) moveRight = false;
    if (e.key == SDLK_w || e.key == SDLK_UP) moveUp = false;
    if (e.key == SDLK_s || e.key == SDLK_DOWN) moveDown = false;
  } else if (e.key == SDLK_w) {
    buttons &= ~InputButtons::Secondary;
  }
  if (e.key == SDLK_f) interactHeld = false;
  if (e.key == SDLK_q) buttons &= ~InputButtons::Special;
  if (e.key == SDLK_LSHIFT) buttons &= ~InputButtons::Mobility;
  if (e.key == SDLK_e) buttons &= ~InputButtons::Core;
  if (e.key == SDLK_r) buttons &= ~InputButtons::Ultimate;
  if (e.key == SDLK_f) buttons &= ~InputButtons::CoreF;
  if (e.key == SDLK_d) buttons &= ~InputButtons::Flash;
  if (e.key == SDLK_SPACE) {
    buttons &= ~InputButtons::Primary;
    if (camera) camera->recentreHeld = false;
  }
}

void InputSystem::onMouseMove(const MouseMoveEvent& e) {
  mouseX = e.x;
  mouseY = e.y;
}

void InputSystem::onMouseButton(const MouseButtonEvent& e) {
  mouseX = e.x;
  mouseY = e.y;
  bool playing =
      GameStateManager::instance().getCurrentState() == GameState::Playing;
  bool left = e.button == SDL_BUTTON_LEFT;
  bool right = e.button == SDL_BUTTON_RIGHT;
  if (!left && !right) return;
  // A press on the HUD (a crew frame, a menu) is the HUD's, not an order.
  // Releases always go through, so nothing stays held.
  if (e.down && mouseOverHud && mouseOverHud()) return;
  if (right && e.down && playing && KeyCapture::onRightClick &&
      KeyCapture::onRightClick()) {
    rmbHeld = false;
    return;
  }
  if (e.down && playing && aimedCast.armed) {
    // The click an aimed ability was waiting for; nothing else gets it. The
    // right button puts it away, and in classic still walks.
    PadState::active = false;
    if (left) {
      aimedCast.click();
      return;
    }
    aimedCast.cancel();
    if (modern) return;
  }
  if (left) lmbHeld = e.down && playing;
  // Any click while playing hands the aim back to the mouse (controller).
  if (e.down && playing) PadState::active = false;

  if (!modern && right) {
    // Classic RMB: move, or attack the enemy under the cursor. Held, the
    // move point follows the cursor.
    rmbHeld = e.down && playing;
    if (rmbHeld) {
      attackMoveArmed = false;
      pendingOrder = static_cast<uint8_t>(Orders::Click::Smart);
    }
    return;
  }
  if (!modern && left && e.down && playing && attackMoveArmed) {
    // The click an attack-move was waiting for. Not a cast.
    attackMoveArmed = false;
    pendingOrder = static_cast<uint8_t>(Orders::Click::AttackMove);
    return;
  }

  // LMB in both schemes, RMB in modern: ability buttons. LMB is also a
  // primary click: classic selects what is under the cursor, modern attacks
  // (ClientPrediction decides). Characters whose LMB is not an auto-attack
  // yet also cast it, through the button.
  uint8_t bit = left ? InputButtons::Primary : InputButtons::Secondary;
  if (!e.down) {
    buttons &= ~bit;
    return;
  }
  // Only start abilities while actually playing (not in menus).
  if (playing) {
    buttons |= bit;
    if (left) pendingOrder = static_cast<uint8_t>(Orders::Click::Primary);
  }
}

// ---------------------------------------------------------------------------
// Game controller
// ---------------------------------------------------------------------------

// The controller drives the hero only while the game is being played and no
// panel is open over it; otherwise it drives the menu.
bool InputSystem::padGameplayActive() const {
  return GameStateManager::instance().getCurrentState() == GameState::Playing &&
         !PadState::overlayOpen;
}

// A menu key press on behalf of the controller. Goes through the event bus
// so every keyboard listener (this system, the UI) reacts as if it was typed.
void InputSystem::padMenuKey(SDL_Keycode key) {
  EventBus::instance().publish(KeyDownEvent{key});
}

void InputSystem::onControllerButton(const ControllerButtonEvent& e) {
  const uint32_t bit = padBitForButton(e.button);
  if (bit == 0) return;
  if (!e.down) {
    // Always take releases so a held button can never get stuck.
    padHeld &= ~bit;
    padStale &= ~bit;
    if (bit == PadBit::Back && padBackPending) {
      padBackPending = false;
      if (padBackHeldMs < PAD_BACK_HOLD_MS) {
        PadState::toggleSuitRequested = true;
      }
    }
    return;
  }
  padHeld |= bit;
  padPress(bit);
}

void InputSystem::onControllerAxis(const ControllerAxisEvent& e) {
  auto trigger = [this](uint32_t bit, float value) {
    const bool wasDown = (padHeld & bit) != 0;
    const bool down = value > PAD_TRIGGER_PRESSED;
    if (down == wasDown) return;
    if (down) {
      padHeld |= bit;
      padPress(bit);
    } else {
      padHeld &= ~bit;
      padStale &= ~bit;
    }
  };

  switch (e.axis) {
    case SDL_CONTROLLER_AXIS_LEFTX:
      padLeftX = e.value;
      break;
    case SDL_CONTROLLER_AXIS_LEFTY:
      padLeftY = e.value;
      break;
    case SDL_CONTROLLER_AXIS_RIGHTX:
      padRightX = e.value;
      break;
    case SDL_CONTROLLER_AXIS_RIGHTY:
      padRightY = e.value;
      break;
    case SDL_CONTROLLER_AXIS_TRIGGERLEFT:
      trigger(PadBit::LT, e.value);
      return;
    case SDL_CONTROLLER_AXIS_TRIGGERRIGHT:
      trigger(PadBit::RT, e.value);
      return;
    default:
      return;
  }

  // In menus a flick of the left stick is a D-pad press.
  const int menuX =
      padLeftX > PAD_MENU_FLICK ? 1 : (padLeftX < -PAD_MENU_FLICK ? -1 : 0);
  const int menuY =
      padLeftY > PAD_MENU_FLICK ? 1 : (padLeftY < -PAD_MENU_FLICK ? -1 : 0);
  const GameState state = GameStateManager::instance().getCurrentState();
  if (state == GameState::CharacterSelect) {
    if (menuX != padMenuX && menuX != 0) {
      padMenuKey(menuX > 0 ? SDLK_RIGHT : SDLK_LEFT);
    }
    if (menuY != padMenuY && menuY != 0) {
      padMenuKey(menuY > 0 ? SDLK_DOWN : SDLK_UP);
    }
  }
  padMenuX = menuX;
  padMenuY = menuY;

  // Pushing a stick while playing makes the controller the aiming device.
  if (padGameplayActive() &&
      (std::hypot(padLeftX, padLeftY) > PAD_MOVE_DEADZONE ||
       std::hypot(padRightX, padRightY) > PAD_AIM_DEADZONE)) {
    PadState::active = true;
  }
}

// A controller button (or trigger) went down.
void InputSystem::padPress(uint32_t bit) {
  GameStateManager& gsm = GameStateManager::instance();
  const GameState state = gsm.getCurrentState();

  if (!padGameplayActive()) {
    // Whatever is held when the game resumes must be pressed again: the A
    // that confirmed a menu is not also a dash.
    padStale |= bit;
  }

  // The lost-connection panel owns the pad: A tries again, B goes to the
  // menu, nothing reaches the hero, the pause menu or the suit screen.
  if (PadState::reconnectPanel != 0 && showsMatchWorld(state)) {
    PadState::active = true;  // the panel shows the pad's buttons
    if (PadState::reconnectPanel == 2) {
      if (bit == PadBit::A) PadState::reconnectChoice = 1;
      if (bit == PadBit::B) PadState::reconnectChoice = 2;
    }
    return;
  }

  switch (state) {
    case GameState::TitleScreen:
    case GameState::RunRecap:
      padMenuKey(SDLK_RETURN);  // any button starts, or goes home
      return;

    case GameState::CharacterSelect:
      if (bit == PadBit::Left) padMenuKey(SDLK_LEFT);
      if (bit == PadBit::Right) padMenuKey(SDLK_RIGHT);
      if (bit == PadBit::Up) padMenuKey(SDLK_UP);
      if (bit == PadBit::Down) padMenuKey(SDLK_DOWN);
      if (bit == PadBit::X) padMenuKey(SDLK_SPACE);  // preview
      if (bit == PadBit::A || bit == PadBit::Start) padMenuKey(SDLK_RETURN);
      if (bit == PadBit::B) padMenuKey(SDLK_ESCAPE);
      return;

    case GameState::Paused:
      // The buttons themselves are ImGui gamepad navigation (UISystem).
      if (bit == PadBit::Start || bit == PadBit::B) padMenuKey(SDLK_ESCAPE);
      return;

    case GameState::Inventory:
      if (bit == PadBit::B || bit == PadBit::Start || bit == PadBit::R3) {
        padMenuKey(SDLK_i);
      }
      return;

    case GameState::MainMenu:
      // The tiles are ImGui gamepad navigation (UISystem); B closes a panel
      // opened from one.
      if (bit == PadBit::B) padMenuKey(SDLK_ESCAPE);
      return;

    case GameState::Playing:
      break;
  }

  if (bit == PadBit::Start) {
    padMenuKey(SDLK_ESCAPE);
    return;
  }
  if (PadState::overlayOpen) {
    // Suit screen / end screen: ImGui navigation has the buttons. Back or B
    // closes the suit screen.
    if (bit == PadBit::Back || bit == PadBit::B) {
      PadState::toggleSuitRequested = true;
    }
    return;
  }

  PadState::active = true;
  if (bit == PadBit::Back) {
    if (PadState::twelveSlot) {
      // Decided on release: a tap is the suit, a hold is the scoreboard.
      padBackPending = true;
      padBackHeldMs = 0.0f;
    } else {
      PadState::toggleSuitRequested = true;
    }
  }
  // Inventory is on a stick click, out of the way: it stops your hero, so
  // it must not be easy to hit by accident in a fight.
  if (bit == PadBit::R3) padMenuKey(SDLK_i);
  // Twelve-slot kits spend X on Q; interact is the D-pad's down.
  if (bit == (PadState::twelveSlot ? PadBit::Down : PadBit::X) &&
      !CameraMoments::Viewer::inputHeld()) {
    EventBus::instance().publish(InteractInputEvent{});
  }
}

// Where the controller wants to walk: D-pad first, then the left stick.
// Zero when neither is pushed; otherwise a unit vector.
void InputSystem::padMoveDirection(float& x, float& y) const {
  x = 0.0f;
  y = 0.0f;
  const uint32_t held = padHeld & ~padStale;
  if (held & PadBit::Left) x -= 1.0f;
  if (held & PadBit::Right) x += 1.0f;
  if (held & PadBit::Up) y -= 1.0f;
  // On a twelve-slot kit D-pad down interacts instead of walking south.
  if ((held & PadBit::Down) && !PadState::twelveSlot) y += 1.0f;
  if (x == 0.0f && y == 0.0f &&
      std::hypot(padLeftX, padLeftY) > PAD_MOVE_DEADZONE) {
    x = padLeftX;
    y = padLeftY;
  }
  const float length = std::hypot(x, y);
  if (length > 0.0f) {
    x /= length;
    y /= length;
  }
}

void InputSystem::onUpdate(const UpdateEvent& e) {
  if (GameStateManager::instance().getCurrentState() ==
      GameState::TitleScreen) {
    titleGate.tick(e.deltaTime);
  } else {
    titleGate.reset();
  }
  if (GameStateManager::instance().getCurrentState() == GameState::RunRecap) {
    recapGate.tick(e.deltaTime);
  } else {
    recapGate.reset();
  }
  // Buttons held through a menu do nothing until they are released.
  if (!padGameplayActive()) padStale |= padHeld;
  PadState::holding =
      padHeld != 0 || std::hypot(padLeftX, padLeftY) > PAD_MOVE_DEADZONE;
  if (padBackPending) {
    if ((padHeld & PadBit::Back) != 0 && padGameplayActive()) {
      padBackHeldMs += e.deltaTime;
    } else {
      padBackPending = false;  // a menu opened over it: not a tap
    }
  }
  PadState::scoreboardHeld =
      PadState::twelveSlot
          ? (padBackPending && padBackHeldMs >= PAD_BACK_HOLD_MS)
          : (padHeld & PadBit::Y) != 0;
  PadState::ltHeld = false;

  // Keep the cursor in the window while the unlocked camera is scrolled by
  // it. Menus, pause and the title screen are not that: the cursor is free.
  if (mouseConfine) {
    mouseConfine(GameStateManager::instance().getCurrentState() ==
                     GameState::Playing &&
                 camera && !camera->scripted && !camera->isLocked());
  }

  // Only publish input during Playing state
  if (GameStateManager::instance().getCurrentState() != GameState::Playing) {
    return;
  }

  // Unlocked camera: the cursor pans it from the screen edges. Not while
  // the cursor is outside the window, or the view would drift on its own.
  if (camera && SDL_GetMouseFocus() != nullptr) {
    camera->pan(mouseX, mouseY, e.deltaTime / 1000.0f);
  }

  // Publish input state every frame
  LocalInputEvent input;
  input.moveLeft = moveLeft;
  input.moveRight = moveRight;
  input.moveUp = moveUp;
  input.moveDown = moveDown;
  input.inputSequence = inputSequence++;
  input.buttons = buttons;
  input.mouseX = mouseX;
  input.mouseY = mouseY;
  input.modernControls = modern;
  input.attackMoveArmed = attackMoveArmed;
  input.lmbHeld = lmbHeld;
  input.order = pendingOrder;
  if (input.order == 0 && rmbHeld && !modern) {
    input.order = static_cast<uint8_t>(Orders::Click::MoveHold);
  }
  pendingOrder = 0;

  if (padGameplayActive()) {
    const uint32_t held = padHeld & ~padStale;
    if (held & PadBit::RT) input.buttons |= InputButtons::Primary;
    if (PadState::twelveSlot) {
      // Q W E / D / R / F on the face buttons and shoulders; LT is Shift.
      if (held & PadBit::LT) {
        input.buttons |= InputButtons::Mobility;
        PadState::ltHeld = true;
      }
      if (held & PadBit::X) input.buttons |= InputButtons::Special;
      if (held & PadBit::Y) input.buttons |= InputButtons::Secondary;
      if (held & PadBit::B) input.buttons |= InputButtons::Core;
      if (held & PadBit::A) input.buttons |= InputButtons::Flash;
      if (held & PadBit::RB) input.buttons |= InputButtons::Ultimate;
      if (held & PadBit::LB) input.buttons |= InputButtons::CoreF;
    } else {
      if (held & PadBit::LT) input.buttons |= InputButtons::Secondary;
      if (held & PadBit::RB) input.buttons |= InputButtons::Special;
      if (held & PadBit::LB) input.buttons |= InputButtons::Core;
      if (held & PadBit::A) input.buttons |= InputButtons::Mobility;
    }

    // Movement is 8-way on the wire: snap the stick to the nearest sector.
    float moveX, moveY;
    padMoveDirection(moveX, moveY);
    if (moveX < -PAD_SECTOR) input.moveLeft = true;
    if (moveX > PAD_SECTOR) input.moveRight = true;
    if (moveY < -PAD_SECTOR) input.moveUp = true;
    if (moveY > PAD_SECTOR) input.moveDown = true;

    // Aim: the right stick when it is pushed, otherwise the way you walk,
    // otherwise wherever you aimed last.
    const float aimTilt = std::hypot(padRightX, padRightY);
    if (aimTilt > PAD_AIM_DEADZONE) {
      const float reach = std::min(
          1.0f, (aimTilt - PAD_AIM_DEADZONE) / (1.0f - PAD_AIM_DEADZONE));
      // Full tilt is as far as this hero's longest placed ability lands.
      const float aimMax = std::max(PAD_AIM_MIN, PadState::aimReach);
      const float distance = PAD_AIM_MIN + (aimMax - PAD_AIM_MIN) * reach;
      padAimX = padRightX / aimTilt * distance;
      padAimY = padRightY / aimTilt * distance;
    } else if (moveX != 0.0f || moveY != 0.0f) {
      padAimX = moveX * PAD_AIM_MOVING;
      padAimY = moveY * PAD_AIM_MOVING;
    } else if (padAimX == 0.0f && padAimY == 0.0f) {
      padAimY = PAD_AIM_MOVING;  // never aimed yet: face the camera
    }
  }
  if (PadState::active) {
    input.padAim = true;
    input.padAimX = padAimX;
    input.padAimY = padAimY;
    // A controller plays the modern scheme (issue #88: "WASD and
    // controller"): the stick walks, the attack trigger auto-attacks.
    input.modernControls = true;
    input.attackMoveArmed = false;
    if (input.order == static_cast<uint8_t>(Orders::Click::MoveHold)) {
      input.order = 0;
    }
  }

  // Chain Drag shows its cone first and is cast by the click.
  if (clientPrediction) {
    const Player& me = clientPrediction->getLocalPlayer();
    if (me.characterId == Arena::CharacterId::Volgore) {
      // While a tutorial is showing them, only when it asks for it.
      const HeroTutorial::View& lesson = HeroTutorial::view();
      const bool asked =
          !HeroTutorial::guided() ||
          (lesson.slot == AimedCast::SLOT &&
           (HeroTutorial::frozen() || lesson.phase == HeroTutorial::Phase::Do));
      const bool can =
          me.isAlive() && asked && me.cooldownMs[AimedCast::SLOT] <= 0.0f;
      const bool was = aimedCast.armed;
      const bool pressing = aimedCast.pressing();
      input.buttons =
          aimedCast.filter(input.buttons, can, PadState::active, e.deltaTime);
      // A tutorial that is still frozen did not take the click (the cone
      // missed someone it is about): they go on aiming.
      const bool waiting =
          HeroTutorial::guided() && HeroTutorial::frozen() && asked;
      if (pressing && waiting) {
        input.castArmed = true;
        if (!aimedCast.pressing() && !PadState::active) aimedCast.armed = true;
      }
      if (aimedCast.armed && !was) attackMoveArmed = false;
    } else {
      aimedCast = AimedCast{};
    }
  }
  input.castArmed = input.castArmed || aimedCast.armed;
  if (aimedCast.armed) input.attackMoveArmed = false;

  // A scripted camera moment (CameraMoment.h) holds the crew's input: keys,
  // mouse and pad alike are neutral while it runs, and what was held when it
  // ends stays dead until let go.
  if (CameraMoments::Viewer* moment = CameraMoments::Viewer::installed) {
    if (moment->holdingInput()) {
      pendingOrder = 0;
      attackMoveArmed = false;
      aimedCast.cancel();
      input.castArmed = false;
    }
    moment->filterInput(input);
  }

  // A hero's tutorial keeps the hero where the lesson put them, so the client
  // must not walk them either.
  if (HeroTutorial::standing()) {
    input.moveLeft = input.moveRight = input.moveUp = input.moveDown = false;
  }

  EventBus::instance().publish(input);
}
