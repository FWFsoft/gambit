#include "CrewBrain.h"

#include <behaviortree_cpp/bt_factory.h>
#ifndef __EMSCRIPTEN__
#include <behaviortree_cpp/loggers/groot2_publisher.h>
#endif

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>

#include "ArenaData.h"
#include "Logger.h"
#include "MovementInput.h"

struct GrootHandle {
#ifndef __EMSCRIPTEN__
  std::unique_ptr<BT::Groot2Publisher> publisher;
#endif
};

namespace {

float dist(float x0, float y0, float x1, float y1) {
  return std::hypot(x1 - x0, y1 - y0);
}

bool hostile(const Enemy &enemy) {
  if (enemy.type == Arena::EnemyKind::VenoxaridDiver &&
      enemy.dive != Enemy::Dive::Latched) {
    return false;
  }
  if (Arena::isPrisoner(enemy.type))
    return false;
  return enemy.state != EnemyState::Dead && !Arena::isCivilian(enemy.type);
}

bool crewHero(const Player &p) { return p.characterId != 0 && p.isAlive(); }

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
  return info && player.cooldownMs[slot] <= 0.0f &&
         (!info->onGcd ||
          (player.gcdMs <= 0.0f && player.actionLockMs <= 0.0f));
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
  std::string lastCast;
  // Steering.
  bool arrived = false;
  float spotX = 0.0f, spotY = 0.0f;
  bool hasSpot = false;
  int spotTicks = 0;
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
    hero->input->aimX = point->second.first;
    hero->input->aimY = point->second.second;
    hero->input->buttons =
        (hero->me->buttons & buttons) == buttons ? 0 : buttons;
    hero->lastCast = name();
    return BT::NodeStatus::SUCCESS;
  }
};

} // namespace

CrewBrain::CrewBrain(const CollisionSystem *collision, float worldW,
                     float worldH, const std::string &treeDir)
    : nav(collision, worldW, worldH), isCpu(isCpuPlayer), treeDir(treeDir),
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
  nav.refresh(0.0f);
  if (std::getenv("GAMBIT_GROOT"))
    enableGroot();
}

CrewBrain::~CrewBrain() = default;

