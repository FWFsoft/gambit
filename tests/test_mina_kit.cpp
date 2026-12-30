// Mina's twelve-slot kit (docs/design/MINA_KIT.md): a C4 ball. Kick sends
// it head to head (+1 Heat a head) and back; Kicked as it lands it is
// Perfect. Without the ball at her feet the same moves throw mini balls,
// which never add Heat. Detonate (area), Penalty (one target) and Scatter
// Shot (five spots) spend the Heat; Stick holds it on one enemy; Bicycle
// Kick leaves it armed; Call for It brings it back through the pack.

#include <cassert>
#include <cmath>
#include <iostream>
#include <unordered_map>
#include <vector>

#include "AbilitySystem.h"
#include "ArenaData.h"
#include "EffectManager.h"
#include "EnemySystem.h"
#include "Logger.h"
#include "config/MinaConfig.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;
namespace T = Arena::Tuning;
using Arena::EnemyKind;
namespace C = Arena::CharacterId;
namespace B = InputButtons;

// M: Mina. A: an ally beside her (Gravon, a Defender).
constexpr uint32_t M = 1, A = 2;
constexpr uint8_t Q = B::Special, W = B::Secondary, E = B::Core,
                  R = B::Ultimate, F = B::CoreF, SHIFT = B::Mobility;

struct World {
  std::unordered_map<uint32_t, Player> players;
  std::vector<EnemySpawn> noSpawns;
  EnemySystem enemies{noSpawns};
  EffectManager effects;
  std::vector<GameEventPacket> events;
  AbilitySystem combat;

  World()
      : combat(players, &enemies, &effects, nullptr, 8000.0f, 8000.0f,
               [this](const GameEventPacket& e) { events.push_back(e); }) {
    enemies.setCombat(&combat);
    add(M, C::Mina, 1000.0f, 1000.0f, 230.0f);
    add(A, C::Gravon, 1000.0f, 1200.0f, 400.0f);
    run(TICK_MS);
  }
  void add(uint32_t id, uint32_t character, float x, float y, float hp) {
    Player p;
    p.id = id;
    p.characterId = character;
    p.health = p.maxHealth = hp;
    p.x = x;
    p.y = y;
    players[id] = p;
  }
  Player& mina() { return players[M]; }
  // A grunt that stands still and cannot die.
  uint32_t grunt(float x, float y) {
    uint32_t id = enemies.spawn(EnemyKind::VenoxaridGrunt, x, y);
    Enemy* e = enemies.find(id);
    e->health = e->maxHealth = 1e6f;
    e->passive = true;
    e->speed = 0.0f;
    return id;
  }
  float lost(uint32_t id) {
    Enemy* e = enemies.find(id);
    return e->maxHealth - e->health;
  }
  void heal(uint32_t id) {
    Enemy* e = enemies.find(id);
    e->health = e->maxHealth;
  }
  void step(uint8_t buttons, float aimX, float aimY) {
    combat.setInput(players[M], buttons, aimX, aimY);
    combat.update(TICK_MS);
    enemies.update(TICK_MS, players, &effects);
    effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      step(0, players[M].aimX, players[M].aimY);
    }
  }
  void press(uint8_t buttons, float x, float y) {
    step(buttons, x, y);
    step(0, x, y);
  }
  void settle() { run(Arena::GLOBAL_COOLDOWN_MS + 50.0f); }
  int heat() { return T::minaHeat(players[M].resource); }
  int bigHeat() { return T::minaBigHeat(players[M].resource); }
  uint8_t ball() { return players[M].kitMode & T::MINA_BALL_MASK; }
  bool atFeet() { return ball() == T::MINA_BALL_FEET; }
  bool perfect() { return players[M].kitMode & T::MINA_PERFECT_BIT; }
  // Until the ball is home at her feet (or give up).
  void untilHome() {
    for (int i = 0; i < 400 && !atFeet(); i++) run(TICK_MS);
  }
};

