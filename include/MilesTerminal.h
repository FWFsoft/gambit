#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// MILES' command line (docs/design/miles-kit.md): the line editor and the
// parser, with no combat in them. The kit (src/MilesKit.cpp) feeds it key
// codes and acts on what each one meant.
//
//   line    := segment [ '|' segment ]
//   segment := [ "sudo" ] [ name ] command { flag }
//   flag    := -f | -r | -l | -b
//
// No command is the start of another, so a finished command is never also a
// half-typed one (Lock In sends a line the moment it is complete).
namespace MilesTerm {

enum class Cmd : uint8_t {
  None = 0,
  Save,
  Patch,
  Kill,
  Ssh,
  Breach,
  Ddos,
  Restore,
  Count
};
const char* cmdName(Cmd cmd);
// breach and ddos go to enemies; the rest to allies.
bool cmdHostile(Cmd cmd);

// What a line carries besides its commands.
constexpr uint8_t FLAG_FORCE = 0x01;      // -f
constexpr uint8_t FLAG_RECURSIVE = 0x02;  // -r
constexpr uint8_t FLAG_LOOP = 0x04;       // -l
constexpr uint8_t FLAG_BOMB = 0x08;       // -b
constexpr uint8_t FLAG_PIPE = 0x10;
constexpr uint8_t FLAG_SUDO = 0x20;

// Key codes on the wire: printable ASCII, these, and SLOT_KEY + slot for an
// ability key (Arena::AbilitySlot). An ability key opens the terminal; with
// it already open it is the letter on that key (Shift's are modifiers). So
// neither side has to know the other's state for a key to mean the right
// thing.
constexpr uint8_t KEY_BACKSPACE = 8;
constexpr uint8_t KEY_TAB = 9;
constexpr uint8_t KEY_ENTER = 13;
constexpr uint8_t KEY_UP = 17;
constexpr uint8_t KEY_SEARCH = 18;
constexpr uint8_t KEY_ESCAPE = 27;
constexpr uint8_t SLOT_KEY = 0x80;
// Is this a code a client may send?
bool validKey(uint8_t key);
// The letter on an ability key (0 for a Shift key), and the ability key on a
// letter (0 for none).
char letterForSlotKey(uint8_t key);
uint8_t slotKeyForLetter(char letter);
// The modifier flag a Shift key puts on the line (0 for any other key).
uint8_t flagForSlotKey(uint8_t key);
// The ability slot whose cooldown a modifier flag uses.
int slotForFlag(uint8_t flag);

constexpr size_t MAX_BODY = 64;
constexpr size_t MAX_HISTORY = 50;

// Someone who can be named on the line.
struct Host {
  uint32_t id = 0;
  bool enemy = false;
  bool dead = false;
  std::string name;
};
const Host* findHost(const std::vector<Host>& hosts, const std::string& name);

struct Segment {
  std::string name;  // empty: the line's own target
  Cmd cmd = Cmd::None;
};

struct Line {
  std::vector<Segment> segments;  // 1 or 2, always at least 1
  uint8_t flags = 0;              // typed by hand
  bool complete = false;          // Enter would run it
  size_t validLen = 0;    // how much of the text can still become a command
  int keys = 0;           // characters that build a command or a flag
  bool offGhost = false;  // the first command is not the one suggested
  std::string rest;       // the ghost text after what is typed
  bool valid(const std::string& body) const { return validLen == body.size(); }
};
Line parse(const std::string& body, const std::vector<Host>& hosts, Cmd ghost);

// What one key did.
struct KeyResult {
  bool correct = false;   // built toward a command: fires the key's effect
  bool typo = false;      // broke the line
  bool wentOff = false;   // left the ghost text for another command, just now
  bool named = false;     // the line has a new target
  bool submit = false;    // Enter on a line that would run
  bool finished = false;  // this letter finished the line's last command
  bool closed = false;
};

class Terminal {
 public:
  // Opens on `target` with `ghost` suggested. Modifiers armed while it was
  // closed stay.
  void open(int channel, const std::string& target);
  void close();

  // `history`: Up and reverse search work (Lock In).
  KeyResult press(uint8_t key, const std::vector<Host>& hosts, Cmd ghost,
                  bool history);
  Line line(const std::vector<Host>& hosts, Cmd ghost) const {
    return parse(body_, hosts, ghost);
  }
  // The line ran: it goes into the history and the prompt is empty again.
  // `target`: who it really went to.
  void ran(const std::string& target, bool stayOpen);

  void toggleFlag(uint8_t flag) { flags_ ^= flag; }
  void say(const std::string& text) { message_ = text; }
  // The rest of the line gets no keystroke effects (a typo).
  bool fizzled() const { return fizzled_; }
  bool offGhost() const { return offGhost_; }

  bool isOpen() const { return open_; }
  int channel() const { return channel_; }
  const std::string& target() const { return target_; }
  void setTarget(const std::string& name) { target_ = name; }
  const std::string& body() const { return body_; }
  uint8_t flags() const { return flags_; }
  const std::string& message() const { return message_; }
  bool searching() const { return searching_; }
  const std::string& query() const { return query_; }
  size_t historySize() const { return history_.size(); }

 private:
  struct Saved {
    std::string target, body;
    uint8_t flags = 0;
    bool operator==(const Saved& o) const {
      return target == o.target && body == o.body && flags == o.flags;
    }
    std::string text() const;
  };
  void clearLine();
  void load(int index);
  void search(int from);
  void type(char c, const std::vector<Host>& hosts, Cmd ghost, KeyResult& out);
  // A finished name at the head of the line becomes its target.
  void takeName(const std::vector<Host>& hosts, Cmd ghost, KeyResult& out);

  bool open_ = false;
  int channel_ = 0;
  std::string target_, body_;
  uint8_t flags_ = 0;
  int credited_ = 0;  // most command characters this line has been paid for
  bool fizzled_ = false, offGhost_ = false;
  std::string message_;
  std::vector<Saved> history_;
  int at_ = -1;  // the history line shown, -1 for a typed one
  bool searching_ = false;
  std::string query_;
};

}  // namespace MilesTerm
