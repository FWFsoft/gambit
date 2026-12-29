#include "LiveHero.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "ImpactFrame.h"
#include "Logger.h"
#include "PresentationLayer.h"
#include "SpellFx.h"
#include "OpenGLUtils.h"
#include "ShaderCompat.h"
#include "Texture.h"
#include "config/LookConfig.h"
#include "config/ScreenConfig.h"

namespace {

constexpr int VERSION = 1;
constexpr int MAX_JOINTS = 64;    // uBones holds 3 rows per joint
constexpr int STRIDE = 68;        // bytes per corner, see live_export.py
constexpr int SHADOW_SIZE = 2048; // the lab's
constexpr int SAMPLES = 4;        // the lab's multisampling
// In game a hero is drawn this many times larger and averaged down, so a
// small hero is soft at the edges, never stair-stepped (the lab's frame,
// seen smaller than it is drawn).
constexpr int SUPERSAMPLE = 2;

// ---- Small maths: row-major 4x4 for the skeleton ---------------------------

struct M4 {
  float m[16];
};

M4 identity() {
  M4 r{};
  r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
  return r;
}

M4 mul(const M4 &a, const M4 &b) {
  M4 r{};
  for (int i = 0; i < 4; i++) {
    for (int j = 0; j < 4; j++) {
      float s = 0.0f;
      for (int k = 0; k < 4; k++)
        s += a.m[i * 4 + k] * b.m[k * 4 + j];
      r.m[i * 4 + j] = s;
    }
  }
  return r;
}

M4 fromQuat(const float *q, float tx, float ty, float tz) {
  const float x = q[0], y = q[1], z = q[2], w = q[3];
  M4 r = identity();
  r.m[0] = 1 - 2 * (y * y + z * z);
  r.m[1] = 2 * (x * y - z * w);
  r.m[2] = 2 * (x * z + y * w);
  r.m[4] = 2 * (x * y + z * w);
  r.m[5] = 1 - 2 * (x * x + z * z);
  r.m[6] = 2 * (y * z - x * w);
  r.m[8] = 2 * (x * z - y * w);
  r.m[9] = 2 * (y * z + x * w);
  r.m[10] = 1 - 2 * (x * x + y * y);
  r.m[3] = tx;
  r.m[7] = ty;
  r.m[11] = tz;
  return r;
}

// three.js Quaternion.slerp.
void slerp(const float *a, const float *b, float t, float *out) {
  float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
  float s = 1.0f;
  if (d < 0.0f) {
    d = -d;
    s = -1.0f;
  }
  float wa, wb;
  if (d > 0.9995f) {
    wa = 1.0f - t;
    wb = t * s;
  } else {
    const float th = std::acos(d), sn = std::sin(th);
    wa = std::sin((1.0f - t) * th) / sn;
    wb = std::sin(t * th) / sn * s;
  }
  float n = 0.0f;
  for (int i = 0; i < 4; i++) {
    out[i] = a[i] * wa + b[i] * wb;
    n += out[i] * out[i];
  }
  n = 1.0f / std::sqrt(n);
  for (int i = 0; i < 4; i++)
    out[i] *= n;
}

// ---- Camera maths: column-major, as GL and three.js take them ------------

void cmMul(const float *a, const float *b, float *out) {
  float r[16];
  for (int c = 0; c < 4; c++) {
    for (int row = 0; row < 4; row++) {
      float s = 0.0f;
      for (int k = 0; k < 4; k++)
        s += a[k * 4 + row] * b[c * 4 + k];
      r[c * 4 + row] = s;
    }
  }
  std::memcpy(out, r, sizeof(r));
}

void normalize3(float *v) {
  const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  for (int i = 0; i < 3; i++)
    v[i] /= n;
}

void cross3(const float *a, const float *b, float *out) {
  out[0] = a[1] * b[2] - a[2] * b[1];
  out[1] = a[2] * b[0] - a[0] * b[2];
  out[2] = a[0] * b[1] - a[1] * b[0];
}

} // namespace

namespace LiveMath {

void lookAt(const float *eye, const float *target, const float *up,
            float *out) {
  float f[3] = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
  normalize3(f);
  float s[3];
  cross3(f, up, s);
  normalize3(s);
  float u[3];
  cross3(s, f, u);
  const float m[16] = {s[0],
                       u[0],
                       -f[0],
                       0,
                       s[1],
                       u[1],
                       -f[1],
                       0,
                       s[2],
                       u[2],
                       -f[2],
                       0,
                       -(s[0] * eye[0] + s[1] * eye[1] + s[2] * eye[2]),
                       -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]),
                       (f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2]),
                       1};
  std::memcpy(out, m, sizeof(m));
}

void perspective(float fovYDeg, float aspect, float zNear, float zFar,
                 float *out) {
  const float f = 1.0f / std::tan(fovYDeg * 3.14159265f / 360.0f);
  const float m[16] = {f / aspect,
                       0,
                       0,
                       0,
                       0,
                       f,
                       0,
                       0,
                       0,
                       0,
                       (zFar + zNear) / (zNear - zFar),
                       -1,
                       0,
                       0,
                       2 * zFar * zNear / (zNear - zFar),
                       0};
  std::memcpy(out, m, sizeof(m));
}

void ortho(float l, float r, float b, float t, float n, float f, float *out) {
  const float m[16] = {2 / (r - l),
                       0,
                       0,
                       0,
                       0,
                       2 / (t - b),
                       0,
                       0,
                       0,
                       0,
                       -2 / (f - n),
                       0,
                       -(r + l) / (r - l),
                       -(t + b) / (t - b),
                       -(f + n) / (f - n),
                       1};
  std::memcpy(out, m, sizeof(m));
}

} // namespace LiveMath