bool near(float a, float b, float slack) { return std::fabs(a - b) <= slack; }

// Three grunts in a chain, each within bounce reach of the last.
struct Chain {
  uint32_t a, b, c;
};
Chain chain(World& w) {
  return {w.grunt(1250.0f, 1000.0f), w.grunt(1450.0f, 1000.0f),
          w.grunt(1450.0f, 1200.0f)};
}

void testKickBouncesAndComesBack() {
  World w;
  const Chain g = chain(w);
  assert(w.atFeet());
  w.press(Q, 1250.0f, 1000.0f);
  assert(w.ball() == T::MINA_BALL_FLYING);
  w.untilHome();
  assert(w.atFeet());
  assert(w.heat() == 3);  // three heads
  assert(near(w.lost(g.a), 12.0f, 0.5f));
  assert(near(w.lost(g.b), 12.0f, 0.5f));
  assert(near(w.lost(g.c), 12.0f, 0.5f));
  std::cout << "  ok: Kick bounces off three heads, +1 Heat each, and comes "
               "back to her feet\n";
}

void testPerfectKick() {
  World w;
  const Chain g = chain(w);
  w.press(Q, 1250.0f, 1000.0f);
  // Wait for the window (as it lands), then Kick.
  for (int i = 0; i < 400 && !w.perfect(); i++) w.run(TICK_MS);
  assert(w.perfect());
  w.press(Q, 1250.0f, 1000.0f);
  assert(w.mina().castVariant == 2);
  w.untilHome();
  // 3, then +1 for the Perfect and +3 heads (a fourth head had nobody).
  assert(w.heat() == 7);
  assert(near(w.lost(g.a), 12.0f + 18.0f, 0.5f));
  std::cout << "  ok: a Kick as it lands is Perfect: +1 Heat and harder\n";
}

// Out fast, a dead stop on every head, then a lob that takes the same time
// from near or far, and tells every client how far along it is.
void testBallStopsOnHeadsAndLobsBack() {
  namespace M = Config::Mina;
  auto lobMs = [](float x) {
    World w;
    const uint32_t g = w.grunt(x, 1000.0f);
    w.press(Q, x, 1000.0f);
    // Her foot first: nothing is hit before it meets the ball.
    w.run(M::KICK_CONTACT_MS - 3.0f * TICK_MS);
    assert(w.lost(g) == 0.0f);
    int stopped = 0, lob = 0;
    float last = -1.0f;
    for (int i = 0; i < 400 && !w.atFeet(); i++) {
      const uint8_t trip = T::minaTripOf(w.mina().kitDetail, false);
      if (T::minaStopped(trip)) {
        stopped++;
        assert(w.enemies.find(g)->hitStopMs > 0.0f || stopped > 5);
        assert(w.mina().hitStopMs == 0.0f); // she is not held
      }
      if (w.ball() == T::MINA_BALL_RETURNING) {
        lob++;
        const float arc = T::minaArc(trip);
        assert(arc >= last && arc <= 1.0f);
        last = arc;
      }
      w.run(TICK_MS);
    }
    assert(w.atFeet());
    assert(near(stopped * TICK_MS, M::HEAD_STOP_MS, 2.5f * TICK_MS));
    assert(last > 0.9f);
    return lob * TICK_MS;
  };
  const float close = lobMs(1120.0f), far = lobMs(1500.0f);
  assert(near(close, M::RETURN_MS, 2.5f * TICK_MS));
  assert(near(far, close, 1.5f * TICK_MS));
  std::cout << "  ok: the ball stops on each head and lobs back in the same "
               "time from anywhere\n";
}

