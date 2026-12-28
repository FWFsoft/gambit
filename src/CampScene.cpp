#include "CampScene.h"

#include <imgui.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <sstream>

#include "CampHome.h"
#include "Logger.h"
#include "OpenGLUtils.h"
#include "ShaderCompat.h"
#include "Texture.h"
#include "TextureManager.h"

namespace {

using Camp::Figure;
using Camp::PICTURE_H;
using Camp::PICTURE_W;

const std::string FOLDER = "assets/home/";
const Camp::Rect WHOLE{0, 0, 1, 1};

// How far the sky moves with the mouse, in pixels of the picture; the
// mountains, being nearer, look slower against the camp.
constexpr float SKY_DRIFT = 7.7f, MOUNTAIN_DRIFT = 3.0f;
constexpr int SPARKS = 20;

// The moon is as good as infinitely far: each of its shadows falls this way,
// for each pixel of the thing's height.
constexpr float MOON_X = 0.11f, MOON_Y = 0.29f;
constexpr float MOONLIGHT = 0.95f;
// Ground seen from the camera's height: a step into the picture looks this
// much shorter than one across it.
constexpr float FLAT = 0.40f;
// How long the fire throws a shadow, for each pixel of height, while it burns
// high and low.
constexpr float REACH_HIGH = 1.12f, REACH_LOW = 1.24f;
// The camper's side meets the ground here, and people behind the fire cast a
// shadow on it.
constexpr float WALL_FOOT = 759.0f;
constexpr float SEATED_HEIGHT = 200.0f;  // anything lower is a thing, not one

constexpr int PICTURE_PIXELS_W = 1920, PICTURE_PIXELS_H = 1080;
constexpr int SHADOW_W = 960, SHADOW_H = 540;
// A window wider than this gets the finished picture enlarged: the finish
// costs by the pixel and shows no more detail beyond it.
constexpr int FILM_MAX_W = 2200;
constexpr int GRAIN_SIDE = 480;  // divides evenly by every grain size below
constexpr float FILM_FPS = 12.0f;

enum Input {
  RECT,
  LEAN,
  AXIS,
  PART,
  GROUND,
  SUN,
  UP,
  A,
  B,
  C,
  FIRE_AT,
  MOON,
  FIRE,
  HEIGHT,
  TEX,
  NORMALS,
  SHADOWS,
  EXTRA,
  AS_SHADOW,
  SHIFT,
  GAIN,
  SPECKS,
  SQUASH,
  GRAIN_AT,
  INPUT_COUNT
};
const char *INPUT_NAMES[] = {
    "uRect",     "uLean",   "uAxis", "uPart",    "uGround",  "uSun",
    "uUp",       "uA",      "uB",    "uC",       "uFireAt",  "uMoon",
    "uFire",     "uHeight", "uTex",  "uNormals", "uShadows", "uExtra",
    "uAsShadow", "uShift",  "uGain", "uSpecks",  "uSquash",  "uGrainAt"};
static_assert(std::size(INPUT_NAMES) == INPUT_COUNT);

// ---- Shaders ---------------------------------------------------------------
// vAt: in the shape, 0..1 from its top left. vPlace: in the 1920 x 1080
// picture.

// One quad. uLean moves its top edge; uAxis, when set, is the direction its
// width runs along (a line between two points).
const char *quadVertexShader = GAMBIT_GLSL_VERSION
    R"(
layout(location = 0) in vec2 aAt;
uniform vec4 uRect;
uniform vec2 uLean, uAxis;
out vec2 vAt;
out vec2 vPlace;
void main() {
  vAt = aAt;
  vec2 q = uRect.xy + aAt * uRect.zw;
  if (uAxis != vec2(0.0))
    q = uRect.xy + vec2(uRect.z * 0.5, 0.0) + (aAt.x - 0.5) * uRect.z * uAxis;
  q += uLean * (1.0 - aAt.y);
  vPlace = q;
  q /= vec2(1920.0, 1080.0);
  gl_Position = vec4(q.x * 2.0 - 1.0, 1.0 - q.y * 2.0, 0.0, 1.0);
}
)";

// Many ovals in one draw.
const char *ovalVertexShader = GAMBIT_GLSL_VERSION
    R"(
layout(location = 0) in vec2 aAt;
layout(location = 1) in vec4 aRect;
layout(location = 2) in vec4 aColour;
layout(location = 3) in float aHard;
out vec2 vAt;
out vec4 vColour;
out float vHard;
void main() {
  vAt = aAt;
  vColour = aColour;
  vHard = aHard;
  vec2 q = (aRect.xy + aAt * aRect.zw) / vec2(1920.0, 1080.0);
  gl_Position = vec4(q.x * 2.0 - 1.0, 1.0 - q.y * 2.0, 0.0, 1.0);
}
)";

// A figure's outline laid along the ground. Each column starts where the
// figure touches the ground there (uGround), and a point lands away from the
// light by its own height. uSun: a light's place and reach, or, with z 0, one
// direction for all. uUp steps the whole outline back, for thickness.
const char *castVertexShader = GAMBIT_GLSL_VERSION
    R"(
layout(location = 0) in vec2 aAt;
uniform vec4 uRect;
uniform float uGround[49];
uniform vec3 uSun;
uniform vec4 uA;
uniform float uUp;
out vec2 vAt;
out float vHeight;
void main() {
  float i = clamp(aAt.x * 48.0, 0.0, 47.999);
  int k = int(i);
  float g = mix(uGround[k], uGround[k + 1], fract(i));
  float t = aAt.y * g;
  float h = (g - t) * uRect.w;
  vec2 b = uRect.xy + vec2(aAt.x * uRect.z, g * uRect.w);
  vec2 d = uSun.xy;
  if (uSun.z > 0.0)
    d = normalize(vec2(b.x - uSun.x, (b.y - uSun.y) / 0.40)) * uSun.z;
  vec2 q = b + vec2(d.x, d.y * 0.40) * h + vec2(uUp * uA.w, -uUp);
  vAt = vec2(aAt.x, t);
  vHeight = h;
  q /= vec2(1920.0, 1080.0);
  gl_Position = vec4(q.x * 2.0 - 1.0, 1.0 - q.y * 2.0, 0.0, 1.0);
}
)";

#define CAMP_FRAGMENT \
  GAMBIT_GLSL_VERSION "precision highp float;\nprecision highp int;\n"

const char *flatFragmentShader = CAMP_FRAGMENT
    R"(
in vec2 vAt;
out vec4 oColor;
uniform sampler2D uTex;
uniform vec4 uPart, uB;
void main() {
  oColor = texture(uTex, uPart.xy + vAt * uPart.zw) * uB;
}
)";

// As a shadow the oval's strength goes into the channels it names.
const char *ovalFragmentShader = CAMP_FRAGMENT
    R"(
in vec2 vAt;
in vec4 vColour;
in float vHard;
out vec4 oColor;
uniform float uAsShadow;
void main() {
  float s = clamp(1.0 - length(vAt * 2.0 - 1.0), 0.0, 1.0);
  float a = vColour.a * mix(s * s, smoothstep(0.0, 0.3, s), vHard);
  oColor = mix(vec4(vColour.rgb, a), vec4(vColour.rgb * a, 0.0), uAsShadow);
}
)";

