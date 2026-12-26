// Scripted camera moments (include/CameraMoment.h): the timeline maths, the
// data checks, every screen in step from the server's clock, the camera and
// input handed back, and the fight held still on the real server while a
// moment runs.
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "AbilitySystem.h"
#include "MapSelectionState.h"
#include "Camera.h"
#include "CameraMoment.h"
#include "CollisionSystem.h"
#include "EffectManager.h"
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

using namespace CameraMoments;

namespace {

constexpr float TICK = 1.0f / 60.0f;

bool near(float a, float b, float eps = 0.01f) {
  return std::fabs(a - b) <= eps;
}

// A small moment used throughout: bars 0.5 / 0.5, a linear leg to (100, 0) at
// zoom 2 (2 s, then holds 1 s), then back to the hero (2 s).
const char* TEST_CSV =
    "moment,target,ref,x,y,zoom,travel,hold,ease\n"
    "# a comment\n"
    "demo,bars,,,,,0.5,0.5,\n"
    "demo,pos,,100,0,2,2,1,linear\n"
    "demo,hero,,,,,2,0,linear\n"
    "other,boss,,10,20,1.5,1,0,smooth\n"
    "other,hero,,,,,1,0,\n";

Table testTable() {
  Table t;
  std::string error;
  bool ok = parse(TEST_CSV, "test", t, error);
  if (!ok) std::cerr << error << std::endl;
  assert(ok);
  return t;
}

Resolver whereHeroIs(float hx, float hy) {
  Resolver r;
  r.hero = [hx, hy](float& x, float& y) {
    x = hx;
    y = hy;
    return true;
  };
  return r;
}

// ---- timeline maths ----------------------------------------------------------

void testTimelineMaths() {
  Table t = testTable();
  assert(t.moments.size() == 2);
  const Moment& m = *t.byIndex(t.indexOf("demo"));
  assert(near(m.duration(), 5.0f));
  assert(near(m.barsIn, 0.5f) && near(m.barsOut, 0.5f));

  const Shot start{0.0f, 0.0f, 1.0f, 0.0f};
  const Resolver r = whereHeroIs(30.0f, 40.0f);

  // t = 0: where it began, bars open.
  Shot s = sample(m, 0.0f, start, r);
  assert(near(s.x, 0.0f) && near(s.y, 0.0f) && near(s.zoom, 1.0f));
  assert(near(s.bars, 0.0f));
  // Halfway through the linear leg: halfway there, halfway to zoom 2.
  s = sample(m, 1.0f, start, r);
  assert(near(s.x, 50.0f) && near(s.zoom, 1.5f));
  assert(near(s.bars, 1.0f));  // bars are fully in after 0.5 s
  // End of the leg and through the hold.
  s = sample(m, 2.0f, start, r);
  assert(near(s.x, 100.0f) && near(s.zoom, 2.0f));
  s = sample(m, 2.9f, start, r);
  assert(near(s.x, 100.0f) && near(s.zoom, 2.0f));
  // Halfway back (leg 3 runs 3 .. 5 s): from (100,0) toward the hero (30,40)
  // at the starting zoom.
  s = sample(m, 4.0f, start, r);
  assert(near(s.x, 65.0f) && near(s.y, 20.0f) && near(s.zoom, 1.5f));
  // The end is exactly the hero at the starting zoom, bars open.
  s = sample(m, 5.0f, start, r);
  assert(near(s.x, 30.0f) && near(s.y, 40.0f) && near(s.zoom, 1.0f));
  assert(near(s.bars, 0.0f));
  // Past the end clamps; before the start clamps.
  s = sample(m, 99.0f, start, r);
  assert(near(s.x, 30.0f) && near(s.zoom, 1.0f));
  s = sample(m, -3.0f, start, r);
  assert(near(s.x, 0.0f));
  // The hero moves while the camera is on its way: the return follows them.
  s = sample(m, 5.0f, start, whereHeroIs(-7.0f, 9.0f));
  assert(near(s.x, -7.0f) && near(s.y, 9.0f));

  // Easing: ends fixed, smooth is flat at both ends, in is slow first, out
  // fast first, all monotonic.
  for (Ease e : {Ease::Linear, Ease::In, Ease::Out, Ease::Smooth}) {
    assert(near(ease(e, 0.0f), 0.0f) && near(ease(e, 1.0f), 1.0f));
    float last = 0.0f;
    for (int i = 1; i <= 20; i++) {
      const float v = ease(e, i / 20.0f);
      assert(v >= last - 1e-6f);
      last = v;
    }
  }
  assert(ease(Ease::In, 0.5f) < 0.5f);
  assert(ease(Ease::Out, 0.5f) > 0.5f);
  assert(near(ease(Ease::Smooth, 0.5f), 0.5f));
  assert(ease(Ease::Smooth, 0.1f) < 0.1f);

  // A boss that is not there leaves the camera where it was; one that is, is
  // looked at with its offset.
  const Moment& other = *t.byIndex(t.indexOf("other"));
  s = sample(other, 1.0f, start, r);
  assert(near(s.x, 0.0f) && near(s.y, 0.0f));
  Resolver withBoss = r;
  withBoss.boss = [](float& x, float& y) {
    x = 500.0f;
    y = 600.0f;
    return true;
  };
  s = sample(other, 1.0f, start, withBoss);
  assert(near(s.x, 510.0f) && near(s.y, 620.0f) && near(s.zoom, 1.5f));

  // A marker is looked up by name.
  Table mt;
  std::string error;
  assert(parse("m,marker,door,5,5,1,1,0,\nm,hero,,,,,1,0,\n", "t", mt, error));
  Resolver withMarker = r;
  withMarker.marker = [](const std::string& n, float& x, float& y) {
    if (n != "door") return false;
    x = 1000.0f;
    y = 2000.0f;
    return true;
  };
  s = sample(*mt.byIndex(1), 1.0f, start, withMarker);
  assert(near(s.x, 1005.0f) && near(s.y, 2005.0f));
  assert(checkMarkers(mt, withMarker.marker, error));
  withMarker.marker = [](const std::string&, float&, float&) { return false; };
  assert(!checkMarkers(mt, withMarker.marker, error));
  assert(error.find("door") != std::string::npos);
  std::cout << "timeline maths ok\n";
}

// ---- data validation ---------------------------------------------------------

bool rejects(const std::string& csv, const std::string& expectInMessage) {
  Table t;
  std::string error;
  if (parse(csv, "x.csv", t, error)) return false;
  if (error.find(expectInMessage) == std::string::npos) {
    std::cerr << "wrong message: " << error << " (wanted '" << expectInMessage
              << "')\n";
    return false;
  }
  return error.find("x.csv") != std::string::npos;  // names its source
}

// A cue is a named beat at a second of the moment's clock; every screen
// reads it from the server's time.
void testCues() {
  const char* csv =
      "moment,target,ref,x,y,zoom,travel,hold,ease\n"
      "roary,pos,,0,0,1,1,3,\n"
      "roary,hero,,,,,1,0,\n"
      "roary,cue,roar,,,,2.5,,\n";
  Table t;
  std::string error;
  assert(parse(csv, "cue", t, error));
  const Moment* m = t.byIndex(1);
  assert(m && m->cues.size() == 1 && m->cues[0].name == "roar");
  assert(near(m->cues[0].at, 2.5f) && near(m->duration(), 5.0f));
  Viewer v(&t);
  assert(v.cueAge("roar") < 0.0f);  // no moment running
  v.onPacket(1, 2.0f);
  assert(v.cueAge("roar") < 0.0f);  // not landed yet
  assert(v.cueAge("nothing") < 0.0f);
  v.advance(0.6f);
  v.onPacket(1, 2.6f);
  assert(near(v.cueAge("roar"), 0.1f, 0.06f));  // landed 0.1 s ago
  v.onPacket(0, 0.0f);
  assert(v.cueAge("roar") < 0.0f);  // over
  // Bad cues name the line.
  Table bad;
  for (const char* row :
       {"roary,cue,,,,,2,,\n", "roary,cue,Roar,,,,2,,\n",
        "roary,cue,roar,1,,,2,,\n", "roary,cue,roar,,,,2,1,\n",
        "roary,cue,roar,,,,2,,\nroary,cue,roar,,,,3,,\n",
        "roary,cue,roar,,,,5,,\n"}) {
    const std::string text =
        "roary,pos,,0,0,1,1,3,\nroary,hero,,,,,1,0,\n" + std::string(row);
    assert(!parse(text, "cue", bad, error));
    assert(!error.empty());
  }
  std::cout << "cues ok\n";
}

void testValidation() {
  const std::string hero = "m,hero,,,,,1,0,\n";
  assert(rejects("m,pos,,1,1\n", "line 1: expected 9 columns"));
  assert(rejects("M,pos,,1,1,1,1,0,\n" + hero, "lowercase"));
  assert(rejects("m,fly,,1,1,1,1,0,\n" + hero, "unknown target 'fly'"));
  assert(rejects("m,pos,,,,1,1,0,\n" + hero, "x"));
  assert(rejects("m,pos,,abc,1,1,1,0,\n" + hero, "x 'abc'"));
  assert(rejects("m,pos,,1,1,9,1,0,\n" + hero, "zoom"));
  assert(rejects("m,pos,,1,1,0.1,1,0,\n" + hero, "zoom"));
  assert(rejects("m,pos,,1,1,1,-1,0,\n" + hero, "travel"));
  assert(rejects("m,pos,,1,1,1,1,99,\n" + hero, "hold"));
  assert(rejects("m,pos,,1,1,1,1,0,bounce\n" + hero, "unknown ease"));
  assert(rejects("m,marker,,1,1,1,1,0,\n" + hero, "marker point needs"));
  assert(rejects("m,pos,door,1,1,1,1,0,\n" + hero, "only a marker"));
  assert(rejects("m,pos,,1,1,1,1,0,\n", "needs at least one shot"));
  assert(rejects("m,pos,,1,1,1,1,0,\nm,pos,,2,2,1,1,0,\n",
                 "must end with a hero point"));
  assert(rejects("m,hero,,,,,1,0,\nm,pos,,1,1,1,1,0,\n",
                 "hero point must be the last"));
  assert(rejects("m,pos,,1,1,1,0.1,0,\nm,hero,,,,,0.1,0,\n",
                 "must be 0.5 to"));
  assert(rejects("m,pos,,1,1,1,1,0,\nn,pos,,1,1,1,1,0,\nm,pos,,1,1,1,1,0,\n",
                 "reappears"));
  assert(rejects("m,bars,,,,,0.1,0.1,\nm,bars,,,,,0.1,0.1,\nm,pos,,1,1,1,1,0,\n" +
                     hero,
                 "two bars rows"));
  assert(rejects("m,bars,,,,,3,3,\nm,pos,,1,1,1,1,0,\n" + hero,
                 "bars take longer"));
  assert(rejects("# nothing\n", "no moments"));
  // A line number is the file's own.
  assert(rejects("# c\n\nm,pos,,1,1,1,1,0,nope\n", "line 3"));

  // The file the game ships parses, and has the sample moment.
  Table shipped;
  std::string error;
  const bool ok = loadFile("assets/camera_moments.csv", shipped, error);
  if (!ok) std::cerr << error << "\n";
  assert(ok);
  assert(shipped.indexOf("sample") != 0);
  std::string missing;
  assert(!loadFile("assets/no_such_file.csv", shipped, missing));
  assert(missing.find("no_such_file") != std::string::npos);
  std::cout << "validation ok\n";
}

// ---- every screen in step ------------------------------------------------------

void testTwoViewersInStep() {
  Table t = testTable();
  Playback server;
  const int idx = t.indexOf("demo");
  assert(server.start(t, idx));
  Viewer a(&t), b(&t), late(&t);
  Camera camA(1280, 720), camB(1280, 720), camLate(1280, 720);
  const Resolver where = whereHeroIs(0.0f, 0.0f);
  bool lateJoined = false;
  int ticks = 0, compared = 0, lateCompared = 0;
  float worst = 0.0f;
  while (server.running()) {
    const bool still = server.tick(TICK);
    ticks++;
    const int index = still ? server.index() : 0;
    const float elapsed = still ? server.elapsed() : 0.0f;
    // A hears everything. B loses a third of the packets (not the last ones)
    // and its own clock runs a little uneven.
    a.onPacket(index, elapsed);
    if (!still || ticks % 3 != 0) b.onPacket(index, elapsed);
    if (server.elapsed() > 3.0f && !lateJoined && still) lateJoined = true;
    if (lateJoined) late.onPacket(index, elapsed);
    a.advance(TICK);
    b.advance(TICK * (ticks % 2 ? 1.05f : 0.95f));
    late.advance(TICK);
    a.apply(camA, where);
    b.apply(camB, where);
    late.apply(camLate, where);
    if (a.active() && b.active()) {
      worst = std::max(worst, std::fabs(camA.x - camB.x));
      worst = std::max(worst, std::fabs(camA.zoom - camB.zoom));
      compared++;
    }
    if (a.active() && late.active() && server.elapsed() > 3.5f) {
      // Past the first leg every screen shows the same shot.
      assert(near(camA.x, camLate.x, 0.8f) && near(camA.zoom, camLate.zoom, 0.05f));
      lateCompared++;
    }
  }
  assert(ticks >= 299 && ticks <= 302);  // 5 s at 60 Hz
  assert(compared > 250 && lateCompared > 50);
  // Two screens, one with a third of its packets lost: within a pixel or so.
  assert(worst < 1.5f);
  // They let go together, and the cameras are back as they were.
  assert(!a.active() && !b.active() && !late.active());
  a.apply(camA, where);
  b.apply(camB, where);
  assert(!camA.scripted && !camB.scripted);
  assert(camA.isLocked() == Config::CameraView::START_LOCKED);
  std::cout << "two viewers in step ok (worst " << worst << " px)\n";
}

LocalInputEvent pressing(uint8_t buttons, bool lmb = false, uint8_t order = 0);

void testCameraHandedBack() {
  Table t = testTable();
  const int idx = t.indexOf("demo");
  const Resolver where = whereHeroIs(12.0f, 34.0f);
  for (Camera::Mode mode : {Camera::Mode::Locked, Camera::Mode::Unlocked}) {
    Camera cam(1280, 720);
    cam.setMode(mode);
    cam.zoom = 0.9f;
    cam.x = 200.0f;
    cam.y = 300.0f;
    Viewer v(&t);
    v.onPacket(idx, 1.0f);
    v.apply(cam, where);
    assert(cam.scripted && !cam.isFollowing());
    assert(v.bars() > 0.0f);
    // The cursor does not pan a scripted camera, and Y changes only what
    // comes back.
    const float xBefore = cam.x;
    cam.pan(0, 0, 0.016f);
    assert(cam.x == xBefore);
    cam.toggleMode();
    // The server ends it cut short: the next packet says no moment.
    v.onPacket(0, 0.0f);
    v.apply(cam, where);
    assert(!cam.scripted && cam.zoom == 0.9f);
    assert(cam.mode == (mode == Camera::Mode::Locked ? Camera::Mode::Unlocked
                                                     : Camera::Mode::Locked));
    assert(v.bars() == 0.0f);
  }
  // Every packet lost, the server gone: it lets go by itself.
  Camera cam(1280, 720);
  cam.zoom = 1.1f;
  Viewer v(&t);
  v.onPacket(idx, 1.0f);
  v.apply(cam, where);
  assert(cam.scripted);
  for (int i = 0; i < 20; i++) v.advance(TICK);  // 0.33 s: still waiting
  assert(v.active());
  for (int i = 0; i < 20; i++) v.advance(TICK);  // past SILENCE_LIMIT
  assert(!v.active());
  v.apply(cam, where);
  assert(!cam.scripted && cam.zoom == 1.1f);
  // A moment this client has never heard of does not hold the camera.
  Viewer unknown(&t);
  unknown.onPacket(77, 0.0f);
  assert(!unknown.active());
  // ...but the server is holding this player's hero, so input is held and the
  // bars show (the freeze is explained), the camera is untouched, and it all
  // lets go when the server says so or goes quiet.
  assert(unknown.holding() && unknown.holdingInput());
  Camera plain(1280, 720);
  unknown.apply(plain, where);
  assert(!plain.scripted && unknown.bars() == 1.0f);
  LocalInputEvent held = pressing(InputButtons::Primary);
  unknown.filterInput(held);
  assert(held.buttons == 0 && !held.moveRight);
  unknown.onPacket(0, 0.0f);
  assert(!unknown.holding());
  unknown.apply(plain, where);
  assert(unknown.bars() == 0.0f);
  unknown.onPacket(77, 0.0f);
  for (int i = 0; i < 40; i++) unknown.advance(TICK);  // the server went quiet
  assert(!unknown.holding());
  // No table at all (a client built without the data): same.
  Viewer noTable(nullptr);
  noTable.onPacket(1, 0.0f);
  assert(noTable.holding());
  noTable.onPacket(0, 0.0f);
  assert(!noTable.holding());
  // It runs past its length with no end packet: lets go after the grace.
  Viewer slow(&t);
  slow.onPacket(idx, 4.9f);
  for (int i = 0; i < 25; i++) slow.advance(TICK);  // 0.42 s, past 5 + 0.25
  assert(!slow.active());
  std::cout << "camera handed back ok\n";
}

// ---- input held, and not leaking -----------------------------------------------

LocalInputEvent pressing(uint8_t buttons, bool lmb, uint8_t order) {
  LocalInputEvent in{};
  in.moveRight = true;
  in.buttons = buttons;
  in.lmbHeld = lmb;
  in.order = order;
  in.attackMoveArmed = true;
  return in;
}

void testInputHeldAndNotLeaking() {
  Table t = testTable();
  const int idx = t.indexOf("demo");
  Viewer v(&t);
  // Before: input passes untouched.
  LocalInputEvent in = pressing(InputButtons::Primary | InputButtons::Special);
  v.filterInput(in);
  assert(in.moveRight && in.buttons == (InputButtons::Primary | InputButtons::Special));

  v.onPacket(idx, 0.5f);
  // During: nothing gets through (keyboard, mouse and pad all end up in this
  // struct), and a click order is dropped, not kept.
  in = pressing(InputButtons::Primary | InputButtons::Mobility, true, 3);
  v.filterInput(in);
  assert(!in.moveRight && in.buttons == 0 && in.order == 0 && !in.lmbHeld);
  assert(!in.attackMoveArmed);
  in = pressing(InputButtons::Primary | InputButtons::Mobility, true, 3);
  v.filterInput(in);
  assert(in.buttons == 0);

  // It ends while Primary and Mobility (and the pointer) are still down.
  v.onPacket(0, 0.0f);
  assert(!v.active());
  in = pressing(InputButtons::Primary | InputButtons::Mobility, true, 3);
  v.filterInput(in);
  // Held through the end: they do not fire. Walking carries on.
  assert(in.buttons == 0 && !in.lmbHeld && in.order == 0);
  assert(in.moveRight);
  // A new button pressed now works at once, the held ones still do not.
  in = pressing(InputButtons::Primary | InputButtons::Mobility |
                    InputButtons::Core,
                true, 3);
  v.filterInput(in);
  assert(in.buttons == InputButtons::Core && !in.lmbHeld);
  // Let go of Primary: pressing it again is a new press and fires.
  in = pressing(InputButtons::Mobility);
  v.filterInput(in);
  assert(in.buttons == 0);
  in = pressing(InputButtons::Primary | InputButtons::Mobility);
  v.filterInput(in);
  assert(in.buttons == InputButtons::Primary);
  in = pressing(InputButtons::Primary);
  v.filterInput(in);
  assert(in.buttons == InputButtons::Primary);

  // A press made and released inside the moment leaves nothing behind.
  Viewer w(&t);
  w.onPacket(idx, 0.5f);
  in = pressing(InputButtons::Special);
  w.filterInput(in);
  in = pressing(0);
  w.filterInput(in);
  w.onPacket(0, 0.0f);
  in = pressing(InputButtons::Special);
  w.filterInput(in);
  assert(in.buttons == InputButtons::Special);  // a fresh press after it ends
  std::cout << "input held and not leaking ok\n";
}

// ---- the server: the fight waits ---------------------------------------------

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

