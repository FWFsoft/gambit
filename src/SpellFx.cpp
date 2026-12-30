#include "SpellFx.h"

#include <imgui.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>

#include "Logger.h"
#include "OpenGLUtils.h"
#include "PresentationLayer.h"
#include "ShaderCompat.h"
#include "config/LookConfig.h"

namespace {

constexpr float TAU = 6.2831853f;
constexpr int NOISE_SIZE = 256;
// Shapes redraw 12 times a second, like cels; where they are stays smooth.
constexpr float CELS_PER_SECOND = 12.0f;
// The shader's clock wraps, so long sessions keep their precision.
constexpr float CLOCK_WRAP_SECONDS = 600.0f;

const char* vertexShader = GAMBIT_GLSL_VERSION R"(
layout(location = 0) in vec4 aPosUv;
layout(location = 1) in vec4 aLook;  // erosion, alpha, seed, extra
layout(location = 2) in vec4 aKind;  // kind, palette, additive
uniform vec4 uDisplay;  // left, top, width, height
uniform vec3 uView;     // zoom, shake
uniform vec2 uCamera;
out vec2 uv;
out vec4 P;
flat out vec4 M;
out vec2 W;
void main() {
    uv = aPosUv.zw;
    P = aLook;
    M = aKind;
    vec2 mid = uDisplay.xy + uDisplay.zw * 0.5;
    W = aPosUv.xy - mid + uCamera;
    vec2 p = (aPosUv.xy - mid) * uView.x + uView.yz;
    gl_Position = vec4(p.x / uDisplay.z * 2.0, -p.y / uDisplay.w * 2.0, 0.0, 1.0);
}
)";

// Every shape computes f, how far inside its torn edge a pixel is, then cuts
// it hard: no soft sprites. Colours are linear light; above 1 is hotter than
// white.
const char* fragmentShader = GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH R"(
in vec2 uv;
in vec4 P;
flat in vec4 M;
in vec2 W;
out vec4 FragColor;
uniform sampler2D uNoise;  // r soft, b ridges
uniform float uTime;
uniform float uHdr;  // 1: the scene keeps colour above 1

const vec3 INK = vec3(0.006, 0.005, 0.008);
// deep, mid, hot, core for each Palette
const vec3 PAL[32] = vec3[32](
    vec3(0.26, 0.055, 0.008), vec3(0.92, 0.30, 0.025), vec3(1.45, 0.80, 0.16), vec3(1.95, 1.65, 0.85),
    vec3(0.004, 0.010, 0.045), vec3(0.015, 0.075, 0.36), vec3(0.16, 0.70, 1.6), vec3(1.2, 1.8, 2.1),
    vec3(0.022, 0.018, 0.030), vec3(0.055, 0.048, 0.070), vec3(0.110, 0.098, 0.135), vec3(0.20, 0.18, 0.23),
    vec3(0.05, 0.06, 0.09), vec3(0.26, 0.32, 0.40), vec3(0.80, 0.92, 1.05), vec3(1.6, 1.7, 1.8),
    vec3(0.16, 0.012, 0.11), vec3(0.62, 0.07, 0.42), vec3(1.25, 0.36, 0.90), vec3(1.8, 1.25, 1.6),
    vec3(0.28, 0.10, 0.01), vec3(1.05, 0.55, 0.05), vec3(1.65, 1.20, 0.35), vec3(2.2, 2.0, 1.25),
    vec3(0.15, 0.006, 0.012), vec3(0.78, 0.03, 0.035), vec3(1.65, 0.26, 0.10), vec3(2.2, 1.25, 0.80),
    vec3(0.045, 0.001, 0.004), vec3(0.26, 0.004, 0.012), vec3(0.72, 0.015, 0.028), vec3(1.35, 0.16, 0.12));

