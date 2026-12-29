#include "CampPick.h"

#include <algorithm>

#include "CampStyle.h"
#include "CharacterRegistry.h"
#include "UiFonts.h"

namespace CampPick {

namespace {

using namespace CampStyle;
using UiFonts::Face;

// Laid out on the UI's 1280 x 720.
constexpr float ROW_MIDDLE = 820.0f, ROW_Y = 620.0f, TABS_Y = 574.0f;
constexpr float TEXT_W = 248.0f, CHOOSE_Y = 562.0f;

struct Job {
  Text::Id job, moment;
};
Job jobFor(Arena::Archetype role) {
  switch (role) {
    case Arena::Archetype::Defender:
      return {Text::Id::RoleDefenderJob, Text::Id::RoleDefenderMoment};
    case Arena::Archetype::Winger:
      return {Text::Id::RoleWingerJob, Text::Id::RoleWingerMoment};
    case Arena::Archetype::Striker:
      return {Text::Id::RoleStrikerJob, Text::Id::RoleStrikerMoment};
    case Arena::Archetype::Playmaker:
      return {Text::Id::RolePlaymakerJob, Text::Id::RolePlaymakerMoment};
  }
  assert(false && "every role has its text");
  return {Text::Id::RoleDefenderJob, Text::Id::RoleDefenderMoment};
}

struct Touch {
  bool pressed = false, lit = false, focused = false, hovered = false;
};
// A place to press; what it looks like is drawn by the caller.
Touch place(const char* id, ImVec2 at, ImVec2 size, bool takeFocus) {
  ImGui::SetCursorScreenPos(at);
  if (takeFocus) ImGui::SetKeyboardFocusHere();
  Touch t;
  t.pressed = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
  if (takeFocus) ImGui::SetItemDefaultFocus();
  t.focused = ImGui::IsItemFocused();
  t.hovered = ImGui::IsItemHovered();
  t.lit = t.hovered || (t.focused && ImGui::GetIO().NavVisible);
  return t;
}

// A line that is a button. `right`: x is its right edge.
bool link(ImDrawList* dl, const char* id, Face face, float size, ImVec2 at,
          const char* words, bool right = false) {
  const ImVec2 room = UiFonts::measure(face, size, words);
  if (right) at.x -= room.x;
  const Touch t = place(id, ImVec2(at.x - 8.0f, at.y - 6.0f),
                        ImVec2(room.x + 16.0f, room.y + 12.0f), false);
  UiFonts::text(dl, face, size, at, t.lit ? WHITE : SAND, words);
  dl->AddRectFilled(ImVec2(at.x, at.y + room.y + 1.0f),
                    ImVec2(at.x + room.x, at.y + room.y + 2.5f),
                    t.lit ? WHITE : withAlpha(SAND, right ? 0 : 120));
  return t.pressed;
}

void showRole(State& state, int seat) {
  state.seat = seat;
  if (state.step == Step::Hero) {
    state.hero = startOn(seat, state.hero);
    state.focusWas = state.hero;
    state.takeFocus = true;
  }
}

// The words at the left, laid out upward from the button.
void about(ImDrawList* dl, const State& state, const char* locked) {
  const Arena::Archetype role = Camp::SEAT_ROLES[state.seat];
  const char* title = Arena::archetypeName(role);
  const char* heading = nullptr;
  const char* line = nullptr;
  const char* under = nullptr;
  if (state.step == Step::Role) {
    const Job job = jobFor(role);
    line = Text::cstr(job.job);
    heading = Text::cstr(Text::Id::RoleBriefMomentHeading);
    under = Text::cstr(job.moment);
  } else {
    const Arena::KitInfo* kit = Arena::kitInfo(state.hero);
    assert(kit && "only a hero you can play is on show");
    title = kit->name;
    line = kit->title;
    heading = Arena::kitInTheWorks(state.hero)
                  ? Text::cstr(Text::Id::HeroesKitSoon)
                  : kit->passiveName;
    under = Text::cstr(lineFor(state.hero));
  }
  const float bodySize = 14.5f;
  float y = CHOOSE_Y - 22.0f;
  if (locked) {
    y -= UiFonts::measure(Face::Body, bodySize, locked, TEXT_W).y;
    UiFonts::text(dl, Face::Body, bodySize, ImVec2(LEFT, y), WARNING, locked,
                  0.0f, TEXT_W);
    y -= 8.0f;
  }
  y -= UiFonts::measure(Face::Body, bodySize, under, TEXT_W).y;
  UiFonts::text(dl, Face::Body, bodySize, ImVec2(LEFT, y), CREAM, under, 0.0f,
                TEXT_W);
  y -= 25.0f;
  UiFonts::text(dl, Face::Heading, 20.0f, ImVec2(LEFT, y), CREAM, heading);
  y -= 16.0f;
  if (state.step == Step::Hero) {
    y -= 20.0f;
    UiFonts::text(dl, Face::Body, 17.0f, ImVec2(LEFT, y), roleColour(role),
                  Arena::archetypeName(role));
  }
  const ImVec2 lineRoom = UiFonts::measure(Face::Body, 17.0f, line, TEXT_W);
  y -= lineRoom.y + 4.0f;
  UiFonts::text(dl, Face::Body, 17.0f, ImVec2(LEFT, y), SAND, line, 0.0f,
                TEXT_W);
  y -= 74.0f;
  UiFonts::text(dl, Face::Heading, 69.0f, ImVec2(LEFT - 1.0f, y), WHITE, title);
}

// The roles, each under its seat. True when the one on show is taken.
bool roleNames(ImDrawList* dl, State& state, const Context& context,
               Result& result) {
  bool go = false;
  const int before = state.seat;
  int hovered = -1;
  const float width = ImGui::GetIO().DisplaySize.x;
  for (int i = 0; i < Camp::SEATS; i++) {
    const Arena::Archetype role = Camp::SEAT_ROLES[i];
    const bool on = i == before;
    const float x = context.seatX[i] * width;
    ImGui::PushID(i);
    const Touch t =
        place("##role", ImVec2(x - 60.0f, TABS_Y - 4.0f), ImVec2(120.0f, 38.0f),
              state.takeFocus && state.step == Step::Role && on);
    ImGui::PopID();
    if (t.focused) result.focusedSeat = i;
    if (t.hovered) hovered = i;
    // On the role step the mouse or focus arriving is enough to show it.
    const uint32_t id = static_cast<uint32_t>(i) + 1;
    const bool came = (t.focused && state.focusWas != id) ||
                      (t.hovered && state.hoverWas != i);
    if (t.focused && state.step == Step::Role) state.focusWas = id;
    if (!on && (t.pressed || (state.step == Step::Role && came))) {
      showRole(state, i);
    }
    if (t.pressed && !context.taken[i]) go = true;
    UiFonts::text(dl, Face::Heading, on ? 23.0f : 19.0f, ImVec2(x, TABS_Y),
                  on || t.lit ? WHITE : FADED, Arena::archetypeName(role),
                  0.5f);
    if (on) {
      dl->AddRectFilled(ImVec2(x - 40.0f, TABS_Y + 30.0f),
                        ImVec2(x + 40.0f, TABS_Y + 33.0f), roleColour(role));
    }
    if (context.taken[i]) {
      UiFonts::text(dl, Face::Body, 12.0f, ImVec2(x, TABS_Y + 36.0f), FADED,
                    Text::cstr(Text::Id::CharSelRoleTaken), 0.5f);
    }
  }
  state.hoverWas = hovered;
  return go;
}

// One centred row of icons. True when the hero on show is taken.
bool heroRow(ImDrawList* dl, State& state, const Context& context,
             Result& result) {
  const std::vector<Hero> heroes = heroesFor(Camp::SEAT_ROLES[state.seat]);
  const int count = static_cast<int>(heroes.size());
  const Row row = rowFor(count);
  float x = ROW_MIDDLE - row.width(count) * 0.5f;
  bool go = false;
  const uint32_t before = state.hero;
  for (const Hero& hero : heroes) {
    const bool on = hero.id == before;
    ImGui::PushID(static_cast<int>(hero.id));
    const Touch t = place("##hero", ImVec2(x, ROW_Y),
                          ImVec2(row.icon, row.icon), state.takeFocus && on);
    ImGui::PopID();
    if (t.focused) result.focusedHero = hero.id;
    // Keyboard and pad show a hero by reaching it; the mouse by a click.
    // A click brings focus with it, and is a press of its own.
    const bool clicking = ImGui::IsMouseDown(ImGuiMouseButton_Left) ||
                          ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    const bool came = t.focused && state.focusWas != hero.id && !clicking;
    if (t.focused) state.focusWas = hero.id;
    if (!on && (t.pressed || came)) state.hero = hero.id;
    if (on && t.pressed) go = true;
    const float grow = on ? 4.0f : 0.0f, edge = on ? 3.0f : 2.0f;
    ImVec2 a(x - grow, ROW_Y - grow);
    if (context.snap) a = context.snap(a);
    const float side = row.icon + 2 * grow;
    const ImVec2 b(a.x + side, a.y + side);
    const float cut = (b.x - a.x) * 0.2f;
    cutRect(dl, a, b, cut, on ? EMBER_LIT : t.lit ? CREAM : IM_COL32_BLACK);
    const ImVec2 ia(a.x + edge, a.y + edge), ib(b.x - edge, b.y - edge);
    cutRect(dl, ia, ib, cut - edge * 0.4f,
            on ? IM_COL32(128, 62, 36, 255) : IM_COL32(74, 52, 44, 255));
    const ImTextureID icon =
        context.icon ? context.icon(hero.name, side - 2 * edge) : 0;
    if (icon) cutImage(dl, icon, ia, ib, cut - edge * 0.4f);
    UiFonts::text(dl, Face::Body, 12.5f,
                  ImVec2(x + row.icon * 0.5f, ROW_Y + row.icon + 5.0f),
                  on ? WHITE : SAND, hero.name.c_str(), 0.5f);
    x += row.icon + row.gap;
  }
  return go;
}

}  // namespace

std::vector<Hero> heroesFor(Arena::Archetype role) {
  std::vector<Hero> heroes;
  for (const CharacterDefinition& c :
       CharacterRegistry::instance().getAllCharacters()) {
    const Arena::KitInfo* kit = Arena::kitInfo(c.id);
    if (!kit || Arena::crewRole(*kit) != role || !Arena::isOnRoster(c.id)) continue;
    heroes.push_back({c.id, c.name});
  }
  // A hero whose kit is a stand-in is never the one a role starts on.
  std::stable_partition(heroes.begin(), heroes.end(), [](const Hero& h) {
    return !Arena::kitInTheWorks(h.id);
  });
  assert(!heroes.empty() && "every role has someone to play");
  return heroes;
}

uint32_t startOn(int seat, uint32_t mine) {
  assert(seat >= 0 && seat < Camp::SEATS);
  const Arena::KitInfo* kit = Arena::kitInfo(mine);
  if (kit && Arena::isOnRoster(mine) &&
      Arena::crewRole(*kit) == Camp::SEAT_ROLES[seat]) {
    return mine;
  }
  return heroesFor(Camp::SEAT_ROLES[seat]).front().id;
}

Text::Id lineFor(uint32_t hero) {
  switch (hero) {
    case Arena::CharacterId::Isaac:
      return Text::Id::PickIsaac;
    case Arena::CharacterId::Miles:
      return Text::Id::PickMiles;
    case Arena::CharacterId::Volgore:
      return Text::Id::PickVolgore;
    case Arena::CharacterId::Mina:
      return Text::Id::PickMina;
    case Arena::CharacterId::Wade:
      return Text::Id::PickWade;
    case Arena::CharacterId::Valthor:
      return Text::Id::PickValthor;
    case Arena::CharacterId::Judas:
      return Text::Id::PickJudas;
    case Arena::CharacterId::Zephyr:
      return Text::Id::PickZephyr;
    case Arena::CharacterId::Nolan:
      return Text::Id::PickNolan;
    default:
      assert(false && "a hero on the roster has a line on the pick screen");
      return Text::Id::PickVolgore;
  }
}

Result draw(State& state, const Context& context) {
  Result result;
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  if (state.takeFocus) ImGui::SetNavCursorVisible(true);

  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(display);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  // A border would keep the shade off the outermost pixels.
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1.0f);
  ImGui::PushStyleColor(ImGuiCol_NavCursor, IM_COL32(0, 0, 0, 0));
  ImGui::Begin(
      "###CampPick", nullptr,
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
          ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
          ImGuiWindowFlags_NoBringToFrontOnFocus);
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // Shade behind the words, and solid under the icons, where the raised
  // picture has ended.
  const ImU32 none = IM_COL32(10, 8, 16, 0), solid = IM_COL32(10, 8, 16, 255);
  const ImU32 side = IM_COL32(10, 8, 16, 215);
  dl->AddRectFilledMultiColor(ImVec2(0, 0),
                              ImVec2(display.x * 0.38f, display.y), side, none,
                              none, side);
  dl->AddRectFilledMultiColor(ImVec2(0, 540), ImVec2(display.x, 622), none,
                              none, solid, solid);
  dl->AddRectFilled(ImVec2(0, 622), display, solid);

