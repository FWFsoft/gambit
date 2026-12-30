#include "HeroFx.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "Ground.h"
#include "config/MinaConfig.h"
#include "config/VolgoreConfig.h"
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
  if (p.punch.leftHand && p.punch.kind != PunchFx::Kind::Hook) {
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
  // The gather fills the uppercut's wind-up, which The Final Round plays at
  // twice the speed.
  const float windupMs =
      Config::Wade::POWER_WINDUP_MS /
      (p.finalRound ? Config::Wade::FINAL_ROUND_SPEED : 1.0f);
  const float u = clamp01(1.0f + p.sinceContact * 1000.0f / windupMs);
  // A small tiger streak follows his fist along its path, starting tiny
  // behind him and growing as the fist comes through, into the column it
  // throws (Noah: a small motion, the effect sells the power).
  const float at = p.elapsed * p.fps;
  constexpr int STEPS = 12;
  const float behind = 1.5f + 5.0f * u;  // frames of path it trails
  std::vector<Point> points;
  std::vector<float> widths;
  std::vector<bool> near;
  for (int i = 0; i < STEPS; i++) {
    const float v = static_cast<float>(i) / (STEPS - 1);
    const float fr = std::max(0.0f, at - behind * (1.0f - v));
    const int f0 = std::min(p.frames - 1, static_cast<int>(fr));
    const int f1 = std::min(p.frames - 1, f0 + 1);
    const PunchFx::Fist& a =
        p.punch.leftHand ? p.cells[f0].left : p.cells[f0].right;
    const PunchFx::Fist& b =
        p.punch.leftHand ? p.cells[f1].left : p.cells[f1].right;
    const float k = fr - f0;
    points.push_back({p.feetX + lerp(a.x, b.x, k) * p.scale,
                      p.feetY + lerp(a.y, b.y, k) * p.scale});
    widths.push_back((1.5f + (4.0f + 14.0f * easeIn(u)) * std::pow(v, 1.3f)) *
                     p.size);
    near.push_back(true);
  }
  Palette tone = p.hot || p.finalRound ? Palette::Gold : Palette::Amber;
  stripSide(fx, points, widths, near, true, Kind::Tiger, tone,
            look(-0.1f, 6.0f + 6.0f * u, 0.3f));
  // A small hot point in the fist that powers it.
  const Point fist = points.back();
  Look glow = look(0.0f, 0.0f, 0.0f, 0.15f + 0.35f * u);
  glow.additive = 1.0f;
  fx.quad(fist.x, fist.y, 10.0f + 18.0f * u, 10.0f + 18.0f * u, 0.0f,
          Kind::Glow, Palette::Gold, glow);
  const float knot = 3.0f + 6.0f * easeOut(u);
  fx.quad(fist.x, fist.y, knot, knot, p.elapsed * 14.0f, Kind::Star,
          Palette::Gold, look(0.0f, 4.0f));
}

