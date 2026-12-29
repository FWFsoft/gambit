#pragma once

#include <cstdio>
#include <string>
#include <vector>

#include "config/WadeConfig.h"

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

enum class Kind { Jab, Cross, Hook, BodyJab, BodyCross, Liver, Uppercut };
struct Punch {
  Kind kind;
  bool leftHand;  // his lead hand, the arm with the tiger stripes
  int contact;    // the clip's frame where the fist lands
  int coil = 0;   // the deepest frame of the wind-up, for a punch that has one
  // Of the way back, spent on the first two frames after contact: the arm
  // stays out where it landed before it comes home.
  float linger = 0.0f;
};

// The clips that leave a trail; null for the rest.
inline const Punch* punchOf(const std::string& clip) {
  // Contact frames come from his takes (WadeConfig.h).
  namespace W = Config::Wade;
  static const Punch JAB{Kind::Jab, true, W::JAB_TAKE.contact},
      CROSS{Kind::Cross, false, W::CROSS_TAKE.contact},
      LEAD_HOOK{Kind::Hook, true, W::HOOK_TAKE.contact},
      REAR_HOOK{Kind::Hook, false, W::HOOK_TAKE.contact},
      BODY_JAB{Kind::BodyJab, true, W::BODY_JAB_TAKE.contact},
      BODY_CROSS{Kind::BodyCross, false, W::BODY_CROSS_TAKE.contact},
      LIVER{Kind::Liver, true, W::LIVER_TAKE.contact},
      UPPERCUT{Kind::Uppercut, false, W::POWER_TAKE.contact,
               W::POWER_COIL_FRAME, 0.55f};
  if (clip == "jab") return &JAB;
  if (clip == "cross") return &CROSS;
  if (clip == "hook_L") return &LEAD_HOOK;
  if (clip == "hook_R") return &REAR_HOOK;
  if (clip == "body") return &BODY_JAB;
  if (clip == "body_cross") return &BODY_CROSS;
  if (clip == "liver") return &LIVER;
  if (clip == "uppercut") return &UPPERCUT;
  return nullptr;
}

// Which frame a punch shows `age` seconds after the key: a wind-up snaps into
// its coil, waits there and goes off, landing exactly at `windup`; the way
// back takes `recover`. A punch with no wind-up starts on contact, because the
// server lands it on the key.
inline float frameAt(const Punch& punch, int frames, float windup,
                     float recover, float age) {
  constexpr float COILED = 0.3f, GOES = 0.8f;  // of the wind-up
  if (age < windup) {
    const float u = age / windup;
    const float coil = static_cast<float>(punch.coil);
    if (u < COILED) return coil * u / COILED;
    if (u < GOES) return coil;
    return coil + (punch.contact - coil) * (u - GOES) / (1.0f - GOES);
  }
  if (recover <= 0.0f) return static_cast<float>(frames);
  const float t = (age - windup) / recover;
  if (punch.linger <= 0.0f) return punch.contact + (frames - punch.contact) * t;
  const float out = punch.contact + 2.0f;
  if (t < punch.linger) return punch.contact + 2.0f * t / punch.linger;
  return out + (frames - out) * (t - punch.linger) / (1.0f - punch.linger);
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
