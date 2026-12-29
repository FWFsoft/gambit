#include "FilmFinish.h"

#include <cmath>
#include <string>
#include <vector>

#include "Logger.h"
#include "OpenGLUtils.h"
#include "ShaderCompat.h"

namespace {

// A triangle that covers the screen; vAt is 0..1 across the viewport.
const char *VERTEX = R"(
out vec2 vAt;
void main() {
  vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
  vAt = p * 0.5 + 0.5;
  gl_Position = vec4(p, 0.0, 1.0);
}
)";

// The look lab's post shader (scratchpad bench/scene/index.html, postMat),
// with only GLSL 1 -> 3 renames.
const char *FRAGMENT = R"(
uniform sampler2D tScene, tGrain; uniform vec2 uPx; uniform float uTime;
in vec2 vAt; out vec4 oColor;
const vec3 LUMA = vec3(0.3, 0.59, 0.11);
vec3 at(vec2 u) { return texture(tScene, u).rgb; }
vec3 blur(vec2 u, float r) { vec3 s = vec3(0.0);
  for (int i = 0; i < 8; i++) { float a = float(i) * 0.785398; s += at(u + vec2(cos(a), sin(a)) * r * uPx); } return s / 8.0; }
float h(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
void main() {
  vec2 u = vAt;
  vec3 c0 = at(u);
  float s = uPx.y * 1080.0;   // the camp filter's sizes are for 1080 lines
  // a soft line; colour spreads past the ink and sits slightly off
  vec3 a = c0 * 0.28 + blur(u, 1.15 / s) * 0.72;
  vec3 b = (at(u + vec2(2.6, 0.6) * uPx / s) + at(u + vec2(-1.2, 0.2) * uPx / s) + blur(u + vec2(5.0, 0.8) * uPx / s, 2.0 / s)) / 3.0;
  float line = dot(a, LUMA);
  vec3 c = line + mix(a - line, b - dot(b, LUMA), 0.85) * 1.10;
  // bright things glow into what is round them
  vec3 g1 = max(blur(u, 4.0 / s) - 0.52, 0.0), g2 = max(blur(u, 11.0 / s) - 0.38, 0.0), g3 = max(blur(u, 24.0 / s) - 0.24, 0.0);
  vec3 glow = dot(g1, LUMA) * 0.7 * vec3(0.35, 0.45, 0.50) + g2 * 0.62 * vec3(0.42, 0.60, 0.72) + g3 * 0.58 * vec3(0.40, 0.58, 0.72);
  c = 1.0 - (1.0 - clamp(c, 0.0, 1.0)) * (1.0 - clamp(glow, 0.0, 1.0));
  // printed blacks are never black; whites go to cream
  c = pow(clamp(c, 0.0, 1.0), vec3(0.94));
  c = mix(c, smoothstep(vec3(-0.03), vec3(1.02), c), 0.45);
  vec3 black = vec3(0.040, 0.070, 0.125), white = vec3(0.96, 0.955, 0.90);
  c = black + c * (white - black);
  float l = dot(c, LUMA);
  c = mix(c, c * vec3(0.90, 1.02, 1.10), (1.0 - smoothstep(0.1, 0.5, l)) * 0.7);
  c = mix(c, c * vec3(1.06, 0.99, 0.90), smoothstep(0.35, 0.8, l));
  float corner = length((vAt - 0.5) * vec2(1.1, 1.25));
  c *= 1.0 - 0.34 * smoothstep(0.36, 0.86, corner);
  // grain: fine (one screen pixel), a new frame of it 8 times a second, like
  // film run through a projector; the frames blend for a sixth of their length
  vec2 gp = gl_FragCoord.xy / 256.0;
  float t = uTime * 8.0, t0 = floor(t), k = smoothstep(0.83, 1.0, t - t0);
  vec4 grA = texture(tGrain, gp + vec2(h(vec2(t0, 1.7)), h(vec2(3.1, t0))));
  vec4 grB = texture(tGrain, gp + vec2(h(vec2(t0 + 1.0, 1.7)), h(vec2(3.1, t0 + 1.0))));
  vec4 gt = (mix(grA, grB, k) - 0.5) * 0.8;
  float gr = gt.r; vec3 gc = gt.gba;
  c += (gr * 0.120 + gc * 0.034) * (0.55 + 1.8 * l * (1.0 - l));
  // specks: about once a second, one tiny fleck of the film burns through, for one frame
  if (h(vec2(t0 * 1.37, 7.7)) > 0.88) {
    vec2 sp = vec2(h(vec2(t0, 1.0)), h(vec2(2.0, t0)));
    float r = 0.5 + 0.4 * h(vec2(t0 + 9.0, 4.0));          // in screen pixels
    float d = length(vAt / uPx - sp / uPx) / r;
    c = mix(c, vec3(0.92, 0.91, 0.86), (1.0 - smoothstep(0.4, 1.0, d)) * 0.6);
  }
  oColor = vec4(c, 1.0);
}
)";

