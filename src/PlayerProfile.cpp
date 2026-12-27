#include "PlayerProfile.h"

#include <SDL2/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>

#include "Logger.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace PlayerProfile {

namespace {

// ---- a very small JSON reader ----------------------------------------------
// The repo has no JSON library and this file is small and ours, so a reader
// for exactly what we write (objects, arrays, strings, numbers, bools, null)
// beats a new dependency. It never asserts: bad text just fails to parse.

struct Value {
  enum class Type {
    Null,
    Bool,
    Number,
    String,
    Array,
    Object
  } type = Type::Null;
  bool b = false;
  double n = 0.0;
  std::string s;
  std::vector<Value> items;
  std::vector<std::pair<std::string, Value>> members;

  const Value* find(const std::string& key) const {
    for (const auto& m : members) {
      if (m.first == key) return &m.second;
    }
    return nullptr;
  }
};

class Reader {
 public:
  explicit Reader(const std::string& t) : text(t) {}

  bool parseDocument(Value& out) {
    if (!value(out, 0)) return false;
    skip();
    return pos == text.size();
  }

 private:
  static constexpr int MAX_DEPTH = 8;
  const std::string& text;
  size_t pos = 0;

  void skip() {
    while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' ||
                                 text[pos] == '\n' || text[pos] == '\r')) {
      pos++;
    }
  }

  bool literal(const char* word) {
    const size_t n = std::char_traits<char>::length(word);
    if (text.compare(pos, n, word) != 0) return false;
    pos += n;
    return true;
  }

  bool value(Value& v, int depth) {
    if (depth > MAX_DEPTH) return false;
    skip();
    if (pos >= text.size()) return false;
    const char c = text[pos];
    if (c == '{') return object(v, depth);
    if (c == '[') return array(v, depth);
    if (c == '"') {
      v.type = Value::Type::String;
      return string(v.s);
    }
    if (c == 't') {
      v.type = Value::Type::Bool;
      v.b = true;
      return literal("true");
    }
    if (c == 'f') {
      v.type = Value::Type::Bool;
      v.b = false;
      return literal("false");
    }
    if (c == 'n') {
      v.type = Value::Type::Null;
      return literal("null");
    }
    return number(v);
  }

  bool number(Value& v) {
    const size_t start = pos;
    while (pos < text.size() &&
           (std::isdigit(static_cast<unsigned char>(text[pos])) ||
            text[pos] == '-' || text[pos] == '+' || text[pos] == '.' ||
            text[pos] == 'e' || text[pos] == 'E')) {
      pos++;
    }
    if (pos == start || pos - start > 24) return false;
    const std::string tok = text.substr(start, pos - start);
    char* end = nullptr;
    const double d = std::strtod(tok.c_str(), &end);
    if (end != tok.c_str() + tok.size() || !std::isfinite(d)) return false;
    v.type = Value::Type::Number;
    v.n = d;
    return true;
  }

  bool string(std::string& out) {
    pos++;  // opening quote
    out.clear();
    while (pos < text.size()) {
      const char c = text[pos++];
      if (c == '"') return true;
      if (static_cast<unsigned char>(c) < 0x20) return false;
      if (c != '\\') {
        out += c;
        continue;
      }
      if (pos >= text.size()) return false;
      const char e = text[pos++];
      switch (e) {
        case '"':
          out += '"';
          break;
        case '\\':
          out += '\\';
          break;
        case '/':
          out += '/';
          break;
        case 'n':
          out += '\n';
          break;
        case 't':
          out += '\t';
          break;
        case 'r':
          out += '\r';
          break;
        default:
          return false;  // \u and the rest: we never write them
      }
      if (out.size() > 256) return false;
    }
    return false;  // no closing quote
  }

  bool array(Value& v, int depth) {
    v.type = Value::Type::Array;
    pos++;
    skip();
    if (pos < text.size() && text[pos] == ']') {
      pos++;
      return true;
    }
    while (true) {
      Value item;
      if (!value(item, depth + 1)) return false;
      v.items.push_back(std::move(item));
      if (v.items.size() > 4096) return false;
      skip();
      if (pos >= text.size()) return false;
      if (text[pos] == ',') {
        pos++;
        continue;
      }
      if (text[pos] == ']') {
        pos++;
        return true;
      }
      return false;
    }
  }

  bool object(Value& v, int depth) {
    v.type = Value::Type::Object;
    pos++;
    skip();
    if (pos < text.size() && text[pos] == '}') {
      pos++;
      return true;
    }
    while (true) {
      skip();
      if (pos >= text.size() || text[pos] != '"') return false;
      std::string key;
      if (!string(key)) return false;
      skip();
      if (pos >= text.size() || text[pos] != ':') return false;
      pos++;
      Value member;
      if (!value(member, depth + 1)) return false;
      if (v.find(key)) return false;  // repeated key: not ours
      v.members.emplace_back(std::move(key), std::move(member));
      if (v.members.size() > 64) return false;
      skip();
      if (pos >= text.size()) return false;
      if (text[pos] == ',') {
        pos++;
        continue;
      }
      if (text[pos] == '}') {
        pos++;
        return true;
      }
      return false;
    }
  }
};