namespace {

// ---- Shaders
// ----------------------------------------------------------------- The look
// lab's shaders (scratchpad bench/scene/index.html: KEY, bodyMat, hullMat,
// roomMat), with only what the move from three.js needs: the skinning (the lab
// did it on the CPU), GLSL 3 names, and premultiplied alpha for fading in game.
// Space: the lab's (y up).

const char *VERTEX = R"(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aShade;
layout(location = 2) in vec3 aHull;
layout(location = 3) in vec2 aUv;
layout(location = 4) in float aLine;
layout(location = 5) in vec4 aJoint;
layout(location = 6) in vec4 aWeight;
uniform vec4 uBones[192];
uniform vec2 uYaw;           // cos, sin of the facing (pivot.rotation.y)
uniform mat4 uView, uProj, uLightVP;
uniform int uPass;           // 0 shadow map, 1 ground shadow, 2 hull, 3 body, 4 room
uniform float uWidth, uTanHalf, uOrthoHalf, uPersp, uCamWidth, uPerPart, uHullSmooth;
uniform vec3 uL;
out vec3 vW;
out vec3 vN;
out vec2 vUv;
vec3 bone(int j, vec4 p) {
  return vec3(dot(uBones[j * 3], p), dot(uBones[j * 3 + 1], p),
              dot(uBones[j * 3 + 2], p));
}
// Model space (z up, facing -y) turned by the facing, into the lab's space.
vec3 place(vec3 v) {
  vec3 t = vec3(v.x * uYaw.x - v.y * uYaw.y, v.x * uYaw.y + v.y * uYaw.x, v.z);
  return vec3(t.x, t.z, -t.y);
}
void main() {
  if (uPass == 4) {
    vW = aPos; vN = aShade; vUv = vec2(0.0);
    gl_Position = uProj * uView * vec4(aPos, 1.0);
    return;
  }
  vec4 p = vec4(aPos, 1.0), n = vec4(aShade, 0.0), h = vec4(aHull, 0.0);
  vec3 sp = vec3(0.0), sn = vec3(0.0), sh = vec3(0.0);
  for (int k = 0; k < 4; k++) {
    int j = int(aJoint[k] + 0.5);
    float w = aWeight[k];
    sp += w * bone(j, p);
    sn += w * bone(j, n);
    sh += w * bone(j, h);
  }
  vec3 w = place(sp);
  vW = w;
  vN = normalize(place(sn));
  vUv = vec2(aUv.x, 1.0 - aUv.y);
  if (uPass == 0) { gl_Position = uLightVP * vec4(w, 1.0); return; }
  if (uPass == 1) {
    vec3 g = w - uL * (w.y / max(uL.y, 0.05));
    g.y = 0.0;
    gl_Position = uProj * uView * vec4(g, 1.0);
    return;
  }
  if (uPass == 2) {
    // hullMat: pushed out along its own smooth normals, by weight x distance
    // x tan(FOV/2) (orthographic: the view's half height), back faces only.
    vec4 v = uView * vec4(w, 1.0);
    vec3 hn = normalize(mat3(uView) * normalize(place(uHullSmooth > 0.5 ? sh : sn)));
    float camDist = uPersp > 0.5 ? -v.z * uTanHalf : uOrthoHalf;
    float dist = uCamWidth > 0.5 ? camDist : 0.9;
    float lw = uPerPart > 0.5 ? aLine * 2.0 : 1.0;
    v.xyz += hn * uWidth * lw * dist;
    gl_Position = uProj * v;
    return;
  }
  gl_Position = uProj * uView * vec4(w, 1.0);
}
)";

const char *FRAGMENT = R"(
in vec3 vW;
in vec3 vN;
in vec2 vUv;
out vec4 oColor;
uniform int uPass;
uniform float uAlpha, uShadowAlpha;
uniform vec3 uTint, uLine;   // the game's tint (hit flash...), the line's colour
uniform sampler2D map;
uniform float uGradeSat, uGradeGain, uBlueSat, uToon, uFill, uMute;
uniform vec3 uCol;
// KEY: what the key light reaches (window, slats, cast shadow).
uniform vec3 uL; uniform mat4 uLightVP; uniform sampler2D uShadow;
uniform float uBlinds, uCast, uSlatTan, uShadowSize;
float aaStep(float x, float at, float soft) { float w = max(fwidth(x) * 0.8, soft); return smoothstep(at - w, at + w, x); }
float keyReach(vec3 w, float soft) {
  float k = 1.0;
  if (uBlinds > 0.5) {
    float s = (2.6 - w.z) / max(uL.z, 0.05);
    vec3 hit = w + uL * s;
    k *= aaStep(hit.x, -4.2, soft) * (1.0 - aaStep(hit.x, -0.9, soft));
    k *= aaStep(hit.y, 1.75, soft) * (1.0 - aaStep(hit.y, 4.6, soft));
    float t = fract((hit.y - hit.x * uSlatTan) * 4.4 + 0.15);
    float tri = abs(t - 0.5) * 2.0;
    k *= aaStep(tri, 0.40, soft * 6.0);
  }
  if (uCast > 0.5) {
    vec4 lc = uLightVP * vec4(w, 1.0); vec3 p = lc.xyz / lc.w * 0.5 + 0.5;
    float lit = 0.0, r = 1.2 / uShadowSize;
    for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++)
      lit += (p.z - 0.0025 > texture(uShadow, p.xy + vec2(float(i), float(j)) * r).r) ? 0.0 : 1.0;
    k *= lit / 9.0;
  }
  return k;
}
vec3 rgb2hsv(vec3 c) { vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0); vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
  vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r)); float d = q.x - min(q.w, q.y);
  return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + 1e-10)), d / (q.x + 1e-10), q.x); }
