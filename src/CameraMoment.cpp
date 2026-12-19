#include "CameraMoment.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "Camera.h"
#include "EventBus.h"
#include "Logger.h"
#include "NetworkProtocol.h"

namespace CameraMoments {

namespace {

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

bool validName(const std::string& s) {
  if (s.empty()) return false;
  for (char c : s) {
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
      return false;
    }
  }
  return true;
}

// A finite number in [lo, hi]; blank gives `blankValue` if allowBlank.
bool number(const std::string& text, float lo, float hi, bool allowBlank,
            float blankValue, float& out) {
  if (text.empty()) {
    if (!allowBlank) return false;
    out = blankValue;
    return true;
  }
  char* end = nullptr;
  const float v = std::strtof(text.c_str(), &end);
  if (end == text.c_str() || *end != '\0' || !std::isfinite(v)) return false;
  if (v < lo || v > hi) return false;
  out = v;
  return true;
}

constexpr float MAP_LIMIT = 100000.0f;  // sane world coordinates

struct Fail {
  std::string source;
  int line;
  std::string* error;
  bool operator()(const std::string& why) const {
    *error = source + " line " + std::to_string(line) + ": " + why;
    return false;
  }
};

}  // namespace

float Moment::duration() const {
  float d = 0.0f;
  for (const Point& p : points) d += p.travel + p.hold;
  return d;
}

int Table::indexOf(const std::string& name) const {
  for (size_t i = 0; i < moments.size(); i++) {
    if (moments[i].name == name) return static_cast<int>(i) + 1;
  }
  return 0;
}

const Moment* Table::byIndex(int index) const {
  if (index < 1 || index > static_cast<int>(moments.size())) return nullptr;
  return &moments[index - 1];
}