// ---- typed access
// ------------------------------------------------------------

bool asBool(const Value* v, bool& out) {
  if (!v || v->type != Value::Type::Bool) return false;
  out = v->b;
  return true;
}

bool asNumber(const Value* v, double lo, double hi, double& out) {
  if (!v || v->type != Value::Type::Number) return false;
  if (v->n < lo || v->n > hi) return false;
  out = v->n;
  return true;
}

bool validPromptId(const std::string& s) {
  if (s.empty() || s.size() > 48) return false;
  for (char c : s) {
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
      return false;
    }
  }
  return true;
}

bool readWindow(const Value& v, float screenW, float screenH,
                Meters::LayoutWindow& w) {
  if (v.type != Value::Type::Object) return false;
  const Value* stat = v.find("stat");
  const Value* segment = v.find("segment");
  if (!stat || stat->type != Value::Type::String ||
      !Meters::statByKey(stat->s, w.stat)) {
    return false;
  }
  if (!segment || segment->type != Value::Type::String ||
      (segment->s != "current" && segment->s != "overall")) {
    return false;
  }
  w.segment = segment->s == "overall" ? Meters::Segment::Overall
                                      : Meters::Segment::Current;
  double x = 0, y = 0, ww = 0, hh = 0;
  if (!asBool(v.find("collapsed"), w.collapsed) ||
      !asBool(v.find("locked"), w.locked) ||
      !asBool(v.find("docked"), w.docked) ||
      !asNumber(v.find("w"), 1.0, 100000.0, ww) ||
      !asNumber(v.find("h"), 0.0, 100000.0, hh)) {
    return false;
  }
  if (!w.docked && (!asNumber(v.find("x"), -100000.0, 100000.0, x) ||
                    !asNumber(v.find("y"), -100000.0, 100000.0, y))) {
    return false;
  }
  w.x = static_cast<float>(x);
  w.y = static_cast<float>(y);
  w.w = static_cast<float>(ww);
  w.h = static_cast<float>(hh);
  Meters::clampWindow(w, screenW, screenH);
  return true;
}

void writeString(std::ostringstream& out, const std::string& s) {
  out << '"';
  for (char c : s) {
    if (c == '"' || c == '\\') out << '\\';
    out << c;  // ids and names are [a-z0-9_]; nothing else is ever written
  }
  out << '"';
}

}  // namespace

bool Profile::operator==(const Profile& o) const {
  return toJson(*this) == toJson(o);
}

