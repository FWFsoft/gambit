#include "PresentationLayer.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "Letterbox.h"
#include "LiveHero.h"
#include "Logger.h"
#include "ImpactFrame.h"
#include "LookStudy.h"
#include "OpenGLUtils.h"
#include "ShaderCompat.h"
#include "config/LookConfig.h"
#include "imgui.h"

namespace Look = Config::Look;

namespace {

// One triangle that covers the screen; no vertex buffer needed.
const char *fullscreenVertexShader = GAMBIT_GLSL_VERSION
    R"(
out vec2 vUv;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Light pools: additive radial falloff, (1 - d)^2 as in the style frame.
const char *poolVertexShader = GAMBIT_GLSL_VERSION
    R"(
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aUv;
layout (location = 2) in vec3 aColor;
out vec2 vUv;
out vec3 vColor;
void main() {
    vUv = aUv;
    vColor = aColor;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

const char *poolFragmentShader = GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    R"(
in vec2 vUv;
in vec3 vColor;
out vec4 FragColor;
void main() {
    float f = clamp(1.0 - length(vUv), 0.0, 1.0);
    FragColor = vec4(vColor * f * f, 1.0);
}
)";

// Bloom source: what was drawn as light (scene alpha is the emissive mask),
// box-filtered down, with a soft threshold.
const char *brightFragmentShader =
    GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    R"(
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D scene;
uniform vec2 texel;
uniform vec2 threshold;  // x = threshold, y = knee
// 1: the halo's source, only what is brighter than white (the float
// target keeps it), unthresholded.
uniform float excess;
vec3 tap(vec2 offset) {
    vec4 s = texture(scene, vUv + offset * texel);
    vec3 c = min(s.rgb, vec3(6.0));
    if (excess > 0.5) return max(c - vec3(1.0), vec3(0.0));
    // Coverage squared: outlines and cores glow, big faint fills do not.
    return c * s.a * s.a;
}
void main() {
    vec3 e = (tap(vec2(-1.0, -1.0)) + tap(vec2(1.0, -1.0)) +
              tap(vec2(-1.0, 1.0)) + tap(vec2(1.0, 1.0))) * 0.25;
    if (excess < 0.5) {
        float peak = max(e.r, max(e.g, e.b));
        e *= smoothstep(threshold.x, threshold.x + threshold.y, peak);
    }
    FragColor = vec4(e, 1.0);
}
)";

// Separable 9-tap gaussian in 5 bilinear samples.
const char *blurFragmentShader = GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    R"(
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D image;
uniform vec2 stride;
void main() {
    vec3 c = texture(image, vUv).rgb * 0.2270270;
    c += (texture(image, vUv + stride * 1.3846154).rgb +
          texture(image, vUv - stride * 1.3846154).rgb) * 0.3162162;
    c += (texture(image, vUv + stride * 3.2307692).rgb +
          texture(image, vUv - stride * 3.2307692).rgb) * 0.0702703;
    FragColor = vec4(c, 1.0);
}
)";

