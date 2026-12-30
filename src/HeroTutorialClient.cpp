// What a hero's tutorial draws (HeroTutorial.h): the words, and, while the
// fight is frozen, everything dimmed but the button to press and who to use it
// on. The look is quiet: small type on worn black, one faded colour, hairlines,
// and everything fading up rather than arriving.

#include "HeroTutorialClient.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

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
constexpr ImU32 BONE = IM_COL32(214, 204, 182, 255);
constexpr ImU32 ASH = IM_COL32(160, 151, 134, 255);
constexpr ImU32 DIM = IM_COL32(12, 9, 12, 182);
constexpr float TWOS = 12.0f;  // drawings of grain a second
constexpr float FADE = 0.45f;  // seconds for a card to come up

ImU32 faded(ImU32 colour, float by) {
  const float a = static_cast<float>(colour >> IM_COL32_A_SHIFT) * by;
  return (colour & ~IM_COL32_A_MASK) |
         (static_cast<ImU32>(a) << IM_COL32_A_SHIFT);
}

// The one colour on a hero's cards: out of their splash, left in the sun.
ImU32 colourOf(uint32_t hero) {
  namespace C = Arena::CharacterId;
  switch (hero) {
    case C::Wade:
      return IM_COL32(118, 152, 138, 255);
    case C::Mina:
      return IM_COL32(172, 112, 142, 255);
    case C::Judas:
      return IM_COL32(180, 146, 98, 255);
    case C::Isaac:
      return IM_COL32(188, 150, 90, 255);
    case C::Zephyr:
      return IM_COL32(134, 128, 168, 255);
    case C::Miles:
      return IM_COL32(178, 154, 102, 255);
    default:
      return IM_COL32(184, 108, 92, 255);
  }
}

std::function<void()> leave;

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

// The dark does the pointing; this only draws a hairline round what is lit.
void highlight(ImDrawList* dl, const Spots& spots, float radius, float up) {
  const ImU32 line = faded(BONE, 0.62f * up);
  if (spots.target) dl->AddCircle(spots.at, radius, line, 72, 1.5f);
  if (spots.tile) {
    dl->AddRect(ImVec2(spots.tileMin.x - 2.0f, spots.tileMin.y - 2.0f),
                ImVec2(spots.tileMax.x + 2.0f, spots.tileMax.y + 2.0f),
                faded(BONE, 0.9f * up), 0.0f, 0, 1.5f);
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

// Film grain: new specks every drawing.
void grain(ImDrawList* dl, ImVec2 a, ImVec2 b, float up) {
  uint32_t roll = static_cast<uint32_t>(ImGui::GetTime() * TWOS) * 2654435761u;
  auto next = [&] {
    roll = roll * 1664525u + 1013904223u;
    return static_cast<float>(roll >> 16) / 65536.0f;
  };
  const int specks = static_cast<int>((b.x - a.x) * (b.y - a.y) / 260.0f);
  for (int i = 0; i < specks; i++) {
    const float up = next();
    const float y = b.y - (b.y - a.y) * up;
    const float x = a.x + (b.x - a.x) * next();
    const float size = 0.8f + next();
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + size, y + size),
                      i % 2 ? faded(IM_COL32(230, 215, 190, 22), up)
                            : faded(IM_COL32(0, 0, 0, 70), up));
  }
}

// One thing on the first line, all the same size: the key is in the hero's
// colour, the move in plain type, any other word greyed.
struct Piece {
  enum Kind { Key, Small, Name } kind;
  std::string text;
};
constexpr float LINE = 25.0f, GAP = 14.0f, TRACK = 0.8f;