// ---- Shadows. One channel per light: red the fire's, green the moon's, blue
// the dark where a thing touches the ground, alpha the fire's on the camper.

// A picture's outline as it is, for what falls on something upright.
const char *outlineFragmentShader = CAMP_FRAGMENT
    R"(
in vec2 vAt;
out vec4 oColor;
uniform sampler2D uTex;
uniform vec4 uA, uB;
void main() {
  float f = 1.0 - vAt.y;
  float a = textureLod(uTex, vAt, uA.x + uA.y * f).a;
  float e = 0.10 + uA.z * f;
  oColor = uB * smoothstep(0.5 - e, 0.5 + e, a) * uA.w;
}
)";

// Softer and fainter the higher the part that casts it.
const char *castFragmentShader = CAMP_FRAGMENT
    R"(
in vec2 vAt;
in float vHeight;
out vec4 oColor;
uniform sampler2D uTex;
uniform vec4 uA, uB;
void main() {
  float a = textureLod(uTex, vAt, uA.x + vHeight * uA.y).a;
  float e = 0.12 + min(vHeight * 0.0016, 0.34);
  a = smoothstep(0.5 - e, 0.5 + e, a) * (1.0 - clamp(vHeight / uA.z, 0.0, 1.0));
  oColor = uB * a;
}
)";

const char *barFragmentShader = CAMP_FRAGMENT
    R"(
in vec2 vAt;
out vec4 oColor;
uniform vec4 uB;
void main() {
  oColor = uB * smoothstep(0.0, 0.35, 0.5 - abs(vAt.x - 0.5)) *
           (0.45 + 0.55 * vAt.y);
}
)";

// ---- Light. The night's own dim blue, the moon from behind and the left, and
// the fire from its place, near enough that it falls off across a figure.
#define CAMP_LIGHT \
  R"(
in vec2 vAt;
in vec2 vPlace;
out vec4 oColor;
uniform sampler2D uTex, uNormals, uShadows, uExtra;
uniform float uMoon, uFire, uHeight;
uniform vec3 uFireAt;
uniform vec4 uA;
uniform vec3 uC;
const vec2 TO_MOON = vec2(-0.60, -0.80);
const vec3 NIGHT = vec3(0.235, 0.305, 0.445);
const vec3 MOON = vec3(0.62, 0.80, 1.0);
const vec3 HOT = vec3(1.50, 0.96, 0.52);
)"

// A hero or a thing. In bands, like cel paint, with a rim from each light.
const char *figureFragmentShader = CAMP_FRAGMENT CAMP_LIGHT
    R"(
void main() {
  vec4 t = texture(uTex, vAt);
  if (t.a < 0.004) discard;
  vec3 m = texture(uNormals, vAt).rgb;
  vec2 nx = m.xy * 2.0 - 1.0;
  vec3 n = vec3(nx, sqrt(max(0.0, 1.0 - dot(nx, nx))));
  float rim = m.z;

  vec3 l = vec3(uFireAt.xy - vPlace, uFireAt.z);
  float d = length(l);
  float reach = 1.0 / (1.0 + pow(d / 780.0, 2.6));
  float k = dot(n, l / d);
  float bands = smoothstep(0.12, 0.26, k) * 0.55 +
                smoothstep(0.50, 0.62, k) * 0.45;
  vec3 fire = HOT * reach * uFire * (0.20 + 0.16 * max(k, 0.0) + 0.70 * bands) *
              mix(1.0, 0.86, smoothstep(300.0, 120.0, d));
  float up = dot(n.xy, TO_MOON);
  vec3 night = NIGHT * (0.92 - 0.22 * n.y) +
               MOON * uMoon * 0.17 * smoothstep(0.10, 0.55, up);
  vec3 light = night + fire;
  // Paint keeps some of its colour, but takes on the light's.
  vec3 c = mix(t.rgb * light,
               t.rgb * dot(light, vec3(0.36, 0.46, 0.18)), 0.30);

  float moonRim = smoothstep(0.22, 0.46, up) * smoothstep(0.05, 0.40, rim);
  c = mix(c, MOON * (0.42 + 0.62 * t.rgb), moonRim * uMoon * 0.84);
  float fireRim = smoothstep(0.45, 0.70, dot(n.xy, normalize(l.xy))) *
                  smoothstep(0.15, 0.55, rim) * reach * uFire *
                  (1.0 - moonRim * uMoon);
  c += vec3(1.0, 0.52, 0.19) * fireRim * 0.70;
  if (uA.z > 0.0) {  // a lamp of its own
    float g = smoothstep(uA.z, uA.z * 0.55,
                         length((vAt - uA.xy) * vec2(1.0, uA.w)));
    float b = smoothstep(0.45, 0.75, dot(t.rgb, vec3(0.3, 0.59, 0.11)));
    c = mix(c, t.rgb * uC * 1.25, g * b);
  }
  oColor = vec4(c, t.a);
}
)";

// The camper. uExtra says what each part is: red the roof, green the engines,
// blue the lit windows. Its picture is 1413 x 436 of the scene's pixels.
const char *rvFragmentShader = CAMP_FRAGMENT CAMP_LIGHT
    R"(
void main() {
  vec4 t = texture(uTex, vAt);
  if (t.a < 0.004) discard;
  vec3 m = texture(uNormals, vAt).rgb, part = texture(uExtra, vAt).rgb;
  vec2 nx = (m.xy * 2.0 - 1.0) * mix(0.45, 0.95, max(part.r, part.g));
  vec3 n = vec3(nx, sqrt(max(0.0, 1.0 - dot(nx, nx))));
  float down = vAt.y * 436.0;

  float shadow = textureLod(uShadows, vec2(vPlace.x / 1920.0,
                                           1.0 - vPlace.y / 1080.0), 1.5).a;
  vec3 l = vec3(uFireAt.xy - vPlace, uFireAt.z);
  float d = length(l);
  float reach = 1.0 / (1.0 + pow(d / 330.0, 2.1));
  vec3 fire = HOT * reach * uFire * max(dot(n, l / d), 0.0) * 1.15 *
              (1.0 - shadow * 0.80);
  float up = dot(n.xy, TO_MOON);
  vec3 night = NIGHT * (0.80 - 0.2 * n.y) +
               MOON * uMoon * (part.r * 0.22 + part.g * 0.42) *
                   (0.35 + smoothstep(-0.1, 0.5, up));
  night *= mix(1.0, 0.80 + 0.20 * smoothstep(118.0, 190.0, down),
               1.0 - part.g);
  // Pools of light under the bulbs along its side, one every 60 pixels.
  float under = vPlace.y - 468.0;
  float bulbs = step(760.0, vPlace.x) * step(vPlace.x, 1490.0) *
                smoothstep(-22.0, 4.0, under) * exp(-max(under, 0.0) / 46.0) *
                (0.62 + 0.38 * cos((vPlace.x - 797.0) / 60.0 * 6.2832));
  night += vec3(1.0, 0.62, 0.27) * bulbs * 0.62;
  vec3 c = t.rgb * (night + fire);

  // The moon's rim: where there is sky just up and to the left.
  vec2 px = vec2(1.0 / 1413.0, 1.0 / 436.0);
  float open = 1.0 - min(texture(uTex, vAt + px * vec2(-2.4, -4.2)).a, 1.0);
  float wide = 1.0 - textureLod(uTex, vAt + px * vec2(-7.0, -12.0), 1.0).a;
  float face = smoothstep(0.18, 0.5, up) * max(part.r, part.g);
  c += t.rgb * MOON * uMoon * (wide * 1.1 + face * 0.45);
  c = mix(c, MOON * (0.62 + 0.38 * t.rgb),
          clamp(open, 0.0, 1.0) * uMoon * 0.82);
  vec3 window = mix(vec3(1.0, 0.68, 0.29), vec3(0.92, 0.42, 0.13),
                    clamp((down - 166.0) / 90.0, 0.0, 1.0));
  c = mix(c, window * (0.92 + 0.08 * uFire), part.b);
  oColor = vec4(c, t.a);
}
)";