vec3 hsv2rgb(vec3 c) { vec3 p = abs(fract(c.xxx + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0); return c.z * mix(vec3(1.0), clamp(p - 1.0, 0.0, 1.0), c.y); }
float h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float vnoise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(h(i), h(i + vec2(1, 0)), f.x), mix(h(i + vec2(0, 1)), h(i + vec2(1, 1)), f.x), f.y); }
void main() {
  if (uPass == 0) { oColor = vec4(1.0); return; }
  if (uPass == 1) { oColor = vec4(0.0, 0.0, 0.0, uShadowAlpha * uAlpha); return; }
  if (uPass == 2) { oColor = vec4(uLine * uAlpha, uAlpha); return; }
  if (uPass == 4) {
    // roomMat: lit softly, painted-looking, not toon-shaded.
    vec3 n = normalize(vN);
    float k = clamp(dot(n, uL), 0.0, 1.0) * keyReach(vW, 0.012);
    vec2 q = vW.xy + vW.z;
    float mott = vnoise(q * 3.0) * 0.5 + vnoise(q * 9.0) * 0.3 + vnoise(q * 31.0) * 0.2;
    vec3 base = uCol * (0.86 + 0.28 * mott);
    float low = smoothstep(-0.2, 1.6, vW.y);
    vec3 c = base * (0.42 + 0.25 * low) + base * vec3(1.05, 1.0, 0.85) * k * 1.05;
    oColor = vec4(c, 1.0);
    return;
  }
  // bodyMat
  vec3 n = normalize(vN), base = texture(map, vUv).rgb;
  float nl = dot(n, uL);
  float form = uToon > 0.5 ? aaStep(nl, 0.02, 0.0) : clamp(nl * 1.4, 0.0, 1.0);
  float key = form * keyReach(vW, 0.0);
  vec3 F = normalize(vec3(0.75, 0.25, -0.35));             // bounce off the teal room, from his right
  float fnl = dot(n, F);
  float fill = uFill > 0.5 ? (uToon > 0.5 ? aaStep(fnl, 0.15, 0.0) : clamp(fnl, 0.0, 1.0)) : 0.0;
  vec3 amb = vec3(0.47, 0.45, 0.50), bounce = vec3(0.10, 0.17, 0.17), sun = vec3(0.56, 0.46, 0.30);
  vec3 c = base * (amb + bounce * fill + sun * key);
  // the splash grade, on the lit colour
  if (uMute > 0.5) {
    float y = dot(c, vec3(0.3, 0.59, 0.11)); c = mix(vec3(y), c, uGradeSat) * uGradeGain;
    vec3 hv = rgb2hsv(c);
    float blue = smoothstep(0.52, 0.60, hv.x) * (1.0 - smoothstep(0.80, 0.88, hv.x));
    hv.y *= mix(1.0, uBlueSat, blue); hv.z *= mix(1.0, 1.12, blue);
    c = hsv2rgb(hv);
  }
  c *= uTint;
  oColor = vec4(c * uAlpha, uAlpha);
}
)";

// Lays the hero's finished pixels (premultiplied) onto the world.
const char *COMPOSITE_VERTEX = R"(
layout(location = 0) in vec2 aPos;
void main() { gl_Position = vec4(aPos, 0.0, 1.0); }
)";
const char *COMPOSITE_FRAGMENT = R"(
uniform sampler2D uTex;
uniform vec2 uOrigin, uScale;
out vec4 oColor;
// The hero was drawn SUPERSAMPLE times larger; with a linear filter, one
// sample at the corner shared by each 2 x 2 block averages the block.
void main() { oColor = texture(uTex, (gl_FragCoord.xy - uOrigin) * uScale); }
)";

std::string withHeader(const char *body) {
  return std::string(GAMBIT_GLSL_VERSION) + "precision highp float;\n" +
         "precision highp int;\n" + body;
}

template <typename T> bool readPod(std::ifstream &in, T &out) {
  return static_cast<bool>(in.read(reinterpret_cast<char *>(&out), sizeof(T)));
}

} // namespace

LiveHeroes::Model::~Model() {
  if (vao)
    glDeleteVertexArrays(1, &vao);
  if (vbo)
    glDeleteBuffers(1, &vbo);
  if (ebo)
    glDeleteBuffers(1, &ebo);
}

LiveHeroes::~LiveHeroes() {
  models.clear();
  if (program)
    glDeleteProgram(program);
  if (compositeProgram)
    glDeleteProgram(compositeProgram);
  if (quadVao)
    glDeleteVertexArrays(1, &quadVao);
  if (quadVbo)
    glDeleteBuffers(1, &quadVbo);
  if (roomVao)
    glDeleteVertexArrays(1, &roomVao);
  if (roomVbo)
    glDeleteBuffers(1, &roomVbo);
  if (shadowFbo)
    glDeleteFramebuffers(1, &shadowFbo);
  if (shadowDepth)
    glDeleteTextures(1, &shadowDepth);
  if (msFbo)
    glDeleteFramebuffers(1, &msFbo);
  if (msColor)
    glDeleteRenderbuffers(1, &msColor);
  if (msDepth)
    glDeleteRenderbuffers(1, &msDepth);
  if (resolveFbo)
    glDeleteFramebuffers(1, &resolveFbo);
  if (resolveColor)
    glDeleteTextures(1, &resolveColor);
}

// ---- Loading ---------------------------------------------------------------

LiveHeroes::Model *LiveHeroes::model(const std::string &actor) {
  auto it = models.find(actor);
  if (it == models.end()) {
    auto m = std::make_unique<Model>();
    if (!load(actor, *m))
      m->failed = true;
    it = models.emplace(actor, std::move(m)).first;
  }
  return it->second->failed ? nullptr : it->second.get();
}

bool LiveHeroes::has(const std::string &actor, const std::string &clip) {
  // GAMBIT_LIVE_HEROES=0: every hero from its sprite sheet, to compare.
  static const bool off = [] {
    const char *v = std::getenv("GAMBIT_LIVE_HEROES");
    return v && v[0] == '0';
  }();
  if (off)
    return false;
  if (!enabled || glFailed)
    return false;
  Model *m = model(actor);
  return m && m->clips.count(clip) > 0;
}

bool LiveHeroes::covers(const std::string &actor,
                        const std::vector<std::string> &clips) {
  auto it = covered.find(actor);
  if (it != covered.end())
    return it->second;
  bool all = !clips.empty();
  std::string missing;
  for (const std::string &c : clips) {
    if (!has(actor, c)) {
      all = false;
      missing += " " + c;
    }
  }
  if (!all && model(actor)) {
    Logger::info("LiveHeroes: " + actor + " stays a sprite, live art lacks" +
                 missing);
  }
  covered[actor] = all;
  return all;
}

