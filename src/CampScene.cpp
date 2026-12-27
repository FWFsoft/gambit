#include "CampScene.h"

#include <imgui.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <fstream>
#include <sstream>

#include "CampHome.h"
#include "Logger.h"
#include "OpenGLUtils.h"
#include "ShaderCompat.h"
#include "Texture.h"
#include "TextureManager.h"

namespace {

const std::string FOLDER = "assets/home/";

// How far the sky moves with the mouse, as a part of the picture, and how
// much larger than the screen it is drawn so no edge shows.
constexpr float SKY_DRIFT = 0.004f;
constexpr float SKY_ZOOM = 0.990f;
// How much the firelit colours of a hero brighten and dim with the fire.
constexpr float HERO_WARMTH = 0.45f;
// How much a shadow stretches and shrinks as the fire moves.
constexpr float SHADOW_SWAY = 0.16f;
constexpr float WALL_SWAY = 0.07f;
constexpr int SPARKS = 22;

// Every shape is one quad: uRect is x, y, w, h in the 1920 x 1080 picture.
const char* quadVertexShader = GAMBIT_GLSL_VERSION
    R"(
layout(location = 0) in vec2 aAt;
uniform vec4 uRect;
uniform vec2 uLean;  // moves the top edge
out vec2 vAt;        // in the quad, 0..1
out vec2 vPicture;   // in the whole picture, 0..1
void main() {
  vAt = aAt;
  vec2 p = uRect.xy + aAt * uRect.zw + uLean * (1.0 - aAt.y);
  p /= vec2(1920.0, 1080.0);
  vPicture = p;
  gl_Position = vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0);
}
)";

// The camp is stored over black with its cover apart, so its own glow falls
// on the sky behind it.
const char* plateFragmentShader = GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    R"(
in vec2 vAt;
in vec2 vPicture;
out vec4 oColor;
uniform sampler2D uSky, uLow, uHigh, uAlpha, uSeatsLow, uSeatsHigh, uStones;
uniform vec4 uSeats;       // the seats' part of the picture, 0..1
uniform vec4 uSeatShown;   // 1: the camp's own seat is there
uniform vec3 uSeatSplit;   // where one seat's part ends and the next begins
uniform float uFire;
uniform vec3 uSkyLook;     // drift x, drift y, zoom
uniform float uStonesOnly;
void main() {
  vec3 near = mix(texture(uLow, vPicture).rgb, texture(uHigh, vPicture).rgb, uFire);
  vec2 s = (vPicture - uSeats.xy) / uSeats.zw;
  if (all(greaterThan(s, vec2(0.0))) && all(lessThan(s, vec2(1.0)))) {
    vec3 seat =
        mix(texture(uSeatsLow, s).rgb, texture(uSeatsHigh, s).rgb, uFire);
    // The cooler's outline cuts in front of the left log's end.
    float first = vPicture.y < 792.0 / 1080.0 ? 788.0 / 1920.0 : uSeatSplit.x;
    float shown = vPicture.x < first          ? uSeatShown.x
                  : vPicture.x < uSeatSplit.y ? uSeatShown.y
                  : vPicture.x < uSeatSplit.z ? uSeatShown.z
                                         : uSeatShown.w;
    near = mix(near, seat, shown);
  }
  vec3 sky = texture(uSky, (vPicture - 0.5) * uSkyLook.z + 0.5 + uSkyLook.xy).rgb;
  oColor = vec4(sky * (1.0 - texture(uAlpha, vPicture).r) + near,
                mix(1.0, texture(uStones, vAt).r, uStonesOnly));
}
)";

// Solid ink near the feet, softer and thinner toward the head.
const char* shadowFragmentShader =
    GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    R"(
in vec2 vAt;
out vec4 oColor;
uniform sampler2D uPicture;
uniform float uDark;
uniform float uFoot;  // nothing is drawn below this part of the picture
in vec2 vPicture;
void main() {
  if (uFoot < 1.0) {  // on the camper's side: one soft tone
    float cut = 1.0 - smoothstep(uFoot - 0.012, uFoot, vPicture.y);
    float wall = smoothstep(0.3, 0.7, texture(uPicture, vAt, 3.0).a);
    oColor = vec4(0.03, 0.015, 0.04, wall * uDark * cut);
    return;
  }
  float far = 1.0 - vAt.y;
  float a = texture(uPicture, vAt, 1.0 + 3.0 * far).a;
  float edge = 0.10 + 0.35 * far;
  a = smoothstep(0.5 - edge, 0.5 + edge, a);
  oColor = vec4(0.02, 0.012, 0.03, a * uDark * (1.0 - 0.45 * far));
}
)";

