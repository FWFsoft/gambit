#pragma once

// Talent numbers (the suit nodes, include/ArenaData.h Talent). The rules in
// src/Infusions.cpp and the tooltips (assets/text/en.txt, talent.*) both read
// these, so a tooltip cannot drift from what the talent does.
namespace Arena::TalentTuning {

// ---- Offense
constexpr float KILLER_INSTINCT_CRIT = 0.05f;
constexpr float OPENING_STRIKE_BONUS = 0.50f;
constexpr float RELENTLESS_PER_HIT = 0.03f;
constexpr float RELENTLESS_MS = 2000.0f;
constexpr int RELENTLESS_MAX_STACKS = 5;
constexpr float AFFLICTION_BONUS = 0.20f;
constexpr float EXECUTIONER_BONUS = 0.35f;
constexpr float EXECUTIONER_BELOW = 0.30f;  // of max health
constexpr float BLOODLUST_MS = 3000.0f;
constexpr int BLOODLUST_MAX_STACKS = 3;
constexpr float FOCUS_FIRE_MS = 2000.0f;

// ---- Defense
constexpr float PLATING_REDUCTION = 0.08f;
constexpr float SECOND_WIND_BELOW = 0.35f;   // of max health
constexpr float SECOND_WIND_SHIELD = 0.25f;  // of max health
constexpr float SECOND_WIND_COOLDOWN_MS = 30000.0f;
constexpr float REGROWTH_DELAY_MS = 3000.0f;
constexpr float REGROWTH_PER_SECOND = 0.03f;  // of max health
constexpr float GUARDIAN_RADIUS = 250.0f;
constexpr float GUARDIAN_REDUCTION = 0.10f;
constexpr float THORNS_DAMAGE = 8.0f;
constexpr float LAST_STAND_MS = 1500.0f;
constexpr float SHARE_THE_LOAD_RADIUS = 300.0f;
constexpr float SHARE_THE_LOAD_SHARE = 0.25f;

// ---- Mobility
constexpr float LIGHT_FRAME_SPEED = 0.06f;
constexpr float QUICK_RECOVERY = 0.25f;
constexpr float SLIPSTREAM_MS = 2000.0f;
constexpr float HIT_AND_RUN_SPEED = 0.20f;
constexpr float HIT_AND_RUN_MS = 2000.0f;
constexpr float TAILWIND_RADIUS = 250.0f;
constexpr float BLITZ_MS = 2000.0f;
constexpr float BLITZ_BONUS = 0.60f;
constexpr float ESCAPE_ARTIST_BELOW = 0.40f;  // of max health
constexpr float ESCAPE_ARTIST_MS = 3000.0f;
constexpr float ESCAPE_ARTIST_COOLDOWN_MS = 20000.0f;

// ---- Genealogy
constexpr float BLOODLINE_RECHARGE = 0.15f;
constexpr float PUREBRED_PER_INFUSION = 0.03f;
constexpr float HYBRID_VIGOR_PER_GENUS = 0.04f;  // damage, and damage taken
constexpr int HYBRID_VIGOR_MAX_BUFFS = 6;  // distinct buffs that count
// Genera and buffs counted together, at most (breadth, G5 follow-up #127;
// 4 genera + 6 buffs = 10 is no limit). ArenaSim --hv-max compares others.
constexpr int HYBRID_VIGOR_MAX_COUNT = 10;
constexpr float OVERCHARGE_BONUS = 0.30f;
constexpr float SHARED_GIFT_RADIUS = 300.0f;
constexpr float SHARED_GIFT_HEAL = 0.08f;  // of the ally's max health
constexpr float FEEDBACK_LOOP_MS = 500.0f;

// ---- Signature talents (G5, #127; first guesses, specs/infusion-builds.md)
constexpr float SETUP_MS = 3000.0f;
constexpr int SETUP_VULNERABLE = 3;
constexpr float CROWD_SHIELD_RADIUS = 300.0f;
constexpr int CROWD_SHIELD_MAX = 5;
constexpr float GATHER_MS = 600.0f;        // how long a thrown enemy gathers
constexpr float GATHER_REACH = 40.0f;      // past its own radius
constexpr float LOCKDOWN_EXTEND = 1.5f;
constexpr float PURIFIER_GATE_MS = 1000.0f;  // per ally
constexpr float ARRIVAL_CHECK_MS = 350.0f;   // after SHIFT: where you landed
constexpr float ARRIVAL_RADIUS = 150.0f;
constexpr float ARRIVAL_HEAL = 0.05f;
constexpr float LIFEBLOOD_HEAL = 0.03f;
constexpr int LIFEBLOOD_MAX_EFFECTS = 5;
constexpr float RETRIBUTION_CAP = 60.0f;
constexpr float LIGHTNING_ROD_MS = 3000.0f;
constexpr float LIGHTNING_ROD_RADIUS = 300.0f;
constexpr float ANCHOR_STILL_MS = 1000.0f;
constexpr float ANCHOR_RADIUS = 250.0f;
constexpr float BASTION_REGEN_MS = 2000.0f;
constexpr int BASTION_BASE_CAP = 3;
constexpr float BASTION_HEALTH_PER_GUARD = 25.0f;
constexpr int OVERKILL_MAX = 10;
constexpr float OVERKILL_PER_STACK = 0.10f;
// Overkill's other half, "crit chance past a line becomes crit damage"
// (G5 follow-up, #127). Crit chance tops out at 45% today (Sharpened 40% +
// Killer Instinct 5%), so the spec's line of 100% never paid out. Each
// Overkill stack also adds OVERKILL_STACK_CRIT crit chance, so stacking
// Sharpened pushes crit past the line; every point over it is worth
// OVERKILL_CRIT_RATIO points of crit damage. OVERKILL_STACK_CRIT = 0 is
// the old talent (stacks give crit damage only).
constexpr float OVERKILL_STACK_CRIT = 0.10f;
constexpr float OVERKILL_CRIT_LINE = 1.0f;
constexpr float OVERKILL_CRIT_RATIO = 1.0f;
constexpr int OVERCLOCK_VULNERABLE = 3;
constexpr int OVERCLOCK_EXTRA_EMPOWERED = 3;
constexpr int OVERCLOCK_OPENER = 2;
constexpr float OVERCLOCK_QUIET_MS = 5000.0f;  // "out of a fight"
constexpr float OVERCLOCK_FIGHT_RADIUS = 400.0f;
constexpr float MOMENTUM_CAP = 0.40f;
constexpr float OPPORTUNIST_MS = 1000.0f;

}  // namespace Arena::TalentTuning
