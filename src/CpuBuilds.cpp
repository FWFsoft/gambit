#include "CpuBuilds.h"

#include <cassert>
#include <cstring>
#include <vector>

#include "Infusions.h"

namespace CpuBuilds {

using Arena::Genus;
using Arena::InfusionPart;
using Arena::InfusionTree;
using Arena::Talent;

namespace {

constexpr Genus V = Genus::Venoxarid;
constexpr Genus C = Genus::Cerebrian;
constexpr Genus F = Genus::Frigidariant;
constexpr Genus M = Genus::Magnarok;
constexpr int OFF = static_cast<int>(InfusionTree::Offense);
constexpr int DEF = static_cast<int>(InfusionTree::Defense);
constexpr int MOB = static_cast<int>(InfusionTree::Mobility);
constexpr int GEN = static_cast<int>(InfusionTree::Genealogy);

// specs/infusion-builds.md, builds 1-18. Cores: Stasis = Frigidariant,
// Outbreak = Venoxarid, Inversion = Cerebrian, Cauterize = Magnarok.
// Signature talents (G5, #127) where the spec names them; `fallback` is the
// deep tier 3 for an archetype that cannot take the signature.
constexpr Talent NONE = Talent::Count;
const Build BUILDS[] = {
    // 1.
    {"Permafrost Lockdown", ARCH_PLAYMAKER, F, GEN, F,
     {Talent::Bloodline, Talent::Purebred, Talent::Lockdown,
      Talent::FeedbackLoop},
     {InfusionPart::Talon, InfusionPart::Crown}, MOB, false,
     Talent::Overcharge, NONE},
    // 2.
    {"Puppet Master", ARCH_PLAYMAKER, C, OFF, C,
     {Talent::KillerInstinct, Talent::Relentless, Talent::Setup,
      Talent::FocusFire},
     {InfusionPart::Eye, InfusionPart::Talon}, DEF, false,
     Talent::Executioner, NONE},
    // 3. The spec lists Crowd Shield in this Genealogy tree, but it is the
    // Playmaker's Defense signature: it goes in the shallow Defense tree.
    {"Gravity Well", ARCH_PLAYMAKER, V, GEN, V,
     {Talent::Bloodline, Talent::HybridVigor, Talent::SharedGift,
      Talent::FeedbackLoop},
     {InfusionPart::Eye, InfusionPart::Talon}, DEF, false, NONE,
     Talent::CrowdShield},
    // 4. Shallow Mobility to tier 3 for Gather (was Hot Potato).
    {"Hot Potato", ARCH_PLAYMAKER, V, GEN, M,
     {Talent::Bloodline, Talent::Purebred, Talent::Overcharge,
      Talent::ApexMutation},
     {InfusionPart::Talon, InfusionPart::Sinew}, MOB, false, NONE,
     Talent::Gather},
    // 5. Shallow Offense to tier 3 for Conduit.
    {"Battery", ARCH_WINGER, C, DEF, C,
     {Talent::Plating, Talent::Regrowth, Talent::Guardian,
      Talent::ShareTheLoad},
     {InfusionPart::Crown, InfusionPart::Eye}, OFF, false, NONE,
     Talent::Conduit},
    // 6.
    {"Plague Doctor", ARCH_WINGER, V, DEF, V,
     {Talent::Plating, Talent::SecondWind, Talent::Purifier,
      Talent::LastStand},
     {InfusionPart::Hide, InfusionPart::Crown}, MOB, false,
     Talent::Guardian, NONE},
    // 7. A Playmaker Courier takes Tailwind for Arrival.
    {"Courier", ARCH_WINGER | ARCH_PLAYMAKER, F, MOB, V,
     {Talent::LightFrame, Talent::Slipstream, Talent::Arrival,
      Talent::EscapeArtist},
     {InfusionPart::Sinew, InfusionPart::Crown}, DEF, false,
     Talent::Tailwind, NONE},
    // 8.
    {"Thornwall", ARCH_DEFENDER, V, DEF, F,
     {Talent::Plating, Talent::SecondWind, Talent::LightningRod,
      Talent::ShareTheLoad},
     {InfusionPart::Hide, InfusionPart::Talon}, OFF, false,
     Talent::Thorns, NONE},
    // 9. Shallow Genealogy to tier 3 for Bastion.
    {"Pressure Keg", ARCH_DEFENDER, M, DEF, M,
     {Talent::Plating, Talent::Regrowth, Talent::Guardian,
      Talent::LastStand},
     {InfusionPart::Hide, InfusionPart::Eye}, GEN, false, NONE,
     Talent::Bastion},
    // 10. Shallow Mobility to tier 3 for Anchor (a Striker takes another).
    {"Glacier Turret", ARCH_DEFENDER | ARCH_STRIKER, F, OFF, F,
     {Talent::KillerInstinct, Talent::OpeningStrike, Talent::Executioner,
      Talent::FocusFire},
     {InfusionPart::Eye, InfusionPart::Hide}, MOB, false, NONE,
     Talent::Anchor},
    // 11. "Overkill or Executioner": Overkill.
    {"Haymaker", ARCH_STRIKER, M, OFF, M,
     {Talent::KillerInstinct, Talent::OpeningStrike, Talent::Overkill,
      Talent::Bloodlust},
     {InfusionPart::Talon, InfusionPart::Eye}, DEF, false,
     Talent::Executioner, NONE},
    // 12. Shallow Defense to tier 3 for Overclock.
    {"Glass Comet", ARCH_STRIKER, C, MOB, M,
     {Talent::LightFrame, Talent::QuickRecovery, Talent::HitAndRun,
      Talent::Blitz},
     {InfusionPart::Crown, InfusionPart::Sinew}, DEF, false, NONE,
     Talent::Overclock},
    // 13.
    {"Momentum", ARCH_STRIKER, F, MOB, V,
     {Talent::LightFrame, Talent::Slipstream, Talent::Momentum,
      Talent::Blitz},
     {InfusionPart::Talon, InfusionPart::Sinew}, OFF, false,
     Talent::HitAndRun, NONE},
    // 14.
    {"Plague Chain", ARCH_STRIKER, V, OFF, V,
     {Talent::KillerInstinct, Talent::Relentless, Talent::Affliction,
      Talent::Bloodlust},
     {InfusionPart::Talon, InfusionPart::Eye}, DEF, false, NONE, NONE},
    // 15.
    {"Cauterizer", ARCH_STRIKER, M, GEN, M,
     {Talent::Bloodline, Talent::HybridVigor, Talent::Opportunist,
      Talent::FeedbackLoop},
     {InfusionPart::Eye, InfusionPart::Talon}, OFF, false,
     Talent::SharedGift, NONE},
    // 16. Shallow Offense to tier 3 for Overkill.
    {"Overkill", ARCH_STRIKER, F, MOB, C,
     {Talent::LightFrame, Talent::QuickRecovery, Talent::HitAndRun,
      Talent::Blitz},
     {InfusionPart::Crown, InfusionPart::Eye}, OFF, false, NONE,
     Talent::Overkill},
    // 17. Any core in the spec; Inversion here. Lifeblood on a Winger,
    // Overcharge on anyone else.
    {"Core Loop", ARCH_ANY, C, GEN, C,
     {Talent::Bloodline, Talent::Purebred, Talent::Lifeblood,
      Talent::FeedbackLoop},
     {InfusionPart::Eye, InfusionPart::Crown}, MOB, false,
     Talent::Overcharge, NONE},
    // 18. Wide, never Ascends.
    {"Chimera", ARCH_ANY, C, NO_TREE, Genus::None,
     {Talent::Bloodline, Talent::Bloodline, Talent::Bloodline,
      Talent::Bloodline},
     {InfusionPart::Talon, InfusionPart::Hide}, NO_TREE, true, NONE, NONE},
};
constexpr int BUILD_COUNT = static_cast<int>(sizeof(BUILDS) / sizeof(BUILDS[0]));
static_assert(BUILD_COUNT == 18, "the spec has 18 end states");

int count(const Player& p, Genus g, int part, int grade) {
  return p.infusionInventory[static_cast<int>(g) - 1][part][grade - 1];
}

// Favourite parts first, then the rest in enum order.
void partOrder(const Build& plan, int out[Arena::PART_COUNT]) {
  int n = 0;
  out[n++] = static_cast<int>(plan.parts[0]);
  if (plan.parts[1] != plan.parts[0]) out[n++] = static_cast<int>(plan.parts[1]);
  for (int p = 0; p < Arena::PART_COUNT; p++) {
    if (p != out[0] && (n < 2 || p != out[1])) out[n++] = p;
  }
  assert(n == Arena::PART_COUNT);
}

int filledNode(const Player& p, int tree, int tier) {
  for (int n = 0; n < Arena::suitNodeCount(); n++) {
    const Arena::SuitNode& node = Arena::suitNode(n);
    if (static_cast<int>(node.tree) == tree && node.tier == tier &&
        p.nodeGenus[n] != Genus::None) {
      return n;
    }
  }
  return -1;
}

// Nodes of a tree's tier: `preferred`, then `second`, then the rest
// (-1 = none). Nodes the suit cannot take (another archetype's signature)
// are left to slotBlock.
std::vector<int> tierNodes(int tree, int tier, int preferred,
                           int second = -1) {
  std::vector<int> nodes;
  if (preferred >= 0) nodes.push_back(preferred);
  if (second >= 0 && second != preferred) nodes.push_back(second);
  for (int n = 0; n < Arena::suitNodeCount(); n++) {
    const Arena::SuitNode& node = Arena::suitNode(n);
    if (static_cast<int>(node.tree) == tree && node.tier == tier &&
        n != preferred && n != second) {
      nodes.push_back(n);
    }
  }
  return nodes;
}

// A talent as a node index, or -1 for Talent::Count (no preference).
int nodeOf(Talent talent) {
  return talent == Talent::Count ? -1 : static_cast<int>(talent);
}

// The node a non-deep tree's `tier` prefers (-1 = none): the shallow
// tree's tier-3 pick, and for a wide build Hybrid Vigor, its engine
// (specs/infusion-builds.md, build 18).
int shallowPreference(const Build& plan, int tree, int tier) {
  if (tier == 3 && tree == plan.shallowTree) return nodeOf(plan.shallowPick);
  if (plan.deepTree == NO_TREE && tree == GEN && tier == 2) {
    return nodeOf(Talent::HybridVigor);
  }
  return -1;
}

// Tier-3 talents a wide build can hold (all four trees, unless capped).
int wideTier3s() {
  const int cap = Arena::suitTier3Cap();
  return cap > 0 && cap < Arena::TREE_COUNT ? cap : Arena::TREE_COUNT;
}

Action slot(Genus g, int part, int grade, int node) {
  Action a;
  a.kind = Action::Kind::Slot;
  a.genus = g;
  a.part = static_cast<InfusionPart>(part);
  a.grade = grade;
  a.node = node;
  return a;
}

// Combine two `grade` items of `g`: keep the favourite part, use up the
// least favourite. None if there are not two.
Action combine(const Player& p, const Build& plan, Genus g, int grade) {
  Action none;
  if (!Arena::canCombine(p.ascendedGenus, g, grade)) return none;
  int order[Arena::PART_COUNT];
  partOrder(plan, order);
  int target = -1, other = -1;
  for (int i = 0; i < Arena::PART_COUNT && target < 0; i++) {
    if (count(p, g, order[i], grade) > 0) target = order[i];
  }
  if (target < 0) return none;
  for (int i = Arena::PART_COUNT - 1; i >= 0 && other < 0; i--) {
    int part = order[i];
    int have = count(p, g, part, grade) - (part == target ? 1 : 0);
    if (have > 0) other = part;
  }
  if (other < 0) return none;
  Action a;
  a.kind = Action::Kind::Combine;
  a.genus = g;
  a.grade = grade;
  a.part = static_cast<InfusionPart>(target);
  a.other = static_cast<InfusionPart>(other);
  return a;
}

int packTotal(const Player& p) {
  int total = 0;
  for (const auto& genus : p.infusionInventory)
    for (const auto& part : genus)
      for (uint8_t c : part) total += c;
  return total;
}

bool deepDone(const Player& p, const Build& plan) {
  if (plan.deepTree == NO_TREE) return true;
  for (int tier = 1; tier <= 4; tier++) {
    if (filledNode(p, plan.deepTree, tier) < 0) return false;
  }
  return true;
}

// Fill the first open tier of `tree` (up to `capTier`) with an item that
// is not `reserved`, lowest grade first; else combine toward tier 3.
Action fillShallow(const Player& p, const Build& plan, int tree, int capTier,
                   int maxTier, Genus reserved) {
  Action none;
  const Arena::SuitSlots suit = p.suitSlots();
  int order[Arena::PART_COUNT];
  partOrder(plan, order);
  for (int tier = 1; tier <= capTier && tier <= maxTier; tier++) {
    if (filledNode(p, tree, tier) >= 0) continue;
    // The suit holds its tier-3 talents already: nothing to make a Refined for.
    if (tier == 3 && Arena::suitTier3Cap() > 0 &&
        Arena::filledTier3(p.nodeGenus) >= Arena::suitTier3Cap()) {
      break;
    }
    const int need = Arena::tierMinGrade(tier);
    const int pick = shallowPreference(plan, tree, tier);
    for (int node : tierNodes(tree, tier, pick)) {
      for (int grade = need; grade <= Arena::GRADE_REFINED; grade++) {
        for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
          Genus genus = static_cast<Genus>(g);
          if (genus == reserved) continue;
          for (int i = 0; i < Arena::PART_COUNT; i++) {
            if (count(p, genus, order[i], grade) == 0) continue;
            if (Arena::slotBlock(suit, node, genus, grade, maxTier) ==
                Arena::SlotBlock::None) {
              return slot(genus, order[i], grade, node);
            }
          }
        }
      }
    }
    // Tier 3 wants a Refined: make one from a spare pair, if the tree
    // would take that genus.
    if (need == Arena::GRADE_REFINED) {
      Genus attuned = Arena::treeAttunement(suit, static_cast<InfusionTree>(tree));
      for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
        Genus genus = static_cast<Genus>(g);
        if (genus == reserved) continue;
        if (attuned != Genus::None && attuned != genus) continue;
        int raws = 0;
        for (int part = 0; part < Arena::PART_COUNT; part++) {
          raws += count(p, genus, part, Arena::GRADE_RAW);
        }
        if (raws >= 2) {
          Action a = combine(p, plan, genus, Arena::GRADE_RAW);
          if (a.kind != Action::Kind::None) return a;
        }
      }
    }
    return none;  // tiers fill in order
  }
  return none;
}

}  // namespace