const char* pictureFragmentShader =
    GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    R"(
in vec2 vAt;
out vec4 oColor;
uniform sampler2D uPicture;
uniform vec4 uPart;
uniform float uWarm;
void main() {
  vec4 c = texture(uPicture, uPart.xy + vAt * uPart.zw);
  float firelit = clamp((c.r - c.b) * 1.6, 0.0, 1.0);
  oColor = vec4(c.rgb * (1.0 + uWarm * firelit), c.a);
}
)";

const char* ovalFragmentShader = GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    R"(
in vec2 vAt;
out vec4 oColor;
uniform vec4 uColor;
uniform float uHard;
void main() {
  float d = length(vAt * 2.0 - 1.0);
  float soft = clamp(1.0 - d, 0.0, 1.0);
  float a = mix(soft * soft, smoothstep(0.0, 0.22, soft), uHard);
  oColor = vec4(uColor.rgb, uColor.a * a);
}
)";

// A light just outside a picture's outline. The quad is larger than the
// picture; uPart is where the picture lies in it.
const char* haloFragmentShader = GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    R"(
in vec2 vAt;
out vec4 oColor;
uniform sampler2D uPicture;
uniform vec4 uPart;
uniform vec4 uColor;
float cover(vec2 at, float blur) {
  vec2 edge = smoothstep(vec2(-0.02), vec2(0.02), at) *
              smoothstep(vec2(-0.02), vec2(0.02), 1.0 - at);
  return textureLod(uPicture, clamp(at, 0.0, 1.0), blur).a * edge.x * edge.y;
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
  oColor = vec4(uColor.rgb, uColor.a * light);
}
)";

// Everything away from one place goes darker.
const char* duskFragmentShader = GAMBIT_GLSL_VERSION GAMBIT_GLSL_PRECISION_HIGH
    R"(
in vec2 vPicture;
out vec4 oColor;
uniform vec2 uKeep;   // the place, in the 1920 x 1080 picture
uniform float uDark;
void main() {
  vec2 off = (vPicture * vec2(1920.0, 1080.0) - uKeep) / vec2(620.0, 470.0);
  float a = clamp(length(off) - 0.45, 0.0, 1.0);
  oColor = vec4(0.02, 0.02, 0.04, a * uDark);
}
)";

std::string readFile(const std::string& path) {
  std::ifstream in(path);
  std::stringstream all;
  all << in.rdbuf();
  return all.str();
}

Texture* loadSmooth(const std::string& name) {
  Texture* t = TextureManager::instance().get(FOLDER + name);
  if (t) t->setMipmapped();
  return t;
}

void setRect(GLuint program, const char* name, const Camp::Rect& r) {
  glUniform4f(glGetUniformLocation(program, name), r.x, r.y, r.w, r.h);
}

void blendOver() {
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                      GL_ONE_MINUS_SRC_ALPHA);
}

void blendLight() {
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
}

float fraction(float v) { return v - std::floor(v); }

}  // namespace

CampScene::~CampScene() {
  if (vao) glDeleteVertexArrays(1, &vao);
  if (vbo) glDeleteBuffers(1, &vbo);
  for (GLuint p : {plateProgram, pictureProgram, shadowProgram, ovalProgram,
                   haloProgram, duskProgram}) {
    if (p) glDeleteProgram(p);
  }
}

bool CampScene::ready() {
  if (state == State::Unloaded) {
    state = load() && buildShaders() ? State::Ready : State::Failed;
  }
  return state == State::Ready;
}

bool CampScene::hasPicture(const std::string& hero) const {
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
  nearLow = loadSmooth("near_low.jpg");
  nearHigh = loadSmooth("near_high.jpg");
  nearAlpha = loadSmooth("near_alpha.png");
  seatsLow = loadSmooth("seats_low.jpg");
  seatsHigh = loadSmooth("seats_high.jpg");
  stones = loadSmooth("stones.png");
  flame = loadSmooth("fire.png");
  for (const Camp::HeroPicture& h : places.heroes) {
    if (!loadSmooth("heroes/" + h.name + ".png")) return false;
  }
  return sky && nearLow && nearHigh && nearAlpha && seatsLow && seatsHigh &&
         stones && flame;
}