// Scene + bloom, vignette, grade (styleframe.py: grade()).
const char *compositeFragmentShader =
    GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    R"(
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D scene;
uniform sampler2D bloomNear;
uniform sampler2D bloomWide;
uniform sampler2D bloomHalo;
uniform vec2 bloomGain;  // near, wide
uniform vec4 halo;       // gain, warmth, 0, 0
uniform vec3 haloWarm;   // the warm tint (film halation)
uniform vec3 burn;       // from, to, amount: hotter than white burns to white
uniform float glowOn;    // 0 during an impact frame
uniform vec4 grade;      // shoulder, gain, gamma, saturation
uniform vec3 vignette;   // amount, start, power
// LookStudy "air": drifting dust lit by the light pools, and a grade per
// place. Study only.
uniform float air;        // 0 off, 1 on
uniform vec4 airCamera;   // camera x, y, world pixels across, down
uniform vec4 airPlace;    // the place's colour, seconds
uniform sampler2D lightMap;
float hash21(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1, 0)), f.x),
               mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p) {
    return vnoise(p) * 0.5 + vnoise(p * 2.03 + 7.1) * 0.3 + vnoise(p * 4.1 + 3.7) * 0.2;
}
void main() {
    vec3 c = texture(scene, vUv).rgb;
    // Hotter than white burns toward white (only effects get there).
    // The scene holds gamma-encoded colour; the burn is SpellFx's, in
    // linear light.
    float hot = max(c.r, max(c.g, c.b));
    if (hot > 1.0) {
        vec3 l = pow(c, vec3(2.2));
        float m = max(l.r, max(l.g, l.b));
        l = mix(l / m, vec3(1.0), smoothstep(burn.x, burn.y, m) * burn.z);
        c = pow(l, vec3(0.4545));
    }
    if (air > 0.5) {
        vec2 wp = airCamera.xy + vec2(vUv.x - 0.5, 0.5 - vUv.y) * airCamera.zw;
        vec2 p = wp * vec2(0.0022, 0.0044);
        float t = airPlace.w;
        vec2 warp = vec2(fbm(p + t * 0.03), fbm(p + 9.2 - t * 0.025));
        float d = fbm(p * 1.3 + warp * 1.6 + vec2(t * 0.05, 0.0));
        d = smoothstep(0.38, 0.78, d);
        vec3 light = texture(lightMap, vUv).rgb;
        vec3 dust = airPlace.rgb * 0.020 + light * 0.13;
        // Thin over anything bright: heroes, telegraphs and effects stay clean.
        float lum = max(c.r, max(c.g, c.b));
        c += dust * d * (1.0 - smoothstep(0.18, 0.55, lum));
        // The place's grade: its colour in the lights, its opposite, faintly,
        // in the darks.
        vec3 place = airPlace.rgb / max(0.001, max(airPlace.r, max(airPlace.g, airPlace.b)));
        c *= mix(vec3(1.0), place * 1.18, 0.34 * (1.0 - smoothstep(0.35, 0.8, lum)));
        c += (vec3(1.0) - place) * vec3(0.016, 0.014, 0.030) + vec3(0.0, 0.002, 0.006);
    }
    c += texture(bloomNear, vUv).rgb * bloomGain.x * glowOn;
    c += texture(bloomWide, vUv).rgb * bloomGain.y * glowOn;
    // The third, widest glow, warm at its edge (the playbook's backlit cel).
    vec3 h = texture(bloomHalo, vUv).rgb;
    c += (h * halo.x + haloWarm * dot(h, vec3(0.4, 0.4, 0.2)) * halo.y) * glowOn;
    float edge = length((vUv - 0.5) * 2.0);
    c *= 1.0 - vignette.x * pow(clamp(edge - vignette.y, 0.0, 1.0), vignette.z);
    c = c / (1.0 + c * grade.x) * grade.y;
    c = pow(clamp(c, 0.0, 1.0), vec3(grade.z));
    float lum = (c.r + c.g + c.b) / 3.0;
    c = vec3(lum) + (c - vec3(lum)) * grade.w;
    FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

constexpr int POOL_VERTEX_FLOATS = 7; // ndc xy, uv, rgb
constexpr int POOL_VERTICES = 6;
constexpr int BLOB_SIZE = 64;

void setStandardBlend() {
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

} // namespace

static bool probeFloatTarget();

PresentationLayer::PresentationLayer() {
  static_assert(Look::LIGHT_MAP_DIVISOR >= 1, "light map divisor");
  static_assert(Look::BLOOM_WIDE_DIVISOR >= Look::BLOOM_NEAR_DIVISOR,
                "the wide bloom is the smaller target");
  static_assert(Look::LIGHT_RANGE > 0.0f, "light range");
  static_assert(Look::KEY_LIGHT_Z > 0.0f, "the key light is above the ground");

  poolProgram =
      OpenGLUtils::createShaderProgram(poolVertexShader, poolFragmentShader);
  brightProgram = OpenGLUtils::createShaderProgram(fullscreenVertexShader,
                                                   brightFragmentShader);
  blurProgram = OpenGLUtils::createShaderProgram(fullscreenVertexShader,
                                                 blurFragmentShader);
  compositeProgram = OpenGLUtils::createShaderProgram(fullscreenVertexShader,
                                                      compositeFragmentShader);

  // The look's strengths are compile-time constants: set them once.
  glUseProgram(brightProgram);
  glUniform1i(glGetUniformLocation(brightProgram, "scene"), 0);
  brightExcess = glGetUniformLocation(brightProgram, "excess");
  glUniform2f(glGetUniformLocation(brightProgram, "threshold"),
              Look::BLOOM_THRESHOLD, Look::BLOOM_KNEE);
  brightTexel = glGetUniformLocation(brightProgram, "texel");

  glUseProgram(blurProgram);
  glUniform1i(glGetUniformLocation(blurProgram, "image"), 0);
  blurStep = glGetUniformLocation(blurProgram, "stride");

  glUseProgram(compositeProgram);
  glUniform1i(glGetUniformLocation(compositeProgram, "scene"), 0);
  glUniform1i(glGetUniformLocation(compositeProgram, "bloomNear"), 1);
  glUniform1i(glGetUniformLocation(compositeProgram, "bloomWide"), 2);
  glUniform1i(glGetUniformLocation(compositeProgram, "bloomHalo"), 4);
  glUniform4f(glGetUniformLocation(compositeProgram, "halo"),
              Look::BLOOM_GAIN_HALO, Look::HALO_WARMTH, 0.0f, 0.0f);
  glUniform3f(glGetUniformLocation(compositeProgram, "haloWarm"),
              Look::HALO_WARM_R, Look::HALO_WARM_G, Look::HALO_WARM_B);
  glUniform3f(glGetUniformLocation(compositeProgram, "burn"), Look::BURN_FROM,
              Look::BURN_TO, Look::BURN_AMOUNT);
  compositeGlowOn = glGetUniformLocation(compositeProgram, "glowOn");
  glUniform2f(glGetUniformLocation(compositeProgram, "bloomGain"),
              Look::BLOOM_GAIN_NEAR, Look::BLOOM_GAIN_WIDE);
  glUniform4f(glGetUniformLocation(compositeProgram, "grade"),
              Look::GRADE_SHOULDER, Look::GRADE_GAIN, Look::GRADE_GAMMA,
              Look::GRADE_SATURATION);
  glUniform3f(glGetUniformLocation(compositeProgram, "vignette"),
              Look::SCENE_VIGNETTE, Look::FLOOR_VIGNETTE_START,
              Look::FLOOR_VIGNETTE_POWER);
  glUniform1i(glGetUniformLocation(compositeProgram, "lightMap"), 3);
  glUniform1f(glGetUniformLocation(compositeProgram, "air"),
              LookStudy::on("air") ? 1.0f : 0.0f);
  glUseProgram(0);

  glGenVertexArrays(1, &fullscreenVAO);

  glGenVertexArrays(1, &poolVAO);
  glGenBuffers(1, &poolVBO);
  glBindVertexArray(poolVAO);
  glBindBuffer(GL_ARRAY_BUFFER, poolVBO);
  glBufferData(GL_ARRAY_BUFFER,
               sizeof(float) * POOL_VERTEX_FLOATS * POOL_VERTICES *
                   Look::MAX_LIGHT_POOLS,
               nullptr, GL_DYNAMIC_DRAW);
  const GLsizei stride = POOL_VERTEX_FLOATS * sizeof(float);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, (void *)0);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                        (void *)(2 * sizeof(float)));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride,
                        (void *)(4 * sizeof(float)));
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindVertexArray(0);

  pools.reserve(Look::MAX_LIGHT_POOLS);
  poolVertices.reserve(POOL_VERTEX_FLOATS * POOL_VERTICES *
                       Look::MAX_LIGHT_POOLS);

  createBlobTexture();

  // GAMBIT_LOOK_8BIT=1: the old 8-bit scene, for side-by-side comparisons.
  const char *old = std::getenv("GAMBIT_LOOK_8BIT");
  floatTargets = !(old && old[0] == '1') && probeFloatTarget();
  Logger::info(floatTargets
                   ? "PresentationLayer: 16-bit float scene (effects keep heat)"
                   : "PresentationLayer: 8-bit scene (no float targets here)");

  // Targets match the framebuffer the window was created with; beginScene
  // rebuilds them if that ever changes.
  GLint viewport[4] = {0, 0, 0, 0};
  glGetIntegerv(GL_VIEWPORT, viewport);
  ensureTargets(viewport[2], viewport[3]);

  OpenGLUtils::checkGLError("PresentationLayer::PresentationLayer");
  Logger::info("PresentationLayer initialized (" + std::to_string(width) + "x" +
               std::to_string(height) + ")");
}

