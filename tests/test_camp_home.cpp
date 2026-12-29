// The camp home screen (include/CampHome.h, CampLayout.h, CampMenu.h): its
// files, who sits where, the fire's flicker, and keyboard / pad / mouse on the
// menu with a bare ImGui context and no window.
#undef NDEBUG
#include <imgui.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include "CampHome.h"
#include "CampLayout.h"
#include "CampMenu.h"
#include "CampPick.h"
#include "CharacterRegistry.h"

using namespace CampHome;
using CampMenu::Item;
namespace Id = Arena::CharacterId;

namespace {

constexpr int WINGER = 0, DEFENDER = 1, STRIKER = 2, PLAYMAKER = 3;

std::string readFile(const std::string& path) {
  std::ifstream in(path);
  assert(in.good());
  std::stringstream all;
  all << in.rdbuf();
  return all.str();
}

Camp::Layout shipped() {
  Camp::Layout layout;
  std::string error;
  const bool ok =
      Camp::parse(readFile("assets/home/camp.txt"),
                  readFile("assets/home/heroes.txt"), layout, error);
  if (!ok) std::cerr << error << "\n";
  assert(ok);
  return layout;
}

void testShippedLayout() {
  const Camp::Layout layout = shipped();
  assert(!layout.bulbs.empty() && !layout.rocks.empty());
  // Seats run left to right, with the fire between the middle two.
  assert(std::is_sorted(layout.seatX.begin(), layout.seatX.end()));
  assert(layout.seatX[DEFENDER] < layout.fireX &&
         layout.fireX < layout.seatX[STRIKER]);

  std::vector<Camp::Figure> all = layout.heroes;
  all.insert(all.end(), layout.props.begin(), layout.props.end());
  all.insert(all.end(), layout.emptySeat.begin(), layout.emptySeat.end());
  for (const Camp::Figure& f : all) {
    assert(std::filesystem::exists("assets/home/" + f.file + ".png"));
    assert(std::filesystem::exists("assets/home/" + f.file + "_n.jpg"));
    // It touches the ground near its lowest point, not halfway up.
    for (float g : f.ground) assert(g > 0.6f && g <= 1.0f);
  }
  for (const Camp::Figure& h : layout.heroes) {
    // Each picture belongs to a hero, and stands at that hero's own seat.
    const auto& all = CharacterRegistry::instance().getAllCharacters();
    const auto hero = std::find_if(all.begin(), all.end(), [&](const auto& c) {
      return h.name == c.name;
    });
    assert(hero != all.end());
    const Arena::KitInfo* kit = Arena::kitInfo(hero->id);
    assert(kit);
    const int seat = Camp::seatOf(Arena::crewRole(*kit));
    assert(std::abs(h.x - layout.seatX[seat]) < 100.0f);
  }
  // Everyone who can be played has a picture there, and so do the CPU crew.
  for (const auto& c : CharacterRegistry::instance().getAllCharacters()) {
    if (Arena::isOnRoster(c.id)) assert(layout.hero(c.name));
  }
  for (uint32_t id : CPU_HEROES) {
    assert(layout.hero(CharacterRegistry::instance().getCharacter(id)->name));
  }
}

void testBadLayouts() {
  const std::string camp = readFile("assets/home/camp.txt");
  Camp::Layout out;
  std::string error;
  assert(!Camp::parse("", "", out, error) && !error.empty());
  assert(!Camp::parse(camp + "\nmoon 1 2\n", "", out, error));
  assert(!Camp::parse(camp + "\nbulb 1 2 3\n", "", out, error));  // too many
  std::string line = "  ground";
  for (int i = 0; i < Camp::GROUND_POINTS; i++) line += " 0.95";
  const std::string body = "  at 1 2\n  size 3 4\n  thick 5\n";
  const std::string mina = "hero Mina\n" + body + line + "\n";
  assert(Camp::parse(camp, "# note\n\n" + mina, out, error));
  assert(out.heroes.size() == 1 && out.hero("Mina") && !out.hero("Wade"));
  assert(out.hero("Mina")->file == "heroes/Mina");
  assert(!Camp::parse(camp, mina + mina, out, error));              // twice
  assert(!Camp::parse(camp, body, out, error));                     // nobody's
  assert(!Camp::parse(camp, "hero Wade\n" + body, out, error));     // no ground
  assert(!Camp::parse(camp, mina + "  ground 0.9\n", out, error));  // too few
  assert(!Camp::parse(camp, mina + "  hat 1\n", out, error));
  assert(out.heroes.size() == 1);  // a bad file leaves the last good one
}

void testChoices() {
  HomeScreen::Platform desktop, browser;
  browser.browser = true;
  const auto list = choices(desktop);
  assert(list.size() == 3 && list[0].choice == Choice::Solo &&
         list[1].choice == Choice::Training &&
         list[2].choice == Choice::Direct);
  // The browser has only the dungeon on its in-page server.
  assert(choices(browser).size() == 1 &&
         choices(browser)[0].choice == Choice::Dungeon);
  assert(startingChoice(browser, true, true) == Choice::Dungeon);
  assert(startingChoice(desktop, true, false) == Choice::Solo);
  assert(startingChoice(desktop, true, true) == Choice::Direct);
  assert(startingChoice(desktop, false, false) == Choice::Direct);
}

void testCrew() {
  // Solo: you in your role, CPU heroes in the rest.
  auto s = crew(Id::Wade, Choice::Solo, {});
  assert(s[STRIKER].who == Who::You && s[STRIKER].hero == Id::Wade);
  assert(s[WINGER].who == Who::Cpu && s[WINGER].hero == Id::Isaac);
  assert(s[DEFENDER].hero == Id::Volgore && s[PLAYMAKER].hero == Id::Zephyr);
  // Other humans are not part of a run on your own machine.
  s = crew(Id::Wade, Choice::Solo, {{"Player 2", Id::Zephyr}});
  assert(s[PLAYMAKER].who == Who::Cpu);

  // Training: you alone.
  s = crew(Id::Volgore, Choice::Training, {{"Player 2", Id::Zephyr}});
  assert(s[DEFENDER].who == Who::You);
  for (int i : {WINGER, STRIKER, PLAYMAKER}) assert(s[i].who == Who::Nobody);

  // Direct: the others in their hero's seat, open ones after.
  s = crew(Id::Volgore, Choice::Direct, {{"Player 2", Id::Zephyr}});
  assert(s[PLAYMAKER].who == Who::Player && s[PLAYMAKER].name == "Player 2" &&
         s[PLAYMAKER].hero == Id::Zephyr);
  assert(s[WINGER].who == Who::Open && s[STRIKER].who == Who::Open);
  // Not picked yet, or your role: the first free seat, no hero shown.
  s = crew(Id::Volgore, Choice::Direct,
           {{"Player 2", 0}, {"Player 3", Id::Volgore}});
  assert(s[WINGER].name == "Player 2" && s[WINGER].hero == 0);
  assert(s[STRIKER].name == "Player 3" && s[STRIKER].hero == 0);
  // More than there are seats: dropped.
  s = crew(Id::Volgore, Choice::Direct,
           {{"a", 0}, {"b", 0}, {"c", 0}, {"d", 0}});
  assert(s[WINGER].name == "a" && s[STRIKER].name == "b" &&
         s[PLAYMAKER].name == "c");
}

void testYourHero() {
  assert(yourHero(Id::Mina) == Id::Mina);
  // No last run, a made-up id, or a hero not on the roster: the default.
  assert(yourHero(0) == DEFAULT_HERO && yourHero(9999) == DEFAULT_HERO);
  assert(yourHero(static_cast<uint32_t>(-1)) == DEFAULT_HERO);
  assert(Arena::isOnRoster(DEFAULT_HERO));
}

void testFlicker() {
  // The fire moves the whole time, and its light trembles without flashing:
  // it never swings by more than a fifth, whatever the moment.
  float low = 1, high = 0, dim = 10, bright = 0;
  for (float t = 0; t < 120.0f; t += 1.0f / 60.0f) {
    const float f = fireHeight(t);
    assert(f >= 0.0f && f <= 1.0f);
    low = std::min(low, f);
    high = std::max(high, f);
    dim = std::min(dim, firelight(t));
    bright = std::max(bright, firelight(t));
  }
  assert(high - low > 0.8f);
  assert(bright > dim && bright / dim < 1.2f);
}

// ---- The menu ----------------------------------------------------------

struct Harness {
  ImGuiContext* ctx;
  CampMenu::Input input;
  CampMenu::Result last;
  std::optional<Item> pressed;

