#include "CrewBrain.h"

#include <behaviortree_cpp/bt_factory.h>
#ifdef GAMBIT_WITH_GROOT
#include <behaviortree_cpp/loggers/groot2_publisher.h>
#endif

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "Ground.h"
#include "Logger.h"
#include "MovementInput.h"
#include "ObjectiveSystem.h"

struct GrootHandle {
#ifdef GAMBIT_WITH_GROOT
  std::unique_ptr<BT::Groot2Publisher> publisher;
#endif
};

namespace {

float dist(float x0, float y0, float x1, float y1) {
  return std::hypot(x1 - x0, y1 - y0);
}

// In the light of a lantern at (x, y), as the server judges it.
bool lit(float x, float y, float bodyX, float bodyY, float body) {
  return Ground::inCircle(x, y, Arena::Tuning::ISAAC_LANTERN_RADIUS, bodyX,
                          bodyY, body);
}

bool hostile(const Enemy &enemy) {
  if (enemy.type == Arena::EnemyKind::VenoxaridDiver &&
      enemy.dive != Enemy::Dive::Latched) {
    return false;
  }
  if (enemy.isPrisoner())
    return false;
  // The Slag Colossus while its conduits stand: hitting it does nothing.
  if (enemy.bound || enemy.egg)
    return false;
  return enemy.state != EnemyState::Dead && !Arena::isCivilian(enemy.type);
}

bool crewHero(const Player &p) { return p.characterId != 0 && p.isAlive(); }

// The instance boss the crew is fighting (pulled, alive), or null.
const Enemy *activeBoss(const std::unordered_map<uint32_t, Enemy> &enemies) {
  for (const auto &[id, e] : enemies) {
    if (e.isBoss() && e.state != EnemyState::Dead && !e.campGuard)
      return &e;
  }
  return nullptr;
}
// How far the tank walks to pick up adds that are on someone else.
constexpr float TANK_PICKUP_RANGE = 1000.0f;
// An enemy this close and on a hero is chasing them.
constexpr float CHASE_RANGE = 350.0f;

} // namespace

uint8_t Crew::pressKeys(const Player &me, uint8_t buttons) {
  if ((me.buttons & buttons) == buttons)
    return 0;
  constexpr uint8_t SHIFT = InputButtons::Mobility;
  const Arena::KitInfo *kit = Arena::kitInfo(me.characterId);
  if (kit && kit->twelveSlot && (buttons & SHIFT) == 0 &&
      ((me.buttons | me.prevButtons) & SHIFT) != 0) {
    return 0;
  }
  return buttons;
}

namespace {

// Buttons for a slot, per kit layout (the inverse of slotsFromButtons).
uint8_t buttonsForSlot(const Arena::KitInfo &kit, int slot) {
  using namespace InputButtons;
  constexpr uint8_t SHIFT = Mobility;
  if (!kit.twelveSlot) {
    switch (slot) {
    case 0:
      return Primary;
    case 1:
      return Secondary;
    case 2:
      return Special;
    case 3:
      return Mobility;
    case 4:
      return Core;
    case 9:
      return Flash;
    default:
      return 0;
    }
  }
  switch (slot) {
  case 0:
    return Primary;
  case 1:
    return Special;
  case 2:
    return Secondary;
  case 3:
    return Core;
  case 5:
    return SHIFT | Special;
  case 6:
    return SHIFT | Secondary;
  case 7:
    return SHIFT | Core;
  case 8:
    return Ultimate;
  case 10:
    return Flash;
  case 11:
    return CoreF;
  case 12:
    return SHIFT | Ultimate;
  case 13:
    return SHIFT | Flash;
  case 14:
    return SHIFT | CoreF;
  default:
    return 0;
  }
}

bool slotReady(const Player &player, int slot) {
  const Arena::KitInfo *kit = Arena::kitInfo(player.characterId);
  const Arena::AbilityInfo *info =
      kit ? Arena::slotAbility(*kit, slot) : nullptr;
  // As the server judges a press (AbilitySystem): the action lock holds
  // every button, on the GCD or off it. A rule that presses into the lock
  // is refused and blocks every rule below it.
  return info && player.cooldownMs[slot] <= 0.0f &&
         player.actionLockMs <= 0.0f && (!info->onGcd || player.gcdMs <= 0.0f);
}

} // namespace

const char *Crew::modeName(Mode mode) {
  switch (mode) {
  case Mode::Idle:
    return "idle";
  case Mode::Travel:
    return "travel";
  case Mode::Pull:
    return "pull";
  case Mode::Work:
    return "work";
  case Mode::Fight:
    return "fight";
  }
  return "?";
}

// A CPU's rotation tree and what its nodes read and write this tick.
struct CrewBrain::Hero {
  uint32_t characterId = 0;
  BT::Blackboard::Ptr bb;
  std::unique_ptr<BT::Tree> tree;
  const Player *me = nullptr;
  ClientInputPacket *input = nullptr;
  std::unordered_map<std::string, std::pair<float, float>> aims;
  // The crewmate an aim point names, for ally-targeted abilities: a player
  // hovers their body or crew frame (ClientInputPacket::hoverAllyId).
  std::unordered_map<std::string, uint32_t> aimAlly;
  std::string lastAim;  // the aim of lastCast
  std::string lastCast;
  int lastCastSlot = -1;
  // Isaac: each ally's recent damage taken (health a second, smoothed over
  // ~2 s) for time to death, and who a save just went to (no doubling up).
  std::unordered_map<uint32_t, float> lastHp, dps, savedMs, cleansedMs, hallowedMs;
  uint32_t dangerId = 0;
  // Steering.
  bool arrived = false;
  float spotX = 0.0f, spotY = 0.0f;
  bool hasSpot = false;
  int spotTicks = 0;
  // Stepping out of a telegraph or a ground zone (CrewBrain::dodge).
  bool dodging = false;
  bool hasDodge = false;
  float dodgeX = 0.0f, dodgeY = 0.0f;
  // Walking to a dodge spot and not moving (a body in the way: the dodge
  // reads walls, not enemies): that way is barred for a second.
  float lastX = 0.0f, lastY = 0.0f;
  int stuckTicks = 0;
  int barredTicks = 0;
  float barredX = 0.0f, barredY = 0.0f;
};

struct CrewBrain::World {
  const Players *players = nullptr;
  const Enemies *enemies = nullptr;
  const MatchStatePacket *match = nullptr;
  float dtMs = 0.0f;
};

namespace {

// <Cast slot="7" aim="target"/>: press the slot's keys (once: a key still
// held from last tick is let up first) aimed at a named point.
class CastNode : public BT::SyncActionNode {
public:
  CastNode(const std::string &name, const BT::NodeConfig &config)
      : BT::SyncActionNode(name, config) {}
  static BT::PortsList providedPorts() {
    return {BT::InputPort<int>("slot"),
            BT::InputPort<std::string>("aim", "target",
                                       "a named aim point (see the sensors)")};
  }
  BT::NodeStatus tick() override {
    auto *hero = config().blackboard->get<CrewBrain::Hero *>("hero");
    const int slot = getInput<int>("slot").value();
    const std::string aim = getInput<std::string>("aim").value();
    const Arena::KitInfo *kit = Arena::kitInfo(hero->me->characterId);
    assert(kit);
    const uint8_t buttons = buttonsForSlot(*kit, slot);
    assert(buttons != 0 && "Cast: no key for that slot on this kit");
    auto point = hero->aims.find(aim);
    if (point == hero->aims.end()) {
      throw BT::RuntimeError("Cast: unknown aim point '" + aim + "'");
    }
    // Stepping out of a telegraph: a cast would root the hero in it. The
    // rules below this one may still press an instant button.
    if (hero->dodging) {
      const Arena::AbilityInfo *info = Arena::slotAbility(*kit, slot);
      if (info && info->castMs > 0.0f) return BT::NodeStatus::FAILURE;
    }
    hero->input->aimX = point->second.first;
    hero->input->aimY = point->second.second;
    auto ally = hero->aimAlly.find(aim);
    hero->input->hoverAllyId = ally == hero->aimAlly.end() ? 0 : ally->second;
    hero->input->buttons =
        (hero->me->buttons & buttons) == buttons ? 0 : buttons;
    hero->lastCast = name();
    hero->lastCastSlot = slot;
    hero->lastAim = aim;
    return BT::NodeStatus::SUCCESS;
  }
};

} // namespace

CrewBrain::CrewBrain(const CollisionSystem *collision, float worldW,
                     float worldH, const std::string &treeDir)
    : nav(collision, worldW, worldH),
      solid(collision),
      isCpu(isCpuPlayer),
      treeDir(treeDir),
      factory(std::make_unique<BT::BehaviorTreeFactory>()),
      world(std::make_unique<World>()) {
  registerNodes();
  namespace fs = std::filesystem;
  if (!fs::is_directory(treeDir)) {
    Logger::error("CrewBrain: no tree directory " + treeDir);
    std::abort();
  }
  for (const auto &entry : fs::directory_iterator(treeDir)) {
    if (entry.path().extension() == ".xml") {
      factory->registerBehaviorTreeFromFile(entry.path().string());
    }
  }
  crewTree = std::make_unique<BT::Tree>(factory->createTree("Crew"));
  if (std::getenv("GAMBIT_GROOT"))
    enableGroot();
}

CrewBrain::~CrewBrain() = default;

void CrewBrain::enableGroot() {
#ifndef GAMBIT_WITH_GROOT
  Logger::info("CrewBrain: Groot2 not built in (configure with "
               "-DGAMBIT_WITH_GROOT=ON)");
#else
  if (grootOn)
    return;
  grootOn = true;
  auto handle = std::make_unique<GrootHandle>();
  handle->publisher =
      std::make_unique<BT::Groot2Publisher>(*crewTree, nextGrootPort);
  Logger::info("CrewBrain: Groot2 crew tree on port " +
               std::to_string(nextGrootPort));
  nextGrootPort += 2;
  groot.push_back(std::move(handle));
#endif
}

void CrewBrain::registerNodes() {
  factory->registerNodeType<CastNode>("Cast");
  factory->registerSimpleCondition("ChooseAnchor", [this](BT::TreeNode &) {
    return chooseAnchor() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
  });
  factory->registerSimpleCondition("PackEngaged", [this](BT::TreeNode &) {
    return packEngaged() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
  });
  factory->registerSimpleCondition("TankIsCpu", [this](BT::TreeNode &) {
    return tankIsCpu() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
  });
  factory->registerSimpleCondition("ChoosePull", [this](BT::TreeNode &) {
    return choosePull() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
  });
  factory->registerSimpleAction("AssignFight", [this](BT::TreeNode &) {
    assignFight();
    return BT::NodeStatus::SUCCESS;
  });
  factory->registerSimpleAction("AssignPull", [this](BT::TreeNode &) {
    assignPull();
    return BT::NodeStatus::SUCCESS;
  });
  factory->registerSimpleAction("AssignTravel", [this](BT::TreeNode &) {
    assignTravel();
    return BT::NodeStatus::SUCCESS;
  });
  factory->registerSimpleAction("ChooseObjective", [this](BT::TreeNode &) {
    chooseObjective();
    return BT::NodeStatus::SUCCESS;
  });
  factory->registerSimpleCondition("HasObjective", [this](BT::TreeNode &) {
    return hasObjective() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
  });
  factory->registerSimpleCondition("ObjectiveGuarded", [this](BT::TreeNode &) {
    return objectiveGuarded() ? BT::NodeStatus::SUCCESS
                              : BT::NodeStatus::FAILURE;
  });
  factory->registerSimpleAction("AssignWork", [this](BT::TreeNode &) {
    assignWork();
    return BT::NodeStatus::SUCCESS;
  });
}

bool CrewBrain::hasTree(uint32_t characterId) const {
  const Arena::KitInfo *kit = Arena::kitInfo(characterId);
  if (!kit)
    return false;
  const auto names = factory->registeredBehaviorTrees();
  return std::find(names.begin(), names.end(), kit->name) != names.end();
}

CrewBrain::Hero *CrewBrain::heroFor(const Player &me) {
  auto &slot = heroes[me.id];
  if (slot && slot->characterId == me.characterId)
    return slot.get();
  slot = std::make_unique<Hero>();
  slot->characterId = me.characterId;
  return slot.get();
}

// Cleansable debuff stacks on a crewmate (Wound, Poison and the like),
// what Mending would take off.
int CrewBrain::debuffStacks(uint32_t playerId) const {
  if (!effects)
    return 0;
  int stacks = 0;
  for (const EffectInstance &ef : effects->getPlayerEffects(playerId).effects) {
    const EffectDefinition &def = EffectRegistry::get(ef.type);
    if (def.category != EffectCategory::Debuff || !def.hasOpposite ||
        EffectRegistry::getCategory(def.oppositeEffect) == EffectCategory::Debuff)
      continue;
    stacks += std::max(1, static_cast<int>(ef.stacks));
  }
  return stacks;
}

Crew::Post CrewBrain::postOf(const Player &player) const {
  const Arena::KitInfo *kit = Arena::kitInfo(player.characterId);
  if (!kit)
    return Crew::Post::Melee;
  switch (Arena::combatArchetype(*kit, player.resource)) {
  case Arena::Archetype::Defender:
    return Crew::Post::Tank;
  case Arena::Archetype::Winger:
    return Crew::Post::Healer;
  default:
    break;
  }
  const float range =
      Arena::hasAutoAttack(player.characterId)
          ? Arena::attackRange(player.characterId, player.resource)
          : 150.0f;
  return range >= 150.0f ? Crew::Post::Ranged : Crew::Post::Melee;
}

const Crew::Order &CrewBrain::orderFor(uint32_t id) const {
  static const Crew::Order none;
  auto it = orders.find(id);
  return it == orders.end() ? none : it->second;
}

// ---------------------------------------------------------------------------
// The tick
// ---------------------------------------------------------------------------

