#include <cmath>
#include <SDL2/SDL.h>

#include <vector>

#include "Camera.h"
#include "ClickOrders.h"
#include "GameStateManager.h"
#include "InputSystem.h"
#include "Logger.h"
#include "PadAim.h"
#include "PadState.h"
#include "RunRecapStore.h"
#include "TitleScreen.h"
#include "test_utils.h"

TEST(InputSystem_KeyBindings) {
  // Set game state to Playing so InputSystem processes key events
  GameStateManager::instance().transitionTo(GameState::Playing);
  struct KeyTest {
    int sdlKey;
    bool* flagPtr(LocalInputEvent& e) const {
      if (sdlKey == SDLK_w || sdlKey == SDLK_UP) return &e.moveUp;
      if (sdlKey == SDLK_s || sdlKey == SDLK_DOWN) return &e.moveDown;
      if (sdlKey == SDLK_a || sdlKey == SDLK_LEFT) return &e.moveLeft;
      if (sdlKey == SDLK_d || sdlKey == SDLK_RIGHT) return &e.moveRight;
      return nullptr;
    }
  };

  KeyTest keys[] = {{SDLK_w}, {SDLK_UP},   {SDLK_s}, {SDLK_DOWN},
                    {SDLK_a}, {SDLK_LEFT}, {SDLK_d}, {SDLK_RIGHT}};

  for (const auto& keyTest : keys) {
    resetEventBus();
    InputSystem inputSystem(nullptr, nullptr, nullptr);
    inputSystem.setModernControls(true);  // WASD walks in modern only

    LocalInputEvent downEvent =
        publishKeyAndUpdate(inputSystem, keyTest.sdlKey, true);
    assert(*keyTest.flagPtr(downEvent) == true);

    resetEventBus();
    InputSystem inputSystem2(nullptr, nullptr, nullptr);
    inputSystem2.setModernControls(true);
    LocalInputEvent upEvent =
        publishKeyAndUpdate(inputSystem2, keyTest.sdlKey, false);
    assert(*keyTest.flagPtr(upEvent) == false);
  }
}

TEST(InputSystem_AllDirections) {
  resetEventBus();
  GameStateManager::instance().transitionTo(GameState::Playing);
  InputSystem inputSystem(nullptr, nullptr, nullptr);
  inputSystem.setModernControls(true);

  EventBus::instance().publish(KeyDownEvent{SDLK_w});
  EventBus::instance().publish(KeyDownEvent{SDLK_a});
  EventBus::instance().publish(KeyDownEvent{SDLK_s});
  EventBus::instance().publish(KeyDownEvent{SDLK_d});

  LocalInputEvent capturedEvent;
  EventBus::instance().subscribe<LocalInputEvent>(
      [&](const LocalInputEvent& e) { capturedEvent = e; });

  EventBus::instance().publish(UpdateEvent{16.67f, 1});

  assert(capturedEvent.moveUp && capturedEvent.moveDown &&
         capturedEvent.moveLeft && capturedEvent.moveRight);
}

// Classic (the default): the mouse walks. WASD does not; A arms an
// attack-move for the next LMB, S stops, W is the second ability, RMB is a
// smart click and then drags the move point while held.
TEST(InputSystem_ClassicClickToMove) {
  resetEventBus();
  GameStateManager::instance().transitionTo(GameState::Playing);
  InputSystem inputSystem(nullptr, nullptr, nullptr);
  assert(!inputSystem.modernControls());

  LocalInputEvent last;
  EventBus::instance().subscribe<LocalInputEvent>(
      [&](const LocalInputEvent& e) { last = e; });
  auto update = [] { EventBus::instance().publish(UpdateEvent{16.67f, 1}); };
  using Orders::Click;
  auto order = [&] { return static_cast<Click>(last.order); };

  EventBus::instance().publish(KeyDownEvent{SDLK_d});
  update();
  assert(!last.moveRight && !last.modernControls);
  // Classic D is Flash (MPLUS_SPIKE.md).
  assert((last.buttons & InputButtons::Flash) != 0);
  EventBus::instance().publish(KeyUpEvent{SDLK_d});
  update();
  assert((last.buttons & InputButtons::Flash) == 0);

  // W: the ability that used to be on RMB.
  EventBus::instance().publish(KeyDownEvent{SDLK_w});
  update();
  assert(!last.moveUp && (last.buttons & InputButtons::Secondary) != 0);
  EventBus::instance().publish(KeyUpEvent{SDLK_w});
  update();
  assert((last.buttons & InputButtons::Secondary) == 0);

  // RMB: a smart click, then the move point follows while it is held. It
  // is not an ability button any more.
  EventBus::instance().publish(MouseButtonEvent{SDL_BUTTON_RIGHT, true, 10, 10});
  update();
  assert(order() == Click::Smart && last.buttons == 0);
  update();
  assert(order() == Click::MoveHold);
  EventBus::instance().publish(MouseButtonEvent{SDL_BUTTON_RIGHT, false, 10, 10});
  update();
  assert(order() == Click::None);

  // A, then LMB: an attack-move, not a cast.
  EventBus::instance().publish(KeyDownEvent{SDLK_a});
  update();
  assert(last.attackMoveArmed && !last.moveLeft);
  EventBus::instance().publish(MouseButtonEvent{SDL_BUTTON_LEFT, true, 10, 10});
  update();
  assert(order() == Click::AttackMove && !last.attackMoveArmed);
  assert((last.buttons & InputButtons::Primary) == 0);
  EventBus::instance().publish(MouseButtonEvent{SDL_BUTTON_LEFT, false, 10, 10});

  // A then RMB: the RMB wins and A is put away.
  EventBus::instance().publish(KeyDownEvent{SDLK_a});
  EventBus::instance().publish(MouseButtonEvent{SDL_BUTTON_RIGHT, true, 10, 10});
  update();
  assert(order() == Click::Smart && !last.attackMoveArmed);
  EventBus::instance().publish(MouseButtonEvent{SDL_BUTTON_RIGHT, false, 10, 10});

  // S stops.
  EventBus::instance().publish(KeyDownEvent{SDLK_s});
  update();
  assert(order() == Click::Stop && !last.moveDown);

  // LMB alone is a primary click (classic: select) and still the button,
  // for characters whose LMB is not an auto-attack yet.
  EventBus::instance().publish(MouseButtonEvent{SDL_BUTTON_LEFT, true, 10, 10});
  update();
  assert(order() == Click::Primary);
  assert((last.buttons & InputButtons::Primary) != 0);
  EventBus::instance().publish(MouseButtonEvent{SDL_BUTTON_LEFT, false, 10, 10});

  // Tab cycles targets.
  EventBus::instance().publish(KeyDownEvent{SDLK_TAB});
  update();
  assert(order() == Click::CycleTarget);
  update();
  assert(order() == Click::None);
}

