#pragma once

#include <imgui.h>

#include <cstdint>

class ArenaClient;
class ClientPrediction;

// MILES' terminal on the client (docs/design/miles-kit.md): his keyboard and
// what is drawn over heads. One place, so the native and browser clients
// cannot drift apart.
namespace MilesTerminalUi {

// Hooks the keyboard. Call once, after the arena client and prediction
// exist; they must outlive the game loop.
void setUpClient(ArenaClient& arena, ClientPrediction& prediction);

// Setting: a right-click cancels the line (off: it does nothing mid-line).
void setRightClickCancels(bool on);

// The prompt over a MILES: `at` is the middle of its bottom edge.
void drawPrompt(ImDrawList* dl, ImVec2 at, uint32_t playerId, bool local);
// The name to type for someone, while the local terminal is open.
void drawName(ImDrawList* dl, ImVec2 at, uint32_t id, bool enemy);
// Does this hero have a firewall up?
bool hasFirewall(uint32_t playerId);

}  // namespace MilesTerminalUi