void CrewBrain::update(const Players &players, const Enemies &enemies,
                       const MatchStatePacket &match, float dtMs) {
  world->players = &players;
  world->enemies = &enemies;
  world->match = &match;
  world->dtMs = dtMs;

  // The crew roams the zone around the ship: bake that, with room to spare.
  // In an instance it walks a route: bake around it and its next pull.
  if (instance) {
    focusOnRoute(players, enemies);
  } else if (match.zoneRadius > 0.0f) {
    nav.setFocus(match.shipX, match.shipY,
                 std::max(match.zoneRadius, 2000.0f) + 600.0f);
  }
  nav.refresh(dtMs);
  std::vector<uint32_t> alive;
  for (const auto &[id, p] : players) {
    if (!crewHero(p))
      continue;
    alive.push_back(id);
    nav.syncAgent(id, p.x, p.y, p.vx, p.vy, p.moveSpeed * p.speedMult);
  }
  nav.dropAgentsExcept(alive);
  nav.update(dtMs);

  orders.clear();
  const auto phase = static_cast<Arena::MatchPhase>(match.phase);
  const bool combat = phase == Arena::MatchPhase::Round ||
                      phase == Arena::MatchPhase::BossFight;
  crewMode = Crew::Mode::Idle;
  if (!combat) {
    fightStarted = false;
    pullId = 0;
    objective = worker = 0;
    return;
  }
  for (auto *bans : {&bannedEnemies, &bannedObjectives}) {
    for (auto it = bans->begin(); it != bans->end();) {
      it->second -= dtMs;
      it = it->second <= 0.0f ? bans->erase(it) : std::next(it);
    }
  }
  crewTree->tickExactlyOnce();
  if (std::getenv("GAMBIT_CREW_TRACE")) {
    static float traceMs = 0.0f;
    traceMs += dtMs;
    if (traceMs >= 500.0f) {
      traceMs = 0.0f;
      auto t = players.find(tank);
      if (t != players.end()) {
        Hero *th = heroFor(t->second);
        std::fprintf(stderr,
                     "[crew] mode %d pull %u tank (%.0f,%.0f) spot %d "
                     "(%.0f,%.0f) pack (%.0f,%.0f) cast %d v (%.0f,%.0f)\n",
                     static_cast<int>(crewMode), pullId, t->second.x,
                     t->second.y, th->hasSpot, th->spotX, th->spotY, packCx,
                     packCy, t->second.castSlot, t->second.vx, t->second.vy);
      }
      for (const auto &[id, e] : enemies) {
        if (!hostile(e) || e.targetPlayerId == 0 || e.targetPlayerId == tank)
          continue;
        std::fprintf(stderr,
                     "[crew]   enemy %u on %u, %.0f from tank, threat %.0f "
                     "top %.0f\n",
                     id, e.targetPlayerId,
                     t != players.end() ? dist(t->second.x, t->second.y, e.x, e.y)
                                        : -1.0f,
                     e.threatOf(tank), e.topThreat());
      }
    }
  }
}

bool CrewBrain::chooseAnchor() {
  const Players &players = *world->players;
  anchor = tank = 0;
  uint32_t firstCpu = 0;
  for (const auto &[id, p] : players) {
    if (!crewHero(p))
      continue;
    if (postOf(p) == Crew::Post::Tank && (tank == 0 || id < tank))
      tank = id;
    if (!isCpu(id) && (anchor == 0 || id < anchor))
      anchor = id;
    if (isCpu(id) && (firstCpu == 0 || id < firstCpu))
      firstCpu = id;
  }
  // The tank leads the crew, a human player included (decided by a human,
  // DECISIONS.md 2026-12-06); with no tank, the human; with neither, the
  // first CPU.
  human = anchor;
  if (tank != 0)
    anchor = tank;
  else if (anchor == 0)
    anchor = firstCpu;
  if (anchor == 0)
    return false;
  const Player &a = players.at(anchor);
  const float speed = std::hypot(a.vx, a.vy);
  if (speed > 30.0f) {
    // Smoothed, so a jink does not swing the whole formation.
    headingX = headingX * 0.85f + (a.vx / speed) * 0.15f;
    headingY = headingY * 0.85f + (a.vy / speed) * 0.15f;
    const float h = std::max(0.001f, std::hypot(headingX, headingY));
    headingX /= h;
    headingY /= h;
  }
  crewMode = Crew::Mode::Travel;
  return true;
}

bool CrewBrain::packEngaged() {
  const Players &players = *world->players;
  const Enemies &enemies = *world->enemies;
  float crewX = 0.0f, crewY = 0.0f;
  int crewN = 0;
  for (const auto &[id, p] : players) {
    if (!crewHero(p))
      continue;
    crewX += p.x;
    crewY += p.y;
    crewN++;
  }
  if (crewN == 0)
    return false;
  crewX /= crewN;
  crewY /= crewN;
  std::vector<const Enemy *> engaged;
  for (const auto &[id, e] : enemies) {
    if (!hostile(e))
      continue;
    auto victim = players.find(e.targetPlayerId);
    const bool onCrew = victim != players.end() && crewHero(victim->second);
    const bool boss = id == world->match->bossId;
    // The ship under attack comes first, wherever the crew is.
    const bool raid = e.targetShip && dist(e.x, e.y, world->match->shipX,
                                           world->match->shipY) < 900.0f;
    // Anything on one of the crew is the crew's fight, measured from the
    // one it is on: a caster poisoning a straggler from range kept the
    // rest walking away while she died (seed 7, pull 3).
    const bool onStraggler =
        onCrew && dist(victim->second.x, victim->second.y, e.x, e.y) < 900.0f;
    if (raid || onStraggler ||
        ((onCrew || boss) && dist(crewX, crewY, e.x, e.y) < 900.0f)) {
      engaged.push_back(&e);
    }
  }
  if (engaged.empty()) {
    fightStarted = false;
    return false;
  }
  // The pack: what is engaged, plus whatever stands with it.
  float sx = 0.0f, sy = 0.0f;
  int n = 0;
  for (const auto &[id, e] : enemies) {
    if (!hostile(e))
      continue;
    bool inPack = false;
    for (const Enemy *g : engaged) {
      if (dist(g->x, g->y, e.x, e.y) < 260.0f) {
        inPack = true;
        break;
      }
    }
    if (!inPack)
      continue;
    sx += e.x;
    sy += e.y;
    n++;
  }
  packCx = sx / n;
  packCy = sy / n;
  if (!fightStarted) {
    // From the crew (without the tank, who may already be in it) to the
    // pack: the tank holds the far side, the rest stay on this one.
    float ox = 0.0f, oy = 0.0f;
    int on = 0;
    for (const auto &[id, p] : players) {
      if (!crewHero(p) || id == tank)
        continue;
      ox += p.x;
      oy += p.y;
      on++;
    }
    if (on == 0) {
      ox = crewX;
      oy = crewY;
    } else {
      ox /= on;
      oy /= on;
    }
    float ax = packCx - ox, ay = packCy - oy;
    float len = std::hypot(ax, ay);
    if (len < 1.0f) {
      ax = headingX;
      ay = headingY;
      len = 1.0f;
    }
    axisX = ax / len;
    axisY = ay / len;
    fightStarted = true;
  }
  crewMode = Crew::Mode::Fight;
  pullId = 0;
  return true;
}

bool CrewBrain::tankIsCpu() const { return tank != 0 && isCpu(tank); }

void CrewBrain::focusOnRoute(const Players &players, const Enemies &enemies) {
  const Player *lead = nullptr;
  for (uint32_t id : {anchor, tank}) {
    auto it = players.find(id);
    if (id != 0 && it != players.end() && crewHero(it->second)) {
      lead = &it->second;
      break;
    }
  }
  if (!lead) {
    for (const auto &[id, p] : players) {
      if (crewHero(p)) {
        lead = &p;
        break;
      }
    }
  }
  if (!lead)
    return;
  float tx = lead->x, ty = lead->y;
  auto it = enemies.find(pullId);
  if (pullId != 0 && it != enemies.end() && hostile(it->second)) {
    tx = it->second.x;
    ty = it->second.y;
  }
  const float d = dist(lead->x, lead->y, tx, ty);
  const bool inside =
      routeFocusR > 0.0f &&
      dist(lead->x, lead->y, routeFocusX, routeFocusY) < routeFocusR - 900.0f &&
      dist(tx, ty, routeFocusX, routeFocusY) < routeFocusR - 400.0f;
  if (inside && routeFocusPull == pullId)
    return;
  routeFocusPull = pullId;
  routeFocusX = (lead->x + tx) * 0.5f;
  routeFocusY = (lead->y + ty) * 0.5f;
  routeFocusR = d * 0.5f + 2000.0f;
  nav.setFocus(routeFocusX, routeFocusY, routeFocusR);
}

bool CrewBrain::choosePull() {
  const Players &players = *world->players;
  const Enemies &enemies = *world->enemies;
  const Player &ref = players.at(anchor);
  if (instance) {
    // An instance: the planned route, pull by pull (INSTANCE_0_PACKS.md).
    // The next pull is the lowest-numbered one with anything standing,
    // wherever it is; the tank opens on its nearest mob, a waiting camp
    // first. Skippable packs (pull 0) are fought only when they come.
    int next = 0;
    for (const auto &[id, e] : enemies) {
      if (e.mob == Arena::InstanceMob::None || e.pull <= 0 || !hostile(e))
        continue;
      if (next == 0 || e.pull < next)
        next = e.pull;
    }
    const Enemy *best = nullptr;
    float bestScore = -1e9f;
    for (const auto &[id, e] : enemies) {
      if (e.pull != next || next == 0 || !hostile(e) ||
          e.mob == Arena::InstanceMob::None || bannedEnemies.count(id))
        continue;
      float score = -dist(ref.x, ref.y, e.x, e.y);
      if (e.campGuard)
        score += 150.0f;
      if (id == pullId)
        score += 200.0f;
      if (score > bestScore) {
        bestScore = score;
        best = &e;
      }
    }
    pullId = best ? best->id : 0;
    if (pullId)
      crewMode = Crew::Mode::Pull;
    return pullId != 0;
  }
  // The CPU tank leads (it is the anchor): the nearest real pack within
  // reach of it, wherever the human is.
  const float radius = 1400.0f;
  const Enemy *best = nullptr;
  float bestScore = -1e9f;
  for (const auto &[id, e] : enemies) {
    if (!hostile(e) || e.targetShip || bannedEnemies.count(id))
      continue;
    const float d = dist(ref.x, ref.y, e.x, e.y);
    if (d > radius)
      continue;
    float score = -d;
    // A real pack over a straggler; a waiting camp is what gets pulled.
    int with = 0;
    for (const auto &[oid, o] : enemies) {
      if (oid != id && hostile(o) && dist(e.x, e.y, o.x, o.y) < 260.0f)
        with++;
    }
    score += 60.0f * std::min(with, 6);
    if (e.campGuard)
      score += 150.0f;
    if (id == pullId)
      score += 200.0f; // keep the one already chosen
    if (score > bestScore) {
      bestScore = score;
      best = &e;
    }
  }
  pullId = best ? best->id : 0;
  if (pullId)
    crewMode = Crew::Mode::Pull;
  return pullId != 0;
}

void CrewBrain::slotAround(float ax, float ay, float hx, float hy,
                           bool includeTank) {
  const Players &players = *world->players;
  const float px = -hy, py = hx;
  int melee = 0, ranged = 0, healers = 0;
  std::vector<uint32_t> ids;
  for (const auto &[id, p] : players) {
    if (crewHero(p) && isCpu(id) && id != anchor)
      ids.push_back(id);
  }
  std::sort(ids.begin(), ids.end()); // stable sides from tick to tick
  for (uint32_t id : ids) {
    const Player &p = players.at(id);
    float fwd = 0.0f, side = 0.0f;
    switch (postOf(p)) {
    case Crew::Post::Tank:
      if (!includeTank)
        continue;
      fwd = 120.0f;
      break;
    case Crew::Post::Melee:
      fwd = -30.0f;
      side = (melee++ % 2 == 0 ? 1.0f : -1.0f) * 95.0f;
      break;
    case Crew::Post::Ranged:
      fwd = -110.0f;
      side = (ranged++ % 2 == 0 ? -1.0f : 1.0f) * 80.0f;
      break;
    case Crew::Post::Healer:
      fwd = -175.0f;
      side = (healers++ % 2 == 0 ? 0.0f : 70.0f);
      break;
    }
    Crew::Order &o = orders[id];
    o.valid = true;
    o.hold = tank != 0 && id != tank;
    float x = ax + hx * fwd + px * side;
    float y = ay + hy * fwd + py * side;
    float sx, sy;
    if (nav.snap(x, y, 120.0f, sx, sy)) {
      x = sx;
      y = sy;
    }
    o.x = x;
    o.y = y;
  }
}

void CrewBrain::assignTravel() {
  const Player &a = world->players->at(anchor);
  slotAround(a.x, a.y, headingX, headingY, anchor != tank);
}

void CrewBrain::assignPull() {
  // A pull that gets the tank no closer for 4 s (across a cliff, off the
  // navmesh): give it up, and its objective, for 30 s.
  {
    const Enemy &e = world->enemies->at(pullId);
    const Player &t = world->players->at(tank);
    const float d = dist(t.x, t.y, e.x, e.y);
    if (pullId != watchPull) {
      watchPull = pullId;
      watchBest = d;
      watchMs = 0.0f;
    } else if (d < watchBest - 40.0f) {
      watchBest = d;
      watchMs = 0.0f;
    } else if ((watchMs += world->dtMs) > 4000.0f) {
      bannedEnemies[pullId] = 30000.0f;
      if (objective != 0)
        bannedObjectives[objective] = 30000.0f;
      objective = worker = 0;
      watchPull = pullId = 0;
      crewMode = Crew::Mode::Travel;
      assignTravel();
      return;
    }
  }
  const Players &players = *world->players;
  const Enemy &target = world->enemies->at(pullId);
  const Player &t = players.at(tank);
  float dx = target.x - t.x, dy = target.y - t.y;
  const float len = std::max(1.0f, std::hypot(dx, dy));
  dx /= len;
  dy /= len;
  Crew::Order &o = orders[tank];
  o.valid = true;
  o.pullId = pullId;
  o.x = target.x;
  o.y = target.y;
  // The rest wait behind the tank, facing the pack, and leave it alone.
  slotAround(t.x - dx * 220.0f, t.y - dy * 220.0f, dx, dy, false);
  for (auto &[id, order] : orders) {
    if (id != tank)
      order.hold = true;
  }
  // The human, if there is one, is not ordered about; with none the tank
  // is the anchor and slotAround skipped it, which is right.
}

void CrewBrain::assignFight() {
  // Spots are worked out per pilot (fightSpot), around its own target.
  for (const auto &[id, p] : *world->players) {
    if (!crewHero(p) || !isCpu(id))
      continue;
    Crew::Order &o = orders[id];
    o.valid = true;
    o.x = packCx;
    o.y = packCy;
  }
  // A worker keeps at it through the fight (a turret's repair draws a pack:
  // that is the tank's to hold).
  orderWorker();
}

// ---------------------------------------------------------------------------
// Positioning
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Dodging
// ---------------------------------------------------------------------------