TEST(InputSystem_SequenceIncrement) {
  resetEventBus();
  GameStateManager::instance().transitionTo(GameState::Playing);
  InputSystem inputSystem(nullptr, nullptr, nullptr);

  uint32_t sequences[3] = {0};
  int count = 0;

  EventBus::instance().subscribe<LocalInputEvent>(
      [&](const LocalInputEvent& e) {
        if (count < 3) sequences[count++] = e.inputSequence;
      });

  for (int i = 0; i < 3; i++) {
    EventBus::instance().publish(UpdateEvent{16.67f, static_cast<uint32_t>(i)});
  }

  assert(sequences[1] == sequences[0] + 1);
  assert(sequences[2] == sequences[1] + 1);
}

// Space attacks while the camera is locked; once it is unlocked (Y) Space
// brings the camera back to the hero instead.
TEST(InputSystem_SpaceFollowsCameraMode) {
  resetEventBus();
  GameStateManager::instance().transitionTo(GameState::Playing);

  Camera camera(Config::Screen::WIDTH, Config::Screen::HEIGHT);
  camera.setMode(Camera::Mode::Locked);
  InputSystem inputSystem(nullptr);
  inputSystem.setCamera(&camera);

  LocalInputEvent event = publishKeyAndUpdate(inputSystem, SDLK_SPACE, true);
  assert((event.buttons & InputButtons::Primary) != 0);
  assert(!camera.recentreHeld);
  event = publishKeyAndUpdate(inputSystem, SDLK_SPACE, false);
  assert((event.buttons & InputButtons::Primary) == 0);

  publishKeyAndUpdate(inputSystem, SDLK_y, true);
  assert(!camera.isLocked());
  event = publishKeyAndUpdate(inputSystem, SDLK_SPACE, true);
  assert((event.buttons & InputButtons::Primary) == 0);
  assert(camera.recentreHeld && camera.isFollowing());
  publishKeyAndUpdate(inputSystem, SDLK_SPACE, false);
  assert(!camera.recentreHeld && !camera.isFollowing());

  publishKeyAndUpdate(inputSystem, SDLK_y, true);
  assert(camera.isLocked());
}

// Esc always closes what is on top of the screen: an overlay first, then
// the inventory or the pause menu, and only then does it pause.
TEST(InputSystem_EscapeClosesTopOverlay) {
  resetEventBus();
  GameStateManager& gsm = GameStateManager::instance();
  gsm.transitionTo(GameState::Playing);
  InputSystem inputSystem(nullptr);
  auto escape = [] { EventBus::instance().publish(KeyDownEvent{SDLK_ESCAPE}); };

  // Inventory: I opens it, Esc closes it back to play.
  EventBus::instance().publish(KeyDownEvent{SDLK_i});
  assert(gsm.getCurrentState() == GameState::Inventory);
  escape();
  assert(gsm.getCurrentState() == GameState::Playing);

  // Pause and resume.
  escape();
  assert(gsm.getCurrentState() == GameState::Paused);
  escape();
  assert(gsm.getCurrentState() == GameState::Playing);

  // An open overlay (settings panel, suit screen) eats the first Esc.
  int overlays = 1;
  GameState seen = GameState::TitleScreen;
  inputSystem.setOverlayCloser([&](GameState state) {
    seen = state;
    if (overlays == 0) return false;
    overlays--;
    return true;
  });
  escape();
  assert(seen == GameState::Playing);
  assert(overlays == 0 && gsm.getCurrentState() == GameState::Playing);
  escape();
  assert(gsm.getCurrentState() == GameState::Paused);

  // Settings over the pause menu: Esc closes settings, then resumes.
  overlays = 1;
  escape();
  assert(seen == GameState::Paused);
  assert(gsm.getCurrentState() == GameState::Paused);
  escape();
  assert(gsm.getCurrentState() == GameState::Playing);

  // Settings over the title screen: Esc closes them, it doesn't advance.
  gsm.transitionTo(GameState::TitleScreen);
  overlays = 1;
  escape();
  assert(gsm.getCurrentState() == GameState::TitleScreen);
  gsm.transitionTo(GameState::Playing);
}

