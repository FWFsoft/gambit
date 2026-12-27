// The door into Boss 1 (include/BossReveal.h, docs/design/DECISIONS.md "A door
// into Boss 1"): the rule, and the real server playing the reveal once the den
// door is open and a living hero steps through.
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "AbilitySystem.h"
#include "MapSelectionState.h"
#include "BossReveal.h"
#include "CameraMoment.h"
#include "CollisionSystem.h"
#include "EnemySystem.h"
#include "EventBus.h"
#include "InMemoryChannel.h"
#include "ItemRegistry.h"
#include "Logger.h"
#include "MatchDirector.h"
#include "NetworkProtocol.h"
#include "NetworkServer.h"
#include "ServerGameState.h"
#include "TiledMap.h"
#include "WorldConfig.h"
#include "config/TimingConfig.h"
#include "transport/InMemoryServerTransport.h"

using BossReveal::Facts;
using BossReveal::Hero;
using BossReveal::Verdict;

namespace {

// ---- the rule ---------------------------------------------------------------

Facts ready() {
  Facts f;
  f.enabled = true;
  f.doorX = 100.0f;
  f.doorY = 0.0f;
  f.thresholdX = 200.0f;
  f.thresholdY = 0.0f;
  f.doorOpen = true;
  f.bossAsleep = true;
  f.heroes = {Hero{500.0f, 0.0f, true}};
  return f;
}

void testRule() {
  assert(BossReveal::decide(ready()) == Verdict::Play);

  Facts f = ready();
  f.enabled = false;  // a map with no markers (training, the pack trial...)
  assert(BossReveal::decide(f) == Verdict::Wait);

  f = ready();
  f.doorOpen = false;  // the door is shut: nothing, even for a hero beyond it
  assert(BossReveal::decide(f) == Verdict::Wait);

  f = ready();
  f.heroes = {Hero{150.0f, 0.0f, true}};  // between the door and the threshold
  assert(BossReveal::decide(f) == Verdict::Wait);
  f.heroes = {Hero{-900.0f, 0.0f, true}};  // on the near side
  assert(BossReveal::decide(f) == Verdict::Wait);

  f = ready();
  f.heroes = {Hero{500.0f, 0.0f, false}};  // a dead hero beyond it does not start it
  assert(BossReveal::decide(f) == Verdict::Wait);
  f.heroes.push_back(Hero{210.0f, 40.0f, true});  // a living one does
  assert(BossReveal::decide(f) == Verdict::Play);

  f = ready();
  f.seen = true;  // once a run
  assert(BossReveal::decide(f) == Verdict::Wait);

  f = ready();
  f.fightOn = true;  // a fight in progress: wait for the crew to be out of it
  assert(BossReveal::decide(f) == Verdict::Wait);
  f.fightOn = false;
  assert(BossReveal::decide(f) == Verdict::Play);

  f = ready();
  f.momentRunning = true;  // another moment holds the screen
  assert(BossReveal::decide(f) == Verdict::Wait);

  f = ready();
  f.bossAsleep = false;  // pulled already: nothing to reveal
  assert(BossReveal::decide(f) == Verdict::Skip);

  // The map's direction is its own: a door that opens to the west.
  f = ready();
  f.doorX = 100.0f;
  f.thresholdX = 0.0f;
  f.heroes = {Hero{500.0f, 0.0f, true}};
  assert(BossReveal::decide(f) == Verdict::Wait);
  f.heroes = {Hero{-50.0f, 0.0f, true}};
  assert(BossReveal::decide(f) == Verdict::Play);
  std::cout << "reveal rule ok\n";
}

// ---- the real server ---------------------------------------------------------

void send(uint32_t client, const std::vector<uint8_t>& data) {
  EventBus::instance().publish(
      NetworkPacketReceivedEvent{client, data.data(), data.size()});
}

struct Harness {
  std::shared_ptr<InMemoryChannel> channel = createInMemoryChannel();
  std::unique_ptr<NetworkServer> server;
  TiledMap map;
  std::unique_ptr<CollisionSystem> collision;
  std::unique_ptr<ServerGameState> game;
  uint64_t frame = 0;
  // Volgore bleeds for his power: the heroes here are kept on their feet so
  // the ending, not the hero kits, is what is under test.
  bool keepOnFeet = true;