// The zone drawn on the ground is the window the server judges by: the ring
// is inside it exactly while a Kick would be Perfect, for a Kick's lob.
void testTheZoneIsThePerfectWindow() {
  namespace M = Config::Mina;
  World w;
  w.grunt(1250.0f, 1000.0f);
  w.press(Q, 1250.0f, 1000.0f);
  int inside = 0, landed = 0;
  bool lobbed = false;
  for (int i = 0; i < 400 && landed * TICK_MS < 2.0f * M::PERFECT_LATE_MS;
       i++) {
    w.run(TICK_MS);
    const uint8_t trip = T::minaTripOf(w.mina().kitDetail, false);
    const float arc = T::minaArc(trip);
    if (w.ball() == T::MINA_BALL_RETURNING) {
      lobbed = true;
      assert(!T::minaRecalled(trip) && !T::minaStopped(trip));
    }
    if (!lobbed)
      continue;
    if (w.atFeet())
      landed++;
    const float eta = w.atFeet() ? -(landed - 1) * TICK_MS
                                 : (1.0f - arc) * M::returnMs(false, false);
    const float ring = M::ringPx(eta, false);
    const bool in = ring >= M::ZONE_HOLE_PX && ring <= M::zonePx(false);
    if (in)
      inside++;
    // A tick of slack at each edge (and the lob is sent in 126 steps).
    const float slack = 1.5f * TICK_MS * M::RING_PX_PER_MS;
    if (ring > M::ZONE_HOLE_PX + slack && ring < M::zonePx(false) - slack)
      assert(w.perfect());
    if (ring < M::ZONE_HOLE_PX - slack || ring > M::zonePx(false) + slack)
      assert(!w.perfect());
  }
  assert(near(inside * TICK_MS, M::PERFECT_EARLY_MS + M::PERFECT_LATE_MS,
              2.5f * TICK_MS));
  std::cout << "  ok: the zone on the ground is the Perfect window\n";
}

// A key a little early is kept, not lost.
void testEarlyPressIsKept() {
  World w;
  w.grunt(1250.0f, 1000.0f);
  w.press(Q, 1250.0f, 1000.0f);
  w.run(Arena::GLOBAL_COOLDOWN_MS - Config::Mina::PRESS_BUFFER_MS + 40.0f);
  const uint32_t kicks = w.combat.slotUses[M][1];
  w.press(Q, 1250.0f, 1000.0f);
  assert(w.combat.slotUses[M][1] == kicks);
  w.run(Config::Mina::PRESS_BUFFER_MS + 40.0f);
  assert(w.combat.slotUses[M][1] == kicks + 1);
  std::cout << "  ok: a key pressed just before she can act is kept\n";
}

void testMistimedKickIsAMiniBall() {
  World w;
  const Chain g = chain(w);
  w.press(Q, 1250.0f, 1000.0f);
  w.settle();
  assert(!w.atFeet() && !w.perfect());  // still out
  w.press(Q, 1250.0f, 1000.0f);         // too early: a mini ball
  assert(w.mina().castVariant == 0);
  w.untilHome();
  assert(w.heat() == 3);  // no Heat from it
  assert(near(w.lost(g.a), 12.0f + 14.0f, 0.5f));
  std::cout << "  ok: Kicked too early, the same move throws a mini ball: a "
               "little damage, no Heat\n";
}

void testBootShotLeavesTheBall() {
  World w;
  const uint32_t g = w.grunt(1250.0f, 1000.0f);
  w.combat.setAttackOrder(w.mina(), g, 0);
  w.run(1500.0f);
  assert(w.atFeet());  // the auto never takes her ball
  assert(w.mina().castVariant == 0);
  assert(w.lost(g) > 0.0f);  // its mini balls hit
  assert(w.heat() == 0);
  std::cout << "  ok: Boot Shot throws mini balls and leaves her ball alone\n";
}