// The Power Shot: off the floor behind him, up through the chin. Amber stripes
// climb with the blow; his wraps come loose and braid up after it.
void risingScoop(SpellFx& fx, const PunchPose& p, bool front) {
  constexpr float BEFORE = 0.04f, LIFE = 1.0f, WRAPS = 0.9f;
  constexpr int STEPS = 28;
  const float age = p.sinceContact + BEFORE;
  // Always over him, or facing away it hides behind his back (Noah).
  if (age <= 0.0f || !front) return;
  const float a = Ground::angle(p.dirX, p.dirY);
  const float ax = std::cos(a), ay = std::sin(a) * Ground::SQUASH;
  // It swings out to his rear-hand side as it climbs, so it shows from
  // every angle, not just side on.
  const float sx = -std::sin(a), sy = std::cos(a) * Ground::SQUASH;
  const float way = p.punch.leftHand ? -1.0f : 1.0f;
  // Up from the floor, through the target's chin, and on into the sky.
  auto path = [&](float u) {
    const float ahead = 14.0f + 56.0f * std::sin(std::min(u, 0.7f) * 2.2f);
    const float out = way * 40.0f * std::sin(u * PI);
    return Point{
        p.feetX + (ax * ahead + sx * out) * p.scale,
        p.feetY + (ay * ahead + sy * out - 10.0f - 330.0f * u * u - 8.0f * u) *
                      p.scale};
  };
  const float k = age / LIFE;
  if (k < 1.0f) {
    // The head shoots up fast; the shape then holds and burns from the root.
    const float head = easeOut(k * 4.5f), tail = 0.5f * easeIn(k);
    std::vector<Point> points;
    std::vector<float> widths, core;
    for (int i = 0; i < STEPS; i++) {
      const float u = static_cast<float>(i) / (STEPS - 1);
      points.push_back(path(lerp(tail, head, u)));
      const float w = 5.0f + 50.0f *
                                 std::pow(std::max(0.0f, std::sin(u * 2.75f)), 1.1f) *
                                 std::min(1.0f, (head - tail) * 1.8f);
      widths.push_back(w);
      core.push_back(w * 0.4f);
    }
    const float erosion = easeIn((k - 0.3f) / 0.7f) * 1.3f - 0.2f;
    // Dark behind, the tiger flame, a hot core: one shape, three layers.
    std::vector<float> back = widths;
    for (float& w : back) w *= 1.15f;
    fx.strip(points, back, Kind::Tiger, Palette::Smoke,
             look(erosion - 0.05f, 0.0f, 0.5f));
    fx.strip(points, widths, Kind::Tiger, Palette::Amber,
             look(erosion, 18.0f, 0.15f));
    Look hot = look(erosion + 0.2f, 0.0f, 0.8f);
    hot.additive = 0.6f;
    fx.strip(points, core, Kind::Tiger, Palette::Gold, hot);
    // Flames lick off its head as it climbs.
    std::vector<SpellFx::Puff> licks;
    for (int i = 0; i < 10; i++) {
      const float u = head - 0.04f * i;
      if (u <= tail) break;
      const Point at = path(u);
      const float life = clamp01(k * 1.4f + 0.08f * i);
      licks.push_back({at.x + (SpellFx::hash(i) - 0.5f) * 20.0f,
                       at.y - 12.0f * i * k,
                       (18.0f - i) * (0.7f + 0.6f * SpellFx::hash(i + 3)),
                       lerp(0.0f, 1.15f, life), static_cast<float>(i)});
    }
    fx.puffs(licks, Palette::Amber, 1.0f);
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
  // The tiger is for his power punches (Noah, 2026-12-29): the dig keeps
  // it; both hooks get the silver streak.
  if (dig) {
    stripSide(fx, points, widths, near, front, Kind::Tiger, leadTone(p),
              look(erosion, 9.0f, 0.4f));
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
    // The marks flew in during the wind-up (liverGather): the knot is still
    // in his fist while the hit stops, full.
    if (p.marks <= 0) return;
    const PunchFx::Fist& fist = p.cells[p.punch.contact].left;
    const float fistX = p.feetX + fist.x * p.scale + ax * 6.0f;
    const float fistY = p.feetY + fist.y * p.scale + ay * 6.0f;
    const float full = static_cast<float>(p.marks) / W::WORN_MAX;
    Look glow = look(0.0f, 0.0f, 0.0f, 0.25f + 0.40f * full);
    glow.additive = 1.0f;
    fx.quad(fistX, fistY, 20.0f + 28.0f * full, 20.0f + 28.0f * full, 0.0f,
            Kind::Glow, tone, glow);
    const float knot = 9.0f + 17.0f * full;
    fx.quad(fistX, fistY, knot, knot, real * 9.0f, Kind::Star, tone,
            look(0.0f, 6.0f));
    return;
  }
  const float age = p.sinceContact;
  const float power = static_cast<float>(p.marks) / W::WORN_MAX;
  // Only his target's hit flashes; the rest show their thud.
  if (size < 1.0f) return;
  // The cone is its own effect (liverCone), sent by the server where it hit.
  if (age < 0.25f) {
    flash(fx, x, y, size * (0.8f + 1.0f * power), easeIn(age / 0.25f), tone,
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
  // The follow-through: a striped flame roars up out of the face, and the
  // roar itself rings out (sound is clean rings).
  constexpr float ROAR = 0.8f;
  const float r = age / ROAR;
  if (r < 1.0f) {
    const float out = easeOut(clamp01(r * 3.0f));
    const float erosion = easeIn(clamp01((r - 0.35f) / 0.65f)) * 1.25f - 0.1f;
    const float length = 300.0f * big * out;
    auto plume = [&](float scale, Kind kind, Palette palette, const Look& o) {
      constexpr int STEPS = 14;
      std::vector<Point> spine;
      std::vector<float> body;
      for (int i = 0; i < STEPS; i++) {
        const float v = static_cast<float>(i) / (STEPS - 1);
        // It flares like a mouth opening, then narrows to a flame tip.
        spine.push_back({x + std::sin(v * 3.0f + age * 6.0f) * 8.0f * v,
                         high - length * v});
        body.push_back(std::max(3.0f, (12.0f + 70.0f * std::sin(v * 2.4f)) *
                                          scale * big));
      }
      fx.strip(spine, body, kind, palette, o);
    };
    plume(1.12f, Kind::Cone, Palette::Smoke, look(erosion - 0.05f, 0.85f, 0.3f));
    plume(1.0f, Kind::Cone, Palette::Amber, look(erosion, 11.0f, 1.7f));
    Look hot = look(erosion + 0.25f, 0.9f, 2.4f);
    hot.additive = 0.5f;
    plume(0.38f, Kind::Cone, Palette::Gold, hot);
    for (int i = 0; i < 3; i++) {
      const float w = (age - 0.06f * i) / 0.5f;
      if (w <= 0.0f || w >= 1.0f) continue;
      const float size = (40.0f + 170.0f * easeOut(w)) * big;
      fx.quad(x, high - 40.0f - 60.0f * w, size, size * 0.55f, 0.0f, Kind::Wave,
              Palette::Amber, look(easeIn(w), 0.10f + 0.04f * i));
    }
  }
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

namespace {
// The gather's timing, shared by the drawing and the tracker: from the press,
// each mark leaves in turn (the last pip first) and is in his fist a beat
// before it lands.
struct Gather {
  float since, start, flight, every;
};
Gather gatherOf(const PunchPose& p) {
  constexpr float START = 0.08f, FLIGHT = 0.22f, READY = 0.08f;
  const float span = std::max(0.0f, p.windup - START - FLIGHT - READY);
  const float every =
      p.marks > 1 ? std::min(0.12f, span / (p.marks - 1)) : 0.0f;
  return {p.windup + p.sinceContact, START, FLIGHT, every};
}
}  // namespace

int liverPulled(const PunchPose& p) {
  if (p.punch.kind != PunchFx::Kind::Liver || p.marks <= 0 ||
      p.windup <= 0.0f) {
    return 0;
  }
  if (p.sinceContact >= 0.0f) return p.marks;
  const Gather g = gatherOf(p);
  int n = 0;
  for (int i = 0; i < p.marks; i++) {
    if (g.since >= g.start + i * g.every) n++;
  }
  return n;
}

void liverGather(SpellFx& fx, const PunchPose& p) {
  namespace W = Config::Wade;
  if (p.punch.kind != PunchFx::Kind::Liver || p.marks <= 0 ||
      p.sinceContact >= 0.0f || p.windup <= 0.0f) {
    return;
  }
  const Palette tone = p.hot || p.finalRound ? Palette::Gold : Palette::Bruise;
  // Where his fist is now, as it draws back and comes through.
  const int frame = std::max(
      0, std::min(p.frames - 1, static_cast<int>(p.elapsed * p.fps)));
  const PunchFx::Fist& fist = p.cells[frame].left;
  const float fistX = p.feetX + fist.x * p.scale;
  const float fistY = p.feetY + fist.y * p.scale;
  const Gather g = gatherOf(p);
  float loaded = 0.0f;
  for (int i = 0; i < p.marks; i++) {
    const float u = (g.since - g.start - i * g.every) / g.flight;
    if (u < 0.0f) continue;  // still on its head, drawn by the tracker
    if (u >= 1.0f) {
      loaded += 1.0f;
      continue;
    }
    // Off the tracker, the last pip first.
    const int pip = std::max(0, std::min(p.pips - 1, p.marks - 1 - i));
    const float fromX = p.pips > 0 ? p.pipX[pip] : p.loadX;
    const float fromY = p.pips > 0 ? p.pipY[pip] : p.loadY - 30.0f;
    const float in = easeIn(u);
    const float bow = std::sin(in * PI) * (i % 2 == 0 ? 20.0f : -20.0f);
    fx.quad(lerp(fromX, fistX, in) + bow, lerp(fromY, fistY, in),
            8.0f + 17.0f * std::sin(u * PI), 8.0f,
            std::atan2(fistY - fromY, fistX - fromX), Kind::Spark,
            Palette::Bruise, look(0.0f, 0.45f + 0.25f * u));
  }
  if (loaded <= 0.0f) return;
  const float full = loaded / W::WORN_MAX;
  Look glow = look(0.0f, 0.0f, 0.0f, 0.25f + 0.40f * full);
  glow.additive = 1.0f;
  fx.quad(fistX, fistY, 20.0f + 28.0f * full, 20.0f + 28.0f * full, 0.0f,
          Kind::Glow, tone, glow);
  const float knot = 9.0f + 17.0f * full;
  fx.quad(fistX, fistY, knot, knot, g.since * 9.0f, Kind::Star, tone,
          look(0.0f, 6.0f));
}

void liverCone(SpellFx& fx, float x, float y, float dirX, float dirY,
               float reach, float degrees, float age) {
  constexpr float OUT = 0.12f, LIFE = 0.7f;
  if (age < 0.0f || age >= LIFE) return;
  const float aim = Ground::angle(dirX, dirY);
  const float ax = std::cos(aim), ay = std::sin(aim) * Ground::SQUASH;
  const float half = degrees * 0.5f * PI / 180.0f;
  // Out to its full length, then it holds that size and fades.
  const float out = easeOut(clamp01(age / OUT));
  const float fade = 1.0f - easeIn(clamp01((age - OUT) / (LIFE - OUT)));
  const float side = std::hypot(std::sin(aim), std::cos(aim) * Ground::SQUASH);
  auto wedge = [&](float scale, Palette palette, Look o) {
    constexpr int STEPS = 14;
    std::vector<Point> spine;
    std::vector<float> body;
    for (int i = 0; i < STEPS; i++) {
      const float v = static_cast<float>(i) / (STEPS - 1);
      const float d = reach * out * v;
      spine.push_back({x + ax * d, y + ay * d});
      body.push_back(std::max(2.0f, d * std::tan(half) * side * scale));
    }
    fx.strip(spine, body, Kind::Cone, palette, o);
  };
  wedge(1.0f, Palette::Bruise, look(-0.05f, 9.0f, 1.3f, fade));
  Look core = look(-0.05f, 0.0f, 2.1f, fade * fade);
  core.additive = 0.5f;
  wedge(0.35f, Palette::Gold, core);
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

void liverConeHit(SpellFx& fx, float x, float y, float dirX, float dirY,
                  float out, float age, float seed) {
  // It lands when the cone's front gets there (liverCone's OUT).
  const float t = age - 0.12f * clamp01(out / 400.0f);
  if (t < 0.0f) return;
  const float aim = Ground::angle(dirX, dirY);
  const float way = std::atan2(std::sin(aim) * Ground::SQUASH, std::cos(aim));
  // Flash: a hard star, ink and light thrown the way the cone goes.
  if (t < 0.22f) flash(fx, x, y, 1.05f, easeIn(t / 0.22f), Palette::Bruise, way, seed);
  // Blast: the body blow's fold, big, and sparks that point down the cone.
  const float u = t / 0.28f;
  if (u < 1.0f) {
    fx.quad(x, y, 22.0f + 26.0f * easeOut(u), 40.0f + 40.0f * easeOut(u), way,
            Kind::Ring, Palette::Bruise,
            look(easeIn(u) * 1.1f, lerp(0.45f, 0.12f, u), seed * 0.1f));
  }
  fx.sparks(t, 10, x, y, Palette::Gold, way, 0.9f, 480.0f, 0.4f, 900.0f, seed);
  // Smoke: a puff left behind as it is knocked down the line.
  const float s = t / 0.6f;
  if (s < 1.0f) {
    std::vector<SpellFx::Puff> puffs;
    for (int i = 0; i < 5; i++) {
      const float d = easeOut(s) * (18.0f + 30.0f * SpellFx::hash(i + seed));
      puffs.push_back({x + std::cos(way) * d,
                       y + std::sin(way) * d - 8.0f * s +
                           (SpellFx::hash(i + seed + 3) - 0.5f) * 16.0f,
                       (6.0f + 7.0f * SpellFx::hash(i + seed + 1)) * (0.6f + s),
                       lerp(0.15f, 1.12f, s), i + seed});
    }
    fx.puffs(puffs, Palette::Smoke, 0.8f);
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

// ---------------------------------------------------------------------------
// Mina. Quiet to loud: a head, a Perfect, a mini ball, Penalty, Detonate, the
// Big One. Detonate is a round dome of fire that throws out one fireball per
// Heat it spends. The Big One goes dark, flashes, and stands a cloud up.
// ---------------------------------------------------------------------------

namespace {
namespace MC = Config::Mina;
using MM = Arena::MinaMoment;

// The ring shader's outer edge sits at 0.9 of its quad.
constexpr float RING_EDGE = 0.9f;
constexpr float GOLDEN = 2.39996f;

// Rolling fire (or smoke): round inked lumps that pour out from the middle to
// fill w x h by `grown` 1, then are eaten away as `gone` goes 0 to 1. `rise`:
// how eaten they start; higher shows more of the dark tones.
void cloud(std::vector<SpellFx::Puff> &out, float x, float y, float w, float h,
           float size, int count, float grown, float gone, float seed,
           float rise = 0.10f) {
  if (grown <= 0.0f || gone >= 1.0f)
    return;
  for (int i = 0; i < count; i++) {
    const float a = i * GOLDEN + seed;
    const float d = std::sqrt((i + 0.4f) / count) * grown;
    const float late = 0.35f * SpellFx::hash(i * 1.7f + seed);
    out.push_back({x + std::cos(a) * d * w, y + std::sin(a) * d * h,
                   size * (0.7f + 0.6f * SpellFx::hash(i + seed)) *
                       (0.45f + 0.55f * grown),
                   lerp(rise, 1.15f, clamp01((gone - late) / (1.0f - 0.35f))),
                   i * 0.7f + seed});
  }
}

// Her fire: amber, or red when it cashes Penalty in.
Palette fireTone(const MinaShot &s) {
  return s.primed ? Palette::Ember : Palette::Amber;
}

// One fireball for every Heat spent, thrown up and out to land on the edge of
// what the blast hits.
void heatOut(SpellFx &fx, const MinaShot &s, float t, float flight,
             float size) {
  const int n = static_cast<int>(std::lround(s.heat));
  for (int i = 0; i < n; i++) {
    const float f = flight * (0.8f + 0.4f * SpellFx::hash(i * 2.3f + s.seed));
    const float u = t / f;
    if (u <= 0.0f)
      continue;
    const float a = (i + 0.5f) / n * 2.0f * PI + s.seed;
    const float reach = s.radius * 0.94f;
    const float high = s.radius * (0.45f + 0.35f * SpellFx::hash(i + s.seed));
    auto at = [&](float v) {
      return Point{s.x + std::cos(a) * reach * v,
                   s.y + std::sin(a) * reach * v * Ground::SQUASH -
                       high * 4.0f * v * (1.0f - v)};
    };
    if (u < 1.0f) {
      std::vector<Point> path;
      std::vector<float> thick, thin;
      for (int k = 0; k <= 6; k++) {
        path.push_back(at(std::max(0.0f, u - 0.36f * (1.0f - k / 6.0f))));
        thick.push_back(size * 0.75f * (0.08f + 0.92f * easeIn(k / 6.0f)));
        thin.push_back(thick.back() * 0.55f);
      }
      fx.strip(path, thick, Kind::Tiger, fireTone(s), look(-0.2f, 0.0f, i));
      fx.strip(path, thin, Kind::Tiger, Palette::Gold, look(-0.2f, 0.0f, i));
      const Point p = at(u);
      fx.quad(p.x, p.y, size * 1.5f, size * 1.5f, 0.0f, Kind::Blob, fireTone(s),
              look(0.1f, 0.0f, i));
      fx.quad(p.x, p.y, size * 1.15f, size * 1.15f, 0.0f, Kind::Blob,
              Palette::Gold, look(0.1f, CORE, i));
    } else {
      const float v = (t - f) / 0.22f;
      if (v < 1.0f) {
        const Point p = at(1.0f);
        fx.quad(p.x, p.y - 4.0f, size * 2.0f, size * 1.5f, 0.0f, Kind::Star,
                fireTone(s), look(easeIn(v), 7.0f, i));
      }
    }
  }
}

void glow(SpellFx &fx, float x, float y, float size, float alpha,
          Palette palette) {
  if (alpha <= 0.0f)
    return;
  Look o = look(0.0f, 0.0f, 0.0f, alpha);
  o.additive = 1.0f;
  fx.quad(x, y, size, size, 0.0f, Kind::Glow, palette, o);
}

void detonate(SpellFx &fx, const MinaShot &s) {
  const float R = s.radius, hot = clamp01(s.heat / 10.0f);
  const float t = s.age - MC::BLAST_FLASH_SECONDS;
  const float mid = s.y - 0.20f * R - 8.0f;
  // Smoke, behind the fire and after it.
  if (t > 0.08f) {
    std::vector<SpellFx::Puff> smoke;
    const float u = (t - 0.08f) / 0.75f;
    cloud(smoke, s.x, mid - 46.0f * u, 0.60f * R, 0.36f * R, 0.20f * R, 11,
          easeOut(u * 3.0f), u, s.seed + 5.0f);
    fx.puffs(smoke, Palette::Smoke, 0.85f);
  }
  // The dome.
  if (t > 0.0f) {
    std::vector<SpellFx::Puff> fire;
    cloud(fire, s.x, mid - 14.0f * t, 0.66f * R, 0.40f * R, 0.27f * R,
          11 + static_cast<int>(s.heat * 0.6f),
          easeOut(t / (MC::BLAST_OUT_SECONDS * 1.4f)), (t - 0.06f) / 0.42f,
          s.seed);
    fx.puffs(fire, fireTone(s), 1.0f);
  }
  // The flash: biggest at once, still for a beat, then gone.
  const float u = clamp01(t / 0.16f);
  if (u < 1.0f) {
    const float pop = 0.75f + 0.25f * overshoot(s.age / 0.05f);
    glow(fx, s.x, mid, R * 1.25f, 0.45f * (1.0f - u), fireTone(s));
    fx.burst(s.x, mid, 10, fireTone(s), R * 0.95f * pop, 14.0f, 0.075f, INK,
             easeIn(u), s.seed + 9.0f, 0.0f, 2.0f * PI);
    fx.burst(s.x, mid, 12, fireTone(s), R * 0.70f * pop, 12.0f, 0.085f, HOT,
             easeIn(u), s.seed, 0.0f, 2.0f * PI);
    fx.quad(s.x, mid, R * 0.50f * pop, R * 0.44f * pop, 0.0f, Kind::Star,
            s.primed ? Palette::Ember : Palette::Gold,
            look(easeIn(u), 9.0f, s.seed));
  }
  heatOut(fx, s, t, 0.34f, 6.0f + 5.0f * hot);
  fx.sparks(t, 14 + static_cast<int>(20 * hot), s.x, mid, Palette::Gold,
            -PI * 0.5f, 4.2f, 420.0f + 260.0f * hot, 0.6f, 700.0f, s.seed);
  rocks(fx, t, 5 + static_cast<int>(5 * hot), s.x, s.y, R * 0.8f,
        300.0f + 120.0f * hot, 0.9f, s.seed);
}

void bigFuse(SpellFx &fx, const MinaShot &s) {
  const float u = clamp01(s.age * 1000.0f / MC::BIG_FUSE_MS);
  const float y = s.y - 26.0f;
  const Palette loud = s.primed ? Palette::Ember : Palette::Gold;
  // Light is pulled in from the edge of what it will hit, faster and faster.
  for (int i = 0; i < 26; i++) {
    const float start = 0.55f * SpellFx::hash(i * 1.3f + s.seed);
    const float v = (u - start) / 0.42f;
    if (v <= 0.0f || v >= 1.0f)
      continue;
    const float a = i * GOLDEN;
    const float d = s.radius * (1.0f - easeIn(v));
    const float dx = std::cos(a), dy = std::sin(a) * 0.62f;
    fx.quad(s.x + dx * d, y + dy * d, 14.0f + 46.0f * v, 3.5f,
            std::atan2(dy, dx), Kind::Spark, loud,
            look(0.0f, 0.35f + 0.4f * v));
  }
  // The core shrinks to a hard white point.
  const float core = lerp(46.0f, 15.0f, easeIn(u));
  glow(fx, s.x, y, 60.0f + 70.0f * u, 0.35f + 0.4f * u, loud);
  fx.quad(s.x, y, core * 1.5f, core * 1.5f, u * 5.0f, Kind::Star, loud,
          look(0.0f, 4.0f));
}

void bigOne(SpellFx &fx, const MinaShot &s) {
  const float R = s.radius, hot = clamp01(s.heat / 10.0f);
  const float t = s.age - MC::BIG_FLASH_SECONDS;
  const float mid = s.y - 0.16f * R - 10.0f;
  const float life = MC::BIG_LIFE_SECONDS - MC::BIG_FLASH_SECONDS;
  // The cloud's head climbs fast, then drifts.
  const float climb = easeOut(t / 0.42f);
  const float top =
      s.y - R * MC::BIG_CLOUD_HEIGHT * climb - 26.0f * std::max(0.0f, t - 0.4f);
  const float spread = easeOut((t - 0.10f) / 0.45f);
  // Fire and its smoke are the same shapes; the smoke is what is left.
  auto shape = [&](float gone, float low, float fat, float lag) {
    std::vector<SpellFx::Puff> p;
    // Skirt, rolling out along the floor to the edge.
    cloud(p, s.x, mid, 0.78f * R, 0.30f * R, 0.21f * R * fat, 20,
          easeOut((t - lag) / (MC::BIG_OUT_SECONDS * 1.4f)), low, s.seed);
    // Stem, narrow at the waist.
    for (int i = 0; i < 9; i++) {
      const float v = (i + 0.5f) / 9.0f;
      const float waist =
          0.10f + 0.13f * std::pow(std::abs(v - 0.55f) * 2, 2.0f);
      p.push_back(
          {s.x + (SpellFx::hash(i + s.seed) - 0.5f) * 0.10f * R,
           lerp(s.y - 0.10f * R, top, v), waist * R * fat * climb,
           // Its foot clears first: she may be standing in it.
           lerp(0.05f, 1.15f,
                clamp01(std::max(gone * 1.2f - 0.12f * v, low - 1.6f * v))),
           i * 0.9f + s.seed});
    }
    // Cap: lumps rolling over the rim.
    cloud(p, s.x, top, (0.16f + 0.36f * spread) * R,
          (0.12f + 0.09f * spread) * R, 0.20f * R * fat, 15, climb,
          gone * 0.92f, s.seed + t * 0.5f);
    return p;
  };
  if (t > 0.12f) {
    fx.puffs(
        shape((t - 0.55f) / (life - 0.6f), (t - 0.15f) / 0.75f, 1.08f, 0.10f),
        Palette::Smoke, 0.9f);
  }
  if (t > 0.0f) {
    fx.puffs(shape((t - 0.22f) / 0.85f, (t - 0.10f) / 0.48f, 1.0f, 0.0f),
             fireTone(s), 1.0f);
    // White-hot heart, gone first.
    std::vector<SpellFx::Puff> heart;
    cloud(heart, s.x, mid, 0.40f * R, 0.18f * R, 0.17f * R, 9,
          easeOut(t / 0.12f), (t - 0.05f) / 0.35f, s.seed + 3.0f);
    cloud(heart, s.x, top, 0.26f * R * spread, 0.09f * R, 0.12f * R, 6, climb,
          (t - 0.15f) / 0.50f, s.seed + 4.0f);
    fx.puffs(heart, Palette::Gold, 1.0f);
  }
  // Air squeezed off the stem: two clean rings.
  for (int i = 0; i < 2; i++) {
    const float w = (t - 0.10f - 0.13f * i) / 0.55f;
    if (w <= 0.0f || w >= 1.0f)
      continue;
    const float r = R * lerp(0.2f, 0.92f - 0.25f * i, easeOut(w));
    fx.quad(s.x, lerp(s.y, top, 0.45f + 0.28f * i), r, r * 0.30f, 0.0f,
            Kind::Wave, Palette::Air, look(easeIn(w), 0.05f));
  }
  const Palette loud = s.primed ? Palette::Ember : Palette::Gold;
  // The flash.
  const float u = clamp01(t / 0.22f);
  if (u < 1.0f) {
    const float pop = 0.8f + 0.2f * overshoot(s.age / 0.06f);
    glow(fx, s.x, mid, R * 1.7f, 0.6f * (1.0f - u), loud);
    fx.burst(s.x, mid, 14, loud, R * 1.35f * pop, 24.0f, 0.06f, INK, easeIn(u),
             s.seed + 9.0f, 0.0f, 2.0f * PI);
    fx.burst(s.x, mid, 16, loud, R * 1.05f * pop, 20.0f, 0.075f, CORE,
             easeIn(u), s.seed, 0.0f, 2.0f * PI);
    fx.quad(s.x, mid, R * 0.72f * pop, R * 0.62f * pop, 0.0f, Kind::Star,
            Palette::Gold, look(easeIn(u), 11.0f, s.seed));
  }
  heatOut(fx, s, t, 0.55f, 10.0f + 5.0f * hot);
  fx.sparks(t, 46, s.x, mid, Palette::Gold, -PI * 0.5f, 3.6f, 900.0f, 1.0f,
            640.0f, s.seed);
  // Embers off the cap.
  fx.sparks(t - 0.35f, 26, s.x, top, fireTone(s), -PI * 0.5f, 5.6f, 330.0f,
            1.3f, 300.0f, s.seed + 40.0f);
  rocks(fx, t, 16, s.x, s.y, R * 1.1f, 560.0f, 1.5f, s.seed);
}

// One enemy a blast caught, once its front gets there.
void minaHit(SpellFx &fx, const MinaShot &s) {
  const bool big = s.moment == MM::BigHit;
  const bool kill = s.moment == MM::Execute;
  const float out = std::hypot(s.x - s.fromX, (s.y - s.fromY) / Ground::SQUASH);
  const float near = clamp01(out / std::max(1.0f, s.radius));
  const float t =
      s.age - (big ? MC::BIG_FLASH_SECONDS + MC::BIG_OUT_SECONDS * near
                   : MC::BLAST_FLASH_SECONDS + MC::BLAST_OUT_SECONDS * near);
  if (t < 0.0f)
    return;
  const float y = s.y - 44.0f;
  const float way =
      out > 4.0f ? std::atan2(s.y - s.fromY, s.x - s.fromX) : -PI * 0.5f;
  const float size = kill ? 1.35f : (big ? 1.15f : 0.8f);
  const Palette tone =
      s.primed ? Palette::Ember : (big ? Palette::Gold : Palette::Amber);
  if (t < 0.22f)
    flash(fx, s.x, y, size, easeIn(t / 0.22f), tone, way, s.seed);
  if (kill && t < 0.34f) {
    // Struck out: two ink strokes and their light, crossed.
    for (int i = 0; i < 2; i++) {
      const float a = i == 0 ? -0.8f : 0.8f;
      const float l = 78.0f * easeOut((t - 0.05f * i) / 0.06f);
      const Look ink = look(easeIn(t / 0.34f), INK, 3.0f + i);
      fx.quad(s.x, y, l * 1.1f, 15.0f, a, Kind::Brush, tone, ink);
      fx.quad(s.x, y, l, 7.0f, a, Kind::Brush, tone,
              look(easeIn(t / 0.34f), CORE, 5.0f + i));
    }
  }
  fx.sparks(t, big ? 12 : 8, s.x, y, Palette::Gold, way, 1.1f, 440.0f, 0.4f,
            900.0f, s.seed);
  const float u = t / 0.6f;
  if (u < 1.0f) {
    std::vector<SpellFx::Puff> p;
    for (int i = 0; i < 4; i++) {
      const float d =
          easeOut(u) * (16.0f + 34.0f * SpellFx::hash(i + s.seed)) * size;
      p.push_back({s.x + std::cos(way) * d,
                   y + std::sin(way) * d - 10.0f * u +
                       (SpellFx::hash(i + s.seed + 3) - 0.5f) * 16.0f,
                   (6.0f + 6.0f * SpellFx::hash(i + s.seed + 1)) * (0.6f + u),
                   lerp(0.12f, 1.12f, u), i + s.seed});
    }
    fx.puffs(p, Palette::Smoke, 0.8f);
  }
}

// A ball on a head: quick, small, thrown on the way it was going.
void headPop(SpellFx &fx, const MinaShot &s, float size, Palette tone) {
  const float u = s.age / 0.15f;
  if (u >= 1.0f)
    return;
  const float y = s.y - MC::HEAD_LIFT_PX - 8.0f;
  const float way = std::hypot(s.x - s.fromX, s.y - s.fromY) > 1.0f
                        ? std::atan2(s.y - s.fromY, s.x - s.fromX)
                        : -PI * 0.5f;
  fx.burst(s.x, y, 5, tone, 46.0f * size, 8.0f, 0.09f, INK, easeIn(u), s.seed,
           way, 1.8f);
  fx.burst(s.x, y, 6, tone, 32.0f * size, 7.0f, 0.11f, HOT, easeIn(u),
           s.seed + 2.0f, 0.0f, 2.0f * PI);
  fx.quad(s.x, y, 17.0f * size, 15.0f * size, 0.0f, Kind::Star, tone,
          look(easeIn(u), 6.0f, s.seed));
}
} // namespace

float minaDark(float age) {
  // Down fast, then held: the last beat is black and still.
  const float u = age * 1000.0f / MC::BIG_FUSE_MS;
  return u < 0.0f || u > 1.0f ? 0.0f : easeOut(u / 0.7f);
}

// ---------------------------------------------------------------------------
// Volgore: meat, chain and blood. Heavy, wet, close to him.
// ---------------------------------------------------------------------------

namespace {
namespace VC = Config::Volgore;
using VM = Arena::VolgoreMoment;
constexpr float RIP_SWEEP = 0.22f;                 // the kit's Q_SWEEP_MS
constexpr float RIP_HIGH = 92.0f, RIP_LOW = 2.0f;  // over the shoulder, down

// Clots thrown out of a point, each on its own arc.
void clots(SpellFx& fx, float t, float life, int count, float x, float y,
           float spread, float size, float rise, float seed) {
  const float u = t / life;
  if (u < 0.0f || u >= 1.0f) return;
  std::vector<SpellFx::Puff> puffs;
  for (int i = 0; i < count; i++) {
    const float a = (i + SpellFx::hash(i + seed)) / count * 2.0f * PI;
    const float d = spread * easeOut(u * 1.6f) *
                    (0.45f + 0.6f * SpellFx::hash(i + seed + 3));
    puffs.push_back({x + std::cos(a) * d,
                     y + std::sin(a) * d * 0.55f -
                         rise * easeOut(u * 1.3f) * SpellFx::hash(i + seed + 5),
                     size * (0.6f + 0.7f * SpellFx::hash(i + seed + 2)) *
                         (1.0f - 0.25f * u),
                     lerp(0.0f, 1.12f, easeIn(u)), i + seed});
  }
  fx.puffs(puffs, Palette::Blood, 1.0f);
}

void broken(SpellFx& fx, const VolgoreShot& s, float t, float hold) {
  if (t < 0.0f) return;
  fx.ground(s.x, s.y, s.radius * 0.85f, Kind::Crack, Palette::Smoke,
            look(0.02f + easeIn(clamp01((t - hold) / 0.6f)), 0.25f, s.seed));
  floorRing(fx, s.x, s.y, 20.0f, s.radius * 1.15f, t / 0.42f, 0.24f,
            Palette::Smoke);
  dust(fx, t / 0.9f, 12, s.x, s.y, s.radius * 0.9f, 13.0f, s.seed);
}
}  // namespace

float volgoreBurst(Arena::VolgoreMoment moment, float age) {
  if (moment == VM::RedPress) return age - VC::PRESS_SLAM_MS / 1000.0f;
  if (moment == VM::RedSave) return age - VC::SAVE_BURST_MS / 1000.0f;
  if (moment == VM::Gore) return age - VC::GORE_TEAR_MS / 1000.0f;
  return age;
}

float volgoreDark(float age) {
  const float t = volgoreBurst(VM::RedSave, age);
  return t < 0.0f ? easeOut(age / 0.12f) : 1.0f - easeOut(t / 0.35f);
}

float ripSweep(float age) { return clamp01(age / RIP_SWEEP); }

RipHead ripHead(const VolgoreShot& s, float u) {
  const float a = s.angle + s.arc * (u - 0.5f);
  return {std::cos(a) * s.radius,
          std::sin(a) * s.radius * Ground::SQUASH -
              lerp(RIP_HIGH, RIP_LOW, u * u * (3.0f - 2.0f * u)),
          u};
}

RipHead goreHook(const VolgoreShot& s, float age, int side) {
  const float ms = age * 1000.0f;
  const float in = easeOut(ms / VC::GORE_BITE_MS);
  const float apart = easeOut((ms - VC::GORE_TEAR_MS) / VC::GORE_SPLIT_MS);
  // Gripped, they drag a little closer to him before they go.
  const float grip =
      clamp01((ms - VC::GORE_BITE_MS) / (VC::GORE_TEAR_MS - VC::GORE_BITE_MS)) *
      (1.0f - apart);
  const float out = s.radius * in * (0.80f - 0.10f * grip + 0.14f * apart);
  const float a = s.angle + side * lerp(0.07f, s.arc * 0.5f, apart);
  return {std::cos(a) * out,
          std::sin(a) * out * Ground::SQUASH - lerp(30.0f, 46.0f, apart),
          apart};
}

float dragOut(float age, float radius) {
  const float ms = age * 1000.0f;
  if (ms < VC::DRAG_BITE_MS) return easeOut(ms / VC::DRAG_BITE_MS);
  const float home = VC::DRAG_STOP_PX / std::max(VC::DRAG_STOP_PX, radius);
  return lerp(1.0f, home, easeOut((ms - VC::DRAG_HAUL_MS) / VC::DRAG_PULL_MS));
}

void volgoreFloor(SpellFx& fx, const VolgoreShot& s) {
  const float t = volgoreBurst(s.moment, s.age);
  switch (s.moment) {
    case VM::RedPress:
      broken(fx, s, t, 0.7f);
      break;
    case VM::RedSave:
      broken(fx, s, t, 0.9f);
      break;
    case VM::RedFilled:
      floorRing(fx, s.x, s.y, 20.0f, s.radius, t / 0.5f, 0.26f, Palette::Gold);
      dust(fx, t / 0.7f, 8, s.x, s.y, s.radius * 0.7f, 9.0f, s.seed);
      break;
    case VM::Drag: {
      // What the chains tear up on the way back.
      const float back = s.age - VC::DRAG_HAUL_MS / 1000.0f;
      if (back <= 0.0f) break;
      const float out = dragOut(s.age, s.radius) * s.radius;
      for (int i = 0; i < VC::DRAG_CHAINS; i++) {
        const float a = s.angle + s.arc * ((i + 0.5f) / VC::DRAG_CHAINS - 0.5f);
        dust(fx, back / 0.36f, 3, s.x + std::cos(a) * out,
             s.y + std::sin(a) * out * Ground::SQUASH, 26.0f, 9.0f, s.seed + i);
      }
      break;
    }
    default:
      break;
  }
}

void volgoreAir(SpellFx& fx, const VolgoreShot& s) {
  const float chest = s.y - 44.0f;
  const float t = volgoreBurst(s.moment, s.age);
  switch (s.moment) {
    case VM::Rip: {
      // One thick wet tear, from over his shoulder down to the floor, heavy at
      // the front. It hangs where it was cut and runs out.
      const float head = ripSweep(s.age);
      const float gone = clamp01((s.age - RIP_SWEEP) / 0.26f);
      if (head <= 0.02f || gone >= 1.0f) break;
      constexpr int STEPS = 20;
      const float tail = std::max(0.0f, head - 0.85f);
      std::vector<Point> points;
      std::vector<float> ink, blood, core;
      for (int i = 0; i < STEPS; i++) {
        const float u = static_cast<float>(i) / (STEPS - 1);
        const RipHead p = ripHead(s, lerp(tail, head, u));
        points.push_back({s.x + p.x, s.y + p.y});
        const float w = std::sin(PI * std::pow(u, 1.7f)) + 0.12f;
        ink.push_back(s.radius * 0.20f * w);
        blood.push_back(s.radius * 0.15f * w);
        core.push_back(s.radius * 0.05f * w);
      }
      const float e = easeIn(gone);
      fx.strip(points, ink, Kind::Brush, Palette::Blood, look(e, INK, s.seed));
      fx.strip(points, blood, Kind::Brush, Palette::Blood,
               look(e + 0.02f, MID, s.seed + 1.0f));
      fx.strip(points, core, Kind::Brush, Palette::Blood,
               look(e * 1.3f, HOT, s.seed + 2.0f));
      // Drops shaken off along the cut, falling.
      for (int i = 0; i < 4; i++) {
        const float at = (i + 0.6f) / 4.0f;
        const RipHead p = ripHead(s, at);
        fx.sparks(s.age - at * RIP_SWEEP, 5, s.x + p.x, s.y + p.y,
                  Palette::Blood, s.angle + s.arc * (at - 0.5f) + 0.9f, 1.4f,
                  300.0f, 0.42f, 900.0f, s.seed + i * 9.0f);
      }
      break;
    }
    case VM::Gore: {
      // The two hooks open them up from the middle outward: a wound that
      // splits, thickest where it started.
      const float bite = s.age - VC::GORE_BITE_MS / 1000.0f;
      const RipHead in = goreHook(s, VC::GORE_TEAR_MS / 1000.0f, 0);
      if (bite >= 0.0f && bite < 0.09f) {
        fx.quad(s.x + in.x, s.y + in.y, 26.0f, 22.0f, 0.0f, Kind::Star,
                Palette::Air, look(easeIn(bite / 0.09f), 6.0f, s.seed));
      }
      if (t < 0.0f) break;
      const float split = VC::GORE_SPLIT_MS / 1000.0f;
      const float gone = clamp01((t - split) / 0.32f);
      if (gone < 1.0f) {
        constexpr int STEPS = 14;
        const float e = easeIn(gone);
        for (int side = -1; side <= 1; side += 2) {
          std::vector<Point> points;
          std::vector<float> ink, blood, core;
          for (int i = 0; i < STEPS; i++) {
            const float u = static_cast<float>(i) / (STEPS - 1);
            const RipHead p = goreHook(
                s, VC::GORE_TEAR_MS / 1000.0f + std::min(t, split) * u, side);
            points.push_back({s.x + p.x, s.y + p.y});
            const float w = 1.0f - 0.92f * u;
            ink.push_back(s.radius * 0.19f * w);
            blood.push_back(s.radius * 0.14f * w);
            core.push_back(s.radius * 0.045f * w);
          }
          fx.strip(points, ink, Kind::Brush, Palette::Blood,
                   look(e, INK, s.seed + side));
          fx.strip(points, blood, Kind::Brush, Palette::Blood,
                   look(e + 0.02f, MID, s.seed + 1.0f + side));
          fx.strip(points, core, Kind::Brush, Palette::Blood,
                   look(e * 1.3f, HOT, s.seed + 2.0f + side));
          // Thrown off each hook, the way it was going.
          const RipHead end = goreHook(s, 10.0f, side);
          fx.sparks(t - split * 0.6f, 9, s.x + end.x, s.y + end.y,
                    Palette::Blood, s.angle + side * 1.5f, 1.1f, 360.0f, 0.45f,
                    900.0f, s.seed + side * 7.0f);
        }
      }
      // What was between them comes up out of the middle.
      clots(fx, t, 0.38f, 6, s.x + in.x, s.y + in.y, s.radius * 0.46f, 5.5f,
            58.0f, s.seed);
      fx.sparks(t, 14, s.x + in.x, s.y + in.y, Palette::Blood, -PI * 0.5f, 2.2f,
                420.0f, 0.55f, 1000.0f, s.seed + 4.0f);
      break;
    }
    case VM::Drag: {
      // Where each hook bites: a small hard star, once.
      const float bite = s.age - VC::DRAG_BITE_MS / 1000.0f;
      if (bite < 0.0f || bite > 0.16f) break;
      for (int i = 0; i < VC::DRAG_CHAINS; i++) {
        const float a = s.angle + s.arc * ((i + 0.5f) / VC::DRAG_CHAINS - 0.5f);
        const float x = s.x + std::cos(a) * s.radius;
        const float y = s.y + std::sin(a) * s.radius * Ground::SQUASH - 16.0f;
        fx.quad(x, y, 24.0f, 20.0f, 0.0f, Kind::Star, Palette::Air,
                look(easeIn(bite / 0.16f), 6.0f, s.seed + i));
      }
      break;
    }
    case VM::RedPress:
    case VM::RedSave: {
      const bool save = s.moment == VM::RedSave;
      const float size = save ? 1.9f : 1.45f;
      if (t < 0.0f) {
        // The blood on the floor comes back to him.
        rushIn(fx, s.x, chest, size * (1.0f + 0.35f * -t), s.age,
               Palette::Blood);
        const float in = clamp01(s.age / (s.age - t));
        Look glow = look(0.0f, 0.0f, 0.0f, 0.75f * in);
        glow.additive = 1.0f;
        fx.quad(s.x, chest, 74.0f * size * (1.2f - 0.5f * in),
                74.0f * size * (1.2f - 0.5f * in), 0.0f, Kind::Glow,
                Palette::Blood, glow);
        break;
      }
      clots(fx, t, save ? 0.95f : 0.75f, save ? 22 : 16, s.x, chest,
            s.radius * 0.95f, 17.0f * size, 70.0f * size, s.seed);
      const float u = t / (save ? 0.34f : 0.26f);
      if (u < 1.0f)
        flash(fx, s.x, chest, size * 1.35f, easeIn(u), Palette::Blood,
              -PI * 0.5f, s.seed);
      fx.sparks(t, save ? 46 : 30, s.x, chest, Palette::Blood, -PI * 0.5f, 5.2f,
                620.0f * size, 0.85f, 900.0f, s.seed);
      rocks(fx, t, save ? 14 : 9, s.x, s.y, s.radius, 420.0f, 1.2f, s.seed);
      break;
    }
    case VM::RedFilled: {
      // He gets his life back: the one gold thing he has.
      const float u = t / 0.32f;
      if (u < 1.0f)
        flash(fx, s.x, chest, 1.7f, easeIn(u), Palette::Gold, -PI * 0.5f,
              s.seed);
      fx.sparks(t, 30, s.x, chest, Palette::Gold, -PI * 0.5f, 4.0f, 560.0f,
                0.8f, 500.0f, s.seed);
      clots(fx, t, 0.5f, 10, s.x, chest, s.radius * 0.7f, 15.0f, 60.0f, s.seed);
      for (int i = 0; i < 4; i++) {
        glint(fx, s.x + (i - 1.5f) * 30.0f, chest - 34.0f - 18.0f * (i % 2),
              30.0f, (t - 0.08f * i) / 0.4f, Palette::Gold);
      }
      break;
    }
    default:
      break;
  }
}

BlowLight volgoreLight(const VolgoreShot& s) {
  const float t = volgoreBurst(s.moment, s.age);
  if (s.moment == VM::RedPress || s.moment == VM::RedSave) {
    const float strength = t < 0.0f ? 0.5f * clamp01(s.age / 0.2f)
                                    : 1.7f * (1.0f - easeOut(t / 0.8f));
    return {s.radius * 2.0f, 1.0f, 0.38f, 0.18f, strength};
  }
  if (s.moment == VM::RedFilled)
    return {s.radius * 2.0f, 1.0f, 0.78f, 0.35f,
            1.5f * (1.0f - easeOut(t / 0.8f))};
  return {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
}

void volgoreAura(SpellFx& fx, float x, float y, float now, float strength) {
  // Tongues rising off his shoulders, on twos, each living its own second.
  assert(strength >= 0.0f && strength <= 1.0f);
  Look glow = look(0.0f, 0.0f, 0.0f, 0.35f * strength);
  glow.additive = 1.0f;
  fx.quad(x, y - 46.0f, 78.0f, 84.0f, 0.0f, Kind::Glow, Palette::Blood, glow);
  for (int i = 0; i < 9; i++) {
    const float beat = now * 1.7f + i * 0.37f;
    const float u = beat - std::floor(beat), s = i * 5.1f + std::floor(beat);
    const float side = (SpellFx::hash(s) - 0.5f) * 62.0f;
    const float up = lerp(24.0f, 104.0f, u);
    const float half = lerp(24.0f, 12.0f, u);
    const float lean = -PI * 0.5f + side * 0.006f;
    fx.quad(x + side * (1.0f - 0.25f * u), y - up, half, 10.0f, lean,
            Kind::Brush, Palette::Blood,
            look(0.05f + easeIn(u), INK, s, strength));
    fx.quad(x + side * (1.0f - 0.25f * u), y - up, half * 0.85f, 7.0f, lean,
            Kind::Brush, Palette::Blood,
            look(0.1f + easeIn(u), i % 3 == 0 ? HOT : MID, s, strength));
  }
}

void minaFloor(SpellFx &fx, const MinaShot &s) {
  const float R = s.radius;
  switch (s.moment) {
  case MM::Detonate: {
    const float t = s.age - MC::BLAST_FLASH_SECONDS;
    if (t < 0.0f)
      break;
    fx.ground(s.x, s.y, R * 0.80f, Kind::Crack, Palette::Amber,
              look(0.05f + easeIn(clamp01((t - 0.55f) / 0.7f)),
                   clamp01(1.0f - t / 0.8f), s.seed));
    // Out to exactly what it hits, and stops there.
    const float u = clamp01((t - MC::BLAST_OUT_SECONDS) / 0.35f);
    if (u < 1.0f) {
      fx.ground(s.x, s.y, R / RING_EDGE * easeOut(t / MC::BLAST_OUT_SECONDS),
                Kind::Ring, Palette::Amber,
                look(easeIn(u), lerp(0.24f, 0.07f, u), s.seed));
    }
    break;
  }
  case MM::BigFuse: {
    // Where it will hit, closing in.
    const float u = clamp01(s.age * 1000.0f / MC::BIG_FUSE_MS);
    fx.ground(s.x, s.y, R / RING_EDGE, Kind::Ring, Palette::Gold,
              look(0.15f, 0.035f, s.seed));
    fx.ground(s.x, s.y, R * lerp(1.0f, 0.12f, easeIn(u)), Kind::Ring,
              Palette::Gold, look(0.1f, lerp(0.05f, 0.3f, u), s.seed));
    break;
  }
  case MM::BigOne: {
    const float t = s.age - MC::BIG_FLASH_SECONDS;
    if (t < 0.0f)
      break;
    fx.ground(s.x, s.y, R * 0.97f, Kind::Crack, Palette::Gold,
              look(0.02f + easeIn(clamp01((t - 1.2f) / 0.9f)),
                   clamp01(1.0f - t / 1.6f), s.seed));
    // Three in rhythm, each bigger; the last is exactly what it hits.
    for (int i = 0; i < 3; i++) {
      const float w = t - 0.10f * i;
      const float u = clamp01((w - MC::BIG_OUT_SECONDS) / 0.45f);
      if (w <= 0.0f || u >= 1.0f)
        continue;
      const float to = R / RING_EDGE * (0.52f + 0.24f * i);
      fx.ground(s.x, s.y, to * easeOut(w / MC::BIG_OUT_SECONDS), Kind::Ring,
                i == 2 ? Palette::Gold : Palette::Amber,
                look(easeIn(u), lerp(0.26f, 0.08f, u), s.seed + i));
    }
    dust(fx, (t - 0.05f) / 1.2f, 16, s.x, s.y, R * 0.95f, 15.0f, s.seed);
    break;
  }
  case MM::Golazo:
    soundWaves(fx, s.x, s.y, R, s.age - 0.12f, true);
    break;
  case MM::Mini:
    floorRing(fx, s.x, s.y, R * 0.3f, R / RING_EDGE, s.age / 0.3f, 0.20f,
              Palette::Amber);
    break;
  case MM::Perfect: {
    const float t = s.age - MC::KICK_CONTACT_MS / 1000.0f;
    floorRing(fx, s.x, s.y, 20.0f, R, t / 0.28f, 0.22f, Palette::Gold);
    break;
  }
  case MM::Called:
    for (int i = 0; i < 2; i++) {
      const float u = (s.age - 0.09f * i) / 0.4f;
      if (u <= 0.0f || u >= 1.0f)
        continue;
      fx.ground(s.x, s.y, lerp(10.0f, R, easeOut(u)), Kind::Wave, Palette::Air,
                look(easeIn(u), 0.09f));
    }
    break;
  case MM::Marked: {
    // Closes on them, like a sight.
    const float u = s.age / 0.45f;
    if (u < 1.0f) {
      fx.ground(s.x, s.y, lerp(R * 2.2f, R, easeOut(u * 1.8f)), Kind::Wave,
                Palette::Gold, look(easeIn(clamp01(u * 2.0f - 1.0f)), 0.10f));
    }
    break;
  }
  case MM::Paid:
    floorRing(fx, s.x, s.y, 20.0f, R, s.age / 0.45f, 0.24f, Palette::Gold);
    break;
  case MM::Placed:
    dust(fx, s.age / 0.4f, 4, s.x, s.y, 24.0f, 5.0f, s.seed);
    break;
  case MM::BigDrop:
    // Heavy: the floor gives.
    fx.ground(s.x, s.y, R * 0.9f, Kind::Crack, Palette::Amber,
              look(0.1f + easeIn(clamp01((s.age - 0.3f) / 0.4f)),
                   clamp01(1.0f - s.age / 0.4f), s.seed));
    dust(fx, s.age / 0.6f, 8, s.x, s.y, R * 0.8f, 7.0f, s.seed);
    break;
  case MM::Zone:
    fx.ground(s.x, s.y, R * 0.7f * easeOut(s.age / 0.08f), Kind::Crack,
              Palette::Gold,
              look(0.05f + easeIn(clamp01((s.age - 0.3f) / 0.4f)),
                   clamp01(1.0f - s.age / 0.6f), s.seed));
    floorRing(fx, s.x, s.y, 30.0f, R, s.age / 0.45f, 0.26f, Palette::Gold);
    break;
  default:
    break;
  }
}

void minaAir(SpellFx &fx, const MinaShot &s) {
  switch (s.moment) {
  case MM::Detonate:
    detonate(fx, s);
    break;
  case MM::BigFuse:
    bigFuse(fx, s);
    break;
  case MM::BigOne:
    bigOne(fx, s);
    break;
  case MM::Hit:
  case MM::BigHit:
  case MM::Execute:
    minaHit(fx, s);
    break;
  case MM::Head:
    headPop(fx, s, s.heat > 0.0f ? 1.0f : 0.75f, Palette::Amber);
    break;
  case MM::BigHead:
    headPop(fx, s, 1.5f, Palette::Gold);
    break;
  case MM::RecallHit:
    headPop(fx, s, 0.8f, Palette::Air);
    break;
  case MM::Mini: {
    const float t = s.age;
    std::vector<SpellFx::Puff> p;
    cloud(p, s.x, s.y - 10.0f, 0.55f * s.radius, 0.30f * s.radius,
          0.24f * s.radius, 6, easeOut(t / 0.09f), (t - 0.05f) / 0.35f, s.seed);
    fx.puffs(p, Palette::Amber, 1.0f);
    if (t < 0.1f) {
      fx.quad(s.x, s.y - 10.0f, s.radius * 0.45f, s.radius * 0.4f, 0.0f,
              Kind::Star, Palette::Amber, look(easeIn(t / 0.1f), 7.0f, s.seed));
    }
    dust(fx, (t - 0.08f) / 0.55f, 4, s.x, s.y - 8.0f, 0.5f * s.radius, 7.0f,
         s.seed);
    break;
  }
  case MM::Perfect: {
    const float t = s.age - MC::KICK_CONTACT_MS / 1000.0f;
    if (t < 0.0f)
      break;
    glint(fx, s.x, s.y - 12.0f, 40.0f, t / 0.26f, Palette::Gold);
    fx.sparks(t, 9, s.x, s.y - 8.0f, Palette::Gold, -PI * 0.5f, 2.4f, 320.0f,
              0.4f, 800.0f, s.seed);
    break;
  }
  case MM::Paid:
    for (int i = 0; i < 4; i++) {
      glint(fx, s.x + (i - 1.5f) * 22.0f, s.y - 40.0f - 16.0f * (i % 2), 24.0f,
            (s.age - 0.06f * i) / 0.35f, Palette::Gold);
    }
    break;
  case MM::Strike: {
    // The shot itself, from her foot to them, then what it does.
    const bool kill = s.heat > 0.0f;
    const float y = s.y - 40.0f, fy = s.fromY - 14.0f;
    const float way = std::atan2(y - fy, s.x - s.fromX);
    const float u = s.age / 0.2f;
    if (u < 1.0f) {
      const float half = std::hypot(s.x - s.fromX, y - fy) * 0.5f;
      const float mx = (s.x + s.fromX) * 0.5f, my = (y + fy) * 0.5f;
      fx.quad(mx, my, half * 1.05f, 13.0f, way, Kind::Brush, Palette::Amber,
              look(easeIn(u), INK, s.seed));
      fx.quad(mx, my, half, 7.0f, way, Kind::Brush, Palette::Amber,
              look(easeIn(u), HOT, s.seed));
    }
    const float v = s.age / (kill ? 0.26f : 0.2f);
    if (v < 1.0f) {
      flash(fx, s.x, y, kill ? 1.25f : 0.8f, easeIn(v),
            kill ? Palette::Gold : Palette::Amber, way, s.seed);
    }
    fx.sparks(s.age, kill ? 18 : 9, s.x, y, Palette::Gold, way, 1.2f, 460.0f,
              0.4f, 800.0f, s.seed);
    break;
  }
  case MM::Golazo: {
    // Fireworks over it, one after another.
    for (int i = 0; i < 5; i++) {
      const float t = s.age - 0.22f - 0.09f * i;
      if (t < 0.0f)
        continue;
      const float x = s.x + (i - 2) * (s.heat > 0.0f ? 84.0f : 58.0f);
      const float y =
          s.y - (s.heat > 0.0f ? 190.0f : 130.0f) - 34.0f * ((i * 2) % 3);
      glint(fx, x, y, 46.0f, t / 0.32f, Palette::Gold);
      fx.sparks(t, 10, x, y, Palette::Gold, 0.0f, 2.0f * PI, 230.0f, 0.5f,
                260.0f, i * 11.0f + s.seed);
    }
    break;
  }
  case MM::Zone: {
    const float u = s.age / 0.24f;
    if (u < 1.0f) {
      fx.burst(s.x, s.y - 40.0f, 10, Palette::Gold, 84.0f, 44.0f, 0.08f, HOT,
               easeIn(u), s.seed, 0.0f, 2.0f * PI);
    }
    fx.sparks(s.age, 14, s.x, s.y - 6.0f, Palette::Gold, -PI * 0.5f, 1.6f,
              420.0f, 0.6f, 500.0f, s.seed);
    break;
  }
  default:
    break;
  }
}

BlowLight minaLight(const MinaShot &s) {
  auto amber = [](float radius, float strength) {
    return BlowLight{radius, 1.0f, 0.50f, 0.14f, std::max(0.0f, strength)};
  };
  const float hot = clamp01(s.heat / 10.0f);
  if (s.primed) {
    // The same light, red.
    MinaShot plain = s;
    plain.primed = false;
    BlowLight light = minaLight(plain);
    light.g *= 0.35f;
    light.b *= 0.45f;
    return light;
  }
  switch (s.moment) {
  case MM::Detonate:
    return amber(s.radius * 2.0f,
                 (4.0f + 2.5f * hot) * (1.0f - easeOut(s.age / 0.8f)));
  case MM::BigFuse:
    return {110.0f, 1.0f, 0.78f, 0.34f, 1.5f + 4.0f * s.age};
  case MM::BigOne: {
    // Gold, then amber as the cloud burns down.
    const float cool = clamp01(s.age / 0.4f);
    return {s.radius * 2.6f, 1.0f, lerp(0.80f, 0.45f, cool),
            lerp(0.42f, 0.10f, cool), 9.0f * (1.0f - easeIn(s.age / 1.5f))};
  }
  case MM::Mini:
    return amber(s.radius * 1.8f, 2.2f * (1.0f - s.age / 0.35f));
  case MM::Strike:
    return amber(110.0f, 2.8f * (1.0f - s.age / 0.25f));
  case MM::Zone:
    return {s.radius * 1.4f, 1.0f, 0.75f, 0.30f,
            std::max(0.0f, 3.2f * (1.0f - s.age / 0.5f))};
  case MM::Head:
  case MM::BigHead:
    return amber(70.0f, 1.6f * (1.0f - s.age / 0.15f));
  default:
    return {1.0f, 0.0f, 0.0f, 0.0f, 0.0f};
  }
}

}  // namespace HeroFx
