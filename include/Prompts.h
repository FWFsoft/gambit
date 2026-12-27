#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <vector>

// One-time prompts: a short line on screen that teaches one thing at the
// moment it matters, shown once per player.
//
// A prompt is data (assets/prompts.csv), one row each:
//
//   id,trigger,text,seconds,priority,ends_on
//   first_pull,first_pull,prompt.first_pull,9,50,
//
// id        lowercase letters, digits, underscores; what "seen" remembers
// trigger   the event that raises it (the list below)
// text      a key in assets/text/en.txt (the wording lives there, with the
//           rest of the game's text, so a translation can reword it)
// seconds   how long it stays up (1 to 30)
// priority  when several wait, the highest shows first (0 to 100)
// ends_on   optional trigger: doing the thing it teaches closes the prompt
//
// Text may name a control: {key:interact}. It is filled with what the
// player holds now: the keyboard's key (classic and modern), or the pad's
// button. keyLabel() lists the actions.
//
// To add a trigger: one PROMPT_TRIGGER line below, and publish it where the
// event is seen: EventBus::instance().publish(PromptTriggerEvent{...}).
// To add a prompt: one row in the csv and one line of wording in en.txt.
//
// Prompts are OFF unless something turns them on (Prompts::Client::
// setEnabled: the tutorial run, or --prompts to try them), so a normal run
// never gets a tutorial line mid-fight.
namespace Prompts {

// X(EnumName, "name in the csv")
#define PROMPT_TRIGGERS(X)                                         \
  /* a foe comes for the crew: the first enemy that gives chase */ \
  X(FirstPull, "first_pull")                                       \
  /* an enemy's red warning marker appears on the ground */        \
  X(FirstTelegraph, "first_telegraph")                             \
  /* you pick up an infusion (gear) */                             \
  X(FirstGear, "first_gear")                                       \
  /* an infusion goes into your suit */                            \
  X(FirstSuitSlot, "first_suit_slot")                              \
  /* the boss fight begins */                                      \
  X(FirstBoss, "first_boss")

enum class Trigger : uint8_t {
#define X(id, name) id,
  PROMPT_TRIGGERS(X)
#undef X
      Count
};

const char* triggerName(Trigger t);
// False for a name that is not a trigger.
bool triggerByName(const std::string& name, Trigger& out);

// Published whenever a trigger's moment happens. Cheap to publish every
// time: the director ignores what it does not need.
struct PromptTriggerEvent {
  Trigger trigger;
};

struct Def {
  std::string id;
  Trigger trigger = Trigger::FirstPull;
  std::string textKey;
  float seconds = 8.0f;
  int priority = 50;
  bool hasEnd = false;
  Trigger endsOn = Trigger::FirstPull;
};

// The line under a prompt that says how to close it (also in en.txt).
constexpr const char* HINT_KEY = "prompt.hint";
constexpr int MAX_PROMPTS = 64;
constexpr float MAX_SECONDS = 30.0f;

struct Table {
  std::vector<Def> prompts;
  const Def* byId(const std::string& id) const;
};

// Every text key the prompts use, for the text tests.
std::vector<std::string> textKeys(const Table& table);

// Parse the CSV text. Returns false with a message that names the line.
bool parse(const std::string& text, const std::string& source, Table& out,
           std::string& error);
bool loadFile(const std::string& path, Table& out, std::string& error);
// Every prompt's text exists and fills for every control scheme.
bool checkText(const Table& table, std::string& error);

// The table the running game uses. loadGlobalOrDie logs the problem and
// exits with a failure: a typo in the data stops the game at start-up.
const Table& table();
void setTableForTests(const Table& t);
void loadGlobalOrDie(const std::string& path);

// ---- controls in text -------------------------------------------------------

struct Scheme {
  bool pad = false;         // a controller is the device in use
  bool modern = false;      // modern controls (else classic)
  bool twelveSlot = false;  // the hero's kit is twelve-slot (pad layout)
};

// The label of an action for this scheme, or "" for an unknown action.
// Actions: interact, suit, scoreboard, attack, dismiss.
std::string keyLabel(const std::string& action, const Scheme& scheme);
bool knownAction(const std::string& action);
// `text` with every {key:action} filled. An unknown action (or an
// unterminated brace) is left as written and sets `ok` false.
std::string expand(const std::string& text, const Scheme& scheme, bool* ok);

// ---- what has been seen -----------------------------------------------------

// The ids this player has seen. They are kept in the player profile
// (PlayerProfile.h, "promptsSeen"); the client copies them in and out. Saving
// may fail (a read-only disk): the game goes on, and the prompt may show
// again next run. load() and parse() read the OLD one-id-a-line file, which
// the first launch after the player save imports once.
class Seen {
 public:
  bool has(const std::string& id) const { return ids.count(id) != 0; }
  void add(const std::string& id) { ids.insert(id); }
  void clear() { ids.clear(); }
  size_t size() const { return ids.size(); }
  // Missing or damaged: empty, false.
  bool load(const std::string& path);
  const std::set<std::string>& all() const { return ids; }
  void assign(const std::set<std::string>& from) { ids = from; }
  // Parses file contents; false (and empty) if damaged.
  bool parse(const std::string& contents);

 private:
  std::set<std::string> ids;
};

// ---- the director -----------------------------------------------------------

// What decides, each frame, whether a prompt may be on screen.
struct Context {
  // The player cannot be reading: a camera moment, pause, death, a
  // reconnect panel, no match. Everything waits (clocks stop) while true.
  bool held = false;
};

// Chooses what shows. One prompt at a time; the rest wait by priority. It
// owns no clock but the time it is handed, and no drawing.
class Director {
 public:
  // Visible time before a prompt counts as seen.
  static constexpr float SEEN_AFTER = 1.0f;
  // A waiting prompt is dropped (not seen) after this long: its moment has
  // passed. Held time does not count.
  static constexpr float MAX_WAIT = 10.0f;
  // The pause between one prompt and the next.
  static constexpr float GAP = 0.5f;
  // Fade in and out, seconds.
  static constexpr float FADE = 0.25f;

  Director(const Table* table, Seen* seen);

  void setEnabled(bool on) { enabled_ = on; }
  bool enabled() const { return enabled_; }

  // A trigger's moment happened.
  void raise(Trigger t);
  // Advance by dt seconds.
  void update(float dt, const Context& ctx);
  // The player closed it (key or button), or did what it teaches.
  void dismiss();

  struct Shown {
    const Def* def;
    float shownFor;  // visible seconds so far
    float alpha;     // 0..1 with the fades
  };
  // The prompt on screen, or null.
  const Shown* active() const { return hasActive ? &shown : nullptr; }
  size_t waiting() const { return queue.size(); }
  // True after a prompt was marked seen, until saved() is called: the
  // owner writes the file.
  bool dirty() const { return dirty_; }
  void saved() { dirty_ = false; }
  // For tests and the reset switch: forget everything seen and queued.
  void reset();

 private:
  struct Waiting {
    const Def* def;
    float age;
    uint32_t order;
  };
  const Table* table;
  Seen* seen;
  bool enabled_ = false;
  std::vector<Waiting> queue;
  Shown shown{nullptr, 0.0f, 0.0f};
  bool hasActive = false;
  bool markedSeen = false;
  float gap = 0.0f;
  uint32_t counter = 0;
  bool dirty_ = false;

  void markSeen(const Def& d);
  void close();
};

}  // namespace Prompts
