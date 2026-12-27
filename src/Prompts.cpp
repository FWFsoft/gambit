#include "Prompts.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "Logger.h"
#include "Text.h"

namespace Prompts {

namespace {

constexpr const char* TRIGGER_NAMES[] = {
#define X(id, name) name,
    PROMPT_TRIGGERS(X)
#undef X
};

std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t\r");
  return s.substr(a, b - a + 1);
}

std::vector<std::string> splitCsv(const std::string& line) {
  std::vector<std::string> out;
  std::string field;
  std::stringstream ss(line);
  while (std::getline(ss, field, ',')) out.push_back(trim(field));
  if (!line.empty() && line.back() == ',') out.push_back("");
  return out;
}

bool validId(const std::string& s) {
  if (s.empty() || s.size() > 48) return false;
  for (char c : s) {
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
      return false;
    }
  }
  return true;
}

bool number(const std::string& text, float lo, float hi, float& out) {
  if (text.empty()) return false;
  char* end = nullptr;
  const float v = std::strtof(text.c_str(), &end);
  if (end == text.c_str() || *end != '\0' || !std::isfinite(v)) return false;
  if (v < lo || v > hi) return false;
  out = v;
  return true;
}

Table& globalTable() {
  static Table t;
  return t;
}

constexpr size_t MAX_SEEN_IDS = 1000;

}  // namespace

const char* triggerName(Trigger t) {
  const size_t i = static_cast<size_t>(t);
  assert(i < static_cast<size_t>(Trigger::Count));
  return TRIGGER_NAMES[i];
}

bool triggerByName(const std::string& name, Trigger& out) {
  for (size_t i = 0; i < static_cast<size_t>(Trigger::Count); i++) {
    if (name == TRIGGER_NAMES[i]) {
      out = static_cast<Trigger>(i);
      return true;
    }
  }
  return false;
}

const Def* Table::byId(const std::string& id) const {
  for (const Def& d : prompts) {
    if (d.id == id) return &d;
  }
  return nullptr;
}

bool parse(const std::string& text, const std::string& source, Table& out,
           std::string& error) {
  out.prompts.clear();
  std::stringstream lines(text);
  std::string raw;
  int lineNo = 0;
  while (std::getline(lines, raw)) {
    lineNo++;
    const std::string line = trim(raw);
    if (line.empty() || line[0] == '#') continue;
    if (line.rfind("id,", 0) == 0) continue;  // the header row
    const std::string where = source + " line " + std::to_string(lineNo) + ": ";

    const std::vector<std::string> f = splitCsv(line);
    if (f.size() != 6) {
      error = where +
              "expected 6 columns (id,trigger,text,seconds,priority,"
              "ends_on), found " +
              std::to_string(f.size());
      return false;
    }
    Def d;
    d.id = f[0];
    if (!validId(d.id)) {
      error = where + "id '" + d.id +
              "' must be lowercase letters, digits and underscores";
      return false;
    }
    if (out.byId(d.id)) {
      error = where + "duplicate id '" + d.id + "'";
      return false;
    }
    if (static_cast<int>(out.prompts.size()) >= MAX_PROMPTS) {
      error = where + "more than " + std::to_string(MAX_PROMPTS) + " prompts";
      return false;
    }
    if (!triggerByName(f[1], d.trigger)) {
      std::string known;
      for (const char* n : TRIGGER_NAMES)
        known += std::string(known.empty() ? "" : ", ") + n;
      error = where + "unknown trigger '" + f[1] + "' (use " + known + ")";
      return false;
    }
    d.textKey = f[2];
    if (d.textKey.empty()) {
      error = where + "prompt '" + d.id + "' has no text key";
      return false;
    }
    if (!number(f[3], 1.0f, MAX_SECONDS, d.seconds)) {
      error = where + "seconds '" + f[3] + "' must be from 1 to " +
              std::to_string(static_cast<int>(MAX_SECONDS));
      return false;
    }
    float pr = 0.0f;
    if (!number(f[4], 0.0f, 100.0f, pr)) {
      error = where + "priority '" + f[4] + "' must be from 0 to 100";
      return false;
    }
    d.priority = static_cast<int>(pr);
    if (!f[5].empty()) {
      if (!triggerByName(f[5], d.endsOn)) {
        error = where + "unknown ends_on trigger '" + f[5] + "'";
        return false;
      }
      d.hasEnd = true;
    }
    out.prompts.push_back(d);
  }
  if (out.prompts.empty()) {
    error = source + ": no prompts";
    return false;
  }
  return true;
}