namespace {

// Something about to hurt whoever stands in it: a telegraphed mechanic
// (landsMs: its warning left) or an enemy's ground zone (landsMs 0: it
// already does).
struct Harm {
  bool cone = false, zone = false;
  // A straight band (Toxic Surge's lines): `radius` long, `halfWidth` to
  // each side, judged on the hero's centre as the game does.
  bool line = false;
  float halfWidth = 0.0f;
  float x = 0.0f, y = 0.0f, dirX = 1.0f, dirY = 0.0f;
  float radius = 0.0f, halfAngleDeg = 180.0f;
  float body = Arena::Tuning::PLAYER_RADIUS;  // how much of the hero it judges
  float landsMs = 0.0f;
  uint8_t bossKind = 0;  // a boss tell's kind (31: a Flaying Sweep)
};

// As the game's hit tests (AbilitySystem::playersInCircle, playersInCone,
// a zone's tick) judge a hero at (px, py), with `margin` to spare.
bool inHarm(const Harm &h, float px, float py, float margin) {
  const float R = h.body + margin;
  if (h.line) {
    // Started `margin` behind the tip, so it is as wide all round.
    const Ground::Vec back = Ground::along(h.dirX, h.dirY, margin);
    const float a = Ground::angle(h.dirX, h.dirY);
    return Ground::inBand(
        h.x - back.x, h.y - back.y, h.dirX, h.dirY, h.radius + 2.0f * margin,
        h.halfWidth + Ground::extent(margin, -std::sin(a), std::cos(a)), px, py);
  }
  if (!h.cone) return Ground::inCircle(h.x, h.y, h.radius, px, py, R);
  return Ground::inCone(h.x, h.y, h.dirX, h.dirY, h.radius,
                        h.halfAngleDeg * Ground::PI / 180.0f, px, py, R, 10.0f);
}

// What the crew can see coming: mechanics winding up (not basic swings)
// that have been showing for a reaction's time, and enemy ground zones.
std::vector<Harm> harmsAround(const CrewBrain::Enemies &enemies,
                              const AbilitySystem *combat) {
  std::vector<Harm> out;
  for (const auto &[id, e] : enemies) {
    if (!hostile(e) || e.state != EnemyState::Attack || e.windupMs <= 0.0f ||
        !e.tell.active || e.tell.basic)
      continue;
    if (e.windupTotalMs - e.windupMs < CrewBrain::DODGE_REACTION_MS) continue;
    // A Brood Hexer's plain Venom Bolt hits one hero anywhere in its 750
    // reach: there is no ground to keep off, only a kick, sight or a heal.
    // Kept as a harm, it held a hero outside the reach for good while two
    // hexers took turns casting (the gate-room wipes). Its evolved bolt
    // hits every hero in reach, and stays a harm.
    if (e.mob == Arena::InstanceMob::BroodHexer && !e.evolved) continue;
    Harm h;
    h.cone = e.tell.cone;
    h.x = e.tell.x;
    h.y = e.tell.y;
    h.dirX = e.tell.dirX;
    h.dirY = e.tell.dirY;
    h.radius = e.tell.radius;
    h.halfAngleDeg = e.tell.halfAngleDeg;
    h.landsMs = e.windupMs;
    out.push_back(h);
    // Toxic Surge: the tell holds its first line; the others are evenly
    // spread around it. Without them the crew walked into two lines in
    // three (the Altar Chosen pulls).
    if (e.mob == Arena::InstanceMob::Chosen && e.surgeArmed && h.cone) {
      namespace Inst = Arena::Tuning::Inst;
      // The lines are bands 45 wide each side, not cones: near the Chosen
      // a cone of the same far width is a sliver, and a healer standing
      // close took six lines he thought were clear (seed 44).
      // They land on the channel's next whole second, not at its end.
      const float run = e.windupTotalMs - e.windupMs;
      // They land from where they were drawn (the tell), as a player sees.
      out.back().line = true;
      out.back().halfWidth = Inst::SURGE_LINE_HALF_WIDTH;
      out.back().landsMs = 1000.0f * std::floor(run / 1000.0f + 1.0f) - run;
      h = out.back();
      for (int i = 1; i < Inst::SURGE_LINES; i++) {
        const float a = 6.2831853f * i / Inst::SURGE_LINES;
        Harm line = h;
        line.dirX = h.dirX * std::cos(a) - h.dirY * std::sin(a);
        line.dirY = h.dirX * std::sin(a) + h.dirY * std::cos(a);
        out.push_back(line);
      }
    }
  }
  // A boss's extra telegraphs (Rivet Spray's cones, Oil Slick's line).
  for (const auto &[id, e] : enemies) {
    if (e.boss.tells.empty() || e.state == EnemyState::Dead)
      continue;
    for (const Enemy::Boss::Tell &t : e.boss.tells) {
      if (!t.shape.active || t.totalMs - t.windupMs < CrewBrain::DODGE_REACTION_MS)
        continue;
      Harm h;
      h.cone = t.shape.cone;
      h.x = t.shape.x;
      h.y = t.shape.y;
      h.dirX = t.shape.dirX;
      h.dirY = t.shape.dirY;
      h.radius = t.shape.radius;
      h.halfAngleDeg = t.shape.halfAngleDeg;
      h.landsMs = t.windupMs;
      h.bossKind = t.kind;
      out.push_back(h);
    }
  }
  if (combat) {
    for (const AbilitySystem::Zone &z : combat->allZones()) {
      if (!z.fromEnemy || !z.onPlayerTick || z.lifeMs <= 0.0f) continue;
      Harm h;
      h.zone = true;
      // A zone ticks on radius + half a hero (AbilitySystem::update).
      h.x = z.x;
      h.y = z.y;
      h.radius = z.radius;
      h.body = Arena::Tuning::PLAYER_RADIUS * 0.5f;
      out.push_back(h);
    }
  }
  return out;
}

}  // namespace

float CrewBrain::scoreSpot(const Player &me, Crew::Post post, float x, float y,
                           float idealX, float idealY, const Players &players,
                           const Enemies &enemies) const {
  if (!nav.walkable(x, y))
    return -1e9f;
  float s = -dist(x, y, idealX, idealY);
  for (const auto &[id, e] : enemies) {
    if (!hostile(e))
      continue;
    const float d = dist(x, y, e.x, e.y);
    if (post != Crew::Post::Tank) {
      // Out of the front of an enemy busy with someone else (its cleave
      // and frontal attacks go where it faces: at its target).
      auto victim = players.find(e.targetPlayerId);
      if (victim != players.end() && victim->first != me.id && d > 1.0f &&
          d < e.attackRange + e.radius + 70.0f) {
        float fx = victim->second.x - e.x, fy = victim->second.y - e.y;
        const float fl = std::hypot(fx, fy);
        if (fl > 1.0f) {
          const float facing = ((x - e.x) * fx + (y - e.y) * fy) / (d * fl);
          if (facing > 0.5f)
            s -= 260.0f;
        }
      }
    }
    if ((post == Crew::Post::Ranged || post == Crew::Post::Healer) &&
        d < e.radius + 110.0f) {
      s -= 220.0f;
    }
  }
  // Not in an enemy's ground zone, nor where a mechanic is about to land.
  for (const Harm &h : harmsAround(enemies, combat)) {
    if (inHarm(h, x, y, 10.0f)) s -= 400.0f;
  }
  for (const auto &[id, p] : players) {
    if (id == me.id || !crewHero(p))
      continue;
    const float d = dist(x, y, p.x, p.y);
    if (d < 56.0f)
      s -= (56.0f - d) * 5.0f;
  }
  // A boss that sprays cones at random heroes (the Iron Juggernaut's Rivet
  // Spray): spread loosely around it, so no two heroes share a bearing
  // from it and a cone at one finds only that one.
  if (const Enemy *boss = activeBoss(enemies)) {
    // Bearings on the ground, as the cone lies.
    const Ground::Vec b = Ground::unfold(x - boss->x, y - boss->y);
    const float bx = b.x, by = b.y;
    const float bl = std::hypot(bx, by);
    for (const auto &[id, p] : players) {
      if (id == me.id || !crewHero(p) || bl < 1.0f)
        continue;
      const Ground::Vec o = Ground::unfold(p.x - boss->x, p.y - boss->y);
      const float ox = o.x, oy = o.y;
      const float ol = std::hypot(ox, oy);
      if (ol < 1.0f)
        continue;
      const float c = (bx * ox + by * oy) / (bl * ol);
      const float deg =
          std::acos(std::max(-1.0f, std::min(1.0f, c))) * 57.29578f;
      if (deg < BOSS_SPREAD_DEG)
        s -= (BOSS_SPREAD_DEG - deg) * 12.0f;
    }
  }
  if (post == Crew::Post::Healer) {
    // In reach of the whole crew: the tank most, the hurt more.
    const float reach = Arena::Tuning::ISAAC_HEAL_RANGE * 0.8f;
    for (const auto &[id, p] : players) {
      if (id == me.id || !crewHero(p) || p.isDead())
        continue;
      const float d = dist(x, y, p.x, p.y);
      if (d <= reach)
        continue;
      const float f = p.health / std::max(1.0f, p.maxHealth);
      const float w = (id == tank ? 2.0f : 0.6f) + 2.0f * (1.0f - f);
      s -= (d - reach) * w;
    }
  }
  return s;
}

// Where Isaac plants his lantern in a fight: on the ground between the
// tank and the pack (a human, 2026-12-08: "placed in the middle of the
// crowd"), so its light holds the enemies a Benediction or Kindle burns and
// the ally who takes the most damage, whom Kindle heals.
bool CrewBrain::lanternSpot(float &x, float &y) const {
  if (crewMode != Crew::Mode::Fight)
    return false;
  x = packCx - axisX * LANTERN_BACK;
  y = packCy - axisY * LANTERN_BACK;
  if (tank != 0 && world && world->players) {
    auto t = world->players->find(tank);
    if (t != world->players->end() && !t->second.isDead()) {
      x = 0.6f * t->second.x + 0.4f * packCx;
      y = 0.6f * t->second.y + 0.4f * packCy;
    }
  }
  return true;
}

bool CrewBrain::dodging(uint32_t id) const {
  auto it = heroes.find(id);
  return it != heroes.end() && it->second->dodging;
}

bool CrewBrain::shotComing(const Player &me, float range, float &x,
                           float &y) const {
  if (!combat) return false;
  float best = range;
  bool found = false;
  for (const AbilitySystem::Projectile &p : combat->allProjectiles()) {
    if (!p.fromEnemy) continue;
    const float dx = me.x - p.x, dy = me.y - p.y;
    const float d = Ground::dist(me.x, me.y, p.x, p.y);
    if (d > best || p.vx * dx + p.vy * dy <= 0.0f) continue;
    best = d;
    x = p.x;
    y = p.y;
    found = true;
  }
  return found;
}

void CrewBrain::holdCasts(const Player &me, ClientInputPacket &input) const {
  if (!dodging(me.id) || input.buttons == 0) return;
  const Arena::KitInfo *kit = Arena::kitInfo(me.characterId);
  if (!kit) return;
  for (int s = 0; s < Arena::SLOT_COUNT; s++) {
    const Arena::AbilityInfo *info = Arena::slotAbility(*kit, s);
    const uint8_t b = buttonsForSlot(*kit, s);
    if (!info || info->castMs <= 0.0f || b == 0) continue;
    // Nine-slot kits: one key a button. Twelve-slot: Shift combinations,
    // so only the exact chord is that button.
    const bool pressed =
        kit->twelveSlot ? input.buttons == b : (input.buttons & b) == b;
    // A fresh press, or a held one that would start a new cast (a held
    // button repeats: Zephyr holds Gale, and stood still in Rivet Spray's
    // cone casting another). A cast already under way is the dodge's call.
    if (pressed && ((me.buttons & b) != b || me.castSlot < 0))
      input.buttons &= static_cast<uint8_t>(kit->twelveSlot ? 0 : ~b);
  }
}