bool LiveHeroes::load(const std::string &actor, Model &m) {
  const std::string path = "assets/live/" + actor + ".live";
  std::ifstream in(path, std::ios::binary);
  if (!in)
    return false; // no live art: the sprite sheet draws this hero
  char magic[4];
  uint32_t version = 0, corners = 0, indices = 0, joints = 0, clips = 0;
  float height = 0.0f;
  in.read(magic, 4);
  if (!in || std::memcmp(magic, "GLIV", 4) != 0 || !readPod(in, version) ||
      version != VERSION || !readPod(in, corners) || !readPod(in, indices) ||
      !readPod(in, joints) || !readPod(in, clips) || !readPod(in, height)) {
    Logger::error("LiveHeroes: bad header in " + path);
    return false;
  }
  if (joints == 0 || joints > MAX_JOINTS || corners == 0 || indices % 3 != 0) {
    Logger::error("LiveHeroes: " + path + " is out of range");
    return false;
  }
  m.corners = static_cast<int>(corners);
  m.indices = static_cast<int>(indices);
  m.joints = static_cast<int>(joints);
  m.height = height;
  m.vertexData.resize(static_cast<size_t>(corners) * STRIDE);
  m.indexData.resize(indices);
  in.read(reinterpret_cast<char *>(m.vertexData.data()),
          static_cast<std::streamsize>(m.vertexData.size()));
  in.read(reinterpret_cast<char *>(m.indexData.data()),
          static_cast<std::streamsize>(indices * sizeof(uint32_t)));
  for (uint32_t i : m.indexData) {
    if (i >= corners) {
      Logger::error("LiveHeroes: index out of range in " + path);
      return false;
    }
  }
  m.parent.resize(joints);
  m.rest.resize(joints);
  for (uint32_t j = 0; j < joints; j++) {
    int32_t parent = 0;
    readPod(in, parent);
    in.read(reinterpret_cast<char *>(m.rest[j].data()), 3 * sizeof(float));
    // Parents come first, so one pass builds every world matrix.
    if (parent >= static_cast<int32_t>(j)) {
      Logger::error("LiveHeroes: joint order in " + path);
      return false;
    }
    m.parent[j] = parent;
  }
  for (uint32_t c = 0; c < clips; c++) {
    uint8_t len = 0;
    readPod(in, len);
    std::string name(len, '\0');
    in.read(name.data(), len);
    Clip clip;
    uint32_t frames = 0;
    readPod(in, clip.fps);
    readPod(in, frames);
    if (!in || frames == 0) {
      Logger::error("LiveHeroes: bad clip in " + path);
      return false;
    }
    clip.frames = static_cast<int>(frames);
    clip.root.resize(static_cast<size_t>(frames) * 5);
    clip.quats.resize(static_cast<size_t>(frames) * joints * 4);
    for (uint32_t f = 0; f < frames; f++) {
      in.read(reinterpret_cast<char *>(&clip.root[f * 5]), 5 * sizeof(float));
      in.read(reinterpret_cast<char *>(&clip.quats[f * joints * 4]),
              static_cast<std::streamsize>(joints * 4 * sizeof(float)));
    }
    m.clips.emplace(name, std::move(clip));
  }
  if (!in) {
    Logger::error("LiveHeroes: " + path + " ends early");
    return false;
  }
  m.texturePath = "assets/live/" + actor + ".png";
  Logger::info("LiveHeroes: " + actor + " live, " + std::to_string(corners) +
               " corners, " + std::to_string(joints) + " joints, " +
               std::to_string(clips) + " clips");
  return true;
}

bool LiveHeroes::upload(Model &m) {
  if (m.vao)
    return true;
  m.texture = std::make_unique<Texture>();
  if (!m.texture->loadFromFile(m.texturePath)) {
    Logger::error("LiveHeroes: no texture " + m.texturePath);
    m.failed = true;
    return false;
  }
  m.texture->setMipmapped();
  glGenVertexArrays(1, &m.vao);
  glGenBuffers(1, &m.vbo);
  glGenBuffers(1, &m.ebo);
  glBindVertexArray(m.vao);
  glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.vertexData.size()),
               m.vertexData.data(), GL_STATIC_DRAW);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ebo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(m.indexData.size() * sizeof(uint32_t)),
               m.indexData.data(), GL_STATIC_DRAW);
  auto attr = [](GLuint at, int n, GLenum type, size_t offset) {
    glEnableVertexAttribArray(at);
    glVertexAttribPointer(at, n, type, GL_FALSE, STRIDE,
                          reinterpret_cast<const void *>(offset));
  };
  attr(0, 3, GL_FLOAT, 0);
  attr(1, 3, GL_FLOAT, 12);
  attr(2, 3, GL_FLOAT, 24);
  attr(3, 2, GL_FLOAT, 36);
  attr(4, 1, GL_FLOAT, 44);
  attr(5, 4, GL_UNSIGNED_BYTE, 48);
  attr(6, 4, GL_FLOAT, 52);
  glBindVertexArray(0);
  m.vertexData.clear();
  m.vertexData.shrink_to_fit();
  m.indexData.clear();
  m.indexData.shrink_to_fit();
  return true;
}

bool LiveHeroes::ensureGl() {
  if (glReady)
    return true;
  if (glFailed)
    return false;
  const std::string vs = withHeader(VERTEX), fs = withHeader(FRAGMENT);
  program = OpenGLUtils::createShaderProgram(vs.c_str(), fs.c_str());
  const std::string cvs = withHeader(COMPOSITE_VERTEX),
                    cfs = withHeader(COMPOSITE_FRAGMENT);
  compositeProgram = OpenGLUtils::createShaderProgram(cvs.c_str(), cfs.c_str());
  if (!program || !compositeProgram) {
    Logger::error("LiveHeroes: shaders failed; heroes stay sprites");
    glFailed = true;
    return false;
  }
  glGenVertexArrays(1, &quadVao);
  glGenBuffers(1, &quadVbo);
  glBindVertexArray(quadVao);
  glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
  const float quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
  glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);

  // The lab's room: a wall 12 x 6 at (0, 3, -0.95) facing +z, and a floor
  // 12 x 8 at (0, 0, 2) facing up. Position and normal per corner.
  const float room[] = {
      -6, 0, -0.95f, 0, 0, 1, 6, 0, -0.95f, 0, 0, 1, 6,  6, -0.95f, 0, 0, 1,
      -6, 0, -0.95f, 0, 0, 1, 6, 6, -0.95f, 0, 0, 1, -6, 6, -0.95f, 0, 0, 1,
      -6, 0, 6,      0, 1, 0, 6, 0, 6,      0, 1, 0, 6,  0, -2,     0, 1, 0,
      -6, 0, 6,      0, 1, 0, 6, 0, -2,     0, 1, 0, -6, 0, -2,     0, 1, 0,
  };
  glGenVertexArrays(1, &roomVao);
  glGenBuffers(1, &roomVbo);
  glBindVertexArray(roomVao);
  glBindBuffer(GL_ARRAY_BUFFER, roomVbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(room), room, GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, nullptr);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 24,
                        reinterpret_cast<void *>(12));
  glBindVertexArray(0);

  glGenTextures(1, &shadowDepth);
  glBindTexture(GL_TEXTURE_2D, shadowDepth);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_SIZE, SHADOW_SIZE,
               0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &shadowFbo);
  glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                         shadowDepth, 0);
  const GLenum none = GL_NONE;
  glDrawBuffers(1, &none);
  glReadBuffer(GL_NONE);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    Logger::error("LiveHeroes: shadow target incomplete");
    glFailed = true;
    return false;
  }
  glReady = true;
  return true;
}