int buildCount() { return BUILD_COUNT; }

const Build& build(int index) {
  assert(index >= 0 && index < BUILD_COUNT);
  return BUILDS[index];
}

int findBuild(const char* name) {
  for (int i = 0; i < BUILD_COUNT; i++) {
    if (std::strcmp(BUILDS[i].name, name) == 0) return i;
  }
  return -1;
}

int chooseBuild(Arena::Archetype archetype, std::mt19937& rng) {
  const uint8_t bit = static_cast<uint8_t>(1u << static_cast<int>(archetype));
  std::vector<int> options;
  for (int i = 0; i < BUILD_COUNT; i++) {
    if (BUILDS[i].archetypes & bit) options.push_back(i);
  }
  assert(!options.empty());
  return options[std::uniform_int_distribution<int>(
      0, static_cast<int>(options.size()) - 1)(rng)];
}

int chooseBuildFor(uint32_t characterId, std::mt19937& rng) {
  const Arena::KitInfo* kit = Arena::kitInfo(characterId);
  return chooseBuild(kit ? kit->archetype : Arena::Archetype::Striker, rng);
}

Action nextAction(const Player& p, const Build& plan, int round) {
  Action none;
  const int maxTier = Arena::suitTierCap(round);
  int order[Arena::PART_COUNT];
  partOrder(plan, order);

  // 1. The core: the build's genus, from the least favourite part. Wait
  // for it a while (round 1, fewer than 3 items), then take anything.
  if (p.coreGenus == Genus::None) {
    for (int grade = 1; grade <= Arena::GRADE_COUNT; grade++) {
      for (int i = Arena::PART_COUNT - 1; i >= 0; i--) {
        if (count(p, plan.core, order[i], grade) > 0) {
          return slot(plan.core, order[i], grade, Arena::CORE_NODE);
        }
      }
    }
    if (round < 2 && packTotal(p) < 3) return none;
    for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
      Genus genus = static_cast<Genus>(g);
      if (genus == plan.deepGenus) continue;  // keep those for the tree
      for (int i = Arena::PART_COUNT - 1; i >= 0; i--) {
        if (count(p, genus, order[i], Arena::GRADE_RAW) > 0) {
          return slot(genus, order[i], Arena::GRADE_RAW, Arena::CORE_NODE);
        }
      }
    }
    for (int i = Arena::PART_COUNT - 1; i >= 0; i--) {
      if (plan.deepGenus != Genus::None &&
          count(p, plan.deepGenus, order[i], Arena::GRADE_RAW) > 0) {
        return slot(plan.deepGenus, order[i], Arena::GRADE_RAW,
                    Arena::CORE_NODE);
      }
    }
    return none;
  }

  // 2. The deep tree, tier by tier, with the deep genus; combine toward
  // the grade the next tier needs (also while its tier is still capped).
  const bool deepComplete = deepDone(p, plan);
  if (!deepComplete) {
    const Arena::SuitSlots suit = p.suitSlots();
    const Genus g = plan.deepGenus;
    for (int tier = 1; tier <= 4; tier++) {
      if (filledNode(p, plan.deepTree, tier) >= 0) continue;
      const int need = Arena::tierMinGrade(tier);
      if (tier <= maxTier) {
        const int preferred = static_cast<int>(plan.talents[tier - 1]);
        const int second = tier == 3 ? nodeOf(plan.fallback) : -1;
        for (int node : tierNodes(plan.deepTree, tier, preferred, second)) {
          for (int grade = need; grade <= Arena::GRADE_COUNT; grade++) {
            for (int i = 0; i < Arena::PART_COUNT; i++) {
              if (count(p, g, order[i], grade) == 0) continue;
              if (Arena::slotBlock(suit, node, g, grade, maxTier) ==
                  Arena::SlotBlock::None) {
                return slot(g, order[i], grade, node);
              }
            }
          }
        }
      }
      for (int grade = need - 1; grade >= Arena::GRADE_RAW; grade--) {
        int have = 0;
        for (int part = 0; part < Arena::PART_COUNT; part++) {
          have += count(p, g, part, grade);
        }
        if (have >= 2) {
          Action a = combine(p, plan, g, grade);
          if (a.kind != Action::Kind::None) return a;
        }
      }
      break;  // tiers fill in order
    }
  }

  // 3. The rest: the shallow tree to tier 3, then the other trees to
  // tier 2. Deep-genus items stay in the pack until the deep tree is done.
  const Genus reserved = deepComplete ? Genus::None : plan.deepGenus;
  const bool wide = plan.deepTree == NO_TREE;
  if (plan.shallowTree != NO_TREE) {
    Action a = fillShallow(p, plan, plan.shallowTree, 3, maxTier, reserved);
    if (a.kind != Action::Kind::None) return a;
  }
  for (int tree = 0; tree < Arena::TREE_COUNT; tree++) {
    if (tree == plan.deepTree || tree == plan.shallowTree) continue;
    Action a = fillShallow(p, plan, tree, wide ? 3 : 2, maxTier, reserved);
    if (a.kind != Action::Kind::None) return a;
  }
  return none;
}