vec4 tx(vec2 p) { return texture(uNoise, p); }
float cut(float v) {
    float w = fwidth(v) + 0.0015;
    return smoothstep(-w, w, v);
}
float h1(float n) { return fract(sin(mod(n, 971.0) * 127.1) * 43758.5); }
// Two scrolling noises multiplied, times two: it never visibly repeats.
float churn(vec2 q, vec2 s1, vec2 s2) {
    return clamp(tx(q + s1 * uTime).r * tx(q * 2.0 + s2 * uTime + 0.37).r * 2.0, 0.0, 1.4);
}
vec3 tone(int i) { return PAL[int(M.y) * 4 + i]; }
vec3 ramp(float v) {
    float w = fwidth(v) + 0.0015;
    vec3 r = mix(tone(0), tone(1), smoothstep(0.2 - w, 0.2 + w, v));
    r = mix(r, tone(2), smoothstep(0.46 - w, 0.46 + w, v));
    return mix(r, tone(3), smoothstep(0.83 - w, 0.83 + w, v));
}
// Distance to a tapered capsule.
float cap(vec2 p, vec2 a, vec2 b, float r0, float r1) {
    vec2 q = p - a, k = b - a;
    float h = clamp(dot(q, k) / dot(k, k), 0.0, 1.0);
    return length(q - k * h) - mix(r0, r1, h);
}
// The place on the other side of a rift. Fixed to the world, so shapes are
// windows onto it.
vec3 space() {
    vec3 c = vec3(0.0025, 0.004, 0.014);
    c += vec3(0.012, 0.035, 0.13) * smoothstep(0.5, 0.95, tx(W * vec2(0.0021, 0.0025) + uTime * 0.006).r);
    for (int i = 0; i < 2; i++) {
        float k = float(i);
        vec2 g = W * 0.021 * (1.0 + k * 0.9) + k * 3.7, c0 = floor(g);
        float h = h1(c0.x * 1.7 + c0.y * 31.3 + k * 9.0);
        vec2 o = vec2(h1(h * 91.0), h1(h * 37.0)) * 0.7 + 0.15, d = abs(fract(g) - o);
        float z = step(0.52, h) * (0.5 + 0.5 * sin(uTime * 5.0 + h * 60.0));
        c += vec3(0.45, 0.95, 2.1) * z *
             (smoothstep(0.10, 0.0, d.x + d.y) +
              0.55 * smoothstep(0.022, 0.0, min(d.x, d.y)) * smoothstep(0.30, 0.0, max(d.x, d.y)));
    }
    return c;
}

