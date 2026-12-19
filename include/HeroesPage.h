#pragma once

// The Heroes page, opened from the Heroes tile on the home screen: every
// playable hero by role, their buttons, their suit tree (not designed yet,
// so one marked place) and a short story. This header is the part that can
// be tested without a window: who is listed, how they are grouped, their
// buttons, and the story file. HeroesPage::draw (HeroesPage.cpp) draws it
// with Dear ImGui and takes input the way the home screen's tiles do.

#include <imgui.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ArenaData.h"
#include "SlotKeys.h"

namespace HeroesPage {

// ---- Who is listed ---------------------------------------------------------

struct RoleGroup {
  Arena::Archetype role;
  const char* label;  // "Striker"
  std::vector<uint32_t> heroes;  // CharacterRegistry order
};

// The playable heroes by role, in the order hero select shows the roles
// (Arena::CREW_ROLES). "Playable" is hero select's own rule: a kit exists
// and the hero is on the roster (Arena::isOnRoster). A hero whose kit is
// still in development is not listed (hero select lists those dimmed, but
// there is nothing to browse yet). A role with nobody is left out.
std::vector<RoleGroup> groups();

// Every listed hero, flattened in page order.
std::vector<uint32_t> heroOrder();

// ---- Buttons ---------------------------------------------------------------

struct Button {
  int slot;                          // Arena::AbilitySlot
  const char* key;                   // "Q", "S+W", "LT+X": the scheme in use
  const Arena::AbilityInfo* info;    // nullptr: the slot is empty
  bool shiftRow;
};

// The auto-attack (slot 0), then the twelve buttons of a twelve-slot kit:
// Q W E R D F plain, then each with Shift (LT on a controller). A kit that
// is not twelve-slot gives its own slots with no Shift row.
Button autoAttack(const Arena::KitInfo& kit, SlotKeys::Scheme scheme);
std::vector<Button> twelveButtons(const Arena::KitInfo& kit,
                                  SlotKeys::Scheme scheme);

// ---- Stories ---------------------------------------------------------------

// assets/text/stories/<locale>.txt: "hero.<name>.story = text", in the text
// file format (include/Text.h).
std::string storyKey(const std::string& heroName);  // "hero.volgore.story"

class Stories {
 public:
  // Parses `contents` over what is already held (a translation over
  // English). False, and `error` says why, when the file is malformed; the
  // table is then unchanged.
  bool add(const std::string& contents, std::string& error);
  // The story, or "" when the hero has none (missing or an empty line).
  std::string get(const std::string& heroName) const;
  size_t size() const { return values.size(); }
  std::vector<std::string> keys() const {
    std::vector<std::string> out;
    for (const auto& entry : values) out.push_back(entry.first);
    return out;
  }

 private:
  std::unordered_map<std::string, std::string> values;
};

// Loads stories/en.txt, then stories/<locale>.txt over it. A missing file
// logs an error and leaves heroes without stories (they show the neutral
// line); a malformed one logs which line and asserts, as a malformed
// assets/text/en.txt does (include/Text.h). Loaded once.
const Stories& stories();

// ---- The page --------------------------------------------------------------

struct State {
  uint32_t selected = 0;           // 0: the first hero
  std::optional<uint32_t> focusRequest;  // put keyboard focus here
  bool firstFrame = true;
  uint32_t shown = 0;              // whose details were drawn last
};

struct Context {
  float scale = 1.0f;                 // text size; the look is made at 720p
  SlotKeys::Scheme scheme = SlotKeys::Scheme::Classic;
  const Stories* stories = nullptr;   // null: stories()
  // The texture for an image path, or 0 (no art loaded, e.g. in tests).
  std::function<ImTextureID(const std::string&)> texture;
};

struct Result {
  bool back = false;                   // the Back button was pressed
  uint32_t focusedHero = 0;            // the hero keyboard focus is on
  bool bodyOverflows = false;          // the detail pane has a scrollbar
  float bodyScroll = 0.0f;             // how far down the detail pane is
};

// Draws the page over the whole display. Call between NewFrame and Render.
// Esc and the pad's B are handled by UISystem::closeTopOverlay.
Result draw(State& state, const Context& ctx, ImVec2 display);

}  // namespace HeroesPage
