#include "WadeTrackerUi.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "ArenaData.h"
#include "ArenaDraw.h"
#include "config/WadeConfig.h"

using namespace ArenaDraw;
using namespace Arena::Tuning;
namespace W = Config::Wade;

namespace {

constexpr int POWER_SLOT = 11;
constexpr int LIVER_SLOT = 7;

// One colour per meaning: gold for the head and the Power Shot (as his
// on-top ring), a bruise's violet-pink for the body, Worn Down and the Liver
// Shot that cashes it in.
constexpr Rgb HEAD = {1.0f, 0.82f, 0.35f};
constexpr Rgb BODY = {0.96f, 0.45f, 0.82f};
constexpr Rgb INK = {0.04f, 0.03f, 0.05f};

// Pips blink when Worn Down has this long left.
constexpr float WORN_WARN_MS = 2000.0f;

bool isBody(WadePunch p) {
  return p == WadePunch::BodyJab || p == WadePunch::BodyCross;
}

int slotOf(WadePunch p) {
  switch (p) {
  case WadePunch::Jab:
    return 1;
  case WadePunch::Cross:
    return 2;
  case WadePunch::Hook:
    return 3;
  case WadePunch::BodyJab:
    return 5;
  case WadePunch::BodyCross:
    return 6;
  default:
    assert(false && "no such punch");
    return 1;
  }
}

const char *keyFor(int slot, SlotKeys::Scheme scheme) {
  return SlotKeys::label(slot, scheme, /*twelveSlot=*/true,
                         /*hasAutoAttack=*/true);
}

enum class Step { Waiting, Next, Landed };

constexpr float BADGE_H = 24.0f;
float badgeWidth(const char *key) {
  const float w =
      ImGui::GetFont()->CalcTextSizeA(14.0f, 1e4f, 0.0f, key).x + 10.0f;
  return std::max(BADGE_H, w);
}

// One punch of the combination: its key, filled once it has landed.
void badge(ImDrawList *dl, ImVec2 a, float w, WadePunch p, Step step,
           SlotKeys::Scheme scheme, float alpha) {
  const Rgb c = isBody(p) ? BODY : HEAD;
  const ImVec2 b(a.x + w, a.y + BADGE_H);
  dl->AddRectFilled(ImVec2(a.x - 2.0f, a.y - 2.0f),
                    ImVec2(b.x + 2.0f, b.y + 2.0f), rgba(INK, 0.85f * alpha),
                    6.0f);
  if (step == Step::Landed)
    dl->AddRectFilled(a, b, rgba(c, alpha), 5.0f);
  dl->AddRect(a, b, rgba(c, step == Step::Waiting ? 0.45f * alpha : alpha),
              5.0f, 0, step == Step::Next ? 2.5f : 1.5f);
  const ImU32 ink = step == Step::Landed ? rgba(INK, alpha)
                    : step == Step::Next
                        ? IM_COL32(255, 255, 255, static_cast<int>(255 * alpha))
                        : rgba(c, 0.7f * alpha);
  const char *key = keyFor(slotOf(p), scheme);
  const float textW = ImGui::GetFont()->CalcTextSizeA(14.0f, 1e4f, 0.0f, key).x;
  // No drop shadow on the filled badge: dark on light.
  dl->AddText(ImGui::GetFont(), 14.0f,
              ImVec2(a.x + (w - textW) * 0.5f, a.y + 4.0f), ink, key);
}

// The combination: the corner's call with the punches landed so far, or,
// before any call, the punches just landed. Under it, his gas.
void drawCombo(ImDrawList *dl, ImVec2 feet, const PlayerState &state,
               SlotKeys::Scheme scheme, float timeSeconds) {
  const WadeCallDef def = wadeCallDef(wadeCall(state.propX));
  const bool done = (state.kitDetail & WADE_COMBO_DONE_BIT) != 0;

  WadePunch punches[WADE_COMBO_MAX] = {};
  int count = 0, landed = 0;
  if (def.length > 0) {
    count = def.length;
    std::copy(def.seq, def.seq + def.length, punches);
    landed =
        done ? count : std::clamp(static_cast<int>(state.propY), 0, def.length);
  } else {
    for (int i = 0; i < WADE_COMBO_MAX; i++) {
      const WadePunch p = wadeComboPunch(state.kitDetail, i);
      if (p != WadePunch::None)
        punches[count++] = p;
    }
    landed = count;
  }

  const float gap = 5.0f;
  float widths[WADE_COMBO_MAX] = {};
  float total = 0.0f;
  for (int i = 0; i < count; i++) {
    widths[i] = badgeWidth(keyFor(slotOf(punches[i]), scheme));
    total += widths[i] + (i > 0 ? gap : 0.0f);
  }
  const float top = feet.y + 18.0f;
  // Quiet between fights, full once he is landing it.
  const float alpha = landed > 0 ? 1.0f : 0.7f;
  float x = feet.x - total * 0.5f;
  for (int i = 0; i < count; i++) {
    const Step step = i < landed    ? Step::Landed
                      : i == landed ? Step::Next
                                    : Step::Waiting;
    badge(dl, ImVec2(x, top), widths[i], punches[i], step, scheme, alpha);
    x += widths[i] + gap;
  }
  if (done) {
    const float flash = 0.6f + 0.4f * std::sin(timeSeconds * 24.0f);
    dl->AddRect(ImVec2(feet.x - total * 0.5f - 6.0f, top - 6.0f),
                ImVec2(feet.x + total * 0.5f + 6.0f, top + BADGE_H + 6.0f),
                IM_COL32(255, 255, 255, static_cast<int>(255 * flash)), 9.0f, 0,
                3.0f);
  }

  // Gas, in the colours of the bar on the HUD, once he has spent some.
  if (landed == 0 && state.resource >= 100)
    return;
  const float gasW = 84.0f;
  bar(dl, ImVec2(feet.x - gasW * 0.5f, top + BADGE_H + 8.0f), gasW, 5.0f,
      std::min(1.0f, state.resource / W::GAS_MAX),
      state.resource >= 25 ? IM_COL32(240, 200, 90, 255)
                           : IM_COL32(200, 110, 60, 255),
      IM_COL32(22, 18, 10, 235));
}

// A finisher's arc beside him (side 1 right, -1 left), filling from the
// bottom. Lit means: press this key now. A waiting proc beats on it.
void drawArc(ImDrawList *dl, ImVec2 centre, float radius, float side, Rgb c,
             float fill, bool lit, bool proc, const char *key,
             float timeSeconds) {
  const float half = 0.85f; // radians above and below the horizontal
  auto arc = [&](float from, float to, float r, ImU32 colour, float thick) {
    const int segments = 24;
    for (int i = 0; i <= segments; i++) {
      const float t = half - 2.0f * half * (from + (to - from) * i / segments);
      dl->PathLineTo(ImVec2(centre.x + side * std::cos(t) * r,
                            centre.y + std::sin(t) * r));
    }
    dl->PathStroke(colour, 0, thick);
  };
  // Nothing building: nothing drawn, so he stands clear between fights.
  if (!lit && fill <= 0.02f)
    return;
  arc(0.0f, 1.0f, radius, rgba(INK, lit ? 0.85f : 0.5f), lit ? 10.0f : 7.0f);
  if (!lit) {
    arc(0.0f, std::min(1.0f, fill), radius, rgba(c, 0.8f), 4.0f);
    return;
  }
  const float beat =
      0.5f + 0.5f * std::sin(timeSeconds * (proc ? 10.0f : 5.0f));
  arc(0.0f, 1.0f, radius, rgba(c, 0.25f + 0.2f * beat), 14.0f);
  arc(0.0f, 1.0f, radius, rgba(c, 1.0f), 5.0f);
  if (proc)
    arc(0.1f, 0.9f, radius + 9.0f + 3.0f * beat, rgba(c, 0.9f), 3.0f);
  // The key, at the arc's foot: the damage numbers roll by beside his chest.
  const float w = std::max(
      24.0f, ImGui::GetFont()->CalcTextSizeA(16.0f, 1e4f, 0.0f, key).x + 12.0f);
  const float mid = centre.x + side * (radius * std::cos(half) + 12.0f +
                                       w * 0.5f + (proc ? 8.0f : 0.0f));
  const float midY = centre.y + radius * std::sin(half);
  const ImVec2 a(mid - w * 0.5f, midY - 12.0f);
  const ImVec2 b(mid + w * 0.5f, midY + 12.0f);
  dl->AddRectFilled(ImVec2(a.x - 2.0f, a.y - 2.0f),
                    ImVec2(b.x + 2.0f, b.y + 2.0f), rgba(INK, 0.9f), 6.0f);
  dl->AddRectFilled(a, b, rgba(c, 1.0f), 5.0f);
  const float textW = ImGui::GetFont()->CalcTextSizeA(16.0f, 1e4f, 0.0f, key).x;
  dl->AddText(ImGui::GetFont(), 16.0f, ImVec2(mid - textW * 0.5f, midY - 9.0f),
              rgba(INK, 1.0f), key);
}

// On his feet with his hands free.
bool canThrow(const PlayerState &state) {
  return state.health > 0.0f &&
         (state.kitMode &
          (WADE_SITTING_BIT | WADE_DOWN_BIT | WADE_GUARD_BIT)) == 0;
}

} // namespace