PresentationLayer::~PresentationLayer() {
  destroyTarget(scene);
  destroyTarget(lightMap);
  destroyTarget(bloomNear);
  destroyTarget(bloomNearTmp);
  destroyTarget(bloomWide);
  destroyTarget(bloomWideTmp);
  destroyTarget(bloomHalo);
  destroyTarget(bloomHaloTmp);
  destroyTarget(graded);
  glDeleteTextures(1, &blobTexture);
  glDeleteVertexArrays(1, &fullscreenVAO);
  glDeleteVertexArrays(1, &poolVAO);
  glDeleteBuffers(1, &poolVBO);
  glDeleteProgram(poolProgram);
  glDeleteProgram(brightProgram);
  glDeleteProgram(blurProgram);
  glDeleteProgram(compositeProgram);
}

bool PresentationLayer::floatTargets = false;

// Can this GL draw into a 16-bit float texture? (Desktop GL 3.3: yes;
// WebGL 2: only with EXT_color_buffer_float.)
static bool probeFloatTarget() {
  while (glGetError() != GL_NO_ERROR) {
  }
  GLuint tex = 0, fbo = 0;
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, 4, 4, 0, GL_RGBA, GL_HALF_FLOAT,
               nullptr);
  glGenFramebuffers(1, &fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         tex, 0);
  const bool ok = glGetError() == GL_NO_ERROR &&
                  glCheckFramebufferStatus(GL_FRAMEBUFFER) ==
                      GL_FRAMEBUFFER_COMPLETE;
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glDeleteFramebuffers(1, &fbo);
  glDeleteTextures(1, &tex);
  while (glGetError() != GL_NO_ERROR) {
  }
  return ok;
}