  Harness() {
    ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 720);
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    io.ConfigFlags |=
        ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    unsigned char* px;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
    input.choices = choices(HomeScreen::Platform{});
    focus(Item::Play);
  }
  ~Harness() { ImGui::DestroyContext(ctx); }

  void frames(int n) {
    for (int i = 0; i < n; i++) {
      ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
      ImGui::NewFrame();
      last = CampMenu::draw(input);
      input.focus = last.moveFocus;
      if (last.pressed) pressed = last.pressed;
      ImGui::Render();
    }
  }
  void focus(Item item) {
    input.focus = item;
    frames(4);
  }
  std::optional<Item> press(ImGuiKey key) {
    pressed.reset();
    ImGui::GetIO().AddKeyEvent(key, true);
    frames(3);
    ImGui::GetIO().AddKeyEvent(key, false);
    frames(3);
    return pressed;
  }
  std::optional<Item> click(float x, float y) {
    pressed.reset();
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(x, y);
    frames(2);
    io.AddMouseButtonEvent(0, true);
    frames(2);
    io.AddMouseButtonEvent(0, false);
    frames(2);
    return pressed;
  }
};

void testKeyboard() {
  Harness h;
  assert(h.last.focused && *h.last.focused == Item::Play);
  assert(h.press(ImGuiKey_Enter) == Item::Play);
  // Up from Play walks the choices, bottom to top, then the top bar.
  h.press(ImGuiKey_UpArrow);
  assert(*h.last.focused == Item::Direct);
  assert(h.press(ImGuiKey_Enter) == Item::Direct);
  h.press(ImGuiKey_UpArrow);
  assert(*h.last.focused == Item::Training);
  h.press(ImGuiKey_UpArrow);
  assert(*h.last.focused == Item::Solo);
  h.press(ImGuiKey_UpArrow);
  assert(*h.last.focused == Item::Heroes);
  h.press(ImGuiKey_RightArrow);
  assert(*h.last.focused == Item::Settings);
  h.press(ImGuiKey_RightArrow);
  assert(*h.last.focused == Item::Quit);
  h.focus(Item::Settings);
  assert(*h.last.focused == Item::Settings);
}

