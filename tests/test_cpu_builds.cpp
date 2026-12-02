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
      CHECK(p.hasTalent(plan.talents[tier - 1]));
    }
  }
}

}  // namespace

int main() {
  testTable();
  testChoice();
  testFullBuild();
  testTierCapAndReserve();
  testCoreWait();
  testChimera();
  testEveryBuildFinishes();
  std::cout << "CpuBuilds: all tests passed\n";
  return 0;
}
