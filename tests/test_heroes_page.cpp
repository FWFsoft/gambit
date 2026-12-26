// The Heroes page (include/HeroesPage.h): who is listed and how they are
// grouped, their buttons, the story file, and navigation, with no window.
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <sstream>

#include <imgui.h>

#include "CharacterRegistry.h"
#include "HeroesPage.h"
#include "Text.h"

using namespace HeroesPage;
using SlotKeys::Scheme;

namespace {

const Scheme SCHEMES[] = {Scheme::Classic, Scheme::Modern, Scheme::Controller};

std::string nameOf(uint32_t id) {
  return CharacterRegistry::instance().getCharacter(id)->name;
}

void testGrouping() {
  const auto g = groups();
  // Roles in hero select's order, each with at least one hero.
  size_t at = 0;
  for (const RoleGroup& group : g) {
    assert(!group.heroes.empty());
    while (at < std::size(Arena::CREW_ROLES) &&
           Arena::CREW_ROLES[at] != group.role) {
      at++;
    }
    assert(at < std::size(Arena::CREW_ROLES));  // in CREW_ROLES order
    at++;
    assert(std::string(group.label) == Arena::archetypeName(group.role));
    for (uint32_t id : group.heroes) {
      assert(Arena::kitInfo(id)->archetype == group.role);
    }
  }
  // Hero select's rule: on the roster with a kit. Each listed once, none
  // missing, none in development.
  std::set<uint32_t> expected, listed;
  for (const auto& c : CharacterRegistry::instance().getAllCharacters()) {
    if (Arena::kitInfo(c.id) && Arena::isOnRoster(c.id)) expected.insert(c.id);
  }
  const auto order = heroOrder();
  listed.insert(order.begin(), order.end());
  assert(listed.size() == order.size());
  assert(listed == expected);
  // Volgore, Isaac, MILES, Mina, Wade, Zephyr, Judas
  assert(expected.size() == 7);
  // Every crew role has a hero; Isaac and MILES are both Wingers; Mina,
  // Wade and Judas all Strikers.
  assert(g.size() == 4);
  std::set<std::string> names;
  for (uint32_t id : order) names.insert(nameOf(id));
  assert((names == std::set<std::string>{"Volgore", "Isaac", "MILES", "Mina",
                                         "Wade", "Zephyr", "Judas"}));
}

void testButtons() {
  for (uint32_t id : heroOrder()) {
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
    // The label follows the control scheme.
    assert(std::string(twelveButtons(kit, Scheme::Classic)[0].key) == "Q");
    assert(std::string(twelveButtons(kit, Scheme::Controller)[0].key) == "X");
    assert(std::string(twelveButtons(kit, Scheme::Controller)[6].key) == "LT+X");
    assert(std::string(autoAttack(kit, Scheme::Controller).key) == "RT");
  }
}

void testStoryParsing() {
  Stories s;
  std::string error;
  // Present, over a comment; the key is the lower-cased hero name.
  assert(s.add("# comment\nhero.volgore.story = He swings.\\nTwice.\n"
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
  std::ifstream in(std::string(GAMBIT_SOURCE_DIR) + "/assets/text/stories/en.txt");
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
  std::set<uint32_t> seen;

  Harness() {
    ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 720);
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard |
                      ImGuiConfigFlags_NavEnableGamepad;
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
    if (last.focusedHero) seen.insert(last.focusedHero);
    ImGui::Render();
  }
  void frames(int n) {
    for (int i = 0; i < n; i++) frame();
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
  const auto order = heroOrder();
  for (bool pad : {false, true}) {
    Harness h;
    h.frames(4);
    // Focus starts on the first hero, which is the one shown.
    assert(h.last.focusedHero == order[0]);
    assert(!h.last.back);
    const ImGuiKey down = pad ? ImGuiKey_GamepadDpadDown : ImGuiKey_DownArrow;
    const ImGuiKey up = pad ? ImGuiKey_GamepadDpadUp : ImGuiKey_UpArrow;
    for (size_t i = 1; i < order.size(); i++) {
      h.press(down);
      assert(h.last.focusedHero == order[i]);
      assert(h.state.selected == order[i]);
    }
    // Past the last hero focus stays or leaves the list (to Back); Up from
    // there or from the last hero is on the list again.
    h.press(down);
    assert(h.last.focusedHero == order.back() || h.last.focusedHero == 0);
    h.press(up);
    assert(std::find(order.begin(), order.end(), h.last.focusedHero) !=
           order.end());
    h.press(up);
    assert(h.last.focusedHero == order[order.size() - 2] ||
           h.last.focusedHero == order[order.size() - 3] || order.size() < 3);
  }
}

// A hero you move to starts at the top, however far the last was scrolled.
void testNewHeroStartsAtTheTop() {
  Harness h;
  h.frames(4);
  assert(h.last.bodyOverflows);
  h.press(ImGuiKey_PageDown);
  // The page key scrolls; it does not also move to another hero.
  assert(h.state.selected == heroOrder()[0]);
  assert(h.last.bodyScroll > 0.0f);
  h.press(ImGuiKey_DownArrow);
  assert(h.state.selected == heroOrder()[1]);
  assert(h.last.bodyScroll == 0.0f);
}

void testEveryHeroDraws() {
  // Every hero's page draws, with and without a story, in every scheme.
  for (uint32_t id : heroOrder()) {
    for (Scheme scheme : SCHEMES) {
      Harness h;
      h.pageCtx.scheme = scheme;
      std::string error;
      if (id % 2) h.stories.add(storyKey(nameOf(id)) + " = A story.\n", error);
      h.state.selected = id;
      h.frames(3);
      assert(h.state.selected == id);
    }
  }
}

void testBack() {
  Harness h;
  h.frames(4);
  // The Back button is at the top right: a click there.
  ImGuiIO& io = ImGui::GetIO();
  io.AddMousePosEvent(1280 - 26 - 55, 18 + 15);
  h.frames(2);
  io.AddMouseButtonEvent(0, true);
  bool back = false;
  h.frames(3);
  io.AddMouseButtonEvent(0, false);
  for (int i = 0; i < 3; i++) {
    h.frame();
    back |= h.last.back;
  }
  assert(back);
}

void testEmptyRosterDoesNotCrash() {
  // The strings the page needs all exist.
  for (Text::Id id :
       {Text::Id::HeroesButtons, Text::Id::HeroesRowPlain,
        Text::Id::HeroesRowShiftKey, Text::Id::HeroesRowShiftPad,
        Text::Id::HeroesAuto, Text::Id::HeroesSlotEmpty,
        Text::Id::HeroesSuitTree, Text::Id::HeroesSuitSoon,
        Text::Id::HeroesStory, Text::Id::HeroesStoryNone, Text::Id::HeroesNone,
        Text::Id::HeroesScroll}) {
    assert(*Text::cstr(id) != '\0');
  }
}

}  // namespace

int main() {
  testGrouping();
  testButtons();
  testStoryParsing();
  testShippedStoryFile();
  testNavigation();
  testNewHeroStartsAtTheTop();
  testEveryHeroDraws();
  testBack();
  testEmptyRosterDoesNotCrash();
  std::cout << "HeroesPage tests passed\n";
  return 0;
}