bool CrewBrain::dodge(const Player &me, const Enemies &enemies, float &x,
                      float &y) {
  Hero *hero = heroFor(me);
  const bool wasDodging = hero->dodging;
  hero->dodging = false;
  if (!me.isAlive()) return false;
  if (hero->barredTicks > 0) hero->barredTicks--;
  // Stuck: last tick walked toward the spot, and stood where it was. A
  // healer pushed into a Bleeder's body for four seconds in its blood
  // pool, the spot behind it clear on the map (seed 27).
  if (wasDodging && hero->hasDodge && me.castSlot < 0 &&
      me.speedMult > 0.01f && dist(me.x, me.y, hero->lastX, hero->lastY) < 0.5f) {
    if (++hero->stuckTicks >= 15) {
      const float bx = hero->dodgeX - me.x, by = hero->dodgeY - me.y;
      const float bl = std::max(1.0f, std::hypot(bx, by));
      hero->barredX = bx / bl;
      hero->barredY = by / bl;
      hero->barredTicks = 60;
      hero->hasDodge = false;
      hero->stuckTicks = 0;
    }
  } else {
    hero->stuckTicks = 0;
  }
  hero->lastX = me.x;
  hero->lastY = me.y;
  auto barred = [&](float cx, float cy) {
    if (hero->barredTicks <= 0) return false;
    const float vx = cx - me.x, vy = cy - me.y;
    const float vl = std::hypot(vx, vy);
    return vl > 1.0f && (vx * hero->barredX + vy * hero->barredY) / vl > 0.7f;
  };
  std::vector<Harm> harms = harmsAround(enemies, combat);
  // Branded by the Altar Fiend: a Flaying Sweep is the cure, not a harm.
  if (const Enemy *boss = activeBoss(enemies)) {
    if (boss->boss.brandStacks(me.id) > 0) {
      harms.erase(std::remove_if(harms.begin(), harms.end(),
                                 [](const Harm &h) { return h.bossKind == 31; }),
                  harms.end());
    }
  }
  // A harm nobody here could leave within a step (Blood Toll's 900) is
  // taken, not dodged: leave it out, or nowhere would ever be clear.
  harms.erase(std::remove_if(
                  harms.begin(), harms.end(),
                  [&](const Harm &h) {
                    if (!inHarm(h, me.x, me.y, 0.0f)) return false;
                    for (int k = 0; k < 16; k++) {
                      const float a = 6.2831853f * k / 16;
                      if (!inHarm(h, me.x + std::cos(a) * DODGE_MAX_STEP,
                                  me.y + std::sin(a) * DODGE_MAX_STEP, 10.0f))
                        return false;
                    }
                    return true;
                  }),
              harms.end());

  float soonest = 1e9f;  // the first telegraph here lands in this long
  bool inZone = false, inAny = false;
  for (const Harm &h : harms) {
    if (!inHarm(h, me.x, me.y, 0.0f)) continue;
    inAny = true;
    if (h.zone)
      inZone = true;
    else
      soonest = std::min(soonest, h.landsMs);
  }
  // A cast plants the hero (speed 0) until a move cancels it: cost the
  // walk at walking pace, plus the tick or two the cancel takes. Read as
  // 0, it made every telegraph look too late to leave, and a healer stood
  // in Rivet Spray finishing a 2.5 s heal at 41% health.
  // MILES' open terminal plants him the same way until he presses Escape.
  const bool typing = me.characterId == Arena::CharacterId::Miles &&
                      (me.kitMode & Arena::MilesMode::TypingBit) != 0;
  const bool planted = (me.castSlot >= 0 || typing) && me.speedMult <= 0.01f;
  const float speed =
      std::max(1.0f, me.moveSpeed * (planted ? 1.0f : me.speedMult));
  const float cancelMs = planted ? 50.0f : 0.0f;
  // A spot clear of everything, walkable, as near as can be; toward the
  // fight spot when two are about as near.
  // Where the navmesh reaches, it must agree; it is baked around the ship,
  // not over the whole instance, and does not have every wall. The
  // collision map has the last word, along the straight walk there.
  const bool meshHere = nav.walkable(me.x, me.y);
  auto standable = [&](float cx, float cy) {
    if (meshHere && !nav.walkable(cx, cy)) return false;
    if (!solid) return true;
    const float R = Arena::Tuning::PLAYER_RADIUS;
    for (int k = 1; k <= 4; k++) {
      const float f = k / 4.0f;
      if (!solid->isPositionValid(me.x + (cx - me.x) * f,
                                  me.y + (cy - me.y) * f, R))
        return false;
    }
    return true;
  };
  auto safe = [&](float cx, float cy) {
    if (!standable(cx, cy)) return false;
    for (const Harm &h : harms) {
      if (inHarm(h, cx, cy, 10.0f)) return false;
    }
    return true;
  };
  // Death Coil (the Brood Overlord): a tether on you hurts until it snaps
  // at OVL_COIL_SNAP_RANGE. That reach is past any dodge step, so it is
  // dropped from the harms above; walk straight out of it instead, as a
  // player would, a little to the side when a wall is in the way.
  if (const Enemy *boss = activeBoss(enemies)) {
    const Enemy::Boss &b = boss->boss;
    bool tethered = false;
    for (const Enemy::Boss::Tether &t : b.tethers) {
      tethered |= b.phase == Enemy::BossPhase::Coil && t.live &&
                  t.playerId == me.id;
    }
    if (tethered) {
      const float out = Arena::Tuning::Inst::OVL_COIL_SNAP_RANGE + 60.0f;
      float ax = me.x - boss->x, ay = me.y - boss->y;
      const float al = std::hypot(ax, ay);
      const float a0 = al > 1.0f ? std::atan2(ay, ax) : 0.0f;
      // Straight out first; then round the ring, all the way to the far
      // side past the boss when a wall is behind (a striker backed against
      // the pit wall stood in her tether for the whole 8 s, seed 10).
      static const float TURNS[] = {0.0f,  0.35f,  -0.35f, 0.7f,  -0.7f,
                                    1.05f, -1.05f, 1.57f,  -1.57f, 2.09f,
                                    -2.09f, 2.62f, -2.62f, 3.14f};
      for (float turn : TURNS) {
        const float cx = boss->x + std::cos(a0 + turn) * out;
        const float cy = boss->y + std::sin(a0 + turn) * out;
        if (!standable(cx, cy) || barred(cx, cy)) continue;
        x = cx;
        y = cy;
        hero->dodging = true;
        hero->hasDodge = true;
        hero->dodgeX = cx;
        hero->dodgeY = cy;
        trace[me.id].why = "dodge: snapping a Death Coil tether";
        return true;
      }
    }
  }
  if (!inAny) {
    // Out of it: do not walk back in while it is up. Wait at the dodge
    // spot (or here) for it to land; fighting from there is fine.
    // Nor walk back through it: the straight way to the goal counts too.
    // A healer stepped out of Rivet Spray's cone, was let go toward his
    // spot on the far side, and walked back in as it landed.
    bool goalHarmed = false;
    for (const Harm &h : harms) {
      for (int k = 1; k <= 8 && !goalHarmed; k++) {
        const float f = k / 8.0f;
        if (inHarm(h, me.x + (x - me.x) * f, me.y + (y - me.y) * f, 0.0f))
          goalHarmed = true;
      }
    }
    if (!goalHarmed) {
      hero->hasDodge = false;
      return false;
    }
    if (hero->hasDodge && safe(hero->dodgeX, hero->dodgeY)) {
      x = hero->dodgeX;
      y = hero->dodgeY;
    } else {
      hero->hasDodge = false;
      x = me.x;
      y = me.y;
    }
    trace[me.id].why = "dodge: waiting out a telegraph";
    return true;
  }
  float bestX = 0.0f, bestY = 0.0f, best = 1e9f, bestD = 0.0f;
  if (hero->hasDodge) {
    // Keep last tick's spot while it is still safe (no zig-zag).
    const float d = dist(me.x, me.y, hero->dodgeX, hero->dodgeY);
    if (d <= DODGE_MAX_STEP && safe(hero->dodgeX, hero->dodgeY) &&
        !barred(hero->dodgeX, hero->dodgeY)) {
      bestX = hero->dodgeX;
      bestY = hero->dodgeY;
      bestD = d;
      best = d;
    }
  }
  if (best >= 1e9f) {
    static const float RINGS[] = {40.0f, 70.0f, 100.0f, 140.0f, 190.0f, 240.0f};
    for (float ring : RINGS) {
      for (int k = 0; k < 16; k++) {
        const float ang = 6.2831853f * k / 16;
        const float cx = me.x + std::cos(ang) * ring;
        const float cy = me.y + std::sin(ang) * ring;
        if (!safe(cx, cy) || barred(cx, cy)) continue;
        const float toward =
            hero->hasSpot ? dist(cx, cy, hero->spotX, hero->spotY) : 0.0f;
        const float cost = ring + 0.25f * toward;
        if (cost < best) {
          best = cost;
          bestX = cx;
          bestY = cy;
          bestD = ring;
        }
      }
      if (best < 1e9f && best <= ring + 60.0f)
        break;  // nearer rings first: farther ones only cost more
    }
  }
  hero->hasDodge = false;
  if (best >= 1e9f) return false;  // nowhere clear within reach: take it
  const float walkMs = 1000.0f * bestD / speed + cancelMs;
  // A telegraph we cannot get out of in time: keep fighting (unless a
  // zone is hurting us too).
  if (!inZone && walkMs > soonest) return false;
  hero->dodging = true;
  hero->hasDodge = true;
  hero->dodgeX = bestX;
  hero->dodgeY = bestY;
  // A cast under way: finish it if there is time to, and still get out.
  if (me.castSlot >= 0) {
    const float left = me.castTotalMs - me.castMs;
    const float window = inZone ? 600.0f : soonest - walkMs;
    if (left <= window) return false;
  }
  x = bestX;
  y = bestY;
  trace[me.id].why =
      inZone ? "dodge: out of a ground zone" : "dodge: out of a telegraph";
  return true;
}

bool CrewBrain::fightSpot(const Player &me, const Enemy &target, float range,
                          const Players &players, const Enemies &enemies,
                          float &x, float &y) {
  if (crewMode != Crew::Mode::Fight)
    return false;
  Hero *hero = heroFor(me);
  // Re-scored ten times a second; in between, keep the spot.
  if (hero->hasSpot && --hero->spotTicks > 0) {
    x = hero->spotX;
    y = hero->spotY;
    return true;
  }
  const Crew::Post post = postOf(me);
  const float px = -axisY, py = axisX;
  // Which side of the axis this hero takes: by id, stable for the fight.
  const float side = (me.id % 2 == 0) ? 1.0f : -1.0f;
  float ix = target.x, iy = target.y;
  switch (post) {
  case Crew::Post::Tank: {
    ix = packCx + axisX * 40.0f;
    iy = packCy + axisY * 40.0f;
    // Adds on someone else, out of his chains' grip (twice his Reach):
    // go and get them, so Chain Hook, Chain Drag and the Howl can reach.
    // The pack already on him follows him (a human, 2026-12-10).
    const float grip = 2.0f * (me.characterId == Arena::CharacterId::Volgore
                                   ? Arena::volgoreReach(me.resource)
                                   : 125.0f);
    const Enemy *add = nullptr;
    float addD = 1e9f;
    for (const auto &[id, e] : enemies) {
      if (e.state == EnemyState::Dead || e.targetPlayerId == 0 ||
          e.targetPlayerId == me.id || Arena::isCivilian(e.type) ||
          e.isPrisoner())
        continue;
      auto victim = players.find(e.targetPlayerId);
      if (victim == players.end() || !crewHero(victim->second))
        continue;
      const float d = dist(me.x, me.y, e.x, e.y);
      if (d > grip && d < TANK_PICKUP_RANGE && d < addD) {
        add = &e;
        addD = d;
      }
    }
    if (add) {
      const float k = (addD - 0.8f * grip) / std::max(1.0f, addD);
      ix = me.x + (add->x - me.x) * k;
      iy = me.y + (add->y - me.y) * k;
    }
    // An outpost counts only kills inside its ring: hold the pack there.
    if (const Objective *o = currentObjective();
        !add && o && o->type == ObjectiveType::CaptureOutpost &&
        dist(packCx, packCy, o->x, o->y) < o->radius + 300.0f) {
      ix = o->x;
      iy = o->y;
    }
    break;
  }
  case Crew::Post::Melee: {
    // 60 of ground from its edge, which is nearer above and below it.
    const Ground::Vec on = Ground::unfold(axisX, axisY);
    const float stretch = std::max(0.001f, std::hypot(on.x, on.y));
    const float back = std::max(
        target.radius + Arena::Tuning::PLAYER_RADIUS + 2.0f,
        (Ground::extent(target.radius, on.x / stretch, on.y / stretch) +
         std::min(range, 60.0f)) /
            stretch);
    ix = target.x - axisX * back + px * side * 25.0f;
    iy = target.y - axisY * back + py * side * 25.0f;
    break;
  }
  case Crew::Post::Ranged: {
    const float r = range * 0.85f;
    const float a = side * 0.45f; // ~25 degrees off the axis
    const float bx = -axisX * std::cos(a) - px * std::sin(a);
    const float by = -axisY * std::cos(a) - py * std::sin(a);
    ix = target.x + bx * r;
    iy = target.y + by * r;
    break;
  }
  case Crew::Post::Healer: {
    float ax = packCx, ay = packCy;
    if (tank != 0 && tank != me.id) {
      ax = players.at(tank).x;
      ay = players.at(tank).y;
    }
    const float r = std::min(range, Arena::Tuning::ISAAC_HEAL_RANGE * 0.7f);
    ix = ax - axisX * r + px * side * 40.0f;
    iy = ay - axisY * r + py * side * 40.0f;
    // An ally going down out of reach comes first: close in on them, to
    // well inside heal range, from the side he is on. Going down: under
    // 90% health, or carrying 3+ debuff stacks (Wound and Poison stacks
    // kill from full in a few seconds; a human, 2026-12-10).
    const Player *worst = nullptr;
    float worstNeed = 0.0f;
    for (const auto &[id, p] : players) {
      if (id == me.id || !crewHero(p) || p.isDead())
        continue;
      const float f = p.health / std::max(1.0f, p.maxHealth);
      const int stacks = debuffStacks(id);
      if ((f > 0.9f && stacks < 3) ||
          dist(ix, iy, p.x, p.y) <= Arena::Tuning::ISAAC_HEAL_RANGE * 0.85f)
        continue;
      const float need = (1.0f - f) + 0.05f * static_cast<float>(stacks);
      if (!worst || need > worstNeed) {
        worst = &p;
        worstNeed = need;
      }
    }
    if (worst) {
      const float dx = me.x - worst->x, dy = me.y - worst->y;
      const float dl = std::max(1.0f, std::hypot(dx, dy));
      const float keep = Arena::Tuning::ISAAC_HEAL_RANGE * 0.6f;
      ix = worst->x + dx / dl * keep;
      iy = worst->y + dy / dl * keep;
    }
    break;
  }
  }
  // Chased by something the tank does not hold: bring it to the tank
  // (beside him, on the crew's side) rather than kiting it away, so his
  // chains and Howl pick it up (a human, 2026-12-10).
  if (post != Crew::Post::Tank && tank != 0 && tank != me.id) {
    auto tk = players.find(tank);
    if (tk != players.end() && crewHero(tk->second)) {
      bool chased = false;
      for (const auto &[id, e] : enemies) {
        if (e.state != EnemyState::Dead && e.targetPlayerId == me.id &&
            dist(me.x, me.y, e.x, e.y) <= CHASE_RANGE) {
          chased = true;
          break;
        }
      }
      if (chased) {
        const Player &t = tk->second;
        ix = t.x - axisX * 90.0f + px * side * 60.0f;
        iy = t.y - axisY * 90.0f + py * side * 60.0f;
      }
    }
  }
  // Boss duties (the Iron Juggernaut): they override the post.
  if (const Enemy *boss = activeBoss(enemies)) {
    const Enemy::Boss &b = boss->boss;
    // Refit: everyone soaks an Overload Cell, one each (by id order, the
    // nearest cell nobody earlier in the order took).
    const bool rite = boss->mob == Arena::InstanceMob::AltarFiend;
    // The Altar Fiend's Flaying Sweep: a branded hero steps into it.
    if (rite && b.brandStacks(me.id) > 0) {
      for (const Enemy::Boss::Tell &t : b.tells) {
        if (t.kind != 31)
          continue;
        x = t.shape.x + t.shape.dirX * t.shape.radius * 0.45f;
        y = t.shape.y + t.shape.dirY * t.shape.radius * 0.45f;
        hero->spotX = x;
        hero->spotY = y;
        hero->hasSpot = true;
        hero->spotTicks = 3;
        trace[me.id].why = "boss: take the Flaying Sweep (clears Hellbrand)";
        return true;
      }
    }
    // Refit's Overload Cells and the Altar Rite's beams: soak one each.
    if ((b.phase == Enemy::BossPhase::Refit || rite) && !b.cells.empty()) {
      std::vector<const Player *> order;
      for (const auto &[id, p] : players) {
        if (crewHero(p))
          order.push_back(&p);
      }
      std::sort(order.begin(), order.end(),
                [](const Player *a, const Player *c) { return a->id < c->id; });
      std::vector<bool> taken(b.cells.size(), false);
      for (const Player *p : order) {
        int pick = -1;
        float best = 1e9f;
        for (size_t k = 0; k < b.cells.size(); k++) {
          const float d = dist(p->x, p->y, b.cells[k].x, b.cells[k].y);
          if (!taken[k] && d < best) {
            best = d;
            pick = static_cast<int>(k);
          }
        }
        if (pick < 0)
          break;
        taken[pick] = true;
        if (p->id == me.id) {
          x = b.cells[pick].x;
          y = b.cells[pick].y;
          hero->spotX = x;
          hero->spotY = y;
          hero->hasSpot = true;
          hero->spotTicks = 3;
          trace[me.id].why =
              rite ? "boss: block an Altar Rite beam" : "boss: soak an Overload Cell";
          return true;
        }
      }
    }
    // Salvage: the tank takes it to the dull heap before it Refits (it
    // climbs the heap nearest it).
    if (post == Crew::Post::Tank && b.phase == Enemy::BossPhase::Salvage) {
      for (int h = 0; h < 3; h++) {
        if ((b.cored >> h) & 1)
          continue;
        // Stand on the heap's far side from the boss: it follows him onto
        // the heap.
        const float dx = b.heapX[h] - boss->x, dy = b.heapY[h] - boss->y;
        const float dl = std::max(1.0f, std::hypot(dx, dy));
        ix = b.heapX[h] + dx / dl * 60.0f;
        iy = b.heapY[h] + dy / dl * 60.0f;
        trace[me.id].why = "boss: drag it to the dull heap";
      }
    }
  }
  // (The ranged crew and the healer no longer lean into the lantern's
  // light: it stands on the pack now, where they should not.)
  float bestX = ix, bestY = iy;
  float best = -1e9f;
  static const float RINGS[] = {0.0f, 35.0f, 70.0f, 110.0f};
  for (float ring : RINGS) {
    const int steps = ring == 0.0f ? 1 : 8;
    for (int k = 0; k < steps; k++) {
      const float ang = 6.2831853f * k / steps;
      const float cx = ix + std::cos(ang) * ring;
      const float cy = iy + std::sin(ang) * ring;
      float s = scoreSpot(me, post, cx, cy, ix, iy, players, enemies);
      // Stay put unless somewhere is clearly better (no jitter).
      if (hero->hasSpot && dist(cx, cy, hero->spotX, hero->spotY) < 30.0f) {
        s += 40.0f;
      }
      if (s > best) {
        best = s;
        bestX = cx;
        bestY = cy;
      }
    }
  }
  hero->spotX = x = bestX;
  hero->spotY = y = bestY;
  hero->hasSpot = true;
  hero->spotTicks = 6;
  return true;
}