namespace WadeTrackerUi {

bool powerShotReady(const PlayerState &state) {
  const bool open = wadeMomentum(state.kitMeter) >= W::ON_TOP ||
                    (wadeHudProcs(state.propX) & WADE_PROC_POWER_FREE) != 0;
  return canThrow(state) && open && state.resource >= W::POWER_GAS &&
         state.cooldowns[POWER_SLOT] == 0;
}

bool liverShotReady(const PlayerState &state) {
  return canThrow(state) && state.resource >= W::LIVER_GAS &&
         state.cooldowns[LIVER_SLOT] == 0;
}

void drawAround(ImDrawList *dl, ImVec2 feet, float height,
                const PlayerState &state, SlotKeys::Scheme scheme,
                int targetStacks, float timeSeconds) {
  assert(dl != nullptr);
  assert(state.characterId == Arena::CharacterId::Wade);
  // Down or on the stool he has other things to read.
  if (state.health <= 0.0f ||
      (state.kitMode & (WADE_DOWN_BIT | WADE_SITTING_BIT)) != 0)
    return;
  drawCombo(dl, feet, state, scheme, timeSeconds);

  const int procs = wadeHudProcs(state.propX);
  const ImVec2 centre(feet.x, feet.y - height * 0.5f);
  const float radius = std::max(44.0f, height * 0.62f);
  // Power Shot: fills with momentum toward "on top".
  drawArc(dl, centre, radius, -1.0f, HEAD,
          wadeMomentum(state.kitMeter) / W::ON_TOP, powerShotReady(state),
          (procs & (WADE_PROC_POWER_FREE | WADE_PROC_POWER_HARD)) != 0,
          keyFor(POWER_SLOT, scheme), timeSeconds);
  // Liver Shot: fills with the target's Worn Down. It can be thrown at any
  // time, so it lights only when it is worth it: a proc, or full stacks.
  const bool liverProc =
      (procs & (WADE_PROC_LIVER_HARD | WADE_PROC_LIVER_HALF)) != 0;
  drawArc(dl, centre, radius, 1.0f, BODY,
          static_cast<float>(targetStacks) / W::WORN_MAX,
          liverShotReady(state) && targetStacks > 0 &&
              (liverProc || targetStacks >= W::WORN_MAX),
          liverProc, keyFor(LIVER_SLOT, scheme), timeSeconds);
}

float wornPipX(ImVec2 at, float pipSize, int i) {
  const float gap = 3.0f;
  const float total = W::WORN_MAX * pipSize + (W::WORN_MAX - 1) * gap;
  return at.x - total * 0.5f + i * (pipSize + gap) + pipSize * 0.5f;
}

void drawWorn(ImDrawList *dl, ImVec2 at, float pipSize, uint8_t worn,
              float timeSeconds, int taken, bool pulling) {
  // Just the pips, no bar: lit ones inked, empty ones a ghost of a pip to
  // show room for more. When his Liver Shot pulls them, the empties drop
  // at the press and the lit ones leave one by one (Noah, 2026-12-29).
  const int stacks = std::max(0, wadeWornStacks(worn) - taken);
  if (wadeWornStacks(worn) <= 0)
    return;
  float alpha = 1.0f;
  if (wadeWornLeftMs(worn) < WORN_WARN_MS)
    alpha = 0.55f + 0.45f * std::sin(timeSeconds * 14.0f);
  const float gap = 3.0f;
  const float total = W::WORN_MAX * pipSize + (W::WORN_MAX - 1) * gap;
  const float x0 = at.x - total * 0.5f, y0 = at.y - pipSize * 0.5f;
  for (int i = 0; i < W::WORN_MAX; i++) {
    const ImVec2 a(x0 + i * (pipSize + gap), y0);
    const ImVec2 b(a.x + pipSize, a.y + pipSize);
    if (i < stacks) {
      dl->AddRectFilled(ImVec2(a.x - 1.5f, a.y - 1.5f),
                        ImVec2(b.x + 1.5f, b.y + 1.5f), rgba(INK, alpha),
                        2.5f);
      dl->AddRectFilled(a, b, rgba(BODY, alpha), 1.5f);
    } else if (!pulling && i >= wadeWornStacks(worn)) {
      dl->AddRectFilled(a, b, rgba(BODY, 0.10f), 1.5f);
      dl->AddRect(a, b, rgba(BODY, 0.30f), 1.5f);
    }
  }
}
} // namespace WadeTrackerUi