void CrewBrain::enableGroot() {
#ifndef __EMSCRIPTEN__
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
    return;
  }
  crewTree->tickExactlyOnce();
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
  // The human decides where the crew goes; with none, the tank leads.
  if (anchor == 0)
    anchor = tank != 0 ? tank : firstCpu;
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
    if ((onCrew || boss) && dist(crewX, crewY, e.x, e.y) < 900.0f) {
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

bool CrewBrain::choosePull() {
  const Players &players = *world->players;
  const Enemies &enemies = *world->enemies;
  const Player &ref = players.at(anchor);
  // With a human, the tank pulls what is ahead of them; alone, the tank
  // looks further for its next pack.
  const bool human = !isCpu(anchor);
  const float radius = human ? 700.0f : 1400.0f;
  const Enemy *best = nullptr;
  float bestScore = -1e9f;
  for (const auto &[id, e] : enemies) {
    if (!hostile(e) || e.targetShip)
      continue;
    const float d = dist(ref.x, ref.y, e.x, e.y);
    if (d > radius)
      continue;
    float score = -d;
    // Where the human is heading. (With no human the tank is the anchor,
    // and "ahead" would only mean wherever it already walks: it drifts.)
    if (human && d > 1.0f) {
      const float ahead =
          ((e.x - ref.x) * headingX + (e.y - ref.y) * headingY) / d;
      score += 250.0f * ahead;
    }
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
}

// ---------------------------------------------------------------------------
// Positioning
// ---------------------------------------------------------------------------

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
  for (const auto &[id, p] : players) {
    if (id == me.id || !crewHero(p))
      continue;
    const float d = dist(x, y, p.x, p.y);
    if (d < 56.0f)
      s -= (56.0f - d) * 5.0f;
  }
  if (post == Crew::Post::Healer && tank != 0 && tank != me.id) {
    const Player &t = players.at(tank);
    const float d = dist(x, y, t.x, t.y);
    const float reach = Arena::Tuning::ISAAC_HEAL_RANGE * 0.8f;
    if (d > reach)
      s -= (d - reach) * 2.0f;
  }
  return s;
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
  case Crew::Post::Tank:
    ix = packCx + axisX * 40.0f;
    iy = packCy + axisY * 40.0f;
    break;
  case Crew::Post::Melee: {
    const float back = target.radius + std::min(range, 60.0f);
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
    break;
  }
  }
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
                      ClientInputPacket &input) {
  Hero *hero = heroFor(me);
  auto &t = trace[me.id];
  t.spotX = x;
  t.spotY = y;
  t.hasSpot = go;
  input.moveLeft = input.moveRight = input.moveUp = input.moveDown = false;
  input.moveX = input.moveY = 0;
  const float d = dist(me.x, me.y, x, y);
  // Arrive, and only set off again once the spot has moved away.
  if (hero->arrived ? d > 48.0f : d > 16.0f)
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
  if (!nav.velocity(me.id, vx, vy) || std::hypot(vx, vy) < 1.0f) {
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
#ifndef __EMSCRIPTEN__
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
      target ? dist(me.x, me.y, target->x, target->y) - target->radius : 1e9f;
  bb.set("tDist", static_cast<double>(tDist));
  bb.set("tCasting", target && target->channeling);
  bb.set("tBig", target && target->maxHealth >= 800.0f);
  bb.set("tLow", target && target->health < 0.4f * target->maxHealth);
  bb.set("tUnengaged",
         target && target->targetPlayerId == 0 && !target->targetShip);
  bb.set("pulling", target && order.pullId == target->id);
  hero->aims["self"] = {me.x, me.y};
  if (target)
    hero->aims["target"] = {target->x, target->y};
  else
    hero->aims["target"] = {me.x + 50.0f, me.y};

  if (me.characterId == Arena::CharacterId::Volgore) {
    const float reach = Arena::volgoreReach(me.resource);
    int near = 0, casters = 0, looseCount = 0;
    const Enemy *loose = nullptr;
    const Enemy *crush = nullptr;
    float lx = 0.0f, ly = 0.0f;
    std::unordered_map<uint32_t, int> onAlly;
    for (const auto &[id, e] : enemies) {
      if (e.state == EnemyState::Dead || Arena::isCivilian(e.type) ||
          Arena::isPrisoner(e.type)) {
        continue;
      }
      const float d = dist(me.x, me.y, e.x, e.y) - e.radius;
      if (d <= reach)
        near++;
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
    bb.set("casters", static_cast<double>(casters));
    bb.set("loose", static_cast<double>(looseCount));
    bb.set("crush", crush != nullptr);
    bb.set("allyMobbed", pained != nullptr);
    bb.set("tInHookReach", tDist <= 2.0f * reach);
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
      if (dist(e.x, e.y, bx, by) <= 120.0f + e.radius)
        nearBall++;
      if (big && dist(e.x, e.y, me.propX, me.propY) <= bigR)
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
    bb.set("clump", static_cast<double>(clump));
    bb.set("onMe", static_cast<double>(onMe));
    bb.set("close", static_cast<double>(close));
    bb.set("nearBall", static_cast<double>(nearBall));
    bb.set("nearBig", static_cast<double>(nearBig));
    bb.set("spread", static_cast<double>(spread));
    bb.set("chased", chaser != nullptr);
    bb.set("marked", me.linkId != 0);
    bb.set("heatMax", static_cast<double>(MINA_HEAT_MAX));
    hero->aims["ball"] = {bx, by};
    hero->aims["bigOne"] = {me.propX, me.propY};
    if (chaser)
      hero->aims["chaser"] = {chaser->x, chaser->y};
    else
      hero->aims["chaser"] = hero->aims["target"];
  }

  input.buttons = 0;
  input.aimX = hero->aims["target"].first;
  input.aimY = hero->aims["target"].second;
  hero->tree->tickExactlyOnce();
  if (!hero->lastCast.empty())
    trace[me.id].lastCast = hero->lastCast;
  return true;
}