vec4 ring(float e, float s, float x) {
    float r = length(uv), a = atan(uv.y, uv.x) / 6.2831853;
    float n = tx(vec2(a * 3.0, r * 0.35 - uTime * 0.5 + s)).r * tx(vec2(a * 6.0 + 0.3, r * 0.5 - uTime * 0.8)).r * 2.0;
    float f = 1.0 - abs(r - (0.9 - x)) / x + (n - 0.5) * 1.5 - e;
    f = r > 0.99 ? -1.0 : f;
    return vec4(ramp(f * 0.82), cut(f));
}
vec4 blob(float e, float s, float x) {
    float r = length(uv) * 1.32;
    float n = churn(uv * 0.17 + vec2(s * 0.61, s * 0.23), vec2(0.02, 0.34), vec2(-0.03, 0.46));
    float f = min(1.0 - r + (n - 0.55) * 0.65 * (0.3 + r) - e, (1.31 - r) * 2.0);
    return vec4(x < 0.5 ? tone(0) * 0.16 : tone(int(x) - 1), cut(f));
}
vec4 star(float e, float s, float x) {
    float r = length(uv), a = atan(uv.y, uv.x) + s;
    float k = 0.10 + 0.9 * pow(abs(cos(a * x * 0.5)), 26.0) * (0.55 + 0.45 * h1(floor(a * x / 3.14159 + 0.5) + s * 9.0));
    float f = k * (1.0 - e) - r;
    return vec4(ramp(clamp(f * 3.2, 0.0, 1.0) + 0.25), cut(f));
}
vec4 rock(float e, float s, float x) {
    float a = atan(uv.y, uv.x) + x, k = floor(a / 1.0472);
    float R = mix(0.6 + 0.4 * h1(k + s * 7.0), 0.6 + 0.4 * h1(mod(k + 4.0, 6.0) - 3.0 + s * 7.0), fract(a / 1.0472));
    float f = R - length(uv);
    vec3 c = mix(vec3(0.05, 0.045, 0.07), vec3(0.20, 0.19, 0.27), step(0.05, -uv.x * 0.6 - uv.y * 0.8 + 0.12));
    c += tone(1) * 0.35 * step(0.1, uv.y + uv.x * 0.3) * (1.0 - e);
    return vec4(mix(INK, c, cut(f - 0.16)), cut(f));
}
vec2 cell(vec2 g) { return vec2(h1(dot(g, vec2(1.0, 57.0))), h1(dot(g, vec2(113.0, 7.0)))); }
vec4 crack(float e, float s, float x) {
    vec2 q = uv * 3.1 + s * 3.0, ip = floor(q), fp = fract(q), mr = vec2(0.0), mg = vec2(0.0);
    float md = 9.0, ed = 9.0;
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        vec2 g = vec2(i, j), r = g + cell(ip + g + 40.0) - fp;
        float d = dot(r, r);
        if (d < md) { md = d; mr = r; mg = g; }
    }
    for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) {
        vec2 g = mg + vec2(i, j), r = g + cell(ip + g + 40.0) - fp;
        if (dot(mr - r, mr - r) > 0.0001) ed = min(ed, dot(0.5 * (mr + r), normalize(r - mr)));
    }
    float r = length(uv), n = tx(uv * 0.5 + s).r;
    float w = 0.17 * (1.0 - r) * (1.0 - e) + (n - 0.5) * 0.05 - 0.012 - 0.1 * smoothstep(1.0 - e, 1.0, r);
    float f = (w - ed) * 7.0, a = cut(f) * step(r, 1.0);
    vec3 c = ramp(clamp(f * 1.1 * x + 0.1, 0.0, 1.0)) * mix(0.12, 1.0, x);
    float edge = cut(f + 0.35) * step(r, 1.0) * (1.0 - e);
    return vec4(mix(INK, c, a), max(a, edge * 0.8));
}
vec4 hole(float e, float s) {
    float r = length(uv), a = atan(uv.y, uv.x) / 6.2831853;
    float f = 0.9 - r + (tx(vec2(a * 2.0 + uTime * 0.12, r * 0.3 - uTime * 0.25 + s)).r - 0.5) * 0.34 - e;
    float rim = 1.0 - clamp(f / 0.17, 0.0, 1.0);
    return vec4(mix(space(), ramp(rim), cut(rim - 0.12)), cut(f));
}
vec4 hand(float e, float s, float c) {
    vec2 p = vec2(uv.x, -uv.y) * 1.08;
    float D = min(cap(p, vec2(0.02, -1.25), vec2(0.0, -0.42), 0.2, 0.17), cap(p, vec2(-0.13, -0.16), vec2(0.13, -0.16), 0.27, 0.25));
    D = min(D, cap(p, vec2(0.0, -0.5), vec2(0.0, -0.2), 0.17, 0.27));
    float line = 0.0;
    const float lw = 0.018;
    for (int i = 0; i < 5; i++) {
        float k = float(i), an, len, rr = i == 0 ? 0.078 : 0.092;
        vec2 b;
        if (i < 4) {
            b = vec2(-0.31 + 0.2 * k, 0.02 + 0.07 * sin((k + 0.6) * 0.9));
            an = (k - 1.35) * 0.24 * (1.0 - c * 0.75);
            len = i == 0 ? 0.30 : i == 3 ? 0.27 : 0.37;
        } else {
            b = vec2(0.30, -0.28);
            an = mix(1.05, -0.35, c);
            len = 0.30;
            rr = 0.095;
        }
        bool finger = i < 4;
        vec2 m = b + vec2(sin(an), cos(an)) * len * (1.0 - c * 0.45);
        float an2 = an + (finger ? (k - 1.4) * 0.12 * (1.0 - c) : -0.45 * (1.0 - c) - c * 1.2);
        vec2 d2 = vec2(sin(an2), cos(an2));
        vec2 m2 = m + d2 * len * 0.8 * (finger ? 1.0 - 1.75 * c : 1.0);
        vec2 tip = m2 + d2 * len * 0.75 * (finger ? 1.0 - 1.9 * c : 0.7);
        float f = min(cap(p, b, m, rr, rr * 0.92),
                      min(cap(p, m, m2, rr * 0.95, rr * 0.8), cap(p, m2, tip, rr * 0.78, mix(0.012, rr * 0.6, c))));
        if (f < 0.0) line = max(0.0, 1.0 - smoothstep(lw, lw * 2.2, -f));
        else if (D < 0.0) line = max(line, 1.0 - smoothstep(lw * 0.2, lw * 1.3, f));
        D = min(D, f);
    }
    float n = churn(p * vec2(0.32, 0.26) + s, vec2(0.0, -0.22), vec2(0.04, -0.34));
    float f = -D, rim = 1.0 - clamp(f / 0.13, 0.0, 1.0);
    vec3 col = mix(space(), tone(2), smoothstep(0.55, 0.62, rim));
    col = mix(col, tone(3), step(0.86, rim));
    col = mix(col, tone(2) * 0.8, line * 0.9);
    return vec4(col, cut(f) * cut(n + 0.25 - e * 1.5));
}
vec4 tiger(float e, float s, float x) {
    float v = uv.y, u = uv.x, av = abs(v);
    float n = tx(vec2(u * max(x, 6.0) * 0.10 - uTime * 0.5, v * 0.23 + s)).b;
    float f = (1.0 - av) + (n - 0.5) * 0.9 * (1.0 - u * 0.6) - pow(max(1.0 - u, 0.0), 2.2) * 1.25 - e;
    f -= smoothstep(0.97, 1.0, u) * 1.2;
    vec3 c = ramp(clamp(0.28 + u * 0.42 + (n - 0.5) * 0.5 - av * 0.12, 0.0, 0.95));
    if (x > 0.5) {  // his tattoo's stripes, in from both edges
        float c0 = u * x * 0.42 + (v > 0.0 ? 0.0 : 0.5) + av * 0.55;
        float w = (0.17 + 0.17 * h1(floor(c0) + s * 13.0)) * smoothstep(-0.12, 0.5, av);
        c = mix(c, INK, cut((w - abs(fract(c0) - 0.5) * 0.8) * smoothstep(0.0, 0.12, u)));
    }
    return vec4(mix(INK, c, cut(f - 0.11)), cut(f));
}
// A blast along a strip (the strip is the shape): solid to its inked edges,
// deep at the root and hottest at its curved front, which outlives the root.
// Shapes on twos. x: his tattoo's stripes, in from the edges (0 for none).
vec4 cone(float e, float s, float x) {
    float u = clamp(uv.x, 0.0, 1.0), v = uv.y, av = abs(v);
    float t = uTime;
    float n = clamp(tx(vec2(u * 0.9 - t * 0.7, v * 0.35 + s)).r *
                    tx(vec2(u * 1.8 - t * 1.1 + 0.37, v * 0.7 + s)).r * 2.0, 0.0, 1.4);
    float front = 1.0 - 0.1 * av * av;
    // It burns out like fire: holes open through the noise everywhere, the
    // root a little first, and the edges stay put (it never shrinks to a line).
    float ee = max(e, 0.0);
    float tongues = tx(vec2(u * 1.3 - t * 0.9, v * 0.5 + s * 1.7)).b;
    float f = min((1.0 - av) * 5.0, 1.0) + (n - 0.5) * (0.35 + 1.3 * ee) +
              (tongues - 0.5) * 0.6 * ee - min(e, 0.0) - ee * 1.45;
    f -= smoothstep(front - 0.04, front, u) * 2.0;
    f -= (1.0 - smoothstep(0.0, 0.08, u)) * 0.8;
    float val = 0.16 + 0.42 * u + (n - 0.5) * 0.35 + 0.30 * smoothstep(0.72, 0.92, av) +
                0.45 * smoothstep(front - 0.2, front - 0.05, u) - 0.45 * ee;
    vec3 c = ramp(clamp(val, 0.0, 0.97));
    if (x > 0.5) {
        float c0 = u * x * 0.5 + av * 0.6 + (v > 0.0 ? 0.0 : 0.5);
        float w = (0.13 + 0.13 * h1(floor(c0) + s * 13.0)) * smoothstep(0.2, 0.65, av);
        c = mix(c, INK, cut(w - abs(fract(c0) - 0.5) * 0.8) * (1.0 - smoothstep(front - 0.2, front - 0.1, u)));
    }
    return vec4(mix(INK, c, cut(f - 0.1)), cut(f));
}
vec4 brush(float e, float s, float x) {
    float u = uv.x * 0.5 + 0.5, n = tx(vec2(u * 0.35 + s, uv.y * 0.55 + s * 1.7)).b;
    float f = pow(max(u, 0.0), 0.55) * pow(max(1.0 - u, 0.0), 0.9) * 2.05 - abs(uv.y) + (n - 0.5) * 0.65 * (1.0 - u * 0.3) - e;
    return vec4(x < -0.5 ? INK : tone(int(x)), cut(f));
}
// Sound: a smooth line that hums. It thins as it goes, and never tears.
vec4 wave(float e, float s, float x) {
    float r = length(uv), a = atan(uv.y, uv.x);
    float hum = 0.006 * (1.0 - e) * sin(a * 18.0 + s * 9.0) * sin(uTime * 47.0 + s * 5.0);
    float f = x * (1.0 - e) - abs(r - 0.93 + x + hum);
    return vec4(tone(f > x * 0.35 * (1.0 - e) ? 3 : 2), cut(f));
}
vec4 wrap(float e, float s, float x) {
    float n = tx(vec2(uv.x * x * 0.13, uv.y * 0.2 + s)).r;
    float f = 1.0 - abs(uv.y) - e - (1.0 - smoothstep(0.0, 0.25, uv.x)) * n * 1.4;
    float weave = step(0.80, fract(uv.x * x * 0.8 + uv.y * 0.35));
    vec3 c = mix(vec3(0.90, 0.84, 0.74), vec3(0.42, 0.38, 0.40), weave * 0.8 + step(0.3, -uv.y) * 0.25);
    return vec4(mix(INK, c, cut(f - 0.26)), cut(f));
}
void main() {
    int k = int(M.x + 0.5);
    float e = P.x, s = P.z, x = P.w;
    vec4 c;
    if (k == 0) c = ring(e, s, x);
    else if (k == 1) c = blob(e, s, x);
    else if (k == 2) c = star(e, s, x);
    else if (k == 3) { float r = max(0.0, 1.0 - length(uv)); c = vec4(tone(1), r * r * r); }
    else if (k == 4) { float f = 1.0 - abs(uv.x) - abs(uv.y); c = vec4(ramp(clamp(f * 0.8 + x, 0.0, 1.0)), cut(f)); }
    else if (k == 5) c = rock(e, s, x);
    else if (k == 6) c = crack(e, s, x);
    else if (k == 7) c = hole(e, s);
    else if (k == 8) c = hand(e, s, x);
    else if (k == 9) c = tiger(e, s, x);
    else if (k == 10) c = brush(e, s, x);
    else if (k == 11) c = wrap(e, s, x);
    else if (k == 12) c = wave(e, s, x);
    else c = cone(e, s, x);
    float a = c.a * P.y;
    if (a < 0.004) discard;
    // Hotter than white burns toward white, then to screen colour. With a
    // float scene the heat is kept, so the glow sees it, and the burn
    // happens in PresentationLayer's composite (same numbers, LookConfig).
    float m = max(c.r, max(c.g, c.b));
    if (uHdr < 0.5 && m > 1.0) c.rgb = mix(c.rgb / m, vec3(1.0), smoothstep(1.4, 4.0, m) * 0.85);
    FragColor = vec4(pow(c.rgb, vec3(0.4545)) * a, a * (1.0 - M.z));
}
)";

