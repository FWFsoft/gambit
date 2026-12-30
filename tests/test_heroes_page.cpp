// The Heroes page (include/HeroesPage.h): who is listed and how they are
// grouped, their buttons, the story file, and navigation, with no window.
#undef NDEBUG
#include <imgui.h>

#include <algorithm>
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <sstream>

#include "CampLayout.h"
#include "CharacterRegistry.h"
#include "HeroesPage.h"
#include "Text.h"
#include "UiFonts.h"

using namespace HeroesPage;
using SlotKeys::Scheme;

namespace {

const Scheme SCHEMES[] = {Scheme::Classic, Scheme::Modern, Scheme::Controller};

std::string nameOf(uint32_t id) {
  return CharacterRegistry::instance().getCharacter(id)->name;
}

void testGrouping() {
  const auto g = groups();
  // Roles in the order of the seats at the fire, each with at least one hero.
  size_t at = 0;
  for (const RoleGroup& group : g) {
    assert(!group.heroes.empty());
    while (at < Camp::SEAT_ROLES.size() && Camp::SEAT_ROLES[at] != group.role) {
      at++;
    }
    assert(at < Camp::SEAT_ROLES.size());  // in SEAT_ROLES order
    at++;
    assert(std::string(group.label) == Arena::archetypeName(group.role));
    for (uint32_t id : group.heroes) {
      assert(Arena::crewRole(*Arena::kitInfo(id)) == group.role);
    }
  }
  // On the roster with a kit, and Valthor, whose art is ready before his kit
  // is approved. Each listed once, none missing.
  std::set<uint32_t> expected, listed;
  for (const auto& c : CharacterRegistry::instance().getAllCharacters()) {
    if (Arena::kitInfo(c.id) && Arena::isOnRoster(c.id)) expected.insert(c.id);
  }
  assert(!Arena::isOnRoster(Arena::CharacterId::Valthor));
  expected.insert(Arena::CharacterId::Valthor);
  const auto order = heroOrder();
  listed.insert(order.begin(), order.end());
  assert(listed.size() == order.size());
  assert(listed == expected);
  assert(expected.size() == 9);
  // Every crew role has a hero; Isaac and MILES are both Wingers; Mina,
  // Wade and Judas all Strikers.
  assert(g.size() == 4);
  std::set<std::string> names;
  for (uint32_t id : order) names.insert(nameOf(id));
  assert(
      (names == std::set<std::string>{"Volgore", "Isaac", "MILES", "Mina",
                                      "Wade", "Zephyr", "Judas", "Valthor", "Nolan"}));
}

void testButtons() {
  for (uint32_t id : heroOrder()) {
    if (Arena::kitInTheWorks(id)) continue;  // the page lists no moves
    const Arena::KitInfo& kit = *Arena::kitInfo(id);
    assert(kit.twelveSlot);
    for (Scheme scheme : SCHEMES) {
      const Button a = autoAttack(kit, scheme);
      assert(a.info && a.info->name && *a.info->name);
      const auto buttons = twelveButtons(kit, scheme);
      assert(buttons.size() == 12);
      std::set<std::string> keys;
      int plain = 0, shift = 0;
      for (const Button& b : buttons) {
        // Every button has a name and a key.
        assert(b.info && b.info->name && *b.info->name);
        assert(b.key && *b.key);
        // The page shows the kit's own text; a gap would show as a blank.
        if (!b.info->description || !*b.info->description) {
          std::cerr << nameOf(id) << " slot " << b.slot << ": no text\n";
          assert(false);
        }
        (b.shiftRow ? shift : plain)++;
        keys.insert(b.key);
      }
      assert(plain == 6 && shift == 6);
      assert(keys.size() == 12);  // no two share a button
    }
    // The Abilities tab: the passive over the auto, and each plain button
    // over the same one with Shift.
    const auto list = abilities(kit, Scheme::Classic);
    const auto row = twelveButtons(kit, Scheme::Classic);
    assert(list.size() == 14);
    assert(list[0].name == std::string(kit.passiveName));
    assert(list[7].name ==
           std::string(autoAttack(kit, Scheme::Classic).info->name));
    for (int i = 0; i < 6; i++) {
      assert(list[1 + i].key == row[i].key);
      assert(list[8 + i].key == row[6 + i].key);
    }
    // The label follows the control scheme.
    assert(std::string(twelveButtons(kit, Scheme::Classic)[0].key) == "Q");
    assert(std::string(twelveButtons(kit, Scheme::Controller)[0].key) == "X");
    assert(std::string(twelveButtons(kit, Scheme::Controller)[6].key) ==
           "LT+X");
    assert(std::string(autoAttack(kit, Scheme::Controller).key) == "RT");
  }
}

void testStoryParsing() {
  Stories s;
  std::string error;
  // Present, over a comment; the key is the lower-cased hero name.
  assert(
      s.add("# comment\nhero.volgore.story = He swings.\\nTwice.\n"
            "hero.mina.story =\n",
            error));
  assert(s.get("Volgore") == "He swings.\nTwice.");
  assert(s.get("volgore") == "He swings.\nTwice.");
  // An empty line and a missing line are both "no story".
  assert(s.get("Mina").empty());
  assert(s.get("Isaac").empty());
  assert(storyKey("Zephyr") == "hero.zephyr.story");

  // A translation lays over English; what it lacks stays English.
  Stories t;
  assert(t.add("hero.volgore.story = One\nhero.isaac.story = Two\n", error));
  assert(t.add("hero.volgore.story = Un\n", error));
  assert(t.get("Volgore") == "Un" && t.get("Isaac") == "Two");

  // Malformed: no '=', a repeated key, a stray placeholder. Each fails with
  // a reason and leaves the table as it was.
  const char* bad[] = {"hero.volgore.story He swings.\n",
                       "hero.volgore.story = a\nhero.volgore.story = b\n",
                       "hero.volgore.story = {oops\n x = {Bad Name}\n"};
  for (const char* contents : bad) {
    Stories u;
    assert(u.add("hero.isaac.story = Keep\n", error));
    error.clear();
    assert(!u.add(contents, error));
    assert(!error.empty());
    assert(u.get("Isaac") == "Keep" && u.size() == 1);
  }
}

void testShippedStoryFile() {
  // The file Noah edits parses, and its keys name real heroes.
  std::ifstream in(std::string(GAMBIT_SOURCE_DIR) +
                   "/assets/text/stories/en.txt");
  assert(in.is_open());
  std::stringstream buffer;
  buffer << in.rdbuf();
  Stories s;
  std::string error;
  if (!s.add(buffer.str(), error)) std::cerr << error << "\n";
  assert(error.empty());
  std::set<std::string> keys;
  for (const auto& c : CharacterRegistry::instance().getAllCharacters()) {
    keys.insert(storyKey(c.name));
  }
  for (const std::string& key : s.keys()) assert(keys.count(key));
  // Every listed hero has a line, so Noah sees where to write.
  for (uint32_t id : heroOrder()) {
    const auto k = s.keys();
    assert(std::find(k.begin(), k.end(), storyKey(nameOf(id))) != k.end());
  }
  // The loader reads the same file.
  assert(stories().size() == s.size());
}

// ---- Drawing and navigation, with a bare ImGui context ----

struct Harness {
  ImGuiContext* ctx;
  State state;
  Context pageCtx;
  Stories stories;
  Result last;
  uint32_t practised = 0, taught = 0;
  bool wentBack = false;

