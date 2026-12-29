#pragma once

// Choosing your hero at the camp: first the role, whose seat glows, then the
// hero, from one row of that role's icons. The hero you are on sits down as
// you go. The rules are inline here; draw (CampPick.cpp) is Dear ImGui with no
// window needed, so both are tested (tests/test_camp_home.cpp).

#include <imgui.h>

#include <array>
#include <cassert>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "ArenaData.h"
#include "CampLayout.h"
#include "Text.h"

namespace CampPick {

enum class Step { Role, Hero };

struct State {
  Step step = Step::Role;
  int seat = 0;       // the role on show, by seat (Camp::SEAT_ROLES)
  uint32_t hero = 0;  // the hero on show
  bool takeFocus = true;
  // What focus and the mouse were on last frame: arriving shows something,
  // staying does not, so the two never pull against each other.
  uint32_t focusWas = 0;
  int hoverWas = -1;
};

struct Hero {
  uint32_t id = 0;
  std::string name;
};

// A role's heroes you can play. One whose kit is not finished stays hidden.
std::vector<Hero> heroesFor(Arena::Archetype role);

// The seat's hero to start on: `mine` in its own role, else the role's first.
uint32_t startOn(int seat, uint32_t mine);

inline State open(uint32_t mine) {
  const Arena::KitInfo* kit = Arena::kitInfo(mine);
  assert(kit && "your hero has a kit");
  State state;
  state.seat = Camp::seatOf(Arena::crewRole(*kit));
  state.hero = mine;
  return state;
}

// Esc, the pad's B, or Back: one step back. True when that leaves the screen.
inline bool back(State& state) {
  if (state.step == Step::Role) return true;
  state.step = Step::Role;
  state.takeFocus = true;
  state.focusWas = static_cast<uint32_t>(state.seat) + 1;
  return false;
}

// One line on how a hero plays, for the pick screen.
Text::Id lineFor(uint32_t hero);

// Icon side and the gap after it for `count` icons in `room`: full size until
// the row is full, then smaller, so it always stays one centred row.
struct Row {
  float icon = 0, gap = 0;
  float width(int count) const {
    return static_cast<float>(count) * icon +
           static_cast<float>(count - 1) * gap;
  }
};
constexpr float ICON = 75.0f, ICON_GAP = 11.0f, ROW_ROOM = 880.0f;
inline Row rowFor(int count) {
  assert(count > 0);
  Row row{ICON, ICON_GAP};
  const float fit = ROW_ROOM / row.width(count);
  if (fit < 1.0f) {
    row.icon *= fit;
    row.gap *= fit;
  }
  return row;
}

struct Context {
  // Where the seats are, for the role names under them.
  std::array<float, Camp::SEATS> seatX{};  // 0..1 across the screen
  // Roles another player holds.
  std::array<bool, Camp::SEATS> taken{};
  // Why this hero cannot be played right now, or null (a keyboard hero with a
  // controller in hand).
  std::function<const char*(uint32_t)> locked;
  // A hero's icon made for this size, or 0 for an empty frame.
  std::function<ImTextureID(const std::string&, float side)> icon;
  // The nearest place where such a picture's pixels are the screen's.
  std::function<ImVec2(ImVec2)> snap;
};

struct Result {
  uint32_t chosen = 0;     // the hero to be from now on
  bool leave = false;      // back to the home screen, nothing changed
  bool abilities = false;  // show this hero's page
  // For tests: what has keyboard focus.
  int focusedSeat = -1;
  uint32_t focusedHero = 0;
};

// Draws the words and icons and moves `state` along. Focus or a click on a
// role or hero shows it; pressing the one on show takes it.
Result draw(State& state, const Context& context);

}  // namespace CampPick
