#include "CampMenu.h"

#include <imgui.h>

#include <algorithm>
#include <cassert>

#include "CampStyle.h"
#include "LobbyScreen.h"
#include "Text.h"
#include "UiFonts.h"

namespace CampMenu {

namespace {

using UiFonts::Face;

using namespace CampStyle;

constexpr float BAR_Y = 27.0f, BAR_H = 40.0f;
constexpr float LIST_W = 300.0f;
constexpr float CHOICE = 26.0f, CHOSEN = 41.0f;
// How far under a seat its name starts, in the 1920 x 1080 picture.
constexpr float LABEL_DROP = 20.0f;
constexpr float CHANGE_DROP = 43.0f;  // from a name to the button under it
constexpr float LABEL_HALF = 40.0f;   // half the width of a role under a seat

struct Touch {
  bool lit = false;  // the mouse is on it, or keyboard / pad focus is
  bool focused = false;
};

// A place to press at `at`; what it looks like is drawn by the caller.
Touch place(Item item, ImVec2 at, ImVec2 size, const Input& input,
            Result& result) {
  ImGui::SetCursorScreenPos(at);
  ImGui::PushID(static_cast<int>(item));
  const bool wantsFocus = input.focus && *input.focus == item;
  if (wantsFocus) ImGui::SetKeyboardFocusHere();
  if (ImGui::InvisibleButton("##item", size, ImGuiButtonFlags_EnableNav)) {
    result.pressed = item;
  }
  if (wantsFocus) ImGui::SetItemDefaultFocus();
  Touch t;
  t.focused = ImGui::IsItemFocused();
  t.lit = ImGui::IsItemHovered() || (t.focused && ImGui::GetIO().NavVisible);
  if (t.focused) result.focused = item;
  ImGui::PopID();
  return t;
}

void underline(ImDrawList* dl, float x, float y, float w, ImU32 colour) {
  dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + 3.0f), colour);
}

void topBar(ImDrawList* dl, const Input& input, float width, Result& result) {
  const float middle = BAR_Y + BAR_H * 0.5f;
  float x = LEFT;
  // One word, `pressable` or not; returns where the next one starts.
  auto word = [&](const char* words, float size, ImU32 colour, float gap) {
    const ImVec2 room =
        UiFonts::text(dl, Face::Heading, size, ImVec2(x, middle - size * 0.5f),
                      colour, words);
    const float at = x;
    x += room.x + gap;
    return std::make_pair(at, room.x);
  };
  auto link = [&](Item item, const char* words, float at) {
    const float size = 20.0f;
    const float w = UiFonts::measure(Face::Heading, size, words).x;
    const Touch t = place(item, ImVec2(at - 8.0f, BAR_Y),
                          ImVec2(w + 16.0f, BAR_H), input, result);
    UiFonts::text(dl, Face::Heading, size, ImVec2(at, middle - size * 0.5f),
                  t.lit ? WHITE : SAND, words);
    if (t.lit) underline(dl, at, middle + 14.0f, w, CREAM);
    return w;
  };

  word(Text::cstr(Text::Id::HomeGameName), 32.0f, CREAM, 44.0f);
  const auto home = word(Text::cstr(Text::Id::HomeHere), 20.0f, WHITE, 30.0f);
  underline(dl, home.first, middle + 14.0f, home.second, EMBER);
  x += link(Item::Heroes, Text::cstr(Text::Id::HomeHeroes), x) + 30.0f;
  // The shop is not built: named, dim, and not a button.
  word(Text::cstr(Text::Id::HomeShop), 20.0f, FADED, 8.0f);
  UiFonts::text(dl, Face::Body, 13.0f, ImVec2(x, middle - 6.0f), FADED,
                Text::cstr(Text::Id::HomeShopHint));

  float right = width - RIGHT;
  auto linkBefore = [&](Item item, Text::Id id) {
    const float w = UiFonts::measure(Face::Heading, 20.0f, Text::cstr(id)).x;
    link(item, Text::cstr(id), right - w);
    right -= w + 30.0f;
  };
  if (input.hasQuit) linkBefore(Item::Quit, Text::Id::MenuQuit);
  linkBefore(Item::Settings, Text::Id::MenuSettings);
}