// --- Game controller ---------------------------------------------------

namespace {

// The last input the system published. File scope, so the one handler
// padReset subscribes never outlives what it writes to.
LocalInputEvent padLastInput{};
bool padGotInput = false;

// One update tick; returns the input it published (padAim / buttons / moves).
LocalInputEvent padTick() {
  padGotInput = false;
  EventBus::instance().publish(UpdateEvent{16.67f, 1});
  assert(padGotInput);
  return padLastInput;
}

void padReset() {
  resetEventBus();
  EventBus::instance().subscribe<LocalInputEvent>(
      [](const LocalInputEvent& e) {
        padLastInput = e;
        padGotInput = true;
      });
  PadState::holding = false;
  PadState::aimReach = PadAim::DEFAULT_REACH;
  PadState::scoreboardHeld = false;
  PadState::twelveSlot = false;
  PadState::ltHeld = false;
  PadState::bound = true;
  PadState::active = false;
  PadState::overlayOpen = false;
  PadState::toggleSuitRequested = false;
  GameStateManager::instance().transitionTo(GameState::Playing);
}

void padButton(uint8_t button, bool down) {
  EventBus::instance().publish(ControllerButtonEvent{button, down});
}

void padAxis(uint8_t axis, float value) {
  EventBus::instance().publish(ControllerAxisEvent{axis, value});
}

}  // namespace

// Every ability has a button, and releasing it lets go.
TEST(InputSystem_PadAbilityButtons) {
  padReset();
  InputSystem inputSystem(nullptr);

  padAxis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1.0f);
  assert(padTick().buttons == InputButtons::Primary);
  padAxis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 0.0f);
  assert(padTick().buttons == 0);

  padAxis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 0.9f);
  assert(padTick().buttons == InputButtons::Secondary);
  padAxis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 0.1f);
  assert(padTick().buttons == 0);

  padButton(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, true);
  assert(padTick().buttons == InputButtons::Special);
  padButton(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, false);

  padButton(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, true);
  assert(padTick().buttons == InputButtons::Core);
  padButton(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, false);

  padButton(SDL_CONTROLLER_BUTTON_A, true);
  assert(padTick().buttons == InputButtons::Mobility);
  padButton(SDL_CONTROLLER_BUTTON_A, false);
  assert(padTick().buttons == 0);

  // X is interact.
  int interacts = 0;
  EventBus::instance().subscribe<InteractInputEvent>(
      [&](const InteractInputEvent&) { interacts++; });
  padButton(SDL_CONTROLLER_BUTTON_X, true);
  assert(interacts == 1);
}

// A twelve-slot hero: X Y B A RB LB are Q W E D R F, and LT held is Shift.
TEST(InputSystem_PadTwelveSlotButtons) {
  padReset();
  PadState::twelveSlot = true;
  InputSystem inputSystem(nullptr);
  using namespace InputButtons;

  struct Case {
    uint8_t pad;
    uint8_t wire;
  };
  const Case cases[] = {
      {SDL_CONTROLLER_BUTTON_X, Special},          // Q
      {SDL_CONTROLLER_BUTTON_Y, Secondary},        // W
      {SDL_CONTROLLER_BUTTON_B, Core},             // E
      {SDL_CONTROLLER_BUTTON_A, Flash},            // D
      {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, Ultimate},  // R
      {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, CoreF},      // F
  };
  padAxis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1.0f);
  assert(padTick().buttons == Primary);
  padAxis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 0.0f);
  for (const Case& c : cases) {
    padButton(c.pad, true);
    assert(padTick().buttons == c.wire);
    assert(!PadState::ltHeld);
    padButton(c.pad, false);
    assert(padTick().buttons == 0);
  }

  // LT held is Shift: LT+X is Shift+Q, and so on down the row.
  padAxis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 1.0f);
  assert(padTick().buttons == Mobility);
  assert(PadState::ltHeld);
  for (const Case& c : cases) {
    padButton(c.pad, true);
    assert(padTick().buttons == (c.wire | Mobility));
    padButton(c.pad, false);
  }
  padAxis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 0.0f);
  assert(padTick().buttons == 0);
  assert(!PadState::ltHeld);

  // Ally abilities are the same wire buttons, so they still snap onto allies.
  const uint8_t ally =
      PadAim::allyTargeting(Arena::CharacterId::Isaac).buttons;
  padButton(SDL_CONTROLLER_BUTTON_Y, true);
  assert((padTick().buttons & ally) != 0);
  padButton(SDL_CONTROLLER_BUTTON_Y, false);

  // Interact is D-pad down, which no longer walks south; the rest still walk.
  int interacts = 0;
  EventBus::instance().subscribe<InteractInputEvent>(
      [&](const InteractInputEvent&) { interacts++; });
  padButton(SDL_CONTROLLER_BUTTON_X, true);
  assert(interacts == 0);
  padButton(SDL_CONTROLLER_BUTTON_X, false);
  padButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN, true);
  assert(interacts == 1);
  assert(!padTick().moveDown);
  padButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN, false);
  padButton(SDL_CONTROLLER_BUTTON_DPAD_UP, true);
  assert(padTick().moveUp);
  padButton(SDL_CONTROLLER_BUTTON_DPAD_UP, false);
  // The stick still walks south.
  padAxis(SDL_CONTROLLER_AXIS_LEFTY, 1.0f);
  assert(padTick().moveDown);
  padAxis(SDL_CONTROLLER_AXIS_LEFTY, 0.0f);
}

