#pragma once

#include <cstdio>
#include <string>
#include <vector>

// The rules behind Wade's punch trails, without any drawing, so a test can
// hold them against the baked art (tests/test_punch_fx.cpp).
namespace PunchFx {

// One fist in one baked cell, in sheet pixels from the feet pivot
// (assets/sprites/actors/fists.txt, tools/sprite_forge/fists.py).
struct Fist {
  float x = 0, y = 0;
  bool near = true;  // nearer the camera than his chest
};
struct Cell {
  Fist left, right;
};

enum class Kind { Jab, Cross, Hook };
struct Punch {
  Kind kind;
  bool leftHand;  // his lead hand, the arm with the tiger stripes
  int contact;    // the clip's frame where the fist lands
};

// The clips that leave a trail; null for the rest.
inline const Punch* punchOf(const std::string& clip) {
  static const Punch JAB{Kind::Jab, true, 4}, CROSS{Kind::Cross, false, 5},
      LEAD_HOOK{Kind::Hook, true, 3}, REAR_HOOK{Kind::Hook, false, 3};
  if (clip == "jab") return &JAB;
  if (clip == "cross") return &CROSS;
  if (clip == "hook_L") return &LEAD_HOOK;
  if (clip == "hook_R") return &REAR_HOOK;
  return nullptr;
}

// A hook swings from its own side across to the other: +1 is clockwise on
// the screen (his left to his right), -1 the other way.
inline float hookWay(bool leftHand) { return leftHand ? 1.0f : -1.0f; }

// "lx,ly,lnear,rx,ry,rnear"
inline bool parse(const std::string& text, Cell& cell) {
  int leftNear = 0, rightNear = 0;
  if (std::sscanf(text.c_str(), "%f,%f,%d,%f,%f,%d", &cell.left.x, &cell.left.y,
                  &leftNear, &cell.right.x, &cell.right.y, &rightNear) != 6) {
    return false;
  }
  cell.left.near = leftNear != 0;
  cell.right.near = rightNear != 0;
  return true;
}

}  // namespace PunchFx