void testStickBuildsAndRamps() {
  World w;
  const Chain g = chain(w);
  w.press(Q, 1250.0f, 1000.0f);
  w.untilHome();
  w.settle();
  assert(w.heat() == 3);
  w.press(W, 1450.0f, 1000.0f);  // Stick on the middle one
  for (int i = 0; i < 100 && w.ball() != T::MINA_BALL_STUCK; i++)
    w.run(TICK_MS);
  assert(w.ball() == T::MINA_BALL_STUCK);
  assert(w.heat() == 3);
  // Riding: +1 Heat every 1.5 s, and the blast ramps 10% a second.
  w.run(3100.0f);
  assert(w.heat() == 5);
  w.heal(g.a);
  w.heal(g.b);
  w.press(E, 0.0f, 0.0f);  // Detonate: (20 + 10 x 5) x ~1.31, radius 115
  assert(w.lost(g.b) >= 70.0f * 1.30f && w.lost(g.b) <= 70.0f * 1.34f);
  assert(near(w.lost(g.a), 0.0f, 0.5f));  // 200 away: outside it
  assert(w.ball() == T::MINA_BALL_GONE);
  assert(w.heat() == 0);
  w.run(1300.0f);
  assert(w.atFeet());
  std::cout << "  ok: Stick rides one enemy, building Heat and ramping its "
               "blast; Detonate sets it off there\n";
}

// Detonate is off the global cooldown: right after a Kick, with the GCD
// still running, she can set the ball off mid-bounce. (On the GCD, the
// ball was always home before it could be pressed.)
void testDetonateMidBounce() {
  World w;
  const Chain g = chain(w);
  w.press(Q, 1250.0f, 1000.0f);
  for (int i = 0; i < 60 && w.heat() < 1; i++) w.run(TICK_MS);
  assert(w.heat() >= 1);  // a head hit: the ball is in the pack
  assert(w.ball() == T::MINA_BALL_FLYING);
  assert(w.mina().gcdMs > 0.0f);
  w.press(E, 0.0f, 0.0f);
  assert(w.ball() == T::MINA_BALL_GONE);
  assert(w.heat() == 0);
  (void)g;
  std::cout << "  ok: Detonate sets the ball off mid-bounce, inside the "
               "Kick's global cooldown\n";
}

void testPenaltyExecutesWithoutSpending() {
  World w;
  const Chain g = chain(w);
  const uint32_t side = w.grunt(1290.0f, 1000.0f);  // right beside the first
  w.press(Q, 1450.0f, 1200.0f);
  w.untilHome();
  w.settle();
  const int heat = w.heat();
  assert(heat >= 3);
  w.heal(g.a);
  w.heal(side);
  w.press(SHIFT | Q, 1250.0f, 1000.0f);
  assert(w.mina().castSlot == 5);
  w.run(Config::Mina::PENALTY_CAST_MS + 100.0f);
  assert(near(w.lost(g.a), 30.0f + 12.0f * heat, 0.5f));
  assert(near(w.lost(side), 0.0f, 0.5f));  // no splash
  // The Heat is not spent: the ball went in and stays on the target.
  assert(w.heat() == heat);
  assert(w.ball() == T::MINA_BALL_STUCK);
  // Primed: the next Detonate on it is an execute too (x1.5 above 40%).
  w.heal(g.a);
  w.press(E, 0.0f, 0.0f);
  const float blast = 20.0f + 10.0f * heat;
  assert(near(w.lost(g.a), blast * 1.5f, 0.5f));
  assert(near(w.lost(side), blast, 0.5f));
  std::cout << "  ok: Penalty hits one enemy off the ball's Heat without "
               "spending it, and primes the next Detonate\n";
  // In execute range: x2.5, whatever the Heat.
  w.run(1300.0f);  // a new ball, cold
  w.mina().cooldownMs[5] = 0.0f;
  w.settle();
  Enemy* b = w.enemies.find(g.b);
  b->health = 0.3f * b->maxHealth;
  // Her own Penalty damage, from her ledger.
  const float before = w.combat.ledgers().at(M).damage[5];
  w.press(SHIFT | Q, 1450.0f, 1000.0f);
  w.run(Config::Mina::PENALTY_CAST_MS + 100.0f);
  const float hit = w.combat.ledgers().at(M).damage[5] - before;
  assert(near(hit, 30.0f * 2.5f, 0.5f) ||
         near(hit, 30.0f * 2.5f * 1.75f, 0.5f));  // or a crit
  std::cout << "  ok: Penalty below 40% health is an execute (x2.5)\n";
}