bool CampScene::buildShaders() {
  try {
    plateProgram =
        OpenGLUtils::createShaderProgram(quadVertexShader, plateFragmentShader);
    pictureProgram = OpenGLUtils::createShaderProgram(quadVertexShader,
                                                      pictureFragmentShader);
    shadowProgram = OpenGLUtils::createShaderProgram(quadVertexShader,
                                                     shadowFragmentShader);
    ovalProgram =
        OpenGLUtils::createShaderProgram(quadVertexShader, ovalFragmentShader);
    haloProgram =
        OpenGLUtils::createShaderProgram(quadVertexShader, haloFragmentShader);
    duskProgram =
        OpenGLUtils::createShaderProgram(quadVertexShader, duskFragmentShader);
  } catch (const std::exception& e) {
    Logger::error(std::string("Home screen shaders: ") + e.what());
    return false;
  }
  GLint lastVao = 0, lastBuffer = 0;
  glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &lastVao);
  glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &lastBuffer);
  const float corners[] = {0, 0, 1, 0, 0, 1, 1, 1};
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glBindVertexArray(static_cast<GLuint>(lastVao));
  glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(lastBuffer));
  return true;
}

void CampScene::draw(ImDrawList* list, const Frame& frame) {
  if (!ready()) return;
  now = frame;
  list->AddCallback(
      [](const ImDrawList*, const ImDrawCmd* cmd) {
        static_cast<CampScene*>(cmd->UserCallbackData)->render();
      },
      this);
  list->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
}

void CampScene::render() {
  assert(now.glowSeat >= 0 && now.glowSeat < Camp::SEATS);
  // The picture moves up to make room for the icons, inside its own frame.
  GLint frame[4];
  glGetIntegerv(GL_VIEWPORT, frame);
  glEnable(GL_SCISSOR_TEST);
  glScissor(frame[0], frame[1], frame[2], frame[3]);
  glViewport(frame[0],
             frame[1] + static_cast<GLint>(std::lround(
                            now.picking * PICK_LIFT / Camp::PICTURE_H *
                            static_cast<float>(frame[3]))),
             frame[2], frame[3]);
  glEnable(GL_BLEND);
  blendOver();
  glActiveTexture(GL_TEXTURE0);
  glBindVertexArray(vao);

  const float fire = CampHome::flicker(now.seconds);
  assert(fire >= 0.0f && fire <= 1.0f);
  drawPlate(fire, false);

  std::array<const Camp::HeroPicture*, Camp::SEATS> seated{};
  for (int i = 0; i < Camp::SEATS; i++) seated[i] = places.hero(now.heroes[i]);
  for (int i : {1, 2}) {
    if (seated[i]) drawWallShadow(*seated[i], fire);
  }
  for (const Camp::HeroPicture* h : seated) {
    if (h) drawShadow(*h, fire);
  }
  // The two behind the fire, its stones over them, then the two beside it.
  drawPick();
  auto seat = [&](int i) {
    if (!seated[i]) return;
    if (i == now.glowSeat) drawSeatGlow(*seated[i]);
    drawHero(*seated[i], fire);
  };
  seat(1);
  seat(2);
  drawPlate(fire, true);
  seat(0);
  seat(3);

  const int drawings = places.fireCols * places.fireRows;
  const int drawing =
      static_cast<int>(now.seconds * CampHome::FIRE_FPS) % drawings;
  const float cellW = 1.0f / static_cast<float>(places.fireCols);
  const float cellH = 1.0f / static_cast<float>(places.fireRows);
  drawPicture(
      *flame, places.fire,
      {static_cast<float>(drawing % places.fireCols) * cellW,
       static_cast<float>(drawing / places.fireCols) * cellH, cellW, cellH},
      0.0f);

  blendLight();
  const float fx = places.fire.x + places.fire.w * 0.5f;
  const float fy = places.fire.y + places.fire.h * 0.72f;
  drawOval({fx - 420, fy - 330, 840, 660}, 1.0f, 0.42f, 0.12f,
           0.10f + 0.12f * fire, 0.0f);
  // Each bulb breathes on its own, slower than the fire.
  for (size_t i = 0; i < places.bulbs.size(); i++) {
    const Camp::Bulb& b = places.bulbs[i];
    const float n = static_cast<float>(i);
    const float glow =
        0.13f +
        0.07f *
            std::sin(now.seconds * (0.7f + 0.13f * std::fmod(n, 5)) + n * 2.4f);
    const float r = b.size * 5.0f;
    drawOval({b.x - r, b.y - r, r * 2, r * 2}, 1.0f, 0.62f, 0.25f, glow, 0.0f);
  }
  drawSparks();
  if (now.picking > 0.0f) {
    blendOver();
    glUseProgram(duskProgram);
    setRect(duskProgram, "uRect", {0, 0, Camp::PICTURE_W, Camp::PICTURE_H});
    glUniform2f(glGetUniformLocation(duskProgram, "uKeep"),
                places.seatX[now.glowSeat], places.seatY[now.glowSeat] - 150);
    glUniform1f(glGetUniformLocation(duskProgram, "uDark"),
                0.45f * now.picking);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }
  glViewport(frame[0], frame[1], frame[2], frame[3]);
}

