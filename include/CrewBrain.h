#pragma once

// The CPU crew's shared brain (playtest: allies follow in single file, are
// not tank-led, rotate badly and stand anywhere in a pack fight).
//
// One per match. Each tick, before the pilots run:
//
//   1. CrewNav (Recast/Detour) puts every hero's crowd agent where it is.
//   2. The coordinator behaviour tree (assets/ai/crew/crew.xml, on
//      BehaviorTree.CPP) picks the crew's objective and mode, and hands each
//      CPU an order:
//        Travel  formation slots around the anchor: the tank, a human
//                player included; with no tank, the human;
//        Pull    a CPU tank walks to the pack it chose and opens; the rest
//                hold behind it and do not touch the pack;
//        Work    an objective: the tank pulls its guards first; then one
//                CPU works it (repairs, digs, captures) while the tank
//                stands guard and the rest cover it;
//        Fight   the pack is on someone: everyone takes a spot around it
//                (tank on the far side, so the pack faces away from the crew;
//                melee behind the pack; ranged fanned out behind at range;
//                the healer between, within reach of the tank).
//   3. Each pilot (CrewPilot) turns its order into a spot, scored around the
//      ideal one (walkable, out of enemies' front arcs, not on an ally),
//      walks there through the crowd, and presses its rotation: its own
//      behaviour tree (assets/ai/crew/<Name>.xml) if it has one.
//
// Special duties (revive, back to the ship, block a Behemoth, free a
// prisoner) stay with CrewPilot's own rules and only borrow the crowd.

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "CrewNav.h"
#include "Enemy.h"
#include "NetworkProtocol.h"
#include "Objective.h"
#include "Player.h"

namespace BT {
class BehaviorTreeFactory;
class Tree;
class Blackboard;
} // namespace BT

class CollisionSystem;
class ObjectiveSystem;
struct GrootHandle;

namespace Crew {

enum class Mode : uint8_t { Idle, Travel, Pull, Work, Fight };
const char *modeName(Mode mode);

// The keys a CPU sends to press `buttons` this tick. A key still held is
// let up first (a press is an edge). And on a twelve-slot kit the server
// counts Shift held on either of the last two ticks into a new press
// (AbilitySystem::updateAbilityInput), so a plain key straight after a
// Shift chord would fire its Shift ability: Zephyr's Thunderbolt after a
// Pressure Drop came out as Stolen Breath. Shift is let up first.
uint8_t pressKeys(const Player &me, uint8_t buttons);

enum class Post : uint8_t { Tank, Melee, Ranged, Healer };

struct Order {
  bool valid = false; // false: the pilot's own rules decide
  float x = 0.0f, y = 0.0f;
  bool hold = false;     // do not open on an unengaged pack
  uint32_t pullId = 0;   // the tank: open on this enemy
  uint32_t workId = 0;   // the worker: this objective (stand at x, y)
  bool interact = false; // the worker is in reach: press interact now
};

// What the debug views draw for one CPU.
struct Trace {
  float spotX = 0.0f, spotY = 0.0f;
  bool hasSpot = false;
  const char *why = "";
  std::string lastCast;
  int lastSlot = -1;  // the slot lastCast pressed
};

} // namespace Crew

class AbilitySystem;
class EffectManager;

class CrewBrain {
public:
  using Players = std::unordered_map<uint32_t, Player>;
  using Enemies = std::unordered_map<uint32_t, Enemy>;

  // `treeDir`: where crew.xml and the heroes' trees are.
  CrewBrain(const CollisionSystem *collision, float worldW, float worldH,
            const std::string &treeDir = "assets/ai/crew");
  ~CrewBrain();
  CrewBrain(const CrewBrain &) = delete;
  CrewBrain &operator=(const CrewBrain &) = delete;