// "Tutorial, Quick play, Ranked: coming later."
std::string laterLine() {
  std::string names;
  for (const LobbyScreen::ModeInfo& m : LobbyScreen::modes()) {
    if (m.live) continue;
    if (!names.empty()) names += ", ";
    names += Text::get(m.label);
  }
  return names.empty() ? ""
                       : Text::fmt(Text::Id::HomeLater, {{"modes", names}});
}

void playColumn(ImDrawList* dl, const Input& input, float height,
                Result& result) {
  // Laid out upward from the bottom, so the list can grow.
  const bool browser = input.choices.size() == 1;
  float bottom = height - 30.0f;
  const std::string later = browser ? "" : laterLine();
  if (!later.empty()) {
    UiFonts::text(dl, Face::Body, 13.0f, ImVec2(LEFT, bottom - 14.0f), FADED,
                  later.c_str());
  }
  bottom -= 24.0f;
  // The line has its own room, so nothing moves when it shows.
  const float lineY = bottom - 34.0f;
  bottom = lineY - 8.0f;

  const ImVec2 playAt(LEFT, bottom - SLAB_H);
  float y = playAt.y - 20.0f;
  for (const CampHome::ChoiceInfo& c : input.choices) {
    if (c.choice != input.chosen) continue;
    y -= UiFonts::measure(Face::Body, 16.0f, Text::cstr(c.hint), LIST_W).y;
    y -= 8.0f;
  }
  for (const CampHome::ChoiceInfo& c : input.choices) {
    y -= c.choice == input.chosen ? CHOSEN + 6.0f : CHOICE + 10.0f;
  }

  for (const CampHome::ChoiceInfo& c : input.choices) {
    const bool chosen = c.choice == input.chosen;
    const float size = chosen ? CHOSEN : CHOICE;
    const float row = size + (chosen ? 6.0f : 10.0f);
    const float w =
        UiFonts::measure(Face::Heading, size, Text::cstr(c.label)).x;
    const Touch t =
        place(itemFor(c.choice), ImVec2(LEFT - 8.0f, y),
              ImVec2(std::max(w + 16.0f, 160.0f), row), input, result);
    UiFonts::text(dl, Face::Heading, size,
                  ImVec2(LEFT, y + (row - size) * 0.5f),
                  chosen || t.lit ? WHITE : SAND, Text::cstr(c.label));
    if (t.lit) {
      dl->AddRectFilled(ImVec2(LEFT - 16.0f, y + 6.0f),
                        ImVec2(LEFT - 12.0f, y + row - 6.0f), EMBER);
    }
    y += row;
    if (chosen) {
      y += UiFonts::text(dl, Face::Body, 16.0f, ImVec2(LEFT, y + 2.0f), CREAM,
                         Text::cstr(c.hint), 0.0f, LIST_W)
               .y +
           8.0f;
    }
  }

  // Play: a slab with a corner cut off.
  const Touch t =
      place(Item::Play, playAt, ImVec2(SLAB_W, SLAB_H), input, result);
  slab(dl, playAt, ImVec2(SLAB_W, SLAB_H), 45.0f,
       Text::cstr(Text::Id::HomePlay), t.lit,
       t.focused && ImGui::GetIO().NavVisible);

  if (!input.line.empty()) {
    const ImVec2 said =
        UiFonts::text(dl, Face::Body, 16.0f, ImVec2(LEFT, lineY + 6.0f),
                      input.problem ? WARNING : CREAM, input.line.c_str());
    if (input.cancel) {
      const char* words = Text::cstr(Text::Id::LobbyDirectCancel);
      const float at = LEFT + said.x + 20.0f;
      const float w = UiFonts::measure(Face::Heading, 18.0f, words).x;
      const Touch c = place(Item::Cancel, ImVec2(at - 8.0f, lineY),
                            ImVec2(w + 16.0f, 30.0f), input, result);
      UiFonts::text(dl, Face::Heading, 18.0f, ImVec2(at, lineY + 5.0f),
                    c.lit ? WHITE : SAND, words);
      underline(dl, at, lineY + 25.0f, w, c.lit ? WHITE : FADED);
    }
  }
}