float completion(const Player& p, const Build& plan) {
  if (plan.deepTree == NO_TREE) {
    int filled = p.coreGenus != Genus::None ? 1 : 0;
    for (int tree = 0; tree < Arena::TREE_COUNT; tree++) {
      for (int tier = 1; tier <= 3; tier++) {
        if (filledNode(p, tree, tier) >= 0) filled++;
      }
    }
    // Every tree to tier 2, and as many to tier 3 as the suit can hold.
    return static_cast<float>(filled) /
           (1.0f + 2.0f * Arena::TREE_COUNT + static_cast<float>(wideTier3s()));
  }
  int done = p.coreGenus == plan.core ? 1 : 0;
  for (int tier = 1; tier <= 4; tier++) {
    int n = filledNode(p, plan.deepTree, tier);
    if (n >= 0 && p.nodeGenus[n] == plan.deepGenus) done++;
  }
  return static_cast<float>(done) / 5.0f;
}

namespace {

// The first node of `tree`'s `tier` that takes `genus` at `grade` now:
// `want`, then `second`, then the rest (-1 = none).
int openNode(const Player& p, int tree, int tier, int want, int second,
             Genus genus, int grade) {
  for (int node : tierNodes(tree, tier, want, second)) {
    if (Arena::slotBlock(p.suitSlots(), node, genus, grade) ==
        Arena::SlotBlock::None) {
      return node;
    }
  }
  return -1;
}

bool place(Player& p, Genus genus, InfusionPart part, int grade, int node) {
  return node >= 0 && Infusions::addToInventory(p, genus, part, grade) &&
         Infusions::slotInfusion(p, genus, part, grade, node);
}

}  // namespace