// Twelve-slot kits: Back is a tap for the suit screen, a hold for the
// scoreboard; Y does neither.
TEST(InputSystem_PadTwelveSlotBack) {
  padReset();
  PadState::twelveSlot = true;
  InputSystem inputSystem(nullptr);

  padButton(SDL_CONTROLLER_BUTTON_BACK, true);
  padTick();
  assert(!PadState::scoreboardHeld);
  padButton(SDL_CONTROLLER_BUTTON_BACK, false);
  assert(PadState::toggleSuitRequested);
  PadState::toggleSuitRequested = false;

  padButton(SDL_CONTROLLER_BUTTON_BACK, true);
  for (int i = 0; i < 30; i++) padTick();  // ~500 ms
  assert(PadState::scoreboardHeld);
  assert(!PadState::toggleSuitRequested);
  padButton(SDL_CONTROLLER_BUTTON_BACK, false);
  assert(!PadState::toggleSuitRequested);
  padTick();
  assert(!PadState::scoreboardHeld);

  padButton(SDL_CONTROLLER_BUTTON_START, true);  // pause, Start unchanged
  padButton(SDL_CONTROLLER_BUTTON_START, false);
  assert(GameStateManager::instance().getCurrentState() == GameState::Paused);
}

// The legacy kits keep their pad layout.
TEST(InputSystem_PadLegacyUnchangedAfterTwelveSlot) {
  padReset();
  InputSystem inputSystem(nullptr);
  padButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN, true);
  assert(padTick().moveDown);
  padButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN, false);
  padButton(SDL_CONTROLLER_BUTTON_Y, true);
  assert(padTick().buttons == 0);
  assert(PadState::scoreboardHeld);
  padButton(SDL_CONTROLLER_BUTTON_Y, false);
  padButton(SDL_CONTROLLER_BUTTON_BACK, true);
  assert(PadState::toggleSuitRequested);
  PadState::toggleSuitRequested = false;
  padButton(SDL_CONTROLLER_BUTTON_BACK, false);
  assert(!PadState::toggleSuitRequested);
}

// The left stick and the D-pad both walk, snapped to eight directions.
TEST(InputSystem_PadMovement) {
  padReset();
  InputSystem inputSystem(nullptr);

  // Inside the deadzone: standing still.
  padAxis(SDL_CONTROLLER_AXIS_LEFTX, 0.2f);
  LocalInputEvent e = padTick();
  assert(!e.moveLeft && !e.moveRight && !e.moveUp && !e.moveDown);

  // Mostly right with a little drift down is still just "right".
  padAxis(SDL_CONTROLLER_AXIS_LEFTX, 0.95f);
  padAxis(SDL_CONTROLLER_AXIS_LEFTY, 0.15f);
  e = padTick();
  assert(e.moveRight && !e.moveLeft && !e.moveUp && !e.moveDown);

  // Up and left together is the diagonal.
  padAxis(SDL_CONTROLLER_AXIS_LEFTX, -0.7f);
  padAxis(SDL_CONTROLLER_AXIS_LEFTY, -0.7f);
  e = padTick();
  assert(e.moveLeft && e.moveUp && !e.moveRight && !e.moveDown);

  padAxis(SDL_CONTROLLER_AXIS_LEFTX, 0.0f);
  padAxis(SDL_CONTROLLER_AXIS_LEFTY, 0.0f);
  padButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN, true);
  e = padTick();
  assert(e.moveDown && !e.moveUp && !e.moveLeft && !e.moveRight);
  padButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN, false);
  e = padTick();
  assert(!e.moveDown);
}

