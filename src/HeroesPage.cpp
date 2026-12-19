#include "HeroesPage.h"

#include <imgui_internal.h>  // SetKeyOwner

#include <algorithm>
#include <cassert>
#include <fstream>
#include <mutex>
#include <sstream>

#include "CharacterRegistry.h"
#include "Logger.h"
#include "Text.h"

namespace HeroesPage {

// ---- Who is listed ---------------------------------------------------------

std::vector<RoleGroup> groups() {
  std::vector<RoleGroup> out;
  const auto& roster = CharacterRegistry::instance().getAllCharacters();
  for (Arena::Archetype role : Arena::CREW_ROLES) {
    RoleGroup group{role, Arena::archetypeName(role), {}};
    for (const CharacterDefinition& character : roster) {
      const Arena::KitInfo* kit = Arena::kitInfo(character.id);
      if (kit && kit->archetype == role && Arena::isOnRoster(character.id)) {
        group.heroes.push_back(character.id);
      }
    }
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

constexpr ImU32 ACCENT = IM_COL32(70, 200, 255, 255);
constexpr ImU32 GOLD = IM_COL32(255, 220, 128, 255);
const ImVec4 DIM(0.70f, 0.74f, 0.82f, 1.0f);

ImU32 withAlpha(ImU32 c, int a) {
  return (c & 0x00FFFFFF) | (static_cast<ImU32>(a) << 24);
}

// A portrait square: the art, or the hero's colour when there is none.
void drawPortrait(ImDrawList* dl, const Context& ctx,
                  const CharacterDefinition& hero, ImVec2 lo, float size) {
  const ImVec2 hi(lo.x + size, lo.y + size);
  const ImTextureID tex =
      ctx.texture ? ctx.texture(hero.getCharacterPortraitPath()) : 0;
  if (tex) {
    dl->AddImage(tex, lo, hi);
  } else {
    dl->AddRectFilled(lo, hi, IM_COL32(hero.r, hero.g, hero.b, 255), 3.0f);
  }
  dl->AddRect(lo, hi, withAlpha(ACCENT, 110), 3.0f);
}

void sectionTitle(const char* text, float scale) {
  ImGui::Dummy(ImVec2(0, 4.0f * scale));
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(ACCENT));
  ImGui::TextUnformatted(text);
  ImGui::PopStyleColor();
  ImGui::Separator();
}

// One button: its key, name and cooldown, then what it does.
void drawButton(const Button& b, const Context& ctx, float wrapW) {
  const float scale = ctx.scale;
  ImGui::PushID(b.slot);
  ImGui::BeginGroup();
  float iconW = 0.0f;
  if (b.info && b.info->icon && ctx.texture) {
    const ImTextureID tex = ctx.texture(b.info->icon);
    if (tex) {
      iconW = 36.0f * scale;
      ImGui::Image(tex, ImVec2(iconW, iconW));
      ImGui::SameLine(0.0f, 8.0f * scale);
    }
  }
  ImGui::BeginGroup();
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(GOLD));
  ImGui::TextUnformatted(b.key);
  ImGui::PopStyleColor();
  ImGui::SameLine();
  if (b.info) {
    ImGui::TextUnformatted(b.info->name);
    if (b.info->cooldownMs >= 1000.0f) {
      ImGui::SameLine();
      ImGui::TextDisabled(
          "%s", Text::fmt(Text::Id::CharSelCooldown,
                          {{"seconds", Text::num(b.info->cooldownMs / 1000.0f, 0)}})
                    .c_str());
    }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrapW -
                           (iconW > 0.0f ? iconW + 8.0f * scale : 0.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, DIM);
    ImGui::TextUnformatted(b.info->description ? b.info->description : "");
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
  } else {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::HeroesSlotEmpty));
  }
  ImGui::EndGroup();
  ImGui::EndGroup();
  ImGui::Dummy(ImVec2(0, 6.0f * scale));
  ImGui::PopID();
}