void CrewBrain::steer(const Player &me, bool go, float x, float y,
                      ClientInputPacket &input, bool direct) {
  Hero *hero = heroFor(me);
  auto &t = trace[me.id];
  t.spotX = x;
  t.spotY = y;
  t.hasSpot = go;
  input.moveLeft = input.moveRight = input.moveUp = input.moveDown = false;
  input.moveX = input.moveY = 0;
  const float d = dist(me.x, me.y, x, y);
  // Arrive, and only set off again once the spot has moved away. A hero
  // still in harm sets off at once and goes all the way: the dodge spot is
  // often a 40 step with 10 to spare, and a healer stood in a ground zone
  // to his death for the 48 (seed 45), and in Rivet Spray for the 16
  // (seed 20). Waiting a telegraph out, out of harm, keeps the 16: closer,
  // heroes jittered round the spot and every step cancelled a cast.
  const bool escaping = direct && hero->dodging;
  if (escaping ? d > 3.0f : hero->arrived ? d > 48.0f : d > 16.0f)
    hero->arrived = false;
  else
    hero->arrived = true;
  if (!go || hero->arrived) {
    nav.clearTarget(me.id);
    return;
  }
  nav.setTarget(me.id, x, y);
  const float speed = std::max(1.0f, me.moveSpeed * me.speedMult);
  float vx, vy;
  if (direct || !nav.velocity(me.id, vx, vy) || std::hypot(vx, vy) < 1.0f) {
    // First tick on a new target (or no navmesh): head straight there.
    vx = x - me.x;
    vy = y - me.y;
    const float l = std::max(1.0f, std::hypot(vx, vy));
    vx = vx / l * speed;
    vy = vy / l * speed;
  }
  float mx = vx / speed, my = vy / speed;
  const float m = std::hypot(mx, my);
  if (m > 1.0f) {
    mx /= m;
    my /= m;
  }
  if (m < 0.15f)
    mx = my = 0.0f; // the crowd says wait
  input.moveX = MovementInput::toPacketAxis(mx);
  input.moveY = MovementInput::toPacketAxis(my);
}

// ---------------------------------------------------------------------------
// Rotations
// ---------------------------------------------------------------------------