  Harness() {
    ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 720);
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    io.ConfigFlags |=
        ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    UiFonts::load();  // the real letters, so what fits here fits in the game
    unsigned char* px;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
    pageCtx.stories = &stories;
  }
  ~Harness() { ImGui::DestroyContext(ctx); }

  void frame() {
    ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
    last = draw(state, pageCtx, ImVec2(1280, 720));
    if (last.practice) practised = last.practice;
    if (last.tutorial) taught = last.tutorial;
    wentBack = wentBack || last.back;
    ImGui::Render();
  }
  void frames(int n) {
    for (int i = 0; i < n; i++) frame();
  }
  void click(float x, float y) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(x, y);
    frames(2);
    io.AddMouseButtonEvent(0, true);
    frames(2);
    io.AddMouseButtonEvent(0, false);
    frames(2);
  }
  void press(ImGuiKey key) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(key, true);
    frames(3);
    io.AddKeyEvent(key, false);
    frames(3);
  }
};

void testNavigation() {
  const auto roles = groups();
  for (bool pad : {false, true}) {
    const ImGuiKey left = pad ? ImGuiKey_GamepadDpadLeft : ImGuiKey_LeftArrow;
    const ImGuiKey right =
        pad ? ImGuiKey_GamepadDpadRight : ImGuiKey_RightArrow;
    const ImGuiKey up = pad ? ImGuiKey_GamepadDpadUp : ImGuiKey_UpArrow;
    const ImGuiKey down = pad ? ImGuiKey_GamepadDpadDown : ImGuiKey_DownArrow;
    const ImGuiKey yes = pad ? ImGuiKey_GamepadFaceDown : ImGuiKey_Enter;
    Harness h;
    h.frames(4);
    // Focus starts on the hero shown, and stepping along the row shows each.
    const auto& first = roles[0].heroes;
    assert(first.size() > 1);
    assert(h.last.focusedHero == first[0] && h.state.selected == first[0]);
    h.press(right);
    assert(h.last.focusedHero == first[1] && h.state.selected == first[1]);
    h.press(left);
    assert(h.state.selected == first[0]);
    h.press(right);
    // Up to the roles and back down does not change who is on show.
    h.press(up);
    assert(h.last.focusedHero == 0 && h.state.selected == first[1]);
    h.press(down);
    assert(h.last.focusedHero != 0 && h.state.selected == first[1]);
    // Down to the tabs, and across to Abilities.
    h.press(down);
    assert(h.last.focusedHero == 0 && h.state.tab == Tab::Lore);
    h.press(right);
    h.press(yes);
    assert(h.state.tab == Tab::Abilities);
    // Down again to the tiles: reaching one describes it.
    h.press(down);
    const int reached = h.state.ability;
    assert(reached > 0 && reached < 7);
    h.press(right);
    assert(h.state.ability == reached + 1);
    h.press(down);
    assert(h.state.ability == reached + 8);
    assert(!h.last.back && !h.practised);
  }
}

