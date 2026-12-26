// The dungeon exit (include/RunExit.h, docs/design/DECISIONS.md "Dungeon exit,
// open-world b-roll and back to the home screen"): who triggers the ending,
// its timeline, a late joiner, and the return to the lobby, on the real server.
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "AbilitySystem.h"
#include "MapSelectionState.h"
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
#include "RunEndingClient.h"
#include "RunExit.h"
#include "RunRecap.h"
#include "RunRecapStore.h"
#include "ServerGameState.h"
#include "TiledMap.h"
#include "WorldConfig.h"
#include "config/TimingConfig.h"
#include "transport/InMemoryServerTransport.h"

using RunExit::Human;
using RunExit::Machine;
using RunExit::Stage;

namespace {

constexpr float EX = 1000.0f, EY = 2000.0f;

Human at(uint32_t id, bool inRing, bool alive = true) {
  Human h;
  h.id = id;
  h.alive = alive;
  h.x = inRing ? EX + 50.0f : EX + 5000.0f;
  h.y = EY;
  return h;
}

Machine opened() {
  Machine m;
  m.place(EX, EY);
  assert(m.open());
  assert(m.stage() == Stage::Open);
  return m;
}

// Runs the machine for up to `seconds`; returns when it left Leaving.
float runUntilBroll(Machine& m, const std::vector<Human>& humans,
                    float seconds = 200.0f) {
  float t = 0.0f;
  while (t < seconds) {
    t += 0.1f;
    if (m.update(0.1f, humans)) return t;
  }
  return -1.0f;
}

void testRule() {
  // Off until a map names the exit: the sim and maps without one.
  Machine off;
  assert(!off.enabled() && !off.open() && off.stage() == Stage::None);

  // Alone: reaching the ring starts a countdown, and being the only one
  // there cuts it to ALL_THERE_S.
  Machine alone = opened();
  assert(!alone.update(0.1f, {at(1, false)}));
  assert(alone.stage() == Stage::Open);
  assert(!alone.update(0.1f, {at(1, true)}));
  assert(alone.stage() == Stage::Leaving);
  const float aloneT = runUntilBroll(alone, {at(1, true)});
  assert(aloneT > 0.0f && aloneT <= RunExit::ALL_THERE_S + 0.3f);

  // With CPU heroes: they are not in the list the director passes, so a
  // human alone with three CPUs is still "everyone".
  Machine withCpus = opened();
  withCpus.update(0.1f, {at(1, true)});
  assert(runUntilBroll(withCpus, {at(1, true)}) <= RunExit::ALL_THERE_S + 0.3f);

  // A blocker: one human at the ring, one who never moves. The countdown
  // runs out anyway, in LEAVE_S, and nobody is waited for.
  Machine blocked = opened();
  const std::vector<Human> two = {at(1, true), at(2, false)};
  blocked.update(0.1f, two);
  assert(blocked.stage() == Stage::Leaving);
  assert(blocked.here() == 1 && blocked.counted() == 2);
  const float blockedT = runUntilBroll(blocked, two);
  assert(blockedT > RunExit::ALL_THERE_S && blockedT <= RunExit::LEAVE_S + 0.3f);

  // The first one stepping back out does not cancel it.
  Machine leaves = opened();
  leaves.update(0.1f, {at(1, true), at(2, false)});
  assert(leaves.stage() == Stage::Leaving);
  leaves.update(0.1f, {at(1, false), at(2, false)});
  assert(leaves.stage() == Stage::Leaving);
  assert(runUntilBroll(leaves, {at(1, false), at(2, false)}) > 0.0f);

  // A dead player does not count and does not block: the living one at the
  // ring is everyone.
  Machine dead = opened();
  const std::vector<Human> withDead = {at(1, true), at(2, false, false)};
  dead.update(0.1f, withDead);
  assert(dead.counted() == 1 && dead.here() == 1);
  assert(runUntilBroll(dead, withDead) <= RunExit::ALL_THERE_S + 0.3f);

  // A disconnect is a human gone from the list: the one left decides.
  Machine gone = opened();
  gone.update(0.1f, {at(1, true), at(2, false)});
  assert(gone.counted() == 2);
  assert(runUntilBroll(gone, {at(1, true)}) <= RunExit::LEAVE_S);

  // Nobody comes (everyone away or down): it starts by itself.
  Machine nobody = opened();
  float t = 0.0f;
  while (nobody.stage() == Stage::Open && t < 200.0f) {
    nobody.update(1.0f, {at(1, false)});
    t += 1.0f;
  }
  assert(nobody.stage() == Stage::Leaving && t >= RunExit::OPEN_WAIT_S - 1.0f);
  Machine nobodyAlive = opened();
  t = 0.0f;
  while (nobodyAlive.stage() == Stage::Open && t < 200.0f) {
    nobodyAlive.update(1.0f, {});
    t += 1.0f;
  }
  assert(nobodyAlive.stage() == Stage::Leaving);

  // The stages in order, and the title waits for everyone or the clock.
  Machine run = opened();
  run.update(0.1f, {at(1, true)});
  assert(runUntilBroll(run, {at(1, true)}) > 0.0f);
  assert(run.stage() == Stage::Broll);
  assert(!run.titleDone(1.0f, 1));  // not the title yet
  run.brollEnded();
  assert(run.stage() == Stage::Title);
  assert(!run.titleDone(1.0f, 2));
  assert(run.titleDone(0.1f, 0));  // all pressed
  Machine slow = opened();
  slow.update(0.1f, {at(1, true)});
  runUntilBroll(slow, {at(1, true)});
  slow.brollEnded();
  assert(!slow.titleDone(RunExit::TITLE_WAIT_S - 1.0f, 1));
  assert(slow.titleDone(2.0f, 1));  // nobody pressed: the clock
  std::cout << "exit rule ok\n";
}

void testLandsOnTitle() {
  using namespace RunEnding;
  assert(landsOnTitle(true, STAGE_TITLE, true, 3));    // in the run
  assert(!landsOnTitle(true, STAGE_TITLE, true, 0));   // left the run / new pick not handled yet
  assert(!landsOnTitle(true, STAGE_TITLE, false, 0));  // not listed
  assert(landsOnTitle(true, STAGE_TITLE, true, 20));   // rejoiner or late joiner with a hero
  assert(!landsOnTitle(true, STAGE_BROLL, true, 3));   // wrong stage
  assert(!landsOnTitle(true, 0, true, 3));
  assert(!landsOnTitle(false, STAGE_TITLE, true, 3));  // not in the world
  std::cout << "lands on title ok\n";
}

void testLook() {
  const float d = 10.5f;
  // The overworld alone until the last seconds; the title's picture exactly
  // at the end.
  assert(RunEnding::look(0.0f, d).pictureAlpha == 0.0f);
  assert(RunEnding::look(d - RunEnding::ZOOM_OFF_S - 0.01f, d).pictureAlpha == 0.0f);
  float last = 0.0f;
  for (float t = d - RunEnding::ZOOM_OFF_S; t <= d; t += 0.05f) {
    const RunEnding::Look l = RunEnding::look(t, d);
    assert(l.pictureAlpha >= last - 1e-4f);
    assert(l.pictureZoom >= 1.0f && l.pictureZoom <= RunEnding::PICTURE_ZOOM_FROM + 1e-4f);
    last = l.pictureAlpha;
  }
  const RunEnding::Look end = RunEnding::look(d, d);
  assert(end.pictureAlpha == 1.0f && end.pictureZoom == 1.0f);
  const RunEnding::Look rest = RunEnding::look(d - RunEnding::REST_S, d);
  assert(rest.pictureAlpha == 1.0f && rest.pictureZoom == 1.0f);
  std::cout << "ending look ok\n";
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
  uint32_t letDie = 0;  // one hero not kept on its feet (a death to count)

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
          if (id != letDie && p.characterId != 0 && p.health > 0.0f) {
            p.health = p.maxHealth;
          }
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
  void stand(uint32_t id, bool inRing) {
    Player& p = player(id);
    p.x = director().exitState().x() + (inRing ? 40.0f : 4000.0f);
    p.y = director().exitState().y();
  }
};

constexpr uint32_t ANN = 3, BEN = 4;

// Latest MatchState the server sent.
MatchStatePacket lastState(const std::vector<std::vector<uint8_t>>& packets) {
  MatchStatePacket out;
  bool any = false;
  for (const auto& m : packets) {
    if (m[0] != static_cast<uint8_t>(PacketType::MatchState)) continue;
    out = deserializeMatchState(m.data(), m.size());
    any = true;
  }
  assert(any);
  return out;
}

void testEndingOnTheServer(Harness& h) {
  CameraMoments::Table table;
  std::string error;
  const bool loaded =
      CameraMoments::loadFile("assets/camera_moments.csv", table, error);
  assert(loaded);
  CameraMoments::setTableForTests(table);
  const int broll = table.indexOf("exit_broll");
  assert(broll != 0);
  const float brollLength = table.byIndex(broll)->duration();
  assert(brollLength > 8.0f && brollLength < 13.0f);  // roughly ten seconds

  h.join(ANN, Arena::CharacterId::Volgore);
  h.join(BEN, Arena::CharacterId::Zephyr);
  h.start();
  MatchDirector& d = h.director();
  assert(d.exitState().enabled());  // the map names run_exit
  assert(d.exitState().stage() == Stage::None);

  // The exit opens when the run is won (--exit-now's path), the crew near it.
  d.debugFinishRun();
  assert(d.instanceRun().finished && !d.instanceRun().failed);
  assert(d.exitState().stage() == Stage::Open);
  h.tick(7);  // the match state goes out ten times a second
  MatchStatePacket s = lastState(h.drain());
  assert(s.exitStage == 1 && s.finished == 1 && s.restartIn == 0);
  assert(s.exitX == d.exitState().x() && s.exitY == d.exitState().y());

  // The old restart does not fire while the exit holds the run.
  h.tickSeconds(25.0f);
  assert(d.instanceRun().finished && d.exitState().stage() == Stage::Open);

  // Ann reaches the ring; Ben stays away (a blocker). A countdown runs.
  h.stand(ANN, true);
  h.stand(BEN, false);
  h.tick(7);
  s = lastState(h.drain());
  assert(s.exitStage == 2 && s.exitCounted == 2 && s.exitHere == 1 &&
         s.exitCountdown >= 7);

  // It runs out whatever Ben does: the b-roll moment starts for everyone.
  h.tickSeconds(RunExit::LEAVE_S + 0.5f);
  assert(h.game->cameraMomentRunning());
  assert(d.exitState().stage() == Stage::Broll);
  // The crew is held: the run's clock stops while it plays.
  const float clock = d.instanceRun().clock;
  h.drain();
  h.tickSeconds(2.0f);
  assert(d.instanceRun().clock == clock);
  std::vector<std::vector<uint8_t>> packets = h.drain();
  int momentPackets = 0;
  for (const auto& m : packets) {
    if (m[0] != static_cast<uint8_t>(PacketType::CameraMoment)) continue;
    const CameraMomentPacket p = deserializeCameraMoment(m.data(), m.size());
    assert(p.index == broll);
    momentPackets++;
  }
  assert(momentPackets >= 100);  // sent as state, every tick
  assert(lastState(packets).exitStage == 3);

  // A late joiner is told both the moment and the stage at once.
  EventBus::instance().publish(ClientConnectedEvent{1});
  bool toldMoment = false;
  for (const auto& m : h.drain()) {
    if (m[0] != static_cast<uint8_t>(PacketType::CameraMoment)) continue;
    const CameraMomentPacket p = deserializeCameraMoment(m.data(), m.size());
    toldMoment = p.index == broll && p.elapsed > 1.5f;
  }
  assert(toldMoment);
  h.tick(7);
  assert(lastState(h.drain()).exitStage == 3);

  // The moment ends where the table says, and the title picture follows.
  h.tickSeconds(brollLength);
  assert(!h.game->cameraMomentRunning());
  h.tick(8);
  assert(d.exitState().stage() == Stage::Title);
  assert(lastState(h.drain()).exitStage == 4);
  assert(d.phase() != Arena::MatchPhase::Lobby);

  // Ann presses (leaves the run); Ben has not: the run waits for him.
  send(ANN, serialize(AbandonMatchPacket()));
  h.tick(2);
  assert(d.phase() != Arena::MatchPhase::Lobby);
  assert(d.exitState().stage() == Stage::Title);
  // Ben presses too: everyone has left, back to the lobby.
  send(BEN, serialize(AbandonMatchPacket()));
  h.tick(8);
  assert(d.phase() == Arena::MatchPhase::Lobby);
  assert(d.exitState().stage() == Stage::None);
  s = lastState(h.drain());
  assert(s.exitStage == 0 && s.phase == static_cast<uint8_t>(Arena::MatchPhase::Lobby));

  // A second run starts: hero select, then play, as after any run.
  h.join(ANN, Arena::CharacterId::Volgore);
  h.start();
  assert(d.inCombat() && !d.instanceRun().finished);
  assert(d.exitState().stage() == Stage::None);
  std::cout << "ending on the server ok\n";
}

void testNobodyPressesAndAnewPick(Harness& h) {
  h.join(ANN, Arena::CharacterId::Volgore);
  h.join(BEN, Arena::CharacterId::Zephyr);
  h.start();
  MatchDirector& d = h.director();
  d.debugFinishRun();
  // Nobody reaches the ring in time: it starts by itself.
  h.tickSeconds(RunExit::OPEN_WAIT_S + RunExit::LEAVE_S + 1.0f);
  assert(d.exitState().stage() == Stage::Broll || h.game->cameraMomentRunning());
  h.tickSeconds(20.0f);
  assert(d.exitState().stage() == Stage::Title);
  // Nobody presses either: the lobby comes back by the clock, and the
  // players who never pressed are out of the run (a press goes home).
  h.tickSeconds(RunExit::TITLE_WAIT_S + 1.0f);
  assert(d.phase() == Arena::MatchPhase::Lobby);
  assert(h.player(ANN).characterId == 0 && h.player(BEN).characterId == 0);

  // Ann on the title, Ben goes home and picks a hero again at once: the old
  // run is closed for both, and Ben's pick is a lobby pick.
  h.join(ANN, Arena::CharacterId::Volgore);
  h.join(BEN, Arena::CharacterId::Zephyr);
  h.start();
  d.debugFinishRun();
  h.stand(ANN, true);
  h.stand(BEN, true);
  h.tickSeconds(RunExit::ALL_THERE_S + 1.0f);
  h.tickSeconds(15.0f);
  assert(d.exitState().stage() == Stage::Title);
  send(BEN, serialize(AbandonMatchPacket()));
  h.tick(2);
  assert(d.exitState().stage() == Stage::Title);
  CharacterSelectedPacket again;
  again.characterId = Arena::CharacterId::Zephyr;
  send(BEN, serialize(again));
  h.tick(2);
  assert(d.phase() == Arena::MatchPhase::Lobby);
  assert(h.player(ANN).characterId == 0 && h.player(BEN).characterId != 0);
  std::cout << "nobody presses / a new pick ok\n";
}

void testDisconnectAndWipe(Harness& h) {
  h.join(ANN, Arena::CharacterId::Volgore);
  h.join(BEN, Arena::CharacterId::Zephyr);
  h.start();
  MatchDirector& d = h.director();
  d.debugFinishRun();
  h.stand(ANN, true);
  h.stand(BEN, false);
  h.tick(2);
  assert(d.exitState().stage() == Stage::Leaving);
  // The blocker drops off: Ann is everyone now, and it is cut short.
  EventBus::instance().publish(ClientDisconnectedEvent{BEN});
  h.tickSeconds(RunExit::ALL_THERE_S + 1.0f);
  assert(h.game->cameraMomentRunning() || d.exitState().stage() == Stage::Broll);
  // Let it play out; Ann presses: the lobby is back with nobody in it.
  h.tickSeconds(20.0f);
  assert(d.exitState().stage() == Stage::Title);
  send(ANN, serialize(AbandonMatchPacket()));
  h.tick(2);
  assert(d.phase() == Arena::MatchPhase::Lobby);

  // A wipe keeps today's behaviour: the result, then a fresh run, no exit.
  h.keepOnFeet = false;
  h.join(ANN, Arena::CharacterId::Zephyr);
  h.start();
  h.player(ANN).health = 0.0f;
  h.tick(8);
  assert(d.instanceRun().finished && d.instanceRun().failed);
  assert(d.exitState().stage() == Stage::None);
  assert(lastState(h.drain()).restartIn > 0);
  h.tickSeconds(21.0f);  // the result holds, then a fresh run from the start
  assert(!d.instanceRun().finished);
  std::cout << "disconnect and wipe ok\n";
}

// ---- the run recap -----------------------------------------------------------

// All the RunRecap packets in what the server sent, in order.
std::vector<RunRecapPacket> recapsIn(
    const std::vector<std::vector<uint8_t>>& packets) {
  std::vector<RunRecapPacket> out;
  for (const auto& m : packets) {
    if (m[0] == static_cast<uint8_t>(PacketType::RunRecap)) {
      out.push_back(deserializeRunRecap(m.data(), m.size()));
    }
  }
  return out;
}

const RunRecapRow* rowOf(const RunRecapPacket& r, uint32_t id) {
  for (const RunRecapRow& row : r.rows) {
    if (row.playerId == id) return &row;
  }
  return nullptr;
}

// What the live meters would show for a hero: the last MeterLedger sent,
// summed over every button.
uint64_t meterSum(const std::vector<std::vector<uint8_t>>& packets,
                  uint32_t hero, bool healing) {
  uint64_t sum = 0;
  for (const auto& m : packets) {
    if (m[0] != static_cast<uint8_t>(PacketType::MeterLedger)) continue;
    const MeterLedgerPacket p = deserializeMeterLedger(m.data(), m.size());
    if (p.heroId != hero) continue;
    sum = 0;
    for (int i = 0; i < METER_SOURCES; i++) {
      sum += healing ? p.healing[i] : p.damage[i];
    }
  }
  return sum;
}

// Real damage and healing through the ability system; returns what was applied.
float hit(Harness& h, uint32_t attacker, float amount) {
  float applied = 0.0f;
  for (auto& [id, e] : h.game->getEnemySystem()->getEnemies()) {
    if (e.state == EnemyState::Dead || e.isBoss()) continue;
    applied = h.game->getAbilitySystem()->damageEnemy(attacker, e, amount);
    if (applied > 0.0f) break;
  }
  assert(applied > 0.0f);
  return applied;
}

void testMomentsLog() {
  RunRecap::Moments log;
  assert(log.best().empty());  // nothing happened: nothing shown
  log.note(RoleMoment::Burst, 3, 800.0f);
  log.note(RoleMoment::Burst, 4, 1200.0f);
  log.note(RoleMoment::Burst, 4, 500.0f);
  log.note(RoleMoment::Pull, 5, 3.0f, 2.0f);
  log.note(RoleMoment::Pull, 6, 5.0f, 4.0f);
  log.note(RoleMoment::Pull, 5, 5.0f, 3.5f);  // as many, faster: the best
  log.note(RoleMoment::Save, 8);
  log.note(RoleMoment::Save, 7);
  log.note(RoleMoment::Save, 7);
  log.note(RoleMoment::Save, 8);   // 7 and 8 tie on two: the lower id
  log.note(RoleMoment::Play, 9);
  log.note(RoleMoment::Play, 9);
  log.note(99, 1);  // not a moment: ignored
  const auto best = log.best();
  assert(best.size() == 4);
  assert(best[0].kind == RoleMoment::Burst && best[0].heroId == 4 &&
         best[0].value == 1200 && best[0].count == 2);
  assert(best[1].kind == RoleMoment::Save && best[1].heroId == 7 &&
         best[1].count == 2);
  assert(best[2].kind == RoleMoment::Pull && best[2].heroId == 5 &&
         best[2].value == 5 && best[2].tenths == 35 && best[2].count == 2);
  assert(best[3].kind == RoleMoment::Play && best[3].heroId == 9 &&
         best[3].count == 2);
  log.reset();
  assert(log.best().empty());
  assert(RunRecap::since(10, 4) == 6 && RunRecap::since(4, 10) == 0);
  std::cout << "role moments log ok\n";
}


// The client's copy of a recap, and when "already shown" holds. The run
// number restarts with every server process, so a run is told apart by the
// server's epoch as well, and a copy that was never shown does not outlive
// its connection.
RunRecapPacket recapOf(uint32_t epoch, uint16_t run) {
  RunRecapPacket p;
  p.epoch = epoch;
  p.run = run;
  return p;
}

void pressTitleThenRecap() {
  RunRecap::store().endingTitle = true;
  assert(RunRecap::recapNext());
  RunRecap::shown();
  RunRecap::store().endingTitle = false;
}

void testRecapStore() {
  RunRecap::reset();
  // Run 1 of a server is shown...
  RunRecap::received(recapOf(111, 1));
  pressTitleThenRecap();
  assert(!RunRecap::store().packet);
  // ...and run 1 of another host (or the same host after a restart: the run
  // number starts again) is a different run, and shows.
  RunRecap::received(recapOf(222, 1));
  assert(RunRecap::store().packet.has_value());
  pressTitleThenRecap();

  // A rejoin at the ending hears the same recap again: not shown twice.
  RunRecap::received(recapOf(222, 1));
  assert(!RunRecap::store().packet.has_value());
  // Leaving and coming back to the same server (the memory goes with the
  // connection, the shown run does not) hears it again: still once.
  RunRecap::connectionChanged();
  RunRecap::received(recapOf(222, 1));
  assert(!RunRecap::store().packet.has_value());
  // A second run on the same host shows its own.
  RunRecap::received(recapOf(222, 2));
  assert(RunRecap::store().packet.has_value());
  pressTitleThenRecap();

  // A recap that was never shown (disconnect, quit to home) is not kept into
  // a later run, or a later server.
  RunRecap::received(recapOf(222, 3));
  RunRecap::store().endingTitle = true;
  RunRecap::connectionChanged();
  assert(!RunRecap::store().packet.has_value());
  assert(!RunRecap::recapNext());
  // A reconnect at the ending is sent it again, and shows it once.
  RunRecap::received(recapOf(222, 3));
  assert(RunRecap::store().packet.has_value());
  pressTitleThenRecap();
  std::cout << "recap store ok\n";
}

void testRecapOnTheServer(Harness& h) {
  constexpr uint32_t CHI = 5;
  h.join(ANN, Arena::CharacterId::Volgore);
  h.join(BEN, Arena::CharacterId::Zephyr);
  h.join(CHI, Arena::CharacterId::Mina);
  h.start();
  MatchDirector& d = h.director();
  assert(d.runRecap() == nullptr);  // nothing before a win

  // Real work: Ann deals damage and heals Ben; Chi deals some, then Ben dies
  // (a death on his row) and Chi goes home (a leaver keeps her row).
  const float annDamage = hit(h, ANN, 90.0f) + hit(h, ANN, 70.0f);
  const float chiDamage = hit(h, CHI, 40.0f);
  Player& ben = h.player(BEN);
  ben.health = ben.maxHealth - 60.0f;
  const float healed = h.game->getAbilitySystem()->healPlayer(ANN, ben, 45.0f);
  assert(healed > 0.0f);
  h.letDie = BEN;
  ben.health = 0.0f;
  h.tick(4);
  assert(d.instanceRun().deaths == 1 && h.player(BEN).isDead());
  send(CHI, serialize(AbandonMatchPacket()));
  h.tick(2);
  assert(h.player(CHI).characterId == 0);
  // Dan joins and leaves at once, doing nothing: not part of the recap.
  constexpr uint32_t DAN = 6;
  h.join(DAN, Arena::CharacterId::Isaac);
  h.tick(2);
  send(DAN, serialize(AbandonMatchPacket()));
  h.tick(2);
  h.tickSeconds(0.7f);  // the meters go out twice a second
  const auto meters = h.drain();

  // The win: the recap is taken that tick, from the server's own count.
  d.debugFinishRun();
  const RunRecapPacket* recap = d.runRecap();
  assert(recap != nullptr);
  assert(recap->clock == d.instanceRun().clock);
  assert(recap->deaths == 1);
  assert(recap->rows.size() == 3);
  const RunRecapRow* ann = rowOf(*recap, ANN);
  const RunRecapRow* bn = rowOf(*recap, BEN);
  const RunRecapRow* chi = rowOf(*recap, CHI);
  assert(ann && bn && chi);  // the leaver is listed
  assert(ann->characterId == Arena::CharacterId::Volgore && !ann->cpu);
  assert(chi->characterId == Arena::CharacterId::Mina);  // her last hero
  assert(rowOf(*recap, DAN) == nullptr);  // left, did nothing: not listed
  assert(std::fabs(static_cast<float>(ann->damage) - annDamage) <= 1.0f);
  assert(std::fabs(static_cast<float>(chi->damage) - chiDamage) <= 1.0f);
  assert(std::fabs(static_cast<float>(ann->healing) - healed) <= 1.0f);
  assert(bn->damage == 0 && bn->healing == 0);
  assert(ann->deaths == 0 && bn->deaths == 1 && chi->deaths == 0);
  uint32_t deathSum = 0;
  for (const RunRecapRow& r : recap->rows) deathSum += r.deaths;
  assert(deathSum == recap->deaths);
  // The same as the live meters: the number a client saw all run.
  assert(meterSum(meters, ANN, false) == ann->damage);
  assert(meterSum(meters, ANN, true) == ann->healing);
  // (A hero who left before the next meter send is not in it: the meters
  // only send for heroes in the run. The recap is the server's count.)

  // Sent once, reliably, as the win happens; not again every tick.
  h.tick(2);
  auto sent = h.drain();
  std::vector<RunRecapPacket> heard = recapsIn(sent);
  assert(heard.size() == 1);
  assert(heard[0].rows.size() == 3 && heard[0].clock == recap->clock);
  const RunRecapRow* heardAnn = rowOf(heard[0], ANN);
  assert(heardAnn && heardAnn->damage == ann->damage);
  h.tickSeconds(3.0f);
  assert(recapsIn(h.drain()).empty());

  // A late joiner at the ending gets it too, as they arrive. (The in-memory
  // transport carries one client, id 1.)
  EventBus::instance().publish(ClientConnectedEvent{1});
  heard = recapsIn(h.drain());
  assert(heard.size() == 1 && heard[0].rows.size() == 3);

  // Everyone goes home; the lobby holds no recap, and a joiner there is not
  // sent one.
  send(ANN, serialize(AbandonMatchPacket()));
  send(BEN, serialize(AbandonMatchPacket()));
  h.tick(8);
  assert(d.phase() == Arena::MatchPhase::Lobby);
  assert(d.runRecap() == nullptr);
  h.drain();
  EventBus::instance().publish(ClientConnectedEvent{1});
  assert(recapsIn(h.drain()).empty());

  // A second run starts clean: its own numbers, its own heroes.
  h.letDie = 0;
  h.join(ANN, Arena::CharacterId::Volgore);
  h.start();
  assert(d.runRecap() == nullptr && d.instanceRun().deaths == 0);
  const float second = hit(h, ANN, 25.0f);
  d.debugFinishRun();
  recap = d.runRecap();
  assert(recap && recap->deaths == 0);
  assert(recap->rows.size() == 1);  // Ben and Chi were not in this run
  const RunRecapRow* again = rowOf(*recap, ANN);
  assert(again && std::fabs(static_cast<float>(again->damage) - second) <= 1.0f);
  assert(again->healing == 0 && again->deaths == 0);
  h.tick(2);
  heard = recapsIn(h.drain());
  assert(heard.size() == 1 && heard[0].run != 0);
  // It is a different run to the meters, so a client keeps it apart.
  send(ANN, serialize(AbandonMatchPacket()));
  h.tick(8);
  assert(d.phase() == Arena::MatchPhase::Lobby);
  std::cout << "recap on the server ok\n";
}


// More heroes take part in a long run than there are rows (leavers, joiners,
// stand-ins use up places): anyone in the run at the win is always listed,
// the rest fill what is left, those who gave most first, the packet stays
// bounded, and the crew row counts everyone.
void testRecapManyHeroes(Harness& h) {
  h.letDie = 0;
  h.join(ANN, Arena::CharacterId::Volgore);
  h.start();
  MatchDirector& d = h.director();
  // Ten heroes pass through; each deals more than the one before, and the
  // first one dies before leaving (a death on a hero who may get no row).
  uint64_t crewDamage = static_cast<uint64_t>(hit(h, ANN, 33.0f));
  const uint32_t FIRST = 20;
  const int GUESTS = 10;
  for (int i = 0; i < GUESTS; i++) {
    const uint32_t id = FIRST + i;
    h.join(id, Arena::CharacterId::Zephyr);
    h.tick(2);
    crewDamage += static_cast<uint64_t>(hit(h, id, 10.0f * (i + 1)));
    h.tick(2);
    if (i == 0) {
      h.letDie = id;
      h.player(id).health = 0.0f;
      h.tick(3);
      h.letDie = 0;
    }
    send(id, serialize(AbandonMatchPacket()));
    h.tick(3);
  }
  // A late hero arrives when every place is long gone, and goes down.
  constexpr uint32_t LATE = 60;
  h.join(LATE, Arena::CharacterId::Mina);
  h.tick(2);
  h.letDie = LATE;
  h.player(LATE).health = 0.0f;
  h.tick(3);
  assert(d.instanceRun().deaths == 2);

  d.debugFinishRun();
  const RunRecapPacket* recap = d.runRecap();
  assert(recap != nullptr);
  assert(recap->rows.size() == static_cast<size_t>(RUN_RECAP_MAX_ROWS));
  assert(serialize(*recap).size() <= RUN_RECAP_MAX_BYTES);  // bounded
  // Everyone in the run now is listed, even the late one with nothing but a
  // death; the leavers who gave most fill the rest.
  assert(rowOf(*recap, ANN) && rowOf(*recap, LATE));
  assert(rowOf(*recap, LATE)->deaths == 1);
  const RunRecapRow* best = rowOf(*recap, FIRST + GUESTS - 1);
  assert(best != nullptr);
  assert(rowOf(*recap, FIRST + 1) == nullptr);  // gave least, cut
  // The crew row is everyone's, not the rows': its damage is all that was
  // dealt, its deaths are the run's, and "more" says how many are not shown.
  assert(std::fabs(static_cast<double>(recap->crewDamage) -
                   static_cast<double>(crewDamage)) <= 12.0);
  uint64_t listed = 0;
  for (const RunRecapRow& r : recap->rows) listed += r.damage;
  assert(listed < recap->crewDamage);
  assert(recap->deaths == 2);
  assert(recap->more == GUESTS + 2 - (RUN_RECAP_MAX_ROWS - 0));
  // The first guest died and left with little: counted in the crew, not
  // listed.
  assert(rowOf(*recap, FIRST) == nullptr);
  // The wire carries it.
  const RunRecapPacket back =
      deserializeRunRecap(serialize(*recap).data(), serialize(*recap).size());
  assert(back.more == recap->more && back.crewDamage == recap->crewDamage);
  h.tick(2);
  assert(recapsIn(h.drain()).size() == 1);

  send(ANN, serialize(AbandonMatchPacket()));
  send(LATE, serialize(AbandonMatchPacket()));
  h.letDie = 0;
  h.tick(8);
  assert(d.phase() == Arena::MatchPhase::Lobby);
  std::cout << "recap with more heroes than rows ok\n";
}

// A wipe makes no recap (today's behaviour).
void testRecapCpuAndWipe(Harness& h) {
  h.join(ANN, Arena::CharacterId::Zephyr);
  h.start();
  MatchDirector& d = h.director();
  h.keepOnFeet = false;
  h.player(ANN).health = 0.0f;
  h.tick(8);
  assert(d.instanceRun().finished && d.instanceRun().failed);
  assert(d.runRecap() == nullptr);  // a wipe keeps today's behaviour
  h.keepOnFeet = true;
  h.tickSeconds(21.0f);
  send(ANN, serialize(AbandonMatchPacket()));
  h.tick(8);
  std::cout << "no recap on a wipe ok\n";
}

}  // namespace

int main() {
  Logger::init();
  ItemRegistry::instance().loadFromCSV("assets/items.csv");
  testRule();
  testLandsOnTitle();
  testLook();
  testMomentsLog();
  // One server for all of it: a ServerGameState stays subscribed to the
  // event bus for the life of the process.
  Harness h;
  testEndingOnTheServer(h);
  testNobodyPressesAndAnewPick(h);
  testDisconnectAndWipe(h);
  testRecapStore();
  testRecapOnTheServer(h);
  testRecapManyHeroes(h);
  testRecapCpuAndWipe(h);
  std::cout << "all run exit tests passed\n";
  return 0;
}