// The ground, with every shadow. uShadows is the fire at its lowest, uExtra at
// its highest. uA, uC: a lamp standing on it.
const char *groundFragmentShader = CAMP_FRAGMENT CAMP_LIGHT
    R"(
void main() {
  vec3 t = texture(uTex, vAt).rgb;
  vec2 at = vec2(vPlace.x / 1920.0, 1.0 - vPlace.y / 1080.0);
  float d = length((vPlace - vec2(uFireAt.x, uFireAt.z)) / vec2(1.0, 0.40));
  float soft = 0.2 + 1.3 * clamp(d / 700.0, 0.0, 1.0);
  float byFire = mix(textureLod(uShadows, at, soft).r,
                     textureLod(uExtra, at, soft).r, uHeight);
  vec4 m = textureLod(uShadows, at, 0.8);
  float reach = 1.0 / (1.0 + pow(d / 620.0, 2.2));
  vec3 light = NIGHT * 0.80 +
               MOON * uMoon * 0.36 *
                   (1.0 - m.g * 0.90 * (1.0 - reach * uFire * 0.75)) +
               HOT * reach * uFire * 0.66 * (1.0 - byFire * 0.92);
  light *= (1.0 - m.b * 0.74) *
           (1.0 - byFire * 0.50 * min(1.0, reach * 2.6) * uFire);
  float lamp = length((vPlace - uA.xy) / vec2(1.0, 0.4)) / 95.0;
  light += uC * exp(-lamp * lamp) * 0.7;
  // Under the bulbs on the wire.
  vec2 wire = (vPlace - vec2(540.0, 800.0)) / vec2(210.0, 50.0);
  light += vec3(1.0, 0.62, 0.28) * 0.16 * exp(-dot(wire, wire));
  vec3 c = t * light;
  // Air: far ground goes the colour of the mountains' haze.
  float haze = exp(-max(vPlace.y - 640.0, 0.0) / 52.0) * 0.52;
  c = mix(c, vec3(0.150, 0.245, 0.315), haze);
  oColor = vec4(c, smoothstep(0.0, 20.0,
                              vPlace.y - 645.0 - 3.0 * sin(vPlace.x / 137.0) -
                                  1.2 * sin(vPlace.x / 31.0)));
}
)";

// A light just outside a picture's outline. The quad is larger than the
// picture; uPart is where the picture lies in it.
const char *haloFragmentShader = CAMP_FRAGMENT
    R"(
in vec2 vAt;
out vec4 oColor;
uniform sampler2D uTex;
uniform vec4 uPart, uB;
float cover(vec2 at, float blur) {
  vec2 edge = smoothstep(vec2(-0.02), vec2(0.02), at) *
              smoothstep(vec2(-0.02), vec2(0.02), 1.0 - at);
  return textureLod(uTex, clamp(at, 0.0, 1.0), blur).a * edge.x * edge.y;
}
void main() {
  float near = 0.0, wide = 0.0;
  for (int i = 0; i < 16; i++) {
    float turn = float(i) * 0.3926991;
    vec2 way = vec2(cos(turn), sin(turn));
    near += cover((vAt + way * 0.012 - uPart.xy) / uPart.zw, 2.0);
    wide += cover((vAt + way * (0.03 + 0.03 * mod(float(i), 2.0)) - uPart.xy) /
                      uPart.zw, 4.0);
  }
  float light = clamp(near / 10.0, 0.0, 1.0) * 0.55 + wide / 16.0 * 0.5;
  oColor = vec4(uB.rgb, uB.a * light);
}
)";

// Everything away from one place goes darker.
const char *duskFragmentShader = CAMP_FRAGMENT
    R"(
in vec2 vPlace;
out vec4 oColor;
uniform vec4 uA;  // the place, and how dark
void main() {
  vec2 off = (vPlace - uA.xy) / vec2(620.0, 470.0);
  float a = clamp(length(off) - 0.45, 0.0, 1.0);
  oColor = vec4(0.02, 0.02, 0.04, a * uA.z);
}
)";

// One finish over the whole picture: an old lens and worn film.
const char *filmFragmentShader = CAMP_FRAGMENT
    R"(
in vec2 vAt;
in vec2 vPlace;
out vec4 oColor;
uniform sampler2D uTex, uExtra;  // the picture, and the grain
uniform vec2 uShift;             // the frame sits a hair off in the gate
uniform float uGain, uSquash;
uniform vec4 uSpecks[3];         // where, how strong, how light
uniform vec2 uGrainAt;
const vec3 LUMA = vec3(0.3, 0.59, 0.11);
vec3 at(vec2 u, float blur) { return textureLod(uTex, u, blur).rgb; }
void main() {
  vec2 px = vec2(1.0 / 1920.0, 1.0 / 1080.0);
  vec2 u = vec2(vAt.x, 1.0 - vAt.y) + uShift * px;
  float byFire = clamp(1.0 - length((vPlace - vec2(1290.0, 930.0)) /
                                    vec2(780.0, 430.0)), 0.0, 1.0);

  // A soft line, and colour that spreads past the ink and sits slightly off.
  vec3 a = at(u, 0.0) * 0.28;
  const float R = 1.15, S = 1.15 * 0.70710678;
  a += (at(u + px * vec2(R, 0.0), 0.0) + at(u + px * vec2(-R, 0.0), 0.0) +
        at(u + px * vec2(0.0, R), 0.0) + at(u + px * vec2(0.0, -R), 0.0) +
        at(u + px * vec2(S, S), 0.0) + at(u + px * vec2(-S, S), 0.0) +
        at(u + px * vec2(S, -S), 0.0) + at(u + px * vec2(-S, -S), 0.0)) * 0.09;
  vec3 b = (at(u + px * vec2(2.6, 0.6), 1.6) +
            at(u + px * vec2(-1.2, 0.2), 1.6) +
            at(u + px * vec2(5.0, 0.8), 2.2)) / 3.0;
  float line = dot(a, LUMA);
  vec3 c = line + mix(a - line, b - dot(b, LUMA), 0.85) * 1.10;

  // Bright things glow into what is round them.
  vec3 g1 = max(at(u, 2.6) - 0.52, 0.0), g2 = max(at(u, 4.4) - 0.38, 0.0),
       g3 = max(at(u, 6.2) - 0.24, 0.0);
  vec3 glow =
      dot(g1, LUMA) * 0.7 * mix(vec3(0.35, 0.45, 0.50), vec3(1.05, 0.62, 0.42),
                                smoothstep(0.0, 0.3, byFire)) +
      g2 * 0.62 * mix(vec3(0.42, 0.60, 0.72), vec3(1.05, 0.66, 0.46),
                      smoothstep(0.0, 0.35, byFire)) +
      g3 * 0.58 * mix(vec3(0.40, 0.58, 0.72), vec3(0.95, 0.62, 0.52),
                      smoothstep(0.0, 0.35, byFire));
  c = 1.0 - (1.0 - clamp(c, 0.0, 1.0)) * (1.0 - clamp(glow, 0.0, 1.0));

  // Printed blacks are never black: blue at night, plum by the fire. Whites go
  // to cream.
  c = pow(clamp(c, 0.0, 1.0), vec3(0.94));
  c = mix(c, smoothstep(vec3(-0.03), vec3(1.02), c), 0.45);
  vec3 black = mix(vec3(0.040, 0.070, 0.125), vec3(0.105, 0.050, 0.075), byFire);
  vec3 white = mix(vec3(0.93, 0.965, 0.94), vec3(1.0, 0.955, 0.86),
                   smoothstep(-0.1, 0.5, byFire));
  c = black + c * (white - black);
  float l = dot(c, LUMA);
  c = mix(c, c * vec3(0.90, 1.02, 1.10),
          (1.0 - smoothstep(0.1, 0.5, l)) * (1.0 - byFire) * 0.7);
  c = mix(c, c * vec3(1.06, 0.99, 0.90), smoothstep(0.35, 0.8, l));
  float corner = length((vAt - 0.5) * vec2(1.25, 1.1));
  c *= (1.0 - 0.34 * smoothstep(0.36, 0.86, corner)) * uGain;

  // Grain, heaviest in the middle tones, and now and then a speck.
  vec4 grain = texture(uExtra, vPlace / 480.0 + uGrainAt) - 0.5;
  c += (grain.r * 0.120 + grain.gba * 0.034) *
       (0.55 + 1.8 * l * (1.0 - l));
  for (int i = 0; i < 3; i++) {
    float d = length((vPlace - uSpecks[i].xy) * vec2(1.0, uSquash));
    c = mix(c, vec3(uSpecks[i].w),
            uSpecks[i].z * 0.55 *
                smoothstep(3.4, 1.6, d + (grain.g + 0.5) * 1.4));
  }
  oColor = vec4(c, 1.0);
}
)";

