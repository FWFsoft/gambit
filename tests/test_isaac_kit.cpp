// Isaac's twelve-slot kit (docs/design/ISAAC_KIT.md): slow, thick heals that
// Devotion and Grace speed up, overheal that fills his lantern, Kindle (off
// the global cooldown, mid-cast), a lantern that stores a Sanctuary, and the
// saves: Answered Prayer, Martyr's Vow, Intercession, Last Light.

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
#include "NetworkProtocol.h"

namespace {

constexpr float TICK_MS = 1000.0f / 60.0f;
namespace T = Arena::Tuning;
using Arena::EnemyKind;
namespace C = Arena::CharacterId;
namespace B = InputButtons;

// I: Isaac. A: an ally beside him.
constexpr uint32_t I = 1, A = 2;
constexpr uint8_t Q = B::Special, W = B::Secondary, E = B::Core,
                  R = B::Ultimate, D = B::Flash, F = B::CoreF,
                  SHIFT = B::Mobility;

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
    add(I, C::Isaac, 0.0f, 0.0f, 1000.0f);
    add(A, C::Mina, 120.0f, 0.0f, 300.0f);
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
  Player& isaac() { return players[I]; }
  Player& ally() { return players[A]; }
  uint32_t grunt(float x, float y) {
    uint32_t id = enemies.spawn(EnemyKind::VenoxaridGrunt, x, y);
    Enemy* e = enemies.find(id);
    e->health = e->maxHealth = 1e7f;
    e->passive = true;
    return id;
  }
  void step(uint8_t buttons, float aimX, float aimY) {
    combat.setInput(players[I], buttons, aimX, aimY);
    combat.update(TICK_MS);
    enemies.update(TICK_MS, players, &effects);
    effects.update(TICK_MS, players, enemies.getEnemies(), &enemies);
  }
  void run(float ms) {
    for (float t = 0.0f; t < ms; t += TICK_MS) {
      step(0, players[I].aimX, players[I].aimY);
    }
  }
  // Tap `buttons` aimed at (x, y): down one tick, then up.
  void press(uint8_t buttons, float x, float y) {
    step(buttons, x, y);
    step(0, x, y);
  }
  // Tap `buttons` hovering this crewmate (their body or crew frame): what a
  // heal goes to (ClientInputPacket::hoverAllyId).
  void pressAt(uint8_t buttons, const Player& p) {
    players[I].hoverAllyId = p.id;
    press(buttons, p.x, p.y);
    players[I].hoverAllyId = 0;
  }
  // Let the global cooldown come back.
  void settle() { run(Arena::GLOBAL_COOLDOWN_MS + 50.0f); }
  float light() { return players[I].propX; }
  float devotion() { return players[I].propY; }
  float mana() { return static_cast<float>(players[I].resource); }
};

bool near(float a, float b, float slack) { return std::fabs(a - b) <= slack; }

void testBenedictionIsSlowAndThick() {
  World w;
  w.ally().health = 100.0f;
  const float before = w.mana();
  w.pressAt(Q, w.ally());
  assert(w.isaac().castSlot == 1);
  assert(near(w.isaac().castTotalMs, 2500.0f, 1.0f));
  w.run(1000.0f);
  assert(w.ally().health == 100.0f);  // nothing yet: it is a slow heal
  w.run(1600.0f);
  assert(w.isaac().castSlot < 0);
  assert(near(w.ally().health, 250.0f, 1.0f));  // half their health
  assert(w.mana() > before - 5.0f);  // the filler: 4 mana (2026-12-10)
  std::cout << "  ok: Benediction is a 2.5 sec cast that heals half a bar\n";
}