bool parse(const std::string& text, const std::string& source, Table& out,
           std::string& error) {
  out.moments.clear();
  std::stringstream lines(text);
  std::string raw;
  int lineNo = 0;
  std::vector<bool> sawBars;
  while (std::getline(lines, raw)) {
    lineNo++;
    const std::string line = trim(raw);
    if (line.empty() || line[0] == '#') continue;
    if (line.rfind("moment,", 0) == 0) continue;  // the header row
    Fail fail{source, lineNo, &error};

    const std::vector<std::string> f = splitCsv(line);
    if (f.size() != 9) {
      return fail("expected 9 columns (moment,target,ref,x,y,zoom,travel,"
                  "hold,ease), found " +
                  std::to_string(f.size()));
    }
    const std::string& name = f[0];
    if (!validName(name)) {
      return fail("moment name '" + name +
                  "' must be lowercase letters, digits and underscores");
    }
    // Rows of one moment sit together.
    if (out.moments.empty() || out.moments.back().name != name) {
      if (out.indexOf(name) != 0) {
        return fail("moment '" + name + "' reappears after another moment; "
                    "keep its rows together");
      }
      if (static_cast<int>(out.moments.size()) >= MAX_MOMENTS) {
        return fail("more than " + std::to_string(MAX_MOMENTS) + " moments");
      }
      Moment m;
      m.name = name;
      out.moments.push_back(m);
      sawBars.push_back(false);
    }
    Moment& m = out.moments.back();

    float travel = 0.0f, hold = 0.0f;
    if (!number(f[6], 0.0f, MAX_MOMENT_SECONDS, true, 0.0f, travel)) {
      return fail("travel '" + f[6] + "' must be seconds from 0 to " +
                  std::to_string(static_cast<int>(MAX_MOMENT_SECONDS)));
    }
    if (!number(f[7], 0.0f, MAX_MOMENT_SECONDS, true, 0.0f, hold)) {
      return fail("hold '" + f[7] + "' must be seconds from 0 to " +
                  std::to_string(static_cast<int>(MAX_MOMENT_SECONDS)));
    }

    if (f[1] == "bars") {
      if (sawBars.back()) {
        return fail("moment '" + name + "' has two bars rows");
      }
      sawBars.back() = true;
      m.barsIn = travel;
      m.barsOut = hold;
      continue;
    }

    if (f[1] == "cue") {
      if (f[2].empty() || !validName(f[2])) {
        return fail("a cue needs its name in the ref column (lowercase "
                    "letters, digits and underscores)");
      }
      if (!f[3].empty() || !f[4].empty() || !f[5].empty() || hold != 0.0f) {
        return fail("a cue takes only a name and the second it lands on "
                    "(the travel column)");
      }
      for (const Cue& c : m.cues) {
        if (c.name == f[2]) {
          return fail("moment '" + name + "' has two cues named '" + f[2] +
                      "'");
        }
      }
      m.cues.push_back({f[2], travel});
      continue;
    }

    Point p;
    if (f[1] == "pos") p.target = Target::Pos;
    else if (f[1] == "marker") p.target = Target::Marker;
    else if (f[1] == "boss") p.target = Target::Boss;
    else if (f[1] == "hero") p.target = Target::Hero;
    else {
      return fail("unknown target '" + f[1] +
                  "' (use pos, marker, boss, hero, bars or cue)");
    }
    if (!m.points.empty() && m.points.back().target == Target::Hero) {
      return fail("a hero point must be the last point of its moment");
    }
    p.ref = f[2];
    if (p.target == Target::Marker && p.ref.empty()) {
      return fail("a marker point needs the marker's name in the ref column");
    }
    if (p.target != Target::Marker && !p.ref.empty()) {
      return fail("only a marker point takes a ref ('" + p.ref + "')");
    }
    const bool needsXY = p.target == Target::Pos;
    if (!number(f[3], -MAP_LIMIT, MAP_LIMIT, !needsXY, 0.0f, p.x)) {
      return fail("x '" + f[3] + "' must be a number" +
                  std::string(needsXY ? " (a pos point needs x and y)" : ""));
    }
    if (!number(f[4], -MAP_LIMIT, MAP_LIMIT, !needsXY, 0.0f, p.y)) {
      return fail("y '" + f[4] + "' must be a number" +
                  std::string(needsXY ? " (a pos point needs x and y)" : ""));
    }
    if (!number(f[5], 0.25f, 4.0f, true, 0.0f, p.zoom)) {
      return fail("zoom '" + f[5] + "' must be from 0.25 to 4, or blank");
    }
    p.travel = travel;
    p.hold = hold;
    if (f[8].empty() || f[8] == "smooth") p.ease = Ease::Smooth;
    else if (f[8] == "linear") p.ease = Ease::Linear;
    else if (f[8] == "in") p.ease = Ease::In;
    else if (f[8] == "out") p.ease = Ease::Out;
    else {
      return fail("unknown ease '" + f[8] +
                  "' (use linear, in, out or smooth)");
    }
    m.points.push_back(p);
  }

  if (out.moments.empty()) {
    error = source + ": no moments";
    return false;
  }
  for (const Moment& m : out.moments) {
    if (m.points.size() < 2) {
      error = source + ": moment '" + m.name +
              "' needs at least one shot and a hero point to return to";
      return false;
    }
    if (m.points.back().target != Target::Hero) {
      error = source + ": moment '" + m.name +
              "' must end with a hero point (the camera's way back)";
      return false;
    }
    if (m.duration() < 0.5f || m.duration() > MAX_MOMENT_SECONDS) {
      error = source + ": moment '" + m.name + "' lasts " +
              std::to_string(m.duration()) + " s; it must be 0.5 to " +
              std::to_string(static_cast<int>(MAX_MOMENT_SECONDS)) + " s";
      return false;
    }
    for (const Cue& c : m.cues) {
      if (c.at >= m.duration()) {
        error = source + ": moment '" + m.name + "' cue '" + c.name +
                "' lands after the moment is over";
        return false;
      }
    }
    if (m.barsIn + m.barsOut > m.duration()) {
      error = source + ": moment '" + m.name +
              "' bars take longer than the moment";
      return false;
    }
  }
  return true;
}