void PresentationLayer::createTarget(Target &target, int w, int h) {
  assert(w > 0 && h > 0);
  assert(target.fbo == 0 && target.texture == 0);
  target.w = w;
  target.h = h;
  glGenTextures(1, &target.texture);
  glBindTexture(GL_TEXTURE_2D, target.texture);
  if (floatTargets) {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT,
                 nullptr);
  } else {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, nullptr);
  }
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);

  glGenFramebuffers(1, &target.fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         target.texture, 0);
  GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  assert(status == GL_FRAMEBUFFER_COMPLETE &&
         "presentation target is not renderable");
  (void)status;
  glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PresentationLayer::destroyTarget(Target &target) {
  if (target.fbo != 0)
    glDeleteFramebuffers(1, &target.fbo);
  if (target.texture != 0)
    glDeleteTextures(1, &target.texture);
  target = Target{};
}

void PresentationLayer::ensureTargets(int w, int h) {
  assert(w > 0 && h > 0 && "presentation layer needs a real framebuffer size");
  if (w == width && h == height)
    return;
  assert(!open && "cannot resize while a scene is open");
  width = w;
  height = h;
  destroyTarget(scene);
  destroyTarget(lightMap);
  destroyTarget(bloomNear);
  destroyTarget(bloomNearTmp);
  destroyTarget(bloomWide);
  destroyTarget(bloomWideTmp);
  destroyTarget(bloomHalo);
  destroyTarget(bloomHaloTmp);
  destroyTarget(graded);
  auto part = [](int size, int divisor) { return std::max(1, size / divisor); };
  createTarget(scene, w, h);
  createTarget(lightMap, part(w, Look::LIGHT_MAP_DIVISOR),
               part(h, Look::LIGHT_MAP_DIVISOR));
  createTarget(bloomNear, part(w, Look::BLOOM_NEAR_DIVISOR),
               part(h, Look::BLOOM_NEAR_DIVISOR));
  createTarget(bloomNearTmp, bloomNear.w, bloomNear.h);
  createTarget(bloomWide, part(w, Look::BLOOM_WIDE_DIVISOR),
               part(h, Look::BLOOM_WIDE_DIVISOR));
  createTarget(bloomWideTmp, bloomWide.w, bloomWide.h);
  createTarget(bloomHalo, part(w, Look::BLOOM_HALO_DIVISOR),
               part(h, Look::BLOOM_HALO_DIVISOR));
  createTarget(bloomHaloTmp, bloomHalo.w, bloomHalo.h);
  createTarget(graded, w, h);
}

