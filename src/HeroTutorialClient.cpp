// What a hero's tutorial draws (HeroTutorial.h): the words, and, while the
// fight is frozen, everything dimmed but the button to press and who to use it
// on. The look is a 90s space anime's title card: hard flat blocks, poster
// type on one flat colour, ink behind it, and everything moving on twos.

#include "HeroTutorialClient.h"

#include <algorithm>
#include <cassert>
#include <cctype>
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
constexpr ImU32 INK = IM_COL32(17, 13, 18, 255);
constexpr ImU32 CREAM = IM_COL32(240, 228, 200, 255);
constexpr ImU32 DIM = IM_COL32(14, 8, 14, 170);
constexpr float TWOS = 12.0f; // drawings a second

// The one flat colour of a hero's cards, out of their splash.
ImU32 colourOf(uint32_t hero) {
  namespace C = Arena::CharacterId;
  switch (hero) {
  case C::Wade:
    return IM_COL32(58, 132, 114, 255);
  case C::Mina:
    return IM_COL32(178, 58, 134, 255);
  case C::Judas:
    return IM_COL32(200, 132, 52, 255);
  case C::Isaac:
    return IM_COL32(206, 134, 44, 255);
  case C::Zephyr:
    return IM_COL32(92, 74, 178, 255);
  case C::Miles:
    return IM_COL32(204, 142, 46, 255);
  default:
    return IM_COL32(206, 66, 84, 255);
  }
}

std::function<void()> leave;

