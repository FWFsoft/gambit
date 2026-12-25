// STUDY ONLY, not for main (LookStudy "rooms"): Instance 0 as built rooms.
// Walls, arches, columns and dressing from the map tools/maps/
// build_rooms_study.py writes. Looks only: the Blocked layer is what stops
// anyone, and nothing here is a tether anchor.
#include <algorithm>
#include <cassert>
#include <cmath>

#include "ArenaDraw.h"
#include "ArenaView.h"
#include "ClientPrediction.h"
#include "CollisionSystem.h"
#include "Enemy.h"
#include "LookStudy.h"
#include "TextureManager.h"
#include "config/ScreenConfig.h"
#include "config/WorldScale.h"

using namespace ArenaDraw;

namespace {
constexpr float M = Config::World::METRE;
constexpr float WALL_TALL = 4.6f * M; // what a wall texture's height stands for

float rnd(uint32_t n) { return LookStudy::hash(n); }

ImU32 col(Rgb c, float mult = 1.0f, float a = 1.0f) {
  auto b = [](float v) {
    return static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 255.0f);
  };
  return IM_COL32(b(c.r * mult), b(c.g * mult), b(c.b * mult), b(a));
}
Rgb times(Rgb a, Rgb b) { return {a.r * b.r, a.g * b.g, a.b * b.b}; }
ImVec2 mix(ImVec2 a, ImVec2 b, float t) {
  return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}
ImVec2 up(ImVec2 p, float h) { return {p.x, p.y - h}; }
const ImU32 INK = IM_COL32(7, 6, 9, 255);

struct Sheet {
  ImTextureID id = 0;
};
ImTextureID sheet(const char *name, bool repeat) {
  Texture *t =
      TextureManager::instance().get(std::string("assets/look_study/") + name);
  assert(t && "rooms study: run tools/maps/room_textures.py");
  GLint before = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &before);
  glBindTexture(GL_TEXTURE_2D, t->getID());
  glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                  GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                  repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(before));
  return (ImTextureID)(intptr_t)t->getID();
}

// A textured quad with its own colour at each corner.
void quad(ImDrawList *dl, ImTextureID tex, const ImVec2 p[4],
          const ImVec2 uv[4], const ImU32 c[4]) {
  dl->PushTextureID(tex);
  dl->PrimReserve(6, 4);
  const ImDrawIdx i = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
  for (int k : {0, 1, 2, 0, 2, 3})
    dl->PrimWriteIdx(static_cast<ImDrawIdx>(i + k));
  for (int k = 0; k < 4; k++)
    dl->PrimWriteVtx(p[k], uv[k], c[k]);
  dl->PopTextureID();
}

// A wall face from a to b on the ground, between two heights.
void face(ImDrawList *dl, ImTextureID tex, ImVec2 a, ImVec2 b, float lowA,
          float lowB, float high, float u0, float u1, Rgb la, Rgb lb,
          float shade, float alpha = 1.0f) {
  auto v = [](float h) { return 1.0f - h / WALL_TALL; };
  const ImVec2 p[4] = {up(a, lowA), up(b, lowB), up(b, high), up(a, high)};
  const ImVec2 uv[4] = {
      {u0, v(lowA)}, {u1, v(lowB)}, {u1, v(high)}, {u0, v(high)}};
  const float top = shade * std::max(0.35f, 1.0f - 0.55f * high / WALL_TALL);
  const ImU32 c[4] = {col(la, shade, alpha), col(lb, shade, alpha),
                      col(lb, top, alpha), col(la, top, alpha)};
  quad(dl, tex, p, uv, c);
}

// A block on a box footprint (screen points: left, top, right, bottom).
void block(ImDrawList *dl, const ImVec2 f[4], float from, float to, Rgb stone,
           Rgb light, float alpha = 1.0f) {
  const Rgb c = times(stone, light);
  ImVec2 l[4] = {up(f[0], from), up(f[3], from), up(f[3], to), up(f[0], to)};
  ImVec2 r[4] = {up(f[3], from), up(f[2], from), up(f[2], to), up(f[3], to)};
  ImVec2 t[4] = {up(f[0], to), up(f[1], to), up(f[2], to), up(f[3], to)};
  dl->AddConvexPolyFilled(l, 4, col(c, 0.92f, alpha));
  dl->AddConvexPolyFilled(r, 4, col(c, 0.46f, alpha));
  dl->AddConvexPolyFilled(t, 4, col(c, 1.22f, alpha));
  const ImU32 ink = IM_COL32(7, 6, 9, static_cast<int>(235 * alpha));
  dl->AddPolyline(t, 4, ink, ImDrawFlags_Closed, 1.6f);
  dl->AddLine(l[0], l[3], ink, 2.0f);
  dl->AddLine(r[1], r[2], ink, 2.0f);
  dl->AddLine(l[1], l[2], ink, 1.2f);
}

void halo(ImDrawList *dl, ImVec2 c, float r, Rgb k, float a) {
  for (int i = 4; i >= 1; i--) {
    dl->AddCircleFilled(c, r * i / 4.0f,
                        col(k, 1.0f, a * (1.15f - i / 4.0f) * 0.5f), 20);
  }
}

// A rope of slime: nothing at the top, where the dark holds it, and a heavy
// round drop at the bottom.
void drip(ImDrawList *dl, ImVec2 a, ImVec2 b, float w, Rgb c, float alpha) {
  const ImVec2 white = ImGui::GetFontTexUvWhitePixel();
  auto rope = [&](float grow, Rgb k, float ka) {
    const float top = (w * 0.22f + grow * 0.5f), low = w * 0.42f + grow;
    const ImVec2 q[4] = {
        {a.x - top, a.y}, {a.x + top, a.y}, {b.x + low, b.y}, {b.x - low, b.y}};
    const ImU32 hi = col(k, 0.7f, 0.0f), lo = col(k, 1.0f, ka);
    dl->PrimReserve(6, 4);
    dl->PrimQuadUV(q[0], q[1], q[2], q[3], white, white, white, white, hi);
    const ImU32 cs[4] = {hi, hi, lo, lo};
    for (int i = 0; i < 4; i++)
      dl->VtxBuffer[dl->VtxBuffer.Size - 4 + i].col = cs[i];
    dl->AddEllipseFilled(ImVec2(b.x, b.y), ImVec2(low * 1.25f, low * 1.7f),
                         col(k, 1.0f, ka), 0.0f, 12);
  };
  rope(2.0f, {0.03f, 0.04f, 0.03f}, alpha);
  rope(0.0f, c, alpha);
  dl->AddEllipseFilled(ImVec2(b.x - w * 0.14f, b.y - w * 0.1f),
                       ImVec2(w * 0.12f, w * 0.24f), col(c, 2.2f, alpha * 0.8f),
                       0.0f, 8);
}