std::string toJson(const Profile& p) {
  std::ostringstream out;
  out << "{\n  \"version\": " << VERSION << ",\n";
  out << "  \"tutorialCompleted\": " << (p.tutorialCompleted ? "true" : "false")
      << ",\n";
  out << "  \"tutorialCompletedAt\": " << p.tutorialCompletedAt << ",\n";
  out << "  \"promptsSeen\": [";
  bool first = true;
  for (const std::string& id : p.promptsSeen) {
    out << (first ? "" : ", ");
    writeString(out, id);
    first = false;
  }
  out << "],\n  \"meterLayout\": [";
  const size_t n = std::min(p.meterLayout.size(), Meters::LAYOUT_MAX_WINDOWS);
  for (size_t i = 0; i < n; i++) {
    const Meters::LayoutWindow& w = p.meterLayout[i];
    out << (i ? ",\n    " : "\n    ") << "{\"stat\": \""
        << Meters::statKey(w.stat) << "\", \"segment\": \""
        << Meters::segmentKey(w.segment)
        << "\", \"collapsed\": " << (w.collapsed ? "true" : "false")
        << ", \"locked\": " << (w.locked ? "true" : "false")
        << ", \"docked\": " << (w.docked ? "true" : "false");
    // A docked window's place comes from the stack, so it is not saved.
    if (!w.docked)
      out << ", \"x\": " << std::lround(w.x) << ", \"y\": " << std::lround(w.y);
    out << ", \"w\": " << std::lround(w.w) << ", \"h\": " << std::lround(w.h)
        << "}";
  }
  out << (n ? "\n  " : "") << "]\n}\n";
  return out.str();
}

LoadResult fromJson(const std::string& text, float screenW, float screenH,
                    Profile& out) {
  out = Profile{};
  if (text.size() > MAX_BYTES) return LoadResult::Corrupt;
  Value root;
  if (!Reader(text).parseDocument(root) || root.type != Value::Type::Object) {
    return LoadResult::Corrupt;
  }
  double version = 0;
  if (!asNumber(root.find("version"), 1.0, 1e9, version) ||
      version != std::floor(version)) {
    return LoadResult::Corrupt;
  }
  // A newer game wrote this. We cannot know what it means, so we neither
  // use it nor overwrite it (Store::save).
  if (version > VERSION) return LoadResult::TooNew;

  Profile p;
  if (!asBool(root.find("tutorialCompleted"), p.tutorialCompleted)) {
    return LoadResult::Corrupt;
  }
  double at = 0;
  if (!asNumber(root.find("tutorialCompletedAt"), 0.0, 1e13, at)) {
    return LoadResult::Corrupt;
  }
  p.tutorialCompletedAt = static_cast<int64_t>(at);

  const Value* seen = root.find("promptsSeen");
  if (!seen || seen->type != Value::Type::Array ||
      seen->items.size() > MAX_PROMPT_IDS) {
    return LoadResult::Corrupt;
  }
  for (const Value& id : seen->items) {
    if (id.type != Value::Type::String || !validPromptId(id.s)) {
      return LoadResult::Corrupt;
    }
    p.promptsSeen.insert(id.s);
  }

  const Value* layout = root.find("meterLayout");
  if (!layout || layout->type != Value::Type::Array ||
      layout->items.size() > Meters::LAYOUT_MAX_WINDOWS) {
    return LoadResult::Corrupt;
  }
  for (const Value& wv : layout->items) {
    Meters::LayoutWindow w;
    if (!readWindow(wv, screenW, screenH, w)) return LoadResult::Corrupt;
    p.meterLayout.push_back(w);
  }

  out = std::move(p);
  return LoadResult::Ok;
}

LoadResult loadFile(const std::string& path, float screenW, float screenH,
                    Profile& out) {
  out = Profile{};
  if (path.empty()) return LoadResult::Missing;
  std::error_code ec;
  if (!std::filesystem::exists(path, ec)) return LoadResult::Missing;
  const auto size = std::filesystem::file_size(path, ec);
  if (ec || size > MAX_BYTES) return LoadResult::Corrupt;
  std::ifstream in(path, std::ios::binary);
  if (!in) return LoadResult::Corrupt;
  std::stringstream ss;
  ss << in.rdbuf();
  return fromJson(ss.str(), screenW, screenH, out);
}