// ---- Small things ----------------------------------------------------------

std::string readFile(const std::string &path) {
  std::ifstream in(path);
  std::stringstream all;
  all << in.rdbuf();
  return all.str();
}

Texture *loadSmooth(const std::string &name) {
  Texture *t = TextureManager::instance().get(FOLDER + name);
  if (t) t->setMipmapped();
  return t;
}

void blendOver() {
  glBlendEquation(GL_FUNC_ADD);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                      GL_ONE_MINUS_SRC_ALPHA);
}

void blendLight() {
  glBlendEquation(GL_FUNC_ADD);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
}

float fraction(float v) { return v - std::floor(v); }

// A number 0..1 that looks random, always the same for the same input.
float chance(float x, float y) {
  return static_cast<float>(std::abs(
      std::fmod(std::sin(x * 12.9898 + y * 78.233) * 43758.5453, 1.0)));
}

float mixf(float a, float b, float t) { return a + (b - a) * t; }

// Smooth noise whose cells are `size` pixels and which repeats every
// GRAIN_SIDE pixels.
float tileNoise(float x, float y, int cells, float seed) {
  const float size = static_cast<float>(GRAIN_SIDE) / static_cast<float>(cells);
  const float u = x / size, v = y / size;
  const int i = static_cast<int>(u), j = static_cast<int>(v);
  float f = u - static_cast<float>(i), g = v - static_cast<float>(j);
  f = f * f * (3 - 2 * f);
  g = g * g * (3 - 2 * g);
  auto at = [&](int a, int b) {
    return chance(static_cast<float>(a % cells) + seed,
                  static_cast<float>(b % cells) + seed * 1.7f);
  };
  return mixf(mixf(at(i, j), at(i + 1, j), f),
              mixf(at(i, j + 1), at(i + 1, j + 1), f), g);
}

GLuint textureOf(const std::string &file) {
  const Texture *t = TextureManager::instance().get(FOLDER + file);
  assert(t && "loaded with the scene");
  return t->getID();
}

Camp::Rect rectOf(const Figure &f) {
  return {f.x - f.width * 0.5f, f.y - f.height, f.width, f.height};
}

bool isLow(const Figure &f) { return f.height < SEATED_HEIGHT; }

}  // namespace

// ---- Setting up ------------------------------------------------------------

CampScene::~CampScene() {
  for (GLuint *v : {&quadVao, &outlineVao, &ovalVao}) {
    if (*v) glDeleteVertexArrays(1, v);
  }
  for (GLuint *b : {&quadVbo, &outlineVbo, &ovalVbo}) {
    if (*b) glDeleteBuffers(1, b);
  }
  for (GLuint *t : {&noShadow, &grain}) {
    if (*t) glDeleteTextures(1, t);
  }
  for (Target *t : {&picture, &finished, &shadowsLow, &shadowsHigh}) {
    if (t->texture) glDeleteTextures(1, &t->texture);
    if (t->buffer) glDeleteFramebuffers(1, &t->buffer);
  }
  for (Program *p : {&flatProgram, &ovalProgram, &outlineProgram, &castProgram,
                     &barProgram, &figureProgram, &rvProgram, &groundProgram,
                     &haloProgram, &duskProgram, &filmProgram}) {
    if (p->id) glDeleteProgram(p->id);
  }
}

bool CampScene::ready() {
  if (state == State::Unloaded) {
    state = load() && buildShaders() ? State::Ready : State::Failed;
    if (state == State::Ready) buildShapes();
  }
  return state == State::Ready;
}

bool CampScene::hasPicture(const std::string &hero) const {
  return places.hero(hero) != nullptr;
}

bool CampScene::load() {
  std::string error;
  if (!Camp::parse(readFile(FOLDER + "camp.txt"),
                   readFile(FOLDER + "heroes.txt"), places, error)) {
    Logger::error("Home screen: " + error);
    return false;
  }
  sky = loadSmooth("sky.jpg");
  mountains = loadSmooth("mountains.png");
  ground = loadSmooth("ground.jpg");
  rv = loadSmooth("rv.png");
  rvNormals = loadSmooth("rv_n.jpg");
  rvParts = loadSmooth("rv_parts.jpg");
  wires = loadSmooth("wires.png");
  pit = loadSmooth("pit.png");
  pitNormals = loadSmooth("pit_n.jpg");
  pitFront = loadSmooth("pit_front.png");
  flame = loadSmooth("fire.png");
  for (const Texture *t : {sky, mountains, ground, rv, rvNormals, rvParts,
                           wires, pit, pitNormals, pitFront, flame}) {
    if (!t) return false;
  }
  // The mouse moves these past their edges by a few pixels.
  for (const Texture *t : {sky, mountains}) {
    t->bind();
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_MIRRORED_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_MIRRORED_REPEAT);
  }
  Texture::unbind();
  // A hero whose picture is missing leaves an empty seat, not a dead screen.
  auto drawable = [](const Figure &f) {
    return loadSmooth(f.file + ".png") && loadSmooth(f.file + "_n.jpg");
  };
  for (std::vector<Figure> *list :
       {&places.heroes, &places.props, &places.emptySeat}) {
    list->erase(std::remove_if(list->begin(), list->end(),
                               [&](const Figure &f) { return !drawable(f); }),
                list->end());
  }
  return true;
}