  const bool onRole = state.step == Step::Role;
  UiFonts::text(dl, Face::Heading, 27.0f, ImVec2(LEFT, 33.0f), CREAM,
                Text::cstr(onRole ? Text::Id::PickRole : Text::Id::PickHero));
  const bool backPressed =
      link(dl, "##back", Face::Heading, 20.0f, ImVec2(display.x - RIGHT, 37.0f),
           Text::cstr(Text::Id::HomeBack), true);

  bool go = roleNames(dl, state, context, result);
  // A role pressed on the hero step only shows its heroes.
  if (!onRole) go = heroRow(dl, state, context, result);
  state.takeFocus = false;

  const char* locked = nullptr;
  if (context.taken[state.seat]) {
    locked = Text::cstr(Text::Id::CharSelArchetypeTaken);
  } else if (!onRole && context.locked) {
    locked = context.locked(state.hero);
  }
  about(dl, state, locked);

  const ImVec2 at(LEFT, CHOOSE_Y);
  ImGui::BeginDisabled(locked != nullptr);
  const Touch choose = place("##choose", at, ImVec2(SLAB_W, SLAB_H), false);
  ImGui::EndDisabled();
  slab(dl, at, ImVec2(SLAB_W, SLAB_H), 45.0f, Text::cstr(Text::Id::PickChoose),
       choose.lit && !locked, choose.focused && ImGui::GetIO().NavVisible);
  if (locked) {
    cutRect(dl, at, ImVec2(at.x + SLAB_W, at.y + SLAB_H), SLAB_H * 0.2f,
            IM_COL32(10, 8, 16, 150));
  }
  if (!onRole) {
    result.abilities = link(dl, "##abilities", Face::Body, 16.0f,
                            ImVec2(LEFT, CHOOSE_Y + SLAB_H + 20.0f),
                            Text::cstr(Text::Id::PickAbilities));
  }

  if ((go || choose.pressed) && !locked) {
    if (onRole) {
      state.step = Step::Hero;
      state.hero = startOn(state.seat, state.hero);
      state.takeFocus = true;
      state.focusWas = state.hero;
    } else {
      result.chosen = state.hero;
    }
  } else if (backPressed) {
    result.leave = back(state);
  }

  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(3);
  return result;
}

}  // namespace CampPick