std::string withHeader(const char *body) {
  return std::string(GAMBIT_GLSL_VERSION) + "precision highp float;\n" + body;
}

// The lab's grain tile (CampScene::buildGrain as the lab has it).
double fract(double v) { return v - std::floor(v); }
double rnd(double a, double b, double k) {
  return fract(std::sin(a * 127.1 + b * 311.7 + k * 74.7) * 43758.5453);
}
double clump(int x, int y, int size, int k, int G) {
  const double fx = double(x) / size, fy = double(y) / size;
  const int ix = int(std::floor(fx)), iy = int(std::floor(fy));
  const int n = int(std::lround(double(G) / size));
  double ax = fx - ix, ay = fy - iy;
  ax = ax * ax * (3 - 2 * ax);
  ay = ay * ay * (3 - 2 * ay);
  auto v = [&](int i, int j) {
    return rnd(((ix + i) % n + n) % n, ((iy + j) % n + n) % n, k);
  };
  return (v(0, 0) * (1 - ax) + v(1, 0) * ax) * (1 - ay) +
         (v(0, 1) * (1 - ax) + v(1, 1) * ax) * ay;
}

} // namespace

FilmFinish::~FilmFinish() {
  if (program)
    glDeleteProgram(program);
  if (vao)
    glDeleteVertexArrays(1, &vao);
  if (grain)
    glDeleteTextures(1, &grain);
}

bool FilmFinish::ensure() {
  if (ready)
    return true;
  if (failed)
    return false;
  const std::string vs = withHeader(VERTEX), fs = withHeader(FRAGMENT);
  program = OpenGLUtils::createShaderProgram(vs.c_str(), fs.c_str());
  if (!program) {
    Logger::error("FilmFinish: shader failed; no film finish");
    failed = true;
    return false;
  }
  sceneAt = glGetUniformLocation(program, "tScene");
  grainAt = glGetUniformLocation(program, "tGrain");
  pxAt = glGetUniformLocation(program, "uPx");
  timeAt = glGetUniformLocation(program, "uTime");
  glGenVertexArrays(1, &vao);

  constexpr int G = 256;
  std::vector<unsigned char> d(G * G * 4);
  for (int y = 0; y < G; y++) {
    for (int x = 0; x < G; x++) {
      unsigned char *o = &d[(y * G + x) * 4];
      const double r = (rnd(x, y, 3) + clump(x, y, 2, 1, G) * 0.55) / 1.55;
      o[0] = static_cast<unsigned char>(r * 255);
      o[1] = static_cast<unsigned char>(rnd(x, y, 4) * 255);
      o[2] = static_cast<unsigned char>(rnd(x, y, 5) * 255);
      o[3] = static_cast<unsigned char>(rnd(x, y, 6) * 255);
    }
  }
  glGenTextures(1, &grain);
  glBindTexture(GL_TEXTURE_2D, grain);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, G, G, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               d.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  glBindTexture(GL_TEXTURE_2D, 0);
  ready = true;
  return true;
}

void FilmFinish::apply(GLuint source, int width, int height, float seconds) {
  if (!ensure())
    return;
  glDisable(GL_BLEND);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glUseProgram(program);
  glUniform1i(sceneAt, 0);
  glUniform1i(grainAt, 1);
  glUniform2f(pxAt, 1.0f / width, 1.0f / height);
  glUniform1f(timeAt, seconds);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, grain);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, source);
  glBindVertexArray(vao);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glBindVertexArray(0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glUseProgram(0);
}
