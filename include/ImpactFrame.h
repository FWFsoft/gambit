#pragma once

#include <cassert>
#include <cmath>

#include "config/LookConfig.h"

// The impact frame: on the biggest hits, for one beat, the floor turns one
// flat colour, bodies turn to black ink and only the effects stay lit (the
// spell effects playbook's lab, the Wade mock-up's Power Shot). It darkens
// the screen instead of flashing it white, and at most once a second
// (photosensitivity, the playbook's "Pillar conflicts").
//
// Client-only presentation state. ArenaView starts it, paints the floor and
// the ink, and PresentationLayer turns the glow off while it lasts.
namespace ImpactFrame {

struct State {
  double start = -1.0e9;  // seconds (the view's clock)
  float colour[3] = {0, 0, 0};  // linear light: the floor's flat colour
  float core[3] = {0, 0, 0};    // linear light: the speed lines' colour
  float x = 0.0f, y = 0.0f;     // layout pixels: where the blow landed
  bool calm = false;  // Settings: "Reduce flashes and shake"
  // The effect techniques from the playbook, each a switch in the F3 look
  // panel, so they can be compared on and off in the game.
  bool halo = true;          // the third, warm, widest glow
  bool impactFrames = true;  // this file
  bool allyDim = true;       // other players' effects drawn dimmer
  bool coverRedraw = true;   // bodies under an effect drawn again on top
  double now = 0.0;   // the view's clock this frame
  // Latched once a frame in setNow, so every layer (the floor, sprites, the
  // live heroes drawn later in a callback, the composite) agrees: a frame
  // that starts one shows it from the next frame on, all at once.
  bool lit = false;
};

inline State &state() {
  static State s;
  return s;
}

inline void setCalm(bool on) { state().calm = on; }
inline bool calm() { return state().calm; }
inline void setNow(double seconds) {
  State &s = state();
  s.now = seconds;
  const double age = s.now - s.start;
  s.lit = age >= 0.0 && age < Config::Look::IMPACT_SECONDS;
}

// Starts one if allowed: not calm, and none in the last IMPACT_GAP_SECONDS.
// coreRgb: the move's core tone (linear, may be above 1).
inline bool trigger(const float coreRgb[3], float x, float y) {
  namespace L = Config::Look;
  State &s = state();
  if (s.calm || !s.impactFrames) return false;
  if (s.now - s.start < L::IMPACT_GAP_SECONDS) return false;
  s.start = s.now;
  assert(std::isfinite(x) && std::isfinite(y));
  s.x = x;
  s.y = y;
  for (int i = 0; i < 3; i++) {
    assert(std::isfinite(coreRgb[i]) && coreRgb[i] >= 0.0f);
    s.colour[i] = coreRgb[i] * L::IMPACT_TONE;
    s.core[i] = coreRgb[i];
  }
  return true;
}

inline bool active() { return state().lit; }

}  // namespace ImpactFrame