// A grid of buttons, two to a row.
void drawButtonGrid(const std::vector<Button>& buttons, const Context& ctx) {
  if (!ImGui::BeginTable("##grid", 2, ImGuiTableFlags_SizingStretchSame)) return;
  for (const Button& b : buttons) {
    ImGui::TableNextColumn();
    drawButton(b, ctx, ImGui::GetContentRegionAvail().x - 6.0f * ctx.scale);
  }
  ImGui::EndTable();
}

void drawHero(const CharacterDefinition& hero, const Arena::KitInfo* kit,
              const Context& ctx, const Stories& stories, bool& overflow) {
  const float scale = ctx.scale;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float art = 104.0f * scale;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  drawPortrait(dl, ctx, hero, at, art);
  ImGui::Dummy(ImVec2(art, art));
  ImGui::SameLine(0.0f, 14.0f * scale);
  ImGui::BeginGroup();
  ImGui::SetWindowFontScale(scale * 1.7f);
  ImGui::TextUnformatted(hero.name.c_str());
  ImGui::SetWindowFontScale(scale);
  if (kit) {
    ImGui::TextColored(ImVec4(0.8f, 0.85f, 1.0f, 1.0f), "%s", kit->title);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(GOLD));
    ImGui::TextUnformatted(Arena::archetypeName(kit->archetype));
    ImGui::PopStyleColor();
    ImGui::TextUnformatted(
        Text::fmt(Text::Id::CharSelStats,
                  {{"health", Text::num(kit->maxHealth, 0)},
                   {"speed", Text::num(kit->moveSpeed, 0)}})
            .c_str());
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(GOLD));
    ImGui::TextUnformatted(
        Text::fmt(Text::Id::HudPassive, {{"name", kit->passiveName}}).c_str());
    ImGui::PopStyleColor();
  }
  ImGui::EndGroup();
  if (!kit) return;
  ImGui::PushTextWrapPos(0.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, DIM);
  ImGui::TextUnformatted(kit->passiveDescription);
  ImGui::PopStyleColor();
  ImGui::PopTextWrapPos();

  if (!ImGui::BeginTable("##body", 2,
                         ImGuiTableFlags_SizingStretchProp |
                             ImGuiTableFlags_NoSavedSettings)) {
    return;
  }
  ImGui::TableSetupColumn("##kit", ImGuiTableColumnFlags_WidthStretch, 0.64f);
  ImGui::TableSetupColumn("##lore", ImGuiTableColumnFlags_WidthStretch, 0.36f);
  ImGui::TableNextRow();

  // Left: the buttons.
  ImGui::TableNextColumn();
  sectionTitle(Text::cstr(Text::Id::HeroesButtons), scale);
  const Button autoButton = autoAttack(*kit, ctx.scheme);
  if (autoButton.info) {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::HeroesAuto));
    drawButton(autoButton, ctx, ImGui::GetContentRegionAvail().x);
  }
  const std::vector<Button> buttons = twelveButtons(*kit, ctx.scheme);
  std::vector<Button> plain, shift;
  for (const Button& b : buttons) (b.shiftRow ? shift : plain).push_back(b);
  ImGui::TextDisabled("%s", Text::cstr(Text::Id::HeroesRowPlain));
  drawButtonGrid(plain, ctx);
  if (!shift.empty()) {
    ImGui::TextDisabled(
        "%s", Text::cstr(ctx.scheme == SlotKeys::Scheme::Controller
                             ? Text::Id::HeroesRowShiftPad
                             : Text::Id::HeroesRowShiftKey));
    drawButtonGrid(shift, ctx);
  }

  // Right: the suit tree (waits for the suit rework), then the story.
  ImGui::TableNextColumn();
  sectionTitle(Text::cstr(Text::Id::HeroesSuitTree), scale);
  {
    // The place the tree goes: a framed box the size of a short tree.
    const ImVec2 lo = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const float h = 64.0f * scale;
    dl->AddRectFilled(lo, ImVec2(lo.x + w, lo.y + h), IM_COL32(8, 12, 20, 170),
                      3.0f);
    dl->AddRect(lo, ImVec2(lo.x + w, lo.y + h), IM_COL32(80, 84, 96, 160), 3.0f);
    ImGui::Dummy(ImVec2(w, h));
    ImGui::SetCursorScreenPos(ImVec2(lo.x + 10.0f * scale, lo.y + 8.0f * scale));
    ImGui::PushTextWrapPos(lo.x + w - 10.0f * scale);
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::HeroesSuitSoon));
    ImGui::PopTextWrapPos();
    ImGui::SetCursorScreenPos(ImVec2(lo.x, lo.y + h));
    ImGui::Dummy(ImVec2(0, 4.0f * scale));
  }
  sectionTitle(Text::cstr(Text::Id::HeroesStory), scale);
  const std::string story = stories.get(hero.name);
  ImGui::PushTextWrapPos(0.0f);
  if (story.empty()) {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::HeroesStoryNone));
  } else {
    ImGui::TextUnformatted(story.c_str());
  }
  ImGui::PopTextWrapPos();
  ImGui::EndTable();
  overflow = ImGui::GetScrollMaxY() > 0.0f;
}

}  // namespace