void testPad() {
  Harness h;
  h.press(ImGuiKey_GamepadDpadUp);
  assert(*h.last.focused == Item::Direct);
  h.press(ImGuiKey_GamepadDpadDown);
  assert(*h.last.focused == Item::Play);
  assert(h.press(ImGuiKey_GamepadFaceDown) == Item::Play);
}

void testMouseAndCancel() {
  Harness h;
  // The Play slab, wherever the list above it ends.
  assert(h.click(150, 590) == Item::Play);
  // An empty part of the picture is not a button.
  assert(!h.click(900, 400));
  // While an attempt is out there is a Cancel, reached from Play.
  h.input.line = "Reaching my-host...";
  h.input.cancel = true;
  h.focus(Item::Play);
  h.press(ImGuiKey_DownArrow);
  assert(*h.last.focused == Item::Cancel);
  assert(h.press(ImGuiKey_Enter) == Item::Cancel);
}

void testBrowserMenu() {
  Harness h;
  HomeScreen::Platform browser;
  browser.browser = true;
  h.input.choices = choices(browser);
  h.input.chosen = Choice::Dungeon;
  h.input.hasQuit = false;
  h.focus(Item::Settings);
  h.press(ImGuiKey_RightArrow);
  assert(*h.last.focused == Item::Settings);  // no Quit to go to
  h.focus(Item::Play);
  assert(h.press(ImGuiKey_Enter) == Item::Play);
}

