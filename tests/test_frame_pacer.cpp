// The game runs at real speed however badly the machine sleeps.
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <initializer_list>

#include "FramePacer.h"

namespace {

constexpr double STEP = 16.67;

// Plays `ticks` ticks on a clock where each takes `work` ms and a wait runs
// `late` ms long (a wait under 1 ms is skipped and whole ms are slept, as
// GameLoop does). Returns the real time they took.
double play(FramePacer& pacer, int ticks, double work, double late,
            double& now) {
  const double from = now;
  for (int i = 0; i < ticks; i++) {
    now += work;
    const double wait = pacer.waitAfterTick(now);
    // A rounded-down sleep starts a tick up to 1 ms early, never more.
    assert(wait >= 0.0 && wait <= STEP + 1.0);
    if (wait >= 1.0) now += std::floor(wait) + late;
  }
  return now - from;
}

void testRealSpeedWhateverTheSleep() {
  // Exact, 5.5 ms long (an idle Mac), and Windows' coarse 15.6 ms timer.
  for (const double late : {0.0, 0.9, 5.5, 15.0}) {
    for (const double work : {0.1, 3.0, 12.0}) {
      FramePacer pacer(STEP);
      double now = 1234.5;
      const double took = play(pacer, 3600, work, late, now);
      const double want = 3600 * STEP;
      if (std::fabs(took - want) > 40.0) {
        std::printf("work %.1f late %.1f: %.0f ms, want %.0f\n", work, late,
                    took, want);
        assert(false);
      }
    }
  }
}

void testAShortStallIsMadeUp() {
  FramePacer pacer(STEP);
  double now = 0.0;
  play(pacer, 60, 1.0, 0.0, now);
  const double before = now;
  now += 80.0;  // one slow tick
  play(pacer, 120, 1.0, 0.0, now);
  assert(std::fabs((now - before) - 120 * STEP) < 20.0);
}

void testALongStallIsLetGo() {
  FramePacer pacer(STEP);
  double now = 0.0;
  play(pacer, 60, 1.0, 0.0, now);
  now += 60000.0;  // the laptop slept for a minute
  int burst = 0;
  while (pacer.waitAfterTick(now) == 0.0) {
    burst++;
    assert(burst < 10);  // about 100 ms of game, not a minute
  }
  assert(burst >= 5);
}

void testAMachineTooSlowNeverWaits() {
  FramePacer pacer(STEP);
  double now = 0.0;
  now += pacer.waitAfterTick(now);
  for (int i = 0; i < 600; i++) {
    now += 25.0;
    assert(pacer.waitAfterTick(now) == 0.0);
  }
  // And it owes no long burst once it is fast again.
  const double from = now;
  play(pacer, 60, 1.0, 0.0, now);
  assert(now - from > 60 * STEP - FramePacer::MAX_BEHIND_MS - 2 * STEP);
}

void testRestart() {
  FramePacer pacer(STEP);
  double now = 0.0;
  play(pacer, 10, 1.0, 0.0, now);
  now += 5000.0;
  pacer.restart();
  assert(std::fabs(pacer.waitAfterTick(now) - STEP) < 1e-6);
}

}  // namespace

int main() {
  testRealSpeedWhateverTheSleep();
  testAShortStallIsMadeUp();
  testALongStallIsLetGo();
  testAMachineTooSlowNeverWaits();
  testRestart();
  std::printf("frame pacer tests passed\n");
  return 0;
}