bool CampScene::buildShaders() {
  static_assert(INPUTS == INPUT_COUNT);
  auto build = [](Program &p, const char *vertex, const char *fragment) {
    p.id = OpenGLUtils::createShaderProgram(vertex, fragment);
    for (int i = 0; i < INPUTS; i++) {
      p.at[i] = glGetUniformLocation(p.id, INPUT_NAMES[i]);
    }
  };
  try {
    build(flatProgram, quadVertexShader, flatFragmentShader);
    build(ovalProgram, ovalVertexShader, ovalFragmentShader);
    build(figureProgram, quadVertexShader, figureFragmentShader);
    build(rvProgram, quadVertexShader, rvFragmentShader);
    build(groundProgram, quadVertexShader, groundFragmentShader);
    build(haloProgram, quadVertexShader, haloFragmentShader);
    build(duskProgram, quadVertexShader, duskFragmentShader);
  } catch (const std::exception &e) {
    Logger::error(std::string("Home screen shaders: ") + e.what());
    return false;
  }
  // The picture stands without these two.
  try {
    build(castProgram, castVertexShader, castFragmentShader);
    build(outlineProgram, quadVertexShader, outlineFragmentShader);
    build(barProgram, quadVertexShader, barFragmentShader);
    canShadow = true;
  } catch (const std::exception &e) {
    Logger::error(std::string("Home screen, no shadows: ") + e.what());
  }
  try {
    build(filmProgram, quadVertexShader, filmFragmentShader);
    canFilm = true;
  } catch (const std::exception &e) {
    Logger::error(std::string("Home screen, no film finish: ") + e.what());
  }
  return true;
}

bool CampScene::makeTarget(Target &target, int w, int h) {
  GLint last = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &last);
  target.w = w;
  target.h = h;
  glGenTextures(1, &target.texture);
  glBindTexture(GL_TEXTURE_2D, target.texture);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                  GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenerateMipmap(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, 0);
  glGenFramebuffers(1, &target.buffer);
  glBindFramebuffer(GL_FRAMEBUFFER, target.buffer);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         target.texture, 0);
  const bool ok =
      glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(last));
  return ok;
}

void CampScene::buildShapes() {
  if (canShadow && !(makeTarget(shadowsLow, SHADOW_W, SHADOW_H) &&
                     makeTarget(shadowsHigh, SHADOW_W, SHADOW_H))) {
    Logger::error("Home screen, no shadows: no framebuffer for them");
    canShadow = false;
  }
  if (canFilm && !makeTarget(picture, PICTURE_PIXELS_W, PICTURE_PIXELS_H)) {
    Logger::error("Home screen, no film finish: no framebuffer for it");
    canFilm = false;
  }
  const unsigned char nothing[4] = {0, 0, 0, 0};
  glGenTextures(1, &noShadow);
  glBindTexture(GL_TEXTURE_2D, noShadow);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               nothing);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glBindTexture(GL_TEXTURE_2D, 0);
  if (canFilm) buildGrain();

  GLint lastVao = 0, lastBuffer = 0;
  glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &lastVao);
  glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &lastBuffer);
  auto strip = [](GLuint &vao, GLuint &vbo, const std::vector<float> &points) {
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(points.size() * sizeof(float)),
                 points.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  };
  strip(quadVao, quadVbo, {0, 0, 1, 0, 0, 1, 1, 1});
  std::vector<float> columns;
  for (int i = 0; i < Camp::GROUND_POINTS; i++) {
    const float x = static_cast<float>(i) / (Camp::GROUND_POINTS - 1);
    columns.insert(columns.end(), {x, 0, x, 1});
  }
  strip(outlineVao, outlineVbo, columns);

  glGenVertexArrays(1, &ovalVao);
  glGenBuffers(1, &ovalVbo);
  glBindVertexArray(ovalVao);
  glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glBindBuffer(GL_ARRAY_BUFFER, ovalVbo);
  const struct {
    GLint size;
    size_t at;
  } parts[] = {{4, offsetof(Oval, x)},
               {4, offsetof(Oval, r)},
               {1, offsetof(Oval, hard)}};
  for (GLuint i = 0; i < 3; i++) {
    glEnableVertexAttribArray(i + 1);
    glVertexAttribPointer(i + 1, parts[i].size, GL_FLOAT, GL_FALSE,
                          sizeof(Oval),
                          reinterpret_cast<const void *>(parts[i].at));
    glVertexAttribDivisor(i + 1, 1);
  }
  glBindVertexArray(static_cast<GLuint>(lastVao));
  glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(lastBuffer));
}

// Film grain in clumps of three sizes (red) and a little loose colour. One
// tile, laid somewhere else for each drawing.
void CampScene::buildGrain() {
  std::vector<unsigned char> tile(GRAIN_SIDE * GRAIN_SIDE * 4);
  for (int y = 0; y < GRAIN_SIDE; y++) {
    for (int x = 0; x < GRAIN_SIDE; x++) {
      const float u = static_cast<float>(x) + 0.5f,
                  v = static_cast<float>(y) + 0.5f;
      const float value[4] = {
          (tileNoise(u, v, 320, 1) + tileNoise(u, v, 180, 2) * 0.8f +
           chance(std::floor(u / 1.2f) + 3, std::floor(v / 1.2f)) * 0.5f) /
              2.3f,
          tileNoise(u, v, 200, 4), tileNoise(u, v, 200, 5),
          tileNoise(u, v, 200, 6)};
      for (int c = 0; c < 4; c++) {
        tile[static_cast<size_t>((y * GRAIN_SIDE + x) * 4 + c)] =
            static_cast<unsigned char>(
                std::lround(std::clamp(value[c], 0.0f, 1.0f) * 255.0f));
      }
    }
  }
  glGenTextures(1, &grain);
  glBindTexture(GL_TEXTURE_2D, grain);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GRAIN_SIDE, GRAIN_SIDE, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, tile.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  glBindTexture(GL_TEXTURE_2D, 0);
}

// ---- One shape -------------------------------------------------------------

void CampScene::use(const Program &program) {
  current = &program;
  glUseProgram(program.id);
}
void CampScene::set(int input, float v) const {
  glUniform1f(current->at[input], v);
}
void CampScene::set(int input, float x, float y) const {
  glUniform2f(current->at[input], x, y);
}
void CampScene::set(int input, float x, float y, float z) const {
  glUniform3f(current->at[input], x, y, z);
}
void CampScene::set(int input, const Rgba &v) const {
  glUniform4f(current->at[input], v.r, v.g, v.b, v.a);
}
void CampScene::set(int input, const Camp::Rect &v) const {
  glUniform4f(current->at[input], v.x, v.y, v.w, v.h);
}
void CampScene::sampler(int input, GLuint texture) const {
  assert(input >= TEX && input <= EXTRA);
  const int unit = input - TEX;
  glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
  glBindTexture(GL_TEXTURE_2D, texture);
  glUniform1i(current->at[input], unit);
}
void CampScene::quad(const Camp::Rect &at) const {
  set(RECT, at);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void CampScene::flat(const Texture &texture, const Camp::Rect &at,
                     const Camp::Rect &part, const Rgba &times) {
  use(flatProgram);
  sampler(TEX, texture.getID());
  set(PART, part);
  set(B, times);
  quad(at);
}

void CampScene::flushOvals(bool shadows) {
  if (ovals.empty()) return;
  use(ovalProgram);
  set(AS_SHADOW, shadows ? 1.0f : 0.0f);
  glBindVertexArray(ovalVao);
  glBindBuffer(GL_ARRAY_BUFFER, ovalVbo);
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(ovals.size() * sizeof(Oval)),
               ovals.data(), GL_STREAM_DRAW);
  glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4,
                        static_cast<GLsizei>(ovals.size()));
  glBindVertexArray(quadVao);
  ovals.clear();
}

