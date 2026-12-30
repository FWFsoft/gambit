#pragma once

// A hero's tutorial (the Heroes page's Tutorial button, --hero-tutorial):
// how the hero is played, by the decisions they keep making: the rotation, what
// to spend on, the execute window, which save. Each lesson is a few canned
// situations. The first time through, the fight freezes at the moment that
// matters, the words say what to do and why, and the button and the target
// light up; pressing it lets the fight go on. Then the situations come back in
// another order without stopping, to practise reading them. It is not a list
// of what each button does: the Heroes page has that.
//
// The lessons are data (HeroTutorialLessons.cpp). Each names the rules it
// teaches, as the hero's behaviour tree or pilot names them, and
// tests/test_hero_tutorial.cpp fails if a rule or a button has no lesson: so
// the lessons are also the list to check the balance sims against
// (docs/design/HERO_TUTORIALS.md). Nothing the player reads may mention that.
//
// It runs in the embedded server (Training's room, with nothing else in it),
// so the client reads view() directly: same process, same thread.

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "ArenaData.h"
#include "Effect.h"
#include "Enemy.h"
#include "Player.h"

class AbilitySystem;
class EnemySystem;
struct ClientInputPacket;

namespace HeroTutorial {

// ---- the lessons (data) -----------------------------------------------------

using Act = Enemy::Script::Act;

struct Foe {
  Arena::EnemyKind kind = Arena::EnemyKind::VenoxaridGrunt;
  bool elite = false;        // the Brute
  bool hexer = false;        // the caster of a pack
  float x = 0.0f, y = 0.0f;  // from the hero
  float hp = 1.0f;           // share of its health
  float health = 1.0f;       // times its usual full health
  float damage = 1.0f;       // times its usual damage
  float poise = 0.0f;        // share of its bar
  Act act = Act::Stand;
  int on = -1;  // which ally it is on; -1: the hero
  float firstMs = 0.0f, everyMs = 0.0f;
  bool chase = false;
  int wakes = 0; // stands there until this step: a pack not yet pulled
};

struct Friend {
  uint32_t hero = 0;
  float x = 0.0f, y = 0.0f;
  float hp = 1.0f;
  bool down = false;
  EffectType debuff = EffectType::Wound;
  int stacks = 0;     // 0: clean
  float drip = 0.0f;  // share of the bar lost a second
};

enum class Who : uint8_t { None, Self, Foe, Ally, Point };
struct Target {
  Who who = Who::None;
  int index = 0;
  float x = 0.0f, y = 0.0f;  // Point: from where the hero started
};

struct Var {
  std::string what;  // Kit::tutorialSet
  float value = 0.0f;
  Target about;
};

struct Goal {
  enum class Kind : uint8_t {
    Used,     // the button went off
    Casting,  // its cast is under way
    Noted,    // the kit's own counter `note` went up (AbilitySystem::kitNote)
    Stopped,  // an enemy's cast was stopped
    Broke,    // an enemy's poise broke
    Killed,   // foe `index` died
    Near,     // foe `index` is within `value` of the hero
    Healed,   // ally `index` is at `value` of their health
  };
  Kind kind = Kind::Used;
  int slot = -1;
  std::string note;
  int index = 0;
  float value = 0.0f;
};

struct Step {
  int slot = 0; // the button; -1: none (a talk or a walk)
  // The story: the fight stands still until the player has read it. Practice
  // leaves it out.
  bool talk = false;
  bool walk = false; // go up to `at`; nothing freezes
  Target at;     // what lights up, and what the first press is aimed at
  std::vector<Goal> goals;  // all of them; empty: the button went off
  // When: this long after the last step, and once foe `tellFoe` is this close
  // to landing its attack, and once `when` says so.
  float afterMs = 500.0f;
  int tellFoe = -1;
  float tellMs = 0.0f;
  std::function<bool(const Player&)> when;
  // MILES: what to type. The fight stays frozen until it is done.
  bool terminal = false;
  std::string type;
  std::vector<int> flags;   // MILES: the flag buttons to add to the line
  bool recast = false;      // a second press: its cooldown does not matter
  bool hold = false;        // the button is held down, not tapped
  float limitMs = 5000.0f;  // to do it, once it can be done
  std::vector<int> wrong;   // practice: pressing one of these is a mistake
};

// One situation: who is where, how the hero stands, and the right play.
struct Scene {
  std::vector<std::string> rules;  // as the tree or pilot names them
  std::vector<Foe> foes;
  std::vector<Friend> friends;
  std::vector<Var> vars;
  float hp = 1.0f;  // the hero's
  std::vector<Step> steps;
};

// A lesson is a decision the hero keeps making (the rotation, when to spend,
// the execute window), shown in each situation that changes the answer.
// Then the situations come back unannounced: reading them is the practice.
struct Lesson {
  std::string id;  // "volgore.spend": its text keys
  std::vector<Scene> scenes;
  // While the fight runs the player walks and auto-attacks as in a match.
  // Without it a guided scene holds the hero where it put them.
  bool free = false;