void PresentationLayer::createBlobTexture() {
  std::vector<uint8_t> pixels(BLOB_SIZE * BLOB_SIZE * 4);
  const float half = BLOB_SIZE * 0.5f;
  for (int y = 0; y < BLOB_SIZE; y++) {
    for (int x = 0; x < BLOB_SIZE; x++) {
      float dx = (x + 0.5f - half) / half;
      float dy = (y + 0.5f - half) / half;
      float f = std::max(0.0f, 1.0f - std::sqrt(dx * dx + dy * dy));
      uint8_t *p = &pixels[(y * BLOB_SIZE + x) * 4];
      p[0] = p[1] = p[2] = 255;
      // Smooth both at the rim and at the core.
      p[3] = static_cast<uint8_t>(255.0f * f * f * (3.0f - 2.0f * f));
    }
  }
  glGenTextures(1, &blobTexture);
  glBindTexture(GL_TEXTURE_2D, blobTexture);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, BLOB_SIZE, BLOB_SIZE, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, pixels.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);
}

bool PresentationLayer::beginScene(const Camera &camera) {
  // Every scene must reach the screen before the next one starts.
  assert(!open && "previous scene was never resolved");
  enabled = wantEnabled;
  queued = false;
  if (!enabled)
    return false;

  GLint viewport[4] = {0, 0, 0, 0};
  glGetIntegerv(GL_VIEWPORT, viewport);
  ensureTargets(viewport[2], viewport[3]);

  pools.clear();
  if (lightProvider)
    lightProvider(pools);
  assert(pools.size() <= static_cast<size_t>(Look::MAX_LIGHT_POOLS));
  renderLightMap(camera);
  airCamera[0] = camera.x;
  airCamera[1] = camera.y;
  airCamera[2] = camera.screenWidth / camera.zoom;
  airCamera[3] = camera.screenHeight / camera.zoom;

  glBindFramebuffer(GL_FRAMEBUFFER, scene.fbo);
  glViewport(0, 0, width, height);
  open = true;
  return true;
}

void PresentationLayer::renderLightMap(const Camera &camera) {
  assert(camera.screenWidth > 0 && camera.screenHeight > 0);
  assert(camera.zoom > 0.0f);
  const float screenW = static_cast<float>(camera.screenWidth);
  const float screenH = static_cast<float>(camera.screenHeight);

  poolVertices.clear();
  for (const LightPool &pool : pools) {
    assert(pool.radius > 0.0f && pool.strength >= 0.0f);
    assert(std::isfinite(pool.x) && std::isfinite(pool.y));
    const float cx = (pool.x - camera.x) * camera.zoom + screenW * 0.5f;
    const float cy = (pool.y - camera.y) * camera.zoom + screenH * 0.5f;
    const float rx = pool.radius * camera.zoom;
    const float ry = rx * pool.squash;
    if (cx + rx < 0.0f || cx - rx > screenW || cy + ry < 0.0f ||
        cy - ry > screenH) {
      continue;
    }
    // Screen pixels (y down) to clip space (y up).
    const float x0 = (cx - rx) / screenW * 2.0f - 1.0f;
    const float x1 = (cx + rx) / screenW * 2.0f - 1.0f;
    const float y0 = 1.0f - (cy - ry) / screenH * 2.0f;
    const float y1 = 1.0f - (cy + ry) / screenH * 2.0f;
    const float scale = pool.strength / Look::LIGHT_RANGE;
    const float r = pool.r * scale, g = pool.g * scale, b = pool.b * scale;
    const float quad[POOL_VERTICES][4] = {
        {x0, y0, -1.0f, -1.0f}, {x1, y0, 1.0f, -1.0f}, {x1, y1, 1.0f, 1.0f},
        {x0, y0, -1.0f, -1.0f}, {x1, y1, 1.0f, 1.0f},  {x0, y1, -1.0f, 1.0f}};
    for (const auto &v : quad) {
      poolVertices.insert(poolVertices.end(),
                          {v[0], v[1], v[2], v[3], r, g, b});
    }
  }

  glBindFramebuffer(GL_FRAMEBUFFER, lightMap.fbo);
  glViewport(0, 0, lightMap.w, lightMap.h);
  glDisable(GL_SCISSOR_TEST);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  if (!poolVertices.empty()) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE); // pools add up
    glUseProgram(poolProgram);
    glBindVertexArray(poolVAO);
    glBindBuffer(GL_ARRAY_BUFFER, poolVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, poolVertices.size() * sizeof(float),
                    poolVertices.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDrawArrays(
        GL_TRIANGLES, 0,
        static_cast<GLsizei>(poolVertices.size() / POOL_VERTEX_FLOATS));
    glBindVertexArray(0);
    glUseProgram(0);
  }
  setStandardBlend();
  OpenGLUtils::checkGLError("PresentationLayer::renderLightMap");
}