// Aim: right stick first, else the walking direction, else the last aim.
// The mouse takes the aim back when it is clicked.
TEST(InputSystem_PadAim) {
  padReset();
  InputSystem inputSystem(nullptr);

  // Nothing touched yet: mouse aim.
  assert(!padTick().padAim);

  // Walking right aims right.
  padAxis(SDL_CONTROLLER_AXIS_LEFTX, 1.0f);
  LocalInputEvent e = padTick();
  assert(e.padAim && e.padAimX > 100.0f && e.padAimY == 0.0f);

  // The right stick overrides it: aim up while walking right.
  padAxis(SDL_CONTROLLER_AXIS_RIGHTY, -1.0f);
  e = padTick();
  assert(e.padAim && e.padAimY < -100.0f && e.padAimX == 0.0f);
  const float fullTilt = -e.padAimY;

  // Less tilt reaches less far.
  padAxis(SDL_CONTROLLER_AXIS_RIGHTY, -0.5f);
  e = padTick();
  assert(e.padAimY < 0.0f && -e.padAimY < fullTilt);

  // Sticks at rest: the last aim stays.
  padAxis(SDL_CONTROLLER_AXIS_RIGHTY, 0.0f);
  padAxis(SDL_CONTROLLER_AXIS_LEFTX, 0.0f);
  const float lastY = e.padAimY;
  e = padTick();
  assert(e.padAim && e.padAimY == lastY);

  // Full tilt reaches as far as the hero's longest placed ability.
  padAxis(SDL_CONTROLLER_AXIS_RIGHTY, -1.0f);
  PadState::aimReach = PadAim::reach(Arena::CharacterId::Mina);
  e = padTick();
  assert(std::fabs(-e.padAimY - 580.0f) < 0.5f);
  PadState::aimReach = PadAim::reach(Arena::CharacterId::Wade);
  e = padTick();
  assert(std::fabs(-e.padAimY - PadAim::DEFAULT_REACH) < 0.5f);
  padAxis(SDL_CONTROLLER_AXIS_RIGHTY, 0.0f);

  // A mouse click hands the aim back to the cursor.
  EventBus::instance().publish(
      MouseButtonEvent{SDL_BUTTON_LEFT, true, 100, 100});
  e = padTick();
  assert(!e.padAim);
  EventBus::instance().publish(
      MouseButtonEvent{SDL_BUTTON_LEFT, false, 100, 100});

  // So does playing on the keyboard, after the stick took it again.
  padAxis(SDL_CONTROLLER_AXIS_LEFTX, 1.0f);
  assert(padTick().padAim);
  padAxis(SDL_CONTROLLER_AXIS_LEFTX, 0.0f);
  EventBus::instance().publish(KeyDownEvent{SDLK_w});
  assert(!padTick().padAim);
}

// A trigger held through the pause menu does not fire on resume, and an
// unplugged controller lets go of everything.
TEST(InputSystem_PadHeldThroughPauseAndDisconnect) {
  padReset();
  GameStateManager& gsm = GameStateManager::instance();
  InputSystem inputSystem(nullptr);

  padAxis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1.0f);
  assert(padTick().buttons == InputButtons::Primary);
  assert(PadState::holding);

  padButton(SDL_CONTROLLER_BUTTON_START, true);
  padButton(SDL_CONTROLLER_BUTTON_START, false);
  assert(gsm.getCurrentState() == GameState::Paused);
  EventBus::instance().publish(UpdateEvent{16.67f, 1});  // paused tick
  padButton(SDL_CONTROLLER_BUTTON_START, true);
  padButton(SDL_CONTROLLER_BUTTON_START, false);
  assert(gsm.getCurrentState() == GameState::Playing);
  assert(padTick().buttons == 0);  // still held, but stale
  padAxis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 0.0f);
  padAxis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1.0f);
  assert(padTick().buttons == InputButtons::Primary);

  // Walking and firing when the controller dies.
  padAxis(SDL_CONTROLLER_AXIS_LEFTX, 1.0f);
  padButton(SDL_CONTROLLER_BUTTON_Y, true);
  LocalInputEvent e = padTick();
  assert(e.moveRight && e.buttons == InputButtons::Primary);
  assert(PadState::scoreboardHeld);
  EventBus::instance().publish(ControllerDisconnectedEvent{});
  e = padTick();
  assert(!e.moveRight && e.buttons == 0);
  assert(!PadState::holding && !PadState::scoreboardHeld);
}

// In menus the controller is the menu's: it presses keys, never abilities,
// and a button held through a menu does nothing until it is pressed again.
// Ally-targeted abilities go to the ally the stick points at.
TEST(InputSystem_PadAllyPick) {
  const PadAim::Point allies[] = {
      {300.0f, 20.0f},   // right, slightly off the line
      {0.0f, -200.0f},   // straight up
      {900.0f, 0.0f},    // dead right, but out of range
      {150.0f, 150.0f},  // down-right diagonal
  };
  // Aiming right: the near ally on the right, not the far one.
  assert(PadAim::pickAlly(0, 0, 1, 0, allies, 4, 520.0f) == 0);
  // With the range to reach them, the one dead on the line wins.
  assert(PadAim::pickAlly(0, 0, 1, 0, allies, 4, 1000.0f) == 2);
  // Aiming up.
  assert(PadAim::pickAlly(0, 0, 0, -200, allies, 4, 520.0f) == 1);
  // Aiming left: nobody is there, so nobody is picked.
  assert(PadAim::pickAlly(0, 0, -1, 0, allies, 4, 520.0f) == -1);
  // No aim, no allies.
  assert(PadAim::pickAlly(0, 0, 0, 0, allies, 4, 520.0f) == -1);
  assert(PadAim::pickAlly(0, 0, 1, 0, allies, 0, 520.0f) == -1);

  // Only Isaac and Zephyr have such abilities.
  assert(PadAim::allyTargeting(Arena::CharacterId::Isaac).buttons ==
         (InputButtons::Secondary | InputButtons::Special));
  assert(PadAim::allyTargeting(Arena::CharacterId::Zephyr).buttons ==
         InputButtons::Special);
  assert(PadAim::allyTargeting(Arena::CharacterId::Mina).buttons == 0);
}

