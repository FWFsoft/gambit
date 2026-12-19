#pragma once

#include <chrono>
#include <cstdint>
#include <functional>

#include "FramePacer.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

class GameLoop {
 public:
  GameLoop();

  void run();
  void tick();  // Single iteration — called by run() or emscripten main loop
  void stop();

  bool isRunning() const { return running; }

  // Demo recording (tools/demo/): draw only the frames the filter asks for
  // and do not hold the loop to 60 per second. Game time is counted in
  // updates, so the game plays the same, only faster than real time.
  void setFastForward(std::function<bool()> drawThisFrame) {
    fastForwardDraw = std::move(drawThisFrame);
  }

 private:
  bool running;
  uint64_t frameNumber;
  float accumulator = 0.0f;
  std::function<bool()> fastForwardDraw;  // empty: draw every frame, paced
  std::chrono::steady_clock::time_point lastFrameTime;

  static constexpr float TARGET_DELTA_MS = 16.67f;  // 60 FPS
  FramePacer pacer{TARGET_DELTA_MS};
  static constexpr float MAX_FRAME_TIME_MS =
      33.0f;  // 30 FPS minimum (Tiger Style threshold)

#ifdef __EMSCRIPTEN__
  static void emscriptenMainLoop(void* arg);
#endif
};