  Harness() {
    MatchDirector::instanceMode = true;
    server = std::make_unique<NetworkServer>(
        std::make_unique<InMemoryServerTransport>(channel));
    server->initialize("test", 0);
    const bool loaded = map.load(INSTANCE_MAP);
    assert(loaded);
    collision = std::make_unique<CollisionSystem>(map.getCollisionShapes(),
                                                  &map.terrain());
    WorldConfig world(map.getWorldWidth(), map.getWorldHeight(),
                      collision.get(), &map);
    game = std::make_unique<ServerGameState>(server.get(), world, false, 7u);
  }
  ~Harness() { MatchDirector::instanceMode = false; }
  void tick(int n = 1) {
    for (int i = 0; i < n; i++) {
      if (keepOnFeet) {
        for (auto& [id, p] : game->getPlayers()) {
          if (p.characterId != 0 && p.health > 0.0f) p.health = p.maxHealth;
        }
      }
      EventBus::instance().publish(
          UpdateEvent{Config::Timing::TARGET_DELTA_MS, frame++});
    }
  }
  void tickSeconds(float s) { tick(static_cast<int>(std::ceil(s * 60.0f))); }
  std::vector<std::vector<uint8_t>> drain() {
    std::vector<std::vector<uint8_t>> out;
    while (channel->hasServerToClient()) {
      auto m = channel->popServerToClient();
      if (m.empty()) break;
      out.push_back(std::move(m));
    }
    return out;
  }
  MatchDirector& director() { return *game->getMatchDirector(); }
  Player& player(uint32_t id) { return game->getPlayers().at(id); }
  void join(uint32_t id, uint32_t character) {
    EventBus::instance().publish(ClientConnectedEvent{id});
    CharacterSelectedPacket pick;
    pick.characterId = character;
    send(id, serialize(pick));
  }
  void start() {
    DebugCommandPacket skip;
    skip.command = static_cast<uint8_t>(DebugCommandKind::SkipPhase);
    send(3, serialize(skip));
    tick(3);
    assert(director().inCombat());
    for (auto& [id, p] : game->getPlayers()) p.health = p.maxHealth;
  }
};

constexpr uint32_t ANN = 3, BEN = 4;

// Opens the den door the way the game does: every enemy of gate 0 is dead.
void breakPylons(Harness& h) {
  int n = 0;
  for (auto& [id, e] : h.game->getEnemySystem()->getEnemies()) {
    if (e.gate == 0 && e.state != EnemyState::Dead) {
      e.state = EnemyState::Dead;
      n++;
    }
  }
  assert(n == 4);  // four Hex Pylons hold the den door
}

Enemy& boss(Harness& h) {
  for (auto& [id, e] : h.game->getEnemySystem()->getEnemies()) {
    if (e.mob == Arena::InstanceMob::IronJuggernaut) return e;
  }
  assert(false && "no Iron Juggernaut");
  return h.game->getEnemySystem()->getEnemies().begin()->second;
}

// Where the map puts the markers.
struct Spots {
  float doorX, doorY, thrX, thrY;
};
Spots spots(const Harness& h) {
  Spots s{};
  bool ok = h.map.findMarker("Den door", s.doorX, s.doorY) &&
            h.map.findMarker("boss1_reveal", s.thrX, s.thrY);
  assert(ok && "the map names the Den door and boss1_reveal");
  return s;
}

void place(Player& p, float x, float y) {
  p.x = x;
  p.y = y;
}

// The whole story on the real server, instance0.
void testRevealOnTheServer(Harness& h) {
  CameraMoments::Table table;
  std::string error;
  const bool loaded =
      CameraMoments::loadFile("assets/camera_moments.csv", table, error);
  assert(loaded);
  CameraMoments::setTableForTests(table);
  const int reveal = table.indexOf("boss1_reveal");
  assert(reveal != 0);
  const float length = table.byIndex(reveal)->duration();
  assert(length >= 3.0f && length <= 5.0f);  // a few seconds, not a cutscene

  h.join(ANN, Arena::CharacterId::Volgore);
  h.join(BEN, Arena::CharacterId::Zephyr);
  h.start();
  MatchDirector& d = h.director();
  const Spots s = spots(h);
  assert(h.director().instanceRun().doorsOpen == 0);  // the den door is shut

  // Beyond the threshold with the door SHUT (a safety net, not a way the game lets it happen): nothing yet.
  place(h.player(ANN), s.thrX + 300.0f, s.thrY);
  h.tickSeconds(1.0f);
  assert(!h.game->cameraMomentRunning() && !d.instanceRun().bossSeen);

  // The pylons fall, the door opens, and a hero is already through: it plays.
  breakPylons(h);
  h.tick(2);
  assert((d.instanceRun().doorsOpen & 1u) == 1u);
  assert(h.game->cameraMomentRunning());
  assert(d.instanceRun().bossSeen);

  // While it plays the world waits: the run's clock, the boss and cooldowns.
  const float clock = d.instanceRun().clock;
  Enemy& juggernaut = boss(h);
  const float bossHealth = juggernaut.health;
  const float bossX = juggernaut.x, bossY = juggernaut.y;
  h.drain();
  h.tickSeconds(length - 0.5f);
  assert(h.game->cameraMomentRunning());
  assert(d.instanceRun().clock == clock);
  assert(juggernaut.state == EnemyState::Idle && juggernaut.health == bossHealth);
  // It is the server's moment: every client is told the same index.
  int told = 0;
  for (const auto& m : h.drain()) {
    if (m[0] != static_cast<uint8_t>(PacketType::CameraMoment)) continue;
    assert(deserializeCameraMoment(m.data(), m.size()).index == reveal);
    told++;
  }
  assert(told > 30);

  // It ends on its own, and the boss is still asleep where it stood: the
  // reveal pulled nothing.
  h.tickSeconds(1.0f);
  assert(!h.game->cameraMomentRunning());
  assert(juggernaut.state == EnemyState::Idle && juggernaut.x == bossX &&
         juggernaut.y == bossY);
  assert(d.instanceRun().clock > clock);  // the run goes on

  // Once: standing there, or walking back and through again, does not replay.
  h.tickSeconds(5.0f);
  place(h.player(BEN), s.thrX - 600.0f, s.thrY);
  h.tickSeconds(1.0f);
  place(h.player(BEN), s.thrX + 600.0f, s.thrY);
  h.tickSeconds(3.0f);
  assert(!h.game->cameraMomentRunning());

  std::cout << "reveal on the server ok\n";
}

// A wipe is a fresh run: the door is shut again, nobody is on the far side,
// and the reveal is owed again (the Juggernaut is new to a crew that starts
// over). Then: a dead hero, a fight in progress, a boss already awake.
void testNewRunDeadFightAwake(Harness& h) {
  MatchDirector& d = h.director();
  const Spots s = spots(h);
  assert(d.instanceRun().bossSeen);
  d.restartInstanceRun();
  assert(!d.instanceRun().bossSeen && d.instanceRun().doorsOpen == 0);
  assert(!h.game->cameraMomentRunning());
  // Nobody is trapped past the shut door: the crew is home, west of it.
  for (auto& [id, p] : h.game->getPlayers()) {
    if (p.characterId == 0) continue;
    assert(p.x < s.doorX);
  }

  // A dead hero beyond the threshold does not start it; Ann through it does.
  h.keepOnFeet = false;
  breakPylons(h);
  h.tick(2);
  assert((d.instanceRun().doorsOpen & 1u) == 1u);
  place(h.player(BEN), s.thrX + 300.0f, s.thrY);
  h.player(BEN).health = 0.0f;
  h.tick(2);
  assert(h.player(BEN).isDead() && !h.player(ANN).isDead());
  h.tickSeconds(1.0f);
  assert(!h.game->cameraMomentRunning());

  // The living one steps through, but a fight is on: it waits for the crew
  // to be out of combat.
  place(h.player(ANN), s.thrX + 200.0f, s.thrY);
  Enemy* chaser = nullptr;
  for (auto& [id, e] : h.game->getEnemySystem()->getEnemies()) {
    if (e.state == EnemyState::Idle && !e.isBoss() && e.gate < 0) {
      chaser = &e;
      break;
    }
  }
  assert(chaser);
  for (int i = 0; i < 60; i++) {  // its own AI would let go of nobody
    chaser->state = EnemyState::Chase;
    h.tick();
  }
  assert(!h.game->cameraMomentRunning() && !d.instanceRun().bossSeen);
  chaser->state = EnemyState::Idle;
  h.tick(2);
  assert(h.game->cameraMomentRunning() && d.instanceRun().bossSeen);
  h.tickSeconds(6.0f);
  assert(!h.game->cameraMomentRunning());

  // A boss that was pulled before anyone was through (a hook, a leap):
  // nothing to reveal, and no moment is owed later in the run.
  d.restartInstanceRun();
  breakPylons(h);
  place(h.player(ANN), s.thrX + 200.0f, s.thrY);
  for (int i = 0; i < 60; i++) {
    boss(h).state = EnemyState::Chase;
    h.tick();
  }
  assert(!h.game->cameraMomentRunning() && d.instanceRun().bossSeen);
  std::cout << "new run, dead hero, fight and awake boss ok\n";
}

// The map and the moment agree: the markers the moment names are on the map,
// the door sits between the crew's yard and the Juggernaut, and the
// Juggernaut is outside its aggro of the threshold.
void testMap(Harness& h) {
  const Spots s = spots(h);
  float bx = 0, by = 0;
  const bool found = h.map.findMarker("B1_iron_juggernaut", bx, by);
  assert(found);
  assert(s.thrX > s.doorX && bx > s.thrX);  // west to east, in that order
  const float d = std::hypot(bx - s.thrX, by - s.thrY);
  assert(d > 990.0f + 300.0f);  // outside aggro range, and room to spare
  CameraMoments::Table table;
  std::string error;
  const bool loaded =
      CameraMoments::loadFile("assets/camera_moments.csv", table, error);
  assert(loaded);
  const bool ok = CameraMoments::checkMarkers(
      table,
      [&h](const std::string& name, float& x, float& y) {
        return h.map.findMarker(name, x, y);
      },
      error);
  assert(ok);
  // The Juggernaut's one beat, his slam: it starts as the camera reaches him
  // and is over before the camera leaves.
  const CameraMoments::Moment* shot = table.byIndex(table.indexOf("boss1_reveal"));
  assert(shot && shot->duration() >= 4.0f && shot->duration() <= 6.0f);
  assert(shot->cues.size() == 1 && shot->cues[0].name == "slam");
  const float settles = shot->points[0].travel;
  const float leaves = settles + shot->points[0].hold;
  assert(shot->cues[0].at >= settles - 0.2f);
  assert(shot->cues[0].at + BossReveal::SLAM_SECONDS <= leaves + 0.1f);
  std::cout << "map and moment agree ok\n";
}



// ---- the Altar Fiend's roar -----------------------------------------------------

Enemy& fiend(Harness& h) {
  for (auto& [id, e] : h.game->getEnemySystem()->getEnemies()) {
    if (e.mob == Arena::InstanceMob::AltarFiend) return e;
  }
  assert(false && "no Altar Fiend");
  return h.game->getEnemySystem()->getEnemies().begin()->second;
}

// Everything but the Fiend stands down, so the court's and the room's packs
// are not the thing under test (the first living hero past the point would
// pull them, and the reveal waits for a quiet moment on purpose).
void clearForFiend(Harness& h) {
  for (auto& [id, e] : h.game->getEnemySystem()->getEnemies()) {
    if (e.mob != Arena::InstanceMob::AltarFiend) e.state = EnemyState::Dead;
  }
}

struct AltarSpots {
  float thrX, thrY, fiendX, fiendY;
};
AltarSpots altarSpots(const Harness& h) {
  AltarSpots s{};
  const bool ok = h.map.findMarker("boss3_reveal", s.thrX, s.thrY) &&
                  h.map.findMarker("B3_altar_fiend", s.fiendX, s.fiendY);
  assert(ok && "the map names boss3_reveal and the Fiend");
  return s;
}

// The rule serves both bosses: no door, so the "from" point is only a
// direction, and a door that is always open.
void testAltarRule() {
  Facts f;
  f.enabled = true;
  f.thresholdX = 296.0f;
  f.thresholdY = 0.0f;
  f.doorX = 2.0f * 296.0f - 330.0f;  // the point behind the threshold
  f.doorY = 0.0f;
  f.doorOpen = true;
  f.bossAsleep = true;
  f.heroes = {Hero{290.0f, 0.0f, true}};  // the near side
  assert(BossReveal::decide(f) == Verdict::Wait);
  f.heroes = {Hero{300.0f, 0.0f, true}};  // past it
  assert(BossReveal::decide(f) == Verdict::Play);
  f.heroes = {Hero{300.0f, 0.0f, false}};  // dead
  assert(BossReveal::decide(f) == Verdict::Wait);
  std::cout << "altar rule ok\n";
}

void testAltarMap(Harness& h) {
  const AltarSpots s = altarSpots(h);
  // Outside his aggro (990 px) with room to spare, and on his side of the
  // map's corridor: the court is to the west, he is to the east.
  assert(std::hypot(s.fiendX - s.thrX, s.fiendY - s.thrY) > 990.0f + 100.0f);
  assert(s.fiendX > s.thrX);
  CameraMoments::Table table;
  std::string error;
  const bool loaded =
      CameraMoments::loadFile("assets/camera_moments.csv", table, error);
  assert(loaded);
  const CameraMoments::Moment* roar = table.byIndex(table.indexOf("altar_roar"));
  assert(roar);
  // 4 to 6 seconds, one beat, landing while he is held in shot (after the
  // push-in, before the swing back).
  assert(roar->duration() >= 4.0f && roar->duration() <= 6.0f);
  assert(roar->cues.size() == 1 && roar->cues[0].name == "roar");
  assert(roar->cues[0].at > 1.5f && roar->cues[0].at < roar->duration() - 2.0f);
  // Closer than Boss 1's shot.
  const CameraMoments::Moment* first = table.byIndex(table.indexOf("boss1_reveal"));
  float closest = 0.0f, closestFirst = 0.0f;
  for (const auto& p : roar->points) closest = std::max(closest, p.zoom);
  for (const auto& p : first->points) closestFirst = std::max(closestFirst, p.zoom);
  assert(closest > closestFirst);
  std::cout << "altar map and moment agree ok\n";
}

void testAltarRoarOnTheServer(Harness& h) {
  MatchDirector& d = h.director();
  const AltarSpots s = altarSpots(h);
  CameraMoments::Table table;
  std::string error;
  const bool loaded =
      CameraMoments::loadFile("assets/camera_moments.csv", table, error);
  assert(loaded);
  CameraMoments::setTableForTests(table);
  const int roarIndex = table.indexOf("altar_roar");
  const float length = table.byIndex(roarIndex)->duration();

  h.keepOnFeet = false;  // so a hit would show
  d.restartInstanceRun();
  clearForFiend(h);
  assert(!d.instanceRun().altarSeen);
  Enemy& f = fiend(h);
  assert(f.campGuard && f.state != EnemyState::Dead);

  // Ann is past the point, Ben far behind in the yard: it starts for Ann.
  place(h.player(ANN), s.thrX + 60.0f, s.thrY);
  const Player ben = h.player(BEN);
  assert(std::hypot(ben.x - s.fiendX, ben.y - s.fiendY) > 5000.0f);
  h.tick(2);
  assert(h.game->cameraMomentRunning() && d.instanceRun().altarSeen);
  assert(!d.instanceRun().bossSeen);  // Boss 1's flag is its own

  // While it plays the world waits and the Fiend is still at his post, with
  // every timer where it was (the first attacks keep their telegraphs).
  const float clock = d.instanceRun().clock;
  const float fx = f.x, fy = f.y, hp = f.health;
  const float brand = f.boss.brandMs, rite = f.boss.riteMs, chop = f.boss.chopMs;
  const float annHealth = h.player(ANN).health;
  h.drain();
  h.tickSeconds(length - 0.5f);
  assert(h.game->cameraMomentRunning());
  assert(d.instanceRun().clock == clock && f.campGuard && f.x == fx &&
         f.y == fy && f.health == hp && f.boss.brandMs == brand &&
         f.boss.riteMs == rite && f.boss.chopMs == chop &&
         f.boss.whirls.empty());
  assert(h.player(ANN).health == annHealth);
  int told = 0;
  for (const auto& m : h.drain()) {
    if (m[0] != static_cast<uint8_t>(PacketType::CameraMoment)) continue;
    assert(deserializeCameraMoment(m.data(), m.size()).index == roarIndex);
    told++;
  }
  assert(told > 30);

  // It ends: he is awake and on Ann (the nearest living hero), not on Ben.
  h.tickSeconds(0.6f);
  assert(!h.game->cameraMomentRunning());
  // His own opener, the Flaying Sweep, is winding up with its usual
  // telegraph (the roar changed nothing about his kit); he is on Ann.
  assert(!f.campGuard && f.targetPlayerId == ANN);
  h.tick();
  assert(f.state == EnemyState::Chase || !f.boss.tells.empty());
  assert(!f.boss.tells.empty() && f.boss.tells[0].windupMs > 1500.0f);
  // Nobody has been hit, and he is a long walk away: the crew has time. His
  // timers started at the pull (they ran for a few ticks at most).
  assert(h.player(ANN).health == annHealth && h.player(BEN).health == ben.health);
  assert(f.boss.brandMs > brand - 300.0f && f.boss.riteMs > rite - 300.0f &&
         f.boss.chopMs > chop - 300.0f);
  h.tickSeconds(2.0f);
  assert(h.player(ANN).health == annHealth);
  assert(std::hypot(f.x - s.thrX, f.y - s.thrY) > 150.0f);  // not on top of her yet
  assert(d.instanceRun().clock > clock);

  // Once: walking away and back does not replay it.
  place(h.player(ANN), s.thrX - 900.0f, s.thrY);
  h.tickSeconds(1.0f);
  place(h.player(ANN), s.thrX + 60.0f, s.thrY);
  h.tickSeconds(2.0f);
  assert(!h.game->cameraMomentRunning());
  std::cout << "altar roar on the server ok\n";
}

void testAltarCasesAndNewRun(Harness& h) {
  MatchDirector& d = h.director();
  const AltarSpots s = altarSpots(h);

  // A new run owes it again.
  assert(d.instanceRun().altarSeen);
  d.restartInstanceRun();
  assert(!d.instanceRun().altarSeen);
  clearForFiend(h);
  Enemy& f = fiend(h);
  assert(f.campGuard);
  place(h.player(ANN), s.thrX - 600.0f, s.thrY);  // home again, west of it
  place(h.player(BEN), s.thrX - 700.0f, s.thrY);
  h.tick(2);
  assert(!h.game->cameraMomentRunning());

  // A dead hero past the point never starts it.
  place(h.player(BEN), s.thrX + 200.0f, s.thrY);
  h.player(BEN).health = 0.0f;
  h.tick(2);
  assert(h.player(BEN).isDead());
  h.tickSeconds(1.0f);
  assert(!h.game->cameraMomentRunning() && !d.instanceRun().altarSeen);

  // A living one does, but not in a fight: it waits for the crew to be out
  // of combat.
  place(h.player(ANN), s.thrX + 60.0f, s.thrY);
  assert(!h.player(ANN).isDead());
  Enemy* chaser = nullptr;
  for (auto& [id, e] : h.game->getEnemySystem()->getEnemies()) {
    if (e.mob != Arena::InstanceMob::AltarFiend) {
      chaser = &e;
      break;
    }
  }
  assert(chaser);
  for (int i = 0; i < 60; i++) {
    chaser->state = EnemyState::Chase;
    h.tick();
  }
  assert(!h.game->cameraMomentRunning() && !d.instanceRun().altarSeen);
  chaser->state = EnemyState::Dead;
  h.tick(2);
  assert(h.game->cameraMomentRunning() && d.instanceRun().altarSeen);
  h.tickSeconds(6.5f);
  assert(!h.game->cameraMomentRunning() && !f.campGuard);

  // Pulled from range before anyone was through: no reveal, none owed later,
  // and no roar (the roar is part of the moment).
  d.restartInstanceRun();
  clearForFiend(h);
  Enemy& g = fiend(h);
  assert(g.campGuard);
  place(h.player(ANN), s.thrX - 600.0f, s.thrY);
  place(h.player(BEN), s.thrX - 700.0f, s.thrY);
  h.player(BEN).health = h.player(BEN).maxHealth;
  h.tick(2);
  g.campGuard = false;  // someone pulled him from range
  g.state = EnemyState::Chase;
  place(h.player(ANN), s.thrX + 60.0f, s.thrY);
  h.tick(3);
  assert(!h.game->cameraMomentRunning() && d.instanceRun().altarSeen);
  h.tickSeconds(2.0f);
  assert(!h.game->cameraMomentRunning());
  std::cout << "altar new run, dead hero, fight and awake boss ok\n";
}

// ---- Flash across doors -------------------------------------------------------

// Casts the real Flash (D) from (x, y) toward (aimX, aimY) and returns where
// the hero ends up. Waits out the cooldown first.
void flashFrom(Harness& h, uint32_t id, float x, float y, float aimX, float aimY,
               float& endX, float& endY) {
  Player& p = h.player(id);
  p.cooldownMs[static_cast<int>(Arena::AbilitySlot::Flash)] = 0.0f;
  p.actionLockMs = 0.0f;
  p.gcdMs = 0.0f;
  place(p, x, y);
  h.tick(2);
  place(p, x, y);
  ClientInputPacket in{};
  in.inputSequence = ++h.frame;
  send(id, serialize(in));  // let go first: a cast needs a fresh press
  h.tick(2);
  place(p, x, y);
  in.inputSequence = ++h.frame;
  in.buttons = InputButtons::Flash;
  in.aimX = aimX;
  in.aimY = aimY;
  send(id, serialize(in));
  h.tick(3);
  endX = p.x;
  endY = p.y;
}

// A hero beside each SHUT door aims across it and casts Flash: nobody ends up
// beyond it. Open door: Flash crosses. Walls and pillars: as before (the blink
// is blocked only when it would land in one).
void testFlashAndDoors(Harness& h) {
  MatchDirector& d = h.director();
  d.restartInstanceRun();
  // Flash (D) is the generic blink of a nine-slot kit; Gravon has it.
  constexpr uint32_t GRAV = 5;
  h.join(GRAV, Arena::CharacterId::Gravon);
  h.tick(3);
  assert(h.player(GRAV).characterId == Arena::CharacterId::Gravon);
  // A door is a line of boxes across a doorway, at any angle: its two ends and
  // its half thickness come from the boxes themselves.
  struct Line {
    float ax = 0, ay = 0, bx = 0, by = 0, half = 0;
  };
  auto doorLine = [&h](int door) {
    std::vector<std::pair<float, float>> at;
    Line l;
    for (const CollisionShape& shape : h.map.getCollisionShapes()) {
      if (CollisionSystem::doorOf(shape) != door) continue;
      at.push_back({shape.aabb.x + shape.aabb.width * 0.5f,
                    shape.aabb.y + shape.aabb.height * 0.5f});
      l.half = std::max(l.half, std::hypot(shape.aabb.width, shape.aabb.height) * 0.5f);
    }
    assert(at.size() >= 2);
    l.ax = at.front().first, l.ay = at.front().second;
    l.bx = at.back().first, l.by = at.back().second;
    return l;
  };
  for (int door = 0; door < 4; door++) {
    const Line l = doorLine(door);
    const float len = std::hypot(l.bx - l.ax, l.by - l.ay);
    const float nx = -(l.by - l.ay) / len, ny = (l.bx - l.ax) / len;
    int tried[2] = {0, 0};
    // Along the door, off its middle too: a seam between boxes is no gap.
    for (float along : {0.3f, 0.42f, 0.5f, 0.58f, 0.7f}) {
      const float mx = l.ax + (l.bx - l.ax) * along, my = l.ay + (l.by - l.ay) * along;
      for (int s = 0; s < 2; s++) {
        const float side = s == 0 ? -1.0f : 1.0f;
        const float out = l.half + 24.0f;
        const float sx = mx + nx * side * out, sy = my + ny * side * out;
        if (!h.collision->isPositionValid(sx, sy, 16.0f)) continue;
        tried[s]++;
        // Straight across, and slanted both ways along the door.
        for (float lean : {0.0f, 160.0f, -160.0f}) {
          const float tx = mx - nx * side * 300.0f + (l.bx - l.ax) / len * lean;
          const float ty = my - ny * side * 300.0f + (l.by - l.ay) / len * lean;
          float ex = 0, ey = 0;
          flashFrom(h, GRAV, sx, sy, tx, ty, ex, ey);
          // Still on the side it started: the door is a wall.
          assert(((ex - mx) * nx + (ey - my) * ny) * side > 0.0f);
        }
        float cx = 0, cy = 0;
        flashFrom(h, GRAV, sx, sy, sx + nx * side * 120.0f, sy + ny * side * 120.0f, cx, cy);
        // The control: away from the door, with floor to land on, it works.
        if (h.collision->isPositionValid(sx + nx * side * 120.0f, sy + ny * side * 120.0f, 16.0f)) {
          assert(std::hypot(cx - sx, cy - sy) > 50.0f && "Flash works in open ground");
        }
      }
    }
    std::cout << "door " << door << ": Flash tried from " << tried[0] << " and "
              << tried[1] << " spots, never through\n";
    assert(tried[0] > 0 && tried[1] > 0 && "a hero can stand beside every door");
  }
  // The den door open: Flash crosses it as it always did.
  breakPylons(h);
  h.tick(3);
  const Line l = doorLine(0);
  const float len = std::hypot(l.bx - l.ax, l.by - l.ay);
  const float nx = -(l.by - l.ay) / len, ny = (l.bx - l.ax) / len;
  const float mx = (l.ax + l.bx) * 0.5f, my = (l.ay + l.by) * 0.5f;
  const float out = l.half + 24.0f;
  float ex = 0, ey = 0;
  flashFrom(h, GRAV, mx - nx * out, my - ny * out, mx + nx * 400.0f, my + ny * 400.0f, ex, ey);
  assert((ex - mx) * nx + (ey - my) * ny > 0.0f);
  std::cout << "flash and doors ok\n";
}

// The swept test on its own: only a CLOSED door stops a jump, and a corner or
// a diagonal cannot slip through; rocks and walls are not its business.
void testDoorPath() {
  CollisionShape door;
  door.type = CollisionShape::Type::Rectangle;
  door.aabb = AABB{100.0f, -400.0f, 130.0f, 800.0f};  // x 100..230
  door.objectType = "door0";
  CollisionShape rock = door;
  rock.aabb = AABB{500.0f, -50.0f, 100.0f, 100.0f};
  rock.objectType = "terrain";
  std::vector<CollisionShape> shapes = {door, rock};
  CollisionSystem sys(shapes, nullptr);
  sys.setDoorsOpen(0);
  assert(sys.closedDoorOnPath(0, 0, 300, 0, 16) < 1.0f);        // straight across
  assert(sys.closedDoorOnPath(0, 0, 300, 0, 16) > 0.2f);        // lands short
  assert(sys.closedDoorOnPath(0, 390, 300, 390, 16) < 1.0f);    // along the door's end
  assert(sys.closedDoorOnPath(0, 420, 300, 395, 16) < 1.0f);    // clips the corner (radius)
  assert(sys.closedDoorOnPath(0, 0, 80, 0, 16) == 1.0f);        // stops before it
  assert(sys.closedDoorOnPath(250, 0, 450, 0, 16) == 1.0f);     // starts past it
  assert(sys.closedDoorOnPath(450, 0, 700, 0, 16) == 1.0f);     // over a rock: allowed
  sys.setDoorsOpen(1);
  assert(sys.closedDoorOnPath(0, 0, 300, 0, 16) == 1.0f);       // open: crosses
  std::cout << "door path ok\n";
}

}  // namespace

int main() {
  Logger::init();
  ItemRegistry::instance().loadFromCSV("assets/items.csv");
  testRule();
  testDoorPath();
  Harness h;
  testMap(h);
  testRevealOnTheServer(h);
  testNewRunDeadFightAwake(h);
  testAltarRule();
  testAltarMap(h);
  testAltarRoarOnTheServer(h);
  testAltarCasesAndNewRun(h);
  testFlashAndDoors(h);
  std::cout << "all boss reveal tests passed\n";
  return 0;
}
