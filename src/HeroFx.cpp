#include "HeroFx.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "Ground.h"
#include "config/WadeConfig.h"

namespace HeroFx {
namespace {

using Kind = SpellFx::Kind;
using Palette = SpellFx::Palette;
using Look = SpellFx::Look;
using Point = SpellFx::Point;

constexpr float PI = 3.14159265f;
constexpr float INK = -1.0f;  // Brush's tone for ink
constexpr float CORE = 3.0f, HOT = 2.0f, MID = 1.0f;
constexpr float ARM = 52.0f;  // from his feet to those of whoever he hit

float clamp01(float t) { return std::clamp(t, 0.0f, 1.0f); }
float lerp(float a, float b, float t) { return a + (b - a) * t; }
float easeOut(float t) { return 1.0f - std::pow(1.0f - clamp01(t), 3.0f); }
float easeIn(float t) { return clamp01(t) * clamp01(t); }
// Past the mark and back onto it.
float overshoot(float t) {
  const float p = clamp01(t) - 1.0f;
  return 1.0f + 2.7f * p * p * p + 1.7f * p * p;
}

Look look(float erosion, float extra, float seed = 0.0f, float alpha = 1.0f) {
  Look o;
  o.erosion = erosion;
  o.extra = extra;
  o.seed = seed;
  o.alpha = alpha;
  return o;
}

void dust(SpellFx& fx, float u, int count, float x, float y, float spread,
          float size, float seed) {
  if (u < 0.0f || u >= 1.0f) return;
  std::vector<SpellFx::Puff> puffs;
  for (int i = 0; i < count; i++) {
    const float a = SpellFx::hash(i + seed) * 2.0f * PI;
    const float d =
        spread * easeOut(u) * (0.5f + 0.6f * SpellFx::hash(i + seed + 3));
    puffs.push_back(
        {x + std::cos(a) * d,
         y + std::sin(a) * d * 0.4f -
             easeOut(u) * 16.0f * SpellFx::hash(i + seed + 4),
         size * (0.6f + 0.9f * SpellFx::hash(i + seed + 2)) * (0.6f + 0.6f * u),
         lerp(0.12f, 1.12f, u), i + seed});
  }
  fx.puffs(puffs, Palette::Smoke, 0.85f);
}

void rocks(SpellFx& fx, float age, int count, float x, float y, float width,
           float speed, float size, float seed) {
  constexpr float GRAVITY = 1000.0f;
  for (int i = 0; i < count; i++) {
    const float s = i * 5.3f + seed;
    const float a = -PI * 0.5f + (SpellFx::hash(s) - 0.5f) * 2.2f;
    const float v = speed * (0.5f + 0.5f * SpellFx::hash(s + 1));
    const float up = -std::sin(a) * v, flight = 2.0f * up / GRAVITY;
    if (age < 0.0f || age > flight + 0.35f) continue;
    const float t = std::min(age, flight);
    const float r = (2.5f + 4.5f * SpellFx::hash(s + 2)) * size;
    fx.quad(
        x + (SpellFx::hash(s + 4) - 0.5f) * width + std::cos(a) * v * t,
        y - up * t + GRAVITY * 0.5f * t * t, r, r, 0.0f, Kind::Rock,
        Palette::Abyss,
        look(clamp01(age * 1.6f), t * 9.0f * (SpellFx::hash(s + 3) - 0.5f) * 2,
             s, 1.0f - clamp01((age - flight) / 0.35f)));
  }
}

// Draws the parts of a stroke that lie on one side of the body. `points` run
// tail to head.
void stripSide(SpellFx& fx, const std::vector<Point>& points,
               const std::vector<float>& widths, const std::vector<bool>& near,
               bool front, Kind kind, Palette palette, const Look& o) {
  const int last = static_cast<int>(points.size()) - 1;
  for (int i = 0; i < last;) {
    int end = i;
    while (end < last && near[end] == near[i]) end++;
    if (near[i] == front) {
      fx.strip({points.begin() + i, points.begin() + end + 1},
               {widths.begin() + i, widths.begin() + end + 1}, kind, palette, o,
               static_cast<float>(i) / last, static_cast<float>(end) / last);
    }
    i = end;
  }
}

// The one shape every payoff shares: ink thrown the way the blow went, a
// burst, and a hard star.
void flash(SpellFx& fx, float x, float y, float size, float erosion,
           Palette palette, float way, float seed) {
  if (erosion >= 1.0f) return;
  fx.burst(x, y, 7, palette, 92.0f * size, 12.0f * size, 0.08f, INK, erosion,
           seed + 9, way, 1.6f);
  fx.burst(x, y, 9, palette, 56.0f * size, 9.0f * size, 0.09f, HOT, erosion,
           seed);
  fx.quad(x, y, 34.0f * size, 30.0f * size, 0.0f, Kind::Star, palette,
          look(erosion, 8.0f, seed * 0.1f));
}

// A four-pointed glint. `u`: 0..1 through its life.
void glint(SpellFx& fx, float x, float y, float size, float u,
           Palette palette) {
  if (u < 0.0f || u >= 1.0f) return;
  const float open = std::sin(u * PI);
  Look glow = look(0.0f, 0.0f, 0.0f, 0.5f * open);
  glow.additive = 1.0f;
  fx.quad(x, y, size * 1.1f, size * 1.1f, 0.0f, Kind::Glow, palette, glow);
  fx.quad(x, y, size * open, size * 0.8f * open, 0.0f, Kind::Star, palette,
          look(0.0f, 4.0f));
}

void floorRing(SpellFx& fx, float x, float y, float from, float to, float u,
               float thick, Palette palette) {
  if (u < 0.0f || u >= 1.0f) return;
  fx.ground(x, y, lerp(from, to, easeOut(u)), Kind::Ring, palette,
            look(easeIn(u), lerp(thick, 0.05f, u)));
}

// A bell, struck twice: clean rings, evenly spaced, travelling out and
// thinning to nothing. Sound, so no burst, no sparks and no torn edge.
void soundWaves(SpellFx& fx, float x, float y, float reach, float age,
                bool floor) {
  constexpr float STRIKE = 0.28f, APART = 0.075f, LIFE = 0.75f;
  for (int strike = 0; strike < 2; strike++) {
    for (int i = 0; i < (floor ? 1 : 3); i++) {
      const float u = (age - strike * STRIKE - i * APART) / LIFE;
      if (u < 0.0f || u >= 1.0f) continue;
      const float radius = lerp(14.0f, reach, 1.0f - (1.0f - u) * (1.0f - u));
      const float line = (floor ? 3.4f : 2.8f) - 0.7f * i;  // pixels
      const Look o =
          look(u * u, line / radius, i + strike * 3.0f, 0.95f * (1.0f - u * u));
      const Palette tone = i == 0 ? Palette::Gold : Palette::Air;
      if (floor) {
        fx.ground(x, y, radius, Kind::Wave, tone, o);
      } else {
        fx.quad(x, y, radius, radius, 0.0f, Kind::Wave, tone, o);
      }
    }
  }
}

}  // namespace

// ---------------------------------------------------------------------------
// Wade: no magic. The effect belongs to the hit: air, sweat, ink. His lead
// arm cuts the air with its own tiger stripes, his rear hand trails its wraps.
// ---------------------------------------------------------------------------

namespace {

bool toBody(const PunchPose& p) {
  return p.punch.kind == PunchFx::Kind::BodyJab ||
         p.punch.kind == PunchFx::Kind::BodyCross ||
         p.punch.kind == PunchFx::Kind::Liver;
}

// His tattooed arm: amber, the colour of a bruise for the body, gold when it
// pays off.
Palette leadTone(const PunchPose& p) {
  if (p.hot || p.finalRound) return Palette::Gold;
  return toBody(p) ? Palette::Bruise : Palette::Amber;
}

}  // namespace

void punchTrail(SpellFx& fx, const PunchPose& p, bool front) {
  assert(p.cells && p.frames > 0 && p.fps > 0 && p.scale > 0.0f);
  constexpr float FRAMES_BEHIND = 3.0f, FRAMES_LEFT = 2.5f;
  constexpr int STEPS = 14;
  // The head sits on the fist of the cell being shown; the tail is where that
  // hand was, so the trail goes the way the punch went.
  const int shown =
      std::clamp(static_cast<int>(p.elapsed * p.fps), 0, p.frames - 1);
  const float fade = p.sinceContact * p.fps;
  if (shown <= p.punch.coil) return;  // still winding up
  if (shown < 1 || fade > FRAMES_LEFT) return;

  auto fistAt = [&](float frame) {
    const int a = std::clamp(static_cast<int>(frame), 0, p.frames - 1);
    const int b = std::min(a + 1, p.frames - 1);
    const PunchFx::Fist& f =
        p.punch.leftHand ? p.cells[a].left : p.cells[a].right;
    const PunchFx::Fist& g =
        p.punch.leftHand ? p.cells[b].left : p.cells[b].right;
    const float t = clamp01(frame - a);
    return PunchFx::Fist{p.feetX + lerp(f.x, g.x, t) * p.scale,
                         p.feetY + lerp(f.y, g.y, t) * p.scale,
                         t < 0.5f ? f.near : g.near};
  };
  std::vector<Point> points;
  std::vector<float> widths, narrow;
  std::vector<bool> near;
  const bool light = p.punch.kind == PunchFx::Kind::Jab ||
                     p.punch.kind == PunchFx::Kind::BodyJab;
  const float width = (light ? 8.0f : 11.0f) * (p.hot ? 1.3f : 1.0f);
  const float from = std::max(0.0f, shown - FRAMES_BEHIND);
  float length = 0.0f;
  for (int i = 0; i < STEPS; i++) {
    const float u = static_cast<float>(i) / (STEPS - 1);
    const PunchFx::Fist f = fistAt(lerp(from, static_cast<float>(shown), u));
    if (!points.empty()) {
      length += std::hypot(f.x - points.back().x, f.y - points.back().y);
    }
    points.push_back({f.x, f.y});
    // A thin tail; his pale rear hand stays thinner, or it hides him.
    widths.push_back(
        (1.0f + width * std::pow(u, p.punch.leftHand ? 1.0f : 1.6f) *
                    (p.punch.leftHand ? 1.0f : 0.7f)) *
        p.size);
    narrow.push_back(3.0f * p.size);
    near.push_back(f.near);
  }
  if (length < 6.0f) return;  // the hand has not gone anywhere
  const float erosion = -0.15f + 1.1f * easeIn((fade + 0.5f) / 3.0f);
  if (p.punch.leftHand) {
    stripSide(fx, points, widths, near, front, Kind::Tiger, leadTone(p),
              look(erosion, std::clamp(length * 0.14f, 5.0f, 12.0f), 0.2f));
    return;
  }
  stripSide(fx, points, widths, near, front, Kind::Tiger, Palette::Air,
            look(erosion, 0.0f, 0.9f));
  if (p.hot || p.finalRound) {
    stripSide(fx, points, narrow, near, front, Kind::Tiger, Palette::Gold,
              look(erosion, 0.0f, 0.4f));
  }
  // Two loose ends of the wrap, whipping behind the hand.
  for (int strand = 0; strand < 2; strand++) {
    std::vector<Point> loose = points;
    for (int i = 0; i < STEPS; i++) {
      const float back = 1.0f - static_cast<float>(i) / (STEPS - 1);
      loose[i].y += (std::sin(back * 7.0f + p.elapsed * 40.0f + strand * 2.6f) *
                         (7.0f + 4.0f * strand) +
                     back * 8.0f) *
                    back * p.size;
    }
    stripSide(fx, loose, narrow, near, front, Kind::Wrap, Palette::Air,
              look(std::max(0.0f, erosion), 12.0f, strand * 1.7f));
  }
}

namespace {

// Short lines rushing in on a blow while everything is stopped, redrawn like
// cels.
void rushIn(SpellFx& fx, float x, float y, float size, float held,
            Palette palette) {
  const float cel = std::floor(held * 14.0f);
  for (int i = 0; i < 12; i++) {
    const float s = i * 3.1f + cel * 7.7f;
    const float a = (i + SpellFx::hash(s)) / 12.0f * 2.0f * PI;
    const float inner = (58.0f + 26.0f * SpellFx::hash(s + 1)) * size;
    const float half = (16.0f + 22.0f * SpellFx::hash(s + 2)) * size;
    fx.quad(x + std::cos(a) * (inner + half), y + std::sin(a) * (inner + half),
            half, 4.5f * size, a + PI, Kind::Brush, palette,
            look(0.05f, i % 3 == 0 ? HOT : INK, s));
  }
}

// The Power Shot's wind-up: he sinks, and everything around him is drawn
// into the low fist until it goes off. Longer than an arm because it is the
// one punch with time to be seen coming.
void powerGather(SpellFx& fx, const PunchPose& p) {
  const float u =
      clamp01(1.0f + p.sinceContact * 1000.0f / Config::Wade::POWER_WINDUP_MS);
  const PunchFx::Cell& cell = p.cells[p.punch.coil];
  const PunchFx::Fist& fist = p.punch.leftHand ? cell.left : cell.right;
  const float x = p.feetX + fist.x * p.scale, y = p.feetY + fist.y * p.scale;
  rushIn(fx, x, y, lerp(0.95f, 0.45f, easeIn(u)), p.elapsed, Palette::Gold);
  Look glow = look(0.0f, 0.0f, 0.0f, 0.25f + 0.5f * u);
  glow.additive = 1.0f;
  fx.quad(x, y, 22.0f + 34.0f * u, 22.0f + 34.0f * u, 0.0f, Kind::Glow,
          Palette::Gold, glow);
  const float knot = 5.0f + 9.0f * easeOut(u);
  fx.quad(x, y, knot, knot, p.elapsed * 14.0f, Kind::Star, Palette::Gold,
          look(0.0f, 4.0f));
}

// The Power Shot: off the floor behind him, up through the chin. Amber stripes
// climb with the blow; his wraps come loose and braid up after it.
void risingScoop(SpellFx& fx, const PunchPose& p, bool front) {
  constexpr float BEFORE = 0.04f, LIFE = 0.42f, WRAPS = 0.66f;
  constexpr int STEPS = 24;
  const float age = p.sinceContact + BEFORE;
  if (age <= 0.0f || front != (p.dirY >= -0.05f)) return;
  const float a = Ground::angle(p.dirX, p.dirY);
  const float ax = std::cos(a), ay = std::sin(a) * Ground::SQUASH;
  // Out toward the target, always climbing, then back over it.
  auto path = [&](float u) {
    const float ahead = 12.0f + 42.0f * std::sin(u * 2.2f);
    return Point{
        p.feetX + ax * ahead * p.scale,
        p.feetY + (ay * ahead - 10.0f - 158.0f * u * u - 8.0f * u) * p.scale};
  };
  const float k = age / LIFE;
  if (k < 1.0f) {
    const float head = easeOut(k * 3.0f), tail = 0.45f * easeIn(k);
    std::vector<Point> points;
    std::vector<float> widths;
    for (int i = 0; i < STEPS; i++) {
      const float u = static_cast<float>(i) / (STEPS - 1);
      points.push_back(path(lerp(tail, head, u)));
      widths.push_back(
          3.0f + 25.0f * std::pow(std::max(0.0f, std::sin(u * 2.75f)), 1.1f) *
                     std::min(1.0f, (head - tail) * 1.8f));
    }
    fx.strip(points, widths, Kind::Tiger, Palette::Amber,
             look(easeIn((k - 0.2f) / 0.8f) * 1.35f - 0.15f, 15.0f, 0.15f));
  }
  const float w = p.sinceContact / WRAPS;
  if (w <= 0.0f || w >= 1.0f) return;
  const float loose = easeOut(w);
  const std::vector<float> thin(STEPS, 3.2f);
  for (int strand = 0; strand < 3; strand++) {
    std::vector<Point> points;
    for (int i = 0; i < STEPS; i++) {
      const float u = static_cast<float>(i) / (STEPS - 1);
      Point at =
          path(0.1f + u * (0.62f + 0.14f * strand) * std::min(1.0f, w * 5.0f));
      at.x += (std::sin(u * 8.0f + p.sinceContact * 13.0f + strand * 2.1f) *
                   (7.0f + 16.0f * loose) * (1.0f - 0.3f * u) +
               (strand - 1) * 6.0f) *
              p.scale;
      at.y += loose * 20.0f * (1.0f - u) * p.scale;
      points.push_back(at);
    }
    fx.strip(points, thin, Kind::Wrap, Palette::Air,
             look(1.15f * w * w * w, 22.0f, static_cast<float>(strand)));
  }
}

}  // namespace

void punchSweep(SpellFx& fx, const PunchPose& p, bool front) {
  if (p.punch.kind == PunchFx::Kind::Uppercut) {
    if (p.sinceContact < 0.0f) {
      if (front) powerGather(fx, p);
      return;
    }
    return risingScoop(fx, p, front);
  }
  const bool dig = p.punch.kind == PunchFx::Kind::Liver;
  if (!dig && p.punch.kind != PunchFx::Kind::Hook) return;
  assert(p.reach > 0.0f && p.arcDegrees > 0.0f);
  constexpr float SWING = 0.13f, LIFE = 0.34f;  // seconds
  constexpr float START_BEFORE_CONTACT = 0.06f;
  constexpr int STEPS = 28;
  // The dig is a short hook under the elbow: lower, tighter, one target.
  const float height = dig ? 34.0f : 50.0f;
  const float reach = p.reach * (dig ? 0.68f : 1.0f);
  const float broad = dig ? 0.75f : 1.0f;
  const float age = p.sinceContact + START_BEFORE_CONTACT;
  if (age <= 0.0f || age >= LIFE) return;
  const float way = PunchFx::hookWay(p.punch.leftHand);
  const float middle =
      Ground::angle(p.dirX, p.dirY) - (dig ? way * 0.45f : 0.0f);
  const float half = p.arcDegrees * (dig ? 0.40f : 0.5f) * PI / 180.0f;
  const float head = easeOut(age / SWING);
  const float tail = 0.7f * easeIn((age - 0.4f * SWING) / LIFE);
  const float erosion = -0.12f + 1.25f * easeIn((age - SWING) / (LIFE - SWING));

  std::vector<Point> points;
  std::vector<float> widths, narrow;
  std::vector<bool> near;
  for (int i = 0; i < STEPS; i++) {
    const float u = static_cast<float>(i) / (STEPS - 1);
    // From the punching hand's own side, across his front.
    const float a = middle + way * lerp(-half, half, lerp(tail, head, u));
    const float r = reach * (0.62f + 0.24f * u);
    points.push_back(
        {p.feetX + std::cos(a) * r,
         p.feetY - height * p.scale + std::sin(a) * r * Ground::SQUASH});
    // No wider than it is long, so it starts as a cut and not a block.
    widths.push_back(2.0f + broad * (p.punch.leftHand ? 17.0f : 11.0f) *
                                std::min(1.0f, (head - tail) * 1.6f) *
                                std::pow(std::sin(0.15f + u * 2.4f), 0.8f));
    narrow.push_back(3.2f);
    // Over the enemies it hits, all the way, or its direction is lost in a
    // pack. Only what passes behind his own body goes behind.
    near.push_back(std::sin(a) >= 0.0f || std::abs(std::cos(a)) > 0.45f);
  }
  if (p.punch.leftHand) {
    stripSide(fx, points, widths, near, front, Kind::Tiger, leadTone(p),
              look(erosion, dig ? 9.0f : 15.0f, 0.4f));
    return;
  }
  stripSide(fx, points, widths, near, front, Kind::Tiger, Palette::Air,
            look(erosion, 0.0f, 0.6f));
  if (p.hot || p.finalRound) {
    stripSide(fx, points, narrow, near, front, Kind::Tiger, Palette::Gold,
              look(erosion, 0.0f, 0.2f));
  }
  for (int strand = 0; strand < 3; strand++) {
    std::vector<Point> loose = points;
    for (int i = 0; i < STEPS; i++) {
      const float back = 1.0f - static_cast<float>(i) / (STEPS - 1);
      loose[i].y += (strand - 1) * 9.0f * (0.3f + back) +
                    std::sin(back * 9.0f + strand * 2.1f) * 6.0f * back;
    }
    stripSide(fx, loose, narrow, near, front, Kind::Wrap, Palette::Air,
              look(std::max(0.0f, erosion), 24.0f, strand * 1.3f));
  }
}

namespace {

// The Liver Shot, in two beats: a dull thud; then everything stops while the
// Worn Down marks over his head load into Wade's fist one by one; then he
// drives them in, and they leave through the back.
void liverImpact(SpellFx& fx, const PunchPose& p, float x, float y, float size,
                 float seed) {
  namespace W = Config::Wade;
  const Palette tone = p.hot || p.finalRound ? Palette::Gold : Palette::Bruise;
  const float aim = Ground::angle(p.dirX, p.dirY);
  const float ax = std::cos(aim), ay = std::sin(aim) * Ground::SQUASH;
  const float real = p.sinceContact + p.held;
  const float thud = real / 0.2f;
  if (thud < 1.0f) {
    fx.quad(x, y, 13.0f + 15.0f * easeOut(thud), 30.0f + 28.0f * easeOut(thud),
            aim, Kind::Ring, Palette::Bruise,
            look(easeIn(thud), lerp(0.42f, 0.12f, thud), seed * 0.1f));
  }
  if (p.holding) {
    const PunchFx::Fist& fist = p.cells[p.punch.contact].left;
    const float fistX = p.feetX + fist.x * p.scale + ax * 6.0f;
    const float fistY = p.feetY + fist.y * p.scale + ay * 6.0f;
    constexpr float FIRST = 0.05f, FLIGHT = 0.13f;
    const float every = W::LIVER_LOAD_MARK_MS / 1000.0f;
    float loaded = 0.0f;
    for (int i = 0; i < p.marks; i++) {
      const float u = clamp01((real - FIRST - i * every) / FLIGHT);
      if (u >= 1.0f) {
        loaded += 1.0f;
        continue;
      }
      // They hang where the marks were, over his head, until it is their turn.
      const float fromX = x + (i - (p.marks - 1) * 0.5f) * 17.0f;
      const float fromY = y - 66.0f;
      const float in = easeIn(u);
      const float bow = std::sin(in * PI) * (i % 2 == 0 ? 20.0f : -20.0f);
      Look mark = look(0.0f, 0.45f + 0.25f * u);
      fx.quad(lerp(fromX, fistX, in) + bow, lerp(fromY, fistY, in),
              8.0f + 17.0f * std::sin(u * PI), 8.0f,
              u > 0.0f ? std::atan2(fistY - fromY, fistX - fromX) : 0.0f,
              Kind::Spark, Palette::Bruise, mark);
    }
    if (p.marks > 0) {
      const float full = loaded / W::WORN_MAX;
      Look glow = look(0.0f, 0.0f, 0.0f, 0.25f + 0.40f * full);
      glow.additive = 1.0f;
      fx.quad(fistX, fistY, 20.0f + 28.0f * full, 20.0f + 28.0f * full, 0.0f,
              Kind::Glow, tone, glow);
      // The knot in his fist grows with every mark, with a kick as each lands.
      const float since = real - FIRST - FLIGHT - (loaded - 1.0f) * every;
      const float kick = loaded > 0.0f ? clamp01(1.0f - since / 0.07f) : 0.0f;
      const float knot = 9.0f + 17.0f * full + 9.0f * kick;
      fx.quad(fistX, fistY, knot, knot, real * 9.0f, Kind::Star, tone,
              look(0.0f, 6.0f));
      if (loaded >= p.marks) {
        rushIn(fx, fistX, fistY, 0.62f, p.held, tone);
      }
    }
    return;
  }
  const float age = p.sinceContact;
  const float power = static_cast<float>(p.marks) / W::WORN_MAX;
  const float u = age / 0.37f;
  const float strength = 0.45f + 0.65f * power;
  if (u < 1.0f) {
    const float out = easeOut(u * 2.4f);
    const float erosion = easeIn(u) * 1.3f - 0.15f;
    for (int j = -1; j <= 1; j++) {
      // The middle one is as long as the cone it hits in.
      const float reach =
          p.marks > 0 ? W::LIVER_CONE_REACH + W::LIVER_CONE_MARK * p.marks
                      : 165.0f * strength;
      const float length = reach * (j == 0 ? 1.0f : 0.8f) * size;
      const float bend =
          j * length * std::tan(W::LIVER_CONE_DEGREES * 0.35f * PI / 180.0f);
      std::vector<Point> points;
      std::vector<float> widths;
      for (int i = 0; i < 10; i++) {
        const float v = i / 9.0f, d = 8.0f + length * out * v;
        points.push_back(
            {x + ax * d - ay * bend * v, y + ay * d + (ax * bend) * v * out});
        widths.push_back((4.0f + (j == 0 ? 21.0f : 13.0f) * v) * strength);
      }
      fx.strip(points, widths, Kind::Tiger, tone,
               look(erosion, j == 0 ? 11.0f : 8.0f, j + 1.3f));
    }
    flash(fx, x, y, size * (0.55f + 0.9f * power), easeIn(u), tone,
          std::atan2(ay, ax), seed);
  }
  // The breath leaves him, back over the fist.
  const float breath = age / 0.5f;
  if (breath < 1.0f) {
    std::vector<SpellFx::Puff> puffs;
    for (int i = 0; i < 6; i++) {
      puffs.push_back(
          {x - ax * easeOut(breath) * (14.0f + 26.0f * SpellFx::hash(i)),
           y - 20.0f - 10.0f * breath + (SpellFx::hash(i + 3) - 0.5f) * 18.0f,
           (4.0f + 6.0f * SpellFx::hash(i + 1)) * (0.6f + breath),
           lerp(0.1f, 1.12f, breath), static_cast<float>(i)});
    }
    fx.puffs(puffs, Palette::Smoke, 0.8f);
  }
}

// The Power Shot: the loudest thing in his rotation. A few long clean rays,
// not many short ones: the shape has to read in one frame, because the hit
// stops on it.
void powerImpact(SpellFx& fx, const PunchPose& p, float x, float y, float size,
                 float seed) {
  const float high = y - 22.0f;  // the chin, not the chest
  const float age = p.holding ? 0.0f : p.sinceContact;
  const float big = size * (p.finalRound ? 1.2f : 1.0f);
  const float u = age / 0.22f;
  if (u < 1.0f) {
    Look glow = look(0.0f, 0.0f, 0.0f, 0.22f * (1.0f - u));
    glow.additive = 1.0f;
    fx.quad(x, high, 110.0f * big, 110.0f * big, 0.0f, Kind::Glow,
            Palette::Amber, glow);
    // It pops open as it lands, then stands still with him.
    const float pop = 0.6f + 0.4f * overshoot((p.sinceContact + p.held) / 0.1f);
    fx.burst(x, high, 8, Palette::Amber, 150.0f * big * pop, 16.0f, 0.065f, INK,
             easeIn(u), 2.0f, -1.25f, 1.6f);
    fx.burst(x, high, 13, Palette::Amber, 118.0f * big * pop, 16.0f, 0.085f,
             MID, easeIn(u), 6.0f);
    fx.burst(x, high, 13, Palette::Amber, 92.0f * big * pop, 16.0f, 0.05f, HOT,
             easeIn(u), 6.0f);
    fx.quad(x, high, 62.0f * big * pop, 56.0f * big * pop, 0.0f, Kind::Star,
            Palette::Amber, look(easeIn(u), 9.0f, 0.25f));
  }
  if (p.holding) return;
  fx.sparks(age, 34, x, high, Palette::Air, -1.3f, 1.7f, 640.0f, 0.75f, 720.0f,
            seed);
  rocks(fx, age, 6, x, y + 34.0f, 52.0f, 330.0f, 0.8f, seed);
}

}  // namespace

void punchImpact(SpellFx& fx, const PunchPose& p, float x, float y, float size,
                 float seed) {
  const float age = p.sinceContact;
  if (age < 0.0f) return;
  // A payoff is bigger and gold, whichever punch it is.
  if (p.hot) size *= 1.3f;
  const Palette tone = p.hot || p.finalRound ? Palette::Gold : Palette::Amber;
  const float aim = std::atan2(p.dirY, p.dirX);
  switch (p.punch.kind) {
    case PunchFx::Kind::Jab: {
      const float u = age / 0.12f;
      if (u < 1.0f) {
        fx.burst(x, y, 5, Palette::Air, 34.0f * p.size, 6.0f, 0.09f, HOT,
                 easeIn(u), seed, aim, 2.6f);
        if (p.hot) flash(fx, x, y, 0.7f * size, easeIn(u), tone, aim, seed);
      }
      break;
    }
    case PunchFx::Kind::Cross: {
      const float u = age / 0.18f;
      if (u < 1.0f) {
        // The ink leaves the far side of the head, along the punch.
        fx.burst(x, y, 6, tone, 92.0f * size, 12.0f * size, 0.07f, INK,
                 easeIn(u), seed + 9, aim, 1.5f);
        fx.burst(x, y, 8, tone, 56.0f * size, 9.0f * size, 0.09f, HOT,
                 easeIn(u), seed);
        fx.quad(x, y, 34.0f * size, 30.0f * size, 0.0f, Kind::Star, tone,
                look(easeIn(u), 7.0f, seed * 0.1f));
      }
      fx.sparks(age, 12, x, y, Palette::Air, aim, 1.3f, 420.0f, 0.4f, 900.0f,
                seed);
      break;
    }
    case PunchFx::Kind::Hook: {
      const float u = age / 0.18f;
      // Everyone it hits is knocked the way the hook travels.
      const float across = aim + PunchFx::hookWay(p.punch.leftHand) * 0.9f;
      if (u < 1.0f) {
        fx.burst(x, y, 6, tone, 70.0f * size, 11.0f * size, 0.08f, INK,
                 easeIn(u), seed + 3, across, 1.6f);
        fx.burst(x, y, 8, tone, 44.0f * size, 9.0f * size, 0.09f, HOT,
                 easeIn(u), seed);
        fx.quad(x, y, 30.0f * size, 27.0f * size, 0.0f, Kind::Star, tone,
                look(easeIn(u), 8.0f, seed * 0.1f));
      }
      fx.sparks(age, 10, x, y, Palette::Air, across, 1.5f, 460.0f, 0.45f,
                1000.0f, seed);
      break;
    }
    case PunchFx::Kind::BodyJab:
    case PunchFx::Kind::BodyCross: {
      // A dull thud: it folds round the fist instead of flying off.
      const bool heavy = p.punch.kind == PunchFx::Kind::BodyCross;
      const float u = age / (heavy ? 0.24f : 0.16f);
      const float big = size * (heavy ? 1.0f : 0.7f);
      const Palette bruise = p.hot ? Palette::Gold : Palette::Bruise;
      if (u < 1.0f) {
        fx.quad(x, y, (12.0f + 16.0f * easeOut(u)) * big,
                (26.0f + 26.0f * easeOut(u)) * big, aim, Kind::Ring, bruise,
                look(easeIn(u) * 1.1f, lerp(0.40f, 0.12f, u), seed * 0.1f));
        fx.burst(x, y, heavy ? 7 : 5, bruise, 46.0f * big, 9.0f * big, 0.13f,
                 INK, easeIn(u), seed + 3, aim + PI, 2.6f);
        if (heavy) {
          fx.burst(x, y, 6, bruise, 40.0f * big, 8.0f, 0.10f, HOT, easeIn(u),
                   seed);
        }
      }
      break;
    }
    case PunchFx::Kind::Liver:
      liverImpact(fx, p, x, y, size, seed);
      break;
    case PunchFx::Kind::Uppercut:
      powerImpact(fx, p, x, y, size, seed);
      break;
  }
}

BlowLight punchLight(uint8_t form, float age, bool holding) {
  namespace F = Arena::WadeForm;
  const auto amber = [&](float radius, float strength, float life) {
    return BlowLight{radius, 1.0f, 0.52f, 0.14f,
                     strength * clamp01(1.0f - age / life)};
  };
  const auto bruise = [&](float radius, float strength, float life) {
    return BlowLight{radius, 1.0f, 0.24f, 0.72f,
                     strength * clamp01(1.0f - age / life)};
  };
  switch (form) {
    case F::Uppercut:
      return amber(270.0f, 6.0f, 0.42f);
    case F::LeadHook:
    case F::RearHook:
      return amber(190.0f, 3.0f, 0.27f);
    case F::LiverShot:
      // Nearly dark while it loads, so the marks are the light.
      return holding ? bruise(90.0f, 0.8f, 1.0f) : bruise(180.0f, 4.5f, 0.37f);
    case F::BodyJab:
    case F::BodyCross:
      return bruise(100.0f, 2.0f, 0.2f);
    default:
      return amber(100.0f, 2.0f, 0.17f);
  }
}

void punchFloor(SpellFx& fx, const PunchPose& p) {
  const float age = p.sinceContact;
  if (age < 0.0f) return;
  const float x = p.feetX, y = p.feetY;
  // The feet of whoever he hit: an arm's length ahead.
  const float hitX = x + p.dirX * ARM, hitY = y + p.dirY * ARM * Ground::SQUASH;
  switch (p.punch.kind) {
    case PunchFx::Kind::Hook:
      dust(fx, age / 0.45f, 5, x, y + 2.0f, 34.0f, 6.0f, 4.0f);
      break;
    case PunchFx::Kind::Liver:
      if (!p.holding && age < 0.6f) {
        floorRing(fx, hitX, hitY, 24.0f, 74.0f + 14.0f * p.marks, age / 0.4f,
                  0.26f, p.finalRound ? Palette::Gold : Palette::Bruise);
      }
      break;
    case PunchFx::Kind::Uppercut: {
      // The floor he pushed off, and the ring it throws out.
      const float cool = clamp01(1.0f - age / 0.8f);
      fx.ground(x + p.dirX * 14.0f, y + 2.0f, 56.0f, Kind::Crack,
                Palette::Amber,
                look(0.1f + easeIn((age - 0.7f) / 0.8f), cool, 3.0f));
      floorRing(fx, x, y, 32.0f, p.finalRound ? 210.0f : 175.0f, age / 0.48f,
                0.30f, Palette::Amber);
      break;
    }
    default:
      break;
  }
}

void guardRelease(SpellFx& fx, float x, float y, float dirX, float dirY,
                  float reach, float arcDegrees, float age) {
  const float u = age / 0.32f;
  if (u < 0.0f || u >= 1.0f) return;
  const float middle = Ground::angle(dirX, dirY);
  const float half = arcDegrees * 0.5f * PI / 180.0f;
  const float chest = y - 38.0f;
  const float out = easeOut(u * 2.2f);
  // A wall of air: a bowed front driving forward, with strokes behind it.
  constexpr int STEPS = 16;
  for (int wall = 0; wall < 2; wall++) {
    std::vector<Point> points;
    std::vector<float> widths;
    for (int i = 0; i < STEPS; i++) {
      const float v = static_cast<float>(i) / (STEPS - 1);
      const float a = middle + lerp(-half, half, v) * 1.15f;
      const float r = lerp(24.0f, reach * (1.0f - 0.24f * wall), out);
      points.push_back(
          {x + std::cos(a) * r, chest + std::sin(a) * r * Ground::SQUASH});
      widths.push_back((wall == 0 ? 17.0f : 9.0f) * std::sin(0.2f + v * 2.74f));
    }
    fx.strip(points, widths, Kind::Tiger, Palette::Air,
             look(easeIn(u) * 1.2f - 0.1f, 0.0f, wall + 0.4f));
  }
  for (int i = 0; i < 7; i++) {
    const float a = middle + half * ((i + 0.5f) / 7.0f * 2.0f - 1.0f);
    const float c = std::cos(a), sn = std::sin(a) * Ground::SQUASH;
    const float from = 18.0f + 30.0f * out, length = reach * 0.42f * out;
    const float rise = (SpellFx::hash(i + 2.0f) - 0.5f) * 34.0f;
    fx.quad(x + c * (from + length), chest + rise + sn * (from + length),
            length, 5.0f, std::atan2(sn, c), Kind::Brush,
            i % 3 == 1 ? Palette::Gold : Palette::Air,
            look(easeIn(u), i % 3 == 0 ? INK : HOT, i * 0.7f));
  }
}

void wadeMomentFloor(SpellFx& fx, Arena::WadeMoment moment, float x, float y,
                     float age) {
  using M = Arena::WadeMoment;
  switch (moment) {
    case M::Called:
      floorRing(fx, x, y, 26.0f, 92.0f, age / 0.4f, 0.24f, Palette::Gold);
      break;
    case M::Slip:
      dust(fx, age / 0.4f, 5, x, y + 2.0f, 30.0f, 5.5f, 31.0f);
      break;
    case M::Slipped: {
      // Ink spreads under him for the stop, then a gold ring says "now".
      constexpr float HOLD = Config::Wade::SLIP_HOLD_MS / 1000.0f;
      fx.ground(x, y, 72.0f * easeOut(age / 0.08f), Kind::Crack, Palette::Gold,
                look(0.05f + easeIn(clamp01((age - HOLD) / 0.3f)),
                     clamp01(1.0f - age / (HOLD + 0.2f)), 7.0f));
      floorRing(fx, x, y, 34.0f, 120.0f, (age - HOLD) / 0.35f, 0.24f,
                Palette::Gold);
      break;
    }
    case M::Sit:
      dust(fx, age / 1.0f, 5, x, y + 2.0f, 34.0f, 5.0f, 41.0f);
      break;
    case M::Bell:
      soundWaves(fx, x, y, 210.0f, age, true);
      break;
    case M::FinalRound:
      fx.ground(x, y, 96.0f * easeOut(age / 0.08f), Kind::Crack, Palette::Gold,
                look(0.05f + easeIn((age - 0.5f) / 0.5f),
                     clamp01(1.0f - age / 0.9f), 5.0f));
      floorRing(fx, x, y, 40.0f, 210.0f, age / 0.5f, 0.32f, Palette::Gold);
      floorRing(fx, x, y, 30.0f, 150.0f, (age - 0.12f) / 0.5f, 0.24f,
                Palette::Amber);
      dust(fx, age / 0.9f, 12, x, y + 3.0f, 92.0f, 10.0f, 51.0f);
      break;
    case M::Down:
      // He goes down half a second after the blow that did it.
      floorRing(fx, x, y, 30.0f, 110.0f, (age - 0.45f) / 0.5f, 0.22f,
                Palette::Smoke);
      dust(fx, (age - 0.45f) / 0.55f, 11, x, y + 2.0f, 72.0f, 9.0f, 61.0f);
      break;
    case M::Rise:
      floorRing(fx, x, y, 30.0f, 140.0f, age / 0.5f, 0.28f, Palette::Gold);
      dust(fx, age / 0.8f, 8, x, y + 2.0f, 60.0f, 8.0f, 71.0f);
      break;
    default:
      break;
  }
}

void wadeMomentAir(SpellFx& fx, Arena::WadeMoment moment, float x, float y,
                   float age) {
  using M = Arena::WadeMoment;
  const float chest = y - 42.0f, head = y - 74.0f;
  switch (moment) {
    case M::Slipped: {
      // Everything stops: the blow cuts through where he was, and the opening
      // lights up. When it lets go, the light bursts out.
      constexpr float HOLD = Config::Wade::SLIP_HOLD_MS / 1000.0f;
      const float after = (age - HOLD) / 0.3f;
      if (after < 1.0f) {
        const float erosion = easeIn(clamp01(after));
        const float open = easeOut(age / 0.07f);
        // Around him, never over him: he is the picture.
        fx.burst(x, chest, 11, Palette::Air, 92.0f * open, 46.0f, 0.10f, INK,
                 erosion, 8.0f);
        fx.burst(x, chest, 8, Palette::Gold, 66.0f * open, 50.0f, 0.07f, HOT,
                 erosion, 3.0f);
      }
      // The miss: one long white cut, there at once, gone before the release.
      const float cut = age / (HOLD * 0.8f);
      if (cut < 1.0f) {
        const float length = 120.0f * easeOut(age / 0.05f);
        fx.quad(x - 6.0f, head - 2.0f, length, 11.0f, -0.32f, Kind::Brush,
                Palette::Air, look(easeIn(cut) * 1.1f, CORE, 5.0f));
      }
      // The glint grows through the stop and goes off with it.
      glint(fx, x, head - 14.0f, 84.0f, age / (HOLD + 0.12f), Palette::Gold);
      if (age > HOLD) {
        fx.sparks(age - HOLD, 18, x, chest, Palette::Gold, -PI * 0.5f, 2.6f,
                  460.0f, 0.5f, 700.0f, 4.0f);
      }
      break;
    }
    case M::Called: {
      const float u = age / 0.3f;
      if (u < 1.0f) {
        fx.burst(x, y - 20.0f, 8, Palette::Gold, 74.0f * easeOut(u * 2.0f),
                 26.0f + 40.0f * easeOut(u), 0.06f, HOT, easeIn(u), 2.0f,
                 -PI * 0.5f, 1.9f);
      }
      break;
    }
    case M::PowerReady:
      glint(fx, x + 14.0f, chest - 8.0f, 30.0f, age / 0.45f, Palette::Gold);
      break;
    case M::LiverReady:
      glint(fx, x - 14.0f, chest + 8.0f, 30.0f, age / 0.45f, Palette::Bruise);
      break;
    case M::PickCall:
      glint(fx, x, head, 32.0f, age / 0.4f, Palette::Gold);
      break;
    case M::Bell:
      soundWaves(fx, x, head - 26.0f, 128.0f, age, false);
      break;
    case M::FinalRound: {
      const float u = age / 0.42f;
      if (u < 1.0f) {
        Look glow = look(0.0f, 0.0f, 0.0f, 0.6f * (1.0f - u));
        glow.additive = 1.0f;
        fx.quad(x, chest, 170.0f, 170.0f, 0.0f, Kind::Glow, Palette::Gold,
                glow);
        // Around him, never over him: he is the picture.
        fx.burst(x, chest, 12, Palette::Gold, 190.0f * easeOut(u * 2.2f), 44.0f,
                 0.07f, INK, easeIn(u), 3.0f);
        fx.burst(x, chest, 16, Palette::Gold, 150.0f * easeOut(u * 2.6f), 40.0f,
                 0.07f, HOT, easeIn(u), 7.0f);
      }
      fx.sparks(age, 30, x, chest, Palette::Gold, -PI * 0.5f, 2.6f, 620.0f,
                0.9f, 700.0f, 5.0f);
      rocks(fx, age, 12, x, y, 90.0f, 420.0f, 0.9f, 9.0f);
      break;
    }
    case M::Down: {
      const float u = age / 0.3f;
      if (u < 1.0f) {
        fx.burst(x, head, 10, Palette::Air, 86.0f, 14.0f, 0.10f, INK, easeIn(u),
                 6.0f);
      }
      fx.sparks(age, 16, x, head, Palette::Air, -PI * 0.5f, 2.4f, 420.0f, 0.6f,
                800.0f, 3.0f);
      break;
    }
    case M::Rise: {
      const float u = age / 0.45f;
      if (u < 1.0f) {
        fx.burst(x, y - 6.0f, 13, Palette::Gold, 150.0f * easeOut(u * 2.0f),
                 26.0f, 0.06f, HOT, easeIn(u), 4.0f, -PI * 0.5f, 2.4f);
      }
      fx.sparks(age, 22, x, chest, Palette::Gold, -PI * 0.5f, 2.0f, 520.0f,
                0.8f, 600.0f, 8.0f);
      break;
    }
    default:
      break;
  }
}

void guardHeld(SpellFx& fx, const WadeBody& b, float on, float sinceHit,
               bool front) {
  if (front != (b.dirY >= -0.05f)) return;
  // A shell of air in front of him: it shows which side is covered.
  const float middle = Ground::angle(b.dirX, b.dirY);
  const float open = overshoot(on / 0.18f);
  const float hit = clamp01(1.0f - sinceHit / 0.22f);
  constexpr int STEPS = 14;
  for (int band = 0; band < 3; band++) {
    std::vector<Point> points;
    std::vector<float> widths;
    const float wide = (1.02f - 0.16f * std::abs(band - 1)) * open;
    const float r = (40.0f + 9.0f * hit) * open;
    for (int i = 0; i < STEPS; i++) {
      const float v = static_cast<float>(i) / (STEPS - 1);
      const float a = middle + lerp(-wide, wide, v);
      points.push_back(
          {b.x + std::cos(a) * r,
           b.y - 20.0f - 20.0f * band + std::sin(a) * r * Ground::SQUASH});
      widths.push_back((3.2f + 3.6f * hit) * std::sin(0.25f + v * 2.64f));
    }
    fx.strip(points, widths, Kind::Tiger,
             hit > 0.0f ? Palette::Gold : Palette::Air,
             look(0.02f - 0.2f * hit, 0.0f, band * 0.37f));
  }
  if (hit > 0.0f) {
    const float c = std::cos(middle), s = std::sin(middle) * Ground::SQUASH;
    fx.burst(b.x + c * 46.0f, b.y - 42.0f + s * 46.0f, 7, Palette::Air, 40.0f,
             6.0f, 0.10f, HOT, easeIn(1.0f - hit), 12.0f, std::atan2(s, c),
             2.4f);
  }
}

void counterReady(SpellFx& fx, const WadeBody& b) {
  // Both fists glint until he throws one: the next punch is the counter.
  const float u = std::fmod(b.now, 0.5f) / 0.5f;
  glint(fx, b.rearX, b.rearY, 20.0f, 0.2f + 0.6f * u, Palette::Gold);
  glint(fx, b.leadX, b.leadY, 15.0f, 0.2f + 0.6f * std::fmod(u + 0.5f, 1.0f),
        Palette::Gold);
}

void finalRound(SpellFx& fx, const WadeBody& b, bool front) {
  // Heat, not magic: sweat steaming off him in the lights.
  if (!front) {
    Look glow = look(0.0f, 0.0f, 0.0f, 0.26f);
    glow.additive = 1.0f;
    fx.quad(b.x, b.y - 40.0f, 62.0f, 70.0f, 0.0f, Kind::Glow, Palette::Gold,
            glow);
    fx.ground(b.x, b.y, 40.0f, Kind::Ring, Palette::Gold,
              look(0.45f + 0.08f * std::sin(b.now * 9.0f), 0.22f, 1.0f));
    for (int i = 0; i < 7; i++) {
      const float u = std::fmod(b.now * 1.5f + SpellFx::hash(i), 1.0f);
      const float lane = (i / 6.0f - 0.5f) * 46.0f;
      const float half = 13.0f + 11.0f * SpellFx::hash(i + 5);
      fx.quad(b.x + lane * (1.0f - 0.3f * u), b.y - 34.0f - 58.0f * u, half,
              6.5f, -PI * 0.5f, Kind::Brush, Palette::Gold,
              look(0.15f + 0.85f * u, i % 3 == 0 ? 1.0f : HOT, i * 0.9f));
    }
    return;
  }
  for (int i = 0; i < 6; i++) {
    const float u = std::fmod(b.now * 0.9f + SpellFx::hash(i + 9), 1.0f);
    const float lane = (SpellFx::hash(i + 20) - 0.5f) * 56.0f;
    Look o = look(0.0f, 0.75f * (1.0f - u) + 0.1f);
    o.additive = 0.6f;
    fx.quad(b.x + lane + std::sin(b.now * 4.0f + i) * 3.0f,
            b.y - 18.0f - 76.0f * u, 4.5f * (1.0f - u) + 1.0f, 1.8f, -PI * 0.5f,
            Kind::Spark, Palette::Gold, o);
  }
}

void spent(SpellFx& fx, const WadeBody& b) {
  // Sweat dripping off him: he has nothing left until the corner.
  for (int i = 0; i < 4; i++) {
    const float u = std::fmod(b.now * 0.8f + i * 0.27f, 1.0f);
    const float lane = (SpellFx::hash(i + 2) - 0.5f) * 24.0f;
    fx.quad(b.x + lane, b.y - 66.0f + 62.0f * u * u, 3.6f, 1.5f, PI * 0.5f,
            Kind::Spark, Palette::Air, look(0.0f, 0.35f, 0.0f, 1.0f - u * u));
  }
}

void onTheStool(SpellFx& fx, const WadeBody& b, float on) {
  // The quiet minute between rounds: one slow breath in and out, a soft light
  // that rises and falls with it, a little steam. Nothing sharp or fast.
  constexpr float BREATH = 2.6f;
  const float phase = std::fmod(on, BREATH) / BREATH;
  const float swell = 0.5f - 0.5f * std::cos(phase * 2.0f * PI);
  const float settle = clamp01(on / 0.8f);
  Look glow = look(0.0f, 0.0f, 0.0f, (0.10f + 0.16f * swell) * settle);
  glow.additive = 1.0f;
  const float r = 48.0f + 12.0f * swell;
  fx.quad(b.x, b.y - 34.0f, r, r, 0.0f, Kind::Glow, Palette::Amber, glow);
  std::vector<SpellFx::Puff> puffs;
  for (int i = 0; i < 2; i++) {
    const float u = std::fmod(b.now * 0.26f + i * 0.5f, 1.0f);
    puffs.push_back({b.x + (i == 0 ? -9.0f : 8.0f) + std::sin(u * 4.0f) * 5.0f,
                     b.y - 58.0f - 34.0f * u, 3.0f + 5.0f * u,
                     lerp(0.35f, 1.12f, u), i + 0.5f});
  }
  fx.puffs(puffs, Palette::Smoke, 0.45f * settle);
}

void freshLegs(SpellFx& fx, const WadeBody& b, float vx, float vy) {
  const float speed = std::hypot(vx, vy);
  if (speed < 12.0f) return;
  const float bx = -vx / speed, by = -vy / speed * Ground::SQUASH;
  for (int i = 0; i < 5; i++) {
    const float u = std::fmod(b.now * 3.2f + SpellFx::hash(i), 1.0f);
    const float half = 13.0f + 9.0f * SpellFx::hash(i + 7);
    const float back = 12.0f + 30.0f * u + half;
    fx.quad(b.x + bx * back - by * (i - 2) * 9.0f,
            b.y - 6.0f - 13.0f * i + by * back, half, 3.6f,
            std::atan2(-by, -bx), Kind::Brush,
            i % 2 == 0 ? Palette::Gold : Palette::Air,
            look(0.2f + 0.8f * u, HOT, i * 1.1f));
  }
}

void clinch(SpellFx& fx, const WadeBody& b) {
  const float u = std::fmod(b.now, 0.6f) / 0.6f;
  fx.ground(b.x, b.y, lerp(62.0f, 34.0f, easeOut(u)), Kind::Ring, Palette::Air,
            look(0.25f + 0.7f * u, 0.16f, 3.0f));
}

// ---------------------------------------------------------------------------
// Valthor's Hand Below: a hole in the world the shape of a hand. Hard edges
// and stars, never ooze (docs/design/valthor-kit.md).
// ---------------------------------------------------------------------------

namespace {

constexpr float HAND_SMALLEST = 42.0f, HAND_GROWTH = 78.0f;
// Its wrist stays in the rift: how far above the floor the middle of the hand
// is when it is all the way up, in half heights.
constexpr float HAND_UP = 0.92f;

float handSize(float grown) { return HAND_SMALLEST + HAND_GROWTH * grown; }

void standingHand(SpellFx& fx, float x, float y, float size, float up,
                  float curl, float erosion) {
  if (up <= 0.02f) return;
  Look glow = look(0.0f, 0.0f, 0.0f, 0.35f * clamp01(up));
  glow.additive = 1.0f;
  const float middle = y + size * (1.0f - (1.0f + HAND_UP) * up);
  fx.quad(x, middle, size * 1.2f, size * 1.2f, 0.0f, Kind::Glow, Palette::Abyss,
          glow);
  fx.standing(x, middle, size, size * 1.08f, y + size * 0.1f, Kind::Hand,
              Palette::Abyss, look(erosion, curl));
}

}  // namespace

void handAtRest(SpellFx& fx, float x, float y, float grown, float age,
                float sinceBlow) {
  assert(grown >= 0.0f && grown <= 1.0f);
  const float size = handSize(grown);
  const float open = easeOut(age / 0.4f);
  fx.ground(x, y, size * 1.15f * open, Kind::Crack, Palette::Abyss,
            look(0.1f, 0.8f, 5.0f));
  fx.ground(x, y, size * 0.85f * open, Kind::Hole, Palette::Abyss,
            look(0.0f, 0.0f, 2.0f));
  // Gone under to strike, then back up through its own rift.
  float up = overshoot((age - 0.15f) / 0.4f);
  if (age < 0.15f) up = 0.0f;
  if (sinceBlow < 0.08f) {
    up *= 1.0f - easeIn(sinceBlow / 0.08f);
  } else if (sinceBlow < 0.8f) {
    up *= overshoot((sinceBlow - 0.45f) / 0.35f) * (sinceBlow > 0.45f);
  }
  // It clenches as the next blow comes due (one every 1.2 s).
  const float curl =
      sinceBlow < 0.08f ? 1.0f
                        : 0.08f + 0.92f * easeOut((sinceBlow - 0.98f) / 0.18f) *
                                      (sinceBlow < 1.6f);
  standingHand(fx, x + std::sin(age * 1.7f) * size * 0.03f, y, size, up, curl,
               0.0f);
}

void handStrike(SpellFx& fx, float x, float y, float grown, float sinceBlow) {
  if (sinceBlow < 0.0f || sinceBlow >= HAND_STRIKE_SECONDS) return;
  const float size = handSize(grown);
  const float t = sinceBlow;
  const float closing = easeIn((t - 0.42f) / 0.25f);
  fx.ground(
      x, y, size * 1.5f, Kind::Crack, Palette::Abyss,
      look(0.05f + easeIn((t - 0.4f) / 0.5f), clamp01(1.1f - t / 0.8f), 3.0f));
  if (closing < 1.0f) {
    fx.ground(x, y, size * 0.8f * easeOut(t / 0.06f) * (1.0f - closing),
              Kind::Hole, Palette::Abyss, look(0.0f, 0.0f, 7.0f));
  }
  const float ring = t / 0.42f;
  if (ring < 1.0f) {
    fx.ground(x, y, size * (0.5f + 1.5f * easeOut(ring)), Kind::Ring,
              Palette::Abyss, look(easeIn(ring), lerp(0.30f, 0.05f, ring)));
  }
  const float up = easeOut(t / 0.07f) * (1.0f - easeIn((t - 0.3f) / 0.2f));
  standingHand(fx, x, y, size, up, 1.0f, 0.0f);
  const float flash = t / 0.2f;
  if (flash < 1.0f) {
    fx.burst(x, y - size * 0.3f, 9, Palette::Abyss, size * 1.25f, size * 0.35f,
             0.07f, INK, easeIn(flash), 4.0f, -PI * 0.5f, 3.0f);
    fx.burst(x, y - size * 0.3f, 8, Palette::Abyss, size * 0.9f, size * 0.3f,
             0.06f, CORE, easeIn(flash), 1.0f, -PI * 0.5f, 3.4f);
  }
  rocks(fx, t, 6 + static_cast<int>(12 * grown), x, y, size * 0.9f,
        260.0f + 260.0f * grown, 0.7f + 0.6f * grown, 11.0f);
  dust(fx, (t - 0.03f) / 0.8f, 7 + static_cast<int>(7 * grown), x, y + 3.0f,
       size * 0.9f, 7.0f + 6.0f * grown, 21.0f);
}

}  // namespace HeroFx
