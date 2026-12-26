#pragma once

#include <cstdint>

// MILES, the Hacker (docs/design/miles-kit.md). Every number here is a
// first pass, not decided. Healing is a share of the target's health.
namespace Config {
namespace Miles {

// ---- reach -----------------------------------------------------------------
constexpr float SHORT_RANGE = 480.0f;  // W, E, D, F (Isaac's heal range)
constexpr float PING_RANGE = 420.0f;
// Enemies this close can be named on the line (Q reaches them anywhere in it).
constexpr float NAME_RANGE = 1300.0f;
constexpr int NAMED_ENEMIES = 16;

// ---- each correct key ------------------------------------------------------
constexpr float SAVE_KEY_HEAL = 0.015f;
constexpr float PATCH_KEY_SHIELD = 0.03f;
constexpr float KEY_SHIELD_MAX = 0.30f;
constexpr float KEY_SHIELD_MS = 8000.0f;
constexpr float KILL_KEY_MS = 1000.0f;  // off the debuff
constexpr float KILL_KEY_HEAL = 0.015f;
constexpr float SSH_KEY_SPEED = 0.04f;
constexpr float SSH_SPEED_MAX = 0.24f;
constexpr float SSH_SPEED_MS = 3000.0f;
constexpr float BREACH_KEY_DAMAGE = 16.0f;
constexpr float CRACK_PER_KEY = 0.01f;  // damage the enemy takes
constexpr float CRACK_MAX = 0.10f;
constexpr float CRACK_MS = 4000.0f;
constexpr float RESTORE_KEY = 0.04f;  // of the health they rise with
constexpr float RESTORE_KEY_Q = 0.02f;
// Only this many keys a second do anything: nobody types faster.
constexpr float MAX_KEYS_PER_S = 20.0f;

// ---- Enter -----------------------------------------------------------------
constexpr float SAVE_HEAL = 0.35f;
constexpr float SAVE_COOLDOWN_MS = 7000.0f;
constexpr float FIREWALL = 0.30f;
constexpr float FIREWALL_MS = 10000.0f;
constexpr float BIG_HIT = 0.08f;  // a firewall waits for a hit this big
constexpr float PATCH_COOLDOWN_MS = 12000.0f;
constexpr float KILL_COOLDOWN_MS = 4000.0f;
constexpr float SSH_COOLDOWN_MS = 20000.0f;
// Breached is stacks of Vulnerable (10% more damage taken each).
constexpr int BREACH_STACKS = 2;
constexpr float BREACH_MS = 5000.0f;
constexpr float BREACH_COOLDOWN_MS = 12000.0f;
constexpr float DDOS_DAMAGE = 90.0f;
constexpr float RESTORE_HEALTH = 0.20f;
constexpr float RESTORE_COOLDOWN_MS = 60000.0f;

// ---- the Shift layer -------------------------------------------------------
constexpr float FORCE = 1.5f;
constexpr int FORCE_BREACH_STACKS = 3;
constexpr float FORCE_SSH_HEAL = 0.15f;
constexpr float FORCE_COOLDOWN_MS = 20000.0f;
constexpr float SPREAD = 0.5f;  // what -r's others get
constexpr float SPREAD_RADIUS = 220.0f;
constexpr float SPREAD_SSH_SPEED = 0.30f;
constexpr float RECURSIVE_COOLDOWN_MS = 25000.0f;
constexpr float LOOP = 0.5f;  // of the payload, again
constexpr float LOOP_DELAY_MS = 4000.0f;
constexpr float LOOP_COOLDOWN_MS = 25000.0f;
constexpr float BOMB_DAMAGE = 70.0f;
constexpr float BOMB_RADIUS = 160.0f;
constexpr float BOMB_COOLDOWN_MS = 15000.0f;
constexpr float SUDO_COOLDOWN_MS = 60000.0f;
constexpr float PIPE_COOLDOWN_MS = 45000.0f;

// ---- Flow State ------------------------------------------------------------
constexpr int FLOW_STEP = 10;  // clean keys a step
constexpr float FLOW_PER_STEP = 0.05f;
constexpr int FLOW_STEPS = 5;
constexpr float FLOW_IDLE_MS = 6000.0f;  // then it fades
constexpr float FLOW_FADE_MS = 100.0f;   // a key each

// ---- ping ------------------------------------------------------------------
constexpr float PING_MS = 800.0f;
constexpr float PING_DAMAGE = 20.0f;
constexpr float PING_HEAL = 0.04f;

// ---- Lock In ---------------------------------------------------------------
constexpr float LOCK_IN_MS = 8000.0f;
constexpr float LOCK_IN_KEY_HEAL = 0.01f;
constexpr float LOCK_IN_COOLDOWN_MS = 120000.0f;

constexpr float MESSAGE_MS = 2200.0f;

// ---- the CPU's hands -------------------------------------------------------
constexpr float CPU_KEYS_PER_S = 7.5f;
constexpr float CPU_TYPO_CHANCE = 0.02f;  // a key

static_assert(CRACK_MAX >= CRACK_PER_KEY && SSH_SPEED_MAX >= SSH_KEY_SPEED);
static_assert(BREACH_STACKS < FORCE_BREACH_STACKS);

}  // namespace Miles
}  // namespace Config