// The blast that cashes Penalty in is sent as such (it is drawn red), and only
// that one; and the window reaches clients, open and closed.
void testPrimedBlastIsMarked() {
  World w;
  const uint32_t g = w.grunt(1300.0f, 1000.0f);
  auto sent = [&](Arena::MinaMoment m) {
    const GameEventPacket *last = nullptr;
    for (const auto &e : w.events)
      if (e.kind == GameEventKind::Burst && e.sourceId == M &&
          e.extraId == static_cast<uint32_t>(m))
        last = &e;
    return last;
  };
  w.settle();
  w.press(E, 1300.0f, 1000.0f); // no Penalty: a plain blast
  w.run(1300.0f);
  assert(sent(Arena::MinaMoment::Detonate));
  assert(sent(Arena::MinaMoment::Detonate)->param == 0);
  w.mina().cooldownMs[3] = 0.0f;
  w.press(SHIFT | Q, 1300.0f, 1000.0f);
  w.run(Config::Mina::PENALTY_CAST_MS + 100.0f);
  const GameEventPacket *open = sent(Arena::MinaMoment::Primed);
  assert(open && open->value == Config::Mina::PRIME_MS);
  assert(static_cast<uint32_t>(open->value2) == g);
  w.settle();
  w.press(E, 1300.0f, 1000.0f);
  w.run(100.0f);
  assert(sent(Arena::MinaMoment::Detonate)->param == 1);
  assert(sent(Arena::MinaMoment::Primed)->value == 0.0f);
  std::cout << "  ok: the blast that cashes Penalty in says so\n";
}

// Penalty is a cast she runs up through: closer to the target all the way,
// the ball ahead of her, and nothing hit until her foot meets it.
void testPenaltyIsARunUp() {
  namespace M = Config::Mina;
  World w;
  const uint32_t g = w.grunt(1400.0f, 1000.0f);
  w.settle();
  w.press(SHIFT | Q, 1400.0f, 1000.0f);
  float last = w.mina().x;
  w.run(M::PENALTY_CAST_MS * 0.5f);
  assert(w.mina().castSlot == 5);
  assert(w.mina().x > last + 5.0f && w.lost(g) == 0.0f);
  assert(w.mina().kitX > w.mina().x + 20.0f); // she is running to it
  last = w.mina().x;
  w.run(M::PENALTY_CAST_MS * 0.5f + 50.0f);
  assert(w.mina().castSlot < 0 && w.lost(g) > 0.0f);
  assert(near(w.mina().x, 1000.0f + M::PENALTY_RUN_PX, 1.0f));
  assert(near(w.mina().y, 1000.0f, 1.0f));
  assert(!w.mina().kitAnchored);

  // Next to the target already: she does not run through it.
  World n;
  const uint32_t c = n.grunt(1060.0f, 1000.0f);
  n.settle();
  n.press(SHIFT | Q, 1060.0f, 1000.0f);
  n.run(M::PENALTY_CAST_MS + 100.0f);
  assert(n.lost(c) > 0.0f && n.mina().x < 1060.0f - M::PENALTY_GAP_PX + 1.0f);

  // Stopped on the way: she keeps the ground she ran, and the ball.
  World q;
  const uint32_t t = q.grunt(1400.0f, 1000.0f);
  q.settle();
  q.press(SHIFT | Q, 1400.0f, 1000.0f);
  q.run(M::PENALTY_CAST_MS * 0.5f);
  q.combat.cancelCastByMove(q.mina());
  q.run(TICK_MS * 2.0f);
  assert(q.lost(t) == 0.0f && q.atFeet() && !q.mina().kitAnchored);
  assert(near(q.mina().kitX, q.mina().x, 0.5f));
  std::cout << "  ok: Penalty is a cast she runs up through, to the ball\n";
}