bool saveFile(const std::string& path, const Profile& p) {
  if (path.empty()) return false;
  std::error_code ec;
  const std::filesystem::path target(path);
  if (target.has_parent_path()) {
    std::filesystem::create_directories(target.parent_path(), ec);
  }
  const std::string tmp = path + ".tmp";
  {
    std::ofstream out(tmp, std::ios::trunc | std::ios::binary);
    if (!out) return false;
    out << toJson(p);
    out.flush();
    if (!out) {
      out.close();
      std::filesystem::remove(tmp, ec);
      return false;
    }
  }
  std::filesystem::rename(tmp, target, ec);
  if (ec) {
    std::filesystem::remove(tmp, ec);
    return false;
  }
#ifdef __EMSCRIPTEN__
  // The mount lives in memory; push it to IndexedDB so a reload finds it.
  // (Untested: see the PR.)
  EM_ASM({
    if (typeof FS != = 'undefined' && FS.syncfs) {
      FS.syncfs(
          false, function(err) {
            if (err) console.error('profile sync failed', err);
          });
    }
  });
#endif
  return true;
}

std::string defaultPath(int couchSlot) {
  if (const char* forced = std::getenv("GAMBIT_PROFILE_FILE")) {
    if (*forced) return forced;
  }
  const std::string name =
      couchSlot >= 0 ? "profile_slot" + std::to_string(couchSlot) + ".json"
                     : "profile.json";
#ifdef __EMSCRIPTEN__
  return "/persist/" + name;
#else
  // The per-user app-data folder, not the install folder: ~/Library/
  // Application Support/Gambit/AlienArena/, %APPDATA%\Gambit\AlienArena\,
  // ~/.local/share/Gambit/AlienArena/.
  std::string dir = ".";
  if (char* pref = SDL_GetPrefPath("Gambit", "AlienArena")) {
    dir = pref;
    SDL_free(pref);
  } else {
    Logger::error(
        "Profile: no per-user folder from SDL; using the working one");
  }
  if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += '/';
  return dir + name;
#endif
}

void Store::open(const std::string& path, float screenW, float screenH) {
  path_ = path;
  refuseWrites_ = false;
  result_ = loadFile(path, screenW, screenH, profile_);
  switch (result_) {
    case LoadResult::Ok:
      Logger::info("Profile: loaded " + path);
      break;
    case LoadResult::Missing:
      Logger::info("Profile: none at '" + path + "'; a fresh player");
      break;
    case LoadResult::Corrupt: {
      // Keep what was there for a human, then start fresh.
      std::error_code ec;
      std::filesystem::rename(path, path + ".bad", ec);
      Logger::error("Profile: " + path + " is damaged; starting fresh" +
                    (ec ? "" : " (kept as .bad)"));
      break;
    }
    case LoadResult::TooNew:
      refuseWrites_ = true;
      Logger::error("Profile: " + path +
                    " was written by a newer game; starting fresh and not "
                    "overwriting it");
      break;
  }
  written_ = profile_;
}

bool Store::save() {
  if (path_.empty()) return true;
  if (refuseWrites_) return false;
  if (profile_ == written_) return true;
  if (!saveFile(path_, profile_)) {
    Logger::error("Profile: could not save " + path_);
    written_ = profile_;  // do not retry every frame
    return false;
  }
  written_ = profile_;
  return true;
}

void Store::markTutorialCompleted(int64_t nowUnix) {
  if (profile_.tutorialCompleted) return;
  profile_.tutorialCompleted = true;
  profile_.tutorialCompletedAt = nowUnix;
  save();
}

void Store::clearTutorialCompleted() {
  profile_.tutorialCompleted = false;
  profile_.tutorialCompletedAt = 0;
  save();
}

void Store::reset() {
  profile_ = Profile{};
  refuseWrites_ = false;  // asked for by name, so even a newer file goes
  written_ = profile_;
  if (!path_.empty() && !saveFile(path_, profile_)) {
    Logger::error("Profile: could not reset " + path_);
  }
}

Store& store() {
  static Store s;
  return s;
}

}  // namespace PlayerProfile