void PresentationLayer::bindLightMap(int textureUnit) const {
  assert(textureUnit >= 0 && lightMap.texture != 0);
  glActiveTexture(GL_TEXTURE0 + textureUnit);
  glBindTexture(GL_TEXTURE_2D, lightMap.texture);
  glActiveTexture(GL_TEXTURE0);
}

void PresentationLayer::drawFullscreen(const Target &destination) const {
  glBindFramebuffer(GL_FRAMEBUFFER, destination.fbo);
  glViewport(0, 0, destination.w, destination.h);
  glDrawArrays(GL_TRIANGLES, 0, 3);
}

void PresentationLayer::resolve() {
  assert(open && "resolve without a scene");
  assert(scene.fbo != 0 && bloomNear.fbo != 0 && bloomWide.fbo != 0);

  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_BLEND);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glBindVertexArray(fullscreenVAO);
  glActiveTexture(GL_TEXTURE0);

  // What was drawn as light, at quarter resolution.
  glUseProgram(brightProgram);
  glUniform1f(brightExcess, 0.0f);
  glUniform2f(brightTexel, 1.0f / scene.w, 1.0f / scene.h);
  glBindTexture(GL_TEXTURE_2D, scene.texture);
  drawFullscreen(bloomNear);
  // The halo's source: only what is brighter than white, at 1/16, taps
  // spread to cover the cell.
  glUniform1f(brightExcess, 1.0f);
  glUniform2f(brightTexel, Look::BLOOM_HALO_DIVISOR * 0.25f / scene.w,
              Look::BLOOM_HALO_DIVISOR * 0.25f / scene.h);
  drawFullscreen(bloomHalo);

  // Tight glow.
  glUseProgram(blurProgram);
  glUniform2f(blurStep, 1.0f / bloomNear.w, 0.0f);
  glBindTexture(GL_TEXTURE_2D, bloomNear.texture);
  drawFullscreen(bloomNearTmp);
  glUniform2f(blurStep, 0.0f, 1.0f / bloomNear.h);
  glBindTexture(GL_TEXTURE_2D, bloomNearTmp.texture);
  drawFullscreen(bloomNear);

  // Wide glow: the tight one blurred again at half its size.
  glUniform2f(blurStep, 1.0f / bloomWide.w, 0.0f);
  glBindTexture(GL_TEXTURE_2D, bloomNear.texture);
  drawFullscreen(bloomWideTmp);
  glUniform2f(blurStep, 0.0f, 1.0f / bloomWide.h);
  glBindTexture(GL_TEXTURE_2D, bloomWideTmp.texture);
  drawFullscreen(bloomWide);

  // Halo: the widest glow, blurred twice so it spreads like film.
  for (int pass = 0; pass < 2; pass++) {
    glUniform2f(blurStep, 1.0f / bloomHalo.w, 0.0f);
    glBindTexture(GL_TEXTURE_2D, bloomHalo.texture);
    drawFullscreen(bloomHaloTmp);
    glUniform2f(blurStep, 0.0f, 1.0f / bloomHalo.h);
    glBindTexture(GL_TEXTURE_2D, bloomHaloTmp.texture);
    drawFullscreen(bloomHalo);
  }

  // Scene + glow, vignette and grade, to the screen.
  glUseProgram(compositeProgram);
  glUniform4fv(glGetUniformLocation(compositeProgram, "airCamera"), 1,
               airCamera);
  glUniform4fv(glGetUniformLocation(compositeProgram, "airPlace"), 1, airPlace);
  glUniform1f(compositeGlowOn, ImpactFrame::active() ? 0.0f : 1.0f);
  glUniform4f(glGetUniformLocation(compositeProgram, "halo"),
              ImpactFrame::state().halo ? Look::BLOOM_GAIN_HALO : 0.0f,
              ImpactFrame::state().halo ? Look::HALO_WARMTH : 0.0f, 0.0f,
              0.0f);
  bindLightMap(3);
  glActiveTexture(GL_TEXTURE4);
  glBindTexture(GL_TEXTURE_2D, bloomHalo.texture);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, bloomWide.texture);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, bloomNear.texture);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, scene.texture);
  const bool filmOn = LiveHeroes::techniques().film;
  if (filmOn) {
    glBindFramebuffer(GL_FRAMEBUFFER, graded.fbo);
    glViewport(0, 0, width, height);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  // Onto the picture's place in the window (bars around it when the window
  // is not 16:9).
  glViewport(Letterbox::rect().x, Letterbox::rect().y, width, height);
  if (filmOn) {
    // The hero look lab's film finish over the whole world, under the HUD.
    const double now = std::chrono::duration<double>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count();
    if (filmEpoch == 0.0)
      filmEpoch = now;
    film.apply(graded.texture, width, height,
               static_cast<float>(std::fmod(now - filmEpoch, 3600.0)));
    glBindVertexArray(fullscreenVAO);
  } else {
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }

  glBindTexture(GL_TEXTURE_2D, 0);
  glBindVertexArray(0);
  glUseProgram(0);
  setStandardBlend();
  open = false;
  OpenGLUtils::checkGLError("PresentationLayer::resolve");
}

