#pragma once

#include <cstdint>

#include "AbilitySystem.h"
#include "TalentTuning.h"

// Suit infusions. See specs/genera-and-infusion-system.md.
//
// An infusion is an item with a genus and a body part. Slotted into the suit
// it gives three things:
//   - its part's own effect (Talon, Hide, Eye, Sinew), wherever it goes;
//   - in the core: the genus core ability (E);
//   - in a tree node: the genus effect for that tree (more infusions of the
//     same genus in the same tree level it up) and the node's talent.
// The suit layout and node rules are data in ArenaData (SUIT_NODES,
// nodeState). Everything here is server-side; loadout state lives on Player.
namespace Infusions {

// ---- loadout ---------------------------------------------------------------
// Put an item in the pack. False if the pack is full of that item. Drops
// are always Raw; higher grades come from combining.
bool addToInventory(Player& player, Arena::Genus genus,
                    Arena::InfusionPart part, int grade = Arena::GRADE_RAW);
// Combine two `grade` items of `genus` from the pack into one of the next
// grade (specs/infusion-grades.md). The result keeps `targetPart`; the
// `otherPart` item is used up (the two parts may be the same). Returns
// false, changing nothing, if the pack lacks the items or the rules forbid
// it (Exalted is the top; one Exalted genus per suit).
bool combineInfusions(Player& player, Arena::Genus genus, int grade,
                      Arena::InfusionPart targetPart,
                      Arena::InfusionPart otherPart);
// Slot one item from the pack into `node` (Arena::CORE_NODE for the core).
// Returns false, changing nothing, if the move is not allowed
// (Arena::slotBlock says why).
// maxTier: the deepest tree tier allowed now (Arena::suitTierCap).
bool slotInfusion(Player& player, Arena::Genus genus, Arena::InfusionPart part,
                  int grade, int node, int maxTier = 4);
// Empty the suit and the pack (a new match).
void resetLoadout(Player& player);
// Clear per-round talent state (cooldowns, once-per-round uses).
void resetForRound(Player& player);
// Max health the slotted items add (Hide).
float maxHealthBonus(const Player& player);
// ArenaSim only (--hv-max): how many genera and buffs Hybrid Vigor counts
// in all (TalentTuning HYBRID_VIGOR_MAX_COUNT in the game).
void setHybridVigorMaxCount(int count);

// ---- core ability -----------------------------------------------------------
// specs/infusion-builds.md, Part 0 (#112).
constexpr float CORE_RADIUS = 200.0f;
constexpr float CORE_RANGE = 500.0f;
constexpr float STASIS_MS = 4000.0f;
constexpr float CORE_COOLDOWN_FLOOR_MS = 3000.0f;
constexpr float SHIFT_COOLDOWN_FLOOR_MS = 1000.0f;
// `repeat`: the same cast going off again elsewhere (Nyx's swarm), which
// does not count as another cast.
void castCore(AbilityContext& ctx, bool repeat = false);
// The aim point, clamped to CORE_RANGE from the player.
void coreCentre(const Player& player, float aimX, float aimY, float& x,
                float& y);

// ---- combat hooks -----------------------------------------------------------
// Multiplier on damage the player is about to deal to `enemy`.
float damageMultiplier(AbilitySystem& sys, const Player& player,
                       const Enemy& enemy, uint32_t flags);
// Added to the player's critical strike chance.
float critChanceBonus(const Player& player);
// Multiplier on how fast the ability in `slot` recharges.
float rechargeMultiplier(const Player& player, int slot);
// The player damaged an enemy (not by a proc or damage over time).
void onHitEnemy(AbilitySystem& sys, Player& player, Enemy& enemy, float damage,
                uint32_t flags);
// Returns the damage that should actually be applied to the player.
float onPlayerDamaged(AbilitySystem& sys, Player& player, float damage,
                      Enemy* source, uint32_t flags);
// An enemy gained a debuff (Overmind shares it across its link).
void onEnemyDebuffed(AbilitySystem& sys, Enemy& enemy, EffectType type,
                     int stacks, uint32_t sourceId, float durationMs);
// The player stunned or snared an enemy.
void onHardCrowdControl(AbilitySystem& sys, Player& player, Enemy& enemy);
void onKill(AbilitySystem& sys, Player& player, const Enemy& enemy);
// Any enemy died (before its effects are cleared): effects that read what
// it carried (Plague Carrier, Symbiote, Cauterizing Wounds).
void onEnemyDied(AbilitySystem& sys, const Enemy& enemy, uint32_t killerId);
// The player whose Puppeteer owns a Confused enemy's attacks (0 = none):
// its hits on other enemies deal double and count as that player's.
uint32_t puppeteerOf(AbilitySystem& sys, const Enemy& enemy);
// The player dashed or blinked from a to b.
void onDash(AbilitySystem& sys, Player& player, float x0, float y0, float x1,
            float y1);
// The player used the ability in `slot` (after it fired).
void onAbilityUsed(AbilitySystem& sys, Player& player, int slot);
void tick(AbilitySystem& sys, Player& player, float dtMs);
float speedMultiplier(const Player& player);
// Immune to crowd control while this holds.
bool blocksCrowdControl(const Player& player);

// ---- signature talents (G5, #127) --------------------------------------------
// Tuning: include/TalentTuning.h (the tooltips read it too).
using Arena::TalentTuning::SETUP_MS;
using Arena::TalentTuning::SETUP_VULNERABLE;
using Arena::TalentTuning::CROWD_SHIELD_RADIUS;
using Arena::TalentTuning::CROWD_SHIELD_MAX;
using Arena::TalentTuning::GATHER_MS;
using Arena::TalentTuning::GATHER_REACH;
using Arena::TalentTuning::LOCKDOWN_EXTEND;
using Arena::TalentTuning::PURIFIER_GATE_MS;
using Arena::TalentTuning::ARRIVAL_CHECK_MS;
using Arena::TalentTuning::ARRIVAL_RADIUS;
using Arena::TalentTuning::ARRIVAL_HEAL;
using Arena::TalentTuning::LIFEBLOOD_HEAL;
using Arena::TalentTuning::LIFEBLOOD_MAX_EFFECTS;
using Arena::TalentTuning::RETRIBUTION_CAP;
using Arena::TalentTuning::LIGHTNING_ROD_MS;
using Arena::TalentTuning::LIGHTNING_ROD_RADIUS;
using Arena::TalentTuning::ANCHOR_STILL_MS;
using Arena::TalentTuning::ANCHOR_RADIUS;
using Arena::TalentTuning::BASTION_REGEN_MS;
using Arena::TalentTuning::BASTION_BASE_CAP;
using Arena::TalentTuning::BASTION_HEALTH_PER_GUARD;
using Arena::TalentTuning::OVERKILL_MAX;
using Arena::TalentTuning::OVERKILL_PER_STACK;
using Arena::TalentTuning::OVERKILL_STACK_CRIT;
using Arena::TalentTuning::OVERKILL_CRIT_LINE;
using Arena::TalentTuning::OVERKILL_CRIT_RATIO;
using Arena::TalentTuning::OVERCLOCK_VULNERABLE;
using Arena::TalentTuning::OVERCLOCK_EXTRA_EMPOWERED;
using Arena::TalentTuning::OVERCLOCK_OPENER;
using Arena::TalentTuning::OVERCLOCK_QUIET_MS;
using Arena::TalentTuning::OVERCLOCK_FIGHT_RADIUS;
using Arena::TalentTuning::MOMENTUM_CAP;
using Arena::TalentTuning::OPPORTUNIST_MS;

// The acting player threw, pulled, knocked up or grabbed `enemy`.
void onDisplaced(AbilitySystem& sys, Player& player, Enemy& enemy);
// `healer` healed `target` (another player) for `amount` (before the
// target's missing health caps it).
void onHealDone(AbilitySystem& sys, Player& healer, Player& target,
                float amount);
// `player` was given `stacks` of `type`; `before` is what they held.
void onPlayerBuffed(AbilitySystem& sys, Player& player, EffectType type,
                    int stacks, int before);
// Guard, a shield or Fortified kept `amount` damage off the player.
void onDamagePrevented(Player& player, float amount);
// Added to a critical hit's damage multiplier, given the crit chance the
// hit rolled against.
float critDamageBonus(const Player& player, float critChance);

}  // namespace Infusions
