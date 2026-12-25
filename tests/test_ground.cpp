// Ground shapes (Ground.h): what is drawn on the floor is what hits. Each
// shape is walked round its drawn edge: a point just inside is hit and one
// just outside is not, to the left, right, up, down and on the diagonals.
#undef NDEBUG
#include "Ground.h"

#include <cassert>
#include <iostream>

namespace {

constexpr float IN = 0.98f, OUT = 1.02f;

void testCircle() {
  const float x = 400.0f, y = -250.0f, r = 200.0f;
  // The oval as it is drawn: r across, half of it up and down.
  for (int i = 0; i < 16; i++) {
    const float a = Ground::PI * i / 8.0f;
    const float ex = std::cos(a) * r, ey = std::sin(a) * r * 0.5f;
    assert(Ground::inCircle(x, y, r, x + ex * IN, y + ey * IN, 0.0f));
    assert(!Ground::inCircle(x, y, r, x + ex * OUT, y + ey * OUT, 0.0f));
  }
  // The round body: 20 px of it, whichever side it comes from.
  assert(Ground::inCircle(x, y, r, x + r + 19.0f, y, 20.0f));
  assert(!Ground::inCircle(x, y, r, x + r + 21.0f, y, 20.0f));
  assert(Ground::inCircle(x, y, r, x, y + r * 0.5f + 19.0f, 20.0f));
  assert(!Ground::inCircle(x, y, r, x, y + r * 0.5f + 21.0f, 20.0f));
  std::cout << "  ok: a circle hits the oval it is drawn as\n";
}

void testCone() {
  const float x = 30.0f, y = 70.0f, range = 300.0f;
  const float half = 25.0f * Ground::PI / 180.0f;
  for (int i = 0; i < 8; i++) {  // aimed right, down-right, down, ...
    const float dx = std::cos(Ground::PI * i / 4.0f);
    const float dy = std::sin(Ground::PI * i / 4.0f);
    const float mid = Ground::angle(dx, dy);
    // A point as the drawing places it: a ground angle, then squashed.
    auto hit = [&](float angle, float length) {
      return Ground::inCone(x, y, dx, dy, range, half,
                            x + std::cos(angle) * length,
                            y + std::sin(angle) * length * 0.5f, 0.0f, 0.0f);
    };
    assert(hit(mid, range * IN) && !hit(mid, range * OUT));
    for (float side : {-1.0f, 1.0f}) {
      assert(hit(mid + side * half * IN, range * 0.7f));
      assert(!hit(mid + side * half * OUT, range * 0.7f));
    }
    // It still points where it was aimed.
    const Ground::Vec tip = Ground::along(dx, dy, range);
    assert(std::fabs(tip.x * dy - tip.y * dx) < 0.01f);
    assert(tip.x * dx + tip.y * dy > 0.0f);
  }
  std::cout << "  ok: a cone hits the wedge it is drawn as, any way it faces\n";
}

void testLine() {
  const float x = -80.0f, y = 40.0f, length = 400.0f, halfWidth = 45.0f;
  for (int i = 0; i < 8; i++) {
    const float dx = std::cos(Ground::PI * i / 4.0f);
    const float dy = std::sin(Ground::PI * i / 4.0f);
    const float a = Ground::angle(dx, dy);
    auto at = [&](float far, float side, float& px, float& py) {
      px = x + std::cos(a) * far - std::sin(a) * side;
      py = y + (std::sin(a) * far + std::cos(a) * side) * 0.5f;
    };
    float px, py;
    const Ground::Vec end = Ground::along(dx, dy, length);
    auto both = [&](bool want) {
      assert(Ground::inBand(x, y, dx, dy, length, halfWidth, px, py) == want);
      assert(Ground::inLine(x, y, x + end.x, y + end.y, halfWidth, px, py,
                            0.0f) == want);
    };
    for (float side : {-1.0f, 1.0f}) {
      at(length * 0.5f, side * halfWidth * IN, px, py);
      both(true);
      at(length * 0.5f, side * halfWidth * OUT, px, py);
      both(false);
    }
    // Square ends on the band, round ones on the line.
    at(length * OUT, 0.0f, px, py);
    assert(!Ground::inBand(x, y, dx, dy, length, halfWidth, px, py));
    at(length + halfWidth * OUT, 0.0f, px, py);
    both(false);
  }
  std::cout << "  ok: a line hits the strip it is drawn as\n";
}

}  // namespace

int main() {
  std::cout << "Ground shapes\n";
  testCircle();
  testCone();
  testLine();
  std::cout << "All ground shape tests passed\n";
  return 0;
}