const Rgb SANDSTONE{0.60f, 0.55f, 0.46f};
const Rgb BASALT{0.34f, 0.30f, 0.36f};
const Rgb IRON{0.20f, 0.19f, 0.22f};
} // namespace

bool ArenaView::roomsOn() {
  static const bool on = LookStudy::on("rooms");
  return on;
}

void ArenaView::lightRooms() {
  roomLights.clear();
  sceneryLights([this](float x, float y, float radius, Rgb c, float k) {
    if (std::abs(x - camera->x) > 1500.0f / camera->zoom ||
        std::abs(y - camera->y) > 1200.0f / camera->zoom)
      return;
    roomLights.push_back({x, y, radius * 1.15f, c, k * 0.135f});
  });
  for (const auto &[id, view] : arena->players()) {
    if (view.state.characterId == 0)
      continue;
    roomLights.push_back(
        {view.x, view.y, 7.5f * M, {1.0f, 0.90f, 0.76f}, 0.30f});
  }
}

ArenaDraw::Rgb ArenaView::roomLight(float x, float y) const {
  Rgb out{0.17f, 0.17f, 0.21f};
  for (const RoomLight &l : roomLights) {
    const float dx = x - l.x, dy = (y - l.y) * 1.25f;
    const float d = (dx * dx + dy * dy) / (l.radius * l.radius);
    if (d >= 1.0f)
      continue;
    const float k = (1.0f - d) * (1.0f - d) * l.strength;
    out.r += l.colour.r * k;
    out.g += l.colour.g * k;
    out.b += l.colour.b * k;
  }
  auto roll = [](float v) {
    return 1.25f * v / (1.0f + v * 0.72f);
  }; // never blown out
  return {roll(out.r), roll(out.g), roll(out.b)};
}

int ArenaView::roomParts(const MapProp &p) const {
  if (p.kind == "light" || p.kind == "ambient" || p.kind == "altar_heart")
    return 0;
  if (p.kind == "arch")
    return 3;
  if (p.kind == "gate")
    return 10;
  return 1;
}

float ArenaView::roomDepth(const MapProp &p, int part) const {
  // A far wall is height-limited so it never covers the next room's floor:
  // everything on it can be drawn before anyone who walks.
  constexpr float BACK = -1.0e7f;
  const float end = p.y + p.depth;
  if (p.kind == "wall") {
    return (p.variant & 3) < 2 ? BACK + std::min(p.y, end)
                               : std::max(p.y, end) + 14.0f;
  }
  if (p.kind == "breach")
    return BACK * 0.95f + p.y;
  if (p.kind == "mark" || p.kind == "sconce" || p.kind == "magmafall" ||
      p.kind == "goo" || p.kind == "brood_sac")
    return BACK * 0.9f + p.y;
  if (p.kind == "chain" || p.kind == "shell")
    return BACK * 0.5f + p.y;
  if (p.kind == "skyshaft")
    return 1.0e7f;
  if (p.kind == "arch")
    return part == 0 ? p.y : part == 1 ? end : (p.y + end) * 0.5f + 6.0f;
  if (p.kind == "gate")
    return p.y + p.depth * (part + 0.5f) / 10.0f;
  return p.y;
}