bool CrewBrain::rotate(const Player &me, const Players &players,
                       const Enemies &enemies, const Enemy *target,
                       ClientInputPacket &input) {
  if (!hasTree(me.characterId))
    return false;
  const Arena::KitInfo *kit = Arena::kitInfo(me.characterId);
  Hero *hero = heroFor(me);
  if (!hero->tree) {
    hero->bb = BT::Blackboard::create();
    hero->bb->set("hero", hero);
    hero->tree =
        std::make_unique<BT::Tree>(factory->createTree(kit->name, hero->bb));
#ifdef GAMBIT_WITH_GROOT
    if (grootOn) {
      auto handle = std::make_unique<GrootHandle>();
      handle->publisher =
          std::make_unique<BT::Groot2Publisher>(*hero->tree, nextGrootPort);
      Logger::info(std::string("CrewBrain: Groot2 ") + kit->name + " on port " +
                   std::to_string(nextGrootPort));
      nextGrootPort += 2;
      groot.push_back(std::move(handle));
    }
#endif
  }
  hero->me = &me;
  hero->input = &input;
  hero->aims.clear();
  hero->lastCast.clear();
  auto &bb = *hero->bb;
  using namespace Arena::Tuning;

  // Sensors every tree can read.
  const float hp = me.health / std::max(1.0f, me.maxHealth);
  bb.set("hp", static_cast<double>(hp));
  bb.set("resource", static_cast<double>(me.resource));
  bb.set("casting", me.castSlot >= 0);
  const Crew::Order &order = orderFor(me.id);
  bb.set("hold", order.hold);
  for (int s = 1; s < Arena::SLOT_COUNT; s++) {
    bb.set("ready" + std::to_string(s), slotReady(me, s));
  }
  bb.set("hasTarget", target != nullptr);
  const float tDist =
      target ? Arena::attackGap(me.characterId, me.resource, me.x, me.y,
                                target->x, target->y, target->radius)
             : 1e9f;
  bb.set("tDist", static_cast<double>(tDist));
  bb.set("tCasting", target && target->channeling);
  bb.set("tBig", target && target->maxHealth >= 800.0f);
  bb.set("tLow", target && target->health < 0.4f * target->maxHealth);
  // The target's health and poise as shares of their max (1 and 0 without
  // one): how close it is to an execute, and to a break.
  bb.set("tHp", static_cast<double>(
                    target ? target->health / std::max(1.0f, target->maxHealth)
                           : 1.0f));
  bb.set(
      "tPoise",
      static_cast<double>(
          target ? target->poise / std::max(1.0f, target->poiseMax()) : 0.0f));
  bb.set("tUnengaged",
         target && target->targetPlayerId == 0 && !target->targetShip);
  bb.set("pulling", target && order.pullId == target->id);
  // A leap to the target (Volgore's Reaver's Cleave) would land in harm:
  // an enemy's ground zone or a telegraph. A player waits for the target
  // to step out, or walks; the leap put the tank back in Acid Splash
  // puddles he had just walked out of (seed 1).
  bool landHarmed = false;
  if (target) {
    float lx = me.x - target->x, ly = me.y - target->y;
    const float l = std::max(1.0f, std::hypot(lx, ly));
    const float back = target->radius + Arena::Tuning::PLAYER_RADIUS + 4.0f;
    lx = target->x + lx / l * back;
    ly = target->y + ly / l * back;
    for (const Harm &h : harmsAround(enemies, combat)) {
      if (inHarm(h, lx, ly, 0.0f)) {
        landHarmed = true;
        break;
      }
    }
  }
  bb.set("landHarmed", landHarmed);
  hero->aims["self"] = {me.x, me.y};
  hero->aimAlly.clear();
  hero->aimAlly["self"] = me.id;
  if (target)
    hero->aims["target"] = {target->x, target->y};
  else
    hero->aims["target"] = {me.x + 50.0f, me.y};

  if (me.characterId == Arena::CharacterId::Volgore) {
    const float reach = Arena::volgoreReach(me.resource);
    const float dragRange = Arena::volgoreDragRange(me.resource);
    int near = 0, casters = 0, looseCount = 0, outer = 0, hookable = 0;
    int goreDue = 0;  // in his swing with no Gore, or Gore about to run out
    float ox = 0.0f, oy = 0.0f;
    int grip = 0;     // not fighting yet, in Chain Drag's cone at the target
    int hangers = 0;  // casters fighting from outside his swing
    float gx = 0.0f, gy = 0.0f;
    const Enemy* hanger = nullptr;
    const Enemy *loose = nullptr;
    const Enemy *crush = nullptr;
    float lx = 0.0f, ly = 0.0f;
    std::unordered_map<uint32_t, int> onAlly;
    for (const auto &[id, e] : enemies) {
      if (e.state == EnemyState::Dead || Arena::isCivilian(e.type) ||
          e.isPrisoner()) {
        continue;
      }
      const float d = Ground::gap(me.x, me.y, e.x, e.y, e.radius);
      if (d <= reach) {
        near++;
        const EffectInstance* wound =
            effects ? effects->getEnemyEffects(id).findEffect(EffectType::Wound)
                    : nullptr;
        constexpr float ABOUT_TO_END_MS = 1500.0f;  // a global cooldown
        if (!wound || wound->mark != EffectMark::Gore ||
            wound->markMs < ABOUT_TO_END_MS)
          goreDue++;
      }
      if (target && e.targetPlayerId == 0 &&
          Ground::inCone(me.x, me.y, target->x - me.x, target->y - me.y,
                         dragRange, Arena::Tuning::VOLGORE_DRAG_HALF_ANGLE, e.x,
                         e.y, e.radius, 0.0f)) {
        grip++;
        gx += e.x;
        gy += e.y;
      }
      if (e.targetPlayerId != 0 && d > reach && d <= 2.0f * reach &&
          Arena::enemyDef(e.type).tier == Arena::EnemyTier::Caster) {
        hangers++;
        hanger = &e;
      }
      // On the crew, in Chain Drag's grip but out of his swing: the pack
      // still spread out (the start of a pull, or casters hanging back).
      if (e.targetPlayerId != 0 && d > reach && d <= dragRange) {
        outer++;
        ox += e.x;
        oy += e.y;
      }
      if (d <= 2.0f * reach &&
          Arena::enemyDef(e.type).tier == Arena::EnemyTier::Caster) {
        casters++;
      }
      if (e.heavyBlow && e.state == EnemyState::Attack &&
          e.targetPlayerId == me.id) {
        crush = &e;
      }
      auto victim = players.find(e.targetPlayerId);
      if (victim != players.end() && victim->first != me.id) {
        onAlly[victim->first]++;
        // Taunt only what hitting will not take back: out of his swing,
        // or on an ally who cannot wait for it (a human, 2026-12-14).
        if (d <= 2.0f * reach &&
            (d > reach || victim->second.health <
                              0.5f * victim->second.maxHealth)) {
          hookable++;
        }
        if (d <= 2.0f * reach) {
          if (!loose || d < dist(me.x, me.y, loose->x, loose->y))
            loose = &e;
          lx += e.x;
          ly += e.y;
          looseCount++;
        }
      }
    }
    const Player *pained = nullptr;
    for (const auto &[allyId, count] : onAlly) {
      auto ally = players.find(allyId);
      if (count >= 2 && ally != players.end())
        pained = &ally->second;
    }
    bb.set("reach", static_cast<double>(reach));
    bb.set("fury", static_cast<double>(me.kitMode & 0x7F));
    bb.set("inRed", me.kitY > 0.0f);
    bb.set("near", static_cast<double>(near));
    bb.set("goreDue", static_cast<double>(goreDue));
    bb.set("casters", static_cast<double>(casters));
    bb.set("loose", static_cast<double>(looseCount));
    bb.set("hookable", static_cast<double>(hookable));
    bb.set("outer", static_cast<double>(outer));
    if (outer > 0)
      hero->aims["outerCenter"] = {ox / outer, oy / outer};
    else
      hero->aims["outerCenter"] = hero->aims["target"];
    bb.set("crush", crush != nullptr);
    bb.set("allyMobbed", pained != nullptr);
    bb.set("grip", static_cast<double>(grip));
    bb.set("hangers", static_cast<double>(hangers));
    if (grip > 0)
      hero->aims["gripCenter"] = {gx / grip, gy / grip};
    else
      hero->aims["gripCenter"] = hero->aims["target"];
    if (hanger)
      hero->aims["hanger"] = {hanger->x, hanger->y};
    else
      hero->aims["hanger"] = hero->aims["target"];
    if (loose)
      hero->aims["loose"] = {loose->x, loose->y};
    else
      hero->aims["loose"] = hero->aims["target"];
    if (looseCount > 0)
      hero->aims["looseCenter"] = {lx / looseCount, ly / looseCount};
    else
      hero->aims["looseCenter"] = hero->aims["target"];
    if (pained)
      hero->aims["mobbedAlly"] = {pained->x, pained->y};
    else
      hero->aims["mobbedAlly"] = hero->aims["self"];
  } else if (me.characterId == Arena::CharacterId::Mina) {
    const int heat = minaHeat(me.resource);
    const int bigHeat = minaBigHeat(me.resource);
    const uint8_t ball = me.kitMode & MINA_BALL_MASK;
    const bool big = (me.kitMode & MINA_BIG_BIT) != 0;
    const float bx = me.kitX, by = me.kitY;
    const float bigR = MINA_BIG_RADIUS + MINA_BIG_RADIUS_PER_HEAT * bigHeat;
    int clump = 0, onMe = 0, close = 0, nearBall = 0, nearBig = 0, spread = 0;
    const Enemy *chaser = nullptr;
    for (const auto &[id, e] : enemies) {
      if (!hostile(e))
        continue;
      const float d = dist(me.x, me.y, e.x, e.y);
      if (target && dist(e.x, e.y, target->x, target->y) <= 170.0f)
        clump++;
      if (d <= 500.0f)
        spread++;
      if (d <= 150.0f + e.radius)
        close++;
      if (Ground::inCircle(bx, by, 120.0f, e.x, e.y, e.radius))
        nearBall++;
      if (big && Ground::dist(e.x, e.y, me.propX, me.propY) <= bigR)
        nearBig++;
      if (e.targetPlayerId == me.id && d <= 260.0f) {
        onMe++;
        chaser = &e;
      }
    }
    bb.set("heat", static_cast<double>(heat));
    bb.set("bigHeat", static_cast<double>(bigHeat));
    bb.set("ballFeet", ball == MINA_BALL_FEET);
    bb.set("ballFlying", ball == MINA_BALL_FLYING);
    bb.set("ballReturning", ball == MINA_BALL_RETURNING);
    bb.set("ballGround", ball == MINA_BALL_GROUND);
    bb.set("ballStuck", ball == MINA_BALL_STUCK);
    bb.set("ballDist", static_cast<double>(dist(me.x, me.y, bx, by)));
    bb.set("perfect", (me.kitMode & MINA_PERFECT_BIT) != 0);
    bb.set("big", big);
    bb.set("bigDist",
           static_cast<double>(dist(me.x, me.y, me.propX, me.propY)));
    // The Big One at her feet (it sits on her), or landing with a Perfect.
    const bool bigFeet = big && dist(me.x, me.y, me.propX, me.propY) <= 1.0f;
    bb.set("bigFeet", bigFeet);
    bb.set("bigOut", big && !bigFeet);
    bb.set("bigPerfect", (me.kitMode & MINA_BIG_PERFECT_BIT) != 0);
    bb.set("clump", static_cast<double>(clump));
    bb.set("onMe", static_cast<double>(onMe));
    bb.set("close", static_cast<double>(close));
    bb.set("nearBall", static_cast<double>(nearBall));
    bb.set("nearBig", static_cast<double>(nearBig));
    bb.set("spread", static_cast<double>(spread));
    bb.set("chased", chaser != nullptr);
    bb.set("marked", me.linkId != 0);
    bb.set("heatMax", static_cast<double>(MINA_HEAT_MAX));
    // The rework (MINA_KIT.md): energy for Kick; an execute to Penalty
    // (the mark first, else the lowest below 40% in reach); Penalty's
    // primed target and whether a blast would catch it; Stick's ramp; how
    // many a Scatter Shot fan would find; how many Call for It would pass.
    bb.set("energy", static_cast<double>(me.kitMeter));
    const Enemy *exec = nullptr;
    int fan = 0, callHits = 0;
    const float aimA =
        target ? std::atan2(target->y - me.y, target->x - me.x) : 0.0f;
    const bool bigAway = big && dist(me.x, me.y, me.propX, me.propY) > 1.0f;
    auto onPath = [&](float x0, float y0, const Enemy &e) {
      const float vx = me.x - x0, vy = me.y - y0;
      const float len2 = vx * vx + vy * vy;
      if (len2 < 1.0f) return false;
      float u = ((e.x - x0) * vx + (e.y - y0) * vy) / len2;
      u = std::clamp(u, 0.0f, 1.0f);
      return dist(e.x, e.y, x0 + vx * u, y0 + vy * u) <= 30.0f + e.radius;
    };
    for (const auto &[id, e] : enemies) {
      if (!hostile(e)) continue;
      const float d = dist(me.x, me.y, e.x, e.y);
      // The execute: the one with the most health left below 40%. It is
      // the one most likely to live through Penalty (so a Detonate can
      // cash the prime), and if none will, the one it overkills least.
      if (d <= 560.0f && e.health < MINA_EXECUTE_BELOW * e.maxHealth) {
        if (!exec || e.health > exec->health) exec = &e;
      }
      if (target && d <= 450.0f) {
        float da = std::atan2(e.y - me.y, e.x - me.x) - aimA;
        while (da > 3.14159f) da -= 6.28318f;
        while (da < -3.14159f) da += 6.28318f;
        if (std::fabs(da) <= 0.5f) fan++;
      }
      if ((ball == MINA_BALL_STUCK || ball == MINA_BALL_GROUND ||
           ball == MINA_BALL_FLYING) &&
          onPath(bx, by, e))
        callHits++;
      if (bigAway && onPath(me.propX, me.propY, e)) callHits++;
    }
    bb.set("execAvail", exec != nullptr);
    bb.set("execMarked", exec != nullptr && exec->id == me.linkId);
    bb.set("execHp",
           static_cast<double>(
               exec ? exec->health / std::max(1.0f, exec->maxHealth) : 1.0f));
    // Penalty's execute now, from the ball's Heat (base numbers; amps and
    // crits come on top, hence the 20% headroom). execSurvives: the target
    // lives through it, so a Detonate can still cash the prime (early in
    // the window). execOverkill: the share of Penalty that would be wasted
    // past the target's last health (late in the window).
    const float penalty =
        (MINA_PENALTY_DAMAGE +
         MINA_PENALTY_PER_HEAT * (ball == MINA_BALL_GONE ? 0 : heat)) *
        MINA_EXECUTE_MULT;
    bb.set("penaltyDamage", static_cast<double>(penalty));
    bb.set("execSurvives", exec != nullptr && exec->health > 1.2f * penalty);
    bb.set("execOverkill",
           static_cast<double>(
               exec ? std::max(0.0f, penalty - exec->health) / penalty : 1.0f));
    hero->aims["exec"] =
        exec ? std::make_pair(exec->x, exec->y) : hero->aims["target"];
    bool primedInBlast = false, primedInBig = false;
    auto primedIt = enemies.find(me.kitTarget);
    const bool primed = me.kitTarget != 0 && me.kitTimer[0] > 0.0f &&
                        primedIt != enemies.end() && hostile(primedIt->second);
    if (primed) {
      const Enemy &p = primedIt->second;
      primedInBlast =
          ball != MINA_BALL_GONE &&
          Ground::dist(p.x, p.y, bx, by) <= MINA_BLAST_RADIUS +
                                        MINA_BLAST_RADIUS_PER_HEAT * heat +
                                        p.radius * 0.5f;
      primedInBig = bigAway && Ground::dist(p.x, p.y, me.propX, me.propY) <=
                                   bigR + p.radius * 0.5f;
    }
    bb.set("primed", primed);
    bb.set("primedInBlast", primedInBlast);
    bb.set("primedInBig", primedInBig);
    bb.set("ramp", static_cast<double>(me.kitTimer[1]));
    bb.set("bigRamp", static_cast<double>(me.kitTimer[2]));
    bb.set("fan", static_cast<double>(fan));
    bb.set("callHits", static_cast<double>(callHits));
    hero->aims["ball"] = {bx, by};
    hero->aims["bigOne"] = {me.propX, me.propY};
    if (chaser)
      hero->aims["chaser"] = {chaser->x, chaser->y};
    else
      hero->aims["chaser"] = hero->aims["target"];
  }

  if (me.characterId == Arena::CharacterId::Isaac) {
    // ISAAC_KIT.md. The patient: the most hurt ally in heal range (him
    // too). The lantern: planted where the ranged crew stands (lanternSpot),
    // so Kindle reaches the most of them; see fightSpot.
    auto frac = [](const Player &p) {
      return p.health / std::max(1.0f, p.maxHealth);
    };
    const Player *patient = nullptr;
    int hurtNear = 0, hurtInLight = 0;
    const float lx = me.kitX, ly = me.kitY;
    const float tickS = 1.0f / 60.0f;
    for (const auto &[id, p] : players) {
      if (p.isDead() || p.characterId == 0)
        continue;
      const float d = dist(me.x, me.y, p.x, p.y);
      if (frac(p) < 0.8f) {
        if (d <= ISAAC_HEAL_RANGE)
          hurtNear++;
        if (lit(lx, ly, p.x, p.y, Arena::Tuning::PLAYER_RADIUS))
          hurtInLight++;
      }
      if (d <= ISAAC_HEAL_RANGE && (!patient || frac(p) < frac(*patient)))
        patient = &p;
      // Damage taken a second, smoothed (heals only lower it to zero).
      auto last = hero->lastHp.find(id);
      const float lost =
          last == hero->lastHp.end() ? 0.0f : std::max(0.0f, last->second - p.health);
      float &rate = hero->dps[id];
      rate += (lost / tickS - rate) * (tickS / 2.0f);
      hero->lastHp[id] = p.health;
      float &saved = hero->savedMs[id];
      saved = std::max(0.0f, saved - tickS * 1000.0f);
      float &cleansed = hero->cleansedMs[id];
      cleansed = std::max(0.0f, cleansed - tickS * 1000.0f);
      float &hallowed = hero->hallowedMs[id];
      hallowed = std::max(0.0f, hallowed - tickS * 1000.0f);
    }
    // The ally in most danger: the shortest time to death in reach. The
    // tank and Isaac himself count a little sooner (losing either wipes).
    const Player *danger = nullptr;
    float dangerTtd = 1e9f;
    for (const auto &[id, p] : players) {
      if (p.isDead() || p.characterId == 0 ||
          dist(me.x, me.y, p.x, p.y) > ISAAC_HEAL_RANGE)
        continue;
      float ttd = p.health / std::max(1.0f, hero->dps[id]);
      if (id == tank || id == me.id)
        ttd *= 0.8f;
      if (ttd < dangerTtd) {
        dangerTtd = ttd;
        danger = &p;
      }
    }
    hero->dangerId = danger ? danger->id : 0;
    // What is about to land: every telegraphed attack winding up, booked
    // to the heroes it will hit (a swing on its target; Sweeping Breath on
    // everyone in its cone; Blood Toll on everyone in reach). The spike:
    // the ally in reach for whom it is the biggest share of what they have
    // left, counted only when it is a real blow (a fifth of a health bar
    // or more), so Isaac can answer it before it lands.
    namespace Inst = Arena::Tuning::Inst;
    std::unordered_map<uint32_t, float> incoming, landIn;
    for (const auto &[eid, e] : enemies) {
      if (!hostile(e) || e.state != EnemyState::Attack || e.windupMs <= 0.0f)
        continue;
      float mult = 1.0f;
      if (e.mob != Arena::InstanceMob::None) {
        const float base = Arena::instanceMobDef(e.mob).damage;
        if (base > 0.0f)
          mult = e.damage / base;
      }
      auto book = [&](uint32_t pid, float dmg) {
        incoming[pid] += dmg;
        auto l = landIn.find(pid);
        landIn[pid] = l == landIn.end() ? e.windupMs : std::min(l->second, e.windupMs);
      };
      if (e.special == 1) {
        const float fx = std::cos(e.faceAngle), fy = std::sin(e.faceAngle);
        for (const auto &[pid, p] : players) {
          if (p.isDead() || p.characterId == 0)
            continue;
          if (Ground::inCone(e.x, e.y, fx, fy, Inst::BREATH_RANGE,
                             Inst::BREATH_HALF_DEG * Ground::PI / 180.0f, p.x,
                             p.y, PLAYER_RADIUS, 10.0f))
            book(pid, Inst::BREATH_DAMAGE * mult);
        }
      } else if (e.special == 2) {
        for (const auto &[pid, p] : players) {
          if (!p.isDead() && p.characterId != 0 &&
              Ground::inCircle(e.x, e.y, Inst::TOLL_RANGE, p.x, p.y, PLAYER_RADIUS))
            book(pid, Inst::TOLL_DAMAGE * mult);
        }
      } else if (e.special == 3) {
        // Unstable Pulse: everyone within its reach.
        for (const auto &[pid, p] : players) {
          if (!p.isDead() && p.characterId != 0 &&
              Ground::inCircle(e.x, e.y, Inst::PULSE_RADIUS, p.x, p.y, PLAYER_RADIUS))
            book(pid, Inst::PULSE_DAMAGE);
        }
      } else if (e.targetPlayerId != 0) {
        book(e.targetPlayerId, e.damage * (e.heavyBlow ? 2.0f : 1.0f));
      }
    }
    // A boss's telegraphs that have not landed: Piston Stomp (everyone),
    // Rivet Spray and Oil Slick (whoever is in the cone). The healer reads
    // them too (instance 0 tuning, 2026-12-13: Isaac used to die first to a
    // Stomp and a Spray together, having seen neither coming).
    for (const auto &[eid, e] : enemies) {
      if (!e.isBoss() || e.state == EnemyState::Dead)
        continue;
      const float rate = (e.boss.overclocked ? Inst::JUG_OVERCLOCK_DAMAGE : 1.0f) *
                         (e.boss.overdrive ? Inst::JUG_OVERDRIVE_DAMAGE : 1.0f);
      for (const Enemy::Boss::Tell &t : e.boss.tells) {
        if (t.windupMs <= 0.0f)
          continue;
        const float dmg = (t.kind == 3   ? Inst::JUG_STOMP_DAMAGE
                           : t.kind == 1 ? Inst::JUG_SPRAY_DAMAGE
                                         : Inst::JUG_SLICK_DAMAGE) *
                          rate;
        for (const auto &[pid, p] : players) {
          if (p.isDead() || p.characterId == 0)
            continue;
          if (t.kind != 3 &&
              !Ground::inCone(t.shape.x, t.shape.y, t.shape.dirX, t.shape.dirY,
                              t.shape.radius,
                              t.shape.halfAngleDeg * Ground::PI / 180.0f, p.x,
                              p.y, PLAYER_RADIUS, 10.0f))
            continue;
          incoming[pid] += dmg;
          auto l = landIn.find(pid);
          landIn[pid] = l == landIn.end() ? t.windupMs : std::min(l->second, t.windupMs);
        }
      }
    }
    const Player *spike = nullptr;
    float spikePct = 0.0f;
    int spikeCount = 0, spikeInLight = 0;
    for (const auto &[pid, amount] : incoming) {
      auto it = players.find(pid);
      if (it == players.end() || it->second.isDead())
        continue;
      const Player &p = it->second;
      if (amount < 0.2f * p.maxHealth)
        continue;
      spikeCount++;
      if (me.linkId == 0 && lit(me.kitX, me.kitY, p.x, p.y, Arena::Tuning::PLAYER_RADIUS))
        spikeInLight++;
      if (dist(me.x, me.y, p.x, p.y) > ISAAC_HEAL_RANGE)
        continue;
      const float pct = amount / std::max(1.0f, p.health + p.shield);
      if (pct > spikePct) {
        spikePct = pct;
        spike = &p;
      }
    }
    // How many enemies are on each ally (a pack on the tank: share it).
    std::unordered_map<uint32_t, int> attackers;
    for (const auto &[eid, e] : enemies) {
      if (hostile(e) && e.targetPlayerId != 0 &&
          (e.state == EnemyState::Attack || e.state == EnemyState::Chase))
        attackers[e.targetPlayerId]++;
    }
    // What Mending can cleanse (a debuff whose opposite is not a debuff;
    // Doomed blocks it), as a share of the ally's health: Wound and Poison
    // count what they will tick away (up to 6 s), every other cleansable
    // stack 4%. A Wound the tank carries from every swing is small against
    // his bar; three Poison stacks on Zephyr are not. The worst in reach,
    // and how many in the lantern's light carry some.
    auto dirt = [&](uint32_t pid) {
      if (!effects)
        return 0.0f;
      auto pit = players.find(pid);
      if (pit == players.end() || pit->second.maxHealth <= 0.0f)
        return 0.0f;
      // Mending stays on an ally for 10 s and purifies them every second:
      // nothing to add while it is on them.
      if (hero->cleansedMs[pid] > 0.0f)
        return 0.0f;
      const ActiveEffects &fx = effects->getPlayerEffects(pid);
      if (fx.hasEffect(EffectType::Doomed))
        return 0.0f;
      float score = 0.0f;
      for (const EffectInstance &ef : fx.effects) {
        const EffectDefinition &def = EffectRegistry::get(ef.type);
        if (def.category != EffectCategory::Debuff || !def.hasOpposite ||
            EffectRegistry::getCategory(def.oppositeEffect) == EffectCategory::Debuff)
          continue;
        if (ef.type == EffectType::Wound || ef.type == EffectType::Poison) {
          const float secs = std::min(6.0f, ef.remainingDuration / 1000.0f);
          score += def.baseIntensity * static_cast<float>(ef.stacks) * secs /
                   pit->second.maxHealth;
        } else {
          score += 0.04f * static_cast<float>(ef.stacks);
        }
      }
      return score;
    };
    const Player *dirty = nullptr;
    float dirtiest = 0.0f;
    int dirtyInLight = 0;
    for (const auto &[pid, p] : players) {
      if (p.isDead() || p.characterId == 0)
        continue;
      const float d = dirt(pid);
      if (d <= 0.0f)
        continue;
      // In the light, a cleanse worth a Kindle: 8% of a bar or more.
      if (d >= 0.08f && me.linkId == 0 &&
          lit(me.kitX, me.kitY, p.x, p.y, Arena::Tuning::PLAYER_RADIUS))
        dirtyInLight++;
      if (dist(me.x, me.y, p.x, p.y) <= ISAAC_HEAL_RANGE && d > dirtiest) {
        dirtiest = d;
        dirty = &p;
      }
    }
    // The lantern's reach: enemies in its light (a Benediction or Kindle
    // burns them), and what a Kindle would heal now.
    int enemiesInLight = 0;
    if (me.linkId == 0) {
      for (const auto &[eid, e] : enemies) {
        if (hostile(e) && lit(me.kitX, me.kitY, e.x, e.y, e.radius))
          enemiesInLight++;
      }
    }
    float kindleHeal = 0.0f;
    for (const auto &[pid, p] : players) {
      if (p.isDead() || p.characterId == 0 ||
          !lit(me.kitX, me.kitY, p.x, p.y, Arena::Tuning::PLAYER_RADIUS))
        continue;
      kindleHeal += std::min(me.propX, std::max(0.0f, p.maxHealth - p.health));
    }
    // Where the lantern should stand (a human, 2026-12-09). Candidates:
    // each ally, each enemy, the midpoint of every ally and enemy, and where
    // it stands now; only those he can throw it to (on the ground: the
    // pilot names no crewmate, so it does not go on a back). Two scores:
    //  - kindleAt: what a Kindle there does now. Its Light on each ally, up
    //    to what they miss; a stored Sanctuary or Last Light, half a bar on
    //    each hurt ally; a stored cleanse, a fifth of a bar on each dirty
    //    one; and a third of the damage it burns into enemies.
    //  - restAt: where it waits between Kindles. Overheal fills it from
    //    anywhere, so what counts is a Benediction cast on it: one point per
    //    enemy it burns, and half a point per ally (more when hurt) the next
    //    Kindle reaches.
    // Lantern is off the GCD and instant, and so is Kindle: moving it to
    // the Kindle spot and Kindling there are one motion, a tick apart.
    const bool storedSave =
        (me.kitMode & (ISAAC_STORED_SANCTUARY_BIT | ISAAC_STORED_LAST_LIGHT_BIT)) != 0;
    const bool storedCleanse = (me.kitMode & ISAAC_STORED_CLEANSE_BIT) != 0;
    auto kindleAt = [&](float x, float y) {
      float v = 0.0f;
      for (const auto &[pid, p] : players) {
        if (p.isDead() || p.characterId == 0 || !lit(x, y, p.x, p.y, Arena::Tuning::PLAYER_RADIUS))
          continue;
        v += std::min(me.propX, std::max(0.0f, p.maxHealth - p.health));
        if (storedSave && frac(p) < 0.8f)
          v += 0.5f * p.maxHealth;
        if (storedCleanse && dirt(pid) >= 0.04f)
          v += 0.2f * p.maxHealth;
      }
      for (const auto &[eid, e] : enemies) {
        if (hostile(e) && lit(x, y, e.x, e.y, e.radius))
          v += ISAAC_KINDLE_SMITE_SHARE * me.propX / 3.0f;
      }
      return v;
    };
    auto restAt = [&](float x, float y) {
      float v = 0.0f;
      for (const auto &[eid, e] : enemies) {
        if (hostile(e) && lit(x, y, e.x, e.y, e.radius))
          v += 1.0f;
      }
      for (const auto &[pid, p] : players) {
        if (!p.isDead() && p.characterId != 0 &&
            lit(x, y, p.x, p.y, Arena::Tuning::PLAYER_RADIUS))
          v += 0.5f + 2.0f * (1.0f - frac(p));
      }
      return v;
    };
    std::vector<std::pair<float, float>> cands;
    std::vector<std::pair<float, float>> crewAt, foesAt;
    for (const auto &[pid, p] : players) {
      if (!p.isDead() && p.characterId != 0)
        crewAt.emplace_back(p.x, p.y);
    }
    for (const auto &[eid, e] : enemies) {
      if (hostile(e) && dist(e.x, e.y, me.x, me.y) <= ISAAC_LANTERN_REACH + ISAAC_LANTERN_RADIUS)
        foesAt.emplace_back(e.x, e.y);
    }
    cands.insert(cands.end(), crewAt.begin(), crewAt.end());
    cands.insert(cands.end(), foesAt.begin(), foesAt.end());
    for (const auto &a : crewAt)
      for (const auto &b : foesAt)
        cands.emplace_back(0.5f * (a.first + b.first), 0.5f * (a.second + b.second));
    const float lanternX = me.kitX, lanternY = me.kitY;
    const float kindleHere = kindleAt(lanternX, lanternY);
    const float restHere = me.linkId == 0 ? restAt(lanternX, lanternY) : -1.0f;
    float kindleBest = kindleHere, restBest = restHere;
    std::pair<float, float> kindleSpot{lanternX, lanternY}, restSpot{lanternX, lanternY};
    for (const auto &c : cands) {
      if (dist(me.x, me.y, c.first, c.second) > ISAAC_LANTERN_REACH - 10.0f)
        continue;
      const float k = kindleAt(c.first, c.second);
      if (k > kindleBest) {
        kindleBest = k;
        kindleSpot = c;
      }
      const float r = restAt(c.first, c.second);
      if (r > restBest) {
        restBest = r;
        restSpot = c;
      }
    }
    // What a Kindle must do to be worth its 10 s: most of the Light it
    // holds; anything at all once the Light is about to spill over the cap;
    // a little with a save or cleanse stored (spend those where they land).
    const float kindleNeed =
        storedSave || storedCleanse ? 40.0f
        : me.propX >= 0.9f * ISAAC_LIGHT_MAX ? 20.0f
                                    : std::max(40.0f, 0.6f * me.propX);
    // Banked cleanse (a human, 2026-12-09): with Kindle up and two or more
    // allies a Mending would help, one Mending into the lantern and a Kindle
    // cleanse them all, so the GCDs that saves go back to Benediction.
    // dirtyGroup: the most such allies one lantern spot he can throw it to
    // reaches (where it stands now counts first).
    // Only an ally with more than 4 debuffs (cleansable stacks) is worth a
    // Mending; fewer, he heals through them (a human, 2026-12-10).
    auto heavy = [&](uint32_t pid) {
      return hero->cleansedMs[pid] <= 0.0f && debuffStacks(pid) > 4;
    };
    auto dirtyAt = [&](float x, float y) {
      int n = 0;
      for (const auto &[pid, p] : players) {
        if (!p.isDead() && p.characterId != 0 &&
            lit(x, y, p.x, p.y, Arena::Tuning::PLAYER_RADIUS) && heavy(pid))
          n++;
      }
      return n;
    };
    int dirtyGroup = me.linkId == 0 ? dirtyAt(lanternX, lanternY) : 0;
    std::pair<float, float> dirtySpot{lanternX, lanternY};
    for (const auto &c : cands) {
      if (dist(me.x, me.y, c.first, c.second) > ISAAC_LANTERN_REACH - 10.0f)
        continue;
      const int n = dirtyAt(c.first, c.second);
      if (n > dirtyGroup) {
        dirtyGroup = n;
        dirtySpot = c;
      }
    }
    hero->aims["dirtySpot"] = dirtySpot;
    bb.set("dirtyGroup", static_cast<double>(dirtyGroup));
    bb.set("dirtyHere", static_cast<double>(me.linkId == 0 ? dirtyAt(lanternX, lanternY) : 0));
    // Benediction on the lantern as the bread and butter (a human,
    // 2026-12-09): when Kindle comes back, how long a Benediction would
    // take now (Devotion cuts it, Dawn makes it instant), and whether Kindle
    // is back by the time it lands (Kindle, off the GCD, empties the lantern
    // mid-cast so the Benediction's Light fits).
    const bool dawnUp = (me.kitMode & ISAAC_DAWN_BIT) != 0;
    const float kindleIn = me.cooldownMs[10] / 1000.0f;
    const float beneCast =
        dawnUp ? 0.0f : 2.5f * std::max(0.0f, 1.0f - me.propY / ISAAC_DEVOTION_MAX);
    bb.set("dawnUp", dawnUp);
    // Someone getting hurt out of his reach (under 90%, or 3+ debuff
    // stacks: Wound and Poison stack fast): he walks to them (the healer post), so no long cast
    // that roots him first (a human, 2026-12-10).
    bool reachNeeded = false;
    for (const auto &[pid, p] : players) {
      if (pid == me.id || p.isDead() || p.characterId == 0)
        continue;
      if (dist(me.x, me.y, p.x, p.y) <= ISAAC_HEAL_RANGE)
        continue;
      if (p.health / std::max(1.0f, p.maxHealth) < 0.9f || debuffStacks(pid) >= 3)
        reachNeeded = true;
    }
    bb.set("reachNeeded", reachNeeded);
    bb.set("kindleIn", static_cast<double>(kindleIn));
    bb.set("kindleBy", kindleIn <= beneCast + 0.2f);
    // A Mending is on its way into the lantern, or one should be (an ally
    // a Mending would help, nothing banked yet): Kindle waits for it, or
    // it spends its 10 s without the cleanse.
    bb.set("bankPending",
           (me.castSlot == 2 && me.kitTarget == 0) ||
               (dirtyGroup >= 1 && !storedCleanse && me.resource >= 10.0f &&
                me.cooldownMs[2] <= 0.0f));
    hero->aims["kindleSpot"] = kindleSpot;
    hero->aims["restSpot"] = restSpot;
    bb.set("kindleHere", static_cast<double>(kindleHere));
    bb.set("kindleBest", static_cast<double>(kindleBest));
    bb.set("kindleNeed", static_cast<double>(kindleNeed));
    bb.set("restHere", static_cast<double>(restHere));
    bb.set("restBest", static_cast<double>(restBest));
    bb.set("restMove", static_cast<double>(
        dist(restSpot.first, restSpot.second, lanternX, lanternY)));
    const Player *tankP = nullptr;
    if (tank != 0) {
      auto t = players.find(tank);
      if (t != players.end() && !t->second.isDead())
        tankP = &t->second;
    }
    float spotX = 0.0f, spotY = 0.0f;
    const bool hasSpot = lanternSpot(spotX, spotY);
    bb.set("mana", static_cast<double>(me.resource));
    bb.set("light", static_cast<double>(me.propX));
    bb.set("devotion", static_cast<double>(me.propY));
    bb.set("pf", static_cast<double>(patient ? frac(*patient) : 1.0f));
    bb.set("patientOther", patient && patient->id != me.id);
    bb.set("tankHp", static_cast<double>(tankP ? frac(*tankP) : 1.0f));
    // His Hallowing is still on the tank (a new one would replace it and
    // waste what is left of it).
    bb.set("tankHallowed", tankP && hero->hallowedMs[tankP->id] > 0.0f);
    // Hallowing's second charge: the most hurt crewmate in reach, other
    // than the tank, without one of his Hallowings on them.
    const Player *hallowAlly = nullptr;
    for (const auto &[pid, p] : players) {
      if (p.isDead() || p.characterId == 0 || pid == tank || hero->hallowedMs[pid] > 0.0f ||
          dist(me.x, me.y, p.x, p.y) > ISAAC_HEAL_RANGE)
        continue;
      if (!hallowAlly || frac(p) < frac(*hallowAlly))
        hallowAlly = &p;
    }
    bb.set("hallowAllyHp", static_cast<double>(hallowAlly ? frac(*hallowAlly) : 1.0f));
    bb.set("hallowCharges", static_cast<double>((me.kitMode & ISAAC_HALLOW_MASK) >> ISAAC_HALLOW_SHIFT));
    if (hallowAlly) {
      hero->aims["hallowAlly"] = {hallowAlly->x, hallowAlly->y};
      hero->aimAlly["hallowAlly"] = hallowAlly->id;
    } else {
      hero->aims["hallowAlly"] = hero->aims["self"];
    }
    bb.set("tankInReach",
           tankP && dist(me.x, me.y, tankP->x, tankP->y) <= ISAAC_HEAL_RANGE);
    bb.set("hurtNear", static_cast<double>(hurtNear));
    bb.set("ttd", static_cast<double>(std::min(dangerTtd, 99.0f)));
    bb.set("dangerTank", danger && danger->id == tank);
    bb.set("dangerOther", danger && danger->id != me.id);
    bb.set("dangerSelf", danger && danger->id == me.id);
    bb.set("dangerHp", static_cast<double>(danger ? frac(*danger) : 1.0f));
    bb.set("dangerSaved", danger && hero->savedMs[danger->id] > 0.0f);
    // The heal he is casting is on the ally in danger (Answered Prayer
    // arms that heal: on anyone else it saves no one).
    bb.set("castOnDanger", danger && me.castSlot >= 0 && me.kitTarget == danger->id);
    // The heal he would start goes to the one in danger anyway.
    bb.set("dangerPatient", danger && patient && danger->id == patient->id);
    bb.set("spike", spike != nullptr && hero->savedMs[spike->id] <= 0.0f);
    // Rekindle (his battle rez): a fallen crewmate whose soul is not spent,
    // that he reaches or the lantern's light falls on. The tank first.
    const Player *fallen = nullptr;
    bool fallenReach = false;
    for (const auto &[pid, p] : players) {
      if (pid == me.id || p.characterId == 0 || !p.isDead() || p.soulSpent)
        continue;
      const bool reach =
          dist(me.x, me.y, p.x, p.y) <= ISAAC_HEAL_RANGE - 20.0f ||
          Ground::dist(lx, ly, p.x, p.y) <= ISAAC_LANTERN_RADIUS - 20.0f;
      const bool better = !fallen || (reach && !fallenReach) ||
                          (reach == fallenReach && pid == tank);
      if (better) {
        fallen = &p;
        fallenReach = reach;
      }
    }
    bb.set("fallen", fallen != nullptr);
    bb.set("fallenReach", fallenReach);
    // Out of reach, but the lantern can be set down on them.
    bb.set("fallenLanternable", fallen && !fallenReach &&
                                    dist(me.x, me.y, fallen->x, fallen->y) <=
                                        ISAAC_LANTERN_REACH - 20.0f);
    if (fallen) {
      hero->aims["fallen"] = {fallen->x, fallen->y};
      hero->aimAlly["fallen"] = fallen->id;
    } else {
      hero->aims["fallen"] = hero->aims["self"];
    }
    bb.set("spikePct", static_cast<double>(spikePct));
    bb.set("spikeOfMax", static_cast<double>(
        spike ? incoming[spike->id] / std::max(1.0f, spike->maxHealth) : 0.0f));
    // Could Isaac stand the hit himself? Intercession makes the blow his: not
    // when it, with whatever else is on him, would put him down (instance 0
    // tuning, 2026-12-13: he used to leap into a Sweeping Breath and die
    // first in every crew that lost anyone).
    {
      const float onMe = incoming.count(me.id) ? incoming[me.id] : 0.0f;
      const float onThem = spike ? incoming[spike->id] : 0.0f;
      bb.set("spikeSurvivable",
             spike && (me.health + me.shield) - onMe > 2.0f * onThem);
    }
    bb.set("spikeIn", static_cast<double>(spike ? landIn[spike->id] / 1000.0f : 99.0f));
    bb.set("spikeTank", spike && spike->id == tank);
    bb.set("spikeSelf", spike && spike->id == me.id);
    bb.set("spikeOther", spike && spike->id != tank && spike->id != me.id);
    bb.set("spikeCount", static_cast<double>(spikeCount));
    bb.set("spikeInLight", static_cast<double>(spikeInLight));
    bb.set("tankAttackers", static_cast<double>(tank ? attackers[tank] : 0));
    bb.set("dirt", static_cast<double>(dirtiest));
    bb.set("dirtOnDanger", static_cast<double>(danger ? dirt(danger->id) : 0.0f));
    bb.set("dirtyInLight", static_cast<double>(dirtyInLight));
    bb.set("cleanseStored", (me.kitMode & ISAAC_STORED_CLEANSE_BIT) != 0);
    bb.set("enemiesInLight", static_cast<double>(enemiesInLight));
    bb.set("lanternDown", me.linkId == 0);
    bb.set("lanternInReach", me.linkId == 0 &&
                                 dist(me.x, me.y, me.kitX, me.kitY) <= ISAAC_HEAL_RANGE - 20.0f);
    bb.set("kindleHeal", static_cast<double>(kindleHeal));
    bb.set("lanternHolds",
           (me.kitMode & (ISAAC_STORED_SANCTUARY_BIT | ISAAC_STORED_LAST_LIGHT_BIT)) != 0);
    bb.set("dangerInLight", danger && me.linkId == 0 &&
                                lit(lx, ly, danger->x, danger->y, Arena::Tuning::PLAYER_RADIUS));
    bb.set("hurtInLight", static_cast<double>(hurtInLight));
    bb.set("stored", (me.kitMode & (ISAAC_STORED_SANCTUARY_BIT |
                                    ISAAC_STORED_LAST_LIGHT_BIT)) != 0);
    bb.set("prayer", (me.kitMode & ISAAC_PRAYER_BIT) != 0);
    bb.set("lanternFar", hasSpot && dist(lx, ly, spotX, spotY) > 180.0f &&
                             dist(me.x, me.y, spotX, spotY) <= 480.0f);
    if (patient)
      hero->aimAlly["patient"] = patient->id;
    hero->aims["patient"] = patient ? std::make_pair(patient->x, patient->y)
                                    : hero->aims["self"];
    if (tankP)
      hero->aimAlly["tank"] = tankP->id;
    hero->aims["tank"] = tankP ? std::make_pair(tankP->x, tankP->y)
                               : hero->aims["self"];
    hero->aims["lanternSpot"] = {spotX, spotY};
    if (danger)
      hero->aimAlly["danger"] = danger->id;
    hero->aims["danger"] = danger ? std::make_pair(danger->x, danger->y)
                                  : hero->aims["self"];
    if (spike)
      hero->aimAlly["spike"] = spike->id;
    hero->aims["spike"] = spike ? std::make_pair(spike->x, spike->y)
                                : hero->aims["self"];
    if (dirty)
      hero->aimAlly["dirty"] = dirty->id;
    hero->aims["dirty"] = dirty ? std::make_pair(dirty->x, dirty->y)
                                : hero->aims["self"];
    hero->aims["lantern"] = {lx, ly};
  }

  input.buttons = 0;
  input.hoverAllyId = 0;
  input.aimX = hero->aims["target"].first;
  input.aimY = hero->aims["target"].second;
  hero->tree->tickExactlyOnce();
  // Palm of Light, his auto-attack, swings by itself between casts. On a
  // hurt ally in reach it heals them and pays more mana than on an enemy,
  // so he weaves it into the crew: the most hurt ally Palm reaches, if any
  // is missing a Palm's worth (4%). Otherwise the pilot's enemy target.
  if (me.characterId == Arena::CharacterId::Isaac) {
    const float reach = Arena::attackRange(me.characterId, me.resource) +
                        Arena::Tuning::PLAYER_RADIUS + Arena::Tuning::ATTACK_RANGE_SLACK;
    const Player *palm = nullptr;
    for (const auto &[pid, p] : players) {
      if (pid == me.id || p.isDead() || p.characterId == 0 || p.maxHealth <= 0.0f ||
          p.health > 0.96f * p.maxHealth || dist(me.x, me.y, p.x, p.y) > reach)
        continue;
      if (!palm || p.health / p.maxHealth < palm->health / palm->maxHealth)
        palm = &p;
    }
    if (palm) {
      input.attackTargetId = palm->id;
      input.controlFlags |= ControlFlags::TargetAlly;
    } else {
      input.controlFlags &= static_cast<uint8_t>(~ControlFlags::TargetAlly);
    }
  }
  if (!hero->lastCast.empty()) {
    trace[me.id].lastCast = hero->lastCast;
    trace[me.id].lastSlot = hero->lastCastSlot;
  }
  // A save spent on someone covers them for 4 s: the next danger gets the
  // next tool, not a second one on the same ally.
  if (me.characterId == Arena::CharacterId::Isaac && hero->dangerId != 0 &&
      (hero->lastCast == "Last Light" || hero->lastCast == "Sanctuary" ||
       hero->lastCast == "Martyr's Vow" || hero->lastCast == "Answered Prayer")) {
    hero->savedMs[hero->dangerId] = 4000.0f;
  }
  // A Hallowing (instant) lasts 10 s: leave its ally that long.
  if (me.characterId == Arena::CharacterId::Isaac &&
      hero->lastCast.rfind("Hallowing", 0) == 0) {
    auto a = hero->aimAlly.find(hero->lastAim);
    if (a != hero->aimAlly.end())
      hero->hallowedMs[a->second] = 10000.0f;
  }
  // Mending reaches allies only through a Kindle with one banked (a
  // human, 2026-12-10), and stays on them 10 s: leave them that long.
  if (me.characterId == Arena::CharacterId::Isaac &&
      hero->lastCast.rfind("Kindle", 0) == 0 &&
      (me.kitMode & Arena::Tuning::ISAAC_STORED_CLEANSE_BIT) != 0) {
    for (const auto &[pid, p] : players) {
      if (!p.isDead() && p.characterId != 0 &&
          lit(me.kitX, me.kitY, p.x, p.y, Arena::Tuning::PLAYER_RADIUS))
        hero->cleansedMs[pid] = 10000.0f;
    }
  }
  // A save spent before a blow lands covers its target the same way.
  if (me.characterId == Arena::CharacterId::Isaac &&
      (hero->lastCast.rfind("Sanctuary (before", 0) == 0 ||
       hero->lastCast.rfind("Intercession", 0) == 0 ||
       hero->lastCast.rfind("Martyr's Vow (before", 0) == 0)) {
    for (const auto &[pid, p] : players) {
      if (dist(p.x, p.y, hero->aims["spike"].first, hero->aims["spike"].second) < 1.0f)
        hero->savedMs[pid] = 4000.0f;
    }
    // Only the one it went on: whoever is in danger now may be someone
    // else, and still needs a save of their own.
  }
  return true;
}

