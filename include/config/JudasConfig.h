#pragma once

namespace Config {

// Judas, the Fallen Ronin (docs/design/JUDAS_DOSSIER.md). Every number is a
// first pass for the prototype: the dossier's own are PROPOSED, and damage,
// ranges and the extension caps are not in it at all. Distances are world
// units (55 to a metre), times are ms.
namespace Judas {

constexpr float GCD_MS = 800.0f;
// The long sheathe after a full cast; the wounds resolve when it ends.
constexpr float SHEATHE_MS = 600.0f;
// He walks calmly while preparing, sheathing and during R.
constexpr float PREP_MOVE = 0.6f;

// The golden window, from this share of the cast, this long. A Q on its
// first moment is perfect; on its last it is late.
constexpr float WINDOW_START = 0.4f;
constexpr float WINDOW_MS = 200.0f;
// Damage by how long he prepared: from 40% to 200% of the technique's base.
constexpr float CHARGE_MIN = 0.4f;
constexpr float CHARGE_GAIN = 1.6f;

// Mastery: perfect draws, his own sword damage only.
constexpr int MASTERY_MAX = 5;
constexpr float MASTERY_DAMAGE = 0.06f;
constexpr float MASTERY_DECAY_MS = 10000.0f;

// Rot, and making wounds last longer. An extension adds real ticks. No
// wound may have more than its own full length plus the cap left to run.
constexpr float ROT_MS = 12000.0f;
constexpr float ROT_TICK_MS = 1000.0f;
constexpr float EXTEND_CAP_MS = 6000.0f;

// Q, Draw: an instant line.
constexpr float DRAW_DAMAGE = 48.0f;
constexpr float DRAW_RANGE = 170.0f;
constexpr float DRAW_HALF_WIDTH = 26.0f;

// W, Crescent Moon: a wide line, no cooldown.
constexpr float CRESCENT_CAST_MS = 1600.0f;
constexpr float CRESCENT_DAMAGE = 75.0f;
constexpr float CRESCENT_RANGE = 330.0f;
constexpr float CRESCENT_HALF_WIDTH = 60.0f;

// E, Crosscut: one enemy, its wounds extended before the cut lands.
constexpr float CROSSCUT_CAST_MS = 1800.0f;
constexpr float CROSSCUT_COOLDOWN_MS = 6000.0f;
constexpr float CROSSCUT_DAMAGE = 85.0f;
constexpr float CROSSCUT_RANGE = 300.0f;
constexpr float CROSSCUT_EXTEND_MS = 3000.0f;

// F, Sever: a long thin cut, full on the first enemy. The dossier's 8 s
// from the release cannot repeat inside its own 8 s cycle; it recommends 6.
constexpr float SEVER_CAST_MS = 2000.0f;
constexpr float SEVER_COOLDOWN_MS = 6000.0f;
constexpr float SEVER_DAMAGE = 130.0f;
constexpr float SEVER_RANGE = 300.0f;
constexpr float SEVER_HALF_WIDTH = 30.0f;
constexpr float SEVER_BEHIND = 0.5f; // everyone after the first

// D, Passing Cut: always the same dash, through the target.
constexpr float PASSING_CAST_MS = 1600.0f;
constexpr int PASSING_CHARGES = 3;
constexpr float PASSING_RECHARGE_MS = 8000.0f;
constexpr float PASSING_DAMAGE = 80.0f;
constexpr float PASSING_DISTANCE = 260.0f;
constexpr float PASSING_RANGE = 190.0f; // shorter than the dash
constexpr float PASSING_HALF_WIDTH = 34.0f;
constexpr float PASSING_DASH_MS = 130.0f;

// A locked target may drift this far past the range before the draw misses.
constexpr float TARGET_SLACK = 60.0f;
// How far from the cursor a target is picked up.
constexpr float TARGET_PICK = 140.0f;

// R, Moment of Silence: cuts at 0, 1, 2 and 3 s, the click at 4 s.
constexpr float SILENCE_COOLDOWN_MS = 80000.0f;
constexpr float SILENCE_MS = 4000.0f;
constexpr float SILENCE_PULSE_MS = 1000.0f;
constexpr int SILENCE_PULSES = 4;
constexpr float SILENCE_RADIUS = 210.0f;
constexpr float SILENCE_DAMAGE = 60.0f; // Rot, each cut
constexpr float SILENCE_EXTEND_MS = 1000.0f;

} // namespace Judas
} // namespace Config