float valueNoise(float x, float y, int period, float seed) {
  const int i = static_cast<int>(std::floor(x)),
            j = static_cast<int>(std::floor(y));
  const float f = x - i, g = y - j;
  const float a = f * f * (3 - 2 * f), b = g * g * (3 - 2 * g);
  auto at = [&](int u, int v) {
    return SpellFx::hash((u % period) * 1.31f + (v % period) * 57.7f + seed);
  };
  auto mix = [](float p, float q, float t) { return p + (q - p) * t; };
  return mix(mix(at(i, j), at(i + 1, j), a),
             mix(at(i, j + 1), at(i + 1, j + 1), a), b);
}

// Stretches the middle 98% of the values over 0..1.
void normalize(std::vector<float>& values) {
  std::vector<float> sorted = values;
  std::sort(sorted.begin(), sorted.end());
  const float low = sorted[sorted.size() / 100];
  const float high = sorted[sorted.size() * 99 / 100];
  assert(high > low);
  for (float& v : values) {
    v = std::clamp((v - low) / (high - low), 0.0f, 1.0f);
  }
}

}  // namespace

float SpellFx::hash(float n) {
  const float s = std::sin(n * 127.1f + 11.7f) * 43758.5453f;
  return s - std::floor(s);
}

SpellFx::SpellFx() {
  program = OpenGLUtils::createShaderProgram(vertexShader, fragmentShader);
  uDisplay = glGetUniformLocation(program, "uDisplay");
  uView = glGetUniformLocation(program, "uView");
  uCamera = glGetUniformLocation(program, "uCamera");
  uTime = glGetUniformLocation(program, "uTime");
  glUseProgram(program);
  glUniform1i(glGetUniformLocation(program, "uNoise"), 0);
  glUseProgram(0);

  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  static_assert(sizeof(Vertex) == 12 * sizeof(float), "three vec4s");
  for (int i = 0; i < 3; i++) {
    glEnableVertexAttribArray(i);
    glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(i * 4 * sizeof(float)));
  }
  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  createNoise();
  OpenGLUtils::checkGLError("SpellFx::SpellFx");
  Logger::info("SpellFx initialized");
}

