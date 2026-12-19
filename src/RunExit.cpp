#include "RunExit.h"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace RunExit {

void Machine::place(float x, float y) {
  x_ = x;
  y_ = y;
  placed = true;
}

bool Machine::open() {
  if (!enabled() || stage_ != Stage::None) return false;
  stage_ = Stage::Open;
  waited = 0.0f;
  left = 0.0f;
  return true;
}

void Machine::reset() {
  stage_ = Stage::None;
  left = 0.0f;
  waited = 0.0f;
  nHere = nCounted = 0;
}

bool Machine::inRing(const Human& h, float ex, float ey) {
  const float dx = h.x - ex, dy = h.y - ey;
  return dx * dx + dy * dy <= EXIT_RADIUS * EXIT_RADIUS;
}

void Machine::forceLeaving() {
  if (stage_ == Stage::Open) {
    stage_ = Stage::Leaving;
    left = LEAVE_S;
  }
}

bool Machine::update(float dt, const std::vector<Human>& humans) {
  assert(dt >= 0.0f);
  if (stage_ != Stage::Open && stage_ != Stage::Leaving) return false;
  nHere = nCounted = 0;
  for (const Human& h : humans) {
    if (!h.alive) continue;  // the dead do not count, and do not block
    nCounted++;
    if (inRing(h, x_, y_)) nHere++;
  }
  if (stage_ == Stage::Open) {
    waited += dt;
    // The first one there starts the countdown. Nobody there for a long
    // while (everyone away, or nobody left alive to walk): it starts anyway.
    if (nHere > 0 || waited >= OPEN_WAIT_S) {
      stage_ = Stage::Leaving;
      left = LEAVE_S;
    } else {
      return false;
    }
  }
  // Everyone alive is in the ring: no reason to wait the rest of it out.
  if (nCounted > 0 && nHere == nCounted) left = std::min(left, ALL_THERE_S);
  left -= dt;
  if (left > 0.0f) return false;
  left = 0.0f;
  stage_ = Stage::Broll;
  return true;
}

void Machine::brollEnded() {
  if (stage_ != Stage::Broll) return;
  stage_ = Stage::Title;
  waited = 0.0f;
}

bool Machine::titleDone(float dt, int humansStillIn) {
  if (stage_ != Stage::Title) return false;
  waited += dt;
  return humansStillIn <= 0 || waited >= TITLE_WAIT_S;
}

}  // namespace RunExit
