#include "Text.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <unordered_map>

#include "Logger.h"

#ifndef GAMBIT_SOURCE_DIR
#define GAMBIT_SOURCE_DIR "."
#endif

namespace Text {

namespace {

struct IdInfo {
  const char* key;
  const char* args;
};

const IdInfo ID_INFO[] = {
#define TEXT_KEY(id, key, args) {key, args},
#include "TextKeys.def"
#undef TEXT_KEY
};
static_assert(sizeof(ID_INFO) / sizeof(ID_INFO[0]) ==
                  static_cast<size_t>(Id::Count),
              "one IdInfo per Text::Id");

struct Table {
  std::unordered_map<std::string, std::string> values;
  // Lookups by Id, resolved once after loading.
  std::vector<const std::string*> byId;
  std::string locale;
  bool loaded = false;
};

Table& table() {
  static Table t;
  return t;
}

std::mutex& loadMutex() {
  static std::mutex m;
  return m;
}

bool validKeyChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
         c == '.';
}

std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t\r");
  return s.substr(a, b - a + 1);
}

bool readFile(const std::string& path, std::string& out) {
  std::ifstream file(path, std::ios::binary);
  if (!file.is_open()) return false;
  std::stringstream buffer;
  buffer << file.rdbuf();
  out = buffer.str();
  return true;
}

// assets/text/<locale>.txt from the working directory, or from the source
// tree (tests run from the build directory).
bool readLocaleFile(const std::string& locale, std::string& out,
                    std::string& path) {
  for (const std::string& dir :
       {std::string("assets/text/"),
        std::string(GAMBIT_SOURCE_DIR) + "/assets/text/"}) {
    path = dir + locale + ".txt";
    if (readFile(path, out)) return true;
  }
  return false;
}

bool loadInto(Table& t, const std::string& locale, bool required) {
  std::string contents, path, error;
  if (!readLocaleFile(locale, contents, path)) {
    Logger::error("Text: cannot read assets/text/" + locale + ".txt");
    return !required;
  }
  std::vector<std::pair<std::string, std::string>> entries;
  if (!parse(contents, entries, error)) {
    Logger::error("Text: " + path + ": " + error);
    assert(false && "malformed text file");
    return false;
  }
  for (auto& [key, value] : entries) {
    if (!required && t.values.find(key) == t.values.end()) {
      // A translation of a key English does not have: a stale file.
      Logger::error("Text: " + path + " has unknown key " + key);
      continue;
    }
    t.values[key] = value;
  }
  Logger::info("Text: loaded " + std::to_string(entries.size()) +
               " strings from " + path);
  return true;
}

bool loadLocked(Table& t, const std::string& locale) {
  t.values.clear();
  if (!loadInto(t, "en", true)) return false;
  if (locale != "en") loadInto(t, locale, false);
  t.byId.assign(static_cast<size_t>(Id::Count), nullptr);
  for (size_t i = 0; i < t.byId.size(); i++) {
    auto it = t.values.find(ID_INFO[i].key);
    if (it != t.values.end()) t.byId[i] = &it->second;
  }
  t.locale = locale;
  t.loaded = true;
  return true;
}

Table& ready() {
  Table& t = table();
  if (!t.loaded) {
    std::lock_guard<std::mutex> lock(loadMutex());
    if (!t.loaded) {
      bool ok = loadLocked(t, "en");
      assert(ok && "assets/text/en.txt is missing");
      (void)ok;
    }
  }
  return t;
}

// Shown in place of a missing key when asserts are off.
const std::string& missing(const std::string& key) {
  static std::mutex m;
  static std::unordered_map<std::string, std::string> shown;
  std::lock_guard<std::mutex> lock(m);
  return shown.emplace(key, key).first->second;
}

std::string fill(const std::string& key, const std::string& text,
                 std::initializer_list<Arg> args) {
  std::string out;
  out.reserve(text.size() + 16);
  std::vector<bool> used(args.size(), false);
  for (size_t i = 0; i < text.size(); i++) {
    char c = text[i];
    if (c != '{') {
      out += c;
      continue;
    }
    size_t close = text.find('}', i);
    assert(close != std::string::npos && "unclosed {placeholder}");
    if (close == std::string::npos) {
      out += text.substr(i);
      break;
    }
    std::string name = text.substr(i + 1, close - i - 1);
    bool found = false;
    size_t index = 0;
    for (const Arg& arg : args) {
      if (name == arg.name) {
        out += arg.value;
        used[index] = true;
        found = true;
        break;
      }
      index++;
    }
    if (!found) {
      Logger::error("Text: " + key + " has {" + name + "} but no value for it");
      assert(false && "placeholder without a value");
      out += "{" + name + "}";
    }
    i = close;
  }
  size_t index = 0;
  for (const Arg& arg : args) {
    if (!used[index++]) {
      Logger::error("Text: " + key + " was given " + arg.name +
                    " but has no {" + arg.name + "}");
      assert(false && "value without a placeholder");
    }
  }
  return out;
}

}  // namespace

Arg::Arg(const char* n, double v) : name(n) {
  char buffer[32];
  std::snprintf(buffer, sizeof buffer, "%g", v);
  value = buffer;
}

std::string num(double v, int decimals) {
  assert(decimals >= 0 && decimals <= 6);
  char buffer[48];
  std::snprintf(buffer, sizeof buffer, "%.*f", decimals, v);
  return buffer;
}

