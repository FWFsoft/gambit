#pragma once

// The Heroes page, opened from Heroes on the home screen: the chosen hero's
// splash on the left; on the right the four roles, that role's heroes, and
// the hero's lore or abilities, over Tutorial and Practice. This header is
// the part that can be tested without a window: who is listed, their buttons,
// and the story file. HeroesPage::draw (HeroesPage.cpp) draws it with Dear
// ImGui.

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
  const char* label;             // "Striker"
  std::vector<uint32_t> heroes;  // CharacterRegistry order
};

// The heroes by role, in the order the seats at the fire have
// (Camp::SEAT_ROLES): everyone on the roster (Arena::isOnRoster), and those
// whose art is ready while their kit is still being judged (Valthor), who can
// be read about but not practised. A role with nobody is left out.
std::vector<RoleGroup> groups();

// Every listed hero, flattened in page order.
std::vector<uint32_t> heroOrder();

// ---- Buttons ---------------------------------------------------------------

struct Button {
  int slot;                        // Arena::AbilitySlot
  const char* key;                 // "Q", "S+W", "LT+X": the scheme in use
  const Arena::AbilityInfo* info;  // nullptr: the slot is empty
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

enum class Tab { Lore, Abilities };

struct State {
  uint32_t selected = 0;  // 0: the first hero
  Tab tab = Tab::Lore;
  int ability = 0;  // the one described, by its place in abilities()
  bool firstFrame = true;
  // Who and what were drawn last: another starts at the top.
  uint32_t shown = 0;
  Tab shownTab = Tab::Lore;
};

// What the Abilities tab lists: the passive, the six plain buttons, the auto,
// then the same six with Shift, so each stands under its plain one.
struct Ability {
  std::string key;
  const char* name = nullptr;  // null: the slot is empty
  const char* description = nullptr;
  float cooldownMs = 0;
  const char* icon = nullptr;
};
std::vector<Ability> abilities(const Arena::KitInfo& kit,
                               SlotKeys::Scheme scheme);

struct Context {
  SlotKeys::Scheme scheme = SlotKeys::Scheme::Classic;
  const Stories* stories = nullptr;  // null: stories()
  // Pictures made for a size (HeroArt), or 0 for none (e.g. in tests): a
  // hero's splash, their face, and any file.
  std::function<ImTextureID(const std::string&, float w, float h)> splash;
  std::function<ImTextureID(const std::string&, float side)> icon;
  std::function<ImTextureID(const std::string&, float w, float h)> picture;
  std::function<ImVec2(ImVec2)> snap;
  // Why this hero cannot be practised now, or null when they can.
  std::function<const char*(uint32_t)> practiceLocked;
  // The same for their tutorial. Unset: nobody has one.
  std::function<const char*(uint32_t)> tutorialLocked;
};

struct Result {
  bool back = false;         // the Back button was pressed
  uint32_t practice = 0;     // Practice was pressed for this hero
  uint32_t tutorial = 0;     // Tutorial was pressed for this hero
  uint32_t focusedHero = 0;  // the hero keyboard focus is on
  float textScroll = 0;      // how far down the text is
  float textRoom = 0;        // how far down it can go: 0 when it all fits
};

// Draws the page over the whole display. Call between NewFrame and Render.
// Esc and the pad's B are handled by UISystem::closeTopOverlay.
Result draw(State& state, const Context& ctx, ImVec2 display);

}  // namespace HeroesPage