void testDevotionAndGraceSpeedIt() {
  World w;
  // Hallowing on a hurt ally: 0.5 Devotion a pulse, 2.5 in all.
  w.ally().health = 50.0f;
  w.pressAt(E, w.ally());
  w.run(10100.0f);
  assert(near(w.devotion(), 2.5f, 0.01f));
  w.ally().health = 100.0f;
  w.pressAt(Q, w.ally());
  assert(near(w.isaac().castTotalMs, 1250.0f, 1.0f));  // 50% shorter
  w.run(1350.0f);
  assert(w.devotion() < 0.01f);  // spent
  w.settle();
  // Mending goes only into the lantern (on his back here), even aimed at
  // an ally, and only once until a Kindle spreads it (2026-12-10).
  w.ally().health = 100.0f;
  w.pressAt(W, w.ally());
  w.run(1300.0f);
  assert(w.isaac().kitMode & T::ISAAC_STORED_CLEANSE_BIT);
  assert(near(w.ally().health, 100.0f, 0.5f));  // nothing on the ally
  w.settle();
  w.pressAt(W, w.ally());
  assert(w.isaac().castSlot < 0);  // refused: one is already banked
  // Kindle: its Light (20), and Mending's light on them for 10 s: 2% a
  // second, with 0.25 Devotion a pulse.
  w.press(D, 0.0f, 0.0f);
  assert(!(w.isaac().kitMode & T::ISAAC_STORED_CLEANSE_BIT));
  assert(near(w.ally().health, 120.0f, 1.0f));
  w.run(1050.0f);
  assert(near(w.ally().health, 126.0f, 1.0f));
  w.run(1000.0f);
  assert(near(w.ally().health, 132.0f, 1.0f));
  assert(w.devotion() >= 0.5f - 0.01f);  // 0.25 a pulse
  w.run(7000.0f);  // 9 s in: still on them
  const float at9 = w.ally().health;
  w.run(1000.0f);
  assert(w.ally().health > at9 + 5.0f);
  w.run(1000.0f);  // 11 s: gone
  const float at11 = w.ally().health;
  w.run(1100.0f);
  assert(near(w.ally().health, at11, 0.5f));
  // The Devotion its pulses built takes its share off the next
  // Benediction.
  w.pressAt(Q, w.ally());
  assert(w.isaac().castTotalMs < 2500.0f);
  w.run(2600.0f);
  w.settle();
  // Dawn: full Devotion, held: Benediction is instant.
  w.ally().health = 50.0f;
  w.press(R, 0.0f, 0.0f);
  w.settle();
  w.pressAt(Q, w.ally());
  assert(w.isaac().castSlot < 0);
  assert(near(w.ally().health, 200.0f, 1.0f));
  std::cout << "  ok: Devotion shortens Benediction; Mending is banked and "
               "Kindle spreads 10 s of it; in Dawn Benediction is "
               "instant\n";
}

void testOverhealFillsTheLanternAndKindle() {
  World w;
  // The ally is at full: the whole Benediction spills into the lantern.
  w.pressAt(Q, w.ally());
  w.run(2600.0f);
  assert(near(w.light(), 150.0f, 1.0f));
  // Kindle mid-cast: the lantern (on his back) heals everyone in its light,
  // and the cast he is on goes on.
  w.ally().health = 50.0f;
  w.isaac().health = 600.0f;
  w.pressAt(W, w.ally());
  assert(w.isaac().castSlot == 2);
  w.press(D, 0.0f, 0.0f);
  assert(w.isaac().castSlot == 2);  // still casting
  assert(near(w.ally().health, 200.0f, 1.0f));
  assert(near(w.isaac().health, 750.0f, 1.0f));
  assert(w.light() < 0.5f);
  std::cout << "  ok: overheal fills the lantern; Kindle throws it open "
               "without breaking his cast\n";
}

void testHealsAndSanctuaryStoredInTheLantern() {
  World w;
  // Set the lantern on the ground, away from everyone.
  w.press(F, 300.0f, 300.0f);
  assert(w.isaac().linkId == 0);
  assert(near(w.isaac().kitX, 300.0f, 1.0f));
  // A heal cast at it is stored whole; a Mending also stores its cleanse.
  w.press(W, 300.0f, 300.0f);
  w.run(1300.0f);
  assert(near(w.light(), 20.0f, 1.0f));  // 2% of his 1000
  assert(w.isaac().kitMode & T::ISAAC_STORED_CLEANSE_BIT);
  w.settle();
  // Sanctuary cast at it is kept for Kindle.
  w.press(SHIFT | W, 300.0f, 300.0f);
  assert(w.isaac().kitMode & T::ISAAC_STORED_SANCTUARY_BIT);
  w.settle();
  // The ally walks into its light; Kindle gives them all of it.
  w.ally().x = 300.0f;
  w.ally().y = 280.0f;
  w.ally().health = 60.0f;
  w.press(D, 0.0f, 0.0f);
  assert(near(w.ally().health, 80.0f, 1.0f));
  assert(w.ally().shield > 300.0f);
  assert(!(w.isaac().kitMode & T::ISAAC_STORED_SANCTUARY_BIT));
  assert(!(w.isaac().kitMode & T::ISAAC_STORED_CLEANSE_BIT));
  // The banked Mending spreads as Mending (2026-12-09): its light stays on
  // them and pulses a heal every second.
  w.run(1100.0f);
  assert(w.ally().health > 80.5f);
  std::cout << "  ok: heals and a Sanctuary cast at the lantern are kept for "
               "Kindle\n";
}

