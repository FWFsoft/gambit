// The lessons (HeroTutorial.h). Positions are pixels from where the hero
// stands. The words are in assets/text/en.txt, "tut.<lesson>...".

#include <cassert>

#include "HeroTutorial.h"

namespace HeroTutorial {

namespace {

using Arena::EnemyKind;
using Var = HeroTutorial::Var;

// ---- short ways to say it ---------------------------------------------------

Foe grunt(float x, float y, float health = 3.0f) {
  Foe f;
  f.x = x;
  f.y = y;
  f.health = health;
  return f;
}
Foe brute(float x, float y, float health = 1.0f) {
  Foe f = grunt(x, y, health);
  f.elite = true;
  return f;
}
Foe hexer(float x, float y, float health = 1.0f) {
  Foe f = grunt(x, y, health);
  f.kind = EnemyKind::VenoxaridChanneler;
  f.hexer = true;
  return f;
}
Foe acts(Foe f, Act act, float firstMs, float everyMs = 0.0f, int on = -1,
         float damage = 1.0f) {
  f.act = act;
  f.firstMs = firstMs;
  f.everyMs = everyMs;
  f.on = on;
  f.damage = damage;
  // It walks up to whoever it is on, wherever they stand.
  f.chase = act == Act::Swing || act == Act::Heavy;
  return f;
}
// Holds its ground: any closer and Guard would be a clinch.
Foe stays(Foe f) {
  f.chase = false;
  return f;
}
// In the fight: swinging at the hero, or at ally `on`, lightly enough that
// the scene is about the play and not about dying.
Foe fights(Foe f, int on = -1, float damage = 0.2f) {
  static int nth = 0;
  return acts(f, Act::Swing, 700.0f + 230.0f * static_cast<float>(nth++ % 4),
              1700.0f, on, damage);
}
Foe at(Foe f, float hp, float poise = 0.0f) {
  f.hp = hp;
  f.poise = poise;
  return f;
}
// Not in the fight until this step.
Foe wakesAt(Foe f, int step) {
  f.wakes = step;
  return f;
}
Friend crew(uint32_t hero, float x, float y, float hp = 1.0f,
            float drip = 0.0f) {
  Friend f;
  f.hero = hero;
  f.x = x;
  f.y = y;
  f.hp = hp;
  f.drip = drip;
  return f;
}
Friend fallen(uint32_t hero, float x, float y) {
  Friend f = crew(hero, x, y);
  f.down = true;
  return f;
}
Friend dirty(Friend f, EffectType type, int stacks) {
  f.debuff = type;
  f.stacks = stacks;
  return f;
}

Target foe(int i = 0) { return {Who::Foe, i, 0.0f, 0.0f}; }
Target ally(int i = 0) { return {Who::Ally, i, 0.0f, 0.0f}; }
Target self() { return {Who::Self, 0, 0.0f, 0.0f}; }
Target spot(float x, float y) { return {Who::Point, 0, x, y}; }

Goal used(int slot) {
  Goal g;
  g.slot = slot;
  return g;
}
Goal noted(const std::string& note) {
  Goal g;
  g.kind = Goal::Kind::Noted;
  g.note = note;
  return g;
}
Goal of(Goal::Kind kind, int index = 0, float value = 0.0f) {
  Goal g;
  g.kind = kind;
  g.index = index;
  g.value = value;
  return g;
}
Goal casting(int slot) {
  Goal g = used(slot);
  g.kind = Goal::Kind::Casting;
  return g;
}
const Goal STOPPED = of(Goal::Kind::Stopped);
const Goal BROKE = of(Goal::Kind::Broke);
Goal killed(int i) { return of(Goal::Kind::Killed, i); }
Goal near(int i, float within) { return of(Goal::Kind::Near, i, within); }
Goal healed(int i, float hp) { return of(Goal::Kind::Healed, i, hp); }

// A step: press this, at that. With no goals it is done once the button has
// gone off.
struct Press : Step {
  Press(int button, Target target) {
    slot = button;
    at = target;
    goals = {used(button)};
  }
  Press& after(float ms) {
    afterMs = ms;
    return *this;
  }
  // As foe i's attack is this close to landing.
  Press& tell(int i, float ms) {
    tellFoe = i;
    tellMs = ms;
    return *this;
  }
  Press& until(std::vector<Goal> g) {
    goals = std::move(g);
    return *this;
  }
  Press& also(Goal g) {
    goals.push_back(std::move(g));
    return *this;
  }
  Press& whenIt(std::function<bool(const Player&)> w) {
    when = std::move(w);
    return *this;
  }
  Press& within(float ms) {
    limitMs = ms;
    return *this;
  }
  // Pressed a second time, so its cooldown is already running.
  Press& again() {
    recast = true;
    return *this;
  }
  Press& held() {
    hold = true;
    return *this;
  }
  // In practice, spending one of these here is the mistake.
  Press& notThese(std::vector<int> slots) {
    wrong = std::move(slots);
    return *this;
  }
};
// The story, between presses: words only, and at most someone to look at.
struct Talk : Press {
  explicit Talk(Target target = {}) : Press(-1, target) {
    talk = true;
    goals.clear();
  }
};
// The same, once something has happened to them.
struct Told : Talk {
  Told(Target target, std::function<bool(const Player&)> once) : Talk(target) {
    when = std::move(once);
  }
};
// Up to foe i, until it is this close.
struct Walk : Press {
  Walk(int i, float within) : Press(-1, Target{Who::Foe, i, 0.0f, 0.0f}) {
    walk = true;
    afterMs = 0.0f;
    limitMs = 45000.0f;
    goals = {near(i, within)};
  }
};
// MILES: this command on that target, with these flag buttons.
struct Type : Press {
  Type(int button, Target target, const std::string& line,
       std::vector<int> with = {}, const std::string& runs = "")
      : Press(button, target) {
    terminal = true;
    type = line;
    flags = std::move(with);
    goals = {noted("cmd." + (runs.empty() ? line : runs))};
  }
};

// ---- Volgore ----------------------------------------------------------------
// Rules: assets/ai/crew/Volgore.xml.

std::vector<Lesson> volgore() {
  namespace C = Arena::CharacterId;
  const std::vector<Foe> pack = {fights(grunt(100, -30, 8)),
                                 fights(grunt(95, 50, 8)),
                                 fights(grunt(-95, 10, 8))};
  // The pull: a pack that has not seen them yet, and the crew behind him.
  // Their hits make him bleed, so they are few: he has health to pay with.
  auto idle = [](float x, float y, float firstMs, int wakes) {
    return wakesAt(acts(grunt(x, y, 8), Act::Swing, firstMs, 6000.0f, -1, 0.1f),
                   wakes);
  };
  const std::vector<Foe> unpulled = {
      idle(580, 0, 1500, 4), idle(595, -50, 2500, 4), idle(605, 0, 4000, 4),
      idle(595, 50, 5500, 4)};
  const auto goreLow = [](const Player& p) { return p.kitTimer[3] < 2000.0f; };
  const auto ninetyFury = [](const Player& p) { return p.kitCounter[0] >= 90; };
  // Death refused, once he is back on his feet (the card stops the fight).
  const auto refused = [](const Player& p) {
    return p.kitTimer[1] > 0.0f &&
           p.kitTimer[1] < Arena::Tuning::VOLGORE_RED_MS - 1500.0f;
  };
  std::vector<Lesson> all = {
      {"volgore.pull",
       {{{"Chain Drag (pull)", "Gore", "Chain Sweep", "Blood Price"},
         unpulled,
         {crew(C::Isaac, -120, -55), crew(C::Mina, -120, 55)},
         {},
         1.0f,
         {Talk(self()), Talk(self()), Walk(0, 430),
          Press(5, foe(0))
              .also(near(0, 170))
              .also(near(1, 170))
              .also(near(2, 170))
              .also(near(3, 170)),
          Press(10, foe(0)), Press(2, foe(0)), Press(1, foe(0)),
          Press(1, foe(0)), Press(2, foe(0)).within(9000),
          Press(10, foe(0)).whenIt(goreLow).within(9000)}},
        // The trade under the whole rotation: health for Fury, Fury for
        // health.
        {{"Reaver's Cleave"},
         pack,
         {},
         {{"fury", 70, {}}, {"cooling", 2, {}}, {"cooling", 10, {}}},
         0.5f,
         {Talk(self()), Press(1, foe()), Press(3, foe()).whenIt(ninetyFury)}}}},
      {"volgore.spend",
       {{{},
         pack,
         {},
         {{"fury", 50, {}}, {"cooling", 2, {}}, {"cooling", 10, {}}},
         0.9f,
         {Press(1, foe()).notThese({3})}},
        {{"Reaver's Cleave"},
         pack,
         {},
         {{"fury", 90, {}}, {"cooling", 2, {}}, {"cooling", 10, {}}},
         0.8f,
         {Press(3, foe())}},
        {{},
         pack,
         {},
         {{"fury", 45, {}}, {"cooling", 2, {}}, {"cooling", 10, {}}},
         0.3f,
         {Press(3, foe()).notThese({1})}}}},
      {"volgore.loose",
       {{{"Chain Hook (peel)"},
         {fights(grunt(210, -40, 8), 0)},
         {crew(C::Isaac, 255, -70, 0.45f)},
         {},
         1.0f,
         {Press(11, foe()).after(1500).also(near(0, 150))}},
        {{"Chain Drag (gather)", "Chain Drag"},
         {fights(grunt(190, -45, 8), 0), fights(grunt(195, 45, 8), 0),
          grunt(190, 0, 8)},
         {crew(C::Mina, 245, 0, 0.6f)},
         {},
         1.0f,
         {Press(5, foe(2)).after(1200).also(near(0, 170)).also(near(1, 170))}},
        {{"Chain Hook (problem)"},
         {fights(grunt(100, -30, 8)), fights(grunt(95, 50, 8)),
          stays(fights(hexer(210, 10, 4)))},
         {},
         {{"cooling", 5, {}}, {"cooling", 12, {}}},
         1.0f,
         {Press(11, foe(2)).after(900).also(near(2, 150))}},
        {{"Take the Pain"},
         {fights(grunt(200, -30, 8), 0), fights(grunt(260, -40, 8), 0),
          fights(grunt(230, 50, 8), 0)},
         {crew(C::Mina, 230, 5, 0.4f)},
         {},
         1.0f,
         {Press(13, ally()).after(1200)}},
        {{"Berserker's Howl"},
         {acts(hexer(190, -50, 3), Act::Cast, 1700, 4000),
          acts(hexer(200, 50, 3), Act::Cast, 1700, 4000)},
         {},
         {},
         1.0f,
         {Press(12, foe()).after(900)}}}},
      {"volgore.blow",
       {{{"Grit Your Teeth"},
         {acts(brute(95, 0, 2), Act::Heavy, 900, 3500)},
         {},
         {},
         1.0f,
         {Press(7, self()).tell(0, 550).notThese({6})}},
        {{"Scar Tissue"},
         {acts(brute(95, 0, 2), Act::Heavy, 900, 3500, -1, 0.7f)},
         {},
         {},
         0.5f,
         {Press(6, self()).tell(0, 700)}},
        {{}, pack, {}, {}, 0.2f, {Press(6, self()).after(700)}}}},
      {"volgore.veins",
       {{{"Open the Veins"},
         pack,
         {},
         {{"fury", 25, {}}},
         1.0f,
         {Press(10, foe()), Press(2, foe()), Press(14, self()), Press(2, foe()),
          Press(3, foe())}}}},
      {"volgore.red",
       {// Held: it refuses one killing blow, and he has to earn the rest.
        {{},
         {acts(brute(95, 0, 8), Act::Heavy, 900, 4500, -1, 3.0f),
          fights(grunt(100, 60, 8)), fights(grunt(-95, 10, 8))},
         {},
         {},
         0.2f,
         {Talk(self()), Told(self(), refused),
          Press(14, self()).whenIt(refused),
          Press(3, foe()).until({noted("red.filled")})}},
        // Pressed: the same button, spent on power instead.
        {{},
         pack,
         {},
         {{"fury", 45, {}}},
         0.22f,
         {Press(8, self()), Press(10, foe()), Press(2, foe()), Press(3, foe()),
          Press(1, foe())}}}},
  };
  for (Lesson &lesson : all)
    lesson.free = true;
  return all;
}

// ---- Isaac ------------------------------------------------------------------
// Rules: assets/ai/crew/Isaac.xml.

std::vector<Lesson> isaac() {
  namespace C = Arena::CharacterId;
  // Volgore holds the pack; Isaac stands behind him.
  const std::vector<Foe> pack = {stays(fights(grunt(285, -25, 8), 0, 0.1f)),
                                 stays(fights(grunt(280, 35, 8), 0, 0.1f)),
                                 stays(fights(grunt(255, 65, 8), 0, 0.1f))};
  const Var onPack = {"lanternAt", 0, foe(1)};
  const Friend tank = crew(C::Volgore, 210, 0, 0.9f);
  const std::vector<Friend> trio = {crew(C::Volgore, 200, 0, 0.5f),
                                    crew(C::Mina, 150, 60, 0.5f),
                                    crew(C::Zephyr, 160, -60, 0.5f)};
  const Goal LANTERN = noted("benediction.atLantern");
  return {
      {"isaac.rhythm",
       {{{"Hallowing (tank)", "Hallowing (ally)", "Lantern (rest)",
          "Benediction"},
         pack,
         {crew(C::Volgore, 210, 0, 0.62f), crew(C::Mina, 150, 90, 0.7f)},
         {{"devotion", 2, {}}},
         1.0f,
         {Press(3, ally(0)), Press(3, ally(1)), Press(11, foe(1)),
          Press(1, ally(0)).until({healed(0, 0.8f)})}}}},
      {"isaac.devotion",
       {{{},
         pack,
         {crew(C::Volgore, 210, 0, 0.4f)},
         {onPack, {"devotion", 5, {}}},
         1.0f,
         {Press(1, ally()).until({healed(0, 0.75f)})}},
        {{"Benediction (into the lantern)",
          "Benediction (into the lantern, Devotion full)"},
         pack,
         {tank},
         {onPack, {"devotion", 5, {}}},
         1.0f,
         {Press(1, foe(1)).until({LANTERN})}}}},
      {"isaac.kindle",
       {{{"Lantern (to Kindle)", "Kindle"},
         pack,
         trio,
         {onPack, {"light", 150, {}}},
         1.0f,
         {Press(11, ally(0)).notThese({10}), Press(10, self())}},
        {{"Lantern (to the dirty)", "Mending (into the lantern)"},
         {},
         {dirty(crew(C::Volgore, 200, 0, 0.7f), EffectType::Poison, 5),
          dirty(crew(C::Mina, 150, 60, 0.7f), EffectType::Poison, 5)},
         {{"light", 40, {}}},
         1.0f,
         {Press(11, ally(0)),
          Press(2, ally(0)).until({noted("mending.atLantern")}),
          Press(10, self())}}}},
      {"isaac.save",
       {{{"Sanctuary (before a hit)", "Sanctuary"},
         {acts(brute(290, 0), Act::Heavy, 900, 3500, 0, 2.0f)},
         {crew(C::Volgore, 200, 0, 0.3f)},
         {},
         1.0f,
         {Press(6, ally()).tell(0, 900)}},
        {{"Martyr's Vow (before a hit)", "Martyr's Vow"},
         {acts(brute(290, 0), Act::Heavy, 900, 3500, 0)},
         {crew(C::Volgore, 200, 0, 0.75f)},
         {{"mana", 50, {}}},
         1.0f,
         {Press(7, ally()).tell(0, 900).notThese({6})}},
        {{"Intercession (before a hit)"},
         {acts(brute(290, 0), Act::Heavy, 900, 3500, 0)},
         {crew(C::Mina, 200, 0, 0.6f)},
         {},
         1.0f,
         {Press(14, ally()).tell(0, 800)}},
        {{"Sanctuary (into the lantern)",
          "Sanctuary (into the lantern, before a hit)",
          "Kindle (stored save, before a hit)"},
         {acts(brute(290, 0), Act::Heavy, 2600, 5000, 0),
          acts(brute(240, 80), Act::Heavy, 2600, 5000, 1)},
         {crew(C::Volgore, 200, 0, 0.45f), crew(C::Mina, 160, 70, 0.45f)},
         {{"lanternAt", 0, foe(1)}, {"light", 60, {}}},
         1.0f,
         {Press(6, foe(1)),
          Press(10, self()).tell(0, 500).until({noted("kindle.sanctuary")})}},
        {{"Sanctuary (himself, falling)"},
         {acts(grunt(85, -20), Act::Swing, 500, 1100, -1, 0.5f),
          acts(grunt(85, 30), Act::Swing, 700, 1100, -1, 0.5f)},
         {},
         {},
         0.45f,
         {Press(6, self()).after(1000)}}}},
      {"isaac.falling",
       {{{"Benediction (danger)", "Answered Prayer", "Let the cast land"},
         {},
         {crew(C::Volgore, 180, 0, 0.35f, 0.13f)},
         {},
         1.0f,
         {Press(1, ally()).after(200).until({casting(1)}),
          Press(13, self()).after(250).whenIt([](const Player& p) {
            return p.castSlot == 1;
          })}},
        {{"Last Light"},
         {},
         {crew(C::Volgore, 180, 0, 0.35f, 0.09f)},
         {},
         1.0f,
         {Press(6, ally()).after(300).notThese({12}),
          Press(12, ally()).after(4300).until({used(12)})}}}},
      {"isaac.dawn",
       {{{"Dawn", "Benediction (into the lantern, Dawn)"},
         pack,
         trio,
         {onPack},
         1.0f,
         {Press(8, self()), Press(1, foe(1)).until({LANTERN}),
          Press(1, foe(1)).until({LANTERN})}},
        {{"Dawn (lantern burst)"},
         pack,
         {tank},
         {onPack, {"light", 80, {}}},
         1.0f,
         {Press(8, self()), Press(1, foe(1)).until({LANTERN}),
          Press(1, foe(1)).until({LANTERN}), Press(10, self())}}}},
      {"isaac.raise",
       {{{"Lantern (onto the fallen)", "Rekindle"},
         {},
         {fallen(C::Mina, 260, 0)},
         {{"light", 60, {}}},
         1.0f,
         {Press(11, ally()).notThese({5}),
          Press(5, ally()).also(noted("rekindle.light"))}}}},
  };
}

// ---- Mina -------------------------------------------------------------------
// Rules: assets/ai/crew/Mina.xml.

std::vector<Lesson> mina() {
  namespace C = Arena::CharacterId;
  const std::vector<Friend> tank = {crew(C::Volgore, 190, 10)};
  const std::vector<Foe> pack = {fights(grunt(260, 0, 9), 0),
                                 fights(grunt(280, 70, 9), 0),
                                 fights(grunt(270, -60, 9), 0)};
  const std::vector<Foe> lone = {
      acts(brute(270, 0, 5), Act::Swing, 900, 2200, 0, 0.2f)};
  auto perfect = [](const Player& p) {
    return (p.kitMode & Arena::Tuning::MINA_PERFECT_BIT) != 0;
  };
  auto PERFECT = [&] {
    return Press(1, foe()).after(0).whenIt(perfect).until(
        {noted("kick.perfect")});
  };
  const Press KICK = Press(1, foe()).until({noted("kick.ball")});
  return {
      {"mina.rally",
       {{{"Kick", "Perfect Kick"},
         pack,
         tank,
         {},
         1.0f,
         {KICK, PERFECT(), PERFECT()}}}},
      {"mina.cash",
       {{{"Detonate (in the pack)"},
         pack,
         tank,
         {{"heat", 10, {}}, {"ground", 0, foe(1)}},
         1.0f,
         {Press(3, foe()).until({noted("detonate.golazo")})}},
        {{"Scatter Shot"},
         {grunt(200, -70, 5), grunt(230, 0, 5), grunt(200, 70, 5)},
         {},
         {{"heat", 6, {}}},
         1.0f,
         {Press(7, foe(1)).until({noted("scatter.ball")}).notThese({3})}},
        {{"Penalty (lone)"},
         lone,
         tank,
         {{"heat", 6, {}}},
         1.0f,
         {Press(5, foe()).until({noted("penalty.plain")}).notThese({3})}},
        {{"Detonate (point blank)"},
         {fights(grunt(75, -20, 8)), fights(grunt(80, 35, 8))},
         {},
         {{"heat", 8, {}}},
         1.0f,
         {Press(3, foe()).until({noted("detonate.atFeet")})}}}},
      {"mina.execute",
       {{{"Mark the execute", "Mark Your Man", "Penalty (set up the blast)",
          "Detonate (primed)"},
         {at(brute(240, 0, 4), 0.38f), grunt(290, 50, 3), grunt(200, -60, 3)},
         {},
         {{"heat", 7, {}}},
         1.0f,
         {Press(11, foe()).notThese({3}),
          Press(5, foe()).until({noted("penalty.execute")}),
          Press(3, foe()).until({noted("penalty.primeCashed")})}},
        {{"Call for It (for the execute)"},
         {at(brute(240, 0, 4), 0.38f), grunt(290, 50, 3)},
         {},
         {{"heat", 7, {}}, {"ground", 60, foe(1)}},
         1.0f,
         {Press(14, self()).until({noted("recall.count")}),
          Press(5, foe()).after(900).until({noted("penalty.execute")}),
          Press(3, foe()).until({noted("penalty.primeCashed")})}},
        {{"Penalty (finish it)"},
         {at(grunt(240, 0, 0.6f), 0.2f)},
         {},
         {{"heat", 6, {}}},
         1.0f,
         {Press(5, foe()).until({noted("penalty.execute"), killed(0)})}}}},
      {"mina.lone",
       {{{"Stick (lone)", "Stick (before the break)",
          "Stick (before the execute)", "Detonate (ramped)"},
         {at(acts(brute(270, 0, 4), Act::Swing, 900, 2200, 0, 0.2f), 0.55f,
             0.65f)},
         tank,
         {{"heat", 4, {}}},
         1.0f,
         {Press(2, foe()).notThese({3}),
          Press(3, foe()).after(5300).until({noted("detonate.ramp")})}}}},
      {"mina.big",
       {{{"The Big One", "Stick (one less to juggle)", "The Big One (set off)"},
         pack,
         tank,
         {},
         1.0f,
         {Press(8, foe()).until({noted("big.placed")}), Press(2, foe()),
          Press(8, foe()).after(4600).again().until(
              {noted("big.offPressed")})}},
        {{"The Big One (primed)"},
         {at(brute(240, 0, 4), 0.38f), grunt(290, 50, 3), grunt(200, -60, 3)},
         {},
         {{"heat", 6, {}}},
         1.0f,
         {Press(8, foe()).until({noted("big.placed")}), Press(2, foe()),
          Press(5, foe()).after(900).until({noted("penalty.execute")}),
          Press(8, foe()).after(100).again().until(
              {noted("big.offPressed")})}}}},
      {"mina.zone",
       {{{"In the Zone"},
         pack,
         tank,
         {},
         1.0f,
         {Press(12, self()), KICK, PERFECT(), PERFECT()}}}},
      {"mina.lost",
       {{{"Call for It"},
         pack,
         tank,
         {{"heat", 5, {}}, {"ground", 60, foe(2)}},
         1.0f,
         {Press(14, self()).until({noted("recall.count")}), PERFECT()}},
        {{"Step-over"},
         {grunt(330, 0, 6), grunt(130, 0, 6)},
         {},
         {{"heat", 4, {}}, {"ground", 0, foe(1)}},
         1.0f,
         {Press(10, foe(1)).until({noted("stepover.pickup")}).notThese({14}),
          PERFECT()}}}},
      {"mina.caught",
       {{{"Bicycle Kick"},
         {fights(grunt(75, -25, 6)), fights(grunt(80, 30, 6))},
         {},
         {{"heat", 6, {}}},
         1.0f,
         {Press(6, foe()).until({noted("bicycle.ball")}),
          Press(3, foe()).until({noted("detonate.count")})}},
        {{"Dive", "Let the cast land"},
         {acts(brute(90, 0, 2), Act::Heavy, 900, 3500),
          acts(grunt(80, 60, 6), Act::Swing, 1500, 2500, -1, 0.5f)},
         {},
         {},
         0.4f,
         {Press(13, self()).tell(0, 500)}}}},
  };
}

// ---- Zephyr -----------------------------------------------------------------
// Rules: the "rule:" tags in src/CrewPilot.cpp, zephyrInput.

std::vector<Lesson> zephyr() {
  namespace C = Arena::CharacterId;
  const std::vector<Friend> tank = {crew(C::Volgore, 180, 0)};
  const std::vector<Foe> pack = {fights(grunt(240, 0, 9), 0),
                                 fights(grunt(250, 60, 9), 0),
                                 fights(grunt(250, -55, 9), 0)};
  auto st = [](int n) {
    return [n](const Player& p) {
      return (p.kitMode & Arena::Tuning::ZEPHYR_STATIC_MASK) >= n &&
             p.castSlot < 0 && p.gcdMs <= 0.0f;
    };
  };
  return {
      {"zephyr.static",
       {{{"gale and thunderbolt", "let the cast land", "tailwind upkeep"},
         pack,
         tank,
         {{"static", 2, {}}},
         1.0f,
         {Press(1, foe()).whenIt(st(2)), Press(1, foe()).whenIt(st(3)),
          Press(3, foe()).whenIt(st(4))}},
        {{},
         pack,
         tank,
         {{"static", 4, {}}, {"tailwind", 5, {}}},
         1.0f,
         {Press(1, foe()).whenIt(st(4)).notThese({3}),
          Press(1, foe()).whenIt(st(4)).notThese({3})}}}},
      {"zephyr.stop",
       {{{"stolen breath"},
         {acts(hexer(300, 0, 3), Act::Cast, 800, 4500)},
         {},
         {},
         1.0f,
         {Press(5, foe()).tell(0, 1300).until({STOPPED})}},
        {{"break the cast: pressure drop", "break the cast: thunderbolt"},
         {at(acts(hexer(300, 0, 3), Act::Cast, 800, 7000), 1.0f, 0.75f)},
         {},
         {{"static", 4, {}}},
         1.0f,
         {Press(6, foe()).tell(0, 1500).until({BROKE}).notThese({5})}},
        {{"break the cast: thunderclap"},
         {at(acts(hexer(95, 0, 3), Act::Cast, 800, 7000), 1.0f, 0.8f)},
         {},
         {},
         1.0f,
         {Press(7, self()).tell(0, 1500).until({BROKE}).notThese({5})}},
        {{"pressure drop on a heavy blow"},
         {at(acts(brute(230, 0, 3), Act::Heavy, 900, 4500, 0), 1.0f, 0.75f)},
         {crew(C::Volgore, 150, 0, 0.5f)},
         {},
         1.0f,
         {Press(6, foe()).tell(0, 900).until({BROKE})}}}},
      {"zephyr.chain",
       {{{"cast chain: late breath", "cast chain: pressure drop",
          "cast chain: thunderclap", "cast chain: thunderbolt",
          "cast chain: hold the bolt", "breath kept for the chain"},
         {at(acts(hexer(260, 0, 6), Act::Cast, 600, 900), 1.0f, 0.7f)},
         {},
         {{"static", 4, {}}},
         1.0f,
         {Press(5, foe()).tell(0, 450).until({STOPPED}),
          Press(1, foe()).tell(0, 2200).until({BROKE}).within(4000)}}}},
      {"zephyr.move",
       {{{"vortex"},
         {grunt(170, -130, 8), grunt(320, 0, 8), grunt(180, 130, 8)},
         {},
         {},
         1.0f,
         {Press(2, spot(225, 0)).held().until({near(0, 290), used(2)})}},
        {{"thunderclap"},
         {fights(grunt(80, -20, 6)), fights(grunt(75, 40, 6))},
         {},
         {},
         1.0f,
         {Press(7, self()).notThese({2})}},
        {{"updraft"}, pack, tank, {}, 1.0f, {Press(14, foe())}},
        {{"tempest dash"},
         {acts(hexer(560, 0), Act::Cast, 1500, 4500)},
         {},
         {},
         1.0f,
         {Press(10, foe()), Press(5, foe()).tell(0, 1800).until({STOPPED})}},
        {{},
         {fights(grunt(285, -20, 6), 0), fights(grunt(280, 40, 6), 0)},
         {crew(C::Mina, 220, 0, 0.5f)},
         {},
         1.0f,
         {Press(13, ally())}}}},
      {"zephyr.mini",
       {{{"calm before a burn", "mini burn: squall", "mini burn: storm cell"},
         pack,
         tank,
         {{"static", 4, {}}},
         1.0f,
         {Press(12, self()), Press(3, foe()).after(3000),
          Press(11, foe()).after(0)}}}},
      {"zephyr.load",
       {{{"squall into the cell"},
         {acts(brute(250, 0, 8), Act::Swing, 900, 2200, 0, 0.2f)},
         tank,
         {},
         1.0f,
         {Press(11, foe()), Press(1, foe()), Press(1, foe()),
          Press(3, foe()).after(4500).within(6000)}}}},
      {"zephyr.burn",
       {{{"big burn: squall", "big burn: hurricane", "big burn: top up",
          "hurricane: second squall", "hurricane: storm cell"},
         pack,
         tank,
         {{"static", 3, {}}},
         1.0f,
         {Press(1, foe()), Press(3, foe()).whenIt(st(4)), Press(8, self()),
          Press(3, foe()).whenIt(st(4)), Press(11, foe()).after(0)}}}},
  };
}

// ---- Judas ------------------------------------------------------------------
// Rules: the reasons JudasPilot::press is given (src/JudasPilot.cpp).

std::vector<Lesson> judas() {
  using Arena::Tuning::JudasPhase;
  auto preparing = [](const Player& p) {
    return Arena::Tuning::judasPhase(p.kitMode) == JudasPhase::Preparing;
  };
  auto golden = [preparing](const Player& p) {
    return preparing(p) && p.kitMeter / 200.0f >= p.kitX + 0.02f;
  };
  auto late = [preparing](const Player& p) {
    return preparing(p) && p.kitMeter / 200.0f >= 0.9f;
  };
  auto GOLD = [&](int foeIndex) {
    return Press(1, foe(foeIndex))
        .after(0)
        .whenIt(golden)
        .until({noted("draw.perfect")});
  };
  const Press LATE =
      Press(1, foe()).after(0).whenIt(late).until({noted("draw.late")});
  const std::vector<Foe> row = {fights(grunt(110, 0, 9)),
                                fights(grunt(125, 55, 9)),
                                fights(grunt(130, -50, 9))};
  const std::vector<Foe> ring = {fights(grunt(85, -20, 9)),
                                 fights(grunt(80, 45, 9)),
                                 fights(grunt(-85, 10, 9))};
  const std::vector<Foe> big = {
      acts(brute(120, 0, 6), Act::Swing, 1200, 2600, -1, 0.2f)};
  return {
      {"judas.rhythm",
       {{{"crescent: gold", "draw: golden", "passing cut: gold",
          "crescent: late", "draw: late"},
         row,
         {},
         {},
         1.0f,
         {Press(2, foe()), GOLD(0), Press(10, foe()), GOLD(0), Press(2, foe()),
          LATE}},
        {{"parting: a crowd in front"},
         row,
         {},
         {},
         1.0f,
         {Press(5, foe()), GOLD(0)}}}},
      {"judas.cash",
       {{{"crosscut: gold", "sever: cash in"},
         big,
         {},
         {{"rot", 300, foe()}},
         1.0f,
         {Press(3, foe()), GOLD(0),
          Press(11, foe())
              .until({noted("draw.full")})
              .within(7000)
              .notThese({6})}},
        {{"eight: cash in the crowd"},
         ring,
         {},
         {{"rot", 200, foe(0)}, {"rot", 200, foe(1)}, {"rot", 200, foe(2)}},
         1.0f,
         {Press(6, foe())
              .until({noted("draw.full")})
              .within(7000)
              .notThese({11})}}}},
      {"judas.finish",
       {{{"draw: finish"},
         {at(fights(grunt(110, 0, 1)), 0.06f)},
         {},
         {},
         1.0f,
         {Press(1, foe()).until({killed(0)})}},
        {{"inherit: others near it"},
         {at(grunt(140, 0, 1), 0.15f), grunt(190, 50, 6), grunt(195, -45, 6)},
         {},
         {{"rot", 400, foe()}},
         1.0f,
         {Press(7, foe()).notThese({1}),
          Press(1, foe()).until({killed(0), noted("inherit.passed")})}}}},
      {"judas.answer",
       {{{"still water: a swing about to land"},
         {acts(grunt(90, 0, 6), Act::Swing, 1500, 2600)},
         {},
         {},
         1.0f,
         {Press(2, foe()).tell(0, 650), Press(14, self())
                                            .after(0)
                                            .tell(0, 260)
                                            .whenIt(preparing)
                                            .until({noted("still.parried")})}},
        {{"unmoved: a blow coming"},
         {acts(brute(95, 0, 2), Act::Heavy, 900, 3500),
          acts(grunt(80, 60, 6), Act::Swing, 1200, 2000)},
         {},
         {},
         1.0f,
         {Press(12, self()).tell(0, 900).until({noted("unmoved.soaked")})}},
        {{"drift: out of danger, technique kept"},
         {acts(brute(110, 0, 3), Act::Heavy, 1200, 4500)},
         {},
         {},
         1.0f,
         {Press(2, foe()).tell(0, 1200),
          Press(13, spot(-160, 0)).after(150).whenIt(preparing), GOLD(0)}},
        {{"parting: a shot coming", "draw: cut the shot down"},
         {acts(hexer(420, 0), Act::Shoot, 900, 2200)},
         {},
         {},
         1.0f,
         {Press(5, foe()).tell(0, 200),
          Press(1, foe()).after(350).whenIt(preparing).until(
              {noted("parting.cut")})}}}},
      {"judas.silence",
       {{{"silence: boss or crowd"},
         ring,
         {},
         {},
         1.0f,
         {Press(8, self()), Press(2, foe()), GOLD(0), Press(5, foe()),
          GOLD(0)}}}},
  };
}

// ---- Wade -------------------------------------------------------------------
// Rules: WadePilot::ruleName and its reasons (src/WadePilot.cpp).

std::vector<Lesson> wade() {
  const std::vector<Foe> one = {
      acts(brute(85, 0, 6), Act::Swing, 1500, 2600, -1, 0.15f)};
  auto call = [](Arena::Tuning::WadeCall c) {
    return Var{"call", static_cast<float>(c), {}};
  };
  auto stool = [](const Player& p) { return p.cooldownMs[1] <= 0.0f; };
  const Press JAB = Press(1, foe()).after(0).until({noted("hit.jab")});
  const Press CROSS = Press(2, foe()).after(0).until({noted("hit.cross")});
  return {
      {"wade.round",
       {{{"finisher: max damage (5 stacks)"},
         one,
         {},
         {},
         1.0f,
         {Press(5, foe()), Press(6, foe()).after(0), Press(5, foe()).after(0),
          Press(6, foe()).after(0),
          Press(7, foe()).after(0).until({noted("liver.stacksCashed")})}},
        {{"hook: the pack in the arc"},
         {fights(grunt(80, 0, 8)), fights(grunt(100, 50, 8)),
          fights(grunt(100, -45, 8))},
         {},
         {},
         1.0f,
         {Press(3, foe()).until({noted("hook.enemiesHit")})}},
        {{"footwork: close the gap", "(no call yet)"},
         {brute(190, 0, 6)},
         {},
         {},
         1.0f,
         {Press(10, foe()).until({near(0, 130)}), JAB, CROSS}}}},
      {"wade.call",
       {{{"corner: between pulls", "corner: spent or empty, nothing on him",
          "stool: take"},
         {},
         {},
         {{"gas", 15, {}}},
         1.0f,
         {Press(14, self()).until({noted("corner.sits")}),
          Press(1, self()).after(1200).whenIt(stool).until({used(1)})}},
        {{"combo:", "(the call)"},
         one,
         {},
         {call(Arena::Tuning::WadeCall::OneOneTwo)},
         1.0f,
         {JAB, JAB,
          Press(2, foe()).after(0).until({noted("combo.completed.1-1-2")})}}}},
      {"wade.spend",
       {{{"finisher: overcap (momentum)"},
         one,
         {},
         {{"momentum", 95, {}}},
         1.0f,
         {Press(11, foe()).until({noted("power.landed")})}},
        {{"finisher: proc"},
         one,
         {},
         {{"momentum", 0, {}}, {"procs", 2, {}}},
         1.0f,
         {Press(11, foe()).until({noted("proc.spent.cross")})}},
        {{"finisher: overcap (stacks piling up)",
          "finisher: overcap (stacks expiring)"},
         one,
         {},
         {{"worn", 5, foe()}, {"procs", 4, {}}},
         1.0f,
         {Press(7, foe()).until({noted("liver.stacksCashed")})}}}},
      {"wade.defence",
       {{{"slip: a swing about to land",
          "finisher: max damage (counter loaded)"},
         {acts(brute(85, 0, 4), Act::Swing, 900, 2600)},
         {},
         {{"momentum", 70, {}}},
         1.0f,
         {Press(13, self()).tell(0, 230).until({noted("slip.slipped")}),
          Press(11, foe()).after(0).until({noted("slip.counters")})}},
        {{"guard: a barrage or a big hit"},
         {stays(acts(brute(95, 0, 4), Act::Heavy, 900, 4500))},
         {},
         {},
         1.0f,
         {Press(12, foe()).tell(0, 500).held().until({noted("guard.soaked")})}},
        {{"footwork: out of a telegraph"},
         {acts(brute(95, 0, 4), Act::Heavy, 900, 4500)},
         {},
         {},
         0.4f,
         {Press(10, spot(-170, 0)).tell(0, 500)}}}},
      {"wade.final",
       {{{"final round: a damage window (boss, big pack or big target)",
          "finisher: final round, spend the momentum"},
         one,
         {},
         {{"momentum", 60, {}}},
         1.0f,
         {Press(8, self()), JAB, CROSS,
          Press(3, foe()).after(0).until({noted("hook.enemiesHit")}),
          Press(11, foe()).after(0).until({noted("power.landed")})}}}},
  };
}

// ---- MILES ------------------------------------------------------------------
// Rules: the "rule:" tags in src/MilesPilot.cpp.

std::vector<Lesson> miles() {
  namespace C = Arena::CharacterId;
  const Friend tank = crew(C::Volgore, 150, 0, 0.5f);
  const std::vector<Foe> onTank = {fights(grunt(225, -20, 8), 0, 0.1f),
                                   fights(grunt(215, 50, 8), 0, 0.1f)};
  auto low = [](float hp) {
    return std::vector<Friend>{crew(C::Volgore, 150, 0, hp),
                               crew(C::Mina, 120, 70, hp),
                               crew(C::Zephyr, 120, -70, hp)};
  };
  auto sick = [&](float hp) {
    std::vector<Friend> all3 = low(hp);
    for (Friend& f : all3) f = dirty(f, EffectType::Poison, 3);
    return all3;
  };
  return {
      {"miles.triage",
       {{{"save"}, onTank, {tank}, {}, 1.0f, {Type(1, ally(), "save")}},
        {{"patch"},
         {acts(brute(235, 0, 2), Act::Heavy, 1200, 5000, 0)},
         {crew(C::Volgore, 150, 0, 0.8f)},
         {},
         1.0f,
         {Type(2, ally(), "patch").tell(0, 1100)}},
        {{"kill"},
         onTank,
         {dirty(crew(C::Volgore, 150, 0, 0.8f), EffectType::Poison, 4)},
         {},
         1.0f,
         {Type(3, ally(), "kill")}},
        {{"breach", "ddos"},
         {acts(brute(230, 0, 6), Act::Swing, 900, 2200, 0, 0.1f)},
         {crew(C::Volgore, 150, 0, 1.0f)},
         {},
         1.0f,
         {Type(11, foe(), "breach"), Type(11, foe(), "ddos")}}}},
      {"miles.flags",
       {{{"save: -f"},
         onTank,
         {crew(C::Volgore, 150, 0, 0.25f)},
         {},
         1.0f,
         {Type(1, ally(), "save", {5})}},
        {{"save: -r", "kill: -r"},
         {},
         sick(0.45f),
         {},
         1.0f,
         {Type(1, ally(), "save", {6})}},
        {{"save: -l"},
         onTank,
         {crew(C::Volgore, 150, 0, 0.55f, 0.03f)},
         {},
         1.0f,
         {Type(1, ally(), "save", {7})}},
        {{"kill: -f"},
         {},
         {dirty(crew(C::Volgore, 150, 0, 0.4f), EffectType::Poison, 6)},
         {},
         1.0f,
         {Type(3, ally(), "kill", {5})}},
        {{"breach: -b and -f"},
         {brute(200, 0, 4), grunt(250, 50, 6), grunt(240, -50, 6)},
         {},
         {},
         1.0f,
         {Type(11, foe(), "breach", {13})}}}},
      {"miles.dying",
       {{{"save: sudo"},
         onTank,
         {crew(C::Volgore, 150, 0, 0.2f, 0.03f)},
         {},
         1.0f,
         {Type(1, ally(), "save"), Type(1, ally(), "save", {12})}},
        {{"save | patch"},
         onTank,
         {crew(C::Volgore, 150, 0, 0.2f)},
         {},
         1.0f,
         {Type(1, ally(), "save|patch", {}, "patch")
              .also(noted("cmd.save"))}}}},
      {"miles.keys",
       {{{"long words on cooldown", "drop the line"},
         {},
         {dirty(tank, EffectType::Poison, 4)},
         {},
         1.0f,
         {Type(3, ally(), "kill"), Type(3, ally(), "keyboard", {}, "")
                                       .until({noted("terminal.keys")})}}}},
      {"miles.go",
       {{{},
         {fights(grunt(85, 0, 6)), fights(grunt(80, 60, 6))},
         {crew(C::Mina, 280, 0, 0.6f)},
         {},
         0.6f,
         {Type(10, ally(), "ssh")}},
        {{"restore"},
         {},
         {fallen(C::Mina, 150, 0)},
         {},
         1.0f,
         {Type(10, ally(), "restore")}}}},
      {"miles.lockin",
       {{{"lock in", "lock in: repeat the line"},
         {},
         low(0.35f),
         {},
         1.0f,
         {Type(8, self(), "").until({used(8)}), Type(1, ally(0), "save"),
          Type(1, ally(0), "save")}}}},
  };
}

}  // namespace

const std::vector<uint32_t>& heroes() {
  // The playable roster, but for Nolan: his kit is being designed again.
  static const std::vector<uint32_t> list = {
      Arena::CharacterId::Volgore, Arena::CharacterId::Zephyr,
      Arena::CharacterId::Isaac,   Arena::CharacterId::Mina,
      Arena::CharacterId::Miles,   Arena::CharacterId::Wade,
      Arena::CharacterId::Judas};
  return list;
}

const std::vector<Lesson>& lessons(uint32_t characterId) {
  static const std::unordered_map<uint32_t, std::vector<Lesson>> table = {
      {Arena::CharacterId::Volgore, volgore()},
      {Arena::CharacterId::Zephyr, zephyr()},
      {Arena::CharacterId::Isaac, isaac()},
      {Arena::CharacterId::Mina, mina()},
      {Arena::CharacterId::Miles, miles()},
      {Arena::CharacterId::Wade, wade()},
      {Arena::CharacterId::Judas, judas()}};
  static const std::vector<Lesson> none;
  auto it = table.find(characterId);
  return it == table.end() ? none : it->second;
}

std::vector<std::string> textKeys() {
  std::vector<std::string> keys;
  for (uint32_t hero : heroes()) {
    for (const Lesson& lesson : lessons(hero)) {
      keys.push_back(lesson.titleKey());
      keys.push_back(lesson.planKey());
      for (size_t i = 0; i < lesson.scenes.size(); i++) {
        for (size_t k = 0; k < lesson.scenes[i].steps.size(); k++) {
          keys.push_back(
              lesson.stepKey(static_cast<int>(i), static_cast<int>(k)));
        }
      }
    }
  }
  return keys;
}

}  // namespace HeroTutorial