SpellFx::~SpellFx() {
  glDeleteTextures(1, &noise);
  glDeleteBuffers(1, &vbo);
  glDeleteVertexArrays(1, &vao);
  glDeleteProgram(program);
}

// Tileable: r soft fractal noise, b its ridges.
void SpellFx::createNoise() {
  const int n = NOISE_SIZE;
  std::vector<float> soft(n * n), ridges(n * n);
  for (int y = 0; y < n; y++) {
    for (int x = 0; x < n; x++) {
      float sum = 0.0f, ridge = 0.0f, weight = 0.5f;
      for (int octave = 0; octave < 4; octave++) {
        const int period = 6 << octave;
        const float v =
            valueNoise(static_cast<float>(x) / n * period,
                       static_cast<float>(y) / n * period, period, octave * 9);
        sum += v * weight;
        ridge += (1.0f - std::abs(v * 2.0f - 1.0f)) * weight;
        weight *= 0.5f;
      }
      soft[y * n + x] = sum;
      ridges[y * n + x] = ridge;
    }
  }
  normalize(soft);
  normalize(ridges);
  std::vector<uint8_t> pixels(n * n * 4, 255);
  for (int i = 0; i < n * n; i++) {
    pixels[i * 4] = static_cast<uint8_t>((0.22f + 0.78f * soft[i]) * 255.0f);
    pixels[i * 4 + 2] = static_cast<uint8_t>(ridges[i] * 255.0f);
  }
  glGenTextures(1, &noise);
  glBindTexture(GL_TEXTURE_2D, noise);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               pixels.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  glBindTexture(GL_TEXTURE_2D, 0);
}