  // Who the brain drives. Default: isCpuPlayer.
  void setCpuCheck(std::function<bool(uint32_t)> check) {
    isCpu = std::move(check);
  }
  bool drives(uint32_t id) const { return isCpu(id); }
  // An instance run (MatchDirector::instanceMode): the crew walks the
  // planned route, pull by pull, instead of roaming around the ship.
  void setInstance(bool value) { instance = value; }
  // The match's objectives (only the landed site's are in play). Not owned;
  // null: the crew ignores objectives.
  void setObjectives(const ObjectiveSystem *value) { objectiveSystem = value; }
  // The heroes' effects, read only (Isaac's pilot sees what Mending can
  // cleanse, as a player sees the debuff icons). Not owned; null: none.
  const EffectManager *effectsSeen() const { return effects; }
  void setEffects(const EffectManager *value) { effects = value; }
  // The combat system, read only: the enemies' ground zones the crew steps
  // out of, as a player sees the pools on the floor. Null: none.
  void setCombat(const AbilitySystem *value) { combat = value; }
  uint32_t objectiveId() const { return objective; }
  uint32_t workerId() const { return worker; }
  // Live view in Groot2: each tree publishes on its own port from 1667 up.
  // Built in by default on desktop (GAMBIT_WITH_GROOT), never in WASM; runs
  // when the GAMBIT_GROOT environment variable is set.
  void enableGroot();

  // Once per tick, before any pilot drives.
  void update(const Players &players, const Enemies &enemies,
              const MatchStatePacket &match, float dtMs);

  Crew::Mode mode() const { return crewMode; }
  uint32_t anchorId() const { return anchor; }
  uint32_t tankId() const { return tank; }
  const Crew::Order &orderFor(uint32_t id) const;
  Crew::Post postOf(const Player &player) const;

  // Where `me` should stand to fight `target` from `range` (Fight mode),
  // scored around the ideal post. False outside a fight.
  bool fightSpot(const Player &me, const Enemy &target, float range,
                 const Players &players, const Enemies &enemies, float &x,
                 float &y);
  // Out of harm's way: if `me` stands where an enemy's telegraphed
  // mechanic will land (seen for a reaction's time, and with time to get
  // clear) or in an enemy's ground zone, the nearest safe spot to walk to
  // instead of the fight spot. A cast under way is finished first when
  // there is time to finish it and still get clear; otherwise walking
  // cancels it. Basic swings are not dodged: taking them is the tank's
  // job. False: nothing to step out of. x, y come in as the hero's goal
  // (it is not walked back to through a telegraph) and go out as the spot.
  bool dodge(const Player &me, const Enemies &enemies, float &x, float &y);
  // The nearest enemy shot in flight within `range` of `me` and closing in.
  bool shotComing(const Player &me, float range, float &x, float &y) const;
  // Stepping out of something this tick (no new casts: one would root).
  bool dodging(uint32_t id) const;
  // While dodging, drops a new press of a button with a cast time from
  // `input` (for pilots without a tree; the trees' Cast node does this).
  void holdCasts(const Player &me, ClientInputPacket &input) const;
  static constexpr float DODGE_REACTION_MS = 300.0f;
  // Walk this far at most to get clear (beyond it, take the hit).
  static constexpr float DODGE_MAX_STEP = 240.0f;
  // Bosses: no two heroes within this bearing of each other from the boss
  // (Rivet Spray's cones are 22 degrees wide).
  static constexpr float BOSS_SPREAD_DEG = 30.0f;
  // Walk toward (x, y) through the crowd; stand still when `go` is false.
  // Writes moveX / moveY.
  // `direct`: straight at it, not through the crowd (a dodge: the crowd
  // would have it wait its turn in the blast).
  void steer(const Player &me, bool go, float x, float y,
             ClientInputPacket &input, bool direct = false);
  // The hero's rotation tree, if it has one: writes buttons and aim. False
  // when the hero has no tree (the pilot's built-in rotation stays).
  bool rotate(const Player &me, const Players &players, const Enemies &enemies,
              const Enemy *target, ClientInputPacket &input);
  bool hasTree(uint32_t characterId) const;