void LiveHeroes::ensureTargets(int width, int height) {
  if (width <= targetW && height <= targetH && msFbo)
    return;
  width = std::max(width, targetW);
  height = std::max(height, targetH);
  if (msFbo) {
    glDeleteFramebuffers(1, &msFbo);
    glDeleteRenderbuffers(1, &msColor);
    glDeleteRenderbuffers(1, &msDepth);
    glDeleteFramebuffers(1, &resolveFbo);
    glDeleteTextures(1, &resolveColor);
  }
  targetW = width;
  targetH = height;
  glGenRenderbuffers(1, &msColor);
  glBindRenderbuffer(GL_RENDERBUFFER, msColor);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES, GL_RGBA8, width,
                                   height);
  glGenRenderbuffers(1, &msDepth);
  glBindRenderbuffer(GL_RENDERBUFFER, msDepth);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES,
                                   GL_DEPTH24_STENCIL8, width, height);
  glGenFramebuffers(1, &msFbo);
  glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                            GL_RENDERBUFFER, msColor);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                            GL_RENDERBUFFER, msDepth);
  assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
  glGenTextures(1, &resolveColor);
  glBindTexture(GL_TEXTURE_2D, resolveColor);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glGenFramebuffers(1, &resolveFbo);
  glBindFramebuffer(GL_FRAMEBUFFER, resolveFbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         resolveColor, 0);
  assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
}

// ---- Techniques, the lab's camera and light --------------------------------

LiveHeroes::Techniques &LiveHeroes::techniques() {
  static Techniques t;
  return t;
}

bool &LiveHeroes::panelOpen() {
  static bool open = false;
  return open;
}