// The light on the ground at the seat being chosen for.
void CampScene::drawPick() {
  if (now.picking <= 0.0f) return;
  const Camp::HeroPicture* hero = places.hero(now.heroes[now.glowSeat]);
  const float x = hero ? hero->x : places.seatX[now.glowSeat];
  const float y = hero ? hero->y : places.seatY[now.glowSeat];
  blendLight();
  drawOval({x - 230, y - 56, 460, 112}, now.glow[0], now.glow[1], now.glow[2],
           0.62f * now.picking, 0.0f);
  blendOver();
}

void CampScene::drawSeatGlow(const Camp::HeroPicture& hero) {
  if (now.picking <= 0.0f) return;
  const Texture& t = heroTexture(hero);
  const float w = hero.height * static_cast<float>(t.getWidth()) /
                  static_cast<float>(t.getHeight());
  const float m = 60.0f;  // room round the picture for the light
  const Camp::Rect at{hero.x - w * 0.5f - m, hero.y - hero.height - m,
                      w + 2 * m, hero.height + 2 * m};
  blendLight();
  glUseProgram(haloProgram);
  t.bind();
  glUniform1i(glGetUniformLocation(haloProgram, "uPicture"), 0);
  setRect(haloProgram, "uRect", at);
  setRect(haloProgram, "uPart",
          {m / at.w, m / at.h, w / at.w, hero.height / at.h});
  glUniform4f(glGetUniformLocation(haloProgram, "uColor"), now.glow[0],
              now.glow[1], now.glow[2], 0.85f * now.picking);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  blendOver();
}

const Texture& CampScene::heroTexture(const Camp::HeroPicture& hero) const {
  const Texture* t =
      TextureManager::instance().get(FOLDER + "heroes/" + hero.name + ".png");
  assert(t && "loaded with the scene");
  return *t;
}

void CampScene::drawHero(const Camp::HeroPicture& hero, float fire) {
  const Texture& t = heroTexture(hero);
  const float w = hero.height * static_cast<float>(t.getWidth()) /
                  static_cast<float>(t.getHeight());
  drawPicture(t, {hero.x - w * 0.5f, hero.y - hero.height, w, hero.height},
              {0, 0, 1, 1}, (fire - 0.5f) * HERO_WARMTH);
}

void CampScene::drawShadow(const Camp::HeroPicture& hero, float fire) {
  const Texture& t = heroTexture(hero);
  const float w = hero.height * static_cast<float>(t.getWidth()) /
                  static_cast<float>(t.getHeight());
  const Camp::Lean lean = Camp::shadowLean(places, hero);
  // A higher fire throws a shorter, darker shadow.
  const float reach = 1.0f + (0.5f - fire) * SHADOW_SWAY;
  glUseProgram(shadowProgram);
  t.bind();
  glUniform1i(glGetUniformLocation(shadowProgram, "uPicture"), 0);
  setRect(shadowProgram, "uRect", {hero.x - w * 0.5f, hero.y - 4.0f, w, 0});
  glUniform2f(glGetUniformLocation(shadowProgram, "uLean"), lean.x * reach,
              lean.y * reach);
  glUniform1f(glGetUniformLocation(shadowProgram, "uDark"),
              0.70f + 0.20f * fire);
  glUniform1f(glGetUniformLocation(shadowProgram, "uFoot"), 1.0f);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  drawOval({hero.shadowX - hero.shadowW, hero.shadowY - hero.shadowH,
            hero.shadowW * 2, hero.shadowH * 2},
           0.02f, 0.012f, 0.03f, 0.85f, 1.0f);
}