void PresentationLayer::blendGlow() {
  // Normal alpha blend; alpha accumulates coverage (the emissive mask).
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                      GL_ONE_MINUS_SRC_ALPHA);
}

void PresentationLayer::blendAdd() {
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

namespace {

// The rim shader. Same inputs as ImGui's own (Position, UV, Color, ProjMtx,
// Texture); bound to the same attribute slots as ImGui's program, so the
// draw list's vertex layout feeds it unchanged.
const char *outlineVertexShader = GAMBIT_GLSL_VERSION
    "uniform mat4 ProjMtx;\n"
    "in vec2 Position;\n"
    "in vec2 UV;\n"
    "in vec4 Color;\n"
    "out vec2 Frag_UV;\n"
    "out vec4 Frag_Color;\n"
    "void main() {\n"
    "  Frag_UV = UV;\n"
    "  Frag_Color = Color;\n"
    "  gl_Position = ProjMtx * vec4(Position.xy, 0.0, 1.0);\n"
    "}\n";

// Lit where the sprite is not but a neighbour within uRadius texels is:
// the band just outside the silhouette. Samples outside the cell count as
// empty, so neighbouring cells in the sheet never bleed in.
const char *outlineFragmentShader =
    GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    "uniform sampler2D Texture;\n"
    "uniform vec4 uRect;\n"
    "uniform float uRadius;\n"
    "in vec2 Frag_UV;\n"
    "in vec4 Frag_Color;\n"
    "out vec4 Out_Color;\n"
    "float alphaAt(vec2 uv) {\n"
    "  if (uv.x < uRect.x || uv.y < uRect.y || uv.x > uRect.z ||\n"
    "      uv.y > uRect.w) return 0.0;\n"
    "  return texture(Texture, uv).a;\n"
    "}\n"
    "void main() {\n"
    "  vec2 texel = 1.0 / vec2(textureSize(Texture, 0));\n"
    "  float own = alphaAt(Frag_UV);\n"
    "  float near = 0.0;\n"
    "  for (int i = 0; i < 16; i++) {\n"
    "    float a = 6.2831853 * float(i) / 16.0;\n"
    "    vec2 d = vec2(cos(a), sin(a)) * texel;\n"
    "    near = max(near, alphaAt(Frag_UV + d * uRadius));\n"
    "    near = max(near, alphaAt(Frag_UV + d * uRadius * 0.5));\n"
    "  }\n"
    "  float edge = clamp(near - own, 0.0, 1.0);\n"
    "  Out_Color = vec4(Frag_Color.rgb, Frag_Color.a * edge);\n"
    "}\n";

struct OutlineProgram {
  GLuint program = 0;
  GLint projMtx = -1, texture = -1, rect = -1, radius = -1;
  bool failed = false;
};
OutlineProgram outlineProgram;

// Built the first time it is needed, while ImGui's program is current, so
// it can take ImGui's attribute slots.
bool ensureOutlineProgram(GLuint imguiProgram) {
  if (outlineProgram.program != 0)
    return true;
  if (outlineProgram.failed)
    return false;
  try {
    GLuint vs =
        OpenGLUtils::compileShader(GL_VERTEX_SHADER, outlineVertexShader);
    GLuint fs =
        OpenGLUtils::compileShader(GL_FRAGMENT_SHADER, outlineFragmentShader);
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    const char *names[3] = {"Position", "UV", "Color"};
    for (const char *name : names) {
      GLint slot = glGetAttribLocation(imguiProgram, name);
      assert(slot >= 0 && "ImGui's shader has Position, UV and Color");
      glBindAttribLocation(program, static_cast<GLuint>(slot), name);
    }
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
      glDeleteProgram(program);
      Logger::error("Outline shader failed to link; target rims are off");
      outlineProgram.failed = true;
      return false;
    }
    outlineProgram.program = program;
    outlineProgram.projMtx = glGetUniformLocation(program, "ProjMtx");
    outlineProgram.texture = glGetUniformLocation(program, "Texture");
    outlineProgram.rect = glGetUniformLocation(program, "uRect");
    outlineProgram.radius = glGetUniformLocation(program, "uRadius");
    return true;
  } catch (const std::exception &e) {
    Logger::error(std::string("Outline shader: ") + e.what());
    outlineProgram.failed = true;
    return false;
  }
}

} // namespace