// The lost-connection panel owns the pad: A and B choose (once it gave up),
// and nothing else reaches the hero, the pause menu, the suit screen or the
// menus' key presses.
TEST(InputSystem_PadReconnectPanel) {
  padReset();
  GameStateManager& gsm = GameStateManager::instance();
  InputSystem inputSystem(nullptr);
  std::vector<SDL_Keycode> keys;
  EventBus::instance().subscribe<KeyDownEvent>(
      [&](const KeyDownEvent& e) { keys.push_back(e.key); });
  PadState::reconnectChoice = 0;

  // Trying: every button is ignored, and the panel now shows pad buttons.
  PadState::reconnectPanel = 1;
  PadState::overlayOpen = true;  // the panel sets this while it is up
  for (uint8_t b : {SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B,
                    SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
                    SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_BACK}) {
    padButton(b, true);
    padButton(b, false);
  }
  assert(PadState::reconnectChoice == 0);
  assert(PadState::active);
  assert(keys.empty());
  assert(!PadState::toggleSuitRequested);
  assert(gsm.getCurrentState() == GameState::Playing);

  // Gave up: A tries again, B goes to the menu; held, they fire no ability.
  PadState::reconnectPanel = 2;
  padButton(SDL_CONTROLLER_BUTTON_A, true);
  assert(PadState::reconnectChoice == 1);
  assert(padTick().buttons == 0);
  padButton(SDL_CONTROLLER_BUTTON_A, false);
  PadState::reconnectChoice = 0;
  padButton(SDL_CONTROLLER_BUTTON_B, true);
  assert(PadState::reconnectChoice == 2);
  assert(padTick().buttons == 0);
  padButton(SDL_CONTROLLER_BUTTON_B, false);
  padButton(SDL_CONTROLLER_BUTTON_START, true);
  padButton(SDL_CONTROLLER_BUTTON_START, false);
  assert(keys.empty());
  assert(!PadState::toggleSuitRequested);
  assert(gsm.getCurrentState() == GameState::Playing);

  // The panel gone, the pad plays again, and A that was held through it
  // does not dash until it is pressed afresh.
  PadState::reconnectPanel = 0;
  PadState::reconnectChoice = 0;
  PadState::overlayOpen = false;
  padButton(SDL_CONTROLLER_BUTTON_A, true);
  assert(padTick().buttons == InputButtons::Mobility);
  padButton(SDL_CONTROLLER_BUTTON_A, false);
}