bool loadFile(const std::string& path, Table& out, std::string& error) {
  std::ifstream in(path);
  if (!in) {
    error = path + ": cannot open the camera moments file";
    return false;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  return parse(ss.str(), path, out, error);
}

bool checkMarkers(const Moment& m, const MarkerLookup& lookup,
                  std::string& error) {
  for (const Point& p : m.points) {
    if (p.target != Target::Marker) continue;
    float x, y;
    if (!lookup || !lookup(p.ref, x, y)) {
      error = "camera moment '" + m.name + "' looks at marker '" + p.ref +
              "', which is not an object on this map";
      return false;
    }
  }
  return true;
}

bool checkMarkers(const Table& t, const MarkerLookup& lookup,
                  std::string& error) {
  for (const Moment& m : t.moments) {
    if (!checkMarkers(m, lookup, error)) return false;
  }
  return true;
}

namespace {
Table& globalTable() {
  static Table t;
  return t;
}
}  // namespace

const Table& table() { return globalTable(); }
void setTableForTests(const Table& t) { globalTable() = t; }

void loadGlobalOrDie(const std::string& path, const MarkerLookup& markers) {
  Table t;
  std::string error;
  if (!loadFile(path, t, error)) {
    Logger::error("Camera moments: " + error);
    std::exit(EXIT_FAILURE);
  }
  for (Moment& m : t.moments) {
    m.onThisMap = !markers || checkMarkers(m, markers, error);
    if (!m.onThisMap) Logger::info("Camera moments: not used here: " + error);
  }
  globalTable() = t;
  Logger::info("Camera moments: " + std::to_string(t.moments.size()) +
               " loaded from " + path);
}

float ease(Ease e, float u) {
  u = std::clamp(u, 0.0f, 1.0f);
  switch (e) {
    case Ease::Linear:
      return u;
    case Ease::In:
      return u * u * u;
    case Ease::Out: {
      const float v = 1.0f - u;
      return 1.0f - v * v * v;
    }
    case Ease::Smooth:
      return u * u * (3.0f - 2.0f * u);
  }
  return u;
}

Shot sample(const Moment& moment, float t, const Shot& start,
            const Resolver& resolver) {
  const float total = moment.duration();
  t = std::clamp(t, 0.0f, total);

  // Where each point is looking right now, given where the last one was
  // (a thing that cannot be found leaves the camera where it was).
  auto aim = [&](const Point& p, const Shot& from) {
    Shot s = from;
    s.zoom = p.zoom > 0.0f ? p.zoom : start.zoom;
    float x = 0.0f, y = 0.0f;
    bool found = false;
    switch (p.target) {
      case Target::Pos:
        s.x = p.x;
        s.y = p.y;
        return s;
      case Target::Marker:
        found = resolver.marker && resolver.marker(p.ref, x, y);
        break;
      case Target::Boss:
        found = resolver.boss && resolver.boss(x, y);
        break;
      case Target::Hero:
        found = resolver.hero && resolver.hero(x, y);
        break;
    }
    if (found) {
      s.x = x + p.x;
      s.y = y + p.y;
    }
    return s;
  };

  Shot prev = start;
  Shot pose = start;
  float at = 0.0f;
  bool placed = false;
  for (const Point& p : moment.points) {
    const Shot goal = aim(p, prev);
    if (t < at + p.travel) {
      const float k = ease(p.ease, (t - at) / p.travel);
      pose.x = prev.x + (goal.x - prev.x) * k;
      pose.y = prev.y + (goal.y - prev.y) * k;
      pose.zoom = prev.zoom + (goal.zoom - prev.zoom) * k;
      placed = true;
      break;
    }
    at += p.travel;
    if (t < at + p.hold) {
      pose = goal;
      placed = true;
      break;
    }
    at += p.hold;
    prev = goal;
  }
  if (!placed) pose = prev;

  // Letterbox bars: close in over barsIn, open over barsOut at the end.
  float bars = 1.0f;
  if (moment.barsIn > 0.0f) bars = std::min(bars, t / moment.barsIn);
  if (moment.barsOut > 0.0f) {
    bars = std::min(bars, (total - t) / moment.barsOut);
  }
  bars = std::clamp(bars, 0.0f, 1.0f);
  pose.bars = bars * bars * (3.0f - 2.0f * bars);
  return pose;
}

// ---- Playback ----------------------------------------------------------------

bool Playback::start(const Table& t, int index) {
  const Moment* m = t.byIndex(index);
  if (!m) return false;
  runningIndex = index;
  time = 0.0f;
  length = m->duration();
  ended = false;
  return true;
}

void Playback::stop() {
  if (runningIndex == 0) return;
  runningIndex = 0;
  time = 0.0f;
  ended = true;
}

bool Playback::tick(float dtSeconds) {
  assert(dtSeconds >= 0.0f);
  if (runningIndex == 0) return false;
  time += dtSeconds;
  if (time >= length) {
    stop();
    return false;
  }
  return true;
}

// ---- Viewer ------------------------------------------------------------------

Viewer* Viewer::installed = nullptr;

bool Viewer::hudHidden() { return installed && installed->holding(); }
bool Viewer::inputHeld() { return installed && installed->holdingInput(); }

Viewer::Viewer(const Table* t) : table(t) {}

void Viewer::onPacket(int index, float serverElapsed) {
  sinceServer = 0.0f;
  if (index == 0) {
    finish();
    return;
  }
  const Moment* m = table ? table->byIndex(index) : nullptr;
  if (!m) {
    // A moment this client does not know (a different build): the server
    // holds this player's hero anyway, so hold input here too and show the
    // bars, so the freeze is explained. The camera is left alone.
    if (current) finish();
    unknownMoment = true;
    return;
  }
  unknownMoment = false;
  if (current != m) {
    current = m;
    time = serverElapsed;
    haveStart = false;
  } else {
    // Follow the server's clock: small differences are smoothed, a large one
    // (a hitch, a late join) is a jump.
    const float drift = serverElapsed - time;
    time += std::fabs(drift) > 0.25f ? drift : drift * 0.25f;
  }
}

void Viewer::advance(float dtSeconds) {
  if (unknownMoment) {
    sinceServer += dtSeconds;
    if (sinceServer > SILENCE_LIMIT) finish();
    return;
  }
  if (!current) return;
  time += dtSeconds;
  sinceServer += dtSeconds;
  if (sinceServer > SILENCE_LIMIT || time >= current->duration() + 0.25f) {
    finish();
  }
}

float Viewer::cueAge(const char* name) const {
  if (!current) return -1.0f;
  for (const Cue& c : current->cues) {
    if (c.name == name) return time >= c.at ? time - c.at : -1.0f;
  }
  return -1.0f;
}

void Viewer::finish() {
  if (!current && !unknownMoment) return;
  current = nullptr;
  unknownMoment = false;
  haveStart = false;
  // What was down when the moment ended stays dead until it is let go.
  latchedButtons = lastHeldButtons;
  latchedPointer = lastHeldPointer;
}

void Viewer::apply(Camera& camera, const Resolver& resolver) {
  if (!current) {
    camera.endScript();
    lastBars = unknownMoment ? 1.0f : 0.0f;
    return;
  }
  if (!camera.scripted) {
    // Where the view began: on the hero while following, else where it is.
    start.x = camera.x;
    start.y = camera.y;
    start.zoom = camera.zoom;
    float hx, hy;
    if (camera.isFollowing() && resolver.hero && resolver.hero(hx, hy)) {
      start.x = hx;
      start.y = hy;
    }
    camera.beginScript();
    haveStart = true;
  } else if (!haveStart) {
    start.x = camera.x;
    start.y = camera.y;
    start.zoom = camera.zoomBeforeScript;
    haveStart = true;
  }
  const Shot shot = sample(*current, time, start, resolver);
  camera.setScriptPose(shot.x, shot.y, shot.zoom);
  lastBars = shot.bars;
}

void Viewer::filterInput(LocalInputEvent& input) {
  const bool pointerNow = input.lmbHeld || input.order != 0;
  if (current || unknownMoment) {
    lastHeldButtons = input.buttons;
    lastHeldPointer = pointerNow;
    input.moveLeft = input.moveRight = input.moveUp = input.moveDown = false;
    input.buttons = 0;
    input.order = 0;
    input.lmbHeld = false;
    input.attackMoveArmed = false;
    wasActive = true;
    return;
  }
  wasActive = false;
  // After the moment: a button that was down at its end stays dead until it
  // is let go; a new press works at once.
  latchedButtons &= input.buttons;
  input.buttons &= static_cast<uint8_t>(~latchedButtons);
  if (latchedPointer) {
    if (pointerNow) {
      input.lmbHeld = false;
      input.order = 0;
    } else {
      latchedPointer = false;
    }
  }
  lastHeldButtons = 0;
  lastHeldPointer = false;
}

}  // namespace CameraMoments