// Under the hero, who may sit a little off the seat's middle.
ImVec2 labelAt(const Camp::Layout& layout, int seat, const std::string& hero) {
  const Camp::Figure* picture = layout.hero(hero);
  float middle = picture ? picture->x : layout.seatX[seat];
  // Clear of the fire's stones, which the empty log's middle is behind.
  const float stonesEnd = layout.pit.x + layout.pit.w + LABEL_HALF;
  if (middle > layout.pit.x + layout.pit.w / 2 && middle < stonesEnd) {
    middle = stonesEnd;
  }
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  return ImVec2(
      middle * display.x / Camp::PICTURE_W,
      (layout.seatY[seat] + LABEL_DROP) * display.y / Camp::PICTURE_H);
}

// "Change hero" under your own name; your hero is a button for it too.
void changeHero(ImDrawList* dl, const Input& input, Result& result) {
  const YourSeat& you = *input.you;
  const ImVec2 size(108.0f, 27.0f);
  const ImVec2 at(you.label.x - size.x * 0.5f, you.label.y + CHANGE_DROP);
  const Touch t = place(Item::ChangeHero, at, size, input, result);
  // Mouse only: the button above is the keyboard's and pad's way.
  ImGui::SetCursorScreenPos(you.pictureMin);
  ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
  if (ImGui::InvisibleButton("##yourHero",
                             ImVec2(you.pictureMax.x - you.pictureMin.x,
                                    you.pictureMax.y - you.pictureMin.y))) {
    result.pressed = Item::ChangeHero;
  }
  const bool over = ImGui::IsItemHovered();
  ImGui::PopItemFlag();
  static_assert(CHANGE_DROP + 27.0f <= CHANGE_BOTTOM);
  slab(dl, at, size, 18.0f, Text::cstr(Text::Id::HomeChangeHero), t.lit || over,
       t.focused && ImGui::GetIO().NavVisible);

  auto pressed = [](ImGuiKey arrow, ImGuiKey dpad, ImGuiKey stick) {
    return ImGui::IsKeyPressed(arrow, false) ||
           ImGui::IsKeyPressed(dpad, false) ||
           ImGui::IsKeyPressed(stick, false);
  };
  const bool onTopBar = result.focused == Item::Heroes ||
                        result.focused == Item::Settings ||
                        result.focused == Item::Quit;
  if (t.focused && pressed(ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft,
                           ImGuiKey_GamepadLStickLeft)) {
    result.moveFocus = Item::Play;
  } else if (result.focused && !t.focused && !onTopBar &&
             pressed(ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight,
                     ImGuiKey_GamepadLStickRight)) {
    result.moveFocus = Item::ChangeHero;
  }
}

}  // namespace

Item itemFor(CampHome::Choice choice) {
  switch (choice) {
    case CampHome::Choice::Solo:
      return Item::Solo;
    case CampHome::Choice::Training:
      return Item::Training;
    case CampHome::Choice::Direct:
      return Item::Direct;
    case CampHome::Choice::Dungeon:
      return Item::Dungeon;
  }
  assert(false && "every choice has an item");
  return Item::Play;
}

