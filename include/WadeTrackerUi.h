#pragma once

#include <imgui.h>

#include <cstdint>

#include "NetworkProtocol.h"
#include "SlotKeys.h"

// What a Wade player tracks, drawn round Wade instead of on the bars
// (docs/design/wade-kit.md, "What he tracks, around him"). It only draws
// what the server says (PlayerState, NetworkEnemyState::worn); it counts
// nothing itself.
namespace WadeTrackerUi {

// Round the local Wade: the combination under his feet with his gas, the
// Power Shot arc on his left and the Liver Shot arc on his right. `feet` is
// where he stands on screen, `height` how tall he is drawn, and
// `targetStacks` the Worn Down on the enemy he is fighting.
void drawAround(ImDrawList *dl, ImVec2 feet, float height,
                const PlayerState &state, SlotKeys::Scheme scheme,
                int targetStacks, float timeSeconds);

// Worn Down as five pips, `at` the middle of the row: lit ones inked, empty
// ones ghosts. They blink when about to fall off. `taken` lit pips and every
// empty one are hidden while a Liver Shot is `pulling` them. Draws nothing for no stacks.
void drawWorn(ImDrawList *dl, ImVec2 at, float pipSize, uint8_t worn,
              float timeSeconds, int taken = 0,
              bool pulling = false);
// The centre x of pip `i` (0 the leftmost) of a tracker drawn at `at`.
float wornPipX(ImVec2 at, float pipSize, int i);

// Can he throw this finisher right now (cooldown, gas, momentum, stance)?
bool powerShotReady(const PlayerState &state);
bool liverShotReady(const PlayerState &state);

} // namespace WadeTrackerUi