void testAnsweredPrayer() {
  World w;
  w.ally().health = 50.0f;
  w.pressAt(Q, w.ally());
  assert(w.isaac().castSlot == 1);
  w.press(SHIFT | D, 0.0f, 0.0f);  // armed, off the global cooldown
  assert(w.isaac().castSlot == 1);
  assert(w.isaac().kitMode & T::ISAAC_PRAYER_BIT);
  // A blow that would kill them: the heal lands first, and they live.
  w.combat.damagePlayer(w.ally(), 180.0f, 0);
  assert(w.ally().isAlive());
  assert(w.isaac().castSlot < 0);
  assert(near(w.ally().health, 20.0f, 1.0f));  // 50 + 150 - 180
  std::cout << "  ok: Answered Prayer lands the heal before a killing blow\n";
}

void testMartyrsVowAndIntercession() {
  World w;
  w.pressAt(SHIFT | E, w.ally());  // Martyr's Vow
  w.combat.damagePlayer(w.ally(), 100.0f, 0);
  assert(near(w.ally().health, 230.0f, 1.0f));
  assert(near(w.isaac().health, 970.0f, 1.0f));
  w.settle();
  w.run(8100.0f);  // the vow ends
  w.ally().health = 300.0f;
  w.isaac().health = 1000.0f;
  w.ally().x = 400.0f;
  w.pressAt(SHIFT | F, w.ally());  // Intercession: he leaps to them
  w.run(400.0f);
  assert(w.isaac().x > 300.0f);
  w.combat.damagePlayer(w.ally(), 10.0f, 0);  // a scratch: theirs
  assert(near(w.ally().health, 290.0f, 1.0f));
  w.combat.damagePlayer(w.ally(), 80.0f, 0);  // a heavy hit: his
  assert(near(w.ally().health, 290.0f, 1.0f));
  assert(near(w.isaac().health, 920.0f, 1.0f));
  std::cout << "  ok: Martyr's Vow shares 30%; Intercession takes the next "
               "heavy hit\n";
}

// Heals go to what is hovered (a human, 2026-12-09): a crewmate's body or
// crew frame, else the lantern under the cursor, else the selected
// crewmate, else himself. Never the crewmate nearest the cursor.
void testTargetingIsWhatIsHovered() {
  World w;
  w.isaac().health = 500.0f;
  w.ally().health = 100.0f;
  // The cursor at the ally's feet, but nothing hovered: himself.
  w.press(E, w.ally().x, w.ally().y);
  w.run(2100.0f);
  assert(w.ally().health == 100.0f);
  assert(w.isaac().health > 500.0f);
  w.settle();
  // Their body or frame hovered: them.
  w.pressAt(E, w.ally());
  w.run(2100.0f);
  assert(w.ally().health > 100.0f);
  // The lantern on the ground under the cursor beats a selected crewmate.
  w.settle();
  w.press(F, 0.0f, 200.0f);
  w.settle();
  const float lightBefore = w.light();
  w.isaac().hoverAllyId = A | HOVER_ALLY_SELECTED;
  w.press(W, 0.0f, 200.0f);
  w.isaac().hoverAllyId = 0;
  w.run(1300.0f);
  assert(w.light() > lightBefore);  // Mending went into the lantern
  std::cout << "  ok: heals go to the hovered crewmate, the hovered lantern, "
               "the selected crewmate, else himself\n";
}

// Hallowing: instant, two charges, one back every 5 s.
void testHallowingCharges() {
  World w;
  auto charges = [&] {
    return (w.isaac().kitMode & Arena::Tuning::ISAAC_HALLOW_MASK) >>
           Arena::Tuning::ISAAC_HALLOW_SHIFT;
  };
  w.ally().health = 100.0f;
  w.isaac().health = 500.0f;
  assert(charges() == 2);
  w.pressAt(E, w.ally());
  assert(w.isaac().castSlot < 0);  // no cast bar
  w.settle();
  w.pressAt(E, w.isaac());
  w.settle();
  assert(charges() == 0);
  const float mana = w.mana();
  w.pressAt(E, w.ally());  // none left: nothing happens
  w.run(TICK_MS);
  assert(w.mana() >= mana);
  w.run(5000.0f);
  assert(charges() == 1);
  w.run(5000.0f);
  assert(charges() == 2);
  std::cout << "  ok: Hallowing is instant with two charges, one back every 5 s\n";
}

