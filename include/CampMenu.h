#pragma once

// The words and buttons over the camp: the bar along the top, what to play
// and the Play button at the lower left, and the names of the crew. Draws
// with Dear ImGui. Split from UISystem so a test can drive it with a bare
// ImGui context and no window (tests/test_camp_home.cpp).

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "CampHome.h"
#include "CampLayout.h"

namespace CampMenu {

// Everything keyboard, mouse and pad can reach.
enum class Item {
  Heroes,
  Settings,
  Quit,  // the top bar
  Solo,
  Training,
  Direct,
  Dungeon,  // what to play
  Play,
  Cancel,
};
Item itemFor(CampHome::Choice choice);

struct Input {
  std::vector<CampHome::ChoiceInfo> choices;
  CampHome::Choice chosen = CampHome::Choice::Solo;
  bool hasQuit = true;
  // One line under Play: an attempt in flight, or why something did not
  // start. `problem` colours it as one. `cancel` adds a Cancel button.
  std::string line;
  bool problem = false;
  bool cancel = false;
  // Puts keyboard and pad focus here this frame.
  std::optional<Item> focus;
};

struct Result {
  std::optional<Item> pressed;
  std::optional<Item> focused;
};

// The full-screen menu. Pressing a choice returns it in `pressed`; the
// caller chooses it and moves focus to Play, so Enter twice starts it.
Result draw(const Input& input);

// The name, hero and role under each seat.
struct SeatLabel {
  std::string name, hero;
  bool dim = false;
};
void drawCrew(const Camp::Layout& layout,
              const std::array<SeatLabel, Camp::SEATS>& labels);

}  // namespace CampMenu