// ---------------------------------------------------------------------------
// Objectives
// ---------------------------------------------------------------------------

namespace {

// What the crew knows how to do. Outposts are cleared by killing their camp
// inside the ring; the others take one hero on an interact timer.
bool crewCanDo(ObjectiveType type) {
  return type == ObjectiveType::DerelictTurret ||
         type == ObjectiveType::CaptureOutpost ||
         type == ObjectiveType::DigPitTrap;
}

bool needsWorker(ObjectiveType type) {
  return type != ObjectiveType::CaptureOutpost;
}

bool canRepair(const Player &p) {
  return p.scrapCarried >= Arena::Tuning::TURRET_REPAIR_SCRAP;
}

} // namespace

const Objective *CrewBrain::currentObjective() const {
  if (!objectiveSystem || objective == 0)
    return nullptr;
  const Objective *o = objectiveSystem->getObjective(objective);
  return o && o->state != ObjectiveState::Completed ? o : nullptr;
}

void CrewBrain::chooseObjective() {
  const Players &players = *world->players;
  const Enemies &enemies = *world->enemies;
  const MatchStatePacket &match = *world->match;
  if (!objectiveSystem ||
      static_cast<Arena::MatchPhase>(match.phase) != Arena::MatchPhase::Round) {
    objective = worker = 0;
    return;
  }
  const Player &a = players.at(anchor);
  const auto &working = objectiveSystem->getPlayerInteractions();
  // Re-picked twice a second (paths are not free on the big planet); in
  // between, the current one stands while it is still to do.
  objectiveCheckMs -= world->dtMs;
  if (objectiveCheckMs > 0.0f) {
    if (objective != 0 && !currentObjective())
      objective = worker = 0;
    return;
  }
  objectiveCheckMs = 500.0f;
  auto guarded = [&](const Objective &o) {
    for (const auto &[id, e] : enemies) {
      if (hostile(e) && dist(e.x, e.y, o.x, o.y) < o.radius + 250.0f)
        return true;
    }
    return false;
  };
  bool someoneCanRepair = false;
  for (const auto &[id, p] : players) {
    if (crewHero(p) && isCpu(id) && canRepair(p))
      someoneCanRepair = true;
  }

  const Objective *best = nullptr;
  float bestScore = -1e9f;
  for (const Objective &o : objectiveSystem->getObjectives()) {
    if (o.state == ObjectiveState::Completed || !crewCanDo(o.type) ||
        bannedObjectives.count(o.id))
      continue;
    if (o.state != ObjectiveState::Inactive &&
        o.state != ObjectiveState::InProgress) {
      continue;
    }
    const bool started =
        std::any_of(working.begin(), working.end(),
                    [&](const auto &w) { return w.second == o.id; });
    // An outpost is its camp: nothing to do once no enemy stands there.
    if (o.type == ObjectiveType::CaptureOutpost && !guarded(o))
      continue;
    if (o.type == ObjectiveType::DerelictTurret && !started &&
        o.state == ObjectiveState::Inactive && !someoneCanRepair) {
      continue; // nobody carries the scrap for it
    }
    // A human already at work on one: the crew comes and covers them.
    if (human != 0) {
      auto theirs = working.find(human);
      if (theirs != working.end() && theirs->second == o.id) {
        best = &o;
        bestScore = 1e9f;
        continue;
      }
    }
    if (!isCpu(anchor)) {
      // A human tank leads: the objective they stand in, kept while near.
      const float d = dist(a.x, a.y, o.x, o.y);
      const bool on = d <= o.radius + 150.0f;
      if (!on && !(o.id == objective && d <= o.radius + 600.0f))
        continue;
      float score = -d + (on ? 1000.0f : 0.0f);
      if (o.id == objective)
        score += 400.0f;
      if (score > bestScore) {
        bestScore = score;
        best = &o;
      }
      continue;
    }
    // The CPU tank (or, with no tank, the lead CPU) picks: the nearest that
    // still leaves time to get home before night. Turrets first: they hold
    // the ship in the finale.
    // A full path only for those that could be near enough to matter.
    const float straight = dist(a.x, a.y, o.x, o.y);
    if (straight > 3000.0f && o.id != objective)
      continue;
    const float walk = nav.pathLength(a.x, a.y, o.x, o.y);
    const float home = dist(o.x, o.y, match.shipX, match.shipY);
    if (o.id != objective &&
        match.timeRemaining < (walk + home) / 200.0f + 25.0f) {
      continue;
    }
    float score = -walk;
    if (o.type == ObjectiveType::DerelictTurret)
      score += 300.0f;
    if (o.id == objective)
      score += 400.0f; // finish what was started
    if (score > bestScore) {
      bestScore = score;
      best = &o;
    }
  }
  if (!best) {
    objective = worker = 0;
    return;
  }
  if (best->id != objective)
    worker = 0;
  objective = best->id;
  if (!needsWorker(best->type)) {
    worker = 0;
    return;
  }

  // The worker: a CPU; for a turret, one carrying the scrap. Not the
  // healer if anyone else can (who heals), and the tank only when nobody
  // else can (the tank guards; it also kills most, so carries most scrap).
  auto fits = [&](uint32_t id) {
    auto it = players.find(id);
    if (it == players.end() || !crewHero(it->second) || !isCpu(id))
      return false;
    const auto in = working.find(id);
    const bool onIt = in != working.end() && in->second == best->id;
    return onIt || best->type != ObjectiveType::DerelictTurret ||
           best->state != ObjectiveState::Inactive || canRepair(it->second);
  };
  if (worker != 0 && fits(worker))
    return;
  worker = 0;
  float bestD = 1e9f;
  for (int pass = 0; pass < 3 && worker == 0; pass++) {
    for (const auto &[id, p] : players) {
      if (!fits(id))
        continue;
      if (pass < 2 && id == tank)
        continue;
      if (pass == 0 && postOf(p) == Crew::Post::Healer)
        continue;
      const float d = dist(p.x, p.y, best->x, best->y);
      if (d < bestD) {
        bestD = d;
        worker = id;
      }
    }
  }
  if (worker == 0 && needsWorker(best->type) && human != 0) {
    // The human works it; the crew still comes and covers.
    return;
  }
  if (worker == 0)
    objective = 0; // nobody can do it
}