TEST(InputSystem_PadMenus) {
  padReset();
  GameStateManager& gsm = GameStateManager::instance();
  InputSystem inputSystem(nullptr);

  std::vector<SDL_Keycode> keys;
  EventBus::instance().subscribe<KeyDownEvent>(
      [&](const KeyDownEvent& e) { keys.push_back(e.key); });

  // Title: any button starts, once the first moments have passed.
  gsm.transitionTo(GameState::TitleScreen);
  padButton(SDL_CONTROLLER_BUTTON_X, true);
  padButton(SDL_CONTROLLER_BUTTON_X, false);
  assert(gsm.getCurrentState() == GameState::TitleScreen);  // too soon
  EventBus::instance().publish(UpdateEvent{Title::PressGate::GRACE_MS, 1});
  padButton(SDL_CONTROLLER_BUTTON_X, true);
  padButton(SDL_CONTROLLER_BUTTON_X, false);
  assert(gsm.getCurrentState() == GameState::MainMenu);

  // Home screen: the buttons are ImGui navigation. Play opens the lobby.
  gsm.transitionTo(GameState::CharacterSelect);

  // Character select: D-pad and stick flicks move, A confirms.
  keys.clear();
  padButton(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, true);
  padButton(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, false);
  padAxis(SDL_CONTROLLER_AXIS_LEFTY, 0.9f);
  padAxis(SDL_CONTROLLER_AXIS_LEFTY, 0.95f);  // still held: no repeat
  padAxis(SDL_CONTROLLER_AXIS_LEFTY, 0.0f);
  padButton(SDL_CONTROLLER_BUTTON_A, true);
  assert((keys == std::vector<SDL_Keycode>{SDLK_RIGHT, SDLK_DOWN,
                                           SDLK_RETURN}));

  // A is still held as the game starts: it must not dash.
  gsm.transitionTo(GameState::Playing);
  assert(padTick().buttons == 0);
  padButton(SDL_CONTROLLER_BUTTON_A, false);
  padButton(SDL_CONTROLLER_BUTTON_A, true);
  assert(padTick().buttons == InputButtons::Mobility);
  padButton(SDL_CONTROLLER_BUTTON_A, false);

  // Start pauses and resumes.
  padButton(SDL_CONTROLLER_BUTTON_START, true);
  padButton(SDL_CONTROLLER_BUTTON_START, false);
  assert(gsm.getCurrentState() == GameState::Paused);
  padButton(SDL_CONTROLLER_BUTTON_START, true);
  padButton(SDL_CONTROLLER_BUTTON_START, false);
  assert(gsm.getCurrentState() == GameState::Playing);

  // Clicking the right stick opens the inventory, and closes it again.
  padButton(SDL_CONTROLLER_BUTTON_RIGHTSTICK, true);
  padButton(SDL_CONTROLLER_BUTTON_RIGHTSTICK, false);
  assert(gsm.getCurrentState() == GameState::Inventory);
  padButton(SDL_CONTROLLER_BUTTON_RIGHTSTICK, true);
  padButton(SDL_CONTROLLER_BUTTON_RIGHTSTICK, false);
  assert(gsm.getCurrentState() == GameState::Playing);

  // Back opens the suit screen; while it is open the hero stands still.
  padButton(SDL_CONTROLLER_BUTTON_BACK, true);
  padButton(SDL_CONTROLLER_BUTTON_BACK, false);
  assert(PadState::toggleSuitRequested);
  PadState::toggleSuitRequested = false;
  PadState::overlayOpen = true;
  padButton(SDL_CONTROLLER_BUTTON_A, true);
  padAxis(SDL_CONTROLLER_AXIS_LEFTX, 1.0f);
  LocalInputEvent e = padTick();
  assert(e.buttons == 0 && !e.moveRight);
  padButton(SDL_CONTROLLER_BUTTON_B, true);  // B closes it
  assert(PadState::toggleSuitRequested);

  PadState::overlayOpen = false;
  PadState::toggleSuitRequested = false;
}

// The run recap after an ending: the title's press goes to it only when this
// client has the recap; the press that left the title does not also leave the
// recap (a guard), a modifier on its own never does, and a button on the pad
// does.
TEST(InputSystem_RunRecapPress) {
  padReset();
  GameStateManager& gsm = GameStateManager::instance();
  InputSystem inputSystem(nullptr);
  auto key = [](SDL_Keycode k) {
    EventBus::instance().publish(KeyDownEvent{k});
  };
  auto wait = [](float ms) {
    EventBus::instance().publish(UpdateEvent{ms, 1});
  };

  // Not the ending's title, or no recap heard: a press goes home.
  RunRecap::store() = RunRecap::Store{};
  gsm.transitionTo(GameState::TitleScreen);
  wait(Title::PressGate::GRACE_MS);
  key(SDLK_RETURN);
  assert(gsm.getCurrentState() == GameState::MainMenu);

  RunRecapPacket packet;
  packet.run = 7;
  RunRecap::received(packet);
  gsm.transitionTo(GameState::TitleScreen);
  wait(Title::PressGate::GRACE_MS);
  key(SDLK_RETURN);  // a recap, but not the ending's title: home
  assert(gsm.getCurrentState() == GameState::MainMenu);
  RunRecap::store() = RunRecap::Store{};

  // The ending's title with a recap: the press goes to the recap.
  RunRecap::received(packet);
  RunRecap::store().endingTitle = true;
  gsm.transitionTo(GameState::TitleScreen);
  wait(Title::PressGate::GRACE_MS);
  key(SDLK_RETURN);
  assert(gsm.getCurrentState() == GameState::RunRecap);

  // The press that left the title, repeated at once, does not skip it.
  key(SDLK_RETURN);
  key(SDLK_SPACE);
  assert(gsm.getCurrentState() == GameState::RunRecap);
  wait(Title::RecapGate::GRACE_MS - 20.0f);
  key(SDLK_RETURN);
  assert(gsm.getCurrentState() == GameState::RunRecap);
  wait(20.0f);
  key(SDLK_LSHIFT);  // a modifier on its own is not a press
  assert(gsm.getCurrentState() == GameState::RunRecap);
  key(SDLK_a);
  assert(gsm.getCurrentState() == GameState::MainMenu);
  assert(!RunRecap::store().packet.has_value());  // shown: not kept

  // The same packet heard again (a rejoin) is not shown twice.
  RunRecap::received(packet);
  assert(!RunRecap::store().packet.has_value());
  packet.run = 8;  // a later run's recap is
  RunRecap::received(packet);
  assert(RunRecap::store().packet.has_value());
  RunRecap::store() = RunRecap::Store{};

  // A controller button is a press too, after the guard.
  RunRecap::received(packet);
  RunRecap::store().endingTitle = true;
  gsm.transitionTo(GameState::TitleScreen);
  wait(Title::PressGate::GRACE_MS);
  padButton(SDL_CONTROLLER_BUTTON_X, true);
  padButton(SDL_CONTROLLER_BUTTON_X, false);
  assert(gsm.getCurrentState() == GameState::RunRecap);
  padButton(SDL_CONTROLLER_BUTTON_X, true);  // too soon
  padButton(SDL_CONTROLLER_BUTTON_X, false);
  assert(gsm.getCurrentState() == GameState::RunRecap);
  wait(Title::RecapGate::GRACE_MS);
  padButton(SDL_CONTROLLER_BUTTON_X, true);
  padButton(SDL_CONTROLLER_BUTTON_X, false);
  assert(gsm.getCurrentState() == GameState::MainMenu);
  RunRecap::store() = RunRecap::Store{};
  gsm.transitionTo(GameState::Playing);
}