// ---- A frame ---------------------------------------------------------------

void CampScene::draw(ImDrawList *list, const Frame &frame) {
  if (!ready()) return;
  now = frame;
  list->AddCallback(
      [](const ImDrawList *, const ImDrawCmd *cmd) {
        static_cast<CampScene *>(cmd->UserCallbackData)->render();
      },
      this);
  list->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
}

void CampScene::update() {
  height = CampHome::fireHeight(now.seconds);
  bright = CampHome::firelight(now.seconds);
  fireX = places.fireX + CampHome::fireSway(now.seconds);
  fireY = places.fireY - 7.0f * height;
  for (int i = 0; i < Camp::SEATS; i++) {
    const Figure *hero = places.hero(now.heroes[i]);
    shown[i] = hero || !places.emptySeat.empty();
    if (hero) {
      seated[i] = *hero;
    } else if (shown[i]) {
      seated[i] = places.emptySeat.front();
      seated[i].x = places.seatX[i];
      seated[i].y = places.seatY[i];
    }
  }
}

void CampScene::render() {
  assert(now.glowSeat >= 0 && now.glowSeat < Camp::SEATS);
  GLint frame[4], screen = 0;
  glGetIntegerv(GL_VIEWPORT, frame);
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &screen);
  update();
  glDisable(GL_SCISSOR_TEST);
  glEnable(GL_BLEND);
  glBindVertexArray(quadVao);
  if (canShadow && (!shadowsDrawn || shadowsFor != now.heroes)) drawShadows();

  // The picture moves up to make room for the icons, inside its own frame.
  const GLint lift = static_cast<GLint>(std::lround(
      now.picking * PICK_LIFT / PICTURE_H * static_cast<float>(frame[3])));
  if (canFilm) {
    glBindFramebuffer(GL_FRAMEBUFFER, picture.buffer);
    glViewport(0, 0, picture.w, picture.h);
    drawPicture();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture.texture);
    glGenerateMipmap(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    const GLint raised[4] = {frame[0], frame[1] + lift, frame[2], frame[3]};
    glEnable(GL_SCISSOR_TEST);
    glScissor(frame[0], frame[1], frame[2], frame[3]);
    drawFilm(raised, static_cast<GLuint>(screen));
    glEnable(GL_BLEND);
  } else {
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(screen));
    glEnable(GL_SCISSOR_TEST);
    glScissor(frame[0], frame[1], frame[2], frame[3]);
    glViewport(frame[0], frame[1] + lift, frame[2], frame[3]);
    drawPicture();
  }
  glViewport(frame[0], frame[1], frame[2], frame[3]);
  glEnable(GL_SCISSOR_TEST);
  glActiveTexture(GL_TEXTURE0);
  blendOver();
}

// ---- Shadows ---------------------------------------------------------------

void CampScene::drawShadows() {
  GLint screen = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &screen);
  // Overlapping shadows of one light are no darker than one of them.
  glBlendEquation(GL_MAX);
  for (const bool fireLow : {true, false}) {
    const Target &target = fireLow ? shadowsLow : shadowsHigh;
    glBindFramebuffer(GL_FRAMEBUFFER, target.buffer);
    glViewport(0, 0, target.w, target.h);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    for (int i = 0; i < Camp::SEATS; i++) {
      if (shown[i]) drawShadowsOf(seated[i], fireLow);
    }
    for (const Figure &p : places.props) drawShadowsOf(p, fireLow);
    addRockShadows(fireLow);
    if (fireLow) {
      // Under the camper, and under the stones round the fire.
      ovals.push_back({560, 722, 1170, 52, 0, 0, 1, 1, 0.7f});
      ovals.push_back({1108, 1000, 364, 44, 0, 0, 1, 0.8f, 0.4f});
      use(outlineProgram);
      sampler(TEX, rv->getID());
      set(LEAN, MOON_X * places.rv.h, MOON_Y * places.rv.h);
      set(A, Rgba{2, 1, 0.2f, 1});
      set(B, Rgba{0, 1, 0, 0});
      quad({places.rv.x, WALL_FOOT - 6, places.rv.w, 0});
    }
    drawPostShadows();
    flushOvals(true);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, target.texture);
    glGenerateMipmap(GL_TEXTURE_2D);
  }
  glBlendEquation(GL_FUNC_ADD);
  glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(screen));
  shadowsFor = now.heroes;
  shadowsDrawn = true;
}

// Thickness: the outline is laid down again and again, stepping back from
// where it touches the ground.
void CampScene::drawShadowsOf(const Figure &f, bool fireLow) {
  const GLuint texture = textureOf(f.file + ".png");
  const Camp::Rect at = rectOf(f);
  use(castProgram);
  glBindVertexArray(outlineVao);
  sampler(TEX, texture);
  set(RECT, at);
  glUniform1fv(current->at[GROUND], Camp::GROUND_POINTS, f.ground.data());
  auto lay = [&](float from, float to, float step) {
    for (float up = from; up < to; up += step) {
      set(UP, up);
      glDrawArrays(GL_TRIANGLE_STRIP, 0, Camp::GROUND_POINTS * 2);
    }
  };
  set(SUN, places.fireX, places.fireGround - 4.0f,
      fireLow ? REACH_LOW : REACH_HIGH);
  set(A,
      Rgba{0.4f, 0.011f, f.height * 1.5f, f.x < places.fireX ? -0.35f : 0.35f});
  set(B, Rgba{1, 0, 0, 0});
  lay(-1.0f, f.thick, 1.6f);
  if (fireLow) {  // the rest do not move with the fire
    if (!f.leaning) {
      set(SUN, MOON_X, MOON_Y / FLAT, 0);
      set(A, Rgba{2, 0.010f, f.height * 1.7f, 0});
      set(B, Rgba{0, 1, 0, 0});
      lay(0.0f, f.thick, 5.0f);
    }
    set(SUN, 0, 0, 0);
    set(A, Rgba{1.2f, 0.02f, 34, 0});
    set(B, Rgba{0, 0, 0.8f, 0});
    lay(-2.0f, f.thick * 0.9f, 2.5f);
    set(A, Rgba{0.6f, 0.02f, 26, 0});
    set(B, Rgba{0, 0, 1, 0});
    lay(-4.5f, -4.0f, 1.0f);
  }
  glBindVertexArray(quadVao);
  if (!fireLow) return;

  // On the camper's side: right behind someone leaning on it; low and soft,
  // larger and further out, for those by the fire.
  use(outlineProgram);
  sampler(TEX, texture);
  set(B, Rgba{0, 0, 0, 1});
  if (f.leaning) {
    set(LEAN, -7, -f.height - 8);
    set(A, Rgba{1, 0.6f, 0.12f, 1});
    quad({at.x + 20, f.y - 4, f.width * 1.04f, 0});
  } else if (f.y > WALL_FOOT && !isLow(f)) {
    const float grow = std::min(1.1f, 290.0f / f.height);
    const float x = places.fireX + (f.x - places.fireX) * 1.42f;
    set(LEAN, 0, 0);
    set(A, Rgba{3.4f, 0, 0.34f, 0.5f});
    quad({x - f.width * grow / 2, WALL_FOOT - f.height * grow, f.width * grow,
          f.height * grow});
  }
}

