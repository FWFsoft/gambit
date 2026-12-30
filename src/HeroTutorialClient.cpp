// What a hero's tutorial draws (HeroTutorial.h): the panel with the words,
// and, while the fight is frozen, everything dimmed but the button to press
// and who to use it on.

#include "HeroTutorialClient.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <functional>
#include <string>

#include "ArenaData.h"
#include "HeroTutorial.h"
#include "PadState.h"
#include "SlotKeys.h"
#include "Text.h"
#include "UiFonts.h"
#include "config/ScreenConfig.h"

namespace HeroTutorial {

namespace {

using UiFonts::Face;

constexpr float W = static_cast<float>(Config::Screen::WIDTH);
constexpr float H = static_cast<float>(Config::Screen::HEIGHT);
constexpr ImU32 INK = IM_COL32(10, 12, 20, 240);
constexpr ImU32 GOLD = IM_COL32(255, 205, 90, 255);
constexpr ImU32 CREAM = IM_COL32(240, 236, 224, 255);
constexpr ImU32 QUIET = IM_COL32(170, 172, 186, 255);
constexpr ImU32 GREEN = IM_COL32(130, 235, 140, 255);
constexpr ImU32 DIM = IM_COL32(4, 5, 12, 150);
constexpr float PANEL_W = 600.0f, PANEL_Y = 46.0f, PAD = 18.0f;

std::function<void()> leave;

ImU32 faded(ImU32 colour, float a) {
  const float base =
      static_cast<float>((colour >> IM_COL32_A_SHIFT) & 0xFF) * a;
  return (colour & ~IM_COL32_A_MASK) |
         (static_cast<ImU32>(base) << IM_COL32_A_SHIFT);
}

// The world and the HUD go dark, but for a circle and a square.
void dim(ImDrawList* dl, const Spots& spots, float radius) {
  auto shade = [&](ImVec2 a, ImVec2 b) {
    if (b.x <= a.x || b.y <= a.y) return;
    dl->PushClipRect(a, b, true);
    if (spots.target) {
      constexpr float OUT = 1600.0f;  // past every corner
      constexpr int SIDES = 64;
      // A soft edge would show as spokes between the pieces.
      const ImDrawListFlags flags = dl->Flags;
      dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
      auto on = [&](int k, float r) {
        const float t = 6.2831853f * static_cast<float>(k % SIDES) / SIDES;
        return ImVec2(spots.at.x + std::cos(t) * r,
                      spots.at.y + std::sin(t) * r);
      };
      for (int k = 0; k < SIDES; k++) {
        dl->AddQuadFilled(on(k, radius), on(k, OUT), on(k + 1, OUT),
                          on(k + 1, radius), DIM);
      }
      dl->Flags = flags;
    } else {
      dl->AddRectFilled(a, b, DIM);
    }
    dl->PopClipRect();
  };
  // Top to bottom, around each lit box.
  float y = 0.0f;
  auto around = [&](ImVec2 a, ImVec2 b) {
    assert(a.y >= y && "the lit boxes are one above the other");
    shade(ImVec2(0, y), ImVec2(W, a.y));
    shade(ImVec2(0, a.y), ImVec2(a.x, b.y));
    shade(ImVec2(b.x, a.y), ImVec2(W, b.y));
    y = b.y;
  };
  if (spots.gauge) around(spots.gaugeMin, spots.gaugeMax);
  if (spots.tile) around(spots.tileMin, spots.tileMax);
  shade(ImVec2(0, y), ImVec2(W, H));
}

// An arrow pointing down at `tip`.
void arrow(ImDrawList* dl, ImVec2 tip, float size) {
  const ImVec2 l(tip.x - size, tip.y - size * 1.2f);
  const ImVec2 r(tip.x + size, tip.y - size * 1.2f);
  dl->AddTriangleFilled(l, r, tip, GOLD);
  dl->AddTriangle(l, r, tip, INK, 2.0f);
}

void highlight(ImDrawList* dl, const Spots& spots, float radius) {
  const float t = static_cast<float>(ImGui::GetTime());
  const float beat = 0.5f + 0.5f * std::sin(t * 6.0f);
  if (spots.target) {
    dl->AddCircle(spots.at, radius, INK, 48, 6.0f);
    dl->AddCircle(spots.at, radius, GOLD, 48, 3.0f);
    dl->AddCircle(spots.at, radius + 4.0f + 8.0f * beat,
                  faded(GOLD, 0.6f * (1.0f - beat)), 48, 2.0f);
    // From the side: the panel and the health bar are above.
    const ImVec2 tip(spots.at.x + radius + 8.0f + 6.0f * beat, spots.at.y);
    const ImVec2 u(tip.x + 13.0f, tip.y - 11.0f);
    const ImVec2 l(tip.x + 13.0f, tip.y + 11.0f);
    dl->AddTriangleFilled(u, l, tip, GOLD);
    dl->AddTriangle(u, l, tip, INK, 2.0f);
  }
  if (spots.tile) {
    const float grow = 2.0f + 2.0f * beat;
    const ImVec2 a(spots.tileMin.x - grow, spots.tileMin.y - grow);
    const ImVec2 b(spots.tileMax.x + grow, spots.tileMax.y + grow);
    dl->AddRect(a, b, INK, 3.0f, 0, 6.0f);
    dl->AddRect(a, b, GOLD, 3.0f, 0, 3.0f);
    arrow(dl, ImVec2((a.x + b.x) * 0.5f, a.y - 6.0f - 5.0f * beat), 10.0f);
  }
}

// "S+Q", as the bar has room for, is "Shift + Q" here.
std::string keyName(int slot, bool modern, bool twelveSlot) {
  if (slot == 0 && !PadState::active) {
    return Text::get(modern ? Text::Id::TutorialLeftClick
                            : Text::Id::TutorialRightClick);
  }
  const SlotKeys::Scheme scheme = PadState::active
                                      ? SlotKeys::Scheme::Controller
                                  : modern ? SlotKeys::Scheme::Modern
                                           : SlotKeys::Scheme::Classic;
  std::string key = SlotKeys::label(slot, scheme, twelveSlot, true);
  if (key.rfind("S+", 0) == 0) key = "Shift + " + key.substr(2);
  if (key.rfind("LT+", 0) == 0) key = "LT + " + key.substr(3);
  return key;
}

// A key, drawn as one. Returns its width.
float keyCap(ImDrawList* dl, ImVec2 at, const std::string& key) {
  constexpr float SIZE = 19.0f;
  const ImVec2 m = UiFonts::measure(Face::Heading, SIZE, key.c_str());
  const float w = std::max(26.0f, m.x + 16.0f);
  dl->AddRectFilled(ImVec2(at.x, at.y + 2.0f), ImVec2(at.x + w, at.y + 28.0f),
                    IM_COL32(120, 90, 30, 255), 4.0f);
  dl->AddRectFilled(at, ImVec2(at.x + w, at.y + 25.0f), GOLD, 4.0f);
  dl->AddText(UiFonts::pick(Face::Heading, SIZE), SIZE,
              ImVec2(at.x + (w - m.x) * 0.5f, at.y + (25.0f - m.y) * 0.5f),
              IM_COL32(20, 16, 8, 255), key.c_str());
  return w;
}

float word(ImDrawList* dl, ImVec2 at, ImU32 colour, const std::string& s) {
  return UiFonts::text(dl, Face::Heading, 22.0f, at, colour, s.c_str()).x;
}

// "Press [Shift + Q] Chain Drag", and for MILES the flags and the line.
void whatToPress(ImDrawList* dl, ImVec2 at, const View& v, uint32_t hero,
                 bool modern) {
  const Arena::KitInfo& kit = *Arena::kitInfo(hero);
  const Scene& scene = lessons(hero)[static_cast<size_t>(v.lesson)]
                           .scenes[static_cast<size_t>(v.scene)];
  const Step& s = scene.steps[static_cast<size_t>(v.step)];
  float x = at.x;
  auto say = [&](const std::string& w, ImU32 colour) {
    x += word(dl, ImVec2(x, at.y), colour, w) + 9.0f;
  };
  auto cap = [&](int slot) {
    x += keyCap(dl, ImVec2(x, at.y), keyName(slot, modern, kit.twelveSlot)) +
         9.0f;
  };
  // In Lock In the prompt is open already.
  const bool typesOnly =
      v.terminal && v.step > 0 && scene.steps[0].slot == 8 && !v.type.empty();
  if (!typesOnly) {
    // "Right-click" says it all by itself.
    if (v.slot != 0 || PadState::active) {
      say(Text::get(s.hold ? Text::Id::TutorialHold : Text::Id::TutorialPress),
          CREAM);
    }
    cap(v.slot);
    if (v.type.empty()) {
      const Arena::AbilityInfo* a = Arena::slotAbility(kit, v.slot);
      assert(a);
      say(a->name, GOLD);
    }
    for (int flag : s.flags) cap(flag);
  }
  if (!v.type.empty()) {
    say(Text::get(Text::Id::TutorialType), CREAM);
    say(v.type, GOLD);
    if (!typesOnly) {
      x += keyCap(dl, ImVec2(x, at.y), Text::get(Text::Id::TutorialEnter));
    }
  }
}

void panel(ImDrawList* dl, uint32_t hero, bool modern) {
  const View& v = view();
  const Arena::KitInfo& kit = *Arena::kitInfo(hero);
  const bool finished = v.phase == Phase::Finished;
  // Practice is reading the fight: the button and the words come back only
  // when it went wrong. Until then the plan is all there is to go by.
  const bool words = !finished && (!v.practice || v.phase == Phase::Again);
  const bool pressing = v.slot >= 0 && words;
  const std::string body = finished ? Text::get(Text::Id::TutorialDone)
                           : words  ? Text::raw(v.textKey)
                                    : Text::raw(v.planKey) + "\n" +
                                          Text::get(Text::Id::TutorialYourTurn);

  const float inner = PANEL_W - PAD * 2.0f;
  const float bodyH =
      UiFonts::measure(Face::Body, 18.0f, body.c_str(), inner).y;
  const float height = 62.0f + (pressing ? 38.0f : 0.0f) + bodyH + 52.0f;
  const ImVec2 a((W - PANEL_W) * 0.5f, PANEL_Y);
  const ImVec2 b(a.x + PANEL_W, a.y + height);
  dl->AddRectFilled(a, b, INK, 5.0f);
  dl->AddRect(a, b, v.phase == Phase::Good ? GREEN : GOLD, 5.0f, 0, 2.0f);

  const float x = a.x + PAD;
  const std::string where = Text::fmt(
      Text::Id::TutorialWhere, {{"hero", kit.name},
                                {"n", finished ? v.lessonCount : v.lesson + 1},
                                {"total", v.lessonCount}});
  UiFonts::text(dl, Face::Body, 14.0f, ImVec2(x, a.y + 9.0f), QUIET,
                where.c_str());
  std::string state;
  ImU32 stateColour = QUIET;
  if (v.phase == Phase::Good) {
    state = Text::get(Text::Id::TutorialGood);
    stateColour = GREEN;
  } else if (v.phase == Phase::Again) {
    state = Text::get(Text::Id::TutorialAgain);
    stateColour = GOLD;
  } else if (!finished && v.practice) {
    state = Text::fmt(Text::Id::TutorialPractice,
                      {{"n", v.done + 1}, {"total", v.reps}});
  } else if (!finished && v.stepCount > 1) {
    state = Text::fmt(Text::Id::TutorialStep,
                      {{"n", v.step + 1}, {"total", v.stepCount}});
  }
  UiFonts::text(dl, Face::Heading, 18.0f, ImVec2(b.x - PAD, a.y + 8.0f),
                stateColour, state.c_str(), 1.0f);
  const std::string title =
      finished ? Text::fmt(Text::Id::TutorialFinished, {{"hero", kit.name}})
               : Text::raw(v.titleKey);
  UiFonts::text(dl, Face::Heading, 28.0f, ImVec2(x, a.y + 25.0f), GOLD,
                title.c_str());
  float y = a.y + 62.0f;
  if (pressing) {
    whatToPress(dl, ImVec2(x, y), v, hero, modern);
    y += 38.0f;
  }
  UiFonts::text(dl, Face::Body, 18.0f, ImVec2(x, y), CREAM, body.c_str(), 0.0f,
                inner);

  // The buttons. Mouse only: the keys belong to the hero.
  ImGui::SetNextWindowPos(ImVec2(a.x + PAD, b.y - 42.0f));
  ImGui::SetNextWindowSize(ImVec2(inner, 34.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin("##heroTutorial", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav |
                   ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoFocusOnAppearing);
  ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(44, 46, 62, 255));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(74, 70, 72, 255));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(120, 98, 54, 255));
  ImGui::PushStyleColor(ImGuiCol_Text, CREAM);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
  ImGui::PushFont(UiFonts::pick(Face::Body, 16.0f), 16.0f);
  const ImVec2 size(104.0f, 30.0f);
  auto button = [&](Text::Id id, Command command, bool on) {
    ImGui::BeginDisabled(!on);
    if (ImGui::Button(Text::cstr(id), size)) request(command);
    ImGui::EndDisabled();
    ImGui::SameLine();
  };
  if (finished) {
    button(Text::Id::TutorialRestart, Command::Restart, true);
  } else {
    button(Text::Id::TutorialBack, Command::Back, v.practice || v.lesson > 0);
    button(v.practice ? Text::Id::TutorialNext : Text::Id::TutorialSkip,
           Command::Next, true);
  }
  ImGui::SetCursorPosX(inner - size.x);
  if (ImGui::Button(Text::cstr(Text::Id::TutorialLeave), size) && leave) {
    leave();
  }
  ImGui::PopFont();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(4);
  ImGui::End();
  ImGui::PopStyleVar();
}

}  // namespace

void onLeave(std::function<void()> then) { leave = std::move(then); }

void frame(uint32_t hero, bool modernControls, const Spots& spots) {
  const View& v = view();
  if (v.phase == Phase::Off || !available(hero)) return;
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  if (v.phase == Phase::Hold) {
    dim(dl, spots, v.radius);
    highlight(dl, spots, v.radius);
  }
  panel(dl, hero, modernControls);
}

}  // namespace HeroTutorial
