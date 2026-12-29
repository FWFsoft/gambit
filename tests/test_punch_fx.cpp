// Wade's punch trails follow the hand that threw the punch (PunchFx.h), held
// against the baked art: a hook's sweep must go the way his fist goes, in all
// eight facings, or the effect swings against the punch.
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

#include "PunchFx.h"

namespace {

constexpr float PI = 3.14159265f;

struct Clip {
  std::vector<PunchFx::Cell> cells;
  int frames() const { return static_cast<int>(cells.size()) / 8; }
  const PunchFx::Fist& fist(int direction, int frame, bool left) const {
    const PunchFx::Cell& cell = cells.at(direction * frames() + frame);
    return left ? cell.left : cell.right;
  }
};

std::map<std::string, Clip> load() {
  std::ifstream file(GAMBIT_SOURCE_DIR "/assets/sprites/actors/fists.txt");
  assert(file.is_open());
  std::map<std::string, Clip> clips;
  std::string line;
  while (std::getline(file, line)) {
    std::istringstream in(line);
    std::string kind, name, clip, entry;
    in >> kind >> name >> clip;
    assert(kind == "fists");
    if (name != "Wade") continue;
    PunchFx::Cell cell;
    while (in >> entry) {
      assert(PunchFx::parse(entry, cell));
      clips[clip].cells.push_back(cell);
    }
    assert(clips[clip].cells.size() % 8 == 0);
  }
  return clips;
}

// The way a facing points on the ground: 0 is south, then counter-clockwise.
void facing(int direction, float& x, float& y) {
  const float a = PI * 0.5f - direction * PI * 0.25f;
  x = std::cos(a);
  y = std::sin(a);
}

void hooksSweepWithTheFist(const std::map<std::string, Clip>& clips) {
  for (const char* name : {"hook_L", "hook_R", "liver"}) {
    const PunchFx::Punch* punch = PunchFx::punchOf(name);
    assert(punch);
    const Clip& clip = clips.at(name);
    for (int direction = 0; direction < 8; direction++) {
      // Across his front: positive is clockwise on the screen. The floor is
      // seen at 2:1. A fist that also rises moves up the screen in every
      // facing, so the facing opposite cancels the height out.
      float across = 0.0f;
      for (int side : {direction, (direction + 4) % 8}) {
        const auto& before =
            clip.fist(side, punch->contact - 1, punch->leftHand);
        const auto& after =
            clip.fist(side, punch->contact + 1, punch->leftHand);
        float x, y;
        facing(side, x, y);
        across += x * (after.y - before.y) * 2.0f - y * (after.x - before.x);
      }
      assert(across * PunchFx::hookWay(punch->leftHand) > 0.0f &&
             "the sweep goes against the punch");
    }
  }
  std::cout << "hooks sweep with the fist: ok\n";
}

void straightsLandOnTheContactFrame(const std::map<std::string, Clip>& clips) {
  for (const char* name : {"jab", "cross", "body", "body_cross"}) {
    const PunchFx::Punch* punch = PunchFx::punchOf(name);
    assert(punch);
    const Clip& clip = clips.at(name);
    for (int direction : {2, 6}) {  // side on, where reach is plain to see
      int furthest = 0;
      for (int frame = 0; frame < clip.frames(); frame++) {
        if (std::abs(clip.fist(direction, frame, punch->leftHand).x) >
            std::abs(clip.fist(direction, furthest, punch->leftHand).x)) {
          furthest = frame;
        }
      }
      assert(furthest == punch->contact);
    }
  }
  std::cout << "straights land on the contact frame: ok\n";
}

// The Power Shot comes up from below: its scoop climbs, so must his fist. And
// the wind-up lands exactly when the server's does.
void powerShotRises(const std::map<std::string, Clip>& clips) {
  const PunchFx::Punch* punch = PunchFx::punchOf("uppercut");
  assert(punch && punch->coil < punch->contact);
  const Clip& clip = clips.at("uppercut");
  for (int direction = 0; direction < 8; direction++) {
    // Opposite facings cancel the reach out: what is left is height.
    auto low = [&](int frame) {
      return clip.fist(direction, frame, punch->leftHand).y +
             clip.fist((direction + 4) % 8, frame, punch->leftHand).y;
    };
    assert(low(punch->contact - 1) > low(punch->contact) + 10.0f);
  }
  const int frames = clip.frames();
  float last = 0.0f;
  for (float age = 0.0f; age < 0.56f; age += 0.004f) {
    const float frame = PunchFx::frameAt(*punch, frames, 0.25f, 0.31f, age);
    assert(frame >= last && frame <= frames);
    last = frame;
  }
  assert(PunchFx::frameAt(*punch, frames, 0.25f, 0.31f, 0.249f) <
         punch->contact);
  assert(PunchFx::frameAt(*punch, frames, 0.25f, 0.31f, 0.25f) ==
         punch->contact);
  // The arm stays out before it comes home.
  assert(PunchFx::frameAt(*punch, frames, 0.25f, 0.40f, 0.25f + 0.2f) <=
         punch->contact + 2.0f);
  // No wind-up: on contact with the key.
  const PunchFx::Punch* jab = PunchFx::punchOf("jab");
  assert(PunchFx::frameAt(*jab, 8, 0.0f, 0.35f, 0.0f) == jab->contact);
  std::cout << "the power shot rises: ok\n";
}

}  // namespace

int main() {
  const auto clips = load();
  hooksSweepWithTheFist(clips);
  straightsLandOnTheContactFrame(clips);
  powerShotRises(clips);
  assert(PunchFx::punchOf("idle") == nullptr);
  PunchFx::Cell cell;
  assert(!PunchFx::parse("1,2", cell));
  std::cout << "PunchFx: all tests passed\n";
  return 0;
}