void testChangeHero() {
  Harness h;
  const Camp::Layout layout = shipped();
  // Whoever you are, the button is on the screen.
  for (const Camp::Figure& hero : layout.heroes) {
    const auto& all = CharacterRegistry::instance().getAllCharacters();
    const auto it = std::find_if(all.begin(), all.end(), [&](const auto& c) {
      return c.name == hero.name;
    });
    const int seat = Camp::seatOf(Arena::crewRole(*Arena::kitInfo(it->id)));
    const float top = CampMenu::yourSeat(layout, seat, hero.name).label.y;
    assert(top + CampMenu::CHANGE_BOTTOM < 720.0f);
  }
  h.input.you = CampMenu::yourSeat(layout, STRIKER, "Wade");
  h.focus(Item::Play);
  // Right of Play, under your own name; and your hero is a button for it.
  h.press(ImGuiKey_RightArrow);
  assert(*h.last.focused == Item::ChangeHero);
  assert(h.press(ImGuiKey_Enter) == Item::ChangeHero);
  h.press(ImGuiKey_LeftArrow);
  assert(*h.last.focused == Item::Play);
  const CampMenu::YourSeat& you = *h.input.you;
  assert(h.click((you.pictureMin.x + you.pictureMax.x) * 0.5f,
                 (you.pictureMin.y + you.pictureMax.y) * 0.5f) ==
         Item::ChangeHero);
}

// ---- Choosing a hero ---------------------------------------------------

void testPickRules() {
  for (int seat = 0; seat < Camp::SEATS; seat++) {
    const auto heroes = CampPick::heroesFor(Camp::SEAT_ROLES[seat]);
    // Only those you can play, and each has its line and its icon.
    assert(!heroes.empty());
    for (const auto& hero : heroes) {
      assert(Arena::isOnRoster(hero.id));
      assert(!Text::get(CampPick::lineFor(hero.id)).empty());
      assert(
          std::filesystem::exists("assets/home/icons/" + hero.name + ".jpg"));
    }
  }
  assert(CampPick::startOn(STRIKER, Id::Wade) == Id::Wade);
  // Nolan sits with the Playmakers, whatever his stand-in kit is, and the
  // role still starts on Zephyr.
  assert(CampPick::startOn(PLAYMAKER, Id::Nolan) == Id::Nolan);
  assert(CampPick::startOn(PLAYMAKER, Id::Wade) == Id::Zephyr);
  assert(crew(Id::Nolan, Choice::Solo, {})[PLAYMAKER].hero == Id::Nolan);
  assert(crew(Id::Nolan, Choice::Solo, {})[STRIKER].hero == Id::Mina);
  assert(Arena::kitInfo(CampPick::startOn(WINGER, Id::Wade))->archetype ==
         Arena::Archetype::Winger);

  // One row whatever the roster grows to: full size to ten, then it shrinks.
  assert(CampPick::rowFor(1).icon == CampPick::ICON);
  assert(CampPick::rowFor(10).icon == CampPick::ICON);
  for (int count : {11, 16, 24}) {
    const CampPick::Row row = CampPick::rowFor(count);
    assert(row.icon < CampPick::ICON);
    assert(row.width(count) <= CampPick::ROW_ROOM + 0.1f);
  }

  // Back goes a step at a time.
  CampPick::State state = CampPick::open(Id::Zephyr);
  assert(state.seat == PLAYMAKER && state.step == CampPick::Step::Role);
  state.step = CampPick::Step::Hero;
  assert(!CampPick::back(state) && state.step == CampPick::Step::Role);
  assert(CampPick::back(state));
}

