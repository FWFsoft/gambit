#pragma once

#include <vector>

// The reveal of Boss 1 (docs/design/DECISIONS.md, "A door into Boss 1"): when
// the first living hero steps through the open den door, the server plays the
// camera moment "boss1_reveal" (assets/camera_moments.csv) once per run.
//
// This is the rule alone, with no server in it, so a test can drive it. The
// server (ServerGameState::updateBossReveal) fills in the facts every tick and
// acts on the verdict.
//
// The map names two markers: "Den door" (the closed door's box) and
// "boss1_reveal" (a point just past it, in the corridor to the boss). A hero
// is through when they stand on the far side of the threshold, judged along
// the line from the door to the threshold, so the map's direction is its own.
// A map without the markers never reveals anything (training, the pack trial,
// the open world, every map but instance0).
namespace BossReveal {

// The Iron Juggernaut's slam, the beat in his shot (the cue "slam" in
// assets/camera_moments.csv): seconds from the cue to his fists landing (the
// dust, the shake and the sound), and to the end of it.
constexpr float SLAM_HIT_SECONDS = 0.95f;
constexpr float SLAM_SECONDS = 1.9f;

struct Hero {
  float x = 0.0f, y = 0.0f;
  bool alive = true;  // a dead or downed hero never starts it
};

struct Facts {
  bool enabled = false;      // the map names both markers
  float doorX = 0.0f, doorY = 0.0f;
  float thresholdX = 0.0f, thresholdY = 0.0f;
  bool doorOpen = false;     // the den door's gate group is dead
  bool seen = false;         // already played (or skipped) this run
  bool momentRunning = false;
  bool bossAsleep = false;   // the Juggernaut stands idle, not pulled
  bool fightOn = false;      // any enemy is chasing or attacking
  std::vector<Hero> heroes;  // everyone in the run, CPU heroes too
};

enum class Verdict {
  Wait,  // nothing to do this tick
  Play,  // start the moment now
  Skip,  // the boss is awake already: no reveal this run
};

inline bool through(const Facts& f, const Hero& h) {
  const float ax = f.thresholdX - f.doorX, ay = f.thresholdY - f.doorY;
  return (h.x - f.thresholdX) * ax + (h.y - f.thresholdY) * ay >= 0.0f;
}

// The rule:
//  - Never before the door is open, and never twice in a run.
//  - If the boss is already awake (someone pulled him from range), there is
//    nothing to reveal: skip it for the run. A shut door cannot be crossed
//    (walking, dashing, Flash and the other blinks all stop at it), so "a hero
//    is through while the door is shut" is a safety net only: it starts the
//    moment the door opens.
//  - Starts when a LIVING hero is through the door. With a fight going on
//    anywhere (an enemy chasing or attacking) it waits until the crew is out
//    of combat, so a reveal never freezes a fight the crew is in the middle
//    of; if the boss wakes first, it is skipped.
inline Verdict decide(const Facts& f) {
  if (!f.enabled || f.seen || !f.doorOpen || f.momentRunning) {
    return Verdict::Wait;
  }
  if (!f.bossAsleep) return Verdict::Skip;
  bool someoneThrough = false;
  for (const Hero& h : f.heroes) {
    if (h.alive && through(f, h)) someoneThrough = true;
  }
  if (!someoneThrough || f.fightOn) return Verdict::Wait;
  return Verdict::Play;
}

}  // namespace BossReveal
