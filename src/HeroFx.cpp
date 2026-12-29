#include "HeroFx.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "Ground.h"

namespace HeroFx {
namespace {

using Kind = SpellFx::Kind;
using Palette = SpellFx::Palette;
using Look = SpellFx::Look;
using Point = SpellFx::Point;

constexpr float PI = 3.14159265f;
constexpr float INK = -1.0f;  // Brush's tone for ink
constexpr float CORE = 3.0f, HOT = 2.0f;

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

}  // namespace

// ---------------------------------------------------------------------------
// Wade: no magic. The effect belongs to the hit: air, sweat, ink. His lead
// arm cuts the air with its own tiger stripes, his rear hand trails its wraps.
// ---------------------------------------------------------------------------

void punchTrail(SpellFx& fx, const PunchPose& p, bool front) {
  assert(p.cells && p.frames > 0 && p.fps > 0 && p.scale > 0.0f);
  constexpr float FRAMES_BEHIND = 3.0f, FRAMES_LEFT = 2.5f;
  constexpr int STEPS = 14;
  // The head sits on the fist of the cell being shown; the tail is where that
  // hand was, so the trail goes the way the punch went.
  const int shown =
      std::clamp(static_cast<int>(p.elapsed * p.fps), 0, p.frames - 1);
  const float fade = p.sinceContact * p.fps;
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
  const float width = p.punch.kind == PunchFx::Kind::Jab ? 8.0f : 11.0f;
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
    stripSide(fx, points, widths, near, front, Kind::Tiger, Palette::Amber,
              look(erosion, std::clamp(length * 0.14f, 5.0f, 12.0f), 0.2f));
    return;
  }
  stripSide(fx, points, widths, near, front, Kind::Tiger, Palette::Air,
            look(erosion, 0.0f, 0.9f));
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

void hookSweep(SpellFx& fx, const PunchPose& p, bool front) {
  assert(p.punch.kind == PunchFx::Kind::Hook);
  assert(p.reach > 0.0f && p.arcDegrees > 0.0f);
  constexpr float SWING = 0.13f, LIFE = 0.34f;  // seconds
  constexpr float START_BEFORE_CONTACT = 0.06f;
  constexpr float FIST_HEIGHT = 50.0f;
  constexpr int STEPS = 28;
  const float age = p.sinceContact + START_BEFORE_CONTACT;
  if (age <= 0.0f || age >= LIFE) return;
  const float way = PunchFx::hookWay(p.punch.leftHand);
  const float middle = Ground::angle(p.dirX, p.dirY);
  const float half = p.arcDegrees * 0.5f * PI / 180.0f;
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
    const float r = p.reach * (0.62f + 0.24f * u);
    points.push_back(
        {p.feetX + std::cos(a) * r,
         p.feetY - FIST_HEIGHT * p.scale + std::sin(a) * r * Ground::SQUASH});
    // No wider than it is long, so it starts as a cut and not a block.
    widths.push_back(2.0f + (p.punch.leftHand ? 17.0f : 11.0f) *
                                std::min(1.0f, (head - tail) * 1.6f) *
                                std::pow(std::sin(0.15f + u * 2.4f), 0.8f));
    narrow.push_back(3.2f);
    // Over the enemies it hits, all the way, or its direction is lost in a
    // pack. Only what passes behind his own body goes behind.
    near.push_back(std::sin(a) >= 0.0f || std::abs(std::cos(a)) > 0.45f);
  }
  if (p.punch.leftHand) {
    stripSide(fx, points, widths, near, front, Kind::Tiger, Palette::Amber,
              look(erosion, 15.0f, 0.4f));
    return;
  }
  stripSide(fx, points, widths, near, front, Kind::Tiger, Palette::Air,
            look(erosion, 0.0f, 0.6f));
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

void punchImpact(SpellFx& fx, const PunchPose& p, float x, float y, float size,
                 float seed) {
  const float age = p.sinceContact;
  if (age < 0.0f) return;
  const float aim = std::atan2(p.dirY, p.dirX);
  switch (p.punch.kind) {
    case PunchFx::Kind::Jab: {
      const float u = age / 0.12f;
      if (u < 1.0f) {
        fx.burst(x, y, 5, Palette::Air, 34.0f * p.size, 6.0f, 0.09f, HOT,
                 easeIn(u), seed, aim, 2.6f);
      }
      break;
    }
    case PunchFx::Kind::Cross: {
      const float u = age / 0.18f;
      if (u < 1.0f) {
        // The ink leaves the far side of the head, along the punch.
        fx.burst(x, y, 6, Palette::Amber, 92.0f * size, 12.0f * size, 0.07f,
                 INK, easeIn(u), seed + 9, aim, 1.5f);
        fx.burst(x, y, 8, Palette::Amber, 56.0f * size, 9.0f * size, 0.09f, HOT,
                 easeIn(u), seed);
        fx.quad(x, y, 34.0f * size, 30.0f * size, 0.0f, Kind::Star,
                Palette::Amber, look(easeIn(u), 7.0f, seed * 0.1f));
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
        fx.burst(x, y, 6, Palette::Amber, 70.0f * size, 11.0f * size, 0.08f,
                 INK, easeIn(u), seed + 3, across, 1.6f);
        fx.burst(x, y, 8, Palette::Amber, 44.0f * size, 9.0f * size, 0.09f, HOT,
                 easeIn(u), seed);
        fx.quad(x, y, 30.0f * size, 27.0f * size, 0.0f, Kind::Star,
                Palette::Amber, look(easeIn(u), 8.0f, seed * 0.1f));
      }
      fx.sparks(age, 10, x, y, Palette::Air, across, 1.5f, 460.0f, 0.45f,
                1000.0f, seed);
      break;
    }
  }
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