void SpellFx::begin(float cameraX, float cameraY, float now) {
  vertices.clear();
  coverList.clear();
  alphaScale = 1.0f;
  flushed = 0;
  uploaded = false;
  camera[0] = cameraX;
  camera[1] = cameraY;
  seconds = std::floor(std::fmod(now, CLOCK_WRAP_SECONDS) * CELS_PER_SECOND) /
            CELS_PER_SECOND;
}

void SpellFx::setView(float zoom, float shakeX, float shakeY) {
  assert(zoom > 0.0f);
  view[0] = zoom;
  view[1] = shakeX;
  view[2] = shakeY;
}

void SpellFx::flush(ImDrawList* dl, bool emissive) {
  assert(dl);
  if (flushed == vertices.size()) return;
  Range range{this, static_cast<GLsizei>(flushed),
              static_cast<GLsizei>(vertices.size() - flushed), emissive};
  Cover cover{1e9f, 1e9f, -1e9f, -1e9f};
  for (size_t i = flushed; i < vertices.size(); i++) {
    const Vertex& v = vertices[i];
    // Only what covers: soft added light and faint shapes do not hide a body.
    if (v.additive > 0.5f || v.alpha < 0.35f || v.kind == float(Kind::Glow))
      continue;
    cover.x0 = std::min(cover.x0, v.x), cover.y0 = std::min(cover.y0, v.y);
    cover.x1 = std::max(cover.x1, v.x), cover.y1 = std::max(cover.y1, v.y);
  }
  if (cover.x1 > cover.x0) coverList.push_back(cover);
  flushed = vertices.size();
  dl->AddCallback(drawCallback, &range, sizeof(range));
  dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
  if (emissive) {
    dl->AddCallback([](const ImDrawList*,
                       const ImDrawCmd*) { PresentationLayer::blendGlow(); },
                    nullptr);
  }
}

