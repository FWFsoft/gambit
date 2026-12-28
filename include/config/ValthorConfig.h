#pragma once

// Valthor, the Sovereign (docs/design/valthor-kit.md). Every number is a
// first pass: nothing has been tuned or played.

namespace Config {
namespace Valthor {

// ---- Iron Fist (auto) and the three sources --------------------------------
constexpr float FIST_DAMAGE = 24.0f;
constexpr float FIST_SWING_MS = 1400.0f; // slow and heavy
constexpr float FIST_REACH = 110.0f;
constexpr float SOURCE_RANGE = 340.0f; // Q W E, to the target's near side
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
constexpr float PORTAL_FALL_MS = 500.0f; // in the air, out of the portal
constexpr float PORTAL_THREAT = 60.0f;   // what he pulled comes for him

// ---- Aegis (Shift+W) -------------------------------------------------------
constexpr float AEGIS_MS = 3000.0f;
constexpr float AEGIS_COOLDOWN_MS = 14000.0f;

// ---- Regent (R) ------------------------------------------------------------
constexpr float REGENT_MS = 10000.0f;
constexpr float REGENT_COOLDOWN_MS = 90000.0f;
constexpr float REGENT_SIGHT = 900.0f; // about what is on his screen
constexpr float ALLY_RANGE = 700.0f;

// ---- The Spare (Shift+R, and his own) --------------------------------------
constexpr float RETURN_MS = 1500.0f; // his armor lies empty this long
constexpr float RETURN_HEALTH = 0.5f;
constexpr float PROMISE_COOLDOWN_MS = 1500.0f;
constexpr float SAVED_MS = 700.0f; // an ally cannot be hit as they rise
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

// ---- Invoke (F), Beacon (D), Scheme (Shift+E), Contingency (Shift+F) -------
constexpr float INVOKE_COOLDOWN_MS = 6000.0f;
constexpr float SPELL_RANGE = 700.0f; // the spells that need an enemy
constexpr float BEACON_COOLDOWN_MS = 25000.0f;
constexpr float BEACON_RANGE = 700.0f;
constexpr float BEACON_REACH = 450.0f;         // how far it looks for a target
constexpr float BEACON_STANDS_MS = 2500.0f;    // longer for a ritual
constexpr float BEACON_RITUAL = 0.35f;         // its copy of a ritual is weaker
constexpr float SCHEME_COOLDOWN_MS = 20000.0f; // from the release
constexpr float CONTINGENCY_COOLDOWN_MS = 45000.0f; // from when it fires
constexpr float CONTINGENCY_AT = 0.35f;             // of his health
// The hit Aegis swallowed and what Usurp took: this much makes the next spell
// twice as strong, and that is the most it can do.
constexpr float POWER_FULL = 100.0f;

// ---- The Whisper -----------------------------------------------------------
constexpr float WHISPER_EVERY_MS = 18000.0f; // of fighting, between two
constexpr float WHISPER_HELD_MS = 20000.0f;
constexpr float WHISPER_SHIELD = 40.0f; // Iron
constexpr float WHISPER_SHIELD_MS = 5000.0f;
constexpr float WHISPER_HEAL = 35.0f;      // Blood
constexpr float WHISPER_HOLD_MS = 2000.0f; // Abyss
constexpr int WHISPER_VULNERABLE = 2;
constexpr float WHISPER_VULNERABLE_MS = 5000.0f;

// ---- Rituals ---------------------------------------------------------------
// A ritual grows from nothing to full in RITUAL_FULL_MS and stays there until
// its time is up. Every hit he takes shrinks it, which is what a Regent is
// for: one hit costs seconds of growing. While a Regent has the danger he
// gives the ritual his whole mind and it grows REGENT_GROWTH times as fast, so
// most of it is performed at full size; alone it barely gets there untouched.
constexpr float RITUAL_FULL_MS = 10000.0f;
constexpr float REGENT_GROWTH = 2.5f;
constexpr float RITUAL_HIT = 0.35f;
// Its strength is this at no size, and grows with the square of its size: a
// half-grown ritual is a third of a full one.
constexpr float RITUAL_FLOOR = 0.1f;
constexpr float RITUAL_TICK_MS = 500.0f;
constexpr float EXSANGUINATE_MS = 12000.0f;
constexpr float EXSANGUINATE_RANGE = 900.0f; // it breaks beyond this
constexpr float EXSANGUINATE_DAMAGE = 70.0f; // a tick, at full size
constexpr float EXSANGUINATE_DYING = 130.0f; // more, by the health missing
constexpr float EXSANGUINATE_HEAL = 0.25f;   // of the damage
constexpr float HAND_MS = 12000.0f;
constexpr float HAND_OFFSET = 80.0f; // where it rises, beside him
constexpr float HAND_REACH = 600.0f;
constexpr float HAND_EVERY_MS = 1200.0f;
constexpr float HAND_DAMAGE =
    600.0f; // a blow, at full size: about the crew's own
constexpr float BARGAIN_MS = 12000.0f;
constexpr float BARGAIN_RANGE = 1000.0f;
constexpr int BARGAIN_EMPOWERED = 5;     // stacks, at full size
constexpr float BARGAIN_COST = 1.0f;     // a hit, at full size
constexpr float BARGAIN_STOPS_AT = 0.3f; // of their health: it takes no more

// ---- The other seven spells ------------------------------------------------
constexpr float BLOWS_MS = 5000.0f;
constexpr float BLOWS_RANGE = 900.0f;
constexpr float CONSCRIPT_SHIELD = 90.0f;
constexpr float CONSCRIPT_MS = 8000.0f;
constexpr float CONSCRIPT_HEAL = 8.0f; // for each hit the plate takes
constexpr float TRIBUTE_MS = 8000.0f;
constexpr float TRIBUTE_HEAL = 7.0f; // to whoever hits the branded
constexpr float BLOODLINE_MS = 8000.0f;
constexpr float BLOODLINE_RADIUS = 280.0f;
constexpr int BLOODLINE_MOST = 8;
constexpr float BLOODLINE_SHARE = 0.25f; // of a hit, split among the rest
constexpr float KNEEL_MS = 1800.0f;
constexpr float KNEEL_TAUNT_MS = 6000.0f;
constexpr float USURP_POWER = 35.0f; // to his next spell, for each stack
constexpr int USURP_WEAKENED = 2;    // with nothing to take
constexpr int USURP_EMPOWERED = 2;
constexpr float USURP_MS = 6000.0f;
// What hits on the branded and the tied have earned is paid this often.
constexpr float SETTLE_MS = 250.0f;

} // namespace Valthor
} // namespace Config