// The post of the string lights, its guy rope and the wire between the post
// and the camper, from both lights.
void CampScene::drawPostShadows() {
  struct Point {
    float x, y;
  };
  constexpr float TALL = 336.0f;
  const Point post{354, 806}, rope{214, 812};
  const Point byMoon{post.x + TALL * MOON_X, post.y + TALL * MOON_Y};
  const Point byFire{post.x - TALL * 0.5f, post.y - 34};
  use(barProgram);
  auto line = [&](Point a, Point b, float w, const Rgba &channel) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float m = std::max(std::hypot(dx, dy), 1.0f);
    set(AXIS, -dy / m, dx / m);
    set(LEAN, dx, dy);
    set(B, channel);
    quad({a.x - w / 2, a.y, w, 0});
  };
  line(post, byMoon, 17, {0, 1, 0, 0});
  line(post, byFire, 15, {1, 0, 0, 0});
  line(rope, byMoon, 9, {0, 0.95f, 0, 0});
  line(rope, byFire, 8, {0.8f, 0, 0, 0});
  constexpr int PARTS = 14;
  auto wire = [&](int i) {
    const float t = static_cast<float>(i) / PARTS;
    return Point{mixf(byMoon.x, 800, t),
                 mixf(byMoon.y, 846, t) + 22 * 4 * t * (1 - t)};
  };
  for (int i = 0; i < PARTS; i++) {
    const Point a = wire(i);
    line(a, wire(i + 1), 8, {0, 0.8f, 0, 0});
    if (i % 2) ovals.push_back({a.x - 8, a.y - 3, 16, 8, 0, 0.9f, 0, 1, 0.6f});
  }
}

void CampScene::addRockShadows(bool fireLow) {
  auto away = [&](const Camp::Rock &r, float ux, float uy, float length,
                  float start, float red, float green) {
    for (int q = 1; q <= 4; q++) {
      const float t = static_cast<float>(q) / 4;
      const float w = r.w * (1.02f - 0.34f * t);
      const float h = std::max(6.0f, r.h * 0.62f) * (1.05f - 0.3f * t);
      const float x = r.x + ux * (start + length * t);
      const float y = r.y - h * 0.35f + uy * (start + length * t);
      ovals.push_back({x - w / 2, y - h / 2, w, h, red, green, 0,
                       1.15f - 0.35f * t, 0.75f});
    }
  };
  for (const Camp::Rock &r : places.rocks) {
    const float dx = r.x - places.fireX, dy = (r.y - places.fireGround) / FLAT;
    const float m = std::max(std::hypot(dx, dy), 1.0f);
    away(r, dx / m, dy / m * FLAT, r.h * 2.3f + 4, r.w * 0.4f, 1, 0);
    if (fireLow) {
      away(r, MOON_X * 1.2f, MOON_Y * 1.2f, r.h * 1.9f + 3, 0, 0, 1);
    }
  }
}

// ---- The picture -----------------------------------------------------------

void CampScene::drawPicture() {
  const float x = std::clamp(now.lookX, -1.0f, 1.0f),
              y = std::clamp(now.lookY, -1.0f, 1.0f);
  const Rgba asIs{1, 1, 1, 1};
  blendOver();
  flat(*sky, {0, 0, PICTURE_W, 680},
       {x * SKY_DRIFT / PICTURE_W, y * SKY_DRIFT / 680.0f, 1, 1}, asIs);
  flat(*mountains, {0, 220, PICTURE_W, 440},
       {x * MOUNTAIN_DRIFT / PICTURE_W, 0, 1, 1}, asIs);

  const GLuint low = canShadow ? shadowsLow.texture : noShadow;
  use(groundProgram);
  sampler(TEX, ground->getID());
  sampler(SHADOWS, low);
  sampler(EXTRA, canShadow ? shadowsHigh.texture : noShadow);
  set(HEIGHT, height);
  set(MOON, MOONLIGHT);
  set(FIRE, bright);
  set(FIRE_AT, fireX, fireY, places.fireGround);
  Rgba lamp;
  Camp::Colour lampLight;
  for (int i = 0; i < Camp::SEATS; i++) {
    if (!shown[i] || seated[i].floorX <= 0) continue;
    lamp = {seated[i].floorX, seated[i].floorY, 0, 0};
    lampLight = seated[i].floor;
  }
  set(A, lamp);
  set(C, lampLight.r, lampLight.g, lampLight.b);
  quad({0, 640, PICTURE_W, 440});

  use(rvProgram);
  sampler(TEX, rv->getID());
  sampler(NORMALS, rvNormals->getID());
  sampler(SHADOWS, low);
  sampler(EXTRA, rvParts->getID());
  set(MOON, MOONLIGHT);
  set(FIRE, bright);
  set(FIRE_AT, fireX, fireY - 20, 190);
  quad(places.rv);

  // The wires' shadow on the camper, which starts at 764 across.
  constexpr float RV_FROM = 764.0f / PICTURE_W;
  const Camp::Rect all{0, 0, PICTURE_W, PICTURE_H};
  flat(*wires,
       {5 + RV_FROM * PICTURE_W, -9, PICTURE_W * (1 - RV_FROM), PICTURE_H},
       {RV_FROM, 0, 1 - RV_FROM, 1}, {0, 0, 0, 0.38f});
  flat(*wires, all, WHOLE, {1, 1, 1.15f, 1});

  drawPick();
  drawCrew();
  drawFire();
  for (const Figure &p : places.props) drawFigure(p);
  drawLights();
  if (now.picking > 0.0f) {
    blendOver();
    use(duskProgram);
    set(A, Rgba{places.seatX[now.glowSeat], places.seatY[now.glowSeat] - 150,
                0.45f * now.picking, 0});
    quad(all);
  }
}

void CampScene::drawFigure(const Figure &f) {
  use(figureProgram);
  sampler(TEX, textureOf(f.file + ".png"));
  sampler(NORMALS, textureOf(f.file + "_n.jpg"));
  // The further back someone sits, the more the fire is in front of them.
  set(FIRE_AT, fireX, fireY,
      isLow(f) ? 90.0f : 190.0f + (places.fireGround - f.y) * 1.5f);
  set(FIRE, bright * f.firelight);
  set(MOON, f.leaning ? 0.0f : MOONLIGHT);
  set(A, Rgba{f.glowX, f.glowY, f.glowSize, f.glowWide});
  set(C, f.glow.r, f.glow.g, f.glow.b);
  quad(rectOf(f));
}

