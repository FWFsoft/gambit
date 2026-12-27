#include "MeterLayout.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace Meters {

namespace {

constexpr const char* STAT_KEYS[] = {"damage", "dps",    "healing",   "hps",
                                     "taken",  "threat", "interrupts"};
static_assert(sizeof(STAT_KEYS) / sizeof(STAT_KEYS[0]) == STAT_COUNT,
              "name every meter stat in STAT_KEYS");

constexpr float HUGE_NUMBER = 100000.0f;

bool parseBool(const std::string& v, bool& out) {
  if (v == "0")
    out = false;
  else if (v == "1")
    out = true;
  else
    return false;
  return true;
}

bool parseNumber(const std::string& v, float& out) {
  if (v.empty() || v.size() > 16) return false;
  char* end = nullptr;
  const double d = std::strtod(v.c_str(), &end);
  if (end != v.c_str() + v.size()) return false;
  if (!std::isfinite(d) || std::fabs(d) > HUGE_NUMBER) return false;
  out = static_cast<float>(d);
  return true;
}

std::string trimmed(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) a++;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
  return s.substr(a, b - a);
}

bool fail(std::string& error, const std::string& why) {
  error = why;
  return false;
}

}  // namespace

const char* statKey(Stat s) {
  const int i = static_cast<int>(s);
  return (i >= 0 && i < STAT_COUNT) ? STAT_KEYS[i] : "damage";
}

const char* segmentKey(Segment s) {
  return s == Segment::Overall ? "overall" : "current";
}

bool statByKey(const std::string& key, Stat& out) {
  for (int i = 0; i < STAT_COUNT; i++) {
    if (key == STAT_KEYS[i]) {
      out = static_cast<Stat>(i);
      return true;
    }
  }
  return false;
}

void clampWindow(LayoutWindow& w, float screenW, float screenH) {
  // A docked window is always locked (the stack places it).
  if (w.docked) w.locked = true;
  // Back into what the window code allows, and on screen: its header (the
  // only way to move it again) stays within the game's screen.
  w.w = std::clamp(w.w, LAYOUT_MIN_W, std::min(LAYOUT_MAX_W, screenW));
  if (w.h > 0.0f) w.h = std::clamp(w.h, LAYOUT_HEADER_H + 20.0f, LAYOUT_MAX_H);
  if (!w.docked) {
    w.x = std::clamp(w.x, 0.0f, std::max(0.0f, screenW - w.w));
    w.y = std::clamp(w.y, 0.0f, std::max(0.0f, screenH - LAYOUT_HEADER_H));
  } else {
    w.x = w.y = 0.0f;
  }
}

std::string serializeLayout(const std::vector<LayoutWindow>& windows) {
  std::ostringstream out;
  out << "# Blue Zone meter layout\nversion " << LAYOUT_VERSION << "\n";
  const size_t n = std::min(windows.size(), LAYOUT_MAX_WINDOWS);
  for (size_t i = 0; i < n; i++) {
    const LayoutWindow& w = windows[i];
    out << "window stat=" << statKey(w.stat)
        << " segment=" << segmentKey(w.segment)
        << " collapsed=" << (w.collapsed ? 1 : 0)
        << " locked=" << (w.locked ? 1 : 0) << " docked=" << (w.docked ? 1 : 0);
    // A docked window's place comes from the stack, so it is not saved (and
    // does not make a save of its own when the crew's size moves it).
    if (!w.docked)
      out << " x=" << std::lround(w.x) << " y=" << std::lround(w.y);
    out << " w=" << std::lround(w.w) << " h=" << std::lround(w.h) << "\n";
  }
  return out.str();
}