struct PickHarness {
  Harness base;  // the ImGui context
  CampPick::State state;
  CampPick::Context context;
  CampPick::Result last;
  uint32_t chosen = 0;
  bool left = false;

  explicit PickHarness(uint32_t mine) : state(CampPick::open(mine)) {
    const Camp::Layout layout = shipped();
    for (int i = 0; i < Camp::SEATS; i++) {
      context.seatX[i] = layout.seatX[i] / Camp::PICTURE_W;
    }
    frames(4);
  }
  void frames(int n) {
    for (int i = 0; i < n; i++) {
      ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
      ImGui::NewFrame();
      last = CampPick::draw(state, context);
      if (last.chosen) chosen = last.chosen;
      left = left || last.leave;
      ImGui::Render();
    }
  }
  void press(ImGuiKey key) {
    ImGui::GetIO().AddKeyEvent(key, true);
    frames(3);
    ImGui::GetIO().AddKeyEvent(key, false);
    frames(3);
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
};

void testPickByKeysAndPad() {
  for (const bool pad : {false, true}) {
    const ImGuiKey left = pad ? ImGuiKey_GamepadDpadLeft : ImGuiKey_LeftArrow;
    const ImGuiKey right =
        pad ? ImGuiKey_GamepadDpadRight : ImGuiKey_RightArrow;
    const ImGuiKey yes = pad ? ImGuiKey_GamepadFaceDown : ImGuiKey_Enter;
    PickHarness h(Id::Volgore);
    assert(h.last.focusedSeat == DEFENDER);
    h.press(right);
    assert(h.state.seat == STRIKER && h.state.step == CampPick::Step::Role);
    assert(!h.chosen);
    h.press(yes);
    assert(h.state.step == CampPick::Step::Hero);
    assert(h.last.focusedHero == h.state.hero);
    const uint32_t first = h.state.hero;
    h.press(right);
    assert(h.state.hero != first && h.state.hero == h.last.focusedHero);
    const uint32_t second = h.state.hero;
    h.press(left);
    assert(h.state.hero == first);
    h.press(right);
    h.press(yes);
    assert(h.chosen == second);
  }
}

void testPickByMouse() {
  PickHarness h(Id::Volgore);
  // Pressing a role goes to its heroes, and pressing a hero shows them.
  h.click(h.context.seatX[STRIKER] * 1280.0f, 590);
  assert(h.state.step == CampPick::Step::Hero && h.state.seat == STRIKER);
  const auto heroes = CampPick::heroesFor(Arena::Archetype::Striker);
  const int count = static_cast<int>(heroes.size());
  const CampPick::Row row = CampPick::rowFor(count);
  auto middleOf = [&](int i) {
    return 820.0f - row.width(count) * 0.5f + row.icon * 0.5f +
           static_cast<float>(i) * (row.icon + row.gap);
  };
  h.click(middleOf(2), 655);
  assert(h.state.hero == heroes[2].id && !h.chosen);
  h.click(150, 595);  // Choose
  assert(h.chosen == heroes[2].id);

  // Another player's role can be looked at, not taken.
  PickHarness taken(Id::Volgore);
  taken.context.taken[WINGER] = true;
  taken.click(taken.context.seatX[WINGER] * 1280.0f, 590);
  assert(taken.state.step == CampPick::Step::Role);
  taken.click(150, 595);
  assert(taken.state.step == CampPick::Step::Role && !taken.chosen);
}

}  // namespace

int main() {
  testShippedLayout();
  testBadLayouts();
  testChoices();
  testCrew();
  testYourHero();
  testFlicker();
  testKeyboard();
  testPad();
  testMouseAndCancel();
  testChangeHero();
  testPickRules();
  testPickByKeysAndPad();
  testPickByMouse();
  testBrowserMenu();
  std::cout << "CampHome tests passed\n";
  return 0;
}
