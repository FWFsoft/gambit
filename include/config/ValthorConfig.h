#pragma once

// Valthor, the Sovereign (docs/design/valthor-kit.md). Every number is a
// first pass: nothing has been tuned or played.

namespace Config {
namespace Valthor {

// ---- Iron Fist (auto) and the three sources --------------------------------
constexpr float FIST_DAMAGE = 24.0f;
constexpr float FIST_SWING_MS = 1400.0f;  // slow and heavy
constexpr float FIST_REACH = 110.0f;
constexpr float SOURCE_RANGE = 340.0f;  // Q W E, to the target's near side
constexpr float IRON_DAMAGE = 30.0f;
constexpr float BLOOD_DAMAGE = 22.0f;
constexpr float BLOOD_HEAL = 12.0f;
constexpr float ABYSS_DAMAGE = 34.0f;
// How near the cursor an enemy must be to be the one meant.
constexpr float TARGET_HOVER = 30.0f;
constexpr float TARGET_SNAP = 170.0f;

// ---- Sovereign Domain (Shift+D) --------------------------------------------
// The domain is what makes him a tank. In it he takes this share of every
// hit and nothing can control or move him; outside he has no Defender plate
// either. 240 / 0.35 = 685: what Volgore's 340 health is worth against melee
// with his plate.
constexpr float MAX_HEALTH = 240.0f;
constexpr float DOMAIN_TAKEN = 0.35f;
constexpr float DOMAIN_RADIUS = 240.0f;
constexpr float DOMAIN_RANGE = 700.0f;
constexpr float DOMAIN_COOLDOWN_MS = 10000.0f;
// With no enemy fighting within this far of him, the domain walks with him.
constexpr float FIGHT_RANGE = 1400.0f;

// ---- You Will Come to Me (Shift+Q) -----------------------------------------
constexpr float PORTAL_RANGE = 800.0f;
constexpr float PORTAL_COOLDOWN_MS = 16000.0f;
constexpr float PORTAL_FALL_MS = 500.0f;  // in the air, out of the portal
constexpr float PORTAL_THREAT = 60.0f;    // what he pulled comes for him

// ---- Aegis (Shift+W) -------------------------------------------------------
constexpr float AEGIS_MS = 3000.0f;
constexpr float AEGIS_COOLDOWN_MS = 14000.0f;

// ---- Regent (R) ------------------------------------------------------------
constexpr float REGENT_MS = 10000.0f;
constexpr float REGENT_COOLDOWN_MS = 90000.0f;
constexpr float REGENT_SIGHT = 900.0f;  // about what is on his screen
constexpr float ALLY_RANGE = 700.0f;

// ---- The Spare (Shift+R, and his own) --------------------------------------
constexpr float RETURN_MS = 1500.0f;  // his armor lies empty this long
constexpr float RETURN_HEALTH = 0.5f;
constexpr float PROMISE_COOLDOWN_MS = 1500.0f;
constexpr float SAVED_MS = 700.0f;  // an ally cannot be hit as they rise
// Iron: a sliver of health behind a huge shield.
constexpr float IRON_HEALTH = 0.08f;
constexpr float IRON_SHIELD = 1.0f;
constexpr float IRON_SHIELD_MS = 2500.0f;
// Blood: full health that drains. Whether the drain ever stops by itself is
// Noah's open question; for now it stops after BLOOD_DRAIN_MS.
constexpr float BLOOD_DRAIN_PER_S = 0.09f;
constexpr float BLOOD_DRAIN_MS = 10000.0f;
// Abyss: a quarter of their health, and more damage for a while.
constexpr float ABYSS_HEALTH = 0.25f;
constexpr int ABYSS_EMPOWERED = 3;
constexpr float ABYSS_EMPOWERED_MS = 8000.0f;
// One of each: a modest amount of all three.
constexpr float MIXED_HEALTH = 0.35f;
constexpr float MIXED_SHIELD = 0.3f;
constexpr int MIXED_EMPOWERED = 1;

}  // namespace Valthor
}  // namespace Config
