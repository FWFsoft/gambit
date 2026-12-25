// CPU builds (H3, #123): each CPU picks an end-state build for its
// archetype and slots and combines toward it.

#include <cstdlib>
#include <iostream>
#include <random>
#include <set>

#include "ArenaData.h"
#include "CpuBuilds.h"
#include "Infusions.h"
#include "Player.h"

// Always evaluated, also in builds where CHECK() is compiled out.
#define CHECK(cond)                                                \
  do {                                                             \
    if (!(cond)) {                                                 \
      std::cerr << __FILE__ << ":" << __LINE__ << ": " #cond "\n"; \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {

using Arena::Genus;
using Arena::InfusionPart;
using Arena::Talent;
using CpuBuilds::Action;

void give(Player& p, Genus g, InfusionPart part, int n) {
  for (int i = 0; i < n; i++) CHECK(Infusions::addToInventory(p, g, part));
}

int packCount(const Player& p, Genus g, int grade) {
  int n = 0;
  for (int part = 0; part < Arena::PART_COUNT; part++) {
    n += p.infusionInventory[static_cast<int>(g) - 1][part][grade - 1];
  }
  return n;
}

// Apply the policy until it has nothing left to do; every action it
// proposes must be legal.
int run(Player& p, const CpuBuilds::Build& plan, int round) {
  int steps = 0;
  for (; steps < 200; steps++) {
    Action a = CpuBuilds::nextAction(p, plan, round);
    if (a.kind == Action::Kind::None) break;
    if (a.kind == Action::Kind::Slot) {
      CHECK(Infusions::slotInfusion(p, a.genus, a.part, a.grade, a.node,
                                    Arena::suitTierCap(round)));
    } else {
      CHECK(Infusions::combineInfusions(p, a.genus, a.grade, a.part, a.other));
    }
  }
  CHECK(steps < 200);  // it settles
  return steps;
}

// A character with a kit of `archetype` (signature talents need one).
uint32_t characterOf(Arena::Archetype archetype) {
  for (uint32_t id = 1; id < 64; id++) {
    const Arena::KitInfo* kit = Arena::kitInfo(id);
    if (kit && kit->archetype == archetype) return id;
  }
  CHECK(false && "no kit of that archetype");
  return 0;
}

// The first archetype in a build's mask.
Arena::Archetype firstArchetype(uint8_t mask) {
  for (Arena::Archetype a : Arena::CREW_ROLES) {
    if (mask & (1u << static_cast<int>(a))) return a;
  }
  CHECK(false && "empty mask");
  return Arena::Archetype::Striker;
}

const CpuBuilds::Build& named(const char* name) {
  int index = CpuBuilds::findBuild(name);
  CHECK(index >= 0);
  return CpuBuilds::build(index);
}

void testTable() {
  CHECK(CpuBuilds::buildCount() == 18);
  int perArchetype[4] = {};
  for (int i = 0; i < CpuBuilds::buildCount(); i++) {
    const CpuBuilds::Build& b = CpuBuilds::build(i);
    for (int a = 0; a < 4; a++) perArchetype[a] += (b.archetypes >> a) & 1;
    CHECK(b.core != Genus::None);
    if (b.deepTree == CpuBuilds::NO_TREE) {
      CHECK(b.neverExalted);
      continue;
    }
    CHECK(b.deepGenus != Genus::None);
    CHECK(b.shallowTree != b.deepTree);
    // Each tier's talent is a node of the deep tree at that tier.
    for (int tier = 1; tier <= 4; tier++) {
      const Arena::SuitNode& node =
          Arena::suitNode(static_cast<int>(b.talents[tier - 1]));
      CHECK(static_cast<int>(node.tree) == b.deepTree);
      CHECK(node.tier == tier);
    }
  }
  // Every archetype has a real choice (Defenders: Thornwall, Pressure Keg,
  // Glacier Turret, Core Loop, Chimera).
  for (int a = 0; a < 4; a++) CHECK(perArchetype[a] >= 5);
}

void testChoice() {
  // Seeded: the same seed picks the same build.
  std::mt19937 a(42), b(42);
  CHECK(CpuBuilds::chooseBuild(Arena::Archetype::Striker, a) ==
        CpuBuilds::chooseBuild(Arena::Archetype::Striker, b));
  // Only builds for the archetype, and every one of them comes up.
  for (int arch = 0; arch < 4; arch++) {
    const auto archetype = static_cast<Arena::Archetype>(arch);
    std::mt19937 rng(7);
    std::set<int> seen;
    for (int i = 0; i < 400; i++) {
      int pick = CpuBuilds::chooseBuild(archetype, rng);
      CHECK(CpuBuilds::build(pick).archetypes & (1u << arch));
      seen.insert(pick);
    }
    int options = 0;
    for (int i = 0; i < CpuBuilds::buildCount(); i++) {
      options += (CpuBuilds::build(i).archetypes >> arch) & 1;
    }
    CHECK(static_cast<int>(seen.size()) == options);
  }
}

// A full Haymaker: Magnarok core, Offense to an Exalted Bloodlust on the
// build's talents, spare Venoxarid in the shallow Defense tree.
void testFullBuild() {
  const CpuBuilds::Build& plan = named("Haymaker");
  Player p;
  give(p, Genus::Magnarok, InfusionPart::Talon, 4);
  give(p, Genus::Magnarok, InfusionPart::Eye, 3);
  give(p, Genus::Magnarok, InfusionPart::Hide, 2);
  give(p, Genus::Venoxarid, InfusionPart::Hide, 2);
  run(p, plan, 3);

  CHECK(p.coreGenus == Genus::Magnarok);
  CHECK(CpuBuilds::completion(p, plan) == 1.0f);
  CHECK(p.hasTalent(Talent::KillerInstinct));
  CHECK(p.hasTalent(Talent::OpeningStrike));
  CHECK(p.hasTalent(Talent::Executioner));
  CHECK(p.hasTalent(Talent::Bloodlust));
  CHECK(p.ascendedGenus == Genus::Magnarok);
  // Combining kept the favourite part for the Exalted.
  CHECK(p.nodePart[static_cast<int>(Talent::Bloodlust)] == InfusionPart::Talon);
  // The core took the least favourite Magnarok part.
  CHECK(p.corePart != InfusionPart::Talon);
  // The spare Venoxarid went to the shallow tree (Defense).
  CHECK(p.hasTalent(Talent::Plating));
  CHECK(p.nodeGenus[static_cast<int>(Talent::Plating)] == Genus::Venoxarid);
  CHECK(packCount(p, Genus::Magnarok, 1) == 0);
}

// The first night caps the trees at tier 2: the CPU fills tiers 1-2 and
// combines the rest ahead of time, but never spends the deep genus on the
// shallow tree while the deep tree is unfinished.
void testTierCapAndReserve() {
  const CpuBuilds::Build& plan = named("Haymaker");
  Player p;
  give(p, Genus::Magnarok, InfusionPart::Talon, 7);
  run(p, plan, 1);
  CHECK(p.hasTalent(Talent::KillerInstinct));
  CHECK(p.hasTalent(Talent::OpeningStrike));
  CHECK(!p.hasTalent(Talent::Executioner));
  CHECK(!p.hasTalent(Talent::Plating));  // Magnarok kept for the tree
  // The four Raw left were combined ahead of time for tiers 3 and 4.
  CHECK(packCount(p, Genus::Magnarok, 1) == 0);
  CHECK(packCount(p, Genus::Magnarok, 2) + packCount(p, Genus::Magnarok, 3) >= 1);
}

// A CPU waits a little for its core genus, then takes any core.
void testCoreWait() {
  const CpuBuilds::Build& plan = named("Haymaker");
  Player p;
  give(p, Genus::Cerebrian, InfusionPart::Eye, 1);
  CHECK(CpuBuilds::nextAction(p, plan, 1).kind == Action::Kind::None);
  Action late = CpuBuilds::nextAction(p, plan, 2);
  CHECK(late.kind == Action::Kind::Slot);
  CHECK(late.node == Arena::CORE_NODE);
  give(p, Genus::Magnarok, InfusionPart::Talon, 1);
  Action right = CpuBuilds::nextAction(p, plan, 1);
  CHECK(right.kind == Action::Kind::Slot);
  CHECK(right.genus == Genus::Magnarok);
  CHECK(right.node == Arena::CORE_NODE);
}

// Chimera goes wide and never Ascends.
void testChimera() {
  const CpuBuilds::Build& plan = named("Chimera");
  Player p;
  for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
    give(p, static_cast<Genus>(g), InfusionPart::Talon, 6);
  }
  run(p, plan, 3);
  CHECK(p.ascendedGenus == Genus::None);
  int filledTrees = 0;
  for (int t = 0; t < Arena::TREE_COUNT; t++) {
    bool any = false;
    for (int n = 0; n < Arena::suitNodeCount(); n++) {
      any = any || (static_cast<int>(Arena::suitNode(n).tree) == t &&
                    p.nodeGenus[n] != Genus::None);
    }
    filledTrees += any;
  }
  CHECK(filledTrees == Arena::TREE_COUNT);
  CHECK(CpuBuilds::completion(p, plan) > 0.5f);
}

// Every build, given plenty, reaches its end state.
void testEveryBuildFinishes() {
  for (int i = 0; i < CpuBuilds::buildCount(); i++) {
    const CpuBuilds::Build& plan = CpuBuilds::build(i);
    if (plan.deepTree == CpuBuilds::NO_TREE) continue;
    Player p;
    p.characterId = characterOf(firstArchetype(plan.archetypes));
    for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
      for (int part = 0; part < Arena::PART_COUNT; part++) {
        give(p, static_cast<Genus>(g), static_cast<InfusionPart>(part), 3);
      }
    }
    run(p, plan, 3);
    if (CpuBuilds::completion(p, plan) != 1.0f) {
      std::cerr << plan.name << " did not finish\n";
      std::abort();
    }
    CHECK(p.ascendedGenus == plan.deepGenus);
    for (int tier = 1; tier <= 4; tier++) {
      Talent want = plan.talents[tier - 1];
      bool open = Arena::nodeOpenTo(static_cast<int>(want),
                                    Arena::suitArchetype(p.characterId));
      if (!open) {
        CHECK(tier == 3 && plan.fallback != Talent::Count);
        want = plan.fallback;
      }
      if (!p.hasTalent(want)) {
        std::cerr << plan.name << " missed " << Arena::suitNode(
            static_cast<int>(want)).name << "\n";
        std::abort();
      }
    }
  }
}

