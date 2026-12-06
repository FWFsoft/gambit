#pragma once

// CPU builds (H3, issue #123): a CPU teammate picks one end-state build
// for its archetype at the start of a match (specs/infusion-builds.md, "The
// 18 end states at a glance") and spends the match slotting and combining
// toward it. Pure rules: callers send the chosen action through the same
// server paths a player uses (MatchDirector::onSlotInfusion and
// onCombineInfusion), so slotting still works only where the suit opens.
//
// A build's "engine" is its core genus, its deep tree and genus (taken to
// tier 4 with an Exalted), its favourite parts and a shallow second tree.
// Signature talents (G5, #127) are taken where the spec names them, in the
// deep tree's tier 3 or the shallow tree's; an archetype that cannot take
// the signature (a build open to two archetypes) takes `fallback`.

#include <cstdint>
#include <random>

#include "ArenaData.h"
#include "Player.h"

namespace CpuBuilds {

constexpr uint8_t ARCH_DEFENDER = 1u << static_cast<int>(Arena::Archetype::Defender);
constexpr uint8_t ARCH_STRIKER = 1u << static_cast<int>(Arena::Archetype::Striker);
constexpr uint8_t ARCH_WINGER = 1u << static_cast<int>(Arena::Archetype::Winger);
constexpr uint8_t ARCH_PLAYMAKER = 1u << static_cast<int>(Arena::Archetype::Playmaker);
constexpr uint8_t ARCH_ANY =
    ARCH_DEFENDER | ARCH_STRIKER | ARCH_WINGER | ARCH_PLAYMAKER;

// No deep tree: the build goes wide (Chimera).
constexpr int NO_TREE = -1;

struct Build {
  const char* name;
  uint8_t archetypes;  // ARCH_* mask
  Arena::Genus core;   // the core verb's genus
  int deepTree;        // Arena::InfusionTree, or NO_TREE
  Arena::Genus deepGenus;
  Arena::Talent talents[4];  // the deep tree's node per tier
  Arena::InfusionPart parts[2];  // favourite parts, best first
  int shallowTree;               // Arena::InfusionTree, or NO_TREE
  bool neverExalted;             // Chimera never Ascends
  // Deep tier 3 when talents[2] is another archetype's signature
  // (Talent::Count: any open node).
  Arena::Talent fallback = Arena::Talent::Count;
  // The shallow tree's tier-3 pick, usually a signature (Count: any).
  Arena::Talent shallowPick = Arena::Talent::Count;
};

int buildCount();
const Build& build(int index);
// Index of the build called `name`, or -1.
int findBuild(const char* name);

// A random build for `archetype` (every build whose mask includes it).
int chooseBuild(Arena::Archetype archetype, std::mt19937& rng);
// The same for a character: its kit's archetype (Striker without a kit).
int chooseBuildFor(uint32_t characterId, std::mt19937& rng);

struct Action {
  enum class Kind : uint8_t { None, Slot, Combine };
  Kind kind = Kind::None;
  Arena::Genus genus = Arena::Genus::None;
  int grade = Arena::GRADE_RAW;
  Arena::InfusionPart part = Arena::InfusionPart::Talon;   // Slot; Combine target
  Arena::InfusionPart other = Arena::InfusionPart::Talon;  // Combine: used up
  int node = 0;  // Slot: suit node or Arena::CORE_NODE
};

// The one next step toward `plan` for `player`'s pack and suit, or None.
// `round` is the match round (it sets the tier cap and how long the CPU
// waits for an item of its core genus before taking any core).
Action nextAction(const Player& player, const Build& plan, int round);

// How far the suit is along `plan`, 0..1: the core's genus, then each
// deep tier filled with the deep genus (tier 4 must be Exalted). A wide
// build counts filled tiers 1-3 across all trees instead.
float completion(const Player& player, const Build& plan);

// Balance lab only (ArenaSim --preset, G5 #127): empty `player`'s suit
// and pack, then slot `plan`'s whole end state straight away, through the
// same slot rules a player meets (every tier open, no round cap): the core,
// the deep tree to tier 4 (Exalted), the shallow tree to tier 3 and the
// other trees to tier 2, as nextAction would finish it; a wide build takes
// every tree to tier 3 with a different genus in each. The core genus fills
// every tree but the deep one. False if any step was refused.
bool presetEndState(Player& player, const Build& plan);

}  // namespace CpuBuilds
