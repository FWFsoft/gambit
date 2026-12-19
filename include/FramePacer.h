#pragma once

#include <cassert>

// When the next tick is due (GameLoop). Ticks follow a fixed schedule, one
// every `step` ms from the first, so a sleep that runs long makes the next
// wait shorter instead of making the game slower. A sleep is never exact: on
// an idle Mac it ran about 5 ms long, and a loop that timed each tick from
// the end of the last sleep played the game at about 75% speed.
//
// Time comes in from the caller, in ms, so the rule is testable.
class FramePacer {
 public:
  // After a stall the loop runs ticks without waiting until it is back on
  // schedule. Further behind than this, the rest is let go: a long stall (a
  // laptop waking up) must not play back as a burst of fast game.
  static constexpr double MAX_BEHIND_MS = 100.0;

  explicit FramePacer(double stepMs) : step(stepMs) { assert(stepMs > 0.0); }

  // A tick's work is done at `nowMs`: how long to wait before the next one.
  // 0 when it is already due.
  double waitAfterTick(double nowMs) {
    if (!started) {
      started = true;
      due = nowMs;
    }
    due += step;
    if (nowMs - due > MAX_BEHIND_MS) due = nowMs - MAX_BEHIND_MS;
    return due > nowMs ? due - nowMs : 0.0;
  }

  // The loop was not paced for a while (fast forward): start a new schedule.
  void restart() { started = false; }

 private:
  double step;
  double due = 0.0;
  bool started = false;
};
