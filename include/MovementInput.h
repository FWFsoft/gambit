#pragma once

#include "config/ScreenConfig.h"
#include "config/TimingConfig.h"

class CollisionSystem;

struct MovementInput {
  // Input state
  bool moveLeft;
  bool moveRight;
  bool moveUp;
  bool moveDown;
  // Analog direction (click-to-move steering), each axis -1..1. When either
  // is non-zero it is used instead of the four flags. Always built from the
  // packet's quantised bytes (fromPacketAxis) so client and server agree.
  float dirX = 0.0f;
  float dirY = 0.0f;

  // Simulation context
  float deltaTime;
  float worldWidth;
  float worldHeight;
  const CollisionSystem* collisionSystem;
  // Optional leash: when leashRadius > 0 the player is kept within that
  // distance of (leashX, leashY). The lobby uses it to hold the crew at the
  // ship. Shared by server and prediction so the two agree.
  float leashX = 0.0f;
  float leashY = 0.0f;
  float leashRadius = 0.0f;

  // Constructors for convenience
  MovementInput()
      : moveLeft(false),
        moveRight(false),
        moveUp(false),
        moveDown(false),
        deltaTime(Config::Timing::TARGET_DELTA_MS),
        worldWidth(static_cast<float>(Config::Screen::WIDTH)),
        worldHeight(static_cast<float>(Config::Screen::HEIGHT)),
        collisionSystem(nullptr) {}

  MovementInput(bool left, bool right, bool up, bool down, float dt, float ww,
                float wh, const CollisionSystem* cs = nullptr)
      : moveLeft(left),
        moveRight(right),
        moveUp(up),
        moveDown(down),
        deltaTime(dt),
        worldWidth(ww),
        worldHeight(wh),
        collisionSystem(cs) {}

  // A steering direction to the bytes ClientInputPacket carries, and back.
  static int8_t toPacketAxis(float v) {
    float c = v < -1.0f ? -1.0f : (v > 1.0f ? 1.0f : v);
    return static_cast<int8_t>(c * 127.0f + (c >= 0.0f ? 0.5f : -0.5f));
  }
  static float fromPacketAxis(int8_t v) { return static_cast<float>(v) / 127.0f; }
  void setAnalog(int8_t x, int8_t y) {
    dirX = fromPacketAxis(x);
    dirY = fromPacketAxis(y);
  }
};
