#pragma once

#include <cstdint>

// Wade, the Boxer (docs/design/wade-kit.md). Every number in the dossier is
// a first-pass proposal, kept here as config so it can be tuned without
// touching the kit (src/CharacterKits.cpp, WadeKit). Where a value here
// differs from the dossier, the comment says why.

namespace Config {
namespace Wade {

// ---- Gas: a stamina bar that punches spend ---------------------------------
constexpr float GAS_MAX = 100.0f;
constexpr float GAS_REGEN = 12.0f; // a second, while fresh

// ---- Rounds and fatigue ----------------------------------------------------
// The round clock counts only time in combat: within this long of his last
// hit landed or taken.
constexpr float COMBAT_MS = 5000.0f;
// No fatigue for the first 30 s of combat time in a round, full by 90 s.
constexpr float FATIGUE_START_MS = 30000.0f;
constexpr float FATIGUE_FULL_MS = 90000.0f;
// At full fatigue.
constexpr float FATIGUE_GAS_REGEN_CUT = 0.50f;
constexpr float FATIGUE_DAMAGE_CUT = 0.20f;
constexpr float FATIGUE_SPEED_CUT = 0.15f; // punches come slower
constexpr float FATIGUE_DAMAGE_TAKEN = 0.20f;

// ---- Momentum: a tug-of-war from the back foot to on top --------------------
constexpr float MOMENTUM_MAX = 100.0f;
constexpr float ON_TOP = 40.0f;     // at or above: on top
constexpr float BACK_FOOT = -40.0f; // at or below: on the back foot
constexpr float MOMENTUM_PUNCH = 2.0f;
constexpr float MOMENTUM_CROSS = 4.0f;
constexpr float MOMENTUM_CALLED_COMBO = 12.0f;
// A real combination that is not the corner's call (1-2, 1-2-3, 2-3-2,
// body then head...). Not in the dossier ("real boxing combos pay off"
// gives no number): half a called combo, so the call stays worth more.
constexpr float MOMENTUM_COMBO = 6.0f;
constexpr float MOMENTUM_COUNTER = 25.0f;
// Hit taken: this much per 5% of his max health.
constexpr float MOMENTUM_HIT_PER_5PCT = 5.0f;
// Drift toward the back foot once fatigue starts, rising to the second at
// full fatigue (a second).
constexpr float MOMENTUM_DRIFT_START = 1.0f;
constexpr float MOMENTUM_DRIFT_FULL = 3.0f;
constexpr float MOMENTUM_KO = 8.0f; // the knockout flourish
// Party synergy: punches on a Poise-broken (Off Balance) enemy give this
// many times the momentum.
constexpr float MOMENTUM_OFF_BALANCE_MULT = 2.0f;

// ---- Called combos ---------------------------------------------------------
// No timer (Noah, Dec 27): the punches in order are the combination, however
// long he takes between them.
// Landing the corner's call: its last punch hits this much harder.
constexpr float CALLED_COMBO_DAMAGE = 1.25f;

// ---- Worn Down: body shots make them fold later -----------------------------
constexpr int WORN_MAX = 5;
constexpr float WORN_MS = 8000.0f;       // refreshed by each body shot
constexpr float WORN_HEAD_BONUS = 0.04f; // a stack, on head shots

// ---- The punches -----------------------------------------------------------
// Damage here, on the Power Shot, Guard and the combo rewards is a first pass
// (Dec 24) sized to Mina's total per run: docs/design/wade-kit.md. The Cross
// stays above the Hook on one target.
// Pawing Jab (auto): free, never part of a combination. It lands at once.
constexpr float PAW_DAMAGE = 20.0f;
constexpr float PAW_SWING_MS = 800.0f;
constexpr float PAW_REACH = 90.0f;
// His punches are timed by their Mixamo takes (DECISIONS.md 2026-12-29,
// "the animation sets the timing" and "cancel on the hit"): the hit lands
// on the frame where the fist does, and that frame opens his next punch,
// which cuts the follow-through off. Pressed nothing, the take plays whole.
// Before the hit a key does nothing, unless it comes within PRESS_BUFFER_MS
// of it: then it is kept and thrown on the hit (Noah's pick from the feel
// mock-up, 2026-12-29). Frame counts and contact frames are read off the
// takes in assets/sprites/actors/manifest.txt; PunchFx.h takes its contact
// frames from here.
constexpr float TAKE_FPS = 12.0f;
struct Take {
  int frames;   // the whole take
  int contact;  // the frame where the fist lands
  // If set, the wind-up (to the contact frame) is played faster, in this
  // long; the follow-through keeps the take's own speed.
  float windMs = 0.0f;
  constexpr float contactMs() const {
    return windMs > 0.0f ? windMs : contact * 1000.0f / TAKE_FPS;
  }
  constexpr float ms() const {
    return contactMs() + (frames - contact) * 1000.0f / TAKE_FPS;
  }
};
constexpr Take JAB_TAKE{17, 4};
// The take's wind-up is 2.5 jabs long; Noah wants it at two (2026-12-29).
constexpr Take CROSS_TAKE{18, 10, 2.0f * JAB_TAKE.contactMs()};
constexpr Take HOOK_TAKE{21, 4};  // lead and rear (mirrored)
constexpr Take BODY_JAB_TAKE{20, 5};
constexpr Take BODY_CROSS_TAKE{20, 5};
constexpr Take LIVER_TAKE{30, 11};
constexpr Take POWER_TAKE{24, 6};    // the scoop out of its dip
constexpr int POWER_COIL_FRAME = 5;  // the bottom of the dip
// A punch thrown at someone still lands if they have drifted this much past
// its reach by the time the fist arrives.
constexpr float CONTACT_REACH_SLACK = 1.5f;
// Q Jab (1).
constexpr float JAB_DAMAGE = 60.0f;
constexpr float JAB_GAS = 8.0f;
constexpr float JAB_LOCKOUT_MS = 350.0f;
constexpr float JAB_REACH = 110.0f;
// W Cross (2).
constexpr float CROSS_DAMAGE = 185.0f;
constexpr float CROSS_GAS = 15.0f;
// No cooldown (Noah, Dec 23): the GCD paces it, so 2-3-2 and 2-1B-2 can
// land their second Cross inside the combo window.
constexpr float CROSS_COOLDOWN_MS = 0.0f;
constexpr float CROSS_REACH = 95.0f;
// E Hook (3): hits its target, then cleaves the arc in front of him toward it,
// the enemies nearest the target first.
constexpr float HOOK_DAMAGE = 175.0f;
constexpr float HOOK_GAS = 20.0f;
constexpr float HOOK_COOLDOWN_MS = 1500.0f;
constexpr float HOOK_REACH = 90.0f;
constexpr float HOOK_ARC_DEGREES = 140.0f;
// ...and everyone this near his target, so it goes through the pack around it.
constexpr float HOOK_CLEAVE_RADIUS = 90.0f;
constexpr int HOOK_MAX_TARGETS = 5;
// Shift-Q Body Jab.
constexpr float BODY_JAB_DAMAGE = 45.0f;
constexpr float BODY_JAB_GAS = 8.0f;
constexpr float BODY_JAB_REACH = 100.0f;
constexpr int BODY_JAB_WORN = 1;
// Shift-W Body Cross. The dossier's 30% slow: Slow comes in 20% stacks, so
// one stack (20%), below the Liver Shot's two (40%).
constexpr float BODY_CROSS_DAMAGE = 110.0f;
constexpr float BODY_CROSS_GAS = 15.0f;
// Its own cooldown, unchanged; it no longer shares one with the Cross.
constexpr float BODY_CROSS_COOLDOWN_MS = 2000.0f;
constexpr float BODY_CROSS_REACH = 95.0f;
constexpr int BODY_CROSS_WORN = 2;
constexpr int BODY_CROSS_SLOW_STACKS = 1;
constexpr float BODY_CROSS_SLOW_MS = 2000.0f;
// Shift-E Liver Shot: cashes in every Worn Down stack.
constexpr float LIVER_DAMAGE = 125.0f;
constexpr float LIVER_PER_STACK = 75.0f;
// It lands in two beats (Dec 29): the fist (LIVER_DAMAGE), then he stops while
// the Worn Down marks load into it one by one, then he drives them in (the
// stacks' damage). The stop is as long as the loading takes.
constexpr float LIVER_LOAD_MS = 140.0f;
constexpr float LIVER_LOAD_MARK_MS = 70.0f;
// Driving them in bursts out of the target's back and hits whoever is behind
// it for a share of the stacks' damage. The cone grows with the marks.
constexpr float LIVER_CONE_SHARE = 0.5f;
constexpr float LIVER_CONE_DEGREES = 60.0f;
constexpr float LIVER_CONE_REACH = 285.0f;  // at no marks... (3x, Noah 2026-12-29)
constexpr float LIVER_CONE_MARK = 54.0f;   // ...and this much more for each
constexpr float LIVER_GAS = 22.0f;
constexpr float LIVER_REACH = 90.0f;
constexpr int LIVER_SLOW_STACKS = 2; // 40%
constexpr float LIVER_SLOW_MS = 2000.0f;
// Every punch needs a target (Noah, Dec 27). An enemy counts as under the
// cursor this close to its body...
constexpr float TARGET_HOVER = 22.0f;
// ...and with nobody under the cursor and nobody selected, the punch takes
// the enemy nearest the cursor within this.
constexpr float TARGET_SNAP = 150.0f;
// A key pressed this long before the hit is kept and thrown on it; earlier
// than that it does nothing. Picked by feel (2026-12-29): 0.25 s.
constexpr float PRESS_BUFFER_MS = 250.0f;
// Hitstop by how heavy the punch is (2026-12-29): none on the light ones,
// a little from the Cross up. The Liver Shot and Power Shot keep the
// engine's (they felt right).
constexpr float JAB_HITSTOP_MS = 0.0f;
constexpr float CROSS_HITSTOP_MS = 50.0f;
constexpr float HOOK_HITSTOP_MS = 70.0f;
// The camera's kick on his own hits: pixels on a 1080-line screen per ms of
// hitstop, and the most.
constexpr float PUNCH_KICK_PX_PER_MS = 0.25f;
constexpr float PUNCH_KICK_MAX_PX = 58.0f;

// ---- D Footwork ------------------------------------------------------------
constexpr float STEP_DISTANCE = 120.0f;
constexpr float STEP_MS = 150.0f;
constexpr int STEP_CHARGES = 2;
constexpr float STEP_RECHARGE_MS = 6000.0f;
constexpr float STEP_GAS = 3.0f;

// ---- Shift-D Slip ----------------------------------------------------------
constexpr float SLIP_MS = 400.0f;
constexpr float SLIP_BACK_FOOT_MS = 600.0f;
constexpr float SLIP_COOLDOWN_MS = 8000.0f;
constexpr float COUNTER_WINDOW_MS = 1500.0f;
// A slipped blow stops him and whoever threw it this long, so you see it. He
// can't be hit meanwhile, and the counter's window starts after it.
constexpr float SLIP_HOLD_MS = 300.0f;
constexpr float COUNTER_DAMAGE = 1.75f;

// ---- F Power Shot (the uppercut) --------------------------------------------
constexpr float POWER_MOMENTUM = 40.0f; // spent
constexpr float POWER_WINDUP_MS = POWER_TAKE.contactMs();
constexpr float POWER_DAMAGE = 430.0f;
constexpr float POWER_REACH = 90.0f;
constexpr float POWER_KNOCKBACK = 90.0f;
// It pops the target off its feet on screen only: a real knock-up lost crews
// runs (ArenaSim: 27 of 36 won, against 33 of 36).
constexpr float POWER_HOP_MS = 220.0f;
constexpr float POWER_HOP_MIN_DAMAGE = 100.0f;  // so his auto never does it
constexpr float POWER_GAS = 25.0f;
constexpr float POWER_COOLDOWN_MS = 6000.0f;

// ---- Shift-F Go to the Corner ----------------------------------------------
constexpr int CORNER_TICKS = 8;
constexpr float CORNER_TICK_MS = 500.0f;
constexpr float CORNER_COOLDOWN_MS = 15000.0f;
constexpr float BELL_SPEED = 1.40f; // the speed burst after the bell
constexpr float BELL_MS = 2500.0f;
// How many calls the corner offers each time he sits.
constexpr int CALLS_OFFERED = 3;
// Each call's lean: a small bonus for the round he takes it in. Only the
// three calls that survive Noah's Dec 23 combos keep one (unchanged); the
// other three calls went with their leans.
constexpr float LEAN_HANDS_UP_BLOCK = 0.15f; // 1-1-2: Guard blocks more
constexpr float LEAN_JAB_GAS = 0.5f;         // 1-2-3: jabs cost half
constexpr float LEAN_KNOCKOUT_POWER = 1.20f; // 2-3-2: Power Shot

// ---- Procs (Noah, Dec 23). Every number here: first pass, not Noah's -------
// A proc rolls when its punch lands. Hook has none.
constexpr float PROC_JAB = 0.15f;        // Power Shot's cooldown reset, harder
constexpr float PROC_CROSS = 0.20f;      // the next Power Shot is free
constexpr float PROC_BODY_JAB = 0.15f;   // Liver Shot's cooldown reset, harder
constexpr float PROC_BODY_CROSS = 0.20f; // the next Liver Shot leaves half
constexpr float PROC_POWER_DAMAGE = 1.20f; // the Jab proc's Power Shot
constexpr float PROC_LIVER_STACK = 1.20f;  // the Body Jab proc: a stack
// counts this much harder

// ---- Corner combos (Noah, Dec 23). Every number: first pass, not Noah's ---
// 1-1-2, 1H-1B-1H: a head buff stack, 1-1B-2B, 1H-1B-1H: a body buff
// stack. Each stack adds this to its pair's proc chances, up to the max.
// Stacks last until Go to the Corner.
constexpr float BUFF_PROC_PER_STACK = 0.03f;
constexpr int BUFF_MAX_STACKS = 5;
// 1-2-3: the final Hook.
constexpr float COMBO_123_HOOK_DAMAGE = 1.50f;
constexpr int COMBO_123_HOOK_TARGETS = 10;
// 2-3-2: the final Cross adds a share of the target's max health and of
// its missing health, each capped.
constexpr float COMBO_232_MAX_SHARE = 0.03f;
constexpr float COMBO_232_MAX_CAP = 390.0f;
constexpr float COMBO_232_MISSING_SHARE = 0.08f;
constexpr float COMBO_232_MISSING_CAP = 650.0f;
// 1B-2B: extra Worn Down on the final Body Cross.
constexpr int COMBO_1B2B_WORN = 2;
// 2-1B-2: off Slip's and Guard's cooldowns.
constexpr float COMBO_21B2_COOLDOWN_MS = 3000.0f;
// The offer: each combo's weight, and the 1-1-2 family's (1-1-2, 1H-1B-1H,
// 1-1B-2B) once one of them is drawn, for the rest of that offer.
constexpr float OFFER_WEIGHT = 1.0f;
constexpr float OFFER_FAMILY_DAMP = 0.25f;

// ---- Shift-R Guard (and the clinch) ----------------------------------------
constexpr float GUARD_MAX_MS = 3000.0f;
constexpr float GUARD_BLOCK = 0.60f; // less damage from the front
constexpr float GUARD_BLOCK_BACK_FOOT = 0.75f;
constexpr float GUARD_SPEED = 0.5f;
constexpr float GUARD_GAS_PER_S = 5.0f;
constexpr float GUARD_COOLDOWN_MS = 10000.0f; // from when he lets go
constexpr float GUARD_RELEASE_BASE = 130.0f;
constexpr float GUARD_RELEASE_SHARE = 2.60f; // of the damage soaked
constexpr float GUARD_RELEASE_CAP = 520.0f;
constexpr float GUARD_RELEASE_REACH = 110.0f;
constexpr float GUARD_RELEASE_CONE_DEGREES = 60.0f;
constexpr float CLINCH_REACH = 60.0f; // to the enemy's edge
constexpr float CLINCH_GAS_PER_S = 15.0f;

// ---- R The Final Round (ultimate) ------------------------------------------
constexpr float FINAL_ROUND_MS = 12000.0f;
constexpr float FINAL_ROUND_COOLDOWN_MS = 100000.0f;
// Noah, Dec 24: for the window, every regular ability's cooldown (all but
// R itself and the auto-attack) and his global cooldown are halved.
constexpr float FINAL_ROUND_COOLDOWN_SCALE = 0.5f;
constexpr float FINAL_ROUND_GCD_SCALE = 0.5f;
// Everything he does runs this much faster in it, hitstop included: the clip,
// the GCD and the freeze of a punch all halve together.
constexpr float FINAL_ROUND_SPEED = 1.0f / FINAL_ROUND_GCD_SCALE;
// His idle bounce plays at this fraction of its recorded speed (Noah,
// 2026-12-29: "too bouncy, too quick").
constexpr float IDLE_SPEED = 0.6f;
// ...but the two cash-ins (Dec 29). Their hands go twice as fast and then stop
// dead on contact this long, so the whole move is a little slower than normal
// (a plain one holds HITSTOP_MAX_MS, 250).
constexpr float FINAL_LIVER_EXTRA_HOLD_MS = 300.0f;  // on top of its usual one
constexpr float FINAL_POWER_HOLD_MS = 500.0f;

// ---- Beat the Count (passive) ----------------------------------------------
constexpr float COUNT_MS = 9000.0f; // the ref counts 1 to 9
constexpr float COUNT_ALLY_REACH = 250.0f;
constexpr float COUNT_ALLY_SPEED = 0.5f; // +50% count speed per ally near
constexpr float COUNT_RISE_HEALTH = 0.40f;
constexpr float COUNT_RISE_UNTOUCHABLE_MS = 1500.0f;
constexpr float COUNT_COOLDOWN_MS = 180000.0f;

} // namespace Wade
} // namespace Config
