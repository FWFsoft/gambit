#pragma once

// Shared controller state between the window, input and UI layers.
//
// The client is bound to at most one game controller. While a menu is up
// the controller drives the menu (ImGui gamepad navigation) and must not
// also drive the hero, so the UI says here when it has a panel open over
// the game.
#include <cstdint>

namespace PadState {

// A controller is connected and bound to this client.
inline bool bound = false;

// The controller was the last device used to play (aim comes from the
// stick, the reticle is drawn at the aim point instead of the cursor).
inline bool active = false;

// A panel that needs menu input is open over gameplay (suit infusions,
// end screen). Set by the HUD every frame.
inline bool overlayOpen = false;

// The lost-connection panel (UISystem::renderReconnectOverlay): 0 not up,
// 1 trying again, 2 gave up and waiting for a choice. While it is up the
// pad's A picks "Try again" and B "Main menu" (reconnectChoice 1 / 2,
// consumed by the panel); nothing else on the pad acts.
inline uint8_t reconnectPanel = 0;
inline uint8_t reconnectChoice = 0;

// The controller asked to open / close the suit screen (Back button).
// Consumed by the HUD.
inline bool toggleSuitRequested = false;

// A button, trigger or stick is being held right now. A menu waits for
// this to clear before it takes controller input, so the trigger you were
// firing when the round ended does not press a menu button.
inline bool holding = false;

// The scoreboard is up (Tab on the keyboard). A twelve-slot hero holds Back
// for it; every other hero holds Y.
inline bool scoreboardHeld = false;

// The local hero has a twelve-slot kit (Arena::KitInfo::twelveSlot). Set by
// the HUD every frame. The pad then plays the twelve-slot layout
// (MPLUS_SPIKE.md): X Y B A RB LB are Q W E D R F, LT held is Shift, and
// D-pad down interacts.
inline bool twelveSlot = false;

// LT is held on a twelve-slot kit, so the pad is sending Shift: the Shift
// row of the bar lights up, as it does for the keyboard's Shift.
inline bool ltHeld = false;

// How far the reticle reaches at full tilt, world px. Set from the local
// hero's kit (PadAim::reach), so the reticle can go as far as their
// longest placed ability and no farther.
inline float aimReach = 320.0f;

// The ally the stick is pointing at, for a hero with an ability that picks
// an ally (PadAim::allyTargeting). Set by the HUD every frame, which also
// marks them. While one of allyButtons is held, the aim is that ally.
inline bool allyAimed = false;
inline float allyX = 0.0f, allyY = 0.0f;
inline uint8_t allyButtons = 0;

// The way the stick is aiming, before any snap onto an ally (offset from
// the hero, world px). The ally is chosen from this, so holding the button
// does not lock the choice onto whoever was picked first.
inline float aimDirX = 0.0f, aimDirY = 0.0f;

}  // namespace PadState