Result draw(const Input& input) {
  assert(!input.choices.empty());
  Result result;
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  if (input.focus) ImGui::SetNavCursorVisible(true);

  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(display);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  // A border would keep the shade off the outermost pixels.
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  // The menu shows its own focus marks.
  ImGui::PushStyleColor(ImGuiCol_NavCursor, IM_COL32(0, 0, 0, 0));
  ImGui::Begin(
      "###CampHome", nullptr,
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
          ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
          ImGuiWindowFlags_NoBringToFrontOnFocus);
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // Shade behind the words, thin enough that the moon still shines through;
  // the crew's side of the picture stays clear.
  const ImU32 none = IM_COL32(8, 8, 18, 0);
  const ImU32 side = IM_COL32(8, 8, 18, 165), mid = IM_COL32(8, 8, 18, 70);
  const ImU32 top = IM_COL32(8, 8, 18, 130);
  dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(260, display.y), side, mid,
                              mid, side);
  dl->AddRectFilledMultiColor(ImVec2(260, 0), ImVec2(500, display.y), mid, none,
                              none, mid);
  dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(display.x, 90), top, top,
                              none, none);

  topBar(dl, input, display.x, result);
  playColumn(dl, input, display.y, result);
  if (input.you) changeHero(dl, input, result);

  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(2);
  return result;
}

void drawCrew(const Camp::Layout& layout,
              const std::array<SeatLabel, Camp::SEATS>& labels) {
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  // The names stand on firelit ground: a little shade under them.
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const ImU32 none = IM_COL32(8, 8, 18, 0), low = IM_COL32(8, 8, 18, 120);
  dl->AddRectFilledMultiColor(ImVec2(0, display.y * 0.80f), display, none, none,
                              low, low);
  for (int i = 0; i < Camp::SEATS; i++) {
    const SeatLabel& label = labels[i];
    if (label.name.empty()) continue;
    const ImVec2 at = labelAt(layout, i, label.hero);
    const float x = at.x;
    float y = at.y;
    // The ground here is as bright and warm as some of the roles' colours.
    for (int k = 0; k < 14; k++) {
      const float out = 2.4f * static_cast<float>(k);
      dl->AddRectFilled(ImVec2(x - 44.0f - out, y + 6.0f - out * 0.6f),
                        ImVec2(x + 44.0f + out, y + 34.0f + out * 0.6f),
                        IM_COL32(8, 8, 18, 10), 14.0f + out);
    }
    const int a = label.dim ? 215 : 255;
    auto faded = [a](ImU32 c) { return withAlpha(c, a); };
    UiFonts::text(dl, Face::Heading, 20.0f, ImVec2(x, y), faded(CREAM),
                  label.name.c_str(), 0.5f);
    // Their hero and role on one line, so the outer seats, which are lowest,
    // still have room for "Change hero".
    y += 22.0f;
    const char* role = Arena::archetypeName(Camp::SEAT_ROLES[i]);
    const float roleW = UiFonts::measure(Face::Body, 14.0f, role).x;
    const float heroW =
        label.hero.empty()
            ? 0.0f
            : UiFonts::measure(Face::Body, 14.0f, label.hero.c_str()).x + 7.0f;
    const float from = x - (heroW + roleW) * 0.5f;
    if (heroW > 0.0f) {
      UiFonts::text(dl, Face::Body, 14.0f, ImVec2(from, y), faded(CREAM),
                    label.hero.c_str());
    }
    UiFonts::text(dl, Face::Body, 14.0f, ImVec2(from + heroW, y),
                  faded(roleColour(Camp::SEAT_ROLES[i])), role);
  }
}

YourSeat yourSeat(const Camp::Layout& layout, int seat,
                  const std::string& hero) {
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const float sx = display.x / Camp::PICTURE_W,
              sy = display.y / Camp::PICTURE_H;
  YourSeat you;
  you.label = labelAt(layout, seat, hero);
  const Camp::Figure* picture = layout.hero(hero);
  const float x = picture ? picture->x : layout.seatX[seat];
  const float foot = picture ? picture->y : layout.seatY[seat];
  const float tall = picture ? picture->height : 200.0f;
  const float half = (picture ? picture->width : 130.0f) * 0.45f;
  you.pictureMin = ImVec2((x - half) * sx, (foot - tall) * sy);
  you.pictureMax = ImVec2((x + half) * sx, foot * sy);
  return you;
}

}  // namespace CampMenu