// G5 (#127): the signature talents the spec names are what the builds
// take, in the deep tree or the shallow one; an archetype that cannot take
// the signature takes the fallback (a Playmaker Courier: Tailwind).
void testSignatures() {
  int signatures = 0;
  for (int i = 0; i < CpuBuilds::buildCount(); i++) {
    const CpuBuilds::Build& plan = CpuBuilds::build(i);
    for (Talent t : {plan.talents[2], plan.shallowPick}) {
      if (t != Talent::Count &&
          Arena::suitNode(static_cast<int>(t)).archetype !=
              Arena::ANY_ARCHETYPE) {
        signatures++;
      }
    }
    if (plan.shallowPick == Talent::Count) continue;
    // The shallow pick sits in the shallow tree's tier 3.
    const Arena::SuitNode& pick =
        Arena::suitNode(static_cast<int>(plan.shallowPick));
    CHECK(static_cast<int>(pick.tree) == plan.shallowTree);
    CHECK(pick.tier == 3);
    Player p;
    // A hero who can take it (Glacier Turret's Anchor is the Defender's).
    p.characterId = characterOf(
        pick.archetype == Arena::ANY_ARCHETYPE
            ? firstArchetype(plan.archetypes)
            : static_cast<Arena::Archetype>(pick.archetype));
    for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
      for (int part = 0; part < Arena::PART_COUNT; part++) {
        give(p, static_cast<Genus>(g), static_cast<InfusionPart>(part), 3);
      }
    }
    run(p, plan, 3);
    if (!p.hasTalent(plan.shallowPick)) {
      std::cerr << plan.name << " missed its shallow " << pick.name << "\n";
      std::abort();
    }
  }
  // Fifteen of the sixteen are in some build (Retribution is in none:
  // the spec gives no build to the Defender's Offense signature).
  CHECK(signatures >= 15);

  const CpuBuilds::Build& courier = named("Courier");
  Player playmaker;
  playmaker.characterId = characterOf(Arena::Archetype::Playmaker);
  for (int g = 1; g <= Arena::GENUS_COUNT; g++) {
    for (int part = 0; part < Arena::PART_COUNT; part++) {
      give(playmaker, static_cast<Genus>(g), static_cast<InfusionPart>(part),
           3);
    }
  }
  run(playmaker, courier, 3);
  CHECK(!playmaker.hasTalent(Talent::Arrival));
  CHECK(playmaker.hasTalent(Talent::Tailwind));
}

