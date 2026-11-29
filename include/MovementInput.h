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
};
