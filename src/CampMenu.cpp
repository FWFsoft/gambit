#include "CampMenu.h"

#include <imgui.h>

#include <algorithm>
#include <cassert>

#include "LobbyScreen.h"
#include "Text.h"
#include "UiFonts.h"

namespace CampMenu {

namespace {

using UiFonts::Face;

// The camp's own colours: firelight on cream, ember orange for the one thing
// to press.
constexpr ImU32 CREAM = IM_COL32(246, 231, 204, 255);
constexpr ImU32 WHITE = IM_COL32(255, 255, 255, 255);
constexpr ImU32 SAND = IM_COL32(217, 198, 172, 255);
constexpr ImU32 FADED = IM_COL32(217, 198, 172, 190);
constexpr ImU32 EMBER = IM_COL32(242, 118, 46, 255);
constexpr ImU32 EMBER_LIT = IM_COL32(255, 152, 74, 255);
constexpr ImU32 INK = IM_COL32(27, 11, 5, 255);
constexpr ImU32 WARNING = IM_COL32(255, 170, 140, 255);

constexpr float LEFT = 58.0f, RIGHT = 48.0f, BAR_Y = 27.0f, BAR_H = 40.0f;
constexpr float LIST_W = 300.0f, PLAY_W = 206.0f, PLAY_H = 68.0f;
constexpr float CHOICE = 26.0f, CHOSEN = 41.0f;
// How far under a seat its name starts, in the 1920 x 1080 picture.
constexpr float LABEL_DROP = 38.0f;
constexpr float LABEL_HALF = 40.0f;  // half the width of a role under a seat

ImU32 roleColour(Arena::Archetype role) {
  switch (role) {
    case Arena::Archetype::Winger:
      return IM_COL32(111, 240, 214, 255);
    case Arena::Archetype::Defender:
      return IM_COL32(141, 182, 255, 255);
    case Arena::Archetype::Striker:
      return IM_COL32(255, 138, 112, 255);
    case Arena::Archetype::Playmaker:
      return IM_COL32(207, 160, 255, 255);
  }
  return CREAM;
}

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

  const ImVec2 playAt(LEFT, bottom - PLAY_H);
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
      place(Item::Play, playAt, ImVec2(PLAY_W, PLAY_H), input, result);
  const float x0 = playAt.x, y0 = playAt.y, x1 = x0 + PLAY_W, y1 = y0 + PLAY_H;
  const float cut = 14.0f;
  const ImVec2 slab[] = {
      {x0, y0}, {x1, y0}, {x1, y1 - cut}, {x1 - cut, y1}, {x0, y1}};
  dl->AddConvexPolyFilled(slab, 5, t.lit ? EMBER_LIT : EMBER);
  if (t.focused && ImGui::GetIO().NavVisible) {
    const float o = 4.0f;
    const ImVec2 ring[] = {{x0 - o, y0 - o},
                           {x1 + o, y0 - o},
                           {x1 + o, y1 - cut + 2.0f},
                           {x1 - cut + 2.0f, y1 + o},
                           {x0 - o, y1 + o}};
    dl->AddPolyline(ring, 5, CREAM, ImDrawFlags_Closed, 2.0f);
  }
  const float letters = 45.0f;
  const char* play = Text::cstr(Text::Id::HomePlay);
  ImFont* font = UiFonts::pick(Face::Heading, letters);
  const ImVec2 room = font->CalcTextSizeA(letters, FLT_MAX, 0.0f, play);
  dl->AddText(
      font, letters,
      ImVec2(x0 + (PLAY_W - room.x) * 0.5f, y0 + (PLAY_H - room.y) * 0.5f), INK,
      play);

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

  // Shade behind the words; the crew's side of the picture stays clear.
  const ImU32 none = IM_COL32(14, 8, 14, 0);
  const ImU32 side = IM_COL32(14, 8, 14, 205), mid = IM_COL32(14, 8, 14, 120);
  dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(260, display.y), side, mid,
                              mid, side);
  dl->AddRectFilledMultiColor(ImVec2(260, 0), ImVec2(500, display.y), mid, none,
                              none, mid);
  dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(display.x, 115),
                              IM_COL32(14, 8, 14, 185),
                              IM_COL32(14, 8, 14, 185), none, none);

  topBar(dl, input, display.x, result);
  playColumn(dl, input, display.y, result);

  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  return result;
}

void drawCrew(const Camp::Layout& layout,
              const std::array<SeatLabel, Camp::SEATS>& labels) {
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const float sx = display.x / Camp::PICTURE_W,
              sy = display.y / Camp::PICTURE_H;
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  for (int i = 0; i < Camp::SEATS; i++) {
    const SeatLabel& label = labels[i];
    if (label.name.empty()) continue;
    // Under the hero, who may sit a little off the seat's middle.
    const Camp::HeroPicture* hero = layout.hero(label.hero);
    float middle = hero ? hero->x : layout.seatX[i];
    // Clear of the fire's stones, which the empty log's middle is behind.
    const float stonesEnd = layout.stones.x + layout.stones.w + LABEL_HALF;
    if (middle > layout.stones.x + layout.stones.w / 2 && middle < stonesEnd) {
      middle = stonesEnd;
    }
    const float x = middle * sx;
    float y = (layout.seatY[i] + LABEL_DROP) * sy;
    const int a = label.dim ? 215 : 255;
    auto faded = [a](ImU32 c) {
      return (c & ~IM_COL32_A_MASK) |
             (static_cast<ImU32>(a) << IM_COL32_A_SHIFT);
    };
    UiFonts::text(dl, Face::Heading, 20.0f, ImVec2(x, y), faded(CREAM),
                  label.name.c_str(), 0.5f);
    y += 22.0f;
    if (!label.hero.empty()) {
      UiFonts::text(dl, Face::Body, 14.0f, ImVec2(x, y), faded(CREAM),
                    label.hero.c_str(), 0.5f);
      y += 16.0f;
    }
    UiFonts::text(dl, Face::Body, 14.0f, ImVec2(x, y),
                  faded(roleColour(Camp::SEAT_ROLES[i])),
                  Arena::archetypeName(Camp::SEAT_ROLES[i]), 0.5f);
  }
}

}  // namespace CampMenu
