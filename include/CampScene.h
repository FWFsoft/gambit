#pragma once

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif

#include <array>
#include <string>
#include <vector>

#include "CampLayout.h"

class Texture;
struct ImDrawList;
struct ImDrawCmd;

// The picture behind the home screen: the crew round a fire at night, in front
// of the camper. The drawings have no light painted on them. This lights them
// from two places, the moon behind and the fire in front, lays each one's
// shadows on the ground from where it touches it, and puts one worn-film
// finish over the whole picture at the end. The menu is drawn over that.
//
// What does not move is drawn once: every shadow is kept in two pictures (the
// fire at its lowest and at its highest) until someone changes seats, so a
// frame is about 45 shapes, however many shadows there are.
//
//   scene.draw(ImGui::GetBackgroundDrawList(), frame);
class CampScene {
 public:
  struct Frame {
    float seconds = 0;
    // The mouse from the middle of the screen, -1..1: the sky drifts a little.
    float lookX = 0, lookY = 0;
    // Each seat's hero by name; empty shows the empty seat.
    std::array<std::string, Camp::SEATS> heroes;
    // Choosing a hero: how far into it the picture is, 0..1 (it moves up and
    // dims), and the seat that glows, in its role's colour.
    float picking = 0;
    int glowSeat = 0;
    float glow[3] = {1, 1, 1};
  };
  // How far the picture moves up while choosing, in the 1920 x 1080 picture.
  static constexpr float PICK_LIFT = 78.0f;

  CampScene() = default;
  ~CampScene();
  CampScene(const CampScene &) = delete;
  CampScene &operator=(const CampScene &) = delete;

  // Queues the scene into the draw list, filling the screen. Loads its files
  // the first time. Nothing is drawn if they cannot be read (logged once).
  void draw(ImDrawList *list, const Frame &frame);

  const Camp::Layout &layout() const { return places; }
  // Whether a hero has a picture here.
  bool hasPicture(const std::string &hero) const;
  bool ready();

 private:
  enum class State { Unloaded, Ready, Failed };

  // The shaders' inputs, by their place in CampScene.cpp's list of names.
  static constexpr int INPUTS = 24;
  struct Program {
    GLuint id = 0;
    std::array<GLint, INPUTS> at{};
  };
  // Somewhere to draw other than the screen.
  struct Target {
    GLuint texture = 0, buffer = 0;
    int w = 0, h = 0;
  };
  // A soft oval: glow, spark, bulb, or a stone's shadow. Many go in one draw.
  struct Oval {
    float x, y, w, h;
    float r, g, b, a;
    float hard;  // 0 fades from the middle, 1 only at the edge
  };
  struct Rgba {
    float r = 0, g = 0, b = 0, a = 0;
  };

  bool load();
  bool buildShaders();
  void buildShapes();
  void buildGrain();
  static bool makeTarget(Target &target, int w, int h);

  void render();
  // The fire and the crew this frame.
  void update();
  // Every shadow, once for this crew.
  void drawShadows();
  void drawShadowsOf(const Camp::Figure &figure, bool fireLow);
  void drawPostShadows();
  void addRockShadows(bool fireLow);
  void drawPicture();
  void drawFigure(const Camp::Figure &figure);
  void drawCrew();
  void drawFire();
  void drawLights();
  // The seat being chosen for: a faint light round whoever sits there.
  void drawPick();
  void drawSeatGlow(const Camp::Figure &figure);
  void drawFilm(const GLint *frame, GLuint screen);

  // One shape at `at`; the shader's other inputs are set by the caller
  // between use() and quad().
  void use(const Program &program);
  void set(int input, float v) const;
  void set(int input, float x, float y) const;
  void set(int input, float x, float y, float z) const;
  void set(int input, const Rgba &v) const;
  void set(int input, const Camp::Rect &v) const;
  void sampler(int input, GLuint texture) const;
  void quad(const Camp::Rect &at) const;
  // A plain picture: `part` of it (0..1), times a colour.
  void flat(const Texture &texture, const Camp::Rect &at,
            const Camp::Rect &part, const Rgba &times);
  void flushOvals(bool shadows);

  State state = State::Unloaded;
  Camp::Layout places;
  Frame now;

  // This frame: how high the fire burns 0..1, how bright it is, where the
  // flame's middle is, and who is there (seats first, then the props).
  float height = 0, bright = 0, fireX = 0, fireY = 0;
  std::array<Camp::Figure, Camp::SEATS> seated{};
  std::array<bool, Camp::SEATS> shown{};
  std::array<std::string, Camp::SEATS> shadowsFor;
  bool shadowsDrawn = false;

  Texture *sky = nullptr, *mountains = nullptr, *ground = nullptr,
          *rv = nullptr, *rvNormals = nullptr, *rvParts = nullptr,
          *wires = nullptr, *pit = nullptr, *pitNormals = nullptr,
          *pitFront = nullptr, *flame = nullptr;

  Program flatProgram, ovalProgram, outlineProgram, castProgram, barProgram,
      figureProgram, rvProgram, groundProgram, haloProgram, duskProgram,
      filmProgram;
  const Program *current = nullptr;
  Target picture;   // the scene before its finish
  Target finished;  // and after, on a window larger than that
  Target shadowsLow, shadowsHigh;
  bool canShadow = false, canFilm = false;
  GLuint noShadow = 0, grain = 0;
  GLuint quadVao = 0, quadVbo = 0;
  GLuint outlineVao = 0, outlineVbo = 0;
  GLuint ovalVao = 0, ovalVbo = 0;
  std::vector<Oval> ovals;
};