// A blast that catches Penalty's primed target is an execute on everyone
// in it: the others below 40% take x2.5 too; those above take the plain
// blast.
void testPrimedBlastExecutesEveryone() {
  World w;
  const Chain g = chain(w);
  const uint32_t low = w.grunt(1290.0f, 1000.0f);   // beside the target
  const uint32_t high = w.grunt(1250.0f, 1040.0f);  // beside it too
  w.press(Q, 1450.0f, 1200.0f);
  w.untilHome();
  w.settle();
  const int heat = w.heat();
  assert(heat >= 3);
  w.press(SHIFT | Q, 1250.0f, 1000.0f);
  w.run(Config::Mina::PENALTY_CAST_MS + 100.0f);
  assert(w.ball() == T::MINA_BALL_STUCK);
  Enemy* l = w.enemies.find(low);
  l->health = 0.3f * l->maxHealth;
  const float lowBefore = l->health;
  w.heal(high);
  w.heal(g.a);
  w.press(E, 0.0f, 0.0f);
  const float blast = 20.0f + 10.0f * heat;
  const float lowHit = lowBefore - w.enemies.find(low)->health;
  assert(near(lowHit, blast * 2.5f, 0.5f) ||
         near(lowHit, blast * 2.5f * 1.75f, 0.5f));  // or a crit
  assert(near(w.lost(high), blast, 0.5f) ||
         near(w.lost(high), blast * 1.75f, 0.5f));
  std::cout << "  ok: a blast that catches the primed target executes "
               "everyone in it below 40%\n";
}

void testScatterShotKeepsTheHeat() {
  World w;
  const Chain g = chain(w);
  w.press(Q, 1250.0f, 1000.0f);
  w.untilHome();
  w.settle();
  const int heat = w.heat();
  w.heal(g.a);
  w.press(SHIFT | E, 1250.0f, 1000.0f);
  assert(w.atFeet() && w.heat() == heat);  // not spent
  w.run(500.0f);
  assert(w.lost(g.a) >= 10.0f + 6.0f * heat - 0.5f);
  std::cout << "  ok: Scatter Shot throws five balls scaled by Heat, "
               "keeping it\n";
}

void testBicycleLeavesItAndCallBringsItBack() {
  World w;
  w.grunt(1300.0f, 1300.0f);  // somebody to Kick it at
  w.press(Q, 1300.0f, 1300.0f);
  w.untilHome();
  w.settle();
  const int heat = w.heat();
  assert(heat == 1);
  w.press(SHIFT | W, 1300.0f, 1000.0f);  // flips back, away from the cursor
  assert(w.ball() == T::MINA_BALL_GROUND);
  w.run(Config::Mina::BICYCLE_MS + 50.0f); // on her feet again
  assert(w.mina().x < 900.0f);
  assert(w.heat() == heat);  // kept
  // Call for It: back through a grunt standing in the way.
  const uint32_t g = w.grunt(920.0f, 1000.0f);
  w.press(SHIFT | F, 0.0f, 0.0f);
  assert(w.ball() == T::MINA_BALL_RETURNING);
  w.untilHome();
  assert(near(w.lost(g), 15.0f + 2.0f * heat, 0.5f));
  assert(w.heat() == heat + 1);  // +1 Heat a head on the way
  assert(w.perfect());  // it lands ready for a Perfect Kick
  std::cout << "  ok: Bicycle Kick leaves the ball armed; Call for It brings "
               "it back through the pack, +1 Heat a head\n";
}

