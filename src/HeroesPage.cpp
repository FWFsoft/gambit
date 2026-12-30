#include "HeroesPage.h"

#include <imgui_internal.h>  // SetKeyOwner

#include <algorithm>
#include <cassert>
#include <fstream>
#include <mutex>
#include <sstream>

#include "CampLayout.h"
#include "CampStyle.h"
#include "CharacterRegistry.h"
#include "Logger.h"
#include "Text.h"
#include "UiFonts.h"

namespace HeroesPage {

// ---- Who is listed ---------------------------------------------------------

std::vector<RoleGroup> groups() {
  std::vector<RoleGroup> out;
  const auto& roster = CharacterRegistry::instance().getAllCharacters();
  for (Arena::Archetype role : Camp::SEAT_ROLES) {
    RoleGroup group{role, Arena::archetypeName(role), {}};
    for (const CharacterDefinition& character : roster) {
      const Arena::KitInfo* kit = Arena::kitInfo(character.id);
      const bool listed = Arena::isOnRoster(character.id) ||
                          character.id == Arena::CharacterId::Valthor;
      if (kit && Arena::crewRole(*kit) == role && listed) {
        group.heroes.push_back(character.id);
      }
    }
    // Those you can play first, and of them those with their own kit.
    std::stable_partition(group.heroes.begin(), group.heroes.end(),
                          Arena::isOnRoster);
    std::stable_partition(
        group.heroes.begin(), group.heroes.end(), [](uint32_t id) {
          return Arena::isOnRoster(id) && !Arena::kitInTheWorks(id);
        });
    if (!group.heroes.empty()) out.push_back(std::move(group));
  }
  return out;
}

std::vector<uint32_t> heroOrder() {
  std::vector<uint32_t> out;
  for (const RoleGroup& group : groups()) {
    out.insert(out.end(), group.heroes.begin(), group.heroes.end());
  }
  return out;
}

// ---- Buttons ---------------------------------------------------------------

namespace {
Button buttonFor(const Arena::KitInfo& kit, int slot, SlotKeys::Scheme scheme,
                 bool shiftRow) {
  return {slot,
          SlotKeys::label(slot, scheme, kit.twelveSlot,
                          Arena::hasAutoAttack(kit.characterId)),
          Arena::slotAbility(kit, slot), shiftRow};
}
}  // namespace

Button autoAttack(const Arena::KitInfo& kit, SlotKeys::Scheme scheme) {
  return buttonFor(kit, 0, scheme, false);
}

std::vector<Button> twelveButtons(const Arena::KitInfo& kit,
                                  SlotKeys::Scheme scheme) {
  // The plain row, then the Shift row, in the order the HUD bar shows them
  // (ArenaHud.cpp TWELVE_BOTTOM / TWELVE_TOP): Q W E R D F.
  static const int PLAIN[] = {1, 2, 3, 8, 10, 11};
  static const int SHIFT[] = {5, 6, 7, 12, 13, 14};
  std::vector<Button> out;
  if (kit.twelveSlot) {
    for (int slot : PLAIN) out.push_back(buttonFor(kit, slot, scheme, false));
    for (int slot : SHIFT) out.push_back(buttonFor(kit, slot, scheme, true));
  } else {
    // An older kit: its own slots (LMB, RMB, Q, Shift, E, D), no Shift row.
    for (int slot : {1, 2, 3, 4, 9}) {
      Button b = buttonFor(kit, slot, scheme, false);
      if (b.info) out.push_back(b);
    }
  }
  return out;
}

std::vector<Ability> abilities(const Arena::KitInfo& kit,
                               SlotKeys::Scheme scheme) {
  auto from = [](const Button& b) {
    Ability a;
    a.key = b.key;
    if (b.info) {
      a.name = b.info->name;
      a.description = b.info->description;
      a.cooldownMs = b.info->cooldownMs;
      a.icon = b.info->icon;
    }
    return a;
  };
  std::vector<Ability> all;
  all.push_back({Text::get(Text::Id::HeroesPassive), kit.passiveName,
                 kit.passiveDescription, 0, kit.passiveIcon});
  const std::vector<Button> buttons = twelveButtons(kit, scheme);
  for (const Button& b : buttons) {
    if (!b.shiftRow) all.push_back(from(b));
  }
  all.push_back(from(autoAttack(kit, scheme)));
  for (const Button& b : buttons) {
    if (b.shiftRow) all.push_back(from(b));
  }
  return all;
}

// ---- Stories ---------------------------------------------------------------

std::string storyKey(const std::string& heroName) {
  std::string lower = heroName;
  for (char& c : lower) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return "hero." + lower + ".story";
}

bool Stories::add(const std::string& contents, std::string& error) {
  std::vector<std::pair<std::string, std::string>> entries;
  if (!Text::parse(contents, entries, error)) return false;
  for (auto& [key, value] : entries) values[key] = value;
  return true;
}

std::string Stories::get(const std::string& heroName) const {
  auto it = values.find(storyKey(heroName));
  return it == values.end() ? std::string() : it->second;
}

namespace {

bool readFile(const std::string& path, std::string& out) {
  std::ifstream file(path, std::ios::binary);
  if (!file.is_open()) return false;
  std::stringstream buffer;
  buffer << file.rdbuf();
  out = buffer.str();
  return true;
}

// assets/text/stories/<locale>.txt from the working directory, or from the
// source tree (tests run from the build directory).
bool readStoryFile(const std::string& locale, std::string& out,
                   std::string& path) {
  for (const std::string& dir :
       {std::string("assets/text/stories/"),
        std::string(GAMBIT_SOURCE_DIR) + "/assets/text/stories/"}) {
    path = dir + locale + ".txt";
    if (readFile(path, out)) return true;
  }
  return false;
}

void loadOne(Stories& table, const std::string& locale, bool required) {
  std::string contents, path, error;
  if (!readStoryFile(locale, contents, path)) {
    if (required) {
      Logger::error("Stories: cannot read assets/text/stories/" + locale +
                    ".txt; heroes show no story");
    }
    return;
  }
  if (!table.add(contents, error)) {
    Logger::error("Stories: " + path + ": " + error +
                  "; heroes show no story until it is fixed");
    assert(false && "malformed story file");
    return;
  }
  Logger::info("Stories: loaded " + path);
}

Stories loadStories() {
  Stories table;
  loadOne(table, "en", true);
  const std::string& locale = Text::locale();
  if (locale != "en") loadOne(table, locale, false);
  // A story for nobody is a typo in the key: say so.
  for (const std::string& key : table.keys()) {
    bool known = false;
    for (const CharacterDefinition& c :
         CharacterRegistry::instance().getAllCharacters()) {
      if (storyKey(c.name) == key) known = true;
    }
    if (!known) Logger::error("Stories: " + key + " matches no hero");
  }
  return table;
}

}  // namespace

const Stories& stories() {
  static std::once_flag once;
  static Stories table;
  std::call_once(once, [] { table = loadStories(); });
  return table;
}

// ---- Drawing ---------------------------------------------------------------

namespace {

using namespace CampStyle;
using UiFonts::Face;

// Laid out on the UI's 1280 x 720: the splash is the left half.
constexpr float HALF = 640.0f, TALL = 720.0f;
constexpr float SIDE = 685.0f, WIDE = 550.0f;  // the right half's column
constexpr float ROLES_Y = 26.0f, ROLE_H = 35.0f, ROLE_GAP = 6.4f;
constexpr float FACES_Y = 71.0f, FACE = 67.0f, FACE_GAP = 9.6f;
constexpr float NAME_Y = 145.0f, NAME = 74.0f, TITLE = 22.5f;
constexpr float TABS_Y = 224.0f, TAB_H = 45.0f, TAB = 26.0f;
constexpr float BODY_Y = 283.0f, BODY_END = 620.0f;
constexpr float LORE = 20.0f, LORE_LINE = 29.0f, LORE_GAP = 17.0f;
constexpr int COLUMNS = 7;
constexpr float TILE = 61.0f, KEY = 14.5f, ROW = 85.0f;
constexpr float ABOUT = 15.2f, ABOUT_LINE = 20.0f;
constexpr float SLABS_Y = 634.0f, SLAB = 54.0f, SLAB_GAP = 16.0f;

constexpr ImU32 DARK = IM_COL32(27, 11, 5, 255);    // the page
constexpr ImU32 BROWN = IM_COL32(58, 33, 20, 255);  // things to press
constexpr ImU32 RULE = IM_COL32(91, 58, 40, 255);
constexpr ImU32 PROSE = IM_COL32(235, 217, 188, 255);
constexpr ImU32 QUIET = IM_COL32(194, 169, 139, 255);

// Words with no edge round them, for a plain background.
ImVec2 plain(ImDrawList* dl, Face face, float size, ImVec2 at, ImU32 colour,
             const char* words, float align = 0.0f) {
  const ImVec2 room = UiFonts::measure(face, size, words);
  dl->AddText(UiFonts::pick(face, size), size,
              ImVec2(at.x - room.x * align, at.y), colour, words);
  return room;
}

struct Touch {
  bool pressed = false, lit = false, focused = false, hovered = false;
};
// A place to press; what it looks like is drawn by the caller, the ring that
// shows keyboard and pad focus here.
Touch place(const char* id, ImVec2 at, ImVec2 size, bool takeFocus = false) {
  ImGui::SetCursorScreenPos(at);
  if (takeFocus) ImGui::SetKeyboardFocusHere();
  Touch t;
  t.pressed = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
  if (takeFocus) ImGui::SetItemDefaultFocus();
  t.focused = ImGui::IsItemFocused();
  t.hovered = ImGui::IsItemHovered();
  const bool ringed = t.focused && ImGui::GetIO().NavVisible;
  t.lit = t.hovered || ringed;
  if (ringed) {
    ImGui::GetWindowDrawList()->AddRect(
        ImVec2(at.x - 3, at.y - 3),
        ImVec2(at.x + size.x + 3, at.y + size.y + 3), CREAM, 0.0f, 0, 2.0f);
  }
  return t;
}

bool movedSideways() {
  for (ImGuiKey key :
       {ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_GamepadDpadLeft,
        ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickLeft,
        ImGuiKey_GamepadLStickRight}) {
    if (ImGui::IsKeyDown(key)) return true;
  }
  return false;
}

// Wrapped text with room between its lines. Returns the height it takes.
// `dl` null only measures.
float prose(ImDrawList* dl, float size, float line, ImVec2 at, float wide,
            const std::string& text, float gap) {
  float y = at.y;
  std::istringstream paragraphs(text);
  std::string paragraph;
  bool first = true;
  while (std::getline(paragraphs, paragraph)) {
    if (paragraph.empty()) continue;
    if (!first) y += gap;
    first = false;
    std::istringstream words(paragraph);
    std::string word, row;
    auto put = [&] {
      if (dl) {
        plain(dl, Face::Body, size, ImVec2(at.x, y + (line - size) * 0.5f),
              PROSE, row.c_str());
      }
      y += line;
    };
    while (words >> word) {
      const std::string longer = row.empty() ? word : row + " " + word;
      if (!row.empty() &&
          UiFonts::measure(Face::Body, size, longer.c_str()).x > wide) {
        put();
        row = word;
      } else {
        row = longer;
      }
    }
    if (!row.empty()) put();
  }
  return y - at.y;
}

void drawSplash(ImDrawList* dl, const Context& ctx,
                const CharacterDefinition& hero, Result& result) {
  dl->AddRectFilled(ImVec2(0, 0), ImVec2(HALF, TALL), IM_COL32(15, 7, 4, 255));
  const ImTextureID splash = ctx.splash ? ctx.splash(hero.name, HALF, TALL) : 0;
  if (splash) dl->AddImage(splash, ImVec2(0, 0), ImVec2(HALF, TALL));

  const ImVec2 at(26, 26), size(101, 38);
  const Touch t = place("##back", at, size);
  cutRect(dl, at, ImVec2(at.x + size.x, at.y + size.y), 9.6f,
          t.lit ? BROWN : DARK);
  const float middle = at.y + size.y * 0.5f;
  const ImVec2 arrow[] = {{at.x + 22.4f, middle - 5.6f},
                          {at.x + 16.8f, middle},
                          {at.x + 22.4f, middle + 5.6f}};
  dl->AddPolyline(arrow, 3, EMBER, ImDrawFlags_None, 2.4f);
  plain(dl, Face::Body, 17.0f, ImVec2(at.x + 36, middle - 8.5f), CREAM,
        Text::cstr(Text::Id::HomeBack));
  result.back = t.pressed;
}

void drawRoles(ImDrawList* dl, State& state,
               const std::vector<RoleGroup>& roles, Arena::Archetype on) {
  const float count = static_cast<float>(roles.size());
  const float w = (WIDE - ROLE_GAP * (count - 1)) / count;
  float x = SIDE;
  for (const RoleGroup& role : roles) {
    const bool chosen = role.role == on;
    const ImVec2 at(x, ROLES_Y), end(x + w, ROLES_Y + ROLE_H);
    ImGui::PushID(role.label);
    const Touch t = place("##role", at, ImVec2(w, ROLE_H));
    ImGui::PopID();
    if (t.pressed && !chosen) state.selected = role.heroes.front();
    dl->AddRectFilled(at, end,
                      chosen  ? roleColour(role.role)
                      : t.lit ? RULE
                              : BROWN);
    plain(dl, Face::Body, 17.0f, ImVec2(x + w * 0.5f, ROLES_Y + 9.0f),
          chosen ? INK : roleColour(role.role), role.label, 0.5f);
    x += w + ROLE_GAP;
  }
}

void drawFaces(ImDrawList* dl, State& state, const Context& ctx,
               const RoleGroup& role, bool takeFocus, Result& result) {
  float x = SIDE;
  const uint32_t before = state.selected;
  for (uint32_t id : role.heroes) {
    const CharacterDefinition& hero =
        *CharacterRegistry::instance().getCharacter(id);
    const bool on = id == before;
    ImVec2 at(x, FACES_Y);
    if (ctx.snap) at = ctx.snap(at);
    const ImVec2 end(at.x + FACE, at.y + FACE);
    ImGui::PushID(static_cast<int>(id));
    const Touch t = place("##hero", at, ImVec2(FACE, FACE), takeFocus && on);
    ImGui::PopID();
    if (t.focused) result.focusedHero = id;
    // Keyboard and pad show a hero by stepping along the row; passing through
    // it from above or below does not change who is on show.
    if (t.pressed || (t.focused && movedSideways())) state.selected = id;
    const ImTextureID face = ctx.icon ? ctx.icon(hero.name, FACE) : 0;
    const ImU32 tint =
        on || t.lit ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 178);
    if (face) {
      dl->AddImage(face, at, end, ImVec2(0, 0), ImVec2(1, 1), tint);
    } else {
      dl->AddRectFilled(at, end, BROWN);
      plain(dl, Face::Heading, 30.0f, ImVec2(at.x + FACE * 0.5f, at.y + 18.0f),
            CREAM, hero.name.substr(0, 1).c_str(), 0.5f);
    }
    if (on) {
      dl->AddRect(ImVec2(at.x + 1.6f, at.y + 1.6f),
                  ImVec2(end.x - 1.6f, end.y - 1.6f), EMBER, 0.0f, 0, 3.2f);
    }
    x += FACE + FACE_GAP;
  }
}

void drawTabs(ImDrawList* dl, State& state) {
  dl->AddRectFilled(ImVec2(SIDE, TABS_Y + TAB_H),
                    ImVec2(SIDE + WIDE, TABS_Y + TAB_H + 1.6f), RULE);
  const struct {
    Tab tab;
    Text::Id words;
  } tabs[] = {{Tab::Lore, Text::Id::HeroesLore},
              {Tab::Abilities, Text::Id::HeroesAbilities}};
  const float w = WIDE * 0.5f;
  const Tab before = state.tab;
  float x = SIDE;
  for (const auto& tab : tabs) {
    const bool on = tab.tab == before;
    ImGui::PushID(static_cast<int>(tab.tab));
    const Touch t = place("##tab", ImVec2(x, TABS_Y), ImVec2(w, TAB_H));
    ImGui::PopID();
    if (t.pressed) state.tab = tab.tab;
    plain(dl, Face::Heading, TAB, ImVec2(x + w * 0.5f, TABS_Y + 7.0f),
          on || t.lit ? CREAM : QUIET, Text::cstr(tab.words), 0.5f);
    if (on) {
      dl->AddRectFilled(ImVec2(x, TABS_Y + TAB_H - 4.0f),
                        ImVec2(x + w, TABS_Y + TAB_H), EMBER);
    }
    x += w;
  }
}

// The tiles; returns where the words about the chosen one start.
float drawAbilities(ImDrawList* dl, State& state, const Context& ctx,
                    const std::vector<Ability>& list) {
  const float step = WIDE / COLUMNS;
  const int before = state.ability;
  for (int i = 0; i < static_cast<int>(list.size()); i++) {
    const Ability& a = list[static_cast<size_t>(i)];
    ImVec2 at(SIDE + step * (static_cast<float>(i % COLUMNS) + 0.5f) - TILE / 2,
              BODY_Y + ROW * static_cast<float>(i / COLUMNS));
    if (ctx.snap) at = ctx.snap(at);
    const ImVec2 end(at.x + TILE, at.y + TILE);
    ImGui::PushID(i);
    const Touch t = place("##ability", at, ImVec2(TILE, TILE));
    ImGui::PopID();
    // Reaching one, or the mouse on it, describes it.
    if (t.hovered || t.focused) state.ability = i;
    const bool on = i == before;
    dl->AddRectFilled(at, end, BROWN);
    const ImTextureID icon =
        a.icon && ctx.picture ? ctx.picture(a.icon, TILE, TILE) : 0;
    if (icon) {
      dl->AddImage(icon, at, end);
    } else if (a.name) {
      // No icon drawn yet: the start of its name.
      plain(dl, Face::Heading, 27.0f, ImVec2(at.x + TILE / 2, at.y + 17.0f),
            QUIET, std::string(a.name).substr(0, 2).c_str(), 0.5f);
    }
    if (on) {
      dl->AddRect(ImVec2(at.x + 1.6f, at.y + 1.6f),
                  ImVec2(end.x - 1.6f, end.y - 1.6f), EMBER, 0.0f, 0, 3.2f);
    }
    plain(dl, Face::Body, KEY, ImVec2(at.x + TILE / 2, end.y + 3.0f),
          on ? EMBER_LIT : SAND, a.key.c_str(), 0.5f);
  }
  const size_t rows = (list.size() + COLUMNS - 1) / COLUMNS;
  return BODY_Y + ROW * static_cast<float>(rows) + 4.0f;
}

// Where the tiles will be, and why there are none.
void drawKitSoon(ImDrawList* dl) {
  const float step = WIDE / COLUMNS;
  for (int i = 0; i < COLUMNS * 2; i++) {
    const ImVec2 at(
        SIDE + step * (static_cast<float>(i % COLUMNS) + 0.5f) - TILE / 2,
        BODY_Y + ROW * static_cast<float>(i / COLUMNS));
    dl->AddRectFilled(at, ImVec2(at.x + TILE, at.y + TILE),
                      withAlpha(BROWN, 130));
  }
  const float y = BODY_Y + ROW * 2 + 24.0f, middle = SIDE + WIDE * 0.5f;
  plain(dl, Face::Heading, 25.6f, ImVec2(middle, y), QUIET,
        Text::cstr(Text::Id::HeroesKitSoon), 0.5f);
  plain(dl, Face::Body, 16.0f, ImVec2(middle, y + 36.0f), QUIET,
        Text::cstr(Text::Id::HeroesKitSoonNote), 0.5f);
}

// Text that scrolls when it does not fit (a translation, a long story).
void drawText(State& state, float top, float size, float line, float gap,
              const std::string& text, Result& result) {
  const float room = BODY_END - top;
  ImGui::SetCursorScreenPos(ImVec2(SIDE, top));
  ImGui::BeginChild("##text", ImVec2(WIDE + 24.0f, room), ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav);
  if (state.shown != state.selected || state.shownTab != state.tab) {
    ImGui::SetScrollY(0.0f);
  }
  // The page keys are ours, or Dear ImGui's navigation also moves focus.
  const ImGuiID owner = ImGui::GetID("##pageKeys");
  ImGui::SetKeyOwner(ImGuiKey_PageDown, owner);
  ImGui::SetKeyOwner(ImGuiKey_PageUp, owner);
  auto turn = [&](ImGuiKey key, ImGuiKey pad, float way) {
    if (ImGui::IsKeyPressed(key) || ImGui::IsKeyPressed(pad)) {
      ImGui::SetScrollY(ImGui::GetScrollY() + way * room * 0.85f);
    }
  };
  turn(ImGuiKey_PageDown, ImGuiKey_GamepadR1, 1);
  turn(ImGuiKey_PageUp, ImGuiKey_GamepadL1, -1);
  const float height = prose(ImGui::GetWindowDrawList(), size, line,
                             ImGui::GetCursorScreenPos(), WIDE, text, gap);
  ImGui::Dummy(ImVec2(WIDE, height));
  result.textScroll = ImGui::GetScrollY();
  result.textRoom = ImGui::GetScrollMaxY();
  ImGui::EndChild();
}

// One of the two big buttons. `locked`: why it cannot be pressed.
bool slabButton(ImDrawList* dl, const char* id, float x, const char* words,
                ImU32 colour, ImU32 lit, const char* locked) {
  const float w = (WIDE - SLAB_GAP) * 0.5f;
  const ImVec2 at(x, SLABS_Y), end(x + w, SLABS_Y + SLAB);
  const Touch t = place(id, at, ImVec2(w, SLAB));
  cutRect(dl, at, end, 11.0f, locked ? BROWN : t.lit ? lit : colour);
  const float middle = x + w * 0.5f;
  if (locked) {
    plain(dl, Face::Heading, 24.0f, ImVec2(middle, SLABS_Y + 6.0f), QUIET,
          words, 0.5f);
    plain(dl, Face::Body, 13.0f, ImVec2(middle, SLABS_Y + 33.0f), QUIET, locked,
          0.5f);
  } else {
    plain(dl, Face::Heading, 27.0f, ImVec2(middle, SLABS_Y + 12.0f), INK, words,
          0.5f);
  }
  return t.pressed && !locked;
}

}  // namespace