  int reps() const { return std::max(2, static_cast<int>(scenes.size())); }
  std::string titleKey() const { return "tut." + id + ".title"; }
  // The whole idea in a line; it stays up through practice.
  std::string planKey() const { return "tut." + id + ".plan"; }
  std::string stepKey(int scene, int step) const {
    return "tut." + id + "." + std::to_string(scene + 1) + "." +
           std::to_string(step + 1);
  }
};

// The heroes that have one, and their lessons in order (empty: none).
const std::vector<uint32_t>& heroes();
const std::vector<Lesson>& lessons(uint32_t characterId);
inline bool available(uint32_t characterId) {
  return !lessons(characterId).empty();
}
// Every en.txt key the lessons use (tests/test_text.cpp).
std::vector<std::string> textKeys();

// ---- what the client draws --------------------------------------------------

enum class Phase : uint8_t {
  Off,
  Play,      // the scene runs up to the moment (or, in practice, runs)
  Hold,      // frozen: waiting for the button
  Do,        // it was pressed: seeing it through
  Good,      // a clean one: a beat before what comes next
  Again,     // it did not work: a beat, then the scene from the top
  Finished,  // that was the last lesson
};

struct View {
  Phase phase = Phase::Off;
  bool practice = false;
  int lesson = 0, lessonCount = 0;
  int step = 0, stepCount = 0;
  int scene = 0, sceneCount = 0;
  int done = 0, reps = 0;  // practice
  bool talk = false, walk = false; // what this step is (Step)
  bool free = false;               // the player walks (Lesson::free)
  std::string titleKey, planKey, textKey, type;
  bool terminal = false;
  int slot = -1;  // the button that lights up, -1 none
  bool target = false;
  float x = 0.0f, y = 0.0f, radius = 0.0f;
};
// The running tutorial's, or one that is Off. Only the Director writes it.
namespace detail {
inline View shown;
}
inline const View& view() { return detail::shown; }
// The fight is frozen: enemies, clocks and effects all wait.
inline bool frozen() { return view().phase == Phase::Hold; }
// The player is being shown, so only the button that is lit works.
inline bool guided() {
  return view().phase != Phase::Off && view().phase != Phase::Finished &&
         !view().practice;
}
// The hero stands still.
inline bool standing() { return guided() && (!view().free || frozen()); }

// --lesson N: open on that one (0 is the first).
inline int firstLesson = 0;

enum class Command : uint8_t {
  None,
  Continue, // the talk has been read
};
void request(Command command);

// ---- running it (the server's side) -----------------------------------------

struct World {
  std::unordered_map<uint32_t, Player>* players = nullptr;
  EnemySystem* enemies = nullptr;
  AbilitySystem* abilities = nullptr;
  float x = 0.0f, y = 0.0f;  // where the hero starts every scene
  // Adds a crewmate standing at (x, y); takes one away.
  std::function<void(uint32_t id, uint32_t characterId, float x, float y)>
      addAlly;
  std::function<void(uint32_t id)> removeAlly;
};

class Director {
 public:
  explicit Director(const World& world);
  ~Director();

  // Every server tick, before anything moves. True: the fight is frozen.
  bool tick(float dtMs);
  // What the hero's input may do now; called on every input that arrives.
  void filterInput(Player& hero, ClientInputPacket& input);
  // MILES' keys count while frozen, once they are what the step asks for.
  bool takesKeys() const;

  // For the tests: which lesson, and where its enemies and allies are.
  void start(int lesson, bool practice, int scene = 0);
  const Scene* current() const;
  uint32_t foeId(int index) const { return foeIds[static_cast<size_t>(index)]; }
  uint32_t friendId(int index) const;
  // Would Chain Drag, aimed there, reach everyone this step needs?
  bool dragCovers(const Player& self, float aimX, float aimY) const;
  bool targetPoint(const Target& target, float& x, float& y) const;

 private:
  World world;
  uint32_t heroId = 0;
  uint32_t characterId = 0;
  int lessonIndex = 0;
  int sceneIndex = 0;
  bool practice = false;
  int stepIndex = 0;
  int cleanOnes = 0;
  float clockMs = 0.0f;  // in this phase, or since the last step
  float dripMs = 0.0f;
  bool mirrored = false;
  bool padHeld = true; // a pad button must be let go between talks
  std::vector<uint32_t> foeIds;
  std::vector<bool> goalMet;
  std::vector<float> goalBase;
  std::vector<float> wrongBase;

  Player* hero() const;
  const Step& step() const;
  const Lesson* lesson() const;
  bool mistaken() const;
  void build();
  void armGoals();
  void wake();
  void skipTalk();
  bool goalsMet();
  float reading(const Goal& goal) const;
  bool momentCame(const Player& self) const;
  bool sceneLost(const Player& self) const;
  void enter(Phase phase);
  void stepDone();
  void obey(Command command);
  void show();
};

}  // namespace HeroTutorial