int main() {
  Logger::init();
  test_InputSystem_RunRecapPress();

  test_InputSystem_KeyBindings();
  test_InputSystem_AllDirections();
  test_InputSystem_ClassicClickToMove();
  test_InputSystem_SequenceIncrement();
  test_InputSystem_SpaceFollowsCameraMode();
  test_InputSystem_EscapeClosesTopOverlay();
  test_InputSystem_PadAbilityButtons();
  test_InputSystem_PadMovement();
  test_InputSystem_PadAim();
  test_InputSystem_PadAllyPick();
  test_InputSystem_PadMenus();
  test_InputSystem_PadReconnectPanel();
  test_InputSystem_PadHeldThroughPauseAndDisconnect();

  return 0;
}

// The title screen: a key moves on after the first moments, a modifier on
// its own never does, and leaving the title and coming back starts the wait
// again.
TEST(InputSystem_TitlePress) {
  padReset();
  GameStateManager& gsm = GameStateManager::instance();
  InputSystem inputSystem(nullptr);
  auto key = [](SDL_Keycode k) {
    EventBus::instance().publish(KeyDownEvent{k});
  };
  auto wait = [](float ms) {
    EventBus::instance().publish(UpdateEvent{ms, 1});
  };

  gsm.transitionTo(GameState::TitleScreen);
  key(SDLK_SPACE);  // a key held from launch: too soon
  assert(gsm.getCurrentState() == GameState::TitleScreen);
  wait(Title::PressGate::GRACE_MS);
  key(SDLK_LSHIFT);
  key(SDLK_CAPSLOCK);
  key(SDLK_LGUI);
  assert(gsm.getCurrentState() == GameState::TitleScreen);
  key(SDLK_a);
  assert(gsm.getCurrentState() == GameState::MainMenu);

  // Back on the title (a later visit): the wait starts again.
  gsm.transitionTo(GameState::Playing);
  wait(16.0f);
  gsm.transitionTo(GameState::TitleScreen);
  key(SDLK_a);
  assert(gsm.getCurrentState() == GameState::TitleScreen);
  wait(Title::PressGate::GRACE_MS);
  key(SDLK_RETURN);
  assert(gsm.getCurrentState() == GameState::MainMenu);
  gsm.transitionTo(GameState::Playing);
}

// Volgore's Chain Drag: the press only shows the cone, the click casts it.
TEST(AimedCast_ShowsThenClicks) {
  constexpr uint8_t Q = InputButtons::Special, SHIFT = InputButtons::Mobility;
  constexpr uint8_t CHORD = AimedCast::CHORD;
  constexpr float DT = 16.67f;

  AimedCast cast;
  assert(cast.filter(CHORD, true, false, DT) == SHIFT);  // nothing cast
  assert(cast.armed);
  // Shift comes up first: the Q still down is not Gore.
  assert(cast.filter(Q, true, false, DT) == 0 && cast.armed);
  assert(cast.filter(0, true, false, DT) == 0 && cast.armed);
  assert(cast.click() && !cast.armed);
  assert(cast.filter(0, true, false, DT) == CHORD);
  int sent = 1;
  while (cast.filter(0, true, false, DT) == CHORD) assert(++sent < 10);
  assert(cast.filter(0, true, false, DT) == 0);
  assert(!cast.click());
  // An ordinary Q is untouched.
  assert(cast.filter(Q, true, false, DT) == Q);
  cast.filter(0, true, false, DT);

  // Pressing again, or another ability, puts it away.
  cast.filter(CHORD, true, false, DT);
  cast.filter(0, true, false, DT);
  assert(cast.armed);
  assert(cast.filter(CHORD, true, false, DT) == SHIFT && !cast.armed);
  cast.filter(0, true, false, DT);
  cast.filter(CHORD, true, false, DT);
  cast.filter(0, true, false, DT);
  assert(cast.filter(InputButtons::Core, true, false, DT) ==
             InputButtons::Core &&
         !cast.armed);
  cast.filter(0, true, false, DT);

  // On cooldown: nothing shows, and holding it does not cast it later.
  assert(cast.filter(CHORD, false, false, DT) == SHIFT && !cast.armed);
  assert(cast.filter(CHORD, true, false, DT) == SHIFT && !cast.armed);
  cast.filter(0, true, false, DT);

  // Controller: held shows it, let go casts it.
  cast.filter(CHORD, true, true, DT);
  assert(cast.armed);
  assert(cast.filter(SHIFT, true, true, DT) == CHORD && !cast.armed);
}