void testKickCostsEnergy() {
  World w;
  w.grunt(1300.0f, 1000.0f);
  assert(w.mina().kitMeter == 100);
  w.press(Q, 1300.0f, 1000.0f);
  assert(w.mina().kitMeter >= 74 && w.mina().kitMeter <= 76);
  // Drained, Kick does nothing until energy comes back.
  for (int i = 0; i < 20 && w.mina().kitMeter >= 25; i++) {
    w.settle();  // the GCD: ~12 energy back, 25 spent
    w.press(Q, 1300.0f, 1000.0f);
    w.press(E, 0.0f, 0.0f);  // set it off: no Perfect Kick to refund it
  }
  const uint32_t kicks = w.combat.slotUses[M][1];
  assert(w.mina().kitMeter < 25);
  w.run(Arena::GLOBAL_COOLDOWN_MS + 20.0f);
  if (w.mina().kitMeter < 25) w.press(Q, 1300.0f, 1000.0f);
  assert(w.combat.slotUses[M][1] == kicks);  // refused
  std::cout << "  ok: Kick costs 25 energy, and waits for it\n";
}

void testTheBigOne() {
  World w;
  auto bigFeet = [&]() {
    return w.mina().propX == w.mina().x && w.mina().propY == w.mina().y;
  };
  // R: a second ball at her feet, cold.
  w.press(R, 1300.0f, 1000.0f);
  assert(w.mina().kitMode & T::MINA_BIG_BIT);
  assert(bigFeet());
  assert(w.bigHeat() == 0);
  w.settle();
  // Kick sends the Big One first: it bounces off heads (harder than her
  // ball), heats itself, and comes back to her. Her own ball stays put.
  const Chain c = chain(w);
  w.press(Q, 1250.0f, 1000.0f);
  w.run(Config::Mina::KICK_CONTACT_MS + 50.0f); // her foot, then it flies
  assert(!bigFeet());
  assert(w.atFeet() && w.heat() == 0);
  for (int i = 0; i < 400 && !bigFeet(); i++) w.run(TICK_MS);
  assert(bigFeet());
  assert(w.bigHeat() == 3);
  assert(w.heat() == 0);
  assert(near(w.lost(c.a), 18.0f, 0.5f));
  // It lands with a Perfect window, like her ball.
  assert(w.mina().kitMode & T::MINA_BIG_PERFECT_BIT);
  w.settle();
  // Kick again and set it off mid-flight, on the first head: R again.
  w.heal(c.a);
  w.press(Q, 1250.0f, 1000.0f);
  for (int i = 0; i < 100 && w.lost(c.a) == 0.0f; i++) w.run(TICK_MS);
  const int bh = w.bigHeat();
  assert(bh == 4);
  const float before = w.lost(c.a);
  w.press(R, 0.0f, 0.0f);
  assert(!(w.mina().kitMode & T::MINA_BIG_BIT));
  assert(w.mina().propX == 0.0f);
  // The world goes dark first: nothing is hurt until the flash.
  w.run(Config::Mina::BIG_FUSE_MS - 4.0f * TICK_MS);
  assert(w.lost(c.a) == before);
  w.run(6.0f * TICK_MS);
  assert(near(w.lost(c.a) - before, 40.0f + 14.0f * bh, 0.5f));
  std::cout << "  ok: the Big One is a second ball: kicked first, its own "
               "Heat, back to her, off on R again\n";
  // Left alone it goes off by itself after 12 s.
  World t;
  t.press(R, 1300.0f, 1000.0f);
  t.run(11900.0f);
  assert(t.mina().kitMode & T::MINA_BIG_BIT);
  t.run(200.0f);
  assert(!(t.mina().kitMode & T::MINA_BIG_BIT));
  std::cout << "  ok: the Big One goes off by itself after 12 s\n";
}

