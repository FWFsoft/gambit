#pragma once

// Draws the home screen's row of tiles with Dear ImGui, in the current
// window at the cursor. Split from UISystem so a test can drive it with a
// bare ImGui context and no window (tests/test_home_screen.cpp).

#include <optional>
#include <vector>

#include "HomeScreen.h"
#include "LobbyScreen.h"

namespace HomeScreen {

struct TilesResult {
  std::optional<Tile> activated;  // clicked, or Enter / A on it, this frame
  std::optional<Tile> focused;    // the tile keyboard or pad navigation is on
  std::optional<Tile> hoveredLocked;
};

// scale: text size multiplier (the window is larger than the 1280x720 the
// look was made at). focusRequest puts keyboard focus on that tile this
// frame: the first time the screen shows, and when a panel opened from a
// tile closes.
TilesResult drawTiles(const std::vector<TileInfo>& tiles, float tileW,
                      float tileH, float gap, float scale,
                      std::optional<Tile> focusRequest);

struct LobbyModesResult {
  std::optional<LobbyScreen::Mode> activated;
  std::optional<LobbyScreen::Mode> focused;
};

// The lobby's row of mode tiles, in the same look. A locked mode takes no
// focus and cannot be activated.
LobbyModesResult drawModeTiles(const std::vector<LobbyScreen::ModeInfo>& modes,
                               float tileW, float tileH, float gap, float scale,
                               std::optional<LobbyScreen::Mode> focusRequest);

}  // namespace HomeScreen