bool ArenaView::drawRoomPiece(ImDrawList *dl, const MapProp &p, uint32_t seed,
                              int part) {
  static const ImTextureID TEMPLE = sheet("wall_temple.png", true);
  static const ImTextureID VAULT = sheet("wall_vault.png", true);
  static const ImTextureID SCRAWL = sheet("scrawl.png", false);
  static const ImTextureID CREST = sheet("crest.png", false);
  static const ImTextureID EGG = sheet("egg.png", false);
  const float t = timeSeconds;
  const ImVec2 feet = toScreen(p.x, p.y);
  const Rgb here = roomLight(p.x, p.y);

  // --- What a wall is made of ---------------------------------------------
  if (p.kind == "wall") {
    const int side = p.variant & 3;
    const bool vaulted = p.variant >= 4;
    const Rgb stone = vaulted ? BASALT : SANDSTONE;
    // Lift is read just inside the room, on its floor.
    const float inX = (side == 0 || side == 3 ? 1.0f : -1.0f) * 14.0f,
                inY = side < 2 ? 7.0f : -7.0f;
    auto at = [&](float x, float y) {
      return ImVec2(x - camera->x + Config::Screen::WIDTH / 2.0f,
                    y - liftAt(x + inX, y + inY) - camera->y +
                        Config::Screen::HEIGHT / 2.0f);
    };
    const float bx = p.x + p.width, by = p.y + p.depth;
    const ImVec2 a = at(p.x, p.y), b = at(bx, by);
    const Rgb la = roomLight(p.x + inX * 2, p.y + inY * 2),
              lb = roomLight(bx + inX * 2, by + inY * 2);
    const float len =
        std::sqrt(p.width * p.width + p.depth * p.depth) / M / 1.118f;
    if (side < 2) {
      const float shade = side == 0 ? 0.66f : 1.0f;
      const float u0 = p.scale / 8.0f, u1 = (p.scale + len) / 8.0f;
      face(dl, vaulted ? VAULT : TEMPLE, a, b, 0, 0, p.tall, u0, u1, la, lb,
           shade * (vaulted ? 1.25f : 1.05f));
      // The wall's own thickness on top, and the shadow it stands in.
      const ImVec2 back(side == 0 ? -20.0f : 20.0f, -10.0f);
      ImVec2 cap[4] = {up(a, p.tall),
                       up(b, p.tall),
                       {b.x + back.x, b.y - p.tall + back.y},
                       {a.x + back.x, a.y - p.tall + back.y}};
      dl->AddConvexPolyFilled(cap, 4, col(times(stone, la), 0.55f));
      dl->AddLine(cap[0], cap[1], INK, 2.0f);
      dl->AddLine(cap[2], cap[3], INK, 1.5f);
      dl->AddLine(a, b, IM_COL32(4, 3, 6, 200), 5.0f);
    } else {
      // Near walls are cut low so nothing hides behind them.
      const ImVec2 out(side == 2 ? 26.0f : -26.0f, 13.0f);
      const ImVec2 c(b.x + out.x, b.y + out.y), d(a.x + out.x, a.y + out.y);
      ImVec2 cap[4] = {up(a, p.tall), up(b, p.tall), up(c, p.tall),
                       up(d, p.tall)};
      const ImVec2 q[4] = {
          up(d, p.tall), up(c, p.tall), {c.x, c.y + 46.0f}, {d.x, d.y + 46.0f}};
      const Rgb s = times(stone, la);
      const ImU32 lit = col(s, side == 3 ? 0.55f : 0.32f),
                  none = IM_COL32(6, 6, 10, 0);
      const ImVec2 w = ImGui::GetFontTexUvWhitePixel();
      const ImVec2 uv[4] = {w, w, w, w};
      const ImU32 fade[4] = {lit, lit, none, none};
      dl->PrimReserve(6, 4);
      dl->PrimQuadUV(q[0], q[1], q[2], q[3], uv[0], uv[1], uv[2], uv[3], lit);
      for (int k = 0; k < 4; k++)
        dl->VtxBuffer[dl->VtxBuffer.Size - 4 + k].col = fade[k];
      dl->AddConvexPolyFilled(cap, 4, col(s, 0.95f));
      dl->AddLine(cap[0], cap[1], INK, 1.8f);
      dl->AddLine(cap[2], cap[3], INK, 1.8f);
      if ((seed & 1u) == 0)
        dl->AddLine(cap[1], cap[2], IM_COL32(7, 6, 9, 170), 1.2f);
    }
    return true;
  }

  if (p.kind == "breach") {
    // Broken outward from behind: a ragged mouth in the wall, its edge bright
    // with fresh stone, green light and dust coming through.
    const ImVec2 a = feet, b = toScreen(p.x + p.width, p.y + p.depth);
    constexpr int N = 28;
    ImVec2 lowEdge[N + 1];
    float low[N + 1];
    for (int i = 0; i <= N; i++) {
      const float u = i / float(N), k = (u - 0.5f) * 2.0f;
      const float arc =
          3.75f *
          std::pow(std::max(0.0f, 1.0f - std::pow(std::fabs(k), 3.2f)), 0.55f);
      low[i] = arc <= 0.02f
                   ? 0.0f
                   : std::clamp(arc + (rnd(seed + i * 3u) - 0.5f) * 0.95f, 0.0f,
                                4.2f) *
                         M;
      lowEdge[i] = up(mix(a, b, u), low[i]);
    }
    const Rgb la = roomLight(p.x, p.y + 60.0f),
              lb = roomLight(p.x + p.width, p.y + p.depth + 60.0f);
    const float alpha =
        ghostAlpha(a.x + 1.5f * M, b.x - 1.5f * M, a.y - 5.0f * M,
                   b.y - 1.0f * M, p.y + p.depth * 0.5f);
    for (int i = 0; i < N; i++) {
      const float u0 = i / float(N), u1 = (i + 1) / float(N);
      const ImVec2 qa = mix(a, b, u0), qb = mix(a, b, u1);
      // The broken thickness, seen on the inside of the mouth.
      ImVec2 rim[4] = {lowEdge[i],
                       lowEdge[i + 1],
                       {lowEdge[i + 1].x + 20, lowEdge[i + 1].y - 12},
                       {lowEdge[i].x + 20, lowEdge[i].y - 12}};
      dl->AddConvexPolyFilled(rim, 4, col({0.10f, 0.14f, 0.09f}, 1.0f, alpha));
      face(dl, TEMPLE, qa, qb, low[i], low[i + 1], p.tall, u0 * 1.4f, u1 * 1.4f,
           la, lb, 1.05f, alpha);
      dl->AddLine(lowEdge[i], lowEdge[i + 1],
                  IM_COL32(7, 6, 9, static_cast<int>(255 * alpha)), 5.0f);
      dl->AddLine(ImVec2(lowEdge[i].x, lowEdge[i].y - 4),
                  ImVec2(lowEdge[i + 1].x, lowEdge[i + 1].y - 4),
                  col(times({1.0f, 0.95f, 0.80f}, la), 0.9f, alpha * 0.8f),
                  2.0f);
      // Cracks running out from the hole.
      if (i % 4 == 1) {
        ImVec2 c = lowEdge[i];
        for (int k = 0; k < 4; k++) {
          const ImVec2 n(c.x + (u0 - 0.5f) * 70.0f +
                             (rnd(seed + i * 9u + k) - 0.5f) * 40.0f,
                         c.y - 16.0f - 18.0f * rnd(seed + i * 5u + k));
          if (n.y < qa.y - p.tall)
            break;
          dl->AddLine(c, n, IM_COL32(7, 6, 9, static_cast<int>(220 * alpha)),
                      3.2f - k * 0.7f);
          c = n;
        }
      }
    }
    const ImVec2 mid = mix(a, b, 0.5f);
    halo(dl, up(mid, 1.3f * M), 3.4f * M, {0.40f, 1.0f, 0.30f},
         0.10f + 0.03f * std::sin(t * 0.9f));
    return true;
  }

  if (p.kind == "arch") {
    // A corbelled arch: no keystone, each course stepping in over the last.
    const bool vaulted = p.variant >= 2, grand = (p.variant & 1) != 0;
    const Rgb stone = vaulted ? Rgb{0.44f, 0.38f, 0.45f} : SANDSTONE;
    const float bx = p.x + p.width, by = p.y + p.depth;
    const float dir =
        p.depth >= 0.0f ? 1.0f : -1.0f; // runs right-down or right-up
    const float half = (grand ? 0.85f : 0.62f) * M;
    if (part < 2) {
      const float x = part == 0 ? p.x : bx, y = part == 0 ? p.y : by;
      ImVec2 f[4], base[4];
      footprintBox(x, y, half, half, 0.0f, f);
      ImVec2 o[4] = {f[3], f[0], f[1], f[2]};
      footprintBox(x, y, half * 1.3f, half * 1.3f, 0.0f, base);
      ImVec2 bo[4] = {base[3], base[0], base[1], base[2]};
      const Rgb l = roomLight(x, y + 30.0f);
      const float alpha =
          ghostAlpha(o[0].x, o[2].x, feet.y - p.tall - 200.0f, o[3].y, y);
      block(dl, bo, 0, 0.45f * M, stone, l, alpha);
      block(dl, o, 0.45f * M, p.tall * 0.62f, stone, l, alpha);
      // Courses, cut across both faces.
      for (float h = 0.95f; h * M < p.tall * 0.6f; h += 0.55f) {
        const ImU32 ink = IM_COL32(7, 6, 9, static_cast<int>(150 * alpha));
        dl->AddLine(up(o[0], h * M), up(o[3], h * M), ink, 1.4f);
        dl->AddLine(up(o[3], h * M), up(o[2], h * M), ink, 1.4f);
      }
      return true;
    }
    const ImVec2 a = feet, b = toScreen(bx, by);
    const float alpha =
        ghostAlpha(a.x, b.x, std::min(a.y, b.y) - p.tall - 30.0f,
                   std::max(a.y, b.y) - p.tall * 0.45f, (p.y + by) * 0.5f);
    const Rgb la = roomLight(p.x, p.y + 40.0f), lb = roomLight(bx, by + 40.0f);
    const float spring = p.tall * 0.62f, rise = p.tall * 0.23f;
    constexpr int STEPS = 5;
    const ImTextureID tex = vaulted ? VAULT : TEMPLE;
    const float shade = (dir > 0 ? 1.12f : 0.80f) * (vaulted ? 1.35f : 1.0f);
    const ImVec2 back(dir > 0 ? 26.0f : -26.0f, -13.0f);
    auto lowAt = [&](float u) {
      const float k =
          std::min(u, 1.0f - u) * 2.0f; // 0 at a pier, 1 in the middle
      return spring +
             rise * std::min(1.0f, std::floor(k * STEPS * 1.6f + 1.0f) / STEPS);
    };
    constexpr int N = 32;
    for (int i = 0; i < N; i++) { // the underside first, then the face
      const float u0 = i / float(N), u1 = (i + 1) / float(N),
                  h = lowAt((u0 + u1) * 0.5f);
      const ImVec2 qa = up(mix(a, b, u0), h), qb = up(mix(a, b, u1), h);
      ImVec2 under[4] = {qa,
                         qb,
                         {qb.x + back.x, qb.y + back.y},
                         {qa.x + back.x, qa.y + back.y}};
      dl->AddConvexPolyFilled(under, 4, col(times(stone, la), 0.22f, alpha));
    }
    const float run =
        std::sqrt(p.width * p.width + p.depth * p.depth) / M / 8.0f;
    for (int i = 0; i < N; i++) {
      const float u0 = i / float(N), u1 = (i + 1) / float(N),
                  h = lowAt((u0 + u1) * 0.5f);
      face(dl, tex, mix(a, b, u0), mix(a, b, u1), h, h, p.tall, u0 * run,
           u1 * run, la, lb, shade, alpha);
      const ImVec2 qa = up(mix(a, b, u0), h), qb = up(mix(a, b, u1), h);
      const ImU32 ink = IM_COL32(7, 6, 9, static_cast<int>(255 * alpha));
      dl->AddLine(qa, qb, ink, 3.0f);
      if (i > 0) {
        const float was = lowAt((i - 0.5f) / N);
        if (was != h)
          dl->AddLine(up(mix(a, b, u0), was), qa, ink, 3.0f);
      }
    }
    ImVec2 cap[4] = {up(a, p.tall),
                     up(b, p.tall),
                     {b.x + back.x, b.y - p.tall + back.y},
                     {a.x + back.x, a.y - p.tall + back.y}};
    dl->AddConvexPolyFilled(cap, 4, col(times(stone, la), 0.72f, alpha));
    dl->AddPolyline(cap, 4, IM_COL32(7, 6, 9, static_cast<int>(235 * alpha)),
                    ImDrawFlags_Closed, 2.0f);
    if (grand) {
      // The great doors carry the cult's mark on the lintel.
      const ImVec2 m = up(mix(a, b, 0.5f), p.tall - 0.45f * M);
      const float r = 0.62f * M, sk = 0.5f * dir * r;
      const ImVec2 q[4] = {{m.x - r, m.y - r - sk},
                           {m.x + r, m.y - r + sk},
                           {m.x + r, m.y + r + sk},
                           {m.x - r, m.y + r - sk}};
      const ImVec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
      const ImU32 c = col({0.75f, 0.12f, 0.08f}, 1.0f, 0.85f * alpha);
      const ImU32 cs[4] = {c, c, c, c};
      quad(dl, CREST, q, uv, cs);
    }
    return true;
  }

  if (p.kind == "gate") {
    const CollisionSystem *solid = prediction->getCollisionSystem();
    if (!solid || ((solid->getDoorsOpen() >> p.variant) & 1u))
      return true;
    // Iron bars let down across the way, held by violet light.
    const ImVec2 a = feet, b = toScreen(p.x + p.width, p.y + p.depth);
    const float pulse = 0.5f + 0.5f * std::sin(t * 2.2f);
    const Rgb l = roomLight(p.x + p.width * (part + 0.5f) / 10.0f,
                            p.y + p.depth * (part + 0.5f) / 10.0f);
    const Rgb iron = times({0.55f, 0.50f, 0.56f}, l);
    for (int k = 0; k < 2; k++) {
      const ImVec2 f = mix(a, b, (part + 0.25f + 0.5f * k) / 10.0f);
      dl->AddLine(f, up(f, p.tall), INK, 10.0f);
      dl->AddLine(f, up(f, p.tall), col(iron, 1.1f), 5.5f);
      dl->AddTriangleFilled(ImVec2(f.x - 6, f.y - 8), ImVec2(f.x + 6, f.y - 8),
                            ImVec2(f.x, f.y + 5), INK);
    }
    for (float h : {0.7f, 1.9f, 2.9f}) {
      const ImVec2 q = up(mix(a, b, part / 10.0f), h * M),
                   r = up(mix(a, b, (part + 1) / 10.0f), h * M);
      dl->AddLine(q, r, INK, 9.0f);
      dl->AddLine(q, r, col({0.72f, 0.42f, 1.0f}, 0.75f + 0.25f * pulse), 3.0f);
    }
    if (part != 9 || p.variant != 0)
      return true;
    int standing = 0; // one violet pip for every pylon still up
    for (const auto &[id, view] : arena->enemies()) {
      if (view.state.mob == static_cast<uint8_t>(Arena::InstanceMob::Pylon) &&
          view.state.state != static_cast<uint8_t>(EnemyState::Dead) &&
          !view.dying) {
        standing++;
      }
    }
    const ImVec2 m = up(mix(a, b, 0.5f), p.tall + 0.6f * M);
    for (int i = 0; i < standing; i++) {
      const ImVec2 c(m.x + (i - (standing - 1) * 0.5f) * 24.0f, m.y);
      ImVec2 d[4] = {
          {c.x, c.y - 9}, {c.x + 9, c.y}, {c.x, c.y + 9}, {c.x - 9, c.y}};
      dl->AddConvexPolyFilled(d, 4, col({0.75f, 0.45f, 1.0f}));
      dl->AddPolyline(d, 4, INK, ImDrawFlags_Closed, 2.0f);
    }
    return true;
  }

  if (p.kind == "column") {
    const bool vaulted = (p.variant & 1) != 0, broken = p.variant >= 2;
    const Rgb stone = vaulted ? Rgb{0.44f, 0.38f, 0.45f} : SANDSTONE;
    const Rgb l = roomLight(p.x, p.y + 45.0f);
    const float tall = broken ? p.tall * (0.30f + 0.25f * rnd(seed)) : p.tall;
    ImVec2 f[4];
    const float r = 0.80f * M;
    const float alpha = ghostAlpha(feet.x - 1.3f * M, feet.x + 1.3f * M,
                                   feet.y - tall - 0.6f * M, feet.y, p.y);
    dl->AddEllipseFilled(ImVec2(feet.x + 12, feet.y + 6),
                         ImVec2(1.5f * M, 0.7f * M), IM_COL32(0, 0, 0, 110),
                         0.0f, 24);
    footprintBox(p.x, p.y, 1.0f * M, 1.0f * M, 0.0f, f);
    ImVec2 o[4] = {f[3], f[0], f[1], f[2]};
    block(dl, o, 0, 0.4f * M, stone, l, alpha);
    // The drum: vertical strips turning from light to ink shadow.
    constexpr int N = 12;
    const float top = broken ? tall : tall - 0.55f * M;
    for (int i = 0; i < N; i++) {
      const float a0 = 3.14159f * (1.0f - i / float(N)),
                  a1 = 3.14159f * (1.0f - (i + 1) / float(N));
      const ImVec2 q0(feet.x + std::cos(a0) * r,
                      feet.y + std::sin(a0) * r * 0.5f);
      const ImVec2 q1(feet.x + std::cos(a1) * r,
                      feet.y + std::sin(a1) * r * 0.5f);
      const float turn = (i + 0.5f) / N;
      const float shade = turn < 0.18f   ? 0.78f
                          : turn < 0.52f ? 1.12f
                          : turn < 0.72f ? 0.66f
                                         : 0.26f;
      const float j0 = broken ? (rnd(seed + i) - 0.5f) * 0.7f * M : 0.0f,
                  j1 = broken ? (rnd(seed + i + 1u) - 0.5f) * 0.7f * M : 0.0f;
      const ImVec2 q[4] = {up(q0, 0.4f * M), up(q1, 0.4f * M), up(q1, top + j1),
                           up(q0, top + j0)};
      const float u0 = turn * 0.31f + rnd(seed), u1 = u0 + 0.31f / N;
      const ImVec2 uv[4] = {{u0, 0.92f},
                            {u1, 0.92f},
                            {u1, 1 - top / WALL_TALL},
                            {u0, 1 - top / WALL_TALL}};
      const float gain = vaulted ? 1.5f : 1.15f;
      const ImU32 lo = col(l, shade * gain, alpha),
                  hi = col(l, shade * gain * 0.55f, alpha);
      const ImU32 c[4] = {lo, lo, hi, hi};
      quad(dl, vaulted ? VAULT : TEMPLE, q, uv, c);
    }
    const ImU32 ink = IM_COL32(7, 6, 9, static_cast<int>(240 * alpha));
    dl->AddLine(ImVec2(feet.x - r, feet.y - 0.4f * M),
                ImVec2(feet.x - r, feet.y - top), ink, 2.2f);
    dl->AddLine(ImVec2(feet.x + r, feet.y - 0.4f * M),
                ImVec2(feet.x + r, feet.y - top), ink, 2.2f);
    if (!broken) {
      footprintBox(p.x, p.y, 1.05f * M, 1.05f * M, 0.0f, f);
      ImVec2 k[4] = {f[3], f[0], f[1], f[2]};
      block(dl, k, top, tall, stone, {l.r * 0.6f, l.g * 0.6f, l.b * 0.6f},
            alpha);
    }
    return true;
  }

  // --- On the walls --------------------------------------------------------
  if (p.kind == "mark") {
    // Paint daubed on the far right-hand wall: 1 the cult's own mark, 2.. the
    // pictures (never words) of the one in chains.
    const float half = p.scale * 0.5f * M;
    const ImVec2 c = toScreen(p.x - 6.0f, p.y + 12.0f);
    const float w = half * 0.894f, sk = half * 0.447f;
    const ImVec2 q[4] = {{c.x - w, c.y - 10 - sk - p.tall - 2 * half},
                         {c.x + w, c.y - 10 + sk - p.tall - 2 * half},
                         {c.x + w, c.y - 10 + sk - p.tall},
                         {c.x - w, c.y - 10 - sk - p.tall}};
    const bool crest = p.variant == 1;
    const float u = crest ? 0.0f : (p.variant - 2) * 0.25f,
                du = crest ? 1.0f : 0.25f;
    const ImVec2 uv[4] = {{u, 0}, {u + du, 0}, {u + du, 1}, {u, 1}};
    const Rgb l = roomLight(p.x, p.y + 50.0f);
    const ImU32 k = crest ? col(times({0.95f, 0.20f, 0.13f}, l), 0.9f, 0.9f)
                          : col(l, 1.25f, 0.95f);
    const ImU32 cs[4] = {k, k, k, k};
    quad(dl, crest ? CREST : SCRAWL, q, uv, cs);
    return true;
  }
  if (p.kind == "sconce") {
    // A torch in an iron hand on the far wall.
    const ImVec2 c = up(toScreen(p.x, p.y + 10.0f), 2.0f * M);
    const float fl = 0.85f + 0.15f * std::sin(t * 9.0f + seed);
    dl->AddLine(ImVec2(c.x, c.y - 8), ImVec2(c.x + p.variant * 9.0f, c.y + 8),
                INK, 9.0f);
    dl->AddLine(ImVec2(c.x + p.variant * 9.0f, c.y + 26),
                ImVec2(c.x + p.variant * 9.0f, c.y), INK, 11.0f);
    dl->AddLine(ImVec2(c.x + p.variant * 9.0f, c.y + 25),
                ImVec2(c.x + p.variant * 9.0f, c.y), col({0.42f, 0.30f, 0.20f}),
                6.0f);
    const ImVec2 f(c.x + p.variant * 9.0f, c.y);
    halo(dl, ImVec2(f.x, f.y - 10), 1.2f * M, {1.0f, 0.50f, 0.16f}, 0.20f * fl);
    ImVec2 fire[5] = {{f.x - 9, f.y - 2},
                      {f.x - 6, f.y - 16 * fl},
                      {f.x + 2, f.y - 34 * fl},
                      {f.x + 8, f.y - 14 * fl},
                      {f.x + 8, f.y - 1}};
    dl->AddConvexPolyFilled(fire, 5, IM_COL32(255, 138, 36, 255));
    dl->AddEllipseFilled(ImVec2(f.x, f.y - 7), ImVec2(4.5f, 8.0f * fl),
                         IM_COL32(255, 232, 150, 255), 0.0f, 12);
    return true;
  }
  if (p.kind == "magmafall") {
    // Fire weeping down the wall in ropes, each with its own slow drip.
    const ImVec2 a = feet, b = toScreen(p.x + p.width, p.y + p.depth);
    const int n = std::max(4, static_cast<int>(p.width / 17.0f));
    for (int i = 0; i < n; i++) {
      const float u = (i + 0.5f) / n, w = 5.0f + 10.0f * rnd(seed + i);
      const float reach = p.tall * (0.55f + 0.45f * rnd(seed + 30u + i));
      const ImVec2 f = up(mix(a, b, u), p.tall - reach),
                   top = up(mix(a, b, u), p.tall);
      dl->AddLine(f, top, IM_COL32(40, 8, 6, 255), w + 7.0f);
      dl->AddCircleFilled(f, w * 0.5f + 3.5f, IM_COL32(40, 8, 6, 255), 12);
      dl->AddLine(f, top, IM_COL32(226, 62, 12, 255), w);
      dl->AddCircleFilled(f, w * 0.5f, IM_COL32(226, 62, 12, 255), 12);
      dl->AddLine(ImVec2(f.x, f.y - 6), top, IM_COL32(255, 186, 74, 235),
                  w * 0.36f);
      const float s = std::fmod(
          t * (0.16f + 0.1f * rnd(seed + 60u + i)) + rnd(seed + 90u + i), 1.0f);
      dl->AddCircleFilled(ImVec2(top.x, top.y + reach * s), w * 0.44f,
                          IM_COL32(255, 226, 140, 230), 10);
      const float drop = std::fmod(t * 0.5f + rnd(seed + 120u + i), 1.0f);
      if (reach < p.tall * 0.95f) {
        dl->AddCircleFilled(ImVec2(f.x, f.y + drop * drop * (p.tall - reach)),
                            3.0f, IM_COL32(255, 160, 60, 240), 8);
      }
    }
    halo(dl, up(mix(a, b, 0.5f), p.tall * 0.45f), 2.6f * M,
         {1.0f, 0.36f, 0.08f}, 0.16f);
    return true;
  }
  if (p.kind == "goo") {
    // Slime let down the wall in curtains.
    const Rgb l = here;
    for (int i = 0; i < 7; i++) {
      const float ox =
          (i - 3) * 0.26f * M * p.scale + (rnd(seed + i) - 0.5f) * 10.0f;
      const float top = (2.6f + 1.6f * rnd(seed + 9u + i)) * M,
                  len = (0.8f + 2.0f * rnd(seed + 19u + i)) * M * p.scale;
      const float w = 6.0f + 9.0f * rnd(seed + 29u + i);
      const ImVec2 a(feet.x + ox, feet.y - top),
          b(a.x, a.y + std::min(len, top));
      drip(dl, a, b, w, times({0.46f, 0.62f, 0.26f}, l), 1.0f);
    }
    return true;
  }

  // --- Foreground ----------------------------------------------------------
  if (p.kind == "strands") {
    // Webs of slime across the tunnel, over whoever walks under them.
    const float half = p.width * 0.5f;
    const float alpha = ghostAlpha(feet.x - half, feet.x + half,
                                   feet.y - p.tall, feet.y - 0.6f * M, p.y);
    const Rgb l = roomLight(p.x, p.y);
    for (int i = 0; i < 11; i++) {
      const float u = (i + rnd(seed + i)) / 11.0f,
                  edge = std::fabs(u - 0.5f) * 2.0f;
      const float x = feet.x - half + p.width * u;
      const float len =
          p.tall *
          (0.16f + 0.62f * edge * edge * (0.7f + 0.5f * rnd(seed + 40u + i)));
      const float sway = std::sin(t * 0.7f + i) * 5.0f, w = 4.0f + 8.0f * edge;
      const ImVec2 a(x, feet.y - p.tall), b(x + sway, feet.y - p.tall + len);
      drip(dl, a, b, w * 1.3f, times({0.40f, 0.54f, 0.22f}, l), alpha);
    }
    return true;
  }
  if (p.kind == "skyshaft") {
    // Daylight down the hole she made: cold, thin, with dust turning in it.
    for (int i = 0; i < 5; i++) {
      const float x = feet.x + (i - 2) * 1.9f * M,
                  w = (1.1f + 0.7f * rnd(seed + i)) * M;
      const float a = 0.030f + 0.012f * std::sin(t * 0.5f + i * 2.0f);
      const ImVec2 w0 = ImGui::GetFontTexUvWhitePixel();
      const ImU32 hi = col({0.62f, 0.80f, 1.0f}, 1.0f, a * 2.0f),
                  lo = col({0.62f, 0.80f, 1.0f}, 1.0f, 0.0f);
      const ImVec2 q[4] = {{x - w + 190, feet.y - 11 * M},
                           {x + w + 190, feet.y - 11 * M},
                           {x + w * 1.3f, feet.y + 30},
                           {x - w * 1.3f, feet.y + 30}};
      const ImVec2 uv[4] = {w0, w0, w0, w0};
      const ImU32 c[4] = {hi, hi, lo, lo};
      dl->PrimReserve(6, 4);
      dl->PrimQuadUV(q[0], q[1], q[2], q[3], uv[0], uv[1], uv[2], uv[3], hi);
      for (int k = 0; k < 4; k++)
        dl->VtxBuffer[dl->VtxBuffer.Size - 4 + k].col = c[k];
    }
    for (int i = 0; i < 40; i++) {
      const float s = std::fmod(
          rnd(seed + i) + t * (0.012f + 0.02f * rnd(seed + 50u + i)), 1.0f);
      dl->AddCircleFilled(
          ImVec2(feet.x + (rnd(seed + 100u + i) - 0.5f) * 10 * M + 60 * (1 - s),
                 feet.y - 6.5f * M * (1 - s)),
          1.0f + rnd(seed + 7u * i),
          col({0.8f, 0.9f, 1.0f}, 1.0f, 0.35f * std::sin(s * 3.14f)), 6);
    }
    return true;
  }

  // --- Things people and creatures left -------------------------------------
  if (p.kind == "old_egg") {
    const float h = p.scale * M, w = h * 0.8f;
    dl->AddEllipseFilled(ImVec2(feet.x + h * 0.10f, feet.y),
                         ImVec2(w * 0.60f, w * 0.27f), IM_COL32(0, 0, 0, 130),
                         0.0f, 16);
    const float u = p.variant * 0.25f, turn = (rnd(seed) - 0.5f) * 0.34f;
    const float breathe = 1.0f + 0.012f * std::sin(t * 1.2f + seed);
    ImVec2 q[4] = {{-w * 0.5f, -h * breathe},
                   {w * 0.5f, -h * breathe},
                   {w * 0.5f, h * 0.06f},
                   {-w * 0.5f, h * 0.06f}};
    for (ImVec2 &c : q)
      c = {feet.x + c.x * std::cos(turn) - c.y * std::sin(turn),
           feet.y + c.x * std::sin(turn) + c.y * std::cos(turn)};
    const ImVec2 uv[4] = {{u, 0}, {u + 0.25f, 0}, {u + 0.25f, 1}, {u, 1}};
    const ImU32 hi = col(here, 1.35f), lo = col(here, 0.62f);
    const ImU32 c[4] = {hi, hi, lo, lo};
    quad(dl, EGG, q, uv, c);
    return true;
  }
  if (p.kind == "shell") {
    // Bits of a hatched egg lying in what came out of it.
    const float r = p.scale * M;
    dl->AddEllipseFilled(feet, ImVec2(r * 0.9f, r * 0.42f),
                         col(times({0.16f, 0.22f, 0.12f}, here), 0.9f, 0.7f),
                         0.0f, 18);
    for (int i = 0; i < 4; i++) {
      const float a = rnd(seed + i) * 6.283f, d = rnd(seed + 9u + i) * r * 0.6f,
                  s = r * (0.16f + 0.18f * rnd(seed + 19u + i));
      const ImVec2 c(feet.x + std::cos(a) * d, feet.y + std::sin(a) * d * 0.5f);
      const float t0 = rnd(seed + 29u + i) * 6.283f;
      ImVec2 q[4];
      for (int k = 0; k < 4; k++)
        q[k] = {c.x + std::cos(t0 + k * 1.3f) * s,
                c.y + std::sin(t0 + k * 1.3f) * s * 0.55f};
      dl->AddConvexPolyFilled(
          q, 4, col(times({0.58f, 0.56f, 0.44f}, here), i % 2 ? 0.95f : 0.6f));
      dl->AddPolyline(q, 4, INK, ImDrawFlags_Closed, 1.6f);
    }
    return true;
  }
  if (p.kind == "candles") {
    // Tallow on the floor in its own spilled wax, tallest in the middle.
    const int n = std::clamp(static_cast<int>(p.width), 3, 26);
    dl->AddEllipseFilled(feet, ImVec2(p.scale * 0.75f * M, p.scale * 0.36f * M),
                         col(times({0.58f, 0.50f, 0.38f}, here), 0.75f), 0.0f,
                         20);
    struct Stick {
      float x, y, h;
    };
    Stick s[26];
    for (int i = 0; i < n; i++) {
      const float a = rnd(seed + i) * 6.283f,
                  d = std::sqrt(rnd(seed + 40u + i));
      s[i] = {feet.x + std::cos(a) * d * p.scale * 0.6f * M,
              feet.y + std::sin(a) * d * p.scale * 0.28f * M,
              (0.10f + 0.34f * rnd(seed + 80u + i) * (1.2f - d)) * M};
    }
    std::sort(s, s + n,
              [](const Stick &a, const Stick &b) { return a.y < b.y; });
    halo(dl, ImVec2(feet.x, feet.y - 0.3f * M), 1.1f * M, {1.0f, 0.62f, 0.22f},
         0.22f);
    for (int i = 0; i < n; i++) {
      const float fl = 0.8f + 0.2f * std::sin(t * (8.0f + i % 5) + i * 2.1f);
      dl->AddRectFilled(ImVec2(s[i].x - 4.5f, s[i].y - s[i].h - 1),
                        ImVec2(s[i].x + 4.5f, s[i].y + 2), INK, 2.0f);
      dl->AddRectFilled(ImVec2(s[i].x - 3, s[i].y - s[i].h),
                        ImVec2(s[i].x + 3, s[i].y + 1),
                        IM_COL32(222, 188, 132, 255), 1.5f);
      dl->AddRectFilled(ImVec2(s[i].x + 0.5f, s[i].y - s[i].h + 3),
                        ImVec2(s[i].x + 3, s[i].y + 1),
                        IM_COL32(120, 84, 54, 255));
      const ImVec2 f(s[i].x + std::sin(t * 5 + i) * 0.8f, s[i].y - s[i].h);
      dl->AddTriangleFilled(
          ImVec2(f.x - 3.2f, f.y - 1), ImVec2(f.x + 3.2f, f.y - 1),
          ImVec2(f.x, f.y - 13 * fl), IM_COL32(255, 160, 50, 255));
      dl->AddCircleFilled(ImVec2(f.x, f.y - 3), 2.0f,
                          IM_COL32(255, 238, 176, 255), 8);
    }
    return true;
  }
  if (p.kind == "shrine") {
    // An altar: a stepped base, a slab, bowls of what was offered.
    const bool grand = p.variant == 1, vaulted = p.variant == 2;
    const Rgb stone = vaulted ? Rgb{0.40f, 0.34f, 0.40f} : SANDSTONE;
    const Rgb l = roomLight(p.x, p.y + 40.0f);
    const float along = (grand ? 3.0f : 1.5f) * M,
                across = (grand ? 1.1f : 0.7f) * M;
    auto step = [&](float ka, float kb, float from, float to) {
      ImVec2 f[4];
      footprintBox(p.x, p.y, along * ka, across * kb, 0.0f, f);
      const ImVec2 o[4] = {f[3], f[0], f[1], f[2]};
      block(dl, o, from * M, to * M, stone, l);
    };
    step(1.35f, 1.7f, 0, 0.22f);
    step(1.16f, 1.35f, 0.22f, 0.44f);
    step(0.85f, 0.8f, 0.44f, 0.95f);
    step(1.0f, 1.0f, 0.95f, 1.15f);
    const int bowls = grand ? 5 : 3;
    for (int i = 0; i < bowls; i++) {
      const float u = (i - (bowls - 1) * 0.5f) / bowls * 1.7f;
      const ImVec2 c =
          up(toScreen(p.x + 0.894f * along * u, p.y + 0.447f * along * u),
             1.18f * M);
      if (grand && i == 2) { // the book, open, in the middle
        ImVec2 pg[4] = {{c.x - 26, c.y - 10},
                        {c.x + 2, c.y - 2},
                        {c.x + 2, c.y + 10},
                        {c.x - 26, c.y + 2}};
        ImVec2 pr[4] = {{c.x + 2, c.y - 2},
                        {c.x + 28, c.y - 6},
                        {c.x + 28, c.y + 6},
                        {c.x + 2, c.y + 10}};
        dl->AddConvexPolyFilled(pg, 4,
                                col(times({0.95f, 0.86f, 0.66f}, l), 1.1f));
        dl->AddConvexPolyFilled(pr, 4,
                                col(times({0.95f, 0.86f, 0.66f}, l), 0.85f));
        dl->AddPolyline(pg, 4, INK, ImDrawFlags_Closed, 2.0f);
        dl->AddPolyline(pr, 4, INK, ImDrawFlags_Closed, 2.0f);
        continue;
      }
      dl->AddEllipseFilled(ImVec2(c.x, c.y + 3), ImVec2(12, 7), INK, 0.0f, 16);
      dl->AddEllipseFilled(c, ImVec2(11, 5.5f),
                           col(times({0.55f, 0.36f, 0.22f}, l)), 0.0f, 16);
      dl->AddEllipseFilled(c, ImVec2(8, 3.6f), col({0.45f, 0.07f, 0.05f}, l.r),
                           0.0f, 16);
    }
    return true;
  }
  if (p.kind == "bedroll") {
    ImVec2 f[4];
    footprintBox(p.x, p.y, 0.42f * M, 0.95f * M, (rnd(seed) - 0.5f) * 0.35f, f);
    const ImVec2 o[4] = {f[3], f[0], f[1], f[2]};
    static constexpr Rgb CLOTH[4] = {{0.42f, 0.20f, 0.16f},
                                     {0.36f, 0.32f, 0.24f},
                                     {0.26f, 0.28f, 0.30f},
                                     {0.48f, 0.36f, 0.20f}};
    block(dl, o, 0, 0.12f * M, CLOTH[p.variant & 3], here);
    footprintBox(p.x + 0.80f * M * 0.75f, p.y - 0.40f * M * 0.75f, 0.32f * M,
                 0.18f * M, 0.0f, f);
    const ImVec2 k[4] = {f[3], f[0], f[1], f[2]};
    block(dl, k, 0.12f * M, 0.26f * M, {0.62f, 0.56f, 0.44f}, here);
    return true;
  }
  if (p.kind == "crate") {
    const float s = p.scale * (0.36f + 0.14f * rnd(seed)) * M;
    dl->AddEllipseFilled(ImVec2(feet.x + 6, feet.y + 3),
                         ImVec2(s * 1.6f, s * 0.75f), IM_COL32(0, 0, 0, 110),
                         0.0f, 16);
    if (p.variant % 3 == 2) { // a clay jar
      const float h = s * 2.0f;
      dl->AddEllipseFilled(ImVec2(feet.x, feet.y - h * 0.45f),
                           ImVec2(s * 0.86f, h * 0.5f), INK, 0.0f, 20);
      dl->AddEllipseFilled(
          ImVec2(feet.x, feet.y - h * 0.45f), ImVec2(s * 0.80f, h * 0.46f),
          col(times({0.42f, 0.23f, 0.14f}, here), 0.6f), 0.0f, 20);
      dl->AddEllipseFilled(ImVec2(feet.x - s * 0.18f, feet.y - h * 0.5f),
                           ImVec2(s * 0.52f, h * 0.38f),
                           col(times({0.66f, 0.38f, 0.22f}, here), 1.1f), 0.0f,
                           20);
      dl->AddEllipseFilled(ImVec2(feet.x, feet.y - h * 0.9f),
                           ImVec2(s * 0.42f, s * 0.18f), INK, 0.0f, 16);
      return true;
    }
    ImVec2 f[4];
    footprintBox(p.x, p.y, s, s, (rnd(seed + 3u) - 0.5f) * 0.5f, f);
    const ImVec2 o[4] = {f[3], f[0], f[1], f[2]};
    block(dl, o, 0, s * 1.5f, {0.46f, 0.32f, 0.20f}, here);
    for (float h : {0.35f, 1.15f}) {
      dl->AddLine(up(o[0], h * s), up(o[3], h * s), INK, 1.6f);
      dl->AddLine(up(o[3], h * s), up(o[2], h * s), INK, 1.6f);
    }
    return true;
  }
  if (p.kind == "chain") {
    // Great links on the floor from what is bound to where it is held.
    const ImVec2 a = feet, b = toScreen(p.x + p.width, p.y + p.depth);
    const float len = std::hypot(b.x - a.x, b.y - a.y);
    const int n = std::max(3, static_cast<int>(len / 30.0f));
    const float ang = std::atan2(b.y - a.y, b.x - a.x);
    for (int i = 2; i < n; i++) {
      const float u = (i + 0.5f) / n, wob = std::sin(u * 7.0f + seed) * 16.0f;
      const ImVec2 c(a.x + (b.x - a.x) * u - std::sin(ang) * wob,
                     a.y + (b.y - a.y) * u + std::cos(ang) * wob * 0.6f);
      const Rgb l = roomLight(c.x + camera->x - Config::Screen::WIDTH * 0.5f,
                              c.y + camera->y - Config::Screen::HEIGHT * 0.5f);
      const bool flat = i % 2 == 0;
      const ImVec2 r(19, flat ? 11.0f : 4.0f);
      dl->AddEllipse(ImVec2(c.x + 2, c.y + 5), r, IM_COL32(0, 0, 0, 120), ang,
                     18, 7.0f);
      dl->AddEllipse(c, r, INK, ang, 18, 8.5f);
      dl->AddEllipse(c, r, col(times({0.50f, 0.46f, 0.50f}, l), 1.15f), ang, 18,
                     4.0f);
    }
    const ImVec2 k = b;
    dl->AddEllipseFilled(k, ImVec2(26, 14), INK, 0.0f, 18);
    dl->AddEllipseFilled(up(k, 5), ImVec2(21, 11), col(times(IRON, here), 1.6f),
                         0.0f, 18);
    return true;
  }
  if (p.kind == "embers") {
    for (int i = 0; i < 9; i++) {
      const float s = std::fmod(
          t * (0.16f + 0.12f * rnd(seed + i)) + rnd(seed + 20u + i), 1.0f);
      dl->AddCircleFilled(
          ImVec2(feet.x + (rnd(seed + 40u + i) - 0.5f) * p.scale * 1.5f * M +
                     std::sin(s * 7 + i) * 9,
                 feet.y - s * 2.6f * M),
          2.2f, col({1.0f, 0.55f, 0.18f}, 1.0f, (1 - s) * 0.9f), 6);
    }
    return true;
  }
  return false;
}