Result draw(State& state, const Context& ctx, ImVec2 display) {
  Result result;
  const float scale = ctx.scale;
  const Stories& stories = ctx.stories ? *ctx.stories : HeroesPage::stories();
  const std::vector<RoleGroup> roleGroups = groups();
  const std::vector<uint32_t> order = heroOrder();
  const CharacterRegistry& registry = CharacterRegistry::instance();

  if (state.selected == 0 ||
      std::find(order.begin(), order.end(), state.selected) == order.end()) {
    state.selected = order.empty() ? 0 : order.front();
  }
  std::optional<uint32_t> focusRequest = state.focusRequest;
  if (state.firstFrame && !focusRequest && state.selected != 0) {
    focusRequest = state.selected;
  }
  const bool firstFrame = state.firstFrame;
  state.firstFrame = false;
  state.focusRequest.reset();
  if (focusRequest) ImGui::SetNavCursorVisible(true);

  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(display);
  ImGui::SetNextWindowBgAlpha(0.97f);
  if (firstFrame) ImGui::SetNextWindowFocus();  // above the home tiles
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(26.0f * scale, 18.0f * scale));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::Begin("###HeroesPage", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                   ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoScrollWithMouse |
                   ImGuiWindowFlags_NoSavedSettings);
  ImGui::SetWindowFontScale(scale);

  // Title and Back.
  ImGui::SetWindowFontScale(scale * 1.7f);
  ImGui::TextUnformatted(Text::cstr(Text::Id::HomeHeroes));
  ImGui::SetWindowFontScale(scale);
  const float backW = 110.0f * scale, backH = 30.0f * scale;
  ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - backW);
  if (ImGui::Button(Text::cstr(Text::Id::HomeBack), ImVec2(backW, backH))) {
    result.back = true;
  }
  ImGui::Separator();
  ImGui::Dummy(ImVec2(0, 4.0f * scale));

  const float footer = 22.0f * scale;
  const float bodyH =
      ImGui::GetContentRegionAvail().y - footer;
  const float listW = 270.0f * scale;

  // Left: the roster by role.
  ImGui::BeginChild("##HeroList", ImVec2(listW, bodyH), ImGuiChildFlags_NavFlattened,
                    ImGuiWindowFlags_NoBackground);
  ImGui::SetWindowFontScale(scale);
  if (order.empty()) {
    ImGui::TextDisabled("%s", Text::cstr(Text::Id::HeroesNone));
  }
  for (const RoleGroup& group : roleGroups) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(GOLD));
    ImGui::TextUnformatted(group.label);
    ImGui::PopStyleColor();
    for (uint32_t id : group.heroes) {
      const CharacterDefinition* hero = registry.getCharacter(id);
      const Arena::KitInfo* kit = Arena::kitInfo(id);
      assert(hero && kit);
      ImGui::PushID(static_cast<int>(id));
      const float rowH = 62.0f * scale;
      if (focusRequest && *focusRequest == id) ImGui::SetKeyboardFocusHere();
      // Dark tints, not ImGui's bright blue: the frame below is the focus.
      ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(18, 34, 52, 235));
      ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(18, 34, 52, 235));
      ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(24, 44, 66, 235));
      if (ImGui::Selectable("##hero", state.selected == id,
                            ImGuiSelectableFlags_None,
                            ImVec2(listW - 12.0f * scale, rowH))) {
        state.selected = id;
      }
      ImGui::PopStyleColor(3);
      const bool focused = ImGui::IsItemFocused();
      if (focused) {
        state.selected = id;
        result.focusedHero = id;
      }
      const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
      ImDrawList* dl = ImGui::GetWindowDrawList();
      const bool hovered = ImGui::IsItemHovered();
      const bool lit = focused || hovered;
      if (state.selected == id) {
        dl->AddRectFilled(lo, ImVec2(lo.x + 4.0f * scale, hi.y), ACCENT);
      }
      if (focused) {
        dl->AddRect(ImVec2(lo.x - 2, lo.y - 2), ImVec2(hi.x + 2, hi.y + 2),
                    withAlpha(ACCENT, 70), 4.0f, 0, 3.0f);
        dl->AddRect(lo, hi, ACCENT, 3.0f, 0, 2.0f);
      } else if (hovered) {
        dl->AddRect(lo, hi, withAlpha(ACCENT, 140), 3.0f, 0, 1.0f);
      }
      const float pad = 6.0f * scale;
      const float art = rowH - pad * 2.0f;
      drawPortrait(dl, ctx, *hero, ImVec2(lo.x + pad + 4.0f * scale, lo.y + pad),
                   art);
      const float textX = lo.x + pad * 2.0f + 4.0f * scale + art;
      const float base = ImGui::GetFontSize();
      dl->AddText(ImGui::GetFont(), base * 1.25f, ImVec2(textX, lo.y + pad),
                  lit || state.selected == id ? IM_COL32(245, 248, 255, 255)
                                              : IM_COL32(205, 212, 226, 255),
                  hero->name.c_str());
      dl->AddText(ImGui::GetFont(), base,
                  ImVec2(textX, lo.y + pad + base * 1.25f + 4.0f * scale),
                  IM_COL32(150, 164, 190, 255), kit->title);
      ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(0, 8.0f * scale));
  }
  ImGui::EndChild();

  // Right: the chosen hero. Scrolls only when it does not fit.
  ImGui::SameLine(0.0f, 18.0f * scale);
  ImGui::BeginChild("##HeroBody", ImVec2(0, bodyH), ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoBackground);
  ImGui::SetWindowFontScale(scale);
  const CharacterDefinition* shown = registry.getCharacter(state.selected);
  if (shown) {
    // Another hero starts at the top, whatever the last one was scrolled to.
    if (state.shown != shown->id) ImGui::SetScrollY(0.0f);
    state.shown = shown->id;
    result.bodyScroll = ImGui::GetScrollY();
    // Page keys and the pad's shoulders scroll (nothing in here takes focus).
    // Owned here, or Dear ImGui's own navigation also jumps down the hero list.
    const ImGuiID owner = ImGui::GetID("##pageKeys");
    ImGui::SetKeyOwner(ImGuiKey_PageDown, owner);
    ImGui::SetKeyOwner(ImGuiKey_PageUp, owner);
    const float page = ImGui::GetWindowHeight() * 0.85f;
    if (ImGui::IsKeyPressed(ImGuiKey_PageDown) ||
        ImGui::IsKeyPressed(ImGuiKey_GamepadR1)) {
      ImGui::SetScrollY(ImGui::GetScrollY() + page);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp) ||
        ImGui::IsKeyPressed(ImGuiKey_GamepadL1)) {
      ImGui::SetScrollY(ImGui::GetScrollY() - page);
    }
    drawHero(*shown, Arena::kitInfo(shown->id), ctx, stories,
             result.bodyOverflows);
  }
  ImGui::EndChild();

  if (result.bodyOverflows) {
    ImGui::PushStyleColor(ImGuiCol_Text, DIM);
    ImGui::TextUnformatted(Text::cstr(Text::Id::HeroesScroll));
    ImGui::PopStyleColor();
  }

  ImGui::End();
  ImGui::PopStyleVar(3);
  return result;
}

}  // namespace HeroesPage