// Set a little wide. Returns the width; draws nothing without a list.
float spaced(ImDrawList* dl, ImVec2 at, ImU32 colour, const std::string& s) {
  ImFont* font = UiFonts::pick(Face::Card, LINE);
  float x = at.x;
  for (const char& c : s) {
    if (dl) dl->AddText(font, LINE, ImVec2(x, at.y), colour, &c, &c + 1);
    x += font->CalcTextSizeA(LINE, FLT_MAX, 0.0f, &c, &c + 1).x + TRACK;
  }
  return x - at.x;
}

// The key and the move; for MILES the flags and the line to type.
std::vector<Piece> whatToPress(const View& v, uint32_t hero, bool modern) {
  const Arena::KitInfo& kit = *Arena::kitInfo(hero);
  const Scene& scene = lessons(hero)[static_cast<size_t>(v.lesson)]
                           .scenes[static_cast<size_t>(v.scene)];
  const Step& s = scene.steps[static_cast<size_t>(v.step)];
  std::vector<Piece> out;
  auto key = [&](int slot) {
    out.push_back({Piece::Key, keyName(slot, modern, kit.twelveSlot)});
  };
  // In Lock In the prompt is open already.
  const bool typesOnly =
      v.terminal && v.step > 0 && scene.steps[0].slot == 8 && !v.type.empty();
  if (!typesOnly) {
    if (s.hold) {
      out.push_back({Piece::Small, (Text::get(Text::Id::TutorialHold))});
    }
    key(v.slot);
    for (int flag : s.flags) key(flag);
  }
  if (v.type.empty()) {
    const Arena::AbilityInfo* a = Arena::slotAbility(kit, v.slot);
    assert(a);
    out.push_back({Piece::Name, a->name});
  } else {
    out.push_back({Piece::Small, (Text::get(Text::Id::TutorialType))});
    out.push_back({Piece::Name, v.type});  // as it has to be typed
    if (!typesOnly) {
      out.push_back({Piece::Key, Text::get(Text::Id::TutorialEnter)});
    }
  }
  return out;
}

// Whether there is anything to read right now. Pressing the button closes the
// window; it is back when the next moment comes.
bool panelUp(const View& v) {
  if (v.phase == Phase::Play || v.phase == Phase::Do) {
    return v.practice || (v.phase == Phase::Do && v.walk);
  }
  return true;
}

