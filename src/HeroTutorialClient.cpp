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
constexpr float PANEL_W = 460.0f, PANEL_Y = 46.0f, PAD = 16.0f;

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

// Whether there is anything to read right now. Pressing the button closes the
// window; it is back when the next moment comes.
bool panelUp(const View &v) {
  if (v.phase == Phase::Play || v.phase == Phase::Do) {
    return v.practice || (v.phase == Phase::Do && v.walk);
  }
  return true;
}

void panel(ImDrawList* dl, uint32_t hero, bool modern) {
  const View& v = view();
  const Arena::KitInfo& kit = *Arena::kitInfo(hero);
  // Practice is reading the fight: the button and the words come back only
  // when it went wrong.
  const bool words = v.phase == Phase::Again || !v.practice;
  const bool talking = v.talk && v.phase == Phase::Hold;
  const bool pressing = v.phase == Phase::Hold && v.slot >= 0;
  std::string body;
  ImU32 colour = CREAM;
  if (v.phase == Phase::Finished) {
    body = Text::fmt(Text::Id::TutorialFinished, {{"hero", kit.name}});
  } else if (v.phase == Phase::Good) {
    body = Text::get(Text::Id::TutorialGood);
    colour = GREEN;
  } else if (v.phase == Phase::Again) {
    body = Text::get(Text::Id::TutorialAgain) + " " + Text::raw(v.textKey);
  } else {
    body = Text::raw(words ? v.textKey : v.planKey);
  }

  constexpr float CLOSE = 20.0f;
  const float inner = PANEL_W - PAD * 2.0f;
  // Beside the X, unless the button's line is up there.
  const float wrap = pressing ? inner : inner - CLOSE - 6.0f;
  const float bodyH = UiFonts::measure(Face::Body, 18.0f, body.c_str(), wrap).y;
  const float height =
      PAD * 2.0f + (pressing || talking ? 34.0f : 0.0f) + bodyH;
  const ImVec2 a((W - PANEL_W) * 0.5f, PANEL_Y);
  const ImVec2 b(a.x + PANEL_W, a.y + height);
  dl->AddRectFilled(a, b, INK, 5.0f);
  dl->AddRect(a, b, v.phase == Phase::Good ? GREEN : GOLD, 5.0f, 0, 2.0f);
  const float x = a.x + PAD;
  float y = a.y + PAD;
  if (pressing) {
    whatToPress(dl, ImVec2(x, y), v, hero, modern);
    y += 34.0f;
  }
  UiFonts::text(dl, Face::Body, 18.0f, ImVec2(x, y), colour, body.c_str(), 0.0f,
                wrap);
  if (talking) {
    const float w = word(dl, ImVec2(x, y + bodyH + 9.0f), CREAM,
                         Text::get(Text::Id::TutorialPress)) +
                    9.0f;
    // On a controller any ability button does it.
    keyCap(dl, ImVec2(x + w, y + bodyH + 9.0f),
           PadState::active ? keyName(1, modern, kit.twelveSlot)
                            : Text::get(Text::Id::TutorialSpace));
    if (ImGui::IsKeyPressed(ImGuiKey_Space, false))
      request(Command::Continue);
  }

  // The X leaves the tutorial.
  const ImVec2 at(b.x - CLOSE - 8.0f, a.y + 8.0f);
  ImGui::SetNextWindowPos(at);
  ImGui::SetNextWindowSize(ImVec2(CLOSE, CLOSE));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
  ImGui::Begin("##heroTutorial", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav |
                   ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoFocusOnAppearing);
  const bool closed = ImGui::InvisibleButton("close", ImVec2(CLOSE, CLOSE));
  const ImU32 ink = ImGui::IsItemHovered() ? GOLD : QUIET;
  constexpr float IN = 5.0f;
  ImDrawList *over = ImGui::GetWindowDrawList();
  over->AddLine(ImVec2(at.x + IN, at.y + IN),
                ImVec2(at.x + CLOSE - IN, at.y + CLOSE - IN), ink, 2.0f);
  over->AddLine(ImVec2(at.x + CLOSE - IN, at.y + IN),
                ImVec2(at.x + IN, at.y + CLOSE - IN), ink, 2.0f);
  ImGui::End();
  ImGui::PopStyleVar(2);
  if (closed && leave)
    leave();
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
  } else if (v.phase == Phase::Do && v.walk && !v.practice) {
    highlight(dl, spots, v.radius);
  }
  if (panelUp(v))
    panel(dl, hero, modernControls);
}

}  // namespace HeroTutorial
