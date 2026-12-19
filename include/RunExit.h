#pragma once

#include <cstdint>
#include <vector>

// The way out of a won instance run (docs/design/DECISIONS.md, "Dungeon exit,
// open-world b-roll and back to the home screen"). The rules, without any
// world or network, so they can be tested:
//
//   Open     the last boss is down; an exit stands in the last room.
//   Leaving  a visible countdown: someone reached the exit (or nobody did for
//            OPEN_WAIT_S). It runs out whatever anyone does: nobody can
//            block it by standing still, and nobody is left behind, because
//            the ending plays on every screen.
//   Broll    the server runs the b-roll camera moment (the crew is held, as
//            in any moment); every client plays it in step.
//   Title    the picture the title screen shows. Each player presses a
//            button to go home; the run goes back to the lobby once they
//            all have, or TITLE_WAIT_S after it began.
namespace RunExit {

enum class Stage : uint8_t { None = 0, Open, Leaving, Broll, Title };

// A person the rule counts: a connected human with a hero in the run.
// (CPU heroes are not counted and do not wait; the dead are not counted.)
struct Human {
  uint32_t id = 0;
  bool alive = true;
  float x = 0.0f, y = 0.0f;
};

constexpr float EXIT_RADIUS = 330.0f;   // 6 m: the ring that is drawn
constexpr float LEAVE_S = 8.0f;         // the countdown once someone is there
constexpr float ALL_THERE_S = 2.0f;     // ... cut to this once everyone is
constexpr float OPEN_WAIT_S = 90.0f;    // nobody came: it starts anyway
constexpr float TITLE_WAIT_S = 60.0f;   // nobody pressed: back to the lobby

class Machine {
 public:
  // The exit stands at (x, y). Until this is called the machine is off (a
  // map with no exit, the sim): enabled() is false and nothing else moves.
  void place(float x, float y);
  void setEnabled(bool on) { on_ = on; }
  bool enabled() const { return on_ && placed; }

  // The last boss fell: open the exit. Returns false if it was off or
  // already open.
  bool open();
  // Back to nothing (a fresh run, or the lobby).
  void reset();

  // Advance by dt seconds with the people the rule counts. Returns true on
  // the tick that moves Leaving to Broll.
  bool update(float dt, const std::vector<Human>& humans);
  // The b-roll's moment ran out (or there is none): the title picture.
  void brollEnded();
  // In Title: how many humans still have a hero in the run. Returns true
  // when the run should go back to the lobby (all have left, or time is up).
  bool titleDone(float dt, int humansStillIn);

  Stage stage() const { return stage_; }
  float x() const { return x_; }
  float y() const { return y_; }
  // Seconds left on the countdown (Leaving), else 0.
  float countdown() const { return stage_ == Stage::Leaving ? left : 0.0f; }
  // How many of the people it counts stand in the ring, and how many it counts.
  int here() const { return nHere; }
  int counted() const { return nCounted; }
  // Debug (--exit-now): skip the wait.
  void forceLeaving();
  // True while the exit is open or counting down: the run holds its result.
  bool holdsRun() const {
    return stage_ == Stage::Open || stage_ == Stage::Leaving;
  }
  // True in any stage once the exit opened (and until the lobby).
  bool active() const { return stage_ != Stage::None; }

  static bool inRing(const Human& h, float ex, float ey);

 private:
  bool on_ = true;
  bool placed = false;
  float x_ = 0.0f, y_ = 0.0f;
  Stage stage_ = Stage::None;
  float left = 0.0f;     // Leaving: seconds to go
  float waited = 0.0f;   // Open: seconds nobody came; Title: seconds shown
  int nHere = 0, nCounted = 0;
};

}  // namespace RunExit
