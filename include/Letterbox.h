#pragma once

#include <algorithm>
#include <cassert>

#include "config/ScreenConfig.h"

// The game draws and reads the mouse in a fixed 1280x720 layout. A window of
// another shape (full screen on an ultrawide or a 16:10 panel) shows that
// picture at its own aspect ratio, centred, with bars at the sides or top: the
// picture is never stretched, and the view never shows more of the world than
// a 16:9 window does.
namespace Letterbox {

// Where the picture sits in a window, in window points (what SDL reports
// for the window size and the mouse).
struct Fit {
  float scale;  // window points per layout pixel
  float offsetX;
  float offsetY;

  // A window point to layout coordinates. Points in the bars land outside
  // 0..WIDTH / 0..HEIGHT.
  float layoutX(float windowX) const { return (windowX - offsetX) / scale; }
  float layoutY(float windowY) const { return (windowY - offsetY) / scale; }
};

inline Fit fit(int windowW, int windowH) {
  assert(windowW > 0 && windowH > 0);
  const float scale = std::min(
      static_cast<float>(windowW) / static_cast<float>(Config::Screen::WIDTH),
      static_cast<float>(windowH) / static_cast<float>(Config::Screen::HEIGHT));
  return {scale, (windowW - Config::Screen::WIDTH * scale) * 0.5f,
          (windowH - Config::Screen::HEIGHT * scale) * 0.5f};
}

// The picture's rectangle in framebuffer pixels (OpenGL origin: bottom
// left). Set by Window whenever its size changes; w == 0 until then.
struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
};

inline Rect& rect() {
  static Rect current;
  return current;
}

inline Rect rectFor(int drawableW, int drawableH) {
  assert(drawableW > 0 && drawableH > 0);
  const double pixelScale =
      std::min(static_cast<double>(drawableW) / Config::Screen::WIDTH,
               static_cast<double>(drawableH) / Config::Screen::HEIGHT);
  Rect r;
  r.w =
      std::min(drawableW, static_cast<int>(Config::Screen::WIDTH * pixelScale));
  r.h = std::min(drawableH,
                 static_cast<int>(Config::Screen::HEIGHT * pixelScale));
  r.x = (drawableW - r.w) / 2;
  r.y = (drawableH - r.h) / 2;
  return r;
}

}  // namespace Letterbox