  CrewNav &navigation() { return nav; }
  const std::unordered_map<uint32_t, Crew::Trace> &traces() const {
    return trace;
  }
  // A pilot with its own code instead of a tree (WadePilot) names the rule
  // behind a press, as the trees' Cast node does: the sim logs it.
  void notePress(uint32_t playerId, const std::string &rule, int slot) {
    trace[playerId].lastCast = rule;
    trace[playerId].lastSlot = slot;
  }
  float fightAxisX() const { return axisX; }
  float fightAxisY() const { return axisY; }
  float packX() const { return packCx; }
  // Where Isaac plants the lantern in a fight (false out of one).
  bool lanternSpot(float &x, float &y) const;
  static constexpr float LANTERN_BACK = 330.0f;  // behind the pack's centre
  float packY() const { return packCy; }

  // A CPU's tree, blackboard and aim points (the Cast node reads it).
  struct Hero;

private:
  struct World; // what the coordinator nodes read this tick

  void registerNodes();
  Hero *heroFor(const Player &me);
  // Coordinator steps (the nodes of crew.xml).
  bool chooseAnchor();
  void chooseObjective();
  bool hasObjective() const { return objective != 0; }
  bool objectiveGuarded();
  void assignWork();
  // The worker's order for the current objective (stand on it; interact
  // once in reach). False if there is no worker.
  bool orderWorker();
  const Objective *currentObjective() const;
  bool packEngaged();
  bool tankIsCpu() const;
  bool choosePull();
  void assignFight();
  void assignPull();
  void assignTravel();
  void slotAround(float ax, float ay, float hx, float hy, bool includeTank);
  float scoreSpot(const Player &me, Crew::Post post, float x, float y,
                  float idealX, float idealY, const Players &players,
                  const Enemies &enemies) const;

  CrewNav nav;
  const CollisionSystem *solid = nullptr;  // where the navmesh does not reach
  std::function<bool(uint32_t)> isCpu;
  std::string treeDir;
  std::unique_ptr<BT::BehaviorTreeFactory> factory;
  std::unique_ptr<BT::Tree> crewTree;
  std::unique_ptr<World> world;
  std::unordered_map<uint32_t, std::unique_ptr<Hero>> heroes;
  std::unordered_map<uint32_t, Crew::Order> orders;
  std::unordered_map<uint32_t, Crew::Trace> trace;
  std::vector<std::unique_ptr<GrootHandle>> groot;
  bool grootOn = false;
  unsigned nextGrootPort = 1667;

  const ObjectiveSystem *objectiveSystem = nullptr;
  const EffectManager *effects = nullptr;
  int debuffStacks(uint32_t playerId) const;
  const AbilitySystem *combat = nullptr;
  uint32_t objective = 0, worker = 0;
  float objectiveCheckMs = 0.0f;
  // Given up for a while (ms left): pulls the tank could not reach, and
  // objectives behind them.
  std::unordered_map<uint32_t, float> bannedEnemies, bannedObjectives;
  uint32_t watchPull = 0;
  float watchBest = 0.0f, watchMs = 0.0f;
  uint32_t human = 0; // the (first) human player, 0 if none

  Crew::Mode crewMode = Crew::Mode::Idle;
  uint32_t anchor = 0, tank = 0, pullId = 0;
  float headingX = 1.0f, headingY = 0.0f;
  // The fight's axis, fixed when the fight starts: from the crew toward the
  // pack. The tank holds the pack's far side along it.
  float axisX = 1.0f, axisY = 0.0f;
  float packCx = 0.0f, packCy = 0.0f;
  bool fightStarted = false;
  // An instance (setInstance): the navmesh is baked around
  // the crew and the pull it is heading for, not around the ship; moved
  // only when the pull changes or the crew nears the baked area's edge.
  bool instance = false;
  float routeFocusX = 0.0f, routeFocusY = 0.0f, routeFocusR = 0.0f;
  uint32_t routeFocusPull = 0;
  void focusOnRoute(const Players &players, const Enemies &enemies);
};
