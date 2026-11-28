#include "InputSystem.h"

#include "Camera.h"
#include "ClickOrders.h"
#include "ClientPrediction.h"
#include "GameStateManager.h"
#include "Logger.h"
#include "NetworkProtocol.h"
#include "Player.h"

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

  // TitleScreen: any key advances to character select
  if (currentState == GameState::TitleScreen) {
    gsm.transitionTo(GameState::CharacterSelect);
    return;
  }

  // CharacterSelect: ESC returns to title screen
  if (currentState == GameState::CharacterSelect) {
    if (e.key == SDLK_ESCAPE) {
      gsm.transitionTo(GameState::TitleScreen);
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
      EventBus::instance().publish(InteractInputEvent{});
    }
  }

  if (!modern) {
    // Classic: the mouse walks. A waits for the click that aims an
    // attack-move, S stops, W is the ability RMB used to cast.
    if (e.key == SDLK_a) attackMoveArmed = true;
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
  if (left) lmbHeld = e.down && playing;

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

void InputSystem::onUpdate(const UpdateEvent& e) {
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

  EventBus::instance().publish(input);
}