bool loadFile(const std::string& path, Table& out, std::string& error) {
  std::ifstream in(path);
  if (!in) {
    error = path + ": cannot open the prompts file";
    return false;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  return parse(ss.str(), path, out, error);
}

bool checkText(const Table& table, std::string& error) {
  if (!Text::has(HINT_KEY)) {
    error = std::string("the text key '") + HINT_KEY +
            "' is not in assets/text/en.txt";
    return false;
  }
  const Scheme schemes[] = {{false, false, false},
                            {false, true, false},
                            {true, false, false},
                            {true, false, true}};
  for (const Def& d : table.prompts) {
    if (!Text::has(d.textKey)) {
      error = "prompt '" + d.id + "': text key '" + d.textKey +
              "' is not in assets/text/en.txt";
      return false;
    }
    for (const Scheme& s : schemes) {
      bool ok = true;
      const std::string out = expand(Text::raw(d.textKey), s, &ok);
      if (!ok) {
        error = "prompt '" + d.id + "': text '" + d.textKey +
                "' names an unknown control (use {key:interact}, {key:suit}, "
                "{key:scoreboard}, {key:attack} or {key:dismiss})";
        return false;
      }
      if (out.find('{') != std::string::npos) {
        error = "prompt '" + d.id + "': text '" + d.textKey +
                "' has a {value} a prompt cannot fill";
        return false;
      }
    }
  }
  return true;
}

std::vector<std::string> textKeys(const Table& table) {
  std::vector<std::string> keys{HINT_KEY};
  for (const Def& d : table.prompts) keys.push_back(d.textKey);
  return keys;
}

const Table& table() { return globalTable(); }
void setTableForTests(const Table& t) { globalTable() = t; }

void loadGlobalOrDie(const std::string& path) {
  Table t;
  std::string error;
  if (!loadFile(path, t, error) || !checkText(t, error)) {
    Logger::error("Prompts: " + error);
    std::exit(EXIT_FAILURE);
  }
  globalTable() = t;
  Logger::info("Prompts: " + std::to_string(t.prompts.size()) +
               " loaded from " + path);
}

// ---- controls in text -------------------------------------------------------

bool knownAction(const std::string& action) {
  return action == "interact" || action == "suit" || action == "scoreboard" ||
         action == "attack" || action == "dismiss";
}

std::string keyLabel(const std::string& action, const Scheme& s) {
  if (action == "interact") {
    if (s.pad) return s.twelveSlot ? "D-PAD DOWN" : "X";
    return "F";
  }
  if (action == "suit") return s.pad ? "BACK" : "B";
  if (action == "scoreboard") {
    if (s.pad) return s.twelveSlot ? "BACK" : "Y";
    return "O";
  }
  if (action == "attack") {
    if (s.pad) return "RT";
    return s.modern ? "LEFT CLICK" : "RIGHT CLICK";
  }
  if (action == "dismiss") return s.pad ? "L-STICK" : "H";
  return "";
}

std::string expand(const std::string& text, const Scheme& scheme, bool* ok) {
  if (ok) *ok = true;
  std::string out;
  size_t i = 0;
  while (i < text.size()) {
    if (text.compare(i, 5, "{key:") == 0) {
      const size_t close = text.find('}', i);
      if (close == std::string::npos) {
        if (ok) *ok = false;
        out += text.substr(i);
        break;
      }
      const std::string action = text.substr(i + 5, close - (i + 5));
      if (!knownAction(action)) {
        if (ok) *ok = false;
        out += text.substr(i, close + 1 - i);
      } else {
        out += keyLabel(action, scheme);
      }
      i = close + 1;
      continue;
    }
    out += text[i++];
  }
  return out;
}

// ---- what has been seen -----------------------------------------------------

bool Seen::parse(const std::string& contents) {
  ids.clear();
  std::stringstream lines(contents);
  std::string raw;
  while (std::getline(lines, raw)) {
    const std::string line = trim(raw);
    if (line.empty() || line[0] == '#') continue;
    if (!validId(line) || ids.size() >= MAX_SEEN_IDS) {
      ids.clear();  // damaged: trust none of it
      return false;
    }
    ids.insert(line);
  }
  return true;
}

bool Seen::load(const std::string& path) {
  ids.clear();
  std::ifstream in(path);
  if (!in) return false;
  std::stringstream ss;
  ss << in.rdbuf();
  return parse(ss.str());
}

bool Seen::save(const std::string& path) const {
  std::error_code ec;
  const std::filesystem::path p(path);
  if (p.has_parent_path())
    std::filesystem::create_directories(p.parent_path(), ec);
  const std::string tmp = path + ".tmp";
  {
    std::ofstream out(tmp, std::ios::trunc);
    if (!out) return false;
    out << "# one-time prompts this player has seen\n";
    for (const std::string& id : ids) out << id << "\n";
    out.flush();
    if (!out) return false;
  }
  std::filesystem::rename(tmp, p, ec);
  if (ec) {
    std::filesystem::remove(tmp, ec);
    return false;
  }
  return true;
}

// ---- the director -----------------------------------------------------------

Director::Director(const Table* t, Seen* s) : table(t), seen(s) {
  assert(t && s);
}

void Director::markSeen(const Def& d) {
  seen->add(d.id);
  markedSeen = true;
  dirty_ = true;
}

void Director::close() {
  hasActive = false;
  markedSeen = false;
  shown = Shown{nullptr, 0.0f, 0.0f};
  gap = GAP;
}

void Director::reset() {
  queue.clear();
  hasActive = false;
  markedSeen = false;
  shown = Shown{nullptr, 0.0f, 0.0f};
  gap = 0.0f;
  seen->clear();
  dirty_ = true;
}

void Director::raise(Trigger t) {
  if (!enabled_) return;
  // Doing what a prompt teaches closes it; a waiting one is moot.
  if (hasActive && shown.def->hasEnd && shown.def->endsOn == t) dismiss();
  queue.erase(std::remove_if(queue.begin(), queue.end(),
                             [t](const Waiting& w) {
                               return w.def->hasEnd && w.def->endsOn == t;
                             }),
              queue.end());
  for (const Def& d : table->prompts) {
    if (d.trigger != t || seen->has(d.id)) continue;
    if (hasActive && shown.def == &d) continue;
    bool queued = false;
    for (const Waiting& w : queue) queued = queued || w.def == &d;
    if (queued) continue;
    queue.push_back({&d, 0.0f, counter++});
  }
}

void Director::dismiss() {
  if (!hasActive) return;
  markSeen(*shown.def);
  close();
}

void Director::update(float dt, const Context& ctx) {
  if (!enabled_ || ctx.held || dt <= 0.0f) return;
  for (Waiting& w : queue) w.age += dt;
  queue.erase(std::remove_if(queue.begin(), queue.end(),
                             [](const Waiting& w) { return w.age > MAX_WAIT; }),
              queue.end());

  if (hasActive) {
    shown.shownFor += dt;
    if (!markedSeen && shown.shownFor >= SEEN_AFTER) markSeen(*shown.def);
    if (shown.shownFor >= shown.def->seconds) {
      close();
      return;
    }
  } else {
    if (gap > 0.0f) {
      gap -= dt;
      return;
    }
    if (queue.empty()) return;
    auto best = queue.begin();
    for (auto it = queue.begin(); it != queue.end(); ++it) {
      if (it->def->priority > best->def->priority ||
          (it->def->priority == best->def->priority &&
           it->order < best->order)) {
        best = it;
      }
    }
    shown = Shown{best->def, 0.0f, 0.0f};
    hasActive = true;
    markedSeen = false;
    queue.erase(best);
  }
  const float inA = std::min(shown.shownFor / FADE, 1.0f);
  const float outA =
      std::min((shown.def->seconds - shown.shownFor) / FADE, 1.0f);
  shown.alpha = std::max(0.0f, std::min(inA, outA));
}

}  // namespace Prompts