bool CrewBrain::objectiveGuarded() {
  const Objective *o = currentObjective();
  if (!o || !tankIsCpu())
    return false;
  const Player &t = world->players->at(tank);
  const Enemy *best = nullptr;
  float bestD = 1e9f;
  for (const auto &[id, e] : *world->enemies) {
    if (!hostile(e) || e.targetPlayerId != 0 || e.targetShip ||
        bannedEnemies.count(id))
      continue;
    if (dist(e.x, e.y, o->x, o->y) > o->radius + 250.0f)
      continue;
    const float d = dist(t.x, t.y, e.x, e.y);
    if (d < bestD) {
      bestD = d;
      best = &e;
    }
  }
  if (!best)
    return false;
  pullId = best->id; // AssignPull takes it from here
  crewMode = Crew::Mode::Pull;
  return true;
}

bool CrewBrain::orderWorker() {
  const Objective *o = currentObjective();
  if (!o || worker == 0)
    return false;
  auto it = world->players->find(worker);
  if (it == world->players->end() || !crewHero(it->second))
    return false;
  const Player &w = it->second;
  // Mid-fight, only a worker already at it keeps going.
  if (crewMode == Crew::Mode::Fight &&
      dist(w.x, w.y, o->x, o->y) > o->radius + 150.0f) {
    return false;
  }
  float x = o->x, y = o->y;
  float sx, sy;
  if (nav.snap(x, y, o->radius, sx, sy)) {
    x = sx;
    y = sy;
  }
  const auto &working = objectiveSystem->getPlayerInteractions();
  const bool busy = working.count(worker) > 0;
  Crew::Order &order = orders[worker];
  order.valid = true;
  order.x = x;
  order.y = y;
  order.hold = true;
  order.pullId = 0;
  order.workId = o->id;
  order.interact = !busy && o->isInRange(w.x, w.y) &&
                   (o->type != ObjectiveType::DerelictTurret ||
                    o->state != ObjectiveState::Inactive || canRepair(w));
  return true;
}

void CrewBrain::assignWork() {
  const Objective *o = currentObjective();
  if (!o)
    return;
  crewMode = Crew::Mode::Work;
  const Players &players = *world->players;
  // Facing out from the ship: where trouble comes from.
  float hx = o->x - world->match->shipX, hy = o->y - world->match->shipY;
  float hl = std::hypot(hx, hy);
  if (hl < 1.0f) {
    hx = headingX;
    hy = headingY;
    hl = 1.0f;
  }
  hx /= hl;
  hy /= hl;
  // The rest cover it, holding (no new pulls while the job is done).
  slotAround(o->x - hx * 60.0f, o->y - hy * 60.0f, hx, hy, false);
  // The tank stands guard on the far side, toward the nearest threat.
  if (tankIsCpu()) {
    float gx = hx, gy = hy, nearest = 900.0f;
    for (const auto &[id, e] : *world->enemies) {
      if (!hostile(e))
        continue;
      const float d = dist(o->x, o->y, e.x, e.y);
      if (d < nearest && d > 1.0f) {
        nearest = d;
        gx = (e.x - o->x) / d;
        gy = (e.y - o->y) / d;
      }
    }
    Crew::Order &t = orders[tank];
    t = Crew::Order{};
    t.valid = true;
    t.x = o->x + gx * (o->radius + 70.0f);
    t.y = o->y + gy * (o->radius + 70.0f);
    float sx, sy;
    if (nav.snap(t.x, t.y, 120.0f, sx, sy)) {
      t.x = sx;
      t.y = sy;
    }
  }
  orderWorker();
  (void)players;
}