void CampScene::drawCrew() {
  // The two behind the fire first.
  for (int i : {1, 2, 0, 3}) {
    if (!shown[i]) continue;
    if (i == now.glowSeat) drawSeatGlow(seated[i]);
    drawFigure(seated[i]);
  }
}

// The stones, the flame among them, and the stones in front of it.
void CampScene::drawFire() {
  auto stones = [&](const Texture &picture) {
    use(figureProgram);
    sampler(TEX, picture.getID());
    sampler(NORMALS, pitNormals->getID());
    set(FIRE_AT, fireX, fireY + 36, 34);
    set(FIRE, bright);
    set(MOON, MOONLIGHT);
    set(A, Rgba{});
    set(C, 1, 1, 1);
    quad(places.pit);
  };
  stones(*pit);
  const int drawings = places.fireCols * places.fireRows;
  const int drawing =
      static_cast<int>(now.seconds * CampHome::FIRE_FPS) % drawings;
  const float cellW = 1.0f / static_cast<float>(places.fireCols);
  const float cellH = 1.0f / static_cast<float>(places.fireRows);
  flat(*flame, {places.fireX - 146, places.fireY + 90 - 354, 292, 354},
       {static_cast<float>(drawing % places.fireCols) * cellW,
        static_cast<float>(drawing / places.fireCols) * cellH, cellW, cellH},
       {1, 1, 1, 1});
  stones(*pitFront);
}

// Everything that only adds light: the fire's glow, the bulbs, the sparks.
void CampScene::drawLights() {
  blendLight();
  ovals.push_back(
      {fireX - 430, fireY - 330, 860, 640, 1, 0.42f, 0.12f, 0.17f * bright, 0});
  // Each bulb breathes on its own, slower than the fire.
  for (size_t i = 0; i < places.bulbs.size(); i++) {
    const Camp::Bulb &b = places.bulbs[i];
    const float n = static_cast<float>(i);
    const float glow =
        0.30f +
        0.08f * std::sin(now.seconds * (0.7f + 0.13f * std::fmod(n, 5.0f)) +
                         n * 2.4f);
    ovals.push_back({b.x - 36, b.y - 36, 72, 72, 1, 0.62f, 0.25f, glow, 0});
    ovals.push_back({b.x - 5.5f, b.y - 7.5f, 11, 15, 1, 0.90f, 0.62f, 1, 1});
  }
  // Embers: each climbs, sways, shrinks and starts again on its own clock,
  // with a new path every time round.
  for (int i = 0; i < SPARKS; i++) {
    const float n = static_cast<float>(i);
    const float life = 2.6f + 2.2f * fraction(n * 0.618f);
    const float clock = now.seconds / life + n * 0.377f;
    const float age = fraction(clock);
    const float path = fraction(
        std::sin((std::floor(clock) + n * 7.0f) * 12.9898f) * 43758.547f);
    const float x = fireX + (path - 0.5f) * (60.0f + 230.0f * age) +
                    12.0f * std::sin(now.seconds * 2.3f + n * 1.9f) * age;
    const float y =
        fireY + 20 - 450.0f * age * (0.7f + 0.5f * fraction(path * 9.0f));
    const float r = (3.8f - 2.3f * age) * (0.7f + 0.6f * fraction(path * 5.0f));
    ovals.push_back({x - r, y - r * 1.4f, r * 2, r * 2.8f, 1, 0.68f, 0.30f,
                     std::min(age * 8.0f, 1.0f) * (1.0f - age), 1});
  }
  flushOvals(false);
}

// ---- Choosing a hero -------------------------------------------------------

// The light on the ground at the seat being chosen for.
void CampScene::drawPick() {
  if (now.picking <= 0.0f) return;
  const bool here = shown[now.glowSeat];
  const float x = here ? seated[now.glowSeat].x : places.seatX[now.glowSeat];
  const float y = here ? seated[now.glowSeat].y : places.seatY[now.glowSeat];
  blendLight();
  ovals.push_back({x - 230, y - 66, 460, 112, now.glow[0], now.glow[1],
                   now.glow[2], 0.62f * now.picking, 0});
  flushOvals(false);
  blendOver();
}

void CampScene::drawSeatGlow(const Figure &f) {
  if (now.picking <= 0.0f) return;
  const float m = 60.0f;  // room round the picture for the light
  const Camp::Rect in = rectOf(f);
  const Camp::Rect at{in.x - m, in.y - m, in.w + 2 * m, in.h + 2 * m};
  blendLight();
  use(haloProgram);
  sampler(TEX, textureOf(f.file + ".png"));
  set(PART, Camp::Rect{m / at.w, m / at.h, in.w / at.w, in.h / at.h});
  set(B, Rgba{now.glow[0], now.glow[1], now.glow[2], 0.85f * now.picking});
  quad(at);
  blendOver();
}

// ---- The finish ------------------------------------------------------------

void CampScene::drawFilm(const GLint *frame, GLuint screen) {
  const bool enlarge =
      frame[2] > FILM_MAX_W &&
      (finished.texture ||
       makeTarget(finished, PICTURE_PIXELS_W, PICTURE_PIXELS_H));
  if (enlarge) {
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, finished.buffer);
    glViewport(0, 0, finished.w, finished.h);
  } else {
    glBindFramebuffer(GL_FRAMEBUFFER, screen);
    glViewport(frame[0], frame[1], frame[2], frame[3]);
  }
  // A new piece of film 12 times a second.
  const float n = std::fmod(std::floor(now.seconds * FILM_FPS), 4096.0f);
  use(filmProgram);
  sampler(TEX, picture.texture);
  sampler(EXTRA, grain);
  set(SHIFT, (chance(n, 1) - 0.5f) * 0.9f, (chance(n, 2) - 0.5f) * 1.3f);
  set(GAIN, 1.0f + (chance(n, 5) - 0.5f) * 0.022f);
  set(SQUASH, 0.6f + chance(n, 40));
  set(GRAIN_AT, std::floor(chance(n, 7) * GRAIN_SIDE) / GRAIN_SIDE,
      std::floor(chance(n, 8) * GRAIN_SIDE) / GRAIN_SIDE);
  float specks[12];
  for (int i = 0; i < 3; i++) {
    const float k = static_cast<float>(i);
    specks[i * 4] = chance(n, 10 + k) * PICTURE_W;
    specks[i * 4 + 1] = chance(n, 20 + k) * PICTURE_H;
    specks[i * 4 + 2] = chance(n, 30 + k) >= 0.62f ? 1.0f : 0.0f;
    specks[i * 4 + 3] = i == 1 ? 0.10f : 0.86f;
  }
  glUniform4fv(current->at[SPECKS], 3, specks);
  quad({0, 0, PICTURE_W, PICTURE_H});
  if (!enlarge) return;

  glBindFramebuffer(GL_FRAMEBUFFER, screen);
  glViewport(frame[0], frame[1], frame[2], frame[3]);
  glEnable(GL_SCISSOR_TEST);
  glBindTexture(GL_TEXTURE_2D, finished.texture);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  use(flatProgram);
  sampler(TEX, finished.texture);
  set(PART, Camp::Rect{0, 1, 1, -1});
  set(B, Rgba{1, 1, 1, 1});
  quad({0, 0, PICTURE_W, PICTURE_H});
}