void CampScene::drawWallShadow(const Camp::HeroPicture& hero, float fire) {
  const Texture& t = heroTexture(hero);
  Camp::Rect at =
      Camp::wallShadow(places, hero,
                       hero.height * static_cast<float>(t.getWidth()) /
                           static_cast<float>(t.getHeight()));
  // It rises and sinks a little as the flame does.
  const float grow = (0.5f - fire) * WALL_SWAY * at.h;
  at.y -= grow;
  at.h += grow;
  glUseProgram(shadowProgram);
  t.bind();
  glUniform1i(glGetUniformLocation(shadowProgram, "uPicture"), 0);
  setRect(shadowProgram, "uRect", at);
  glUniform2f(glGetUniformLocation(shadowProgram, "uLean"), 0, 0);
  glUniform1f(glGetUniformLocation(shadowProgram, "uDark"),
              0.40f + 0.22f * fire);
  glUniform1f(glGetUniformLocation(shadowProgram, "uFoot"),
              Camp::WALL_FOOT / Camp::PICTURE_H);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void CampScene::drawPlate(float fire, bool stonesOnly) {
  glUseProgram(plateProgram);
  const Texture* textures[] = {sky,      nearLow,   nearHigh, nearAlpha,
                               seatsLow, seatsHigh, stones};
  const char* names[] = {"uSky",      "uLow",       "uHigh",  "uAlpha",
                         "uSeatsLow", "uSeatsHigh", "uStones"};
  for (int i = 0; i < 7; i++) {
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
    glBindTexture(GL_TEXTURE_2D, textures[i]->getID());
    glUniform1i(glGetUniformLocation(plateProgram, names[i]), i);
  }
  glActiveTexture(GL_TEXTURE0);
  setRect(plateProgram, "uRect",
          stonesOnly ? places.stones
                     : Camp::Rect{0, 0, Camp::PICTURE_W, Camp::PICTURE_H});
  glUniform1f(glGetUniformLocation(plateProgram, "uStonesOnly"),
              stonesOnly ? 1.0f : 0.0f);
  setRect(plateProgram, "uSeats",
          {places.seats.x / Camp::PICTURE_W, places.seats.y / Camp::PICTURE_H,
           places.seats.w / Camp::PICTURE_W, places.seats.h / Camp::PICTURE_H});
  float shown[Camp::SEATS];
  for (int i = 0; i < Camp::SEATS; i++) {
    shown[i] = places.hero(now.heroes[i]) ? 0.0f : 1.0f;
  }
  glUniform4fv(glGetUniformLocation(plateProgram, "uSeatShown"), 1, shown);
  // The cooler ends and the log behind it begins here; the logs meet behind
  // the fire; the crate stands clear of the second log.
  glUniform3f(glGetUniformLocation(plateProgram, "uSeatSplit"),
              826.0f / Camp::PICTURE_W, 1245.0f / Camp::PICTURE_W,
              1630.0f / Camp::PICTURE_W);
  glUniform1f(glGetUniformLocation(plateProgram, "uFire"), fire);
  glUniform3f(glGetUniformLocation(plateProgram, "uSkyLook"),
              std::clamp(now.lookX, -1.0f, 1.0f) * SKY_DRIFT,
              std::clamp(now.lookY, -1.0f, 1.0f) * SKY_DRIFT, SKY_ZOOM);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void CampScene::drawPicture(const Texture& texture, const Camp::Rect& at,
                            const Camp::Rect& part, float warm) {
  glUseProgram(pictureProgram);
  texture.bind();
  glUniform1i(glGetUniformLocation(pictureProgram, "uPicture"), 0);
  setRect(pictureProgram, "uRect", at);
  setRect(pictureProgram, "uPart", part);
  glUniform1f(glGetUniformLocation(pictureProgram, "uWarm"), warm);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void CampScene::drawOval(const Camp::Rect& at, float r, float g, float b,
                         float a, float hard) {
  glUseProgram(ovalProgram);
  setRect(ovalProgram, "uRect", at);
  glUniform4f(glGetUniformLocation(ovalProgram, "uColor"), r, g, b, a);
  glUniform1f(glGetUniformLocation(ovalProgram, "uHard"), hard);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

// Embers: each climbs, sways, shrinks and starts again on its own clock, with
// a new path every time round.
void CampScene::drawSparks() {
  const float fx = places.fire.x + places.fire.w * 0.5f;
  const float fy = places.fire.y + places.fire.h * 0.70f;
  for (int i = 0; i < SPARKS; i++) {
    const float n = static_cast<float>(i);
    const float life = 2.6f + 2.2f * fraction(n * 0.618f);
    const float clock = now.seconds / life + n * 0.377f;
    const float age = fraction(clock);
    const float path = fraction(
        std::sin((std::floor(clock) + n * 7.0f) * 12.9898f) * 43758.547f);
    const float x = fx + (path - 0.5f) * (70.0f + 260.0f * age) +
                    14.0f * std::sin(now.seconds * 2.3f + n * 1.9f) * age;
    const float y = fy - 520.0f * age * (0.7f + 0.5f * fraction(path * 9.0f));
    const float r = (4.2f - 2.6f * age) * (0.7f + 0.6f * fraction(path * 5.0f));
    const float bright = std::min(age * 8.0f, 1.0f) * (1.0f - age);
    drawOval({x - r, y - r * 1.4f, r * 2, r * 2.8f}, 1.0f, 0.68f, 0.30f, bright,
             1.0f);
  }
}