void SpellFx::drawCallback(const ImDrawList*, const ImDrawCmd* cmd) {
  const Range* range = static_cast<const Range*>(cmd->UserCallbackData);
  assert(range && range->self);
  range->self->draw(*range);
}

void SpellFx::draw(const Range& range) {
  assert(range.first + range.count <= static_cast<GLsizei>(vertices.size()));
  const ImDrawData* data = ImGui::GetDrawData();
  assert(data && data->DisplaySize.x > 0.0f && data->DisplaySize.y > 0.0f);
  glDisable(GL_SCISSOR_TEST);
  glEnable(GL_BLEND);
  // Premultiplied colour. The scene's alpha is the emissive mask: how much of
  // a bright shape counts as light.
  glBlendColor(0.0f, 0.0f, 0.0f, Config::Look::SPELL_EMISSIVE);
  glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA,
                      range.emissive ? GL_CONSTANT_ALPHA : GL_ONE,
                      GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(program);
  glUniform4f(uDisplay, data->DisplayPos.x, data->DisplayPos.y,
              data->DisplaySize.x, data->DisplaySize.y);
  glUniform3fv(uView, 1, view);
  glUniform2fv(uCamera, 1, camera);
  glUniform1f(uTime, seconds);
  glUniform1f(glGetUniformLocation(program, "uHdr"),
              PresentationLayer::hdr() ? 1.0f : 0.0f);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, noise);
  glBindVertexArray(vao);
  if (!uploaded) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex),
                 vertices.data(), GL_STREAM_DRAW);
    uploaded = true;
  }
  glDrawArrays(GL_TRIANGLES, range.first, range.count);
  OpenGLUtils::checkGLError("SpellFx::draw");
}

// ---------------------------------------------------------------------------
// Shapes
// ---------------------------------------------------------------------------

void SpellFx::coreTone(Palette palette, float rgb[3]) {
  // Keep in step with PAL in the shader above (the fourth tone of each).
  static const float CORE[8][3] = {
      {1.95f, 1.65f, 0.85f}, {1.2f, 1.8f, 2.1f},   {0.20f, 0.18f, 0.23f},
      {1.6f, 1.7f, 1.8f},    {1.8f, 1.25f, 1.6f},  {2.2f, 2.0f, 1.25f},
      {2.2f, 1.25f, 0.80f},  {1.35f, 0.16f, 0.12f}};
  const int i = static_cast<int>(palette);
  assert(i >= 0 && i < 8);
  for (int c = 0; c < 3; c++) rgb[c] = CORE[i][c];
}

void SpellFx::push(float x, float y, float u, float v, Kind kind,
                   Palette palette, const Look& o) {
  assert(std::isfinite(x) && std::isfinite(y));
  vertices.push_back({x, y, u, v, o.erosion, o.alpha * alphaScale, o.seed,
                      o.extra,
                      static_cast<float>(kind), static_cast<float>(palette),
                      o.additive, 0.0f});
}

void SpellFx::quad(float x, float y, float w, float h, float angle, Kind kind,
                   Palette palette, const Look& o) {
  const float c = std::cos(angle), s = std::sin(angle);
  auto corner = [&](float u, float v) {
    push(x + u * w * c - v * h * s, y + u * w * s + v * h * c, u, v, kind,
         palette, o);
  };
  corner(-1, -1), corner(1, -1), corner(1, 1);
  corner(-1, -1), corner(1, 1), corner(-1, 1);
}

void SpellFx::standing(float x, float y, float w, float h, float floorY,
                       Kind kind, Palette palette, const Look& o) {
  assert(h > 0.0f);
  const float low = std::min(1.0f, (floorY - y) / h);
  if (low <= -1.0f) return;  // all of it is under the floor
  auto corner = [&](float u, float v) {
    push(x + u * w, y + v * h, u, v, kind, palette, o);
  };
  corner(-1, -1), corner(1, -1), corner(1, low);
  corner(-1, -1), corner(1, low), corner(-1, low);
}

void SpellFx::ground(float x, float y, float radius, Kind kind, Palette palette,
                     const Look& o) {
  quad(x, y, radius, radius * 0.5f, 0.0f, kind, palette, o);
}