  Harness() {
    server = std::make_unique<NetworkServer>(
        std::make_unique<InMemoryServerTransport>(channel));
    server->initialize("test", 0);
    bool loaded = map.load("assets/maps/arena.tmx");
    assert(loaded);
    collision = std::make_unique<CollisionSystem>(map.getCollisionShapes(),
                                                  &map.terrain());
    WorldConfig world(map.getWorldWidth(), map.getWorldHeight(),
                      collision.get(), &map);
    game = std::make_unique<ServerGameState>(server.get(), world, false, 7u);
  }
  void tick(int n = 1) {
    for (int i = 0; i < n; i++) {
      EventBus::instance().publish(
          UpdateEvent{Config::Timing::TARGET_DELTA_MS, frame++});
    }
  }
  // Every message waiting for the client, by packet type.
  std::vector<std::vector<uint8_t>> drain() {
    std::vector<std::vector<uint8_t>> out;
    while (channel->hasServerToClient()) {
      auto m = channel->popServerToClient();
      if (m.empty()) break;
      out.push_back(std::move(m));
    }
    return out;
  }
  int count(PacketType type) {
    int n = 0;
    for (const auto& m : drain()) {
      if (m[0] == static_cast<uint8_t>(type)) n++;
    }
    return n;
  }
};

