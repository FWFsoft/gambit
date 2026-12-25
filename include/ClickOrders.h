#pragma once

// Click-to-move orders (classic controls, League of Legends as the baseline)
// and the steering that carries them out. Pure logic with no engine state,
// so the client (ClientPrediction) and the CPU players (ArenaSim) issue
// orders and turn them into ClientInput the same way.
//
//   Move        walk to a point.
//   Attack      walk into range of one enemy, then stand and auto-attack it
//               until it dies or another order replaces this one.
//   AttackMove  walk to a point, auto-attacking the nearest enemy that comes
//               within reach on the way; carry on once it is dead.
//
// The server owns the swing itself (AbilitySystem::updateAutoAttack): these
// orders only say where to walk and which enemy to name as the target.

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "Ground.h"
#include "ArenaData.h"
#include "PathFinder.h"

namespace Orders {

// What the player clicked this frame (LocalInputEvent::order).
enum class Click : uint8_t {
  None = 0,
  Smart = 1,      // RMB press: attack the enemy under the cursor, or move
  MoveHold = 2,   // RMB still held: the move point follows the cursor
  AttackMove = 3, // A then LMB: attack-move to the cursor
  // LMB press. Classic: select what is under the cursor. Modern: attack it
  // (or the selected target, or the nearest enemy).
  Primary = 4,
  Stop = 5,       // S: drop the order
  CycleTarget = 6 // Tab: select the next enemy near the hero
};

enum class Kind : uint8_t { None, Move, Attack, AttackMove };

// An enemy as the steering sees it.
struct Foe {
  uint32_t id;
  float x, y;
  float radius;
};

struct Order {
  Kind kind = Kind::None;
  float x = 0.0f, y = 0.0f; // Move / AttackMove destination
  uint32_t targetId = 0;    // Attack / AttackMove's current enemy
  bool engaged = false;     // standing in range, attacking
  // The way around whatever is in the line (PathFinder.h): waypoints still
  // to reach, and where they lead. Empty: the straight line is clear.
  std::vector<Path::Point> path;
  float pathGoalX = 0.0f, pathGoalY = 0.0f;
  bool planned = false;   // a path was made for the current goal
  int replanTicks = 0;    // ticks until a moving goal may be planned again
  // Stuck detection, measured toward the current waypoint: a walk that
  // makes no progress is dropped instead of pushing forever.
  float bestDist = 1e9f;
  int stalledTicks = 0;
};

// Can the hero reach this enemy from (selfX, selfY) without being in direct
// range? (Kade, through a chain of his mirrors.) Optional, for step().
using ReachFn =
    std::function<bool(const Foe &foe, float selfX, float selfY)>;

// One tick of an order: how to move, and which enemy to name as the target
// in ClientInput (0 = none).
struct Steer {
  float dirX = 0.0f, dirY = 0.0f;
  uint32_t attackTargetId = 0;
  bool moving() const { return dirX != 0.0f || dirY != 0.0f; }
};

constexpr float ARRIVE_DISTANCE = 6.0f;
// Clicks this close to an enemy's edge count as clicking the enemy (screen
// pixels at the default zoom are about world units).
constexpr float PICK_SLOP = 22.0f;
// Body picking (pickFoe): the clickable box is bigger than the body. A body
// stands up from its feet, PICK_BODY_HEIGHT radii tall (at least
// PICK_MIN_HEIGHT); the box adds PICK_BODY_SLOP_X either side and
// PICK_BODY_SLOP_Y above and below. It is a box, not an ellipse, so clicks
// between outstretched arms and in the corners count. Generous on purpose:
// a click near an enemy means the enemy, not the ground beside it.
constexpr float PICK_BODY_HEIGHT = 4.5f;
constexpr float PICK_MIN_HEIGHT = 70.0f;
constexpr float PICK_BODY_SLOP_X = 40.0f;
constexpr float PICK_BODY_SLOP_Y = 24.0f;
// Waypoints count as reached this close; a chased target that moved this far
// from where the path leads gets a new path (no sooner than REPLAN_TICKS).
constexpr float WAYPOINT_REACHED = 10.0f;
constexpr float REPLAN_DISTANCE = 48.0f;
constexpr int REPLAN_TICKS = 20;
constexpr int STALL_TICKS = 45;        // 0.75 s without getting closer
constexpr float STALL_PROGRESS = 1.0f; // closer than the best by this much
// An attack-move gives up on an enemy that gets this far beyond its reach.
constexpr float ATTACK_MOVE_LEASH = 260.0f;

inline float distance(float x0, float y0, float x1, float y1) {
  float dx = x1 - x0, dy = y1 - y0;
  return std::sqrt(dx * dx + dy * dy);
}

inline const Foe *findFoe(const std::vector<Foe> &foes, uint32_t id) {
  if (id == 0)
    return nullptr;
  for (const Foe &foe : foes) {
    if (foe.id == id)
      return &foe;
  }
  return nullptr;
}

// The enemy under the point (x, y): the one whose edge is nearest, within
// PICK_SLOP of it. 0 if none.
inline uint32_t foeAt(const std::vector<Foe> &foes, float x, float y) {
  uint32_t best = 0;
  float bestGap = PICK_SLOP;
  for (const Foe &foe : foes) {
    float gap = distance(x, y, foe.x, foe.y) - foe.radius;
    if (gap <= bestGap) {
      bestGap = gap;
      best = foe.id;
    }
  }
  return best;
}

// The enemy whose body the cursor is on. (x, y) is the ground point under
// the cursor. A click on its chest, head or arms counts as well as one at
// its feet (see PICK_BODY_*). 0 if none. What the cursor highlights is what
// a click picks.
inline uint32_t pickFoe(const std::vector<Foe> &foes, float x, float y) {
  uint32_t best = 0;
  float bestScore = 1e9f;
  for (const Foe &foe : foes) {
    float height = std::max(PICK_MIN_HEIGHT, foe.radius * PICK_BODY_HEIGHT);
    float halfW = foe.radius + PICK_BODY_SLOP_X;
    float halfH = height * 0.5f + PICK_BODY_SLOP_Y;
    float cx = foe.x, cy = foe.y - height * 0.5f;
    float nx = (x - cx) / halfW, ny = (y - cy) / halfH;
    if (std::abs(nx) > 1.0f || std::abs(ny) > 1.0f)
      continue; // outside its box
    // Inside several boxes (a crowd): the body whose centre is nearest.
    float score = nx * nx + ny * ny;
    if (score < bestScore) {
      bestScore = score;
      best = foe.id;
    }
  }
  return best;
}

// The enemy nearest (x, y) whose edge is within maxGap of it. 0 if none.
inline uint32_t nearestFoe(const std::vector<Foe> &foes, float x, float y,
                           float maxGap) {
  uint32_t best = 0;
  float bestGap = maxGap;
  for (const Foe &foe : foes) {
    float gap = distance(x, y, foe.x, foe.y) - foe.radius;
    if (gap <= bestGap) {
      bestGap = gap;
      best = foe.id;
    }
  }
  return best;
}

// Tab: the enemy after `current` in order of distance from (x, y), among
// those whose edge is within maxGap; wraps around. 0 if none.
inline uint32_t cycleFoe(const std::vector<Foe> &foes, float x, float y,
                         uint32_t current, float maxGap) {
  std::vector<std::pair<float, uint32_t>> near;
  for (const Foe &foe : foes) {
    float gap = distance(x, y, foe.x, foe.y) - foe.radius;
    if (gap <= maxGap)
      near.push_back({gap, foe.id});
  }
  if (near.empty())
    return 0;
  std::sort(near.begin(), near.end());
  for (size_t i = 0; i < near.size(); i++) {
    if (near[i].second == current)
      return near[(i + 1) % near.size()].second;
  }
  return near.front().second; // nothing selected yet: the nearest
}

inline Order moveTo(float x, float y) {
  Order order;
  order.kind = Kind::Move;
  order.x = x;
  order.y = y;
  return order;
}

inline Order attack(uint32_t foeId) {
  assert(foeId != 0);
  Order order;
  order.kind = Kind::Attack;
  order.targetId = foeId;
  return order;
}

inline Order attackMoveTo(float x, float y) {
  Order order = moveTo(x, y);
  order.kind = Kind::AttackMove;
  return order;
}

namespace detail {

inline void walkToward(Steer &steer, float fromX, float fromY, float toX,
                       float toY) {
  float d = distance(fromX, fromY, toX, toY);
  if (d <= 0.001f)
    return;
  steer.dirX = (toX - fromX) / d;
  steer.dirY = (toY - fromY) / d;
}

// True if the walk has stalled for too long (the order should be dropped).
inline bool stalled(Order &order, float remaining) {
  if (remaining < order.bestDist - STALL_PROGRESS) {
    order.bestDist = remaining;
    order.stalledTicks = 0;
    return false;
  }
  return ++order.stalledTicks >= STALL_TICKS;
}

inline void forgetPath(Order &order) {
  order.path.clear();
  order.planned = false;
  order.replanTicks = 0;
}

// Head for (toX, toY), around anything in the way when `blocked` is given.
// Returns false when a planned path has run out short of the goal (it cannot
// be reached: the hero is as close as the ground allows).
inline bool walkTo(Order &order, Steer &steer, float selfX, float selfY,
                   float toX, float toY, const Path::BlockedFn *blocked,
                   bool goalMoves) {
  if (!blocked) {
    walkToward(steer, selfX, selfY, toX, toY);
    return true;
  }
  if (order.replanTicks > 0)
    order.replanTicks--;
  bool goalMoved = distance(order.pathGoalX, order.pathGoalY, toX, toY) >
                   (goalMoves ? REPLAN_DISTANCE : 0.5f);
  if (!order.planned || (goalMoved && order.replanTicks == 0)) {
    order.path = Path::find(selfX, selfY, toX, toY, *blocked);
    order.pathGoalX = toX;
    order.pathGoalY = toY;
    order.planned = true;
    order.replanTicks = goalMoves ? REPLAN_TICKS : 0;
    order.bestDist = 1e9f;
    order.stalledTicks = 0;
  }
  while (!order.path.empty() &&
         distance(selfX, selfY, order.path.front().x, order.path.front().y) <=
             WAYPOINT_REACHED) {
    order.path.erase(order.path.begin());
    order.bestDist = 1e9f;  // a new leg: progress is measured afresh
    order.stalledTicks = 0;
  }
  if (order.path.empty()) {
    if (goalMoves) {
      // A chase: the target is near or the path ran out; plan again soon.
      order.planned = false;
      walkToward(steer, selfX, selfY, toX, toY);
      return true;
    }
    if (distance(selfX, selfY, toX, toY) <= WAYPOINT_REACHED) {
      walkToward(steer, selfX, selfY, toX, toY);  // the last few steps
      return true;
    }
    return false;  // the path ended short: as close as the ground allows
  }
  walkToward(steer, selfX, selfY, order.path.front().x, order.path.front().y);
  return true;
}

// Close on `foe` and attack it once in range. attackRange 0 (an LMB that is
// not an auto-attack yet): follow it to arm's length instead.
inline Steer engage(Order &order, const Foe &foe, float selfX, float selfY,
                    float attackRange, const Path::BlockedFn *blocked,
                    const ReachFn *reach, bool onGround) {
  Steer steer;
  float gap = onGround && attackRange > 0.0f
                  ? Ground::gap(selfX, selfY, foe.x, foe.y, foe.radius)
                  : distance(selfX, selfY, foe.x, foe.y) - foe.radius;
  if (attackRange <= 0.0f) {
    if (gap > Arena::Tuning::PLAYER_RADIUS) {
      walkTo(order, steer, selfX, selfY, foe.x, foe.y, blocked, true);
    }
    return steer;
  }
  // Stop a little inside the range; only chase again once it is out of it,
  // so a step by the target does not break the streak.
  float stopAt = attackRange - Arena::Tuning::ATTACK_RANGE_MARGIN;
  bool outOfRange = order.engaged ? gap > attackRange : gap > stopAt;
  // Out of direct range, it may still be reachable another way (Kade's
  // mirror chains): then this is in range too.
  if (outOfRange && reach && *reach && (*reach)(foe, selfX, selfY)) {
    outOfRange = false;
  }
  if (outOfRange) {
    order.engaged = false;
    walkTo(order, steer, selfX, selfY, foe.x, foe.y, blocked, true);
    return steer;
  }
  order.engaged = true;
  forgetPath(order);
  steer.attackTargetId = foe.id;
  return steer;
}

} // namespace detail

// Carry out `order` for one tick from (selfX, selfY). Ends the order (kind
// None) when it is done: arrived (or as close as the ground allows), target
// gone (an attack on an enemy that died stops right there), or stuck. With
// `blocked`, walks go around solid things (PathFinder.h); without, straight.
// `onGround`: the attack is a swing (Arena::swingsOnGround).
inline Steer step(Order &order, float selfX, float selfY, float attackRange,
                  const std::vector<Foe> &foes,
                  const Path::BlockedFn *blocked = nullptr,
                  const ReachFn *reach = nullptr, bool onGround = false) {
  Steer steer;
  switch (order.kind) {
  case Kind::None:
    return steer;

  case Kind::Attack: {
    const Foe *foe = findFoe(foes, order.targetId);
    if (!foe) {
      order = Order{}; // dead or out of sight: stand where you are
      return steer;
    }
    return detail::engage(order, *foe, selfX, selfY, attackRange, blocked,
                          reach, onGround);
  }

  case Kind::AttackMove: {
    if (attackRange > 0.0f) {
      const Foe *foe = findFoe(foes, order.targetId);
      if (foe && distance(selfX, selfY, foe->x, foe->y) - foe->radius >
                     attackRange + ATTACK_MOVE_LEASH) {
        foe = nullptr; // it got away: back to the walk
      }
      if (!foe) {
        uint32_t before = order.targetId;
        order.targetId =
            nearestFoe(foes, selfX, selfY,
                       attackRange + Arena::Tuning::ATTACK_MOVE_ACQUIRE);
        order.engaged = false;
        if (order.targetId != before)
          detail::forgetPath(order);
        foe = findFoe(foes, order.targetId);
      }
      if (foe) {
        // Fighting is progress: the walk's stall clock starts over.
        order.bestDist = 1e9f;
        order.stalledTicks = 0;
        return detail::engage(order, *foe, selfX, selfY, attackRange, blocked,
                          reach, onGround);
      }
      if (order.planned &&
          distance(order.pathGoalX, order.pathGoalY, order.x, order.y) > 0.5f) {
        detail::forgetPath(order); // was chasing: back to the walk's own path
      }
    }
    [[fallthrough]];
  }

  case Kind::Move: {
    float remaining = distance(selfX, selfY, order.x, order.y);
    if (remaining <= ARRIVE_DISTANCE) {
      order = Order{};
      return steer;
    }
    bool reachable = detail::walkTo(order, steer, selfX, selfY, order.x,
                                    order.y, blocked, false);
    const float leg = order.path.empty()
                          ? remaining
                          : distance(selfX, selfY, order.path.front().x,
                                     order.path.front().y);
    if (!reachable || detail::stalled(order, leg)) {
      order = Order{};
      return Steer{};
    }
    return steer;
  }
  }
  return steer;
}

// While the hero's own swing is winding up, the server has committed to it:
// stand still and keep naming its target, even if the target stepped out of
// reach (chasing now would cancel the swing). A new move order is not
// held: walking away is how a classic player cancels on purpose.
inline void holdForSwing(const Order &order, Steer &steer) {
  if ((order.kind != Kind::Attack && order.kind != Kind::AttackMove) ||
      order.targetId == 0) {
    return;
  }
  steer.dirX = steer.dirY = 0.0f;
  steer.attackTargetId = order.targetId;
}

} // namespace Orders