// Nolan is a Playmaker you can pick and practise, but his Abilities tab
// lists nothing: the kit he plays with is a stand-in.
void testKitInTheWorks() {
  const uint32_t nolan = Arena::CharacterId::Nolan;
  assert(groups().back().role == Arena::Archetype::Playmaker);
  assert(groups().back().heroes.back() == nolan);
  Harness h;
  h.state.selected = nolan;
  h.state.tab = Tab::Abilities;
  h.frames(4);
  h.click(800, 313);  // where a tile would be
  assert(h.state.ability == 0 && h.state.selected == nolan);
  h.click(1100, 660);
  assert(h.practised == nolan);
}

void testMouse() {
  Harness h;
  h.frames(4);
  const auto roles = groups();
  // Each role shows its first hero.
  for (size_t i = 0; i < roles.size(); i++) {
    h.click(685.0f + 139.0f * (static_cast<float>(i) + 0.5f), 43);
    assert(h.state.selected == roles[i].heroes[0]);
  }
  h.click(1100, 246);
  assert(h.state.tab == Tab::Abilities);
  h.click(800, 246);
  assert(h.state.tab == Tab::Lore);
  // Both are for the hero on show; Tutorial only for one who has it.
  h.click(800, 660);
  assert(!h.taught && !h.practised);
  h.pageCtx.tutorialLocked = [](uint32_t) -> const char* { return nullptr; };
  h.frames(2);
  h.click(800, 660);
  assert(h.taught == h.state.selected && !h.practised);
  h.click(1100, 660);
  assert(h.practised == h.state.selected);
  // Not for one who cannot be played, nor when something is in the way.
  h.practised = 0;
  h.state.selected = Arena::CharacterId::Valthor;
  h.frames(2);
  h.click(1100, 660);
  assert(!h.practised);
  h.state.selected = Arena::CharacterId::Wade;
  h.pageCtx.practiceLocked = [](uint32_t) { return "No."; };
  h.frames(2);
  h.click(1100, 660);
  assert(!h.practised);
  h.click(70, 45);
  assert(h.wentBack);
}

// Text that does not fit scrolls, and another hero starts at the top.
void testLongStoryScrolls() {
  Harness h;
  std::string error, words;
  for (int i = 0; i < 400; i++) words += " words";
  const auto first = groups()[0].heroes;
  assert(
      h.stories.add(storyKey(nameOf(first[0])) + " =" + words + "\n", error));
  h.frames(4);
  assert(h.last.textRoom > 0.0f && h.last.textScroll == 0.0f);
  h.press(ImGuiKey_PageDown);
  assert(h.state.selected == first[0]);  // it does not also move focus
  assert(h.last.textScroll > 0.0f);
  h.press(ImGuiKey_RightArrow);
  assert(h.state.selected == first[1] && h.last.textScroll == 0.0f);
}

void testEveryHeroFits() {
  // Every hero's page draws in every scheme, and all of the shipped English
  // is on show without scrolling.
  for (uint32_t id : heroOrder()) {
    for (Scheme scheme : SCHEMES) {
      Harness h;
      h.pageCtx.scheme = scheme;
      h.pageCtx.stories = nullptr;
      h.state.selected = id;
      h.frames(3);
      assert(h.state.selected == id);
      assert(h.last.textRoom == 0.0f);
      h.state.tab = Tab::Abilities;
      h.frames(2);
      for (int i = 0; i < 14; i++) {
        h.state.ability = i;
        h.frames(2);
        if (h.last.textRoom > 0.0f) {
          std::cerr << nameOf(id) << " ability " << i << " overflows\n";
          assert(false);
        }
      }
    }
  }
}

}  // namespace

int main() {
  testGrouping();
  testButtons();
  testStoryParsing();
  testShippedStoryFile();
  testNavigation();
  testMouse();
  testKitInTheWorks();
  testLongStoryScrolls();
  testEveryHeroFits();
  std::cout << "HeroesPage tests passed\n";
  return 0;
}
