#pragma once

// Mina's ball: how it moves and how a Kick feels (docs/design/MINA_KIT.md).
// The kit (src/CharacterKits.cpp), the view (src/ArenaCrewHud.cpp,
// src/ArenaView.cpp) and her sounds (tools/sfx/make_mina_ball.sh) all read
// these, so tuning one here changes the game everywhere.

namespace Config {
namespace Mina {

// ---- The press ------------------------------------------------------------
// From the key to her foot meeting the ball. The take ("strike") gets there
// in KICK_CLIP_CONTACT_MS; its wind-up is played faster to fit.
constexpr float KICK_CONTACT_MS = 100.0f;
constexpr float KICK_CLIP_CONTACT_MS = 167.0f;
// Penalty: a cast. She knocks the ball ahead of her, runs up to it, and her
// foot meets it as the cast ends. The run is up to PENALTY_RUN_PX, shorter
// when the target or a wall is nearer (PENALTY_GAP_PX is left to the target).
constexpr float PENALTY_CAST_MS = 1000.0f;
constexpr float PENALTY_RUN_PX = 100.0f;
constexpr float PENALTY_GAP_PX = 34.0f;
constexpr float PENALTY_ROLL = 0.3f; // of the cast: the ball rolls to its spot
constexpr float PENALTY_FOOT_PX = 14.0f; // the ball is this far past her feet
// Then her next Detonate or Big One on that enemy hits harder, for this long.
constexpr float PRIME_MS = 4000.0f;
// How far along the run-up she is, `cast` (0 to 1) into the cast: she gathers
// speed. Her body and her legs both follow it, so her feet do not slide.
constexpr float penaltyRun(float cast) { return cast * (0.6f + 0.4f * cast); }
// The take's own contact is at PENALTY_CLIP_CONTACT_MS;
// what follows the kick plays this much faster.
constexpr float PENALTY_CLIP_CONTACT_MS = 784.0f;
constexpr float PENALTY_FOLLOW_SPEED = 1.5f;
// Bicycle Kick: the flip back, from the press to her feet touching down. The
// clip lands at BICYCLE_CLIP_LAND_MS; it is played to land as the dash ends.
constexpr float BICYCLE_BACK_PX = 160.0f;
constexpr float BICYCLE_MS = 450.0f;
constexpr float BICYCLE_CLIP_LAND_MS = 451.0f;
// Once her kick or flip is done and this has passed, walking cuts the rest.
constexpr float LANDED_CANCEL_MS = 80.0f;
// A key pressed this long before she can act is kept and played then.
constexpr float PRESS_BUFFER_MS = 200.0f;

// ---- Out: fast, stop on a head, fast, stop --------------------------------
constexpr float FLY_SPEED = 1400.0f;
constexpr float PERFECT_FLY_SPEED = 1.25f; // a Perfect Kick, times that
// The ball (and the enemy) hold still this long on every head.
constexpr float HEAD_STOP_MS = 120.0f;

// ---- Back: a slow lob to her feet -----------------------------------------
// Always the same time, near or far, so the landing can be learned.
constexpr float RETURN_MS = 900.0f;
constexpr float RECALL_MS = 1100.0f; // Call for It
constexpr float ARC_HEIGHT_PX = 150.0f;
// In the Zone: the ball flies out and comes back this much faster.
constexpr float ZONE_SPEED = 1.4f;

// ---- The Perfect window ---------------------------------------------------
constexpr float PERFECT_EARLY_MS = 150.0f; // before it lands
constexpr float PERFECT_LATE_MS = 200.0f;  // after
constexpr float ZONE_WINDOW = 2.0f;        // In the Zone: this much wider

// ---- What you see and feel ------------------------------------------------
// The timing ring closes on her feet at this speed, always the same, so it
// can be learned. It passes through a band on the ground, the Perfect window
// at that scale: Kick while the ring is in the band. The band's middle is
// open, so a ring in the hole is one she missed. Higher: a wider band and a
// faster ring.
constexpr float RING_PX_PER_MS = 0.13f;
constexpr float ZONE_HOLE_PX = 36.0f; // the hole's radius
constexpr float HEAD_LIFT_PX = 34.0f; // the ball flies at head height
constexpr float TRAIL_SECONDS = 0.16f;
// Camera kicks (pixels), for her own player only.
constexpr float KICK_SHAKE = 1.2f;
constexpr float PERFECT_SHAKE = 3.5f;
constexpr float HEAD_SHAKE = 1.5f;

// ---- Her blasts -----------------------------------------------------------
// Detonate and the Big One, drawn by HeroFx::minaMoment*. Everyone caught
// stops this long.
constexpr float BLAST_STOP_MS = 90.0f;
constexpr float BIG_STOP_MS = 180.0f;
// From setting the Big One off to its blast: the world goes dark, then it
// flashes. The damage waits for the flash.
constexpr float BIG_FUSE_MS = 450.0f;
// Setting it off from inside its blast, she backflips out, landing this far
// past the edge before the flash. The take's feet touch down at
// FLIP_CLIP_LAND_MS; it is played to land as the flip does.
constexpr float BIG_FLIP_MS = 400.0f;
constexpr float BIG_FLIP_CLEAR_PX = 30.0f;
constexpr float FLIP_CLIP_LAND_MS = 400.0f;
static_assert(BIG_FLIP_MS < BIG_FUSE_MS, "she must land before the flash");
constexpr float BIG_DARK = 0.80f;      // how black it gets, for her player
constexpr float BIG_DARK_ALLY = 0.35f; // and for everyone else
// The flash stands still this long before the fire rolls out.
constexpr float BLAST_FLASH_SECONDS = 0.05f;
constexpr float BIG_FLASH_SECONDS = 0.09f;
// Then its front reaches the edge of what it hits in this long, and each
// enemy's own hit shows as it passes.
constexpr float BLAST_OUT_SECONDS = 0.10f;
constexpr float BIG_OUT_SECONDS = 0.16f;
constexpr float BLAST_LIFE_SECONDS = 1.3f;
constexpr float BIG_LIFE_SECONDS = 2.2f;
// The Big One's cloud stands this many of its radii tall.
constexpr float BIG_CLOUD_HEIGHT = 1.15f;
constexpr float BLAST_SHAKE = 5.0f; // camera, at full Heat; half at none
constexpr float BIG_SHAKE = 11.0f;

// ---- Shared by the kit and the view, so what is drawn is what is judged ----
constexpr float returnMs(bool recall, bool inZone) {
  return (recall ? RECALL_MS : RETURN_MS) / (inZone ? ZONE_SPEED : 1.0f);
}
constexpr float windowScale(bool inZone) { return inZone ? ZONE_WINDOW : 1.0f; }
// The band's outer radius, and the ring's with etaMs to the landing (below 0
// once it has landed). The ring reaches the hole as the window shuts.
constexpr float zonePx(bool inZone) {
  return ZONE_HOLE_PX + (PERFECT_EARLY_MS + PERFECT_LATE_MS) *
                            windowScale(inZone) * RING_PX_PER_MS;
}
constexpr float ringPx(float etaMs, bool inZone) {
  return ZONE_HOLE_PX +
         (etaMs + PERFECT_LATE_MS * windowScale(inZone)) * RING_PX_PER_MS;
}

} // namespace Mina
} // namespace Config
