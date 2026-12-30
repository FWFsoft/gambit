// World rendering for the arena: ground markers, characters, enemies, attack
// effects and floating text. The HUD lives in ArenaHud.cpp.

#include "ArenaView.h"

#include <imgui.h>

#include <algorithm>
#include <cassert>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ArenaDraw.h"
#include "BossReveal.h"
#include "CameraMoment.h"
#include "CharacterRegistry.h"
#include "ClientPrediction.h"
#include "CollisionSystem.h"
#include "Effect.h"
#include "EffectTracker.h"
#include "Enemy.h"
#include "EventBus.h"
#include "HeroTutorial.h"
#include "ImpactFrame.h"
#include "Infusions.h"
#include "Logger.h"
#include "LookStudy.h"
#include "MeterLayout.h"
#include "PresentationLayer.h"
#include "RunEndingClient.h"
#include "Text.h"
#include "Texture.h"
#include "TextureManager.h"
#include "WadeTrackerUi.h"
#include "config/LookConfig.h"
#include "config/MinaConfig.h"
#include "config/ScreenConfig.h"
#include "config/ValthorConfig.h"
#include "config/VolgoreConfig.h"
#include "config/WadeConfig.h"
#include "config/WorldScale.h"

using namespace ArenaDraw;

namespace {

constexpr float PROJECTILE_HEIGHT = 24.0f; // drawn this far above the ground
// Where Wade's punches land on a body, above its feet.
constexpr float PUNCH_HEIGHT = 50.0f;
constexpr float HIT_SPARK_MS = 170.0f;
// The sprite forge's camera: one sheet pixel is this many metres
// (tools/sprite_forge/forge.py PIXEL_SIZE). Live heroes use it to stand
// exactly as tall as their sprites.
constexpr float LIVE_METRES_PER_SPRITE_PIXEL = 0.0215f;
constexpr float SHIP_DRAW_SIZE = 192.0f; // the old flat sprite (fallback)
// How each ship tier (Arena::Tuning::SHIP_TIER_*) is drawn: its forge sheet,
// the sheet column (direction) that matches the crash (cab lower left,
// rockets upper right), and where its ground centre stands relative to the
// ship's centre, so the dug-out ship sits on the crash site.
struct ShipTierLook {
  const char *actor;
  int direction;
  float offsetX, offsetY;
  float shadowRadius;
};
constexpr ShipTierLook SHIP_TIER_LOOK[Arena::Tuning::SHIP_TIER_COUNT] = {
    {"Ship", 0, 0.0f, 0.0f, 220.0f},
    {"ShipPatched", 1, -20.0f, -90.0f, 230.0f},
    {"ShipFort", 1, -20.0f, -90.0f, 270.0f},
};

ImTextureID textureId(const Texture *texture) {
  return (ImTextureID)(intptr_t)texture->getID();
}

// --- The look ---------------------------------------------------------------
// While renderWorld draws into the presentation layer's scene target, the
// scene's alpha channel is an emissive mask: what is drawn "glow" (ImGui's
// normal blend) blooms, what is drawn "matte" (sprites, shadows) does not
// and hides the glow behind it. See PresentationLayer.h.
struct LookState {
  PresentationLayer *layer = nullptr; // null: the look is off this frame
  bool shadowChannel =
      false;             // entity pass: shadows have a channel of their own
  float bodyLift = 0.0f; // LookStudy "value": light added to a body's colours
};
LookState look;

void glowCallback(const ImDrawList *, const ImDrawCmd *) {
  PresentationLayer::blendGlow();
}
void matteCallback(const ImDrawList *, const ImDrawCmd *) {
  PresentationLayer::blendMatte();
}
void resolveCallback(const ImDrawList *, const ImDrawCmd *cmd) {
  static_cast<PresentationLayer *>(cmd->UserCallbackData)->resolve();
}
// The selected target's rim (enemy or crewmate): a white line of light
// around its silhouette.
constexpr ImU32 SELECTED_RIM = IM_COL32(240, 246, 255, 235);

void addCallback(const ImDrawList *, const ImDrawCmd *) {
  PresentationLayer::blendAdd();
}
// LookStudy "value": the same, but it leaves the emissive mask alone, so a lit
// body does not bloom.
void addMatteCallback(const ImDrawList *, const ImDrawCmd *) {
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
}
// Light added over what was just drawn, then back to the scene's blend.
void beginAdd(ImDrawList *dl) { dl->AddCallback(addCallback, nullptr); }
void endAdd(ImDrawList *dl) {
  if (look.layer) {
    dl->AddCallback(glowCallback, nullptr);
  } else {
    dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
  }
}
void beginMatte(ImDrawList *dl) {
  if (look.layer)
    dl->AddCallback(matteCallback, nullptr);
}
void endMatte(ImDrawList *dl) {
  if (look.layer)
    dl->AddCallback(glowCallback, nullptr);
}

// Shadows are matte. In the entity pass they go to draw channel 0, which is
// emitted before every entity, so no shadow is ever painted over a body.
struct ShadowScope {
  ImDrawList *dl;
  explicit ShadowScope(ImDrawList *list) : dl(list) {
    if (look.shadowChannel) {
      dl->ChannelsSetCurrent(0);
    } else {
      beginMatte(dl);
    }
  }
  ~ShadowScope() {
    if (look.shadowChannel) {
      dl->ChannelsSetCurrent(1);
    } else {
      endMatte(dl);
    }
  }
  ShadowScope(const ShadowScope &) = delete;
  ShadowScope &operator=(const ShadowScope &) = delete;
};

// LookStudy "value": sprites drawn inside this scope are lit by `amount`.
ImU32 multiplyColor(ImU32 a, ImU32 b);
struct BodyLift {
  explicit BodyLift(float amount) {
    look.bodyLift = look.layer ? amount : 0.0f;
  }
  ~BodyLift() { look.bodyLift = 0.0f; }
};

// Draw a sprite cell standing on `feet`. The quad is scaled and rotated
// around the feet so characters can lean, squash and fall over.
// How thick a target's rim is, in layout pixels.
constexpr float OUTLINE_PX = 3.0f;

// `light` (if not 0) is added over the whole sprite afterwards (the hover
// glow). `outline` (if not 0) is a line of that colour around the sprite's
// silhouette (the selected target's rim, PresentationLayer::outlineCallback).
// The two are independent and can both show.
// Bodies drawn this frame, kept so the ones an effect covers can be drawn
// again, faintly, on top of it (Clarity: the playbook's fire breath).
struct BodyQuad {
  ImTextureID texture;
  ImVec2 corner[4];
  ImVec2 uv[4];
  ImU32 color;
};
std::vector<BodyQuad> bodyQuads;
std::vector<BodyQuad> *bodyLog = nullptr; // set while enemies are drawn

void drawSprite(ImDrawList *dl, const Texture *texture, int srcX, int srcY,
                int srcW, int srcH, ImVec2 feet, float scaleX, float scaleY,
                float rotation, bool flipX, ImU32 color, ImU32 light = 0,
                ImU32 outline = 0) {
  float w = srcW * scaleX;
  float h = srcH * scaleY;
  float cosR = std::cos(rotation);
  float sinR = std::sin(rotation);
  auto corner = [&](float lx, float ly) {
    return ImVec2(feet.x + lx * cosR - ly * sinR,
                  feet.y + lx * sinR + ly * cosR);
  };
  ImVec2 topLeft = corner(-w * 0.5f, -h);
  ImVec2 topRight = corner(w * 0.5f, -h);
  ImVec2 bottomRight = corner(w * 0.5f, 0.0f);
  ImVec2 bottomLeft = corner(-w * 0.5f, 0.0f);

  float texW = static_cast<float>(texture->getWidth());
  float texH = static_cast<float>(texture->getHeight());
  float u0 = srcX / texW;
  float u1 = (srcX + srcW) / texW;
  float v0 = srcY / texH;
  float v1 = (srcY + srcH) / texH;
  if (flipX)
    std::swap(u0, u1);

  // The impact frame: bodies are black ink for the beat (ImpactFrame.h).
  const bool ink = ImpactFrame::active();
  if (ink) {
    const int k = static_cast<int>(Config::Look::IMPACT_INK * 255.0f + 0.5f);
    color = IM_COL32(k, k, k, (color >> IM_COL32_A_SHIFT) & 0xFF);
  }
  beginMatte(dl);
  dl->AddImageQuad(textureId(texture), topLeft, topRight, bottomRight,
                   bottomLeft, ImVec2(u0, v0), ImVec2(u1, v0), ImVec2(u1, v1),
                   ImVec2(u0, v1), color);
  endMatte(dl);
  if (bodyLog) {
    bodyLog->push_back({textureId(texture),
                        {topLeft, topRight, bottomRight, bottomLeft},
                        {ImVec2(u0, v0), ImVec2(u1, v0), ImVec2(u1, v1),
                         ImVec2(u0, v1)},
                        color});
  }
  if (!ink && look.bodyLift > 0.0f && (color >> IM_COL32_A_SHIFT) == 255) {
    const int k = static_cast<int>(255 * std::min(1.0f, look.bodyLift));
    dl->AddCallback(addMatteCallback, nullptr);
    dl->AddImageQuad(textureId(texture), topLeft, topRight, bottomRight,
                     bottomLeft, ImVec2(u0, v0), ImVec2(u1, v0), ImVec2(u1, v1),
                     ImVec2(u0, v1),
                     multiplyColor(color, IM_COL32(k, k, k, 255)));
    endAdd(dl);
  }
  if (light != 0) {
    beginAdd(dl);
    dl->AddImageQuad(textureId(texture), topLeft, topRight, bottomRight,
                     bottomLeft, ImVec2(u0, v0), ImVec2(u1, v0), ImVec2(u1, v1),
                     ImVec2(u0, v1), light);
    endAdd(dl);
  }
  if (outline != 0 && w > 1.0f && h > 1.0f) {
    // The quad grows by the line's width on every side (its UVs with it),
    // so the line has room outside the cell.
    const float pad = OUTLINE_PX + 1.0f;
    const float du = (u1 - u0) * pad / w, dv = (v1 - v0) * pad / h;
    PresentationLayer::OutlineParams params;
    params.u0 = u0;
    params.v0 = v0;
    params.u1 = u1;
    params.v1 = v1;
    params.radiusTexels = OUTLINE_PX / std::max(0.01f, std::abs(scaleX));
    params.glow = look.layer != nullptr;
    dl->AddCallback(PresentationLayer::outlineCallback, &params,
                    sizeof(params));
    dl->AddImageQuad(textureId(texture), corner(-w * 0.5f - pad, -h - pad),
                     corner(w * 0.5f + pad, -h - pad),
                     corner(w * 0.5f + pad, pad), corner(-w * 0.5f - pad, pad),
                     ImVec2(u0 - du, v0 - dv), ImVec2(u1 + du, v0 - dv),
                     ImVec2(u1 + du, v1 + dv), ImVec2(u0 - du, v1 + dv),
                     outline);
    dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
    if (look.layer)
      dl->AddCallback(glowCallback, nullptr);
  }
}

// The sprite's own silhouette, laid on the ground away from the key light
// (the same light the forge bakes into the sprites). `base` is the bottom
// centre of the cell and `feetLift` how far above it the feet line is.
void drawCastShadow(ImDrawList *dl, const Texture *texture, int srcX, int srcY,
                    int srcW, int srcH, ImVec2 base, float feetLift,
                    float scaleX, float scaleY, bool flipX) {
  if (!look.layer)
    return;
  ShadowScope scope(dl);
  float w = srcW * scaleX;
  float h = srcH * scaleY;
  float groundY = base.y - feetLift;
  // `up` is measured from the cell's bottom edge; the shadow of a point is
  // sheared by its height above the ground.
  auto corner = [&](float lx, float up) {
    float height = up - feetLift;
    return ImVec2(base.x + lx + height * Config::Look::SHADOW_SHEAR_X,
                  groundY + height * Config::Look::SHADOW_SHEAR_Y);
  };
  float texW = static_cast<float>(texture->getWidth());
  float texH = static_cast<float>(texture->getHeight());
  float u0 = srcX / texW;
  float u1 = (srcX + srcW) / texW;
  float v0 = srcY / texH;
  float v1 = (srcY + srcH) / texH;
  if (flipX)
    std::swap(u0, u1);
  dl->AddImageQuad(
      textureId(texture), corner(-w * 0.5f, h), corner(w * 0.5f, h),
      corner(w * 0.5f, 0.0f), corner(-w * 0.5f, 0.0f), ImVec2(u0, v0),
      ImVec2(u1, v0), ImVec2(u1, v1), ImVec2(u0, v1),
      IM_COL32(0, 0, 0,
               static_cast<int>(255 * Config::Look::CAST_SHADOW_ALPHA)));
}

ImU32 multiplyColor(ImU32 a, ImU32 b) {
  auto ch = [](ImU32 c, int shift) { return (c >> shift) & 0xFF; };
  return IM_COL32(ch(a, IM_COL32_R_SHIFT) * ch(b, IM_COL32_R_SHIFT) / 255,
                  ch(a, IM_COL32_G_SHIFT) * ch(b, IM_COL32_G_SHIFT) / 255,
                  ch(a, IM_COL32_B_SHIFT) * ch(b, IM_COL32_B_SHIFT) / 255,
                  ch(a, IM_COL32_A_SHIFT) * ch(b, IM_COL32_A_SHIFT) / 255);
}

// How long the Altar Fiend's roar shows after its cue lands
// (camera_moments.csv).
constexpr float ROAR_SECONDS = 1.5f;

// The floor bursting under the Iron Juggernaut's fists (his reveal): low
// ragged dust rolling out and hot sparks thrown up. `t` is seconds since the
// hit. Every puff has its own size, speed and heading, so it is never a ring.
void drawSlamBurst(ImDrawList *dl, ImTextureID soft, ImVec2 at, float t,
                   float zoom) {
  auto noise = [](uint32_t i, uint32_t k) {
    uint32_t h = i * 2654435761u + k * 40503u + 977u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return (h & 0xFFFFu) / 65535.0f;
  };
  auto cloud = [&](ImVec2 p, float rx, float ry, int r, int g, int b, float a) {
    dl->AddImage(soft, ImVec2(p.x - rx, p.y - ry), ImVec2(p.x + rx, p.y + ry),
                 ImVec2(0, 0), ImVec2(1, 1),
                 IM_COL32(r, g, b, static_cast<int>(255.0f * a)));
  };
  if (t < 0.22f) { // the flash where they land
    const float k = 1.0f - t / 0.22f;
    cloud(at, 190.0f * zoom, 85.0f * zoom, 255, 170, 90, 0.75f * k);
  }
  constexpr float DUST_SECONDS = 0.95f;
  for (uint32_t i = 0; i < 46; i++) {
    const float k = t / (DUST_SECONDS * (0.55f + 0.45f * noise(i, 1)));
    if (k >= 1.0f)
      continue;
    const float angle = 6.2832f * (i + 2.0f * noise(i, 2)) / 46.0f;
    const float eased = 1.0f - (1.0f - k) * (1.0f - k);
    const float out = (20.0f + (50.0f + 190.0f * noise(i, 3)) * eased) * zoom;
    const float size = (42.0f + 58.0f * noise(i, 4)) * (0.5f + 0.8f * k) * zoom;
    const ImVec2 p(at.x + std::cos(angle) * out,
                   at.y + std::sin(angle) * out * 0.5f -
                       (8.0f + 34.0f * noise(i, 11)) * k * zoom);
    const float light = 0.75f + 0.35f * noise(i, 12);
    cloud(p, size, size * 0.7f, static_cast<int>(168 * light),
          static_cast<int>(142 * light), static_cast<int>(122 * light),
          0.7f * (1.0f - k));
  }
  for (uint32_t i = 0; i < 26; i++) {
    const float k = t / (0.35f + 0.4f * noise(i, 5));
    if (k >= 1.0f)
      continue;
    const float angle = 6.2832f * noise(i, 6);
    auto where = [&](float q) {
      const float out = (20.0f + 210.0f * noise(i, 7) * q) * zoom;
      const float lift =
          4.0f * q * (1.0f - q) * (30.0f + 90.0f * noise(i, 8)) * zoom;
      return ImVec2(at.x + std::cos(angle) * out,
                    at.y + std::sin(angle) * out * 0.5f - lift);
    };
    dl->AddLine(where(std::max(0.0f, k - 0.07f)), where(k),
                IM_COL32(255, 185, 90, static_cast<int>(245 * (1.0f - k))),
                (1.4f + 1.6f * noise(i, 9)) * zoom);
  }
}

// Contact shadow. `alpha` is relative: 0.35 is a body standing on the ground.
void drawShadow(ImDrawList *dl, ImVec2 feet, float radius,
                float alpha = 0.35f) {
  if (!look.layer) {
    dl->AddEllipseFilled(feet, ImVec2(radius, radius * 0.38f),
                         IM_COL32(0, 0, 0, static_cast<int>(255 * alpha)), 0.0f,
                         20);
    return;
  }
  // The look: a soft blob that is darkest right under the feet.
  ShadowScope scope(dl);
  float w = radius * Config::Look::CONTACT_SHADOW_WIDTH;
  float h = w * Config::Look::CONTACT_SHADOW_SQUASH;
  float a = std::min(1.0f, alpha / 0.35f * Config::Look::CONTACT_SHADOW_ALPHA);
  dl->AddImage((ImTextureID)(intptr_t)look.layer->softBlobTexture(),
               ImVec2(feet.x - w, feet.y - h), ImVec2(feet.x + w, feet.y + h),
               ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
               IM_COL32(0, 0, 0, static_cast<int>(255 * a)));
}

// Short tag for an effect, used above enemies where space is tight.
const char *effectTag(EffectType type) {
  switch (type) {
  case EffectType::Slow:
    return "SLOW";
  case EffectType::Haste:
    return "HASTE";
  case EffectType::Weakened:
    return "WEAK";
  case EffectType::Empowered:
    return "EMP";
  case EffectType::Vulnerable:
    return "VULN";
  case EffectType::Fortified:
    return "FORT";
  case EffectType::Wound:
    return "WND";
  case EffectType::Mend:
    return "MEND";
  case EffectType::Expose:
    return "EXPO";
  case EffectType::Guard:
    return "GRD";
  case EffectType::Stunned:
    return "STUN";
  case EffectType::Berserk:
    return "BSRK";
  case EffectType::Snared:
    return "SNARE";
  case EffectType::Confused:
    return "CONF";
  case EffectType::Doomed:
    return "DOOM";
  case EffectType::Silenced:
    return "SIL";
  case EffectType::Marked:
    return "MARK";
  default:
    return EffectRegistry::getName(type);
  }
}

// Frame index for an 8-direction strip laid out S, SE, E, NE, N, NW, W, SW.
const char *objectiveLabel(ObjectiveType type) {
  switch (type) {
  case ObjectiveType::AlienScrapyard:
    return Text::cstr(Text::Id::ObjScrapyard);
  case ObjectiveType::DerelictTurret:
    return Text::cstr(Text::Id::ObjDerelictTurret);
  case ObjectiveType::CaptureOutpost:
    return Text::cstr(Text::Id::ObjOutpost);
  case ObjectiveType::SalvageMedpacks:
    return Text::cstr(Text::Id::ObjMedPod);
  case ObjectiveType::RecoverProbe:
    return Text::cstr(Text::Id::ObjCrashedProbe);
  case ObjectiveType::SaveTheFrogs:
    return Text::cstr(Text::Id::ObjFrogs);
  case ObjectiveType::NoxiousGas:
    return Text::cstr(Text::Id::ObjToxicSpores);
  case ObjectiveType::LittleJohn:
    return Text::cstr(Text::Id::ObjGuardedGate);
  case ObjectiveType::DigPitTrap:
    return Text::cstr(Text::Id::ObjPitTrap);
  case ObjectiveType::StringTripwire:
    return Text::cstr(Text::Id::ObjTripwire);
  }
  return Text::cstr(Text::Id::ObjGeneric);
}

int directionFrame(float dirX, float dirY) {
  float degrees = std::atan2(dirY, dirX) * 180.0f / PI; // E = 0, S = 90
  int index = static_cast<int>(std::lround((90.0f - degrees) / 45.0f));
  return ((index % 8) + 8) % 8;
}

} // namespace

ArenaView::ArenaView(ArenaClient *arena, ClientPrediction *prediction,
                     EffectTracker *effects, Camera *camera)
    : arena(arena), prediction(prediction), effects(effects), camera(camera) {
  prediction->setArena(arena);
  // Picking up an infusion says what it is and what to do with it.
  EventBus::instance().subscribe<ItemPickedUpEvent>(
      [this](const ItemPickedUpEvent &e) { onLocalPickup(e.itemId); });
}

std::vector<Meters::LayoutWindow> ArenaView::meterLayout() const {
  std::vector<Meters::LayoutWindow> out;
  for (const auto &w : meterWindows) {
    out.push_back({w.stat, w.segment, w.collapsed, w.locked, w.docked, w.x, w.y,
                   w.w, w.h});
  }
  return out;
}

ArenaView::~ArenaView() { flushMeterLayout(); }

void ArenaView::useMeterLayout(PlayerProfile::Store *store,
                               const std::string &legacyPath) {
  profileStore = store;
  if (!store)
    return;
  std::vector<Meters::LayoutWindow> loaded = store->get().meterLayout;
  if (loaded.empty() && store->isNew() && !legacyPath.empty()) {
    // The first launch after the player save: bring the old file along.
    std::string error;
    if (Meters::loadLayout(
            legacyPath, static_cast<float>(Config::Screen::WIDTH),
            static_cast<float>(Config::Screen::HEIGHT), loaded, error)) {
      store->get().meterLayout = loaded;
      store->save();
      Logger::info("Meters: imported the old layout file " + legacyPath);
    }
  }
  if (!loaded.empty()) {
    meterWindows.clear();
    nextMeterWindowId = 1;
    for (const auto &l : loaded) {
      MeterWindow w;
      w.id = nextMeterWindowId++;
      w.stat = l.stat;
      w.segment = l.segment;
      w.collapsed = l.collapsed;
      w.locked = l.locked;
      w.docked = l.docked;
      w.x = l.x;
      w.y = l.y;
      w.w = l.w;
      w.h = l.h;
      w.place = !l.docked; // a docked one is placed by the stack
      meterWindows.push_back(w);
    }
    Logger::info("Meters: layout restored from the player profile");
  }
  meterLayoutSeen = meterLayoutSaved = Meters::serializeLayout(meterLayout());
}

void ArenaView::flushMeterLayout() {
  if (!profileStore)
    return;
  const std::string now = Meters::serializeLayout(meterLayout());
  if (now == meterLayoutSaved)
    return;
  profileStore->get().meterLayout = meterLayout();
  profileStore->save();   // logs its own failure
  meterLayoutSaved = now; // do not retry every frame
}

// Called every frame the meters draw: writes once the layout has stayed
// the same for a moment, so a drag is one write, not sixty a second.
void ArenaView::keepMeterLayout() {
  if (!profileStore)
    return;
  const std::string now = Meters::serializeLayout(meterLayout());
  const double t = ImGui::GetTime();
  if (now != meterLayoutSeen) {
    meterLayoutSeen = now;
    meterLayoutChangedAt = t;
  } else if (now != meterLayoutSaved && t - meterLayoutChangedAt >= 0.6) {
    flushMeterLayout();
  }
}

void ArenaView::onLocalPickup(uint32_t itemId) {
  if (!Arena::PickupId::isInfusion(itemId))
    return;
  Arena::Genus genus = Arena::PickupId::infusionGenus(itemId);
  const Arena::InfusionPartInfo &part =
      Arena::partInfo(Arena::PickupId::infusionPart(itemId));
  std::string title =
      Text::fmt(Text::Id::BannerPickupTitle,
                {{"genus", Arena::genusName(genus)}, {"part", part.name}});
  for (char &ch : title)
    ch = static_cast<char>(std::toupper(ch));
  // A handful at once is one banner, not a stack of them; each still
  // flashes.
  if (timeSeconds - lastPickupBanner > 2.0f) {
    arena->pushBanner(title, Text::get(Text::Id::BannerPickupSub),
                      themeHot(genusTheme(genus), 1.0f), 2600.0f);
    lastPickupBanner = timeSeconds;
  }
  pickupFlashGenus = genus;
  pickupFlashUntil = timeSeconds + 0.7f;
}

// ---------------------------------------------------------------------------
// Sprites
// ---------------------------------------------------------------------------

namespace {
// The playable hero an actor sheet belongs to, by name: "Jeff" for Jeff and
// JeffTreads, "Kade" for KadeMirror. The longest match wins. "" for enemies,
// the ship and props, which are loaded up front.
std::string heroOwning(const std::string &actor) {
  std::string best;
  for (const CharacterDefinition &hero :
       CharacterRegistry::instance().getAllCharacters()) {
    if (hero.name.size() > best.size() &&
        actor.compare(0, hero.name.size(), hero.name) == 0) {
      best = hero.name;
    }
  }
  return best;
}
} // namespace

void ArenaView::preload() {
  if (manifestLoaded)
    return;
  if (!preloading) {
    preloading = true;
    // What loadManifest() reads, then the sheets of the crew that gets up
    // from the wreck: Wade and the three CPUs (MatchDirector::fillCrew).
    // Another hero there would only load when first drawn, as always.
    std::vector<std::string> paths = {"assets/cutscene/ship.png"};
    std::vector<std::string> crew;
    std::string line;
    std::ifstream sprites("assets/sprites/manifest.txt");
    while (std::getline(sprites, line)) {
      std::istringstream in(line);
      std::string word;
      while (in >> word) {
        if (word.rfind("assets/", 0) == 0)
          paths.push_back(word);
      }
    }
    std::ifstream actors("assets/sprites/actors/manifest.txt");
    while (std::getline(actors, line)) {
      std::istringstream in(line);
      std::string kind, name, path;
      in >> kind >> name >> path;
      if (kind != "actor")
        continue;
      const std::string hero = heroOwning(name);
      if (hero.empty()) {
        paths.push_back(path);
      } else if (hero == "Wade" || hero == "Isaac" || hero == "Zephyr" ||
                 hero == "Volgore") {
        crew.push_back(path);
      }
    }
    paths.insert(paths.end(), crew.begin(), crew.end());
    paths.push_back("assets/ship.png");
    TextureManager::instance().prefetch(std::move(paths));
  }
  if (!TextureManager::instance().uploadPrefetched()) {
    preloading = false;
    loadManifest(); // everything it asks for is in
  }
}

void ArenaView::loadManifest() {
  if (manifestLoaded)
    return;
  manifestLoaded = true;

  std::ifstream file("assets/sprites/manifest.txt");
  if (!file.is_open()) {
    Logger::error("ArenaView: assets/sprites/manifest.txt not found. Run "
                  "tools/sprite_pipeline/build_sprites.py");
    return;
  }
  std::string line;
  while (std::getline(file, line)) {
    std::istringstream in(line);
    std::string kind, name, path;
    in >> kind;
    if (kind == "character") {
      CharacterSprite sprite;
      in >> name >> path >> sprite.cellW >> sprite.cellH >> sprite.directions;
      sprite.texture = TextureManager::instance().get(path);
      if (sprite.texture)
        characterSprites[name] = sprite;
    } else if (kind == "enemy") {
      EnemySprite sprite;
      std::string genus;
      int tier;
      in >> name >> genus >> tier >> path >> sprite.cellW >> sprite.cellH >>
          sprite.idleFrames >> sprite.runFrames >> sprite.dieFrames;
      sprite.texture = TextureManager::instance().get(path);
      if (sprite.texture)
        enemySprites[name] = sprite;
    } else if (kind == "fx") {
      FxSprite sprite;
      in >> name >> path >> sprite.cellW >> sprite.cellH >> sprite.frames;
      sprite.texture = TextureManager::instance().get(path);
      if (sprite.texture)
        fxSprites[name] = sprite;
    }
  }
  // Fully animated actors baked by tools/sprite_forge.
  std::ifstream actors("assets/sprites/actors/manifest.txt");
  while (actors.is_open() && std::getline(actors, line)) {
    std::istringstream in(line);
    std::string kind, name;
    in >> kind >> name;
    if (kind == "actor") {
      ActorSheet sheet;
      std::string path;
      in >> path >> sheet.cellW >> sheet.cellH >> sheet.pivotX >>
          sheet.pivotY >> sheet.columns;
      if (!(in >> sheet.scale))
        sheet.scale = 1.0f;
      std::string filter;
      sheet.smooth = (in >> filter) && filter == "smooth";
      sheet.path = path;
      sheet.name = name;
      sheet.hero = heroOwning(name);
      // Decoded once every anim line is read (below): an actor with a live
      // model needs no sheet at all.
      const bool present = std::ifstream(path).good();
      if (!present)
        Logger::error("ArenaView: actor sheet missing: " + path);
      if (present) {
        auto anims = std::move(actorSheets[name].anims);
        actorSheets[name] = sheet;
        actorSheets[name].anims = std::move(anims);
      }
    } else if (kind == "pages") {
      // pages <actor> <rows per page> <count>: after its actor line.
      auto it = actorSheets.find(name);
      if (it != actorSheets.end()) {
        in >> it->second.pageRows >> it->second.pageCount;
        assert(it->second.pageRows > 0 && it->second.pageCount >= 1);
      }
    } else if (kind == "anim") {
      std::string clip;
      ActorAnim anim;
      int loop = 1;
      in >> clip >> anim.start >> anim.frames >> anim.fps >> loop;
      anim.loop = loop != 0;
      auto old = actorSheets[name].anims.find(clip);
      if (old != actorSheets[name].anims.end()) {
        anim.sockets = std::move(old->second.sockets);
      }
      actorSheets[name].anims[clip] = anim;
    } else if (kind == "socket") {
      // socket <actor> <clip> x,y,roll,front ... (one per direction x frame)
      std::string clip, entry;
      in >> clip;
      std::vector<ActorSocket> &sockets = actorSheets[name].anims[clip].sockets;
      sockets.clear();
      while (in >> entry) {
        ActorSocket socket;
        int front = 1;
        if (std::sscanf(entry.c_str(), "%f,%f,%f,%d", &socket.x, &socket.y,
                        &socket.rollDeg, &front) == 4) {
          socket.front = front != 0;
          sockets.push_back(socket);
        }
      }
    }
  }
  // One way to draw a character: every actor with a live model that plays
  // all of its clips is drawn in 3D. The rest (props, rigid bodies) keep
  // their sheets. Enemies, the ship and props are shared by every match
  // and first seen mid-fight, so decode their sheets now rather than as
  // one spawns; heroes' load with their hero (loadHeroSheets).
  int live = 0;
  for (auto &[name, sheet] : actorSheets) {
    if (sheet.path.empty())
      continue;
    std::vector<std::string> clips;
    for (const auto &[clip, anim] : sheet.anims)
      clips.push_back(clip);
    sheet.live = liveHeroes.covers(name, clips);
    if (sheet.live) {
      live++;
    } else if (sheet.hero.empty()) {
      loadSheetTexture(sheet);
    }
  }
  loadShoulders();
  loadFists();
  for (auto it = actorSheets.begin(); it != actorSheets.end();) {
    // Anim lines without a usable actor line, or an eager sheet that failed.
    if (it->second.path.empty() || it->second.failed) {
      it = actorSheets.erase(it);
    } else {
      ++it;
    }
  }

  shipTexture = TextureManager::instance().get("assets/ship.png");
  Logger::info("ArenaView: loaded " + std::to_string(characterSprites.size()) +
               " character, " + std::to_string(enemySprites.size()) +
               " enemy and " + std::to_string(fxSprites.size()) +
               " fx sprites, " + std::to_string(actorSheets.size()) +
               " animated actors (" + std::to_string(live) + " live 3D)");
}

const ArenaView::CharacterSprite *
ArenaView::characterSprite(uint32_t characterId) {
  loadManifest();
  const CharacterDefinition *definition =
      CharacterRegistry::instance().getCharacter(characterId);
  if (!definition)
    return nullptr;
  auto it = characterSprites.find(definition->name);
  return it == characterSprites.end() ? nullptr : &it->second;
}

const ArenaView::ActorSheet *
ArenaView::actorFor(const std::string &name) const {
  auto it = actorSheets.find(name);
  if (it == actorSheets.end())
    return nullptr;
  if (it->second.live)
    return &it->second;
  if (!it->second.texture && !it->second.failed) {
    loadHeroSheets(it->second.hero);
  }
  return it->second.texture ? &it->second : nullptr;
}

bool ArenaView::loadSheetTexture(ActorSheet &sheet) {
  sheet.texture = TextureManager::instance().get(sheet.path);
  // Toon-style sheets are smooth art: filter them linearly.
  if (sheet.texture && sheet.smooth)
    sheet.texture->setSmooth(true);
  sheet.pages.clear();
  const std::string stem = sheet.path.substr(0, sheet.path.size() - 4);
  for (int k = 1; sheet.texture && k < sheet.pageCount; k++) {
    Texture *page =
        TextureManager::instance().get(stem + "." + std::to_string(k) + ".png");
    if (!page) {
      Logger::error("ArenaView: sheet page missing: " + stem + "." +
                    std::to_string(k) + ".png");
      sheet.texture = nullptr;
      break;
    }
    if (sheet.smooth)
      page->setSmooth(true);
    sheet.pages.push_back(page);
  }
  sheet.failed = sheet.texture == nullptr;
  return sheet.texture != nullptr;
}

void ArenaView::loadHeroSheets(const std::string &hero) const {
  // All of a hero's sheets at once (Jeff's treads, Kade's mirror...), so
  // a form or kit change mid-fight never stalls on decoding a sheet.
  assert(!hero.empty() && "eager sheets are loaded by loadManifest");
  int loaded = 0;
  for (auto &[name, sheet] : actorSheets) {
    if (sheet.hero != hero || sheet.texture || sheet.failed || sheet.live) {
      continue;
    }
    if (loadSheetTexture(sheet))
      loaded++;
  }
  Logger::info("ArenaView: loaded " + std::to_string(loaded) +
               " actor sheets for " + hero);
}

int ArenaView::actorFrameIndex(const ActorAnim &anim, float elapsed, bool hold,
                               int forcedFrame) {
  int frame =
      forcedFrame >= 0 ? forcedFrame : static_cast<int>(elapsed * anim.fps);
  if (anim.loop && !hold) {
    frame %= anim.frames;
  } else if (anim.loop) {
    frame = ((frame % anim.frames) + anim.frames) % anim.frames;
  } else {
    frame = std::max(0, std::min(anim.frames - 1, frame));
  }
  return frame;
}

const ArenaView::CarryPoint *ArenaView::carrierNear(float x, float y) const {
  const CarryPoint *best = nullptr;
  float bestDist = 70.0f * 70.0f;
  for (const auto &[id, point] : carryPoints) {
    if (timeSeconds - point.seenAt > 0.25f)
      continue;
    float dx = point.worldX - x, dy = point.worldY - y;
    float d = dx * dx + dy * dy;
    if (d < bestDist) {
      bestDist = d;
      best = &point;
    }
  }
  return best;
}

void ArenaView::drawActorFrame(ImDrawList *dl, const ActorSheet &sheet,
                               const ActorAnim &anim, int direction,
                               float elapsed, ImVec2 feet, float scale,
                               ImU32 tint, bool hold, int forcedFrame,
                               float rotation, bool castShadow, ImU32 light,
                               ImU32 outline, float yawDeg) {
  if (sheet.live) {
    // The live model: the same clip at the same moment, turned to the
    // exact facing when the caller knows it, else to the sheet direction.
    LiveHeroes::Draw live;
    live.actor = sheet.name;
    for (const auto &[name, a] : sheet.anims) {
      if (&a == &anim)
        live.clip = name;
    }
    assert(!live.clip.empty() && "anim is not one of this sheet's");
    const float frames = static_cast<float>(anim.frames);
    live.loop = anim.loop;
    if (forcedFrame >= 0) {
      live.progress = (static_cast<float>(forcedFrame) + 0.5f) / frames;
    } else {
      live.progress = anim.loop
                          ? elapsed * anim.fps / frames
                          : elapsed * anim.fps / std::max(1.0f, frames - 1.0f);
    }
    if (anim.loop && !hold)
      live.progress -= std::floor(live.progress);
    live.yawDeg =
        std::isnan(yawDeg) ? 45.0f * static_cast<float>(direction) : yawDeg;
    live.feet = feet;
    live.pixelsPerMetre = sheet.scale * scale / LIVE_METRES_PER_SPRITE_PIXEL;
    live.tint = tint;
    live.outline = outline;
    live.shadow = castShadow;
    liveHeroes.queue(dl, live);
    // Both stay lit when the world goes dark around them (drawMinaDark).
    if ((live.actor == "Mina" && live.clip == "backflip") ||
        (live.actor == "Volgore" && live.clip == "red_save"))
      minaFlips.push_back(live);
    if (live.actor == "Mina" && live.clip == "penalty")
      minaRuns.push_back(live);
    return;
  }
  int frame = actorFrameIndex(anim, elapsed, hold, forcedFrame);
  scale *= sheet.scale;
  int cell = anim.start + direction * anim.frames + frame;
  int col = cell % sheet.columns;
  int row = cell / sheet.columns;
  Texture *texture = sheet.texture;
  if (sheet.pageRows > 0 && row >= sheet.pageRows) {
    const int page = row / sheet.pageRows;
    assert(page - 1 < static_cast<int>(sheet.pages.size()));
    texture = sheet.pages[page - 1];
    row %= sheet.pageRows;
  }
  // drawSprite stands the quad on `feet`; the cell's feet line is
  // (cellH - pivotY) pixels above its bottom edge.
  ImVec2 base(feet.x, feet.y + (sheet.cellH - sheet.pivotY) * scale);
  if (castShadow) {
    drawCastShadow(dl, texture, col * sheet.cellW, row * sheet.cellH,
                   sheet.cellW, sheet.cellH, base,
                   (sheet.cellH - sheet.pivotY) * scale, scale, scale, false);
  }
  drawSprite(dl, texture, col * sheet.cellW, row * sheet.cellH, sheet.cellW,
             sheet.cellH, base, scale, scale, rotation, false, tint, light,
             outline);
}

namespace {

// How long a release holds the screen before the next charge may cover it.
constexpr float JUDAS_BURST_SECONDS = 0.22f;

// Which clip an ability plays. Characters alternate hands on repeat casts.
std::string actionClip(const std::string &character, int slot,
                       uint32_t castCount, bool alt, uint8_t variant) {
  bool odd = (castCount % 2) == 1;
  if (character == "Presidente") {
    // alt = cast while holding a foe: the Resonance forms.
    switch (slot) {
    case 0:
      return alt ? "latigo" : "grab";
    case 1:
      return alt ? "bomba" : "pesado";
    case 2:
      return alt ? "abrazo" : "cajones";
    case 3:
      return alt ? "rana_bomba" : "splash";
    default:
      return alt ? "latigo" : "cajones";
    }
  }
  if (character == "Nyx") {
    // Become the Swarm plays from her form (drop, lift), not from the cast.
    static const char *CLIPS[4] = {"swarm", "plague", "cloud", ""};
    return CLIPS[std::max(0, std::min(3, slot))];
  }
  if (character == "Nolan") {
    static const char *CLIPS[4] = {"sweep", "lotus", "blackout", "blink"};
    return CLIPS[std::max(0, std::min(3, slot))];
  }
  if (character == "Kade") {
    // Focused Blast's hold plays "beam_charge" then "beam_hold"; the cast is
    // the release. Full Release plays from his mode ("release_hold", then
    // "spent"), not from the cast.
    static const char *CLIPS[4] = {"slap", "beam", "", "step"};
    return CLIPS[std::max(0, std::min(3, slot))];
  }
  if (character == "Jeff") {
    // Acquire Biomass's hold plays "harvest_charge"; the cast is the
    // release. Each sheet (legs, treads) has its own "transform": the one
    // on the sheet he is changing into.
    static const char *CLIPS[4] = {"fire", "harvest", "discharge", "transform"};
    return CLIPS[std::max(0, std::min(3, slot))];
  }
  if (character == "Isaac") {
    // His twelve-button kit (docs/design/ISAAC_KIT.md,
    // tools/sprite_forge/actors/isaac.py). A heal's wind-up loops "cast"
    // (or "benediction_cast") while it runs; these are the releases.
    using S = Arena::AbilitySlot;
    switch (static_cast<S>(slot)) {
    case S::Primary:
      return "palm";
    case S::Secondary:
      return "benediction"; // Q
    case S::Special:
      return "mending"; // W
    case S::Mobility:
      return "hallowing"; // E
    case S::ShiftQ:
      return "ray";
    case S::ShiftW:
      return "sanctuary";
    case S::ShiftE:
      return "vow";
    case S::Ultimate:
      return "dawn";
    case S::KitD:
      return "kindle";
    case S::KitF:
      return "lantern";
    case S::ShiftR:
      return "last_light";
    case S::ShiftD:
      return "prayer";
    case S::ShiftF:
      return "intercession";
    default:
      return "palm";
    }
  }
  if (character == "Mina") {
    // Her twelve-button kit (docs/design/MINA_KIT.md): Mixamo's soccer
    // takes, retargeted (tools/sprite_forge/actors/mina.py). A move plays
    // the same clip with or without the ball (by design: only the result
    // differs).
    using S = Arena::AbilitySlot;
    switch (static_cast<S>(slot)) {
    case S::Primary:
      return "pass";   // Boot Shot
    case S::Secondary: // Q: Kick
    case S::ShiftE:
      return "strike"; // Scatter Shot
    case S::Special:
      return "chip"; // W: Stick
    case S::Mobility:
      return "special"; // E: Detonate, fists up
    case S::ShiftQ:
      return "penalty";
    case S::ShiftW:
      return "bicycle";
    case S::Ultimate: // the Big One: dropped, then set off
      return variant == Arena::MINA_CAST_BIG_FLIP  ? "backflip"
             : variant == Arena::MINA_CAST_BIG_OFF ? "special"
                                                   : "throw_in";
    case S::KitD:
      return "step_over";
    case S::KitF:
      return "pass"; // Mark Your Man
    case S::ShiftR:
      return "zone"; // In the Zone
    case S::ShiftD:
      return "dive";
    case S::ShiftF:
      return "call"; // Call for It
    default:
      return "pass";
    }
  }
  if (character == "Wade") {
    // The server picks the form (Arena::WadeForm); play what it threw.
    // Clips are Mixamo takes retargeted onto him
    // (docs/design/wade-mixamo-list.md). The held states (on the canvas, on
    // the stool, in the guard) are played from his kit bits instead; see
    // wadeHeldClip.
    switch (variant) {
    case Arena::WadeForm::Jab:
    case Arena::WadeForm::Paw:
      return "jab";
    case Arena::WadeForm::Cross:
    case Arena::WadeForm::GuardRelease: // the counter out of the guard
      return "cross";
    case Arena::WadeForm::LeadHook:
      return "hook_L";
    case Arena::WadeForm::RearHook:
      return "hook_R";
    case Arena::WadeForm::BodyJab:
      return "body";
    case Arena::WadeForm::BodyCross:
      return "body_cross";
    case Arena::WadeForm::LiverShot:
      return "liver";
    case Arena::WadeForm::Uppercut:
    case Arena::WadeForm::FinalRound:
      return "uppercut";
    case Arena::WadeForm::Step:
      return "step";
    case Arena::WadeForm::Slip:
      return "slip";
    case Arena::WadeForm::Guard:
      return "guard";
    case Arena::WadeForm::Sit:
    case Arena::WadeForm::PickCall:
      return "sit";
    case Arena::WadeForm::KoNod:
      return "ko_nod";
    case Arena::WadeForm::Rise:
      return "get_up";
    default:
      return "";
    }
  }
  if (character == "Valthor") {
    // tools/sprite_forge/actors/valthor.py, KIT.
    using S = Arena::AbilitySlot;
    switch (static_cast<S>(slot)) {
    case S::Secondary: // Q
      return "iron";
    case S::Special: // W
      return "blood";
    case S::Mobility: // E
      return "abyss";
    case S::ShiftQ:
      return "portal";
    case S::ShiftW:
      return "aegis";
    case S::ShiftD:
    case S::KitD: // Beacon: no move of its own yet, nor have these
      return "domain";
    case S::KitF:
      return "portal";
    case S::ShiftE:
    case S::ShiftF:
      return "aegis";
    case S::ShiftR:
      return "spare";
    case S::Ultimate:
      return "regent";
    default:
      return "attack";
    }
  }
  if (character == "Judas") {
    // Charging, the draw, the long sheathe, R and Unmoved play from his phase
    // (JUDAS_DOSSIER.md); these are the rest.
    using S = Arena::AbilitySlot;
    switch (static_cast<S>(slot)) {
    case S::Primary:
      return variant == 1 ? "sheath" : "hilt";
    case S::ShiftE:
      return "mark"; // Inherit
    default:
      return "";
    }
  }
  if (character == "Suds") {
    switch (slot) {
    case 0:
      return "toss"; // Brew Toss
    case 1:
      return "belch"; // Frothy Cleanse
    case 2:
      return "rounds"; // Round's On Me!
    case 3:
      return "chug"; // What's In This Stuff?
    default:
      return "toss";
    }
  }
  if (character == "Gravon") {
    // The server picks the form (Arena::GravonForm); play what it threw.
    switch (slot) {
    case 0:
      switch (variant) {
      case Arena::GravonForm::SlashHeave:
        return "heave"; // off his back
      case Arena::GravonForm::SlashHeaveRun:
        return "heave_run"; // up from the drag
      case Arena::GravonForm::SlashBackhand:
        return "slash_b";
      default:
        return "slash_f";
      }
    case 1:
      return "ravager"; // the leap, the landing, the haul out
    case 2:
      return "fury";
    case 3:
      return variant == Arena::GravonForm::RushStab ? "rush_stab" : "rush";
    default:
      return "slash_f";
    }
  }
  if (character == "Volgore") {
    // His twelve-button kit, one clip per button (docs/design/VOLGORE_KIT.md,
    // tools/sprite_forge/actors/volgore.py kit_clips).
    using S = Arena::AbilitySlot;
    switch (static_cast<S>(slot)) {
    case S::Primary:
      return "lash"; // Chain Lash
    // On a twelve-slot kit slots 1-3 are Q W E (ArenaData.h).
    case S::Secondary:
      return "cleave";  // Q, Blood Price: over the shoulder and down
    case S::Special:
      return "sweep"; // W, Chain Sweep
    case S::Mobility:
      return "leap"; // E, Reaver's Cleave: the leap
    case S::ShiftQ:
      return "drag"; // Chain Drag
    case S::ShiftW:
      return "scar"; // Scar Tissue
    case S::ShiftE:
      return "grit"; // Grit Your Teeth
    case S::Ultimate:
      return "into_red"; // R, Into the Red
    case S::KitD:
      return "gore"; // D, Gore
    case S::KitF:
      return "hook_throw"; // F, Chain Hook
    case S::ShiftR:
      return "howl"; // Berserker's Howl
    case S::ShiftD:
      return "leap"; // Take the Pain
    case S::ShiftF:
      return "veins"; // Open the Veins
    default:
      return "lash";
    }
  }
  if (character == "Zephyr") {
    // His twelve-button kit (docs/design/ZEPHYR_KIT.md,
    // tools/sprite_forge/actors/zephyr.py). A cast's wind-up loops "cast"
    // (or "hurricane_cast") while it runs; these are the releases.
    using S = Arena::AbilitySlot;
    switch (static_cast<S>(slot)) {
    case S::Primary:
      return "gust";
    case S::Secondary:
      return variant == 1 ? "thunderbolt" : "gale"; // Q
    case S::Special:
      return "vortex"; // W
    case S::Mobility:
      return "squall"; // E
    case S::ShiftQ:
      return "breath";
    case S::ShiftW:
      return "pressure";
    case S::ShiftE:
      return "thunderclap";
    case S::Ultimate:
      return "hurricane";
    case S::KitD:
      return "dash";
    case S::KitF:
      return "storm_cell";
    case S::ShiftR:
      return "calm";
    case S::ShiftD:
      return "dash";
    case S::ShiftF:
      return "updraft";
    default:
      return "gust";
    }
  }
  static const char *GENERIC[5] = {"attack", "secondary", "special", "mobility",
                                   "special"};
  return GENERIC[std::max(0, std::min(4, slot))];
}

// ---- Nyx's nanites ---------------------------------------------------------
// Square pixels in her palette, stateless: each one is a hash of its index
// and the clock, so nothing is stored per particle.

float nanoHash(uint32_t n) {
  n = (n << 13u) ^ n;
  n = n * (n * n * 15731u + 789221u) + 1376312589u;
  return static_cast<float>(n & 0x7fffffffu) / 2147483647.0f;
}

float fract(float v) { return v - std::floor(v); }

// The coat's magentas and pinks, the screen's cyan and blue, her skin's
// orange, the trousers' cream. `bias` 0 = mostly coat, 1 = mostly screen.
ImU32 naniteColour(float pick, float bias, float alpha) {
  static const Rgb COAT[3] = {
      {0.78f, 0.12f, 0.50f}, {0.95f, 0.36f, 0.62f}, {0.62f, 0.10f, 0.42f}};
  static const Rgb SCREEN[2] = {{0.36f, 0.88f, 1.00f}, {0.26f, 0.42f, 0.95f}};
  static const Rgb WARM[2] = {{0.98f, 0.68f, 0.26f}, {0.95f, 0.92f, 0.82f}};
  float coatShare = 0.72f - 0.55f * bias;
  float screenShare = 0.18f + 0.55f * bias;
  Rgb c;
  if (pick < coatShare) {
    c = COAT[static_cast<int>(pick / coatShare * 2.99f)];
  } else if (pick < coatShare + screenShare) {
    c = SCREEN[static_cast<int>((pick - coatShare) / screenShare * 1.99f)];
  } else {
    c = WARM[pick > 0.97f ? 1 : 0];
  }
  return rgba(c, alpha);
}

void naniteSquare(ImDrawList *dl, float x, float y, float size, ImU32 col) {
  float half = std::max(1.0f, std::round(size)) * 0.5f;
  x = std::round(x);
  y = std::round(y);
  dl->AddRectFilled(ImVec2(x - half, y - half), ImVec2(x + half, y + half),
                    col);
}

// Her body fraying into pixels: they leave the coat's edges and hem and
// drift off, outward and up. `amount` 1 is her steady state; more while she
// dissolves.
void drawNaniteDissolve(ImDrawList *dl, ImVec2 feet, float t, float amount,
                        float alpha) {
  int count = static_cast<int>(22.0f * amount);
  for (int i = 0; i < count; i++) {
    uint32_t seed = static_cast<uint32_t>(i) * 7919u + 17u;
    float period = 0.8f + 0.9f * nanoHash(seed);
    float phase = fract(t / period + nanoHash(seed + 1));
    float side = nanoHash(seed + 2) < 0.5f ? -1.0f : 1.0f;
    // Most leave the coat (the lower two thirds), a few the shoulders.
    float h = nanoHash(seed + 3);
    float up = h < 0.75f ? 8.0f + 52.0f * (h / 0.75f)
                         : 62.0f + 30.0f * nanoHash(seed + 4);
    float edge = (up < 60.0f ? 10.0f + 0.12f * (60.0f - up) : 9.0f) +
                 5.0f * nanoHash(seed + 5);
    float drift = (6.0f + 18.0f * nanoHash(seed + 6)) * phase;
    float x = feet.x + side * (edge + drift);
    float y = feet.y - up - (3.0f + 12.0f * nanoHash(seed + 7)) * phase;
    float size = (2.0f + 2.5f * nanoHash(seed + 8)) * (1.0f - 0.45f * phase);
    float a = alpha * (1.0f - phase) *
              (fract(t * 9.0f + nanoHash(seed + 9)) > 0.12f ? 1.0f : 0.25f);
    naniteSquare(dl, x, y, size, naniteColour(nanoHash(seed + 10), 0.2f, a));
  }
}

// A swarm: pixels orbiting a centre `lift` above (x, y) on flattened rings,
// glitching in and out. `onEnemy`/`onAlly` tint it toward the coat's
// magenta (infection) or the screen's cyan (help).
// Kade's visor sits about this far above his feet on screen; his charge-up
// crouch lowers it.
constexpr float KADE_VISOR_HEIGHT = 64.0f;
constexpr float KADE_CROUCH_DROP = 12.0f;

// Focused Blast's charge (KADE RMB reference sheet): the visor brightens, a
// dashed ring builds around his head, and energy arcs crackle on his body
// from a third of the charge. At full charge the ring closes and flashes.
void drawKadeCharge(ImDrawList *dl, ImVec2 feet, float progress, float t) {
  const float p = std::max(0.0f, std::min(1.0f, progress));
  const bool full = p >= 0.995f;
  ImVec2 visor(feet.x, feet.y - KADE_VISOR_HEIGHT + KADE_CROUCH_DROP * p);

  // Visor glow: a soft halo that grows with the charge.
  for (int i = 3; i >= 1; --i) {
    float r = (6.0f + 10.0f * p) * static_cast<float>(i) * 0.6f;
    dl->AddCircleFilled(visor, r,
                        themeColor(VfxTheme::Optic, 0.10f + 0.12f * p), 20);
  }
  dl->AddCircleFilled(visor, 3.0f + 3.0f * p,
                      themeHot(VfxTheme::Optic, 0.5f + 0.5f * p), 12);

  // Dashed ring around the head, closing as the charge builds.
  const int dashes = 12;
  float radius = 18.0f + 10.0f * p;
  float spin = t * (1.5f + 3.0f * p);
  float gap = 0.55f * (1.0f - p) + 0.12f; // dashes join up at full charge
  for (int i = 0; i < dashes; ++i) {
    if (static_cast<float>(i) > p * dashes + 0.5f && !full)
      break; // builds round
    float a0 = spin + (2.0f * PI / dashes) * i;
    float a1 = a0 + (2.0f * PI / dashes) * (1.0f - gap);
    dl->PathArcTo(visor, radius, a0, a1, 6);
    dl->PathStroke(
        full ? themeHot(VfxTheme::Optic, 0.6f + 0.4f * std::sin(t * 30.0f))
             : themeColor(VfxTheme::Optic, 0.45f + 0.5f * p),
        0, 2.0f + 1.5f * p);
  }

  // Energy arcs on the body: short jagged sparks from a third of the charge.
  if (p > 0.33f) {
    int arcs = 1 + static_cast<int>((p - 0.33f) * 6.0f);
    for (int k = 0; k < arcs; ++k) {
      float seed = std::floor(t * 14.0f) * 1.37f + k * 2.11f;
      float ox = std::sin(seed * 3.1f) * 16.0f;
      float oy = -KADE_VISOR_HEIGHT *
                 (0.25f + 0.5f * (0.5f + 0.5f * std::sin(seed * 1.7f)));
      ImVec2 a(feet.x + ox, feet.y + oy);
      ImVec2 pts[4];
      pts[0] = a;
      for (int s = 1; s < 4; ++s) {
        pts[s] = ImVec2(pts[s - 1].x + std::sin(seed * (5.0f + s)) * 6.0f,
                        pts[s - 1].y + std::cos(seed * (3.0f + s)) * 6.0f);
      }
      dl->AddPolyline(pts, 4, themeHot(VfxTheme::Optic, 0.8f), 0, 1.5f);
    }
  }
}

// Focused Blast's beam: from the visor, a tapered blue wedge with a white
// core and magenta streaks (KADE RMB reference: "Optic Beam, core +
// volumetric"). `halfWidth` is in world units.
// `lift0` / `lift1`: how high above the floor each end is on screen (the
// visor for a beam from Kade, a mirror's centre for one off a mirror).
constexpr float KADE_BEAM_LIFT = KADE_VISOR_HEIGHT - KADE_CROUCH_DROP;
// Kade's mirrors stand as tall as he does; beams cross at their middle.
constexpr float KADE_MIRROR_BEAM_LIFT = 36.0f;
template <typename ToScreen>
void drawOpticBeam(ImDrawList *dl, ToScreen toScreen, float x0, float y0,
                   float x1, float y1, float halfWidth, float t, float fade,
                   float lift0 = KADE_BEAM_LIFT, float lift1 = KADE_BEAM_LIFT) {
  float dx = x1 - x0, dy = y1 - y0;
  float len = std::sqrt(dx * dx + dy * dy);
  if (len < 1.0f)
    return;
  float nx = -dy / len, ny = dx / len;
  auto at = [&](float u, float side) {
    ImVec2 g = toScreen(x0 + dx * u + nx * side, y0 + dy * u + ny * side);
    return ImVec2(g.x, g.y - (lift0 + (lift1 - lift0) * u));
  };
  // The beam snaps out fast, then thins as it fades.
  float grow = std::min(1.0f, t * 6.0f);
  float w = halfWidth * (0.55f + 0.45f * fade);
  auto wedge = [&](float scale, ImU32 colour) {
    ImVec2 q[4] = {at(0.0f, -w * scale * 0.25f), at(grow, -w * scale),
                   at(grow, w * scale), at(0.0f, w * scale * 0.25f)};
    dl->AddConvexPolyFilled(q, 4, colour);
  };
  wedge(1.25f, themeColor(VfxTheme::Optic, 0.25f * fade));
  wedge(0.85f, themeColor(VfxTheme::Optic, 0.60f * fade));
  wedge(0.40f, themeHot(VfxTheme::Optic, 0.90f * fade));
  wedge(0.14f, IM_COL32(255, 255, 255, static_cast<int>(240 * fade)));
  // Magenta streaks racing along the beam.
  for (int k = 0; k < 4; ++k) {
    float side = (k % 2 ? 1.0f : -1.0f) * w * (0.35f + 0.15f * k);
    float u0 = std::fmod(t * 3.0f + k * 0.23f, 1.0f) * grow;
    float u1 = std::min(grow, u0 + 0.18f);
    dl->AddLine(at(u0, side), at(u1, side),
                IM_COL32(255, 90, 210, static_cast<int>(210 * fade)), 2.5f);
  }
}

// Jeff (G3F-0427): Acquire Biomass's reach while RMB is held, drawn with
// biomass streaming inward; and the beam's heat as a gauge at his side,
// which blinks red and steams while he is venting.
void drawJeffGauges(ImDrawList *dl, const PlayerState &state, ImVec2 feet,
                    float t) {
  if (state.chargeSlot == 1) {
    float radius = Arena::JeffMode::harvestRadius(state.charge / 255.0f);
    const int from = dl->VtxBuffer.Size;
    dl->AddCircleFilled(feet, radius, themeColor(VfxTheme::Biomass, 0.07f), 48);
    dl->AddCircle(feet, radius, themeColor(VfxTheme::Biomass, 0.85f), 48, 2.5f);
    for (int i = 0; i < 12; i++) {
      float a = i * 0.5236f + t * 0.8f;
      float u = fract(t * 1.4f + i * 0.37f); // 0 at the rim .. 1 at him
      float r = radius * (1.0f - u);
      ImVec2 p(feet.x + std::cos(a) * r, feet.y + std::sin(a) * r);
      dl->AddCircleFilled(
          p, 2.5f, themeHot(VfxTheme::Biomass, 0.8f * (1.0f - u * 0.5f)), 6);
    }
    layOnGround(dl, from, feet.y);
  }
  const float heat = state.resource / 255.0f;
  const bool venting = Arena::JeffMode::overheated(state.kitMode);
  if (heat <= 0.01f && !venting)
    return;
  const ImVec2 a(feet.x + 24.0f, feet.y - 58.0f),
      b(feet.x + 30.0f, feet.y - 10.0f);
  dl->AddRectFilled(a, b, IM_COL32(12, 12, 20, 200), 2.0f);
  float top = b.y - (b.y - a.y) * heat;
  ImU32 fill =
      venting ? (std::sin(t * 20.0f) > 0.0f ? IM_COL32(255, 60, 40, 255)
                                            : IM_COL32(150, 30, 20, 255))
              : rgba({1.0f, 0.75f - 0.45f * heat, 0.2f - 0.15f * heat}, 0.95f);
  dl->AddRectFilled(ImVec2(a.x + 1.0f, top), ImVec2(b.x - 1.0f, b.y - 1.0f),
                    fill, 1.5f);
  dl->AddRect(a, b, IM_COL32(220, 214, 200, 200), 2.0f, 0, 1.0f);
  if (venting) {
    // Steam off the vents.
    for (int i = 0; i < 8; i++) {
      float h0 = nanoHash(state.playerId * 17u + i),
            h1 = nanoHash(state.playerId * 17u + i + 99u);
      float u = fract(t * (1.2f + h0) + h1);
      ImVec2 p(feet.x + (h0 - 0.5f) * 30.0f, feet.y - 50.0f - 40.0f * u);
      dl->AddCircleFilled(
          p, 4.0f + 9.0f * u,
          IM_COL32(220, 225, 230, static_cast<int>(110 * (1.0f - u))), 12);
    }
  }
}

// Spent after Full Release: smoke curls off his shoulders and head, purple
// going grey as it rises (the human's reference for the end of his Q).
void drawKadeSmoke(ImDrawList *dl, ImVec2 feet, float t, uint32_t salt) {
  for (int i = 0; i < 22; i++) {
    uint32_t seed = static_cast<uint32_t>(i) * 7919u + salt * 131u;
    float h0 = nanoHash(seed), h1 = nanoHash(seed + 1), h2 = nanoHash(seed + 2);
    float u = fract(t * (0.40f + 0.30f * h0) + h1); // 0 born .. 1 gone
    // Born on the hunched back and head, curling up and drifting.
    float baseX = feet.x + (h2 - 0.5f) * 34.0f;
    float baseY = feet.y - 38.0f - 16.0f * nanoHash(seed + 3);
    float curl = std::sin(t * 2.2f + h0 * 6.0f + u * 4.0f) * (4.0f + 14.0f * u);
    ImVec2 p(baseX + curl, baseY - 64.0f * u);
    float r = 4.0f + 11.0f * u;
    float a = (u < 0.12f ? u / 0.12f : 1.0f - (u - 0.12f) / 0.88f);
    // Violet near him, ash grey as it rises; a lighter core so it reads on
    // the dark floor.
    int red = static_cast<int>(175 - 25 * u),
        green = static_cast<int>(130 + 30 * u);
    int blue = static_cast<int>(220 - 50 * u);
    dl->AddCircleFilled(
        p, r, IM_COL32(red, green, blue, static_cast<int>(120 * a)), 14);
    dl->AddCircleFilled(ImVec2(p.x - r * 0.2f, p.y - r * 0.2f), r * 0.5f,
                        IM_COL32(230, 215, 245, static_cast<int>(90 * a)), 10);
  }
}

void drawNaniteCloud(ImDrawList *dl, ImVec2 at, float t, int count,
                     float radius, float lift, float bias, uint32_t salt) {
  ImVec2 centre(at.x, at.y - lift);
  dl->AddCircleFilled(centre, radius * 1.15f,
                      themeColor(VfxTheme::Nanite, 0.10f), 24);
  for (int i = 0; i < count; i++) {
    uint32_t seed = static_cast<uint32_t>(i) * 104729u + salt * 31u;
    float speed = (0.9f + 1.6f * nanoHash(seed)) *
                  (nanoHash(seed + 1) < 0.5f ? -1.0f : 1.0f);
    float angle = t * speed + nanoHash(seed + 2) * 6.2832f;
    float r = radius * (0.25f + 0.75f * nanoHash(seed + 3));
    float bob = std::sin(t * 3.0f + nanoHash(seed + 4) * 6.0f) * radius * 0.25f;
    float x = centre.x + std::cos(angle) * r;
    float y = centre.y + std::sin(angle) * r * 0.6f + bob;
    bool lit = fract(t * 7.0f + nanoHash(seed + 5)) > 0.1f;
    float size = 2.0f + 2.5f * nanoHash(seed + 6);
    naniteSquare(dl, x, y, size,
                 naniteColour(nanoHash(seed + 7), bias, lit ? 0.95f : 0.3f));
  }
}

} // namespace

const ArenaView::EnemySprite *ArenaView::enemySprite(Arena::EnemyKind kind) {
  loadManifest();
  // The boss falls back on the largest Cerebrian body if its forge sheet
  // (VenoxaridOverlord) is missing. (Kinds drawn by a forge actor have no
  // cut-out here and return nullptr.)
  const char *name = kind == Arena::EnemyKind::Boss
                         ? "Synaptogon"
                         : Arena::enemyDef(kind).name;
  auto it = enemySprites.find(name);
  return it == enemySprites.end() ? nullptr : &it->second;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

float ArenaView::liftAt(float worldX, float worldY) const {
  const TerrainGrid *grid = terrain();
  return grid ? grid->liftAt(worldX, worldY) : 0.0f;
}

const TerrainGrid *ArenaView::terrain() const {
  const CollisionSystem *solid = prediction->getCollisionSystem();
  return solid ? solid->getTerrain() : nullptr;
}

// Everything in the world stands on the ground: lifted by its height there
// (TerrainGrid). One place, so every sprite, ring and effect follows the
// hills without knowing about them.
ImVec2 ArenaView::toScreen(float worldX, float worldY) const {
  return ImVec2(worldX - camera->x + Config::Screen::WIDTH / 2.0f,
                worldY - liftAt(worldX, worldY) - camera->y +
                    Config::Screen::HEIGHT / 2.0f);
}

ImVec2 ArenaView::toZoomedScreen(float worldX, float worldY) const {
  return ImVec2((worldX - camera->x) * camera->zoom +
                    Config::Screen::WIDTH / 2.0f,
                (worldY - liftAt(worldX, worldY) - camera->y) * camera->zoom +
                    Config::Screen::HEIGHT / 2.0f);
}

bool ArenaView::inView(ImVec2 layout, float left, float top, float right,
                       float bottom) const {
  // The layout is magnified around the screen centre, so the part of it
  // that ends up on screen is 1/zoom times the screen.
  const float cx = Config::Screen::WIDTH / 2.0f;
  const float cy = Config::Screen::HEIGHT / 2.0f;
  const float halfW = cx / camera->zoom;
  const float halfH = cy / camera->zoom;
  return layout.x >= cx - halfW - left && layout.x <= cx + halfW + right &&
         layout.y >= cy - halfH - top && layout.y <= cy + halfH + bottom;
}

uint32_t ArenaView::localId() const { return prediction->getLocalPlayerId(); }

bool ArenaView::localPosition(float &x, float &y) const {
  const Player &local = prediction->getLocalPlayer();
  x = local.x;
  y = local.y;
  return true;
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void ArenaView::render() {
  arena->setLocalPlayer(localId());
  // Pressed early on a first boot: the crash's space shot needs none of the
  // sprites, so it plays while the rest arrives.
  const bool inSpace = arena->phase() == Arena::MatchPhase::Lobby ||
                       (arena->phase() == Arena::MatchPhase::Intro &&
                        introClock < Arena::Intro::FADE_START);
  if (preloading && inSpace) {
    preload();
  } else {
    if (preloading) { // a slow disk: the world is due, load the rest now
      preloading = false;
      TextureManager::instance().cancelPrefetch();
    }
    loadManifest();
  }
  float now = arena->nowMs() / 1000.0f;
  float dt = std::clamp(now - timeSeconds, 0.0f, 0.1f);
  timeSeconds = now;
  suitShownThisFrame = false;

  if (renderIntro(dt))
    return;
  if (renderEnding())
    return;
  updateFog();
  // The background draw list sits under every ImGui window: the world.
  renderWorld(ImGui::GetBackgroundDrawList());
  renderHud();
}

void ArenaView::renderWorld(ImDrawList *dl) {
  // The look is on when RenderSystem opened a scene for this frame.
  look.layer =
      presentation && presentation->sceneOpen() ? presentation : nullptr;
  look.shadowChannel = false;

  // Lay the world out at 1x, then magnify every vertex around the screen
  // centre. One place applies the zoom, and no drawing code has to care.
  int firstVertex = dl->VtxBuffer.Size;
  if (!spells)
    spells = std::make_unique<SpellFx>();
  spells->begin(camera->x, camera->y, timeSeconds);
  liveHeroes.beginFrame();
  minaFlips.clear();
  minaRuns.clear();
  effectFx.beginFrame(timeSeconds);
  ImpactFrame::setNow(timeSeconds);
  drawGround(dl);
  drawImpactFloor(dl);
  drawOrders(dl);
  drawEntities(dl);
  const size_t coverStart = spells->covers().size();
  drawMinaDark(dl);
  drawAir(dl);
  if (minaDarkness < 0.05f) // or they would light up in the dark
    drawCoveredBodies(dl, coverStart);
  drawFog(dl);
  drawDistant(dl);
  static const bool airOn = LookStudy::on("air");
  if (airOn && look.layer) {
    Rgb place{0.62f, 0.72f, 1.0f};
    float strength = 1.0f, px = camera->x, py = camera->y;
    localPosition(px, py);
    ambientAt(px, py, place, strength);
    look.layer->setAir(place.r, place.g, place.b, timeSeconds);
    // Ash and dust in the air: small, slow, dim, blown one way.
    const float spanX = Config::Screen::WIDTH / camera->zoom + 200.0f;
    const float spanY = Config::Screen::HEIGHT / camera->zoom + 200.0f;
    beginMatte(dl);
    for (uint32_t i = 0; i < 90; i++) {
      const float depth = 0.5f + LookStudy::hash(i * 5u);
      const float bx =
          LookStudy::hash(i * 5u + 1u) * spanX + timeSeconds * 26.0f * depth +
          std::sin(timeSeconds * 0.7f + i) * 14.0f - camera->x * depth;
      const float by = LookStudy::hash(i * 5u + 2u) * spanY +
                       timeSeconds * 9.0f * depth - camera->y * depth;
      const float x = bx - std::floor(bx / spanX) * spanX,
                  y = by - std::floor(by / spanY) * spanY;
      const float k = 0.10f + 0.22f * LookStudy::hash(i * 5u + 3u);
      // Dust over a black void reads as stars: only where there is a room.
      if (roomsOn() && (!terrain() ||
                        !inSight(camera->x + x - spanX * 0.5f,
                                 camera->y + y - spanY * 0.5f) ||
                        terrain()->blockedAt(camera->x + x - spanX * 0.5f,
                                             camera->y + y - spanY * 0.5f))) {
        continue;
      }
      dl->AddCircleFilled(
          ImVec2(x + Config::Screen::WIDTH * 0.5f - spanX * 0.5f,
                 y + Config::Screen::HEIGHT * 0.5f - spanY * 0.5f),
          1.2f + 1.3f * depth,
          IM_COL32(int(150 + 80 * place.r), int(150 + 60 * place.g),
                   int(140 + 70 * place.b), int(255 * k)),
          8);
    }
    endMatte(dl);
  }
  const float zoom = camera->zoom;
  if (zoom != 1.0f) {
    const float cx = Config::Screen::WIDTH / 2.0f;
    const float cy = Config::Screen::HEIGHT / 2.0f;
    for (int i = firstVertex; i < dl->VtxBuffer.Size; i++) {
      ImDrawVert &v = dl->VtxBuffer[i];
      v.pos.x = cx + (v.pos.x - cx) * zoom;
      v.pos.y = cy + (v.pos.y - cy) * zoom;
    }
  }
  // Your own melee hit landing kicks the camera, harder for heavier hits.
  {
    auto local = arena->players().find(localId());
    float held =
        local != arena->players().end() ? local->second.hitStopMs : 0.0f;
    if (held > lastLocalHitStopMs + 1.0f) {
      if (local->second.state.characterId == Arena::CharacterId::Wade) {
        namespace W = Config::Wade;
        effectFx.punchKick(std::min(W::PUNCH_KICK_MAX_PX,
                                    held * W::PUNCH_KICK_PX_PER_MS) *
                           Config::Screen::HEIGHT / 1080.0f);
      } else {
        effectFx.kick(std::min(5.0f, 0.8f + held / 70.0f));
      }
    }
    lastLocalHitStopMs = held;
  }
  // The Altar Fiend's roar shakes the screen lightly, fading with it. (There
  // is no reduced-shake setting yet; this uses the same shake every effect
  // does, so one setting will cover it when it comes.)
  if (const CameraMoments::Viewer *v = CameraMoments::Viewer::installed) {
    const float roarAge = v->cueAge("roar");
    if (roarAge >= 0.0f && roarAge < ROAR_SECONDS) {
      effectFx.kick(0.5f + 2.5f * (1.0f - roarAge / ROAR_SECONDS));
    }
    // The Iron Juggernaut's fists hit the floor: one jolt that dies fast.
    const float hitAge = v->cueAge("slam") - BossReveal::SLAM_HIT_SECONDS;
    if (hitAge >= 0.0f && hitAge < 0.45f) {
      effectFx.kick(3.5f * (1.0f - hitAge / 0.45f));
    }
  }
  // Big effect moments (detonations, corruptions) shake the world a little.
  ImVec2 shake = effectFx.shakeOffset();
  if (ImpactFrame::calm()) { // Settings: reduce flashes and shake
    shake.x = std::floor(shake.x * Config::Look::CALM_SHAKE);
    shake.y = std::floor(shake.y * Config::Look::CALM_SHAKE);
  }
  if (shake.x != 0.0f || shake.y != 0.0f) {
    for (int i = firstVertex; i < dl->VtxBuffer.Size; i++) {
      dl->VtxBuffer[i].pos.x += shake.x;
      dl->VtxBuffer[i].pos.y += shake.y;
    }
  }
  spells->setView(zoom, shake.x, shake.y);
  liveHeroes.setView(
      zoom, ImVec2(Config::Screen::WIDTH / 2.0f, Config::Screen::HEIGHT / 2.0f),
      shake);
  if (look.layer) {
    // The world is complete: bloom and grade it onto the screen. Everything
    // drawn after this (health bars, names, numbers, the HUD) lands on the
    // screen itself, crisp and ungraded.
    assert(!look.layer->resolveQueued());
    dl->AddCallback(resolveCallback, look.layer);
    dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
    look.layer->markResolveQueued();
    look.layer = nullptr;
  }
  drawOverhead(dl);
  drawAttackMoveCursor(dl);
}

float ArenaView::fxAlpha(uint32_t ownerId) const {
  return ownerId == 0 || ownerId == localId() || !ImpactFrame::state().allyDim
             ? 1.0f
             : Config::Look::ALLY_FX_ALPHA;
}

void ArenaView::drawImpactFloor(ImDrawList *dl) {
  if (!ImpactFrame::active())
    return;
  // One flat colour over the whole floor, under every body and effect. The
  // scene holds gamma-encoded colour.
  const float *c = ImpactFrame::state().colour;
  auto channel = [](float v) {
    return static_cast<int>(
        255.0f * std::pow(std::clamp(v, 0.0f, 1.0f), 1.0f / 2.2f) + 0.5f);
  };
  const float w = Config::Screen::WIDTH, h = Config::Screen::HEIGHT;
  beginMatte(dl);
  dl->AddRectFilled(ImVec2(-w * 2.0f, -h * 2.0f), ImVec2(w * 3.0f, h * 3.0f),
                    IM_COL32(channel(c[0]), channel(c[1]), channel(c[2]), 255));
  // The lab's speed lines: thin wedges in the move's core tone, radiating
  // from the blow, starting clear of it so the contact stays readable.
  const ImpactFrame::State &s = ImpactFrame::state();
  const ImU32 line = IM_COL32(channel(s.core[0] * 0.8f),
                              channel(s.core[1] * 0.8f),
                              channel(s.core[2] * 0.8f), 255);
  const int n = Config::Look::IMPACT_LINES;
  uint32_t seed = static_cast<uint32_t>(s.start * 1000.0) * 2654435761u;
  auto rnd = [&seed]() {
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(seed >> 8) / 16777216.0f;
  };
  for (int i = 0; i < n; i++) {
    const float a = (i + rnd() * 0.8f) * 6.2831853f / n;
    const float r0 = 70.0f + rnd() * 60.0f, r1 = w * 1.2f;
    const float half = 0.004f + rnd() * 0.01f; // radians either side
    const ImVec2 p0(s.x + std::cos(a) * r0, s.y + std::sin(a) * r0 * 0.7f);
    const ImVec2 p1(s.x + std::cos(a - half) * r1,
                    s.y + std::sin(a - half) * r1 * 0.7f);
    const ImVec2 p2(s.x + std::cos(a + half) * r1,
                    s.y + std::sin(a + half) * r1 * 0.7f);
    dl->AddTriangleFilled(p0, p1, p2, line);
  }
  endMatte(dl);
}

void ArenaView::drawCoveredBodies(ImDrawList *dl, size_t coverStart) {
  const std::vector<SpellFx::Cover> &covers = spells->covers();
  if (covers.size() <= coverStart || bodyQuads.empty() ||
      !ImpactFrame::state().coverRedraw)
    return;
  beginMatte(dl);
  for (const BodyQuad &q : bodyQuads) {
    float x0 = q.corner[0].x, x1 = x0, y0 = q.corner[0].y, y1 = y0;
    for (const ImVec2 &p : q.corner) {
      x0 = std::min(x0, p.x), x1 = std::max(x1, p.x);
      y0 = std::min(y0, p.y), y1 = std::max(y1, p.y);
    }
    bool covered = false;
    for (size_t i = coverStart; i < covers.size() && !covered; i++) {
      const SpellFx::Cover &c = covers[i];
      covered = c.x0 < x1 && c.x1 > x0 && c.y0 < y1 && c.y1 > y0;
    }
    if (!covered)
      continue;
    const int a = static_cast<int>(((q.color >> IM_COL32_A_SHIFT) & 0xFF) *
                                   Config::Look::COVERED_BODY_ALPHA);
    const ImU32 color = (q.color & ~IM_COL32_A_MASK) |
                        (static_cast<ImU32>(a) << IM_COL32_A_SHIFT);
    dl->AddImageQuad(q.texture, q.corner[0], q.corner[1], q.corner[2],
                     q.corner[3], q.uv[0], q.uv[1], q.uv[2], q.uv[3], color);
  }
  endMatte(dl);
}

void ArenaView::drawOrders(ImDrawList *dl) {
  const ImU32 moveColor = IM_COL32(110, 255, 160, 255);
  const ImU32 attackColor = IM_COL32(255, 80, 70, 255);

  // The click: a ring that shrinks onto the spot, then a short-lived dot.
  const ClientPrediction::ClickMarker &click = prediction->lastClick();
  if (click.serial != lastClickSerial) {
    lastClickSerial = click.serial;
    clickShownAt = timeSeconds;
  }
  const float age = timeSeconds - clickShownAt;
  constexpr float CLICK_S = 0.45f;
  if (age >= 0.0f && age < CLICK_S) {
    float t = age / CLICK_S;
    ImU32 color = withAlpha(click.attack ? attackColor : moveColor, 1.0f - t);
    ImVec2 at = toScreen(click.x, click.y);
    float r = 22.0f * (1.0f - 0.7f * t);
    dl->AddEllipse(at, ImVec2(r, r * 0.45f), color, 0.0f, 24, 2.5f);
    dl->AddEllipseFilled(at, ImVec2(4.0f, 2.0f), color);
  }

  // A walk still in progress keeps a faint mark at its end.
  const Orders::Order &order = prediction->currentOrder();
  if (order.kind == Orders::Kind::Move ||
      (order.kind == Orders::Kind::AttackMove && order.targetId == 0)) {
    bool attack = order.kind == Orders::Kind::AttackMove;
    ImVec2 at = toScreen(order.x, order.y);
    dl->AddEllipse(at, ImVec2(7.0f, 3.2f),
                   withAlpha(attack ? attackColor : moveColor, 0.55f), 0.0f, 16,
                   1.5f);
  }

  // The selected target and the enemy being attacked are shown on the
  // bodies themselves (rim and glow, drawEnemy / drawPlayer), not with
  // rings at their feet.

  const Player &me = prediction->getLocalPlayer();
  // Volgore's Reach (MPLUS_SPIKE.md): a faint, bubbling ring at his feet,
  // for everyone to see. It grows as he bleeds, and boils hotter with it.
  for (const auto &[pid, view] : arena->players()) {
    if (view.state.characterId != Arena::CharacterId::Volgore ||
        view.state.health <= 0.0f) {
      continue;
    }
    const float pain = view.state.resource / 255.0f;
    const float reach = Arena::volgoreReach(view.state.resource) * camera->zoom;
    ImVec2 c = toScreen(view.x, view.y);
    const float pulse =
        0.5f + 0.5f * std::sin(timeSeconds * (2.0f + 4.0f * pain));
    const int alpha = static_cast<int>(40 + 70 * pain + 25 * pulse);
    const int from = dl->VtxBuffer.Size;
    dl->AddCircle(c, reach, IM_COL32(200, 30, 30, alpha), 72, 1.5f + pain);
    // Bubbles: blood beads drifting around the rim, more as he bleeds.
    const int beads = 6 + static_cast<int>(14 * pain);
    for (int i = 0; i < beads; i++) {
      float a = i * 6.2832f / beads + timeSeconds * (0.3f + 0.4f * (i % 3));
      float wobble = std::sin(timeSeconds * 3.0f + i * 1.7f) * 4.0f;
      ImVec2 b(c.x + std::cos(a) * (reach + wobble),
               c.y + std::sin(a) * (reach + wobble));
      float size =
          1.5f + 1.5f * (0.5f + 0.5f * std::sin(timeSeconds * 5.0f + i));
      dl->AddCircleFilled(b, size, IM_COL32(230, 40, 40, alpha + 40));
    }
    layOnGround(dl, from, c.y);
  }
  // Zephyr's Hurricane (ZEPHYR_KIT.md): a wall of wind spinning around him
  // at its pull radius, for everyone to see where the pack is going, and
  // streaks drifting inward. It thins out over its last seconds.
  for (const auto &[pid, view] : arena->players()) {
    if (view.state.characterId != Arena::CharacterId::Zephyr ||
        view.state.health <= 0.0f ||
        (view.state.kitMode & Arena::Tuning::ZEPHYR_HURRICANE_BIT) == 0) {
      continue;
    }
    const float left = std::clamp(view.state.kitX / 10000.0f, 0.0f, 1.0f);
    const float fade = std::min(1.0f, left * 4.0f);
    const float radius = 450.0f * camera->zoom;
    ImVec2 c = toScreen(view.x, view.y);
    const int alpha = static_cast<int>(150 * fade);
    const int from = dl->VtxBuffer.Size;
    // The wall: broken arcs spinning one way.
    for (int seg = 0; seg < 12; seg++) {
      const float a0 = seg * 0.5236f + timeSeconds * 1.6f;
      dl->PathArcTo(c, radius, a0, a0 + 0.34f, 10);
      dl->PathStroke(IM_COL32(170, 230, 255, alpha), 0, 3.0f);
    }
    // Streaks spiralling in toward him.
    for (int i = 0; i < 24; i++) {
      const float phase = std::fmod(timeSeconds * 0.45f + i * 0.0417f, 1.0f);
      const float r = radius * (1.0f - 0.8f * phase);
      const float a = i * 0.2618f + timeSeconds * 1.6f + phase * 2.5f;
      ImVec2 p0(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
      ImVec2 p1(c.x + std::cos(a + 0.18f) * (r * 0.96f),
                c.y + std::sin(a + 0.18f) * (r * 0.96f));
      dl->AddLine(
          p0, p1,
          IM_COL32(200, 240, 255, static_cast<int>(alpha * (1.0f - phase))),
          2.0f);
    }
    layOnGround(dl, from, c.y);
  }
  // Kade: how far a shot carries on from each of his mirrors (the same
  // reach the server uses), so he can see who a mirror would let him hit.
  // Faint all the time, bright on the mirror under the cursor (RMB there
  // shoots through it) and while attack-move is armed.
  if (me.characterId == Arena::CharacterId::Kade) {
    const float reach = Arena::Tuning::KADE_SHOT_RANGE;
    const uint32_t hovered = prediction->hoveredMirror();
    for (const ArenaClient::Zone &zone : arena->zones()) {
      if (zone.variant != Arena::KadeMode::MirrorZone ||
          zone.ownerId != localId()) {
        continue;
      }
      bool bright = zone.id == hovered || prediction->attackMoveArmed();
      ImVec2 c = toScreen(zone.x, zone.y);
      dl->AddEllipseFilled(c, ImVec2(reach, reach * 0.5f),
                           themeColor(VfxTheme::Optic, bright ? 0.10f : 0.05f),
                           0.0f, 64);
      dl->AddEllipse(c, ImVec2(reach, reach * 0.5f),
                     themeColor(VfxTheme::Optic, bright ? 0.95f : 0.6f), 0.0f,
                     64, bright ? 3.0f : 2.0f);
    }
  }

  // Kade hovering an enemy out of his direct reach that a chain of his
  // mirrors reaches: the path the shot would take, so he knows before he
  // clicks.
  if (me.characterId == Arena::CharacterId::Kade &&
      prediction->hoveredFoe() != 0) {
    auto foe = arena->enemies().find(prediction->hoveredFoe());
    if (foe != arena->enemies().end()) {
      const ArenaClient::EnemyView &v = foe->second;
      float radius =
          Arena::enemyDef(static_cast<Arena::EnemyKind>(v.state.type)).radius;
      float gap =
          std::sqrt((v.x - me.x) * (v.x - me.x) + (v.y - me.y) * (v.y - me.y)) -
          radius;
      std::vector<Arena::KadeMode::ChainPoint> points =
          prediction->ownMirrorPoints();
      std::vector<int> path;
      if (gap > Arena::attackRange(me.characterId) &&
          Arena::KadeMode::mirrorChain(me.x, me.y, v.x, v.y, radius, points,
                                       Arena::Tuning::KADE_SHOT_RANGE, path)) {
        const ImU32 line = themeColor(VfxTheme::Optic, 0.7f);
        ImVec2 from = toScreen(me.x, me.y);
        from.y -= 30.0f;
        for (int k : path) {
          ImVec2 to = toScreen(points[static_cast<size_t>(k)].x,
                               points[static_cast<size_t>(k)].y);
          to.y -= 24.0f;
          dl->AddLine(from, to, line, 1.5f);
          dl->AddCircleFilled(to, 3.5f, line);
          from = to;
        }
        ImVec2 end = toScreen(v.x, v.y);
        end.y -= 30.0f;
        dl->AddLine(from, end, line, 1.5f);
      }
    }
  }

  // El Presidente holding a foe with attack-move armed: how far the throw
  // goes (a click past the ring throws that far toward it).
  if (prediction->attackMoveArmed() &&
      me.characterId == Arena::CharacterId::Presidente &&
      Arena::attackMoveCasts(me.characterId, me.resource)) {
    const float reach = Arena::Tuning::PRESIDENTE_THROW_RANGE;
    ImVec2 c = toScreen(me.x, me.y);
    dl->AddEllipse(c, ImVec2(reach, reach * 0.5f),
                   withAlpha(themeColor(VfxTheme::Holy, 0.85f), 0.45f), 0.0f,
                   64, 1.5f);
  }

  // Volgore aiming Chain Drag: the ground it covers, and a ring under every
  // enemy it would pull. The same cone the server pulls with.
  if (prediction->castArmed() &&
      me.characterId == Arena::CharacterId::Volgore) {
    const float range = Arena::volgoreDragRange(me.resource);
    const float half = Arena::Tuning::VOLGORE_DRAG_HALF_ANGLE * PI / 180.0f;
    const float dx = prediction->getGroundX() - me.x;
    const float dy = prediction->getGroundY() - me.y;
    const ImVec2 c = toScreen(me.x, me.y);
    const int from = dl->VtxBuffer.Size;
    sector(dl, c, range, Ground::angle(dx, dy), half, IM_COL32(170, 30, 30, 52),
           IM_COL32(230, 70, 60, 215), 2.0f);
    layOnGround(dl, from, c.y);
    for (const auto& [id, view] : arena->enemies()) {
      if (!view.hasPosition || view.dying || view.state.health <= 0.0f)
        continue;
      const auto kind = static_cast<Arena::EnemyKind>(view.state.type);
      if (kind == Arena::EnemyKind::Boss ||
          kind == Arena::EnemyKind::VenoxaridBehemoth)
        continue;  // too big to drag
      const float body = Arena::enemyDef(kind).radius;
      if (!Ground::inCone(me.x, me.y, dx, dy, range, half, view.x, view.y, body,
                          14.0f))
        continue;
      dl->AddEllipse(toScreen(view.x, view.y),
                     ImVec2(body * 1.25f, body * 0.625f),
                     IM_COL32(255, 120, 95, 235), 0.0f, 32, 2.5f);
    }
  }

  // Kade with attack-move armed: where his mirror would go. A ring for his
  // reach and a ghost of the mirror under the cursor (pulled in to the
  // ring when the cursor is past it).
  if (prediction->attackMoveArmed() &&
      me.characterId == Arena::CharacterId::Kade) {
    const ImU32 optic = themeColor(VfxTheme::Optic, 0.85f);
    const float reach = Arena::Tuning::KADE_MIRROR_RANGE;
    ImVec2 c = toScreen(me.x, me.y);
    dl->AddEllipse(c, ImVec2(reach, reach * 0.5f), withAlpha(optic, 0.45f),
                   0.0f, 64, 1.5f);
    float gx = prediction->getGroundX(), gy = prediction->getGroundY();
    float dx = gx - me.x, dy = gy - me.y;
    if (Ground::dist(me.x, me.y, gx, gy) > reach) {
      const Ground::Vec edge = Ground::along(dx, dy, reach);
      gx = me.x + edge.x;
      gy = me.y + edge.y;
    }
    ImVec2 m = toScreen(gx, gy);
    dl->AddEllipse(m, ImVec2(26.0f, 11.0f), withAlpha(optic, 0.6f), 0.0f, 24,
                   2.0f);
    // The glass: a pane standing up out of the floor.
    dl->AddRectFilled(ImVec2(m.x - 14.0f, m.y - 46.0f),
                      ImVec2(m.x + 14.0f, m.y), withAlpha(optic, 0.22f), 2.0f);
    dl->AddRect(ImVec2(m.x - 14.0f, m.y - 46.0f), ImVec2(m.x + 14.0f, m.y),
                withAlpha(optic, 0.8f), 2.0f, 0, 1.5f);
  }
}

void ArenaView::drawAttackMoveCursor(ImDrawList *dl) {
  if (!prediction->attackMoveArmed())
    return;
  ImVec2 m = ImGui::GetIO().MousePos;
  const ImU32 color = IM_COL32(255, 80, 70, 235);
  dl->AddCircle(m, 14.0f, color, 24, 2.0f);
  for (int i = 0; i < 4; i++) {
    float a = PI * 0.5f * static_cast<float>(i);
    ImVec2 dir(std::cos(a), std::sin(a));
    dl->AddLine(ImVec2(m.x + dir.x * 9.0f, m.y + dir.y * 9.0f),
                ImVec2(m.x + dir.x * 19.0f, m.y + dir.y * 19.0f), color, 2.0f);
  }
}

void ArenaView::setPresentation(PresentationLayer *layer) {
  presentation = layer;
  if (presentation) {
    presentation->setLightProvider(
        [this](std::vector<PresentationLayer::LightPool> &out) {
          collectLights(out);
        });
  }
}

// ---------------------------------------------------------------------------
// Fog of war: shared crew sight
// ---------------------------------------------------------------------------

static constexpr float ROOM_SIGHT = 1300.0f;

void ArenaView::collectSight(std::vector<FogOfWar::Source> &out) const {
  namespace C = Config::CameraView;
  uint32_t me = localId();
  const Player &local = prediction->getLocalPlayer();
  for (const auto &[id, view] : arena->players()) {
    const PlayerState &state = view.state;
    if (state.characterId == 0)
      continue;
    bool down = (state.flags & PlayerFlags::Dead) != 0 || state.health <= 0.0f;
    out.push_back({id == me ? local.x : view.x, id == me ? local.y : view.y,
                   down ? C::DOWNED_PLAYER_SIGHT
                   : roomsOn()
                       ? ROOM_SIGHT // walls stop it, so it can reach them
                       : C::PLAYER_SIGHT});
  }
  if (arena->hasMatch()) {
    out.push_back({arena->match().shipX, arena->match().shipY, C::SHIP_SIGHT});
  }
  // A scripted camera moment shows what it shows: the camera sees where it
  // looks, so the thing it swings to (a boss in a dark room) is not hidden by
  // the fog the crew has not walked into. The ground it passes stays
  // explored, as if the crew had seen it.
  if (const CameraMoments::Viewer *v = CameraMoments::Viewer::installed) {
    if (v->active()) {
      out.push_back({camera->x, camera->y, 900.0f / camera->zoom, true});
    }
  }
  if (out.empty()) {
    // Before the match exists (connecting): at least see around yourself.
    out.push_back({local.x, local.y, C::PLAYER_SIGHT});
  }
}

void ArenaView::updateFog() {
  if (!fog) {
    fog = std::make_unique<FogOfWar>(camera->worldWidth, camera->worldHeight);
    if (roomsOn()) {
      const TerrainGrid *grid = terrain();
      fog->setBlocker(
          [grid](float x, float y) {
            if (!grid->blockedAt(x, y))
              return false;
            // Columns, magma and egg banks are looked over, not through walls.
            const int zone = grid->biomeAt(x, y);
            return zone < 4 || zone > 6;
          },
          4.7f * Config::World::METRE);
    }
  }
  // A new match starts unexplored.
  bool inLobby = arena->phase() == Arena::MatchPhase::Lobby;
  if (inLobby && !fogWasInLobby)
    fog->reset();
  fogWasInLobby = inLobby;

  for (const ArenaClient::Reveal &scan : arena->takeReveals()) {
    fog->reveal(scan.x, scan.y, scan.radius);
  }
  std::vector<FogOfWar::Source> sources;
  collectSight(sources);
  fog->update(sources);
  if (!fogEnabled)
    return;

  GLint previous = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
  if (fogTexture == 0) {
    glGenTextures(1, &fogTexture);
    glBindTexture(GL_TEXTURE_2D, fogTexture);
    // Linear, so the coarse grid becomes a soft edge on screen.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, fog->gridWidth(),
                 fog->gridHeight(), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 fog->texels().data());
  } else {
    glBindTexture(GL_TEXTURE_2D, fogTexture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, fog->gridWidth(), fog->gridHeight(),
                    GL_RGBA, GL_UNSIGNED_BYTE, fog->texels().data());
  }
  glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous));
}

void ArenaView::drawFog(ImDrawList *dl) {
  if (trainingRoom)
    return;
  if (!fogEnabled || !fog || fogTexture == 0)
    return;
  // One quad over everything in view (plus room for the camera shake), in
  // world coordinates so it is magnified with the rest of the world.
  const float halfW = Config::Screen::WIDTH * 0.5f / camera->zoom + 64.0f;
  const float halfH = Config::Screen::HEIGHT * 0.5f / camera->zoom + 64.0f;
  const float x0 = camera->x - halfW, x1 = camera->x + halfW;
  const float y0 = camera->y - halfH, y1 = camera->y + halfH;
  auto uv = [this](float x, float y) {
    return ImVec2((x - fog->originX()) / fog->spanX(),
                  (y - fog->originY()) / fog->spanY());
  };
  // Matte: fog also puts out the glow of whatever it covers.
  beginMatte(dl);
  if (roomsOn()) {
    // Flat: the hero's floor is the level drawn at zero.
    auto flat = [this](float x, float y) {
      return ImVec2(x - camera->x + Config::Screen::WIDTH / 2.0f,
                    y - camera->y + Config::Screen::HEIGHT / 2.0f);
    };
    dl->AddImage((ImTextureID)(intptr_t)fogTexture, flat(x0, y0), flat(x1, y1),
                 uv(x0, y0), uv(x1, y1));
    endMatte(dl);
    return;
  }
  dl->AddImage((ImTextureID)(intptr_t)fogTexture, toScreen(x0, y0),
               toScreen(x1, y1), uv(x0, y0), uv(x1, y1));
  endMatte(dl);
}

bool ArenaView::inSight(float worldX, float worldY, float reach) const {
  return !fogEnabled || !fog ||
         fog->reveals(worldX, worldY, std::max(0.0f, reach));
}

bool ArenaView::wasSeen(float worldX, float worldY) const {
  return !fogEnabled || !fog || fog->explored(worldX, worldY) >= 0.5f;
}

// ---------------------------------------------------------------------------
// Light pools: what lights the ground this frame
// ---------------------------------------------------------------------------

void ArenaView::collectLights(
    std::vector<PresentationLayer::LightPool> &out) const {
  namespace L = Config::Look;
  const float halfW = Config::Screen::WIDTH * 0.5f / camera->zoom;
  const float halfH = Config::Screen::HEIGHT * 0.5f / camera->zoom;
  // The ending's b-roll flies over the open world in daylight: one wide pool
  // lights the whole shot (the dungeon's own lights are far away).
  if (RunEnding::scene().showing) {
    const float radius = std::max(halfW, halfH * 2.0f) * 1.6f;
    out.push_back({camera->x, camera->y, radius, 0.95f, 0.98f, 1.0f, 3.4f});
    return;
  }
  // Most important first: once the list is full the rest is dropped.
  // Pools are placed where the ground is drawn: lifted by its height.
  auto add = [&](float x, float y, float radius, Rgb c, float strength) {
    if (strength <= 0.02f || radius < 1.0f)
      return;
    y -= liftAt(x, y);
    if (std::abs(x - camera->x) > halfW + radius ||
        std::abs(y - camera->y) > halfH + radius) {
      return;
    }
    if (out.size() >= static_cast<size_t>(L::MAX_LIGHT_POOLS))
      return;
    out.push_back({x, y, radius, c.r, c.g, c.b, strength});
  };

  // A warm pool around every player: where the heroes are is where the
  // light is.
  const Rgb warm{L::PLAYER_POOL_R, L::PLAYER_POOL_G, L::PLAYER_POOL_B};
  uint32_t me = localId();
  const Player &local = prediction->getLocalPlayer();
  for (const auto &[id, view] : arena->players()) {
    const PlayerState &state = view.state;
    if (state.characterId == 0)
      continue;
    if ((state.flags & PlayerFlags::Dead) != 0 || state.health <= 0.0f)
      continue;
    bool hidden = (state.flags & PlayerFlags::Hidden) != 0;
    add(id == me ? local.x : view.x, id == me ? local.y : view.y,
        L::PLAYER_POOL_RADIUS, warm,
        L::PLAYER_POOL_STRENGTH * LookStudy::value().pool *
            (hidden ? L::HIDDEN_POOL_SCALE : 1.0f));
  }

  // LookStudy "air": the wreck's fires light the ground she lies on.
  if (LookStudy::on("air") && !LookStudy::hideShip() && arena->hasMatch()) {
    const float t = timeSeconds;
    const float flick =
        0.82f + 0.12f * std::sin(t * 9.0f) + 0.06f * std::sin(t * 23.0f);
    const float sx = arena->match().shipX, sy = arena->match().shipY;
    add(sx + 150.0f, sy - 40.0f, 520.0f, {1.0f, 0.40f, 0.12f}, 6.5f * flick);
    add(sx - 90.0f, sy + 40.0f, 400.0f, {1.0f, 0.42f, 0.14f},
        5.0f * (1.6f - flick));
  }

  // What the crew can see is lifted out of the dark (fog of war): a wide,
  // faint, cool light over each source of sight.
  if (fogEnabled) {
    namespace C = Config::CameraView;
    std::vector<FogOfWar::Source> sight;
    collectSight(sight);
    for (const FogOfWar::Source &source : sight) {
      const float radius = (roomsOn() && !source.through
                                ? std::min(source.radius, C::PLAYER_SIGHT)
                                : source.radius) *
                           C::SIGHT_LIGHT_RADIUS_SCALE;
      if (std::abs(source.x - camera->x) > halfW + radius ||
          std::abs(source.y - camera->y) > halfH + radius) {
        continue;
      }
      // A place with its own light (an instance segment's ambient props)
      // colours this wash and dims it, so its fires and glows carry the
      // scene (INSTANCE0_NARRATIVE.md). Elsewhere: the cool default.
      Rgb tint{C::SIGHT_LIGHT_R, C::SIGHT_LIGHT_G, C::SIGHT_LIGHT_B};
      float scale = 1.0f;
      ambientAt(source.x, source.y, tint, scale);
      out.push_back({source.x, source.y - liftAt(source.x, source.y), radius,
                     tint.r, tint.g, tint.b,
                     C::SIGHT_LIGHT_STRENGTH * LookStudy::value().sight * scale,
                     1.0f});
    }
  }

  // Telegraphs and one-shot effects.
  for (const ArenaClient::Fx &f : arena->effects()) {
    if (!inSight(f.x, f.y, f.value))
      continue; // hidden by the fog
    if (f.mina != Arena::MinaMoment::None) {
      const HeroFx::BlowLight light = HeroFx::minaLight(minaShot(f));
      if (light.strength > 0.0f)
        add(f.x, f.y, light.radius, {light.r, light.g, light.b},
            light.strength * fxAlpha(f.minaId));
      continue;
    }
    if (f.volgore != Arena::VolgoreMoment::None) {
      const HeroFx::BlowLight light = HeroFx::volgoreLight(volgoreShot(f));
      if (light.strength > 0.0f)
        add(f.x, f.y, light.radius, {light.r, light.g, light.b},
            light.strength * fxAlpha(f.ownerId));
      continue;
    }
    // Red on the floor means an enemy: Wade's wind-up casts none.
    if (f.moment != 0 && f.kind == GameEventKind::TelegraphCone)
      continue;
    float t = std::max(0.0f, std::min(1.0f, f.ageMs / f.lifeMs));
    float fade = 1.0f - t;
    Rgb c = themeRgb(f.theme);
    float dirLen = std::sqrt(f.x2 * f.x2 + f.y2 * f.y2);
    float dirX = dirLen > 0.001f ? f.x2 / dirLen : 0.0f;
    float dirY = dirLen > 0.001f ? f.y2 / dirLen : 0.0f;
    switch (f.kind) {
    case GameEventKind::TelegraphCircle:
      // Brightens as the attack is about to land.
      add(f.x, f.y, f.value * L::TELEGRAPH_POOL_RADIUS_SCALE, c,
          L::TELEGRAPH_POOL_STRENGTH_START +
              (L::TELEGRAPH_POOL_STRENGTH_END -
               L::TELEGRAPH_POOL_STRENGTH_START) *
                  t);
      break;
    case GameEventKind::TelegraphCone:
      add(f.x + dirX * f.value * 0.55f, f.y + dirY * f.value * 0.55f,
          f.value * 0.8f, c,
          L::TELEGRAPH_POOL_STRENGTH_START +
              (L::TELEGRAPH_POOL_STRENGTH_END -
               L::TELEGRAPH_POOL_STRENGTH_START) *
                  t);
      break;
    case GameEventKind::Slash:
    case GameEventKind::Cone:
      add(f.x + dirX * f.value * 0.6f, f.y + dirY * f.value * 0.6f,
          f.value * 1.3f, c, L::FX_SWING_STRENGTH * fade);
      break;
    case GameEventKind::Burst:
      add(f.x, f.y, f.value * L::FX_BURST_RADIUS_SCALE, c,
          L::FX_BURST_STRENGTH * fade);
      break;
    case GameEventKind::Ring:
      add(f.x, f.y, f.value * (0.25f + 0.75f * ease(t)) * 1.3f, c,
          L::FX_RING_STRENGTH * fade);
      break;
    case GameEventKind::Beam: {
      float radius = std::max(L::FX_TRAIL_RADIUS, f.value * 6.0f);
      add(f.x, f.y, radius, c, L::FX_BEAM_STRENGTH * fade);
      add((f.x + f.x2) * 0.5f, (f.y + f.y2) * 0.5f, radius, c,
          L::FX_BEAM_STRENGTH * fade);
      add(f.x2, f.y2, radius, c, L::FX_BEAM_STRENGTH * fade);
      break;
    }
    case GameEventKind::Lob:
      add(f.x + (f.x2 - f.x) * t, f.y + (f.y2 - f.y) * t, L::FX_TRAIL_RADIUS, c,
          L::FX_TRAIL_STRENGTH);
      break;
    case GameEventKind::DashTrail:
      add(f.x, f.y, L::FX_TRAIL_RADIUS, c, L::FX_TRAIL_STRENGTH * fade);
      add(f.x2, f.y2, L::FX_TRAIL_RADIUS, c, L::FX_TRAIL_STRENGTH * fade);
      break;
    case GameEventKind::Tether:
      add(f.x2, f.y2, L::FX_TRAIL_RADIUS, c, L::FX_TRAIL_STRENGTH * fade);
      break;
    case GameEventKind::HitSpark: {
      auto by = arena->players().find(f.ownerId);
      if (by != arena->players().end()) {
        // Wade's blows light the floor in their own colour: a white pool
        // would bleach it.
        const HeroFx::BlowLight light =
            HeroFx::punchLight(by->second.castVariant, f.ageMs / 1000.0f,
                               by->second.hitStopMs > 0.0f);
        add(f.x, f.y, light.radius, {light.r, light.g, light.b},
            light.strength);
        break;
      }
      add(f.x, f.y, std::max(L::FX_HIT_RADIUS_MIN, f.value * 4.0f), c,
          L::FX_HIT_STRENGTH * fade);
      break;
    }
    case GameEventKind::SpawnPuff:
      add(f.x, f.y, L::FX_TRAIL_RADIUS, c, L::FX_TRAIL_STRENGTH * fade);
      break;
    default:
      break;
    }
  }

  // Ground zones: genus colour arrives as light, not as bright tiles.
  for (const ArenaClient::Zone &zone : arena->zones()) {
    float fadeIn = std::min(1.0f, zone.ageMs / 200.0f);
    float fadeOut = std::min(1.0f, (zone.lifeMs - zone.ageMs) / 400.0f);
    float alpha = std::max(0.0f, std::min(fadeIn, fadeOut));
    add(zone.x, zone.y, zone.radius * L::ZONE_POOL_RADIUS_SCALE,
        themeRgb(zone.fromEnemy ? VfxTheme::Danger : zone.theme),
        L::ZONE_POOL_STRENGTH * alpha);
  }

  // What the fog hides must not light the ground either, or its pool would
  // give it away.
  for (const ArenaClient::Projectile &shot : arena->projectiles()) {
    if (shot.ageMs > shot.lifeMs)
      continue;
    if (!inSight(shot.x, shot.y))
      continue;
    add(shot.x, shot.y, shot.radius * L::PROJECTILE_POOL_RADIUS_SCALE,
        themeRgb(shot.fromEnemy ? VfxTheme::Danger : shot.theme),
        L::PROJECTILE_POOL_STRENGTH);
  }

  for (const auto &[id, item] : prediction->getWorldItems()) {
    if (!Arena::PickupId::isInfusion(item.itemId))
      continue;
    if (!wasSeen(item.x, item.y))
      continue;
    add(item.x, item.y, L::PICKUP_POOL_RADIUS,
        themeRgb(genusTheme(Arena::PickupId::infusionGenus(item.itemId))),
        L::PICKUP_POOL_STRENGTH);
  }

  // Enemies stand in a faint pool of their genus colour, and it turns to
  // danger red as they wind up a hit.
  for (const auto &[id, view] : arena->enemies()) {
    if (view.dying)
      continue;
    if (!inSight(view.x, view.y))
      continue;
    Arena::EnemyKind kind = static_cast<Arena::EnemyKind>(view.state.type);
    if (static_cast<int>(kind) >= static_cast<int>(Arena::EnemyKind::Count)) {
      continue;
    }
    const Arena::EnemyKindDef &def = Arena::enemyDef(kind);
    bool elite = (view.state.flags & EnemyFlags::Elite) != 0;
    bool boss = kind == Arena::EnemyKind::Boss;
    float radius = std::max(L::ENEMY_POOL_RADIUS_MIN,
                            def.radius * L::ENEMY_POOL_RADIUS_SCALE);
    if (boss)
      radius *= L::BOSS_POOL_RADIUS_SCALE;
    add(view.x, view.y, radius,
        themeRgb(boss ? VfxTheme::Shadow : genusTheme(def.genus)),
        boss    ? L::BOSS_POOL_STRENGTH
        : elite ? L::ELITE_POOL_STRENGTH
                : L::ENEMY_POOL_STRENGTH);
    if (view.attackMs > 0.0f && view.attackTotalMs > 0.0f) {
      float windup = 1.0f - view.attackMs / view.attackTotalMs;
      add(view.x, view.y, radius, themeRgb(VfxTheme::Danger),
          L::ENEMY_WINDUP_POOL_STRENGTH * windup);
    }
  }

  // The scenery's own lights: landmarks, neon, genus flora, the places.
  sceneryLights(add);
}

// ---------------------------------------------------------------------------
// Ground layer: zone, hazards, telegraphs, objectives
// ---------------------------------------------------------------------------

void ArenaView::drawBlockedEdges(ImDrawList *dl) {
  const TerrainGrid *grid = terrain();
  if (!grid || !grid->active() || grid->isDeep())
    return;
  const float W = Config::Screen::WIDTH, H = Config::Screen::HEIGHT;
  const float zoom = std::max(0.1f, camera->zoom);
  // The visible world, padded for lifted ground drawn from below the screen.
  const float halfW = W * 0.5f / zoom + 64.0f;
  const float halfH = H * 0.5f / zoom + 64.0f;
  const float maxLift = (TerrainGrid::LEVEL_COUNT - TerrainGrid::BASE_LEVEL) *
                        TerrainGrid::LEVEL_PIXELS;
  float minCx = 1e9f, minCy = 1e9f, maxCx = -1e9f, maxCy = -1e9f;
  for (float sx : {-halfW, halfW}) {
    for (float sy : {-halfH, halfH + maxLift}) {
      float cx, cy;
      grid->worldToCorner(camera->x + sx, camera->y + sy, cx, cy);
      minCx = std::min(minCx, cx);
      maxCx = std::max(maxCx, cx);
      minCy = std::min(minCy, cy);
      maxCy = std::max(maxCy, cy);
    }
  }
  const int x0 = std::max(0, static_cast<int>(minCx) - 1);
  const int y0 = std::max(0, static_cast<int>(minCy) - 1);
  const int x1 = std::min(grid->width() - 1, static_cast<int>(maxCx) + 1);
  const int y1 = std::min(grid->height() - 1, static_cast<int>(maxCy) + 1);

  auto corner = [&](int cx, int cy) {
    float wx, wy;
    grid->cornerToWorld(static_cast<float>(cx), static_cast<float>(cy), wx, wy);
    wy -= grid->cornerLift(cx, cy);
    return ImVec2(wx - camera->x + W * 0.5f, wy - camera->y + H * 0.5f);
  };
  const ImU32 shadow = IM_COL32(0, 0, 0, 150);
  static const bool calm = LookStudy::on("floor");
  const ImU32 rock =
      calm ? IM_COL32(150, 142, 132, 62) : IM_COL32(205, 196, 180, 190);
  const ImU32 foam = IM_COL32(140, 205, 235, 170);
  // Neighbour offsets and the corners of the shared edge, from TerrainGrid's
  // corner layout: top (tx,ty), right (tx+1,ty), bottom (tx+1,ty+1), left
  // (tx,ty+1).
  struct Side {
    int dx, dy, ax, ay, bx, by;
  };
  static const Side SIDES[4] = {
      {1, 0, 1, 0, 1, 1},  // lower right
      {-1, 0, 0, 0, 0, 1}, // upper left
      {0, 1, 0, 1, 1, 1},  // lower left
      {0, -1, 0, 0, 1, 0}, // upper right
  };
  // A ledge: walkable ground that drops this many levels to the next tile
  // gets a lit lip, so a terrace reads as high ground (Clarity).
  constexpr int LEDGE_LEVELS = 2;
  const ImU32 lip = IM_COL32(215, 205, 188, 120);
  for (int ty = y0; ty <= y1; ty++) {
    for (int tx = x0; tx <= x1; tx++) {
      if (grid->blockedTile(tx, ty))
        continue;
      for (const Side &side : SIDES) {
        int nx = tx + side.dx, ny = ty + side.dy;
        if (!grid->inBounds(nx, ny))
          continue;
        if (!grid->blockedTile(nx, ny)) {
          if (grid->levelOf(tx, ty) - grid->levelOf(nx, ny) >= LEDGE_LEVELS) {
            ImVec2 a = corner(tx + side.ax, ty + side.ay);
            ImVec2 b = corner(tx + side.bx, ty + side.by);
            if (!LookStudy::plainEdges())
              dl->AddLine(a, b, lip, 1.5f);
          }
          continue;
        }
        ImVec2 a = corner(tx + side.ax, ty + side.ay);
        ImVec2 b = corner(tx + side.bx, ty + side.by);
        // Sea and lakes sit low (level 2 and under); anything else blocked
        // is a wall: a cliff, a sealed pocket, a building, a landmark.
        bool water = grid->levelOf(nx, ny) <= TerrainGrid::WATER_MAX_LEVEL;
        dl->AddLine(a, b, shadow, 4.0f);
        if (water || !LookStudy::plainEdges())
          dl->AddLine(a, b, water ? foam : rock, 1.75f);
      }
    }
  }
}

void ArenaView::drawGround(ImDrawList *dl) {
  drawBlockedEdges(dl);
  drawExit(dl);
  const MatchStatePacket &match = arena->match();
  Arena::MatchPhase phase = arena->phase();
  bool fighting = phase == Arena::MatchPhase::Round ||
                  phase == Arena::MatchPhase::BossFight;

  if (arena->hasMatch() && !trainingRoom) {
    ImVec2 ship = toScreen(match.shipX, match.shipY);

    // Around the ship: where you need to be when the round ends, and in
    // the lobby the edge you can't walk past.
    if (phase == Arena::MatchPhase::Round ||
        phase == Arena::MatchPhase::Lobby) {
      float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 2.0f);
      const int from = dl->VtxBuffer.Size;
      dl->AddCircle(ship,
                    Arena::Tuning::SHIP_TIER_SAFE_RADIUS[std::min<int>(
                        match.shipTier, Arena::Tuning::SHIP_TIER_COUNT - 1)],
                    IM_COL32(120, 255, 170, static_cast<int>(40 + 30 * pulse)),
                    72, 2.0f);
      layOnGround(dl, from, ship.y);
    }

    // Field stations tonight (issue #45): the reach that opens the suit, in
    // the ship's own green, and a small marker where it stands.
    for (const FieldStationState &s : match.stations) {
      ImVec2 c = toScreen(s.x, s.y);
      const int from = dl->VtxBuffer.Size;
      dl->AddCircle(c, Arena::Tuning::FIELD_STATION_RADIUS,
                    IM_COL32(120, 255, 170, 55), 72, 2.0f);
      layOnGround(dl, from, c.y);
      ImVec2 d[4] = {ImVec2(c.x, c.y - 14.0f), ImVec2(c.x + 10.0f, c.y),
                     ImVec2(c.x, c.y + 6.0f), ImVec2(c.x - 10.0f, c.y)};
      dl->AddConvexPolyFilled(d, 4, IM_COL32(120, 255, 170, 170));
      dl->AddPolyline(d, 4, IM_COL32(5, 5, 10, 220), ImDrawFlags_Closed, 1.5f);
    }

    // The finale's shield: everything outside is tinted and deadly. A round
    // has no zone (the crew roams and camps where night finds it).
    if (phase == Arena::MatchPhase::BossFight) {
      float radius = match.zoneRadius;
      const float band = 4800.0f; // off the screen, lying flat
      const int from = dl->VtxBuffer.Size;
      dl->AddCircle(ship, radius + band * 0.5f, IM_COL32(20, 40, 120, 95), 96,
                    band);
      float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 3.0f);
      dl->AddCircle(ship, radius, IM_COL32(90, 170, 255, 200), 128, 5.0f);
      dl->AddCircle(ship, radius - 7.0f,
                    IM_COL32(160, 220, 255, static_cast<int>(60 + 60 * pulse)),
                    128, 2.0f);
      layOnGround(dl, from, ship.y);
    }
  }

  // Hauling something home: light up the drop-off ring around the ship and
  // point the way from the hauler's feet.
  {
    const MatchPlayerState *mine = arena->matchPlayer(localId());
    bool heavyLoad =
        mine && mine->scrapCarried >= Arena::Tuning::SCRAP_HEAVY_LOAD;
    bool hauling = heavyLoad;
    for (const auto &[id, objective] : prediction->getObjectives()) {
      if (objective.type == ObjectiveType::RecoverProbe &&
          objective.state == ObjectiveState::ReadyToDeposit) {
        hauling = true;
      }
    }
    if (fighting && hauling) {
      ImVec2 ship = toScreen(match.shipX, match.shipY);
      float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 4.0f);
      float r = Arena::Tuning::SHIP_DROP_RADIUS;
      const int from = dl->VtxBuffer.Size;
      dl->AddCircleFilled(ship, r, IM_COL32(255, 180, 70, 22 + 18 * pulse), 64);
      dl->AddCircle(ship, r, IM_COL32(255, 190, 90, 150 + 90 * pulse), 64,
                    4.0f);
      // Ticks sweeping inward: "bring it in here".
      for (int i = 0; i < 12; i++) {
        float a = i * PI / 6.0f + timeSeconds * 0.4f;
        float in = r - 14.0f - 10.0f * pulse;
        dl->AddLine(
            ImVec2(ship.x + std::cos(a) * (r + 10.0f),
                   ship.y + std::sin(a) * (r + 10.0f)),
            ImVec2(ship.x + std::cos(a) * in, ship.y + std::sin(a) * in),
            IM_COL32(255, 200, 110, 200), 3.0f);
      }
      layOnGround(dl, from, ship.y);
      float px, py;
      localPosition(px, py);
      float dx = match.shipX - px, dy = match.shipY - py;
      float d = std::sqrt(dx * dx + dy * dy);
      if (heavyLoad && Ground::dist(px, py, match.shipX, match.shipY) > r) {
        // A chevron at the feet, leaning toward home.
        ImVec2 feet = toScreen(px, py);
        float ux = dx / d, uy = dy / d;
        float lead = 46.0f + 6.0f * pulse;
        ImVec2 tip(feet.x + ux * (lead + 18.0f), feet.y + uy * (lead + 18.0f));
        ImVec2 base(feet.x + ux * lead, feet.y + uy * lead);
        ImVec2 left(base.x - uy * 14.0f, base.y + ux * 14.0f);
        ImVec2 right(base.x + uy * 14.0f, base.y - ux * 14.0f);
        dl->AddTriangleFilled(tip, left, right, IM_COL32(255, 190, 90, 230));
        dl->AddTriangle(tip, left, right, IM_COL32(40, 20, 10, 255), 2.0f);
      }
    }
  }

  // Objectives: the set piece (drawEntities) says what it is; the ring says
  // where to stand. Faint from afar, full once you are close or it is in
  // play, so the ground is not a field of identical reticles.
  float meX = 0.0f, meY = 0.0f;
  localPosition(meX, meY);
  for (const auto &[id, objective] : prediction->getObjectives()) {
    ImVec2 centre = toScreen(objective.x, objective.y);
    if (!inView(centre, 200, 200, 200, 200))
      continue;
    bool near = std::hypot(objective.x - meX, objective.y - meY) <
                objective.radius + 260.0f;
    bool live = objective.state != ObjectiveState::Inactive;
    if (!near && !live) {
      ImU32 faint = objective.state == ObjectiveState::Completed
                        ? IM_COL32(110, 230, 130, 40)
                        : IM_COL32(255, 220, 90, 55);
      const int from = dl->VtxBuffer.Size;
      dl->AddCircle(centre, objective.radius, faint, 48, 1.5f);
      layOnGround(dl, from, centre.y);
      continue;
    }
    ImU32 colour = IM_COL32(255, 220, 90, 150);
    if (objective.state == ObjectiveState::InProgress) {
      colour = IM_COL32(90, 190, 255, 190);
    } else if (objective.state == ObjectiveState::ReadyToDeposit) {
      colour = IM_COL32(255, 160, 60, 190);
    } else if (objective.state == ObjectiveState::Completed) {
      colour = IM_COL32(110, 230, 130, 90);
    }
    float spin = timeSeconds * 0.6f;
    const int from = dl->VtxBuffer.Size;
    dl->AddCircle(centre, objective.radius, colour, 48, 2.0f);
    // Four rotating ticks make it read as "interactive" rather than a hazard.
    for (int i = 0; i < 4; i++) {
      float a = spin + i * PI * 0.5f;
      dl->AddLine(ImVec2(centre.x + std::cos(a) * (objective.radius - 8),
                         centre.y + std::sin(a) * (objective.radius - 8)),
                  ImVec2(centre.x + std::cos(a) * (objective.radius + 8),
                         centre.y + std::sin(a) * (objective.radius + 8)),
                  colour, 3.0f);
    }
    layOnGround(dl, from, centre.y);
  }

  // Ground zones: clouds, pools, vortex
  for (const ArenaClient::Zone &zone : arena->zones()) {
    ImVec2 centre = toScreen(zone.x, zone.y);
    float fadeIn = std::min(1.0f, zone.ageMs / 200.0f);
    float fadeOut = std::min(1.0f, (zone.lifeMs - zone.ageMs) / 400.0f);
    float alpha = std::max(0.0f, std::min(fadeIn, fadeOut));
    // Enemy hazards are outlined in red so "don't stand here" is unmistakable.
    // An ink stroke under it keeps it readable on any lit floor (the
    // altar's red, the pens' light): DECISIONS.md, telegraph contrast.
    ImU32 edge = zone.fromEnemy ? themeColor(VfxTheme::Danger, 0.8f * alpha)
                                : themeColor(zone.theme, 0.7f * alpha);
    const ImU32 inkEdge = IM_COL32(8, 4, 6, static_cast<int>(190 * alpha));

    const int zoneFrom = dl->VtxBuffer.Size;
    if (zone.variant == Arena::JeffMode::BiomassZone) {
      // Remains of a slain enemy: a glowing heap that pulses brighter as it
      // rots away, so a Jeff can tell what is still worth vacuuming.
      float left = std::max(0.0f, zone.lifeMs - zone.ageMs);
      float hurry =
          left < 3000.0f ? 0.5f + 0.5f * std::sin(timeSeconds * 14.0f) : 1.0f;
      dl->AddEllipseFilled(centre, ImVec2(zone.radius, zone.radius * 0.5f),
                           themeColor(zone.theme, 0.30f * alpha * hurry), 0.0f,
                           18);
      for (int i = 0; i < 4; i++) {
        float a = zone.id * 1.7f + i * 1.57f + timeSeconds * 0.6f;
        ImVec2 p(centre.x + std::cos(a) * zone.radius * 0.45f,
                 centre.y + std::sin(a) * zone.radius * 0.22f - 2.0f);
        dl->AddCircleFilled(p, 3.0f + (i % 2),
                            themeHot(zone.theme, 0.75f * alpha * hurry), 8);
      }
      dl->AddEllipse(
          centre, ImVec2(zone.radius + 3.0f, (zone.radius + 3.0f) * 0.5f),
          themeColor(zone.theme, 0.6f * alpha * hurry), 0.0f, 18, 1.5f);
    } else if (zone.variant == Arena::KadeMode::MirrorZone) {
      // Kade's mirror stands in the world (drawEntities); on the floor only
      // a faint blue footprint.
      dl->AddEllipse(centre, ImVec2(zone.radius, zone.radius * 0.45f),
                     themeColor(zone.theme, 0.35f * alpha), 0.0f, 24, 1.5f);
    } else if (zone.variant == 2 && !zone.fromEnemy &&
               (zone.theme == VfxTheme::Heal ||
                zone.theme == VfxTheme::Steel)) {
      const ImVec2 radius(zone.radius, zone.radius * 0.5f);
      dl->AddEllipseFilled(centre, radius,
                           themeColor(zone.theme, 0.13f * alpha), 0.0f, 48);
      dl->AddEllipse(centre, radius, edge, 0.0f, 48, 2.0f);
      if (zone.theme == VfxTheme::Heal) {
        const ImVec2 top(centre.x, centre.y - 32.0f);
        dl->AddLine(centre, top, edge, 5.0f);
        dl->AddCircleFilled(top, 6.0f, themeHot(zone.theme, alpha));
      }
    } else if (zone.variant == 0) {
      // Cloud: drifting blobs
      for (int i = 0; i < 7; i++) {
        float a = i * 0.9f + timeSeconds * (0.3f + 0.05f * i);
        float r = zone.radius * (0.25f + 0.1f * (i % 3));
        float orbit = zone.radius * (i == 0 ? 0.0f : 0.5f);
        ImVec2 p(centre.x + std::cos(a) * orbit,
                 centre.y + std::sin(a) * orbit);
        dl->AddCircleFilled(p, r + zone.radius * 0.25f,
                            themeColor(zone.theme, 0.10f * alpha), 24);
      }
      if (zone.fromEnemy)
        dl->AddCircle(centre, zone.radius, inkEdge, 48, 5.5f);
      dl->AddCircle(centre, zone.radius, edge, 48, 2.0f);
    } else if (zone.variant == 1) {
      // Pool
      dl->AddCircleFilled(centre, zone.radius,
                          themeColor(zone.theme, 0.22f * alpha), 32);
      float ripple = std::fmod(timeSeconds * 0.8f + zone.id * 0.37f, 1.0f);
      dl->AddCircle(centre, zone.radius * ripple,
                    themeHot(zone.theme, 0.35f * alpha * (1.0f - ripple)), 32,
                    2.0f);
      if (zone.fromEnemy)
        dl->AddCircle(centre, zone.radius, inkEdge, 32, 5.5f);
      dl->AddCircle(centre, zone.radius, edge, 32, 2.0f);
    } else {
      // Vortex: rotating arcs pulling inward
      float shrink = 1.0f - 0.5f * ease(zone.ageMs / zone.lifeMs);
      for (int i = 0; i < 3; i++) {
        float a = timeSeconds * 9.0f + i * (2.0f * PI / 3.0f);
        float r = zone.radius * shrink * (0.45f + 0.27f * i);
        dl->PathArcTo(centre, r, a, a + 1.9f, 20);
        dl->PathStroke(themeColor(zone.theme, 0.75f * alpha), 0, 4.0f);
      }
      dl->AddCircleFilled(centre, zone.radius * shrink,
                          themeColor(zone.theme, 0.10f * alpha), 40);
    }
    // The variants above that already draw ovals stay as they are.
    const bool oval =
        zone.variant == Arena::JeffMode::BiomassZone ||
        zone.variant == Arena::KadeMode::MirrorZone ||
        (zone.variant == 2 && !zone.fromEnemy &&
         (zone.theme == VfxTheme::Heal || zone.theme == VfxTheme::Steel));
    if (!oval)
      layOnGround(dl, zoneFrom, centre.y);
  }

  // Valthor's Sovereign Domain: an iron rim with teeth pointing in, over a
  // blue-black floor. It is where he is a tank, so it is drawn for everyone,
  // and it goes with whoever he made Regent.
  for (const auto &[id, view] : arena->players()) {
    (void)id;
    const PlayerState &lord = view.state;
    if (lord.characterId != Arena::CharacterId::Valthor ||
        lord.health <= 0.0f || lord.propX <= 0.0f)
      continue;
    float x = lord.kitX, y = lord.kitY;
    const auto regent = arena->players().find(lord.linkId);
    if (lord.linkId != 0 && regent != arena->players().end() &&
        regent->second.hasPosition) {
      x = regent->second.x;
      y = regent->second.y;
    }
    const ImVec2 centre = toScreen(x, y);
    const float r = Config::Valthor::DOMAIN_RADIUS;
    if (!inView(centre, r, r, r, r))
      continue;
    const int from = dl->VtxBuffer.Size;
    dl->AddCircleFilled(centre, r, IM_COL32(14, 20, 48, 62), 64);
    dl->AddCircle(centre, r, IM_COL32(8, 6, 12, 210), 64, 7.0f);
    dl->AddCircle(centre, r, IM_COL32(150, 134, 122, 215), 64, 2.5f);
    constexpr int TEETH = 24;
    for (int i = 0; i < TEETH; i++) {
      const float a = i * 2.0f * PI / TEETH, half = 0.045f;
      const float len = i % 3 == 0 ? 26.0f : 14.0f;
      const auto at = [&](float angle, float reach) {
        return ImVec2(centre.x + std::cos(angle) * reach,
                      centre.y + std::sin(angle) * reach);
      };
      dl->AddTriangleFilled(at(a - half, r), at(a + half, r), at(a, r - len),
                            IM_COL32(112, 98, 90, 205));
    }
    layOnGround(dl, from, centre.y);
  }

  // Telegraphs: where an attack is about to land
  // (Fog of war: shown as soon as any part of the attack reaches into sight.)
  for (const ArenaClient::Fx &f : arena->effects()) {
    if (!inSight(f.x, f.y, f.value))
      continue;
    if (f.moment != 0)
      continue; // Wade's wind-up: red is for enemies
    float t = f.ageMs / f.lifeMs;
    const int warnFrom = dl->VtxBuffer.Size;
    if (f.kind == GameEventKind::TelegraphCircle) {
      ImVec2 centre = toScreen(f.x, f.y);
      dl->AddCircleFilled(centre, f.value, themeColor(f.theme, 0.14f), 40);
      dl->AddCircleFilled(centre, f.value * t, themeColor(f.theme, 0.26f), 40);
      // Ink under a lifted rim: reads on any floor, red-lit or teal-lit.
      dl->AddCircle(centre, f.value, IM_COL32(8, 4, 6, 200), 40, 7.0f);
      dl->AddCircle(centre, f.value, themeRim(f.theme, 1.0f), 40, 3.0f);
    } else if (f.kind == GameEventKind::TelegraphCone) {
      ImVec2 origin = toScreen(f.x, f.y);
      float angle = Ground::angle(f.x2, f.y2);
      float half = f.param * PI / 180.0f;
      sector(dl, origin, f.value, angle, half, themeColor(f.theme, 0.14f),
             IM_COL32(8, 4, 6, 200), 7.0f);
      sector(dl, origin, f.value, angle, half, 0, themeRim(f.theme, 1.0f),
             3.0f);
      sector(dl, origin, f.value * t, angle, half, themeColor(f.theme, 0.28f),
             0);
    }
    layOnGround(dl, warnFrom, toScreen(f.x, f.y).y);
  }

  drawCoreAim(dl);

  // Scorch marks left by detonations.
  effectFx.drawGround(dl, [this](float x, float y) { return toScreen(x, y); });
}

// Where your core (E) would land, while it is ready: a faint dashed ring
// in its genus colour. Dashed so it never reads as an enemy telegraph,
// which is solid and filled.
void ArenaView::drawCoreAim(ImDrawList *dl) {
  auto it = arena->players().find(localId());
  if (it == arena->players().end())
    return;
  const PlayerState &state = it->second.state;
  const MatchPlayerState *me = arena->matchPlayer(localId());
  if (!me || state.health <= 0.0f)
    return;
  Arena::Genus genus = static_cast<Arena::Genus>(me->coreGenus);
  if (genus == Arena::Genus::None)
    return;
  if (state.cooldowns[static_cast<int>(Arena::AbilitySlot::Core)] > 0)
    return;

  float x = 0.0f, y = 0.0f;
  Infusions::coreCentre(prediction->getLocalPlayer(), prediction->getAimX(),
                        prediction->getAimY(), x, y);
  ImVec2 centre = toScreen(x, y);
  const float r = Infusions::CORE_RADIUS;
  VfxTheme theme = genusTheme(genus);
  const int from = dl->VtxBuffer.Size;
  dl->AddCircleFilled(centre, r, themeColor(theme, 0.05f), 48);
  constexpr int DASHES = 24;
  for (int i = 0; i < DASHES; i++) {
    float a0 = 2.0f * PI * i / DASHES;
    float a1 = a0 + PI / DASHES; // half of each step is drawn
    dl->PathArcTo(centre, r, a0, a1, 4);
    dl->PathStroke(themeColor(theme, 0.45f), 0, 1.5f);
  }
  layOnGround(dl, from, centre.y);
}

// ---------------------------------------------------------------------------
// Entities, depth sorted
// ---------------------------------------------------------------------------

namespace {

// Where each tier burns, as offsets from where that tier is drawn. `from`
// is the hull damage (0 = full health) at which a spot catches fire.
// `always` spots are the crash itself: they burn a little even at full
// health. Up a tier, nothing burns until the hull is hurt again.
struct WreckSpot {
  float x, y;
  float from; // hull damage that sets it alight
  float size;
  bool always;
};
constexpr int WRECK_SPOTS_PER_TIER = 6;
constexpr WreckSpot
    WRECK_SPOTS[Arena::Tuning::SHIP_TIER_COUNT][WRECK_SPOTS_PER_TIER] = {
        {
            // The crash (Ship.png)
            {195.0f, -268.0f, 0.0f, 1.2f, true},   // upper nozzle
            {-215.0f, -70.0f, 0.0f, 0.9f, true},   // crushed cab, in the rubble
            {-70.0f, -150.0f, 0.25f, 1.0f, false}, // torn roof
            {205.0f, -205.0f, 0.45f, 1.1f, false}, // lower nozzle
            {95.0f, -175.0f, 0.65f, 1.0f, false},  // rear quarter
            {-150.0f, -110.0f, 0.8f, 0.9f, false}, // windows
        },
        {
            // Dug out and patched (ShipPatched.png)
            {180.0f, -200.0f, 0.1f, 1.1f, false},  // nozzles
            {-170.0f, 0.0f, 0.15f, 0.9f, false},   // cab
            {-10.0f, -40.0f, 0.3f, 1.0f, false},   // the patched breach
            {-30.0f, -110.0f, 0.5f, 1.0f, false},  // roof
            {110.0f, -100.0f, 0.65f, 1.0f, false}, // rear
            {-110.0f, -30.0f, 0.8f, 0.9f, false},  // windows
        },
        {
            // The fort (ShipFort.png)
            {210.0f, -220.0f, 0.15f, 1.1f, false}, // tarped nozzles
            {-200.0f, 0.0f, 0.2f, 0.9f, false},    // cab
            {-80.0f, -110.0f, 0.35f, 1.0f, false}, // roof deck
            {20.0f, -50.0f, 0.5f, 1.0f, false},    // flank
            {160.0f, -150.0f, 0.65f, 1.0f, false}, // rocket tarps
            {80.0f, 20.0f, 0.8f, 0.9f, false},     // stairs and sandbags
        },
};

// A column of smoke: born at `at`, rising and drifting with the wind,
// darkening and spreading as it goes. Ash grey with a lighter core so it
// reads against the dark ground.
void drawWreckSmoke(ImDrawList *dl, ImVec2 at, float t, float thickness,
                    float size, uint32_t salt) {
  int puffs = 6 + static_cast<int>(10.0f * thickness);
  for (int i = 0; i < puffs; i++) {
    uint32_t seed = static_cast<uint32_t>(i) * 2654435761u + salt * 97u;
    float h0 = nanoHash(seed), h1 = nanoHash(seed + 1), h2 = nanoHash(seed + 2);
    float u = fract(t * (0.16f + 0.10f * h0) + h1); // 0 born .. 1 gone
    float rise = (90.0f + 150.0f * thickness) * size * u;
    float drift = 46.0f * u * u + std::sin(t * 0.9f + h2 * 6.0f) * 10.0f * u;
    ImVec2 p(at.x + (h2 - 0.5f) * 16.0f * size + drift, at.y - rise);
    float r = (10.0f + 30.0f * u) * size * (0.7f + 0.5f * thickness);
    float a = (u < 0.15f ? u / 0.15f : 1.0f - (u - 0.15f) / 0.85f) *
              (0.45f + 0.5f * thickness);
    int grey = static_cast<int>(78 - 30 * u); // dark, to read on the hull
    dl->AddCircleFilled(
        p, r, IM_COL32(grey, grey - 4, grey - 2, static_cast<int>(215 * a)),
        16);
    dl->AddCircleFilled(ImVec2(p.x - r * 0.25f, p.y - r * 0.25f), r * 0.5f,
                        IM_COL32(170, 164, 158, static_cast<int>(90 * a)), 12);
  }
}

// Flames licking up from `at`, with embers spat upward. Glowing light, so
// it is the brightest thing on the hull (the world is dark, effects glow).
void drawWreckFire(ImDrawList *dl, ImVec2 at, float t, float heat, float size,
                   uint32_t salt) {
  size *= 1.8f; // read at game zoom, over the pale hull
  // A warm glow on the hull under the flames.
  float flicker = 0.8f + 0.2f * std::sin(t * 17.0f + salt);
  dl->AddCircleFilled(at, 26.0f * size * (0.6f + 0.4f * heat),
                      IM_COL32(255, 120, 40, static_cast<int>(50 * flicker)),
                      20);
  int tongues = 5 + static_cast<int>(7.0f * heat);
  for (int i = 0; i < tongues; i++) {
    uint32_t seed = static_cast<uint32_t>(i) * 40503u + salt * 131u;
    float h0 = nanoHash(seed), h1 = nanoHash(seed + 1), h2 = nanoHash(seed + 2);
    float u = fract(t * (1.3f + 0.9f * h0) + h1);
    float height = (22.0f + 30.0f * heat) * size;
    float sway = std::sin(t * 9.0f + h2 * 6.0f) * 4.0f * u;
    ImVec2 p(at.x + (h2 - 0.5f) * 22.0f * size + sway, at.y - height * u);
    float r = (8.0f - 6.0f * u) * size * (0.8f + 0.4f * heat);
    // White-yellow at the root, orange, then deep red at the tips.
    int g = static_cast<int>(230 - 170 * u);
    int b = static_cast<int>(140 * (1.0f - u) * (1.0f - u));
    int a = static_cast<int>(235 * (1.0f - u * u));
    dl->AddCircleFilled(p, r, IM_COL32(255, g, b, a), 12);
  }
  int embers = static_cast<int>(4.0f + 6.0f * heat);
  for (int i = 0; i < embers; i++) {
    uint32_t seed = static_cast<uint32_t>(i) * 7841u + salt * 17u + 991u;
    float h0 = nanoHash(seed), h1 = nanoHash(seed + 1), h2 = nanoHash(seed + 2);
    float u = fract(t * (0.45f + 0.35f * h0) + h1);
    ImVec2 p(at.x + (h2 - 0.5f) * 40.0f * size + 30.0f * u * (h0 - 0.3f),
             at.y - (30.0f + 110.0f * h2) * size * u);
    int a = static_cast<int>(255 * (1.0f - u));
    dl->AddRectFilled(ImVec2(p.x - 1.5f, p.y - 1.5f),
                      ImVec2(p.x + 1.5f, p.y + 1.5f),
                      IM_COL32(255, static_cast<int>(200 - 120 * u), 60, a));
  }
}

} // namespace

void ArenaView::drawShip(ImDrawList *dl) {
  if (LookStudy::hideShip())
    return;
  if (trainingRoom)
    return;
  if (!arena->hasMatch())
    return;
  const MatchStatePacket &match = arena->match();
  // Wrecked and listing; tinted as it takes damage.
  float damage = 1.0f - match.shipHealth / std::max(1.0f, match.shipMaxHealth);
  damage = std::clamp(damage, 0.0f, 1.0f);
  ImU32 tint = IM_COL32(255, static_cast<int>(255 - 90 * damage),
                        static_cast<int>(255 - 110 * damage), 255);
  // The ship at its tier, at the heroes' scale (tools/sprite_forge/actors/
  // ship.py, ship_patched.py, ship_fort.py).
  int tier = std::min<int>(match.shipTier, Arena::Tuning::SHIP_TIER_COUNT - 1);
  const ShipTierLook &look = SHIP_TIER_LOOK[tier];
  const ActorSheet *sheet = actorFor(look.actor);
  const ActorAnim *still = sheet ? sheet->find("idle") : nullptr;
  if (sheet && still) {
    ImVec2 anchor = toScreen(match.shipX, match.shipY);
    ImVec2 centre(anchor.x + look.offsetX, anchor.y + look.offsetY);
    drawShadow(dl, centre, look.shadowRadius, 0.30f);
    drawActorFrame(dl, *sheet, *still, look.direction, 0.0f, centre, 1.0f, tint,
                   true, -1, 0.0f, true);
    drawShipWreckage(dl, centre, damage, tier, false);
    drawRoofTurrets(dl, anchor, tier, tint);
    drawShipWreckage(dl, centre, damage, tier, true);
    return;
  }
  ImVec2 base = toScreen(match.shipX, match.shipY + 34.0f);
  drawShadow(dl, ImVec2(base.x, base.y - 16.0f), 62.0f, 0.35f);
  if (shipTexture) {
    float scale = SHIP_DRAW_SIZE / shipTexture->getWidth();
    drawSprite(dl, shipTexture, 0, 0, shipTexture->getWidth(),
               shipTexture->getHeight(), base, scale, scale, -0.05f, false,
               tint);
  }
}

// Smoke and fire on the ship. The crash still burns at the cab and a
// nozzle; as the hull takes damage the smoke thickens and more of it
// catches fire, so the ship's health reads at a glance. A new tier is
// repaired in full, so its fires are out until raiders hurt it again. Fire is
// drawn first (on the hull), the smoke over it and over the roof turrets.
void ArenaView::drawShipWreckage(ImDrawList *dl, ImVec2 centre, float damage,
                                 int tier, bool smoke) {
  assert(damage >= 0.0f && damage <= 1.0f);
  assert(tier >= 0 && tier < Arena::Tuning::SHIP_TIER_COUNT);
  uint32_t salt = 1;
  for (const WreckSpot &spot : WRECK_SPOTS[tier]) {
    salt++;
    ImVec2 at(centre.x + spot.x, centre.y + spot.y);
    // The crash spots always burn a little; the rest catch as damage grows.
    float heat = std::clamp((damage - spot.from) / 0.25f, 0.0f, 1.0f);
    if (spot.always)
      heat = 0.6f + 0.4f * damage;
    if (heat <= 0.0f)
      continue;
    if (smoke) {
      drawWreckSmoke(dl, ImVec2(at.x, at.y - 10.0f), timeSeconds,
                     0.6f + 0.4f * damage, spot.size, salt);
    } else {
      drawWreckFire(dl, at, timeSeconds, heat, spot.size, salt);
    }
  }
}

// The roof turrets the crew stood up by repairing Derelict Turrets: a bolted
// foot and a head that swivels on it (16 headings from two baked sheets),
// kicking back and flashing at the muzzle when it fires.
void ArenaView::drawRoofTurrets(ImDrawList *dl, ImVec2 anchor, int tier,
                                ImU32 tint) {
  const MatchStatePacket &match = arena->match();
  if (match.roofTurrets == 0)
    return;
  const ActorSheet *base = actorFor("ShipTurretBase");
  const ActorSheet *head = actorFor("ShipTurret");
  const ActorSheet *tween = actorFor("ShipTurretTween");
  if (!base || !head || !tween)
    return;
  const ActorAnim *baseIdle = base->find("idle");
  const ActorAnim *headIdle = head->find("idle");
  const ActorAnim *tweenIdle = tween->find("idle");
  if (!baseIdle || !headIdle || !tweenIdle)
    return;
  namespace T = Arena::Tuning;
  for (int i = 0; i < T::ROOF_TURRET_COUNT; i++) {
    if (!(match.roofTurrets & (1u << i)))
      continue;
    ImVec2 foot(anchor.x + T::ROOF_TURRET_MOUNT_X[tier][i],
                anchor.y + T::ROOF_TURRET_MOUNT_Y[tier][i]);
    float aim = match.roofAim[i] / 256.0f * 2.0f * PI; // cw from down
    float recoil = match.roofRecoil[i] / 255.0f;
    float dirX = std::sin(aim), dirY = std::cos(aim) * 0.5f;
    drawActorFrame(dl, *base, *baseIdle, 0, 0.0f, foot, 1.0f, tint, true, -1,
                   0.0f, false);
    int heading = static_cast<int>(std::lround(match.roofAim[i] / 16.0f)) % 16;
    bool between = heading % 2 == 1;
    ImVec2 kicked(foot.x - dirX * 7.0f * recoil, foot.y - dirY * 7.0f * recoil);
    drawActorFrame(dl, between ? *tween : *head,
                   between ? *tweenIdle : *headIdle, heading / 2, 0.0f, kicked,
                   1.0f, tint, true, -1, 0.0f, false);
    if (recoil > 0.55f) {
      float flash = (recoil - 0.55f) / 0.45f;
      ImVec2 muzzle(foot.x + dirX * T::ROOF_TURRET_BARREL_PX,
                    foot.y + dirY * T::ROOF_TURRET_BARREL_PX -
                        T::ROOF_TURRET_MUZZLE_LIFT_PX);
      dl->AddCircleFilled(muzzle, 16.0f * flash,
                          IM_COL32(255, 170, 60, static_cast<int>(120 * flash)),
                          16);
      dl->AddCircleFilled(
          muzzle, 7.0f * flash,
          IM_COL32(255, 245, 200, static_cast<int>(240 * flash)), 12);
    }
  }
}

bool ArenaView::drawDerelictTurret(ImDrawList *dl, ImVec2 foot, bool repaired,
                                   uint32_t salt) {
  const ActorSheet *base = actorFor("ShipTurretBase");
  const ActorSheet *head = actorFor("ShipTurret");
  if (!base || !head)
    return false;
  const ActorAnim *baseIdle = base->find("idle");
  const ActorAnim *headIdle = head->find("idle");
  if (!baseIdle || !headIdle)
    return false;
  // Out in the dark and dead: dimmer and cooler than the live roof guns.
  const ImU32 tint = IM_COL32(150, 146, 150, 255);
  drawActorFrame(dl, *base, *baseIdle, 0, 0.0f, foot, 1.0f, tint, true, -1,
                 0.0f, true);
  if (repaired)
    return true; // the gun is on the ship's roof now
  // Knocked off true: sat low on the mount, facing down-screen and tipped
  // forward so the barrel points at the ground.
  constexpr int SLUMP_HEADING = 1; // head sheet direction (of 8)
  ImVec2 seat(foot.x + 3.0f, foot.y + 5.0f);
  drawActorFrame(dl, *head, *headIdle, SLUMP_HEADING, 0.0f, seat, 1.0f, tint,
                 true, -1, 0.35f, false);
  // A thin column of smoke and the odd spark from the breech.
  ImVec2 breech(foot.x, foot.y - Arena::Tuning::ROOF_TURRET_MUZZLE_LIFT_PX);
  drawWreckSmoke(dl, breech, timeSeconds, 0.5f, 0.8f, salt);
  drawWreckFire(dl, ImVec2(breech.x + 4.0f, breech.y + 6.0f), timeSeconds,
                0.12f, 0.35f, salt);
  return true;
}

void ArenaView::drawRock(ImDrawList *dl, const CollisionShape &rock,
                         bool inReach, bool bonding) {
  const AABB &b = rock.aabb;
  assert(b.width > 0.0f && b.height > 0.0f);
  // Seeded by position so each rock keeps its own chipped outline.
  uint32_t seed = static_cast<uint32_t>(b.x * 7.0f + b.y * 13.0f) * 2654435761u;
  auto jitter = [&seed](float amount) {
    seed = seed * 1664525u + 1013904223u;
    return ((seed >> 8) & 0xFFFF) / 65535.0f * amount;
  };
  // The footprint as an octagon with chipped corners.
  const float cut = std::min(b.width, b.height) * 0.28f;
  ImVec2 foot[8] = {
      toScreen(b.x + cut + jitter(6), b.y),
      toScreen(b.x + b.width - cut - jitter(6), b.y),
      toScreen(b.x + b.width, b.y + cut + jitter(5)),
      toScreen(b.x + b.width, b.y + b.height - cut - jitter(5)),
      toScreen(b.x + b.width - cut - jitter(6), b.y + b.height),
      toScreen(b.x + cut + jitter(6), b.y + b.height),
      toScreen(b.x, b.y + b.height - cut - jitter(5)),
      toScreen(b.x, b.y + cut + jitter(5)),
  };
  // It stands up out of the ground: the top face is the footprint lifted,
  // drawn in toward the middle and broken, so it reads as an outcrop of
  // rock rather than a cut block.
  const float rise = 18.0f + b.height * 0.55f;
  ImVec2 mid(0.0f, 0.0f);
  for (const ImVec2 &f : foot) {
    mid.x += f.x * 0.125f;
    mid.y += f.y * 0.125f;
  }
  ImVec2 top[8];
  for (int i = 0; i < 8; i++) {
    float in = 0.62f + jitter(0.18f);
    top[i] = ImVec2(mid.x + (foot[i].x - mid.x) * in,
                    mid.y + (foot[i].y - mid.y) * in - rise - jitter(16));
  }
  ImVec2 base = toScreen(b.x + b.width * 0.5f, b.y + b.height);
  drawShadow(dl, base, b.width * 0.62f, 0.45f);

  // The dark, quiet world: cool grey stone, the face in shadow, inked.
  const ImU32 face = IM_COL32(30, 32, 42, 255);
  const ImU32 cap = IM_COL32(52, 56, 70, 255);
  const ImU32 ink = IM_COL32(8, 8, 12, 255);
  // The south-facing sides (foot vertices 2..7 seen from above the south).
  for (int i = 2; i < 7; i++) {
    ImVec2 q[4] = {foot[i], foot[i + 1], top[i + 1], top[i]};
    dl->AddConvexPolyFilled(q, 4, face);
  }
  dl->AddConcavePolyFilled(top, 8, cap);
  // A cooler rim along the top's north edge: the light comes from above.
  dl->AddLine(top[7], top[0], IM_COL32(84, 92, 112, 255), 2.0f);
  dl->AddLine(top[0], top[1], IM_COL32(84, 92, 112, 255), 2.0f);
  dl->AddLine(top[1], top[2], IM_COL32(84, 92, 112, 255), 2.0f);
  // Ink: the outer silhouette and the edge where the top meets the face.
  ImVec2 outline[12] = {top[7],  top[0],  top[1],  top[2], top[3], foot[3],
                        foot[4], foot[5], foot[6], top[6], top[7], top[7]};
  dl->AddPolyline(outline, 11, ink, ImDrawFlags_Closed, 3.0f);
  for (int i = 3; i < 6; i++)
    dl->AddLine(top[i], top[i + 1], ink, 2.0f);

  if (inReach) {
    // Isaac's light finds the rocks his Lifeline can reach.
    float pulse = bonding ? 0.5f + 0.5f * std::sin(timeSeconds * 8.0f) : 0.0f;
    int alpha = bonding ? static_cast<int>(120 + 100 * pulse) : 70;
    dl->AddPolyline(top, 8, IM_COL32(255, 170, 60, alpha), ImDrawFlags_Closed,
                    bonding ? 2.5f : 1.5f);
  }
}

bool ArenaView::scrapSprite(const ActorSheet **sheet, const ActorAnim **idle) {
  *sheet = actorFor("Scrap");
  *idle = *sheet ? (*sheet)->find("idle") : nullptr;
  return *sheet && *idle;
}

void ArenaView::drawPickup(ImDrawList *dl, uint32_t itemId, float worldX,
                           float worldY) {
  ImVec2 feet = toScreen(worldX, worldY);
  if (Arena::PickupId::isCivilianProp(itemId)) {
    if (!inView(feet, 44, 44, 44, 44))
      return;
    static constexpr const char *names[] = {
        "GrandmaBagA", "GrandmaBagB", "KidLollipop", "BusinessmanBriefcase",
        "BusinessmanPhone"};
    const ActorSheet *sheet = actorFor("CivilianProps");
    if (sheet) {
      const ActorAnim *clip =
          sheet->find(names[itemId - Arena::PickupId::GrandmaBagA]);
      if (clip) {
        drawShadow(dl, feet, 9.0f, 0.3f);
        drawActorFrame(dl, *sheet, *clip, 0, 0.0f, feet, 1.0f, IM_COL32_WHITE);
      }
    }
    return;
  }
  float bob = std::sin(timeSeconds * 4.0f + worldX * 0.05f) * 3.0f;
  ImVec2 centre(feet.x, feet.y - 14.0f + bob);
  drawShadow(dl, feet, 9.0f, 0.3f);
  const ActorSheet *sheet = nullptr;
  const ActorAnim *idle = nullptr;

  if (Arena::PickupId::isInfusion(itemId)) {
    // An infusion is the run's most valuable drop: a pillar of its genus's
    // light marks it from across the screen, and the token carries the
    // genus's mark and the part's name (Clarity).
    Arena::Genus genus = Arena::PickupId::infusionGenus(itemId);
    VfxTheme theme = genusTheme(genus);
    float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 5.0f + worldY * 0.03f);
    const float pillar = 90.0f + 10.0f * pulse;
    dl->AddRectFilledMultiColor(
        ImVec2(centre.x - 5, centre.y - pillar), ImVec2(centre.x + 5, centre.y),
        themeColor(theme, 0.0f), themeColor(theme, 0.0f),
        themeColor(theme, 0.45f), themeColor(theme, 0.45f));
    dl->AddRectFilledMultiColor(ImVec2(centre.x - 1.5f, centre.y - pillar),
                                ImVec2(centre.x + 1.5f, centre.y),
                                themeHot(theme, 0.0f), themeHot(theme, 0.0f),
                                themeHot(theme, 0.9f), themeHot(theme, 0.9f));
    dl->AddCircleFilled(centre, 18.0f + 4.0f * pulse, themeColor(theme, 0.22f),
                        24);
    dl->AddCircleFilled(centre, 13.0f, IM_COL32(14, 10, 18, 255), 24);
    dl->AddCircle(centre, 13.0f, themeColor(theme, 1.0f), 24, 2.5f);
    drawGenusGlyph(dl, centre, 8.5f, genus, themeHot(theme, 1.0f),
                   IM_COL32(14, 10, 18, 255));
    const Arena::InfusionPartInfo &part =
        Arena::partInfo(Arena::PickupId::infusionPart(itemId));
    text(dl, ImVec2(centre.x, centre.y - 32), themeHot(theme, 1.0f), 14.0f,
         part.name);
  } else if (Arena::PickupId::isScrap(itemId) && scrapSprite(&sheet, &idle)) {
    // The salvage pile (art/models/Scrap.glb): a bigger pile for more, its
    // facing varied by amount so a field of drops is not one stamp. It
    // sits on the ground, no bob: it is heavy.
    int amount = Arena::PickupId::scrapAmount(itemId);
    float scale =
        std::clamp(0.7f + 0.06f * static_cast<float>(amount), 0.75f, 1.25f);
    // Loot glows on the dark ground: a warm pool under the pile.
    float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 3.0f + worldX * 0.05f);
    dl->AddEllipseFilled(
        feet, ImVec2(30.0f * scale, 14.0f * scale),
        IM_COL32(255, 170, 70, static_cast<int>(40 + 30 * pulse)), 0.0f, 24);
    drawActorFrame(dl, *sheet, *idle, amount % 8, 0.0f, feet, scale,
                   IM_COL32_WHITE, true, -1, 0.0f, true);
    char label[24];
    std::snprintf(
        label, sizeof label, "%s",
        Text::fmt(Text::Id::WorldScrapPile, {{"amount", amount}}).c_str());
    text(dl, ImVec2(feet.x, feet.y - 52.0f * scale - 12.0f),
         IM_COL32(255, 215, 150, 255), 12.0f, label);
  } else if (Arena::PickupId::isScrap(itemId)) {
    // A bigger pile is a bigger plate; the label says how much.
    int amount = Arena::PickupId::scrapAmount(itemId);
    float w = std::min(16.0f, 7.0f + 2.0f * static_cast<float>(amount));
    float h = w * 0.75f;
    dl->AddRectFilled(ImVec2(centre.x - w, centre.y - h),
                      ImVec2(centre.x + w, centre.y + h),
                      IM_COL32(150, 150, 165, 255), 2.0f);
    dl->AddRect(ImVec2(centre.x - w, centre.y - h),
                ImVec2(centre.x + w, centre.y + h), IM_COL32(20, 14, 24, 255),
                2.0f, 0, 2.0f);
    dl->AddLine(ImVec2(centre.x - w * 0.55f, centre.y - h * 0.4f),
                ImVec2(centre.x + w * 0.55f, centre.y + h * 0.4f),
                IM_COL32(90, 90, 105, 255), 2.0f);
    char label[24];
    std::snprintf(
        label, sizeof label, "%s",
        Text::fmt(Text::Id::WorldScrapPile, {{"amount", amount}}).c_str());
    text(dl, ImVec2(centre.x, centre.y - h - 17.0f),
         IM_COL32(220, 220, 235, 255), 11.0f, label);
  } else if (itemId == Arena::PickupId::Medkit) {
    dl->AddRectFilled(ImVec2(centre.x - 8, centre.y - 8),
                      ImVec2(centre.x + 8, centre.y + 8),
                      IM_COL32(240, 240, 240, 255), 2.0f);
    dl->AddRectFilled(ImVec2(centre.x - 2, centre.y - 6),
                      ImVec2(centre.x + 2, centre.y + 6),
                      IM_COL32(220, 40, 50, 255));
    dl->AddRectFilled(ImVec2(centre.x - 6, centre.y - 2),
                      ImVec2(centre.x + 6, centre.y + 2),
                      IM_COL32(220, 40, 50, 255));
  } else {
    dl->AddRectFilled(ImVec2(centre.x - 6, centre.y - 6),
                      ImVec2(centre.x + 6, centre.y + 6),
                      IM_COL32(255, 215, 0, 255));
  }
}

// ---- Gravon's fury
// ----------------------------------------------------------- Fury of the
// Blade: the same dark violet that fills the host's face oozes out of him.
// Thick drops well up on his shoulders and arms, run down and fall; a few wisps
// lift off his back. Stateless, like the nanites.
static void drawFuryOoze(ImDrawList *dl, ImVec2 feet, float t, uint32_t seed,
                         float alpha) {
  const ImU32 core = IM_COL32(28, 6, 44, static_cast<int>(235 * alpha));
  for (int i = 0; i < 26; i++) {
    float h0 = nanoHash(seed + i * 7u);
    float h1 = nanoHash(seed + i * 7u + 1u);
    float h2 = nanoHash(seed + i * 7u + 2u);
    float life = 0.9f + 0.7f * h2;
    float u = fract(t / life + h0); // 0 welling up .. 1 gone
    // Where on the body it wells up: shoulders, arms and back.
    float x = feet.x + (h1 - 0.5f) * 34.0f;
    float y0 = feet.y - 74.0f + 34.0f * h0 * h0;
    float fall = u < 0.35f ? 0.0f : (u - 0.35f) * (u - 0.35f) * 120.0f;
    float y = y0 + 10.0f * u + fall;
    float r = (1.6f + 2.2f * h2) * (u < 0.2f ? u / 0.2f : 1.0f - 0.5f * u);
    float a = alpha * (1.0f - u * u);
    ImU32 glow = themeColor(VfxTheme::Shadow, 0.45f * a);
    // The drip stretches as it runs.
    float stretch = 1.0f + 6.0f * std::max(0.0f, u - 0.3f);
    dl->AddCircleFilled(ImVec2(x, y - r * stretch * 0.5f), r * 1.9f, glow, 10);
    dl->AddRectFilled(ImVec2(x - r * 0.7f, y - r * stretch),
                      ImVec2(x + r * 0.7f, y), withAlpha(core, a), r);
    dl->AddCircleFilled(ImVec2(x, y), r, withAlpha(core, a), 10);
    dl->AddCircleFilled(ImVec2(x - r * 0.3f, y - r * 0.3f), r * 0.35f,
                        themeHot(VfxTheme::Shadow, 0.8f * a), 6);
  }
  // Wisps: violet smoke leaving his back.
  for (int i = 0; i < 8; i++) {
    float h0 = nanoHash(seed + 500u + i * 3u);
    float h1 = nanoHash(seed + 501u + i * 3u);
    float u = fract(t * 0.6f + h0);
    float x = feet.x + (h1 - 0.5f) * 26.0f + std::sin(t * 2.0f + i) * 5.0f * u;
    float y = feet.y - 60.0f - 46.0f * u;
    dl->AddCircleFilled(
        ImVec2(x, y), 3.0f + 7.0f * u,
        themeColor(VfxTheme::Shadow, 0.28f * alpha * (1.0f - u)), 12);
  }
  // A dark pool where it lands.
  dl->AddEllipseFilled(feet, ImVec2(24.0f, 9.0f),
                       IM_COL32(24, 4, 38, static_cast<int>(120 * alpha)), 0.0f,
                       20);
}

void ArenaView::drawPlayer(ImDrawList *dl, const ArenaClient::PlayerView &view,
                           float worldX, float worldY, bool isLocal) {
  BodyLift lift(LookStudy::value().hero);
  const PlayerState &state = view.state;
  if (state.characterId == 0)
    return; // still choosing a character
  const CharacterSprite *sprite = characterSprite(state.characterId);
  ImVec2 feet = toScreen(worldX, worldY);

  if (state.characterId == Arena::CharacterId::Lilith && state.linkId &&
      state.health > 0.0f && arena) {
    const auto partner = arena->players().find(state.linkId);
    if (partner != arena->players().end() && partner->second.hasPosition &&
        partner->second.state.health > 0.0f) {
      ImVec2 end = toScreen(partner->second.x, partner->second.y);
      end.y -= 36.0f;
      const ImVec2 start(feet.x, feet.y - 36.0f);
      dl->AddLine(start, end, IM_COL32(88, 42, 156, 160), 6.0f);
      dl->AddLine(start, end, IM_COL32(219, 140, 255, 225), 2.0f);
    }
  }
  if (state.characterId == Arena::CharacterId::Eliana && state.linkId &&
      state.health > 0.0f && arena) {
    const auto carrier = arena->players().find(state.linkId);
    if (carrier != arena->players().end() && carrier->second.hasPosition &&
        carrier->second.state.health > 0.0f) {
      ImVec2 orb = toScreen(carrier->second.x, carrier->second.y);
      orb.x += 22.0f;
      orb.y -= 65.0f;
      dl->AddCircleFilled(orb, 10.0f, IM_COL32(90, 247, 178, 95));
      dl->AddCircleFilled(orb, 5.0f, IM_COL32(195, 255, 226, 240));
    }
  }
  bool dead = (state.flags & PlayerFlags::Dead) != 0 || state.health <= 0.0f;
  bool hidden = (state.flags & PlayerFlags::Hidden) != 0;
  // El Presidente's Pesado is a W hold, but it is a run, not a charge.
  bool charging = (state.flags & PlayerFlags::Charging) != 0 &&
                  !(state.characterId == Arena::CharacterId::Presidente &&
                    (state.kitMode & Arena::PresidenteMode::Running) != 0);
  bool stunned = (state.flags & PlayerFlags::Stunned) != 0;

  float vx = state.vx, vy = state.vy;
  float aimX = state.aimX, aimY = state.aimY;
  if (isLocal) {
    const Player &local = prediction->getLocalPlayer();
    // Your own keys move you here first. With nothing pressed but the
    // server moving you anyway (--autoplay drives the hero from the
    // server, so a demo's hero slid in its idle pose), its velocity.
    if (local.vx * local.vx + local.vy * local.vy > 1.0f ||
        state.vx * state.vx + state.vy * state.vy <= 144.0f) {
      vx = local.vx;
      vy = local.vy;
    }
    aimX = prediction->getAimX();
    aimY = prediction->getAimY();
  }
  float speed = std::sqrt(vx * vx + vy * vy);
  bool moving = speed > 12.0f && !dead;

  // Face the way you walk (W = N, W+A = NW, ...). Using an ability turns
  // you to the cursor for the cast; standing still keeps the last facing.
  AnimState &facing = playerAnim[state.playerId];
  // Mina running up to a Penalty (a cast: chargeSlot and its progress).
  const bool minaRunUp =
      !dead && state.characterId == Arena::CharacterId::Mina &&
      state.chargeSlot == static_cast<uint8_t>(Arena::AbilitySlot::ShiftQ);
  bool acting = !dead && (view.castMs > 0.0f || charging || minaRunUp ||
                          (state.characterId == Arena::CharacterId::Kade &&
                           state.kitMode == Arena::KadeMode::Releasing));
  float aimDX = aimX - worldX;
  float aimDY = aimY - worldY;
  // Refraction Wall faces the pinned mirror (its cursor turns the glass),
  // through the dash and the slap.
  if (!dead && state.characterId == Arena::CharacterId::Kade &&
      (state.chargeSlot == 0 || (view.castMs > 0.0f && view.castSlot == 0))) {
    aimDX = state.kitX - worldX;
    aimDY = state.kitY - worldY;
  }
  // An auto-attack faces its target (the cast carries it), not the cursor.
  if (!dead && view.castMs > 0.0f && view.castSlot == 0 &&
      Arena::hasAutoAttack(state.characterId)) {
    aimDX = view.castDirX;
    aimDY = view.castDirY;
  }
  // Wade punches the one he aimed at when he pressed: he faces that way, feet
  // planted, until the blow lands, wherever the cursor or a click goes. Once
  // it has landed, moving turns him to run at once.
  if (!dead && state.characterId == Arena::CharacterId::Wade &&
      view.castMs > 0.0f) {
    const AnimState &punchAnim = playerAnim[state.playerId];
    const bool landed = view.actionSeconds - punchAnim.startSeconds >=
                        punchAnim.windup;
    if (moving && (landed || view.castVariant == Arena::WadeForm::Paw)) {
      acting = false;
    } else {
      aimDX = view.castDirX;
      aimDY = view.castDirY;
    }
  }
  // Judas's cut goes where he aimed when he pressed it, so he faces that way
  // from the press to the click, wherever he walks.
  if (state.characterId == Arena::CharacterId::Judas) {
    using Arena::Tuning::JudasPhase;
    JudasView &jv = judasViews[state.playerId];
    const JudasPhase was = Arena::Tuning::judasPhase(jv.mode);
    const JudasPhase now = Arena::Tuning::judasPhase(state.kitMode);
    using S = Arena::AbilitySlot;
    if (view.castCount != jv.castCount) {
      jv.castCount = view.castCount;
      const auto slot = static_cast<S>(view.castSlot);
      const bool plainDraw = slot == S::Secondary && was == JudasPhase::Idle;
      if (plainDraw)
        jv.drawAt = timeSeconds;
      if (plainDraw ||
          (now == JudasPhase::Preparing &&
           view.castSlot == Arena::Tuning::judasSlot(state.kitMode))) {
        jv.dirX = view.castDirX;
        jv.dirY = view.castDirY;
      }
    }
    // Released, by Q or by a parry: the charge ended or a new one began. A
    // full one goes to the sheathe instead; a stun drops it with no cut.
    if (was == JudasPhase::Preparing && !stunned &&
        (now == JudasPhase::Idle ||
         (now == JudasPhase::Preparing && state.kitMeter < jv.meter))) {
      jv.drawAt = timeSeconds;
    }
    jv.mode = state.kitMode;
    jv.meter = state.kitMeter;
    if (!dead &&
        (now == JudasPhase::Preparing || now == JudasPhase::Sheathing ||
         timeSeconds - jv.drawAt < JUDAS_BURST_SECONDS)) {
      acting = true;
      aimDX = jv.dirX;
      aimDY = jv.dirY;
    }
  }
  // Mina's flips (out of the Big One, Bicycle Kick) go backwards: she faces
  // what she leaves until she lands, whatever she aims at.
  const auto flip = playerAnim.find(state.playerId);
  if (!dead && state.characterId == Arena::CharacterId::Mina &&
      flip != playerAnim.end() &&
      (flip->second.clip == "backflip" || flip->second.clip == "bicycle") &&
      view.castCount == flip->second.castCount &&
      view.actionSeconds - flip->second.startSeconds < flip->second.windup) {
    if (moving) {
      facing.faceX = -vx;
      facing.faceY = -vy;
    }
  } else if (acting && std::abs(aimDX) + std::abs(aimDY) >= 0.5f) {
    facing.faceX = aimDX;
    facing.faceY = aimDY;
  } else if (moving) {
    facing.faceX = vx;
    facing.faceY = vy;
  }
  float faceX = facing.faceX;
  float faceY = facing.faceY;

  // --- procedural animation -------------------------------------------------
  float scaleX = 1.0f, scaleY = 1.0f, rotation = 0.0f;
  float offsetX = 0.0f, offsetY = 0.0f;

  if (dead) {
    rotation = PI * 0.5f; // lying down
    offsetY = -10.0f;
  } else {
    if (moving) {
      // Walk: a little hop and a lean into the direction of travel.
      float cycle = view.animTime * (7.0f + speed * 0.012f);
      offsetY -= std::abs(std::sin(cycle)) * 3.5f;
      rotation +=
          (vx / std::max(speed, 1.0f)) * 0.07f + std::sin(cycle) * 0.035f;
    } else {
      // Idle: breathe.
      float breathe = std::sin(view.animTime * 2.4f);
      scaleY += breathe * 0.018f;
      scaleX -= breathe * 0.010f;
    }
    if (charging) {
      // Winding up: crouch and tremble.
      float progress = state.charge / 255.0f;
      scaleY *= 1.0f - 0.07f * progress;
      scaleX *= 1.0f + 0.05f * progress;
      offsetX += std::sin(view.animTime * 55.0f) * 1.2f * progress;
    }
    if (view.castMs > 0.0f && view.castTotalMs > 0.0f) {
      // Attack: lunge toward the target and snap back.
      float t = 1.0f - view.castMs / view.castTotalMs;
      float punch = std::sin(std::min(1.0f, t * 1.6f) * PI);
      float reach = view.castSlot == 0 ? 9.0f : 13.0f;
      offsetX += view.castDirX * reach * punch;
      offsetY += view.castDirY * reach * punch * 0.6f;
      scaleX *= 1.0f + 0.10f * punch;
      scaleY *= 1.0f - 0.07f * punch;
      rotation += view.castDirX * 0.12f * punch;
    }
    if (stunned) {
      rotation += std::sin(view.animTime * 9.0f) * 0.08f;
    }
  }

  ImU32 tint = IM_COL32(255, 255, 255, 255);
  if (view.hitFlashMs > 0.0f)
    tint = IM_COL32(255, 120, 120, 255);
  if (dead)
    tint = IM_COL32(150, 150, 170, 200);
  if (hidden && !dead)
    tint = withAlpha(tint, 0.4f);

  if (!dead)
    drawShadow(dl, feet, 15.0f);

  static const std::vector<EffectInstance> noEffects;
  const std::vector<EffectInstance> &playerEffects =
      effects && !dead ? effects->getEffects(state.playerId, false) : noEffects;
  effectFx.drawUnder(dl, state.playerId, false, feet, 16.0f, playerEffects);
  tint = multiplyColor(tint, effectFx.bodyTint(playerEffects));

  // Ring under the local player so you never lose yourself in a brawl.
  if (isLocal && !dead) {
    dl->AddEllipse(feet, ImVec2(20.0f, 8.5f), IM_COL32(255, 255, 255, 110),
                   0.0f, 24, 1.5f);
  }

  // Kade holding Refraction Wall is aiming a mirror, not charging: the
  // hologram shows it (drawKadeHologram).
  const bool kadePlacing =
      state.characterId == Arena::CharacterId::Kade && state.chargeSlot == 0;
  // Charge ring
  if (charging && !dead && !kadePlacing) {
    float progress = state.charge / 255.0f;
    dl->PathArcTo(ImVec2(feet.x, feet.y), 26.0f, -PI * 0.5f,
                  -PI * 0.5f + 2.0f * PI * progress, 32);
    dl->PathStroke(progress >= 0.98f ? IM_COL32(255, 255, 255, 255)
                                     : IM_COL32(255, 210, 90, 230),
                   0, 4.0f);
  }

  ImVec2 at(feet.x + offsetX, feet.y + offsetY);
  const CharacterDefinition *definition =
      CharacterRegistry::instance().getCharacter(state.characterId);
  if (charging && !dead && state.characterId == Arena::CharacterId::Kade &&
      !kadePlacing) {
    drawKadeCharge(dl, feet, state.charge / 255.0f, timeSeconds);
  }
  const bool isJeff = state.characterId == Arena::CharacterId::Jeff;
  if (isJeff && !dead)
    drawJeffGauges(dl, state, feet, timeSeconds);
  // Mordryn's demon and Jeff on treads have their own sheets.
  const bool demon =
      state.characterId == Arena::CharacterId::Mordryn && state.kitMode;
  const ActorSheet *actor = nullptr;
  if (definition) {
    if (demon) {
      actor = actorFor("MordrynDemon");
    } else if (isJeff && Arena::JeffMode::treads(state.kitMode)) {
      actor = actorFor("JeffTreads");
    } else {
      actor = actorFor(definition->name);
    }
  }

  // Gravon is the blade. When the host has fallen there is no body to draw:
  // the blade stands in the floor (or rides an ally, drawn with them) and
  // the host's body sinks away where he fell.
  const bool isGravon = state.characterId == Arena::CharacterId::Gravon;
  const uint8_t gravonForm =
      isGravon ? Arena::GravonMode::form(state.kitMode) : 0;
  if (isGravon && !dead && gravonForm != Arena::GravonMode::Host) {
    drawGravonFallen(dl, state);
    if (gravonForm == Arena::GravonMode::Exposed) {
      drawGravonBlade(dl, view, feet, -1);
    }
    return;
  }

  // Nyx is made of nanites: as a swarm she has no body to draw, and as a
  // body she is always fraying into pixels.
  const bool isNyx = state.characterId == Arena::CharacterId::Nyx;
  const uint8_t nyxForm = isNyx ? Arena::NyxMode::self(state.kitMode) : 0;
  float nyxFormSeconds = 0.0f;
  float bodyAlpha = 1.0f;
  if (isNyx) {
    using namespace Arena::NyxMode;
    const NyxView &nv = nyxViews[state.playerId];
    nyxFormSeconds = timeSeconds - nv.formSince;
    bool cloud = nyxForm == Flying || nyxForm == OnEnemy || nyxForm == OnAlly ||
                 nyxForm == Homing;
    if (cloud && !dead) {
      float bias =
          nyxForm == OnAlly ? 0.85f : (nyxForm == OnEnemy ? 0.0f : 0.4f);
      drawNaniteCloud(dl, feet, timeSeconds, 64, 26.0f, 40.0f, bias,
                      state.playerId);
      effectFx.drawOver(dl, state.playerId, false, feet, 64.0f, playerEffects);
      return;
    }
    // The body fades out as she dissolves, and in as she reforms.
    if (nyxForm == Dropping) {
      float u = std::min(1.0f, nyxFormSeconds / 0.29f);
      bodyAlpha = 1.0f - 0.8f * std::max(0.0f, (u - 0.45f) / 0.55f);
    } else if (nyxForm == Reforming) {
      bodyAlpha = 0.25f + 0.75f * std::min(1.0f, nyxFormSeconds / 0.18f);
    }
    tint = withAlpha(tint,
                     bodyAlpha * ((tint >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f);
  }

  if (actor) {
    // Real animation: choose a clip from what the character is doing.
    AnimState &anim = playerAnim[state.playerId];
    anim.direction = directionFrame(faceX, faceY);
    if (view.castCount != anim.castCount) {
      anim.castCount = view.castCount;
      anim.clip = actionClip(definition->name, view.castSlot, view.castCount,
                             view.castAlt, view.castVariant);
      anim.startSeconds = view.actionSeconds;
      anim.from = 0.0f;
      anim.rate = 1.0f;
      const ActorAnim *thrown = actor->find(anim.clip);
      if (state.characterId == Arena::CharacterId::Mina) {
        // Kick: her foot meets the ball when the server sends it off.
        const bool kick = view.castSlot ==
                          static_cast<uint8_t>(Arena::AbilitySlot::Secondary);
        anim.windup = kick ? Config::Mina::KICK_CONTACT_MS / 1000.0f : 0.0f;
        anim.contactAt = Config::Mina::KICK_CLIP_CONTACT_MS / 1000.0f;
        if (anim.clip == "backflip") {
          // Her feet touch down where the flip ends.
          anim.windup = Config::Mina::BIG_FLIP_MS / 1000.0f;
          anim.contactAt = Config::Mina::FLIP_CLIP_LAND_MS / 1000.0f;
        } else if (anim.clip == "bicycle") {
          anim.windup = Config::Mina::BICYCLE_MS / 1000.0f;
          anim.contactAt = Config::Mina::BICYCLE_CLIP_LAND_MS / 1000.0f;
        } else if (anim.clip == "penalty") {
          // The run-up played through the cast; this is the kick itself.
          anim.from = Config::Mina::PENALTY_CLIP_CONTACT_MS / 1000.0f;
          anim.rate = Config::Mina::PENALTY_FOLLOW_SPEED;
        }
        anim.startedAt = timeSeconds;
      }
      if (thrown && state.characterId == Arena::CharacterId::Wade) {
        namespace F = Arena::WadeForm;
        const uint8_t form = view.castVariant;
        const bool fast = (state.kitMode & Arena::Tuning::WADE_FINAL_BIT) != 0;
        // The Final Round: everything he does is twice as fast, but the slip,
        // which lasts as long as it protects him.
        if (fast && form != F::Slip && form != F::FinalRound) {
          anim.rate = Config::Wade::FINAL_ROUND_SPEED;
        }
        if (form == F::Step) {
          WadeView &wv = wadeViews[state.playerId];
          wv.stepX = view.x;
          wv.stepY = view.y;
          if (isLocal)
            localPosition(wv.stepX, wv.stepY);
        }
        anim.windup = 0.0f;
        anim.startedAt = timeSeconds;
        // The whole take plays at its own speed (twice that in the Final
        // Round); the server lands the punch on its contact frame, which
        // is where the effects look for it.
        const PunchFx::Punch *punch = PunchFx::punchOf(anim.clip);
        if (punch && form != F::FinalRound) {
          anim.windup = Arena::wadeContactMs(form, fast) / 1000.0f;
          anim.contactAt = static_cast<float>(punch->contact) / static_cast<float>(thrown->fps);
        }
      }
    }
    const ActorAnim *clip = nullptr;
    float elapsed = 0.0f;
    if (introGetUp >= 0.0f && !dead) {
      // The crash intro: everyone gets up off the ground. Their fall,
      // played backwards.
      clip = actor->find("death");
      if (clip) {
        float length = static_cast<float>(clip->frames) / clip->fps;
        elapsed = (1.0f - introGetUp) * length * 0.999f;
        anim.clip.clear();
      }
    }
    if (!clip && dead) {
      clip = actor->find("death");
      elapsed = view.deadMs / 1000.0f;
    }
    if (!clip && charging && definition->name == "Nolan") {
      clip = actor->find("lotus_charge");
      elapsed = view.animTime;
    }
    if (!clip && charging && kadePlacing) {
      // Crouched, ready to dash and slap the mirror up.
      clip = actor->find("slap");
      elapsed = 0.0f;
    }
    if (!clip && charging && definition->name == "Kade") {
      // The charge-up follows how long the button has been held; at full
      // charge he holds, trembling.
      float progress = state.charge / 255.0f;
      const ActorAnim *up = actor->find("beam_charge");
      if (up && progress < 0.995f) {
        clip = up;
        elapsed = progress * static_cast<float>(up->frames - 1) / up->fps;
      } else {
        clip = actor->find("beam_hold");
        elapsed = view.animTime;
      }
    }
    if (!clip && !dead && state.characterId == Arena::CharacterId::Kade &&
        state.kitMode != Arena::KadeMode::Ready) {
      // Full Release: the beam held, trembling; then spent, heaving.
      clip = actor->find(state.kitMode == Arena::KadeMode::Releasing
                             ? "release_hold"
                             : "spent");
      elapsed = view.animTime;
      anim.clip.clear();
    }
    if (!clip && charging && isJeff) {
      clip = actor->find("harvest_charge");
      elapsed = view.animTime;
    }
    if (!clip && !dead && state.characterId == Arena::CharacterId::Isaac &&
        state.chargeSlot != 255) {
      // Isaac: a heal winding up (ISAAC_KIT.md). The release clip plays
      // when the AbilityCast arrives.
      clip = actor->find(state.chargeSlot == static_cast<uint8_t>(
                                                 Arena::AbilitySlot::Secondary)
                             ? "benediction_cast"
                             : "cast");
      elapsed = view.animTime;
    }
    if (!clip && minaRunUp) {
      // Penalty: the run-up is the cast, so her foot meets the ball as it
      // ends (MINA_KIT.md). The kick plays on when the AbilityCast arrives.
      clip = actor->find("penalty");
      elapsed = Config::Mina::penaltyRun(state.charge / 255.0f) *
                Config::Mina::PENALTY_CLIP_CONTACT_MS / 1000.0f;
      anim.clip.clear();
    }
    if (!clip && !dead && state.characterId == Arena::CharacterId::Zephyr &&
        state.chargeSlot != 255) {
      // Zephyr: holding Vortex, or a cast winding up (ZEPHYR_KIT.md). The
      // release clip plays when the AbilityCast arrives.
      clip = actor->find(charging ? "vortex_hold"
                         : state.chargeSlot == static_cast<uint8_t>(
                                                   Arena::AbilitySlot::Ultimate)
                             ? "hurricane_cast"
                             : "cast");
      elapsed = view.animTime;
    }
    if (!clip && isGravon) {
      // Ravager's Edge held: the coil. Just risen: the rise.
      float sinceRise = timeSeconds - gravonViews[state.playerId].riseAt;
      const ActorAnim *rise = actor->find("rise");
      if (charging) {
        clip = actor->find("ravager_charge");
        elapsed = view.animTime;
        anim.clip.clear();
      } else if (rise &&
                 sinceRise < static_cast<float>(rise->frames) / rise->fps) {
        clip = rise;
        elapsed = sinceRise;
        anim.clip.clear();
      }
    }
    if (!clip && state.characterId == Arena::CharacterId::Wade) {
      // Held states come from his kit bits, not a cast: down on the canvas,
      // on the stool, or holding the guard. Each plays its clip once and
      // holds the last frame until the bit clears.
      using namespace Arena::Tuning;
      uint8_t held = (state.kitMode & WADE_DOWN_BIT)      ? WADE_DOWN_BIT
                     : (state.kitMode & WADE_SITTING_BIT) ? WADE_SITTING_BIT
                     : (state.kitMode & WADE_GUARD_BIT)   ? WADE_GUARD_BIT
                                                          : 0;
      WadeView &wv = wadeViews[state.playerId];
      if (held != wv.held) {
        wv.held = held;
        wv.since = timeSeconds;
      }
      if (held != 0 && !dead) {
        clip = actor->find(held == WADE_DOWN_BIT      ? "knockdown"
                           : held == WADE_SITTING_BIT ? "sit"
                                                      : "guard");
        if (clip) {
          elapsed = timeSeconds - wv.since;
          anim.clip.clear();
        }
      }
    }
    if (!clip && !dead && state.characterId == Arena::CharacterId::Volgore) {
      // Refusing to die: he buckles and tears himself back up. Nothing he
      // was doing cuts it short before he is up; after that, anything does.
      for (const ArenaClient::Fx& f : arena->effects()) {
        if (f.volgore != Arena::VolgoreMoment::RedSave ||
            f.ownerId != state.playerId)
          continue;
        const ActorAnim* save = actor->find("red_save");
        const float age = f.ageMs / 1000.0f;
        if (save && age < static_cast<float>(save->frames) / save->fps &&
            (age * 1000.0f < Config::Volgore::SAVE_BURST_MS ||
             anim.clip.empty())) {
          clip = save;
          elapsed = age;
          anim.clip.clear();
        }
      }
    }
    if (!clip && !dead && state.characterId == Arena::CharacterId::Judas) {
      // How far through the phase he is comes from the server (kitMeter), so
      // the click is seen when the wounds pay out.
      using Arena::Tuning::JudasPhase;
      const float through = state.kitMeter / 200.0f;
      const auto along = [&](const char *name) {
        clip = actor->find(name);
        if (clip)
          elapsed =
              through * 0.999f * static_cast<float>(clip->frames) / clip->fps;
      };
      switch (Arena::Tuning::judasPhase(state.kitMode)) {
      case JudasPhase::Preparing:
        clip = actor->find(moving ? "stalk" : "coil");
        elapsed = view.animTime;
        break;
      case JudasPhase::Sheathing:
        along("sheathe");
        break;
      case JudasPhase::Silence:
        along("silence");
        break;
      case JudasPhase::Unmoved:
        clip = actor->find("unmoved");
        elapsed = view.animTime;
        break;
      case JudasPhase::Idle:
        break;
      }
      // The burst of a release is always seen, even when the next charge or
      // an auto follows at once; the way back up only if nothing does.
      const JudasPhase phase = Arena::Tuning::judasPhase(state.kitMode);
      const float since = timeSeconds - judasViews[state.playerId].drawAt;
      const ActorAnim *draw = actor->find("draw");
      if (draw &&
          (phase == JudasPhase::Idle || phase == JudasPhase::Preparing) &&
          since < (clip || !anim.clip.empty()
                       ? JUDAS_BURST_SECONDS
                       : static_cast<float>(draw->frames) / draw->fps)) {
        clip = draw;
        elapsed = since;
      }
    }
    const bool gravonDrawn =
        isGravon && (state.kitMode & Arena::GravonMode::DrawnBit) != 0;
    if (!clip && isNyx) {
      if (nyxForm == Arena::NyxMode::Dropping) {
        clip = actor->find("drop");
      } else if (nyxForm == Arena::NyxMode::Reforming) {
        clip = actor->find("lift");
      } else if (charging) {
        clip = actor->find("plague_charge");
      }
      elapsed = charging && !clip
                    ? elapsed
                    : (nyxForm == Arena::NyxMode::Body ? view.animTime
                                                       : nyxFormSeconds);
      if (clip && nyxForm != Arena::NyxMode::Body)
        anim.clip.clear();
    }
    if (!clip && !anim.clip.empty()) {
      const ActorAnim *action = actor->find(anim.clip);
      float t =
          anim.from + (view.actionSeconds - anim.startSeconds) * anim.rate;
      if (action && anim.windup > 0.0f) {
        // The wind-up plays in its own time (a sped-up Cross), the
        // follow-through at the take's speed.
        const float sinceStart = view.actionSeconds - anim.startSeconds;
        t = sinceStart < anim.windup
                ? anim.from + sinceStart * anim.contactAt / anim.windup
                : anim.from + anim.contactAt +
                      (sinceStart - anim.windup) * anim.rate;
        // The blow and the end of the wind-up travel separately: if the hit
        // is here, his fist is too.
        const float age = view.actionSeconds - anim.startSeconds;
        if (view.hitStopMs > 0.0f && age < anim.windup - 0.001f &&
            age > anim.windup * 0.6f) {
          anim.startSeconds = view.actionSeconds - anim.windup;
          anim.startedAt = timeSeconds - anim.windup;
          t = anim.from + anim.contactAt;
        }
        // While a Liver Shot loads, his fist is a frame back from the body, so
        // he drives it in again when it goes.
        constexpr float LOAD_FROM = 0.09f; // seconds after the thud
        const float held = timeSeconds - anim.startedAt - view.actionSeconds +
                           anim.startSeconds;
        if (view.castVariant == Arena::WadeForm::LiverShot &&
            view.hitStopMs > 0.0f && held > LOAD_FROM &&
            view.hitStopMs + held * 1000.0f >
                Arena::Tuning::HITSTOP_MAX_MS + 1.0f) {
          t = (PunchFx::punchOf(anim.clip)->contact - 0.5f) / action->fps;
        }
      }
      // Wade: once the blow has landed, moving cancels the rest of the take
      // straight into the run, as a new punch would (the server already holds
      // him still until the hit). His auto lands at once, so it always can.
      const bool wadeMovedOff =
          moving && state.characterId == Arena::CharacterId::Wade &&
          (view.actionSeconds - anim.startSeconds >= anim.windup ||
           view.castVariant == Arena::WadeForm::Paw);
      const bool minaMovedOff =
          moving && state.characterId == Arena::CharacterId::Mina &&
          (anim.clip == "penalty" || anim.clip == "bicycle" ||
           anim.clip == "backflip") &&
          view.actionSeconds - anim.startSeconds >=
              anim.windup + Config::Mina::LANDED_CANCEL_MS / 1000.0f;
      if (action && !wadeMovedOff && !minaMovedOff &&
          t < static_cast<float>(action->frames) / action->fps) {
        clip = action;
        elapsed = t;
      } else {
        anim.clip.clear();
      }
    }
    if (!clip && isGravon && !gravonDrawn) {
      // Not attacking for a while: he puts it away (an attack cuts it off).
      float since = timeSeconds - gravonViews[state.playerId].sheatheAt;
      const ActorAnim *sheathe = actor->find("sheathe");
      if (sheathe &&
          since < static_cast<float>(sheathe->frames) / sheathe->fps) {
        clip = sheathe;
        elapsed = since;
      }
    }
    if (!clip && view.hitMs < 220.0f) {
      clip = actor->find(gravonDrawn ? "hit_drawn" : "hit");
      elapsed = view.hitMs / 1000.0f;
    }
    if (!clip && gravonDrawn) {
      // The blade out: braced over it standing, dragging it on the move.
      clip = actor->find(moving ? "drag_run" : "guard");
      elapsed = view.animTime;
    }
    if (!clip) {
      // Characters that carry things (Presidente) have holding variants.
      bool holding = state.resource >= 200 && actor->find("hold_idle");
      clip = actor->find(holding ? (moving ? "hold_run" : "hold_idle")
                                 : (moving ? "run" : "idle"));
      elapsed = view.animTime;
      // Wade's boxer's bounce, slowed to a settled rhythm (Noah: too quick).
      if (!moving && state.characterId == Arena::CharacterId::Wade)
        elapsed *= Config::Wade::IDLE_SPEED;
    }
    if (clip) {
      // A crewmate under the cursor gets a cool rim light (LMB selects).
      // A crewmate: green glow under the cursor, white rim when selected.
      const ClientPrediction::Selection &selected = prediction->selected();
      const ImU32 allyLight =
          !isLocal && !dead && prediction->hoveredAlly() == state.playerId
              ? IM_COL32(110, 255, 170, 110)
              : 0;
      const ImU32 allyRim = !isLocal && !dead && !selected.isEnemy &&
                                    selected.id == state.playerId
                                ? SELECTED_RIM
                                : 0;
      HeroFx::PunchPose punch;
      const bool punching =
          !hidden &&
          punchPose(view, *actor, *clip, anim.direction, elapsed, feet, punch);
      if (punching) {
        WadeView &wv = wadeViews[state.playerId];
        if (!wv.thrown[0].any || wv.thrown[0].cast != view.castCount) {
          wv.thrown[1] = wv.thrown[0];
        }
        wv.thrown[0] = {punch, view.actionSeconds - punch.sinceContact,
                        view.castCount, true};
        punchPoses[state.playerId] = punch;
        HeroFx::punchFloor(*spells, punch);
        HeroFx::punchSweep(*spells, punch, false);
        HeroFx::punchTrail(*spells, punch, false);
        HeroFx::liverGather(*spells, punch);
        flushSpells(dl);
      }
      const bool wade =
          state.characterId == Arena::CharacterId::Wade && !dead && !hidden;
      if (wade) {
        drawWadeStates(dl, view, *actor, *clip, elapsed, feet, false);
        drawWadeGhosts(dl, view, *actor, *clip, elapsed, feet);
      }
      if (state.characterId == Arena::CharacterId::Volgore && !dead &&
          !hidden) {
        // His ultimate, while it lasts: pressed, or holding death off.
        const bool pressed =
            (state.kitMode & Arena::Tuning::VOLGORE_INTO_RED_BIT) != 0;
        if (pressed || state.kitY > 0.0f) {
          spells->setAlphaScale(fxAlpha(state.playerId));
          HeroFx::volgoreAura(*spells, feet.x, feet.y, timeSeconds,
                              pressed ? 0.8f : 1.0f);
          flushSpells(dl);
          spells->setAlphaScale(1.0f);
        }
      }
      // A live model faces exactly where the hero looks, not the nearest
      // of 8 sheet directions.
      drawActorFrame(dl, *actor, *clip, anim.direction, elapsed, feet, 1.0f,
                     tint, true, -1, 0.0f, !dead && !hidden, allyLight, allyRim,
                     std::atan2(faceX, faceY) * 57.2957795f);
      drawWornRelic(dl, state.playerId, *actor, *clip, anim.direction, elapsed,
                    feet, tint, allyLight);
      if (punching) {
        HeroFx::punchTrail(*spells, punch, true);
        flushSpells(dl);
      }
      if (wade)
        drawWadeStates(dl, view, *actor, *clip, elapsed, feet, true);
      // Carriers (Presidente) publish where their hands are this frame.
      if (!clip->sockets.empty() && state.resource >= 200 && !dead) {
        int frame = actorFrameIndex(*clip, elapsed, true, -1);
        size_t index =
            static_cast<size_t>(anim.direction * clip->frames + frame);
        if (index < clip->sockets.size()) {
          const ActorSocket &socket = clip->sockets[index];
          CarryPoint &point = carryPoints[state.playerId];
          point.worldX = worldX;
          point.worldY = worldY;
          point.screenX = feet.x + socket.x * actor->scale;
          point.screenY = feet.y + socket.y * actor->scale;
          point.rollDeg = socket.rollDeg;
          point.front = socket.front;
          point.faceLeft = anim.direction >= 5;
          point.seenAt = timeSeconds;
        }
      }
    }
  } else if (sprite && sprite->texture) {
    int frame = 0;
    bool flip = false;
    if (sprite->directions == 8) {
      frame = directionFrame(faceX, faceY);
    } else {
      // Placeholder art has a single pose: mirror it for left / right.
      flip = faceX < 0.0f;
    }
    if (!dead && !hidden) {
      drawCastShadow(dl, sprite->texture, frame * sprite->cellW, 0,
                     sprite->cellW, sprite->cellH, at, 0.0f, scaleX, scaleY,
                     flip);
    }
    drawSprite(dl, sprite->texture, frame * sprite->cellW, 0, sprite->cellW,
               sprite->cellH, at, scaleX, scaleY, rotation, flip, tint);
  } else {
    // No sprite at all: a labelled capsule so the game stays playable.
    dl->AddRectFilled(ImVec2(at.x - 12, at.y - 56), ImVec2(at.x + 12, at.y),
                      IM_COL32(state.r, state.g, state.b, 255), 10.0f);
  }

  if (state.characterId == Arena::CharacterId::Kade && !dead &&
      state.kitMode == Arena::KadeMode::Spent) {
    drawKadeSmoke(dl, feet, timeSeconds, state.playerId);
  }

  if (isNyx && !dead) {
    float fray = nyxForm == Arena::NyxMode::Dropping
                     ? 1.0f + 2.5f * std::min(1.0f, nyxFormSeconds / 0.29f)
                 : nyxForm == Arena::NyxMode::Reforming ? 2.0f
                                                        : 1.0f;
    drawNaniteDissolve(dl, feet, timeSeconds + state.playerId * 3.7f, fray,
                       hidden ? 0.4f : 1.0f);
  }

  if (isGravon && !dead && moving &&
      (state.kitMode & Arena::GravonMode::DrawnBit)) {
    // The point scraping along the floor behind him: grit and sparks.
    float inv = 1.0f / std::max(speed, 1.0f);
    ImVec2 back =
        toScreen(worldX - vx * inv * 70.0f, worldY - vy * inv * 70.0f);
    ImVec2 tip(back.x, back.y);
    for (int i = 0; i < 9; i++) {
      float h0 = nanoHash(state.playerId * 31u + i * 5u);
      float h1 = nanoHash(state.playerId * 31u + i * 5u + 1u);
      float u = fract(timeSeconds * (1.6f + h0) + h1);
      float sx = tip.x + (h0 - 0.5f) * 10.0f - vx * inv * 18.0f * u;
      float sy = tip.y - 3.0f - 10.0f * u * (1.0f - u) * 4.0f * h1;
      if (i < 4) {
        dl->AddCircleFilled(
            ImVec2(sx, sy), 1.4f,
            IM_COL32(255, 210, 170, static_cast<int>(230 * (1.0f - u))), 6);
      } else {
        dl->AddCircleFilled(
            ImVec2(sx, sy + 2.0f), 2.5f + 5.0f * u,
            IM_COL32(120, 110, 120, static_cast<int>(70 * (1.0f - u))), 10);
      }
    }
  }
  if (isGravon && !dead && (state.kitMode & Arena::GravonMode::FuryBit)) {
    drawFuryOoze(dl, feet, timeSeconds, state.playerId * 131u,
                 hidden ? 0.4f : 1.0f);
  }
  if (isGravon && charging && (state.kitMode & Arena::GravonMode::ChargedBit)) {
    // Full charge: the blade's will flares (the strike will crit).
    float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 18.0f);
    dl->AddCircleFilled(ImVec2(feet.x, feet.y - 40.0f), 30.0f + 6.0f * pulse,
                        themeColor(VfxTheme::Blood, 0.16f + 0.10f * pulse), 24);
    const int from = dl->VtxBuffer.Size;
    dl->AddCircle(feet, 34.0f + 4.0f * pulse, themeHot(VfxTheme::Blood, 0.9f),
                  32, 3.0f);
    layOnGround(dl, from, feet.y);
  }

  effectFx.drawOver(dl, state.playerId, false, feet, 64.0f, playerEffects);

  // Shield bubble
  if (view.shieldBubbleMs > 0.0f && !dead) {
    VfxTheme theme = view.shieldTheme ? static_cast<VfxTheme>(view.shieldTheme)
                                      : VfxTheme::Wind;
    float pulse = 0.5f + 0.5f * std::sin(view.animTime * 6.0f);
    ImVec2 centre(feet.x, feet.y - 36.0f);
    dl->AddCircleFilled(centre, 44.0f,
                        themeColor(theme, 0.10f + 0.05f * pulse));
    dl->AddCircle(centre, 44.0f, themeHot(theme, 0.75f), 40, 2.5f);
  }
}

void ArenaView::updateNyxView(const PlayerState &state) {
  NyxView &nv = nyxViews[state.playerId];
  uint8_t form = Arena::NyxMode::self(state.kitMode);
  float dt = nv.seen ? std::max(0.0f, timeSeconds - nv.lastSeconds) : 0.0f;
  nv.lastSeconds = timeSeconds;
  if (!nv.seen || form != nv.form) {
    if (form == Arena::NyxMode::Dropping) {
      // The CRT is set down facing the way she faced.
      auto it = playerAnim.find(state.playerId);
      nv.crtDirection = it == playerAnim.end() ? 0 : it->second.direction;
    }
    nv.form = form;
    nv.formSince = timeSeconds;
  }
  // State updates come in steps; ease toward them, but jump a long way.
  float dx = state.kitX - nv.swarmX, dy = state.kitY - nv.swarmY;
  if (!nv.seen || dx * dx + dy * dy > 500.0f * 500.0f) {
    nv.swarmX = state.kitX;
    nv.swarmY = state.kitY;
  } else {
    float k = std::min(1.0f, dt * 16.0f);
    nv.swarmX += dx * k;
    nv.swarmY += dy * k;
  }
  nv.seen = true;
}

void ArenaView::drawNyxSwarm(ImDrawList *dl, const PlayerState &state) {
  using namespace Arena::NyxMode;
  const NyxView &nv = nyxViews[state.playerId];
  ImVec2 at = toScreen(nv.swarmX, nv.swarmY);
  if (!inView(at, 80, 120, 80, 80))
    return;
  uint8_t mode = swarm(state.kitMode);
  bool riding = mode == SwarmOnEnemy || mode == SwarmOnAlly;
  float bias =
      mode == SwarmOnAlly ? 0.85f : (mode == SwarmOnEnemy ? 0.0f : 0.4f);
  drawNaniteCloud(dl, at, timeSeconds, riding ? 40 : 30, riding ? 24.0f : 18.0f,
                  riding ? 34.0f : 20.0f, bias, state.playerId + 7u);
  // A thread of pixels back to Nyx, so you can always tell whose it is.
  ImVec2 home = toScreen(state.x, state.y - 50.0f);
  ImVec2 to(at.x, at.y - (riding ? 34.0f : 20.0f));
  for (int i = 0; i < 6; i++) {
    float u = fract(timeSeconds * 0.8f + i / 6.0f);
    naniteSquare(dl, home.x + (to.x - home.x) * u, home.y + (to.y - home.y) * u,
                 2.0f,
                 naniteColour(nanoHash(i + 300u), bias, 0.55f * (1.0f - u)));
  }
}

void ArenaView::drawNyxCrt(ImDrawList *dl, const PlayerState &state) {
  ImVec2 feet = toScreen(state.propX, state.propY);
  if (!inView(feet, 80, 120, 80, 40))
    return;
  const NyxView &nv = nyxViews[state.playerId];
  const ActorSheet *sheet = actorFor("NyxCRT");
  const ActorAnim *still = sheet ? sheet->find("idle") : nullptr;
  if (!sheet || !still) {
    // Unbaked: a plain box so the spot still reads.
    dl->AddRectFilled(ImVec2(feet.x - 12, feet.y - 22),
                      ImVec2(feet.x + 12, feet.y), IM_COL32(205, 198, 176, 255),
                      2.0f);
    dl->AddRectFilled(ImVec2(feet.x - 8, feet.y - 18),
                      ImVec2(feet.x + 6, feet.y - 6),
                      IM_COL32(80, 210, 245, 255));
    return;
  }
  drawShadow(dl, feet, 13.0f);
  drawActorFrame(dl, *sheet, *still, nv.crtDirection, 0.0f, feet, 1.0f,
                 IM_COL32(255, 255, 255, 255), true, -1, 0.0f, true);
  // The screen glows: a soft cyan pool, flickering like an old tube.
  float flicker = 0.85f + 0.15f * std::sin(timeSeconds * 31.0f) *
                              std::sin(timeSeconds * 7.0f);
  dl->AddCircleFilled(ImVec2(feet.x, feet.y - 14.0f), 22.0f,
                      themeColor(VfxTheme::Wind, 0.12f * flicker), 20);
}

namespace {
// A short arrow on the floor out of a mirror's glass: where whatever strikes
// it will go.
void drawMirrorFacing(ImDrawList *dl, ImVec2 feet, float dirX, float dirY,
                      float alpha) {
  if (std::abs(dirX) + std::abs(dirY) < 0.01f)
    return;
  ImVec2 a(feet.x + dirX * 16.0f, feet.y + dirY * 16.0f);
  ImVec2 b(feet.x + dirX * 40.0f, feet.y + dirY * 40.0f);
  ImU32 c = themeHot(VfxTheme::Optic, alpha);
  dl->AddLine(a, b, c, 2.0f);
  float nx = -dirY, ny = dirX;
  ImVec2 head[3] = {ImVec2(b.x + dirX * 8.0f, b.y + dirY * 8.0f),
                    ImVec2(b.x + nx * 5.0f, b.y + ny * 5.0f),
                    ImVec2(b.x - nx * 5.0f, b.y - ny * 5.0f)};
  dl->AddConvexPolyFilled(head, 3, c);
}

// A Kade mirror's partners: the mirrors of the same owner, oldest first.
std::vector<const ArenaClient::Zone *>
kadeMirrorsOf(const std::vector<ArenaClient::Zone> &zones, uint32_t ownerId) {
  std::vector<const ArenaClient::Zone *> out;
  for (const ArenaClient::Zone &zone : zones) {
    if (zone.variant == Arena::KadeMode::MirrorZone &&
        zone.ownerId == ownerId) {
      out.push_back(&zone);
    }
  }
  std::sort(out.begin(), out.end(),
            [](const ArenaClient::Zone *a, const ArenaClient::Zone *b) {
              return a->id < b->id;
            });
  return out;
}
} // namespace

bool ArenaView::isKadeMirrorAt(float x, float y) const {
  for (const ArenaClient::Zone &zone : arena->zones()) {
    if (zone.variant != Arena::KadeMode::MirrorZone)
      continue;
    if (std::abs(zone.x - x) < 2.0f && std::abs(zone.y - y) < 2.0f)
      return true;
  }
  return false;
}

void ArenaView::drawKadeMirror(ImDrawList *dl, const ArenaClient::Zone &zone) {
  ImVec2 feet = toScreen(zone.x, zone.y);
  if (!inView(feet, 80, 120, 80, 40))
    return;
  // The glass faces the way Kade turned it: what strikes it leaves that way.
  int direction = std::abs(zone.dirX) + std::abs(zone.dirY) > 0.01f
                      ? directionFrame(zone.dirX, zone.dirY)
                      : 0;
  // At the limit, the mirror that goes next flickers while he aims another.
  float going = 1.0f;
  auto owner = arena->players().find(zone.ownerId);
  if (owner != arena->players().end() && owner->second.state.chargeSlot == 0) {
    auto chain = kadeMirrorsOf(arena->zones(), zone.ownerId);
    if (static_cast<int>(chain.size()) >= Arena::KadeMode::MAX_MIRRORS &&
        chain.front()->id == zone.id) {
      going = 0.45f + 0.35f * std::sin(timeSeconds * 14.0f);
    }
  }
  const ActorSheet *sheet = actorFor("KadeMirror");
  const ActorAnim *deploy = sheet ? sheet->find("deploy") : nullptr;
  const ActorAnim *still = sheet ? sheet->find("idle") : nullptr;
  float age = zone.ageMs / 1000.0f;
  float fadeIn = std::min(1.0f, zone.ageMs / 120.0f);
  if (!sheet || !still) {
    // Unbaked: a tall pane so the spot still reads.
    dl->AddRectFilled(ImVec2(feet.x - 10, feet.y - 74),
                      ImVec2(feet.x + 10, feet.y),
                      themeColor(VfxTheme::Optic, 0.55f * fadeIn), 3.0f);
    dl->AddRect(ImVec2(feet.x - 10, feet.y - 74), ImVec2(feet.x + 10, feet.y),
                IM_COL32(220, 214, 200, static_cast<int>(255 * fadeIn)), 3.0f,
                0, 2.0f);
    return;
  }
  drawShadow(dl, feet, 14.0f);
  bool dropping =
      deploy && age < static_cast<float>(deploy->frames) / deploy->fps;
  drawActorFrame(dl, *sheet, dropping ? *deploy : *still, direction,
                 dropping ? age : 0.0f, feet, 1.0f,
                 withAlpha(IM_COL32(255, 255, 255, 255), fadeIn * going), true,
                 -1, 0.0f, true);
  drawMirrorFacing(dl, feet, zone.dirX, zone.dirY, 0.35f * fadeIn);
  // The glass holds a little light, breathing.
  float glow = 0.75f + 0.25f * std::sin(timeSeconds * 2.4f + zone.id * 1.3f);
  dl->AddCircleFilled(ImVec2(feet.x, feet.y - KADE_MIRROR_BEAM_LIFT), 16.0f,
                      themeColor(VfxTheme::Optic, 0.10f * glow * fadeIn), 16);
}

void ArenaView::drawKadeHolograms(ImDrawList *dl) {
  uint32_t me = localId();
  for (const auto &[id, view] : arena->players()) {
    const PlayerState &state = view.state;
    if (state.characterId != Arena::CharacterId::Kade)
      continue;
    if (state.chargeSlot != 0 || state.health <= 0.0f)
      continue;
    float kx = view.x, ky = view.y, ax = state.aimX, ay = state.aimY;
    if (id == me) {
      // The local cursor and body, without the round trip.
      const Player &local = prediction->getLocalPlayer();
      kx = local.x;
      ky = local.y;
      ax = prediction->getAimX();
      ay = prediction->getAimY();
    }
    float fx, fy;
    Arena::KadeMode::mirrorFacing(state.kitX, state.kitY, ax, ay, kx, ky, fx,
                                  fy);
    ImVec2 feet = toScreen(state.kitX, state.kitY);
    float pulse = 0.8f + 0.2f * std::sin(timeSeconds * 6.0f);
    // The barrier it will join: a faint line to his newest mirror.
    auto chain = kadeMirrorsOf(arena->zones(), id);
    if (!chain.empty()) {
      size_t newest = chain.size() - 1;
      ImVec2 to = toScreen(chain[newest]->x, chain[newest]->y);
      ImVec2 from(feet.x, feet.y - KADE_MIRROR_BEAM_LIFT);
      to.y -= KADE_MIRROR_BEAM_LIFT;
      const int dashes = 14;
      for (int i = 0; i < dashes; i += 2) {
        float u0 = static_cast<float>(i) / dashes, u1 = (i + 1.0f) / dashes;
        dl->AddLine(ImVec2(from.x + (to.x - from.x) * u0,
                           from.y + (to.y - from.y) * u0),
                    ImVec2(from.x + (to.x - from.x) * u1,
                           from.y + (to.y - from.y) * u1),
                    themeColor(VfxTheme::Optic, 0.45f * pulse), 2.0f);
      }
    }
    // Its footprint and the way out of the glass.
    dl->AddEllipse(feet, ImVec2(26.0f, 11.0f),
                   themeColor(VfxTheme::Optic, 0.6f * pulse), 0.0f, 24, 1.5f);
    drawMirrorFacing(dl, feet, fx, fy, 0.9f * pulse);
    const ActorSheet *sheet = actorFor("KadeMirror");
    const ActorAnim *still = sheet ? sheet->find("idle") : nullptr;
    if (sheet && still) {
      // The mirror itself, as blue light.
      drawActorFrame(dl, *sheet, *still, directionFrame(fx, fy), 0.0f, feet,
                     1.0f,
                     IM_COL32(110, 170, 255, static_cast<int>(120 * pulse)),
                     true, -1, 0.0f, false);
      // Scan lines across it, rising.
      for (int i = 0; i < 4; i++) {
        float u = fract(timeSeconds * 0.8f + i * 0.25f);
        float y = feet.y - 4.0f - 66.0f * u;
        dl->AddLine(ImVec2(feet.x - 14.0f, y), ImVec2(feet.x + 14.0f, y),
                    themeHot(VfxTheme::Optic, 0.35f * (1.0f - u)), 1.0f);
      }
    } else {
      dl->AddRectFilled(ImVec2(feet.x - 10, feet.y - 74),
                        ImVec2(feet.x + 10, feet.y),
                        themeColor(VfxTheme::Optic, 0.30f * pulse), 3.0f);
    }
  }
}

void ArenaView::drawKadeBarriers(ImDrawList *dl) {
  // One chain per Kade whose body is up: a down Kade's barrier is off.
  for (const auto &[id, view] : arena->players()) {
    if (view.state.characterId != Arena::CharacterId::Kade)
      continue;
    if (view.state.health <= 0.0f)
      continue;
    auto chain = kadeMirrorsOf(arena->zones(), id);
    for (size_t i = 0; i + 1 < chain.size(); i++) {
      const ArenaClient::Zone &a = *chain[i];
      const ArenaClient::Zone &b = *chain[i + 1];
      // It joins once the newer mirror has landed.
      float on = std::min(1.0f, std::max(0.0f, (b.ageMs - 150.0f) / 200.0f));
      if (on <= 0.0f)
        continue;
      float shimmer = 0.75f + 0.25f * std::sin(timeSeconds * 9.0f + a.id);
      drawOpticBeam(
          dl, [&](float x, float y) { return toScreen(x, y); }, a.x, a.y, b.x,
          b.y, 9.0f, timeSeconds * 0.35f + 1.0f, 0.55f * on * shimmer,
          KADE_MIRROR_BEAM_LIFT, KADE_MIRROR_BEAM_LIFT);
    }
  }
}

// Training dummies (--training): a PLACEHOLDER drawn in code, a post with a
// canvas sack and a painted target, until real art exists (ART_DIRECTION.md
// wants bodies from concept art; logged as a conflict, 2026-12-01). It
// sways when hit and flashes white; the tank dummy is iron-grey with a red
// band, and glows red through a Crushing Blow's wind-up.
void ArenaView::drawTrainingDummy(ImDrawList *dl,
                                  const ArenaClient::EnemyView &view,
                                  ImVec2 feet, ImU32 hoverLight,
                                  ImU32 targetRim) {
  const bool tank = view.state.dummy == 2;
  const ImU32 ink = IM_COL32(8, 8, 12, 240);
  // Sway: a hit knocks it back and it rocks to rest.
  float sway = 0.0f;
  if (view.hitMs < 450.0f) {
    float k = 1.0f - view.hitMs / 450.0f;
    sway = std::sin(view.hitMs * 0.035f) * 7.0f * k;
  }
  float flash = std::clamp(view.hitFlashMs / 120.0f, 0.0f, 1.0f);
  const bool inkFrame = ImpactFrame::active(); // the impact frame: ink
  auto lit = [&](int r, int g, int b) {
    if (inkFrame)
      return IM_COL32(2, 2, 2, 255);
    return IM_COL32(static_cast<int>(r + (255 - r) * flash),
                    static_cast<int>(g + (255 - g) * flash),
                    static_cast<int>(b + (255 - b) * flash), 255);
  };
  const bool heavy = tank && (view.state.flags & EnemyFlags::HeavyBlow) != 0;
  // Ground shadow.
  dl->AddEllipseFilled(ImVec2(feet.x, feet.y + 2.0f), ImVec2(24.0f, 9.0f),
                       IM_COL32(0, 0, 0, 110));
  // Knocked up: it leaves its shadow behind.
  if (view.air > 0.0f)
    feet.y -= 70.0f * view.air * (2.0f - view.air);
  if (heavy) {
    float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 14.0f);
    dl->AddEllipse(ImVec2(feet.x, feet.y), ImVec2(70.0f, 30.0f),
                   IM_COL32(255, 60, 40, static_cast<int>(120 + 120 * pulse)),
                   0, 0, 3.0f);
  }
  // Base and post (the post leans with the sway).
  dl->AddRectFilled(ImVec2(feet.x - 14.0f, feet.y - 6.0f),
                    ImVec2(feet.x + 14.0f, feet.y + 2.0f), lit(70, 60, 52),
                    2.0f);
  dl->AddRect(ImVec2(feet.x - 14.0f, feet.y - 6.0f),
              ImVec2(feet.x + 14.0f, feet.y + 2.0f), ink, 2.0f, 0, 2.0f);
  ImVec2 top(feet.x + sway, feet.y - 104.0f);
  dl->AddLine(feet, top, ink, 9.0f);
  dl->AddLine(feet, top, lit(122, 94, 64), 5.0f);
  // Arms: a crossbar.
  ImVec2 armL(top.x - 30.0f, feet.y - 74.0f),
      armR(top.x + 30.0f, feet.y - 74.0f);
  dl->AddLine(armL, armR, ink, 9.0f);
  dl->AddLine(armL, armR, lit(122, 94, 64), 5.0f);
  // Body: a sack, straw canvas or iron.
  ImVec2 body(feet.x + sway * 0.8f, feet.y - 62.0f);
  ImU32 skin = tank ? lit(80, 84, 94) : lit(118, 104, 80);
  if (heavy)
    skin = lit(170, 70, 60);
  if (hoverLight) {
    dl->AddEllipseFilled(body, ImVec2(29.0f, 35.0f), hoverLight);
  }
  dl->AddEllipseFilled(body, ImVec2(22.0f, 28.0f), skin);
  dl->AddEllipse(body, ImVec2(22.0f, 28.0f), ink, 0, 0, 2.5f);
  if (tank) {
    dl->AddRectFilled(ImVec2(body.x - 21.0f, body.y - 4.0f),
                      ImVec2(body.x + 21.0f, body.y + 5.0f), lit(170, 40, 36));
    dl->AddRect(ImVec2(body.x - 21.0f, body.y - 4.0f),
                ImVec2(body.x + 21.0f, body.y + 5.0f), ink, 0.0f, 0, 1.5f);
  } else {
    // The painted target.
    dl->AddCircleFilled(body, 13.0f, lit(140, 40, 36));
    dl->AddCircleFilled(body, 9.0f, lit(150, 140, 120));
    dl->AddCircleFilled(body, 5.0f, lit(140, 40, 36));
  }
  // Head.
  ImVec2 head(top.x, top.y + 4.0f);
  dl->AddCircleFilled(head, 12.0f, skin);
  dl->AddCircle(head, 12.0f, ink, 0, 2.5f);
  if (targetRim) {
    dl->AddEllipse(body, ImVec2(26.0f, 32.0f), targetRim, 0, 0, 2.5f);
    dl->AddCircle(head, 15.0f, targetRim, 0, 2.0f);
  }
  if (heavy) {
    text(dl, ImVec2(feet.x, feet.y - 140.0f), IM_COL32(255, 90, 70, 255), 16.0f,
         "CRUSH!");
  }
}

void ArenaView::drawEnemy(ImDrawList *dl, const ArenaClient::EnemyView &view) {
  BodyLift lift(LookStudy::value().enemy);
  Arena::EnemyKind kind = static_cast<Arena::EnemyKind>(view.state.type);
  if (static_cast<int>(kind) >= static_cast<int>(Arena::EnemyKind::Count)) {
    return;
  }
  const Arena::EnemyKindDef &def = Arena::enemyDef(kind);
  const EnemySprite *sprite = enemySprite(kind);
  ImVec2 feet = toScreen(view.x, view.y);
  if (!inView(feet, 260, 120, 260, 360))
    return;

  bool elite = (view.state.flags & EnemyFlags::Elite) != 0;
  bool stunned = (view.state.flags & EnemyFlags::Stunned) != 0;
  // Under the cursor: a warm rim light, so you see what a click would pick
  // (ClientPrediction::hoveredFoe). It breathes a little to read as live.
  // Two separate signals, which can show together: under the cursor the
  // whole body glows red ("a click attacks this one"); the selected target
  // has a white rim around its silhouette.
  const ClientPrediction::Selection &selected = prediction->selected();
  ImU32 hoverLight = 0;
  if (!view.dying && prediction->hoveredFoe() == view.state.id) {
    hoverLight = IM_COL32(
        255, 96, 70, static_cast<int>(120 + 40 * std::sin(timeSeconds * 7.0f)));
  }
  const ImU32 targetRim =
      !view.dying && selected.isEnemy && selected.id == view.state.id
          ? SELECTED_RIM
          : 0;
  if (view.state.dummy != 0) {
    drawTrainingDummy(dl, view, feet, hoverLight, targetRim);
    return;
  }
  // An egg (INSTANCE_0.md: the plan's pale ovals). It is not a fight yet,
  // so it is drawn as an egg, not as the Hatchling inside it: a pale shell
  // with a slow green pulse where the brood stirs.
  if ((view.state.flags3 & EnemyFlags3::Egg) != 0 && !view.dying) {
    const float z = camera->zoom;
    const float pulse =
        0.5f + 0.5f * std::sin(timeSeconds * 2.2f + view.state.id * 1.7f);
    drawShadow(dl, feet, 26.0f * z);
    const ImVec2 c(feet.x, feet.y - 26.0f * z);
    const ImVec2 r(19.0f * z, 26.0f * z);
    // Leathery and dull (the world is dark; only the stirring glows).
    dl->AddEllipseFilled(c, r, IM_COL32(150, 138, 108, 255));
    dl->AddEllipseFilled(ImVec2(c.x + 4.0f * z, c.y + 6.0f * z),
                         ImVec2(14.0f * z, 18.0f * z),
                         IM_COL32(112, 102, 80, 255));
    dl->AddEllipseFilled(
        ImVec2(c.x, c.y + 4.0f * z), ImVec2(9.0f * z, 13.0f * z),
        IM_COL32(110, 210, 60, static_cast<int>(110 + 110 * pulse)));
    dl->AddEllipse(c, r, IM_COL32(20, 16, 14, 255), 0.0f, 0, 3.0f);
    if (hoverLight != 0)
      dl->AddEllipse(c, r, hoverLight, 0.0f, 0, 3.0f);
    return;
  }
  bool confused = (view.state.flags & EnemyFlags::Confused) != 0;
  bool boss = kind == Arena::EnemyKind::Boss;
  // The Juggernaut's armour is open while it is staggered: drawn breached,
  // its chest slab gone (issue #111).
  bool juggernaut = kind == Arena::EnemyKind::VenoxaridJuggernaut;
  bool breached =
      juggernaut && !view.dying &&
      ((view.state.flags & (EnemyFlags::Stunned | EnemyFlags::Grappled |
                            EnemyFlags::Airborne)) != 0 ||
       (view.state.flags2 & EnemyFlags2::JuggernautBreached) != 0);
  bool regenerating = juggernaut && !view.dying &&
                      (view.state.flags & EnemyFlags::Regenerating) != 0;
  // The Behemoth (issue #109): standing still on its march means something
  // is holding it (or it is at the hull), so it digs in; held long enough it
  // is winded (Braced) and open to damage.
  bool behemoth = kind == Arena::EnemyKind::VenoxaridBehemoth;
  bool braced =
      behemoth && !view.dying && (view.state.flags & EnemyFlags::Braced) != 0;
  // The Channeler (issue #110): its rally cast, the stagger when it is
  // interrupted, and the rally going off.
  bool channeler = kind == Arena::EnemyKind::VenoxaridChanneler && !view.dying;
  bool channeling =
      channeler && (view.state.flags2 & EnemyFlags2::Channeling) != 0;
  bool interrupted =
      channeler && (view.state.flags2 & EnemyFlags2::Interrupted) != 0;
  bool rallying = channeler && (view.state.flags2 & EnemyFlags2::Rallying) != 0;
  // The Warden and its prisoners (issue #108).
  bool prisoner =
      kind == Arena::EnemyKind::VenoxaridPrisoner && view.state.mob == 0;
  bool prisonerFreed =
      prisoner && (view.state.flags2 & EnemyFlags2::PrisonerFreed) != 0;
  bool wardenExposed = kind == Arena::EnemyKind::VenoxaridWarden &&
                       !view.dying &&
                       (view.state.flags2 & EnemyFlags2::WardenExposed) != 0;
  if (prisoner && !prisonerFreed && view.state.targetId != 0) {
    // The chain: from the Warden's hip to the prisoner's collar, in links.
    auto warden = arena->enemies().find(view.state.targetId);
    if (warden != arena->enemies().end() && !warden->second.dying) {
      ImVec2 a = toScreen(warden->second.x, warden->second.y);
      a.y -= 62.0f * camera->zoom;
      ImVec2 b(feet.x, feet.y - 30.0f * camera->zoom);
      float dx = b.x - a.x, dy = b.y - a.y;
      float len = std::sqrt(dx * dx + dy * dy);
      int links = std::max(3, static_cast<int>(len / (9.0f * camera->zoom)));
      for (int i = 0; i <= links; i++) {
        float t = static_cast<float>(i) / links;
        // A little slack: the chain sags in the middle.
        float sag = 14.0f * camera->zoom * 4.0f * t * (1.0f - t);
        ImVec2 c(a.x + dx * t, a.y + dy * t + sag);
        dl->AddCircle(c, 3.2f * camera->zoom, IM_COL32(18, 16, 20, 255), 8,
                      2.6f);
        dl->AddCircle(c, 3.2f * camera->zoom, IM_COL32(150, 150, 160, 255), 8,
                      1.2f);
      }
    }
  }
  // The Diver (issue #107): marking its victim (crouched), leaping,
  // mauling on their back, or caught.
  bool diver = kind == Arena::EnemyKind::VenoxaridDiver;
  bool diverCaught =
      diver && (view.state.flags2 & EnemyFlags2::DiverCaught) != 0;
  bool diverLatched = diver && !view.dying &&
                      (view.state.flags2 & EnemyFlags2::DiverLatched) != 0;
  bool diverLeaping = diver && !view.dying &&
                      (view.state.flags2 & EnemyFlags2::DiverLeaping) != 0;
  bool diverMarking =
      diver && !view.dying && !diverLatched &&
      view.state.state == static_cast<uint8_t>(EnemyState::Attack);
  // The H4 questions (#126).
  const bool hexTotemKind = kind == Arena::EnemyKind::VenoxaridHexTotem;
  const bool burnerKind = kind == Arena::EnemyKind::MagnarokBurner;
  const bool hexPlanted = hexTotemKind && !view.dying &&
                          (view.state.flags2 & EnemyFlags2::HexPlanted) != 0;
  const bool burnerQuenched =
      burnerKind && (view.state.flags2 & EnemyFlags2::BurnerQuenched) != 0;
  const char *actorName = breached         ? "VenoxaridJuggernautBreached"
                          : burnerQuenched ? "MagnarokBurnerQuenched"
                          // A Hex totem is carried in by a hexer until it is
                          // planted.
                          : hexTotemKind && !hexPlanted && !view.dying
                              ? "VenoxaridHexer"
                              : Arena::enemyActorName(kind, elite);
  // An instance mob with a sheet of its own (Boss 2's Overlord).
  const char *ownMobActor =
      view.state.mob != 0 ? Arena::instanceMobActor(
                                static_cast<Arena::InstanceMob>(view.state.mob))
                          : nullptr;
  if (ownMobActor && actorFor(ownMobActor))
    actorName = ownMobActor;
  else
    ownMobActor = nullptr;
  const ActorSheet *actor = actorFor(actorName);
  if (breached && !actor)
    actor = actorFor(Arena::enemyActorName(kind, elite));
  // An elite with its own sheet is already drawn at elite size, and a forge
  // sheet is baked at its in-game size (drawScale is for cut-outs).
  bool ownEliteArt = elite && Arena::eliteHasOwnActor(kind);
  float baseScale = actor ? 1.0f : def.drawScale;
  float scale = baseScale * (elite && !ownEliteArt ? 1.22f : 1.0f);
  // How much wider the body is on the ground than the kind's radius.
  float girth =
      (ownEliteArt ? Arena::eliteTuning(kind).size : 1.0f) * scale / baseScale;
  float speed =
      std::sqrt(view.state.vx * view.state.vx + view.state.vy * view.state.vy);

  float scaleX = scale, scaleY = scale, rotation = 0.0f;
  float offsetX = 0.0f, offsetY = 0.0f;
  // The purple tint only marks the borrowed fallback body.
  // (An instance boss wears its own tint instead, below.)
  ImU32 tint = boss && !actor && view.state.mob == 0
                   ? IM_COL32(200, 130, 255, 255)
                   : IM_COL32(255, 255, 255, 255);
  int row = 0, frame = 0;

  if (sprite) {
    if (view.dying) {
      row = 2;
      float t = std::min(0.999f, view.deathMs / 600.0f);
      frame = static_cast<int>(t * sprite->dieFrames);
      tint = withAlpha(tint,
                       1.0f - std::max(0.0f, (view.deathMs - 450.0f) / 250.0f));
    } else if (speed > 8.0f && !stunned) {
      row = 1;
      frame = static_cast<int>(view.animTime * 11.0f) % sprite->runFrames;
    } else {
      row = 0;
      frame = static_cast<int>(view.animTime * 6.0f) % sprite->idleFrames;
    }
  }

  // The Altar Fiend's roar (the camera moment's "roar" cue): he rears in his
  // own windup pose (back, swollen, glowing), holds it shaking, and snaps
  // forward as the sound ends; rings of light run out over the floor. The
  // server holds his fight still meanwhile, so this is all the client's.
  float roarAge = -1.0f;
  if (!view.dying &&
      view.state.mob == static_cast<uint8_t>(Arena::InstanceMob::AltarFiend)) {
    if (const CameraMoments::Viewer *v = CameraMoments::Viewer::installed) {
      roarAge = v->cueAge("roar");
    }
  }
  // The Iron Juggernaut's slam (the cue "slam" in his reveal): he turns to
  // the crew, raises both fists, holds them there and brings them down. Dust
  // and sparks burst from the floor in front of him. Only drawn: the server
  // holds the fight still and he stays asleep.
  float slamAge = -1.0f;
  if (!view.dying &&
      view.state.mob ==
          static_cast<uint8_t>(Arena::InstanceMob::IronJuggernaut)) {
    if (const CameraMoments::Viewer *v = CameraMoments::Viewer::installed) {
      slamAge = v->cueAge("slam");
      if (slamAge >= BossReveal::SLAM_SECONDS)
        slamAge = -1.0f;
    }
  }
  if (roarAge >= 0.0f && roarAge < ROAR_SECONDS) {
    // 0 to 1 rearing (0.35 s), held to 1.2 s, then released.
    const float t = roarAge < 0.35f  ? roarAge / 0.35f
                    : roarAge < 1.2f ? 1.0f
                                     : 1.0f - (roarAge - 1.2f) / 0.3f;
    const float dir = view.faceLeft ? 1.0f : -1.0f;
    offsetX += dir * 5.0f * t;
    scaleX *= 1.0f + 0.10f * t;
    scaleY *= 1.0f + 0.14f * t;
    const int glow = static_cast<int>(130 * t);
    tint = IM_COL32(255, 255 - glow, 255 - glow, 255);
    if (roarAge >= 0.35f && roarAge < 1.2f) {
      offsetX += std::sin(roarAge * 70.0f) * 2.5f; // the held roar shakes him
    }
    // Three rings of light running out over the floor, one after another.
    const float z = camera->zoom;
    for (int i = 0; i < 3; i++) {
      const float k = (roarAge - 0.18f * i) / 1.1f;
      if (k <= 0.0f || k >= 1.0f)
        continue;
      const float r = (60.0f + 640.0f * k) * z;
      const int alpha = static_cast<int>(230.0f * (1.0f - k) * (1.0f - k));
      dl->AddEllipse(feet, ImVec2(r, r * 0.5f), IM_COL32(255, 205, 140, alpha),
                     0.0f, 48, 5.0f * z);
      dl->AddEllipse(feet, ImVec2(r * 0.97f, r * 0.485f),
                     IM_COL32(255, 120, 60, alpha / 2), 0.0f, 48, 9.0f * z);
    }
  } else if (!view.dying) {
    if (view.attackMs > 0.0f && view.attackTotalMs > 0.0f) {
      // Windup: rear back, swell and glow toward the hit.
      float t = 1.0f - view.attackMs / view.attackTotalMs;
      float dir = view.faceLeft ? 1.0f : -1.0f;
      offsetX += dir * 5.0f * t;
      scaleX *= 1.0f + 0.10f * t;
      scaleY *= 1.0f + 0.12f * t;
      int glow = static_cast<int>(120 * t);
      tint = IM_COL32(255, 255 - glow, 255 - glow, 255);
    } else if (view.strikeMs > 0.0f) {
      // The hit: snap forward.
      float t = view.strikeMs / 160.0f;
      float dir = view.faceLeft ? -1.0f : 1.0f;
      offsetX += dir * 12.0f * t;
      scaleX *= 1.0f + 0.08f * t;
    }
    if (stunned)
      rotation = std::sin(view.animTime * 10.0f) * 0.10f;
    if (confused)
      offsetX += std::sin(view.animTime * 14.0f) * 2.0f;
    if (view.hitStopMs > 0.0f && !view.heldUnhurt) {
      // Held by a hit: a hard shudder for as long as the hold lasts.
      offsetX += std::sin(view.hitStopMs * 0.9f) * 6.0f;
      offsetY += std::cos(view.hitStopMs * 0.7f) * 2.0f;
    }
    if (view.hitFlashMs > 0.0f) {
      tint = IM_COL32(255, 110, 110, 255);
      scaleX *= 1.06f;
    }
  }

  // An instance mob (INSTANCE_0.md) on a borrowed body: its own tint and
  // size, so a Hatchling, a Coil Spawn or a boss reads as itself.
  if (view.state.mob != 0) {
    const Arena::InstanceMobDef &md =
        Arena::instanceMobDef(static_cast<Arena::InstanceMob>(view.state.mob));
    scale *= md.drawScale; // a forge sheet's size
    scaleX *= md.drawScale;
    scaleY *= md.drawScale;
    girth *= md.drawScale;
    if (md.tint != 0) {
      tint = multiplyColor(tint,
                           IM_COL32((md.tint >> 16) & 255, (md.tint >> 8) & 255,
                                    md.tint & 255, 255));
    }
  }

  if (!view.dying)
    drawShadow(dl, feet, def.radius * girth * 1.05f);

  static const std::vector<EffectInstance> noEnemyEffects;
  const std::vector<EffectInstance> &enemyEffects =
      effects && !view.dying ? effects->getEffects(view.state.id, true)
                             : noEnemyEffects;
  float bodyRadius = def.radius * girth;
  effectFx.drawUnder(dl, view.state.id, true, feet, bodyRadius, enemyEffects);
  tint = multiplyColor(tint, effectFx.bodyTint(enemyEffects));
  // The gold ring marks an elite in play; a cinematic shot goes without it.
  const CameraMoments::Viewer *shot = CameraMoments::Viewer::installed;
  if (elite && !view.dying && !(shot && shot->active())) {
    const int from = dl->VtxBuffer.Size;
    dl->AddCircle(feet, def.radius * girth * 1.5f, IM_COL32(255, 210, 80, 200),
                  28, 2.5f);
    layOnGround(dl, from, feet.y);
  }
  if (regenerating) {
    // Healing: a pulsing Venoxarid-green glow, so the crew sees it closing
    // its wounds and knows to keep hitting.
    float pulse = 0.5f + 0.5f * std::sin(view.animTime * 6.0f);
    float r = def.radius * girth;
    ImVec2 chest(feet.x, feet.y - r * 2.2f);
    dl->AddCircleFilled(
        chest, r * (2.1f + 0.3f * pulse),
        IM_COL32(110, 255, 140, static_cast<int>(55 + 45 * pulse)), 32);
    dl->AddCircleFilled(
        chest, r * (1.2f + 0.2f * pulse),
        IM_COL32(170, 255, 190, static_cast<int>(50 + 40 * pulse)), 24);
    const int from = dl->VtxBuffer.Size;
    dl->AddCircle(feet, r * (1.45f + 0.15f * pulse),
                  IM_COL32(110, 255, 140, static_cast<int>(150 + 100 * pulse)),
                  32, 3.5f);
    layOnGround(dl, from, feet.y);
    // Motes rising off the wounds as they close.
    for (int i = 0; i < 6; i++) {
      float t = std::fmod(view.animTime * 0.9f + i / 6.0f, 1.0f);
      float side = std::sin(i * 2.4f) * r * 1.1f;
      ImVec2 mote(feet.x + side, feet.y - r * (0.6f + 3.4f * t));
      dl->AddCircleFilled(
          mote, 3.0f * (1.0f - t) + 1.0f,
          IM_COL32(150, 255, 170, static_cast<int>(230 * (1.0f - t))), 8);
    }
    tint = multiplyColor(tint, IM_COL32(200, 255, 210, 255));
  }
  if (braced) {
    // Winded and open: a hot pulsing ring on the ground and steam off its
    // back, so the crew knows this is the moment to burn it down.
    float pulse = 0.5f + 0.5f * std::sin(view.animTime * 8.0f);
    float r = def.radius * girth;
    const int from = dl->VtxBuffer.Size;
    dl->AddCircleFilled(
        feet, r * 1.6f,
        IM_COL32(255, 150, 40, static_cast<int>(45 + 35 * pulse)), 36);
    dl->AddCircle(feet, r * (1.6f + 0.12f * pulse),
                  IM_COL32(255, 180, 60, static_cast<int>(200 + 55 * pulse)),
                  36, 6.0f);
    layOnGround(dl, from, feet.y);
    // Steam off its back: from the top of the body, so the body (drawn
    // after this) does not cover it.
    for (int i = 0; i < 7; i++) {
      float t = std::fmod(view.animTime * 0.7f + i / 7.0f, 1.0f);
      float side =
          std::sin(i * 2.1f) * r * 0.8f + std::sin(t * 6.0f + i) * 6.0f;
      ImVec2 puff(feet.x + side, feet.y - r * (3.6f + 2.4f * t));
      dl->AddCircleFilled(
          puff, 5.0f + 9.0f * t,
          IM_COL32(235, 235, 235, static_cast<int>(120 * (1.0f - t))), 12);
    }
    tint = multiplyColor(tint, IM_COL32(255, 225, 190, 255));
  }

  // On you (#118 E2): a thin red ring on the ground under it, so you can
  // count what you hold (or what is coming for you) at a glance.
  if (!view.dying && view.state.targetId != 0 &&
      view.state.targetId == localId() &&
      (view.state.state == static_cast<uint8_t>(EnemyState::Chase) ||
       view.state.state == static_cast<uint8_t>(EnemyState::Attack))) {
    float r = def.radius * girth * 1.35f;
    const int from = dl->VtxBuffer.Size;
    dl->AddCircleFilled(feet, r, IM_COL32(255, 70, 50, 38), 28);
    dl->AddCircle(feet, r, IM_COL32(255, 80, 60, 210), 28, 2.0f);
    layOnGround(dl, from, feet.y);
  }

  if (channeling) {
    // Gathering the rally: a gold ring on the ground that tightens as the
    // cast fills, so the crew sees who to stop and how long is left.
    float p = view.state.windup / 255.0f;
    float pulse = 0.5f + 0.5f * std::sin(view.animTime * 10.0f);
    float r = def.radius * girth;
    const int from = dl->VtxBuffer.Size;
    dl->AddCircleFilled(feet, r * 1.8f,
                        IM_COL32(255, 210, 90, static_cast<int>(40 + 50 * p)),
                        32);
    dl->AddCircle(feet, r * (3.2f - 1.4f * p),
                  IM_COL32(255, 220, 110, static_cast<int>(150 + 90 * pulse)),
                  40, 3.0f + 2.0f * p);
    layOnGround(dl, from, feet.y);
    tint = multiplyColor(tint, IM_COL32(255, 245, 210, 255));
  }

  // The H4 questions (#126): each one's mechanic is drawn on the ground.
  if (hexTotemKind && !view.dying) {
    const int debuff = (view.state.flags2 & EnemyFlags2::HexDebuffMask) >>
                       EnemyFlags2::HexDebuffShift;
    // Slow is ice blue, Weakened violet, Wound red: the colours their
    // icons use.
    const ImU32 col = debuff == 0   ? IM_COL32(120, 190, 255, 255)
                      : debuff == 1 ? IM_COL32(185, 135, 255, 255)
                                    : IM_COL32(255, 85, 85, 255);
    if (hexPlanted) {
      const float pulse = 0.5f + 0.5f * std::sin(view.animTime * 3.0f);
      const float r = Arena::Tuning::HEX_FIELD_RADIUS;
      dl->AddEllipseFilled(feet, ImVec2(r, r * 0.5f),
                           withAlpha(col, 0.08f + 0.06f * pulse), 0.0f, 64);
      dl->AddEllipse(feet, ImVec2(r, r * 0.5f), withAlpha(col, 0.8f), 0.0f, 64,
                     3.0f);
      // A hexagon at its foot: the hex itself.
      dl->AddEllipse(feet, ImVec2(r * 0.22f, r * 0.11f),
                     withAlpha(col, 0.6f + 0.4f * pulse), 0.0f, 6, 3.0f);
    }
  }
  if (burnerKind && !view.dying) {
    const bool quenchedNow =
        (view.state.flags2 & EnemyFlags2::BurnerQuenched) != 0;
    const float r = def.radius * girth;
    if (quenchedNow) {
      // Quenched (its own sheet): steam still rising off it.
      for (int i = 0; i < 5; i++) {
        float t = std::fmod(view.animTime * 0.6f + i / 5.0f, 1.0f);
        float side = std::sin(i * 2.3f) * r * 0.7f;
        ImVec2 puff(feet.x + side, feet.y - r * (3.2f + 2.2f * t));
        dl->AddCircleFilled(
            puff, 4.0f + 8.0f * t,
            IM_COL32(225, 230, 240, static_cast<int>(110 * (1.0f - t))), 12);
      }
    } else {
      // On fire: its burn radius as a flickering ring, embers rising.
      const float flicker = 0.5f + 0.5f * std::sin(view.animTime * 11.0f);
      const float a = Arena::Tuning::BURNER_AURA_RADIUS;
      dl->AddEllipseFilled(
          feet, ImVec2(a, a * 0.5f),
          IM_COL32(255, 110, 30, static_cast<int>(30 + 25 * flicker)), 0.0f,
          48);
      dl->AddEllipse(
          feet, ImVec2(a, a * 0.5f),
          IM_COL32(255, 150, 50, static_cast<int>(170 + 60 * flicker)), 0.0f,
          48, 2.5f);
      for (int i = 0; i < 7; i++) {
        float t = std::fmod(view.animTime * 1.3f + i / 7.0f, 1.0f);
        float side = std::sin(i * 2.7f) * r * 1.2f;
        ImVec2 ember(feet.x + side, feet.y - r * (0.5f + 3.6f * t));
        dl->AddCircleFilled(
            ember, 3.5f * (1.0f - t) + 1.0f,
            IM_COL32(255, 170, 60, static_cast<int>(230 * (1.0f - t))), 8);
      }
    }
  }

  ImVec2 at(feet.x + offsetX, feet.y + offsetY);
  // Grappled: in El Presidente's hands. Pinned to the carry socket his
  // animation exports, so the foe rises with his leaps, whirls with the
  // Látigo and is driven down by the powerbomb.
  // Grappled foes are lifted, except in a tie-up, where they stand.
  bool lifted = (view.state.flags & EnemyFlags::Grappled) != 0 &&
                (view.state.flags2 & EnemyFlags2::TiedUp) == 0;
  float liftRotation = 0.0f;
  const CarryPoint *carrier = lifted ? carrierNear(view.x, view.y) : nullptr;
  if (carrier) {
    // Rolls are authored for an upright body (90 = lying across his hands).
    // The old aliens are long, low creatures, so a quarter turn more puts
    // them on their backs, legs up. Thugs stand upright and need none.
    float extraRoll = Arena::hasThugRoster(def.genus) ? 0.0f : 90.0f;
    liftRotation = (carrier->rollDeg + extraRoll) * (PI / 180.0f) *
                   (carrier->faceLeft ? -1.0f : 1.0f);
    // Put the foe's middle on his hands. Sprites rotate about the bottom
    // of their cell, which sits `drop` pixels below their feet.
    float drop =
        actor ? (actor->cellH - actor->pivotY) * scale * actor->scale : 0.0f;
    float half = actor ? actor->pivotY * 0.3f * scale * actor->scale
                       : (sprite ? sprite->cellH * 0.3f * scale : 16.0f);
    float reach = drop + half;
    ImVec2 base(carrier->screenX - reach * std::sin(liftRotation),
                carrier->screenY + reach * std::cos(liftRotation));
    feet = ImVec2(base.x, base.y - drop);
    at = ImVec2(feet.x + offsetX, feet.y + offsetY);
  } else if (lifted && (view.state.flags & EnemyFlags::HeldLow) != 0) {
    // Crushed against his chest in the bear hug.
    at.y -= 34.0f;
    feet.y -= 34.0f;
  } else if (lifted) {
    at.y -= 100.0f;
    feet.y -= 100.0f;
    liftRotation = view.faceLeft ? -1.45f : 1.45f;
    at.x += view.faceLeft ? 18.0f : -18.0f;
    feet.x += view.faceLeft ? 18.0f : -18.0f;
  }
  // Knocked up: tumbling in the air above its shadow, which stays on the
  // ground where it will land.
  bool airborne = !lifted && !view.dying && view.air > 0.0f;
  if (airborne) {
    float h = 70.0f * view.air * (2.0f - view.air);
    at.y -= h;
    feet.y -= h;
    liftRotation = (view.faceLeft ? -0.6f : 0.6f) * view.air;
  }
  if (actor) {
    AnimState &anim = enemyAnim[view.state.id];
    float faceX = 0.0f, faceY = 0.0f;
    if (view.attackMs > 0.0f || view.strikeMs > 0.0f) {
      faceX = view.aimX - view.x;
      faceY = view.aimY - view.y;
    } else if (speed > 8.0f) {
      faceX = view.state.vx;
      faceY = view.state.vy;
    } else if (slamAge >= 0.0f) {
      const Player &me = prediction->getLocalPlayer();
      faceX = me.x - view.x;
      faceY = me.y - view.y;
      // Turned a little to the camera, so both raised fists read.
      faceY += std::abs(faceX);
    }
    if (std::abs(faceX) + std::abs(faceY) > 0.5f) {
      anim.direction = directionFrame(faceX, faceY);
    }
    const bool carryingProps =
        Arena::isCivilian(kind) &&
        (view.state.flags2 & EnemyFlags2::DroppedCivilianProps) == 0;
    const ActorAnim *clip = nullptr;
    float elapsed = view.animTime;
    int forced = -1;
    if (diverCaught || diverLatched || diverLeaping || diverMarking) {
      // One-shots from their start: the leap and the caught burst; the
      // crouch follows the mark's windup; the maul loops.
      const char *phase = diverCaught    ? "caught"
                          : diverLatched ? "maul"
                          : diverLeaping ? "leap"
                                         : "mark";
      if (anim.clip != phase) {
        anim.clip = phase;
        anim.startSeconds = timeSeconds;
      }
      elapsed = timeSeconds - anim.startSeconds;
      if (diverCaught) {
        clip = actor->find("caught");
      } else if (diverLatched) {
        clip = actor->find("maul");
      } else {
        clip = actor->find("attack");
        if (clip) {
          // Crouch through the first 55% while marking, then the leap
          // (55-75%) over the leap's 0.45 s, landing at the end.
          float frames = static_cast<float>(clip->frames);
          float p =
              diverLeaping
                  ? 0.55f + 0.45f * std::min(1.0f,
                                             elapsed /
                                                 (Arena::Tuning::DIVER_LEAP_MS /
                                                  1000.0f))
                  : 0.55f * (view.state.windup / 255.0f);
          forced = std::min(clip->frames - 1, static_cast<int>(p * frames));
        }
      }
    } else if (prisonerFreed) {
      // Free: the chains fall (one-shot), then it runs for it.
      if (anim.clip != "freed") {
        anim.clip = "freed";
        anim.startSeconds = timeSeconds;
      }
      elapsed = timeSeconds - anim.startSeconds;
      clip = actor->find("freed");
      if (clip && elapsed * clip->fps >= clip->frames) {
        clip = actor->find("flee");
      }
    } else if (view.dying) {
      clip = actor->find("death");
      elapsed = view.deathMs / 1000.0f;
    } else if (roarAge >= 0.0f && roarAge < ROAR_SECONDS) {
      // The roar is his windup (claws wide, core bare): up, held, down.
      clip = actor->find("attack");
      if (clip) {
        const float up = roarAge < 1.2f ? std::min(1.0f, roarAge / 0.35f)
                                        : 1.0f - (roarAge - 1.2f) / 0.3f;
        forced = static_cast<int>(std::max(0.0f, up) * clip->frames * 0.45f);
      }
    } else if (slamAge >= 0.0f) {
      // Up over the first 0.45 s (frames 0 to 5), held, then down on the hit
      // (frame 7) and back to standing.
      clip = actor->find("attack");
      if (clip) {
        const float hit = BossReveal::SLAM_HIT_SECONDS;
        const float p = slamAge < 0.45f         ? 5.0f * slamAge / 0.45f
                        : slamAge < hit - 0.08f ? 5.0f
                        : slamAge < hit
                            ? 6.0f
                            : 7.0f + 5.0f * (slamAge - hit) /
                                         (BossReveal::SLAM_SECONDS - hit);
        forced = std::min(clip->frames - 1, static_cast<int>(p));
      }
    } else if (view.attackMs > 0.0f || view.strikeMs > 0.0f) {
      // Hold the coil for the whole telegraph, then strike when it lands.
      clip = actor->find("attack");
      if (clip) {
        float windup = static_cast<float>(clip->frames) * 0.45f;
        if (view.attackMs > 0.0f && view.attackTotalMs > 0.0f) {
          float p = 1.0f - view.attackMs / view.attackTotalMs;
          forced = static_cast<int>(p * windup);
        } else {
          float p = 1.0f - view.strikeMs / 160.0f;
          forced = static_cast<int>(windup + p * (clip->frames - windup));
        }
      }
    } else if (view.hitMs < 180.0f && !carryingProps) {
      clip = actor->find("hit");
      elapsed = view.hitMs / 1000.0f;
    } else if (breached && stunned) {
      clip = actor->find("stagger");
    } else if (braced) {
      clip = actor->find("braced");
    } else if (channeler && (channeling || interrupted || rallying)) {
      // One-shots play from their start: the plant, the stagger, the rally.
      const char *name = interrupted              ? "interrupted"
                         : rallying               ? "rally"
                         : view.state.windup < 42 ? "plant"
                                                  : "channel";
      if (anim.clip != name) {
        anim.clip = name;
        anim.startSeconds = timeSeconds;
      }
      clip = actor->find(name);
      elapsed = timeSeconds - anim.startSeconds;
    } else if (wardenExposed && speed <= 8.0f) {
      clip = actor->find("exposed");
    } else if (behemoth && !stunned && speed <= 8.0f &&
               view.state.state == static_cast<uint8_t>(EnemyState::Chase)) {
      clip = actor->find("blocked");
    }
    if (!clip && carryingProps)
      clip = actor->find("carry");
    if (!clip)
      clip = actor->find(speed > 8.0f && !stunned ? "run" : "idle");
    if (clip) {
      ImU32 actorTint = tint;
      if (view.hitFlashMs > 0.0f)
        actorTint = IM_COL32(255, 150, 150, 255);
      if (lifted || airborne) {
        clip = actor->find(carryingProps ? "carry" : "hit");
        forced = 1;
      }
      if (clip) {
        drawActorFrame(dl, *actor, *clip, anim.direction, elapsed, feet, scale,
                       actorTint, true, forced, liftRotation,
                       !view.dying && !lifted && !airborne, hoverLight,
                       targetRim);
      }
    }
  } else if (sprite && sprite->texture) {
    if (!view.dying && !lifted && !airborne) {
      drawCastShadow(dl, sprite->texture, frame * sprite->cellW,
                     row * sprite->cellH, sprite->cellW, sprite->cellH, at,
                     0.0f, scaleX, scaleY, view.faceLeft);
    }
    drawSprite(dl, sprite->texture, frame * sprite->cellW, row * sprite->cellH,
               sprite->cellW, sprite->cellH, at, scaleX, scaleY,
               rotation + liftRotation, view.faceLeft, tint, hoverLight,
               targetRim);
  } else {
    dl->AddCircleFilled(ImVec2(at.x, at.y - def.radius), def.radius,
                        themeColor(genusTheme(def.genus), 1.0f));
  }
  if (slamAge >= BossReveal::SLAM_HIT_SECONDS) {
    // On the floor in front of him, on the side he faces.
    const float z = camera->zoom;
    const float side = prediction->getLocalPlayer().x < view.x ? -1.0f : 1.0f;
    drawSlamBurst(dl, (ImTextureID)(intptr_t)introGlow(),
                  ImVec2(feet.x + side * 55.0f * z, feet.y + 34.0f * z),
                  slamAge - BossReveal::SLAM_HIT_SECONDS, z);
  }
  effectFx.drawOver(dl, view.state.id, true, feet,
                    std::max(26.0f, bodyRadius * 3.2f), enemyEffects);
}

void ArenaView::updateGravonView(const PlayerState &state) {
  GravonView &gv = gravonViews[state.playerId];
  uint8_t form = Arena::GravonMode::form(state.kitMode);
  bool drawn = (state.kitMode & Arena::GravonMode::DrawnBit) != 0;
  if (!gv.seen) {
    gv.form = form;
    gv.drawn = drawn;
    gv.seen = true;
    return;
  }
  if (gv.drawn && !drawn && form == Arena::GravonMode::Host &&
      gv.form == Arena::GravonMode::Host && state.health > 0.0f) {
    gv.sheatheAt = timeSeconds; // put it away
  }
  gv.drawn = drawn;
  if (form == gv.form)
    return;
  bool wasHost = gv.form == Arena::GravonMode::Host;
  bool isHost = form == Arena::GravonMode::Host;
  if (wasHost && !isHost) {
    // The host fell: remember where, and which way he faced.
    gv.fallX = state.propX;
    gv.fallY = state.propY;
    auto it = playerAnim.find(state.playerId);
    gv.fallDirection = it == playerAnim.end() ? 0 : it->second.direction;
    gv.formSince = timeSeconds;
  } else if (!wasHost && isHost && state.health > 0.0f) {
    gv.riseAt = timeSeconds; // the blade raised him
  }
  gv.form = form;
}

void ArenaView::drawGravonFallen(ImDrawList *dl, const PlayerState &state) {
  const GravonView &gv = gravonViews[state.playerId];
  float t = timeSeconds - gv.formSince;
  const float FADE_FROM = 0.7f, GONE = 1.8f;
  if (t >= GONE)
    return;
  ImVec2 at = toScreen(gv.fallX, gv.fallY);
  if (!inView(at, 120, 160, 120, 60))
    return;
  const ActorSheet *sheet = actorFor("Gravon");
  const ActorAnim *death = sheet ? sheet->find("death") : nullptr;
  if (!sheet || !death)
    return;
  float alpha =
      t < FADE_FROM ? 1.0f : 1.0f - (t - FADE_FROM) / (GONE - FADE_FROM);
  drawActorFrame(dl, *sheet, *death, gv.fallDirection, t, at, 1.0f,
                 IM_COL32(255, 255, 255, static_cast<int>(255 * alpha)), true);
  // The body goes to violet smoke: what is left of the host leaves him.
  if (t > FADE_FROM) {
    drawFuryOoze(dl, at, timeSeconds, state.playerId * 977u, alpha);
  }
}

// Volgore's landings (Reaver's Cleave, Take the Pain): a wall of molten
// blood rolling forward from him in a straight strip. A scorched strip
// behind the front, the front itself as a thick glowing bar with a
// white-hot core, ragged lumps of molten blood riding it (so it flows
// rather than drawing a clean edge), drops flung ahead and glowing cracks
// left along the floor. t: 0..1 of its life; lengths in screen pixels.
void ArenaView::drawMoltenShockwave(ImDrawList *dl, ImVec2 origin, float dirX,
                                    float dirY, float length, float halfWidth,
                                    float t, uint32_t seed) {
  auto noise = [&](int i, int k) {
    uint32_t h = seed * 2654435761u ^ (i * 40503u + k * 9973u);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return (h & 0xFFFF) / 65535.0f;
  };
  auto col = [](int r, int g, int b, float a) {
    return IM_COL32(r, g, b, static_cast<int>(255 * std::clamp(a, 0.0f, 1.0f)));
  };
  const float fade = 1.0f - t;
  const float heat = std::max(0.0f, 1.0f - t * 1.6f); // the front cools first
  const float reach = length * ease(std::min(1.0f, t * 2.2f));
  // Across the strip: his right as he faces along it, square on the ground.
  const float facing = Ground::angle(dirX, dirY);
  const float sideX = -std::sin(facing);
  const float sideY = std::cos(facing) * Ground::SQUASH;
  auto at = [&](float along, float across) {
    return ImVec2(origin.x + dirX * along + sideX * across,
                  origin.y + dirY * along + sideY * across);
  };
  // The strip widens a little as it rolls on.
  auto halfAt = [&](float along) {
    return halfWidth * (0.7f + 0.3f * along / std::max(1.0f, length));
  };
  // Scorched, blood-dark ground where it has passed.
  dl->AddQuadFilled(at(0, -halfAt(0)), at(0, halfAt(0)),
                    at(reach, halfAt(reach)), at(reach, -halfAt(reach)),
                    col(70, 6, 8, 0.4f * fade));
  dl->AddQuadFilled(at(0, -halfAt(0) * 0.5f), at(0, halfAt(0) * 0.5f),
                    at(reach, halfAt(reach) * 0.5f),
                    at(reach, -halfAt(reach) * 0.5f),
                    col(130, 24, 10, 0.3f * fade));
  // Cracks glowing along the floor behind the front.
  for (int i = 0; i < 5; i++) {
    float across = (noise(i, 1) - 0.5f) * 1.4f * halfAt(reach);
    float bend = (noise(i, 2) - 0.5f) * 0.6f * halfAt(reach);
    float len = reach * (0.6f + 0.35f * noise(i, 3));
    ImVec2 a = at(0, across * 0.3f), m = at(len * 0.5f, across + bend),
           b = at(len, across);
    dl->AddLine(a, m, col(255, 120, 40, 0.8f * fade), 2.5f);
    dl->AddLine(m, b, col(255, 80, 30, 0.6f * fade), 1.8f);
  }
  // The front: a thick molten bar across the strip.
  const float half = halfAt(reach);
  const float band = 6.0f + 14.0f * heat;
  ImVec2 l = at(reach, -half), r = at(reach, half);
  dl->AddLine(l, r, col(150, 10, 12, 0.85f * fade), band * 1.7f);
  dl->AddLine(l, r, col(255, 90, 30, 0.95f * fade), band);
  dl->AddLine(l, r, col(255, 225, 140, 0.9f * heat),
              std::max(1.5f, band * 0.3f));
  // Lumps riding the front, each its own size and lag, so it flows.
  const int lumps = 14;
  for (int i = 0; i < lumps; i++) {
    float across = ((i + noise(i, 4)) / lumps * 2.0f - 1.0f) * half;
    float lag = (noise(i, 5) - 0.6f) * 12.0f + std::sin(t * 18.0f + i) * 2.0f;
    float size = (3.0f + 6.0f * noise(i, 6)) * (0.4f + 0.6f * fade);
    ImVec2 p = at(reach + lag, across);
    dl->AddCircleFilled(p, size * 1.4f, col(140, 8, 10, 0.8f * fade), 10);
    dl->AddCircleFilled(p, size, col(255, 100, 35, 0.95f * fade), 10);
    dl->AddCircleFilled(p, size * 0.4f, col(255, 230, 160, heat), 8);
  }
  // Drops of blood flung ahead of the front, arcing up and falling.
  for (int i = 0; i < 12; i++) {
    float across = (noise(i, 7) * 2.0f - 1.0f) * half * 1.2f;
    float fly = std::min(1.0f, t * (1.6f + noise(i, 8)));
    float ahead = reach + length * 0.2f * fly;
    float lift = std::sin(fly * PI) * (10.0f + 14.0f * noise(i, 9));
    ImVec2 p = at(ahead, across);
    p.y -= lift;
    dl->AddCircleFilled(p, 2.0f + 2.5f * noise(i, 10),
                        col(190, 15, 20, (1.0f - fly) * 0.9f), 8);
  }
}

// Volgore's chain flung out on a swing (Blood Price, Chain Sweep): the hook
// at the trail's head, pointing out along the swing, and links filling the
// line back to his fist. Sprites from the VolgoreChain sheet (his real hook
// and link models, tools/sprite_forge/actors/volgore_chain.py).
void ArenaView::drawThrownChain(ImDrawList *dl, ImVec2 origin, float angle,
                                float radius, float fade) {
  const ActorSheet *sheet = actorFor("VolgoreChain");
  if (!sheet)
    return;
  const ActorAnim *hook = sheet->find("hook");
  const ActorAnim *linkA = sheet->find("link_a");
  const ActorAnim *linkB = sheet->find("link_b");
  if (!hook || !linkA || !linkB)
    return;
  const float dx = std::cos(angle), dy = std::sin(angle);
  const int direction = directionFrame(dx, dy);
  const ImU32 tint = IM_COL32(
      255, 255, 255, static_cast<int>(255 * std::min(1.0f, fade * 2.0f)));
  constexpr float FIST = 14.0f;      // the chain leaves his fist this far out
  constexpr float HOOK_HALF = 20.0f; // centre of the hook from its eye
  constexpr float LINK_STEP = 11.0f; // links interlock
  const float hookAt = std::max(FIST + HOOK_HALF, radius - HOOK_HALF * 0.6f);
  const float eye = hookAt - HOOK_HALF;
  int i = 0;
  for (float d = FIST; d < eye; d += LINK_STEP, ++i) {
    ImVec2 at(origin.x + dx * d, origin.y + dy * d);
    drawActorFrame(dl, *sheet, (i % 2) ? *linkB : *linkA, direction, 0.0f, at,
                   1.0f, tint, true);
  }
  ImVec2 at(origin.x + dx * hookAt, origin.y + dy * hookAt);
  drawActorFrame(dl, *sheet, *hook, direction, 0.0f, at, 1.0f, tint, true);
}

// Mina's bombs: her real models (art/models/MinaBomb.glb and
// MinaBigBomb.glb) from the MinaBombs sheet
// (tools/sprite_forge/actors/mina_bombs.py). The mini balls are the same
// ball, smaller. A flat dark ball if the sheet is missing.
void ArenaView::drawMinaBomb(ImDrawList *dl, ImVec2 centre, float radius,
                             bool big, float dx, float dy, float elapsed) {
  // How wide each ball is in its sheet cell, in pixels.
  constexpr float BALL_PX = 28.0f;
  constexpr float BIG_PX = 44.0f;
  const ActorSheet *sheet = actorFor("MinaBombs");
  const ActorAnim *anim = sheet ? sheet->find(big ? "big" : "ball") : nullptr;
  if (!anim) {
    dl->AddCircleFilled(centre, radius, IM_COL32(40, 36, 46, 255));
    dl->AddCircle(centre, radius, IM_COL32(230, 230, 240, 255), 16, 2.0f);
    return;
  }
  const int direction = (dx == 0.0f && dy == 0.0f) ? 0 : directionFrame(dx, dy);
  drawActorFrame(dl, *sheet, *anim, direction, std::max(0.0f, elapsed), centre,
                 2.0f * radius / (big ? BIG_PX : BALL_PX),
                 IM_COL32(255, 255, 255, 255), true, elapsed < 0.0f ? 0 : -1);
}

void ArenaView::drawGravonBlade(ImDrawList *dl,
                                const ArenaClient::PlayerView &view,
                                ImVec2 feet, int direction) {
  const PlayerState &state = view.state;
  if (!inView(feet, 120, 200, 120, 60))
    return;
  bool onBack = direction >= 0;
  ImU32 tint = IM_COL32(255, 255, 255, 255);
  if (view.hitFlashMs > 0.0f)
    tint = IM_COL32(255, 120, 120, 255);

  if (!onBack) {
    // How close the host is to rising: a ring that fills, with the blade's
    // pulse. Everyone can see where to go and how long is left.
    float progress = state.resource / 255.0f;
    float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 4.0f);
    dl->AddEllipseFilled(feet, ImVec2(30.0f, 12.0f),
                         themeColor(VfxTheme::Shadow, 0.14f + 0.08f * pulse),
                         0.0f, 24);
    dl->AddEllipse(feet, ImVec2(34.0f, 13.5f),
                   themeColor(VfxTheme::Shadow, 0.35f), 0.0f, 32, 2.0f);
    const int segments = 40;
    for (int i = 0; i < segments; i++) {
      float a0 = -PI * 0.5f + 2.0f * PI * i / segments;
      float a1 = -PI * 0.5f + 2.0f * PI * (i + 1) / segments;
      if (static_cast<float>(i) / segments >= progress)
        break;
      dl->AddLine(
          ImVec2(feet.x + std::cos(a0) * 34.0f, feet.y + std::sin(a0) * 13.5f),
          ImVec2(feet.x + std::cos(a1) * 34.0f, feet.y + std::sin(a1) * 13.5f),
          themeHot(VfxTheme::Shadow, 0.95f), 3.0f);
    }
  }

  const ActorSheet *sheet = actorFor("GravonBlade");
  const ActorAnim *clip =
      sheet ? sheet->find(onBack ? "back" : "floor") : nullptr;
  if (!sheet || !clip) {
    // Unbaked: a plain slab so the spot still reads.
    float top = onBack ? 90.0f : 110.0f;
    dl->AddLine(ImVec2(feet.x - 6, feet.y - (onBack ? 20.0f : 0.0f)),
                ImVec2(feet.x + 10, feet.y - top), IM_COL32(150, 40, 110, 255),
                9.0f);
    return;
  }
  if (!onBack)
    drawShadow(dl, feet, 10.0f);
  drawActorFrame(dl, *sheet, *clip, onBack ? direction : 0, 0.0f, feet, 1.0f,
                 tint, true, -1, 0.0f, !onBack);
  if (!onBack) {
    // The red eye in the crossguard watches.
    float glow = 0.6f + 0.4f * std::sin(timeSeconds * 3.0f);
    dl->AddCircleFilled(ImVec2(feet.x + 6.0f, feet.y - 88.0f), 7.0f,
                        themeColor(VfxTheme::Blood, 0.25f * glow), 12);
  }
}

// ---------------------------------------------------------------------------
// Valthor's relic: the epaulettes, worn (docs/design/valthor-kit.md)
// ---------------------------------------------------------------------------

namespace {
constexpr int RELIC_TURNS = 16; // facings on the ValthorRelic sheet
constexpr float RELIC_THROW_SECONDS = 0.35f; // onto the Regent
constexpr float RELIC_SNAP_SECONDS = 0.22f;  // back onto him
constexpr float RELIC_LANDED_SECONDS = 0.25f;
} // namespace

void ArenaView::loadShoulders() {
  std::ifstream file("assets/sprites/actors/shoulders.txt");
  std::string line;
  while (file.is_open() && std::getline(file, line)) {
    std::istringstream in(line);
    std::string kind, name;
    in >> kind >> name;
    auto sheet = actorSheets.find(name);
    if (sheet == actorSheets.end())
      continue;
    if (kind == "shoulders") {
      in >> sheet->second.shoulderWidth;
      continue;
    }
    std::string clip, entry;
    in >> clip;
    auto anim = sheet->second.anims.find(clip);
    if (kind != "worn" || anim == sheet->second.anims.end())
      continue;
    std::vector<ShoulderPoint> &points = anim->second.shoulders;
    while (in >> entry) {
      ShoulderPoint point;
      float rollDeg = 0.0f;
      if (std::sscanf(entry.c_str(), "%f,%f,%d,%f", &point.x, &point.y,
                      &point.turn, &rollDeg) == 4) {
        point.roll = rollDeg * PI / 180.0f;
        points.push_back(point);
      }
    }
    assert(points.size() == static_cast<size_t>(anim->second.frames) * 8 &&
           "rebaked without tools/sprite_forge/shoulders.py");
  }
}

void ArenaView::updateRelics() {
  const auto &players = arena->players();
  for (const auto &[id, view] : players) {
    if (view.state.characterId != Arena::CharacterId::Valthor) {
      relicViews.erase(id);
      continue;
    }
    const uint32_t regent = view.state.linkId;
    const uint32_t wearer = regent != 0 && players.count(regent) ? regent : id;
    auto [it, fresh] = relicViews.try_emplace(id);
    RelicView &relic = it->second;
    if (fresh)
      relic.wearer = wearer; // already on when we first see him
    if (relic.wearer == wearer)
      continue;
    relic.from = relic.wearer;
    relic.wearer = wearer;
    relic.since = timeSeconds;
  }
  for (auto it = relicViews.begin(); it != relicViews.end();) {
    it = players.count(it->first) ? std::next(it) : relicViews.erase(it);
  }
}

float ArenaView::relicFlight(const RelicView &relic) const {
  // Nobody to fly from (they left the match): it is simply on.
  if (!arena->players().count(relic.from))
    return 1.0f;
  auto lord = relicViews.find(relic.wearer);
  const bool home = lord != relicViews.end() && &lord->second == &relic;
  const float length = home ? RELIC_SNAP_SECONDS : RELIC_THROW_SECONDS;
  return std::clamp((timeSeconds - relic.since) / length, 0.0f, 1.0f);
}

void ArenaView::drawRelic(ImDrawList *dl, ImVec2 at, int turn, float roll,
                          float scale, ImU32 tint, ImU32 light) {
  const ActorSheet *sheet = actorFor("ValthorRelic");
  if (!sheet)
    return;
  // Eight facings to a clip, like every sheet; the second clip holds the
  // ones halfway between.
  turn = ((turn % RELIC_TURNS) + RELIC_TURNS) % RELIC_TURNS;
  const ActorAnim *clip = sheet->find(turn % 2 == 0 ? "worn" : "worn_half");
  if (!clip)
    return;
  // The sheet's pivot is the middle of the shoulders. A sprite turns about
  // the bottom of its cell, so stand it where that lands the pivot on `at`.
  const float below = (sheet->cellH - sheet->pivotY) * sheet->scale * scale;
  const ImVec2 stand(at.x - std::sin(roll) * below,
                     at.y + std::cos(roll) * below - below);
  drawActorFrame(dl, *sheet, *clip, turn / 2, 0.0f, stand, scale, tint, true, 0,
                 roll, false, light);
}

void ArenaView::drawWornRelic(ImDrawList *dl, uint32_t playerId,
                              const ActorSheet &body, const ActorAnim &clip,
                              int direction, float elapsed, ImVec2 feet,
                              ImU32 tint, ImU32 light) {
  if (relicViews.empty())
    return;
  // Without measured shoulders (a hero not in shoulders.txt): a middling
  // hero's, facing the way the body does.
  ShoulderPoint point;
  point.y = -58.0f / body.scale;
  point.turn = direction * 2;
  if (!clip.shoulders.empty()) {
    const int frame = actorFrameIndex(clip, elapsed, true, -1);
    point = clip.shoulders[direction * clip.frames + frame];
  }
  // It was made for Valthor's shoulders; on others it grows or shrinks some
  // of the way, so it still reads as the same heavy thing.
  const auto lord = actorSheets.find("Valthor");
  float scale = 1.0f;
  if (body.shoulderWidth > 0.0f && lord != actorSheets.end() &&
      lord->second.shoulderWidth > 0.0f) {
    const float ratio = body.shoulderWidth / lord->second.shoulderWidth;
    scale = std::clamp(0.5f + 0.5f * ratio, 0.8f, 1.3f);
  }
  ShoulderSpot &spot = shoulderSpots[playerId];
  spot.x = point.x * body.scale;
  spot.y = point.y * body.scale;
  spot.scale = scale;

  const ImVec2 at(feet.x + spot.x, feet.y + spot.y);
  for (const auto &[id, relic] : relicViews) {
    if (relic.wearer != playerId || relicFlight(relic) < 1.0f)
      continue;
    drawRelic(dl, at, point.turn, point.roll, scale, tint, light);
    // It lands with a jolt: a ring off the shoulders, gone in a blink.
    const bool flew = arena->players().count(relic.from) != 0;
    const float length =
        relic.wearer == id ? RELIC_SNAP_SECONDS : RELIC_THROW_SECONDS;
    const float landed =
        (timeSeconds - relic.since - length) / RELIC_LANDED_SECONDS;
    if (flew && landed < 1.0f) {
      dl->AddEllipse(at, ImVec2(22.0f + 34.0f * landed, 9.0f + 14.0f * landed),
                     themeHot(VfxTheme::Shadow, 0.9f * (1.0f - landed)), 0.0f,
                     32, 3.0f);
    }
    break; // two Valthors, one Regent: one set is enough to look at
  }
}

void ArenaView::drawRelicsInFlight(ImDrawList *dl) {
  for (const auto &[id, relic] : relicViews) {
    const float t = relicFlight(relic);
    if (t >= 1.0f)
      continue;
    auto shouldersOf = [&](uint32_t who, ImVec2 &at) {
      const auto it = arena->players().find(who);
      if (it == arena->players().end())
        return false;
      float x = it->second.x, y = it->second.y;
      if (who == localId())
        localPosition(x, y);
      if (!inSight(x, y))
        return false;
      const ShoulderSpot &spot = shoulderSpots[who];
      const ImVec2 feet = toScreen(x, y);
      at = ImVec2(feet.x + spot.x, feet.y + spot.y);
      return true;
    };
    ImVec2 a, b;
    if (!shouldersOf(relic.from, a) || !shouldersOf(relic.wearer, b))
      continue;
    const float from = shoulderSpots[relic.from].scale;
    const float to = shoulderSpots[relic.wearer].scale;
    // Thrown out it slows into place; coming home it is yanked, faster and
    // faster. Its own echoes trail behind it.
    const bool home = relic.wearer == id;
    const float arc = home ? 14.0f : 46.0f;
    for (int echo = 3; echo >= 0; echo--) {
      const float u = t - echo * 0.09f;
      if (u < 0.0f)
        continue;
      const float k = home ? u * u : 1.0f - (1.0f - u) * (1.0f - u);
      const ImVec2 at(a.x + (b.x - a.x) * k,
                      a.y + (b.y - a.y) * k - arc * 4.0f * k * (1.0f - k));
      const ImU32 tint = echo == 0 ? IM_COL32(255, 255, 255, 255)
                                   : IM_COL32(120, 140, 220, 130 - 35 * echo);
      drawRelic(dl, at, 0, 0.0f, from + (to - from) * k, tint, 0);
    }
  }
}

// ---------------------------------------------------------------------------
// Ability effects by shader (HeroFx.cpp): what the moves need to know
// ---------------------------------------------------------------------------

void ArenaView::flushSpells(ImDrawList *dl) {
  spells->flush(dl, look.layer != nullptr);
}

void ArenaView::loadFists() {
  std::ifstream file("assets/sprites/actors/fists.txt");
  std::string line;
  while (file.is_open() && std::getline(file, line)) {
    std::istringstream in(line);
    std::string kind, name, clip, entry;
    in >> kind >> name >> clip;
    auto sheet = actorSheets.find(name);
    if (kind != "fists" || sheet == actorSheets.end())
      continue;
    auto anim = sheet->second.anims.find(clip);
    if (anim == sheet->second.anims.end())
      continue;
    std::vector<PunchFx::Cell> &cells = anim->second.fists;
    PunchFx::Cell cell;
    while (in >> entry) {
      if (PunchFx::parse(entry, cell))
        cells.push_back(cell);
    }
    assert(cells.size() == static_cast<size_t>(anim->second.frames) * 8 &&
           "rebaked without tools/sprite_forge/fists.py");
  }
}

bool ArenaView::punchPose(const ArenaClient::PlayerView &view,
                          const ActorSheet &body, const ActorAnim &clip,
                          int direction, float elapsed, ImVec2 feet,
                          HeroFx::PunchPose &pose) const {
  if (view.state.characterId != Arena::CharacterId::Wade)
    return false;
  if (view.castVariant == Arena::WadeForm::FinalRound)
    return false;
  auto anim = playerAnim.find(view.state.playerId);
  if (anim == playerAnim.end() || clip.fists.empty())
    return false;
  const PunchFx::Punch *punch = PunchFx::punchOf(anim->second.clip);
  if (!punch || body.find(anim->second.clip) != &clip)
    return false;
  pose.punch = *punch;
  pose.elapsed = elapsed;
  const float age = view.actionSeconds - anim->second.startSeconds;
  pose.sinceContact = age - anim->second.windup;
  pose.held = std::max(0.0f, timeSeconds - anim->second.startedAt - age);
  pose.holding = view.hitStopMs > 0.0f && pose.sinceContact >= 0.0f;
  pose.finalRound = (view.state.kitMode & Arena::Tuning::WADE_FINAL_BIT) != 0 &&
                    view.castVariant != Arena::WadeForm::Paw;
  pose.hot = false;
  pose.marks = 0;
  pose.windup = anim->second.windup;
  for (const ArenaClient::Fx &f : arena->effects()) {
    // The Liver Shot's marks are named at the press, so they can fly into
    // his fist while he draws it back.
    if (f.ownerId == view.state.playerId &&
        static_cast<Arena::WadeMoment>(f.moment) ==
            Arena::WadeMoment::LiverLoad &&
        std::abs(f.ageMs / 1000.0f - age) <= 0.1f) {
      pose.marks = static_cast<int>(std::lround(f.value));
      const ImVec2 over = toScreen(f.x, f.y - PUNCH_HEIGHT);
      pose.loadX = over.x;
      pose.loadY = over.y;
      // The pips over the target's head, where the tracker draws them.
      uint32_t near = 0;
      float best = 40.0f;
      for (const auto &[id, e] : arena->enemies()) {
        const float d = std::hypot(e.x - f.x, e.y - f.y);
        if (d < best) best = d, near = id;
      }
      auto at = wornPips.find(near);
      if (at != wornPips.end()) {
        const WornPips &w = at->second;
        // Zoomed screen to the effects' screen.
        const float W2 = Config::Screen::WIDTH / 2.0f,
                    H2 = Config::Screen::HEIGHT / 2.0f;
        pose.pips = std::min(w.count, 8);
        for (int i = 0; i < pose.pips; i++) {
          pose.pipX[i] = (w.x[i] - W2) / camera->zoom + W2;
          pose.pipY[i] = (w.y - H2) / camera->zoom + H2;
        }
      }
      liverTarget = near;
      liverTaken = HeroFx::liverPulled(pose);
      liverTakenAt = timeSeconds;
      continue;
    }
    if (f.ownerId != view.state.playerId ||
        std::abs(f.ageMs / 1000.0f - pose.sinceContact) > 0.1f) {
      continue;
    }
    // This punch's own events, by when they came.
    using M = Arena::WadeMoment;
    const M moment = static_cast<M>(f.moment);
    if (view.castVariant != Arena::WadeForm::Paw &&
        (moment == M::Counter || moment == M::Called)) {
      pose.hot = true;
    }

  }
  pose.frames = clip.frames;
  pose.fps = clip.fps;
  pose.cells = &clip.fists[direction * clip.frames];
  pose.feetX = feet.x;
  pose.feetY = feet.y;
  pose.scale = body.scale;
  pose.dirX = view.castDirX;
  pose.dirY = view.castDirY;
  if (std::hypot(pose.dirX, pose.dirY) < 0.01f)
    pose.dirX = 1.0f;
  pose.reach = Config::Wade::HOOK_REACH;
  pose.arcDegrees = Config::Wade::HOOK_ARC_DEGREES;
  pose.size = view.castVariant == Arena::WadeForm::Paw ? 0.65f : 1.0f;
  return true;
}

void ArenaView::drawWadeStates(ImDrawList *dl,
                               const ArenaClient::PlayerView &view,
                               const ActorSheet &body, const ActorAnim &clip,
                               float elapsed, ImVec2 feet, bool front) {
  using namespace Arena::Tuning;
  const uint8_t mode = view.state.kitMode;
  const AnimState &anim = playerAnim[view.state.playerId];
  const WadeView &wv = wadeViews[view.state.playerId];
  HeroFx::WadeBody b{};
  b.x = feet.x;
  b.y = feet.y;
  b.dirX = anim.faceX;
  b.dirY = anim.faceY;
  b.now = timeSeconds;
  const float facing = std::hypot(b.dirX, b.dirY);
  b.dirX = facing > 0.01f ? b.dirX / facing : 0.0f;
  b.dirY = facing > 0.01f ? b.dirY / facing : 1.0f;
  if (!clip.fists.empty()) {
    const int frame = actorFrameIndex(clip, elapsed, true, -1);
    const PunchFx::Cell &cell =
        clip.fists[anim.direction * clip.frames + frame];
    b.leadX = feet.x + cell.left.x * body.scale;
    b.leadY = feet.y + cell.left.y * body.scale;
    b.rearX = feet.x + cell.right.x * body.scale;
    b.rearY = feet.y + cell.right.y * body.scale;
  }
  if (mode & WADE_GUARD_BIT) {
    HeroFx::guardHeld(*spells, b, timeSeconds - wv.since, view.hitMs / 1000.0f,
                      front);
    if (!front && (mode & WADE_CLINCH_BIT))
      HeroFx::clinch(*spells, b);
  }
  if (mode & WADE_FINAL_BIT)
    HeroFx::finalRound(*spells, b, front);
  if (!front && (mode & WADE_BELL_BIT)) {
    HeroFx::freshLegs(*spells, b, view.state.vx, view.state.vy);
  }
  if (front) {
    if (mode & WADE_COUNTER_BIT)
      HeroFx::counterReady(*spells, b);
    if (mode & WADE_SPENT_BIT)
      HeroFx::spent(*spells, b);
    if (mode & WADE_SITTING_BIT) {
      HeroFx::onTheStool(*spells, b, timeSeconds - wv.since);
    }
  }
  flushSpells(dl);
}

void ArenaView::drawWadeGhosts(ImDrawList *dl,
                               const ArenaClient::PlayerView &view,
                               const ActorSheet &body, const ActorAnim &clip,
                               float elapsed, ImVec2 feet) {
  const AnimState &anim = playerAnim[view.state.playerId];
  auto ghost = [&](ImVec2 at, float back, ImU32 tint) {
    drawActorFrame(dl, body, clip, anim.direction,
                   std::max(0.0f, elapsed - back), at, 1.0f, tint, true, -1,
                   0.0f, false, 0, 0);
  };
  const float frame = 1.0f / clip.fps;
  // Which way he faces, as a step on the screen.
  const float facing = std::max(0.01f, std::hypot(anim.faceX, anim.faceY));
  const float dirX = anim.faceX / facing, dirY = anim.faceY / facing;
  if (anim.clip == "step") {
    // Ink left along the way he came.
    const WadeView &wv = wadeViews[view.state.playerId];
    const ImVec2 from = toScreen(wv.stepX, wv.stepY);
    const float length = static_cast<float>(clip.frames) / clip.fps;
    const float left = std::max(0.0f, 1.0f - elapsed / length);
    for (int i = 0; i < 3; i++) {
      const float u = 0.1f + 0.27f * i;
      ghost(ImVec2(from.x + (feet.x - from.x) * u,
                   from.y + (feet.y - from.y) * u),
            0.0f, IM_COL32(0, 0, 0, static_cast<int>((90 + 45 * i) * left)));
    }
    return;
  }
  if (anim.clip == "slip") {
    // Where his head was: the blow goes through this.
    const float length = static_cast<float>(clip.frames) / clip.fps;
    const float left = std::max(0.0f, 1.0f - elapsed / length);
    const float side = std::max(0.0f, std::min(1.0f, elapsed / 0.08f));
    for (int i = 2; i >= 0; i--) {
      // Back and to his side: clear of his body whichever way he faces.
      const float out = (15.0f + 13.0f * i) * side;
      const float back = (6.0f + 6.0f * i) * side;
      ghost(ImVec2(feet.x + dirY * out - dirX * back,
                   feet.y - dirX * out * 0.8f - dirY * back * Ground::SQUASH),
            frame * (i + 1),
            IM_COL32(0, 0, 0,
                     static_cast<int>((190 - 50 * i) *
                                      std::min(1.0f, left * 2.0f))));
    }
    return;
  }
  auto punch = punchPoses.find(view.state.playerId);
  if (punch != punchPoses.end() && punch->second.finalRound) {
    // Faster than the eye: the arm is in two places.
    ghost(ImVec2(feet.x - dirX * 9.0f, feet.y - dirY * 9.0f * Ground::SQUASH),
          frame, IM_COL32(255, 190, 80, 110));
  }
}

void ArenaView::drawWadeFloor(ImDrawList *dl) {
  for (const ArenaClient::Fx &f : arena->effects()) {
    if (f.ownerId == 0 || f.moment == 0 || !inSight(f.x, f.y, f.value)) {
      continue;
    }
    const ImVec2 at = toScreen(f.x, f.y);
    spells->setAlphaScale(fxAlpha(f.ownerId));
    HeroFx::wadeMomentFloor(*spells, static_cast<Arena::WadeMoment>(f.moment),
                            at.x, at.y, f.ageMs / 1000.0f);
    flushSpells(dl);
  }
  spells->setAlphaScale(1.0f);
}

HeroFx::MinaShot ArenaView::minaShot(const ArenaClient::Fx &f) const {
  const ImVec2 at = toScreen(f.x, f.y), from = toScreen(f.x2, f.y2);
  return {f.mina,
          at.x,
          at.y,
          f.value,
          f.value2,
          from.x,
          from.y,
          f.ageMs / 1000.0f,
          f.x * 0.37f + f.y * 0.11f,
          f.param != 0};
}

void ArenaView::drawMinaMoments(ImDrawList *dl, bool floor) {
  namespace M = Config::Mina;
  using MM = Arena::MinaMoment;
  for (const ArenaClient::Fx &f : arena->effects()) {
    if (f.mina == MM::None || !inSight(f.x, f.y, f.value))
      continue;
    const HeroFx::MinaShot shot = minaShot(f);
    spells->setAlphaScale(fxAlpha(f.minaId));
    if (floor) {
      HeroFx::minaFloor(*spells, shot);
      flushSpells(dl);
      continue;
    }
    if (f.mina == MM::BigFuse) {
      // The bomb itself, shaking itself apart as it draws the light in.
      const float u = f.ageMs / M::BIG_FUSE_MS;
      const float jitter = 3.0f * u * std::sin(shot.age * 90.0f);
      drawMinaBomb(dl, ImVec2(shot.x + jitter, shot.y - 26.0f),
                   26.0f * (1.0f - 0.45f * u * u), true, 0.0f, 0.0f, -1.0f);
    }
    HeroFx::minaAir(*spells, shot);
    flushSpells(dl);
    // Felt in the camera by her own player only.
    if (f.minaId != localId())
      continue;
    const float heat = 0.5f + 0.05f * f.value2;
    if (f.mina == MM::BigFuse) {
      effectFx.kick(2.0f * f.ageMs / M::BIG_FUSE_MS);
    } else if (f.mina == MM::BigOne && shot.age < 0.3f) {
      effectFx.kick(M::BIG_SHAKE * heat * (1.0f - shot.age / 0.45f));
    } else if (f.mina == MM::Detonate && shot.age < 0.08f) {
      effectFx.kick(M::BLAST_SHAKE * heat);
    }
  }
  spells->setAlphaScale(1.0f);
}

HeroFx::VolgoreShot ArenaView::volgoreShot(const ArenaClient::Fx& f) const {
  // They stay with him: the chain ends in his fist.
  float x = f.x, y = f.y;
  auto owner = arena->players().find(f.ownerId);
  if (owner != arena->players().end()) {
    x = owner->second.x, y = owner->second.y;
    if (f.ownerId == localId()) localPosition(x, y);
  }
  const ImVec2 at = toScreen(x, y);
  const float angle =
      f.kind == GameEventKind::Cone ? Ground::angle(f.x2, f.y2) : 0.0f;
  return {f.volgore,
          at.x,
          at.y,
          f.value,
          f.value2 * PI / 180.0f,
          angle,
          f.ageMs / 1000.0f,
          f.x * 0.37f + f.y * 0.11f};
}

void ArenaView::drawVolgoreMoments(ImDrawList* dl, bool floor) {
  namespace V = Config::Volgore;
  using VM = Arena::VolgoreMoment;
  for (const ArenaClient::Fx& f : arena->effects()) {
    if (f.volgore == VM::None || !inSight(f.x, f.y, f.value)) continue;
    const HeroFx::VolgoreShot shot = volgoreShot(f);
    spells->setAlphaScale(fxAlpha(f.ownerId));
    if (floor) {
      HeroFx::volgoreFloor(*spells, shot);
      flushSpells(dl);
      continue;
    }
    const float hand = 34.0f;  // his fist, over his feet
    if (f.volgore == VM::Drag) {
      const float out = HeroFx::dragOut(shot.age, shot.radius) * shot.radius;
      const float fade = std::min(1.0f, (f.lifeMs - f.ageMs) / 120.0f);
      for (int i = 0; i < V::DRAG_CHAINS; i++) {
        const float a =
            shot.angle + shot.arc * ((i + 0.5f) / V::DRAG_CHAINS - 0.5f);
        const ImVec2 to(std::cos(a) * out,
                        std::sin(a) * out * Ground::SQUASH + hand - 14.0f);
        drawThrownChain(dl, ImVec2(shot.x, shot.y - hand),
                        std::atan2(to.y, to.x), std::hypot(to.x, to.y), fade);
      }
    } else if (f.volgore == VM::Gore) {
      const float after =
          shot.age - (V::GORE_TEAR_MS + V::GORE_SPLIT_MS) / 1000.0f;
      const float fade = 1.0f - std::max(0.0f, after / 0.14f);
      for (int side = -1; fade > 0.0f && side <= 1; side += 2) {
        const HeroFx::RipHead hook = HeroFx::goreHook(shot, shot.age, side);
        const ImVec2 to(hook.x, hook.y + hand);
        drawThrownChain(dl, ImVec2(shot.x, shot.y - hand),
                        std::atan2(to.y, to.x), std::hypot(to.x, to.y), fade);
      }
    } else if (f.volgore == VM::Rip) {
      const float fade = 1.0f - std::max(0.0f, (shot.age - 0.22f) / 0.14f);
      if (fade > 0.0f) {
        const HeroFx::RipHead head =
            HeroFx::ripHead(shot, HeroFx::ripSweep(shot.age));
        const ImVec2 to(head.x, head.y + hand);
        drawThrownChain(dl, ImVec2(shot.x, shot.y - hand),
                        std::atan2(to.y, to.x), std::hypot(to.x, to.y), fade);
      }
    }
    HeroFx::volgoreAir(*spells, shot);
    flushSpells(dl);
    if (f.ownerId != localId()) continue;
    // Felt in the camera by his own player only.
    const float amp = f.volgore == VM::RedPress    ? V::PRESS_SHAKE
                      : f.volgore == VM::RedSave   ? V::SAVE_SHAKE
                      : f.volgore == VM::RedFilled ? V::FILLED_SHAKE
                                                   : 0.0f;
    const float t = HeroFx::volgoreBurst(f.volgore, shot.age);
    if (amp <= 0.0f || t < 0.0f || t >= 0.4f) continue;
    effectFx.kick(amp * (1.0f - t / 0.4f));
    if (t < 0.05f && f.volgore != VM::RedFilled) {
      float core[3];
      SpellFx::coreTone(SpellFx::Palette::Blood, core);
      ImpactFrame::trigger(core, shot.x, shot.y - hand);
    }
  }
  spells->setAlphaScale(1.0f);
}

void ArenaView::drawMinaDark(ImDrawList *dl) {
  namespace M = Config::Mina;
  float flash = 0.0f;
  minaDarkness = 0.0f;
  for (const ArenaClient::Fx &f : arena->effects()) {
    const float age = f.ageMs / 1000.0f;
    if (f.volgore == Arena::VolgoreMoment::RedSave) {
      const bool his = f.ownerId == localId();
      if (his || inSight(f.x, f.y, f.value))
        minaDarkness =
            std::max(minaDarkness, HeroFx::volgoreDark(age) *
                                       (his ? Config::Volgore::SAVE_DARK
                                            : Config::Volgore::SAVE_DARK_ALLY));
      continue;
    }
    const bool mine = f.minaId == localId();
    if (f.mina == Arena::MinaMoment::BigFuse) {
      if (!mine && !inSight(f.x, f.y, f.value))
        continue;
      minaDarkness =
          std::max(minaDarkness, HeroFx::minaDark(age) *
                                     (mine ? M::BIG_DARK : M::BIG_DARK_ALLY));
    } else if (f.mina == Arena::MinaMoment::BigOne && mine &&
               !ImpactFrame::calm()) {
      // Bright as it goes off: the floor burns white and every body is a
      // black shape against it (the impact frame, lit), then it drains away.
      // Once per Big One, so far under three flashes a second.
      if (age < 0.05f) {
        const float white[3] = {6.4f, 5.6f, 3.6f};
        const ImVec2 at = toScreen(f.x, f.y);
        ImpactFrame::trigger(white, at.x, at.y);
      }
      const float u = age / 0.26f;
      if (u < 1.0f)
        flash = std::max(flash, 0.55f * (1.0f - u) * (1.0f - u));
    }
  }
  if (minaDarkness <= 0.0f && (flash <= 0.0f || ImpactFrame::active()))
    return;
  const float w = Config::Screen::WIDTH, h = Config::Screen::HEIGHT;
  const ImVec2 a(-w * 2.0f, -h * 2.0f), b(w * 3.0f, h * 3.0f);
  beginMatte(dl);
  if (minaDarkness > 0.0f)
    dl->AddRectFilled(a, b,
                      IM_COL32(3, 3, 9, static_cast<int>(255 * minaDarkness)));
  else
    dl->AddRectFilled(a, b,
                      IM_COL32(255, 238, 200, static_cast<int>(255 * flash)));
  endMatte(dl);
  // Her backflip stays lit: it is the one thing to watch in the dark.
  if (minaDarkness > 0.0f) {
    for (LiveHeroes::Draw flip : minaFlips) {
      flip.shadow = false;
      liveHeroes.queue(dl, flip);
    }
  }
}

bool ArenaView::drawWadeEffect(ImDrawList *dl, const ArenaClient::Fx &f) {
  auto owner = arena->players().find(f.ownerId);
  if (owner == arena->players().end() ||
      owner->second.state.characterId != Arena::CharacterId::Wade) {
    return false;
  }
  const float age = f.ageMs / 1000.0f;
  if (f.kind == GameEventKind::Slash || f.kind == GameEventKind::DashTrail) {
    return true; // his fists and his ink show these
  }
  if (f.moment != 0) {
    const auto moment = static_cast<Arena::WadeMoment>(f.moment);
    // The Liver cone stays where it hit, the size it hits.
    if (moment == Arena::WadeMoment::LiverConeHit) {
      const ImVec2 at = toScreen(f.x, f.y - PUNCH_HEIGHT);
      // Down the cone: from Wade's side of it, which the server's cone has.
      float dx = 1.0f, dy = 0.0f;
      for (const ArenaClient::Fx &c : arena->effects()) {
        if (c.ownerId == f.ownerId &&
            c.moment == static_cast<uint8_t>(Arena::WadeMoment::LiverCone) &&
            std::abs(c.ageMs - f.ageMs) < 50.0f) {
          dx = c.x2, dy = c.y2;
        }
      }
      HeroFx::liverConeHit(*spells, at.x, at.y, dx, dy, f.value, age,
                           f.x * 0.37f + f.y * 0.11f);
      flushSpells(dl);
      return true;
    }
    if (moment == Arena::WadeMoment::LiverCone) {
      // The Liver Shot's blast is his other big payoff.
      if (f.ownerId == localId() && age < 0.12f) {
        float core[3];
        SpellFx::coreTone(SpellFx::Palette::Bruise, core);
        const ImVec2 hit = toScreen(f.x, f.y - PUNCH_HEIGHT);
        ImpactFrame::trigger(core, hit.x, hit.y);
      }
      const ImVec2 at = toScreen(f.x, f.y - PUNCH_HEIGHT);
      HeroFx::liverCone(*spells, at.x, at.y, f.x2, f.y2, f.value, f.value2,
                        age);
      flushSpells(dl);
      return true;
    }
    // They stay with him as he moves.
    float x = owner->second.x, y = owner->second.y;
    if (f.ownerId == localId())
      localPosition(x, y);
    const ImVec2 at = toScreen(x, y);
    if (moment == Arena::WadeMoment::GuardRelease) {
      HeroFx::guardRelease(*spells, at.x, at.y, f.x2, f.y2, f.value, f.value2,
                           age);
    } else {
      HeroFx::wadeMomentAir(*spells, moment, at.x, at.y, age);
    }
    flushSpells(dl);
    return true;
  }
  if (f.kind != GameEventKind::HitSpark)
    return false;
  auto views = wadeViews.find(f.ownerId);
  if (views == wadeViews.end())
    return false;
  // Which of his last two punches did it.
  for (const WadeView::Thrown &thrown : views->second.thrown) {
    if (!thrown.any)
      continue;
    HeroFx::PunchPose pose = thrown.pose;
    const float since = owner->second.actionSeconds - thrown.contactAt;
    if (std::abs(age - since) > 0.1f)
      continue;
    if (&thrown != &views->second.thrown[0] || !punchPoses.count(f.ownerId)) {
      pose.sinceContact = since;
      pose.holding = false;
    }
    const ImVec2 at = toScreen(f.x, f.y - PUNCH_HEIGHT);
    // A punch's first hit is his target; the rest of a hook's pack get less.
    const bool last = &thrown == &views->second.thrown[0];
    // Keyed by the punch itself, so it stays the same one when he throws
    // the next (it was by slot, and the Liver cone jumped to half size).
    const bool target = burstsShown[{f.ownerId, thrown.contactAt}]++ == 0;
    (void)last;
    HeroFx::punchImpact(*spells, pose, at.x, at.y, target ? 1.0f : 0.5f,
                        f.x + f.y);
    flushSpells(dl);
    // The Power Shot is the one blow loud enough for an impact frame
    // (the mock-up: "one dark frame freezes both silhouettes").
    if (target && f.ownerId == localId() && age < 0.12f &&
        pose.punch.kind == PunchFx::Kind::Uppercut) {
      float core[3];
      SpellFx::coreTone(SpellFx::Palette::Amber, core);
      ImpactFrame::trigger(core, at.x, at.y);
    }
    return true;
  }
  return false;
}

void ArenaView::updateHands() {
  // A blow reaches the client as the tether from the Hand to whoever it hit.
  constexpr float SAME_PLACE = 60.0f; // he walks between server updates
  for (const auto &[id, view] : arena->players()) {
    if (view.state.characterId != Arena::CharacterId::Valthor ||
        Arena::Tuning::valthorRitual(view.state.kitDetail) !=
            Arena::Tuning::ValthorSpell::HandBelow) {
      // The last blow plays out after the ritual ends.
      auto old = handViews.find(id);
      if (old != handViews.end() &&
          timeSeconds - old->second.blowAt > HeroFx::HAND_STRIKE_SECONDS) {
        handViews.erase(old);
      }
      continue;
    }
    auto [it, fresh] = handViews.try_emplace(id);
    HandView &hand = it->second;
    if (fresh)
      hand.since = timeSeconds;
    const float handX = view.state.x + Config::Valthor::HAND_OFFSET;
    for (const ArenaClient::Fx &f : arena->effects()) {
      if (f.kind != GameEventKind::Tether || f.theme != VfxTheme::Shadow ||
          std::abs(f.x - handX) > SAME_PLACE ||
          std::abs(f.y - view.state.y) > SAME_PLACE) {
        continue;
      }
      const float at = timeSeconds - f.ageMs / 1000.0f;
      if (at < hand.blowAt + 0.3f)
        continue; // the one we already have
      hand.blowAt = at;
      hand.blowX = f.x2;
      hand.blowY = f.y2;
      hand.blowGrown = view.state.resource / 255.0f;
    }
  }
  for (auto it = handViews.begin(); it != handViews.end();) {
    it =
        arena->players().count(it->first) ? std::next(it) : handViews.erase(it);
  }
}

bool ArenaView::shownByHand(const ArenaClient::Fx &f) const {
  const bool tether =
      f.kind == GameEventKind::Tether && f.theme == VfxTheme::Shadow;
  const bool burst =
      f.kind == GameEventKind::Burst && f.theme == VfxTheme::Shadow;
  const bool ring = f.kind == GameEventKind::Ring && f.theme == VfxTheme::Steel;
  if (!tether && !burst && !ring)
    return false;
  const float x = tether ? f.x2 : f.x, y = tether ? f.y2 : f.y;
  for (const auto &[id, hand] : handViews) {
    if (x == hand.blowX && y == hand.blowY &&
        std::abs(timeSeconds - f.ageMs / 1000.0f - hand.blowAt) < 0.1f) {
      return true;
    }
  }
  return false;
}

void ArenaView::drawEntities(ImDrawList *dl) {
  struct Item {
    float depth;
    int kind; // 0 player, 1 enemy, 2 pickup, 3 ship, 4 Nyx's CRT, 5 swarm,
              // 6 Gravon's blade on a carrier's back, 7 a terrain rock,
              // 8 Kade's mirror, 9 a prop, 10 an objective's set piece,
              // 11 a shut instance door, 12 Valthor's Hand Below, 13 its fist
              // under whoever it struck
    const void *ptr;
    uint32_t id;
    float x, y;
  };
  std::vector<Item> items;
  items.reserve(128);
  if (roomsOn())
    lightRooms();
  updateRelics();
  updateHands();
  punchPoses.clear();
  bodyQuads.clear();
  drawWadeFloor(dl);
  drawMinaMoments(dl, true);
  drawVolgoreMoments(dl, true);

  uint32_t me = localId();
  const Player &local = prediction->getLocalPlayer();
  for (const auto &[id, view] : arena->players()) {
    float x = view.x, y = view.y;
    if (id == me) {
      // Draw the local player where prediction puts them: no input lag.
      x = local.x;
      y = local.y;
    }
    items.push_back({y, 0, &view, id, x, y});
    if (view.state.characterId == Arena::CharacterId::Nyx) {
      updateNyxView(view.state);
      using namespace Arena::NyxMode;
      uint8_t form = self(view.state.kitMode);
      // The CRT on the floor while she is a swarm.
      if (form != Body && form != Dropping && form != Reforming) {
        items.push_back({view.state.propY, 4, &view, id, view.state.propX,
                         view.state.propY});
      }
      // Her swarm, drawn over whoever it rides.
      if (swarm(view.state.kitMode) != SwarmHome) {
        const NyxView &nv = nyxViews[id];
        items.push_back(
            {nv.swarmY + 30.0f, 5, &view, id, nv.swarmX, nv.swarmY});
      }
    }
    if (view.state.characterId == Arena::CharacterId::Valthor &&
        Arena::Tuning::valthorRitual(view.state.kitDetail) ==
            Arena::Tuning::ValthorSpell::HandBelow) {
      const float handX = x + Config::Valthor::HAND_OFFSET;
      items.push_back({y + 1.0f, 12, &view, id, handX, y});
    }
    if (auto hand = handViews.find(id);
        hand != handViews.end() &&
        timeSeconds - hand->second.blowAt < HeroFx::HAND_STRIKE_SECONDS) {
      // Behind the one it hits, so they stay readable against it.
      const HandView &h = hand->second;
      items.push_back({h.blowY - 1.0f, 13, &h, id, h.blowX, h.blowY});
    }
    if (view.state.characterId == Arena::CharacterId::Gravon) {
      updateGravonView(view.state);
      if (Arena::GravonMode::form(view.state.kitMode) ==
          Arena::GravonMode::Carried) {
        // On the carrier's back: in front of them when they face away.
        uint32_t carrierId = static_cast<uint32_t>(view.state.kitX);
        auto anim = playerAnim.find(carrierId);
        int dir = anim == playerAnim.end() ? 0 : anim->second.direction;
        bool facingAway = dir >= 3 && dir <= 5;
        float cx = x, cy = y;
        if (carrierId == me) {
          cx = local.x;
          cy = local.y;
        } else {
          auto carrier = arena->players().find(carrierId);
          if (carrier != arena->players().end()) {
            cx = carrier->second.x;
            cy = carrier->second.y;
          }
        }
        items.push_back(
            {cy + (facingAway ? 0.5f : -0.5f), 6, &view, carrierId, cx, cy});
      }
    }
  }
  for (const auto &[id, view] : arena->enemies()) {
    // Fog of war. A wall never hides something that is fighting you.
    const bool fighting =
        view.state.state == static_cast<uint8_t>(EnemyState::Attack) ||
        view.state.state == static_cast<uint8_t>(EnemyState::Chase);
    if (!inSight(view.x, view.y, roomsOn() && fighting ? 1.0f : 0.0f))
      continue;
    // Grappled foes are in their captor's arms: draw them just in front of
    // or behind him, as his animation says.
    const CarryPoint *carrier = (view.state.flags & EnemyFlags::Grappled)
                                    ? carrierNear(view.x, view.y)
                                    : nullptr;
    float depth = carrier ? carrier->worldY + (carrier->front ? 0.5f : -0.5f)
                  : (view.state.flags & EnemyFlags::Grappled) ? view.y + 80.0f
                                                              : view.y;
    items.push_back({depth, 1, &view, id, view.x, view.y});
  }
  for (const ArenaClient::Zone &zone : arena->zones()) {
    if (zone.variant != Arena::KadeMode::MirrorZone)
      continue;
    items.push_back({zone.y, 8, &zone, zone.id, zone.x, zone.y});
  }
  for (const auto &[id, item] : prediction->getWorldItems()) {
    if (!wasSeen(item.x, item.y))
      continue;
    items.push_back({item.y - 1.0f, 2, nullptr, item.itemId, item.x, item.y});
  }
  if (arena->hasMatch()) {
    items.push_back({arena->match().shipY, 3, nullptr, 0, 0, 0});
  }
  // The planet's scenery and the objectives' set pieces stand in the world
  // too (ArenaWorld.cpp). Only what is near the view is sorted.
  {
    const float reachX = Config::Screen::WIDTH * 0.5f / camera->zoom + 500.0f;
    const float reachY = Config::Screen::HEIGHT * 0.5f / camera->zoom + 700.0f;
    if (props) {
      for (size_t i = 0; i < props->size(); i++) {
        const MapProp &prop = (*props)[i];
        if (std::abs(prop.x - camera->x) > reachX ||
            std::abs(prop.y - camera->y) > reachY) {
          continue;
        }
        if (prop.kind == "skyline")
          continue; // drawn in the distance
        if (roomsOn()) {
          // Several parts, so a hero can stand between an arch's two piers.
          for (int part = 0; part < roomParts(prop); part++) {
            items.push_back({roomDepth(prop, part), 20 + part, &prop,
                             static_cast<uint32_t>(i), prop.x, prop.y});
          }
          continue;
        }
        items.push_back(
            {prop.y, 9, &prop, static_cast<uint32_t>(i), prop.x, prop.y});
      }
    }
    for (const auto &[id, objective] : prediction->getObjectives()) {
      if (std::abs(objective.x - camera->x) > reachX ||
          std::abs(objective.y - camera->y) > reachY) {
        continue;
      }
      items.push_back(
          {objective.y, 10, &objective, id, objective.x, objective.y});
    }
  }
  // Terrain stands in the world like anything else: what is south of a rock
  // is drawn over it, what is north is hidden behind it.
  if (const CollisionSystem *solid = prediction->getCollisionSystem()) {
    for (const CollisionShape &shape : solid->getShapes()) {
      if (!CollisionSystem::isTerrain(shape))
        continue;
      items.push_back({shape.aabb.y + shape.aabb.height, 7, &shape, 0,
                       shape.aabb.x, shape.aabb.y});
    }
    // Instance doors that are shut (they draw nothing once open).
    for (const CollisionShape &shape : solid->getShapes()) {
      if (roomsOn() || !solid->isClosedDoor(shape))
        continue;
      const float cy = shape.aabb.y + shape.aabb.height * 0.5f;
      items.push_back({cy, 11, &shape,
                       static_cast<uint32_t>(CollisionSystem::doorOf(shape)),
                       shape.aabb.x + shape.aabb.width * 0.5f, cy});
    }
  }

  // The hull is a long diagonal, so one depth cannot place everything
  // around it: anything standing south of the hull's footprint (the current
  // tier's "hull" boxes under it) is in front of the whole ship, even north
  // of its centre, and anything north of it is behind, even south of it.
  if (arena->hasMatch()) {
    if (const CollisionSystem *solid = prediction->getCollisionSystem()) {
      float shipY = arena->match().shipY;
      for (Item &item : items) {
        if (item.kind == 3 || item.kind == 7 || item.kind == 9 ||
            item.kind >= 20)
          continue;
        for (const CollisionShape &shape : solid->getShapes()) {
          if (!solid->isActiveHull(shape))
            continue;
          const AABB &b = shape.aabb;
          if (item.x < b.x || item.x > b.x + b.width)
            continue;
          // Only things on the wrong side of the ship's depth move; both
          // keep their order among themselves.
          if (item.y >= b.y + b.height && item.depth <= shipY) {
            item.depth =
                shipY + 1.0f + (item.depth - (shipY - 1000.0f)) * 0.001f;
          } else if (item.y <= b.y && item.depth >= shipY) {
            item.depth = shipY - 1.0f - (shipY + 1000.0f - item.depth) * 0.001f;
          }
          break;
        }
      }
    }
  }

  std::sort(items.begin(), items.end(),
            [](const Item &a, const Item &b) { return a.depth < b.depth; });

  // The look: every entity's shadow lies under every entity. Shadows go to
  // draw channel 0 (matte), bodies and their effects to channel 1.
  const bool shadowPass = look.layer != nullptr;
  if (shadowPass) {
    dl->AddCallback(matteCallback, nullptr);
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    dl->AddCallback(glowCallback, nullptr);
    look.shadowChannel = true;
  }

  for (const Item &item : items) {
    if (item.kind >= 20) {
      const MapProp &prop = *static_cast<const MapProp *>(item.ptr);
      if (!drawRoomPiece(dl, prop, item.id * 7919u + 17u, item.kind - 20)) {
        drawProp(dl, prop, item.id);
      }
      continue;
    }
    switch (item.kind) {
    case 0:
      drawPlayer(dl, *static_cast<const ArenaClient::PlayerView *>(item.ptr),
                 item.x, item.y, item.id == me);
      break;
    case 1:
      bodyLog = &bodyQuads;
      drawEnemy(dl, *static_cast<const ArenaClient::EnemyView *>(item.ptr));
      bodyLog = nullptr;
      break;
    case 2:
      drawPickup(dl, item.id, item.x, item.y);
      break;
    case 3:
      drawShip(dl);
      break;
    case 12: {
      const auto &view =
          *static_cast<const ArenaClient::PlayerView *>(item.ptr);
      const HandView &hand = handViews.at(item.id);
      const ImVec2 at = toScreen(item.x, item.y);
      spells->setAlphaScale(fxAlpha(item.id));
      HeroFx::handAtRest(*spells, at.x, at.y, view.state.resource / 255.0f,
                         timeSeconds - hand.since, timeSeconds - hand.blowAt);
      flushSpells(dl);
      spells->setAlphaScale(1.0f);
      break;
    }
    case 13: {
      const HandView &hand = *static_cast<const HandView *>(item.ptr);
      if (!inSight(item.x, item.y))
        break;
      const ImVec2 at = toScreen(item.x, item.y);
      spells->setAlphaScale(fxAlpha(item.id));
      HeroFx::handStrike(*spells, at.x, at.y, hand.blowGrown,
                         timeSeconds - hand.blowAt);
      flushSpells(dl);
      spells->setAlphaScale(1.0f);
      break;
    }
    case 4:
      drawNyxCrt(dl,
                 static_cast<const ArenaClient::PlayerView *>(item.ptr)->state);
      break;
    case 5:
      drawNyxSwarm(
          dl, static_cast<const ArenaClient::PlayerView *>(item.ptr)->state);
      break;
    case 8:
      drawKadeMirror(dl, *static_cast<const ArenaClient::Zone *>(item.ptr));
      break;
    case 9:
      drawProp(dl, *static_cast<const MapProp *>(item.ptr), item.id);
      break;
    case 10:
      drawObjectiveSite(dl, *static_cast<const ClientObjective *>(item.ptr),
                        item.id);
      break;
    case 11:
      drawDoor(dl, *static_cast<const CollisionShape *>(item.ptr),
               static_cast<int>(item.id));
      break;
    case 7: {
      const auto &rock = *static_cast<const CollisionShape *>(item.ptr);
      // (Isaac's Lifeline once lit the rocks in reach; his lantern kit
      // has no use for them.)
      drawRock(dl, rock, false, false);
      break;
    }
    case 6: {
      auto anim = playerAnim.find(item.id);
      int dir = anim == playerAnim.end() ? 0 : anim->second.direction;
      drawGravonBlade(dl,
                      *static_cast<const ArenaClient::PlayerView *>(item.ptr),
                      toScreen(item.x, item.y), dir);
      break;
    }
    }
  }

  if (shadowPass) {
    look.shadowChannel = false;
    dl->ChannelsMerge();
  }
}

// ---------------------------------------------------------------------------
// Air layer: attacks
// ---------------------------------------------------------------------------

void ArenaView::drawAir(ImDrawList *dl) {
  drawKadeBarriers(dl);
  drawKadeHolograms(dl);
  drawRelicsInFlight(dl);
  drawCrewWorld(dl); // Blessing, Lifeline, help calls (ArenaCrewHud.cpp)
  effectFx.drawVerbs(
      dl, [this](float x, float y) { return toScreen(x, y); },
      [this](uint32_t id, bool isEnemy, float &x, float &y) {
        if (isEnemy) {
          auto it = arena->enemies().find(id);
          if (it == arena->enemies().end())
            return false;
          x = it->second.x;
          y = it->second.y;
          return inSight(x, y);
        }
        if (id == localId())
          return localPosition(x, y);
        auto it = arena->players().find(id);
        if (it == arena->players().end())
          return false;
        x = it->second.x;
        y = it->second.y;
        return true;
      });
  // A hook sweeps over everyone it hits.
  for (const auto &[id, punch] : punchPoses) {
    spells->setAlphaScale(fxAlpha(id));
    HeroFx::punchSweep(*spells, punch, true);
    flushSpells(dl);
  }
  spells->setAlphaScale(1.0f);
  // Volgore's thrown chain: only the newest piece of each swing carries the
  // hook (the older pieces are the trail behind it).
  std::unordered_map<uint32_t, const ArenaClient::Fx *> chainHead;
  for (const ArenaClient::Fx &f : arena->effects()) {
    if (f.kind != GameEventKind::Slash || !(f.param & 2))
      continue;
    const ArenaClient::Fx *&best = chainHead[f.ownerId];
    if (!best || f.ageMs < best->ageMs)
      best = &f;
  }
  burstsShown.clear();
  drawMinaMoments(dl, false);
  drawVolgoreMoments(dl, false);
  for (const ArenaClient::Fx &f : arena->effects()) {
    if (f.mina != Arena::MinaMoment::None ||
        f.volgore != Arena::VolgoreMoment::None)
      continue; // drawn above
    if (!inSight(f.x, f.y, f.value))
      continue; // hidden by the fog
    if (shownByHand(f))
      continue;
    if (f.ownerId != 0) {
      spells->setAlphaScale(fxAlpha(f.ownerId));
      const bool drawn = drawWadeEffect(dl, f);
      spells->setAlphaScale(1.0f);
      if (drawn)
        continue;
    }
    // His other punches keep the stock star at its stock length.
    const float lifeMs = f.kind == GameEventKind::HitSpark
                             ? std::min(f.lifeMs, HIT_SPARK_MS)
                             : f.lifeMs;
    if (f.ageMs >= lifeMs)
      continue;
    float t = std::min(1.0f, f.ageMs / lifeMs);
    float fade = 1.0f - t;

    switch (f.kind) {
    case GameEventKind::Slash: {
      // A blade trail: a bright leading edge sweeping across the arc with
      // softer echoes trailing behind it.
      ImVec2 origin = toScreen(f.x, f.y - PROJECTILE_HEIGHT);
      // A swing sweeps level with the ground, at chest height, so it covers
      // what it hits.
      const int swingFrom = dl->VtxBuffer.Size;
      float angle = Ground::angle(f.x2, f.y2);
      float half = f.value2 * 0.5f * PI / 180.0f;
      float sweep = ease(t * 1.7f);
      // param 1: from the swinger's right to their left.
      float way = (f.param & 1) ? -1.0f : 1.0f;
      float start = angle - way * half;
      float head = start + way * 2.0f * half * sweep;
      // The trail behind the head, never past where the swing began.
      auto trailFrom = [&](float length) {
        return way > 0.0f ? std::max(start, head - length)
                          : std::min(start, head + length);
      };
      float radius = f.value * (0.86f + 0.14f * sweep);
      int segments = std::max(8, static_cast<int>(half * radius / 8.0f));
      // Echoes: wider, fainter, slightly smaller.
      for (int i = 3; i >= 1; i--) {
        float r = radius * (1.0f - 0.09f * i);
        float tail = trailFrom(half * (0.5f + 0.35f * i));
        dl->PathArcTo(origin, r, tail, head, segments);
        dl->PathStroke(themeColor(f.theme, (0.55f - 0.13f * i) * fade), 0,
                       radius * 0.11f * (1.0f + 0.5f * i));
      }
      float tail = trailFrom(half * 0.9f);
      dl->PathArcTo(origin, radius, tail, head, segments);
      dl->PathStroke(themeHot(f.theme, 0.85f * fade), 0, radius * 0.13f);
      dl->PathArcTo(origin, radius, trailFrom(half * 0.45f), head, segments);
      dl->PathStroke(IM_COL32(255, 255, 255, static_cast<int>(255 * fade)), 0,
                     radius * 0.05f);
      // Spark at the tip of the swing.
      ImVec2 tip(origin.x + std::cos(head) * radius,
                 origin.y + std::sin(head) * radius);
      dl->AddCircleFilled(tip, radius * 0.07f * fade + 1.0f,
                          themeHot(f.theme, fade));
      layOnGround(dl, swingFrom, origin.y);
      if ((f.param & 2) && chainHead[f.ownerId] == &f) {
        const ImVec2 out(std::cos(head) * radius,
                         std::sin(head) * radius * Ground::SQUASH);
        drawThrownChain(dl, origin, std::atan2(out.y, out.x),
                        std::hypot(out.x, out.y), fade);
      }
      break;
    }
    case GameEventKind::Cone: {
      const int coneFrom = dl->VtxBuffer.Size;
      ImVec2 origin = toScreen(f.x, f.y);
      float angle = Ground::angle(f.x2, f.y2);
      float half = f.value2 * 0.5f * PI / 180.0f;
      float reach = f.value * (0.35f + 0.65f * ease(t * 2.2f));
      sector(dl, origin, reach, angle, half, themeColor(f.theme, 0.38f * fade),
             themeHot(f.theme, 0.85f * fade), 2.5f);
      // Streaks radiating outward sell the direction.
      for (int i = -2; i <= 2; i++) {
        float a = angle + half * 0.38f * i;
        dl->AddLine(ImVec2(origin.x + std::cos(a) * reach * 0.35f,
                           origin.y + std::sin(a) * reach * 0.35f),
                    ImVec2(origin.x + std::cos(a) * reach * 0.95f,
                           origin.y + std::sin(a) * reach * 0.95f),
                    themeHot(f.theme, 0.5f * fade), 2.0f);
      }
      layOnGround(dl, coneFrom, origin.y);
      break;
    }
    case GameEventKind::Burst: {
      float lift = f.param == 1 ? PROJECTILE_HEIGHT : 0.0f;
      ImVec2 centre = toScreen(f.x, f.y - lift);
      float radius = f.value * (0.55f + 0.45f * ease(t * 1.6f));
      // Fire bursts use the explosion sheet from the Unity project.
      auto sheet = fxSprites.find("explosion");
      if (f.theme == VfxTheme::Fire && sheet != fxSprites.end() &&
          f.value >= 40.0f) {
        const FxSprite &sprite = sheet->second;
        int frame =
            std::min(sprite.frames - 1, static_cast<int>(t * sprite.frames));
        float size = f.value * 2.5f;
        float texW = static_cast<float>(sprite.texture->getWidth());
        dl->AddImage(
            textureId(sprite.texture),
            ImVec2(centre.x - size * 0.5f, centre.y - size * 0.62f),
            ImVec2(centre.x + size * 0.5f, centre.y + size * 0.38f),
            ImVec2(frame * sprite.cellW / texW, 0.0f),
            ImVec2((frame + 1) * sprite.cellW / texW, 1.0f),
            IM_COL32(255, 255, 255, static_cast<int>(255 * (1.0f - t * t))));
      }
      dl->AddCircleFilled(centre, radius, themeColor(f.theme, 0.34f * fade),
                          36);
      dl->AddCircleFilled(centre, radius * 0.55f,
                          themeHot(f.theme, 0.40f * fade * fade), 28);
      dl->AddCircle(centre, radius, themeHot(f.theme, 0.9f * fade), 36, 3.0f);
      break;
    }
    case GameEventKind::Ring: {
      if (f.param == 1) {
        // x2, y2: the direction scaled by the half width.
        const float halfWidth = std::max(1.0f, std::hypot(f.x2, f.y2));
        drawMoltenShockwave(dl, toScreen(f.x, f.y), f.x2 / halfWidth,
                            f.y2 / halfWidth, f.value * camera->zoom,
                            halfWidth * camera->zoom, t,
                            static_cast<uint32_t>(f.x * 7.0f + f.y * 13.0f));
        break;
      }
      const int ringFrom = dl->VtxBuffer.Size;
      ImVec2 centre = toScreen(f.x, f.y);
      float radius = f.value * (0.25f + 0.75f * ease(t));
      dl->AddCircle(centre, radius, themeColor(f.theme, 0.9f * fade), 48,
                    2.0f + 5.0f * fade);
      dl->AddCircle(centre, radius * 0.8f, themeHot(f.theme, 0.4f * fade), 40,
                    2.0f);
      layOnGround(dl, ringFrom, centre.y);
      break;
    }
    case GameEventKind::Beam: {
      if (f.theme == VfxTheme::Optic) {
        drawOpticBeam(
            dl, [&](float x, float y) { return toScreen(x, y); }, f.x, f.y,
            f.x2, f.y2, f.value, t, fade,
            isKadeMirrorAt(f.x, f.y) ? KADE_MIRROR_BEAM_LIFT : KADE_BEAM_LIFT,
            isKadeMirrorAt(f.x2, f.y2) ? KADE_MIRROR_BEAM_LIFT
                                       : KADE_BEAM_LIFT);
        break;
      }
      ImVec2 a = toScreen(f.x, f.y - PROJECTILE_HEIGHT);
      ImVec2 b = toScreen(f.x2, f.y2 - PROJECTILE_HEIGHT);
      dl->AddLine(a, b, themeColor(f.theme, 0.5f * fade), f.value * 1.8f);
      dl->AddLine(a, b, themeHot(f.theme, 0.95f * fade),
                  std::max(1.5f, f.value * 0.6f));
      break;
    }
    case GameEventKind::Lob: {
      // Thrown object on an arc, with its shadow sliding along the ground.
      float gx = f.x + (f.x2 - f.x) * t;
      float gy = f.y + (f.y2 - f.y) * t;
      float dx = f.x2 - f.x, dy = f.y2 - f.y;
      float height = (70.0f + std::sqrt(dx * dx + dy * dy) * 0.18f) * 4.0f * t *
                     (1.0f - t);
      ImVec2 ground = toScreen(gx, gy);
      ImVec2 pos(ground.x, ground.y - PROJECTILE_HEIGHT - height);
      drawShadow(dl, ground, 7.0f, 0.3f);
      auto can = fxSprites.find("brew_can");
      if (f.param == 2 && can != fxSprites.end()) {
        const FxSprite &sprite = can->second;
        int frame = static_cast<int>(f.ageMs / 45.0f) % sprite.frames;
        float texW = static_cast<float>(sprite.texture->getWidth());
        dl->AddImage(textureId(sprite.texture), ImVec2(pos.x - 20, pos.y - 20),
                     ImVec2(pos.x + 20, pos.y + 20),
                     ImVec2(frame * sprite.cellW / texW, 0.0f),
                     ImVec2((frame + 1) * sprite.cellW / texW, 1.0f));
      } else {
        float r = f.param == 3 ? 9.0f : 7.0f;
        dl->AddCircleFilled(pos, r + 4.0f, themeColor(f.theme, 0.35f));
        dl->AddCircleFilled(pos, r, IM_COL32(40, 36, 46, 255));
        dl->AddCircle(pos, r, themeHot(f.theme, 1.0f), 16, 2.0f);
      }
      break;
    }
    case GameEventKind::DashTrail: {
      ImVec2 a = toScreen(f.x, f.y - PROJECTILE_HEIGHT);
      ImVec2 b = toScreen(f.x2, f.y2 - PROJECTILE_HEIGHT);
      // Three stacked streaks that thin out as they fade.
      for (int i = -1; i <= 1; i++) {
        ImVec2 off(0.0f, i * 12.0f);
        dl->AddLine(ImVec2(a.x, a.y + off.y), ImVec2(b.x, b.y + off.y),
                    themeColor(f.theme, (i == 0 ? 0.75f : 0.4f) * fade),
                    (i == 0 ? 10.0f : 5.0f) * fade + 1.0f);
      }
      dl->AddCircleFilled(a, 16.0f * fade, themeColor(f.theme, 0.3f * fade));
      break;
    }
    case GameEventKind::Tether: {
      ImVec2 a = toScreen(f.x, f.y - PROJECTILE_HEIGHT);
      ImVec2 b = toScreen(f.x2, f.y2 - PROJECTILE_HEIGHT);
      float alpha = std::min(1.0f, fade * 2.5f);
      // A gently waving strand of light.
      const int steps = 14;
      float nx = -(b.y - a.y), ny = b.x - a.x;
      float len = std::sqrt(nx * nx + ny * ny);
      if (len > 0.001f) {
        nx /= len;
        ny /= len;
      }
      for (int i = 0; i <= steps; i++) {
        float u = static_cast<float>(i) / steps;
        float wave = std::sin(u * PI * 3.0f + timeSeconds * 12.0f) * 6.0f *
                     std::sin(u * PI);
        dl->PathLineTo(ImVec2(a.x + (b.x - a.x) * u + nx * wave,
                              a.y + (b.y - a.y) * u + ny * wave));
      }
      dl->PathStroke(themeHot(f.theme, 0.9f * alpha), 0, 3.5f);
      dl->AddLine(a, b, themeColor(f.theme, 0.3f * alpha), 8.0f);
      dl->AddCircleFilled(b, 9.0f, themeColor(f.theme, 0.5f * alpha));
      break;
    }
    case GameEventKind::HitSpark: {
      // Four-point star that snaps open and vanishes.
      ImVec2 centre = toScreen(f.x, f.y - 26.0f);
      float size = f.value * (0.5f + 0.5f * ease(t * 2.0f));
      float spin = f.x2;
      for (int i = 0; i < 4; i++) {
        float a = spin + i * PI * 0.5f;
        float len = size * (i % 2 == 0 ? 1.0f : 0.6f);
        ImVec2 tip(centre.x + std::cos(a) * len, centre.y + std::sin(a) * len);
        ImVec2 back(centre.x - std::cos(a) * len, centre.y - std::sin(a) * len);
        dl->AddLine(back, tip, themeHot(f.theme, fade), 3.0f * fade + 1.0f);
      }
      dl->AddCircleFilled(centre, size * 0.32f, themeHot(f.theme, 0.9f * fade));
      break;
    }
    case GameEventKind::SpawnPuff: {
      ImVec2 centre = toScreen(f.x, f.y);
      float radius = 10.0f + 26.0f * ease(t);
      dl->AddCircle(centre, radius, themeColor(f.theme, 0.8f * fade), 20, 3.0f);
      for (int i = 0; i < 5; i++) {
        float a = i * 1.26f + f.x * 0.01f;
        dl->AddCircleFilled(
            ImVec2(centre.x + std::cos(a) * radius,
                   centre.y + std::sin(a) * radius * 0.6f - 20.0f * t),
            4.0f * fade + 1.0f, themeColor(f.theme, 0.7f * fade));
      }
      break;
    }
    default:
      break;
    }
  }

  // Projectiles
  for (const ArenaClient::Projectile &shot : arena->projectiles()) {
    if (shot.ageMs > shot.lifeMs)
      continue;
    if (!inSight(shot.x, shot.y))
      continue;
    ImVec2 ground = toScreen(shot.x, shot.y);
    ImVec2 pos(ground.x, ground.y - PROJECTILE_HEIGHT);
    float angle = std::atan2(shot.vy, shot.vx);
    drawShadow(dl, ground, shot.radius * 0.7f, 0.25f);

    // Enemy shots get a red rim: threat colour beats genus colour.
    ImU32 rim = shot.fromEnemy ? themeColor(VfxTheme::Danger, 1.0f)
                               : themeHot(shot.theme, 1.0f);
    if (shot.sprite == 1) {
      // Crescent of wind, bowed toward its heading.
      float r = shot.radius * 1.6f;
      ImVec2 centre(pos.x - std::cos(angle) * r * 0.6f,
                    pos.y - std::sin(angle) * r * 0.6f);
      dl->PathArcTo(centre, r, angle - 1.0f, angle + 1.0f, 14);
      dl->PathStroke(themeColor(shot.theme, 0.45f), 0, 11.0f);
      dl->PathArcTo(centre, r, angle - 0.9f, angle + 0.9f, 14);
      dl->PathStroke(themeHot(shot.theme, 0.95f), 0, 4.0f);
    } else if (shot.sprite == 3) {
      // Mina's mini ball: her C4 ball, smaller, rolling, with a lit fuse.
      dl->AddCircleFilled(pos, shot.radius + 3.0f,
                          themeColor(shot.theme, 0.3f));
      drawMinaBomb(dl, pos, shot.radius * 0.75f, false, shot.vx, shot.vy,
                   shot.ageMs / 1000.0f);
      float flicker = 0.5f + 0.5f * std::sin(timeSeconds * 40.0f);
      dl->AddCircleFilled(ImVec2(pos.x + 3, pos.y - shot.radius * 0.7f),
                          2.0f + 1.5f * flicker, themeHot(shot.theme, 1.0f));
    } else {
      // Orb with a short tail.
      ImVec2 tail(pos.x - std::cos(angle) * shot.radius * 2.6f,
                  pos.y - std::sin(angle) * shot.radius * 2.6f);
      dl->AddLine(tail, pos, themeColor(shot.theme, 0.5f), shot.radius * 1.2f);
      dl->AddCircleFilled(pos, shot.radius + 5.0f,
                          themeColor(shot.theme, 0.28f));
      dl->AddCircleFilled(pos, shot.radius, themeColor(shot.theme, 1.0f));
      dl->AddCircleFilled(pos, shot.radius * 0.5f, themeHot(shot.theme, 1.0f));
      dl->AddCircle(pos, shot.radius, rim, 16, 2.0f);
    }
  }
}

// ---------------------------------------------------------------------------
// Overhead: health, status, numbers
// ---------------------------------------------------------------------------

void ArenaView::drawOverhead(ImDrawList *dl) {
  uint32_t me = localId();
  const Player &local = prediction->getLocalPlayer();
  // Declutter (a human's playtest, 2026-12-01): nameplates (health bars,
  // names) are a setting, Z toggles them; your selected target always keeps
  // its bar. Effect icons never show over heads (the frames carry them).
  // Telegraphs, casts, damage numbers and crew alerts always show.
  // A tutorial is about reading health and poise, so they always show.
  overheadDetail =
      nameplates || HeroTutorial::view().phase != HeroTutorial::Phase::Off;
  const ClientPrediction::Selection &chosen = prediction->selected();
  const auto mine = arena->players().find(localId());
  const bool localVolgore =
      mine != arena->players().end() &&
      mine->second.state.characterId == Arena::CharacterId::Volgore;

  // An infusion just picked up: its genus's ring bursts out from the hero.
  if (timeSeconds < pickupFlashUntil) {
    float t = 1.0f - (pickupFlashUntil - timeSeconds) / 0.7f;
    VfxTheme theme = genusTheme(pickupFlashGenus);
    ImVec2 at = toZoomedScreen(local.x, local.y);
    at.y -= 30.0f * camera->zoom;
    dl->AddCircle(at, (20.0f + 70.0f * t) * camera->zoom,
                  themeHot(theme, 1.0f - t), 32, 3.0f);
    drawGenusGlyph(dl, ImVec2(at.x, at.y - 40.0f * t * camera->zoom),
                   14.0f * camera->zoom, pickupFlashGenus,
                   themeHot(theme, 1.0f - t * 0.6f),
                   IM_COL32(14, 10, 18, static_cast<int>(255 * (1.0f - t))));
  }

  // Objectives: name and progress
  for (const auto &[id, objective] : prediction->getObjectives()) {
    ImVec2 centre = toZoomedScreen(objective.x, objective.y);
    if (centre.x < -100 || centre.x > Config::Screen::WIDTH + 100 ||
        centre.y < -100 || centre.y > Config::Screen::HEIGHT + 100) {
      continue;
    }
    if (!wasSeen(objective.x, objective.y))
      continue; // not discovered yet
    const char *label = objectiveLabel(objective.type);
    bool done = objective.state == ObjectiveState::Completed;
    text(dl, ImVec2(centre.x, centre.y + 20.0f),
         done ? IM_COL32(130, 220, 150, 170) : IM_COL32(255, 228, 130, 255),
         13.0f, done ? "done" : label);
    if (objective.state == ObjectiveState::InProgress &&
        objective.progress > 0.0f) {
      bar(dl, ImVec2(centre.x - 34, centre.y + 38), 68, 7, objective.progress,
          IM_COL32(90, 220, 255, 255));
    }
  }

  // Frogs: the pond is where they go, so mark it while one is carried.
  for (const auto &[id, objective] : prediction->getObjectives()) {
    if (objective.type != ObjectiveType::SaveTheFrogs)
      continue;
    if (objective.state != ObjectiveState::ReadyToDeposit)
      continue;
    ImVec2 pond = toZoomedScreen(objective.depositX, objective.depositY);
    float r = objective.radius * camera->zoom;
    const int from = dl->VtxBuffer.Size;
    dl->AddCircle(pond, r, IM_COL32(120, 220, 255, 200), 40, 2.5f);
    layOnGround(dl, from, pond.y);
    text(dl, ImVec2(pond.x, pond.y - 10.0f), IM_COL32(150, 230, 255, 255),
         15.0f, "POND");
  }

  // The Diver (issue #107), wherever it is (it stalks in the fog): a red
  // mark on the hero it is about to leap on, and "CAUGHT!" when control
  // kills it.
  for (const auto &[id, view] : arena->enemies()) {
    if (view.state.type !=
        static_cast<uint8_t>(Arena::EnemyKind::VenoxaridDiver)) {
      continue;
    }
    if ((view.state.flags2 & EnemyFlags2::DiverCaught) != 0 && view.dying) {
      float u = std::min(1.0f, view.deathMs / Arena::Tuning::DIVER_CAUGHT_MS);
      ImVec2 at = toZoomedScreen(view.x, view.y);
      text(dl, ImVec2(at.x, at.y - 70.0f - 18.0f * u),
           withAlpha(IM_COL32(255, 255, 255, 255), 1.0f - u * u), 20.0f,
           "CAUGHT!");
      continue;
    }
    if (view.dying || view.state.targetId == 0)
      continue;
    bool marking =
        view.state.state == static_cast<uint8_t>(EnemyState::Attack) &&
        (view.state.flags2 & EnemyFlags2::DiverLatched) == 0;
    bool leaping = (view.state.flags2 & EnemyFlags2::DiverLeaping) != 0;
    if (!marking && !leaping)
      continue;
    auto victim = arena->players().find(view.state.targetId);
    if (victim == arena->players().end())
      continue;
    float vx = victim->second.x, vy = victim->second.y;
    if (view.state.targetId == me) {
      vx = local.x;
      vy = local.y;
    }
    ImVec2 feet = toZoomedScreen(vx, vy);
    float p = marking ? view.state.windup / 255.0f : 1.0f;
    float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 18.0f);
    // A ring that closes on them as the leap nears, and a warning over them.
    float r = (70.0f - 36.0f * p) * camera->zoom;
    const int from = dl->VtxBuffer.Size;
    dl->AddCircleFilled(
        feet, r, IM_COL32(255, 40, 40, static_cast<int>(40 + 60 * p)), 32);
    dl->AddCircle(feet, r,
                  IM_COL32(255, 60, 50, static_cast<int>(170 + 85 * pulse)), 32,
                  3.0f);
    layOnGround(dl, from, feet.y);
    // Above their name and effect badges (as the hero overlay places them).
    const CharacterDefinition *heroDef =
        CharacterRegistry::instance().getCharacter(
            victim->second.state.characterId);
    const ActorSheet *heroActor = heroDef ? actorFor(heroDef->name) : nullptr;
    float height =
        (heroActor ? heroActor->pivotY * 0.82f : 60.0f) * camera->zoom;
    text(dl, ImVec2(feet.x, feet.y - height - 12.0f - 46.0f),
         IM_COL32(255, 70, 60, 255), 17.0f,
         Text::cstr(Text::Id::WorldDiverWarning));
  }

  // Hellbrand (the Altar Fiend): a burning sigil on every branded hero, the
  // ring closing as the burst nears, the stacks and seconds over them, and
  // for your own hero, the cure. Everyone sees it, so a friend can be told
  // where the Sweep lands.
  for (const auto &[id, view] : arena->players()) {
    const PlayerState &state = view.state;
    if (state.hellbrand == 0 || state.health <= 0.0f)
      continue;
    if (!view.hasPosition && id != me)
      continue;
    float vx = view.x, vy = view.y;
    if (id == me) {
      vx = local.x;
      vy = local.y;
    }
    ImVec2 feet = toZoomedScreen(vx, vy);
    const float left =
        std::min(1.0f, state.hellbrandSecs /
                           (Arena::Tuning::Inst::ALT_BRAND_MS / 1000.0f));
    const float heat = std::min(
        1.0f, state.hellbrand /
                  static_cast<float>(Arena::Tuning::Inst::ALT_BRAND_MAX));
    const float pulse =
        0.5f + 0.5f * std::sin(timeSeconds * (6.0f + 10.0f * (1.0f - left)));
    const float r = (34.0f + 30.0f * left) * camera->zoom;
    const int from = dl->VtxBuffer.Size;
    dl->AddCircleFilled(
        feet, r, IM_COL32(200, 30, 20, static_cast<int>(30 + 50 * heat)), 32);
    dl->AddCircle(feet, r,
                  IM_COL32(255, 110, 40, static_cast<int>(150 + 105 * pulse)),
                  32, 2.0f + 2.0f * heat);
    layOnGround(dl, from, feet.y);
    // The brand itself: an inked, inverted triangle with a bar.
    const CharacterDefinition *heroDef =
        CharacterRegistry::instance().getCharacter(state.characterId);
    const ActorSheet *heroActor = heroDef ? actorFor(heroDef->name) : nullptr;
    float height =
        (heroActor ? heroActor->pivotY * 0.82f : 60.0f) * camera->zoom;
    ImVec2 sigil(feet.x, feet.y - height - 30.0f);
    const float s = 11.0f;
    const ImU32 ink = IM_COL32(14, 6, 8, 255);
    const ImU32 fire =
        IM_COL32(255, static_cast<int>(150 - 90 * heat), 40, 255);
    ImVec2 a(sigil.x - s, sigil.y - s * 0.7f),
        b(sigil.x + s, sigil.y - s * 0.7f), c(sigil.x, sigil.y + s);
    dl->AddTriangleFilled(a, b, c, ink);
    dl->AddTriangle(a, b, c, fire, 2.5f);
    dl->AddLine(ImVec2(sigil.x - s * 0.5f, sigil.y - s * 0.15f),
                ImVec2(sigil.x + s * 0.5f, sigil.y - s * 0.15f), fire, 2.0f);
    const std::string label =
        Text::fmt(Text::Id::WorldHellbrand,
                  {{"stacks", static_cast<int>(state.hellbrand)},
                   {"seconds", static_cast<int>(state.hellbrandSecs)}});
    text(dl, ImVec2(sigil.x, sigil.y - s - 20.0f), fire, 15.0f, label.c_str());
    if (id == me) {
      text(dl, ImVec2(sigil.x, sigil.y - s - 38.0f),
           IM_COL32(255, 230, 200, static_cast<int>(180 + 75 * pulse)), 14.0f,
           Text::cstr(Text::Id::WorldHellbrandCure));
    }
  }

  // Enemies: health bar once hurt (always for elites and the boss)
  for (const auto &[id, view] : arena->enemies()) {
    if (view.dying)
      continue;
    if (!inSight(view.x, view.y))
      continue;
    Arena::EnemyKind kind = static_cast<Arena::EnemyKind>(view.state.type);
    if (static_cast<int>(kind) >= static_cast<int>(Arena::EnemyKind::Count)) {
      continue;
    }
    const Arena::EnemyKindDef &def = Arena::enemyDef(kind);
    const EnemySprite *sprite = enemySprite(kind);
    ImVec2 feet = toZoomedScreen(view.x, view.y);
    if (feet.x < -100 || feet.x > Config::Screen::WIDTH + 100 || feet.y < -50 ||
        feet.y > Config::Screen::HEIGHT + 250) {
      continue;
    }
    bool elite = (view.state.flags & EnemyFlags::Elite) != 0;
    const char *mobActor =
        view.state.mob != 0
            ? Arena::instanceMobActor(
                  static_cast<Arena::InstanceMob>(view.state.mob))
            : nullptr;
    const ActorSheet *enemyActor = mobActor ? actorFor(mobActor) : nullptr;
    if (!enemyActor)
      enemyActor = actorFor(Arena::enemyActorName(kind, elite));
    bool ownEliteArt = elite && Arena::eliteHasOwnActor(kind);
    float spriteHeight = enemyActor
                             ? enemyActor->pivotY * enemyActor->scale * 0.72f
                             : (sprite ? sprite->cellH : 40);
    // An egg shows nothing over it: it is not a fight yet.
    if ((view.state.flags3 & EnemyFlags3::Egg) != 0)
      continue;
    const float mobScale =
        view.state.mob != 0
            ? Arena::instanceMobDef(
                  static_cast<Arena::InstanceMob>(view.state.mob))
                  .drawScale
            : 1.0f;
    float height = spriteHeight * (enemyActor ? 1.0f : def.drawScale) *
                   mobScale * (elite && !ownEliteArt ? 1.22f : 1.0f) *
                   camera->zoom;
    float top = feet.y - height - 8.0f;
    bool hurt = view.state.health < view.state.maxHealth - 0.5f;
    // A prisoner shows only the debuffs moved onto it (pips below).
    bool isPrisoner = Arena::isPrisoner(kind) && view.state.mob == 0;
    bool juggernaut = kind == Arena::EnemyKind::VenoxaridJuggernaut ||
                      kind == Arena::EnemyKind::VenoxaridBehemoth ||
                      kind == Arena::EnemyKind::VenoxaridChanneler ||
                      kind == Arena::EnemyKind::VenoxaridWarden;
    if (isPrisoner) {
      hurt = false;
    }
    // The Warden: "CHAINED" while its prisoners shield it, "EXPOSED" once
    // they are all free (issue #108).
    if (kind == Arena::EnemyKind::VenoxaridWarden && view.state.mob == 0) {
      bool exposed = (view.state.flags2 & EnemyFlags2::WardenExposed) != 0;
      text(dl, ImVec2(feet.x, top - 26.0f),
           exposed ? IM_COL32(255, 150, 70, 255) : IM_COL32(175, 175, 190, 255),
           exposed ? 14.0f : 11.0f, exposed ? "EXPOSED" : "CHAINED");
    }
    const bool detail = overheadDetail || (chosen.isEnemy && chosen.id == id);
    if ((hurt || elite || juggernaut) && detail) {
      float width = std::max(26.0f, def.radius * 2.2f);
      bar(dl, ImVec2(feet.x - width * 0.5f, top), width, 4.0f,
          view.state.health / std::max(1.0f, view.state.maxHealth),
          elite ? IM_COL32(255, 200, 70, 255) : IM_COL32(230, 60, 60, 255));
    }
    // Poise (ZEPHYR_KIT.md): a thin bar under the health, only while it
    // holds some. Pale while it fills, amber once Winded, flashing white
    // while it is Off Balance (broken: hit it now).
    {
      const bool offBalance =
          (view.state.flags3 & EnemyFlags3::OffBalance) != 0;
      if (view.state.poise > 0 || offBalance) {
        const float width = std::max(26.0f, def.radius * 2.2f);
        const bool winded = (view.state.flags3 & EnemyFlags3::Winded) != 0;
        const float flash = 0.5f + 0.5f * std::sin(timeSeconds * 18.0f);
        ImU32 fill =
            winded ? IM_COL32(255, 190, 70, 255) : IM_COL32(150, 215, 255, 235);
        float amount = view.state.poise / 255.0f;
        if (offBalance) {
          fill = withAlpha(IM_COL32(255, 255, 255, 255), 0.55f + 0.45f * flash);
          amount = 1.0f;
        }
        bar(dl, ImVec2(feet.x - width * 0.5f, top + 5.0f), width, 3.0f, amount,
            fill);
      }
    }
    // Wade's Worn Down, over the health bar's place, for the Wade player:
    // the stacks his head shots and Liver Shot are waiting on. Shown with
    // nameplates off too.
    if (view.state.worn != 0 && local.characterId == Arena::CharacterId::Wade) {
      // Pips his Liver Shot is pulling into his fist have left its head.
      const bool pulling =
          id == liverTarget && timeSeconds - liverTakenAt < 0.1f;
      const ImVec2 at(feet.x, top - 9.0f);
      WadeTrackerUi::drawWorn(dl, at, 8.0f, view.state.worn, timeSeconds,
                              pulling ? liverTaken : 0, pulling);
      WornPips &pips = wornPips[id];
      pips.count = std::min(8, Arena::Tuning::wadeWornStacks(view.state.worn));
      pips.y = at.y;
      for (int i = 0; i < pips.count; i++)
        pips.x[i] = WadeTrackerUi::wornPipX(at, 8.0f, i);
    }
    // Zephyr's Storm Cell on it: a swirl at its feet that grows and spins
    // faster as it stores poise, so the crew sees how big the burst will be.
    if ((view.state.flags3 & EnemyFlags3::StormCell) != 0) {
      const float stored = static_cast<float>(view.state.storm);
      const float r = (34.0f + 0.35f * stored) * camera->zoom;
      const float spin = timeSeconds * (3.0f + 0.04f * stored);
      for (int arm = 0; arm < 3; arm++) {
        const float a0 = spin + arm * 2.0944f;
        for (int k = 0; k < 10; k++) {
          const float u0 = k / 10.0f, u1 = (k + 1) / 10.0f;
          const float ra = r * (0.35f + 0.65f * u0),
                      rb = r * (0.35f + 0.65f * u1);
          const float t0 = a0 + u0 * 2.4f, t1 = a0 + u1 * 2.4f;
          dl->AddLine(ImVec2(feet.x + std::cos(t0) * ra,
                             feet.y + std::sin(t0) * ra * 0.5f),
                      ImVec2(feet.x + std::cos(t1) * rb,
                             feet.y + std::sin(t1) * rb * 0.5f),
                      IM_COL32(170, 230, 255, static_cast<int>(90 + 140 * u1)),
                      2.0f);
        }
      }
      char store[8];
      std::snprintf(store, sizeof(store), "%d", static_cast<int>(stored));
      text(dl, ImVec2(feet.x, top - 24.0f), IM_COL32(190, 240, 255, 255), 12.0f,
           store);
    }
    // Who it is on (#118 E2): a small diamond in that hero's crew colour,
    // left of the health bar's row. Enemies on no hero have none.
    bool fighting =
        view.state.state == static_cast<uint8_t>(EnemyState::Chase) ||
        view.state.state == static_cast<uint8_t>(EnemyState::Attack);
    // Taunted: "TAUNTED" over it, popping in when the taunt lands, so the
    // Defender's moment reads in the fight. White: for a tick after the
    // taunt its target can still be the hero it was on.
    if (fighting && (view.state.flags2 & EnemyFlags2::Taunted) != 0) {
      const double now = ImGui::GetTime();
      auto since = tauntSince.try_emplace(id, now).first;
      const float age = static_cast<float>(now - since->second);
      const float pop = std::max(0.0f, 1.0f - age / 0.35f);
      text(dl, ImVec2(feet.x, top - 28.0f - 6.0f * pop),
           IM_COL32(255, 255, 255, 255), 14.0f + 10.0f * pop,
           Text::cstr(Text::Id::EnemyTaunted));
    } else {
      tauntSince.erase(id);
    }
    if (fighting && view.state.targetId != 0 && detail) {
      auto holder = arena->players().find(view.state.targetId);
      if (holder != arena->players().end()) {
        float width = std::max(26.0f, def.radius * 2.2f);
        ImVec2 c(feet.x - width * 0.5f - 8.0f, top + 2.0f);
        const float s = 5.0f;
        ImU32 colour = rgba(crewRgb(holder->second.state.characterId), 1.0f);
        // Taunted: a white edge, so a Defender sees what their taunt holds.
        bool taunted = (view.state.flags2 & EnemyFlags2::Taunted) != 0;
        float edge = taunted ? 2.5f : 1.5f;
        dl->AddQuadFilled(
            ImVec2(c.x, c.y - s - edge), ImVec2(c.x + s + edge, c.y),
            ImVec2(c.x, c.y + s + edge), ImVec2(c.x - s - edge, c.y),
            taunted ? IM_COL32(255, 255, 255, 240) : IM_COL32(10, 8, 14, 230));
        dl->AddQuadFilled(ImVec2(c.x, c.y - s), ImVec2(c.x + s, c.y),
                          ImVec2(c.x, c.y + s), ImVec2(c.x - s, c.y), colour);
      }
    }
    // The Channeler's cast bar (issue #110), above its health: stop it
    // before it fills. "INTERRUPTED" when someone does.
    if (kind == Arena::EnemyKind::VenoxaridChanneler) {
      // Above the effect badges (drawn at top - 11), so a stun's badge does
      // not cover the word that says the stun worked.
      ImVec2 head(feet.x, top - 40.0f);
      // A Hexer (Mythic+ spike): a hard cast. The bar is violet with a
      // silver frame, the shield that says "only an Interrupt stops this".
      const bool hexer = (view.state.flags2 & EnemyFlags2::Hexer) != 0;
      if ((view.state.flags2 & EnemyFlags2::Channeling) != 0) {
        float p = view.state.windup / 255.0f;
        const float w = hexer ? 84.0f : 72.0f;
        if (hexer) {
          dl->AddRectFilled(ImVec2(head.x - w * 0.5f - 4, head.y - 4),
                            ImVec2(head.x + w * 0.5f + 4, head.y + 11),
                            IM_COL32(225, 230, 245, 255), 3.0f);
        }
        dl->AddRectFilled(ImVec2(head.x - w * 0.5f - 2, head.y - 2),
                          ImVec2(head.x + w * 0.5f + 2, head.y + 9),
                          IM_COL32(20, 14, 6, 220), 2.0f);
        bar(dl, ImVec2(head.x - w * 0.5f, head.y), w, 7.0f, p,
            hexer ? IM_COL32(190, 110, 255, 255) : IM_COL32(255, 205, 70, 255));
        text(dl, ImVec2(head.x, head.y - 11.0f),
             hexer ? IM_COL32(225, 200, 255, 255)
                   : IM_COL32(255, 225, 130, 255),
             11.0f,
             Text::cstr(hexer ? Text::Id::WorldCastVolley
                              : Text::Id::WorldCastRally));
      } else if ((view.state.flags2 & EnemyFlags2::Interrupted) != 0) {
        text(dl, ImVec2(head.x, head.y - 2.0f), IM_COL32(255, 255, 255, 255),
             15.0f, "INTERRUPTED");
      } else if ((view.state.flags2 & EnemyFlags2::Rallying) != 0) {
        text(dl, ImVec2(head.x, head.y - 2.0f),
             hexer ? IM_COL32(200, 120, 255, 255) : IM_COL32(255, 120, 80, 255),
             15.0f, hexer ? "VOLLEY!" : "RALLIED!");
      }
    }
    // The Brood Overlord's Toxic Atrophy: three hard casts in a row that
    // hit the whole crew. Its only cast, and the one the fight is about,
    // so it gets the biggest bar in the game: a Hexer's violet in a silver
    // frame (only an Interrupt stops it), with its name and "INTERRUPTED" when
    // kicked.
    if (view.state.mob ==
        static_cast<uint8_t>(Arena::InstanceMob::BroodOverlord)) {
      // Its head is often above the screen (it is tall): the bar stays on
      // screen, under the zone panel.
      const float w = 180.0f, h = 12.0f;
      ImVec2 head(
          std::clamp(feet.x, w * 0.5f + 12.0f,
                     Config::Screen::WIDTH - w * 0.5f - 12.0f),
          std::clamp(top - 48.0f, 112.0f,
                     static_cast<float>(Config::Screen::HEIGHT) - 160.0f));
      if ((view.state.flags2 & EnemyFlags2::Channeling) != 0) {
        // A dark plate under the name and bar: the ground here is light.
        dl->AddRectFilled(ImVec2(head.x - w * 0.5f - 44, head.y - 32),
                          ImVec2(head.x + w * 0.5f + 44, head.y + h + 10),
                          IM_COL32(10, 6, 16, 200), 5.0f);
        dl->AddRectFilled(ImVec2(head.x - w * 0.5f - 5, head.y - 5),
                          ImVec2(head.x + w * 0.5f + 5, head.y + h + 5),
                          IM_COL32(225, 230, 245, 255), 3.0f);
        dl->AddRectFilled(ImVec2(head.x - w * 0.5f - 2, head.y - 2),
                          ImVec2(head.x + w * 0.5f + 2, head.y + h + 2),
                          IM_COL32(20, 14, 6, 230), 2.0f);
        bar(dl, ImVec2(head.x - w * 0.5f, head.y), w, h,
            view.state.windup / 255.0f, IM_COL32(190, 110, 255, 255));
        text(dl, ImVec2(head.x, head.y - 20.0f), IM_COL32(225, 200, 255, 255),
             17.0f, Text::cstr(Text::Id::WorldCastAtrophy));
      } else if ((view.state.flags2 & EnemyFlags2::Interrupted) != 0) {
        dl->AddRectFilled(ImVec2(head.x - 80, head.y - 12),
                          ImVec2(head.x + 80, head.y + 16),
                          IM_COL32(10, 6, 16, 200), 5.0f);
        text(dl, ImVec2(head.x, head.y - 6.0f), IM_COL32(255, 255, 255, 255),
             19.0f, "INTERRUPTED");
      }
    }
    float goreMs = 0.0f;
    if (effects && localVolgore) {
      for (const EffectInstance& e : effects->getEffects(id, true)) {
        if (e.mark == EffectMark::Gore) goreMs = e.markMs;
      }
    }
    // A Brute's Crushing Blow (Mythic+ spike): the Defender's cue for a
    // cooldown, and everyone else's to step out of its cone.
    if (kind == Arena::EnemyKind::VenoxaridGrunt &&
        (view.state.flags & EnemyFlags::HeavyBlow) != 0) {
      ImVec2 head(feet.x, top - (goreMs > 0.0f ? 48.0f : 34.0f));
      text(dl, head, IM_COL32(255, 70, 50, 255), 16.0f, "CRUSH!");
    }
    // Volgore's Gore, for the Volgore keeping it on: its icon and seconds
    // over each enemy, beating when it is time to put it back.
    if (goreMs > 0.0f) {
      const bool ending = goreMs < 2000.0f;
      const float beat =
          ending ? 0.5f + 0.5f * std::sin(timeSeconds * 14.0f) : 0.0f;
      effectFx.drawAbility(dl, ImVec2(feet.x, top - 16.0f), 22.0f + 5.0f * beat,
                           EffectVisuals::GORE_ICON,
                           goreMs / Arena::Tuning::VOLGORE_GORE_MS,
                           goreMs / 1000.0f);
    }
    // Effects: full badges on elites and the boss, small pips on the rest
    // (auras and tints already say a lot; a pack of badges says nothing).
    if (false && effects && detail) { // effects live in the frames now
      bool notable = elite || juggernaut || kind == Arena::EnemyKind::Boss;
      if (notable) {
        effectFx.drawBadges(dl, id, true, ImVec2(feet.x, top - 11.0f),
                            effects->getEffects(id, true), 3);
      } else {
        effectFx.drawPips(dl, ImVec2(feet.x, top - 8.0f),
                          effects->getEffects(id, true), 3);
      }
    }
  }

  // Players: name, health, shield, effects
  for (const auto &[id, view] : arena->players()) {
    if (view.state.characterId == 0)
      continue;
    float x = view.x, y = view.y;
    if (id == me) {
      x = local.x;
      y = local.y;
    }
    ImVec2 feet = toZoomedScreen(x, y);
    const CharacterSprite *sprite = characterSprite(view.state.characterId);
    const CharacterDefinition *heightDef =
        CharacterRegistry::instance().getCharacter(view.state.characterId);
    const ActorSheet *heightActor =
        heightDef ? actorFor(heightDef->name) : nullptr;
    float height = (heightActor ? heightActor->pivotY * 0.82f
                                : (sprite ? sprite->cellH : 60.0f)) *
                   camera->zoom;
    bool dead = view.state.health <= 0.0f;
    float top = feet.y - height - 12.0f;

    const CharacterDefinition *def =
        CharacterRegistry::instance().getCharacter(view.state.characterId);
    const char *name = def ? def->name.c_str() : "?";

    if (dead) {
      text(dl, ImVec2(feet.x, feet.y - 44.0f), IM_COL32(255, 110, 110, 255),
           13.0f, "DOWN");
      const MatchPlayerState *mp = arena->matchPlayer(id);
      if (mp && mp->reviveProgress > 0.0f) {
        bar(dl, ImVec2(feet.x - 24, feet.y - 28), 48, 6, mp->reviveProgress,
            IM_COL32(120, 255, 170, 255));
      }
      continue;
    }

    const float width = 46.0f;
    float fraction = view.state.health / std::max(1.0f, view.state.maxHealth);
    ImU32 fill =
        id == me ? IM_COL32(90, 230, 110, 255) : IM_COL32(90, 190, 255, 255);
    const bool heroDetail =
        overheadDetail || (!chosen.isEnemy && chosen.id == id);
    if (heroDetail) {
      (void)fraction;
      healthBar(dl, ImVec2(feet.x - width * 0.5f, top), width, 5.0f,
                view.state.health, view.state.maxHealth, view.state.shield,
                fill);
    }
    const float ultMs = volgoreUltMs(view.state);
    if (ultMs > 0.0f) {
      effectFx.drawAbility(dl, ImVec2(feet.x, top - 24.0f), 36.0f,
                           EffectVisuals::INTO_THE_RED_ICON,
                           ultMs / Arena::Tuning::VOLGORE_INTO_RED_MS,
                           ultMs / 1000.0f);
    }
    if (id != me && heroDetail) {
      text(dl, ImVec2(feet.x, top - (ultMs > 0.0f ? 58.0f : 15.0f)),
           IM_COL32(210, 230, 255, 255), 12.0f, name);
    }
    if (false && effects && heroDetail) { // effects live in the frames now
      effectFx.drawBadges(dl, id, false,
                          ImVec2(feet.x, top - (id != me ? 25.0f : 11.0f)),
                          effects->getEffects(id, false), 4);
    }
    const MatchPlayerState *mp = arena->matchPlayer(id);
    if (mp && mp->scrapCarried >= Arena::Tuning::SCRAP_HEAVY_LOAD) {
      // A bundle of scrap held overhead, bobbing with the walk.
      float bob = std::sin(timeSeconds * 6.0f + id) * 2.0f;
      ImVec2 c(feet.x, top - (id == me ? 26.0f : 52.0f) + bob);
      const ActorSheet *pile = nullptr;
      const ActorAnim *pileIdle = nullptr;
      if (scrapSprite(&pile, &pileIdle)) {
        drawActorFrame(dl, *pile, *pileIdle, 0, 0.0f, ImVec2(c.x, c.y + 10.0f),
                       0.75f, IM_COL32_WHITE, true, -1, 0.0f, false);
      } else {
        ImVec2 a(c.x - 15.0f, c.y - 10.0f), b(c.x + 15.0f, c.y + 10.0f);
        dl->AddRectFilled(ImVec2(a.x - 2, a.y - 2), ImVec2(b.x + 2, b.y + 2),
                          IM_COL32(20, 14, 10, 255), 3.0f);
        dl->AddRectFilled(a, b, IM_COL32(176, 112, 54, 255), 2.0f);
      }
    }
  }

  // Rolling counters, help calls, Lifeline's channel (ArenaCrewHud.cpp).
  drawCrewOverhead(dl);

  // Floating numbers and status words. Numbers are personal: only what you
  // dealt or healed, as scrolling combat text right of your hero; every hit
  // and tick rolls by on its own line. Damage you take is not shown (a
  // human's call, 2026-12-01): your health bar tells you that.
  {
    ImVec2 hero = toZoomedScreen(local.x, local.y);
    hero.y -= 70.0f * camera->zoom;
    for (uint8_t lane : {uint8_t{1}}) {
      std::vector<const ArenaClient::FloatText *> mine;
      for (const ArenaClient::FloatText &t : arena->floatTexts()) {
        if (t.lane != lane || me == 0)
          continue;
        if ((lane == 1 && t.by == me) || (lane == 2 && t.on == me)) {
          mine.push_back(&t);
        }
      }
      // A three-line ticker (a human's call, 2026-12-01): the newest number
      // slides up from below into the centre, the one before moves to the
      // top line, the one before that fades off the top. Never more than
      // three at once; the whole ticker fades when you stop hitting.
      std::sort(
          mine.begin(), mine.end(),
          [](const ArenaClient::FloatText *a, const ArenaClient::FloatText *b) {
            return a->ageMs < b->ageMs;
          });
      if (!mine.empty()) {
        const float line = 22.0f;
        const float slideMs = 140.0f;
        float shift = std::min(1.0f, mine[0]->ageMs / slideMs); // 0 → 1
        ImVec2 centre(hero.x + 66.0f, hero.y);
        for (size_t i = 0; i < mine.size() && i < 3; i++) {
          const ArenaClient::FloatText *t = mine[i];
          float slot = static_cast<float>(i) - (1.0f - shift); // 0 centre
          float y = centre.y - slot * line;
          // Centre: full. Top line: dimmer. Beyond the top or below the
          // centre: fading in or out.
          float alpha = slot <= 0.0f   ? 1.0f + slot
                        : slot <= 1.0f ? 1.0f - 0.45f * slot
                                       : 0.55f * (2.0f - slot);
          float u = t->ageMs / t->lifeMs;
          if (u > 0.7f)
            alpha *= std::max(0.0f, (1.0f - u) / 0.3f);
          if (alpha <= 0.01f)
            continue;
          float size = slot < 0.5f ? t->size : t->size * 0.85f;
          text(dl, ImVec2(centre.x, y), withAlpha(t->color, alpha), size,
               t->text.c_str());
        }
      }
    }
  }
  // World words are laid out on screen, oldest first, so words for different
  // enemies never draw on top of each other or on a banner: a word that would
  // overlap is nudged up (or below a banner), never dropped (Clarity: no
  // two words overlap). Oldest first keeps the layout stable
  // from frame to frame.
  {
    struct Box {
      float x0, y0, x1, y1;
    };
    auto hits = [](const Box &a, const Box &b) {
      return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
    };
    std::vector<Box> keepOut;
    float bannerY = 150.0f;
    for (const ArenaClient::Banner &banner : arena->banners()) {
      float in = std::min(1.0f, banner.ageMs / 180.0f);
      float size = 34.0f + 8.0f * (1.0f - ease(in));
      ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(size, 2000.0f, 0.0f,
                                                      banner.title.c_str());
      float half = std::max(extent.x * 0.5f + 40.0f, 220.0f);
      const float mid = static_cast<float>(Config::Screen::WIDTH) * 0.5f;
      keepOut.push_back(
          {mid - half, bannerY - 6.0f, mid + half, bannerY + 62.0f});
      bannerY += 76.0f;
    }
    const size_t banners = keepOut.size();
    for (const ArenaClient::FloatText &t : arena->floatTexts()) {
      if (t.lane != 0)
        continue; // numbers: drawn above, yours only
      if (t.personal && (me == 0 || (t.by != me && t.on != me)))
        continue;
      if (!inSight(t.x, t.y))
        continue;
      float u = t.ageMs / t.lifeMs;
      ImVec2 pos = toZoomedScreen(t.x + t.driftX * u, t.y - 34.0f * ease(u));
      float alpha = u < 0.7f ? 1.0f : (1.0f - u) / 0.3f;
      // Pop in slightly larger, then settle.
      float size = t.size * (1.0f + 0.35f * std::max(0.0f, 1.0f - u * 6.0f));
      ImVec2 extent =
          ImGui::GetFont()->CalcTextSizeA(size, 10000.0f, 0.0f, t.text.c_str());
      Box box{pos.x - extent.x * 0.5f - 2.0f, pos.y - 2.0f,
              pos.x + extent.x * 0.5f + 2.0f, pos.y + extent.y + 2.0f};
      // Step clear of what it hits: up past another word, below a banner.
      // If stepping up runs into a banner (a word just under it), step down
      // instead, so it never ends up on the banner.
      const Box start = box;
      for (int dir = 0; dir < 2; dir++) {
        box = start;
        bool clear = false;
        for (int pass = 0; pass < 16 && !clear; pass++) {
          clear = true;
          for (size_t i = 0; i < keepOut.size(); i++) {
            if (!hits(box, keepOut[i]))
              continue;
            float h = box.y1 - box.y0;
            if (i < banners || dir == 1) {
              box.y0 = keepOut[i].y1 + 2.0f; // below it
            } else {
              box.y0 = keepOut[i].y0 - h - 2.0f; // above it
            }
            box.y1 = box.y0 + h;
            clear = false;
          }
        }
        if (clear)
          break;
      }
      keepOut.push_back(box);
      text(dl, ImVec2(pos.x, box.y0 + 2.0f), withAlpha(t.color, alpha), size,
           t.text.c_str());
    }
  }

  // Effect callouts ("SPREAD x23", "CORRUPTED") over everything else.
  effectFx.drawCallouts(
      dl, [this](float x, float y) { return toZoomedScreen(x, y); });
}
