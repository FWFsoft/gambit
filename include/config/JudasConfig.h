#pragma once

namespace Config {

// Judas, the Fallen Ronin (docs/design/JUDAS_DOSSIER.md). Every number is a
// first pass for the prototype: the dossier's own are PROPOSED, and damage,
// ranges and the extension caps are not in it at all. Distances are world
// units (55 to a metre), measured along the ground (Ground.h); times are ms.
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

// The auto attack: he strikes with the hilt or the sheathed sword (Noah, Dec
// 24, 2026). Only between techniques; no Mastery, no global cooldown.
constexpr float HILT_DAMAGE = 16.0f;
constexpr float HILT_SWING_MS = 1200.0f;
constexpr float HILT_REACH = 125.0f;

// Q, Draw: an instant line.
constexpr float DRAW_DAMAGE = 48.0f;
constexpr float DRAW_RANGE = 195.0f;
constexpr float DRAW_HALF_WIDTH = 30.0f;

// W, Crescent Moon: a wide line, no cooldown.
constexpr float CRESCENT_CAST_MS = 1600.0f;
constexpr float CRESCENT_DAMAGE = 75.0f;
constexpr float CRESCENT_RANGE = 380.0f;
constexpr float CRESCENT_HALF_WIDTH = 70.0f;

// E, Crosscut: one enemy, its wounds extended before the cut lands.
constexpr float CROSSCUT_CAST_MS = 1800.0f;
constexpr float CROSSCUT_COOLDOWN_MS = 6000.0f;
constexpr float CROSSCUT_DAMAGE = 85.0f;
constexpr float CROSSCUT_RANGE = 300.0f;
constexpr float CROSSCUT_EXTEND_MS = 3000.0f;

// F, Sever: a long thin cut, full on the first enemy. The dossier's 8 s
// from the release cannot repeat inside its own 8 s cycle, and the 6 it
// recommends fits with nothing to spare: one late tick cost a whole cycle.
constexpr float SEVER_CAST_MS = 2000.0f;
constexpr float SEVER_COOLDOWN_MS = 5500.0f;
constexpr float SEVER_DAMAGE = 130.0f;
constexpr float SEVER_RANGE = 345.0f;
constexpr float SEVER_HALF_WIDTH = 35.0f;
constexpr float SEVER_BEHIND = 0.5f; // everyone after the first

// D, Passing Cut: always the same dash, through the target.
constexpr float PASSING_CAST_MS = 1600.0f;
constexpr int PASSING_CHARGES = 3;
constexpr float PASSING_RECHARGE_MS = 8000.0f;
constexpr float PASSING_DAMAGE = 80.0f;
constexpr float PASSING_DISTANCE = 260.0f;
constexpr float PASSING_RANGE = 190.0f; // shorter than the dash
constexpr float PASSING_HALF_WIDTH = 40.0f;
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
constexpr float SILENCE_RADIUS = 240.0f;
constexpr float SILENCE_DAMAGE = 60.0f; // Rot, each cut
constexpr float SILENCE_EXTEND_MS = 1000.0f;

// The Shift row. Noah set what each one does (Dec 24, 2026); every number is
// a first pass.
// Shift+Q, Parting Heaven: a prepared sweep that cuts shots out of the air.
// The arc keeps cutting for a moment after the draw.
constexpr float PARTING_CAST_MS = 1200.0f;
constexpr float PARTING_COOLDOWN_MS = 8000.0f;
constexpr float PARTING_DAMAGE = 55.0f;
constexpr float PARTING_RANGE = 230.0f;
constexpr float PARTING_HALF_DEG = 75.0f;
constexpr float PARTING_LINGER_MS = 350.0f;

// Shift+W, Eight Directions: a prepared cut all around him.
constexpr float EIGHT_CAST_MS = 1600.0f;
constexpr float EIGHT_COOLDOWN_MS = 8000.0f;
constexpr float EIGHT_DAMAGE = 85.0f;
constexpr float EIGHT_RADIUS = 155.0f;

// Shift+E, Inherit: when the marked enemy dies, what its wounds had left is
// split among the enemies near it. The total never grows.
constexpr float INHERIT_COOLDOWN_MS = 12000.0f;
constexpr float INHERIT_MARK_MS = 12000.0f;
constexpr float INHERIT_RANGE = 330.0f;
constexpr float INHERIT_SPREAD = 275.0f;
constexpr int INHERIT_MOST = 4;

// Shift+R, Unmoved: he plants his feet, takes far less, and answers with
// what was thrown at him. A dash or a stun ends it with no answer.
constexpr float UNMOVED_COOLDOWN_MS = 45000.0f;
constexpr float UNMOVED_MS = 1500.0f;
constexpr float UNMOVED_TAKEN = 0.4f;
constexpr float UNMOVED_BASE = 60.0f;
constexpr float UNMOVED_SHARE = 1.5f; // of the damage he stood through
constexpr float UNMOVED_CAP = 320.0f;
constexpr float UNMOVED_RADIUS = 185.0f;

// Shift+D, Drift: a small glide that interrupts nothing.
constexpr float DRIFT_COOLDOWN_MS = 6000.0f;
constexpr float DRIFT_DISTANCE = 120.0f;
constexpr float DRIFT_MS = 180.0f;

// Shift+F, Still Water: a parry while preparing. It answers with the
// technique in hand as a perfect draw.
constexpr float STILL_COOLDOWN_MS = 12000.0f;
constexpr float STILL_WINDOW_MS = 400.0f;

} // namespace Judas
} // namespace Config