void LiveHeroes::techniquesPanel() {
  if (!panelOpen())
    return;
  Techniques &t = techniques();
  ImGui::SetNextWindowPos(ImVec2(10, 140), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowBgAlpha(0.85f);
  if (!ImGui::Begin("Look techniques (F3)", &panelOpen(),
                    ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::End();
    return;
  }
  ImGui::Text("%d live figures, %.1f ms a frame", stats().figures,
              1000.0f / std::max(1.0f, ImGui::GetIO().Framerate));
  ImGui::TextDisabled("Lines (Arc System Works inverse hull)");
  ImGui::Checkbox("Inverse hull outline", &t.outline);
  ImGui::Checkbox("Separate smooth normals for the hull", &t.hullSmooth);
  ImGui::Checkbox("Width per body part", &t.perPart);
  ImGui::Checkbox("Width follows the camera", &t.camWidth);
  ImGui::TextDisabled("Light and tone");
  ImGui::Checkbox("Hard-edged tones", &t.toon);
  ImGui::Checkbox("Room fill light", &t.fill);
  ImGui::Checkbox("Light through the blinds", &t.blinds);
  ImGui::Checkbox("Cast shadows", &t.cast);
  ImGui::TextDisabled("Room and film");
  ImGui::Checkbox("Painted room (look lab scene)", &t.room);
  ImGui::Checkbox("Splash colour grade", &t.grade);
  ImGui::Checkbox("Film finish", &t.film);
  // The spell effects playbook's techniques (artifact 9Re6iuNhrHHsex69hndmrd).
  ImpactFrame::State &fx = ImpactFrame::state();
  ImGui::TextDisabled("Effects (spell effects playbook)");
  ImGui::Text(PresentationLayer::hdr() ? "Float scene: on (cores keep heat)"
                                       : "Float scene: not available here");
  ImGui::Checkbox("Warm widest glow (halo)", &fx.halo);
  ImGui::Checkbox("Impact frames", &fx.impactFrames);
  ImGui::SameLine();
  if (ImGui::SmallButton("Fire one")) {
    float amber[3];
    SpellFx::coreTone(SpellFx::Palette::Amber, amber);
    fx.start = -1.0e9;
    ImpactFrame::trigger(amber, Config::Screen::WIDTH * 0.5f,
                         Config::Screen::HEIGHT * 0.5f);
  }
  ImGui::Checkbox("Others' effects dimmer", &fx.allyDim);
  ImGui::Checkbox("Bodies under effects redrawn", &fx.coverRedraw);
  ImGui::End();
}

LiveHeroes::View LiveHeroes::labCamera(float heroHeight, float aspect) {
  // SPLASH = { yaw: 0.06, pitch: 0.12, dist: 3.9 fr, fov: 30,
  //            target: (0.05, 1.02 fr, 0) }, fr = heroH / 1.95
  const float fr = heroHeight / 1.95f;
  const float yaw = 0.06f, pitch = 0.12f, dist = 3.9f * fr, fov = 30.0f;
  const float t[3] = {0.05f, 1.02f * fr, 0.0f};
  const float eye[3] = {t[0] + std::sin(yaw) * std::cos(pitch) * dist,
                        t[1] + std::sin(pitch) * dist,
                        t[2] + std::cos(yaw) * std::cos(pitch) * dist};
  const float up[3] = {0.0f, 1.0f, 0.0f};
  View v;
  LiveMath::lookAt(eye, t, up, v.view);
  LiveMath::perspective(fov, aspect, 0.05f, 50.0f, v.proj);
  v.perspective = true;
  v.tanHalf = std::tan(fov * 3.14159265f / 360.0f);
  return v;
}

LiveHeroes::Light LiveHeroes::labLight() {
  const float yaw = -38.0f * 3.14159265f / 180.0f;
  const float pitch = 20.0f * 3.14159265f / 180.0f;
  Light l;
  l.key[0] = std::sin(yaw) * std::cos(pitch);
  l.key[1] = std::sin(pitch);
  l.key[2] = std::cos(yaw) * std::cos(pitch);
  normalize3(l.key);
  l.target[0] = 0.3f;
  l.target[1] = 1.1f;
  l.target[2] = -0.6f;
  l.blinds = true;
  l.slatTan = std::tan(-15.0f * 3.14159265f / 180.0f);
  l.groundShadow = false;
  return l;
}

float LiveHeroes::heightOf(const std::string &actor) {
  Model *m = model(actor);
  return m ? m->height : 0.0f;
}

int LiveHeroes::framesOf(const std::string &actor, const std::string &clip) {
  Model *m = model(actor);
  if (!m)
    return 0;
  auto it = m->clips.find(clip);
  return it == m->clips.end() ? 0 : it->second.frames;
}

// ---- A frame ---------------------------------------------------------------

// How many figures a frame draws, and how fast frames come: the F3 panel
// shows them, and the log every 10 s, so a crowd's cost is visible.
LiveHeroes::Stats &LiveHeroes::stats() {
  static Stats s;
  return s;
}

void LiveHeroes::beginFrame() {
  Stats &st = stats();
  st.figures = static_cast<int>(queued.size());
  st.most = std::max(st.most, st.figures);
  const float ms = 1000.0f / std::max(1.0f, ImGui::GetIO().Framerate);
  st.worstMs = std::max(st.worstMs, ms);
  if (++st.frames >= 600) {
    Logger::info("LiveHeroes: up to " + std::to_string(st.most) +
                 " figures a frame, frame time up to " +
                 std::to_string(st.worstMs) + " ms (ImGui average)");
    st = Stats{};
  }
  queued.clear();
}

void LiveHeroes::setView(float z, ImVec2 c, ImVec2 s) {
  zoom = z;
  centre = c;
  shake = s;
}

void LiveHeroes::queue(ImDrawList *dl, const Draw &draw) {
  queued.push_back({this, draw});
  dl->AddCallback(
      [](const ImDrawList *, const ImDrawCmd *cmd) {
        auto *q = static_cast<Queued *>(cmd->UserCallbackData);
        q->owner->render(q->draw);
      },
      &queued.back());
  dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
}

// `frame` is in clip frames: looping clips wrap, others hold at the ends
// (the lab's sample()).
void LiveHeroes::pose(const Model &m, const Clip &clip, float frame, bool loop,
                      std::vector<float> &out) const {
  const int n = clip.frames, J = m.joints;
  float at;
  int f0, f1;
  if (loop) {
    at = std::fmod(frame, static_cast<float>(n));
    if (at < 0.0f)
      at += static_cast<float>(n);
    f0 = static_cast<int>(at) % n;
    f1 = (f0 + 1) % n;
  } else {
    at = std::clamp(frame, 0.0f, static_cast<float>(n - 1));
    f0 = std::min(n - 1, static_cast<int>(at));
    f1 = std::min(n - 1, f0 + 1);
  }
  const float t = at - std::floor(at);
  const float *r0 = &clip.root[static_cast<size_t>(f0) * 5];
  const float *r1 = &clip.root[static_cast<size_t>(f1) * 5];
  float rq[4];
  slerp(r0 + 1, r1 + 1, t, rq);
  std::vector<M4> world(static_cast<size_t>(J));
  const M4 root = fromQuat(rq, 0.0f, 0.0f, r0[0] + (r1[0] - r0[0]) * t);
  out.assign(static_cast<size_t>(MAX_JOINTS) * 12, 0.0f);
  for (int j = 0; j < J; j++) {
    float q[4];
    slerp(&clip.quats[(static_cast<size_t>(f0) * J + j) * 4],
          &clip.quats[(static_cast<size_t>(f1) * J + j) * 4], t, q);
    const int p = m.parent[static_cast<size_t>(j)];
    const auto &r = m.rest[static_cast<size_t>(j)];
    float lx = r[0], ly = r[1], lz = r[2];
    if (p >= 0) {
      const auto &pr = m.rest[static_cast<size_t>(p)];
      lx -= pr[0];
      ly -= pr[1];
      lz -= pr[2];
    }
    world[static_cast<size_t>(j)] = mul(
        p >= 0 ? world[static_cast<size_t>(p)] : root, fromQuat(q, lx, ly, lz));
    // Skinning matrix: the joint's world transform after undoing its rest
    // position. Three rows of four for the shader.
    const M4 &w = world[static_cast<size_t>(j)];
    float *o = &out[static_cast<size_t>(j) * 12];
    for (int row = 0; row < 3; row++) {
      const float *a = &w.m[row * 4];
      o[row * 4 + 0] = a[0];
      o[row * 4 + 1] = a[1];
      o[row * 4 + 2] = a[2];
      o[row * 4 + 3] = a[3] - (a[0] * r[0] + a[1] * r[1] + a[2] * r[2]);
    }
  }
}

void LiveHeroes::drawHero(Model &m, const Clip &clip, float frame, bool loop,
                          float yawDeg, const View &view, const Light &light,
                          bool room, const Paint &paint, GLuint target,
                          const int viewport[4]) {
  const Techniques &tech = techniques();
  pose(m, clip, frame, loop, rows);

  // The light's camera (the lab's lightCam): orthographic +-2.6 m, from 8 m
  // along the light, looking at its target.
  float lightVP[16], lv[16], lp[16];
  {
    const float eye[3] = {light.target[0] + light.key[0] * 8.0f,
                          light.target[1] + light.key[1] * 8.0f,
                          light.target[2] + light.key[2] * 8.0f};
    const float up[3] = {0.0f, 1.0f, 0.0f};
    LiveMath::lookAt(eye, light.target, up, lv);
    LiveMath::ortho(-2.6f, 2.6f, -2.6f, 2.6f, 0.1f, 20.0f, lp);
    cmMul(lp, lv, lightVP);
  }
  const float yaw = yawDeg * 3.14159265f / 180.0f;

  glUseProgram(program);
  auto loc = [this](const char *name) {
    return glGetUniformLocation(program, name);
  };
  glUniform4fv(loc("uBones"), MAX_JOINTS * 3, rows.data());
  glUniform2f(loc("uYaw"), std::cos(yaw), std::sin(yaw));
  glUniformMatrix4fv(loc("uView"), 1, GL_FALSE, view.view);
  glUniformMatrix4fv(loc("uProj"), 1, GL_FALSE, view.proj);
  glUniformMatrix4fv(loc("uLightVP"), 1, GL_FALSE, lightVP);
  glUniform3fv(loc("uL"), 1, light.key);
  // hullMat: uWidth = lineW / 1080 with the lab's Line weight of 2.2
  glUniform1f(loc("uWidth"), 2.2f / 1080.0f * paint.lineWidth);
  glUniform1f(loc("uTanHalf"), view.tanHalf);
  glUniform1f(loc("uOrthoHalf"), view.orthoHalf);
  glUniform1f(loc("uPersp"), view.perspective ? 1.0f : 0.0f);
  glUniform1f(loc("uCamWidth"), tech.camWidth ? 1.0f : 0.0f);
  glUniform1f(loc("uPerPart"), tech.perPart ? 1.0f : 0.0f);
  glUniform1f(loc("uHullSmooth"), tech.hullSmooth ? 1.0f : 0.0f);
  glUniform1f(loc("uToon"), tech.toon ? 1.0f : 0.0f);
  glUniform1f(loc("uFill"), tech.fill ? 1.0f : 0.0f);
  glUniform1f(loc("uMute"), tech.grade ? 1.0f : 0.0f);
  glUniform1f(loc("uBlinds"), light.blinds && tech.blinds ? 1.0f : 0.0f);
  glUniform1f(loc("uSlatTan"), light.slatTan);
  glUniform1f(loc("uCast"), tech.cast ? 1.0f : 0.0f);
  glUniform1f(loc("uShadowSize"), static_cast<float>(SHADOW_SIZE));
  glUniform3f(loc("uCol"), 0.17f, 0.40f, 0.40f);
  glUniform1f(loc("uShadowAlpha"), Config::Look::CAST_SHADOW_ALPHA);
  glUniform1f(loc("uGradeSat"), Config::Look::LIVE_GRADE_SATURATION);
  glUniform1f(loc("uGradeGain"), Config::Look::LIVE_GRADE_GAIN);
  glUniform1f(loc("uBlueSat"), Config::Look::LIVE_GRADE_BLUE_SATURATION);
  glUniform1f(loc("uAlpha"), paint.alpha);
  glUniform3fv(loc("uTint"), 1, paint.tint);
  glUniform3fv(loc("uLine"), 1, paint.line);
  glUniform1i(loc("map"), 0);
  glUniform1i(loc("uShadow"), 1);
  const GLint passAt = loc("uPass");
  glBindVertexArray(m.vao);
  auto drawMesh = [&m]() {
    glDrawElements(GL_TRIANGLES, m.indices, GL_UNSIGNED_INT, nullptr);
  };

  glDisable(GL_BLEND);
  glDisable(GL_STENCIL_TEST);
  glDepthMask(GL_TRUE);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glEnable(GL_CULL_FACE);
  glFrontFace(GL_CCW);

  // 1. Shadow map: the hero only, from the light (depthMat, front faces).
  GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
  glDisable(GL_SCISSOR_TEST);
  glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
  glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
#ifdef __EMSCRIPTEN__
  glClearDepthf(1.0f);
#else
  glClearDepth(1.0);
#endif
  glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LESS);
  glCullFace(GL_BACK);
  glUniform1i(passAt, 0);
  drawMesh();

  // 2. The shot.
  glBindFramebuffer(GL_FRAMEBUFFER, target);
  glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
  if (scissor)
    glEnable(GL_SCISSOR_TEST);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, shadowDepth);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, m.texture->getID());

  if (room && tech.room) {
    glDisable(GL_CULL_FACE);
    glUniform1i(passAt, 4);
    glBindVertexArray(roomVao);
    glDrawArrays(GL_TRIANGLES, 0, 12);
    glBindVertexArray(m.vao);
    glEnable(GL_CULL_FACE);
  }

  if (light.groundShadow && tech.cast) {
    // The hero's shadow flat on the floor, once per pixel however the body
    // overlaps itself.
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_EQUAL, 0, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                        GL_ONE_MINUS_SRC_ALPHA);
    glUniform1i(passAt, 1);
    drawMesh();
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
  }

  if (tech.outline) {
    // The inverse hull: back faces only, pushed out (ASW slides 23-28).
    glCullFace(GL_FRONT);
    glUniform1i(passAt, 2);
    drawMesh();
  }
  glCullFace(GL_BACK);
  glUniform1i(passAt, 3);
  drawMesh();
  glDisable(GL_CULL_FACE);
  glDisable(GL_DEPTH_TEST);
  glBindVertexArray(0);
}