// Not the embedded client's id (1): that one is the late joiner, the only id
// the in-memory transport delivers direct messages to.
constexpr uint32_t HERO = 3;

struct Snapshot {
  float playerHealth, cooldown, effectLeft, enemyHealth, enemyX, enemyY,
      enemyCooldownish, timeRemaining, playerX, playerY;
  size_t enemies;
};

Snapshot snap(Harness& h) {
  Snapshot s{};
  Player& p = h.game->getPlayers().at(HERO);
  s.playerHealth = p.health;
  s.cooldown = p.cooldownMs[0];
  s.playerX = p.x;
  s.playerY = p.y;
  if (const auto* fx = h.game->getEffectManager()->getPlayerEffects(HERO)
                           .findEffect(EffectType::Poison)) {
    s.effectLeft = fx->remainingDuration;
  }
  s.enemies = h.game->getEnemySystem()->getEnemies().size();
  for (auto& [id, e] : h.game->getEnemySystem()->getEnemies()) {
    s.enemyHealth += e.health;
    s.enemyX += e.x;
    s.enemyY += e.y;
    s.enemyCooldownish += e.cooldownMs;
  }
  s.timeRemaining = h.game->getMatchDirector()->buildState().timeRemaining;
  return s;
}

void testServerHoldsTheFight() {
  Table t = testTable();
  setTableForTests(t);
  Harness h;
  EventBus& bus = EventBus::instance();
  (void)bus;
  auto& game = *h.game;

  // One human on the crash site, in a fight with a pack on top of them.
  EventBus::instance().publish(ClientConnectedEvent{HERO});
  CharacterSelectedPacket pick;
  pick.characterId = Arena::CharacterId::Volgore;
  send(HERO, serialize(pick));
  DebugCommandPacket skip;
  skip.command = static_cast<uint8_t>(DebugCommandKind::SkipPhase);
  send(HERO, serialize(skip));
  h.tick(2);
  assert(game.getMatchDirector()->inCombat());

  DebugCommandPacket wave;
  wave.command = static_cast<uint8_t>(DebugCommandKind::SpawnWave);
  wave.arg = 0;
  send(HERO, serialize(wave));
  h.tick(2);
  assert(!game.getEnemySystem()->getEnemies().empty());
  // Put the pack beside the hero so it would act at once.
  Player& hero = game.getPlayers().at(HERO);
  hero.health = hero.maxHealth;
  for (auto& [id, e] : game.getEnemySystem()->getEnemies()) {
    e.x = hero.x + 60.0f;
    e.y = hero.y;
  }
  hero.cooldownMs[0] = 5000.0f;
  game.getEffectManager()->applyEffect(HERO, EffectType::Poison, 1, 20000.0f, 0,
                                       game.getPlayers());
  h.tick(3);
  h.drain();

  // Normal play moves things.
  Snapshot before = snap(h);
  h.tick(30);
  Snapshot after = snap(h);
  assert(after.timeRemaining != before.timeRemaining);
  assert(after.cooldown < before.cooldown);
  assert(after.effectLeft < before.effectLeft);
  h.drain();

  // A moment starts. The player holds Primary and walks; none of it counts.
  assert(game.startCameraMoment("demo"));
  assert(game.cameraMomentRunning());
  Snapshot start = snap(h);
  ClientInputPacket input{};
  input.inputSequence = 1000;
  input.moveRight = true;
  input.buttons = InputButtons::Primary | InputButtons::Special;
  input.attackTargetId = game.getEnemySystem()->getEnemies().begin()->first;
  for (int i = 0; i < 120; i++) {  // two seconds of it
    input.inputSequence++;
    send(HERO, serialize(input));
    h.tick();
  }
  assert(game.cameraMomentRunning());
  Snapshot during = snap(h);
  assert(during.timeRemaining == start.timeRemaining);      // the run timer waits
  assert(during.playerHealth == start.playerHealth);        // no damage
  assert(during.cooldown == start.cooldown);                // no cooldown lost
  assert(during.effectLeft == start.effectLeft);            // no effect lost
  assert(during.enemyHealth == start.enemyHealth);          // none hurt
  assert(during.enemyX == start.enemyX && during.enemyY == start.enemyY);
  assert(during.enemyCooldownish == start.enemyCooldownish);
  assert(during.playerX == start.playerX && during.playerY == start.playerY);
  assert(during.enemies == start.enemies);
  // Everyone is told, every tick, with the same clock.
  int momentPackets = 0;
  float lastElapsed = -1.0f;
  for (const auto& m : h.drain()) {
    if (m[0] != static_cast<uint8_t>(PacketType::CameraMoment)) continue;
    CameraMomentPacket p = deserializeCameraMoment(m.data(), m.size());
    assert(p.index == t.indexOf("demo"));
    assert(p.elapsed >= lastElapsed);
    lastElapsed = p.elapsed;
    momentPackets++;
  }
  assert(momentPackets >= 119 && lastElapsed > 1.9f);

  // A late joiner is caught up at once, before any further tick.
  h.drain();
  EventBus::instance().publish(ClientConnectedEvent{1});
  bool told = false;
  for (const auto& m : h.drain()) {
    if (m[0] == static_cast<uint8_t>(PacketType::CameraMoment)) {
      CameraMomentPacket p = deserializeCameraMoment(m.data(), m.size());
      told = p.index == t.indexOf("demo") && p.elapsed > 1.9f;
    }
  }
  assert(told);

  // It runs out. The crew wakes with nothing held: the Primary / Special that
  // were down when it began are not fired by the server on its own.
  h.tick(200);
  assert(!game.cameraMomentRunning());
  int endPackets = 0;
  for (const auto& m : h.drain()) {
    if (m[0] != static_cast<uint8_t>(PacketType::CameraMoment)) continue;
    CameraMomentPacket p = deserializeCameraMoment(m.data(), m.size());
    if (p.index == 0) endPackets++;
  }
  assert(endPackets >= 1);
  Snapshot resumed = snap(h);
  assert(resumed.timeRemaining < start.timeRemaining);  // the run goes on
  assert(resumed.cooldown < start.cooldown);            // cooldowns run again
  assert(resumed.effectLeft < start.effectLeft);
  // Nothing was cast by held buttons: the first hero cooldown is only the
  // 5000 ms we set, running down, not reset by a swing.
  assert(resumed.cooldown >= 0.0f && resumed.cooldown <= start.cooldown);
  // Unknown names are refused, not played.
  assert(!game.startCameraMoment("no_such_moment"));
  assert(!game.cameraMomentRunning());

  // No moment ever started: the server runs as before (the check above of
  // "normal play moves things" is the control for this).
  std::cout << "server holds the fight ok\n";
}

}  // namespace

