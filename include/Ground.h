#pragma once

#include <algorithm>
#include <cmath>

// Shapes on the ground, seen by the camera at 2:1. One world unit is one
// screen pixel in both directions, so a circle lying on the floor reaches
// `radius` to the left and right and half of it up and down.
//
// The server's hit tests, the crew's dodging and the drawing all go through
// here, so what is drawn is what hits. Positions and directions going in are
// world (screen) ones; radii, widths and half angles are ground ones.
//
// A body is not flattened: it is the same round circle the collision uses,
// so a big body never keeps a hero out of his own reach above or below it.
//
// Not for things in the air (projectiles, explosions), walking or collision.
namespace Ground {

constexpr float SQUASH = 0.5f;  // a ground length up the screen, in pixels
constexpr float PI = 3.14159265f;

struct Vec {
  float x, y;
};

// A world offset, unfolded onto the ground.
inline Vec unfold(float dx, float dy) { return {dx, dy / SQUASH}; }

// How far apart two world points are on the ground.
inline float dist(float x0, float y0, float x1, float y1) {
  return std::hypot(x1 - x0, (y1 - y0) / SQUASH);
}

// A world direction (any length) as an angle on the ground, and back. The
// unfolded shape, drawn squashed, still points along the world direction.
inline float angle(float dirX, float dirY) {
  return std::atan2(dirY / SQUASH, dirX);
}
inline float angle(float worldAngle) {
  return angle(std::cos(worldAngle), std::sin(worldAngle));
}

// The world offset `length` of ground along a world direction.
inline Vec along(float dirX, float dirY, float length) {
  const float a = angle(dirX, dirY);
  return {std::cos(a) * length, std::sin(a) * length * SQUASH};
}

// How far a round body of `body` reaches along a ground unit vector.
inline float extent(float body, float gx, float gy) {
  return std::hypot(body * gx, body * gy / SQUASH);
}

// The ground between a point and the near side of a body (negative: inside).
inline float gap(float x, float y, float bodyX, float bodyY, float body) {
  const Vec v = unfold(bodyX - x, bodyY - y);
  const float d = std::hypot(v.x, v.y);
  if (d < 0.001f) return -body;
  return d - extent(body, v.x / d, v.y / d);
}

// Does the circle touch the body? body 0 tests the body's centre.
inline bool inCircle(float x, float y, float radius, float bodyX, float bodyY,
                     float body) {
  return gap(x, y, bodyX, bodyY, body) <= radius;
}

// Does the cone touch the body? One overlapping the tip (its near side
// within `tip` pixels of it) always counts.
inline bool inCone(float x, float y, float dirX, float dirY, float range,
                   float halfAngle, float bodyX, float bodyY, float body,
                   float tip) {
  if (std::hypot(bodyX - x, bodyY - y) <= body + tip) return true;
  const Vec v = unfold(bodyX - x, bodyY - y);
  const float d = std::max(0.001f, std::hypot(v.x, v.y));
  const float ux = v.x / d, uy = v.y / d;
  if (d - extent(body, ux, uy) > range) return false;
  float off = std::fabs(std::atan2(uy, ux) - angle(dirX, dirY));
  if (off > PI) off = 2.0f * PI - off;
  return off - std::atan2(extent(body, -uy, ux), d) <= halfAngle;
}

// Does a band between two world points, halfWidth of ground each side and
// round at the ends, touch the body?
inline bool inLine(float x0, float y0, float x1, float y1, float halfWidth,
                   float bodyX, float bodyY, float body) {
  const Vec s = unfold(x1 - x0, y1 - y0), p = unfold(bodyX - x0, bodyY - y0);
  const float len2 = s.x * s.x + s.y * s.y;
  float t = 0.0f;
  if (len2 > 0.001f) {
    t = std::clamp((p.x * s.x + p.y * s.y) / len2, 0.0f, 1.0f);
  }
  return inCircle(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, halfWidth, bodyX,
                  bodyY, body);
}

// The same band with square ends, `length` of ground along a world
// direction, judged on a point.
inline bool inBand(float x, float y, float dirX, float dirY, float length,
                   float halfWidth, float px, float py) {
  const float a = angle(dirX, dirY);
  const float gx = std::cos(a), gy = std::sin(a);
  const Vec p = unfold(px - x, py - y);
  const float far = p.x * gx + p.y * gy;
  return far >= 0.0f && far <= length &&
         std::fabs(p.x * gy - p.y * gx) <= halfWidth;
}

}  // namespace Ground