// G5 (#127) balance lab: ArenaSim --preset hands a hero a build's whole
// end state at once. Every build sets up for every archetype it is open
// to, with the deep talents (or the fallback), the shallow signature where
// that archetype can take it, and the same slot rules a player meets.
void testPresetEndState() {
  const Arena::Archetype all[] = {
      Arena::Archetype::Defender, Arena::Archetype::Striker,
      Arena::Archetype::Winger, Arena::Archetype::Playmaker};
  for (int i = 0; i < CpuBuilds::buildCount(); i++) {
    const CpuBuilds::Build& plan = CpuBuilds::build(i);
    for (Arena::Archetype arch : all) {
      if (!(plan.archetypes & (1u << static_cast<int>(arch)))) continue;
      Player p;
      p.characterId = characterOf(arch);
      give(p, Genus::Magnarok, InfusionPart::Talon, 2);  // cleared first
      if (!CpuBuilds::presetEndState(p, plan)) {
        std::cerr << plan.name << " did not preset for "
                  << Arena::archetypeName(arch) << "\n";
        std::abort();
      }
      CHECK(CpuBuilds::completion(p, plan) == 1.0f);
      CHECK(packCount(p, Genus::Magnarok, Arena::GRADE_RAW) == 0);
      int filled = 0;
      for (int n = 0; n < Arena::suitNodeCount(); n++) {
        filled += p.nodeGenus[n] != Genus::None;
      }
      // Every build fits the suit's tier-3 limit (#127 breadth).
      CHECK(Arena::filledTier3(p.nodeGenus) <= Arena::suitTier3Cap());
      if (plan.deepTree == CpuBuilds::NO_TREE) {
        // Wide: every tree to tier 2, tier 3 as far as the limit allows,
        // and Hybrid Vigor, its engine.
        CHECK(p.ascendedGenus == Genus::None);
        CHECK(filled == 2 * Arena::TREE_COUNT + Arena::SUIT_TIER3_CAP);
        CHECK(p.hasTalent(Talent::HybridVigor));
        continue;
      }
      CHECK(p.ascendedGenus == plan.deepGenus);
      CHECK(filled == 4 + 3 + 2 * (Arena::TREE_COUNT - 2));
      for (int tier = 1; tier <= 4; tier++) {
        Talent want = plan.talents[tier - 1];
        if (!Arena::nodeOpenTo(static_cast<int>(want),
                               Arena::suitArchetype(p.characterId))) {
          want = plan.fallback;
        }
        CHECK(want == Talent::Count || p.hasTalent(want));
      }
      if (plan.shallowPick != Talent::Count &&
          Arena::nodeOpenTo(static_cast<int>(plan.shallowPick),
                            Arena::suitArchetype(p.characterId))) {
        CHECK(p.hasTalent(plan.shallowPick));
      }
    }
  }
}

}  // namespace

int main() {
  testPresetEndState();
  testTable();
  testChoice();
  testFullBuild();
  testTierCapAndReserve();
  testCoreWait();
  testChimera();
  testEveryBuildFinishes();
  testSignatures();
  std::cout << "CpuBuilds: all tests passed\n";
  return 0;
}