const char* keyOf(Id id) {
  assert(id < Id::Count);
  return ID_INFO[static_cast<size_t>(id)].key;
}

const char* argsOf(Id id) {
  assert(id < Id::Count);
  return ID_INFO[static_cast<size_t>(id)].args;
}

bool setLocale(const std::string& locale) {
  std::lock_guard<std::mutex> lock(loadMutex());
  Table& t = table();
  // Strings handed out keep pointing into the table: pick the language
  // before the first lookup.
  if (t.loaded) {
    if (t.locale == locale) return true;
    Logger::error("Text: language " + locale +
                  " applies after a restart (text already in use)");
    return true;
  }
  return loadLocked(t, locale);
}

const std::string& locale() { return ready().locale; }

const std::string& get(Id id) {
  Table& t = ready();
  const std::string* s = t.byId[static_cast<size_t>(id)];
  if (!s) {
    Logger::error(std::string("Text: missing key ") + keyOf(id));
    assert(false && "text key missing from assets/text/en.txt");
    return missing(keyOf(id));
  }
  assert(placeholders(*s).empty() && "use Text::fmt for text with {values}");
  return *s;
}

const char* cstr(Id id) { return get(id).c_str(); }

const std::string& get(const std::string& key) {
  Table& t = ready();
  auto it = t.values.find(key);
  if (it == t.values.end()) {
    Logger::error("Text: missing key " + key);
    assert(false && "text key missing from assets/text/en.txt");
    return missing(key);
  }
  assert(placeholders(it->second).empty() &&
         "use Text::fmt for text with {values}");
  return it->second;
}

const std::string& raw(const std::string& key) {
  Table& t = ready();
  auto it = t.values.find(key);
  if (it == t.values.end()) {
    Logger::error("Text: missing key " + key);
    assert(false && "text key missing from assets/text/en.txt");
    return missing(key);
  }
  return it->second;
}

const char* cstr(const std::string& key) { return get(key).c_str(); }

std::string fmt(Id id, std::initializer_list<Arg> args) {
  Table& t = ready();
  const std::string* s = t.byId[static_cast<size_t>(id)];
  if (!s) {
    Logger::error(std::string("Text: missing key ") + keyOf(id));
    assert(false && "text key missing from assets/text/en.txt");
    return keyOf(id);
  }
  return fill(keyOf(id), *s, args);
}

std::string fmt(const std::string& key, std::initializer_list<Arg> args) {
  Table& t = ready();
  auto it = t.values.find(key);
  if (it == t.values.end()) {
    Logger::error("Text: missing key " + key);
    assert(false && "text key missing from assets/text/en.txt");
    return key;
  }
  return fill(key, it->second, args);
}

bool has(const std::string& key) {
  Table& t = ready();
  return t.values.find(key) != t.values.end();
}

std::vector<std::string> keys() {
  Table& t = ready();
  std::vector<std::string> out;
  out.reserve(t.values.size());
  for (const auto& [key, value] : t.values) out.push_back(key);
  std::sort(out.begin(), out.end());
  return out;
}

std::vector<std::string> placeholders(const std::string& text) {
  std::vector<std::string> out;
  size_t i = 0;
  while ((i = text.find('{', i)) != std::string::npos) {
    size_t close = text.find('}', i);
    if (close == std::string::npos) break;
    out.push_back(text.substr(i + 1, close - i - 1));
    i = close + 1;
  }
  return out;
}

bool parse(const std::string& contents,
           std::vector<std::pair<std::string, std::string>>& out,
           std::string& error) {
  std::unordered_map<std::string, int> seen;
  std::istringstream in(contents);
  std::string line;
  int number = 0;
  while (std::getline(in, line)) {
    number++;
    std::string body = trim(line);
    if (body.empty() || body[0] == '#') continue;
    size_t eq = body.find('=');
    if (eq == std::string::npos) {
      error = "line " + std::to_string(number) + ": no '='";
      return false;
    }
    std::string key = trim(body.substr(0, eq));
    std::string raw = trim(body.substr(eq + 1));
    if (key.empty() ||
        !std::all_of(key.begin(), key.end(), validKeyChar)) {
      error = "line " + std::to_string(number) + ": bad key '" + key + "'";
      return false;
    }
    if (seen.count(key)) {
      error = "line " + std::to_string(number) + ": " + key +
              " repeats line " + std::to_string(seen[key]);
      return false;
    }
    seen[key] = number;
    // "Quoted" keeps edge spaces. \n is a line break, \" a quote, \\ a
    // backslash.
    if (raw.size() >= 2 && raw.front() == '"' && raw.back() == '"') {
      raw = raw.substr(1, raw.size() - 2);
    }
    std::string value;
    for (size_t i = 0; i < raw.size(); i++) {
      if (raw[i] == '\\' && i + 1 < raw.size()) {
        char next = raw[++i];
        value += next == 'n' ? '\n' : next;
      } else {
        value += raw[i];
      }
    }
    for (const std::string& name : placeholders(value)) {
      if (name.empty() ||
          !std::all_of(name.begin(), name.end(), [](char c) {
            // ':' is for {key:interact}, filled by Prompts::expand.
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                   c == '_' || c == ':';
          })) {
        error = "line " + std::to_string(number) + ": bad placeholder {" +
                name + "}";
        return false;
      }
    }
    out.emplace_back(key, value);
  }
  return true;
}

}  // namespace Text