void testHallowingAndLastLight() {
  World w;
  w.ally().health = 50.0f;
  w.pressAt(E, w.ally());  // instant
  w.run(10100.0f);
  assert(near(w.ally().health, 110.0f, 1.0f));  // 5 pulses of 12
  assert(near(w.devotion(), 2.5f, 0.01f));      // hurt each time
  w.ally().health = 30.0f;
  w.pressAt(SHIFT | R, w.ally());  // Last Light
  assert(near(w.ally().health, 300.0f, 0.5f));
  std::cout << "  ok: Hallowing heals over time and builds Devotion; Last "
               "Light heals to full\n";
}

void testRekindle() {
  World w;
  // A dead crewmate in reach: a 2 sec cast, and they rise with 40% of
  // their health plus all the lantern's Light, Soul Spent.
  w.pressAt(Q, w.ally());  // the ally is full: 150 Light spills over
  w.run(2600.0f);
  assert(near(w.light(), 150.0f, 1.0f));
  w.ally().health = 0.0f;
  w.run(100.0f);
  assert(w.ally().isDead());
  w.pressAt(SHIFT | Q, w.ally());
  assert(w.isaac().castSlot == 5);
  assert(near(w.isaac().castTotalMs, 2000.0f, 1.0f));
  w.run(2100.0f);
  assert(w.ally().isAlive());
  assert(near(w.ally().health, 270.0f, 1.0f));  // 120 + 150 Light
  assert(w.ally().soulSpent);
  assert(w.light() < 0.5f);
  // Dead again: no second battle rez, and it never starts.
  w.ally().health = 0.0f;
  w.run(60100.0f);  // the cooldown is back
  w.pressAt(SHIFT | Q, w.ally());
  assert(w.isaac().castSlot < 0);
  assert(w.ally().isDead());
  std::cout << "  ok: Rekindle raises a dead ally with the lantern's Light, "
               "once\n";
}

void testRekindleThroughTheLantern() {
  World w;
  // Far out of his reach, but the lantern is set down on the body.
  w.ally().x = 800.0f;
  w.ally().health = 0.0f;
  w.run(100.0f);
  w.pressAt(SHIFT | Q, w.ally());
  assert(w.isaac().castSlot < 0);  // out of reach, no lantern
  w.press(F, 480.0f, 0.0f);        // lantern down 320 px from the body
  w.settle();
  w.pressAt(SHIFT | Q, w.ally());
  assert(w.isaac().castSlot == 5);
  w.run(2100.0f);
  assert(w.ally().isAlive() && w.ally().soulSpent);
  std::cout << "  ok: the lantern's light carries Rekindle past his reach\n";
}

// The lantern on the ground heals who stands on the oval it draws (its
// radius left and right, half of it up and down), measured to the near side
// of their body.
void testLanternHealsItsOval() {
  const float r = T::ISAAC_LANTERN_RADIUS, body = T::PLAYER_RADIUS;
  struct Spot {
    float x, y;
    bool healed;
  } spots[] = {{r + body - 4.0f, 0.0f, true},
               {-(r + body + 4.0f), 0.0f, false},
               {0.0f, r * 0.5f + body - 4.0f, true},
               {0.0f, -(r * 0.5f + body + 4.0f), false},
               {0.0f, r * 0.9f, false},  // inside the old round reach
               {r * 0.68f, r * 0.34f, true},
               {r * 0.8f, -r * 0.4f, false}};
  for (const Spot& s : spots) {
    World w;
    // Light to give: a Benediction on an ally at full spills into it.
    w.pressAt(Q, w.ally());
    w.run(2600.0f);
    assert(w.light() > 100.0f);
    w.settle();
    w.press(F, 0.0f, 0.0f);   // the lantern goes down where he stands
    w.run(800.0f);
    const float lx = w.isaac().kitX, ly = w.isaac().kitY;
    w.ally().x = lx + s.x;
    w.ally().y = ly + s.y;
    w.ally().health = 50.0f;
    w.press(D, 0.0f, 0.0f);  // Kindle
    w.run(200.0f);
    assert((w.ally().health > 51.0f) == s.healed);
  }
  std::cout << "  ok: the lantern heals exactly the oval it draws\n";
}

}  // namespace

int main() {
  Logger::init();
  std::cout << "Isaac kit tests\n";
  testBenedictionIsSlowAndThick();
  testDevotionAndGraceSpeedIt();
  testOverhealFillsTheLanternAndKindle();
  testHealsAndSanctuaryStoredInTheLantern();
  testAnsweredPrayer();
  testMartyrsVowAndIntercession();
  testHallowingAndLastLight();
  testTargetingIsWhatIsHovered();
  testHallowingCharges();
  testRekindle();
  testRekindleThroughTheLantern();
  testLanternHealsItsOval();
  std::cout << "All Isaac kit tests passed\n";
  return 0;
}