bool LiveHeroes::drawLab(const std::string &actor, const std::string &clip,
                         float frame, float yawDeg, const View &view,
                         const Light &light, bool room) {
  Model *m = model(actor);
  if (!m || !ensureGl() || !upload(*m))
    return false;
  auto it = m->clips.find(clip);
  if (it == m->clips.end())
    return false;
  GLint fbo = 0, vp[4];
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
  glGetIntegerv(GL_VIEWPORT, vp);
  drawHero(*m, it->second, frame, false, yawDeg, view, light, room, Paint{},
           static_cast<GLuint>(fbo), vp);
  return true;
}

void LiveHeroes::render(const Draw &draw) {
  Model *m = model(draw.actor);
  if (!m || !ensureGl() || !upload(*m))
    return;
  auto clipIt = m->clips.find(draw.clip);
  if (clipIt == m->clips.end())
    return;
  const Clip &clip = clipIt->second;

  GLint previousFbo = 0, vp[4];
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
  glGetIntegerv(GL_VIEWPORT, vp);
  const int W = vp[2], H = vp[3];
  if (W <= 0 || H <= 0)
    return;

  // Where the feet land in the target, after the world's zoom and shake.
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const float toPx = static_cast<float>(W) / std::max(1.0f, display.x);
  const float fx =
      (centre.x + (draw.feet.x - centre.x) * zoom + shake.x) * toPx;
  const float fy =
      (centre.y + (draw.feet.y - centre.y) * zoom + shake.y) * toPx;
  const float ppm = draw.pixelsPerMetre * zoom * toPx;
  // The box the hero and its shadow can reach, in target pixels.
  const float reach = 3.6f * ppm;
  const int x0 = std::max(0, static_cast<int>(fx - reach));
  const int x1 = std::min(W, static_cast<int>(fx + reach));
  const int yTop = std::max(0, static_cast<int>(fy - reach));
  const int yBottom = std::min(H, static_cast<int>(fy + reach * 0.6f));
  if (x1 <= x0 || yBottom <= yTop)
    return;
  const int sw = x1 - x0, sh = yBottom - yTop;
  const int bw = sw * SUPERSAMPLE, bh = sh * SUPERSAMPLE;
  ensureTargets(bw, bh);

  // The game's camera in the lab's space: orthographic, 30 degrees above
  // the ground, the hero's feet at the origin, framing just the box.
  View view;
  {
    const float eye[3] = {0.0f, 0.5f * 10.0f, 0.8660254f * 10.0f};
    const float at[3] = {0.0f, 0.0f, 0.0f}, up[3] = {0.0f, 1.0f, 0.0f};
    LiveMath::lookAt(eye, at, up, view.view);
    LiveMath::ortho((x0 - fx) / ppm, (x1 - fx) / ppm, (fy - yBottom) / ppm,
                    (fy - yTop) / ppm, 0.1f, 20.0f, view.proj);
    view.perspective = false;
    // The line's width is a share of the whole screen's height (the lab's
    // "width follows the camera"), not of the box.
    view.orthoHalf = 0.5f * static_cast<float>(H) / ppm;
  }
  // The world's key light (LookConfig.h, z up, y away from the camera),
  // turned into the lab's space: (x, z, -y).
  Light light;
  light.key[0] = Config::Look::KEY_LIGHT_X;
  light.key[1] = Config::Look::KEY_LIGHT_Z;
  light.key[2] = -Config::Look::KEY_LIGHT_Y;
  normalize3(light.key);
  light.target[0] = 0.0f;
  light.target[1] = m->height * 0.55f;
  light.target[2] = 0.0f;
  light.blinds = false; // no window in the arena (yet: a per-map gobo)
  light.slatTan = 0.0f;
  light.groundShadow = draw.shadow;
  // The game's colours: the tint multiplies the body (a hit's flash, a
  // status), its alpha fades the whole figure; an outline colour (target,
  // ally) draws the line in that colour, twice as wide.
  Paint paint;
  auto channel = [](unsigned int c, int shift) {
    return static_cast<float>((c >> shift) & 0xFF) / 255.0f;
  };
  paint.tint[0] = channel(draw.tint, IM_COL32_R_SHIFT);
  paint.tint[1] = channel(draw.tint, IM_COL32_G_SHIFT);
  paint.tint[2] = channel(draw.tint, IM_COL32_B_SHIFT);
  paint.alpha = channel(draw.tint, IM_COL32_A_SHIFT);
  if (ImpactFrame::active()) { // the impact frame: bodies are ink
    for (float &t : paint.tint) t = Config::Look::IMPACT_INK;
  }
  if (channel(draw.outline, IM_COL32_A_SHIFT) > 0.0f) {
    paint.line[0] = channel(draw.outline, IM_COL32_R_SHIFT);
    paint.line[1] = channel(draw.outline, IM_COL32_G_SHIFT);
    paint.line[2] = channel(draw.outline, IM_COL32_B_SHIFT);
    paint.lineWidth = 2.0f;
  }

  const float frame = draw.loop
                          ? draw.progress * static_cast<float>(clip.frames)
                          : draw.progress * static_cast<float>(clip.frames - 1);

  // The hero, SUPERSAMPLE times larger, into the multisampled target.
  glDisable(GL_SCISSOR_TEST);
  glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
  glViewport(0, 0, bw, bh);
  glEnable(GL_SCISSOR_TEST);
  glScissor(0, 0, bw, bh);
  glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
  glClearStencil(0);
#ifdef __EMSCRIPTEN__
  glClearDepthf(1.0f);
#else
  glClearDepth(1.0);
#endif
  glDepthMask(GL_TRUE);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  const int box[4] = {0, 0, bw, bh};
  drawHero(*m, clip, frame, draw.loop, draw.yawDeg, view, light, false, paint,
           msFbo, box);

  // Resolve the samples, then average each 2 x 2 block onto the world.
  glDisable(GL_SCISSOR_TEST);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFbo);
  glBlitFramebuffer(0, 0, bw, bh, 0, 0, bw, bh, GL_COLOR_BUFFER_BIT,
                    GL_NEAREST);
  glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFbo));
  const int ox = vp[0] + x0, oy = vp[1] + (H - yBottom);
  glViewport(ox, oy, sw, sh);
  glEnable(GL_SCISSOR_TEST);
  glScissor(ox, oy, sw, sh);
  glEnable(GL_BLEND);
  // Premultiplied over; the world's alpha is its glow mask, and a hero
  // covers it (PresentationLayer: heroes are matte).
  glBlendEquation(GL_FUNC_ADD);
  glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO,
                      GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(compositeProgram);
  glUniform1i(glGetUniformLocation(compositeProgram, "uTex"), 0);
  glUniform2f(glGetUniformLocation(compositeProgram, "uOrigin"),
              static_cast<float>(ox), static_cast<float>(oy));
  glUniform2f(glGetUniformLocation(compositeProgram, "uScale"),
              static_cast<float>(SUPERSAMPLE) / static_cast<float>(targetW),
              static_cast<float>(SUPERSAMPLE) / static_cast<float>(targetH));
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, resolveColor);
  glBindVertexArray(quadVao);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glBindVertexArray(0);
  glViewport(vp[0], vp[1], vp[2], vp[3]);
  glDepthMask(GL_TRUE);
}