Result draw(State& state, const Context& ctx, ImVec2 display) {
  Result result;
  const Stories& stories = ctx.stories ? *ctx.stories : HeroesPage::stories();
  const std::vector<RoleGroup> roles = groups();
  const std::vector<uint32_t> order = heroOrder();
  assert(!order.empty() && "every role has someone to play");
  if (std::find(order.begin(), order.end(), state.selected) == order.end()) {
    state.selected = order.front();
  }
  const uint32_t before = state.selected;
  const CharacterDefinition& hero =
      *CharacterRegistry::instance().getCharacter(before);
  const Arena::KitInfo& kit = *Arena::kitInfo(before);
  const Arena::Archetype seat = Arena::crewRole(kit);
  const bool firstFrame = state.firstFrame;
  state.firstFrame = false;
  if (firstFrame) ImGui::SetNavCursorVisible(true);

  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(display);
  if (firstFrame) ImGui::SetNextWindowFocus();  // above the home menu
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, DARK);
  ImGui::PushStyleColor(ImGuiCol_NavCursor, IM_COL32(0, 0, 0, 0));
  ImGui::Begin("###HeroesPage", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                   ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoScrollWithMouse |
                   ImGuiWindowFlags_NoSavedSettings);
  ImDrawList* dl = ImGui::GetWindowDrawList();

  drawSplash(dl, ctx, hero, result);
  drawRoles(dl, state, roles, seat);
  for (const RoleGroup& role : roles) {
    if (role.role == seat) {
      drawFaces(dl, state, ctx, role, firstFrame, result);
    }
  }

  std::string name = hero.name;
  for (char& c : name) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  plain(dl, Face::Heading, NAME, ImVec2(SIDE - 1.0f, NAME_Y - 4.0f), CREAM,
        name.c_str());
  plain(dl, Face::Body, TITLE, ImVec2(SIDE + WIDE, NAME_Y + 24.0f),
        roleColour(seat), kit.title, 1.0f);

  drawTabs(dl, state);
  const bool turned = state.shown != before || state.shownTab != state.tab;
  if (state.tab == Tab::Lore) {
    std::string story = stories.get(hero.name);
    if (story.empty()) story = Text::get(Text::Id::HeroesStoryNone);
    drawText(state, BODY_Y, LORE, LORE_LINE, LORE_GAP, story, result);
  } else if (Arena::kitInTheWorks(before)) {
    drawKitSoon(dl);
  } else {
    if (turned) state.ability = 0;
    const std::vector<Ability> list = abilities(kit, ctx.scheme);
    const int shown = state.ability;
    assert(shown >= 0 && shown < static_cast<int>(list.size()));
    const float top = drawAbilities(dl, state, ctx, list);
    const Ability& a = list[static_cast<size_t>(shown)];
    const char* title = a.name ? a.name : Text::cstr(Text::Id::HeroesSlotEmpty);
    const ImVec2 room =
        plain(dl, Face::Heading, 25.6f, ImVec2(SIDE, top), EMBER_LIT, title);
    if (a.cooldownMs >= 1000.0f) {
      plain(dl, Face::Body, ABOUT, ImVec2(SIDE + room.x + 10.0f, top + 9.0f),
            QUIET,
            Text::fmt(Text::Id::CharSelCooldown,
                      {{"seconds", Text::num(a.cooldownMs / 1000.0f, 0)}})
                .c_str());
    }
    drawText(state, top + 31.0f, ABOUT, ABOUT_LINE, 0.0f,
             a.description ? a.description : "", result);
  }
  state.shown = before;
  state.shownTab = state.tab;

  if (slabButton(dl, "##tutorial", SIDE, Text::cstr(Text::Id::LobbyTutorial),
                 EMBER, EMBER_LIT,
                 ctx.tutorialLocked ? ctx.tutorialLocked(before)
                                    : Text::cstr(Text::Id::HeroesLater))) {
    result.tutorial = before;
  }
  const char* locked = !Arena::isOnRoster(before)
                           ? Text::cstr(Text::Id::HeroesNotPlayable)
                       : ctx.practiceLocked ? ctx.practiceLocked(before)
                                            : nullptr;
  if (slabButton(dl, "##practice", SIDE + (WIDE + SLAB_GAP) * 0.5f,
                 Text::cstr(Text::Id::HeroesPractice), CREAM, WHITE, locked)) {
    result.practice = before;
  }

  ImGui::End();
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(3);
  return result;
}

}  // namespace HeroesPage