// The world and the HUD go dark, but for a circle and a square.
void dim(ImDrawList *dl, const Spots &spots, float radius) {
  auto shade = [&](ImVec2 a, ImVec2 b) {
    if (b.x <= a.x || b.y <= a.y)
      return;
    dl->PushClipRect(a, b, true);
    if (spots.target) {
      constexpr float OUT = 1600.0f; // past every corner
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
  if (spots.gauge)
    around(spots.gaugeMin, spots.gaugeMax);
  if (spots.tile)
    around(spots.tileMin, spots.tileMax);
  shade(ImVec2(0, y), ImVec2(W, H));
}

// Drawings since `from`, twelve a second.
int drawing(double from) {
  return static_cast<int>((ImGui::GetTime() - from) * TWOS);
}

// The sight closes on the target in three drawings, then ticks round.
void highlight(ImDrawList *dl, const Spots &spots, float radius, ImU32 colour,
               double since) {
  const int n = drawing(since);
  const float close = n <= 0 ? 1.7f : n == 1 ? 1.2f : n == 2 ? 0.95f : 1.0f;
  if (spots.target) {
    const float r = radius * close + 3.0f;
    const float turn = 0.7854f + 0.06f * static_cast<float>((n / 3) % 2);
    for (int k = 0; k < 4; k++) {
      const float mid = turn + 1.5707963f * static_cast<float>(k);
      auto arc = [&](float half, float thick, ImU32 ink) {
        dl->PathArcTo(spots.at, r, mid - half, mid + half, 20);
        dl->PathStroke(ink, 0, thick);
      };
      arc(0.50f, 11.0f, INK);
      arc(0.47f, 5.0f, CREAM);
      // A notch between the arcs, pointing in.
      const float t = mid + 0.7853982f;
      const ImVec2 out(std::cos(t), std::sin(t));
      auto on = [&](float along, float aside) {
        return ImVec2(spots.at.x + out.x * along - out.y * aside,
                      spots.at.y + out.y * along + out.x * aside);
      };
      dl->AddTriangleFilled(on(r + 17, -11), on(r + 17, 11), on(r - 7, 0), INK);
      dl->AddTriangleFilled(on(r + 13, -7), on(r + 13, 7), on(r - 1, 0),
                            colour);
    }
  }
  if (spots.tile) {
    const float grow = 3.0f;
    const ImVec2 a(spots.tileMin.x - grow, spots.tileMin.y - grow);
    const ImVec2 b(spots.tileMax.x + grow, spots.tileMax.y + grow);
    dl->AddRect(a, b, INK, 0.0f, 0, 9.0f);
    dl->AddRect(a, b, CREAM, 0.0f, 0, 4.0f);
    const float drop = (n / 4) % 2 ? 4.0f : 0.0f;
    const ImVec2 tip((a.x + b.x) * 0.5f, a.y - 5.0f - drop);
    dl->AddTriangleFilled(ImVec2(tip.x - 16, tip.y - 22),
                          ImVec2(tip.x + 16, tip.y - 22),
                          ImVec2(tip.x, tip.y + 2), INK);
    dl->AddTriangleFilled(ImVec2(tip.x - 11, tip.y - 19),
                          ImVec2(tip.x + 11, tip.y - 19),
                          ImVec2(tip.x, tip.y - 3), colour);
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
  if (key.rfind("S+", 0) == 0)
    key = "Shift + " + key.substr(2);
  if (key.rfind("LT+", 0) == 0)
    key = "LT + " + key.substr(3);
  return key;
}

std::string shout(std::string s) {
  for (char &c : s) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return s;
}

// Dirt on the cel: new specks every drawing.
void grain(ImDrawList *dl, ImVec2 a, ImVec2 b) {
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
                      i % 2 ? IM_COL32(255, 240, 210, 46)
                            : IM_COL32(10, 4, 10, 60));
  }
}

// One thing on the headline: a key on ink, a small word, or the big one.
struct Piece {
  enum Kind { Key, Small, Big } kind;
  std::string text;
};
constexpr float BIG = 62.0f, KEY = 38.0f, SMALL = 24.0f, GAP = 13.0f;
float sizeOf(const Piece &p) {
  return p.kind == Piece::Big ? BIG : p.kind == Piece::Key ? KEY : SMALL;
}
float widthOf(const Piece &p) {
  const float w = UiFonts::measure(Face::Heading, sizeOf(p), p.text.c_str()).x;
  return p.kind == Piece::Key ? std::max(46.0f, w + 24.0f) : w;
}
void draw(ImDrawList *dl, const Piece &p, float x, float middle) {
  const float size = sizeOf(p);
  const ImVec2 m = UiFonts::measure(Face::Heading, size, p.text.c_str());
  const float w = widthOf(p);
  if (p.kind == Piece::Key) {
    dl->AddRectFilled(ImVec2(x, middle - 25.0f), ImVec2(x + w, middle + 25.0f),
                      INK);
  }
  const ImVec2 at(x + (w - m.x) * 0.5f, middle - m.y * 0.5f);
  ImFont *font = UiFonts::pick(Face::Heading, size);
  if (p.kind == Piece::Big) {
    dl->AddText(font, size, ImVec2(at.x + 4.0f, at.y + 4.0f), INK,
                p.text.c_str());
  }
  dl->AddText(font, size, at, CREAM, p.text.c_str());
}

// The key and the move; for MILES the flags and the line to type.
std::vector<Piece> whatToPress(const View &v, uint32_t hero, bool modern) {
  const Arena::KitInfo &kit = *Arena::kitInfo(hero);
  const Scene &scene = lessons(hero)[static_cast<size_t>(v.lesson)]
                           .scenes[static_cast<size_t>(v.scene)];
  const Step &s = scene.steps[static_cast<size_t>(v.step)];
  std::vector<Piece> out;
  auto key = [&](int slot) {
    out.push_back({Piece::Key, shout(keyName(slot, modern, kit.twelveSlot))});
  };
  // In Lock In the prompt is open already.
  const bool typesOnly =
      v.terminal && v.step > 0 && scene.steps[0].slot == 8 && !v.type.empty();
  if (!typesOnly) {
    if (s.hold) {
      out.push_back({Piece::Small, shout(Text::get(Text::Id::TutorialHold))});
    }
    key(v.slot);
    for (int flag : s.flags)
      key(flag);
  }
  if (v.type.empty()) {
    const Arena::AbilityInfo *a = Arena::slotAbility(kit, v.slot);
    assert(a);
    out.push_back({Piece::Big, shout(a->name)});
  } else {
    out.push_back({Piece::Small, shout(Text::get(Text::Id::TutorialType))});
    out.push_back({Piece::Big, v.type}); // as it has to be typed
    if (!typesOnly) {
      out.push_back({Piece::Key, shout(Text::get(Text::Id::TutorialEnter))});
    }
  }
  return out;
}

// Whether there is anything to read right now. Pressing the button closes the
// window; it is back when the next moment comes.
bool panelUp(const View &v) {
  if (v.phase == Phase::Play || v.phase == Phase::Do) {
    return v.practice || (v.phase == Phase::Do && v.walk);
  }
  return true;
}

void panel(ImDrawList *dl, uint32_t hero, bool modern, double since) {
  const View &v = view();
  const Arena::KitInfo &kit = *Arena::kitInfo(hero);
  const ImU32 colour = colourOf(hero);
  const bool talking = v.talk && v.phase == Phase::Hold;

  std::vector<Piece> head;
  std::string body;
  auto say = [&](Text::Id id) {
    head.push_back({Piece::Big, shout(Text::get(id))});
  };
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
  }

  // It comes in from the left, each layer a drawing after the one behind.
  const int n = drawing(since);
  auto slide = [&](int late) {
    static const float AT[] = {-900.0f, -130.0f, 16.0f, 0.0f};
    return AT[std::clamp(n - late + 1, 0, 3)];
  };
  constexpr float TOP = 34.0f, HEAD_H = 78.0f;
  const float left = 36.0f;
  float right = left; // of the whole card: the X goes there

  // The words, on ink. Bigger when they are all there is.
  const float size = head.empty() ? 25.0f : 20.0f;
  const float bodyTop = head.empty() ? TOP + 12.0f : TOP + HEAD_H - 6.0f;
  if (!body.empty()) {
    const float wrap = head.empty() ? 470.0f : 440.0f;
    const ImVec2 m = UiFonts::measure(Face::Body, size, body.c_str(), wrap);
    const float h = m.y + 24.0f + (talking ? 42.0f : 0.0f);
    const float x = left + slide(2) + 8.0f;
    const ImVec2 a(x, bodyTop), b(x + m.x + 40.0f, bodyTop + h);
    dl->AddRectFilled(a, b, INK);
    // A stripe of the colour down the far edge.
    dl->AddRectFilled(ImVec2(b.x + 5.0f, a.y), ImVec2(b.x + 11.0f, b.y),
                      colour);
    const float tx = x + 20.0f;
    float ty = a.y + 12.0f + (head.empty() ? 0.0f : 2.0f);
    dl->AddText(UiFonts::pick(Face::Body, size), size, ImVec2(tx, ty), CREAM,
                body.c_str(), nullptr, wrap);
    ty += m.y + 10.0f;
    if (talking) {
      // On a controller any ability button does it.
      const std::string key =
          shout(PadState::active ? keyName(1, modern, kit.twelveSlot)
                                 : Text::get(Text::Id::TutorialSpace));
      const ImVec2 k = UiFonts::measure(Face::Heading, 22.0f, key.c_str());
      if ((n / 6) % 2 == 0) {
        dl->AddRectFilled(ImVec2(tx, ty), ImVec2(tx + k.x + 22.0f, ty + 28.0f),
                          colour);
      } else {
        dl->AddRect(ImVec2(tx, ty), ImVec2(tx + k.x + 22.0f, ty + 28.0f),
                    colour, 0.0f, 0, 2.0f);
      }
      dl->AddText(UiFonts::pick(Face::Heading, 22.0f), 22.0f,
                  ImVec2(tx + 11.0f, ty + 14.0f - k.y * 0.5f), CREAM,
                  key.c_str());
    }
    right = b.x;
  }

  if (!head.empty()) {
    float w = 0.0f;
    for (const Piece &p : head)
      w += widthOf(p) + GAP;
    const float x = left + slide(1);
    const ImVec2 a(x, TOP), b(x + w + 27.0f, TOP + HEAD_H);
    dl->AddRectFilled(ImVec2(a.x + 9.0f, a.y + 8.0f),
                      ImVec2(b.x + 9.0f, b.y + 8.0f), INK);
    dl->AddRectFilled(a, b, colour);
    grain(dl, a, b);
    float at = x + 20.0f;
    for (const Piece &p : head) {
      draw(dl, p, at, TOP + HEAD_H * 0.5f);
      at += widthOf(p) + GAP;
    }
    right = b.x;
  }

  // The X leaves the tutorial.
  constexpr float CLOSE = 26.0f;
  const ImVec2 at(right + 18.0f, TOP + 2.0f);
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
  ImDrawList *over = ImGui::GetWindowDrawList();
  over->AddRectFilled(at, ImVec2(at.x + CLOSE, at.y + CLOSE),
                      ImGui::IsItemHovered() ? colour : INK);
  constexpr float IN = 8.0f;
  over->AddLine(ImVec2(at.x + IN, at.y + IN),
                ImVec2(at.x + CLOSE - IN, at.y + CLOSE - IN), CREAM, 2.5f);
  over->AddLine(ImVec2(at.x + CLOSE - IN, at.y + IN),
                ImVec2(at.x + IN, at.y + CLOSE - IN), CREAM, 2.5f);
  ImGui::End();
  ImGui::PopStyleVar(2);
  if (talking && ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
    request(Command::Continue);
  }
  if (closed && leave)
    leave();
}

} // namespace

void onLeave(std::function<void()> then) { leave = std::move(then); }

void frame(uint32_t hero, bool modernControls, const Spots &spots) {
  const View &v = view();
  if (v.phase == Phase::Off || !available(hero))
    return;
  // A new card cuts in; the same one through a phase stays where it is.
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
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  if (v.phase == Phase::Hold)
    dim(dl, spots, v.radius);
  if (v.phase == Phase::Hold ||
      (v.phase == Phase::Do && v.walk && !v.practice)) {
    highlight(dl, spots, v.radius, colourOf(hero), since);
  }
  if (panelUp(v))
    panel(dl, hero, modernControls, since);
}

} // namespace HeroTutorial