bool parseLayout(const std::string& text, float screenW, float screenH,
                 std::vector<LayoutWindow>& out, std::string& error) {
  out.clear();
  if (text.size() > LAYOUT_MAX_BYTES) return fail(error, "file too big");
  std::vector<LayoutWindow> windows;
  bool sawVersion = false;
  std::istringstream lines(text);
  std::string raw;
  while (std::getline(lines, raw)) {
    const std::string line = trimmed(raw);
    if (line.empty() || line[0] == '#') continue;
    std::istringstream words(line);
    std::string head;
    words >> head;
    if (head == "version") {
      std::string v, extra;
      if (sawVersion || !(words >> v) || (words >> extra)) {
        return fail(error, "bad version line");
      }
      if (v != std::to_string(LAYOUT_VERSION)) {
        return fail(error, "version " + v.substr(0, 12) +
                               " is not one this game reads");
      }
      sawVersion = true;
      continue;
    }
    if (head != "window" || !sawVersion) return fail(error, "unexpected line");
    if (windows.size() >= LAYOUT_MAX_WINDOWS)
      return fail(error, "too many windows");

    LayoutWindow w;
    std::unordered_map<std::string, std::string> kv;
    std::string pair;
    while (words >> pair) {
      const size_t eq = pair.find('=');
      if (eq == std::string::npos || eq == 0 || eq + 1 >= pair.size()) {
        return fail(error, "bad field");
      }
      if (!kv.emplace(pair.substr(0, eq), pair.substr(eq + 1)).second) {
        return fail(error, "repeated field");
      }
    }
    for (const auto& [key, v] : kv) {
      bool ok = true;
      if (key == "stat") {
        ok = false;
        for (int i = 0; i < STAT_COUNT; i++) {
          if (v == STAT_KEYS[i]) {
            w.stat = static_cast<Stat>(i);
            ok = true;
          }
        }
      } else if (key == "segment") {
        ok = v == "current" || v == "overall";
        w.segment = v == "overall" ? Segment::Overall : Segment::Current;
      } else if (key == "collapsed") {
        ok = parseBool(v, w.collapsed);
      } else if (key == "locked") {
        ok = parseBool(v, w.locked);
      } else if (key == "docked") {
        ok = parseBool(v, w.docked);
      } else if (key == "x") {
        ok = parseNumber(v, w.x);
      } else if (key == "y") {
        ok = parseNumber(v, w.y);
      } else if (key == "w") {
        ok = parseNumber(v, w.w) && w.w > 0.0f;
      } else if (key == "h") {
        ok = parseNumber(v, w.h) && w.h >= 0.0f;
      } else {
        ok = false;
      }
      if (!ok) return fail(error, "bad value for " + key.substr(0, 12));
    }
    if (!kv.count("stat") || !kv.count("segment") || !kv.count("w") ||
        !kv.count("h") || (!w.docked && (!kv.count("x") || !kv.count("y")))) {
      return fail(error, "missing field");
    }
    clampWindow(w, screenW, screenH);
    windows.push_back(w);
  }
  if (!sawVersion) return fail(error, "no version line");
  // The last window cannot be closed in the game, so a layout with none was
  // not made by it.
  if (windows.empty()) return fail(error, "no windows");
  out = std::move(windows);
  return true;
}

bool loadLayout(const std::string& path, float screenW, float screenH,
                std::vector<LayoutWindow>& out, std::string& error) {
  out.clear();
  std::error_code ec;
  if (!std::filesystem::exists(path, ec)) return fail(error, "no file");
  const auto size = std::filesystem::file_size(path, ec);
  if (ec) return fail(error, "unreadable");
  if (size > LAYOUT_MAX_BYTES) return fail(error, "file too big");
  std::ifstream in(path, std::ios::binary);
  if (!in) return fail(error, "unreadable");
  std::stringstream ss;
  ss << in.rdbuf();
  return parseLayout(ss.str(), screenW, screenH, out, error);
}

bool saveLayout(const std::string& path,
                const std::vector<LayoutWindow>& windows) {
  if (path.empty()) return false;
  std::error_code ec;
  const std::filesystem::path p(path);
  if (p.has_parent_path())
    std::filesystem::create_directories(p.parent_path(), ec);
  const std::string tmp = path + ".tmp";
  {
    std::ofstream out(tmp, std::ios::trunc | std::ios::binary);
    if (!out) return false;
    out << serializeLayout(windows);
    out.flush();
    if (!out) {
      out.close();
      std::filesystem::remove(tmp, ec);
      return false;
    }
  }
  std::filesystem::rename(tmp, p, ec);
  if (ec) {
    std::filesystem::remove(tmp, ec);
    return false;
  }
  return true;
}

std::string layoutFilePath(int couchSlot) {
  const char* home = std::getenv("HOME");
  const std::string dir = std::string(home ? home : ".") + "/.gambit";
  const std::string slot =
      couchSlot >= 0 ? "_slot" + std::to_string(couchSlot) : "";
  return dir + "/meter_layout" + slot;
}

}  // namespace Meters
