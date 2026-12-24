#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct Camera;
struct LocalInputEvent;

// Scripted camera moments: the game takes the camera for a few seconds, swings
// round to show a place or an enemy, then hands control back.
//
// A moment is data (assets/camera_moments.csv): a list of points, each with a
// place to look at, a zoom, a travel time to get there, a hold time to stay
// there and an easing. New moments need no code.
//
//   moment,target,ref,x,y,zoom,travel,hold,ease
//   sample,bars,,,,,0.5,0.5,
//   sample,pos,,400,-200,1.1,1.5,1.0,smooth
//   sample,hero,,,,,1.5,0,smooth
//
// target: pos     the map position (x, y)
//         marker  a named map object (ref), plus an offset (x, y)
//         boss    the boss, plus an offset (x, y); stays put if there is none
//         hero    the local player's hero, plus an offset: every moment ends
//                 on one, and the camera swings back to it
//         bars    not a point: travel / hold are the seconds the letterbox
//                 bars take to come in and to go out (default 0.4 each)
//         cue     not a point: a beat. ref names it, travel is the second of
//                 the moment it lands on (hold stays blank). The client
//                 reads it with Viewer::cueAge and does what the cue is for
//                 (the Altar Fiend's "roar": a sound, a ring of light, a
//                 light camera shake, his rearing pose)
// zoom:   world magnification; blank keeps the zoom the moment began with
// ease:   linear, in, out or smooth (default smooth)
//
// The server holds the clock (Playback). It broadcasts the moment's index and
// elapsed time every tick (CameraMomentPacket), and every client plays that
// moment from that time (Viewer), so every screen shows the same shot in
// step. While it runs the server does not advance the fight at all
// (ServerGameState::onUpdate), so enemies wait.
namespace CameraMoments {

enum class Ease : uint8_t { Linear, In, Out, Smooth };
enum class Target : uint8_t { Pos, Marker, Boss, Hero };

struct Point {
  Target target = Target::Pos;
  std::string ref;       // marker name
  float x = 0.0f, y = 0.0f;
  float zoom = 0.0f;     // 0: the zoom the moment began with
  float travel = 0.0f;   // seconds to get there
  float hold = 0.0f;     // seconds to stay
  Ease ease = Ease::Smooth;
};

// A named beat inside a moment, at a second of the moment's clock.
struct Cue {
  std::string name;
  float at = 0.0f;
};

struct Moment {
  std::string name;
  std::vector<Point> points;
  std::vector<Cue> cues;
  float barsIn = 0.4f;   // seconds the letterbox bars take to close in
  float barsOut = 0.4f;  // seconds they take to open at the end
  // The running map has every marker this moment looks at. A moment of another
  // map keeps its place in the table (its index is on the wire) but never
  // starts here.
  bool onThisMap = true;
  float duration() const;
};

constexpr float MAX_MOMENT_SECONDS = 20.0f;
constexpr int MAX_MOMENTS = 255;  // index 1..255 on the wire; 0 = none

struct Table {
  std::vector<Moment> moments;
  // 1-based index on the wire, or 0 if there is no such moment.
  int indexOf(const std::string& name) const;
  const Moment* byIndex(int index) const;
};

// Parse the CSV text. Returns false with a message that names the line.
bool parse(const std::string& text, const std::string& source, Table& out,
           std::string& error);
bool loadFile(const std::string& path, Table& out, std::string& error);

// Does the map have every marker this moment (or every moment) names? lookup
// returns false for an unknown marker; `error` says which one.
using MarkerLookup = std::function<bool(const std::string&, float&, float&)>;
bool checkMarkers(const Moment& moment, const MarkerLookup& lookup,
                  std::string& error);
bool checkMarkers(const Table& table, const MarkerLookup& lookup,
                  std::string& error);

// The table the running game uses. loadGlobalOrDie logs the problem and exits
// the process with a failure: a typo in the data stops the game at start-up,
// not mid-fight. `markers` may be empty (no map to check against). The game
// hosts many maps, so a moment whose markers this one lacks is not an error: it
// is marked (Moment::onThisMap). tests/test_camera_moment.cpp checks that every
// moment in the file fits a map we ship, which catches a misspelt marker.
const Table& table();
void setTableForTests(const Table& t);
void loadGlobalOrDie(const std::string& path, const MarkerLookup& markers);

float ease(Ease e, float u);

// A view: where the camera looks, at what zoom, and how far the letterbox
// bars have closed (0 open .. 1 shut).
struct Shot {
  float x = 0.0f, y = 0.0f, zoom = 1.0f;
  float bars = 0.0f;
};

// Where things are right now. Any may be left empty (or return false): the
// camera then stays where it was.
struct Resolver {
  MarkerLookup marker;
  std::function<bool(float&, float&)> boss;
  std::function<bool(float&, float&)> hero;
};

// The shot t seconds into the moment, given where the camera began. Pure.
Shot sample(const Moment& moment, float t, const Shot& start,
            const Resolver& resolver);

// ---- server ----------------------------------------------------------------

// The server's clock for the one moment that can be running.
class Playback {
 public:
  // False if the index is not in the table.
  bool start(const Table& t, int index);
  void stop();
  // Advance by dt seconds. Returns true while it is still running afterwards.
  bool tick(float dtSeconds);
  bool running() const { return runningIndex != 0; }
  int index() const { return runningIndex; }
  float elapsed() const { return time; }
  // True for the one tick that ran the moment out (or stopped it).
  bool justEnded() const { return ended; }
  void clearEnded() { ended = false; }