void panel(ImDrawList* dl, uint32_t hero, bool modern, bool aiming,
           double since) {
  const View& v = view();
  const Arena::KitInfo& kit = *Arena::kitInfo(hero);
  const ImU32 colour = colourOf(hero);
  const bool talking = v.talk && v.phase == Phase::Hold;

  std::vector<Piece> head;
  std::string body;
  auto say = [&](Text::Id id) { head.push_back({Piece::Name, Text::get(id)}); };
  if (v.phase == Phase::Finished) {
    body = Text::fmt(Text::Id::TutorialFinished, {{"hero", kit.name}});
  } else if (v.phase == Phase::Good) {
    say(Text::Id::TutorialGood);
  } else if (v.phase == Phase::Again) {
    say(Text::Id::TutorialAgain);
    body = Text::raw(v.textKey);
  } else if (v.practice) {
    say(Text::Id::TutorialYourTurn);
    body = Text::raw(v.planKey);
  } else {
    if (v.phase == Phase::Hold && v.slot >= 0) {
      head = whatToPress(v, hero, modern);
    }
    body = Text::raw(v.textKey);
    if (aiming) {
      head[0].text = Text::get(PadState::active ? Text::Id::TutorialRelease
                                                : Text::Id::TutorialLeftClick);
      body = Text::get(Text::Id::TutorialAim);
    }
  }

  // One size of frame, so nothing jumps about; only its depth changes.
  const float up = std::clamp(
      static_cast<float>(ImGui::GetTime() - since) / FADE, 0.0f, 1.0f);
  constexpr float X = 44.0f, TOP = 40.0f, WIDE = 400.0f, IN = 22.0f;
  constexpr float BODY = 20.0f, WRAP = WIDE - IN * 2.0f;
  float tall = IN * 2.0f;
  float bodyTall = 0.0f;
  if (!body.empty()) {
    bodyTall = UiFonts::measure(Face::Card, BODY, body.c_str(), WRAP).y;
    tall += bodyTall;
  }
  if (!head.empty()) tall += LINE + (body.empty() ? 0.0f : 10.0f);
  if (talking) tall += 30.0f;
  const ImVec2 a(X, TOP), b(X + WIDE, TOP + tall);
  dl->AddRectFilled(a, b, faded(IM_COL32(13, 11, 13, 226), up));
  grain(dl, a, b, up);
  dl->AddRect(a, b, faded(BONE, 0.20f * up));

  float y = TOP + IN - 2.0f;
  if (!head.empty()) {
    float x = X + IN;
    for (const Piece& p : head) {
      const ImU32 ink = p.kind == Piece::Key     ? colour
                        : p.kind == Piece::Small ? ASH
                                                 : BONE;
      x += spaced(dl, ImVec2(x, y), faded(ink, up), p.text) + GAP;
    }
    y += LINE + 10.0f;
  }
  if (!body.empty()) {
    dl->AddText(UiFonts::pick(Face::Card, BODY), BODY, ImVec2(X + IN, y),
                faded(head.empty() ? BONE : ASH, up), body.c_str(), nullptr,
                WRAP);
    y += bodyTall + 10.0f;
  }
  if (talking) {
    // On a controller any ability button does it.
    const std::string key = PadState::active
                                ? keyName(1, modern, kit.twelveSlot)
                                : Text::get(Text::Id::TutorialSpace);
    spaced(dl, ImVec2(X + IN, y), faded(colour, up), key);
  }

  // The X leaves the tutorial.
  constexpr float CLOSE = 22.0f;
  const ImVec2 at(b.x - CLOSE - 4.0f, a.y + 4.0f);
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
  ImDrawList* over = ImGui::GetWindowDrawList();
  const ImU32 ink = faded(ImGui::IsItemHovered() ? BONE : ASH, up);
  constexpr float PAD = 7.0f;
  over->AddLine(ImVec2(at.x + PAD, at.y + PAD),
                ImVec2(at.x + CLOSE - PAD, at.y + CLOSE - PAD), ink, 1.2f);
  over->AddLine(ImVec2(at.x + CLOSE - PAD, at.y + PAD),
                ImVec2(at.x + PAD, at.y + CLOSE - PAD), ink, 1.2f);
  ImGui::End();
  ImGui::PopStyleVar(2);
  if (talking && ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
    request(Command::Continue);
  }
  if (closed && leave) leave();
}

}  // namespace

void onLeave(std::function<void()> then) { leave = std::move(then); }

void frame(uint32_t hero, bool modernControls, const Spots& spots) {
  const View& v = view();
  if (v.phase == Phase::Off || !available(hero)) return;
  // A new card fades up; the same one through a phase stays where it is.
  static std::string card;
  static double since = 0.0;
  const bool acting = v.phase == Phase::Play || v.phase == Phase::Do;
  const std::string now =
      (v.practice && acting ? v.planKey : v.textKey) +
      std::to_string(acting ? -1 : static_cast<int>(v.phase)) +
      std::to_string(v.done);
  if (now != card) {
    card = now;
    since = ImGui::GetTime();
  }
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  const bool aiming = spots.aiming && v.phase == Phase::Hold;
  if (v.phase == Phase::Hold && !aiming) dim(dl, spots, v.radius);
  if ((v.phase == Phase::Hold && !aiming) ||
      (v.phase == Phase::Do && v.walk && !v.practice)) {
    highlight(dl, spots, v.radius,
              std::clamp(static_cast<float>(ImGui::GetTime() - since) / FADE,
                         0.0f, 1.0f));
  }
  if (panelUp(v)) panel(dl, hero, modernControls, aiming, since);
}

}  // namespace HeroTutorial
