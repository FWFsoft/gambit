#include "MilesTerminal.h"

#include <algorithm>
#include <cassert>

namespace MilesTerm {

namespace {

constexpr const char* NAMES[] = {"",    "save",   "patch", "kill",
                                 "ssh", "breach", "ddos",  "restore"};
static_assert(sizeof(NAMES) / sizeof(NAMES[0]) ==
              static_cast<size_t>(Cmd::Count));
const std::string SUDO = "sudo";

bool startsWith(const std::string& whole, const std::string& start) {
  return whole.compare(0, start.size(), start) == 0;
}

size_t common(const std::string& a, const std::string& b) {
  size_t n = 0;
  while (n < a.size() && n < b.size() && a[n] == b[n]) n++;
  return n;
}

Cmd cmdNamed(const std::string& word) {
  for (int i = 1; i < static_cast<int>(Cmd::Count); i++) {
    if (word == NAMES[i]) return static_cast<Cmd>(i);
  }
  return Cmd::None;
}

uint8_t flagLetter(char c) {
  switch (c) {
    case 'f':
      return FLAG_FORCE;
    case 'r':
      return FLAG_RECURSIVE;
    case 'l':
      return FLAG_LOOP;
    case 'b':
      return FLAG_BOMB;
    default:
      return 0;
  }
}

}  // namespace

const char* cmdName(Cmd cmd) {
  assert(cmd < Cmd::Count);
  return NAMES[static_cast<int>(cmd)];
}

bool cmdHostile(Cmd cmd) { return cmd == Cmd::Breach || cmd == Cmd::Ddos; }

namespace {
struct SlotKey {
  int slot;
  char letter;   // 0: a Shift key
  uint8_t flag;  // 0: not a modifier
};
// Slots: Q 1, W 2, E 3, R 8, D 10, F 11; with Shift 5, 6, 7, 12, 13, 14.
constexpr SlotKey SLOT_KEYS[] = {{1, 'q', 0},        {2, 'w', 0},
                                 {3, 'e', 0},        {8, 'r', 0},
                                 {10, 'd', 0},       {11, 'f', 0},
                                 {5, 0, FLAG_FORCE}, {6, 0, FLAG_RECURSIVE},
                                 {7, 0, FLAG_LOOP},  {13, 0, FLAG_BOMB},
                                 {14, 0, FLAG_PIPE}, {12, 0, FLAG_SUDO}};
const SlotKey* slotKey(uint8_t key) {
  for (const SlotKey& k : SLOT_KEYS) {
    if (SLOT_KEY + k.slot == key) return &k;
  }
  return nullptr;
}
}  // namespace

char letterForSlotKey(uint8_t key) {
  const SlotKey* k = slotKey(key);
  return k ? k->letter : '\0';
}
uint8_t flagForSlotKey(uint8_t key) {
  const SlotKey* k = slotKey(key);
  return k ? k->flag : 0;
}
uint8_t slotKeyForLetter(char letter) {
  for (const SlotKey& k : SLOT_KEYS) {
    if (k.letter != 0 && k.letter == letter) {
      return static_cast<uint8_t>(SLOT_KEY + k.slot);
    }
  }
  return 0;
}
int slotForFlag(uint8_t flag) {
  for (const SlotKey& k : SLOT_KEYS) {
    if (k.flag != 0 && k.flag == flag) return k.slot;
  }
  assert(false && "not a modifier flag");
  return 0;
}

bool validKey(uint8_t key) {
  if (key >= SLOT_KEY) return slotKey(key) != nullptr;
  return (key >= 32 && key < 127) || key == KEY_BACKSPACE || key == KEY_TAB ||
         key == KEY_ENTER || key == KEY_UP || key == KEY_SEARCH ||
         key == KEY_ESCAPE;
}

const Host* findHost(const std::vector<Host>& hosts, const std::string& name) {
  for (const Host& h : hosts) {
    if (h.name == name) return &h;
  }
  return nullptr;
}

Line parse(const std::string& body, const std::vector<Host>& hosts, Cmd ghost) {
  Line out;
  out.segments.emplace_back();
  bool afterCmd = false;  // this segment has its command
  bool half = false;      // the last word is not finished
  bool sudo = false;
  const std::string ghostWord = cmdName(ghost);
  size_t pos = 0;
  while (true) {
    while (pos < body.size() && body[pos] == ' ') pos++;
    if (pos >= body.size()) break;
    half = false;
    if (body[pos] == '|') {
      if (!afterCmd || out.segments.size() == 2) {
        out.validLen = pos;
        return out;
      }
      out.segments.emplace_back();
      out.flags |= FLAG_PIPE;
      out.keys++;
      afterCmd = false;
      pos++;
      continue;
    }
    size_t end = pos;
    while (end < body.size() && body[end] != ' ' && body[end] != '|') end++;
    const std::string word = body.substr(pos, end - pos);
    const bool open = end == body.size();  // still being typed
    Segment& seg = out.segments.back();
    const bool first = out.segments.size() == 1;
    const int size = static_cast<int>(word.size());

    if (afterCmd) {
      const uint8_t flag =
          word.size() == 2 && word[0] == '-' ? flagLetter(word[1]) : 0;
      if (flag != 0 && (out.flags & flag) == 0) {
        out.flags |= flag;
        out.keys += size;
      } else if (open && word == "-") {
        out.keys += size;
        half = true;
      } else {
        out.validLen = pos + (word[0] == '-' ? 1 : 0);
        return out;
      }
      pos = end;
      continue;
    }

    const bool mayName = seg.name.empty();
    const bool maySudo = first && !sudo && mayName;
    if (const Cmd cmd = cmdNamed(word); cmd != Cmd::None) {
      seg.cmd = cmd;
      afterCmd = true;
      out.keys += size;
      if (first && cmd != ghost) out.offGhost = true;
    } else if (maySudo && word == SUDO) {
      sudo = true;
      out.flags |= FLAG_SUDO;
      out.keys += size;
    } else if (!open && mayName && findHost(hosts, word)) {
      seg.name = word;
    } else {
      // Half a word: a command, sudo or a name it could still become.
      std::string best;
      size_t reach = 0;
      bool command = false, name = false;
      auto offer = [&](const std::string& candidate) {
        reach = std::max(reach, common(candidate, word));
        const bool fits = startsWith(candidate, word);
        if (fits && best.empty()) best = candidate;
        return fits;
      };
      const bool ghostFits = first && !ghostWord.empty() && offer(ghostWord);
      command = ghostFits;
      for (int i = 1; i < static_cast<int>(Cmd::Count); i++) {
        command |= offer(NAMES[i]);
      }
      const bool isSudo = maySudo && offer(SUDO);
      if (mayName) {
        for (const Host& h : hosts) name |= offer(h.name);
      }
      if (!open || best.empty()) {
        out.validLen = pos + (open ? reach : std::min(reach, word.size()));
        // A whole word that is only the start of something is still wrong.
        if (!open && out.validLen == end) out.validLen = end - 1;
        return out;
      }
      if (command || isSudo) out.keys += size;
      if (first && command && !ghostFits && !isSudo && !name) {
        out.offGhost = true;
      }
      out.rest = best.substr(word.size());
      half = true;
    }
    pos = end;
  }
  out.validLen = body.size();
  out.complete = afterCmd && !half;
  if (!afterCmd && !half && out.segments.size() == 1) {
    out.rest = ghostWord;  // nothing typed of the command yet
  }
  return out;
}

std::string Terminal::Saved::text() const {
  std::string out;
  if (flags & FLAG_SUDO) out += "sudo ";
  out += target + " " + body;
  for (const char c : {'f', 'r', 'l', 'b'}) {
    if (flags & flagLetter(c)) out += std::string(" -") + c;
  }
  return out;
}

void Terminal::clearLine() {
  body_.clear();
  flags_ = 0;
  credited_ = 0;
  fizzled_ = offGhost_ = false;
  at_ = -1;
  searching_ = false;
  query_.clear();
}

void Terminal::open(int channel, const std::string& target) {
  assert(!open_);
  const uint8_t armed = flags_;
  clearLine();
  flags_ = armed;
  message_.clear();
  open_ = true;
  channel_ = channel;
  target_ = target;
}

void Terminal::close() {
  clearLine();
  message_.clear();
  target_.clear();
  open_ = false;
}

void Terminal::ran(const std::string& target, bool stayOpen) {
  assert(open_);
  Saved saved{target, body_, flags_};
  if (history_.empty() || !(history_.back() == saved)) {
    history_.push_back(std::move(saved));
    if (history_.size() > MAX_HISTORY) history_.erase(history_.begin());
  }
  clearLine();
  message_.clear();
  if (!stayOpen) {
    target_.clear();
    open_ = false;
  }
}

void Terminal::load(int index) {
  assert(index >= 0 && index < static_cast<int>(history_.size()));
  at_ = index;
  target_ = history_[index].target;
  body_ = history_[index].body;
  flags_ = history_[index].flags;
}

void Terminal::search(int from) {
  for (int i = std::min(from, static_cast<int>(history_.size()) - 1); i >= 0;
       i--) {
    if (history_[i].text().find(query_) != std::string::npos) {
      load(i);
      message_.clear();
      return;
    }
  }
  message_ = "no match";
}

void Terminal::takeName(const std::vector<Host>& hosts, Cmd ghost,
                        KeyResult& out) {
  const Line now = parse(body_, hosts, ghost);
  const std::string& name = now.segments[0].name;
  if (name.empty() || body_ != name + " ") return;
  target_ = name;
  body_.clear();
  out.named = true;
}

void Terminal::type(char c, const std::vector<Host>& hosts, Cmd ghost,
                    KeyResult& out) {
  if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  if (c == ' ' && (body_.empty() || body_.back() == ' ')) return;
  if (body_.size() + 3 > MAX_BODY) return;
  if ((c == '-' || c == '|') && !body_.empty() && body_.back() != ' ') {
    body_ += ' ';
  }
  body_ += c;
  if (c == '|') body_ += ' ';
  at_ = -1;
  const Line now = parse(body_, hosts, ghost);
  if (!now.valid(body_)) {
    out.typo = true;
    fizzled_ = true;
    return;
  }
  if (now.offGhost && !offGhost_) {
    offGhost_ = true;
    out.wentOff = true;
  }
  if (now.keys > credited_) {
    credited_ = now.keys;
    out.correct = !fizzled_;
  }
  out.finished = c >= 'a' && c <= 'z' && now.complete;
  if (c == ' ') takeName(hosts, ghost, out);
}

KeyResult Terminal::press(uint8_t key, const std::vector<Host>& hosts,
                          Cmd ghost, bool history) {
  assert(open_ && validKey(key));
  KeyResult out;
  message_.clear();
  if (key >= SLOT_KEY) {
    const uint8_t flag = flagForSlotKey(key);
    if (flag == 0) {
      key = static_cast<uint8_t>(letterForSlotKey(key));
    } else if (flag == FLAG_PIPE) {
      const Line now = parse(body_, hosts, ghost);
      if (now.complete && now.segments.size() == 1) {
        body_ += body_.back() == ' ' ? "| " : " | ";
        // Not a letter: it pays nothing and is not owed later either.
        credited_ = std::max(credited_, now.keys + 1);
      } else {
        message_ = "| needs a command first";
      }
      return out;
    } else {
      toggleFlag(flag);
      return out;
    }
  }

  switch (key) {
    case KEY_ESCAPE:
      if (searching_) {
        searching_ = false;
        query_.clear();
        body_.clear();
        flags_ = 0;
        at_ = -1;
      } else {
        close();
        out.closed = true;
      }
      return out;
    case KEY_BACKSPACE:
      if (searching_) {
        if (!query_.empty()) query_.pop_back();
        return out;
      }
      if (body_.empty()) {
        target_.clear();  // the whole name goes at once
        return out;
      }
      at_ = -1;
      if (body_.size() >= 3 && body_.compare(body_.size() - 3, 3, " | ") == 0) {
        body_.resize(body_.size() - 3);
      } else {
        body_.pop_back();
      }
      return out;
    case KEY_TAB: {
      if (searching_) return out;
      size_t from = body_.find_last_of(" |");
      from = from == std::string::npos ? 0 : from + 1;
      const std::string word = body_.substr(from);
      if (word.empty()) return out;
      const Line before = parse(body_.substr(0, from), hosts, ghost);
      const Segment& seg = before.segments.back();
      if (!before.valid(body_.substr(0, from)) || seg.cmd != Cmd::None ||
          !seg.name.empty()) {
        return out;
      }
      for (const Host& h : hosts) {
        if (!startsWith(h.name, word)) continue;
        body_ = body_.substr(0, from) + h.name + " ";
        takeName(hosts, ghost, out);
        return out;
      }
      return out;
    }
    case KEY_UP:
      if (!history) {
        message_ = "history needs Lock In";
      } else if (history_.empty()) {
        message_ = "history is empty";
      } else {
        searching_ = false;
        query_.clear();
        load(at_ < 0 ? static_cast<int>(history_.size()) - 1
                     : std::max(0, at_ - 1));
      }
      return out;
    case KEY_SEARCH:
      if (!history) {
        message_ = "history needs Lock In";
      } else if (history_.empty()) {
        message_ = "history is empty";
      } else if (!searching_) {
        searching_ = true;
        query_.clear();
      } else if (at_ > 0) {
        search(at_ - 1);  // again: the next older match
      }
      return out;
    case KEY_ENTER: {
      if (searching_ && at_ < 0) return out;
      searching_ = false;
      query_.clear();
      if (body_.empty()) return out;
      if (parse(body_, hosts, ghost).complete) {
        out.submit = true;
      } else {
        message_ = "command not found";
      }
      return out;
    }
    default:
      break;
  }
  if (searching_) {
    if (query_.size() < 24) query_ += static_cast<char>(key);
    search(static_cast<int>(history_.size()) - 1);
    return out;
  }
  type(static_cast<char>(key), hosts, ghost, out);
  return out;
}

}  // namespace MilesTerm