 private:
  int runningIndex = 0;
  float time = 0.0f;
  float length = 0.0f;
  bool ended = false;
};

// ---- client ----------------------------------------------------------------

// Plays whatever moment the server says is running. It owns nothing but a
// clock that follows the server's: it never starts or stops a moment itself,
// except to let go when the server goes quiet.
class Viewer {
 public:
  // Seconds without a packet before the client lets go by itself (a lost
  // "ended" packet, or a server that went away).
  static constexpr float SILENCE_LIMIT = 0.5f;

  explicit Viewer(const Table* table = nullptr);

  // The server's latest word (CameraMomentPacket). index 0: no moment.
  void onPacket(int index, float serverElapsed);
  // Advance the local clock by real time, once per update tick.
  void advance(float dtSeconds);
  // True while a moment this client plays is running.
  bool active() const { return current != nullptr; }
  // True while a moment is running on the server, even one this client does
  // not know (a different build): input is held and the bars show so the
  // freeze is explained, and it lets go when the server does.
  bool holding() const { return current != nullptr || unknownMoment; }
  const Moment* moment() const { return current; }
  float elapsed() const { return time; }
  // Seconds since the named cue of the running moment landed, or -1 while
  // it has not (or no moment, or no such cue). Every client reads the
  // server's clock, so every screen sees the same beat at the same time.
  float cueAge(const char* name) const;

  // Puts the camera where the moment says, taking it on the first call and
  // handing it back (mode and zoom restored) as soon as the moment is over.
  // Call it every update tick.
  void apply(Camera& camera, const Resolver& resolver);
  // Letterbox bars, 0..1 (also the HUD's cue: above 0 means hide it).
  float bars() const { return lastBars; }

  // Neutralises the local input while the moment runs, and for the buttons
  // that were held when it ended until they are let go.
  void filterInput(LocalInputEvent& input);
  // True while input is being held back (the moment, not the latch).
  bool holdingInput() const { return holding(); }

  // The Viewer the running client uses, so the HUD and the input system can
  // ask without being handed one. Null in tests and headless runs.
  static Viewer* installed;
  static bool hudHidden();
  static bool inputHeld();

 private:
  const Table* table;
  const Moment* current = nullptr;
  float time = 0.0f;
  float sinceServer = 0.0f;
  Shot start;
  bool haveStart = false;
  float lastBars = 0.0f;
  // After the moment: buttons that were down at its end stay dead until they
  // come up (a bit per InputButtons), and a held pointer order likewise.
  uint8_t latchedButtons = 0;
  bool latchedPointer = false;
  uint8_t lastHeldButtons = 0;
  bool lastHeldPointer = false;
  bool wasActive = false;
  bool unknownMoment = false;

  void finish();
};

}  // namespace CameraMoments