// The shipped file against the shipped maps. The same table loads on every map
// (the open world, training, the dungeon), so a moment made for one map must
// neither stop the game on another nor play there; and each must fit at
// least one map, or its marker is misspelt.
void testEveryMapLoadsTheShippedMoments() {
  const char* maps[] = {"assets/maps/planet.tmx", "assets/maps/training.tmx",
                        INSTANCE_MAP};
  const Table before = table();
  std::vector<bool> fits;
  int reveal = 0;
  for (const char* path : maps) {
    TiledMap map;
    const bool loaded = map.load(path);
    assert(loaded);
    // Exits the process if the moments cannot load on this map.
    loadGlobalOrDie("assets/camera_moments.csv",
                    [&map](const std::string& name, float& x, float& y) {
                      return map.findMarker(name, x, y);
                    });
    const Table& t = table();
    fits.resize(t.moments.size(), false);
    for (size_t i = 0; i < t.moments.size(); i++) {
      if (t.moments[i].onThisMap) fits[i] = true;
    }
    reveal = t.indexOf("boss1_reveal");
    assert(reveal != 0);  // the same index everywhere: it goes on the wire
    const bool dungeon = std::string(path) == INSTANCE_MAP;
    assert(t.byIndex(reveal)->onThisMap == dungeon);
    const int roar = t.indexOf("altar_roar");
    assert(roar != 0);
    assert(t.byIndex(roar)->onThisMap == dungeon);  // instance0 only
    assert(t.byIndex(t.indexOf("sample"))->onThisMap);  // needs no marker
  }
  for (const bool fit : fits) assert(fit);
  setTableForTests(before);
  std::cout << "every map loads the shipped moments ok\n";
}

int main() {
  Logger::init();
  ItemRegistry::instance().loadFromCSV("assets/items.csv");
  testTimelineMaths();
  testValidation();
  testCues();
  testEveryMapLoadsTheShippedMoments();
  testTwoViewersInStep();
  testCameraHandedBack();
  testInputHeldAndNotLeaking();
  testServerHoldsTheFight();
  std::cout << "all camera moment tests passed\n";
  return 0;
}
