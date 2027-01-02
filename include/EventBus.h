#pragma once

#include <SDL2/SDL.h>

#include <cassert>
#include <functional>
#include <memory>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <vector>

// Core Events

struct UpdateEvent {
  float deltaTime;  // Always 16.67ms for fixed timestep
  uint64_t frameNumber;
};

struct RenderEvent {
  float interpolation;  // 0.0-1.0 for sub-frame interpolation
};

struct SwapBuffersEvent {};

struct KeyDownEvent {
  SDL_Keycode key;
};

struct KeyUpEvent {
  SDL_Keycode key;
};

struct MouseMoveEvent {
  int x, y;  // window pixels
};

struct MouseButtonEvent {
  uint8_t button;  // SDL_BUTTON_LEFT / SDL_BUTTON_RIGHT / ...
  bool down;
  int x, y;
};

// The mouse wheel over the world (not over a UI window): + is away from
// the player, which zooms in.
struct MouseWheelEvent {
  float y;
};

// Full screen: SetFullscreenEvent asks the window to change (the Settings
// switch); FullscreenChangedEvent says it has, however it came about
// (Alt+Enter too), so Settings can save the choice and show it.
struct SetFullscreenEvent {
  bool on;
};
struct FullscreenChangedEvent {
  bool on;
};

// Game controller input, already filtered to the one controller this client
// is bound to (Window::bindController).
struct ControllerButtonEvent {
  uint8_t button;  // SDL_GameControllerButton
  bool down;
};

struct ControllerAxisEvent {
  uint8_t axis;  // SDL_GameControllerAxis
  float value;   // sticks: -1..1 (down / right positive), triggers: 0..1
};

// The bound controller went away (unplugged, battery, rebound): everything
// on it counts as released.
struct ControllerDisconnectedEvent {};

struct LocalInputEvent {
  bool moveLeft;
  bool moveRight;
  bool moveUp;
  bool moveDown;
  uint32_t inputSequence;
  uint8_t buttons = 0;  // InputButtons bitmask (LMB, RMB, Q, SHIFT, E)
  int mouseX = 0;       // cursor in window pixels
  int mouseY = 0;
  // Classic (click-to-move) controls: what was clicked this frame
  // (Orders::Click), and whether A is waiting for the click that aims an
  // attack-move.
  uint8_t order = 0;
  bool attackMoveArmed = false;
  // An aimed ability is showing where it would land (AimedCast.h).
  bool castArmed = false;
  // LMB is down right now (an attack-move cast that is held: Kade turning
  // his mirror's glass).
  bool lmbHeld = false;
  // Modern (WASD) controls; false = classic.
  bool modernControls = false;
  // Filled by ClientPrediction: the analog steering it sent with this input
  // (MovementInput::toPacketAxis), so a replay moves the same way.
  int8_t moveX = 0;
  int8_t moveY = 0;
  // Controller aiming: the aim point is an offset from the hero (world
  // pixels) instead of the cursor position.
  bool padAim = false;
  float padAimX = 0.0f;
  float padAimY = 0.0f;
};

// The control scheme changed (settings loaded or toggled). UISystem
// publishes it; InputSystem follows it.
struct ControlSchemeChangedEvent {
  bool modern;
};

struct AttackInputEvent {};

struct ToggleMuteEvent {};

// Z (ArenaView): nameplates were toggled; UISystem saves the setting.
struct NameplatesToggledEvent {
  bool on;
};

// The audio levels to apply (0..1, curve, master and mute already applied;
// Settings::musicGain / sfxGain). Published by UISystem when settings load
// or change, including live while a slider is dragged.
struct AudioSettingsChangedEvent {
  float musicGain;
  float sfxGain;
  // Cast sound layering (Settings::sfxCast*).
  int castTints = 1;
  bool castBlip = true;
  int castCap = 4;
};

struct NetworkPacketReceivedEvent {
  uint32_t clientId;  // 0 on client side
  const uint8_t* data;
  size_t size;
};

struct ClientConnectedEvent {
  uint32_t clientId;
};

struct ClientDisconnectedEvent {
  uint32_t clientId;
};

struct ItemPickedUpEvent {
  uint32_t itemId;  // The ItemDefinition ID that was picked up
  uint32_t quantity;
};

struct InteractInputEvent {};

// The player clicked a crewmate's frame on the HUD (issue #103). Target
// selection listens for it; the HUD only reports the click.
struct AllyFrameClickedEvent {
  uint32_t playerId;
};

// Event fired when an objective's state or progress changes (client-side)
struct ObjectiveUpdatedEvent {
  uint32_t objectiveId;
  uint8_t state;     // ObjectiveState enum value
  float progress;    // 0.0 - 1.0
  std::string name;  // Objective name for display
};

// Global singleton event bus for pub-sub architecture
class EventBus {
 public:
  static EventBus& instance() {
    static EventBus instance;
    return instance;
  }

  EventBus(const EventBus&) = delete;
  EventBus& operator=(const EventBus&) = delete;

  template <typename EventType>
  void subscribe(std::function<void(const EventType&)> handler) {
    auto typeIndex = std::type_index(typeid(EventType));

    // Wrap typed handler to match void* signature
    auto wrapper = [handler](const void* eventPtr) {
      const EventType* event = static_cast<const EventType*>(eventPtr);
      handler(*event);
    };

    handlers[typeIndex].push_back(wrapper);
  }

  template <typename EventType>
  void publish(const EventType& event) {
    auto typeIndex = std::type_index(typeid(EventType));

    auto it = handlers.find(typeIndex);
    if (it != handlers.end()) {
      for (auto& handler : it->second) {
        handler(&event);
      }
    }
  }

  void clear() { handlers.clear(); }

 private:
  EventBus() = default;

  std::unordered_map<std::type_index,
                     std::vector<std::function<void(const void*)>>>
      handlers;
};