bool presetEndState(Player& p, const Build& plan) {
  Infusions::resetLoadout(p);
  if (!place(p, plan.core, plan.parts[1], Arena::GRADE_RAW, Arena::CORE_NODE)) {
    return false;
  }
  const bool wide = plan.deepTree == NO_TREE;
  if (!wide) {
    for (int tier = 1; tier <= 4; tier++) {
      const int grade = Arena::tierMinGrade(tier);
      const int node = openNode(p, plan.deepTree, tier,
                                static_cast<int>(plan.talents[tier - 1]),
                                tier == 3 ? nodeOf(plan.fallback) : -1,
                                plan.deepGenus, grade);
      if (!place(p, plan.deepGenus, plan.parts[0], grade, node)) return false;
    }
  }
  for (int tree = 0; tree < Arena::TREE_COUNT; tree++) {
    if (tree == plan.deepTree) continue;
    int cap = wide || tree == plan.shallowTree ? 3 : 2;
    // Wide: the first trees take the tier-3 talents the suit can hold.
    if (wide && Arena::filledTier3(p.nodeGenus) >= wideTier3s()) cap = 2;
    // Wide: one genus per tree, so Hybrid Vigor sees them all.
    const Genus genus = wide ? static_cast<Genus>(tree % Arena::GENUS_COUNT + 1)
                             : plan.core;
    for (int tier = 1; tier <= cap; tier++) {
      const int grade = Arena::tierMinGrade(tier);
      const int want = shallowPreference(plan, tree, tier);
      const int node = openNode(p, tree, tier, want, -1, genus, grade);
      if (!place(p, genus, plan.parts[(tree + tier) % 2], grade, node)) {
        return false;
      }
    }
  }
  return completion(p, plan) >= 1.0f;
}

}  // namespace CpuBuilds
