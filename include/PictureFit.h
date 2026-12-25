#pragma once

#include <algorithm>
#include <cassert>

#include "config/ScreenConfig.h"

// The game is laid out and drawn at one shape (Config::Screen, 16:9). On a
// window or a full screen of another shape the picture keeps its own, as big
// as fits, centred, with black bars on the sides (ultrawide) or above and
// below (16:10). Units are whatever the caller passes: window points for the
// mouse, framebuffer pixels for drawing.
struct PictureFit {
  int x = 0, y = 0;  // the picture's top left corner
  int w = 0, h = 0;

  static PictureFit of(int width, int height) {
    assert(width > 0 && height > 0);
    const double scale =
        std::min(static_cast<double>(width) / Config::Screen::WIDTH,
                 static_cast<double>(height) / Config::Screen::HEIGHT);
    PictureFit f;
    f.w = std::max(1, static_cast<int>(Config::Screen::WIDTH * scale + 0.5));
    f.h = std::max(1, static_cast<int>(Config::Screen::HEIGHT * scale + 0.5));
    // 1366x768 and the like: 16:9 but for rounding. Fill it, no 1 pixel bar.
    if (width - f.w <= 2) f.w = width;
    if (height - f.h <= 2) f.h = height;
    f.x = (width - f.w) / 2;
    f.y = (height - f.h) / 2;
    return f;
  }

  bool barred(int width, int height) const { return w != width || h != height; }

  // A cursor position in the window, in layout coordinates. Over a bar it is
  // the nearest edge of the picture, so edge scroll still runs there.
  int layoutX(int windowX) const {
    return toLayout(windowX - x, w, Config::Screen::WIDTH);
  }
  int layoutY(int windowY) const {
    return toLayout(windowY - y, h, Config::Screen::HEIGHT);
  }

 private:
  static int toLayout(int at, int size, int layout) {
    assert(size > 0);
    const float scaled = at * (static_cast<float>(layout) / size);
    return std::clamp(static_cast<int>(scaled), 0, layout - 1);
  }
};

// Whether the cursor is held inside the window: only where the unlocked
// camera scrolls from the screen's edges, which a cursor that slides out of
// the window would stop. Menus, the pause, the lobby and a window without
// the focus let it go, and so does a controller, which has no cursor.
constexpr bool holdsCursor(bool playing, bool inLobby, bool cameraLocked,
                           bool onController, bool focused) {
  return playing && !inLobby && !cameraLocked && !onController && focused;
}