void SpellFx::strip(const std::vector<Point>& points,
                    const std::vector<float>& halfWidth, Kind kind,
                    Palette palette, const Look& o, float from, float to) {
  assert(points.size() == halfWidth.size());
  const int n = static_cast<int>(points.size());
  if (n < 2) return;
  struct Edge {
    Point left, right;
    float u;
  };
  auto edge = [&](int i) {
    const Point a = points[std::max(0, i - 1)],
                b = points[std::min(n - 1, i + 1)];
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float inv = 1.0f / std::max(0.001f, std::hypot(dx, dy));
    const float nx = -dy * inv * halfWidth[i], ny = dx * inv * halfWidth[i];
    return Edge{{points[i].x + nx, points[i].y + ny},
                {points[i].x - nx, points[i].y - ny},
                from + (to - from) * i / (n - 1)};
  };
  Edge a = edge(0);
  for (int i = 1; i < n; i++) {
    const Edge b = edge(i);
    push(a.left.x, a.left.y, a.u, 1, kind, palette, o);
    push(a.right.x, a.right.y, a.u, -1, kind, palette, o);
    push(b.right.x, b.right.y, b.u, -1, kind, palette, o);
    push(a.left.x, a.left.y, a.u, 1, kind, palette, o);
    push(b.right.x, b.right.y, b.u, -1, kind, palette, o);
    push(b.left.x, b.left.y, b.u, 1, kind, palette, o);
    a = b;
  }
}

void SpellFx::burst(float x, float y, int count, Palette palette, float length,
                    float inner, float width, float tone, float erosion,
                    float seed, float dir, float arc) {
  for (int i = 0; i < count; i++) {
    const float a = dir + ((i + 0.5f) / count - 0.5f) * arc +
                    (hash(i + seed) - 0.5f) * 0.3f;
    const float half = length * (0.45f + 0.75f * hash(i * 3 + seed)) * 0.5f;
    Look o;
    o.erosion = erosion;
    o.seed = i * 0.31f + seed;
    o.extra = tone;
    quad(x + std::cos(a) * (inner + half), y + std::sin(a) * (inner + half),
         half, half * 2.0f * width, a, Kind::Brush, palette, o);
  }
}

void SpellFx::puffs(const std::vector<Puff>& list, Palette palette,
                    float alpha) {
  static const float SIZE[5] = {1.12f, 1.0f, 0.84f, 0.66f, 0.46f};
  static const float EAT[5] = {0.0f, 0.0f, 0.05f, 0.16f, 0.30f};
  for (int tone = 0; tone < 5; tone++) {
    for (const Puff& p : list) {
      Look o;
      o.erosion = p.erosion + EAT[tone];
      if (o.erosion > 1.15f) continue;
      o.alpha = alpha;
      o.seed = p.seed;
      o.extra = static_cast<float>(tone);
      const float r = p.radius * 1.32f * SIZE[tone];
      const float lit = tone * 0.10f * p.radius;  // lighter tones up and left
      quad(p.x - lit * 0.55f, p.y - lit * 0.8f, r, r, 0.0f, Kind::Blob, palette,
           o);
    }
  }
}

void SpellFx::sparks(float age, int count, float x, float y, Palette palette,
                     float dir, float arc, float speed, float life,
                     float gravity, float seed) {
  constexpr float DRAG = 3.0f;
  for (int i = 0; i < count; i++) {
    const float s = i * 3.7f + seed;
    const float u = age / (life * (0.5f + 0.5f * hash(s)));
    if (u < 0.0f || u > 1.0f) continue;
    const float a = dir + (hash(s + 1) - 0.5f) * arc;
    const float v = speed * (0.35f + 0.65f * hash(s + 2));
    const float slow = std::exp(-DRAG * age), d = v * (1.0f - slow) / DRAG;
    const float vx = std::cos(a) * v * slow,
                vy = std::sin(a) * v * slow + gravity * age;
    Look o;
    o.extra = 0.75f * (1.0f - u) + 0.1f;
    o.additive = 0.6f;
    quad(x + std::cos(a) * d, y + std::sin(a) * d + gravity * age * age * 0.5f,
         std::min(30.0f, 3.0f + std::hypot(vx, vy) * 0.04f),
         2.2f * (1.0f - u) + 0.5f, std::atan2(vy, vx), Kind::Spark, palette, o);
  }
}
