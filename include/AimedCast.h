#pragma once

#include <cstdint>

#include "NetworkProtocol.h"

// An ability that is aimed before it is cast: pressing it only shows where it
// would land (ArenaView draws that), and a click casts it there. A controller
// has no click, so holding the button shows it and letting go casts.
//
// Volgore's Chain Drag (Shift+Q) is the only one. All of this is on the
// player's own machine; the server sees an ordinary press at the click, so
// the crew's pilots cast it as they always did.
struct AimedCast {
  static constexpr uint8_t CHORD =
      InputButtons::Mobility | InputButtons::Special;
  static constexpr int SLOT = 5;  // Shift+Q
  // The click is sent as a held press for this long, so losing one packet
  // does not lose the cast.
  static constexpr float PRESS_MS = 80.0f;

  bool armed = false;

  void cancel() { armed = false; }
  // The click is on its way to the server.
  bool pressing() const { return pressMs > 0.0f; }

  // The click it was waiting for. False: it was not waiting.
  bool click() {
    if (!armed) return false;
    armed = false;
    pressMs = PRESS_MS;
    return true;
  }

  // The buttons to send in place of the ones held. `can`: the ability is off
  // cooldown and may be cast. Pressing it again puts it away, and so does any
  // other ability.
  uint8_t filter(uint8_t held, bool can, bool pad, float dtMs) {
    const bool q = (held & InputButtons::Special) != 0;
    const bool chord = (held & CHORD) == CHORD;
    if (!can) armed = false;
    if (chord && !chordHeld) {
      armed = can && !armed;
      onPad = pad;
      swallowQ = true;  // until Q comes up: letting go of Shift is not a Q
    }
    chordHeld = chord;
    if (!q) {
      swallowQ = false;
      if (armed && onPad) click();
    }
    constexpr uint8_t OWN = CHORD | InputButtons::Primary;
    if ((held & ~OWN) != 0 || (q && !swallowQ)) armed = false;

    if (pressMs > 0.0f) {
      pressMs -= dtMs;
      return CHORD;
    }
    return swallowQ ? held & ~InputButtons::Special : held;
  }

 private:
  bool chordHeld = false;
  bool swallowQ = false;
  bool onPad = false;
  float pressMs = 0.0f;
};
