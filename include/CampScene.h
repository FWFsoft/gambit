#pragma once

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif

#include <array>
#include <string>

#include "CampLayout.h"

class Texture;
struct ImDrawList;
struct ImDrawCmd;

// The picture behind the home screen: the crew round a fire at night. The
// scene is painted ahead of time (tools/home/camp) as layers, and this puts
// them together: the sky, the camp mixed from a low-fire and a high-fire
// painting (so the inked shadows move with the flame), the heroes, the flame,
// its sparks and the string lights.
//
//   scene.draw(ImGui::GetBackgroundDrawList(), frame);
class CampScene {
 public:
  struct Frame {
    float seconds = 0;
    // The mouse from the middle of the screen, -1..1: the sky drifts a little.
    float lookX = 0, lookY = 0;
    // Each seat's hero by name; empty shows the camp's own seat.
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
  CampScene(const CampScene&) = delete;
  CampScene& operator=(const CampScene&) = delete;

  // Queues the scene into the draw list, filling the screen. Loads its files
  // the first time. Nothing is drawn if they cannot be read (logged once).
  void draw(ImDrawList* list, const Frame& frame);

  const Camp::Layout& layout() const { return places; }
  // Whether a hero has a picture here.
  bool hasPicture(const std::string& hero) const;
  bool ready();

 private:
  enum class State { Unloaded, Ready, Failed };

  bool load();
  bool buildShaders();
  void render();
  // The painted camp: all of it, or (stonesOnly) the fire's ring over what is
  // behind it.
  void drawPlate(float fire, bool stonesOnly);
  const Texture& heroTexture(const Camp::HeroPicture& hero) const;
  void drawHero(const Camp::HeroPicture& hero, float fire);
  // On the camper behind them, for the two behind the fire.
  void drawWallShadow(const Camp::HeroPicture& hero, float fire);
  // The hero's own outline laid along the ground, away from the fire.
  void drawShadow(const Camp::HeroPicture& hero, float fire);
  // A picture's part (u, v from 0 to 1) over the scene. `warm` brightens its
  // firelit colours.
  void drawPicture(const Texture& texture, const Camp::Rect& at,
                   const Camp::Rect& part, float warm);
  // A soft oval: hard 0 fades from the middle, 1 only at the edge.
  void drawOval(const Camp::Rect& at, float r, float g, float b, float a,
                float hard);
  // The seat being chosen for: a faint light round whoever sits there.
  void drawSeatGlow(const Camp::HeroPicture& hero);
  void drawPick();
  void drawSparks();

  State state = State::Unloaded;
  Camp::Layout places;
  Frame now;

  Texture* sky = nullptr;
  Texture* nearLow = nullptr;
  Texture* nearHigh = nullptr;
  Texture* nearAlpha = nullptr;
  Texture* seatsLow = nullptr;
  Texture* seatsHigh = nullptr;
  Texture* stones = nullptr;
  Texture* flame = nullptr;

  GLuint plateProgram = 0, pictureProgram = 0, shadowProgram = 0,
         ovalProgram = 0, haloProgram = 0, duskProgram = 0;
  GLuint vao = 0, vbo = 0;
};