void PresentationLayer::outlineCallback(const ImDrawList *,
                                        const ImDrawCmd *cmd) {
  assert(cmd->UserCallbackData != nullptr &&
         cmd->UserCallbackDataSize == static_cast<int>(sizeof(OutlineParams)));
  const auto *params =
      static_cast<const OutlineParams *>(cmd->UserCallbackData);
  GLint current = 0;
  glGetIntegerv(GL_CURRENT_PROGRAM, &current);
  if (current == 0 || !ensureOutlineProgram(static_cast<GLuint>(current))) {
    return; // ImGui's shader stays: the rim draws as a faint tinted quad
  }
  // ImGui's projection, borrowed for ours.
  GLfloat proj[16];
  glGetUniformfv(static_cast<GLuint>(current),
                 glGetUniformLocation(static_cast<GLuint>(current), "ProjMtx"),
                 proj);
  glUseProgram(outlineProgram.program);
  glUniformMatrix4fv(outlineProgram.projMtx, 1, GL_FALSE, proj);
  glUniform1i(outlineProgram.texture, 0);
  glUniform4f(outlineProgram.rect, std::min(params->u0, params->u1),
              std::min(params->v0, params->v1),
              std::max(params->u0, params->u1),
              std::max(params->v0, params->v1));
  glUniform1f(outlineProgram.radius, params->radiusTexels);
  if (params->glow) {
    blendGlow();
  } else {
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                        GL_ONE_MINUS_SRC_ALPHA);
  }
}

void PresentationLayer::blendMatte() {
  // Normal alpha blend; what it covers stops being light.
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO,
                      GL_ONE_MINUS_SRC_ALPHA);
}