// Set off from inside its blast, she flips out before the flash, away from
// it; from outside she stays put; going off by itself never moves her.
void testBackflipOutOfTheBigOne() {
  namespace M = Config::Mina;
  const float edge = T::MINA_BIG_RADIUS; // no Heat
  World w;
  w.press(R, 1300.0f, 1000.0f); // at her feet
  w.settle();
  const float x = w.mina().x, y = w.mina().y;
  w.press(R, x + 300.0f, y); // aiming right: she goes left
  w.run(M::BIG_FUSE_MS - 4.0f * TICK_MS);
  assert(w.mina().forcedMs <= 0.0f); // landed before the flash
  const float gone = std::hypot(w.mina().x - x, w.mina().y - y);
  assert(w.mina().x < x);
  assert(near(gone, edge + M::BIG_FLIP_CLEAR_PX, 12.0f));

  World t;
  t.press(R, 1300.0f, 1000.0f);
  t.settle();
  const float tx = t.mina().x, ty = t.mina().y;
  t.run(12500.0f);
  assert(!(t.mina().kitMode & T::MINA_BIG_BIT));
  assert(near(t.mina().x, tx, 0.1f) && near(t.mina().y, ty, 0.1f));

  // Out among them, further off than its blast: she has no need to move.
  World f;
  f.grunt(1450.0f, 1000.0f);
  f.press(R, 1450.0f, 1000.0f);
  f.settle();
  f.press(Q, 1450.0f, 1000.0f);
  for (int i = 0; i < 200; i++) {
    f.run(TICK_MS);
    if (std::hypot(f.mina().propX - f.mina().x, f.mina().propY - f.mina().y) >
        edge + T::MINA_BIG_RADIUS_PER_HEAT * 2.0f)
      break;
  }
  const float fx = f.mina().x;
  f.press(R, 1450.0f, 1000.0f);
  f.run(M::BIG_FUSE_MS);
  assert(near(f.mina().x, fx, 0.1f));
  std::cout << "  ok: she backflips out of her own Big One\n";
}

void testMarkPaysTheCrew() {
  World w;
  const uint32_t g = w.grunt(1250.0f, 1000.0f);
  w.press(F, 1250.0f, 1000.0f);
  assert(w.mina().linkId == g);
  Enemy* e = w.enemies.find(g);
  e->health = 5.0f;
  w.combat.damageEnemy(A, *e, 10.0f);
  w.combat.onEnemyDied(*e, A);  // as ServerGameState reports a death
  w.run(TICK_MS * 2);
  assert(w.effects.getPlayerEffects(A).getStacks(EffectType::Empowered) >= 1);
  assert(w.heat() == 2);
  assert(w.mina().linkId == 0);
  std::cout << "  ok: Mark Your Man: the bounty Empowers the crew and heats "
               "her ball\n";
}

void testDive() {
  World w;
  const uint32_t g = w.grunt(1300.0f, 1000.0f);
  w.press(SHIFT | B::Flash, 1100.0f, 1000.0f);
  w.combat.damagePlayer(w.mina(), 100.0f, g);
  assert(near(w.mina().health, 230.0f, 0.01f));
  w.run(1100.0f);
  w.combat.damagePlayer(w.mina(), 30.0f, g);
  assert(w.mina().health < 230.0f);
  std::cout << "  ok: Dive takes no damage for a second\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Mina kit tests\n";
  testKickBouncesAndComesBack();
  testPerfectKick();
  testBallStopsOnHeadsAndLobsBack();
  testTheZoneIsThePerfectWindow();
  testEarlyPressIsKept();
  testMistimedKickIsAMiniBall();
  testBootShotLeavesTheBall();
  testStickBuildsAndRamps();
  testDetonateMidBounce();
  testPenaltyExecutesWithoutSpending();
  testPenaltyIsARunUp();
  testPrimedBlastIsMarked();
  testPrimedBlastExecutesEveryone();
  testScatterShotKeepsTheHeat();
  testKickCostsEnergy();
  testBicycleLeavesItAndCallBringsItBack();
  testTheBigOne();
  testBackflipOutOfTheBigOne();
  testMarkPaysTheCrew();
  testDive();
  std::cout << "All Mina kit tests passed\n";
  return 0;
}
