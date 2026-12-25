// Full screen: the 1280x720 picture is centred, never stretched, and the
// mouse maps back to it on 16:9, 16:10 and ultrawide windows.
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <iostream>

#include "Letterbox.h"

namespace {

bool near(float a, float b) { return std::abs(a - b) < 1e-3f; }

void sixteenNineFillsTheWindow() {
  const Letterbox::Fit f = Letterbox::fit(1920, 1080);
  assert(near(f.scale, 1.5f) && near(f.offsetX, 0) && near(f.offsetY, 0));
  assert(near(f.layoutX(1920), 1280) && near(f.layoutY(540), 360));
  const Letterbox::Rect r = Letterbox::rectFor(1920, 1080);
  assert(r.x == 0 && r.y == 0 && r.w == 1920 && r.h == 1080);
}

void ultrawideGetsBarsAtTheSides() {
  const Letterbox::Fit f = Letterbox::fit(3440, 1440);  // 21:9
  assert(near(f.scale, 2.0f));  // 1440 / 720, not 3440 / 1280
  assert(near(f.offsetX, (3440 - 2560) * 0.5f) && near(f.offsetY, 0));
  // The window's centre is the picture's centre, and the picture's left
  // edge is where the bar ends.
  assert(near(f.layoutX(1720), 640) && near(f.layoutY(720), 360));
  assert(near(f.layoutX(f.offsetX), 0));
  assert(f.layoutX(0) < 0 && f.layoutX(3439) > 1280);
  const Letterbox::Rect r = Letterbox::rectFor(3440, 1440);
  assert(r.w == 2560 && r.h == 1440 && r.x == 440 && r.y == 0);
}

void sixteenTenGetsBarsAboveAndBelow() {
  const Letterbox::Fit f = Letterbox::fit(1920, 1200);
  assert(near(f.scale, 1.5f) && near(f.offsetX, 0) && near(f.offsetY, 60));
  assert(near(f.layoutY(60), 0) && near(f.layoutY(1140), 720));
  const Letterbox::Rect r = Letterbox::rectFor(1920, 1200);
  assert(r.w == 1920 && r.h == 1080 && r.x == 0 && r.y == 60);
}

void aRetinaDrawableKeepsTheSameShape() {
  // Mouse in points, picture in pixels: both pick the same shape.
  const Letterbox::Fit f = Letterbox::fit(1728, 1117);
  const Letterbox::Rect r = Letterbox::rectFor(3456, 2234);
  assert(near(f.scale * 2.0f * 1280, static_cast<float>(r.w)) ||
         std::abs(f.scale * 2.0f * 1280 - r.w) < 2.0f);
  assert(r.x >= 0 && r.y >= 0 && r.x + r.w <= 3456 && r.y + r.h <= 2234);
}

}  // namespace

int main() {
  sixteenNineFillsTheWindow();
  ultrawideGetsBarsAtTheSides();
  sixteenTenGetsBarsAboveAndBelow();
  aRetinaDrawableKeepsTheSameShape();
  std::cout << "Letterbox: all tests passed\n";
  return 0;
}
